// SPDX-License-Identifier: GPL-3.0-or-later

#include <lcad/app/Commands.h>
#include <lcad/app/DrawingWorkspace.h>
#include <lcad/app/MainWindow.h>
#include <lcad/app/Theme.h>
#include <lcad/document/Document.h>
#include <lcad/kernel/Modeling.h>
#include <lcad/kernel/Primitives.h>
#include <lcad/kernel/Transform.h>
#include <lcad/viewport/ViewportWidget.h>

#include <FrameChecks.h>
#include <GraphicsMessages.h>
#include <GuiHelpers.h>

#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFile>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPushButton>
#include <QRegularExpression>
#include <QSettings>
#include <QStackedWidget>
#include <QTemporaryDir>
#include <QTest>
#include <QToolBar>
#include <QToolButton>

#include <algorithm>
#include <cmath>

using lcad::app::DrawingWorkspace;
using lcad::app::MainWindow;
using lcad::app::SheetView;
using lcad::app::Workspace;
using lcad::document::DimensionKind;
using lcad::document::Drawing;
using lcad::document::ObjectId;
using lcad::document::ViewKind;
using lcad::drawing::Point2D;
using lcad::test::keepFrame;

namespace {

// A plate of 60 by 40 by 10 with a hole of radius 5 through it.
lcad::kernel::Shape plate() {
    using namespace lcad::kernel;
    const NamedShape box = nameFaces(makeBox(60.0, 40.0, 10.0), "p");
    const NamedShape hole = nameFaces(translated(makeCylinder(5.0, 12.0), 30.0, 20.0, -1.0), "h");
    return combine(box, hole, Combination::Cut).shape;
}

} // namespace

// Drawings as the window offers them: a workspace of their own, a sheet of views of the model,
// dimensions by a click on what they measure, sections, details, notes, the title block, and PDF
// and DXF files.
class DrawingInterfaceTest : public QObject {
    Q_OBJECT

public:
    static void initMain() {
        lcad::viewport::prepareApplication();
        qunsetenv("XDG_CURRENT_DESKTOP");
        static QTemporaryDir settingsDirectory;
        QCoreApplication::setOrganizationName(QStringLiteral("LCAD"));
        QCoreApplication::setApplicationName(QStringLiteral("LCAD"));
        QSettings::setPath(QSettings::NativeFormat, QSettings::UserScope, settingsDirectory.path());
    }

private slots:
    void init();
    void cleanup();

    void theWorkspaceChangesWhatTheWindowIsFor();
    void aSheetGetsDimensionsByClickingWhatTheyMeasure();
    void sectionsDetailsAndNotesAreAddedAndMoved();
    void auxiliaryAndBrokenViewsAreAddedByClicks();
    void symbolsAreAddedAndChangedInThePanel();
    void theTitleBlockAndTheSheetAreChangedInThePanel();
    void aSheetFollowsTheModelAndUndo();
    void aDrawingIsExportedSavedAndReopened();

private:
    static bool trigger(const MainWindow& window, const char* id) {
        return window.commands()->trigger(QString::fromLatin1(id));
    }
    static QAction* action(const MainWindow& window, const char* id) {
        return window.commands()->action(QString::fromLatin1(id));
    }
    static void show(MainWindow& window) {
        window.resize(1400, 900);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        window.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&window));
    }
    static void click(MainWindow& window, const Point2D& at,
                      Qt::KeyboardModifiers modifiers = Qt::NoModifier) {
        SheetView* view = window.drawings()->view();
        QTest::mouseClick(view, Qt::LeftButton, modifiers, view->toWidget(at).toPoint());
    }
    // The view of a kind on the sheet.
    static const lcad::drawing::ViewBox& boxOf(const MainWindow& window, ViewKind kind) {
        const Drawing* drawing = window.drawings()->drawing();
        const auto view =
            std::find_if(drawing->views.begin(), drawing->views.end(),
                         [kind](const lcad::document::DrawingView& v) { return v.kind == kind; });
        const auto& boxes = window.drawings()->view()->sheet().views;
        return *std::find_if(boxes.begin(), boxes.end(), [view](const lcad::drawing::ViewBox& b) {
            return b.view == view->id;
        });
    }

    QTemporaryDir m_directory;
    lcad::test::GraphicsMessages m_graphicsMessages;
};

void DrawingInterfaceTest::init() {
    QSettings().clear();
    lcad::app::Theme::instance().load();
    QVERIFY(m_directory.isValid());
}

void DrawingInterfaceTest::cleanup() {
    const QStringList complaints = m_graphicsMessages.take();
    QVERIFY2(complaints.isEmpty(), qPrintable(complaints.join(QStringLiteral(" | "))));
}

void DrawingInterfaceTest::theWorkspaceChangesWhatTheWindowIsFor() {
    MainWindow window;
    show(window);
    window.document()->addBody("Plate", plate());
    auto* center = window.findChild<QStackedWidget*>(QStringLiteral("centerStack"));
    auto* modeling = window.findChild<QToolBar*>(QStringLiteral("modelingToolbar"));
    auto* sheetTools = window.findChild<QToolBar*>(QStringLiteral("drawingToolbar"));
    auto* box = window.findChild<QComboBox*>(QStringLiteral("workspaceBox"));
    QVERIFY(center != nullptr && modeling != nullptr && sheetTools != nullptr && box != nullptr);
    QCOMPARE(window.workspace(), Workspace::Design);
    QCOMPARE(center->currentWidget(), window.viewport());
    QVERIFY(modeling->isVisible());
    QVERIFY(!sheetTools->isVisible());
    QVERIFY(!action(window, "sketch.dimension")->isEnabled());

    // The box at the top, as a user would.
    box->setCurrentIndex(box->findText(QStringLiteral("Drawing")));
    emit box->activated(box->currentIndex());
    QCOMPARE(window.workspace(), Workspace::Drawing);
    QCOMPARE(center->currentWidget(), window.drawings()->view());
    QTRY_VERIFY(sheetTools->isVisible());
    QVERIFY(!modeling->isVisible());
    QCOMPARE(window.inspectorPanel(), window.drawings()->panel());
    // A first look gives a sheet of the model to look at.
    QVERIFY(window.drawings()->drawing() != nullptr);
    QCOMPARE(window.drawings()->drawing()->views.size(), std::size_t{4});
    QCOMPARE(window.drawings()->view()->sheet().views.size(), std::size_t{4});
    keepFrame(window.grab().toImage(), "drawing-sheet");

    // What belongs to the model cannot be started here, and D is the sheet's Dimension.
    QVERIFY(!action(window, "solid.pull")->isEnabled());
    QVERIFY(!action(window, "sketch.new")->isEnabled());
    QVERIFY(action(window, "sketch.dimension")->isEnabled());
    QVERIFY(action(window, "edit.undo")->isEnabled());
    window.drawings()->view()->setFocus();
    QTest::keyClick(&window, Qt::Key_D);
    QCOMPARE(window.drawings()->tool(), DrawingWorkspace::Tool::Dimension);
    QVERIFY(window.drawings()->panel()->promptText().contains(QStringLiteral("line")));
    QTest::keyClick(&window, Qt::Key_Escape);
    QCOMPARE(window.drawings()->tool(), DrawingWorkspace::Tool::Select);

    QVERIFY(trigger(window, "workspace.design"));
    QCOMPARE(center->currentWidget(), window.viewport());
    QCOMPARE(box->currentText(), QStringLiteral("Design"));
    QTRY_VERIFY(modeling->isVisible());
    QVERIFY(action(window, "sketch.new")->isEnabled());
    QVERIFY(!action(window, "drawing.note")->isEnabled());

    // A sketch under way is finished on the way out.
    QVERIFY(trigger(window, "sketch.new"));
    window.cancelCommand();
}

void DrawingInterfaceTest::aSheetGetsDimensionsByClickingWhatTheyMeasure() {
    MainWindow window;
    show(window);
    window.document()->addBody("Plate", plate());
    window.setWorkspace(Workspace::Drawing);
    QTRY_VERIFY(!window.drawings()->view()->sheet().views.empty());
    window.drawings()->view()->fit();

    const auto dimensions = [&window] { return window.drawings()->view()->sheet().dimensions; };
    const lcad::drawing::ViewBox top = boxOf(window, ViewKind::Top);

    // One click on a line gives its length.
    QVERIFY(trigger(window, "sketch.dimension"));
    click(window, {(top.left + top.right) / 2.0, top.bottom});
    QCOMPARE(dimensions().size(), std::size_t{1});
    QVERIFY(qAbs(dimensions()[0].value - 60.0) < 1e-6);
    QCOMPARE(window.drawings()->drawing()->dimensions[0].kind, DimensionKind::Horizontal);
    // And it goes outside the view, not across it.
    QVERIFY(window.drawings()->view()->sheet().filled.size() >= 2);

    // An upright one too, from the same tool.
    click(window, {top.right, (top.bottom + top.top) / 2.0});
    QCOMPARE(dimensions().size(), std::size_t{2});
    QVERIFY(qAbs(dimensions()[1].value - 40.0) < 1e-6);
    QCOMPARE(window.drawings()->drawing()->dimensions[1].kind, DimensionKind::Vertical);

    // A circle by its diameter; with Shift, by its radius.
    const auto circle =
        std::find_if(window.drawings()->view()->sheet().snapCircles.begin(),
                     window.drawings()->view()->sheet().snapCircles.end(),
                     [&top](const lcad::drawing::SnapCircle& c) { return c.view == top.view; });
    QVERIFY(circle != window.drawings()->view()->sheet().snapCircles.end());
    const Point2D rim{circle->center.x + circle->radius, circle->center.y};
    const Point2D center = circle->center;
    const double radius = circle->radius;
    click(window, rim);
    QCOMPARE(dimensions().size(), std::size_t{3});
    QCOMPARE(QString::fromStdString(dimensions()[2].text), QStringLiteral("Ø10"));
    click(window, {center.x - radius, center.y}, Qt::ShiftModifier);
    QCOMPARE(dimensions().size(), std::size_t{4});
    QCOMPARE(QString::fromStdString(dimensions()[3].text), QStringLiteral("R5"));

    // Two points: a mark on the first, and the prompt moves on.
    click(window, {top.left, top.bottom});
    QVERIFY(window.drawings()->panel()->promptText().contains(QStringLiteral("second")));
    click(window, {top.right, top.top});
    QCOMPARE(dimensions().size(), std::size_t{5});
    QVERIFY(qAbs(dimensions()[4].value - std::hypot(60.0, 40.0)) < 1e-6);
    // A slanted one stays by what it measures, and does not go off across the sheet.
    QCOMPARE(window.drawings()->drawing()->dimensions[4].kind, DimensionKind::Aligned);
    QVERIFY(qAbs(window.drawings()->drawing()->dimensions[4].offset) <= 10.0);
    keepFrame(window.grab().toImage(), "drawing-dimensions");

    // Selected in the Select tool, its panel shows it; its text gets a tolerance there.
    QTest::keyClick(&window, Qt::Key_Escape);
    window.drawings()->view()->setFocus();
    click(window, dimensions()[0].textAt);
    QCOMPARE(window.drawings()->view()->selected().kind, SheetView::Selected::Kind::Dimension);
    QLineEdit* suffix = window.drawings()->panel()->suffixField();
    QVERIFY(suffix->isVisible());
    suffix->setText(QStringLiteral(" ±0.1"));
    emit suffix->editingFinished();
    QCOMPARE(QString::fromStdString(dimensions()[0].text), QStringLiteral("60 ±0.1"));

    // And Delete removes it, one undo step.
    window.drawings()->view()->setFocus();
    QVERIFY(trigger(window, "edit.delete"));
    QCOMPARE(dimensions().size(), std::size_t{4});
    QVERIFY(trigger(window, "edit.undo"));
    QCOMPARE(dimensions().size(), std::size_t{5});
}

void DrawingInterfaceTest::sectionsDetailsAndNotesAreAddedAndMoved() {
    MainWindow window;
    show(window);
    window.document()->addBody("Plate", plate());
    window.setWorkspace(Workspace::Drawing);
    QTRY_VERIFY(!window.drawings()->view()->sheet().views.empty());
    window.drawings()->view()->fit();
    SheetView* view = window.drawings()->view();
    const auto kinds = [&window](ViewKind kind) {
        const auto& views = window.drawings()->drawing()->views;
        return std::count_if(views.begin(), views.end(),
                             [kind](const auto& each) { return each.kind == kind; });
    };

    // A section through the hole, across the view from above.
    lcad::drawing::ViewBox top = boxOf(window, ViewKind::Top);
    QVERIFY(trigger(window, "drawing.sectionAcross"));
    click(window, {(top.left + top.right) / 2.0, (top.bottom + top.top) / 2.0});
    QCOMPARE(kinds(ViewKind::Section), 1);
    QCOMPARE(window.drawings()->tool(), DrawingWorkspace::Tool::Select);
    QVERIFY2(view->sheet().problems.empty(),
             qPrintable(QString::fromStdString(
                 view->sheet().problems.empty() ? std::string() : view->sheet().problems.front())));
    QVERIFY(
        std::any_of(view->sheet().labels.begin(), view->sheet().labels.end(),
                    [](const lcad::drawing::Label& label) { return label.text == "SECTION A-A"; }));
    QVERIFY(std::any_of(
        view->sheet().strokes.begin(), view->sheet().strokes.end(),
        [](const lcad::drawing::Stroke& s) { return s.pen == lcad::drawing::Pen::Hatch; }));

    // A detail of its corner, which goes by the next letter.
    QVERIFY(trigger(window, "drawing.detail"));
    click(window, {top.right, top.top});
    QCOMPARE(kinds(ViewKind::Detail), 1);
    QVERIFY(std::any_of(
        view->sheet().labels.begin(), view->sheet().labels.end(),
        [](const lcad::drawing::Label& label) { return label.text.rfind("DETAIL B", 0) == 0; }));

    // A note: click where, type, Enter.
    QVERIFY(trigger(window, "drawing.note"));
    click(window, {40.0, 60.0});
    QVERIFY(view->textField() != nullptr);
    QTest::keyClicks(view->textField(), QStringLiteral("Break all edges"));
    QTest::keyClick(view->textField(), Qt::Key_Return);
    QTRY_VERIFY(view->textField() == nullptr);
    QCOMPARE(window.drawings()->drawing()->notes.size(), std::size_t{1});
    QVERIFY(std::any_of(
        view->sheet().labels.begin(), view->sheet().labels.end(),
        [](const lcad::drawing::Label& label) { return label.text == "Break all edges"; }));

    // A balloon: click the part, then where it goes; it offers the next item number.
    QVERIFY(trigger(window, "drawing.balloon"));
    click(window, {(top.left + top.right) / 2.0, (top.bottom + top.top) / 2.0});
    QVERIFY(view->textField() == nullptr);
    click(window, {top.right + 25.0, top.top + 15.0});
    QVERIFY(view->textField() != nullptr);
    QCOMPARE(view->textField()->text(), QStringLiteral("1"));
    QTest::keyClick(view->textField(), Qt::Key_Return);
    QTRY_VERIFY(view->textField() == nullptr);
    QCOMPARE(window.drawings()->drawing()->notes.size(), std::size_t{2});
    QVERIFY(window.drawings()->drawing()->notes.back().balloon);
    QVERIFY(action(window, "edit.undo")->text().contains(QStringLiteral("Balloon")));
    // The tool stays on for the next one, which is numbered on.
    QCOMPARE(window.drawings()->tool(), lcad::app::DrawingWorkspace::Tool::Balloon);
    click(window, {(top.left + top.right) / 2.0, top.top - 1.0});
    click(window, {top.right + 25.0, top.top + 30.0});
    QVERIFY(view->textField() != nullptr);
    QCOMPARE(view->textField()->text(), QStringLiteral("2"));
    QTest::keyClick(view->textField(), Qt::Key_Escape);
    window.drawings()->setTool(lcad::app::DrawingWorkspace::Tool::Select);
    keepFrame(window.grab().toImage(), "drawing-section-detail");

    // A view is dragged to another place, one undo step, with what it shows.
    const lcad::drawing::ViewBox iso = boxOf(window, ViewKind::Isometric);
    const QPoint from = view->toWidget({iso.x, iso.y}).toPoint();
    const QPoint to = from + QPoint(-40, 30);
    QTest::mousePress(view, Qt::LeftButton, Qt::NoModifier, from);
    QMouseEvent move(QEvent::MouseMove, to, view->mapToGlobal(to), Qt::NoButton, Qt::LeftButton,
                     Qt::NoModifier);
    QApplication::sendEvent(view, &move);
    QTest::mouseRelease(view, Qt::LeftButton, Qt::NoModifier, to);
    const lcad::drawing::ViewBox moved = boxOf(window, ViewKind::Isometric);
    QVERIFY(moved.x < iso.x - 1.0);
    QVERIFY(moved.y < iso.y - 1.0);
    QVERIFY(action(window, "edit.undo")->text().contains(QStringLiteral("Move View")));
    QVERIFY(trigger(window, "edit.undo"));
    QVERIFY(qAbs(boxOf(window, ViewKind::Isometric).x - iso.x) < 1e-6);

    // A view goes with what is taken from it.
    click(window, {top.x, top.y});
    QCOMPARE(view->selected().kind, SheetView::Selected::Kind::View);
    QVERIFY(window.drawings()->panel()->hiddenBox()->isVisible());
    QVERIFY(trigger(window, "edit.delete"));
    QCOMPARE(kinds(ViewKind::Top), 0);
    QCOMPARE(kinds(ViewKind::Section), 0);
    QCOMPARE(kinds(ViewKind::Detail), 0);
    QVERIFY(trigger(window, "edit.undo"));
    QCOMPARE(kinds(ViewKind::Detail), 1);

    // Added from the menu, a view lands on the sheet.
    const std::size_t before = window.drawings()->drawing()->views.size();
    QVERIFY(trigger(window, "drawing.view.back"));
    QCOMPARE(window.drawings()->drawing()->views.size(), before + 1);
    QCOMPARE(view->selected().kind, SheetView::Selected::Kind::View);
}

void DrawingInterfaceTest::auxiliaryAndBrokenViewsAreAddedByClicks() {
    using namespace lcad::kernel;
    MainWindow window;
    show(window);
    // A long bar, and beside it a block turned so that its top slopes up at 30 degrees.
    window.document()->addBody("Bar", makeBox(160.0, 20.0, 10.0));
    window.document()->addBody(
        "Block", placed(makeBox(30.0, 20.0, 10.0),
                        translation({190.0, 0.0, 0.0}) *
                            rotation({{0.0, 0.0, 0.0}, {0.0, 1.0, 0.0}}, -std::acos(-1.0) / 6.0)));
    window.setWorkspace(Workspace::Drawing);
    QTRY_VERIFY(!window.drawings()->view()->sheet().views.empty());
    window.drawings()->view()->fit();
    SheetView* view = window.drawings()->view();
    const auto viewsOf = [&window](ViewKind kind) {
        std::vector<lcad::document::DrawingView> found;
        for (const auto& each : window.drawings()->drawing()->views) {
            if (each.kind == kind) {
                found.push_back(each);
            }
        }
        return found;
    };
    const ObjectId front = viewsOf(ViewKind::Front).front().id;

    // The Auxiliary tool: a slanted edge of the front view, then the side the view goes on.
    const lcad::drawing::SnapEdge* slanted = nullptr;
    for (const auto& edge : view->sheet().snapEdges) {
        if (edge.view == front && std::abs(edge.to.x - edge.from.x) > 1.0 &&
            std::abs(edge.to.y - edge.from.y) > 1.0) {
            slanted = &edge;
        }
    }
    QVERIFY(slanted != nullptr);
    const Point2D edgeMiddle{(slanted->from.x + slanted->to.x) / 2.0,
                             (slanted->from.y + slanted->to.y) / 2.0};
    QVERIFY(trigger(window, "drawing.auxiliary"));
    click(window, edgeMiddle);
    QCOMPARE(window.drawings()->tool(), DrawingWorkspace::Tool::Auxiliary);
    QVERIFY(window.drawings()->panel()->promptText().contains(QStringLiteral("side")));
    // Below and to the right of the front view.
    const lcad::drawing::ViewBox frontBox = boxOf(window, ViewKind::Front);
    click(window, {frontBox.x + 25.0, frontBox.y - 45.0});
    QCOMPARE(window.drawings()->tool(), DrawingWorkspace::Tool::Select);
    QCOMPARE(viewsOf(ViewKind::Auxiliary).size(), std::size_t{1});
    const auto auxiliary = viewsOf(ViewKind::Auxiliary).front();
    QCOMPARE(auxiliary.parent, front);
    // Square to the edge, which slopes at 30 degrees: from up and to the left of it in
    // first-angle projection, which puts the view on the other side from where it looks.
    const bool firstAngle =
        window.drawings()->drawing()->standard == lcad::document::DrawingStandard::Iso;
    QVERIFY2(std::abs(auxiliary.auxiliaryAngle - (firstAngle ? 120.0 : 300.0)) < 1e-3,
             qPrintable(QString::number(auxiliary.auxiliaryAngle)));
    QVERIFY(view->sheet().problems.empty());
    QVERIFY(std::any_of(view->sheet().labels.begin(), view->sheet().labels.end(),
                        [&auxiliary](const lcad::drawing::Label& label) {
                            return label.text == "VIEW " + auxiliary.label;
                        }));
    QVERIFY(action(window, "edit.undo")->text().contains(QStringLiteral("Auxiliary")));
    // It is selected, and the panel turns it.
    QCOMPARE(view->selected().id, auxiliary.id);
    auto* angle = window.drawings()->panel()->findChild<QDoubleSpinBox*>(
        QStringLiteral("viewAuxiliaryAngle"));
    QVERIFY(angle != nullptr);
    QVERIFY(angle->isVisible());
    QCOMPARE(angle->value(), auxiliary.auxiliaryAngle);
    angle->setValue(90.0);
    emit angle->editingFinished();
    QCOMPARE(viewsOf(ViewKind::Auxiliary).front().auxiliaryAngle, 90.0);
    QVERIFY(action(window, "edit.undo")->text().contains(QStringLiteral("Turn Auxiliary View")));
    QVERIFY(trigger(window, "edit.undo"));
    QVERIFY(std::abs(viewsOf(ViewKind::Auxiliary).front().auxiliaryAngle -
                     auxiliary.auxiliaryAngle) < 1e-9);

    // The Break tool: two clicks along the bar leave out what is between them.
    const double width = frontBox.right - frontBox.left;
    QVERIFY(trigger(window, "drawing.break"));
    click(window, {frontBox.left + width * 0.15, frontBox.y});
    QCOMPARE(window.drawings()->tool(), DrawingWorkspace::Tool::Break);
    click(window, {frontBox.left + width * 0.45, frontBox.y + 2.0});
    QCOMPARE(window.drawings()->tool(), DrawingWorkspace::Tool::Select);
    const auto broken = viewsOf(ViewKind::Front).front();
    QCOMPARE(broken.breaks.size(), std::size_t{1});
    QVERIFY(broken.breaks[0].vertical);
    QVERIFY(broken.breaks[0].to > broken.breaks[0].from + 1.0);
    const lcad::drawing::ViewBox shorter = boxOf(window, ViewKind::Front);
    QVERIFY(shorter.right - shorter.left < width - 10.0);
    QVERIFY(std::any_of(
        view->sheet().strokes.begin(), view->sheet().strokes.end(),
        [](const lcad::drawing::Stroke& s) { return s.pen == lcad::drawing::Pen::Thin; }));
    QVERIFY(action(window, "edit.undo")->text().contains(QStringLiteral("Break View")));
    // The view stays selected, and the panel says it is broken, and can join it up.
    QCOMPARE(view->selected().id, front);
    auto* breaks = window.drawings()->panel()->findChild<QLabel*>(QStringLiteral("viewBreaks"));
    QVERIFY(breaks != nullptr);
    QVERIFY(breaks->isVisible());
    QCOMPARE(breaks->text(), QStringLiteral("1 break"));
    QVERIFY(!angle->isVisible());
    keepFrame(window.grab().toImage(), "drawing-auxiliary-break");
    auto* join = window.drawings()->panel()->findChild<QPushButton*>(QStringLiteral("viewJoin"));
    QVERIFY(join != nullptr);
    join->click();
    QVERIFY(viewsOf(ViewKind::Front).front().breaks.empty());
    QVERIFY(std::abs((boxOf(window, ViewKind::Front).right - boxOf(window, ViewKind::Front).left) -
                     width) < 1e-6);
    QVERIFY(trigger(window, "edit.undo"));
    QCOMPARE(viewsOf(ViewKind::Front).front().breaks.size(), std::size_t{1});

    // Neither a detail nor an isometric view is broken.
    const lcad::drawing::ViewBox iso = boxOf(window, ViewKind::Isometric);
    QVERIFY(trigger(window, "drawing.break"));
    click(window, {iso.x, iso.y});
    QCOMPARE(window.drawings()->tool(), DrawingWorkspace::Tool::Break);
    QCOMPARE(window.drawings()->panel()->promptText(),
             QStringLiteral("Click a view where what is left out starts"));
    window.drawings()->setTool(DrawingWorkspace::Tool::Select);
}

void DrawingInterfaceTest::symbolsAreAddedAndChangedInThePanel() {
    MainWindow window;
    show(window);
    window.document()->addBody("Plate", plate());
    window.setWorkspace(Workspace::Drawing);
    QTRY_VERIFY(!window.drawings()->view()->sheet().views.empty());
    window.drawings()->view()->fit();
    SheetView* view = window.drawings()->view();
    const lcad::drawing::ViewBox front = boxOf(window, ViewKind::Front);
    const auto notes = [&window] { return window.drawings()->drawing()->notes; };
    auto* panel = window.drawings()->panel();
    auto* symbolBox = panel->findChild<QGroupBox*>(QStringLiteral("symbolBox"));
    QVERIFY(symbolBox != nullptr);
    QVERIFY(!symbolBox->isVisible());

    // The Symbol button offers the four.
    auto* symbols = window.findChild<QToolButton*>(QStringLiteral("symbolsButton"));
    QVERIFY(symbols != nullptr);
    QVERIFY(symbols->menu() != nullptr);
    QCOMPARE(symbols->menu()->actions().size(), 4);

    // A datum on the top of the plate, its letter over it.
    QVERIFY(trigger(window, "drawing.datum"));
    click(window, {front.x, front.top});
    QCOMPARE(window.drawings()->tool(), DrawingWorkspace::Tool::Datum);
    click(window, {front.x, front.top + 20.0});
    QCOMPARE(window.drawings()->tool(), DrawingWorkspace::Tool::Select);
    QCOMPARE(notes().size(), std::size_t{1});
    QCOMPARE(notes()[0].symbol, lcad::document::SymbolKind::Datum);
    QCOMPARE(notes()[0].text, std::string("A"));
    QVERIFY(action(window, "edit.undo")->text().contains(QStringLiteral("Datum")));
    QVERIFY(symbolBox->isVisible());
    QCOMPARE(symbolBox->title(), QStringLiteral("Datum"));
    // The next is B.
    QVERIFY(trigger(window, "drawing.datum"));
    click(window, {front.left, front.y});
    click(window, {front.left - 20.0, front.y});
    QCOMPARE(notes().back().text, std::string("B"));

    // A feature control frame on the top: flatness 0.1 to start, then position to A and B.
    QVERIFY(trigger(window, "drawing.featureControl"));
    click(window, {front.x + 5.0, front.top});
    click(window, {front.right + 10.0, front.top + 25.0});
    QCOMPARE(notes().back().symbol, lcad::document::SymbolKind::FeatureControl);
    QCOMPARE(notes().back().characteristic, lcad::document::GeometricCharacteristic::Flatness);
    QCOMPARE(symbolBox->title(), QStringLiteral("Feature control frame"));
    auto* characteristic = panel->findChild<QComboBox*>(QStringLiteral("symbolCharacteristic"));
    auto* tolerance = panel->findChild<QLineEdit*>(QStringLiteral("symbolTolerance"));
    auto* diametral = panel->findChild<QCheckBox*>(QStringLiteral("symbolDiametral"));
    auto* datums = panel->findChild<QLineEdit*>(QStringLiteral("symbolDatums"));
    QVERIFY(characteristic->isVisible());
    QVERIFY(!panel->findChild<QComboBox*>(QStringLiteral("symbolWeld"))->isVisible());
    characteristic->setCurrentIndex(characteristic->findText(QStringLiteral("Position")));
    emit characteristic->activated(characteristic->currentIndex());
    tolerance->setText(QStringLiteral("0.05"));
    emit tolerance->editingFinished();
    diametral->setChecked(true);
    datums->setText(QStringLiteral("a, b"));
    emit datums->editingFinished();
    const auto frame = notes().back();
    QCOMPARE(frame.characteristic, lcad::document::GeometricCharacteristic::Position);
    QCOMPARE(frame.tolerance, std::string("0.05"));
    QVERIFY(frame.diametral);
    QCOMPARE(frame.datums, (std::vector<std::string>{"A", "B"}));
    QVERIFY(std::any_of(view->sheet().labels.begin(), view->sheet().labels.end(),
                        [](const lcad::drawing::Label& label) { return label.text == "Ø0.05"; }));
    QVERIFY(action(window, "edit.undo")->text().contains(QStringLiteral("Datums")));

    // A surface finish, and a weld, each with its own fields.
    QVERIFY(trigger(window, "drawing.surfaceFinish"));
    click(window, {front.x - 10.0, front.bottom});
    click(window, {front.x - 25.0, front.bottom - 20.0});
    QCOMPARE(notes().back().symbol, lcad::document::SymbolKind::SurfaceFinish);
    auto* text = panel->findChild<QLineEdit*>(QStringLiteral("symbolText"));
    QVERIFY(text->isVisible());
    QCOMPARE(text->text(), QStringLiteral("Ra 3.2"));
    text->setText(QStringLiteral("Ra 0.8"));
    emit text->editingFinished();
    QCOMPARE(notes().back().text, std::string("Ra 0.8"));
    QVERIFY(panel->findChild<QComboBox*>(QStringLiteral("symbolProcess"))->isVisible());

    QVERIFY(trigger(window, "drawing.weld"));
    click(window, {front.right, front.bottom + 2.0});
    click(window, {front.right + 15.0, front.bottom - 25.0});
    QCOMPARE(notes().back().symbol, lcad::document::SymbolKind::Weld);
    auto* weld = panel->findChild<QComboBox*>(QStringLiteral("symbolWeld"));
    QVERIFY(weld->isVisible());
    weld->setCurrentIndex(weld->findText(QStringLiteral("V groove")));
    emit weld->activated(weld->currentIndex());
    panel->findChild<QCheckBox*>(QStringLiteral("symbolAllAround"))->setChecked(true);
    QCOMPARE(notes().back().weld, lcad::document::WeldKind::VGroove);
    QVERIFY(notes().back().allAround);
    QTest::qWait(50);
    keepFrame(window.grab().toImage(), "drawing-symbols");

    // A symbol is picked by a click on it, moved, and deleted as a note is.
    window.drawings()->view()->setSelected({});
    const auto placed = std::find_if(
        view->sheet().notes.begin(), view->sheet().notes.end(),
        [&frame](const lcad::drawing::PlacedNote& note) { return note.id == frame.id; });
    QVERIFY(placed != view->sheet().notes.end());
    click(window, {(placed->left + placed->right) / 2.0, (placed->bottom + placed->top) / 2.0});
    QCOMPARE(view->selected().kind, SheetView::Selected::Kind::Note);
    QCOMPARE(view->selected().id, frame.id);
    QVERIFY(symbolBox->isVisible());
    QVERIFY(trigger(window, "edit.delete"));
    QCOMPARE(notes().size(), std::size_t{4});
    QVERIFY(!symbolBox->isVisible());
}

void DrawingInterfaceTest::theTitleBlockAndTheSheetAreChangedInThePanel() {
    MainWindow window;
    show(window);
    window.document()->addBody("Plate", plate());
    window.setWorkspace(Workspace::Drawing);
    QTRY_VERIFY(!window.drawings()->view()->sheet().views.empty());
    lcad::app::DrawingPanel* panel = window.drawings()->panel();

    panel->titleField()->setText(QStringLiteral("Mounting plate"));
    emit panel->titleField()->editingFinished();
    panel->partNumberField()->setText(QStringLiteral("LC-0042"));
    emit panel->partNumberField()->editingFinished();
    const auto& labels = window.drawings()->view()->sheet().labels;
    QVERIFY(std::any_of(labels.begin(), labels.end(), [](const lcad::drawing::Label& label) {
        return label.text == "Mounting plate";
    }));
    QVERIFY(action(window, "edit.undo")->text().contains(QStringLiteral("Part Number")));

    // A parts list above the title block.
    panel->partsListBox()->setChecked(true);
    QVERIFY(window.drawings()->drawing()->partsList);
    {
        const auto& listed = window.drawings()->view()->sheet().labels;
        QVERIFY(std::any_of(listed.begin(), listed.end(),
                            [](const lcad::drawing::Label& label) { return label.text == "Qty"; }));
    }

    // Another sheet size.
    panel->sizeBox()->setCurrentIndex(panel->sizeBox()->findText(QStringLiteral("A2")));
    emit panel->sizeBox()->activated(panel->sizeBox()->currentIndex());
    QCOMPARE(window.drawings()->view()->sheet().width, 594.0);
    QCOMPARE(window.drawings()->drawing()->size, lcad::document::SheetSize::A2);

    // The standard: and a second drawing beside the first, chosen in the panel.
    panel->standardBox()->setCurrentIndex(1);
    emit panel->standardBox()->activated(1);
    QCOMPARE(window.drawings()->drawing()->standard, lcad::document::DrawingStandard::Ansi);
    QVERIFY(trigger(window, "drawing.new"));
    QCOMPARE(window.document()->drawings().size(), std::size_t{2});
    QCOMPARE(panel->drawingBox()->count(), 2);
    QCOMPARE(window.drawings()->drawing()->name, std::string("Drawing 2"));
    emit panel->drawingChosen(window.document()->drawings().front().id);
    QCOMPARE(window.drawings()->drawing()->name, std::string("Drawing 1"));
    QVERIFY(trigger(window, "drawing.delete"));
    QCOMPARE(window.document()->drawings().size(), std::size_t{1});
    QCOMPARE(window.drawings()->drawing()->name, std::string("Drawing 2"));
}

void DrawingInterfaceTest::aSheetFollowsTheModelAndUndo() {
    MainWindow window;
    show(window);
    const ObjectId body = window.document()->addBody("Plate", plate());
    window.setWorkspace(Workspace::Drawing);
    QTRY_VERIFY(!window.drawings()->view()->sheet().views.empty());
    const auto width = [&window] {
        const lcad::drawing::ViewBox box = boxOf(window, ViewKind::Front);
        return box.right - box.left;
    };
    const double before = width();

    // Another body beside the first widens every view of the whole model.
    const ObjectId second =
        window.document()->addBody("Block", lcad::kernel::makeBox(200.0, 40.0, 10.0));
    QVERIFY(width() > before);
    // Hidden, it is left out again.
    window.document()->setBodyVisible(second, false);
    QVERIFY(qAbs(width() - before) < 1e-6);

    // With nothing to show, the panel says so.
    window.document()->setBodyVisible(body, false);
    QVERIFY(window.drawings()->panel()->problemsText().contains(QStringLiteral("no body")));
}

void DrawingInterfaceTest::aDrawingIsExportedSavedAndReopened() {
    const QString folder = m_directory.path();
    {
        MainWindow window;
        show(window);
        window.document()->addBody("Plate", plate());
        window.setWorkspace(Workspace::Drawing);
        QTRY_VERIFY(!window.drawings()->view()->sheet().views.empty());
        window.drawings()->view()->fit();
        const lcad::drawing::ViewBox top = boxOf(window, ViewKind::Top);
        QVERIFY(trigger(window, "sketch.dimension"));
        click(window, {(top.left + top.right) / 2.0, top.bottom});

        QString error;
        const QString pdf = folder + QStringLiteral("/sheet.pdf");
        QVERIFY2(window.drawings()->exportTo(pdf, &error), qPrintable(error));
        QFile pdfFile(pdf);
        QVERIFY(pdfFile.open(QIODevice::ReadOnly));
        const QByteArray bytes = pdfFile.readAll();
        QVERIFY(bytes.startsWith("%PDF"));
        QVERIFY(bytes.size() > 2000);
        // One page, of the sheet's size: 420 by 297 millimeters in points.
        const QRegularExpression mediaBox(
            QStringLiteral("/MediaBox \\[0 0 ([0-9.]+) ([0-9.]+)\\]"));
        const QRegularExpressionMatch page = mediaBox.match(QString::fromLatin1(bytes));
        QVERIFY(page.hasMatch());
        QVERIFY(qAbs(page.captured(1).toDouble() - 420.0 / 25.4 * 72.0) < 2.0);
        QVERIFY(qAbs(page.captured(2).toDouble() - 297.0 / 25.4 * 72.0) < 2.0);

        const QString dxf = folder + QStringLiteral("/sheet.dxf");
        QVERIFY2(window.drawings()->exportTo(dxf, &error), qPrintable(error));
        QFile dxfFile(dxf);
        QVERIFY(dxfFile.open(QIODevice::ReadOnly));
        const QByteArray text = dxfFile.readAll();
        QVERIFY(text.contains("ENTITIES"));
        QVERIFY(text.contains("VISIBLE"));

        QVERIFY(
            !window.drawings()->exportTo(folder + QStringLiteral("/no/such/sheet.dxf"), &error));
        QVERIFY(!error.isEmpty());

        QVERIFY(window.saveTo(folder + QStringLiteral("/part.lcad"), &error));
    }
    MainWindow window;
    show(window);
    QString error;
    QVERIFY(window.loadFrom(folder + QStringLiteral("/part.lcad"), &error));
    QCOMPARE(window.document()->drawings().size(), std::size_t{1});
    window.setWorkspace(Workspace::Drawing);
    QTRY_COMPARE(window.drawings()->view()->sheet().dimensions.size(), std::size_t{1});
    QVERIFY(qAbs(window.drawings()->view()->sheet().dimensions[0].value - 60.0) < 1e-6);

    // Another document has its own drawings, or none.
    window.newDocument();
    QVERIFY(window.drawings()->drawing() == nullptr);
    QCOMPARE(window.drawings()->view()->sheet().views.size(), std::size_t{0});

    // A document that goes, by closing it or by an opened file taking its tab, leaves nothing
    // holding on to it: the sanitizers would see that here.
    window.closeDocument(window.documentCount() - 1);
    QVERIFY(window.drawings()->drawing() != nullptr);
    window.closeDocument(0);
    QVERIFY(window.drawings()->drawing() == nullptr);
    QVERIFY(window.loadFrom(folder + QStringLiteral("/part.lcad"), &error));
    QVERIFY(window.drawings()->drawing() != nullptr);
    QTRY_COMPARE(window.drawings()->view()->sheet().dimensions.size(), std::size_t{1});
}

QTEST_MAIN(DrawingInterfaceTest)
#include "DrawingInterfaceTest.moc"
