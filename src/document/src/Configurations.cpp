// SPDX-License-Identifier: GPL-3.0-or-later

// Configurations: variants of the design, each setting some parameters and whether some
// features are suppressed. The parts of the Document that keep them.

#include <lcad/document/Document.h>

#include <lcad/core/Expression.h>

#include <algorithm>
#include <set>
#include <stdexcept>
#include <utility>

namespace lcad::document {

namespace {

constexpr std::size_t notFound = static_cast<std::size_t>(-1);

std::size_t configurationIndex(const std::vector<Configuration>& configurations, ObjectId id) {
    for (std::size_t i = 0; i < configurations.size(); ++i) {
        if (configurations[i].id == id) {
            return i;
        }
    }
    return notFound;
}

void requireConfigurationName(const std::string& name, const char* function) {
    if (name.find_first_not_of(" \t\r\n") == std::string::npos) {
        throw std::invalid_argument(std::string(function) + ": it needs a name");
    }
}

template <typename Value>
bool sets(const std::map<ObjectId, Value>& settings, ObjectId id) {
    return settings.find(id) != settings.end();
}

} // namespace

const Configuration* Document::findConfiguration(ObjectId id) const {
    const std::size_t index = configurationIndex(m_configurations, id);
    return index == notFound ? nullptr : &m_configurations[index];
}

std::string Document::uniqueConfigurationName(std::string_view base) const {
    for (int number = 1;; ++number) {
        std::string name = std::string(base) + " " + std::to_string(number);
        if (std::none_of(m_configurations.begin(), m_configurations.end(),
                         [&name](const Configuration& configuration) {
                             return configuration.name == name;
                         })) {
            return name;
        }
    }
}

std::vector<ObjectId> Document::configuredParameters() const {
    std::vector<ObjectId> result;
    for (const Parameter& parameter : m_parameters) {
        if (std::any_of(m_configurations.begin(), m_configurations.end(),
                        [&parameter](const Configuration& configuration) {
                            return sets(configuration.parameters, parameter.id);
                        })) {
            result.push_back(parameter.id);
        }
    }
    return result;
}

std::vector<ObjectId> Document::configuredFeatures() const {
    std::vector<ObjectId> result;
    for (const Feature& feature : m_features) {
        if (std::any_of(m_configurations.begin(), m_configurations.end(),
                        [&feature](const Configuration& configuration) {
                            return sets(configuration.suppressed, feature.id);
                        })) {
            result.push_back(feature.id);
        }
    }
    return result;
}

ObjectId Document::addConfiguration(std::string name) {
    requireConfigurationName(name, "addConfiguration");
    Configuration configuration;
    configuration.id = newId();
    configuration.name = std::move(name);
    for (const ObjectId parameter : configuredParameters()) {
        configuration.parameters[parameter] = findParameter(parameter)->expression;
    }
    for (const ObjectId feature : configuredFeatures()) {
        configuration.suppressed[feature] = findFeature(feature)->suppressed;
    }
    const ObjectId id = configuration.id;
    const std::string label = "New Configuration";
    inOneStep(label, [&] {
        Edit edit{};
        edit.kind = Edit::Kind::AddConfiguration;
        edit.id = id;
        edit.index = m_configurations.size();
        edit.configuration = std::move(configuration);
        record(std::move(edit), label);
        if (!m_activeConfiguration.isValid()) {
            Edit active{};
            active.kind = Edit::Kind::SetActiveConfiguration;
            active.id = id;
            active.newActive = id;
            record(std::move(active), label);
        }
    });
    return id;
}

void Document::changeConfiguration(const Configuration& configuration) {
    const std::size_t index = configurationIndex(m_configurations, configuration.id);
    if (index == notFound) {
        throw std::invalid_argument("changeConfiguration: the document has no such configuration");
    }
    requireConfigurationName(configuration.name, "changeConfiguration");
    // It sets what the others set: no more, no less.
    if (m_configurations.size() > 1) {
        for (const ObjectId parameter : configuredParameters()) {
            if (!sets(configuration.parameters, parameter)) {
                throw std::invalid_argument(
                    "changeConfiguration: it has to set what the other configurations set");
            }
        }
        for (const ObjectId feature : configuredFeatures()) {
            if (!sets(configuration.suppressed, feature)) {
                throw std::invalid_argument(
                    "changeConfiguration: it has to set what the other configurations set");
            }
        }
        for (const auto& [parameter, expression] : configuration.parameters) {
            if (findParameter(parameter) != nullptr &&
                std::none_of(m_configurations.begin(), m_configurations.end(),
                             [&](const Configuration& other) {
                                 return other.id != configuration.id &&
                                        sets(other.parameters, parameter);
                             })) {
                throw std::invalid_argument(
                    "changeConfiguration: it has to set what the other configurations set");
            }
        }
        for (const auto& [feature, suppressed] : configuration.suppressed) {
            if (findFeature(feature) != nullptr &&
                std::none_of(m_configurations.begin(), m_configurations.end(),
                             [&](const Configuration& other) {
                                 return other.id != configuration.id &&
                                        sets(other.suppressed, feature);
                             })) {
                throw std::invalid_argument(
                    "changeConfiguration: it has to set what the other configurations set");
            }
        }
    }
    if (m_configurations[index] == configuration) {
        return;
    }
    const std::string label = m_configurations[index].name != configuration.name
                                  ? "Rename Configuration"
                                  : "Change Configuration";
    inOneStep(label, [&] {
        Edit edit{};
        edit.kind = Edit::Kind::ChangeConfiguration;
        edit.id = configuration.id;
        edit.configuration = m_configurations[index];
        edit.newConfiguration = configuration;
        record(std::move(edit), label);
        if (configuration.id == m_activeConfiguration) {
            takeConfiguration(configuration, label);
        }
    });
}

void Document::removeConfiguration(ObjectId id) {
    const std::size_t index = configurationIndex(m_configurations, id);
    if (index == notFound) {
        throw std::invalid_argument("removeConfiguration: the document has no such configuration");
    }
    const std::string label = "Delete Configuration";
    inOneStep(label, [&] {
        if (m_activeConfiguration == id) {
            Edit active{};
            active.kind = Edit::Kind::SetActiveConfiguration;
            active.id = id;
            active.oldActive = id;
            record(std::move(active), label);
        }
        Edit edit{};
        edit.kind = Edit::Kind::RemoveConfiguration;
        edit.id = id;
        edit.index = index;
        edit.configuration = m_configurations[index];
        record(std::move(edit), label);
    });
}

void Document::activateConfiguration(ObjectId id) {
    const Configuration* configuration = findConfiguration(id);
    if (configuration == nullptr) {
        throw std::invalid_argument(
            "activateConfiguration: the document has no such configuration");
    }
    const Configuration chosen = *configuration;
    const std::string label = "Switch to " + chosen.name;
    inOneStep(label, [&] {
        if (m_activeConfiguration != id) {
            Edit active{};
            active.kind = Edit::Kind::SetActiveConfiguration;
            active.id = id;
            active.oldActive = m_activeConfiguration;
            active.newActive = id;
            record(std::move(active), label);
        }
        takeConfiguration(chosen, label);
    });
}

void Document::takeConfiguration(const Configuration& configuration, const std::string& label) {
    // Built once, when all is set.
    ++m_suspended;
    try {
        for (const auto& [id, expression] : configuration.parameters) {
            const Parameter* parameter = findParameter(id);
            if (parameter == nullptr || parameter->expression == expression) {
                continue;
            }
            Edit edit{};
            edit.kind = Edit::Kind::ChangeParameter;
            edit.id = id;
            edit.parameter = *parameter;
            edit.newParameter = *parameter;
            edit.newParameter.expression = expression;
            record(std::move(edit), label);
        }
        for (const auto& [id, suppressed] : configuration.suppressed) {
            const Feature* feature = findFeature(id);
            if (feature == nullptr || feature->suppressed == suppressed) {
                continue;
            }
            Edit edit{};
            edit.kind = Edit::Kind::ChangeFeature;
            edit.id = id;
            edit.feature = *feature;
            edit.newFeature = *feature;
            edit.newFeature.suppressed = suppressed;
            record(std::move(edit), label);
        }
    } catch (...) {
        --m_suspended;
        throw;
    }
    --m_suspended;
    rebuild();
}

void Document::setParameterConfigured(ObjectId parameter, bool configured) {
    const Parameter* found = findParameter(parameter);
    if (found == nullptr) {
        throw std::invalid_argument("setParameterConfigured: there is no such parameter");
    }
    if (m_configurations.empty()) {
        throw std::invalid_argument("setParameterConfigured: there are no configurations");
    }
    const std::string label = (configured ? "Configure " : "Stop Configuring ") + found->name;
    const std::string expression = found->expression;
    inOneStep(label, [&] {
        for (const Configuration& configuration : m_configurations) {
            Configuration changed = configuration;
            if (configured) {
                changed.parameters.try_emplace(parameter, expression);
            } else {
                changed.parameters.erase(parameter);
            }
            if (changed == configuration) {
                continue;
            }
            Edit edit{};
            edit.kind = Edit::Kind::ChangeConfiguration;
            edit.id = configuration.id;
            edit.configuration = configuration;
            edit.newConfiguration = std::move(changed);
            record(std::move(edit), label);
        }
    });
}

void Document::setFeatureConfigured(ObjectId feature, bool configured) {
    const Feature* found = findFeature(feature);
    if (found == nullptr) {
        throw std::invalid_argument("setFeatureConfigured: there is no such feature");
    }
    if (m_configurations.empty()) {
        throw std::invalid_argument("setFeatureConfigured: there are no configurations");
    }
    const std::string label = (configured ? "Configure " : "Stop Configuring ") + found->name;
    const bool suppressed = found->suppressed;
    inOneStep(label, [&] {
        for (const Configuration& configuration : m_configurations) {
            Configuration changed = configuration;
            if (configured) {
                changed.suppressed.try_emplace(feature, suppressed);
            } else {
                changed.suppressed.erase(feature);
            }
            if (changed == configuration) {
                continue;
            }
            Edit edit{};
            edit.kind = Edit::Kind::ChangeConfiguration;
            edit.id = configuration.id;
            edit.configuration = configuration;
            edit.newConfiguration = std::move(changed);
            record(std::move(edit), label);
        }
    });
}

std::vector<Document::Edit> Document::configurationsFollowing(const Parameter& before,
                                                              const Parameter& after) const {
    std::vector<Edit> edits;
    for (const Configuration& configuration : m_configurations) {
        Configuration changed = configuration;
        if (before.name != after.name) {
            for (auto& [id, expression] : changed.parameters) {
                try {
                    const std::vector<std::string> names = core::namesIn(expression);
                    if (std::find(names.begin(), names.end(), before.name) != names.end()) {
                        expression = core::renamed(expression, before.name, after.name);
                    }
                } catch (const core::ExpressionError&) {
                    // Left as it is: it cannot be worked out either way.
                }
            }
        }
        if (configuration.id == m_activeConfiguration && sets(changed.parameters, after.id)) {
            changed.parameters[after.id] = after.expression;
        }
        if (changed == configuration) {
            continue;
        }
        Edit edit{};
        edit.kind = Edit::Kind::ChangeConfiguration;
        edit.id = configuration.id;
        edit.configuration = configuration;
        edit.newConfiguration = std::move(changed);
        edits.push_back(std::move(edit));
    }
    return edits;
}

std::vector<Document::Edit> Document::configurationsFollowing(ObjectId feature,
                                                              bool suppressed) const {
    const Configuration* active = findConfiguration(m_activeConfiguration);
    if (active == nullptr || !sets(active->suppressed, feature) ||
        active->suppressed.at(feature) == suppressed) {
        return {};
    }
    Edit edit{};
    edit.kind = Edit::Kind::ChangeConfiguration;
    edit.id = active->id;
    edit.configuration = *active;
    edit.newConfiguration = *active;
    edit.newConfiguration.suppressed[feature] = suppressed;
    std::vector<Edit> edits;
    edits.push_back(std::move(edit));
    return edits;
}

void Document::applyConfiguration(const Edit& edit, bool forward) {
    switch (edit.kind) {
    case Edit::Kind::AddConfiguration:
    case Edit::Kind::RemoveConfiguration:
        if ((edit.kind == Edit::Kind::AddConfiguration) == forward) {
            m_configurations.insert(
                m_configurations.begin() +
                    static_cast<std::ptrdiff_t>(std::min(edit.index, m_configurations.size())),
                edit.configuration);
        } else {
            m_configurations.erase(
                m_configurations.begin() +
                static_cast<std::ptrdiff_t>(configurationIndex(m_configurations, edit.id)));
        }
        break;
    case Edit::Kind::ChangeConfiguration:
        m_configurations[configurationIndex(m_configurations, edit.id)] =
            forward ? edit.newConfiguration : edit.configuration;
        break;
    case Edit::Kind::SetActiveConfiguration:
        m_activeConfiguration = forward ? edit.newActive : edit.oldActive;
        break;
    default:
        return;
    }
    notify(Change::Kind::ConfigurationsChanged, edit.id);
}

} // namespace lcad::document
