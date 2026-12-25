// SPDX-License-Identifier: GPL-3.0-or-later

#include <lcad/app/FeaturePanel.h>

#include <lcad/document/SketchShapes.h>

#include <lcad/app/ExpressionBox.h>
#include <lcad/kernel/Error.h>
#include <lcad/kernel/Modeling.h>
#include <lcad/kernel/Plane.h>
#include <lcad/kernel/SubShapes.h>

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFontComboBox>
#include <QFormLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QLocale>
#include <QPushButton>
#include <QResizeEvent>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QStringList>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

namespace lcad::app {

namespace {

using document::FeatureKind;
using document::Operation;

// Far beyond any part LCAD is meant for, and small enough that the input boxes stay narrow.
constexpr double largestInput = 1.0e6;

enum Extent { OneSide = 0, Symmetric = 1, TwoSides = 2, ToFace = 3, ThroughAll = 4, Wrapped = 5 };

bool copies(FeatureKind kind) {
    return kind == FeatureKind::Mirror || kind == FeatureKind::RectangularPattern ||
           kind == FeatureKind::CircularPattern || kind == FeatureKind::PathPattern;
}

// What a body is split with, as the "splitWith" choice holds it.
enum SplitWith { SplitPlane = 0, SplitSketch = 1, SplitTool = 2 };

// Fills `box` with the items `items` gives, keeping what was chosen where it is still there,
// or else choosing `wanted`, or else the last.
void refill(QComboBox* box, const std::vector<std::pair<QString, qulonglong>>& items,
            qulonglong wanted) {
    const QSignalBlocker blocker(box);
    const qulonglong was = box->count() > 0 ? box->currentData().toULongLong() : 0;
    box->clear();
    for (const auto& [name, id] : items) {
        box->addItem(name, QVariant::fromValue<qulonglong>(id));
    }
    int index = box->findData(QVariant::fromValue<qulonglong>(was));
    if (index < 0) {
        index = box->findData(QVariant::fromValue<qulonglong>(wanted));
    }
    box->setCurrentIndex(index >= 0 ? index : box->count() - 1);
}

// Copies placed by a direction, a plane, or an axis: all but a pattern on a path.
bool placesCopies(FeatureKind kind) {
    return copies(kind) && kind != FeatureKind::PathPattern;
}

// A word-wrapped label that gives its layout a plain height: the one its text takes at the
// width it has now. QFormLayout (Qt 6.4) works out the heights of its rows for a width from
// what rows that are hidden now held when they were shown, and can squeeze a row whose height
// follows its width to nothing.
class WrappedLabel : public QLabel {
public:
    explicit WrappedLabel(QWidget* parent) : QLabel(parent) { setWordWrap(true); }

    bool hasHeightForWidth() const override { return false; }

    QSize sizeHint() const override {
        QSize hint = QLabel::sizeHint();
        hint.setHeight(heightForWidth(width()));
        return hint;
    }

protected:
    void resizeEvent(QResizeEvent* event) override {
        QLabel::resizeEvent(event);
        if (event->size().width() != event->oldSize().width()) {
            updateGeometry();
        }
    }
};

} // namespace

QString featureKindName(FeatureKind kind) {
    switch (kind) {
    case FeatureKind::Pull:
        return FeaturePanel::tr("Pull");
    case FeatureKind::Revolve:
        return FeaturePanel::tr("Revolve");
    case FeatureKind::Fillet:
        return FeaturePanel::tr("Fillet");
    case FeatureKind::Chamfer:
        return FeaturePanel::tr("Chamfer");
    case FeatureKind::Shell:
        return FeaturePanel::tr("Shell");
    case FeatureKind::Mirror:
        return FeaturePanel::tr("Mirror");
    case FeatureKind::RectangularPattern:
        return FeaturePanel::tr("Rectangular Pattern");
    case FeatureKind::CircularPattern:
        return FeaturePanel::tr("Circular Pattern");
    case FeatureKind::PathPattern:
        return FeaturePanel::tr("Pattern on Path");
    case FeatureKind::Rib:
        return FeaturePanel::tr("Rib");
    case FeatureKind::Web:
        return FeaturePanel::tr("Web");
    case FeatureKind::SurfaceLoft:
        return FeaturePanel::tr("Surface Loft");
    case FeatureKind::SurfaceSweep:
        return FeaturePanel::tr("Surface Sweep");
    case FeatureKind::Plane:
        return FeaturePanel::tr("Plane");
    case FeatureKind::Hole:
        return FeaturePanel::tr("Hole");
    case FeatureKind::Axis:
        return FeaturePanel::tr("Axis");
    case FeatureKind::Point:
        return FeaturePanel::tr("Point");
    case FeatureKind::OffsetFace:
        return FeaturePanel::tr("Offset Face");
    case FeatureKind::MoveFace:
        return FeaturePanel::tr("Move Face");
    case FeatureKind::DeleteFace:
        return FeaturePanel::tr("Delete Face");
    case FeatureKind::Repair:
        return FeaturePanel::tr("Repair");
    case FeatureKind::Loft:
        return FeaturePanel::tr("Loft");
    case FeatureKind::Sweep:
        return FeaturePanel::tr("Sweep");
    case FeatureKind::Draft:
        return FeaturePanel::tr("Draft");
    case FeatureKind::SplitBody:
        return FeaturePanel::tr("Split Body");
    case FeatureKind::SplitFace:
        return FeaturePanel::tr("Split Face");
    case FeatureKind::ReplaceFace:
        return FeaturePanel::tr("Replace Face");
    case FeatureKind::ExtendSurface:
        return FeaturePanel::tr("Extend Surface");
    case FeatureKind::FillSurface:
        return FeaturePanel::tr("Fill");
    case FeatureKind::FlatPattern:
        return FeaturePanel::tr("Flat Pattern");
    case FeatureKind::EdgeFlange:
        return FeaturePanel::tr("Edge Flange");
    case FeatureKind::TrimSurface:
        return FeaturePanel::tr("Trim Surface");
    case FeatureKind::Combine:
        return FeaturePanel::tr("Combine");
    case FeatureKind::MoveBody:
        return FeaturePanel::tr("Move Body");
    case FeatureKind::Pipe:
        return FeaturePanel::tr("Pipe");
    case FeatureKind::Coil:
        return FeaturePanel::tr("Coil");
    case FeatureKind::Thread:
        return FeaturePanel::tr("Thread");
    case FeatureKind::SurfacePull:
        return FeaturePanel::tr("Surface Pull");
    case FeatureKind::Patch:
        return FeaturePanel::tr("Patch");
    case FeatureKind::Stitch:
        return FeaturePanel::tr("Stitch");
    case FeatureKind::Thicken:
        return FeaturePanel::tr("Thicken");
    case FeatureKind::OffsetSurface:
        return FeaturePanel::tr("Offset Surface");
    case FeatureKind::SurfaceRevolve:
        return FeaturePanel::tr("Surface Revolve");
    case FeatureKind::Text:
        return FeaturePanel::tr("Text");
    }
    return {};
}

FeaturePanel::FeaturePanel(FeatureKind kind, const document::Document* document, QWidget* parent)
    : QWidget(parent), m_document(document) {
    m_feature.kind = kind;
    // The boxes report their first values as they are filled in; that is not a change yet.
    m_filling = true;
    auto* layout = new QVBoxLayout(this);

    // What is picked, and how to pick it.
    m_picked = new QLabel(this);
    m_picked->setObjectName(QStringLiteral("featureInput"));
    m_picked->setWordWrap(true);
    layout->addWidget(m_picked);

    m_form = new QFormLayout;
    layout->addLayout(m_form);
    const bool fromSketch = kind == FeatureKind::Pull || kind == FeatureKind::Revolve ||
                            kind == FeatureKind::Loft || kind == FeatureKind::Sweep ||
                            kind == FeatureKind::Pipe || kind == FeatureKind::Coil ||
                            kind == FeatureKind::Text;
    if (fromSketch) {
        m_operation = new QComboBox(this);
        m_operation->setObjectName(QStringLiteral("operation"));
        m_operation->addItem(tr("New Body"), static_cast<int>(Operation::NewBody));
        m_operation->addItem(tr("Join"), static_cast<int>(Operation::Join));
        m_operation->addItem(tr("Cut"), static_cast<int>(Operation::Cut));
        m_operation->addItem(tr("Intersect"), static_cast<int>(Operation::Intersect));
        m_operation->setToolTip(tr("What becomes of the solid: a body of its own, added to a "
                                   "body, taken out of a body, or only what it shares with one."));
        connect(m_operation, &QComboBox::activated, this, [this] {
            m_operationChosen = true;
            readFields();
        });
        m_form->addRow(tr("Operation"), m_operation);

        m_body = new QComboBox(this);
        m_body->setObjectName(QStringLiteral("body"));
        m_body->setToolTip(tr("The body to join, cut, or intersect with."));
        connect(m_body, &QComboBox::activated, this, [this] { readFields(); });
        m_form->addRow(tr("Body"), m_body);
        fillBodies();
        // Without a body to work on, a new body is what it can be. A pipe or a coil is
        // usually a part of its own.
        m_operation->setCurrentIndex(m_body->count() == 0 || kind == FeatureKind::Pipe ||
                                             kind == FeatureKind::Coil || kind == FeatureKind::Text
                                         ? 0
                                         : 1);
    }
    if (kind == FeatureKind::Combine || kind == FeatureKind::Stitch) {
        if (kind == FeatureKind::Combine) {
            m_operation = new QComboBox(this);
            m_operation->setObjectName(QStringLiteral("operation"));
            m_operation->addItem(tr("Join"), static_cast<int>(Operation::Join));
            m_operation->addItem(tr("Cut"), static_cast<int>(Operation::Cut));
            m_operation->addItem(tr("Intersect"), static_cast<int>(Operation::Intersect));
            m_operation->setToolTip(tr("Add the other bodies to this one, take them out of it, or "
                                       "keep only what they share with it."));
            connect(m_operation, &QComboBox::activated, this, [this] {
                m_operationChosen = true;
                readFields();
            });
            m_form->addRow(tr("Operation"), m_operation);
        }
        m_body = new QComboBox(this);
        m_body->setObjectName(QStringLiteral("body"));
        m_body->setToolTip(kind == FeatureKind::Combine ? tr("The body that is changed.")
                                                        : tr("The surface the others are sewn "
                                                             "to."));
        connect(m_body, &QComboBox::activated, this, [this] {
            fillTools();
            readFields();
        });
        m_form->addRow(tr("Body"), m_body);
        m_tools = new QListWidget(this);
        m_tools->setObjectName(QStringLiteral("tools"));
        m_tools->setToolTip(tr("The bodies to combine with it. Click them in the 3D view, or "
                               "check them here."));
        m_tools->setMaximumHeight(110);
        connect(m_tools, &QListWidget::itemChanged, this, [this] { readFields(); });
        m_form->addRow(tr("With"), m_tools);
        m_keepTools = new QCheckBox(tr("Keep the bodies used"), this);
        m_keepTools->setObjectName(QStringLiteral("keepTools"));
        connect(m_keepTools, &QCheckBox::toggled, this, [this] { readFields(); });
        m_form->addRow(QString(), m_keepTools);
        // What a stitch sews on is always used up.
        m_keepTools->setVisible(kind == FeatureKind::Combine);
        fillBodies();
        fillTools();
    }
    if (kind == FeatureKind::Thicken || kind == FeatureKind::OffsetSurface) {
        m_body = new QComboBox(this);
        m_body->setObjectName(QStringLiteral("body"));
        m_body->setToolTip(tr("The surface to thicken. Click it in the 3D view to pick it."));
        connect(m_body, &QComboBox::activated, this, [this] { readFields(); });
        m_form->addRow(tr("Surface"), m_body);
        fillBodies();
    }
    if (kind == FeatureKind::MoveBody) {
        m_body = new QComboBox(this);
        m_body->setObjectName(QStringLiteral("body"));
        m_body->setToolTip(tr("The body to move. Click a body in the 3D view to pick it."));
        connect(m_body, &QComboBox::activated, this, [this] { readFields(); });
        m_form->addRow(tr("Body"), m_body);
        fillBodies();
        m_copy = new QCheckBox(tr("Make a moved copy"), this);
        m_copy->setObjectName(QStringLiteral("copy"));
        m_copy->setToolTip(tr("Leave the body where it is, and make a copy of it, moved, as a "
                              "body of its own."));
        connect(m_copy, &QCheckBox::toggled, this, [this] { readFields(); });
        m_form->addRow(QString(), m_copy);
    }
    if (copies(kind)) {
        m_body = new QComboBox(this);
        m_body->setObjectName(QStringLiteral("body"));
        m_body->setToolTip(tr("The body whose features are copied, or that is copied."));
        connect(m_body, &QComboBox::activated, this, [this] {
            m_feature.sources.clear();
            m_pickedName.clear();
            readFields();
        });
        m_form->addRow(tr("Body"), m_body);
        fillBodies();
        m_sources = new QListWidget(this);
        m_sources->setObjectName(QStringLiteral("sources"));
        m_sources->setToolTip(tr("The features to copy. With none checked, the whole body is "
                                 "copied."));
        m_sources->setMaximumHeight(110);
        connect(m_sources, &QListWidget::itemChanged, this, [this] { readFields(); });
        m_form->addRow(tr("Copy"), m_sources);
    }
    if (kind == FeatureKind::Hole) {
        m_sketch = new QComboBox(this);
        m_sketch->setObjectName(QStringLiteral("sketch"));
        m_sketch->setToolTip(tr("The sketch whose points say where the holes go. Click a sketch "
                                "in the 3D view to pick it."));
        connect(m_sketch, &QComboBox::activated, this, [this] { readFields(); });
        m_form->addRow(tr("Points of"), m_sketch);
        m_body = new QComboBox(this);
        m_body->setObjectName(QStringLiteral("body"));
        m_body->setToolTip(tr("The body to drill into."));
        connect(m_body, &QComboBox::activated, this, [this] { readFields(); });
        m_form->addRow(tr("Body"), m_body);
        fillBodies();
        fillSketches();
    }
    if (kind == FeatureKind::Repair || kind == FeatureKind::SplitBody || kind == FeatureKind::Rib ||
        kind == FeatureKind::TrimSurface || kind == FeatureKind::Web) {
        m_body = new QComboBox(this);
        m_body->setObjectName(QStringLiteral("body"));
        m_body->setToolTip(kind == FeatureKind::Repair ? tr("The body to repair.")
                           : kind == FeatureKind::Web
                               ? tr("The body the walls run to, and are joined to. Click a body "
                                    "in the 3D view to pick it.")
                           : kind == FeatureKind::TrimSurface
                               ? tr("The surface to trim. Click it in the 3D view to pick it.")
                           : kind == FeatureKind::Rib
                               ? tr("The body the rib grows from, and is joined to. Click a "
                                    "body in the 3D view to pick it.")
                               : tr("The body to cut in two. Click a body in the 3D view to "
                                    "pick it."));
        connect(m_body, &QComboBox::activated, this, [this] { readFields(); });
        m_form->addRow(tr("Body"), m_body);
        fillBodies();
    }
    if (placesCopies(kind) || kind == FeatureKind::Plane || kind == FeatureKind::Axis ||
        kind == FeatureKind::MoveFace || kind == FeatureKind::Draft ||
        kind == FeatureKind::SplitBody || kind == FeatureKind::SplitFace ||
        kind == FeatureKind::ReplaceFace || kind == FeatureKind::TrimSurface) {
        m_reference = new QComboBox(this);
        m_reference->setObjectName(QStringLiteral("reference"));
        connect(m_reference, &QComboBox::activated, this, [this] { readFields(); });
    }
    switch (kind) {
    case FeatureKind::Pull: {
        m_extent = new QComboBox(this);
        m_extent->setObjectName(QStringLiteral("extent"));
        m_extent->addItems({tr("One Side"), tr("Symmetric"), tr("Two Sides"), tr("To Face"),
                            tr("Through All"), tr("Wrap Onto Face")});
        m_extent->setToolTip(tr("Pull to one side of the sketch, by the same amount to both "
                                "sides, by a different amount to each, up to a flat face, "
                                "through every body that way, or wrapped onto a round face "
                                "and standing out of it or sunk into it."));
        connect(m_extent, &QComboBox::activated, this, [this] { readFields(); });
        m_form->addRow(tr("Direction"), m_extent);
        m_distance = addField(QStringLiteral("distance"), tr("Distance"), -largestInput,
                              largestInput, tr(" mm"));
        m_distance->setValue(10.0);
        m_distance->setToolTip(tr("How far to pull. A negative distance pulls the other way."));
        m_distanceBack = addField(QStringLiteral("distanceBack"), tr("Other side"), 0.0,
                                  largestInput, tr(" mm"));
        m_distanceBack->setValue(10.0);
        m_flip = new QPushButton(tr("Flip Direction"), this);
        m_flip->setObjectName(QStringLiteral("flip"));
        m_flip->setToolTip(tr("Pull the other way."));
        connect(m_flip, &QPushButton::clicked, this,
                [this] { m_distance->setValue(-m_distance->value()); });
        m_form->addRow(QString(), m_flip);
        m_extentFace = new WrappedLabel(this);
        m_extentFace->setObjectName(QStringLiteral("extentFace"));
        m_form->addRow(tr("Up to"), m_extentFace);
        m_taper = addField(QStringLiteral("taper"), tr("Taper"), -88.0, 88.0, tr("°"));
        m_taper->setValue(0.0);
        m_taper->setToolTip(tr("How far the sides lean in as the pull goes out. Negative leans "
                               "them out."));
        break;
    }
    case FeatureKind::Revolve:
        m_axis = new QComboBox(this);
        m_axis->setObjectName(QStringLiteral("axis"));
        m_axis->setToolTip(tr("The line of the sketch to turn about, an origin axis, or a "
                              "construction axis. A line to turn about can be drawn as "
                              "construction geometry."));
        connect(m_axis, &QComboBox::activated, this, [this] { readFields(); });
        m_form->addRow(tr("Axis"), m_axis);
        m_angle = addField(QStringLiteral("angle"), tr("Angle"), -360.0, 360.0, tr("°"));
        m_angle->setValue(360.0);
        break;
    case FeatureKind::Combine:
        break;
    case FeatureKind::Stitch:
        m_size =
            addField(QStringLiteral("size"), tr("Close gaps up to"), 0.000001, 10.0, tr(" mm"));
        m_size->setDecimals(4);
        m_size->setValue(0.01);
        break;
    case FeatureKind::OffsetSurface:
        m_size = addField(QStringLiteral("size"), tr("Distance"), -largestInput, largestInput,
                          tr(" mm"));
        m_size->setValue(5.0);
        m_size->setToolTip(tr("How far the new surface is, along the faces' normals. Negative "
                              "goes the other way."));
        break;
    case FeatureKind::Thicken:
        m_size = addField(QStringLiteral("size"), tr("Thickness"), -largestInput, largestInput,
                          tr(" mm"));
        m_size->setValue(2.0);
        m_size->setToolTip(tr("How thick, out along the surface's normals. Negative goes the "
                              "other way."));
        break;
    case FeatureKind::Patch:
        break;
    case FeatureKind::Text: {
        m_text = new QLineEdit(this);
        m_text->setObjectName(QStringLiteral("text"));
        m_text->setPlaceholderText(tr("What to write"));
        connect(m_text, &QLineEdit::textEdited, this, [this] { readFields(); });
        m_form->addRow(tr("Text"), m_text);
        m_path = new QComboBox(this);
        m_path->setObjectName(QStringLiteral("path"));
        m_path->setToolTip(tr("The sketch whose plane it is written on."));
        connect(m_path, &QComboBox::activated, this, [this] { readFields(); });
        m_form->addRow(tr("On"), m_path);
        fillPaths();
        m_font = new QFontComboBox(this);
        m_font->setObjectName(QStringLiteral("font"));
        m_font->setFontFilters(QFontComboBox::ScalableFonts);
        connect(m_font, &QFontComboBox::currentFontChanged, this, [this] { readFields(); });
        m_form->addRow(tr("Font"), m_font);
        m_size = addField(QStringLiteral("size"), tr("Height"), 0.0, largestInput, tr(" mm"));
        m_size->setValue(10.0);
        m_size->setToolTip(tr("How tall the capital letters are, about."));
        m_distance = addField(QStringLiteral("distance"), tr("Depth"), -largestInput, largestInput,
                              tr(" mm"));
        m_distance->setValue(1.0);
        m_distance->setToolTip(tr("How far the letters go, along the sketch's normal. Negative "
                                  "goes into the face it is on, to engrave with Cut."));
        QDoubleSpinBox* across =
            addField(QStringLiteral("textU"), tr("Across"), -largestInput, largestInput, tr(" mm"));
        across->setToolTip(tr("Where it starts, in the sketch: the left of the first letter."));
        QDoubleSpinBox* up =
            addField(QStringLiteral("textV"), tr("Up"), -largestInput, largestInput, tr(" mm"));
        up->setToolTip(tr("Where it starts, in the sketch: the line the letters stand on."));
        break;
    }
    case FeatureKind::SurfaceRevolve:
        m_path = new QComboBox(this);
        m_path->setObjectName(QStringLiteral("path"));
        m_path->setToolTip(tr("The sketch whose curves are turned, open or closed."));
        connect(m_path, &QComboBox::activated, this, [this] {
            readFields();
            fillAxes();
            readFields();
        });
        m_form->addRow(tr("Sketch"), m_path);
        fillPaths();
        m_axis = new QComboBox(this);
        m_axis->setObjectName(QStringLiteral("axis"));
        m_axis->setToolTip(tr("The line of the sketch to turn about, or an axis of the model."));
        connect(m_axis, &QComboBox::activated, this, [this] { readFields(); });
        m_form->addRow(tr("Axis"), m_axis);
        m_angle = addField(QStringLiteral("angle"), tr("Angle"), -360.0, 360.0, tr("°"));
        m_angle->setValue(360.0);
        break;
    case FeatureKind::SurfacePull:
        m_path = new QComboBox(this);
        m_path->setObjectName(QStringLiteral("path"));
        m_path->setToolTip(tr("The sketch whose curves are pulled, open or closed."));
        connect(m_path, &QComboBox::activated, this, [this] { readFields(); });
        m_form->addRow(tr("Sketch"), m_path);
        fillPaths();
        m_distance = addField(QStringLiteral("distance"), tr("Distance"), -largestInput,
                              largestInput, tr(" mm"));
        m_distance->setValue(10.0);
        m_distance->setToolTip(tr("How far to pull. A negative distance pulls the other way."));
        m_bothSides = new QCheckBox(tr("Half each way"), this);
        m_bothSides->setObjectName(QStringLiteral("symmetric"));
        connect(m_bothSides, &QCheckBox::toggled, this, [this] { readFields(); });
        m_form->addRow(QString(), m_bothSides);
        break;
    case FeatureKind::MoveBody:
        m_moveX =
            addField(QStringLiteral("moveX"), tr("X"), -largestInput, largestInput, tr(" mm"));
        m_moveY =
            addField(QStringLiteral("moveY"), tr("Y"), -largestInput, largestInput, tr(" mm"));
        m_moveZ =
            addField(QStringLiteral("moveZ"), tr("Z"), -largestInput, largestInput, tr(" mm"));
        for (QDoubleSpinBox* box : {m_moveX, m_moveY, m_moveZ}) {
            box->setValue(0.0);
        }
        m_moveX->setToolTip(tr("How far to move it along each axis."));
        {
            QDoubleSpinBox* scale =
                addField(QStringLiteral("scale"), tr("Scale"), 0.0001, 10000.0, tr("×"));
            scale->setDecimals(4);
            scale->setValue(1.0);
            scale->setToolTip(tr("How many times as large, about the middle of the body, before "
                                 "it is moved."));
        }
        m_turnAxis = new QComboBox(this);
        m_turnAxis->setObjectName(QStringLiteral("turnAxis"));
        m_turnAxis->setToolTip(tr("The axis to turn it about, after it is moved."));
        connect(m_turnAxis, &QComboBox::activated, this, [this] { readFields(); });
        m_form->addRow(tr("Turn about"), m_turnAxis);
        m_angle = addField(QStringLiteral("angle"), tr("Angle"), -360.0, 360.0, tr("°"));
        m_angle->setValue(0.0);
        fillTurnAxes();
        break;
    case FeatureKind::Pipe:
        m_path = new QComboBox(this);
        m_path->setObjectName(QStringLiteral("path"));
        m_path->setToolTip(tr("The sketch whose curves the pipe runs along. They have to join "
                              "end to end."));
        connect(m_path, &QComboBox::activated, this, [this] { readFields(); });
        m_form->addRow(tr("Path"), m_path);
        fillPaths();
        m_size = addField(QStringLiteral("size"), tr("Diameter"), 0.0, largestInput, tr(" mm"));
        m_size->setValue(10.0);
        m_size->setToolTip(tr("Across the outside of the pipe."));
        m_wall = addField(QStringLiteral("wall"), tr("Wall"), 0.0, largestInput, tr(" mm"));
        m_wall->setValue(1.0);
        m_wall->setToolTip(tr("How thick the wall is. 0 makes a solid rod."));
        break;
    case FeatureKind::Coil:
        m_turnAxis = new QComboBox(this);
        m_turnAxis->setObjectName(QStringLiteral("turnAxis"));
        m_turnAxis->setToolTip(tr("The axis it winds about. It starts where the axis starts."));
        connect(m_turnAxis, &QComboBox::activated, this, [this] { readFields(); });
        m_form->addRow(tr("Axis"), m_turnAxis);
        fillTurnAxes();
        m_size = addField(QStringLiteral("size"), tr("Diameter"), 0.0, largestInput, tr(" mm"));
        m_size->setValue(20.0);
        m_size->setToolTip(tr("Across the coil, to the middle of its wire."));
        m_pitch =
            addField(QStringLiteral("pitch"), tr("Pitch"), -largestInput, largestInput, tr(" mm"));
        m_pitch->setValue(5.0);
        m_pitch->setToolTip(tr("How far it rises each turn. Negative winds it the other way "
                               "along the axis."));
        m_turns = addField(QStringLiteral("turns"), tr("Turns"), 0.0, 10000.0, QString());
        m_turns->setValue(5.0);
        m_section = addField(QStringLiteral("section"), tr("Wire"), 0.0, largestInput, tr(" mm"));
        m_section->setValue(2.0);
        m_section->setToolTip(tr("How thick the wire is. Less than the pitch, so the turns do "
                                 "not touch."));
        break;
    case FeatureKind::Thread: {
        // ISO metric sizes, coarse pitch first, then the usual fine ones.
        m_threadSize = new QComboBox(this);
        m_threadSize->setObjectName(QStringLiteral("threadSize"));
        m_threadSize->addItem(tr("Custom"), 0.0);
        const std::pair<const char*, double> sizes[] = {
            {"M2", 0.4},   {"M2.5", 0.45}, {"M3", 0.5},  {"M4", 0.7},   {"M5", 0.8},
            {"M6", 1.0},   {"M8", 1.25},   {"M10", 1.5}, {"M12", 1.75}, {"M14", 2.0},
            {"M16", 2.0},  {"M20", 2.5},   {"M24", 3.0}, {"M30", 3.5},  {"M8", 1.0},
            {"M10", 1.25}, {"M12", 1.25},  {"M12", 1.5}, {"M16", 1.5},  {"M20", 1.5},
        };
        for (const auto& [name, pitch] : sizes) {
            m_threadSize->addItem(
                QStringLiteral("%1 × %2").arg(QLatin1String(name), QLocale().toString(pitch)),
                pitch);
        }
        m_threadSize->setToolTip(tr("A standard metric size gives its pitch. The diameter is "
                                    "the face's own: draw the rod or the hole to the size."));
        connect(m_threadSize, &QComboBox::activated, this, [this](int index) {
            const double pitch = m_threadSize->itemData(index).toDouble();
            if (pitch > 0.0) {
                const QSignalBlocker blocker(m_pitch);
                m_pitch->setValue(pitch);
            }
            readFields();
        });
        m_form->addRow(tr("Size"), m_threadSize);
        m_pitch = addField(QStringLiteral("pitch"), tr("Pitch"), 0.0, largestInput, tr(" mm"));
        m_pitch->setValue(1.5);
        m_pitch->setToolTip(tr("How far the thread rises each turn: 1.5 for an M10 screw, 1.25 "
                               "for M8, 1 for M6, 0.8 for M5."));
        break;
    }
    case FeatureKind::Sweep:
        m_path = new QComboBox(this);
        m_path->setObjectName(QStringLiteral("path"));
        m_path->setToolTip(tr("The sketch whose curves the outline moves along. They have to "
                              "join end to end, and usually start on the outline."));
        connect(m_path, &QComboBox::activated, this, [this] { readFields(); });
        m_form->addRow(tr("Path"), m_path);
        fillPaths();
        break;
    case FeatureKind::Loft:
        break;
    case FeatureKind::Fillet:
        m_size = addField(QStringLiteral("size"), tr("Radius"), 0.0, largestInput, tr(" mm"));
        m_size->setValue(2.0);
        break;
    case FeatureKind::ExtendSurface:
        m_distance =
            addField(QStringLiteral("distance"), tr("Distance"), 0.0, largestInput, tr(" mm"));
        m_distance->setValue(10.0);
        m_distance->setToolTip(tr("How far the surface goes on past each edge, square to it."));
        break;
    case FeatureKind::EdgeFlange: {
        m_distance =
            addField(QStringLiteral("distance"), tr("Length"), 0.0, largestInput, tr(" mm"));
        m_distance->setValue(20.0);
        m_distance->setToolTip(tr("How far the flange goes on past the bend."));
        m_angle = addField(QStringLiteral("angle"), tr("Angle"), 0.0, 180.0, tr("°"));
        m_angle->setValue(90.0);
        m_angle->setToolTip(tr("How far it bends: 90° stands it square to the sheet, and 180° "
                               "folds it right back over the sheet, a hem."));
        m_size = addField(QStringLiteral("size"), tr("Bend radius"), 0.0, largestInput, tr(" mm"));
        m_size->setValue(1.0);
        m_size->setToolTip(tr("The radius inside the bend. 0 bends it sharp."));
        auto* flip = new QPushButton(tr("Bend the Other Way"), this);
        flip->setObjectName(QStringLiteral("flipFlange"));
        flip->setToolTip(tr("Bend toward the other side of the sheet."));
        connect(flip, &QPushButton::clicked, this, [this] {
            m_feature.flipped = !m_feature.flipped;
            readFields();
        });
        m_form->addRow(QString(), flip);
        break;
    }
    case FeatureKind::FlatPattern:
        m_sheet = new QLabel(this);
        m_sheet->setObjectName(QStringLiteral("sheetFacts"));
        m_sheet->setWordWrap(true);
        m_form->addRow(tr("Sheet"), m_sheet);
        m_size = addField(QStringLiteral("size"), tr("K factor"), 0.0, 1.0, QString());
        m_size->setDecimals(3);
        m_size->setSingleStep(0.01);
        m_size->setValue(0.44);
        m_size->setToolTip(tr("Where in the sheet the bends keep their length, as a share of "
                              "its thickness from the inside of the bend: 0.5 is the middle. "
                              "The less, the shorter the flat pattern."));
        {
            auto* lines = new QCheckBox(tr("Bend lines"), this);
            lines->setObjectName(QStringLiteral("bendLines"));
            lines->setToolTip(tr("Divide the face laid flat across the middle of each bend, to "
                                 "show where to bend it. Leave them off for a drawing to cut it "
                                 "from, or the cutter cuts along them too."));
            connect(lines, &QCheckBox::toggled, this, [this](bool on) {
                m_feature.bendLines = on;
                readFields();
            });
            m_form->addRow(QString(), lines);
        }
        break;
    case FeatureKind::FillSurface: {
        auto* smooth = new QCheckBox(tr("Smooth with the faces round it"), this);
        smooth->setObjectName(QStringLiteral("tangentFill"));
        smooth->setToolTip(tr("Fill each gap with a face that meets the faces round it without "
                              "a crease. Otherwise a gap in one plane is filled flat."));
        connect(smooth, &QCheckBox::toggled, this, [this] { readFields(); });
        m_form->addRow(QString(), smooth);
        break;
    }
    case FeatureKind::Chamfer: {
        m_size = addField(QStringLiteral("size"), tr("Distance"), 0.0, largestInput, tr(" mm"));
        m_size->setValue(1.0);
        QDoubleSpinBox* other =
            addField(QStringLiteral("size2"), tr("Other side"), 0.0, largestInput, tr(" mm"));
        other->setValue(0.0);
        other->setToolTip(tr("The distance on the other face at each edge. 0 makes both sides "
                             "the same."));
        break;
    }
    case FeatureKind::Shell:
        m_size =
            addField(QStringLiteral("size"), tr("Wall thickness"), 0.0, largestInput, tr(" mm"));
        m_size->setValue(2.0);
        break;
    case FeatureKind::Mirror:
        m_reference->setToolTip(tr("The plane to mirror in. Click a flat face in the 3D view to "
                                   "mirror in that."));
        m_form->addRow(tr("Plane"), m_reference);
        break;
    case FeatureKind::RectangularPattern:
        m_reference->setToolTip(tr("The direction of the first row. Click an edge or a face in "
                                   "the 3D view to go along that."));
        m_form->addRow(tr("Direction"), m_reference);
        m_count = addCount(QStringLiteral("count"), tr("Count"), 3);
        m_spacing = addField(QStringLiteral("spacing"), tr("Spacing"), -largestInput, largestInput,
                             tr(" mm"));
        m_spacing->setValue(20.0);
        m_reference2 = new QComboBox(this);
        m_reference2->setObjectName(QStringLiteral("reference2"));
        m_reference2->setToolTip(tr("The direction of the columns, or none for one row."));
        connect(m_reference2, &QComboBox::activated, this, [this] { readFields(); });
        m_form->addRow(tr("Second direction"), m_reference2);
        m_count2 = addCount(QStringLiteral("count2"), tr("Count"), 2);
        m_spacing2 = addField(QStringLiteral("spacing2"), tr("Spacing"), -largestInput,
                              largestInput, tr(" mm"));
        m_spacing2->setValue(20.0);
        break;
    case FeatureKind::CircularPattern:
        m_reference->setToolTip(tr("The axis to repeat around. Click a round edge or face, or a "
                                   "straight edge, in the 3D view to go around that."));
        m_form->addRow(tr("Axis"), m_reference);
        m_count = addCount(QStringLiteral("count"), tr("Count"), 4);
        m_angle = addField(QStringLiteral("angle"), tr("Angle"), -360.0, 360.0, tr("°"));
        m_angle->setValue(360.0);
        m_angle->setToolTip(tr("The angle they are spread over. At 360° they go evenly all "
                               "the way round."));
        break;
    case FeatureKind::SurfaceLoft: {
        auto* through = new QListWidget(this);
        through->setObjectName(QStringLiteral("loftSketches"));
        through->setMaximumHeight(120);
        through->setToolTip(tr("The sketches it goes through, in order. All the curves of each "
                               "are joined end to end."));
        m_form->addRow(tr("Through"), through);
        auto* add = new QComboBox(this);
        add->setObjectName(QStringLiteral("addSketch"));
        add->setToolTip(tr("A sketch to go through after the others."));
        connect(add, &QComboBox::activated, this, [this, add](int index) {
            if (index > 0) {
                setSketch(document::ObjectId{add->itemData(index).toULongLong()});
            }
        });
        m_form->addRow(tr("Add"), add);
        auto* remove = new QPushButton(tr("Remove"), this);
        remove->setObjectName(QStringLiteral("removeSketch"));
        remove->setToolTip(tr("Stop going through the sketch chosen in the list, or else the "
                              "last."));
        connect(remove, &QPushButton::clicked, this, [this, through] {
            const int row =
                through->currentRow() >= 0 ? through->currentRow() : through->count() - 1;
            if (row >= 0) {
                setSketch(document::ObjectId{through->item(row)->data(Qt::UserRole).toULongLong()});
            }
        });
        m_form->addRow(QString(), remove);
        break;
    }
    case FeatureKind::SurfaceSweep: {
        auto* curves = new QComboBox(this);
        curves->setObjectName(QStringLiteral("sweepSketch"));
        curves->setToolTip(tr("The sketch whose curves are swept, open or closed."));
        connect(curves, &QComboBox::activated, this, [this] { readFields(); });
        m_form->addRow(tr("Curves"), curves);
        auto* along = new QComboBox(this);
        along->setObjectName(QStringLiteral("sweepPath"));
        along->setToolTip(tr("The sketch whose curves they go along. They have to join end to "
                             "end, and usually start on the curves swept."));
        connect(along, &QComboBox::activated, this, [this] { readFields(); });
        m_form->addRow(tr("Path"), along);
        break;
    }
    case FeatureKind::Rib: {
        auto* line = new QComboBox(this);
        line->setObjectName(QStringLiteral("ribSketch"));
        line->setToolTip(tr("The sketch with the rib's line: an open line beside the body, "
                            "usually on a plane through its middle."));
        connect(line, &QComboBox::activated, this, [this] { readFields(); });
        m_form->addRow(tr("Line"), line);
        m_size = addField(QStringLiteral("size"), tr("Thickness"), 0.0, largestInput, tr(" mm"));
        m_size->setValue(2.0);
        m_size->setToolTip(tr("How thick the rib is, half each side of the sketch's plane."));
        auto* flip = new QPushButton(tr("Flip Direction"), this);
        flip->setObjectName(QStringLiteral("flipRib"));
        flip->setToolTip(tr("Fill toward the body the other way from the line."));
        connect(flip, &QPushButton::clicked, this, [this] {
            m_feature.flipped = !m_feature.flipped;
            readFields();
        });
        m_form->addRow(QString(), flip);
        break;
    }
    case FeatureKind::Web: {
        auto* lines = new QComboBox(this);
        lines->setObjectName(QStringLiteral("ribSketch"));
        lines->setToolTip(tr("The sketch with the web's lines: open lines over the body, or "
                             "across a hollow in it, usually on the plane of its rim."));
        connect(lines, &QComboBox::activated, this, [this] { readFields(); });
        m_form->addRow(tr("Lines"), lines);
        m_size = addField(QStringLiteral("size"), tr("Thickness"), 0.0, largestInput, tr(" mm"));
        m_size->setValue(2.0);
        m_size->setToolTip(tr("How thick each wall is, half each side of its line."));
        m_distance =
            addField(QStringLiteral("distance"), tr("Depth"), 0.0, largestInput, tr(" mm"));
        m_distance->setValue(10.0);
        m_distance->setToolTip(tr("How far the walls reach from the sketch's plane: into the "
                                  "body, the way the sketch is looked at from."));
        auto* flip = new QPushButton(tr("Flip Direction"), this);
        flip->setObjectName(QStringLiteral("flipWeb"));
        flip->setToolTip(tr("Reach out of the sketch's plane the other way."));
        connect(flip, &QPushButton::clicked, this, [this] {
            m_feature.flipped = !m_feature.flipped;
            readFields();
        });
        m_form->addRow(QString(), flip);
        break;
    }
    case FeatureKind::PathPattern: {
        m_path = new QComboBox(this);
        m_path->setObjectName(QStringLiteral("path"));
        m_path->setToolTip(tr("The sketch whose curves the copies go along. They have to join "
                              "end to end, open or closed."));
        connect(m_path, &QComboBox::activated, this, [this] { readFields(); });
        m_form->addRow(tr("Path"), m_path);
        fillPaths();
        m_count = addCount(QStringLiteral("count"), tr("Count"), 4);
        auto* fill = new QCheckBox(tr("Spread over the whole path"), this);
        fill->setObjectName(QStringLiteral("fillPath"));
        fill->setToolTip(tr("From one end of the path to the other, or evenly all the way round "
                            "a closed one, rather than a set distance apart."));
        connect(fill, &QCheckBox::toggled, this, [this] { readFields(); });
        m_form->addRow(QString(), fill);
        m_spacing =
            addField(QStringLiteral("spacing"), tr("Spacing"), 0.0, largestInput, tr(" mm"));
        m_spacing->setValue(20.0);
        m_spacing->setToolTip(tr("How far apart they are, measured along the path."));
        auto* turn = new QCheckBox(tr("Turn with the path"), this);
        turn->setObjectName(QStringLiteral("turnWithPath"));
        turn->setToolTip(tr("Turn each copy as the path turns, rather than only moving it."));
        connect(turn, &QCheckBox::toggled, this, [this] { readFields(); });
        m_form->addRow(QString(), turn);
        auto* flip = new QPushButton(tr("Flip Direction"), this);
        flip->setObjectName(QStringLiteral("flipPath"));
        flip->setToolTip(tr("Start from the path's other end, or go the other way round a "
                            "closed path."));
        connect(flip, &QPushButton::clicked, this, [this] {
            m_feature.flipped = !m_feature.flipped;
            readFields();
        });
        m_form->addRow(QString(), flip);
        break;
    }
    case FeatureKind::Hole:
        m_holeKind = new QComboBox(this);
        m_holeKind->setObjectName(QStringLiteral("holeKind"));
        m_holeKind->addItem(tr("Simple"), static_cast<int>(document::HoleKind::Simple));
        m_holeKind->addItem(tr("Counterbore"), static_cast<int>(document::HoleKind::Counterbore));
        m_holeKind->addItem(tr("Countersink"), static_cast<int>(document::HoleKind::Countersink));
        connect(m_holeKind, &QComboBox::activated, this, [this] { readFields(); });
        m_form->addRow(tr("Type"), m_holeKind);
        m_size = addField(QStringLiteral("size"), tr("Diameter"), 0.0, largestInput, tr(" mm"));
        m_size->setValue(5.0);
        m_throughAll = new QCheckBox(tr("Through all"), this);
        m_throughAll->setObjectName(QStringLiteral("throughAll"));
        m_throughAll->setToolTip(tr("Right through the body, with a flat end."));
        connect(m_throughAll, &QCheckBox::toggled, this, [this] { readFields(); });
        m_form->addRow(QString(), m_throughAll);
        m_distance =
            addField(QStringLiteral("distance"), tr("Depth"), 0.0, largestInput, tr(" mm"));
        m_distance->setValue(10.0);
        m_tipAngle = addField(QStringLiteral("tipAngle"), tr("Tip angle"), 1.0, 180.0, tr("°"));
        m_tipAngle->setValue(118.0);
        m_tipAngle->setToolTip(tr("The point a drill leaves at the bottom. 180° is flat."));
        m_headDiameter = addField(QStringLiteral("headDiameter"), tr("Head diameter"), 0.0,
                                  largestInput, tr(" mm"));
        m_headDiameter->setValue(10.0);
        m_headDepth =
            addField(QStringLiteral("headDepth"), tr("Head depth"), 0.0, largestInput, tr(" mm"));
        m_headDepth->setValue(3.0);
        m_countersinkAngle = addField(QStringLiteral("countersinkAngle"), tr("Countersink angle"),
                                      1.0, 179.0, tr("°"));
        m_countersinkAngle->setValue(90.0);
        m_flip = new QPushButton(tr("Flip Direction"), this);
        m_flip->setObjectName(QStringLiteral("flip"));
        m_flip->setToolTip(tr("Drill the other way: toward the side the sketch is seen from."));
        connect(m_flip, &QPushButton::clicked, this, [this] {
            m_feature.flipped = !m_feature.flipped;
            readFields();
        });
        m_form->addRow(QString(), m_flip);
        break;
    case FeatureKind::Plane:
        m_planeKind = new QComboBox(this);
        m_planeKind->setObjectName(QStringLiteral("planeKind"));
        m_planeKind->addItem(tr("Offset"), static_cast<int>(document::PlaneKind::Offset));
        m_planeKind->addItem(tr("At Angle"), static_cast<int>(document::PlaneKind::AtAngle));
        m_planeKind->addItem(tr("Midplane"), static_cast<int>(document::PlaneKind::Midplane));
        m_planeKind->addItem(tr("Tangent"), static_cast<int>(document::PlaneKind::Tangent));
        m_planeKind->addItem(tr("Three Points"),
                             static_cast<int>(document::PlaneKind::ThreePoints));
        m_planeKind->addItem(tr("Along Path"), static_cast<int>(document::PlaneKind::AlongPath));
        m_planeKind->setToolTip(tr("Parallel to a plane at a distance; through an axis at an "
                                   "angle to a plane; halfway between two planes; or touching "
                                   "a round face."));
        connect(m_planeKind, &QComboBox::activated, this, [this] { readFields(); });
        m_form->addRow(tr("Type"), m_planeKind);
        m_reference->setToolTip(tr("What the plane is placed against. Click a flat face in the "
                                   "3D view to place it against that."));
        m_form->addRow(tr("From"), m_reference);
        m_distance = addField(QStringLiteral("distance"), tr("Offset"), -largestInput, largestInput,
                              tr(" mm"));
        m_distance->setValue(20.0);
        m_distance->setToolTip(tr("How far from it, along its normal. Negative goes the other "
                                  "way."));
        m_planeSecond = new QComboBox(this);
        m_planeSecond->setObjectName(QStringLiteral("planeSecond"));
        connect(m_planeSecond, &QComboBox::activated, this, [this] { readFields(); });
        m_form->addRow(tr("Axis"), m_planeSecond);
        m_angle = addField(QStringLiteral("angle"), tr("Angle"), -360.0, 360.0, tr("°"));
        m_angle->setValue(45.0);
        m_angle->setToolTip(tr("How far it is turned about the axis from the plane it is "
                               "placed against."));
        fillPlaneSecond();
        {
            auto* path = new QComboBox(this);
            path->setObjectName(QStringLiteral("planePath"));
            path->setToolTip(tr("The sketch whose curves, joined end to end, the plane stands "
                                "square to."));
            connect(path, &QComboBox::activated, this, [this] { readFields(); });
            m_form->addRow(tr("Path"), path);
            QDoubleSpinBox* position =
                addField(QStringLiteral("pathPosition"), tr("Along"), 0.0, 1.0, QString());
            position->setDecimals(3);
            position->setSingleStep(0.05);
            position->setValue(0.5);
            position->setToolTip(tr("How far along the path: 0 at its start, 1 at its end."));
            auto* flip = new QPushButton(tr("Flip Direction"), this);
            flip->setObjectName(QStringLiteral("flipPlanePath"));
            flip->setToolTip(tr("Measure from the other end of the path."));
            connect(flip, &QPushButton::clicked, this, [this] {
                m_feature.flipped = !m_feature.flipped;
                readFields();
            });
            m_form->addRow(QString(), flip);
        }
        break;
    case FeatureKind::Axis:
        m_axisKind = new QComboBox(this);
        m_axisKind->setObjectName(QStringLiteral("axisKind"));
        m_axisKind->addItem(tr("Along"), static_cast<int>(document::AxisKind::Along));
        m_axisKind->addItem(tr("Where Two Planes Meet"),
                            static_cast<int>(document::AxisKind::TwoPlanes));
        m_axisKind->addItem(tr("Through Two Points"),
                            static_cast<int>(document::AxisKind::TwoPoints));
        m_axisKind->setToolTip(tr("Along an axis, an edge, or a face; or the line where two "
                                  "planes meet."));
        connect(m_axisKind, &QComboBox::activated, this, [this] { readFields(); });
        m_form->addRow(tr("Type"), m_axisKind);
        m_reference->setToolTip(tr("What the axis runs along. Click a straight edge, a round "
                                   "edge or face, or a flat face to stand square to, in the 3D "
                                   "view."));
        m_form->addRow(tr("Along"), m_reference);
        m_planeSecond = new QComboBox(this);
        m_planeSecond->setObjectName(QStringLiteral("planeSecond"));
        m_planeSecond->setToolTip(tr("The second plane. Click a second flat face in the 3D view "
                                     "to take that."));
        connect(m_planeSecond, &QComboBox::activated, this, [this] { readFields(); });
        m_form->addRow(tr("And"), m_planeSecond);
        fillPlaneSecond();
        break;
    case FeatureKind::Point: {
        auto* how = new QComboBox(this);
        how->setObjectName(QStringLiteral("pointKind"));
        how->addItem(tr("At a Corner"), static_cast<int>(document::PointKind::Corner));
        how->addItem(tr("At the Center"), static_cast<int>(document::PointKind::Center));
        how->addItem(tr("Where an Edge Crosses a Plane"),
                     static_cast<int>(document::PointKind::EdgeAndPlane));
        how->addItem(tr("Where Three Planes Meet"),
                     static_cast<int>(document::PointKind::ThreePlanes));
        how->setToolTip(tr("At a corner of a body; at the center of a round edge or face; "
                           "where an edge crosses a plane; or where three planes meet."));
        connect(how, &QComboBox::activated, this, [this] { readFields(); });
        m_form->addRow(tr("Type"), how);
        auto* part = new QComboBox(this);
        part->setObjectName(QStringLiteral("pointPart"));
        part->setToolTip(tr("What of a body the point is placed at. Click it in the 3D view."));
        m_form->addRow(tr("At"), part);
        for (const char* name : {"pointPlane", "pointPlane2", "pointPlane3"}) {
            auto* plane = new QComboBox(this);
            plane->setObjectName(QString::fromLatin1(name));
            plane->setToolTip(tr("An origin plane, or a construction plane."));
            connect(plane, &QComboBox::activated, this, [this] { readFields(); });
            m_form->addRow(tr("Plane"), plane);
        }
        fillPointPart();
        fillPointPlanes();
        break;
    }
    case FeatureKind::OffsetFace:
        m_distance = addField(QStringLiteral("distance"), tr("Distance"), -largestInput,
                              largestInput, tr(" mm"));
        m_distance->setValue(2.0);
        m_distance->setToolTip(tr("How far the faces move along their normals. Positive adds "
                                  "material; negative takes it away, and makes a hole wider."));
        break;
    case FeatureKind::MoveFace:
        m_reference->setToolTip(tr("The direction to move the faces in."));
        connect(m_reference, &QComboBox::activated, this, [this] { m_directionChosen = true; });
        m_form->addRow(tr("Direction"), m_reference);
        m_distance = addField(QStringLiteral("distance"), tr("Distance"), -largestInput,
                              largestInput, tr(" mm"));
        m_distance->setValue(5.0);
        m_distance->setToolTip(tr("How far to move them. Negative goes the other way."));
        break;
    case FeatureKind::Draft:
        m_reference->setToolTip(tr("The plane the faces turn about, where the body keeps its "
                                   "size. Its normal is the way the body narrows, as a part "
                                   "comes out of a mold."));
        m_form->addRow(tr("Plane"), m_reference);
        m_angle = addField(QStringLiteral("angle"), tr("Angle"), -88.0, 88.0, tr("°"));
        m_angle->setValue(3.0);
        m_angle->setToolTip(tr("How far the faces tilt. Negative tilts them the other way."));
        break;
    case FeatureKind::SplitBody:
    case FeatureKind::SplitFace:
    case FeatureKind::ReplaceFace:
    case FeatureKind::TrimSurface: {
        const bool faces = kind == FeatureKind::SplitFace || kind == FeatureKind::TrimSurface;
        const bool replace = kind == FeatureKind::ReplaceFace;
        auto* with = new QComboBox(this);
        with->setObjectName(QStringLiteral("splitWith"));
        with->addItem(tr("Plane"), SplitPlane);
        with->addItem(tr("Sketch"), SplitSketch);
        with->addItem(tr("Surface or body"), SplitTool);
        with->setToolTip(replace ? tr("Carry the body on to, or cut it back to, a plane; the "
                                      "curves of a sketch pulled straight through; or a "
                                      "surface, or the faces of another body.")
                         : faces ? tr("Divide the faces along a plane; along the curves of a "
                                      "sketch, pulled straight through the body; or where a "
                                      "surface, or the faces of another body, cross them.")
                                 : tr("Cut along a plane; along the curves of a sketch, pulled "
                                      "straight through the body; or with a surface, or the "
                                      "faces of another body."));
        connect(with, &QComboBox::activated, this, [this] { readFields(); });
        m_form->addRow(replace ? tr("Up to") : tr("Split with"), with);
        m_reference->setToolTip(replace ? tr("The plane the faces are moved to: an origin plane "
                                             "or a construction plane.")
                                : faces ? tr("The plane to divide the faces along: an origin "
                                             "plane or a construction plane.")
                                        : tr("The plane to cut along: an origin plane or a "
                                             "construction plane."));
        m_form->addRow(tr("Along"), m_reference);
        auto* sketch = new QComboBox(this);
        sketch->setObjectName(QStringLiteral("splitSketch"));
        sketch->setToolTip(replace ? tr("The sketch whose curves, pulled straight through the "
                                        "body, the faces are moved to. They have to reach right "
                                        "across where the faces go.")
                           : faces ? tr("The sketch whose curves the faces are divided along. They "
                                        "are pulled straight through the body, and have to reach "
                                        "right across the faces.")
                                   : tr("The sketch whose curves the body is cut along. They are "
                                        "pulled straight through the body, and have to reach "
                                        "right across it."));
        connect(sketch, &QComboBox::activated, this, [this] { readFields(); });
        m_form->addRow(tr("Sketch"), sketch);
        auto* tool = new QComboBox(this);
        tool->setObjectName(QStringLiteral("splitTool"));
        tool->setToolTip(replace ? tr("The surface, or the body whose faces, the faces are moved "
                                      "to. It has to reach right across where they go.")
                                 : tr("The surface, or the body whose faces, the body is cut "
                                      "with. Click it in the 3D view to pick it."));
        connect(tool, &QComboBox::activated, this, [this] { readFields(); });
        m_form->addRow(tr("With"), tool);
        if (kind == FeatureKind::TrimSurface) {
            auto* flip = new QPushButton(tr("Keep Other Side"), this);
            flip->setObjectName(QStringLiteral("flipTrim"));
            flip->setToolTip(tr("Keep what is on the other side of the cutter, and cut away "
                                "what was kept."));
            connect(flip, &QPushButton::clicked, this, [this] {
                m_feature.flipped = !m_feature.flipped;
                readFields();
            });
            m_form->addRow(QString(), flip);
        }
        break;
    }
    case FeatureKind::Repair:
        m_size =
            addField(QStringLiteral("size"), tr("Close gaps up to"), 0.000001, 10.0, tr(" mm"));
        m_size->setDecimals(4);
        m_size->setValue(0.01);
        m_size->setToolTip(tr("Edges of faces closer than this are sewn together. Larger closes "
                              "wider gaps, but can join edges that are meant to stay apart."));
        break;
    case FeatureKind::DeleteFace:
        break;
    }
    if (copies(kind) || kind == FeatureKind::Plane || kind == FeatureKind::Axis ||
        kind == FeatureKind::MoveFace || kind == FeatureKind::Draft ||
        kind == FeatureKind::SplitBody || kind == FeatureKind::SplitFace ||
        kind == FeatureKind::ReplaceFace || kind == FeatureKind::TrimSurface) {
        fillReferences();
        fillSources();
    }

    m_errorLabel = new QLabel(this);
    // "errorText" is what the theme's style sheet colors as an error.
    m_errorLabel->setObjectName(QStringLiteral("errorText"));
    m_errorLabel->setWordWrap(true);
    m_errorLabel->hide();
    layout->addWidget(m_errorLabel);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    m_okButton = buttons->button(QDialogButtonBox::Ok);
    m_okButton->setDefault(true);
    connect(buttons, &QDialogButtonBox::accepted, this, [this] {
        if (m_okButton->isEnabled()) {
            emit accepted();
        }
    });
    connect(buttons, &QDialogButtonBox::rejected, this, &FeaturePanel::canceled);
    layout->addWidget(buttons);
    layout->addStretch(1);

    m_filling = false;
    readFields();
}

QDoubleSpinBox* FeaturePanel::addField(const QString& name, const QString& label, double minimum,
                                       double maximum, const QString& suffix) {
    // Each value can be worked out from parameters.
    auto* box = new ExpressionBox(
        [this](const QString& expression) {
            return m_document->evaluate(expression.toStdString());
        },
        this);
    box->setObjectName(name);
    box->setRange(minimum, maximum);
    box->setDecimals(3);
    box->setSuffix(suffix);
    box->setKeyboardTracking(false);
    connect(box, &QDoubleSpinBox::valueChanged, this, [this] { readFields(); });
    m_form->addRow(label, box);
    return box;
}

QSpinBox* FeaturePanel::addCount(const QString& name, const QString& label, int value) {
    auto* box = new QSpinBox(this);
    box->setObjectName(name);
    box->setRange(1, 1000);
    box->setValue(value);
    box->setKeyboardTracking(false);
    connect(box, &QSpinBox::valueChanged, this, [this] { readFields(); });
    m_form->addRow(label, box);
    return box;
}

void FeaturePanel::fillSources() {
    if (m_sources == nullptr) {
        return;
    }
    const QSignalBlocker blocker(m_sources);
    m_sources->clear();
    const document::ObjectId body{m_body->currentData().toULongLong()};
    // The pulls and revolves that make or change the body, in the order they are applied, up
    // to the one being edited.
    for (const document::ObjectId id : m_document->timeline()) {
        if (id == m_feature.id && m_feature.id.isValid()) {
            break;
        }
        const document::Feature* feature = m_document->findFeature(id);
        if (feature == nullptr || feature->body != body ||
            (feature->kind != FeatureKind::Pull && feature->kind != FeatureKind::Revolve)) {
            continue;
        }
        auto* item = new QListWidgetItem(QString::fromStdString(feature->name), m_sources);
        item->setData(Qt::UserRole, QVariant::fromValue<qulonglong>(feature->id.value));
        item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsUserCheckable);
        const bool checked = std::find(m_feature.sources.begin(), m_feature.sources.end(),
                                       feature->id) != m_feature.sources.end();
        item->setCheckState(checked ? Qt::Checked : Qt::Unchecked);
    }
}

void FeaturePanel::fillReferences() {
    if (m_reference == nullptr) {
        return;
    }
    const QString was = m_reference->currentData().toString();
    const QSignalBlocker blocker(m_reference);
    m_reference->clear();
    const bool twoPlanes =
        m_feature.kind == FeatureKind::Axis && m_feature.axisKind == document::AxisKind::TwoPlanes;
    const bool mirror =
        m_feature.kind == FeatureKind::Mirror || m_feature.kind == FeatureKind::Plane ||
        m_feature.kind == FeatureKind::Draft || m_feature.kind == FeatureKind::SplitBody ||
        m_feature.kind == FeatureKind::SplitFace || m_feature.kind == FeatureKind::TrimSurface ||
        m_feature.kind == FeatureKind::ReplaceFace || twoPlanes;
    if (mirror) {
        m_reference->addItem(tr("XY Plane"), QStringLiteral("XY"));
        m_reference->addItem(tr("XZ Plane"), QStringLiteral("XZ"));
        m_reference->addItem(tr("YZ Plane"), QStringLiteral("YZ"));
        // A plane can be placed against another construction plane too, and a body drafted
        // about one or split along one.
        if (m_feature.kind == FeatureKind::Plane || m_feature.kind == FeatureKind::Draft ||
            m_feature.kind == FeatureKind::SplitBody || m_feature.kind == FeatureKind::SplitFace ||
            m_feature.kind == FeatureKind::TrimSurface ||
            m_feature.kind == FeatureKind::ReplaceFace || twoPlanes) {
            addConstruction(m_reference, FeatureKind::Plane);
        }
    } else {
        m_reference->addItem(tr("X Axis"), QStringLiteral("X"));
        m_reference->addItem(tr("Y Axis"), QStringLiteral("Y"));
        m_reference->addItem(tr("Z Axis"), QStringLiteral("Z"));
    }
    // A mirror can be in a construction plane, and a pattern go along or around a
    // construction axis.
    if (m_feature.kind == FeatureKind::Mirror) {
        addConstruction(m_reference, FeatureKind::Plane);
    } else if (m_feature.kind == FeatureKind::RectangularPattern ||
               m_feature.kind == FeatureKind::CircularPattern ||
               m_feature.kind == FeatureKind::MoveFace) {
        addConstruction(m_reference, FeatureKind::Axis);
    }
    if (m_feature.kind == FeatureKind::MoveFace) {
        // Square to the first face picked, or along its axis if it is round.
        if (!m_feature.faces.empty()) {
            m_reference->addItem(tr("Square to the first face"),
                                 QString::fromStdString(m_feature.faces.front()));
        }
        // What the user chose stays; LCAD's guess follows the faces picked.
        int index = m_filling || !m_directionChosen ? -1 : m_reference->findData(was);
        if (index < 0) {
            index = m_reference->findData(QString::fromStdString(m_feature.reference));
        }
        // A face that was the direction and is no longer the first: the first one now is.
        if (index < 0 && !m_feature.faces.empty() &&
            std::find(m_feature.faces.begin(), m_feature.faces.end(), m_feature.reference) !=
                m_feature.faces.end()) {
            index = m_reference->count() - 1;
        }
        m_reference->setCurrentIndex(index >= 0 ? index : 0);
        return;
    }
    // What was picked in the 3D view, or what an existing feature refers to.
    std::string picked = m_pickedName;
    QString description = m_pickedDescription;
    const bool named = !m_feature.reference.empty() &&
                       m_reference->findData(QString::fromStdString(m_feature.reference)) < 0;
    if (picked.empty() && named) {
        picked = m_feature.reference;
        description = mirror ? tr("Picked face") : tr("Picked edge or face");
    }
    if (!picked.empty()) {
        m_reference->addItem(description, QString::fromStdString(picked));
    }
    // While a feature is being shown, what it refers to; after that, what the user chose.
    int index = m_filling ? -1 : m_reference->findData(was);
    if (!m_pickedName.empty()) {
        index = m_reference->count() - 1;
    } else if (index < 0) {
        index = m_reference->findData(QString::fromStdString(m_feature.reference));
    }
    const int fallback = m_feature.kind == FeatureKind::Mirror ? 2 : 0;
    m_reference->setCurrentIndex(index >= 0 ? index : fallback);
    if (m_reference2 != nullptr) {
        const QString second = m_reference2->count() > 0 && !m_filling
                                   ? m_reference2->currentData().toString()
                                   : QString::fromStdString(m_feature.reference2);
        const QSignalBlocker blocker2(m_reference2);
        m_reference2->clear();
        m_reference2->addItem(tr("None"), QString());
        m_reference2->addItem(tr("X Axis"), QStringLiteral("X"));
        m_reference2->addItem(tr("Y Axis"), QStringLiteral("Y"));
        m_reference2->addItem(tr("Z Axis"), QStringLiteral("Z"));
        addConstruction(m_reference2, FeatureKind::Axis);
        const int at = m_reference2->findData(second);
        m_reference2->setCurrentIndex(at >= 0 ? at : 0);
    }
}

void FeaturePanel::addConstruction(QComboBox* box, FeatureKind kind) const {
    // Those that are there at this point in the timeline: before the feature being edited.
    for (const document::Feature& feature : m_document->features()) {
        if (feature.kind != kind || feature.id == m_feature.id) {
            continue;
        }
        const bool placed =
            kind == FeatureKind::Plane  ? m_document->planeState(feature.id).has_value()
            : kind == FeatureKind::Axis ? m_document->axisState(feature.id).has_value()
                                        : m_document->pointState(feature.id).has_value();
        if (placed) {
            const char* prefix = kind == FeatureKind::Plane  ? "plane:"
                                 : kind == FeatureKind::Axis ? "axis:"
                                                             : "point:";
            box->addItem(QString::fromStdString(feature.name),
                         QString::fromLatin1(prefix) + QString::number(feature.id.value));
        }
    }
}

void FeaturePanel::setPickedReference(document::ObjectId body, const std::string& name,
                                      const QString& description) {
    if (m_feature.kind == FeatureKind::Point) {
        m_pickedBody = body;
        m_pickedName = name;
        m_pickedDescription = description;
        fillPointPart();
        readFields();
        return;
    }
    if (m_reference == nullptr) {
        return;
    }
    if (body.isValid() && m_body != nullptr) {
        const int index = m_body->findData(QVariant::fromValue<qulonglong>(body.value));
        if (index >= 0 && index != m_body->currentIndex()) {
            m_body->setCurrentIndex(index);
            m_feature.sources.clear();
        }
    }
    // A midplane's second face: the first is already picked.
    const bool secondPlane = (m_planeKind != nullptr && static_cast<document::PlaneKind>(
                                                            m_planeKind->currentData().toInt()) ==
                                                            document::PlaneKind::Midplane) ||
                             (m_axisKind != nullptr &&
                              static_cast<document::AxisKind>(m_axisKind->currentData().toInt()) ==
                                  document::AxisKind::TwoPlanes);
    if (secondPlane && !m_pickedName.empty()) {
        m_pickedBody = body;
        m_secondName = name;
        m_secondDescription = description;
        fillPlaneSecond();
        readFields();
        return;
    }
    m_pickedName = name;
    m_pickedDescription = description;
    m_pickedBody = body;
    fillReferences();
    readFields();
}

void FeaturePanel::setPickedEdge(document::ObjectId body, const std::string& name,
                                 const QString& description) {
    if (m_planeSecond == nullptr) {
        return;
    }
    m_pickedBody = body;
    m_secondName = name;
    m_secondDescription = description;
    fillPlaneSecond();
    readFields();
}

bool FeaturePanel::takesPoints() const {
    return (m_planeKind != nullptr &&
            static_cast<document::PlaneKind>(m_planeKind->currentData().toInt()) ==
                document::PlaneKind::ThreePoints) ||
           (m_axisKind != nullptr &&
            static_cast<document::AxisKind>(m_axisKind->currentData().toInt()) ==
                document::AxisKind::TwoPoints);
}

void FeaturePanel::setPickedPoint(document::ObjectId body, const std::string& name,
                                  const QString& description) {
    if (!takesPoints()) {
        return;
    }
    // A construction point is of no body: it goes with the corners of any. A corner of a body
    // goes with construction points, and with the corners of its own body only.
    if (!body.isValid()) {
        body = m_pointsBody;
    } else if (!m_pointsBody.isValid()) {
        m_pointsBody = body;
    }
    if (body != m_pointsBody) {
        m_points.clear();
        m_pointDescriptions.clear();
        m_pointsBody = body;
    }
    if (std::find(m_points.begin(), m_points.end(), name) != m_points.end()) {
        return;
    }
    const std::size_t needed = m_feature.kind == FeatureKind::Plane ? 3 : 2;
    if (m_points.size() >= needed) {
        m_points.erase(m_points.begin());
        m_pointDescriptions.erase(m_pointDescriptions.begin());
    }
    m_points.push_back(name);
    m_pointDescriptions.push_back(description);
    readFields();
}

void FeaturePanel::fillPointPart() {
    auto* part = findChild<QComboBox*>(QStringLiteral("pointPart"));
    if (part == nullptr) {
        return;
    }
    const QSignalBlocker blocker(part);
    part->clear();
    if (!m_pickedName.empty()) {
        part->addItem(m_pickedDescription, QString::fromStdString(m_pickedName));
    }
}

void FeaturePanel::fillPointPlanes() {
    const std::string wanted[] = {m_feature.pointKind == document::PointKind::ThreePlanes
                                      ? m_feature.reference
                                      : m_feature.reference2,
                                  m_feature.reference2, m_feature.reference3};
    const char* fallback[] = {"XY", "XZ", "YZ"};
    const char* names[] = {"pointPlane", "pointPlane2", "pointPlane3"};
    for (int i = 0; i < 3; ++i) {
        auto* box = findChild<QComboBox*>(QString::fromLatin1(names[i]));
        if (box == nullptr) {
            return;
        }
        const QString was = box->count() > 0 && !m_filling ? box->currentData().toString()
                                                           : QString::fromStdString(wanted[i]);
        const QSignalBlocker blocker(box);
        box->clear();
        box->addItem(tr("XY Plane"), QStringLiteral("XY"));
        box->addItem(tr("XZ Plane"), QStringLiteral("XZ"));
        box->addItem(tr("YZ Plane"), QStringLiteral("YZ"));
        addConstruction(box, FeatureKind::Plane);
        int at = box->findData(was);
        if (at < 0) {
            at = box->findData(QString::fromLatin1(fallback[i]));
        }
        box->setCurrentIndex(at);
    }
}

void FeaturePanel::fillPlaneSecond() {
    if (m_planeSecond == nullptr) {
        return;
    }
    // What the second reference is: an axis to turn about, a second plane, or nothing.
    bool axes = false;
    bool planes = false;
    if (m_planeKind != nullptr) {
        const auto kind = static_cast<document::PlaneKind>(m_planeKind->currentData().toInt());
        axes = kind == document::PlaneKind::AtAngle;
        planes = kind == document::PlaneKind::Midplane;
    } else if (m_axisKind != nullptr) {
        planes = static_cast<document::AxisKind>(m_axisKind->currentData().toInt()) ==
                 document::AxisKind::TwoPlanes;
    }
    const QString was = m_planeSecond->count() > 0 && !m_filling
                            ? m_planeSecond->currentData().toString()
                            : QString::fromStdString(m_feature.reference2);
    const QSignalBlocker blocker(m_planeSecond);
    m_planeSecond->clear();
    if (axes) {
        m_planeSecond->addItem(tr("X Axis"), QStringLiteral("X"));
        m_planeSecond->addItem(tr("Y Axis"), QStringLiteral("Y"));
        m_planeSecond->addItem(tr("Z Axis"), QStringLiteral("Z"));
        addConstruction(m_planeSecond, FeatureKind::Axis);
    } else if (planes) {
        m_planeSecond->addItem(tr("XY Plane"), QStringLiteral("XY"));
        m_planeSecond->addItem(tr("XZ Plane"), QStringLiteral("XZ"));
        m_planeSecond->addItem(tr("YZ Plane"), QStringLiteral("YZ"));
        addConstruction(m_planeSecond, FeatureKind::Plane);
    }
    // What was picked in the 3D view, or what an existing feature refers to.
    std::string picked = m_secondName;
    QString description = m_secondDescription;
    if (picked.empty() && !m_feature.reference2.empty() &&
        m_planeSecond->findData(QString::fromStdString(m_feature.reference2)) < 0 &&
        (axes || planes)) {
        picked = m_feature.reference2;
        description = axes ? tr("Picked edge") : tr("Picked face");
    }
    if (!picked.empty() && (axes || planes)) {
        m_planeSecond->addItem(description, QString::fromStdString(picked));
    }
    int index = m_planeSecond->findData(was);
    if (!m_secondName.empty()) {
        index = m_planeSecond->count() - 1;
    }
    m_planeSecond->setCurrentIndex(index >= 0 ? index : 0);
}

void FeaturePanel::fillTools() {
    if (m_tools == nullptr) {
        return;
    }
    const QSignalBlocker blocker(m_tools);
    m_tools->clear();
    const document::ObjectId target{m_body->count() > 0 ? m_body->currentData().toULongLong() : 0};
    for (const document::Body& body : m_document->bodies()) {
        if (body.shape.isNull() || body.id == target) {
            continue;
        }
        auto* item = new QListWidgetItem(QString::fromStdString(body.name), m_tools);
        item->setData(Qt::UserRole, QVariant::fromValue<qulonglong>(body.id.value));
        item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsUserCheckable);
        const bool checked = std::find(m_feature.tools.begin(), m_feature.tools.end(), body.id) !=
                             m_feature.tools.end();
        item->setCheckState(checked ? Qt::Checked : Qt::Unchecked);
    }
}

void FeaturePanel::fillTurnAxes() {
    if (m_turnAxis == nullptr) {
        return;
    }
    const QSignalBlocker blocker(m_turnAxis);
    m_turnAxis->clear();
    if (m_feature.kind == FeatureKind::MoveBody) {
        m_turnAxis->addItem(tr("None"), QString());
    }
    m_turnAxis->addItem(tr("X Axis"), QStringLiteral("X"));
    m_turnAxis->addItem(tr("Y Axis"), QStringLiteral("Y"));
    m_turnAxis->addItem(tr("Z Axis"), QStringLiteral("Z"));
    addConstruction(m_turnAxis, FeatureKind::Axis);
    int index = m_turnAxis->findData(QString::fromStdString(m_feature.reference));
    if (index < 0 && m_feature.kind == FeatureKind::Coil) {
        index = m_turnAxis->findData(QStringLiteral("Z"));
    }
    m_turnAxis->setCurrentIndex(index >= 0 ? index : 0);
}

void FeaturePanel::fillPaths() {
    if (m_path == nullptr) {
        return;
    }
    const QSignalBlocker blocker(m_path);
    m_path->clear();
    // A surface pull chooses its own sketch here; a path is any sketch but the profile's.
    const bool own = m_feature.kind == FeatureKind::SurfacePull ||
                     m_feature.kind == FeatureKind::SurfaceRevolve ||
                     m_feature.kind == FeatureKind::Text;
    for (const document::SketchItem& sketch : m_document->sketches()) {
        if (own || sketch.id != m_feature.sketch) {
            m_path->addItem(QString::fromStdString(sketch.name),
                            QVariant::fromValue<qulonglong>(sketch.id.value));
        }
    }
    int index = m_path->findData(
        QVariant::fromValue<qulonglong>((own ? m_feature.sketch : m_feature.pathSketch).value));
    if (index < 0) {
        // A path is usually open, so a sketch with no closed outline is the likeliest one; and
        // of those, the one drawn last.
        for (int i = m_path->count() - 1; i >= 0 && index < 0; --i) {
            const document::SketchItem* sketch =
                m_document->findSketch(document::ObjectId{m_path->itemData(i).toULongLong()});
            if (sketch != nullptr && sketch->geometry.profiles().empty()) {
                index = i;
            }
        }
    }
    m_path->setCurrentIndex(index >= 0 ? index : m_path->count() - 1);
}

void FeaturePanel::fillSketches() {
    if (m_sketch == nullptr) {
        return;
    }
    const QSignalBlocker blocker(m_sketch);
    m_sketch->clear();
    // Sketches with points to drill at.
    for (const document::SketchItem& sketch : m_document->sketches()) {
        const auto& entities = sketch.geometry.entities();
        const bool hasPoints =
            std::any_of(entities.begin(), entities.end(), [&sketch](const sketch::Entity& e) {
                return e.kind == sketch::EntityKind::Point && e.owner == 0 && !e.construction &&
                       e.id != sketch.geometry.origin();
            });
        if (hasPoints || sketch.id == m_feature.sketch) {
            m_sketch->addItem(QString::fromStdString(sketch.name),
                              QVariant::fromValue<qulonglong>(sketch.id.value));
        }
    }
    const int index = m_sketch->findData(QVariant::fromValue<qulonglong>(m_feature.sketch.value));
    m_sketch->setCurrentIndex(index >= 0 ? index : 0);
}

bool FeaturePanel::goesToFace() const {
    return m_extent != nullptr &&
           (m_extent->currentIndex() == ToFace || m_extent->currentIndex() == Wrapped);
}

void FeaturePanel::setExtentFace(document::ObjectId body, const std::string& face,
                                 const QString& description) {
    if (m_extent == nullptr) {
        return;
    }
    m_pickedBody = body;
    m_pickedName = face;
    m_pickedDescription = description;
    readFields();
}

void FeaturePanel::togglePoint(document::ObjectId sketch, sketch::EntityId point) {
    if (m_feature.kind != FeatureKind::Hole) {
        return;
    }
    if (sketch != m_feature.sketch) {
        setSketch(sketch);
        m_feature.points = {point};
    } else if (const document::SketchItem* item = m_document->findSketch(sketch)) {
        std::vector<sketch::EntityId> points = document::holePoints(m_feature, *item);
        const auto found = std::find(points.begin(), points.end(), point);
        if (found == points.end()) {
            points.push_back(point);
        } else if (points.size() > 1) {
            // A hole feature has one point at least, and none would mean its usual ones.
            points.erase(found);
        }
        m_feature.points = std::move(points);
    }
    readFields();
}

void FeaturePanel::setSketch(document::ObjectId sketch) {
    if (m_feature.kind == FeatureKind::SurfaceLoft) {
        // A sketch not yet gone through is added at the end; one that is, is let go.
        std::vector<document::ObjectId> order = document::sketchesOf(m_feature);
        const auto found = std::find(order.begin(), order.end(), sketch);
        if (found != order.end()) {
            order.erase(found);
        } else if (m_document->findSketch(sketch) != nullptr) {
            order.push_back(sketch);
        }
        m_feature.sketch = order.empty() ? document::ObjectId{} : order.front();
        m_feature.sections.clear();
        for (std::size_t i = 1; i < order.size(); ++i) {
            m_feature.sections.push_back(document::LoftSection{order[i], {}, {}, {}});
        }
        readFields();
        return;
    }
    if (m_sketch == nullptr) {
        return;
    }
    m_feature.sketch = sketch;
    m_feature.points.clear();
    fillSketches();
    // A sketch on a face is drilled into that face's body.
    if (const document::SketchItem* item = m_document->findSketch(sketch);
        item != nullptr && m_document->findBody(item->attachedTo) != nullptr) {
        const int index = m_body->findData(QVariant::fromValue<qulonglong>(item->attachedTo.value));
        if (index >= 0) {
            m_body->setCurrentIndex(index);
        }
    }
    readFields();
}

void FeaturePanel::showHoleFields() {
    if (m_holeKind == nullptr) {
        return;
    }
    const auto show = [this](QWidget* field, bool shown) {
        field->setVisible(shown);
        if (QWidget* label = m_form->labelForField(field)) {
            label->setVisible(shown);
        }
    };
    const auto kind = static_cast<document::HoleKind>(m_holeKind->currentData().toInt());
    const bool through = m_throughAll->isChecked();
    show(m_distance, !through);
    show(m_tipAngle, !through);
    show(m_headDiameter, kind != document::HoleKind::Simple);
    show(m_headDepth, kind == document::HoleKind::Counterbore);
    show(m_countersinkAngle, kind == document::HoleKind::Countersink);
}

void FeaturePanel::fillBodies() {
    if (m_body == nullptr) {
        return;
    }
    const QSignalBlocker blocker(m_body);
    const QVariant was = m_body->currentData();
    m_body->clear();
    for (const document::Body& body : m_document->bodies()) {
        // Only a body that exists at this point in the timeline can be worked on, and not the
        // one the feature itself makes.
        if (!body.shape.isNull() &&
            !(m_operation != nullptr && m_feature.operation == Operation::NewBody &&
              body.id == m_feature.body)) {
            m_body->addItem(QString::fromStdString(body.name),
                            QVariant::fromValue<qulonglong>(body.id.value));
        }
    }
    const int index = m_body->findData(was);
    m_body->setCurrentIndex(index >= 0 ? index : 0);
}

void FeaturePanel::fillAxes() {
    if (m_axis == nullptr) {
        return;
    }
    const QSignalBlocker blocker(m_axis);
    m_axis->clear();
    const document::SketchItem* sketch = m_document->findSketch(m_feature.sketch);
    if (sketch == nullptr) {
        return;
    }
    const auto origin = [this] {
        m_axis->addItem(tr("X Axis"), QStringLiteral("X"));
        m_axis->addItem(tr("Y Axis"), QStringLiteral("Y"));
        m_axis->addItem(tr("Z Axis"), QStringLiteral("Z"));
        addConstruction(m_axis, FeatureKind::Axis);
    };
    // The lines of the sketch, construction lines first: those are drawn to be axes.
    std::vector<const sketch::Entity*> lines;
    for (const sketch::Entity& entity : sketch->geometry.entities()) {
        if (entity.kind == sketch::EntityKind::Line) {
            lines.push_back(&entity);
        }
    }
    std::stable_sort(lines.begin(), lines.end(),
                     [](const sketch::Entity* a, const sketch::Entity* b) {
                         return a->construction && !b->construction;
                     });
    int number = 0;
    for (const sketch::Entity* line : lines) {
        const sketch::Point2 a = sketch->geometry.position(line->start);
        const sketch::Point2 b = sketch->geometry.position(line->end);
        QString direction;
        if (std::abs(a.y - b.y) < 1e-9) {
            direction = tr("horizontal");
        } else if (std::abs(a.x - b.x) < 1e-9) {
            direction = tr("vertical");
        } else {
            direction = tr("slanted");
        }
        const double length = std::hypot(b.x - a.x, b.y - a.y);
        QString text = tr("Line %1 · %2 · %3 mm")
                           .arg(++number)
                           .arg(direction)
                           .arg(QLocale().toString(length, 'g', 6));
        if (line->construction) {
            text += tr(" · construction");
        }
        m_axis->addItem(text, QStringLiteral("line:%1").arg(line->id));
    }
    // And the axes of the model.
    origin();
    const int index =
        m_axis->findData(m_feature.reference.empty() ? QStringLiteral("line:%1").arg(m_feature.axis)
                                                     : QString::fromStdString(m_feature.reference));
    m_axis->setCurrentIndex(index >= 0 ? index : 0);
}

void FeaturePanel::setFeature(const document::Feature& feature) {
    m_filling = true;
    m_feature = feature;
    // An existing feature's operation is what the user chose.
    m_operationChosen = true;
    if (m_operation != nullptr) {
        m_operation->setCurrentIndex(m_operation->findData(static_cast<int>(feature.operation)));
        fillBodies();
        const int index = m_body->findData(QVariant::fromValue<qulonglong>(feature.body.value));
        if (index >= 0) {
            m_body->setCurrentIndex(index);
        }
    }
    if (m_extent != nullptr) {
        m_extent->setCurrentIndex(feature.throughAll            ? ThroughAll
                                  : feature.wrap                ? Wrapped
                                  : !feature.extentFace.empty() ? ToFace
                                  : feature.symmetric           ? Symmetric
                                  : feature.distanceBack != 0.0 ? TwoSides
                                                                : OneSide);
        m_distance->setValue(feature.distance);
        if (feature.distanceBack != 0.0) {
            m_distanceBack->setValue(feature.distanceBack);
        }
        m_taper->setValue(feature.taper);
        m_pickedBody = feature.extentBody;
        m_pickedName = feature.extentFace;
        m_pickedDescription = feature.extentFace.empty() ? QString() : tr("The face picked");
    }
    if (m_angle != nullptr) {
        m_angle->setValue(feature.angle);
    }
    if (m_size != nullptr) {
        m_size->setValue(feature.size);
    }
    if (auto* other = findChild<QDoubleSpinBox*>(QStringLiteral("size2"))) {
        other->setValue(feature.size2);
    }
    if (feature.kind == FeatureKind::ExtendSurface || feature.kind == FeatureKind::EdgeFlange) {
        m_distance->setValue(feature.distance);
    }
    if (auto* smooth = findChild<QCheckBox*>(QStringLiteral("tangentFill"))) {
        smooth->setChecked(feature.tangent);
    }
    if (auto* lines = findChild<QCheckBox*>(QStringLiteral("bendLines"))) {
        const QSignalBlocker blocker(lines);
        lines->setChecked(feature.bendLines);
    }
    if (feature.kind == FeatureKind::OffsetFace || feature.kind == FeatureKind::MoveFace) {
        // An existing feature's direction is what the user chose.
        m_directionChosen = feature.kind == FeatureKind::MoveFace;
        m_distance->setValue(feature.distance);
        if (m_reference != nullptr) {
            fillReferences();
        }
    }
    if (feature.kind == FeatureKind::Draft || feature.kind == FeatureKind::SplitBody ||
        feature.kind == FeatureKind::SplitFace || feature.kind == FeatureKind::TrimSurface ||
        feature.kind == FeatureKind::ReplaceFace) {
        m_pickedName.clear();
        fillReferences();
    }
    if (auto* with = findChild<QComboBox*>(QStringLiteral("splitWith"))) {
        with->setCurrentIndex(with->findData(feature.sketch.isValid() ? SplitSketch
                                             : !feature.tools.empty() ? SplitTool
                                                                      : SplitPlane));
    }
    if (feature.kind == FeatureKind::Combine || feature.kind == FeatureKind::Stitch ||
        feature.kind == FeatureKind::Thicken || feature.kind == FeatureKind::OffsetSurface) {
        if (feature.kind == FeatureKind::Combine) {
            m_operation->setCurrentIndex(
                m_operation->findData(static_cast<int>(feature.operation)));
        }
        fillBodies();
        const document::ObjectId shown =
            feature.kind == FeatureKind::OffsetSurface && !feature.tools.empty()
                ? feature.tools.front()
                : feature.body;
        const int index = m_body->findData(QVariant::fromValue<qulonglong>(shown.value));
        if (index >= 0) {
            m_body->setCurrentIndex(index);
        }
        fillTools();
        if (m_keepTools != nullptr) {
            m_keepTools->setChecked(feature.keepTools);
        }
    }
    if (m_bothSides != nullptr) {
        m_bothSides->setChecked(feature.symmetric);
        m_distance->setValue(feature.distance);
    }
    if (m_text != nullptr) {
        m_text->setText(QString::fromStdString(feature.text));
        m_font->setCurrentFont(QFont(QString::fromStdString(feature.font)));
        m_distance->setValue(feature.distance);
        findChild<QDoubleSpinBox*>(QStringLiteral("textU"))->setValue(feature.textU);
        findChild<QDoubleSpinBox*>(QStringLiteral("textV"))->setValue(feature.textV);
    }
    if (feature.kind == FeatureKind::MoveBody) {
        fillBodies();
        const document::ObjectId shown =
            feature.copy && !feature.tools.empty() ? feature.tools.front() : feature.body;
        const int index = m_body->findData(QVariant::fromValue<qulonglong>(shown.value));
        if (index >= 0) {
            m_body->setCurrentIndex(index);
        }
        m_copy->setChecked(feature.copy);
        findChild<QDoubleSpinBox*>(QStringLiteral("scale"))->setValue(feature.scale);
        m_moveX->setValue(feature.moveX);
        m_moveY->setValue(feature.moveY);
        m_moveZ->setValue(feature.moveZ);
    }
    fillTurnAxes();
    if (m_wall != nullptr) {
        m_wall->setValue(feature.wall);
    }
    if (m_pitch != nullptr) {
        m_pitch->setValue(feature.pitch);
    }
    if (m_turns != nullptr) {
        m_turns->setValue(feature.turns);
        m_section->setValue(feature.section);
    }
    if (feature.kind == FeatureKind::Repair || feature.kind == FeatureKind::SplitBody ||
        feature.kind == FeatureKind::Rib || feature.kind == FeatureKind::TrimSurface ||
        feature.kind == FeatureKind::Web) {
        if (feature.kind == FeatureKind::Web) {
            m_distance->setValue(feature.distance);
        }
        fillBodies();
        const int index = m_body->findData(QVariant::fromValue<qulonglong>(feature.body.value));
        if (index >= 0) {
            m_body->setCurrentIndex(index);
        }
    }
    for (const char* name : {"ribSketch", "sweepSketch", "sweepPath", "planePath"}) {
        // Emptied, so the feature's own sketch is chosen when it is filled again.
        if (auto* box = findChild<QComboBox*>(QString::fromLatin1(name))) {
            box->clear();
        }
    }
    if (feature.kind == FeatureKind::Plane || feature.kind == FeatureKind::Axis) {
        m_points.clear();
        m_pointDescriptions.clear();
        m_pointsBody = feature.body;
        if ((feature.kind == FeatureKind::Plane &&
             feature.planeKind == document::PlaneKind::ThreePoints) ||
            (feature.kind == FeatureKind::Axis &&
             feature.axisKind == document::AxisKind::TwoPoints)) {
            for (const std::string* name :
                 {&feature.reference, &feature.reference2, &feature.reference3}) {
                if (!name->empty()) {
                    m_points.push_back(*name);
                    const document::Feature* point =
                        name->rfind("point:", 0) == 0
                            ? m_document->findFeature(
                                  document::ObjectId{std::strtoull(name->c_str() + 6, nullptr, 10)})
                            : nullptr;
                    m_pointDescriptions.push_back(
                        point != nullptr ? QString::fromStdString(point->name) : tr("a corner"));
                }
            }
        }
        m_pickedName.clear();
        m_pickedBody = feature.body;
        fillReferences();
        if (m_distance != nullptr) {
            m_distance->setValue(feature.distance);
        }
    }
    if (feature.kind == FeatureKind::Point) {
        if (auto* how = findChild<QComboBox*>(QStringLiteral("pointKind"))) {
            how->setCurrentIndex(how->findData(static_cast<int>(feature.pointKind)));
        }
        m_pickedBody = feature.body;
        m_pickedName = feature.pointKind == document::PointKind::ThreePlanes ? std::string()
                                                                             : feature.reference;
        m_pickedDescription =
            feature.pointKind == document::PointKind::Corner   ? tr("The corner picked")
            : feature.pointKind == document::PointKind::Center ? tr("The edge or face picked")
                                                               : tr("The edge picked");
        fillPointPart();
        fillPointPlanes();
    }
    if (m_planeKind != nullptr) {
        m_planeKind->setCurrentIndex(m_planeKind->findData(static_cast<int>(feature.planeKind)));
        m_secondName.clear();
        fillPlaneSecond();
        findChild<QDoubleSpinBox*>(QStringLiteral("pathPosition"))->setValue(feature.pathPosition);
    }
    if (m_axisKind != nullptr) {
        m_axisKind->setCurrentIndex(m_axisKind->findData(static_cast<int>(feature.axisKind)));
        m_secondName.clear();
        fillPlaneSecond();
    }
    if (feature.kind == FeatureKind::Hole) {
        fillSketches();
        fillBodies();
        const int body = m_body->findData(QVariant::fromValue<qulonglong>(feature.body.value));
        if (body >= 0) {
            m_body->setCurrentIndex(body);
        }
        m_holeKind->setCurrentIndex(m_holeKind->findData(static_cast<int>(feature.holeKind)));
        m_throughAll->setChecked(feature.throughAll);
        m_distance->setValue(feature.distance);
        m_tipAngle->setValue(feature.tipAngle);
        m_headDiameter->setValue(feature.headDiameter);
        m_headDepth->setValue(feature.headDepth);
        m_countersinkAngle->setValue(feature.countersinkAngle);
    }
    if (copies(feature.kind)) {
        const int index = m_body->findData(QVariant::fromValue<qulonglong>(feature.body.value));
        if (index >= 0) {
            m_body->setCurrentIndex(index);
        }
        m_pickedName.clear();
        fillReferences();
        fillSources();
        if (m_count != nullptr) {
            m_count->setValue(feature.count);
        }
        if (m_count2 != nullptr) {
            m_count2->setValue(feature.count2);
        }
        if (m_spacing != nullptr) {
            m_spacing->setValue(feature.spacing);
        }
        if (m_spacing2 != nullptr) {
            m_spacing2->setValue(feature.spacing2);
        }
        if (auto* fill = findChild<QCheckBox*>(QStringLiteral("fillPath"))) {
            fill->setChecked(feature.fillPath);
        }
        if (auto* turn = findChild<QCheckBox*>(QStringLiteral("turnWithPath"))) {
            turn->setChecked(feature.turnWithPath);
        }
    }
    fillAxes();
    fillPaths();
    for (ExpressionBox* box : findChildren<ExpressionBox*>()) {
        const auto expression = feature.expressions.find(box->objectName().toStdString());
        box->setExpression(expression == feature.expressions.end()
                               ? QString()
                               : QString::fromStdString(expression->second));
    }
    m_filling = false;
    readFields();
}

void FeaturePanel::setProfiles(document::ObjectId sketch,
                               const std::vector<std::vector<sketch::EntityId>>& outlines) {
    const bool newSketch = sketch != m_feature.sketch;
    m_feature.sketch = sketch;
    m_feature.regions = outlines;
    for (std::vector<sketch::EntityId>& outline : m_feature.regions) {
        std::sort(outline.begin(), outline.end());
    }
    if (newSketch) {
        fillAxes();
        fillPaths();
    }
    readFields();
}

void FeaturePanel::setSections(
    const std::vector<std::pair<document::ObjectId, std::vector<sketch::EntityId>>>& sections,
    const std::vector<std::pair<document::ObjectId, std::string>>& faces) {
    m_feature.sketch = {};
    m_feature.regions.clear();
    m_feature.sections.clear();
    for (const auto& [sketch, outline] : sections) {
        std::vector<sketch::EntityId> curves = outline;
        std::sort(curves.begin(), curves.end());
        if (!m_feature.sketch.isValid()) {
            m_feature.sketch = sketch;
            m_feature.regions = {curves};
        } else {
            m_feature.sections.push_back(document::LoftSection{sketch, curves, {}, {}});
        }
    }
    // Faces of bodies come after the sketches. A loft onto a face usually joins its body.
    for (const auto& [body, face] : faces) {
        m_feature.sections.push_back(document::LoftSection{{}, {}, body, face});
        if (m_body != nullptr) {
            const int index = m_body->findData(QVariant::fromValue<qulonglong>(body.value));
            if (index >= 0) {
                m_body->setCurrentIndex(index);
            }
        }
        if (m_operation != nullptr && !m_operationChosen) {
            const int join = m_operation->findData(static_cast<int>(Operation::Join));
            if (join >= 0) {
                m_operation->setCurrentIndex(join);
            }
        }
    }
    readFields();
}

void FeaturePanel::setEdges(document::ObjectId body, const std::vector<std::string>& edges) {
    m_feature.body = body;
    m_feature.edges = edges;
    readFields();
}

void FeaturePanel::setFaces(document::ObjectId body, const std::vector<std::string>& faces) {
    // A flat pattern is a body of its own, laid out from the face of a sheet: the one clicked
    // last.
    if (m_feature.kind == FeatureKind::FlatPattern) {
        if (m_feature.tools != std::vector<document::ObjectId>{body}) {
            m_feature.body = {};
        }
        m_feature.tools = {body};
        m_feature.faces.clear();
        if (!faces.empty()) {
            m_feature.faces = {faces.back()};
        }
        readFields();
        return;
    }
    m_feature.body = body;
    m_feature.faces = faces;
    // A thread goes on one face: the one clicked last.
    if (m_feature.kind == FeatureKind::Thread && faces.size() > 1) {
        m_feature.faces = {faces.back()};
    }
    if (m_feature.kind == FeatureKind::MoveFace) {
        if (!m_directionChosen) {
            // Square to the first face, if it is flat: the way a face is usually moved.
            m_feature.reference = "X";
            if (!faces.empty()) {
                const kernel::NamedShape named = m_document->namedBody(body);
                const int index = kernel::findFace(named, faces.front());
                if (index >= 0 && kernel::planeOfFace(kernel::subShape(
                                      named.shape, kernel::SubShapeKind::Face, index))) {
                    m_feature.reference = faces.front();
                }
            }
        }
        fillReferences();
    }
    readFields();
}

void FeaturePanel::setBody(document::ObjectId body) {
    if (m_body == nullptr ||
        (m_feature.kind != FeatureKind::Repair && m_feature.kind != FeatureKind::SplitBody &&
         m_feature.kind != FeatureKind::Rib && m_feature.kind != FeatureKind::TrimSurface &&
         m_feature.kind != FeatureKind::Web && m_feature.kind != FeatureKind::Combine &&
         m_feature.kind != FeatureKind::MoveBody && m_feature.kind != FeatureKind::Stitch &&
         m_feature.kind != FeatureKind::Thicken && m_feature.kind != FeatureKind::OffsetSurface)) {
        return;
    }
    // A body clicked for a combine or a stitch is one to take in, or let go.
    if (m_feature.kind == FeatureKind::Combine || m_feature.kind == FeatureKind::Stitch) {
        const document::ObjectId target{m_body->count() > 0 ? m_body->currentData().toULongLong()
                                                            : 0};
        if (body == target) {
            return;
        }
        for (int i = 0; i < m_tools->count(); ++i) {
            QListWidgetItem* item = m_tools->item(i);
            if (item->data(Qt::UserRole).toULongLong() == body.value) {
                item->setCheckState(item->checkState() == Qt::Checked ? Qt::Unchecked
                                                                      : Qt::Checked);
            }
        }
        readFields();
        return;
    }
    // Splitting with a surface or a body: once the body to cut is there, another clicked is
    // what it is cut with.
    if (auto* with = findChild<QComboBox*>(QStringLiteral("splitWith"));
        with != nullptr && with->currentData().toInt() == SplitTool && m_feature.body.isValid() &&
        body != m_feature.body) {
        auto* tool = findChild<QComboBox*>(QStringLiteral("splitTool"));
        const int at = tool->findData(QVariant::fromValue<qulonglong>(body.value));
        if (at >= 0) {
            tool->setCurrentIndex(at);
            readFields();
            return;
        }
    }
    const int index = m_body->findData(QVariant::fromValue<qulonglong>(body.value));
    if (index >= 0) {
        m_body->setCurrentIndex(index);
    }
    readFields();
}

void FeaturePanel::readSplit(QComboBox* with) {
    const int mode = with->currentData().toInt();
    auto* sketch = findChild<QComboBox*>(QStringLiteral("splitSketch"));
    auto* tool = findChild<QComboBox*>(QStringLiteral("splitTool"));
    // Any sketch with curves. The likeliest is the last drawn with no closed outline: a line
    // across the body.
    std::vector<std::pair<QString, qulonglong>> sketches;
    qulonglong likeliest = m_feature.sketch.value;
    for (const document::SketchItem& item : m_document->sketches()) {
        if (!item.geometry.entities().empty()) {
            sketches.emplace_back(QString::fromStdString(item.name), item.id.value);
            if (!m_feature.sketch.isValid() && item.geometry.profiles().empty()) {
                likeliest = item.id.value;
            }
        }
    }
    refill(sketch, sketches, likeliest);
    std::vector<std::pair<QString, qulonglong>> bodies;
    for (const document::Body& item : m_document->bodies()) {
        if (item.id != m_feature.body && !item.shape.isNull()) {
            bodies.emplace_back(QString::fromStdString(item.name), item.id.value);
        }
    }
    refill(tool, bodies, m_feature.tools.empty() ? 0 : m_feature.tools.front().value);
    const auto show = [this](QWidget* field, bool shown) {
        field->setVisible(shown);
        if (QWidget* label = m_form->labelForField(field)) {
            label->setVisible(shown);
        }
    };
    show(m_reference, mode == SplitPlane);
    show(sketch, mode == SplitSketch);
    show(tool, mode == SplitTool);
    m_feature.sketch = {};
    m_feature.tools.clear();
    if (mode != SplitPlane) {
        m_feature.reference.clear();
    }
    if (mode == SplitSketch && sketch->count() > 0) {
        m_feature.sketch = document::ObjectId{sketch->currentData().toULongLong()};
    } else if (mode == SplitTool && tool->count() > 0) {
        m_feature.tools = {document::ObjectId{tool->currentData().toULongLong()}};
    }
}

bool FeaturePanel::hasInput() const {
    switch (m_feature.kind) {
    case FeatureKind::Pull:
        return m_feature.sketch.isValid() && !m_feature.regions.empty() &&
               (!goesToFace() || !m_feature.extentFace.empty());
    case FeatureKind::Revolve:
        return m_feature.sketch.isValid() && !m_feature.regions.empty() &&
               (m_feature.axis != 0 || !m_feature.reference.empty());
    case FeatureKind::Fillet:
    case FeatureKind::Chamfer:
    case FeatureKind::ExtendSurface:
    case FeatureKind::FillSurface:
    case FeatureKind::EdgeFlange:
        return m_feature.body.isValid() && !m_feature.edges.empty();
    case FeatureKind::FlatPattern:
        return !m_feature.tools.empty() && m_feature.tools.front().isValid() &&
               !m_feature.faces.empty();
    case FeatureKind::Shell:
    case FeatureKind::Repair:
        return m_feature.body.isValid();
    case FeatureKind::Draft:
        return m_feature.body.isValid() && !m_feature.faces.empty() && !m_feature.reference.empty();
    case FeatureKind::SplitBody:
        return m_feature.body.isValid() && (!m_feature.reference.empty() ||
                                            m_feature.sketch.isValid() || !m_feature.tools.empty());
    case FeatureKind::TrimSurface:
        return m_feature.body.isValid() && (!m_feature.reference.empty() ||
                                            m_feature.sketch.isValid() || !m_feature.tools.empty());
    case FeatureKind::SplitFace:
    case FeatureKind::ReplaceFace:
        return m_feature.body.isValid() && !m_feature.faces.empty() &&
               (!m_feature.reference.empty() || m_feature.sketch.isValid() ||
                !m_feature.tools.empty());
    case FeatureKind::Combine:
    case FeatureKind::Stitch:
        return m_feature.body.isValid() && !m_feature.tools.empty();
    case FeatureKind::Thicken:
        return m_feature.body.isValid();
    case FeatureKind::OffsetSurface:
        return !m_feature.tools.empty() && m_feature.tools.front().isValid();
    case FeatureKind::SurfacePull:
        return m_feature.sketch.isValid();
    case FeatureKind::SurfaceRevolve:
        return m_feature.sketch.isValid() && (m_feature.axis != 0 || !m_feature.reference.empty());
    case FeatureKind::Text:
        return m_feature.sketch.isValid() &&
               m_feature.text.find_first_not_of(" \t") != std::string::npos;
    case FeatureKind::Patch:
        return m_feature.sketch.isValid() && !m_feature.regions.empty();
    case FeatureKind::MoveBody:
        return m_feature.copy ? !m_feature.tools.empty() && m_feature.tools.front().isValid()
                              : m_feature.body.isValid();
    case FeatureKind::Pipe:
        return m_feature.pathSketch.isValid();
    case FeatureKind::Coil:
        return !m_feature.reference.empty();
    case FeatureKind::Thread:
        return m_feature.body.isValid() && !m_feature.faces.empty();
    case FeatureKind::OffsetFace:
    case FeatureKind::DeleteFace:
        return m_feature.body.isValid() && !m_feature.faces.empty();
    case FeatureKind::MoveFace:
        return m_feature.body.isValid() && !m_feature.faces.empty() && !m_feature.reference.empty();
    case FeatureKind::Mirror:
    case FeatureKind::RectangularPattern:
    case FeatureKind::CircularPattern:
        return m_feature.body.isValid() && !m_feature.reference.empty();
    case FeatureKind::PathPattern:
        return m_feature.body.isValid() && m_feature.pathSketch.isValid();
    case FeatureKind::Rib:
    case FeatureKind::Web:
        return m_feature.body.isValid() && m_feature.sketch.isValid();
    case FeatureKind::SurfaceLoft:
        return m_feature.sketch.isValid() && !m_feature.sections.empty();
    case FeatureKind::SurfaceSweep:
        return m_feature.sketch.isValid() && m_feature.pathSketch.isValid();
    case FeatureKind::Plane:
        if (m_feature.planeKind == document::PlaneKind::ThreePoints) {
            return !m_feature.reference3.empty() && !m_feature.reference2.empty() &&
                   !m_feature.reference.empty();
        }
        if (m_feature.planeKind == document::PlaneKind::AlongPath) {
            return m_feature.pathSketch.isValid();
        }
        return !m_feature.reference.empty() &&
               (m_feature.planeKind == document::PlaneKind::Offset ||
                m_feature.planeKind == document::PlaneKind::Tangent ||
                !m_feature.reference2.empty());
    case FeatureKind::Axis:
        return !m_feature.reference.empty() &&
               (m_feature.axisKind == document::AxisKind::Along || !m_feature.reference2.empty());
    case FeatureKind::Point:
        if (m_feature.pointKind == document::PointKind::ThreePlanes) {
            return !m_feature.reference.empty() && !m_feature.reference2.empty() &&
                   !m_feature.reference3.empty();
        }
        return m_feature.body.isValid() && !m_feature.reference.empty() &&
               (m_feature.pointKind != document::PointKind::EdgeAndPlane ||
                !m_feature.reference2.empty());
    case FeatureKind::Hole:
        return m_feature.sketch.isValid() && m_feature.body.isValid();
    case FeatureKind::Loft:
        return m_feature.sketch.isValid() && m_feature.regions.size() == 1 &&
               !m_feature.sections.empty();
    case FeatureKind::Sweep:
        return m_feature.sketch.isValid() && !m_feature.regions.empty() &&
               m_feature.pathSketch.isValid();
    }
    return false;
}

void FeaturePanel::setError(const QString& error) {
    m_error = error;
    m_errorLabel->setText(error);
    m_errorLabel->setVisible(!error.isEmpty());
    updateOk();
}

void FeaturePanel::updateOk() {
    m_okButton->setEnabled(hasInput() && m_error.isEmpty());
}

double FeaturePanel::value(const QString& field) const {
    const auto* box = findChild<QDoubleSpinBox*>(field);
    return box != nullptr ? box->value() : 0.0;
}

void FeaturePanel::setValue(const QString& field, double value) {
    if (auto* box = findChild<QDoubleSpinBox*>(field)) {
        box->setValue(value);
    }
}

void FeaturePanel::suggestOperation(Operation operation) {
    if (m_operation == nullptr || m_operationChosen || m_feature.operation == operation ||
        (operation != Operation::NewBody && m_body->count() == 0)) {
        return;
    }
    m_operation->setCurrentIndex(m_operation->findData(static_cast<int>(operation)));
    readFields();
}

void FeaturePanel::setChoice(const QString& list, int index) {
    auto* box = findChild<QComboBox*>(list);
    if (box == nullptr || index < 0 || index >= box->count()) {
        return;
    }
    box->setCurrentIndex(index);
    if (box == m_operation) {
        m_operationChosen = true;
    }
    readFields();
}

QString FeaturePanel::sheetText() const {
    if (m_feature.tools.empty() || m_feature.faces.empty()) {
        return tr("Click its face in the 3D view.");
    }
    const kernel::NamedShape sheet = m_document->namedBody(m_feature.tools.front());
    const int face = kernel::findFace(sheet, m_feature.faces.front());
    if (face < 0) {
        return tr("The face is gone.");
    }
    try {
        const kernel::SheetFacts facts = kernel::sheetFacts(sheet, face);
        const QString thick = QLocale().toString(facts.thickness, 'g', 6);
        if (facts.bends == 0) {
            return tr("%1 mm thick, with no bends.").arg(thick);
        }
        return tr("%1 mm thick, %n bend(s), the tightest %2 mm inside.", nullptr, facts.bends)
            .arg(thick, QLocale().toString(facts.innerRadius, 'g', 6));
    } catch (const kernel::Error& error) {
        return QString::fromStdString(error.reason());
    }
}

void FeaturePanel::readFields() {
    if (m_filling) {
        return;
    }
    if (m_operation != nullptr) {
        const auto operation = static_cast<Operation>(m_operation->currentData().toInt());
        if (operation == Operation::NewBody) {
            if (m_feature.operation != Operation::NewBody) {
                // The body is the one the feature will make.
                m_feature.body = {};
            }
        } else {
            m_feature.body = document::ObjectId{m_body->currentData().toULongLong()};
        }
        m_feature.operation = operation;
        const bool needsBody = operation != Operation::NewBody;
        m_body->setVisible(needsBody);
        m_form->labelForField(m_body)->setVisible(needsBody);
    }
    if (m_extent != nullptr) {
        const int extent = m_extent->currentIndex();
        const auto show = [this](QWidget* field, bool shown) {
            field->setVisible(shown);
            if (QWidget* label = m_form->labelForField(field)) {
                label->setVisible(shown);
            }
        };
        m_feature.symmetric = extent == Symmetric;
        m_feature.throughAll = extent == ThroughAll;
        m_feature.distance = m_distance->value();
        m_feature.distanceBack = extent == TwoSides ? m_distanceBack->value() : 0.0;
        // A taper leans the sides from the sketch outward, which only works one way.
        m_feature.taper = extent == OneSide ? m_taper->value() : 0.0;
        const bool onFace = extent == ToFace || extent == Wrapped;
        m_feature.extentBody = onFace ? m_pickedBody : document::ObjectId{};
        m_feature.extentFace = onFace ? m_pickedName : std::string();
        m_feature.wrap = extent == Wrapped;
        // Through all goes as far as it takes; only its way counts, which Flip changes.
        show(m_distance, extent != ToFace && extent != ThroughAll);
        show(m_flip, extent != ToFace);
        show(m_distanceBack, extent == TwoSides);
        show(m_taper, extent == OneSide);
        show(m_extentFace, onFace);
        m_extentFace->setText(
            m_pickedName.empty() || !onFace
                ? (extent == Wrapped ? tr("Click a round face in the 3D view. The sketch's plane "
                                          "has to be parallel to its axis.")
                                     : tr("Click a flat face in the 3D view."))
                : m_pickedDescription);
        qobject_cast<QLabel*>(m_form->labelForField(m_extentFace))
            ->setText(extent == Wrapped ? tr("Onto") : tr("Up to"));
        qobject_cast<QLabel*>(m_form->labelForField(m_distance))
            ->setText(extent == Symmetric ? tr("Total distance")
                      : extent == Wrapped ? tr("Depth")
                                          : tr("Distance"));
        m_distance->setToolTip(extent == Wrapped
                                   ? tr("How far out of the face it stands. A negative depth "
                                        "sinks it into the face: cut it from the body.")
                                   : tr("How far to pull. A negative distance pulls the other "
                                        "way."));
    }
    if (copies(m_feature.kind)) {
        const document::ObjectId body{m_body->currentData().toULongLong()};
        if (body != m_feature.body) {
            m_feature.body = body;
            fillSources();
        }
        m_feature.sources.clear();
        for (int i = 0; i < m_sources->count(); ++i) {
            if (m_sources->item(i)->checkState() == Qt::Checked) {
                m_feature.sources.push_back(
                    document::ObjectId{m_sources->item(i)->data(Qt::UserRole).toULongLong()});
            }
        }
        if (m_reference != nullptr) {
            m_feature.reference = m_reference->currentData().toString().toStdString();
        }
        if (m_reference2 != nullptr) {
            m_feature.reference2 = m_reference2->currentData().toString().toStdString();
            const bool second = !m_feature.reference2.empty();
            m_count2->setVisible(second);
            m_form->labelForField(m_count2)->setVisible(second);
            m_spacing2->setVisible(second);
            m_form->labelForField(m_spacing2)->setVisible(second);
        }
        if (m_count != nullptr) {
            m_feature.count = m_count->value();
        }
        if (m_count2 != nullptr) {
            m_feature.count2 = m_count2->value();
        }
        if (m_spacing != nullptr) {
            m_feature.spacing = m_spacing->value();
        }
        if (m_spacing2 != nullptr) {
            m_feature.spacing2 = m_spacing2->value();
        }
        if (auto* fill = findChild<QCheckBox*>(QStringLiteral("fillPath"))) {
            m_feature.fillPath = fill->isChecked();
            m_spacing->setVisible(!m_feature.fillPath);
            m_form->labelForField(m_spacing)->setVisible(!m_feature.fillPath);
        }
        if (auto* turn = findChild<QCheckBox*>(QStringLiteral("turnWithPath"))) {
            m_feature.turnWithPath = turn->isChecked();
        }
    }
    if (m_feature.kind == FeatureKind::Hole) {
        const document::ObjectId sketch{
            m_sketch->count() > 0 ? m_sketch->currentData().toULongLong() : 0};
        // Picked points are points of the sketch they were picked in.
        if (sketch != m_feature.sketch) {
            m_feature.points.clear();
        }
        m_feature.sketch = sketch;
        m_feature.body =
            document::ObjectId{m_body->count() > 0 ? m_body->currentData().toULongLong() : 0};
        m_feature.holeKind = static_cast<document::HoleKind>(m_holeKind->currentData().toInt());
        m_feature.throughAll = m_throughAll->isChecked();
        m_feature.distance = m_distance->value();
        m_feature.tipAngle = m_tipAngle->value();
        m_feature.headDiameter = m_headDiameter->value();
        m_feature.headDepth = m_headDepth->value();
        m_feature.countersinkAngle = m_countersinkAngle->value();
        showHoleFields();
    }
    if (m_feature.kind == FeatureKind::Plane) {
        const auto kind = static_cast<document::PlaneKind>(m_planeKind->currentData().toInt());
        if (kind != m_feature.planeKind) {
            // Its second reference is of another kind now: axes, or planes.
            if (kind == document::PlaneKind::Tangent) {
                // At the middle of the face to begin with.
                m_angle->setValue(0.0);
            }
            m_feature.planeKind = kind;
            fillPlaneSecond();
        }
        m_feature.reference = m_reference->currentData().toString().toStdString();
        m_feature.reference2 = kind == document::PlaneKind::Offset ||
                                       kind == document::PlaneKind::Tangent ||
                                       m_planeSecond->count() == 0
                                   ? std::string()
                                   : m_planeSecond->currentData().toString().toStdString();
        // Origin planes, construction planes and axes need no body; a face or an edge, the body
        // it is part of.
        const auto ofBody = [](const std::string& name) {
            return name.size() > 2 && name.rfind("plane:", 0) != 0 && name.rfind("axis:", 0) != 0;
        };
        m_feature.body = ofBody(m_feature.reference) || ofBody(m_feature.reference2)
                             ? m_pickedBody
                             : document::ObjectId{};
        m_feature.distance = m_distance->value();
        const auto show = [this](QWidget* field, bool shown) {
            field->setVisible(shown);
            if (QWidget* label = m_form->labelForField(field)) {
                label->setVisible(shown);
            }
        };
        const bool points = kind == document::PlaneKind::ThreePoints;
        m_feature.reference3.clear();
        if (points) {
            const auto at = [this](std::size_t i) {
                return i < m_points.size() ? m_points[i] : std::string();
            };
            m_feature.reference = at(0);
            m_feature.reference2 = at(1);
            m_feature.reference3 = at(2);
            m_feature.body = m_pointsBody;
        }
        const bool alongPath = kind == document::PlaneKind::AlongPath;
        auto* path = findChild<QComboBox*>(QStringLiteral("planePath"));
        auto* position = findChild<QDoubleSpinBox*>(QStringLiteral("pathPosition"));
        if (alongPath) {
            // Any sketch with curves; the likeliest, the last drawn with no closed outline.
            std::vector<std::pair<QString, qulonglong>> sketches;
            qulonglong likeliest = m_feature.pathSketch.value;
            for (const document::SketchItem& item : m_document->sketches()) {
                if (!item.geometry.entities().empty()) {
                    sketches.emplace_back(QString::fromStdString(item.name), item.id.value);
                    if (!m_feature.pathSketch.isValid() && item.geometry.profiles().empty()) {
                        likeliest = item.id.value;
                    }
                }
            }
            refill(path, sketches, likeliest);
            m_feature.pathSketch =
                document::ObjectId{path->count() > 0 ? path->currentData().toULongLong() : 0};
            m_feature.pathPosition = position->value();
            m_feature.reference.clear();
            m_feature.reference2.clear();
            m_feature.body = {};
        } else {
            m_feature.pathSketch = {};
        }
        show(path, alongPath);
        show(position, alongPath);
        findChild<QPushButton*>(QStringLiteral("flipPlanePath"))->setVisible(alongPath);
        show(m_reference, !points && !alongPath);
        const bool tangent = kind == document::PlaneKind::Tangent;
        show(m_distance, kind == document::PlaneKind::Offset);
        show(m_planeSecond,
             kind == document::PlaneKind::AtAngle || kind == document::PlaneKind::Midplane);
        show(m_angle, kind == document::PlaneKind::AtAngle || tangent);
        if (auto* label = qobject_cast<QLabel*>(m_form->labelForField(m_reference))) {
            label->setText(tangent ? tr("Touching") : tr("From"));
        }
        if (auto* label = qobject_cast<QLabel*>(m_form->labelForField(m_planeSecond))) {
            label->setText(kind == document::PlaneKind::AtAngle ? tr("Axis") : tr("And"));
        }
        m_planeSecond->setToolTip(
            kind == document::PlaneKind::AtAngle
                ? tr("The line it turns about. Click a straight edge in the 3D view to turn "
                     "about that.")
                : tr("The second plane. Click a second flat face in the 3D view to take that."));
    }
    if (m_feature.kind == FeatureKind::OffsetFace || m_feature.kind == FeatureKind::MoveFace) {
        m_feature.distance = m_distance->value();
    }
    if (m_feature.kind == FeatureKind::MoveFace) {
        m_feature.reference = m_reference->currentData().toString().toStdString();
    }
    if (m_feature.kind == FeatureKind::Repair || m_feature.kind == FeatureKind::SplitBody ||
        m_feature.kind == FeatureKind::Rib || m_feature.kind == FeatureKind::TrimSurface ||
        m_feature.kind == FeatureKind::Web) {
        m_feature.body =
            document::ObjectId{m_body->count() > 0 ? m_body->currentData().toULongLong() : 0};
    }
    if (m_feature.kind == FeatureKind::Web || m_feature.kind == FeatureKind::ExtendSurface ||
        m_feature.kind == FeatureKind::EdgeFlange) {
        m_feature.distance = m_distance->value();
    }
    if (auto* smooth = findChild<QCheckBox*>(QStringLiteral("tangentFill"))) {
        m_feature.tangent = smooth->isChecked();
    }
    if (auto* through = findChild<QListWidget*>(QStringLiteral("loftSketches"))) {
        // The sketches gone through, in order; the others, to add.
        const std::vector<document::ObjectId> order = document::sketchesOf(m_feature);
        const QSignalBlocker blocker(through);
        through->clear();
        for (const document::ObjectId id : order) {
            if (const document::SketchItem* item = m_document->findSketch(id)) {
                auto* row = new QListWidgetItem(QString::fromStdString(item->name), through);
                row->setData(Qt::UserRole, QVariant::fromValue<qulonglong>(id.value));
            }
        }
        auto* add = findChild<QComboBox*>(QStringLiteral("addSketch"));
        const QSignalBlocker addBlocker(add);
        add->clear();
        add->addItem(tr("Add a sketch…"), QVariant::fromValue<qulonglong>(0));
        for (const document::SketchItem& item : m_document->sketches()) {
            if (!item.geometry.entities().empty() &&
                std::find(order.begin(), order.end(), item.id) == order.end()) {
                add->addItem(QString::fromStdString(item.name),
                             QVariant::fromValue<qulonglong>(item.id.value));
            }
        }
        add->setCurrentIndex(0);
        m_feature.operation = Operation::NewBody;
    }
    if (auto* curves = findChild<QComboBox*>(QStringLiteral("sweepSketch"))) {
        // Any sketch with curves; the path, any other, likeliest the last with no closed outline.
        std::vector<std::pair<QString, qulonglong>> sketches;
        for (const document::SketchItem& item : m_document->sketches()) {
            if (!item.geometry.entities().empty()) {
                sketches.emplace_back(QString::fromStdString(item.name), item.id.value);
            }
        }
        refill(curves, sketches,
               m_feature.sketch.isValid() || sketches.empty() ? m_feature.sketch.value
                                                              : sketches.front().second);
        m_feature.sketch =
            document::ObjectId{curves->count() > 0 ? curves->currentData().toULongLong() : 0};
        std::vector<std::pair<QString, qulonglong>> paths;
        qulonglong likeliest = m_feature.pathSketch.value;
        for (const document::SketchItem& item : m_document->sketches()) {
            if (!item.geometry.entities().empty() && item.id != m_feature.sketch) {
                paths.emplace_back(QString::fromStdString(item.name), item.id.value);
                if (!m_feature.pathSketch.isValid() && item.geometry.profiles().empty()) {
                    likeliest = item.id.value;
                }
            }
        }
        auto* along = findChild<QComboBox*>(QStringLiteral("sweepPath"));
        refill(along, paths, likeliest);
        m_feature.pathSketch =
            document::ObjectId{along->count() > 0 ? along->currentData().toULongLong() : 0};
        m_feature.operation = Operation::NewBody;
    }
    if (auto* line = findChild<QComboBox*>(QStringLiteral("ribSketch"))) {
        // Any sketch with curves; the likeliest, the last drawn with no closed outline.
        std::vector<std::pair<QString, qulonglong>> sketches;
        qulonglong likeliest = m_feature.sketch.value;
        for (const document::SketchItem& item : m_document->sketches()) {
            if (!item.geometry.entities().empty()) {
                sketches.emplace_back(QString::fromStdString(item.name), item.id.value);
                if (!m_feature.sketch.isValid() && item.geometry.profiles().empty()) {
                    likeliest = item.id.value;
                }
            }
        }
        refill(line, sketches, likeliest);
        m_feature.sketch =
            document::ObjectId{line->count() > 0 ? line->currentData().toULongLong() : 0};
        m_feature.operation = Operation::Join;
    }
    if (m_tools != nullptr) {
        m_feature.tools.clear();
        for (int i = 0; i < m_tools->count(); ++i) {
            if (m_tools->item(i)->checkState() == Qt::Checked) {
                m_feature.tools.push_back(
                    document::ObjectId{m_tools->item(i)->data(Qt::UserRole).toULongLong()});
            }
        }
        m_feature.keepTools = m_keepTools->isChecked();
    }
    if (m_feature.kind == FeatureKind::MoveBody) {
        const document::ObjectId chosen{m_body->count() > 0 ? m_body->currentData().toULongLong()
                                                            : 0};
        m_feature.copy = m_copy->isChecked();
        if (m_feature.copy) {
            // The copy is a new body, made from the one chosen.
            if (m_feature.tools != std::vector<document::ObjectId>{chosen}) {
                m_feature.body = {};
            }
            m_feature.tools = {chosen};
            m_feature.operation = Operation::NewBody;
        } else {
            m_feature.body = chosen;
            m_feature.tools.clear();
        }
        m_feature.scale = findChild<QDoubleSpinBox*>(QStringLiteral("scale"))->value();
        m_feature.moveX = m_moveX->value();
        m_feature.moveY = m_moveY->value();
        m_feature.moveZ = m_moveZ->value();
    }
    if (m_turnAxis != nullptr) {
        m_feature.reference = m_turnAxis->currentData().toString().toStdString();
    }
    if (m_wall != nullptr) {
        m_feature.wall = m_wall->value();
    }
    if (m_threadSize != nullptr &&
        std::abs(m_threadSize->currentData().toDouble() - m_pitch->value()) > 1e-9) {
        // A pitch typed that is not the size's: a size of its own.
        const QSignalBlocker blocker(m_threadSize);
        m_threadSize->setCurrentIndex(0);
    }
    if (m_pitch != nullptr) {
        m_feature.pitch = m_pitch->value();
    }
    if (m_turns != nullptr) {
        m_feature.turns = m_turns->value();
        m_feature.section = m_section->value();
    }
    if (m_feature.kind == FeatureKind::Draft || m_feature.kind == FeatureKind::SplitBody ||
        m_feature.kind == FeatureKind::SplitFace || m_feature.kind == FeatureKind::TrimSurface ||
        m_feature.kind == FeatureKind::ReplaceFace) {
        m_feature.reference = m_reference->currentData().toString().toStdString();
    }
    if (auto* with = findChild<QComboBox*>(QStringLiteral("splitWith"))) {
        readSplit(with);
    }
    if (m_feature.kind == FeatureKind::Axis) {
        const auto kind = static_cast<document::AxisKind>(m_axisKind->currentData().toInt());
        if (kind != m_feature.axisKind) {
            // Its references are of another kind now: planes, or axes, edges, and faces.
            m_feature.axisKind = kind;
            m_pickedName.clear();
            m_secondName.clear();
            fillReferences();
            fillPlaneSecond();
        }
        m_feature.reference = m_reference->currentData().toString().toStdString();
        const bool twoPlanes = kind == document::AxisKind::TwoPlanes;
        m_feature.reference2 = twoPlanes && m_planeSecond->count() > 0
                                   ? m_planeSecond->currentData().toString().toStdString()
                                   : std::string();
        // Origin axes and planes, and construction ones, need no body; an edge or a face, the
        // body it is part of.
        const auto ofBody = [](const std::string& name) {
            return name.size() > 2 && name.rfind("plane:", 0) != 0 && name.rfind("axis:", 0) != 0;
        };
        m_feature.body = ofBody(m_feature.reference) || ofBody(m_feature.reference2)
                             ? m_pickedBody
                             : document::ObjectId{};
        const bool points = kind == document::AxisKind::TwoPoints;
        if (points) {
            m_feature.reference = !m_points.empty() ? m_points[0] : std::string();
            m_feature.reference2 = m_points.size() > 1 ? m_points[1] : std::string();
            m_feature.body = m_pointsBody;
        }
        m_reference->setVisible(!points);
        if (QWidget* label = m_form->labelForField(m_reference)) {
            label->setVisible(!points);
        }
        m_planeSecond->setVisible(twoPlanes);
        if (QWidget* label = m_form->labelForField(m_planeSecond)) {
            label->setVisible(twoPlanes);
        }
        if (auto* label = qobject_cast<QLabel*>(m_form->labelForField(m_reference))) {
            label->setText(twoPlanes ? tr("Plane") : tr("Along"));
        }
    }
    if (m_feature.kind == FeatureKind::Point) {
        auto* how = findChild<QComboBox*>(QStringLiteral("pointKind"));
        auto* part = findChild<QComboBox*>(QStringLiteral("pointPart"));
        QComboBox* planes[] = {findChild<QComboBox*>(QStringLiteral("pointPlane")),
                               findChild<QComboBox*>(QStringLiteral("pointPlane2")),
                               findChild<QComboBox*>(QStringLiteral("pointPlane3"))};
        const auto kind = static_cast<document::PointKind>(how->currentData().toInt());
        if (kind != m_feature.pointKind) {
            // What it is placed at is of another kind now: a corner, an edge, or a face.
            m_feature.pointKind = kind;
            m_pickedName.clear();
            m_pickedBody = {};
            fillPointPart();
        }
        const auto plane = [&planes](int i) {
            return planes[i]->count() > 0 ? planes[i]->currentData().toString().toStdString()
                                          : std::string();
        };
        const bool meeting = kind == document::PointKind::ThreePlanes;
        const bool crossing = kind == document::PointKind::EdgeAndPlane;
        if (meeting) {
            m_feature.reference = plane(0);
            m_feature.reference2 = plane(1);
            m_feature.reference3 = plane(2);
            m_feature.body = {};
        } else {
            m_feature.reference =
                part->count() > 0 ? part->currentData().toString().toStdString() : std::string();
            m_feature.reference2 = crossing ? plane(0) : std::string();
            m_feature.reference3.clear();
            m_feature.body = m_pickedBody;
        }
        const auto show = [this](QWidget* field, bool shown, const QString& label) {
            field->setVisible(shown);
            if (auto* text = qobject_cast<QLabel*>(m_form->labelForField(field))) {
                text->setVisible(shown);
                text->setText(label);
            }
        };
        show(part, !meeting,
             kind == document::PointKind::Corner   ? tr("Corner")
             : kind == document::PointKind::Center ? tr("Center of")
                                                   : tr("Edge"));
        show(planes[0], meeting || crossing, meeting ? tr("First plane") : tr("Plane"));
        show(planes[1], meeting, tr("Second plane"));
        show(planes[2], meeting, tr("Third plane"));
    }
    if (m_axis != nullptr) {
        // A line of the sketch, by its number; or an axis of the model, by name.
        const QString axis = m_axis->count() > 0 ? m_axis->currentData().toString() : QString();
        if (axis.startsWith(QStringLiteral("line:"))) {
            m_feature.axis = axis.mid(5).toUInt();
            m_feature.reference.clear();
        } else {
            m_feature.axis = 0;
            m_feature.reference = axis.toStdString();
        }
    }
    if (m_angle != nullptr) {
        m_feature.angle = m_angle->value();
    }
    if (m_size != nullptr) {
        m_feature.size = m_size->value();
    }
    if (m_sheet != nullptr) {
        m_sheet->setText(sheetText());
    }
    if (auto* other = findChild<QDoubleSpinBox*>(QStringLiteral("size2"))) {
        m_feature.size2 = other->value();
    }
    if (m_path != nullptr) {
        const document::ObjectId chosen{m_path->count() > 0 ? m_path->currentData().toULongLong()
                                                            : 0};
        if (m_feature.kind == FeatureKind::SurfacePull ||
            m_feature.kind == FeatureKind::SurfaceRevolve || m_feature.kind == FeatureKind::Text) {
            m_feature.sketch = chosen;
        } else {
            m_feature.pathSketch = chosen;
        }
    }
    if (m_bothSides != nullptr) {
        m_feature.symmetric = m_bothSides->isChecked();
        m_feature.distance = m_distance->value();
    }
    if (m_text != nullptr) {
        m_feature.text = m_text->text().toStdString();
        m_feature.font = m_font->currentFont().family().toStdString();
        m_feature.distance = m_distance->value();
        m_feature.textU = findChild<QDoubleSpinBox*>(QStringLiteral("textU"))->value();
        m_feature.textV = findChild<QDoubleSpinBox*>(QStringLiteral("textV"))->value();
    }
    if (m_feature.kind == FeatureKind::Thicken) {
        m_feature.body =
            document::ObjectId{m_body->count() > 0 ? m_body->currentData().toULongLong() : 0};
    }
    if (m_feature.kind == FeatureKind::OffsetSurface) {
        // The new surface is a body of its own, made from the one chosen.
        const document::ObjectId chosen{m_body->count() > 0 ? m_body->currentData().toULongLong()
                                                            : 0};
        if (m_feature.tools != std::vector<document::ObjectId>{chosen}) {
            m_feature.body = {};
        }
        m_feature.tools = {chosen};
    }
    // Values worked out from parameters, of the boxes that are in use.
    for (const ExpressionBox* box : findChildren<ExpressionBox*>()) {
        const std::string field = box->objectName().toStdString();
        if (box->expression().isEmpty() || box->isHidden()) {
            m_feature.expressions.erase(field);
        } else {
            m_feature.expressions[field] = box->expression().toStdString();
        }
    }
    updatePicked();
    updateOk();
    emit changed();
}

void FeaturePanel::updatePicked() {
    QString text;
    switch (m_feature.kind) {
    case FeatureKind::Pull:
    case FeatureKind::Revolve: {
        const document::SketchItem* sketch = m_document->findSketch(m_feature.sketch);
        const std::size_t count = m_feature.regions.size();
        if (sketch == nullptr || count == 0) {
            text = tr("Click the closed areas of a sketch in the 3D view to pick them.");
        } else {
            text =
                (count == 1 ? tr("1 area of %1 picked.") : tr("%1 areas of %2 picked.").arg(count))
                    .arg(QString::fromStdString(sketch->name)) +
                QLatin1Char(' ') + tr("Click an area to pick it or let it go.");
        }
        break;
    }
    case FeatureKind::Loft: {
        const std::size_t count = m_feature.sketch.isValid() ? m_feature.sections.size() + 1 : 0;
        if (count == 0) {
            text = tr("Click a closed area of a sketch in the 3D view, then one of another "
                      "sketch, such as one on an offset plane, or a flat face of a body. The "
                      "loft goes through them in the order they are clicked.");
        } else {
            QStringList names;
            for (const document::ObjectId id : document::sketchesOf(m_feature)) {
                if (const document::SketchItem* sketch = m_document->findSketch(id)) {
                    names.push_back(QString::fromStdString(sketch->name));
                }
            }
            for (const document::LoftSection& section : m_feature.sections) {
                if (section.sketch.isValid()) {
                    continue;
                }
                const document::Body* body = m_document->findBody(section.body);
                names.push_back(body != nullptr
                                    ? tr("a face of %1").arg(QString::fromStdString(body->name))
                                    : tr("a face"));
            }
            text = (count == 1 ? tr("Through %1. Click an area of another sketch or a face of a "
                                    "body to go on to it.")
                               : tr("Through %1, in that order. Click an area of another sketch "
                                    "or a face to go on to it, or a picked one to let it go."))
                       .arg(names.join(QStringLiteral(" → ")));
        }
        break;
    }
    case FeatureKind::Sweep: {
        const document::SketchItem* sketch = m_document->findSketch(m_feature.sketch);
        if (sketch == nullptr || m_feature.regions.empty()) {
            text = tr("Click the closed areas of a sketch in the 3D view to sweep them, and "
                      "choose the sketch of the path below.");
        } else {
            const std::size_t count = m_feature.regions.size();
            text =
                (count == 1 ? tr("1 area of %1 picked.") : tr("%1 areas of %2 picked.").arg(count))
                    .arg(QString::fromStdString(sketch->name)) +
                QLatin1Char(' ') + tr("It moves along the curves of the path below.");
        }
        break;
    }
    case FeatureKind::Fillet:
    case FeatureKind::Chamfer: {
        const document::Body* body = m_document->findBody(m_feature.body);
        if (body == nullptr || m_feature.edges.empty()) {
            text = tr("Click the edges to %1 in the 3D view. Shift-click picks more.")
                       .arg(m_feature.kind == FeatureKind::Fillet ? tr("round") : tr("bevel"));
        } else {
            const std::size_t count = m_feature.edges.size();
            text =
                (count == 1 ? tr("1 edge of %1 picked.") : tr("%1 edges of %2 picked.").arg(count))
                    .arg(QString::fromStdString(body->name)) +
                QLatin1Char(' ') + tr("Shift-click picks more, or lets one go.");
        }
        break;
    }
    case FeatureKind::ExtendSurface: {
        const document::Body* body = m_document->findBody(m_feature.body);
        if (body == nullptr || m_feature.edges.empty()) {
            text = tr("Click edges of a surface's border in the 3D view. The surface goes on past "
                      "them, the way it goes at each. Shift-click picks more.");
        } else {
            const std::size_t count = m_feature.edges.size();
            text = (count == 1 ? tr("1 edge of %1 extended.")
                               : tr("%1 edges of %2 extended.").arg(count))
                       .arg(QString::fromStdString(body->name)) +
                   QLatin1Char(' ') + tr("Shift-click picks more, or lets one go.");
        }
        break;
    }
    case FeatureKind::EdgeFlange: {
        const document::Body* body = m_document->findBody(m_feature.body);
        if (body == nullptr || m_feature.edges.empty()) {
            text = tr("Click straight edges of a sheet in the 3D view, where its face meets the "
                      "edge across its thickness. It bends up from each toward the face's side. "
                      "Shift-click picks more.");
        } else {
            const std::size_t count = m_feature.edges.size();
            text = (count == 1 ? tr("A flange on 1 edge of %1.")
                               : tr("Flanges on %1 edges of %2.").arg(count))
                       .arg(QString::fromStdString(body->name)) +
                   QLatin1Char(' ') + tr("Shift-click picks more, or lets one go.");
        }
        break;
    }
    case FeatureKind::FlatPattern:
        text = m_feature.faces.empty()
                   ? tr("Click the flat face of a bent sheet that stays where it is. The sheet "
                        "is laid out flat from it, as a body of its own.")
                   : tr("Laid out flat from the face clicked. Click another to lay it out from "
                        "there.");
        break;
    case FeatureKind::FillSurface: {
        const document::Body* body = m_document->findBody(m_feature.body);
        if (body == nullptr || m_feature.edges.empty()) {
            text = tr("Click the edges of a surface's border that go round a gap, such as the rim "
                      "of an open end. Shift-click picks more. Closed all round, it becomes a "
                      "solid.");
        } else {
            const std::size_t count = m_feature.edges.size();
            text =
                (count == 1 ? tr("1 edge of %1 picked.") : tr("%1 edges of %2 picked.").arg(count))
                    .arg(QString::fromStdString(body->name)) +
                QLatin1Char(' ') + tr("Shift-click picks more, or lets one go.");
        }
        break;
    }
    case FeatureKind::Mirror:
    case FeatureKind::RectangularPattern:
    case FeatureKind::CircularPattern:
    case FeatureKind::PathPattern: {
        const document::Body* body = m_document->findBody(m_feature.body);
        if (body == nullptr) {
            text = tr("There is no body to copy from.");
        } else if (m_feature.sources.empty()) {
            text = tr("All of %1 is copied. Check features below to copy only them.")
                       .arg(QString::fromStdString(body->name));
        } else {
            text = m_feature.sources.size() == 1
                       ? tr("1 feature copied.")
                       : tr("%1 features copied.").arg(m_feature.sources.size());
        }
        break;
    }
    case FeatureKind::Plane:
        switch (m_feature.planeKind) {
        case document::PlaneKind::Offset:
            text = tr("Choose a plane below, or click a flat face in the 3D view, and how far "
                      "from it the plane goes.");
            break;
        case document::PlaneKind::AtAngle:
            text = tr("Choose the plane to turn from and the axis to turn about, or click a flat "
                      "face and a straight edge in the 3D view, and the angle.");
            break;
        case document::PlaneKind::Midplane:
            text = tr("Choose two planes, or click two flat faces in the 3D view. The plane goes "
                      "halfway between them.");
            break;
        case document::PlaneKind::Tangent:
            text = tr("Click the side of a cylinder, or a sphere, in the 3D view. The plane "
                      "touches it at the middle of the face, turned by the angle about its "
                      "axis.");
            break;
        case document::PlaneKind::AlongPath:
            text = tr("Choose the sketch of a path, and how far along it. The plane stands "
                      "square to the path there: a place to draw what a sweep moves along it.");
            break;
        case document::PlaneKind::ThreePoints:
            text = m_points.empty()
                       ? tr("Click three corners of a body, or construction points, in the "
                            "3D view. The plane goes through them.")
                       : tr("%1 of 3 points picked. Click another to go on, or to take the "
                            "place of the first.")
                             .arg(m_points.size());
            break;
        }
        break;
    case FeatureKind::Axis:
        if (m_feature.axisKind == document::AxisKind::TwoPoints) {
            text = m_points.empty()
                       ? tr("Click two corners of a body, or construction points, in the 3D "
                            "view. The axis runs from the first through the second.")
                       : tr("%1 of 2 points picked. Click another to go on, or to take the "
                            "place of the first.")
                             .arg(m_points.size());
            break;
        }
        text = m_feature.axisKind == document::AxisKind::TwoPlanes
                   ? tr("Choose two planes, or click two flat faces in the 3D view. The axis "
                        "goes where they meet.")
                   : tr("Choose an origin axis below, or click a straight edge, a round edge "
                        "or face, or a flat face to stand square to, in the 3D view.");
        break;
    case FeatureKind::Point:
        switch (m_feature.pointKind) {
        case document::PointKind::Corner:
            text = tr("Click a corner of a body in the 3D view. The point goes there, and moves "
                      "with it.");
            break;
        case document::PointKind::Center:
            text = tr("Click a round edge, or a round or flat face, in the 3D view. The point "
                      "goes at its center.");
            break;
        case document::PointKind::EdgeAndPlane:
            text = tr("Click an edge in the 3D view, and choose a plane. The point goes where "
                      "the edge crosses it; a straight edge counts as its whole line.");
            break;
        case document::PointKind::ThreePlanes:
            text = tr("Choose three planes. The point goes where they meet.");
            break;
        }
        break;
    case FeatureKind::OffsetFace:
    case FeatureKind::MoveFace:
    case FeatureKind::DeleteFace: {
        const document::Body* body = m_document->findBody(m_feature.body);
        const QString what = m_feature.kind == FeatureKind::OffsetFace ? tr("offset")
                             : m_feature.kind == FeatureKind::MoveFace ? tr("move")
                                                                       : tr("delete");
        if (body == nullptr || m_feature.faces.empty()) {
            text = tr("Click the faces to %1 in the 3D view. Shift-click picks more.").arg(what);
        } else {
            const std::size_t count = m_feature.faces.size();
            text =
                (count == 1 ? tr("1 face of %1 picked.") : tr("%1 faces of %2 picked.").arg(count))
                    .arg(QString::fromStdString(body->name)) +
                QLatin1Char(' ') + tr("Shift-click picks more, or lets one go.");
        }
        if (m_feature.kind == FeatureKind::DeleteFace) {
            text += QLatin1Char(' ') +
                    tr("The faces around them grow to close the gap, as if what the faces "
                       "made, such as a fillet or a hole, had never been there.");
        }
        break;
    }
    case FeatureKind::TrimSurface:
        text = tr("Click the surface to trim, and choose what to cut it with: a plane, the "
                  "curves of a sketch, or another surface. One side is kept; Keep Other Side "
                  "keeps the other.");
        break;
    case FeatureKind::SplitFace: {
        const document::Body* body = m_document->findBody(m_feature.body);
        if (body == nullptr || m_feature.faces.empty()) {
            text = tr("Click the faces to divide in the 3D view, and choose what to divide them "
                      "along. The body stays whole; draft or move part of a face after.");
        } else {
            const std::size_t count = m_feature.faces.size();
            text = (count == 1 ? tr("1 face of %1 divided.")
                               : tr("%1 faces of %2 divided.").arg(count))
                       .arg(QString::fromStdString(body->name)) +
                   QLatin1Char(' ') + tr("Shift-click picks more, or lets one go.");
        }
        break;
    }
    case FeatureKind::ReplaceFace: {
        const document::Body* body = m_document->findBody(m_feature.body);
        if (body == nullptr || m_feature.faces.empty()) {
            text = tr("Click the faces to replace in the 3D view, and choose what they go to: a "
                      "plane, a sketch, or a surface. The body grows out to it, or is cut back.");
        } else {
            const std::size_t count = m_feature.faces.size();
            text = (count == 1 ? tr("1 face of %1 replaced.")
                               : tr("%1 faces of %2 replaced.").arg(count))
                       .arg(QString::fromStdString(body->name)) +
                   QLatin1Char(' ') + tr("Shift-click picks more, or lets one go.");
        }
        break;
    }
    case FeatureKind::Draft: {
        const document::Body* body = m_document->findBody(m_feature.body);
        if (body == nullptr || m_feature.faces.empty()) {
            text = tr("Click the faces to tilt in the 3D view, such as the sides of a part that "
                      "comes out of a mold. Shift-click picks more.");
        } else {
            const std::size_t count = m_feature.faces.size();
            text =
                (count == 1 ? tr("1 face of %1 tilted.") : tr("%1 faces of %2 tilted.").arg(count))
                    .arg(QString::fromStdString(body->name)) +
                QLatin1Char(' ') + tr("Shift-click picks more, or lets one go.");
        }
        break;
    }
    case FeatureKind::SurfacePull:
        text = tr("Choose the sketch below: every curve of it, open or closed, is pulled into a "
                  "surface.");
        break;
    case FeatureKind::Text:
        text = tr("Type the text, choose the sketch whose plane it goes on, and where on it. "
                  "Join raises it from a body; Cut, with a negative depth, engraves it.");
        break;
    case FeatureKind::SurfaceRevolve:
        text = tr("Choose the sketch below and the axis to turn about: every curve of it but the "
                  "axis, open or closed, is turned into a surface.");
        break;
    case FeatureKind::Patch:
        text = m_feature.regions.empty()
                   ? tr("Click the closed areas of a sketch in the 3D view to fill them with "
                        "flat faces.")
                   : tr("%n area(s) filled. Click an area to take it in or let it go.", nullptr,
                        static_cast<int>(m_feature.regions.size()));
        break;
    case FeatureKind::Stitch:
        text = m_feature.tools.empty()
                   ? tr("Choose the surface to sew to, and click the others in the 3D view. "
                        "Where they close all round, they become a solid.")
                   : tr("%n surface(s) sewn on. Click one to take it in or let it go.", nullptr,
                        static_cast<int>(m_feature.tools.size()));
        break;
    case FeatureKind::Thicken:
        text = tr("Click the surface to thicken in the 3D view, and type how thick.");
        break;
    case FeatureKind::OffsetSurface:
        text = tr("Click the surface to offset in the 3D view, and type how far. The new "
                  "surface is a body of its own.");
        break;
    case FeatureKind::Combine:
        text = m_feature.tools.empty()
                   ? tr("Choose the body to change, and click the bodies to combine with it in "
                        "the 3D view.")
                   : tr("%n body(s) combined with it. Click a body to take it in or let it go.",
                        nullptr, static_cast<int>(m_feature.tools.size()));
        break;
    case FeatureKind::MoveBody:
        text = tr("Click the body to move in the 3D view, and type how far along X, Y, and Z, and "
                  "how far to turn it.");
        break;
    case FeatureKind::Pipe:
        text = tr("Choose the sketch of its path below: its curves have to join end to end. The "
                  "pipe starts where the path does, square to it.");
        break;
    case FeatureKind::Coil:
        text = tr("Choose the axis it winds about. It starts where the axis starts, the "
                  "diameter out from it.");
        break;
    case FeatureKind::Thread:
        text = m_feature.faces.empty()
                   ? tr("Click the cylindrical face to thread in the 3D view: the outside of a "
                        "rod, or the inside of a hole.")
                   : tr("The thread runs all along the face clicked.");
        break;
    case FeatureKind::SurfaceLoft: {
        QStringList names;
        for (const document::ObjectId id : document::sketchesOf(m_feature)) {
            if (const document::SketchItem* sketch = m_document->findSketch(id)) {
                names.push_back(QString::fromStdString(sketch->name));
            }
        }
        if (names.isEmpty()) {
            text = tr("Click the curves of a sketch in the 3D view, then those of another, open "
                      "or closed. The surface goes through them in the order they are clicked.");
        } else if (names.size() == 1) {
            text = tr("Through %1. Click the curves of another sketch to go on to them.")
                       .arg(names.front());
        } else {
            text = tr("Through %1, in that order. Click another sketch to go on to it, or a "
                      "picked one to let it go.")
                       .arg(names.join(QStringLiteral(" → ")));
        }
        break;
    }
    case FeatureKind::SurfaceSweep:
        text = tr("Choose the sketch whose curves are swept, open or closed, and the sketch of "
                  "the path they go along.");
        break;
    case FeatureKind::Rib:
        text = tr("Choose the sketch with the rib's line: an open line beside the body, on a "
                  "plane through it. The rib fills from the line to the body, and joins it.");
        break;
    case FeatureKind::Web:
        text = tr("Choose the sketch with the web's lines: open lines over the body or across a "
                  "hollow in it. Each becomes a wall, carried on straight until it meets the "
                  "body, and joined to it.");
        break;
    case FeatureKind::SplitBody:
        text = m_feature.sketch.isValid()
                   ? tr("Click the body to cut, and choose the sketch to cut it along. Each "
                        "piece becomes a body of its own.")
               : !m_feature.tools.empty() ||
                       findChild<QComboBox*>(QStringLiteral("splitWith"))->currentData().toInt() ==
                           SplitTool
                   ? tr("Click the body to cut, then the surface or body to cut it with. Each "
                        "piece becomes a body of its own.")
                   : tr("Click the body to cut in two, and choose the plane to cut along. Each "
                        "piece becomes a body of its own.");
        break;
    case FeatureKind::Repair:
        text = tr("Sews loose faces together, turns faces to face out, and fixes edges and "
                  "tolerances, where that can be done. Inspect > Check Geometry says what is "
                  "wrong first.");
        break;
    case FeatureKind::Hole: {
        const document::SketchItem* sketch = m_document->findSketch(m_feature.sketch);
        if (sketch == nullptr) {
            text = tr("Click the points in the 3D view where the holes go: points you drew, the "
                      "ends of lines, the centers of circles.");
        } else {
            const auto count = static_cast<int>(document::holePoints(m_feature, *sketch).size());
            text = (count == 1
                        ? tr("1 hole, in %1. Click more points to add them.")
                        : tr("%1 holes, in %2. Click a point to add or take it away.").arg(count))
                       .arg(QString::fromStdString(sketch->name));
        }
        break;
    }
    case FeatureKind::Shell: {
        const document::Body* body = m_document->findBody(m_feature.body);
        if (body == nullptr) {
            text = tr("Click the faces to leave open in the 3D view, or a body to hollow out "
                      "closed.");
        } else if (m_feature.faces.empty()) {
            text = tr("%1, closed all round. Click faces to leave open.")
                       .arg(QString::fromStdString(body->name));
        } else {
            const std::size_t count = m_feature.faces.size();
            text = (count == 1 ? tr("1 face of %1 left open.")
                               : tr("%1 faces of %2 left open.").arg(count))
                       .arg(QString::fromStdString(body->name));
        }
        break;
    }
    }
    m_picked->setText(text);
}

void FeaturePanel::keyPressEvent(QKeyEvent* event) {
    // Enter in one of the input boxes arrives here once the box has taken in what was typed.
    if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) {
        if (m_okButton->isEnabled()) {
            emit accepted();
        }
        return;
    }
    if (event->key() == Qt::Key_Escape) {
        emit canceled();
        return;
    }
    QWidget::keyPressEvent(event);
}

} // namespace lcad::app
