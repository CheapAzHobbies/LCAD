// SPDX-License-Identifier: GPL-3.0-or-later

#include <lcad/app/DrawingPanel.h>

#include <lcad/drawing/Sheet.h>

#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QSignalBlocker>
#include <QVBoxLayout>

#include <algorithm>
#include <array>
#include <cmath>

namespace lcad::app {

using document::Drawing;
using document::DrawingDimension;
using document::DrawingStandard;
using document::DrawingView;
using document::ExplodeDirection;
using document::SheetSize;
using document::ViewKind;

namespace {

constexpr std::array<SheetSize, 9> sheetSizes{
    SheetSize::A4,     SheetSize::A3,      SheetSize::A2,    SheetSize::A1,   SheetSize::A0,
    SheetSize::Letter, SheetSize::Tabloid, SheetSize::AnsiC, SheetSize::AnsiD};

constexpr std::array<double, 11> scales{10.0, 5.0,  2.0,  1.0,  0.5,  0.2,
                                        0.1,  0.05, 0.02, 0.01, 0.005};

QString viewKindName(ViewKind kind) {
    switch (kind) {
    case ViewKind::Front:
        return DrawingPanel::tr("Front view");
    case ViewKind::Back:
        return DrawingPanel::tr("Back view");
    case ViewKind::Top:
        return DrawingPanel::tr("Top view");
    case ViewKind::Bottom:
        return DrawingPanel::tr("Bottom view");
    case ViewKind::Left:
        return DrawingPanel::tr("Left view");
    case ViewKind::Right:
        return DrawingPanel::tr("Right view");
    case ViewKind::Isometric:
        return DrawingPanel::tr("Isometric view");
    case ViewKind::Section:
        return DrawingPanel::tr("Section");
    case ViewKind::Detail:
        return DrawingPanel::tr("Detail");
    case ViewKind::Auxiliary:
        return DrawingPanel::tr("Auxiliary view");
    }
    return {};
}

} // namespace

DrawingPanel::DrawingPanel(QWidget* parent)
    : QWidget(parent), m_prompt(new QLabel(this)), m_drawingBox(new QComboBox(this)),
      m_name(new QLineEdit(this)), m_sizeBox(new QComboBox(this)),
      m_standardBox(new QComboBox(this)), m_title(new QLineEdit(this)),
      m_partNumber(new QLineEdit(this)), m_revision(new QLineEdit(this)),
      m_drawnBy(new QLineEdit(this)), m_date(new QLineEdit(this)), m_material(new QLineEdit(this)),
      m_company(new QLineEdit(this)), m_partsList(new QCheckBox(this)),
      m_viewBox(new QGroupBox(tr("View"), this)), m_viewKind(new QLabel(this)),
      m_scale(new QComboBox(this)), m_hidden(new QCheckBox(this)),
      m_centerMarks(new QCheckBox(this)), m_flipped(new QCheckBox(this)),
      m_dimensionBox(new QGroupBox(tr("Dimension"), this)), m_suffix(new QLineEdit(this)),
      m_offset(new QDoubleSpinBox(this)), m_problems(new QLabel(this)) {
    setObjectName(QStringLiteral("drawingPanel"));
    auto* layout = new QVBoxLayout(this);

    m_prompt->setObjectName(QStringLiteral("sketchPrompt"));
    m_prompt->setWordWrap(true);
    m_prompt->hide();
    layout->addWidget(m_prompt);

    m_drawingBox->setObjectName(QStringLiteral("drawingBox"));
    m_drawingBox->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_drawingBox->setMinimumContentsLength(8);
    m_sizeBox->setObjectName(QStringLiteral("sheetSize"));
    m_sizeBox->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_sizeBox->setMinimumContentsLength(8);
    for (const SheetSize size : sheetSizes) {
        m_sizeBox->addItem(QString::fromLatin1(toString(size)), static_cast<int>(size));
    }
    m_standardBox->setObjectName(QStringLiteral("drawingStandard"));
    m_standardBox->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_standardBox->setMinimumContentsLength(8);
    m_standardBox->addItem(tr("ISO, first-angle"));
    m_standardBox->addItem(tr("ANSI, third-angle"));

    auto* form = new QFormLayout;
    form->addRow(tr("Drawing"), m_drawingBox);
    form->addRow(tr("Name"), m_name);
    form->addRow(tr("Sheet"), m_sizeBox);
    form->addRow(tr("Standard"), m_standardBox);
    layout->addLayout(form);

    auto* titleBox = new QGroupBox(tr("Title block"), this);
    auto* titleForm = new QFormLayout(titleBox);
    m_title->setObjectName(QStringLiteral("titleField"));
    m_partNumber->setObjectName(QStringLiteral("partNumberField"));
    titleForm->addRow(tr("Title"), m_title);
    titleForm->addRow(tr("Part no."), m_partNumber);
    titleForm->addRow(tr("Revision"), m_revision);
    titleForm->addRow(tr("Drawn by"), m_drawnBy);
    titleForm->addRow(tr("Date"), m_date);
    titleForm->addRow(tr("Material"), m_material);
    titleForm->addRow(tr("Company"), m_company);
    m_partsList->setText(tr("Parts list"));
    m_partsList->setObjectName(QStringLiteral("partsList"));
    m_partsList->setToolTip(tr("A table above the title block: each body, how many, and its "
                               "material"));
    titleForm->addRow(m_partsList);
    layout->addWidget(titleBox);

    auto* viewForm = new QFormLayout(m_viewBox);
    m_viewKind->setObjectName(QStringLiteral("secondary"));
    viewForm->addRow(m_viewKind);
    m_scale->setObjectName(QStringLiteral("viewScale"));
    m_scale->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_scale->setMinimumContentsLength(5);
    for (const double scale : scales) {
        m_scale->addItem(QString::fromStdString(drawing::scaleText(scale)), scale);
    }
    viewForm->addRow(tr("Scale"), m_scale);
    m_hidden->setText(tr("Show hidden lines"));
    m_hidden->setObjectName(QStringLiteral("viewHidden"));
    viewForm->addRow(m_hidden);
    m_centerMarks->setText(tr("Center marks"));
    viewForm->addRow(m_centerMarks);
    m_flipped->setText(tr("Look from the other side"));
    viewForm->addRow(m_flipped);
    m_explodeRow = new QWidget(m_viewBox);
    auto* explodeLayout = new QHBoxLayout(m_explodeRow);
    explodeLayout->setContentsMargins(0, 0, 0, 0);
    m_explode = new QComboBox(m_explodeRow);
    m_explode->setObjectName(QStringLiteral("viewExplode"));
    m_explode->setToolTip(tr("Draw the parts of an assembly apart, to show how it goes together"));
    m_explode->addItem(tr("Put together"));
    m_explode->addItem(tr("Apart, outward"), static_cast<int>(ExplodeDirection::Outward));
    m_explode->addItem(tr("Apart along X"), static_cast<int>(ExplodeDirection::X));
    m_explode->addItem(tr("Apart along Y"), static_cast<int>(ExplodeDirection::Y));
    m_explode->addItem(tr("Apart along Z"), static_cast<int>(ExplodeDirection::Z));
    m_explodeAmount = new QDoubleSpinBox(m_explodeRow);
    m_explodeAmount->setObjectName(QStringLiteral("viewExplodeAmount"));
    m_explodeAmount->setToolTip(
        tr("How far each part moves out: this many times its distance from the middle"));
    m_explodeAmount->setRange(0.1, 10.0);
    m_explodeAmount->setSingleStep(0.25);
    m_explodeAmount->setDecimals(2);
    m_explodeAmount->setSuffix(QStringLiteral(" ×"));
    m_explodeAmount->setValue(1.0);
    explodeLayout->addWidget(m_explode, 1);
    explodeLayout->addWidget(m_explodeAmount);
    viewForm->addRow(tr("Parts"), m_explodeRow);
    m_auxiliaryAngle = new QDoubleSpinBox(m_viewBox);
    m_auxiliaryAngle->setObjectName(QStringLiteral("viewAuxiliaryAngle"));
    m_auxiliaryAngle->setToolTip(tr("The way the view looks across the view it is taken from, "
                                    "counter-clockwise from its right: 90 looks down from above"));
    m_auxiliaryAngle->setRange(0.0, 360.0);
    m_auxiliaryAngle->setWrapping(true);
    m_auxiliaryAngle->setDecimals(1);
    m_auxiliaryAngle->setSuffix(QStringLiteral("°"));
    viewForm->addRow(tr("Looks from"), m_auxiliaryAngle);
    m_breaksRow = new QWidget(m_viewBox);
    auto* breaksLayout = new QHBoxLayout(m_breaksRow);
    breaksLayout->setContentsMargins(0, 0, 0, 0);
    m_breaksText = new QLabel(m_breaksRow);
    m_breaksText->setObjectName(QStringLiteral("viewBreaks"));
    auto* join = new QPushButton(tr("Join Up"), m_breaksRow);
    join->setObjectName(QStringLiteral("viewJoin"));
    join->setToolTip(tr("Take out the breaks, and draw the view whole"));
    breaksLayout->addWidget(m_breaksText, 1);
    breaksLayout->addWidget(join);
    viewForm->addRow(tr("Broken"), m_breaksRow);
    layout->addWidget(m_viewBox);

    auto* dimensionForm = new QFormLayout(m_dimensionBox);
    m_suffix->setObjectName(QStringLiteral("dimensionSuffix"));
    m_suffix->setPlaceholderText(tr("± 0.1"));
    dimensionForm->addRow(tr("After value"), m_suffix);
    m_offset->setObjectName(QStringLiteral("dimensionOffset"));
    m_offset->setRange(-500.0, 500.0);
    m_offset->setSuffix(tr(" mm"));
    dimensionForm->addRow(tr("Stands off"), m_offset);
    layout->addWidget(m_dimensionBox);
    createSymbolBox(layout);

    m_problems->setObjectName(QStringLiteral("errorText"));
    m_problems->setWordWrap(true);
    m_problems->hide();
    layout->addWidget(m_problems);
    layout->addStretch(1);

    const auto text = [this](QLineEdit* field, std::string document::TitleBlock::*member,
                             const QString& label) {
        connect(field, &QLineEdit::editingFinished, this, [this, field, member, label] {
            if (m_filling || !m_hasDrawing ||
                m_drawing.titleBlock.*member == field->text().toStdString()) {
                return;
            }
            m_drawing.titleBlock.*member = field->text().toStdString();
            edit(label);
        });
    };
    text(m_title, &document::TitleBlock::title, tr("Change Title"));
    text(m_partNumber, &document::TitleBlock::partNumber, tr("Change Part Number"));
    text(m_revision, &document::TitleBlock::revision, tr("Change Revision"));
    text(m_drawnBy, &document::TitleBlock::drawnBy, tr("Change Drawn By"));
    text(m_date, &document::TitleBlock::date, tr("Change Date"));
    text(m_material, &document::TitleBlock::material, tr("Change Material"));
    text(m_company, &document::TitleBlock::company, tr("Change Company"));

    connect(m_partsList, &QCheckBox::toggled, this, [this](bool on) {
        if (!m_filling && m_hasDrawing) {
            m_drawing.partsList = on;
            edit(tr("Show Parts List"));
        }
    });

    connect(m_name, &QLineEdit::editingFinished, this, [this] {
        const std::string name = m_name->text().trimmed().toStdString();
        if (m_filling || !m_hasDrawing || name.empty() || name == m_drawing.name) {
            return;
        }
        m_drawing.name = name;
        edit(tr("Rename Drawing"));
    });
    connect(m_sizeBox, &QComboBox::activated, this, [this](int index) {
        if (m_hasDrawing) {
            m_drawing.size = sheetSizes[static_cast<std::size_t>(index)];
            edit(tr("Change Sheet Size"));
        }
    });
    connect(m_standardBox, &QComboBox::activated, this, [this](int index) {
        if (m_hasDrawing) {
            m_drawing.standard = index == 0 ? DrawingStandard::Iso : DrawingStandard::Ansi;
            edit(tr("Change Standard"));
        }
    });
    connect(m_drawingBox, &QComboBox::activated, this, [this](int index) {
        emit drawingChosen(document::ObjectId{m_drawingBox->itemData(index).toULongLong()});
    });

    const auto selectedView = [this]() -> DrawingView* {
        for (DrawingView& view : m_drawing.views) {
            if (view.id == m_selected.id) {
                return &view;
            }
        }
        return nullptr;
    };
    connect(m_scale, &QComboBox::activated, this, [this, selectedView](int index) {
        if (DrawingView* view = selectedView()) {
            view->scale = m_scale->itemData(index).toDouble();
            edit(tr("Change Scale"));
        }
    });
    connect(m_hidden, &QCheckBox::toggled, this, [this, selectedView](bool on) {
        DrawingView* view = selectedView();
        if (!m_filling && view != nullptr) {
            view->showHidden = on;
            edit(tr("Show Hidden Lines"));
        }
    });
    connect(m_centerMarks, &QCheckBox::toggled, this, [this, selectedView](bool on) {
        DrawingView* view = selectedView();
        if (!m_filling && view != nullptr) {
            view->centerMarks = on;
            edit(tr("Center Marks"));
        }
    });
    connect(m_flipped, &QCheckBox::toggled, this, [this, selectedView](bool on) {
        DrawingView* view = selectedView();
        if (!m_filling && view != nullptr) {
            view->sectionFlipped = on;
            edit(tr("Flip Section"));
        }
    });
    const auto explodeChanged = [this, selectedView] {
        DrawingView* view = selectedView();
        if (m_filling || view == nullptr) {
            return;
        }
        const bool apart = m_explode->currentIndex() > 0;
        const double amount = apart ? m_explodeAmount->value() : 0.0;
        const auto direction = apart
                                   ? static_cast<ExplodeDirection>(m_explode->currentData().toInt())
                                   : ExplodeDirection::Outward;
        m_explodeAmount->setEnabled(apart);
        if (view->explode == amount && view->explodeDirection == direction) {
            return;
        }
        view->explode = amount;
        view->explodeDirection = direction;
        edit(tr("Explode View"));
    };
    connect(m_explode, &QComboBox::activated, this, explodeChanged);
    connect(m_explodeAmount, &QDoubleSpinBox::editingFinished, this, explodeChanged);
    connect(m_auxiliaryAngle, &QDoubleSpinBox::editingFinished, this, [this, selectedView] {
        DrawingView* view = selectedView();
        const double angle = std::fmod(m_auxiliaryAngle->value(), 360.0);
        if (m_filling || view == nullptr || view->auxiliaryAngle == angle) {
            return;
        }
        view->auxiliaryAngle = angle;
        edit(tr("Turn Auxiliary View"));
    });
    connect(join, &QPushButton::clicked, this, [this, selectedView] {
        DrawingView* view = selectedView();
        if (view == nullptr || view->breaks.empty()) {
            return;
        }
        view->breaks.clear();
        edit(tr("Join Up View"));
    });

    const auto selectedDimension = [this]() -> DrawingDimension* {
        for (DrawingDimension& dimension : m_drawing.dimensions) {
            if (dimension.id == m_selected.id) {
                return &dimension;
            }
        }
        return nullptr;
    };
    connect(m_suffix, &QLineEdit::editingFinished, this, [this, selectedDimension] {
        DrawingDimension* dimension = selectedDimension();
        if (m_filling || dimension == nullptr ||
            dimension->suffix == m_suffix->text().toStdString()) {
            return;
        }
        dimension->suffix = m_suffix->text().toStdString();
        edit(tr("Change Dimension"));
    });
    connect(m_offset, &QDoubleSpinBox::editingFinished, this, [this, selectedDimension] {
        DrawingDimension* dimension = selectedDimension();
        if (m_filling || dimension == nullptr || dimension->offset == m_offset->value()) {
            return;
        }
        dimension->offset = m_offset->value();
        edit(tr("Move Dimension"));
    });

    fill();
}

void DrawingPanel::edit(const QString& label) {
    emit changed(m_drawing, label);
}

void DrawingPanel::setDrawings(const std::vector<Drawing>& drawings, const Drawing* current) {
    m_filling = true;
    {
        const QSignalBlocker blocker(m_drawingBox);
        m_drawingBox->clear();
        for (const Drawing& drawing : drawings) {
            m_drawingBox->addItem(QString::fromStdString(drawing.name),
                                  QVariant::fromValue<qulonglong>(drawing.id.value));
            if (current != nullptr && drawing.id == current->id) {
                m_drawingBox->setCurrentIndex(m_drawingBox->count() - 1);
            }
        }
    }
    m_hasDrawing = current != nullptr;
    if (current != nullptr) {
        m_drawing = *current;
    }
    m_filling = false;
    fill();
}

void DrawingPanel::setSelected(SheetView::Selected selected) {
    m_selected = selected;
    fill();
}

void DrawingPanel::setPrompt(const QString& prompt) {
    m_promptText = prompt;
    m_prompt->setText(prompt);
    m_prompt->setVisible(!prompt.isEmpty());
}

void DrawingPanel::setProblems(const QStringList& problems) {
    m_problems->setText(problems.join(QLatin1Char('\n')));
    m_problems->setVisible(!problems.isEmpty());
}

QString DrawingPanel::problemsText() const {
    return m_problems->text();
}

void DrawingPanel::fill() {
    m_filling = true;
    const QSignalBlocker a(m_hidden);
    const QSignalBlocker b(m_centerMarks);
    const QSignalBlocker c(m_flipped);
    const QSignalBlocker d(m_partsList);
    for (QWidget* field : std::initializer_list<QWidget*>{
             m_name, m_sizeBox, m_standardBox, m_title, m_partNumber, m_revision, m_drawnBy, m_date,
             m_material, m_company, m_partsList}) {
        field->setEnabled(m_hasDrawing);
    }
    if (m_hasDrawing) {
        m_name->setText(QString::fromStdString(m_drawing.name));
        const auto size = std::find(sheetSizes.begin(), sheetSizes.end(), m_drawing.size);
        m_sizeBox->setCurrentIndex(static_cast<int>(size - sheetSizes.begin()));
        m_standardBox->setCurrentIndex(m_drawing.standard == DrawingStandard::Iso ? 0 : 1);
        const document::TitleBlock& title = m_drawing.titleBlock;
        m_title->setText(QString::fromStdString(title.title));
        m_partNumber->setText(QString::fromStdString(title.partNumber));
        m_revision->setText(QString::fromStdString(title.revision));
        m_drawnBy->setText(QString::fromStdString(title.drawnBy));
        m_date->setText(QString::fromStdString(title.date));
        m_material->setText(QString::fromStdString(title.material));
        m_company->setText(QString::fromStdString(title.company));
        m_partsList->setChecked(m_drawing.partsList);
    }

    const DrawingView* view = nullptr;
    const DrawingDimension* dimension = nullptr;
    if (m_selected.kind == SheetView::Selected::Kind::View) {
        for (const DrawingView& each : m_drawing.views) {
            if (each.id == m_selected.id) {
                view = &each;
            }
        }
    } else if (m_selected.kind == SheetView::Selected::Kind::Dimension) {
        for (const DrawingDimension& each : m_drawing.dimensions) {
            if (each.id == m_selected.id) {
                dimension = &each;
            }
        }
    }
    m_viewBox->setVisible(view != nullptr);
    if (view != nullptr) {
        m_viewKind->setText(viewKindName(view->kind));
        // A detail can have a scale off the list.
        if (m_scale->findData(view->scale) < 0) {
            m_scale->addItem(QString::fromStdString(drawing::scaleText(view->scale)), view->scale);
        }
        m_scale->setCurrentIndex(m_scale->findData(view->scale));
        m_hidden->setChecked(view->showHidden);
        m_centerMarks->setChecked(view->centerMarks);
        m_flipped->setChecked(view->sectionFlipped);
        m_flipped->setVisible(view->kind == ViewKind::Section);
        // A view taken from another shows its parent's parts as they are there.
        const bool own = view->kind != ViewKind::Section && view->kind != ViewKind::Detail &&
                         view->kind != ViewKind::Auxiliary;
        auto* form = m_viewBox->findChild<QFormLayout*>();
        m_explodeRow->setVisible(own);
        form->setRowVisible(m_explodeRow, own);
        const bool auxiliary = view->kind == ViewKind::Auxiliary;
        form->setRowVisible(m_auxiliaryAngle, auxiliary);
        m_auxiliaryAngle->setValue(view->auxiliaryAngle);
        form->setRowVisible(m_breaksRow, !view->breaks.empty());
        m_breaksText->setText(view->breaks.size() == 1 ? tr("1 break")
                                                       : tr("%1 breaks").arg(view->breaks.size()));
        const QSignalBlocker e(m_explode);
        const QSignalBlocker f(m_explodeAmount);
        m_explode->setCurrentIndex(
            view->explode == 0.0 ? 0
                                 : m_explode->findData(static_cast<int>(view->explodeDirection)));
        if (view->explode != 0.0) {
            m_explodeAmount->setValue(view->explode);
        }
        m_explodeAmount->setEnabled(view->explode != 0.0);
    }
    m_dimensionBox->setVisible(dimension != nullptr);
    if (dimension != nullptr) {
        m_suffix->setText(QString::fromStdString(dimension->suffix));
        m_offset->setValue(dimension->offset);
    }
    fillSymbol(selectedNote());
    m_filling = false;
}

document::DrawingNote* DrawingPanel::selectedNote() {
    if (m_selected.kind != SheetView::Selected::Kind::Note) {
        return nullptr;
    }
    for (document::DrawingNote& note : m_drawing.notes) {
        if (note.id == m_selected.id && note.symbol != document::SymbolKind::None) {
            return &note;
        }
    }
    return nullptr;
}

void DrawingPanel::createSymbolBox(QVBoxLayout* layout) {
    using document::GeometricCharacteristic;
    m_symbolBox = new QGroupBox(tr("Symbol"), this);
    m_symbolBox->setObjectName(QStringLiteral("symbolBox"));
    auto* form = new QFormLayout(m_symbolBox);

    m_characteristic = new QComboBox(m_symbolBox);
    m_characteristic->setObjectName(QStringLiteral("symbolCharacteristic"));
    const std::array<std::pair<GeometricCharacteristic, QString>, 14> characteristics{{
        {GeometricCharacteristic::Straightness, tr("Straightness")},
        {GeometricCharacteristic::Flatness, tr("Flatness")},
        {GeometricCharacteristic::Circularity, tr("Circularity (roundness)")},
        {GeometricCharacteristic::Cylindricity, tr("Cylindricity")},
        {GeometricCharacteristic::LineProfile, tr("Profile of a line")},
        {GeometricCharacteristic::SurfaceProfile, tr("Profile of a surface")},
        {GeometricCharacteristic::Angularity, tr("Angularity")},
        {GeometricCharacteristic::Perpendicularity, tr("Perpendicularity")},
        {GeometricCharacteristic::Parallelism, tr("Parallelism")},
        {GeometricCharacteristic::Position, tr("Position")},
        {GeometricCharacteristic::Concentricity, tr("Concentricity")},
        {GeometricCharacteristic::Symmetry, tr("Symmetry")},
        {GeometricCharacteristic::CircularRunout, tr("Circular runout")},
        {GeometricCharacteristic::TotalRunout, tr("Total runout")},
    }};
    for (const auto& [characteristic, name] : characteristics) {
        m_characteristic->addItem(name, static_cast<int>(characteristic));
    }
    form->addRow(tr("Controls"), m_characteristic);
    m_tolerance = new QLineEdit(m_symbolBox);
    m_tolerance->setObjectName(QStringLiteral("symbolTolerance"));
    m_tolerance->setPlaceholderText(QStringLiteral("0.05"));
    form->addRow(tr("Tolerance"), m_tolerance);
    m_diametral = new QCheckBox(tr("Round zone (Ø)"), m_symbolBox);
    m_diametral->setObjectName(QStringLiteral("symbolDiametral"));
    form->addRow(m_diametral);
    m_condition = new QComboBox(m_symbolBox);
    m_condition->setObjectName(QStringLiteral("symbolCondition"));
    m_condition->addItem(tr("At any size"), static_cast<int>(document::MaterialCondition::None));
    m_condition->addItem(tr("At most material (M)"),
                         static_cast<int>(document::MaterialCondition::Maximum));
    m_condition->addItem(tr("At least material (L)"),
                         static_cast<int>(document::MaterialCondition::Least));
    form->addRow(tr("Holds"), m_condition);
    m_datums = new QLineEdit(m_symbolBox);
    m_datums->setObjectName(QStringLiteral("symbolDatums"));
    m_datums->setPlaceholderText(QStringLiteral("A B C"));
    m_datums->setToolTip(tr("The datums it is measured from, the first first, up to three"));
    form->addRow(tr("Datums"), m_datums);
    m_symbolText = new QLineEdit(m_symbolBox);
    m_symbolText->setObjectName(QStringLiteral("symbolText"));
    form->addRow(tr("Text"), m_symbolText);
    m_process = new QComboBox(m_symbolBox);
    m_process->setObjectName(QStringLiteral("symbolProcess"));
    m_process->addItem(tr("Any way"), static_cast<int>(document::SurfaceProcess::Any));
    m_process->addItem(tr("Machined"), static_cast<int>(document::SurfaceProcess::Machined));
    m_process->addItem(tr("Not machined"), static_cast<int>(document::SurfaceProcess::NotMachined));
    form->addRow(tr("Made"), m_process);
    m_weld = new QComboBox(m_symbolBox);
    m_weld->setObjectName(QStringLiteral("symbolWeld"));
    const std::array<std::pair<document::WeldKind, QString>, 7> welds{{
        {document::WeldKind::Fillet, tr("Fillet")},
        {document::WeldKind::SquareGroove, tr("Square groove")},
        {document::WeldKind::VGroove, tr("V groove")},
        {document::WeldKind::BevelGroove, tr("Bevel groove")},
        {document::WeldKind::Plug, tr("Plug")},
        {document::WeldKind::Spot, tr("Spot")},
        {document::WeldKind::Seam, tr("Seam")},
    }};
    for (const auto& [kind, name] : welds) {
        m_weld->addItem(name, static_cast<int>(kind));
    }
    form->addRow(tr("Weld"), m_weld);
    m_otherSide = new QCheckBox(tr("On the other side"), m_symbolBox);
    m_otherSide->setObjectName(QStringLiteral("symbolOtherSide"));
    m_otherSide->setToolTip(tr("Welded on the side away from the arrow: drawn over the line"));
    form->addRow(m_otherSide);
    m_allAround = new QCheckBox(tr("All around"), m_symbolBox);
    m_allAround->setObjectName(QStringLiteral("symbolAllAround"));
    form->addRow(m_allAround);
    m_fieldWeld = new QCheckBox(tr("Field weld"), m_symbolBox);
    m_fieldWeld->setObjectName(QStringLiteral("symbolFieldWeld"));
    m_fieldWeld->setToolTip(tr("Welded where the parts are put together, not in the shop"));
    form->addRow(m_fieldWeld);
    layout->addWidget(m_symbolBox);

    // Each control changes its field of the selected symbol, as one step.
    const auto change = [this](const QString& label, auto apply) {
        if (m_filling) {
            return;
        }
        document::DrawingNote* note = selectedNote();
        if (note == nullptr) {
            return;
        }
        const document::DrawingNote before = *note;
        apply(*note);
        if (*note != before) {
            edit(label);
        }
    };
    connect(m_characteristic, &QComboBox::activated, this, [this, change](int index) {
        change(tr("Change Tolerance"), [this, index](document::DrawingNote& note) {
            note.characteristic =
                static_cast<GeometricCharacteristic>(m_characteristic->itemData(index).toInt());
        });
    });
    connect(m_tolerance, &QLineEdit::editingFinished, this, [this, change] {
        change(tr("Change Tolerance"), [this](document::DrawingNote& note) {
            note.tolerance = m_tolerance->text().trimmed().toStdString();
        });
    });
    connect(m_diametral, &QCheckBox::toggled, this, [change](bool on) {
        change(tr("Change Tolerance"), [on](document::DrawingNote& note) { note.diametral = on; });
    });
    connect(m_condition, &QComboBox::activated, this, [this, change](int index) {
        change(tr("Change Tolerance"), [this, index](document::DrawingNote& note) {
            note.condition =
                static_cast<document::MaterialCondition>(m_condition->itemData(index).toInt());
        });
    });
    connect(m_datums, &QLineEdit::editingFinished, this, [this, change] {
        change(tr("Change Datums"), [this](document::DrawingNote& note) {
            note.datums.clear();
            for (const QString& datum : m_datums->text().split(
                     QRegularExpression(QStringLiteral("[\\s,|]+")), Qt::SkipEmptyParts)) {
                if (note.datums.size() < 3) {
                    note.datums.push_back(datum.toUpper().toStdString());
                }
            }
        });
    });
    connect(m_symbolText, &QLineEdit::editingFinished, this, [this, change] {
        change(tr("Change Symbol"), [this](document::DrawingNote& note) {
            const QString text = m_symbolText->text().trimmed();
            note.text =
                (note.symbol == document::SymbolKind::Datum ? text.toUpper() : text).toStdString();
        });
    });
    connect(m_process, &QComboBox::activated, this, [this, change](int index) {
        change(tr("Change Surface Finish"), [this, index](document::DrawingNote& note) {
            note.process =
                static_cast<document::SurfaceProcess>(m_process->itemData(index).toInt());
        });
    });
    connect(m_weld, &QComboBox::activated, this, [this, change](int index) {
        change(tr("Change Weld"), [this, index](document::DrawingNote& note) {
            note.weld = static_cast<document::WeldKind>(m_weld->itemData(index).toInt());
        });
    });
    connect(m_otherSide, &QCheckBox::toggled, this, [change](bool on) {
        change(tr("Change Weld"), [on](document::DrawingNote& note) { note.otherSide = on; });
    });
    connect(m_allAround, &QCheckBox::toggled, this, [change](bool on) {
        change(tr("Change Weld"), [on](document::DrawingNote& note) { note.allAround = on; });
    });
    connect(m_fieldWeld, &QCheckBox::toggled, this, [change](bool on) {
        change(tr("Change Weld"), [on](document::DrawingNote& note) { note.fieldWeld = on; });
    });
}

void DrawingPanel::fillSymbol(const document::DrawingNote* note) {
    m_symbolBox->setVisible(note != nullptr);
    if (note == nullptr) {
        return;
    }
    using document::SymbolKind;
    auto* form = m_symbolBox->findChild<QFormLayout*>();
    const bool frame = note->symbol == SymbolKind::FeatureControl;
    const bool weld = note->symbol == SymbolKind::Weld;
    for (QWidget* field : std::initializer_list<QWidget*>{m_characteristic, m_tolerance,
                                                          m_diametral, m_condition, m_datums}) {
        form->setRowVisible(field, frame);
    }
    for (QWidget* field :
         std::initializer_list<QWidget*>{m_weld, m_otherSide, m_allAround, m_fieldWeld}) {
        form->setRowVisible(field, weld);
    }
    form->setRowVisible(m_symbolText, !frame);
    form->setRowVisible(m_process, note->symbol == SymbolKind::SurfaceFinish);
    switch (note->symbol) {
    case SymbolKind::FeatureControl:
        m_symbolBox->setTitle(tr("Feature control frame"));
        break;
    case SymbolKind::Datum:
        m_symbolBox->setTitle(tr("Datum"));
        break;
    case SymbolKind::SurfaceFinish:
        m_symbolBox->setTitle(tr("Surface finish"));
        break;
    case SymbolKind::Weld:
        m_symbolBox->setTitle(tr("Weld"));
        break;
    case SymbolKind::None:
        break;
    }
    if (auto* textLabel = qobject_cast<QLabel*>(form->labelForField(m_symbolText))) {
        textLabel->setText(note->symbol == SymbolKind::Datum           ? tr("Letter")
                           : note->symbol == SymbolKind::SurfaceFinish ? tr("Roughness")
                                                                       : tr("Size"));
    }
    m_characteristic->setCurrentIndex(
        m_characteristic->findData(static_cast<int>(note->characteristic)));
    m_tolerance->setText(QString::fromStdString(note->tolerance));
    m_diametral->setChecked(note->diametral);
    m_condition->setCurrentIndex(m_condition->findData(static_cast<int>(note->condition)));
    QStringList datums;
    for (const std::string& datum : note->datums) {
        datums.append(QString::fromStdString(datum));
    }
    m_datums->setText(datums.join(QLatin1Char(' ')));
    m_symbolText->setText(QString::fromStdString(note->text));
    m_process->setCurrentIndex(m_process->findData(static_cast<int>(note->process)));
    m_weld->setCurrentIndex(m_weld->findData(static_cast<int>(note->weld)));
    m_otherSide->setChecked(note->otherSide);
    m_allAround->setChecked(note->allAround);
    m_fieldWeld->setChecked(note->fieldWeld);
}

} // namespace lcad::app
