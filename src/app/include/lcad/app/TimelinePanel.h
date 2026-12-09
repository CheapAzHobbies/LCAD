// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <lcad/document/Document.h>

#include <QPoint>
#include <QRect>
#include <QString>
#include <QWidget>

#include <optional>
#include <set>
#include <vector>

class QScrollArea;
class QToolButton;

namespace lcad::app {

class TimelineStrip;

/// The timeline: the sketches and features of a document, and the bodies put in as they are,
/// left to right in the order they are applied, with the history marker after the last one
/// that is applied.
///
/// An entry is selected with a click and opened for editing with a double-click. Dragging an
/// entry moves it in the timeline, unless that would put it before something it depends on;
/// then nothing moves and message() says why. Dragging the marker rolls the model back to an
/// earlier state, or forward again. Suppressed entries are drawn faded and struck through,
/// failing ones in the error color with the reason in the tooltip, and the entries past the
/// marker faded.
///
/// A group of the timeline is drawn as a folder before its entries, which a click on it folds
/// away or shows again. Dragged, it moves its entries with it. An entry dropped inside an open
/// group joins it; dropped outside, it leaves its own. Shift-click picks the entries from the
/// selected one to the one clicked, to be grouped.
class TimelinePanel : public QWidget {
    Q_OBJECT

public:
    explicit TimelinePanel(QWidget* parent = nullptr);
    ~TimelinePanel() override;

    /// Shows a document's timeline and follows its changes. The document has to stay alive
    /// until another one, or nullptr, is set.
    void setDocument(document::Document* document);

    /// The entry that is selected, if any.
    [[nodiscard]] document::ObjectId selectedItem() const;
    void setSelectedItem(document::ObjectId item);
    /// The feature being edited, which is drawn as such. An invalid id for none.
    void setActiveItem(document::ObjectId item);

    /// Smaller entries, for a window short of room.
    void setCompact(bool compact);
    [[nodiscard]] bool isCompact() const;

    /// Where an entry, and the marker, are drawn, in the panel's coordinates. An empty
    /// rectangle for an entry that is not in the timeline.
    [[nodiscard]] QRect itemRect(document::ObjectId item) const;
    [[nodiscard]] QRect markerRect() const;
    /// The text of an entry's tooltip: its name and kind, what it depends on, and why it fails.
    [[nodiscard]] QString describe(document::ObjectId item) const;

    /// The entries picked with Shift-click, from the selected one to the one clicked, in
    /// timeline order; the selected entry alone otherwise; nothing if none is selected.
    [[nodiscard]] std::vector<document::ObjectId> selectedRange() const;
    /// Whether a group shows only its folder, its entries folded away.
    void setGroupCollapsed(document::ObjectId group, bool collapsed);
    [[nodiscard]] bool isGroupCollapsed(document::ObjectId group) const;
    /// Where a group's folder is drawn, in the panel's coordinates. Empty for no such group.
    [[nodiscard]] QRect groupRect(document::ObjectId group) const;

signals:
    void itemSelected(document::ObjectId item);
    /// The user double-clicked an entry.
    void itemActivated(document::ObjectId item);
    void contextMenuRequested(document::ObjectId item, const QPoint& globalPosition);
    /// The user right-clicked a group's folder.
    void groupMenuRequested(document::ObjectId group, const QPoint& globalPosition);
    /// Something the user tried was refused, and why.
    void message(const QString& text);

private:
    QScrollArea* m_scroll;
    TimelineStrip* m_strip;
    QToolButton* m_compact;
};

/// The entries and the marker, drawn and handled. Part of TimelinePanel.
class TimelineStrip : public QWidget {
    Q_OBJECT

public:
    explicit TimelineStrip(QWidget* parent = nullptr);
    ~TimelineStrip() override;

    void setDocument(document::Document* document);
    [[nodiscard]] document::ObjectId selected() const { return m_selected; }
    void setSelected(document::ObjectId item);
    void setActive(document::ObjectId item);
    void setCompact(bool compact);
    [[nodiscard]] bool isCompact() const { return m_compact; }
    [[nodiscard]] QRect itemRect(document::ObjectId item) const;
    [[nodiscard]] QRect markerRect() const;
    [[nodiscard]] QString describe(document::ObjectId item) const;
    [[nodiscard]] QSize sizeHint() const override;
    [[nodiscard]] std::vector<document::ObjectId> selectedRange() const;
    void setGroupCollapsed(document::ObjectId group, bool collapsed);
    [[nodiscard]] bool isGroupCollapsed(document::ObjectId group) const;
    [[nodiscard]] QRect groupRect(document::ObjectId group) const;

signals:
    void itemSelected(document::ObjectId item);
    void itemActivated(document::ObjectId item);
    void contextMenuRequested(document::ObjectId item, const QPoint& globalPosition);
    void groupMenuRequested(document::ObjectId group, const QPoint& globalPosition);
    void message(const QString& text);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void contextMenuEvent(QContextMenuEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    bool event(QEvent* event) override;

private:
    /// What is drawn in one place along the strip: an entry, or a group's folder.
    struct Slot {
        /// The entry, or an invalid id for a folder.
        document::ObjectId item;
        /// The group the entry is in, or whose folder this is.
        document::ObjectId group;
        /// The entry's place in the timeline; for a folder, the first and last of its group's.
        std::size_t index = 0;
        std::size_t last = 0;
        int x = 0;
    };
    /// A place between slots, where the marker or something dragged can go.
    struct Gap {
        int x = 0;
        /// The place in the timeline of what follows it.
        std::size_t index = 0;
        /// The group whose folder or entries are on either side: on the left, inside an open
        /// group; on the right, an entry's. Invalid for none.
        document::ObjectId leftGroup;
        document::ObjectId rightGroup;
    };

    [[nodiscard]] int itemSize() const;
    [[nodiscard]] int pitch() const;
    [[nodiscard]] int left() const;
    [[nodiscard]] std::vector<Slot> layoutSlots() const;
    [[nodiscard]] std::vector<Gap> gaps() const;
    /// The gap nearest to an x.
    [[nodiscard]] Gap gapNear(int x) const;
    /// Where the marker is drawn, for a marker before the timeline place `marker`.
    [[nodiscard]] int markerX(std::size_t marker) const;
    [[nodiscard]] std::optional<Slot> slotAt(const QPoint& position) const;
    [[nodiscard]] QRect slotRect(const Slot& slot) const;
    [[nodiscard]] QString iconName(document::ObjectId item) const;
    [[nodiscard]] QString describeGroup(document::ObjectId group) const;
    void onDocumentChanged(const document::Change& change);
    void select(document::ObjectId item, bool extend = false);
    void relayout();

    document::Document* m_document = nullptr;
    document::Document::ListenerId m_listener = 0;
    document::ObjectId m_selected;
    document::ObjectId m_active;
    bool m_compact = false;
    std::set<document::ObjectId> m_collapsed;
    // Shift-click picks a run of entries, from the anchor to the one clicked.
    document::ObjectId m_anchor;
    std::vector<document::ObjectId> m_range;
    // A press, and what it may turn into: dragging an entry, a group, or the marker.
    std::optional<QPoint> m_pressAt;
    std::optional<Slot> m_pressedSlot;
    bool m_pressedMarker = false;
    bool m_dragging = false;
    int m_dragX = 0;
};

} // namespace lcad::app
