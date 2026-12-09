// SPDX-License-Identifier: GPL-3.0-or-later

// Groups in the timeline: runs of items shown together under one name. The parts of the Document
// that keep them.

#include <lcad/document/Document.h>

#include <algorithm>
#include <stdexcept>
#include <utility>

namespace lcad::document {

namespace {

constexpr std::size_t notFound = static_cast<std::size_t>(-1);

std::size_t groupIndex(const std::vector<TimelineGroup>& groups, ObjectId id) {
    for (std::size_t i = 0; i < groups.size(); ++i) {
        if (groups[i].id == id) {
            return i;
        }
    }
    return notFound;
}

std::size_t placeIn(const std::vector<ObjectId>& order, ObjectId item) {
    const auto found = std::find(order.begin(), order.end(), item);
    return found == order.end() ? notFound : static_cast<std::size_t>(found - order.begin());
}

void requireGroupName(const std::string& name, const char* function) {
    if (name.find_first_not_of(" \t\r\n") == std::string::npos) {
        throw std::invalid_argument(std::string(function) + ": it needs a name");
    }
}

// The items, in the order they come in `order`.
std::vector<ObjectId> inOrder(std::vector<ObjectId> items, const std::vector<ObjectId>& order) {
    std::sort(items.begin(), items.end(),
              [&order](ObjectId a, ObjectId b) { return placeIn(order, a) < placeIn(order, b); });
    return items;
}

} // namespace

const TimelineGroup* Document::findGroup(ObjectId id) const {
    const std::size_t index = groupIndex(m_groups, id);
    return index == notFound ? nullptr : &m_groups[index];
}

std::pair<std::size_t, std::size_t> Document::groupSpan(const TimelineGroup& group,
                                                        const std::vector<ObjectId>& order) const {
    std::size_t first = notFound;
    std::size_t last = notFound;
    for (const ObjectId item : group.items) {
        const std::size_t place = placeIn(order, item);
        if (place == notFound) {
            continue;
        }
        first = first == notFound ? place : std::min(first, place);
        last = last == notFound ? place : std::max(last, place);
    }
    return {first, last};
}

std::vector<ObjectId> Document::groupItems(ObjectId group) const {
    const TimelineGroup* found = findGroup(group);
    if (found == nullptr) {
        return {};
    }
    const auto [first, last] = groupSpan(*found, m_timeline);
    if (first == notFound) {
        return {};
    }
    return {m_timeline.begin() + static_cast<std::ptrdiff_t>(first),
            m_timeline.begin() + static_cast<std::ptrdiff_t>(last) + 1};
}

ObjectId Document::groupOf(ObjectId item) const {
    const std::size_t place = placeIn(m_timeline, item);
    if (place == notFound) {
        return {};
    }
    for (const TimelineGroup& group : m_groups) {
        const auto [first, last] = groupSpan(group, m_timeline);
        if (first != notFound && first <= place && place <= last) {
            return group.id;
        }
    }
    return {};
}

std::string Document::uniqueGroupName(std::string_view base) const {
    for (int number = 1;; ++number) {
        std::string name = std::string(base) + " " + std::to_string(number);
        if (std::none_of(m_groups.begin(), m_groups.end(),
                         [&name](const TimelineGroup& group) { return group.name == name; })) {
            return name;
        }
    }
}

ObjectId Document::groupInTimeline(const std::vector<ObjectId>& items, std::string name) {
    requireGroupName(name, "groupInTimeline");
    if (items.empty()) {
        throw std::invalid_argument("groupInTimeline: a group needs at least one item");
    }
    std::vector<std::size_t> places;
    for (const ObjectId item : items) {
        const std::size_t place = placeIn(m_timeline, item);
        if (place == notFound) {
            throw std::invalid_argument("groupInTimeline: " + std::to_string(item.value) +
                                        " is not in the timeline");
        }
        if (groupOf(item).isValid()) {
            throw std::invalid_argument("groupInTimeline: an item is in a group already");
        }
        places.push_back(place);
    }
    std::sort(places.begin(), places.end());
    places.erase(std::unique(places.begin(), places.end()), places.end());
    if (places.back() - places.front() + 1 != places.size()) {
        throw std::invalid_argument(
            "groupInTimeline: the items of a group have to follow one another");
    }
    TimelineGroup group;
    group.id = newId();
    group.name = std::move(name);
    for (const std::size_t place : places) {
        group.items.push_back(m_timeline[place]);
    }
    Edit edit{};
    edit.kind = Edit::Kind::AddGroup;
    edit.id = group.id;
    edit.index = m_groups.size();
    edit.group = std::move(group);
    record(std::move(edit), "Group");
    return m_groups.back().id;
}

void Document::renameGroup(ObjectId group, std::string name) {
    const std::size_t index = groupIndex(m_groups, group);
    if (index == notFound) {
        throw std::invalid_argument("renameGroup: the document has no such group");
    }
    requireGroupName(name, "renameGroup");
    if (m_groups[index].name == name) {
        return;
    }
    Edit edit{};
    edit.kind = Edit::Kind::ChangeGroup;
    edit.id = group;
    edit.group = m_groups[index];
    edit.newGroup = m_groups[index];
    edit.newGroup.name = std::move(name);
    record(std::move(edit), "Rename Group");
}

void Document::ungroup(ObjectId group) {
    const std::size_t index = groupIndex(m_groups, group);
    if (index == notFound) {
        throw std::invalid_argument("ungroup: the document has no such group");
    }
    Edit edit{};
    edit.kind = Edit::Kind::RemoveGroup;
    edit.id = group;
    edit.index = index;
    edit.group = m_groups[index];
    record(std::move(edit), "Ungroup");
}

std::vector<Document::Edit> Document::regrouped(ObjectId item, const std::vector<ObjectId>& order,
                                                std::optional<ObjectId> group) const {
    const std::size_t at = placeIn(order, item);
    const ObjectId own = groupOf(item);
    const ObjectId before = at > 0 ? groupOf(order[at - 1]) : ObjectId{};
    const ObjectId after = at + 1 < order.size() ? groupOf(order[at + 1]) : ObjectId{};
    const bool alone = own.isValid() && groupItems(own).size() == 1;
    ObjectId joins = own;
    if (group.has_value()) {
        // Where it is asked to go.
        if (group->isValid() && findGroup(*group) == nullptr) {
            throw std::invalid_argument("moveInTimeline: the document has no such group");
        }
        if (before.isValid() && before == after && *group != before) {
            throw std::invalid_argument("Between two items of a group, an item is in that group.");
        }
        if (group->isValid() && *group != before && *group != after && !(*group == own && alone)) {
            throw std::invalid_argument("An item can join only a group it is put next to.");
        }
        joins = *group;
    } else if (before.isValid() && before == after) {
        // Between two items of a group, it is in that group. Elsewhere, it leaves its own,
        // unless it stays next to the rest of it, or is all there is of it.
        joins = before;
    } else if (own.isValid() && own != before && own != after && !alone) {
        joins = {};
    }
    std::vector<Edit> edits;
    const auto changeTo = [&](ObjectId id, std::vector<ObjectId> items) {
        const std::size_t index = groupIndex(m_groups, id);
        Edit edit{};
        edit.id = id;
        edit.group = m_groups[index];
        if (items.empty()) {
            edit.kind = Edit::Kind::RemoveGroup;
            edit.index = index;
        } else {
            edit.kind = Edit::Kind::ChangeGroup;
            edit.newGroup = m_groups[index];
            edit.newGroup.items = inOrder(std::move(items), order);
            if (edit.newGroup == edit.group) {
                return;
            }
        }
        edits.push_back(std::move(edit));
    };
    // What each group holds is written out in full, so that where it begins and ends follows
    // the item, or no longer takes it in.
    if (own.isValid()) {
        std::vector<ObjectId> items = groupItems(own);
        if (joins != own) {
            std::erase(items, item);
        }
        changeTo(own, std::move(items));
    }
    if (joins.isValid() && joins != own) {
        std::vector<ObjectId> items = groupItems(joins);
        items.push_back(item);
        changeTo(joins, std::move(items));
    }
    return edits;
}

void Document::moveGroupInTimeline(ObjectId group, std::size_t index) {
    const TimelineGroup* found = findGroup(group);
    if (found == nullptr) {
        throw std::invalid_argument("moveGroupInTimeline: the document has no such group");
    }
    const auto [first, last] = groupSpan(*found, m_timeline);
    if (first == notFound) {
        throw std::invalid_argument("moveGroupInTimeline: the group has nothing in it");
    }
    index = std::min(index, m_timeline.size());
    if (index >= first && index <= last + 1) {
        return;
    }
    if (index > 0 && index < m_timeline.size()) {
        const ObjectId before = groupOf(m_timeline[index - 1]);
        if (before.isValid() && before == groupOf(m_timeline[index])) {
            throw std::invalid_argument("A group cannot go inside another.");
        }
    }
    const std::vector<ObjectId> block(m_timeline.begin() + static_cast<std::ptrdiff_t>(first),
                                      m_timeline.begin() + static_cast<std::ptrdiff_t>(last) + 1);
    const std::size_t count = block.size();
    std::vector<ObjectId> order = m_timeline;
    order.erase(order.begin() + static_cast<std::ptrdiff_t>(first),
                order.begin() + static_cast<std::ptrdiff_t>(last) + 1);
    const std::size_t at = index < first ? index : index - count;
    order.insert(order.begin() + static_cast<std::ptrdiff_t>(at), block.begin(), block.end());
    if (const std::string problem = orderProblem(order); !problem.empty()) {
        throw std::invalid_argument(problem);
    }
    // One item at a time, each to where it ends up: forwards, the last first, so that each
    // goes in front of the one moved before it.
    std::vector<Edit> moves;
    for (std::size_t k = 0; k < count; ++k) {
        const std::size_t i = index < first ? k : count - 1 - k;
        Edit edit{};
        edit.kind = Edit::Kind::MoveItem;
        edit.id = block[i];
        edit.place = first + i;
        edit.newPlace = at + i;
        moves.push_back(std::move(edit));
    }
    // The group holds what it held, wherever that now is.
    Edit change{};
    change.kind = Edit::Kind::ChangeGroup;
    change.id = group;
    change.group = *found;
    change.newGroup = *found;
    change.newGroup.items = block;
    const std::string label = "Move Group";
    inOneStep(label, [&] {
        ++m_suspended;
        try {
            for (Edit& move : moves) {
                record(std::move(move), label);
            }
            if (change.newGroup != change.group) {
                record(std::move(change), label);
            }
        } catch (...) {
            --m_suspended;
            throw;
        }
        --m_suspended;
        rebuild();
    });
}

void Document::applyGroup(const Edit& edit, bool forward) {
    const bool adds = (edit.kind == Edit::Kind::AddGroup) == forward;
    switch (edit.kind) {
    case Edit::Kind::AddGroup:
    case Edit::Kind::RemoveGroup:
        if (adds) {
            m_groups.insert(m_groups.begin() +
                                static_cast<std::ptrdiff_t>(std::min(edit.index, m_groups.size())),
                            edit.group);
        } else {
            m_groups.erase(m_groups.begin() +
                           static_cast<std::ptrdiff_t>(groupIndex(m_groups, edit.id)));
        }
        notify(Change::Kind::TimelineChanged);
        break;
    case Edit::Kind::ChangeGroup:
        m_groups[groupIndex(m_groups, edit.id)] = forward ? edit.newGroup : edit.group;
        notify(Change::Kind::TimelineChanged);
        break;
    default:
        break;
    }
}

} // namespace lcad::document
