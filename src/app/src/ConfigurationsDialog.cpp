// SPDX-License-Identifier: GPL-3.0-or-later

#include <lcad/app/ConfigurationsDialog.h>

#include <QAction>
#include <QDialogButtonBox>
#include <QHeaderView>
#include <QLabel>
#include <QMenu>
#include <QPushButton>
#include <QSignalBlocker>
#include <QTableWidget>
#include <QVBoxLayout>

#include <stdexcept>

namespace lcad::app {

namespace {

constexpr int idRole = Qt::UserRole;

} // namespace

ConfigurationsDialog::ConfigurationsDialog(QWidget* parent)
    : QDialog(parent), m_table(new QTableWidget(0, 1, this)), m_configure(new QMenu(this)),
      m_message(new QLabel(this)) {
    setObjectName(QStringLiteral("configurationsDialog"));
    setWindowTitle(tr("Configurations"));
    resize(680, 320);
    auto* layout = new QVBoxLayout(this);
    auto* hint = new QLabel(
        tr("Each row is a variant of the design. Choose under Configure which parameters and "
           "features the variants set, and type each variant's values; a feature is checked "
           "where it is applied. The marked row is the one the model is in: double-click a "
           "row's mark, or click Activate, to switch."),
        this);
    hint->setObjectName(QStringLiteral("secondary"));
    hint->setWordWrap(true);
    layout->addWidget(hint);

    m_table->setObjectName(QStringLiteral("configurationTable"));
    m_table->horizontalHeader()->setStretchLastSection(true);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setColumnWidth(0, 160);
    connect(m_table, &QTableWidget::itemChanged, this, &ConfigurationsDialog::onItemChanged);
    connect(m_table->verticalHeader(), &QHeaderView::sectionDoubleClicked, this, [this](int row) {
        m_table->selectRow(row);
        activateSelected();
    });
    layout->addWidget(m_table, 1);

    m_message->setObjectName(QStringLiteral("errorText"));
    m_message->setWordWrap(true);
    m_message->hide();
    layout->addWidget(m_message);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    auto* add = buttons->addButton(tr("&Add"), QDialogButtonBox::ActionRole);
    add->setObjectName(QStringLiteral("addConfiguration"));
    auto* remove = buttons->addButton(tr("&Delete"), QDialogButtonBox::ActionRole);
    remove->setObjectName(QStringLiteral("deleteConfiguration"));
    auto* activate = buttons->addButton(tr("Ac&tivate"), QDialogButtonBox::ActionRole);
    activate->setObjectName(QStringLiteral("activateConfiguration"));
    auto* configure = buttons->addButton(tr("&Configure"), QDialogButtonBox::ActionRole);
    configure->setObjectName(QStringLiteral("configureButton"));
    configure->setMenu(m_configure);
    m_configure->setObjectName(QStringLiteral("configureMenu"));
    connect(m_configure, &QMenu::aboutToShow, this, &ConfigurationsDialog::fillConfigureMenu);
    connect(add, &QPushButton::clicked, this, &ConfigurationsDialog::addConfiguration);
    connect(remove, &QPushButton::clicked, this, &ConfigurationsDialog::removeSelected);
    connect(activate, &QPushButton::clicked, this, &ConfigurationsDialog::activateSelected);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::close);
    layout->addWidget(buttons);
}

ConfigurationsDialog::~ConfigurationsDialog() {
    setDocument(nullptr);
}

void ConfigurationsDialog::setDocument(document::Document* document) {
    if (m_document != nullptr) {
        m_document->removeListener(m_listener);
        m_listener = 0;
    }
    m_document = document;
    if (m_document != nullptr) {
        m_listener = m_document->addListener([this](const document::Change& change) {
            using Kind = document::Change::Kind;
            if (change.kind != Kind::ConfigurationsChanged &&
                change.kind != Kind::ParametersChanged && change.kind != Kind::TimelineChanged &&
                change.kind != Kind::HistoryChanged) {
                return;
            }
            // Later: the table may be the one making the change.
            if (!m_refreshQueued) {
                m_refreshQueued = true;
                QMetaObject::invokeMethod(
                    this,
                    [this] {
                        m_refreshQueued = false;
                        refresh();
                    },
                    Qt::QueuedConnection);
            }
        });
    }
    refresh();
}

QString ConfigurationsDialog::message() const {
    return m_message->isVisible() ? m_message->text() : QString();
}

void ConfigurationsDialog::refresh() {
    const QSignalBlocker blocker(m_table);
    m_filling = true;
    const int current = m_table->currentRow();
    m_table->setRowCount(0);
    m_columns.clear();
    QStringList headers{tr("Name")};
    if (m_document != nullptr) {
        for (const document::ObjectId id : m_document->configuredParameters()) {
            m_columns.emplace_back(id, true);
            headers << QString::fromStdString(m_document->findParameter(id)->name);
        }
        for (const document::ObjectId id : m_document->configuredFeatures()) {
            m_columns.emplace_back(id, false);
            headers << QString::fromStdString(m_document->findFeature(id)->name);
        }
    }
    m_table->setColumnCount(static_cast<int>(headers.size()));
    m_table->setHorizontalHeaderLabels(headers);
    for (int column = 1; column < m_table->columnCount(); ++column) {
        const bool parameter = m_columns[static_cast<std::size_t>(column - 1)].second;
        m_table->horizontalHeaderItem(column)->setToolTip(
            parameter ? tr("The expression this parameter takes in each configuration.")
                      : tr("Checked where this feature is applied, unchecked where it is "
                           "suppressed."));
    }
    if (m_document != nullptr) {
        const auto& configurations = m_document->configurations();
        m_table->setRowCount(static_cast<int>(configurations.size()));
        QStringList marks;
        for (int row = 0; row < static_cast<int>(configurations.size()); ++row) {
            const document::Configuration& configuration =
                configurations[static_cast<std::size_t>(row)];
            const bool active = configuration.id == m_document->activeConfiguration();
            marks << (active ? QStringLiteral("●") : QString());
            auto* name = new QTableWidgetItem(QString::fromStdString(configuration.name));
            name->setData(idRole, QVariant::fromValue<qulonglong>(configuration.id.value));
            QFont font = name->font();
            font.setBold(active);
            name->setFont(font);
            if (active) {
                name->setToolTip(tr("The model is in this configuration."));
            }
            m_table->setItem(row, 0, name);
            for (std::size_t c = 0; c < m_columns.size(); ++c) {
                const auto [id, parameter] = m_columns[c];
                auto* cell = new QTableWidgetItem;
                if (parameter) {
                    const auto found = configuration.parameters.find(id);
                    cell->setText(found == configuration.parameters.end()
                                      ? QString()
                                      : QString::fromStdString(found->second));
                } else {
                    const auto found = configuration.suppressed.find(id);
                    cell->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable |
                                   Qt::ItemIsUserCheckable);
                    cell->setCheckState(found != configuration.suppressed.end() && found->second
                                            ? Qt::Unchecked
                                            : Qt::Checked);
                }
                m_table->setItem(row, static_cast<int>(c) + 1, cell);
            }
        }
        m_table->setVerticalHeaderLabels(marks);
    }
    if (current >= 0 && current < m_table->rowCount()) {
        m_table->setCurrentCell(current, 0);
    }
    fillConfigureMenu();
    m_filling = false;
}

void ConfigurationsDialog::fillConfigureMenu() {
    m_configure->clear();
    if (m_document == nullptr) {
        return;
    }
    const std::vector<document::ObjectId> parameters = m_document->configuredParameters();
    const std::vector<document::ObjectId> features = m_document->configuredFeatures();
    m_configure->addSection(tr("Parameters"));
    if (m_document->parameters().empty()) {
        m_configure->addAction(tr("No parameters yet"))->setEnabled(false);
    }
    for (const document::Parameter& parameter : m_document->parameters()) {
        QAction* action = m_configure->addAction(QString::fromStdString(parameter.name));
        action->setCheckable(true);
        action->setChecked(std::find(parameters.begin(), parameters.end(), parameter.id) !=
                           parameters.end());
        const document::ObjectId id = parameter.id;
        connect(action, &QAction::toggled, this,
                [this, id](bool checked) { configure(id, true, checked); });
    }
    m_configure->addSection(tr("Features"));
    for (const document::ObjectId item : m_document->timeline()) {
        const document::Feature* feature = m_document->findFeature(item);
        if (feature == nullptr) {
            continue;
        }
        QAction* action = m_configure->addAction(QString::fromStdString(feature->name));
        action->setCheckable(true);
        action->setChecked(std::find(features.begin(), features.end(), feature->id) !=
                           features.end());
        const document::ObjectId id = feature->id;
        connect(action, &QAction::toggled, this,
                [this, id](bool checked) { configure(id, false, checked); });
    }
}

void ConfigurationsDialog::configure(document::ObjectId id, bool parameter, bool configured) {
    if (m_document == nullptr) {
        return;
    }
    try {
        // With none yet, the first one is made to set it in.
        document::Transaction transaction(*m_document,
                                          configured ? "Configure" : "Stop Configuring");
        if (m_document->configurations().empty()) {
            if (!configured) {
                return;
            }
            m_document->addConfiguration(
                m_document->uniqueConfigurationName(tr("Configuration").toStdString()));
        }
        if (parameter) {
            m_document->setParameterConfigured(id, configured);
        } else {
            m_document->setFeatureConfigured(id, configured);
        }
        transaction.commit();
        m_message->hide();
    } catch (const std::invalid_argument& refused) {
        m_message->setText(QString::fromUtf8(refused.what()));
        m_message->show();
    }
    QMetaObject::invokeMethod(this, &ConfigurationsDialog::refresh, Qt::QueuedConnection);
}

void ConfigurationsDialog::addConfiguration() {
    if (m_document == nullptr) {
        return;
    }
    m_document->addConfiguration(
        m_document->uniqueConfigurationName(tr("Configuration").toStdString()));
    refresh();
    const int row = m_table->rowCount() - 1;
    m_table->setCurrentCell(row, 0);
    m_table->editItem(m_table->item(row, 0));
}

void ConfigurationsDialog::removeSelected() {
    if (m_document == nullptr) {
        return;
    }
    std::vector<document::ObjectId> ids;
    for (const QModelIndex& index : m_table->selectionModel()->selectedRows()) {
        ids.push_back(
            document::ObjectId{m_table->item(index.row(), 0)->data(idRole).toULongLong()});
    }
    if (ids.empty() && m_table->currentRow() >= 0) {
        ids.push_back(document::ObjectId{
            m_table->item(m_table->currentRow(), 0)->data(idRole).toULongLong()});
    }
    if (ids.empty()) {
        return;
    }
    document::Transaction transaction(*m_document, ids.size() == 1 ? "Delete Configuration"
                                                                   : "Delete Configurations");
    for (const document::ObjectId id : ids) {
        m_document->removeConfiguration(id);
    }
    transaction.commit();
    refresh();
}

void ConfigurationsDialog::activateSelected() {
    if (m_document == nullptr || m_table->currentRow() < 0) {
        return;
    }
    const document::ObjectId id{
        m_table->item(m_table->currentRow(), 0)->data(idRole).toULongLong()};
    m_document->activateConfiguration(id);
    refresh();
}

void ConfigurationsDialog::onItemChanged(QTableWidgetItem* item) {
    if (m_filling || m_document == nullptr) {
        return;
    }
    const QTableWidgetItem* name = m_table->item(item->row(), 0);
    if (name == nullptr) {
        return;
    }
    const document::Configuration* found =
        m_document->findConfiguration(document::ObjectId{name->data(idRole).toULongLong()});
    if (found == nullptr) {
        return;
    }
    document::Configuration changed = *found;
    if (item->column() == 0) {
        changed.name = item->text().trimmed().toStdString();
    } else {
        const auto [id, parameter] = m_columns[static_cast<std::size_t>(item->column() - 1)];
        if (parameter) {
            changed.parameters[id] = item->text().trimmed().toStdString();
        } else {
            changed.suppressed[id] = item->checkState() != Qt::Checked;
        }
    }
    try {
        m_document->changeConfiguration(changed);
        m_message->hide();
    } catch (const std::invalid_argument& refused) {
        QString why = QString::fromUtf8(refused.what());
        why = why.mid(why.indexOf(QLatin1String(": ")) + 2);
        m_message->setText(why.left(1).toUpper() + why.mid(1));
        m_message->show();
    }
    QMetaObject::invokeMethod(this, &ConfigurationsDialog::refresh, Qt::QueuedConnection);
}

} // namespace lcad::app
