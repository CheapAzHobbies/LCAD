// SPDX-License-Identifier: GPL-3.0-or-later

#include <lcad/app/TimelinePanel.h>

#include <lcad/app/FeaturePanel.h>
#include <lcad/app/Icons.h>
#include <lcad/app/Theme.h>

#include <QApplication>
#include <QContextMenuEvent>
#include <QHBoxLayout>
#include <QHelpEvent>
#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QScrollArea>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QToolButton>
#include <QToolTip>

#include <algorithm>
#include <stdexcept>

namespace lcad::app {

namespace {

using document::FeatureKind;
using document::ItemKind;

// The room around and between the entries.
constexpr int margin = 10;
constexpr int gap = 10;

} // namespace

// ---------------------------------------------------------------------------------------------
// TimelinePanel

TimelinePanel::TimelinePanel(QWidget* parent)
    : QWidget(parent), m_scroll(new QScrollArea(this)), m_strip(new TimelineStrip),
      m_compact(new QToolButton(this)) {
    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 4, 0);
    layout->setSpacing(4);

    auto* label = new QLabel(tr("Timeline").toUpper(), this);
    label->setObjectName(QStringLiteral("groupLabel"));
    QFont font = label->font();
    font.setPointSizeF(font.pointSizeF() * Theme::instance().tokens().secondaryScale);
    label->setFont(font);
    label->setContentsMargins(8, 0, 0, 0);
    layout->addWidget(label);

    m_scroll->setObjectName(QStringLiteral("timelineScroll"));
    m_scroll->setWidget(m_strip);
    m_scroll->setWidgetResizable(true);
    m_scroll->setFrameShape(QFrame::NoFrame);
    m_scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    layout->addWidget(m_scroll, 1);

    m_compact->setObjectName(QStringLiteral("timelineCompact"));
    m_compact->setCheckable(true);
    m_compact->setAutoRaise(true);
    m_compact->setText(tr("Compact"));
    m_compact->setToolTip(tr("Draw the timeline smaller, to leave more room to the 3D view."));
    connect(m_compact, &QToolButton::toggled, this, &TimelinePanel::setCompact);
    layout->addWidget(m_compact);

    connect(m_strip, &TimelineStrip::itemSelected, this, &TimelinePanel::itemSelected);
    connect(m_strip, &TimelineStrip::itemActivated, this, &TimelinePanel::itemActivated);
    connect(m_strip, &TimelineStrip::contextMenuRequested, this,
            &TimelinePanel::contextMenuRequested);
    connect(m_strip, &TimelineStrip::groupMenuRequested, this, &TimelinePanel::groupMenuRequested);
    connect(m_strip, &TimelineStrip::message, this, &TimelinePanel::message);
}

TimelinePanel::~TimelinePanel() = default;

void TimelinePanel::setDocument(document::Document* document) {
    m_strip->setDocument(document);
}

document::ObjectId TimelinePanel::selectedItem() const {
    return m_strip->selected();
}

void TimelinePanel::setSelectedItem(document::ObjectId item) {
    m_strip->setSelected(item);
    if (item.isValid()) {
        const QRect rect = m_strip->itemRect(item);
        if (!rect.isEmpty()) {
            m_scroll->ensureVisible(rect.center().x(), rect.center().y(), rect.width(), 0);
        }
    }
}

void TimelinePanel::setActiveItem(document::ObjectId item) {
    m_strip->setActive(item);
}

void TimelinePanel::setCompact(bool compact) {
    m_strip->setCompact(compact);
    const QSignalBlocker blocker(m_compact);
    m_compact->setChecked(compact);
}

bool TimelinePanel::isCompact() const {
    return m_strip->isCompact();
}

QRect TimelinePanel::itemRect(document::ObjectId item) const {
    const QRect rect = m_strip->itemRect(item);
    return rect.isEmpty() ? rect : QRect(m_strip->mapTo(this, rect.topLeft()), rect.size());
}

QRect TimelinePanel::markerRect() const {
    const QRect rect = m_strip->markerRect();
    return QRect(m_strip->mapTo(this, rect.topLeft()), rect.size());
}

QString TimelinePanel::describe(document::ObjectId item) const {
    return m_strip->describe(item);
}

std::vector<document::ObjectId> TimelinePanel::selectedRange() const {
    return m_strip->selectedRange();
}

void TimelinePanel::setGroupCollapsed(document::ObjectId group, bool collapsed) {
    m_strip->setGroupCollapsed(group, collapsed);
}

bool TimelinePanel::isGroupCollapsed(document::ObjectId group) const {
    return m_strip->isGroupCollapsed(group);
}

QRect TimelinePanel::groupRect(document::ObjectId group) const {
    const QRect rect = m_strip->groupRect(group);
    return rect.isEmpty() ? rect : QRect(m_strip->mapTo(this, rect.topLeft()), rect.size());
}

// ---------------------------------------------------------------------------------------------
// TimelineStrip

TimelineStrip::TimelineStrip(QWidget* parent) : QWidget(parent) {
    setObjectName(QStringLiteral("timeline"));
    setFocusPolicy(Qt::ClickFocus);
    setMouseTracking(true);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
}

TimelineStrip::~TimelineStrip() {
    setDocument(nullptr);
}

void TimelineStrip::setDocument(document::Document* document) {
    if (m_document != nullptr) {
        m_document->removeListener(m_listener);
        m_listener = 0;
    }
    m_document = document;
    m_selected = {};
    m_active = {};
    if (m_document != nullptr) {
        m_listener = m_document->addListener(
            [this](const document::Change& change) { onDocumentChanged(change); });
    }
    updateGeometry();
    setMinimumWidth(sizeHint().width());
    update();
}

void TimelineStrip::onDocumentChanged(const document::Change& change) {
    using Kind = document::Change::Kind;
    if (change.kind == Kind::BodyGeometryChanged || change.kind == Kind::BodyVisibilityChanged ||
        change.kind == Kind::SketchVisibilityChanged ||
        change.kind == Kind::SketchGeometryChanged) {
        return;
    }
    const auto& timeline = m_document->timeline();
    const auto gone = [&timeline](document::ObjectId item) {
        return std::find(timeline.begin(), timeline.end(), item) == timeline.end();
    };
    if (m_selected.isValid() && gone(m_selected)) {
        m_selected = {};
    }
    std::erase_if(m_range, gone);
    relayout();
}

void TimelineStrip::relayout() {
    setMinimumWidth(sizeHint().width());
    updateGeometry();
    update();
}

void TimelineStrip::setSelected(document::ObjectId item) {
    m_anchor = item;
    m_range.clear();
    if (item != m_selected) {
        m_selected = item;
        update();
    }
}

void TimelineStrip::select(document::ObjectId item, bool extend) {
    // With Shift, the entries from the anchor to this one, to be grouped.
    m_range.clear();
    if (extend && m_anchor.isValid() && item.isValid() && m_document != nullptr) {
        const auto& timeline = m_document->timeline();
        const auto from = std::find(timeline.begin(), timeline.end(), m_anchor);
        const auto to = std::find(timeline.begin(), timeline.end(), item);
        if (from != timeline.end() && to != timeline.end()) {
            m_range.assign(std::min(from, to), std::max(from, to) + 1);
        }
    } else {
        m_anchor = item;
    }
    // Told also when the entry was selected already: a click on it is meant to show what it
    // stands for, which may have been selected elsewhere since.
    m_selected = item;
    update();
    emit itemSelected(item);
}

std::vector<document::ObjectId> TimelineStrip::selectedRange() const {
    if (!m_range.empty()) {
        return m_range;
    }
    if (m_selected.isValid()) {
        return {m_selected};
    }
    return {};
}

void TimelineStrip::setActive(document::ObjectId item) {
    if (item != m_active) {
        m_active = item;
        update();
    }
}

void TimelineStrip::setCompact(bool compact) {
    if (compact != m_compact) {
        m_compact = compact;
        relayout();
    }
}

void TimelineStrip::setGroupCollapsed(document::ObjectId group, bool collapsed) {
    if (collapsed == m_collapsed.contains(group)) {
        return;
    }
    if (collapsed) {
        m_collapsed.insert(group);
    } else {
        m_collapsed.erase(group);
    }
    relayout();
}

bool TimelineStrip::isGroupCollapsed(document::ObjectId group) const {
    return m_collapsed.contains(group);
}

int TimelineStrip::itemSize() const {
    return m_compact ? 20 : 28;
}

int TimelineStrip::pitch() const {
    return itemSize() + gap;
}

int TimelineStrip::left() const {
    return margin;
}

QSize TimelineStrip::sizeHint() const {
    const std::size_t count = layoutSlots().size();
    return {2 * margin + static_cast<int>(count) * pitch(), itemSize() + 12};
}

std::vector<TimelineStrip::Slot> TimelineStrip::layoutSlots() const {
    std::vector<Slot> result;
    if (m_document == nullptr) {
        return result;
    }
    const auto& timeline = m_document->timeline();
    // The group of each entry, and where each group ends.
    std::vector<document::ObjectId> groupAt(timeline.size());
    std::vector<std::size_t> lastAt(timeline.size(), 0);
    for (const document::TimelineGroup& group : m_document->timelineGroups()) {
        const std::vector<document::ObjectId> items = m_document->groupItems(group.id);
        if (items.empty()) {
            continue;
        }
        const auto first = static_cast<std::size_t>(
            std::find(timeline.begin(), timeline.end(), items.front()) - timeline.begin());
        for (std::size_t i = first; i < first + items.size(); ++i) {
            groupAt[i] = group.id;
            lastAt[i] = first + items.size() - 1;
        }
    }
    int x = left();
    for (std::size_t i = 0; i < timeline.size(); ++i) {
        const document::ObjectId group = groupAt[i];
        if (group.isValid() && (i == 0 || groupAt[i - 1] != group)) {
            result.push_back(Slot{{}, group, i, lastAt[i], x});
            x += pitch();
            if (m_collapsed.contains(group)) {
                i = lastAt[i];
                continue;
            }
        }
        result.push_back(Slot{timeline[i], group, i, i, x});
        x += pitch();
    }
    return result;
}

QRect TimelineStrip::slotRect(const Slot& slot) const {
    return {slot.x, (height() - itemSize()) / 2, itemSize(), itemSize()};
}

QRect TimelineStrip::itemRect(document::ObjectId item) const {
    for (const Slot& slot : layoutSlots()) {
        if (slot.item.isValid() && slot.item == item) {
            return slotRect(slot);
        }
    }
    return {};
}

QRect TimelineStrip::groupRect(document::ObjectId group) const {
    for (const Slot& slot : layoutSlots()) {
        if (!slot.item.isValid() && slot.group == group) {
            return slotRect(slot);
        }
    }
    return {};
}

std::vector<TimelineStrip::Gap> TimelineStrip::gaps() const {
    const std::vector<Slot> all = layoutSlots();
    const std::size_t count = m_document != nullptr ? m_document->timeline().size() : 0;
    std::vector<Gap> result;
    for (std::size_t s = 0; s <= all.size(); ++s) {
        Gap entry;
        const bool atEnd = s == all.size();
        entry.x = (atEnd ? left() + static_cast<int>(all.size()) * pitch() : all[s].x) - gap / 2;
        entry.index = atEnd ? count : all[s].index;
        if (s > 0) {
            // Just after an open group's folder is inside it; after a folded one, past it.
            const Slot& before = all[s - 1];
            if (before.item.isValid() || !m_collapsed.contains(before.group)) {
                entry.leftGroup = before.group;
            }
        }
        if (!atEnd && all[s].item.isValid()) {
            entry.rightGroup = all[s].group;
        }
        result.push_back(entry);
    }
    return result;
}

TimelineStrip::Gap TimelineStrip::gapNear(int x) const {
    const std::vector<Gap> all = gaps();
    Gap nearest = all.front();
    for (const Gap& candidate : all) {
        if (std::abs(candidate.x - x) < std::abs(nearest.x - x)) {
            nearest = candidate;
        }
    }
    return nearest;
}

int TimelineStrip::markerX(std::size_t marker) const {
    for (const Slot& slot : layoutSlots()) {
        if (slot.index == marker) {
            // Before the entry, or before the folder of the group it begins.
            return slot.x - gap / 2;
        }
        if (!slot.item.isValid() && m_collapsed.contains(slot.group) && slot.index < marker &&
            marker <= slot.last) {
            // Inside a folded group: through its folder.
            return slot.x + itemSize() / 2;
        }
    }
    return gaps().back().x;
}

QRect TimelineStrip::markerRect() const {
    const std::size_t marker = m_document != nullptr ? m_document->historyMarker() : 0;
    return {markerX(marker) - 5, 0, 10, height()};
}

std::optional<TimelineStrip::Slot> TimelineStrip::slotAt(const QPoint& position) const {
    for (const Slot& slot : layoutSlots()) {
        if (slotRect(slot).adjusted(-2, -2, 2, 2).contains(position)) {
            return slot;
        }
    }
    return std::nullopt;
}

QString TimelineStrip::iconName(document::ObjectId item) const {
    switch (m_document->kindOf(item)) {
    case ItemKind::Body:
        return QStringLiteral("box");
    case ItemKind::Sketch:
        return QStringLiteral("sketch");
    case ItemKind::Feature:
        switch (m_document->findFeature(item)->kind) {
        case FeatureKind::Pull:
            return QStringLiteral("pull");
        case FeatureKind::Revolve:
            return QStringLiteral("revolve");
        case FeatureKind::Fillet:
            return QStringLiteral("fillet");
        case FeatureKind::Chamfer:
            return QStringLiteral("chamfer");
        case FeatureKind::Shell:
            return QStringLiteral("shell");
        case FeatureKind::Mirror:
            return QStringLiteral("mirror");
        case FeatureKind::RectangularPattern:
            return QStringLiteral("pattern-rectangular");
        case FeatureKind::CircularPattern:
            return QStringLiteral("pattern-circular");
        case FeatureKind::PathPattern:
            return QStringLiteral("pattern-path");
        case FeatureKind::Rib:
            return QStringLiteral("rib");
        case FeatureKind::SurfaceLoft:
            return QStringLiteral("surface-loft");
        case FeatureKind::SurfaceSweep:
            return QStringLiteral("surface-sweep");
        case FeatureKind::SplitFace:
            return QStringLiteral("split-face");
        case FeatureKind::ReplaceFace:
            return QStringLiteral("replace-face");
        case FeatureKind::ExtendSurface:
            return QStringLiteral("extend-surface");
        case FeatureKind::FillSurface:
            return QStringLiteral("fill-surface");
        case FeatureKind::TrimSurface:
            return QStringLiteral("trim-surface");
        case FeatureKind::Plane:
            return QStringLiteral("plane");
        case FeatureKind::Hole:
            return QStringLiteral("hole");
        case FeatureKind::Axis:
            return QStringLiteral("axis");
        case FeatureKind::Point:
            return QStringLiteral("construction-point");
        case FeatureKind::Web:
            return QStringLiteral("web");
        case FeatureKind::OffsetFace:
            return QStringLiteral("offset-face");
        case FeatureKind::MoveFace:
            return QStringLiteral("move-face");
        case FeatureKind::DeleteFace:
            return QStringLiteral("delete-face");
        case FeatureKind::Repair:
            return QStringLiteral("repair");
        case FeatureKind::Loft:
            return QStringLiteral("loft");
        case FeatureKind::Sweep:
            return QStringLiteral("sweep");
        case FeatureKind::Draft:
            return QStringLiteral("draft");
        case FeatureKind::SplitBody:
            return QStringLiteral("split");
        case FeatureKind::Combine:
            return QStringLiteral("combine");
        case FeatureKind::MoveBody:
            return QStringLiteral("move-body");
        case FeatureKind::Pipe:
            return QStringLiteral("pipe");
        case FeatureKind::Coil:
            return QStringLiteral("coil");
        case FeatureKind::Thread:
            return QStringLiteral("thread");
        case FeatureKind::SurfacePull:
            return QStringLiteral("surface-pull");
        case FeatureKind::Patch:
            return QStringLiteral("patch");
        case FeatureKind::Stitch:
            return QStringLiteral("stitch");
        case FeatureKind::Thicken:
            return QStringLiteral("thicken");
        case FeatureKind::OffsetSurface:
            return QStringLiteral("offset-face");
        case FeatureKind::SurfaceRevolve:
            return QStringLiteral("revolve");
        case FeatureKind::Text:
            return QStringLiteral("text");
        case FeatureKind::FlatPattern:
            return QStringLiteral("flat-pattern");
        case FeatureKind::EdgeFlange:
            return QStringLiteral("edge-flange");
        }
    }
    return QStringLiteral("box");
}

QString TimelineStrip::describe(document::ObjectId item) const {
    if (m_document == nullptr) {
        return {};
    }
    QStringList lines;
    ItemKind kind = ItemKind::Body;
    try {
        kind = m_document->kindOf(item);
    } catch (const std::invalid_argument&) {
        return {};
    }
    const auto name = [](const std::string& text) { return QString::fromStdString(text); };
    // What uses an item: the features that take a sketch's outlines or work on a body.
    const auto usedBy = [this, &name](document::ObjectId id) {
        QStringList users;
        for (const document::Feature& feature : m_document->features()) {
            const bool makes =
                (feature.operation == document::Operation::NewBody &&
                 (feature.kind == FeatureKind::Pull || feature.kind == FeatureKind::Revolve ||
                  feature.kind == FeatureKind::Loft || feature.kind == FeatureKind::Sweep ||
                  feature.kind == FeatureKind::Pipe || feature.kind == FeatureKind::Coil ||
                  feature.kind == FeatureKind::Text)) ||
                feature.kind == FeatureKind::SurfacePull || feature.kind == FeatureKind::Patch ||
                feature.kind == FeatureKind::OffsetSurface ||
                feature.kind == FeatureKind::SurfaceRevolve ||
                feature.kind == FeatureKind::FlatPattern;
            const bool copiesIt = std::find(feature.sources.begin(), feature.sources.end(), id) !=
                                  feature.sources.end();
            const std::vector<document::ObjectId> sketches = document::sketchesOf(feature);
            const bool fromIt = std::find(sketches.begin(), sketches.end(), id) != sketches.end();
            if (feature.id != id && (fromIt || (feature.body == id && !makes) || copiesIt)) {
                users.append(name(feature.name));
            }
        }
        return users;
    };
    switch (kind) {
    case ItemKind::Body: {
        const document::Body* body = m_document->findBody(item);
        lines.append(tr("%1 · Body").arg(name(body->name)));
        lines.append(tr("Put into the document as it is."));
        if (const QStringList users = usedBy(item); !users.isEmpty()) {
            lines.append(tr("Changed by %1").arg(users.join(QStringLiteral(", "))));
        }
        break;
    }
    case ItemKind::Sketch: {
        const document::SketchItem* sketch = m_document->findSketch(item);
        lines.append(tr("%1 · Sketch").arg(name(sketch->name)));
        if (const document::Feature* plane = m_document->findFeature(sketch->attachedTo)) {
            lines.append(tr("Drawn on %1, and follows it").arg(name(plane->name)));
        } else if (const document::Body* body = m_document->findBody(sketch->attachedTo)) {
            lines.append(tr("Drawn on a face of %1, and follows it").arg(name(body->name)));
        }
        if (const std::string error = m_document->featureError(item); !error.empty()) {
            lines.append(tr("Cannot follow: %1").arg(name(error)));
        }
        if (const QStringList users = usedBy(item); !users.isEmpty()) {
            lines.append(tr("Used by %1").arg(users.join(QStringLiteral(", "))));
        }
        break;
    }
    case ItemKind::Feature: {
        const document::Feature* feature = m_document->findFeature(item);
        lines.append(tr("%1 · %2").arg(name(feature->name), featureKindName(feature->kind)));
        QStringList from;
        for (const document::ObjectId id : document::sketchesOf(*feature)) {
            if (const document::SketchItem* sketch = m_document->findSketch(id)) {
                from.append(name(sketch->name));
            }
        }
        if (!from.isEmpty()) {
            lines.append(tr("Made from %1").arg(from.join(QStringLiteral(", "))));
        }
        QStringList copied;
        for (const document::ObjectId source : feature->sources) {
            if (const document::Feature* original = m_document->findFeature(source)) {
                copied.append(name(original->name));
            }
        }
        if (!copied.isEmpty()) {
            lines.append(tr("Copies %1").arg(copied.join(QStringLiteral(", "))));
        }
        if (const document::Body* body = m_document->findBody(feature->body)) {
            const bool makes =
                feature->operation == document::Operation::NewBody &&
                ((feature->kind == FeatureKind::Pull || feature->kind == FeatureKind::Revolve ||
                  feature->kind == FeatureKind::Loft || feature->kind == FeatureKind::Sweep ||
                  feature->kind == FeatureKind::Pipe || feature->kind == FeatureKind::Coil ||
                  feature->kind == FeatureKind::Text) ||
                 (feature->kind == FeatureKind::MoveBody && feature->copy) ||
                 feature->kind == FeatureKind::SurfacePull || feature->kind == FeatureKind::Patch ||
                 feature->kind == FeatureKind::OffsetSurface ||
                 feature->kind == FeatureKind::SurfaceRevolve ||
                 feature->kind == FeatureKind::FlatPattern);
            lines.append(makes ? tr("Makes %1").arg(name(body->name))
                               : tr("Works on %1").arg(name(body->name)));
            if (makes) {
                if (const QStringList users = usedBy(body->id); !users.isEmpty()) {
                    lines.append(tr("Then changed by %1").arg(users.join(QStringLiteral(", "))));
                }
            }
        }
        if (feature->suppressed) {
            lines.append(tr("Suppressed: it is not applied."));
        }
        if (const std::string error = m_document->featureError(item); !error.empty()) {
            lines.append(tr("Fails: %1").arg(name(error)));
        }
        break;
    }
    }
    // The timeline is the whole document's; an entry of a component says which.
    if (const document::Component* component =
            m_document->findComponent(m_document->componentOf(item))) {
        lines.insert(1, tr("Part of %1").arg(name(component->name)));
    }
    const auto& timeline = m_document->timeline();
    const auto place = static_cast<std::size_t>(std::find(timeline.begin(), timeline.end(), item) -
                                                timeline.begin());
    if (place >= m_document->historyMarker()) {
        lines.append(tr("After the history marker: not applied now."));
    }
    lines.append(kind == ItemKind::Body ? tr("Drag to move it.")
                                        : tr("Double-click to edit. Drag to move it."));
    return lines.join(QLatin1Char('\n'));
}

QString TimelineStrip::describeGroup(document::ObjectId group) const {
    const document::TimelineGroup* found =
        m_document != nullptr ? m_document->findGroup(group) : nullptr;
    if (found == nullptr) {
        return {};
    }
    const auto count = static_cast<int>(m_document->groupItems(group).size());
    QStringList lines;
    lines.append(
        tr("%1 · Group of %n entries", nullptr, count).arg(QString::fromStdString(found->name)));
    lines.append(m_collapsed.contains(group) ? tr("Click to show its entries.")
                                             : tr("Click to fold its entries away."));
    lines.append(tr("Drag to move it with its entries. Right-click to rename or ungroup it."));
    return lines.join(QLatin1Char('\n'));
}

void TimelineStrip::paintEvent(QPaintEvent* /*event*/) {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    const ThemeTokens& tokens = Theme::instance().tokens();
    if (m_document == nullptr) {
        return;
    }
    const auto& timeline = m_document->timeline();
    const std::size_t marker = m_document->historyMarker();
    if (timeline.empty()) {
        painter.setPen(tokens.textSecondary);
        painter.drawText(rect().adjusted(margin, 0, 0, 0), Qt::AlignVCenter | Qt::AlignLeft,
                         tr("Nothing yet. Sketches and features appear here in the order they "
                            "are made."));
        return;
    }
    const std::vector<Slot> all = layoutSlots();
    const auto picked = [this](document::ObjectId item) {
        return item == m_selected ||
               std::find(m_range.begin(), m_range.end(), item) != m_range.end();
    };
    // An open group: a band behind its folder and its entries.
    for (std::size_t s = 0; s < all.size(); ++s) {
        if (all[s].item.isValid() || m_collapsed.contains(all[s].group)) {
            continue;
        }
        std::size_t end = s;
        while (end + 1 < all.size() && all[end + 1].item.isValid() &&
               all[end + 1].group == all[s].group) {
            ++end;
        }
        const QRect from = slotRect(all[s]);
        const QRect to = slotRect(all[end]);
        QColor band = tokens.accent;
        band.setAlpha(28);
        QColor edge = tokens.accent;
        edge.setAlpha(90);
        painter.setPen(QPen(edge, 1.0));
        painter.setBrush(band);
        painter.drawRoundedRect(
            QRectF(QRect(from.topLeft(), to.bottomRight())).adjusted(-4.5, -4.5, 4.5, 4.5),
            tokens.radius + 2, tokens.radius + 2);
    }
    for (const Slot& slot : all) {
        const QRect box = slotRect(slot);
        bool suppressed = false;
        bool failed = false;
        bool beyond = false;
        bool chosen = false;
        bool active = false;
        if (slot.item.isValid()) {
            const document::Feature* feature = m_document->findFeature(slot.item);
            suppressed = feature != nullptr && feature->suppressed;
            // A feature that fails, or a sketch that cannot follow what it was drawn on.
            failed = !m_document->featureError(slot.item).empty();
            beyond = slot.index >= marker;
            chosen = picked(slot.item);
            active = slot.item == m_active;
        } else {
            // A folder stands for its entries: faded when none is applied, marked when one
            // fails, and, folded, selected when one is.
            const bool folded = m_collapsed.contains(slot.group);
            beyond = slot.index >= marker;
            for (std::size_t i = slot.index; i <= slot.last; ++i) {
                failed = failed || !m_document->featureError(timeline[i]).empty();
                chosen = chosen || (folded && picked(timeline[i]));
                active = active || (folded && timeline[i] == m_active);
            }
        }
        painter.setOpacity(suppressed || beyond ? 0.4 : 1.0);
        if (chosen) {
            QColor fill = tokens.accent;
            fill.setAlpha(90);
            painter.setPen(QPen(tokens.accent, 1.5));
            painter.setBrush(fill);
        } else {
            painter.setPen(QPen(tokens.border, 1.0));
            painter.setBrush(tokens.field);
        }
        if (failed) {
            painter.setPen(QPen(tokens.error, 2.0));
        }
        if (active) {
            painter.setPen(QPen(tokens.accent, 2.5));
        }
        painter.drawRoundedRect(QRectF(box).adjusted(0.5, 0.5, -0.5, -0.5), tokens.radius,
                                tokens.radius);
        const int inset = m_compact ? 2 : 4;
        const QString name = slot.item.isValid()                ? iconName(slot.item)
                             : m_collapsed.contains(slot.group) ? QStringLiteral("folder")
                                                                : QStringLiteral("folder-open");
        icon(name).paint(&painter, box.adjusted(inset, inset, -inset, -inset));
        if (suppressed) {
            painter.setPen(QPen(tokens.text, 1.5));
            painter.drawLine(box.bottomLeft() + QPoint(3, -3), box.topRight() + QPoint(-3, 3));
        }
        painter.setOpacity(1.0);
        if (failed) {
            // A dot in the corner, which still shows when the entry is faded.
            painter.setPen(Qt::NoPen);
            painter.setBrush(tokens.error);
            painter.drawEllipse(QPointF(box.right() - 1, box.top() + 1), 4.0, 4.0);
        }
    }

    // Where a dragged entry or group, or the marker, would go.
    if (m_dragging && m_pressedSlot.has_value()) {
        const int x = gapNear(m_dragX).x;
        painter.setPen(QPen(tokens.accent, 2.0));
        painter.drawLine(x, 2, x, height() - 2);
    }
    const int markerAt = m_dragging && m_pressedMarker ? gapNear(m_dragX).x : markerX(marker);
    painter.setPen(QPen(tokens.text, 2.0));
    painter.drawLine(markerAt, 6, markerAt, height() - 2);
    QPainterPath handle;
    handle.moveTo(markerAt - 5, 1);
    handle.lineTo(markerAt + 5, 1);
    handle.lineTo(markerAt, 7);
    handle.closeSubpath();
    painter.fillPath(handle, tokens.text);
}

void TimelineStrip::mousePressEvent(QMouseEvent* event) {
    if (m_document == nullptr || event->button() != Qt::LeftButton) {
        QWidget::mousePressEvent(event);
        return;
    }
    m_pressAt = event->position().toPoint();
    m_dragging = false;
    m_pressedMarker = markerRect().contains(event->position().toPoint());
    m_pressedSlot.reset();
    if (!m_pressedMarker) {
        m_pressedSlot = slotAt(event->position().toPoint());
        // A folder is opened or closed when the press ends without a drag.
        if (!m_pressedSlot.has_value() || m_pressedSlot->item.isValid()) {
            select(m_pressedSlot.has_value() ? m_pressedSlot->item : document::ObjectId{},
                   (event->modifiers() & Qt::ShiftModifier) != 0);
        }
    }
}

void TimelineStrip::mouseMoveEvent(QMouseEvent* event) {
    if (!m_pressAt.has_value() || !(event->buttons() & Qt::LeftButton)) {
        // The pointer over the marker says it can be dragged.
        setCursor(markerRect().contains(event->position().toPoint()) ? Qt::SizeHorCursor
                                                                     : Qt::ArrowCursor);
        return;
    }
    if (!m_dragging && (event->position().toPoint() - *m_pressAt).manhattanLength() <
                           QApplication::startDragDistance()) {
        return;
    }
    if (m_pressedMarker || m_pressedSlot.has_value()) {
        m_dragging = true;
        m_dragX = event->position().toPoint().x();
        update();
    }
}

void TimelineStrip::mouseReleaseEvent(QMouseEvent* event) {
    if (!m_pressAt.has_value() || event->button() != Qt::LeftButton) {
        QWidget::mouseReleaseEvent(event);
        return;
    }
    const bool dragging = m_dragging;
    const bool marker = m_pressedMarker;
    const std::optional<Slot> pressed = m_pressedSlot;
    m_pressAt.reset();
    m_pressedSlot.reset();
    m_pressedMarker = false;
    m_dragging = false;
    update();
    if (m_document == nullptr) {
        return;
    }
    if (!dragging) {
        if (pressed.has_value() && !pressed->item.isValid()) {
            setGroupCollapsed(pressed->group, !m_collapsed.contains(pressed->group));
        }
        return;
    }
    const Gap target = gapNear(event->position().toPoint().x());
    if (marker) {
        m_document->setHistoryMarker(target.index);
        return;
    }
    if (!pressed.has_value()) {
        return;
    }
    try {
        if (!pressed->item.isValid()) {
            m_document->moveGroupInTimeline(pressed->group, target.index);
            return;
        }
        // A gap after the entry's own place is one place less once it is taken out.
        const std::size_t index = target.index > pressed->index ? target.index - 1 : target.index;
        // Inside a group, or at the end of its own, an entry is in it; elsewhere, in none.
        document::ObjectId group;
        if (target.leftGroup == target.rightGroup ||
            (target.leftGroup.isValid() && target.leftGroup == pressed->group)) {
            group = target.leftGroup;
        }
        m_document->moveInTimeline(pressed->item, index, group);
    } catch (const std::invalid_argument& refused) {
        emit message(QString::fromUtf8(refused.what()));
    }
}

void TimelineStrip::mouseDoubleClickEvent(QMouseEvent* event) {
    if (m_document == nullptr || event->button() != Qt::LeftButton) {
        return;
    }
    const auto slot = slotAt(event->position().toPoint());
    if (!slot.has_value()) {
        return;
    }
    if (!slot->item.isValid()) {
        // The second click of two on a folder opens or closes it again.
        setGroupCollapsed(slot->group, !m_collapsed.contains(slot->group));
        return;
    }
    select(slot->item);
    emit itemActivated(slot->item);
}

void TimelineStrip::contextMenuEvent(QContextMenuEvent* event) {
    if (m_document == nullptr) {
        return;
    }
    const auto slot = slotAt(event->pos());
    if (!slot.has_value()) {
        return;
    }
    if (!slot->item.isValid()) {
        emit groupMenuRequested(slot->group, event->globalPos());
        return;
    }
    // A right-click inside the run picked with Shift keeps it, to be grouped.
    if (std::find(m_range.begin(), m_range.end(), slot->item) == m_range.end()) {
        select(slot->item);
    }
    emit contextMenuRequested(slot->item, event->globalPos());
}

void TimelineStrip::keyPressEvent(QKeyEvent* event) {
    if (m_document == nullptr || m_document->timeline().empty()) {
        QWidget::keyPressEvent(event);
        return;
    }
    const auto& timeline = m_document->timeline();
    const auto found = std::find(timeline.begin(), timeline.end(), m_selected);
    const auto index = static_cast<std::ptrdiff_t>(found - timeline.begin());
    const auto last = static_cast<std::ptrdiff_t>(timeline.size()) - 1;
    switch (event->key()) {
    case Qt::Key_Left:
        select(timeline[static_cast<std::size_t>(
            found == timeline.end() ? last : std::max<std::ptrdiff_t>(index - 1, 0))]);
        return;
    case Qt::Key_Right:
        select(timeline[static_cast<std::size_t>(
            found == timeline.end() ? 0 : std::min(index + 1, last))]);
        return;
    case Qt::Key_Return:
    case Qt::Key_Enter:
        if (m_selected.isValid()) {
            emit itemActivated(m_selected);
        }
        return;
    default:
        QWidget::keyPressEvent(event);
    }
}

bool TimelineStrip::event(QEvent* event) {
    if (event->type() == QEvent::ToolTip && m_document != nullptr) {
        auto* help = static_cast<QHelpEvent*>(event);
        QString text;
        if (const auto slot = slotAt(help->pos())) {
            text = slot->item.isValid() ? describe(slot->item) : describeGroup(slot->group);
        } else if (markerRect().contains(help->pos())) {
            text = tr("The history marker. Everything to its left is applied. Drag it to look "
                      "at, or work on, an earlier state of the model.");
        }
        if (text.isEmpty()) {
            QToolTip::hideText();
            event->ignore();
        } else {
            QToolTip::showText(help->globalPos(), text, this);
        }
        return true;
    }
    return QWidget::event(event);
}

} // namespace lcad::app
