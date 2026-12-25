// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <lcad/sketch/Sketch.h>

#include <QDialog>
#include <QFont>
#include <QString>

#include <vector>

class QDoubleSpinBox;
class QFontComboBox;
class QLineEdit;

namespace lcad::app {

/// Writes the outlines of `text` into `sketch` as curves: lines, and splines of the font's
/// curves, each outline joined end to end. The letters are `height` tall, the size of the font
/// (capitals are about seven tenths of it), in `font`, and start at `at` on the line they stand
/// on, going along the sketch's X. Returns the curves added. Throws std::invalid_argument if the
/// text has no outline in that font, or the height is not more than zero.
std::vector<sketch::EntityId> writeText(sketch::Sketch& sketch, const QString& text,
                                        const QFont& font, double height, sketch::Point2 at);

/// Asks what text to write into a sketch, in what font, how tall, and where.
class SketchTextDialog : public QDialog {
    Q_OBJECT

public:
    explicit SketchTextDialog(QWidget* parent = nullptr);

    [[nodiscard]] QString text() const;
    [[nodiscard]] QFont textFont() const;
    [[nodiscard]] double height() const;
    /// Where the letters start, on the line they stand on.
    [[nodiscard]] sketch::Point2 position() const;
    void setPosition(sketch::Point2 at);

private:
    QLineEdit* m_text;
    QFontComboBox* m_font;
    QDoubleSpinBox* m_height;
    QDoubleSpinBox* m_x;
    QDoubleSpinBox* m_y;
};

} // namespace lcad::app
