// SPDX-License-Identifier: GPL-3.0-or-later

#include <lcad/app/SketchText.h>

#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFontComboBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPainterPath>
#include <QPushButton>
#include <QVBoxLayout>

#include <cmath>
#include <stdexcept>

namespace lcad::app {

namespace {

// Ends closer than this, in millimeters, are one place.
constexpr double samePlace = 1e-5;

double apart(sketch::Point2 a, sketch::Point2 b) {
    return std::hypot(a.x - b.x, a.y - b.y);
}

} // namespace

std::vector<sketch::EntityId> writeText(sketch::Sketch& sketch, const QString& text,
                                        const QFont& font, double height, sketch::Point2 at) {
    if (!std::isfinite(height) || height <= 0.0) {
        throw std::invalid_argument("writeText: the height has to be more than zero");
    }
    // Large, so that the outlines are the font's own rather than fitted to pixels, then scaled.
    constexpr int size = 1000;
    QFont large(font);
    large.setPixelSize(size);
    large.setHintingPreference(QFont::PreferNoHinting);
    QPainterPath path;
    path.addText(QPointF(0.0, 0.0), large, text);
    const double scale = height / size;
    // Down the page is up the sketch.
    const auto place = [&](const QPointF& p) {
        return sketch::Point2{at.x + p.x() * scale, at.y - p.y() * scale};
    };

    sketch::Sketch work = sketch;
    std::vector<sketch::EntityId> added;
    std::vector<sketch::EntityId> outline;
    // Joins each curve of the outline drawn so far to the next, and the last to the first where
    // it comes back to it.
    const auto finish = [&] {
        for (std::size_t i = 0; i < outline.size(); ++i) {
            const sketch::Entity* curve = work.find(outline[i]);
            const sketch::Entity* next = work.find(outline[(i + 1) % outline.size()]);
            if (outline.size() < 2 ||
                apart(work.position(curve->end), work.position(next->start)) > samePlace) {
                continue;
            }
            work.addConstraint(sketch::ConstraintKind::Coincident, curve->end, next->start);
        }
        added.insert(added.end(), outline.begin(), outline.end());
        outline.clear();
    };
    sketch::Point2 pen{at.x, at.y};
    for (int i = 0; i < path.elementCount(); ++i) {
        const QPainterPath::Element element = path.elementAt(i);
        if (element.isMoveTo()) {
            finish();
            pen = place(element);
        } else if (element.isLineTo()) {
            const sketch::Point2 to = place(element);
            if (apart(pen, to) > samePlace) {
                outline.push_back(work.addLine(pen, to));
                pen = to;
            }
        } else if (element.isCurveTo() && i + 2 < path.elementCount()) {
            // A cubic piece is a spline of four control points; one whose control points fall
            // on its ends has fewer.
            std::vector<sketch::Point2> poles{pen};
            for (int k = 0; k < 3; ++k) {
                const sketch::Point2 p = place(path.elementAt(i + k));
                if (apart(poles.back(), p) > samePlace) {
                    poles.push_back(p);
                }
            }
            i += 2;
            if (poles.size() >= 3) {
                outline.push_back(work.addSpline(poles));
            } else if (poles.size() == 2) {
                outline.push_back(work.addLine(poles.front(), poles.back()));
            }
            pen = poles.back();
        }
    }
    finish();
    if (added.empty()) {
        throw std::invalid_argument("writeText: the text has no letters to draw");
    }
    sketch = std::move(work);
    return added;
}

SketchTextDialog::SketchTextDialog(QWidget* parent) : QDialog(parent) {
    setObjectName(QStringLiteral("sketchTextDialog"));
    setWindowTitle(tr("Text"));
    auto* layout = new QVBoxLayout(this);
    auto* intro = new QLabel(tr("The letters' outlines go into the sketch as lines and splines, "
                                "to pull, cut, or change like any curves."),
                             this);
    intro->setWordWrap(true);
    layout->addWidget(intro);
    auto* form = new QFormLayout();
    layout->addLayout(form);
    m_text = new QLineEdit(tr("Text"), this);
    m_text->setObjectName(QStringLiteral("sketchText"));
    form->addRow(tr("Text"), m_text);
    m_font = new QFontComboBox(this);
    m_font->setObjectName(QStringLiteral("sketchTextFont"));
    m_font->setCurrentFont(QFont(QStringLiteral("Sans Serif")));
    form->addRow(tr("Font"), m_font);
    const auto length = [this](const QString& name, double minimum, double value) {
        auto* box = new QDoubleSpinBox(this);
        box->setObjectName(name);
        box->setRange(minimum, 100000.0);
        box->setDecimals(3);
        box->setSuffix(tr(" mm"));
        box->setValue(value);
        return box;
    };
    m_height = length(QStringLiteral("sketchTextHeight"), 0.01, 10.0);
    m_height->setToolTip(tr("The size of the font: capitals are about seven tenths of it."));
    form->addRow(tr("Height"), m_height);
    m_x = length(QStringLiteral("sketchTextX"), -100000.0, 0.0);
    m_y = length(QStringLiteral("sketchTextY"), -100000.0, 0.0);
    m_x->setToolTip(tr("Where the letters start, on the line they stand on."));
    m_y->setToolTip(m_x->toolTip());
    form->addRow(tr("Start X"), m_x);
    form->addRow(tr("Start Y"), m_y);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    // Nothing to write, nothing to accept.
    connect(m_text, &QLineEdit::textChanged, this, [buttons](const QString& typed) {
        buttons->button(QDialogButtonBox::Ok)->setEnabled(!typed.trimmed().isEmpty());
    });
}

QString SketchTextDialog::text() const {
    return m_text->text();
}

QFont SketchTextDialog::textFont() const {
    return m_font->currentFont();
}

double SketchTextDialog::height() const {
    return m_height->value();
}

sketch::Point2 SketchTextDialog::position() const {
    return {m_x->value(), m_y->value()};
}

void SketchTextDialog::setPosition(sketch::Point2 at) {
    m_x->setValue(at.x);
    m_y->setValue(at.y);
}

} // namespace lcad::app
