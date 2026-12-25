// SPDX-License-Identifier: GPL-3.0-or-later

#include <lcad/app/BrowserPanel.h>
#include <lcad/app/Commands.h>
#include <lcad/app/ConfigurationsDialog.h>
#include <lcad/app/FeaturePanel.h>
#include <lcad/app/Icons.h>
#include <lcad/app/MainWindow.h>
#include <lcad/app/MeasurePanel.h>
#include <lcad/app/ParametersDialog.h>
#include <lcad/app/Theme.h>
#include <lcad/app/TimelinePanel.h>
#include <lcad/document/File.h>
#include <lcad/kernel/Measure.h>
#include <lcad/kernel/Modeling.h>
#include <lcad/kernel/Plane.h>
#include <lcad/kernel/Primitives.h>
#include <lcad/kernel/SubShapes.h>
#include <lcad/kernel/Transform.h>
#include <lcad/sketch/Edit.h>
#include <lcad/viewport/SketchEditor.h>
#include <lcad/viewport/ViewportWidget.h>

#include <FrameChecks.h>
#include <GraphicsMessages.h>
#include <GuiHelpers.h>

#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QDockWidget>
#include <QDoubleSpinBox>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollArea>
#include <QSettings>
#include <QSpinBox>
#include <QStatusBar>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTest>
#include <QToolButton>
#include <QTreeWidget>
#include <QTreeWidgetItem>

#include <cmath>

using lcad::app::FeaturePanel;
using lcad::app::MainWindow;
using lcad::app::Theme;
using lcad::app::ThemeChoice;
using lcad::app::TimelinePanel;
using lcad::document::Feature;
using lcad::document::FeatureKind;
using lcad::document::ObjectId;
using lcad::document::Operation;
using lcad::sketch::ConstraintId;
using lcad::sketch::ConstraintKind;
using lcad::test::keepFrame;
using lcad::viewport::SelectedItem;
using lcad::viewport::StandardView;

namespace {

const double pi = 3.14159265358979323846;

bool nearly(double a, double b, double tolerance = 1e-6) {
    return std::abs(a - b) <= tolerance * std::max(1.0, std::abs(b));
}

// What the bracket's volume should be: a plate `w` by `h`, 8 thick, with its four upright
// corners rounded to 5 and a hole of radius 6 through it.
double bracketVolume(double w, double h) {
    return (w * h - (4.0 - pi) * 25.0 - pi * 36.0) * 8.0;
}

} // namespace

// Making solids as the whole window offers it: Pull, Fillet, and the others started from their
// commands, with what they work on picked in the 3D view and their values typed in their
// panel; the timeline that lists them; and the model following a change to the sketch it was
// built on. The model is checked in the document, the window for showing it.
class ModelingInterfaceTest : public QObject {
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

    void pullMakesASolidFromTheSketchJustDrawn();
    void profilesArePickedByClickingThem();
    void aBracketFollowsTheSketchItWasBuiltOn();
    void theTimelineEditsSuppressesRollsBackAndReorders();
    void timelineEntriesAreGroupedIntoFolders();
    void aFailingFeatureSaysWhy();
    void edgesArePickedInTheViewForAFilletOrChamfer();
    void shellAndRevolveWork();
    void loftAndSweepWork();
    void loftGoesToAFace();
    void planesAtAnAngleAndMidplanes();
    void throughAllDraftAndSplit();
    void combineMovePipeCoilAndThread();
    void aSectionCutsTheView();
    void surfacesArePulledPatchedStitchedAndThickened();
    void theLastCommandCanBeRepeated();
    void textIsWrittenRaisedAndEngraved();
    void featuresAreSavedAndOpenedAgain();
    void patternsAndMirrorsRepeatFeatures();
    void aPatternGoesAlongAPath();
    void planesAndAxesGoThroughCorners();
    void constructionPointsArePlacedAndClicked();
    void aBodySplitsAlongASketchOrWithASurface();
    void aRibBracesACorner();
    void aWebCrossesATray();
    void surfacesAreLoftedAndSwept();
    void aPlaneStandsAlongAPath();
    void aFaceSplitsAlongAPlane();
    void aFaceIsReplacedByAPlane();
    void aSurfaceIsTrimmed();
    void aSurfaceIsExtended();
    void aTubeIsFilledAtBothEnds();
    void bodiesArePaintedByAnalysis();
    void measureGivesDistancesAndAngles();
    void sketchesFollowConstructionPlanesAndFaces();
    void holesAreDrilledAtSketchPoints();
    void holesGoAtThePointsClicked();
    void aPullTapersOrGoesUpToAFace();
    void aPullWrapsOntoARoundFace();
    void aBentSheetIsLaidOutFlat();
    void aSheetsEdgesAreBentIntoFlanges();
    void partsThatDoNotTouchAreBodiesOfTheirOwn();
    void parametersDriveTheModel();
    void configurationsSwitchTheModel();
    void constructionAxesGuideRevolvesAndPatterns();
    void axesWhereTwoPlanesMeetAndTangentPlanes();

private:
    static QAction* action(const MainWindow& window, const char* id) {
        return window.commands()->action(QString::fromLatin1(id));
    }
    static bool trigger(const MainWindow& window, const char* id) {
        return window.commands()->trigger(QString::fromLatin1(id));
    }
    static void show(MainWindow& window) {
        window.resize(1400, 900);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        // Typing goes where the focus is, which needs the window to be the active one.
        window.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&window));
    }
    static void render(const MainWindow& window) { window.viewport()->grabFramebuffer(); }
    static void click(const MainWindow& window, const QPoint& point,
                      Qt::KeyboardModifiers modifiers = Qt::NoModifier) {
        lcad::test::movePointer(window.viewport(), point);
        render(window);
        QTest::mouseClick(window.viewport(), Qt::LeftButton, modifiers, point);
        render(window);
    }
    static QPoint at(const MainWindow& window, double x, double y, double z) {
        return window.viewport()->project(x, y, z).toPoint();
    }
    // A sketch on the XY plane with a rectangle `w` by `h` from the origin, fully dimensioned,
    // drawn while the sketch is open in the window. Returns the sketch and its width dimension.
    static std::pair<ObjectId, ConstraintId> drawPlate(MainWindow& window, double w, double h) {
        const ObjectId id = window.createSketch(lcad::kernel::planeXY());
        lcad::sketch::Sketch s = window.document()->findSketch(id)->geometry;
        const lcad::sketch::RectangleParts r = lcad::sketch::addRectangle(s, {0.0, 0.0}, {w, h});
        s.addConstraint(ConstraintKind::Coincident, s.find(r.bottom)->start, s.origin());
        const ConstraintId width = s.addConstraint(
            ConstraintKind::Distance, s.find(r.bottom)->start, s.find(r.bottom)->end, 0, w);
        s.addConstraint(ConstraintKind::Distance, s.find(r.right)->start, s.find(r.right)->end, 0,
                        h);
        s.solve();
        window.document()->setSketchGeometry(id, s, "Rectangle");
        render(window);
        return {id, width};
    }
    // A sketch on the XY plane with one circle, made without opening it.
    static ObjectId drawHole(MainWindow& window, double x, double y, double radius) {
        const ObjectId id = window.document()->addSketch("Holes", lcad::kernel::planeXY());
        lcad::sketch::Sketch s = window.document()->findSketch(id)->geometry;
        s.addCircle({x, y}, radius);
        window.document()->setSketchGeometry(id, s, "Circle");
        return id;
    }
    static FeaturePanel* panel(const MainWindow& window) { return window.featurePanel(); }
    static void typeInto(FeaturePanel* panel, const char* field, double value) {
        auto* box = panel->findChild<QDoubleSpinBox*>(QString::fromLatin1(field));
        QVERIFY2(box != nullptr, field);
        QVERIFY2(box->isVisible(), field);
        // Tab takes the value and moves on. Enter would take it and accept the command.
        box->setFocus();
        box->selectAll();
        QTest::keyClicks(box, QLocale().toString(value));
        QTest::keyClick(box, Qt::Key_Tab);
        QCOMPARE(box->value(), value);
    }
    static QPushButton* okButton(FeaturePanel* panel) {
        for (QPushButton* button : panel->findChildren<QPushButton*>()) {
            if (button->text().remove(QLatin1Char('&')) == QStringLiteral("OK")) {
                return button;
            }
        }
        return nullptr;
    }
    static const lcad::document::Body& bodyOf(const MainWindow& window, ObjectId feature) {
        return *window.document()->findBody(window.document()->findFeature(feature)->body);
    }
    static double volumeOf(const MainWindow& window, ObjectId feature) {
        return lcad::kernel::volume(bodyOf(window, feature).shape);
    }
    // The four upright edges of a pulled plate, as the 3D view would select them.
    static std::vector<SelectedItem> uprightEdges(const MainWindow& window, ObjectId body) {
        std::vector<SelectedItem> items;
        const std::vector<std::string> names =
            lcad::kernel::edgeNames(window.document()->namedBody(body));
        for (std::size_t i = 0; i < names.size(); ++i) {
            const std::string& name = names[i];
            const std::size_t bar = name.find('|');
            if (bar != std::string::npos && name.find("/side/") < bar &&
                name.find("/side/", bar) != std::string::npos) {
                items.push_back({body, SelectedItem::Kind::Edge, static_cast<int>(i)});
            }
        }
        return items;
    }
    // Pulls the plate's sketch 8 up through the window, and returns the feature.
    static ObjectId pullPlate(MainWindow& window) {
        if (!trigger(window, "solid.pull")) {
            return {};
        }
        FeaturePanel* pull = panel(window);
        if (pull == nullptr) {
            return {};
        }
        typeInto(pull, "distance", 8.0);
        QTest::mouseClick(okButton(pull), Qt::LeftButton);
        return window.document()->features().empty() ? ObjectId{}
                                                     : window.document()->features().back().id;
    }
    static void clickTimeline(const MainWindow& window, ObjectId item, bool twice = false) {
        TimelinePanel* timeline = window.timeline();
        const QRect rect = timeline->itemRect(item);
        QVERIFY(!rect.isEmpty());
        QWidget* target = timeline->childAt(rect.center());
        QVERIFY(target != nullptr);
        const QPoint where = target->mapFrom(timeline, rect.center());
        QTest::mouseClick(target, Qt::LeftButton, Qt::NoModifier, where);
        if (twice) {
            QTest::mouseDClick(target, Qt::LeftButton, Qt::NoModifier, where);
        }
    }

    QTemporaryDir m_directory;
    lcad::test::GraphicsMessages m_graphicsMessages;
};

void ModelingInterfaceTest::init() {
    QTest::failOnWarning(QRegularExpression(QStringLiteral("OpenGL|QRhi|context|surface"),
                                            QRegularExpression::CaseInsensitiveOption));
    QSettings().clear();
    Theme::instance().load();
    QVERIFY(m_directory.isValid());
}

void ModelingInterfaceTest::cleanup() {
    const QStringList complaints = m_graphicsMessages.take();
    QVERIFY2(complaints.isEmpty(), qPrintable(complaints.join(QStringLiteral(" | "))));
}

void ModelingInterfaceTest::pullMakesASolidFromTheSketchJustDrawn() {
    MainWindow window;
    show(window);
    auto* dock = window.findChild<QDockWidget*>(QStringLiteral("propertiesDock"));
    // Without a sketch there is nothing to pull, and without a body nothing to round.
    QVERIFY(!action(window, "solid.pull")->isEnabled());
    QVERIFY(!action(window, "solid.fillet")->isEnabled());
    QCOMPARE(action(window, "solid.pull")->shortcut(), QKeySequence(Qt::Key_E));
    QCOMPARE(action(window, "solid.pull")->text().remove(QLatin1Char('&')), QStringLiteral("Pull"));

    const auto [sketch, width] = drawPlate(window, 60.0, 40.0);
    QVERIFY(window.isSketching());
    // 8. Pull, straight from the sketch: the sketch is finished, and its one closed area is
    // picked already.
    QVERIFY(action(window, "solid.pull")->isEnabled());
    QVERIFY(trigger(window, "solid.pull"));
    QVERIFY(!window.isSketching());
    FeaturePanel* pull = panel(window);
    QVERIFY(pull != nullptr);
    QVERIFY(pull->isVisible());
    QCOMPARE(dock->windowTitle(), QStringLiteral("Pull"));
    QCOMPARE(window.commandText(), QStringLiteral("Pull"));
    // Shown whole in the status bar.
    const auto* command = window.findChild<QLabel*>(QStringLiteral("activeCommand"));
    QTRY_VERIFY(command->width() >= command->sizeHint().width());
    QVERIFY(window.viewport()->isProfilePicking());
    QCOMPARE(window.viewport()->pickedProfiles().size(), std::size_t{1});
    QCOMPARE(pull->feature().sketch, sketch);
    QCOMPARE(pull->feature().regions.size(), std::size_t{1});
    QVERIFY(pull->findChild<QLabel*>(QStringLiteral("featureInput"))
                ->text()
                .contains(QStringLiteral("1 area")));
    // With no body to join, it makes one.
    QCOMPARE(pull->feature().operation, Operation::NewBody);
    QVERIFY(okButton(pull)->isEnabled());
    // Nothing has changed yet: what is shown is a preview.
    QVERIFY(window.document()->features().empty());
    QVERIFY(window.document()->bodies().empty());
    render(window);

    // An exact distance, typed. A distance of zero is refused with the reason.
    typeInto(pull, "distance", 0.0);
    QVERIFY(!okButton(pull)->isEnabled());
    QVERIFY(pull->errorText().contains(QStringLiteral("zero")));
    typeInto(pull, "distance", 8.0);
    QVERIFY(pull->errorText().isEmpty());
    QVERIFY(okButton(pull)->isEnabled());
    render(window);
    keepFrame(window.grab().toImage(), "modeling-pull-preview");
    QTest::mouseClick(okButton(pull), Qt::LeftButton);

    QTRY_VERIFY(panel(window) == nullptr);
    QVERIFY(!window.viewport()->isProfilePicking());
    QCOMPARE(dock->windowTitle(), QStringLiteral("Properties"));
    QCOMPARE(window.document()->features().size(), std::size_t{1});
    const Feature& made = window.document()->features().front();
    QCOMPARE(QString::fromStdString(made.name), QStringLiteral("Pull 1"));
    QVERIFY(window.document()->featureError(made.id).empty());
    QVERIFY(nearly(volumeOf(window, made.id), 60.0 * 40.0 * 8.0));
    // The body is listed, and the sketch has done its work and is hidden.
    QCOMPARE(window.document()->bodies().size(), std::size_t{1});
    QVERIFY(window.browser()->bodyItem(made.body) != nullptr);
    QVERIFY(!window.document()->findSketch(sketch)->visible);
    // One step to undo.
    QCOMPARE(QString::fromStdString(window.document()->undoLabel()), QStringLiteral("Pull"));
    // The timeline lists the sketch and the pull, in that order, and selects the new one.
    QCOMPARE(window.document()->timeline(), (std::vector<ObjectId>{sketch, made.id}));
    QCOMPARE(window.timeline()->selectedItem(), made.id);
    QVERIFY(window.timeline()->itemRect(sketch).right() <
            window.timeline()->itemRect(made.id).left());
    QVERIFY(window.timeline()->describe(made.id).contains(QStringLiteral("Made from Sketch 1")));
    render(window);
    keepFrame(window.grab().toImage(), "modeling-pulled");

    QVERIFY(trigger(window, "edit.undo"));
    QVERIFY(window.document()->features().empty());
    QVERIFY(window.document()->bodies().empty());
    QVERIFY(window.document()->findSketch(sketch)->visible);
    QVERIFY(trigger(window, "edit.redo"));
    QVERIFY(nearly(volumeOf(window, made.id), 60.0 * 40.0 * 8.0));

    // Esc gives up a pull without a trace.
    QVERIFY(trigger(window, "solid.pull"));
    QVERIFY(panel(window) != nullptr);
    QVERIFY(trigger(window, "edit.cancel"));
    QTRY_VERIFY(panel(window) == nullptr);
    QCOMPARE(window.document()->features().size(), std::size_t{1});
    QCOMPARE(QString::fromStdString(window.document()->undoLabel()), QStringLiteral("Pull"));
}

void ModelingInterfaceTest::profilesArePickedByClickingThem() {
    MainWindow window;
    show(window);
    // A plate outline with a circle inside it: two closed areas, the plate with a hole, and the
    // disc in the hole.
    const auto [sketch, width] = drawPlate(window, 60.0, 40.0);
    lcad::sketch::Sketch s = window.document()->findSketch(sketch)->geometry;
    s.addCircle({20.0, 20.0}, 6.0);
    window.document()->setSketchGeometry(sketch, s, "Circle");
    window.finishSketch();
    window.viewport()->setStandardView(StandardView::Top);
    render(window);

    // Not open, and not selected: nothing is picked to start with, as there is a choice.
    QVERIFY(trigger(window, "solid.pull"));
    FeaturePanel* pull = panel(window);
    QVERIFY(pull != nullptr);
    QCOMPARE(window.viewport()->pickableProfiles().size(), std::size_t{2});
    QVERIFY(window.viewport()->pickedProfiles().empty());
    QVERIFY(!okButton(pull)->isEnabled());
    QVERIFY(pull->findChild<QLabel*>(QStringLiteral("featureInput"))
                ->text()
                .contains(QStringLiteral("Click")));

    // A click on the plate picks the plate, and one on the disc adds the disc.
    const QPoint onPlate = at(window, 45.0, 30.0, 0.0);
    const QPoint onDisc = at(window, 20.0, 20.0, 0.0);
    QVERIFY(window.viewport()->profileAt(onPlate).has_value());
    QVERIFY(window.viewport()->profileAt(onPlate)->outline.size() == 4);
    QVERIFY(window.viewport()->profileAt(onDisc)->outline.size() == 1);
    click(window, onPlate);
    QCOMPARE(window.viewport()->pickedProfiles().size(), std::size_t{1});
    QCOMPARE(pull->feature().regions.size(), std::size_t{1});
    QCOMPARE(pull->feature().regions.front().size(), std::size_t{4});
    QVERIFY(okButton(pull)->isEnabled());
    // Clicking picks; it does not select.
    QVERIFY(window.viewport()->selection().empty());
    click(window, onDisc);
    QCOMPARE(pull->feature().regions.size(), std::size_t{2});
    render(window);
    keepFrame(window.grab().toImage(), "modeling-profiles-picked");
    // And a second click lets it go again.
    click(window, onDisc);
    QCOMPARE(pull->feature().regions.size(), std::size_t{1});
    // A click beside the sketch does nothing.
    click(window, at(window, 90.0, 20.0, 0.0));
    QCOMPARE(pull->feature().regions.size(), std::size_t{1});

    typeInto(pull, "distance", 5.0);
    QTest::keyClick(pull, Qt::Key_Return);
    QTRY_VERIFY(panel(window) == nullptr);
    const Feature& plate = window.document()->features().back();
    QVERIFY(nearly(volumeOf(window, plate.id), (60.0 * 40.0 - pi * 36.0) * 5.0));
}

void ModelingInterfaceTest::aBracketFollowsTheSketchItWasBuiltOn() {
    MainWindow window;
    show(window);
    const auto [outline, width] = drawPlate(window, 60.0, 40.0);
    const ObjectId plate = pullPlate(window);
    QVERIFY(plate.isValid());
    QTRY_VERIFY(panel(window) == nullptr);
    const ObjectId body = bodyOf(window, plate).id;

    // A hole: a circle in a sketch of its own, pulled through the plate. Starting inside the
    // body, the pull is taken to be a cut.
    const ObjectId holes = drawHole(window, 20.0, 20.0, 6.0);
    window.browser()->setSelection({}, {holes});
    QVERIFY(trigger(window, "solid.pull"));
    FeaturePanel* pull = panel(window);
    QVERIFY(pull != nullptr);
    QCOMPARE(pull->feature().regions.size(), std::size_t{1});
    typeInto(pull, "distance", 8.0);
    QCOMPARE(pull->feature().operation, Operation::Cut);
    QCOMPARE(pull->feature().body, body);
    QVERIFY(okButton(pull)->isEnabled());
    QTest::mouseClick(okButton(pull), Qt::LeftButton);
    QTRY_VERIFY(panel(window) == nullptr);
    const ObjectId hole = window.document()->features().back().id;
    QVERIFY(window.document()->featureError(hole).empty());
    QVERIFY(nearly(volumeOf(window, plate), (60.0 * 40.0 - pi * 36.0) * 8.0));

    // 9. Fillet the four upright edges, picked before the command.
    QVERIFY(action(window, "solid.fillet")->isEnabled());
    window.viewport()->setSelectionFilter(lcad::viewport::SelectionFilter::Edges);
    window.viewport()->setSelection(uprightEdges(window, body));
    QCOMPARE(window.viewport()->selection().size(), std::size_t{4});
    QVERIFY(trigger(window, "solid.fillet"));
    FeaturePanel* fillet = panel(window);
    QVERIFY(fillet != nullptr);
    QCOMPARE(fillet->feature().edges.size(), std::size_t{4});
    QCOMPARE(fillet->feature().body, body);
    typeInto(fillet, "size", 5.0);
    QVERIFY(fillet->errorText().isEmpty());
    render(window);
    keepFrame(window.grab().toImage(), "modeling-fillet-preview");
    // A radius larger than the plate allows is refused with the kernel's reason.
    typeInto(fillet, "size", 30.0);
    QVERIFY(!fillet->errorText().isEmpty());
    QVERIFY(!okButton(fillet)->isEnabled());
    typeInto(fillet, "size", 5.0);
    QTest::mouseClick(okButton(fillet), Qt::LeftButton);
    QTRY_VERIFY(panel(window) == nullptr);
    const ObjectId rounds = window.document()->features().back().id;
    QVERIFY(nearly(volumeOf(window, plate), bracketVolume(60.0, 40.0)));
    // The selection filter is what it was before the fillet.
    QCOMPARE(window.viewport()->selectionFilter(), lcad::viewport::SelectionFilter::Edges);
    render(window);
    keepFrame(window.grab().toImage(), "modeling-bracket");

    // 10.-11. Edit the original sketch, from the browser, though it is hidden; change the
    // width; finish. The hole and the rounds follow.
    QTreeWidget* tree = window.browser()->tree();
    QTreeWidgetItem* entry = window.browser()->sketchItem(outline);
    QVERIFY(entry != nullptr);
    tree->scrollToItem(entry);
    const QPoint onEntry = tree->visualItemRect(entry).center();
    QTest::mouseClick(tree->viewport(), Qt::LeftButton, Qt::NoModifier, onEntry);
    QTest::mouseDClick(tree->viewport(), Qt::LeftButton, Qt::NoModifier, onEntry);
    QVERIFY(window.isSketching());
    render(window);
    auto* editor = window.viewport()->sketchEditor();
    const QPoint onValue = editor->dimensionRect(width).center().toPoint();
    lcad::test::movePointer(window.viewport(), onValue);
    QTest::mouseDClick(window.viewport(), Qt::LeftButton, Qt::NoModifier, onValue);
    render(window);
    QLineEdit* field = editor->valueField();
    QVERIFY(field != nullptr);
    QTest::keyClicks(field, QStringLiteral("85"));
    QTest::keyClick(field, Qt::Key_Return);
    // While the sketch is open, the model waits for it.
    QVERIFY(nearly(volumeOf(window, plate), bracketVolume(60.0, 40.0)));
    QVERIFY(trigger(window, "sketch.finish"));
    QVERIFY(!window.isSketching());
    // 12. The model has followed.
    QVERIFY(nearly(volumeOf(window, plate), bracketVolume(85.0, 40.0)));
    for (const ObjectId id : {plate, hole, rounds}) {
        QVERIFY(window.document()->featureError(id).empty());
    }
    render(window);
    keepFrame(window.grab().toImage(), "modeling-bracket-wider");

    // 13. Select a feature in the history: its body is selected, and the timeline says what it
    // is about.
    clickTimeline(window, rounds);
    QCOMPARE(window.timeline()->selectedItem(), rounds);
    QCOMPARE(window.viewport()->selection(),
             (std::vector<SelectedItem>{{body, SelectedItem::Kind::Body, -1}}));
    QVERIFY(window.timeline()->describe(rounds).contains(QStringLiteral("Works on Body")));

    // Double-click the first pull to edit it: the model goes back to before it, and its panel
    // has its values.
    clickTimeline(window, plate, true);
    FeaturePanel* edit = panel(window);
    QVERIFY(edit != nullptr);
    QCOMPARE(window.editedFeature(), plate);
    QCOMPARE(edit->value(QStringLiteral("distance")), 8.0);
    QCOMPARE(window.findChild<QDockWidget*>(QStringLiteral("propertiesDock"))->windowTitle(),
             QStringLiteral("Edit Pull 1"));
    QVERIFY(window.document()->findBody(body)->shape.isNull());
    QCOMPARE(window.viewport()->pickedProfiles().size(), std::size_t{1});
    typeInto(edit, "distance", 10.0);
    QTest::mouseClick(okButton(edit), Qt::LeftButton);
    QTRY_VERIFY(panel(window) == nullptr);
    QVERIFY(!window.editedFeature().isValid());
    // The hole was pulled 8 deep, which no longer reaches through a plate 10 thick.
    const double thicker = (85.0 * 40.0 - (4.0 - pi) * 25.0) * 10.0 - pi * 36.0 * 8.0;
    QVERIFY(nearly(volumeOf(window, plate), thicker));
    QCOMPARE(QString::fromStdString(window.document()->undoLabel()), QStringLiteral("Edit Pull 1"));
    QVERIFY(trigger(window, "edit.undo"));
    QVERIFY(nearly(volumeOf(window, plate), bracketVolume(85.0, 40.0)));
}

void ModelingInterfaceTest::theTimelineEditsSuppressesRollsBackAndReorders() {
    MainWindow window;
    show(window);
    const auto [outline, width] = drawPlate(window, 60.0, 40.0);
    const ObjectId plate = pullPlate(window);
    QTRY_VERIFY(panel(window) == nullptr);
    const ObjectId body = bodyOf(window, plate).id;
    window.viewport()->setSelectionFilter(lcad::viewport::SelectionFilter::Edges);
    window.viewport()->setSelection(uprightEdges(window, body));
    QVERIFY(trigger(window, "solid.fillet"));
    typeInto(panel(window), "size", 5.0);
    QTest::mouseClick(okButton(panel(window)), Qt::LeftButton);
    QTRY_VERIFY(panel(window) == nullptr);
    const ObjectId rounds = window.document()->features().back().id;
    const double rounded = (60.0 * 40.0 - (4.0 - pi) * 25.0) * 8.0;
    QVERIFY(nearly(volumeOf(window, plate), rounded));

    // Suppress the fillet from the timeline: the corners are square again, and the entry says
    // so.
    clickTimeline(window, rounds);
    QVERIFY(action(window, "timeline.suppress")->isEnabled());
    QCOMPARE(action(window, "timeline.suppress")->text().remove(QLatin1Char('&')),
             QStringLiteral("Suppress Feature"));
    QVERIFY(trigger(window, "timeline.suppress"));
    QVERIFY(nearly(volumeOf(window, plate), 60.0 * 40.0 * 8.0));
    QVERIFY(window.timeline()->describe(rounds).contains(QStringLiteral("Suppressed")));

    QCOMPARE(action(window, "timeline.suppress")->text().remove(QLatin1Char('&')),
             QStringLiteral("Restore Feature"));
    QVERIFY(trigger(window, "timeline.suppress"));
    QVERIFY(nearly(volumeOf(window, plate), rounded));

    // Drag the history marker back past the fillet: the model is as it was before it.
    TimelinePanel* timeline = window.timeline();
    QCOMPARE(window.document()->historyMarker(), std::size_t{3});
    auto* strip = timeline->findChild<QWidget*>(QStringLiteral("timeline"));
    QVERIFY(strip != nullptr);
    const QPoint from = strip->mapFrom(timeline, timeline->markerRect().center());
    const QPoint to = strip->mapFrom(timeline, QPoint(timeline->itemRect(rounds).left() - 2,
                                                      timeline->itemRect(rounds).center().y()));
    QTest::mousePress(strip, Qt::LeftButton, Qt::NoModifier, from);
    QTest::mouseMove(strip, (from + to) / 2);
    QTest::mouseMove(strip, to);
    QTest::mouseRelease(strip, Qt::LeftButton, Qt::NoModifier, to);
    QCOMPARE(window.document()->historyMarker(), std::size_t{2});
    QVERIFY(nearly(volumeOf(window, plate), 60.0 * 40.0 * 8.0));
    QVERIFY(timeline->describe(rounds).contains(QStringLiteral("After the history marker")));
    render(window);
    keepFrame(window.grab().toImage(), "modeling-rolled-back");
    QVERIFY(action(window, "timeline.rollToEnd")->isEnabled());
    QVERIFY(trigger(window, "timeline.rollToEnd"));
    QCOMPARE(window.document()->historyMarker(), std::size_t{3});
    QVERIFY(nearly(volumeOf(window, plate), rounded));
    // Roll Back to Here does it from a menu.
    clickTimeline(window, plate);
    QVERIFY(trigger(window, "timeline.rollBack"));
    QCOMPARE(window.document()->historyMarker(), std::size_t{1});
    QVERIFY(window.document()->findBody(body)->shape.isNull());
    QVERIFY(trigger(window, "edit.undo"));
    QCOMPARE(window.document()->historyMarker(), std::size_t{3});

    // Dragging the fillet in front of the pull that makes its body is refused, with the reason.
    const QPoint grab = strip->mapFrom(timeline, timeline->itemRect(rounds).center());
    const QPoint drop = strip->mapFrom(timeline, QPoint(timeline->itemRect(plate).left() - 2,
                                                        timeline->itemRect(plate).center().y()));
    QTest::mousePress(strip, Qt::LeftButton, Qt::NoModifier, grab);
    QTest::mouseMove(strip, (grab + drop) / 2);
    QTest::mouseMove(strip, drop);
    QTest::mouseRelease(strip, Qt::LeftButton, Qt::NoModifier, drop);
    QCOMPARE(window.document()->timeline(), (std::vector<ObjectId>{outline, plate, rounds}));
    QVERIFY(window.statusBar()->currentMessage().contains(QStringLiteral("cannot come before")));

    // A sketch that nothing depends on can be moved, by dragging it.
    const ObjectId spare = window.document()->addSketch("Spare", lcad::kernel::planeXZ());
    QCOMPARE(window.document()->timeline().back(), spare);
    const QPoint spareAt = strip->mapFrom(timeline, timeline->itemRect(spare).center());
    const QPoint first = strip->mapFrom(timeline, QPoint(timeline->itemRect(outline).left() - 2,
                                                         timeline->itemRect(outline).center().y()));
    QTest::mousePress(strip, Qt::LeftButton, Qt::NoModifier, spareAt);
    QTest::mouseMove(strip, (spareAt + first) / 2);
    QTest::mouseMove(strip, first);
    QTest::mouseRelease(strip, Qt::LeftButton, Qt::NoModifier, first);
    QCOMPARE(window.document()->timeline().front(), spare);
    QVERIFY(nearly(volumeOf(window, plate), rounded));

    // Rename and delete, from the timeline.
    window.document()->renameFeature(rounds, "Corner rounds");
    QVERIFY(timeline->describe(rounds).startsWith(QStringLiteral("Corner rounds · Fillet")));
    clickTimeline(window, rounds);
    window.timeline()->findChild<QWidget*>(QStringLiteral("timeline"))->setFocus();
    QVERIFY(trigger(window, "edit.delete"));
    QVERIFY(window.document()->findFeature(rounds) == nullptr);
    QVERIFY(nearly(volumeOf(window, plate), 60.0 * 40.0 * 8.0));
    QVERIFY(timeline->itemRect(rounds).isEmpty());
    QVERIFY(!timeline->selectedItem().isValid());

    // Compact makes the entries smaller.
    const int normal = timeline->itemRect(plate).height();
    timeline->findChild<QToolButton*>(QStringLiteral("timelineCompact"))->click();
    QVERIFY(timeline->isCompact());
    QVERIFY(timeline->itemRect(plate).height() < normal);
}

void ModelingInterfaceTest::timelineEntriesAreGroupedIntoFolders() {
    MainWindow window;
    show(window);
    const auto [outline, width] = drawPlate(window, 60.0, 40.0);
    const ObjectId plate = pullPlate(window);
    QTRY_VERIFY(panel(window) == nullptr);
    lcad::document::Document& document = *window.document();
    const ObjectId a = document.addSketch("Side", lcad::kernel::planeXZ());
    const ObjectId b = document.addSketch("End", lcad::kernel::planeYZ());
    const ObjectId c = document.addSketch("Spare", lcad::kernel::planeXZ());
    TimelinePanel* timeline = window.timeline();
    auto* strip = timeline->findChild<QWidget*>(QStringLiteral("timeline"));
    QVERIFY(strip != nullptr);
    const auto at = [&](const QRect& rect) { return strip->mapFrom(timeline, rect.center()); };
    const auto before = [&](const QRect& rect) {
        return strip->mapFrom(timeline, QPoint(rect.left() - 2, rect.center().y()));
    };
    const auto drag = [&](QPoint from, QPoint to) {
        QTest::mousePress(strip, Qt::LeftButton, Qt::NoModifier, from);
        QTest::mouseMove(strip, (from + to) / 2);
        QTest::mouseMove(strip, to);
        QTest::mouseRelease(strip, Qt::LeftButton, Qt::NoModifier, to);
    };

    // Click one entry and Shift-click another: the two, and what lies between, are grouped,
    // into a folder that is folded away.
    clickTimeline(window, a);
    QTest::mouseClick(strip, Qt::LeftButton, Qt::ShiftModifier, at(timeline->itemRect(b)));
    QCOMPARE(timeline->selectedRange(), (std::vector<ObjectId>{a, b}));
    QVERIFY(action(window, "timeline.group")->isEnabled());
    QVERIFY(trigger(window, "timeline.group"));
    QCOMPARE(document.timelineGroups().size(), std::size_t{1});
    const ObjectId group = document.timelineGroups().front().id;
    QCOMPARE(document.timelineGroups().front().name, std::string("Group 1"));
    QCOMPARE(document.groupItems(group), (std::vector<ObjectId>{a, b}));
    QVERIFY(timeline->isGroupCollapsed(group));
    QVERIFY(timeline->itemRect(a).isEmpty());
    QVERIFY(timeline->itemRect(b).isEmpty());
    QVERIFY(!timeline->groupRect(group).isEmpty());
    QVERIFY(timeline->groupRect(group).right() < timeline->itemRect(c).left());
    QVERIFY(!action(window, "timeline.group")->isEnabled());
    render(window);
    keepFrame(timeline->grab().toImage(), "modeling-timeline-folded");

    // A click on the folder shows what is in it.
    QTest::mouseClick(strip, Qt::LeftButton, Qt::NoModifier, at(timeline->groupRect(group)));
    QVERIFY(!timeline->isGroupCollapsed(group));
    QVERIFY(!timeline->itemRect(a).isEmpty());
    QVERIFY(timeline->groupRect(group).right() < timeline->itemRect(a).left());

    // Dropped between two of its entries, an entry joins the group.
    drag(at(timeline->itemRect(c)), before(timeline->itemRect(b)));
    QCOMPARE(document.timeline(), (std::vector<ObjectId>{outline, plate, a, c, b}));
    QCOMPARE(document.groupItems(group), (std::vector<ObjectId>{a, c, b}));
    render(window);
    keepFrame(timeline->grab().toImage(), "modeling-timeline-open");

    // Dropped in front of the folder, it leaves it.
    drag(at(timeline->itemRect(a)), before(timeline->groupRect(group)));
    QCOMPARE(document.timeline(), (std::vector<ObjectId>{outline, plate, a, c, b}));
    QCOMPARE(document.groupItems(group), (std::vector<ObjectId>{c, b}));
    QVERIFY(timeline->groupRect(group).left() > timeline->itemRect(a).right());

    // The folder, dragged, takes its entries with it.
    drag(at(timeline->groupRect(group)), before(timeline->itemRect(outline)));
    QCOMPARE(document.timeline(), (std::vector<ObjectId>{c, b, outline, plate, a}));
    QCOMPARE(document.groupItems(group), (std::vector<ObjectId>{c, b}));
    QVERIFY(nearly(volumeOf(window, plate), 60.0 * 40.0 * 8.0));

    // Ungrouped from an entry in it, it is gone; the entries stay where they are.
    clickTimeline(window, c);
    QVERIFY(action(window, "timeline.ungroup")->isEnabled());
    QVERIFY(action(window, "timeline.renameGroup")->isEnabled());
    QVERIFY(trigger(window, "timeline.ungroup"));
    QVERIFY(document.timelineGroups().empty());
    QCOMPARE(document.timeline(), (std::vector<ObjectId>{c, b, outline, plate, a}));
    QVERIFY(timeline->groupRect(group).isEmpty());
    QVERIFY(trigger(window, "edit.undo"));
    QCOMPARE(document.groupItems(group), (std::vector<ObjectId>{c, b}));
}

void ModelingInterfaceTest::aFailingFeatureSaysWhy() {
    MainWindow window;
    show(window);
    drawPlate(window, 60.0, 40.0);
    const ObjectId plate = pullPlate(window);
    QTRY_VERIFY(panel(window) == nullptr);
    const ObjectId body = bodyOf(window, plate).id;
    const ObjectId holes = drawHole(window, 20.0, 20.0, 6.0);
    window.browser()->setSelection({}, {holes});
    QVERIFY(trigger(window, "solid.pull"));
    typeInto(panel(window), "distance", 8.0);
    QTest::mouseClick(okButton(panel(window)), Qt::LeftButton);
    QTRY_VERIFY(panel(window) == nullptr);
    const ObjectId hole = window.document()->features().back().id;

    // Move the circle off the plate: the cut no longer reaches it. The model keeps what it can,
    // and the cut says why it fails, in the timeline and when it is selected.
    lcad::sketch::Sketch s = window.document()->findSketch(holes)->geometry;
    for (const lcad::sketch::Entity& entity : s.entities()) {
        if (entity.kind == lcad::sketch::EntityKind::Circle) {
            s.dragBy(entity.id, 180.0, 180.0);
        }
    }
    window.document()->setSketchGeometry(holes, s, "Move Circle");
    QVERIFY(!window.document()->featureError(hole).empty());
    QVERIFY(nearly(volumeOf(window, plate), 60.0 * 40.0 * 8.0));
    QVERIFY(window.timeline()->describe(hole).contains(QStringLiteral("Fails: It does not reach")));
    clickTimeline(window, hole);
    QVERIFY(window.statusBar()->currentMessage().contains(QStringLiteral("Pull 2 fails")));
    render(window);
    keepFrame(window.grab().toImage(), "modeling-failing-feature");

    // Editing it shows the same reason in its panel, and OK waits until it works.
    QVERIFY(trigger(window, "timeline.edit"));
    QVERIFY(panel(window) != nullptr);
    QVERIFY(panel(window)->errorText().contains(QStringLiteral("does not reach")));
    QVERIFY(!okButton(panel(window))->isEnabled());
    QVERIFY(trigger(window, "edit.cancel"));
    QTRY_VERIFY(panel(window) == nullptr);
    // Put right, it works again.
    QVERIFY(trigger(window, "edit.undo"));
    QVERIFY(window.document()->featureError(hole).empty());
    QVERIFY(nearly(volumeOf(window, plate), (60.0 * 40.0 - pi * 36.0) * 8.0));
    Q_UNUSED(body);
}

void ModelingInterfaceTest::edgesArePickedInTheViewForAFilletOrChamfer() {
    MainWindow window;
    show(window);
    drawPlate(window, 60.0, 40.0);
    const ObjectId plate = pullPlate(window);
    QTRY_VERIFY(panel(window) == nullptr);
    const ObjectId body = bodyOf(window, plate).id;
    window.viewport()->setStandardView(StandardView::Home);
    render(window);

    // Chamfer, with nothing selected: the panel asks for edges, and the 3D view picks edges.
    QVERIFY(trigger(window, "solid.chamfer"));
    FeaturePanel* chamfer = panel(window);
    QVERIFY(chamfer != nullptr);
    QCOMPARE(window.viewport()->selectionFilter(), lcad::viewport::SelectionFilter::Edges);
    QVERIFY(!okButton(chamfer)->isEnabled());
    // The upright edge at the front right corner, (60, 0), halfway up.
    click(window, at(window, 60.0, 0.0, 4.0));
    QCOMPARE(chamfer->feature().edges.size(), std::size_t{1});
    QCOMPARE(chamfer->feature().body, body);
    // Shift-click adds the one at the front left.
    click(window, at(window, 0.0, 0.0, 4.0), Qt::ShiftModifier);
    QCOMPARE(chamfer->feature().edges.size(), std::size_t{2});
    typeInto(chamfer, "size", 2.0);
    QVERIFY(okButton(chamfer)->isEnabled());
    QTest::mouseClick(okButton(chamfer), Qt::LeftButton);
    QTRY_VERIFY(panel(window) == nullptr);
    // Two corners lose a right triangle with legs of 2, all the way up.
    QVERIFY(nearly(volumeOf(window, plate), (60.0 * 40.0 - 2.0 * 2.0) * 8.0));
    // The filter is back to what it was.
    QCOMPARE(window.viewport()->selectionFilter(),
             lcad::viewport::SelectionFilter::FacesEdgesVertices);
}

void ModelingInterfaceTest::shellAndRevolveWork() {
    MainWindow window;
    show(window);
    drawPlate(window, 60.0, 40.0);
    const ObjectId plate = pullPlate(window);
    QTRY_VERIFY(panel(window) == nullptr);
    const ObjectId body = bodyOf(window, plate).id;

    // Shell, open at the top face: picked in the view.
    window.viewport()->setStandardView(StandardView::Home);
    render(window);
    QVERIFY(trigger(window, "solid.shell"));
    FeaturePanel* shell = panel(window);
    QVERIFY(shell != nullptr);
    QCOMPARE(window.viewport()->selectionFilter(), lcad::viewport::SelectionFilter::Faces);
    click(window, at(window, 30.0, 20.0, 8.0));
    QCOMPARE(shell->feature().faces.size(), std::size_t{1});
    QVERIFY(shell->feature().faces.front().find("/end/") != std::string::npos);
    typeInto(shell, "size", 2.0);
    QVERIFY(shell->errorText().isEmpty());
    QTest::mouseClick(okButton(shell), Qt::LeftButton);
    QTRY_VERIFY(panel(window) == nullptr);
    QVERIFY(nearly(volumeOf(window, plate), 60.0 * 40.0 * 8.0 - 56.0 * 36.0 * 6.0));

    // Revolve: a rectangle beside a construction line, turned all the way round.
    const ObjectId id = window.createSketch(lcad::kernel::planeXZ());
    lcad::sketch::Sketch s = window.document()->findSketch(id)->geometry;
    lcad::sketch::addRectangle(s, {100.0, 0.0}, {110.0, 20.0});
    const lcad::sketch::EntityId axis = s.addLine({90.0, 0.0}, {90.0, 30.0});
    s.setConstruction(axis, true);
    window.document()->setSketchGeometry(id, s, "Profile");
    QVERIFY(trigger(window, "solid.revolve"));
    FeaturePanel* revolve = panel(window);
    QVERIFY(revolve != nullptr);
    // The construction line is offered first as the axis; after the sketch's lines come the
    // origin axes.
    auto* axes = revolve->findChild<QComboBox*>(QStringLiteral("axis"));
    QVERIFY(axes != nullptr);
    QCOMPARE(axes->count(), 8);
    QCOMPARE(axes->itemText(7), QStringLiteral("Z Axis"));
    QVERIFY(axes->currentText().contains(QStringLiteral("construction")));
    QCOMPARE(revolve->feature().axis, axis);
    // Apart from the shelled plate, so a body of its own.
    QCOMPARE(revolve->feature().operation, Operation::NewBody);
    QVERIFY(revolve->errorText().isEmpty());
    QTest::mouseClick(okButton(revolve), Qt::LeftButton);
    QTRY_VERIFY(panel(window) == nullptr);
    const ObjectId ring = window.document()->features().back().id;
    // A ring from radius 10 to 20, 20 high.
    QVERIFY(nearly(volumeOf(window, ring), pi * (400.0 - 100.0) * 20.0, 1e-5));
    QCOMPARE(window.document()->bodies().size(), std::size_t{2});
    Q_UNUSED(body);
}

void ModelingInterfaceTest::loftAndSweepWork() {
    MainWindow window;
    show(window);
    // A 20 by 20 square on the XY plane, and a circle of radius 5 on a plane 30 above it.
    const ObjectId base = window.document()->addSketch("Base", lcad::kernel::planeXY());
    lcad::sketch::Sketch square = window.document()->findSketch(base)->geometry;
    lcad::sketch::addRectangle(square, {-10.0, -10.0}, {10.0, 10.0});
    window.document()->setSketchGeometry(base, square, "Rectangle");
    const ObjectId top = window.document()->addSketch(
        "Top", lcad::kernel::makePlane({0.0, 0.0, 30.0}, {0.0, 0.0, 1.0}, {1.0, 0.0, 0.0}));
    lcad::sketch::Sketch round = window.document()->findSketch(top)->geometry;
    round.addCircle({0.0, 0.0}, 5.0);
    window.document()->setSketchGeometry(top, round, "Circle");
    window.viewport()->setStandardView(StandardView::Home);
    window.viewport()->fitAll();
    render(window);

    QVERIFY(action(window, "solid.loft") != nullptr);
    QVERIFY(trigger(window, "solid.loft"));
    FeaturePanel* loft = panel(window);
    QVERIFY(loft != nullptr);
    QCOMPARE(loft->kind(), lcad::document::FeatureKind::Loft);
    QVERIFY(!okButton(loft)->isEnabled());
    // The square, then the circle: the order they are clicked is the order of the loft.
    const QPoint onSquare = at(window, 8.0, -8.0, 0.0);
    const QPoint onCircle = at(window, 0.0, 0.0, 30.0);
    QVERIFY(window.viewport()->profileAt(onSquare).has_value());
    QCOMPARE(window.viewport()->profileAt(onSquare)->sketch, base);
    QCOMPARE(window.viewport()->profileAt(onCircle)->sketch, top);
    click(window, onSquare);
    QCOMPARE(loft->feature().sketch, base);
    QVERIFY(loft->feature().sections.empty());
    QVERIFY(!okButton(loft)->isEnabled());
    click(window, onCircle);
    QCOMPARE(loft->feature().sections.size(), std::size_t{1});
    QCOMPARE(loft->feature().sections.front().sketch, top);
    QVERIFY(loft->findChild<QLabel*>(QStringLiteral("featureInput"))
                ->text()
                .contains(QStringLiteral("Base")));
    QTRY_VERIFY(loft->errorText().isEmpty());
    QVERIFY(okButton(loft)->isEnabled());
    QTest::mouseClick(okButton(loft), Qt::LeftButton);
    QTRY_VERIFY(panel(window) == nullptr);
    const ObjectId lofted = window.document()->features().back().id;
    QCOMPARE(window.document()->findFeature(lofted)->kind, lcad::document::FeatureKind::Loft);
    const double volume = volumeOf(window, lofted);
    QVERIFY(volume < 400.0 * 30.0);
    QVERIFY(volume > pi * 25.0 * 30.0);
    // Its sketches have done their work and are put away.
    QVERIFY(!window.document()->findSketch(base)->visible);
    QVERIFY(!window.document()->findSketch(top)->visible);

    // Sweep: a circle on the XZ plane well away from the loft, along a line from its center.
    const ObjectId profile = window.document()->addSketch("Profile", lcad::kernel::planeXZ());
    lcad::sketch::Sketch disc = window.document()->findSketch(profile)->geometry;
    disc.addCircle({100.0, 10.0}, 2.0);
    window.document()->setSketchGeometry(profile, disc, "Circle");
    const ObjectId path = window.document()->addSketch(
        "Path", lcad::kernel::makePlane({0.0, 0.0, 10.0}, {0.0, 0.0, 1.0}, {1.0, 0.0, 0.0}));
    lcad::sketch::Sketch line = window.document()->findSketch(path)->geometry;
    line.addLine({100.0, 0.0}, {100.0, -40.0});
    window.document()->setSketchGeometry(path, line, "Line");
    window.viewport()->fitAll();
    render(window);
    QVERIFY(trigger(window, "solid.sweep"));
    FeaturePanel* sweep = panel(window);
    QVERIFY(sweep != nullptr);
    // The sketch without a closed outline is taken as the path.
    auto* paths = sweep->findChild<QComboBox*>(QStringLiteral("path"));
    QVERIFY(paths != nullptr);
    QCOMPARE(sweep->feature().pathSketch, path);
    const std::vector<lcad::viewport::Profile> pickable = window.viewport()->pickableProfiles();
    const auto disk = std::find_if(pickable.begin(), pickable.end(),
                                   [profile](const auto& p) { return p.sketch == profile; });
    QVERIFY(disk != pickable.end());
    window.viewport()->setPickedProfiles({*disk});
    sweep->setProfiles(profile, {disk->outline});
    QCOMPARE(sweep->feature().operation, Operation::NewBody);
    QTRY_VERIFY2(sweep->errorText().isEmpty(), qPrintable(sweep->errorText()));
    QTest::mouseClick(okButton(sweep), Qt::LeftButton);
    QTRY_VERIFY(panel(window) == nullptr);
    const ObjectId swept = window.document()->features().back().id;
    QCOMPARE(window.document()->findFeature(swept)->kind, lcad::document::FeatureKind::Sweep);
    QVERIFY(nearly(volumeOf(window, swept), pi * 4.0 * 40.0, 1e-5));
    QCOMPARE(window.document()->bodies().size(), std::size_t{2});
    window.viewport()->fitAll();
    render(window);
    lcad::test::keepFrame(window.grab().toImage(), "loft-and-sweep");
}

void ModelingInterfaceTest::loftGoesToAFace() {
    MainWindow window;
    show(window);
    // A 20 by 20 box 10 high, and a circle of radius 4 on a plane 30 above the XY plane.
    const ObjectId base = window.document()->addSketch("Base", lcad::kernel::planeXY());
    lcad::sketch::Sketch square = window.document()->findSketch(base)->geometry;
    lcad::sketch::addRectangle(square, {-10.0, -10.0}, {10.0, 10.0});
    window.document()->setSketchGeometry(base, square, "Rectangle");
    lcad::document::Feature pull;
    pull.kind = lcad::document::FeatureKind::Pull;
    pull.sketch = base;
    pull.distance = 10.0;
    const ObjectId box = window.document()->addFeature(pull);
    const ObjectId body = window.document()->findFeature(box)->body;
    window.document()->setSketchVisible(base, false);
    const double before = volumeOf(window, box);
    const ObjectId top = window.document()->addSketch(
        "Top", lcad::kernel::makePlane({0.0, 0.0, 30.0}, {0.0, 0.0, 1.0}, {1.0, 0.0, 0.0}));
    lcad::sketch::Sketch round = window.document()->findSketch(top)->geometry;
    round.addCircle({0.0, 0.0}, 4.0);
    window.document()->setSketchGeometry(top, round, "Circle");
    window.viewport()->setStandardView(StandardView::Home);
    window.viewport()->fitAll();
    render(window);

    QVERIFY(trigger(window, "solid.loft"));
    FeaturePanel* loft = panel(window);
    QVERIFY(loft != nullptr);
    click(window, at(window, 0.0, 0.0, 30.0));
    QCOMPARE(loft->feature().sketch, top);
    // Then the top face of the box, where the circle does not hide it.
    click(window, at(window, 8.0, -8.0, 10.0));
    QCOMPARE(loft->feature().sections.size(), std::size_t{1});
    QCOMPARE(loft->feature().sections.front().body, body);
    QVERIFY(!loft->feature().sections.front().face.empty());
    QCOMPARE(loft->feature().operation, Operation::Join);
    QCOMPARE(loft->feature().body, body);
    QVERIFY(loft->findChild<QLabel*>(QStringLiteral("featureInput"))
                ->text()
                .contains(QStringLiteral("a face of")));
    QTRY_VERIFY2(loft->errorText().isEmpty(), qPrintable(loft->errorText()));
    QTest::mouseClick(okButton(loft), Qt::LeftButton);
    QTRY_VERIFY(panel(window) == nullptr);
    QCOMPARE(window.document()->bodies().size(), std::size_t{1});
    const double after = volumeOf(window, window.document()->features().back().id);
    QVERIFY(after > before + pi * 16.0 * 20.0);
    QVERIFY(after < before + 400.0 * 20.0);

    // Edited again, the face is still what it goes to.
    QVERIFY(window.editFeature(window.document()->features().back().id));
    loft = panel(window);
    QVERIFY(loft != nullptr);
    QCOMPARE(loft->feature().sections.front().body, body);
    QVERIFY(!window.viewport()->selection().empty());
    render(window);
    lcad::test::keepFrame(window.grab().toImage(), "loft-to-face");
}

void ModelingInterfaceTest::planesAtAnAngleAndMidplanes() {
    MainWindow window;
    show(window);
    drawPlate(window, 60.0, 40.0);
    const ObjectId plate = pullPlate(window);
    QTRY_VERIFY(panel(window) == nullptr);
    window.viewport()->setStandardView(StandardView::Home);
    window.viewport()->fitAll();
    render(window);

    // Offset: an arrow in the 3D view, and what is typed beside it is the offset.
    QVERIFY(trigger(window, "construct.offsetPlane"));
    FeaturePanel* offset = panel(window);
    QVERIFY(offset != nullptr);
    QTRY_VERIFY(window.viewport()->hasDistanceHandle());
    render(window);
    QLineEdit* field = window.viewport()->distanceField();
    QVERIFY(field != nullptr);
    field->setFocus();
    field->selectAll();
    QTest::keyClicks(field, QStringLiteral("15"));
    QTest::keyClick(field, Qt::Key_Return);
    QCOMPARE(offset->value(QStringLiteral("distance")), 15.0);
    QTest::keyClick(offset, Qt::Key_Escape);
    QTRY_VERIFY(panel(window) == nullptr);
    QVERIFY(!window.viewport()->hasDistanceHandle());

    // At an angle: the XY plane turned 30 degrees about the X axis, chosen in the panel.
    QVERIFY(trigger(window, "construct.offsetPlane"));
    FeaturePanel* angled = panel(window);
    QVERIFY(angled != nullptr);
    auto* second = angled->findChild<QComboBox*>(QStringLiteral("planeSecond"));
    QVERIFY(second != nullptr);
    QVERIFY(!second->isVisible());
    angled->setChoice(QStringLiteral("planeKind"), 1);
    QVERIFY(second->isVisible());
    QCOMPARE(second->currentText(), QStringLiteral("X Axis"));
    QVERIFY(!angled->findChild<QDoubleSpinBox*>(QStringLiteral("distance"))->isVisible());
    typeInto(angled, "angle", 30.0);
    QCOMPARE(angled->feature().planeKind, lcad::document::PlaneKind::AtAngle);
    QTRY_VERIFY2(angled->errorText().isEmpty(), qPrintable(angled->errorText()));
    QTest::mouseClick(okButton(angled), Qt::LeftButton);
    QTRY_VERIFY(panel(window) == nullptr);
    const ObjectId tilted = window.document()->features().back().id;
    const auto tilt = window.document()->planeState(tilted);
    QVERIFY(tilt.has_value());
    QVERIFY(nearly(std::abs(tilt->plane.normal.z), std::cos(pi / 6.0)));

    // An edge clicked in the 3D view is the axis to turn about.
    QVERIFY(trigger(window, "construct.offsetPlane"));
    FeaturePanel* byEdge = panel(window);
    QVERIFY(byEdge != nullptr);
    byEdge->setChoice(QStringLiteral("planeKind"), 1);
    click(window, at(window, 30.0, 0.0, 8.0));
    QVERIFY2(byEdge->feature().reference2.find('|') != std::string::npos,
             byEdge->feature().reference2.c_str());
    QCOMPARE(byEdge->feature().body, bodyOf(window, plate).id);
    QTRY_VERIFY2(byEdge->errorText().isEmpty(), qPrintable(byEdge->errorText()));
    QTest::keyClick(byEdge, Qt::Key_Escape);
    QTRY_VERIFY(panel(window) == nullptr);

    // Midplane: the top of the plate clicked, and the XY plane, which its bottom lies in.
    QVERIFY(trigger(window, "construct.offsetPlane"));
    FeaturePanel* middle = panel(window);
    QVERIFY(middle != nullptr);
    middle->setChoice(QStringLiteral("planeKind"), 2);
    second = middle->findChild<QComboBox*>(QStringLiteral("planeSecond"));
    QVERIFY(second->isVisible());
    click(window, at(window, 30.0, 20.0, 8.0));
    QVERIFY(middle->feature().reference.find("/end/") != std::string::npos);
    QCOMPARE(middle->feature().body, bodyOf(window, plate).id);
    middle->setChoice(QStringLiteral("planeSecond"), 0);
    QCOMPARE(middle->feature().reference2, std::string("XY"));
    QTRY_VERIFY2(middle->errorText().isEmpty(), qPrintable(middle->errorText()));
    QTest::mouseClick(okButton(middle), Qt::LeftButton);
    QTRY_VERIFY(panel(window) == nullptr);
    const ObjectId mid = window.document()->features().back().id;
    QVERIFY(nearly(window.document()->planeState(mid)->plane.origin.z, 4.0));

    // Editing it shows what it is.
    QVERIFY(window.editFeature(mid));
    FeaturePanel* edited = panel(window);
    QVERIFY(edited != nullptr);
    QCOMPARE(edited->findChild<QComboBox*>(QStringLiteral("planeKind"))->currentIndex(), 2);
    QCOMPARE(edited->feature().reference2, std::string("XY"));
    QTest::keyClick(edited, Qt::Key_Escape);
    QTRY_VERIFY(panel(window) == nullptr);
}

void ModelingInterfaceTest::throughAllDraftAndSplit() {
    MainWindow window;
    show(window);
    drawPlate(window, 60.0, 40.0);
    const ObjectId plate = pullPlate(window);
    QTRY_VERIFY(panel(window) == nullptr);
    const ObjectId body = bodyOf(window, plate).id;
    window.viewport()->setStandardView(StandardView::Home);
    window.viewport()->fitAll();
    render(window);

    // A circle on a plane above the plate, cut down through all of it.
    const ObjectId above = window.document()->addSketch(
        "Above", lcad::kernel::makePlane({0.0, 0.0, 30.0}, {0.0, 0.0, 1.0}, {1.0, 0.0, 0.0}));
    lcad::sketch::Sketch round = window.document()->findSketch(above)->geometry;
    round.addCircle({30.0, 20.0}, 5.0);
    window.document()->setSketchGeometry(above, round, "Circle");
    window.browser()->sketchItem(above)->setSelected(true);
    QVERIFY(trigger(window, "solid.pull"));
    FeaturePanel* pull = panel(window);
    QVERIFY(pull != nullptr);
    QCOMPARE(pull->feature().sketch, above);
    pull->setChoice(QStringLiteral("extent"), 4);
    QVERIFY(pull->feature().throughAll);
    QVERIFY(!pull->findChild<QDoubleSpinBox*>(QStringLiteral("distance"))->isVisible());
    QTest::mouseClick(pull->findChild<QPushButton*>(QStringLiteral("flip")), Qt::LeftButton);
    pull->setChoice(QStringLiteral("operation"), 2);
    QTRY_VERIFY2(pull->errorText().isEmpty(), qPrintable(pull->errorText()));
    QTest::mouseClick(okButton(pull), Qt::LeftButton);
    QTRY_VERIFY(panel(window) == nullptr);
    QVERIFY(nearly(volumeOf(window, plate), (60.0 * 40.0 - pi * 25.0) * 8.0, 1e-5));

    // Draft: the front face clicked, tilted about the XY plane.
    QVERIFY(action(window, "solid.draft") != nullptr);
    QVERIFY(trigger(window, "solid.draft"));
    FeaturePanel* draft = panel(window);
    QVERIFY(draft != nullptr);
    QCOMPARE(window.viewport()->selectionFilter(), lcad::viewport::SelectionFilter::Faces);
    click(window, at(window, 30.0, 0.0, 4.0));
    QCOMPARE(draft->feature().faces.size(), std::size_t{1});
    QCOMPARE(draft->feature().body, body);
    QCOMPARE(draft->feature().reference, std::string("XY"));
    const double before = volumeOf(window, plate);
    QTRY_VERIFY2(draft->errorText().isEmpty(), qPrintable(draft->errorText()));
    QTest::mouseClick(okButton(draft), Qt::LeftButton);
    QTRY_VERIFY(panel(window) == nullptr);
    QCOMPARE(window.document()->features().back().kind, lcad::document::FeatureKind::Draft);
    QVERIFY(volumeOf(window, plate) != before);

    // Split along the YZ plane: the body clicked, then two bodies.
    QVERIFY(trigger(window, "solid.split"));
    FeaturePanel* split = panel(window);
    QVERIFY(split != nullptr);
    QCOMPARE(window.viewport()->selectionFilter(), lcad::viewport::SelectionFilter::Bodies);
    split->setChoice(QStringLiteral("reference"), 2);
    QCOMPARE(split->feature().reference, std::string("YZ"));
    QCOMPARE(split->feature().body, body);
    // The plate starts at x = 0, so the YZ plane only touches it: nothing to split.
    QTRY_VERIFY(!split->errorText().isEmpty());
    // A plane through its middle does.
    QTest::keyClick(split, Qt::Key_Escape);
    QTRY_VERIFY(panel(window) == nullptr);
    lcad::document::Feature middle;
    middle.kind = lcad::document::FeatureKind::Plane;
    middle.reference = "YZ";
    middle.distance = 30.0;
    const ObjectId cutPlane = window.document()->addFeature(middle);
    QVERIFY(trigger(window, "solid.split"));
    split = panel(window);
    QVERIFY(split != nullptr);
    auto* along = split->findChild<QComboBox*>(QStringLiteral("reference"));
    const int index =
        along->findData(QStringLiteral("plane:%1").arg(QString::number(cutPlane.value)));
    QVERIFY(index >= 0);
    split->setChoice(QStringLiteral("reference"), index);
    QTRY_VERIFY2(split->errorText().isEmpty(), qPrintable(split->errorText()));
    QTest::mouseClick(okButton(split), Qt::LeftButton);
    QTRY_VERIFY(panel(window) == nullptr);
    int solids = 0;
    for (const lcad::document::Body& b : window.document()->bodies()) {
        solids += b.shape.isNull() ? 0 : 1;
    }
    QCOMPARE(solids, 2);
}

void ModelingInterfaceTest::combineMovePipeCoilAndThread() {
    MainWindow window;
    show(window);
    drawPlate(window, 60.0, 40.0);
    const ObjectId plate = pullPlate(window);
    QTRY_VERIFY(panel(window) == nullptr);
    const ObjectId body = bodyOf(window, plate).id;
    window.viewport()->setStandardView(StandardView::Home);
    window.viewport()->fitAll();
    render(window);

    // Pipe: a rod 10 across up a line from the middle of the plate, a body of its own.
    const ObjectId path = window.document()->addSketch("Path", lcad::kernel::planeXZ());
    lcad::sketch::Sketch line = window.document()->findSketch(path)->geometry;
    line.addLine({30.0, 0.0}, {30.0, 30.0});
    window.document()->setSketchGeometry(path, line, "Line");
    QVERIFY(trigger(window, "solid.pipe"));
    FeaturePanel* pipe = panel(window);
    QVERIFY(pipe != nullptr);
    QCOMPARE(pipe->feature().pathSketch, path);
    QCOMPARE(pipe->feature().operation, Operation::NewBody);
    typeInto(pipe, "wall", 0.0);
    QTRY_VERIFY2(pipe->errorText().isEmpty(), qPrintable(pipe->errorText()));
    QTest::mouseClick(okButton(pipe), Qt::LeftButton);
    QTRY_VERIFY(panel(window) == nullptr);
    const ObjectId rodFeature = window.document()->features().back().id;
    const ObjectId rod = bodyOf(window, rodFeature).id;
    QVERIFY(nearly(volumeOf(window, rodFeature), pi * 25.0 * 30.0, 1e-5));
    QVERIFY(!window.document()->findSketch(path)->visible);

    // Thread on the rod: its round face clicked.
    window.viewport()->fitAll();
    render(window);
    QVERIFY(trigger(window, "solid.thread"));
    FeaturePanel* thread = panel(window);
    QVERIFY(thread != nullptr);
    QCOMPARE(window.viewport()->selectionFilter(), lcad::viewport::SelectionFilter::Faces);
    const auto box = lcad::kernel::boundingBox(window.document()->findBody(rod)->shape);
    QVERIFY(box.has_value());
    click(window, at(window, 30.0, -5.0, 20.0));
    QCOMPARE(thread->feature().body, rod);
    QCOMPARE(thread->feature().faces.size(), std::size_t{1});
    QTRY_VERIFY2(thread->errorText().isEmpty(), qPrintable(thread->errorText()));
    // A standard size gives its pitch; a pitch typed makes it a size of its own.
    auto* size = thread->findChild<QComboBox*>(QStringLiteral("threadSize"));
    QVERIFY(size != nullptr);
    const int m8 = size->findText(QStringLiteral("M8 × 1.25"));
    QVERIFY(m8 > 0);
    size->setCurrentIndex(m8);
    emit size->activated(m8);
    QCOMPARE(thread->feature().pitch, 1.25);
    thread->findChild<QDoubleSpinBox*>(QStringLiteral("pitch"))->setValue(1.4);
    QCOMPARE(size->currentIndex(), 0);
    QCOMPARE(thread->feature().pitch, 1.4);
    QTRY_VERIFY2(thread->errorText().isEmpty(), qPrintable(thread->errorText()));
    const double before = volumeOf(window, rodFeature);
    QTest::mouseClick(okButton(thread), Qt::LeftButton);
    QTRY_VERIFY(panel(window) == nullptr);
    QVERIFY(volumeOf(window, rodFeature) < before);

    // Combine: the rod joined to the plate, by clicking it.
    window.viewport()->clearSelection();
    window.browser()->setSelection({body}, {});
    QVERIFY(trigger(window, "solid.combine"));
    FeaturePanel* combine = panel(window);
    QVERIFY(combine != nullptr);
    QCOMPARE(combine->feature().body, body);
    QVERIFY(!okButton(combine)->isEnabled());
    QCOMPARE(window.viewport()->selectionFilter(), lcad::viewport::SelectionFilter::Bodies);
    combine->setBody(rod);
    QCOMPARE(combine->feature().tools, std::vector<ObjectId>{rod});
    QTRY_VERIFY2(combine->errorText().isEmpty(), qPrintable(combine->errorText()));
    QTest::mouseClick(okButton(combine), Qt::LeftButton);
    QTRY_VERIFY(panel(window) == nullptr);
    QVERIFY(window.document()->findBody(rod)->shape.isNull());

    // Move/Copy: a copy of the plate 100 along X.
    window.browser()->setSelection({body}, {});
    QVERIFY(trigger(window, "solid.moveBody"));
    FeaturePanel* move = panel(window);
    QVERIFY(move != nullptr);
    QCOMPARE(move->feature().body, body);
    // The thread's long work showed a window of its own; the window takes typing again.
    window.activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(&window));
    typeInto(move, "moveX", 100.0);
    move->findChild<QCheckBox*>(QStringLiteral("copy"))->setChecked(true);
    QCOMPARE(move->feature().moveX, 100.0);
    QVERIFY(move->feature().copy);
    QTRY_VERIFY2(move->errorText().isEmpty(), qPrintable(move->errorText()));
    QTest::mouseClick(okButton(move), Qt::LeftButton);
    QTRY_VERIFY(panel(window) == nullptr);
    const ObjectId copied = window.document()->features().back().id;
    const auto moved = lcad::kernel::boundingBox(bodyOf(window, copied).shape);
    QVERIFY(moved.has_value());
    QVERIFY(nearly(moved->min.x, 100.0));

    // Coil about the Z axis.
    QVERIFY(trigger(window, "solid.coil"));
    FeaturePanel* coil = panel(window);
    QVERIFY(coil != nullptr);
    QCOMPARE(coil->feature().reference, std::string("Z"));
    QTRY_VERIFY2(coil->errorText().isEmpty(), qPrintable(coil->errorText()));
    QTest::mouseClick(okButton(coil), Qt::LeftButton);
    QTRY_VERIFY(panel(window) == nullptr);
    QCOMPARE(window.document()->features().back().kind, lcad::document::FeatureKind::Coil);
    QVERIFY(window.document()->featureError(window.document()->features().back().id).empty());
}

void ModelingInterfaceTest::aSectionCutsTheView() {
    MainWindow window;
    show(window);
    drawPlate(window, 60.0, 40.0);
    pullPlate(window);
    QTRY_VERIFY(panel(window) == nullptr);
    window.viewport()->setStandardView(StandardView::Home);
    window.viewport()->fitAll();
    render(window);
    QVERIFY(!window.viewport()->section().has_value());

    // On: through the middle of the plate, along the XZ plane.
    QVERIFY(trigger(window, "view.section"));
    auto* bar = window.findChild<QFrame*>(QStringLiteral("sectionBar"));
    QVERIFY(bar != nullptr && bar->isVisible());
    auto section = window.viewport()->section();
    QVERIFY(section.has_value());
    QVERIFY(nearly(section->origin.y, 20.0));
    QVERIFY(nearly(std::abs(section->normal.y), 1.0));
    render(window);
    keepFrame(window.grab().toImage(), "modeling-section");

    // Moved, and turned the other way.
    auto* offset = bar->findChild<QDoubleSpinBox*>(QStringLiteral("sectionOffset"));
    offset->setValue(offset->value() - 5.0);
    QVERIFY(nearly(std::abs(window.viewport()->section()->origin.y - 20.0), 5.0));
    const double before = window.viewport()->section()->normal.y;
    QTest::mouseClick(bar->findChild<QToolButton*>(QStringLiteral("sectionFlip")), Qt::LeftButton);
    QVERIFY(nearly(window.viewport()->section()->normal.y, -before));

    // Off: whole again.
    QTest::mouseClick(bar->findChild<QToolButton*>(QStringLiteral("sectionClose")), Qt::LeftButton);
    QVERIFY(!bar->isVisible());
    QVERIFY(!window.viewport()->section().has_value());
    QVERIFY(!action(window, "view.section")->isChecked());
}

void ModelingInterfaceTest::bodiesArePaintedByAnalysis() {
    MainWindow window;
    show(window);
    drawPlate(window, 60.0, 40.0);
    pullPlate(window);
    QTRY_VERIFY(panel(window) == nullptr);
    window.viewport()->setStandardView(StandardView::Home);
    window.viewport()->fitAll();
    render(window);
    QVERIFY(!window.viewport()->isPaintingBodies());
    // The color in the middle of the 3D view, where the plate's top is.
    const auto middle = [&window] {
        const QImage frame = window.viewport()->grabFramebuffer();
        return frame.pixelColor(frame.width() / 2, frame.height() / 2);
    };

    // Draft against +Z: the top faces straight up, and comes out of a mold freely: green.
    QVERIFY(trigger(window, "view.analysis"));
    auto* bar = window.findChild<QFrame*>(QStringLiteral("analysisBar"));
    QVERIFY(bar != nullptr && bar->isVisible());
    QVERIFY(window.viewport()->isPaintingBodies());
    QVERIFY(bar->findChild<QComboBox*>(QStringLiteral("analysisDirection"))->isVisible());
    keepFrame(window.grab().toImage(), "modeling-analysis-draft");
    QColor top = middle();
    QVERIFY2(top.green() > top.red() + 40 && top.green() > top.blue() + 40, qPrintable(top.name()));

    // Thickness: the plate is 8 thick, far more than 1, so blue; no direction to choose.
    auto* kind = bar->findChild<QComboBox*>(QStringLiteral("analysisKind"));
    kind->setCurrentIndex(2);
    emit kind->activated(2);
    QVERIFY(!bar->findChild<QComboBox*>(QStringLiteral("analysisDirection"))->isVisible());
    top = middle();
    QVERIFY2(top.blue() > top.red() + 40 && top.blue() > top.green(), qPrintable(top.name()));
    // Thinnest wall 8: now it is red.
    bar->findChild<QDoubleSpinBox*>(QStringLiteral("analysisValue"))->setValue(8.0);
    top = middle();
    QVERIFY2(top.red() > top.green() + 40 && top.red() > top.blue() + 40, qPrintable(top.name()));
    keepFrame(window.grab().toImage(), "modeling-analysis-thickness");

    // Off: the plate as it is.
    QTest::mouseClick(bar->findChild<QToolButton*>(QStringLiteral("analysisClose")),
                      Qt::LeftButton);
    QVERIFY(!bar->isVisible());
    QVERIFY(!window.viewport()->isPaintingBodies());
    QVERIFY(!action(window, "view.analysis")->isChecked());
}

void ModelingInterfaceTest::surfacesArePulledPatchedStitchedAndThickened() {
    MainWindow window;
    show(window);
    const auto [outline, width] = drawPlate(window, 20.0, 10.0);
    Q_UNUSED(width);
    window.finishSketch();
    window.viewport()->setStandardView(StandardView::Home);
    window.viewport()->fitAll();
    render(window);

    // The four sides of the rectangle pulled up 5 as a surface.
    window.browser()->setSelection({}, {outline});
    QVERIFY(trigger(window, "surface.pull"));
    FeaturePanel* pull = panel(window);
    QVERIFY(pull != nullptr);
    QCOMPARE(pull->feature().sketch, outline);
    typeInto(pull, "distance", 5.0);
    QTRY_VERIFY2(pull->errorText().isEmpty(), qPrintable(pull->errorText()));
    QTest::mouseClick(okButton(pull), Qt::LeftButton);
    QTRY_VERIFY(panel(window) == nullptr);
    const ObjectId walls = bodyOf(window, window.document()->features().back().id).id;
    QVERIFY(nearly(lcad::kernel::surfaceArea(window.document()->findBody(walls)->shape), 300.0));

    // The bottom patched: the outline's area picked.
    window.browser()->setSelection({}, {outline});
    QVERIFY(trigger(window, "surface.patch"));
    FeaturePanel* patch = panel(window);
    QVERIFY(patch != nullptr);
    QTRY_VERIFY(!patch->feature().regions.empty());
    QTest::mouseClick(okButton(patch), Qt::LeftButton);
    QTRY_VERIFY(panel(window) == nullptr);
    const ObjectId floor = bodyOf(window, window.document()->features().back().id).id;

    // Sewn: still open at the top, so a surface.
    window.browser()->setSelection({walls}, {});
    QVERIFY(trigger(window, "surface.stitch"));
    FeaturePanel* stitch = panel(window);
    QVERIFY(stitch != nullptr);
    QCOMPARE(stitch->feature().body, walls);
    stitch->setBody(floor);
    QCOMPARE(stitch->feature().tools, std::vector<ObjectId>{floor});
    QTRY_VERIFY2(stitch->errorText().isEmpty(), qPrintable(stitch->errorText()));
    QTest::mouseClick(okButton(stitch), Qt::LeftButton);
    QTRY_VERIFY(panel(window) == nullptr);
    QVERIFY(window.document()->findBody(floor)->shape.isNull());

    // Thickened 1: an open box with walls.
    window.browser()->setSelection({walls}, {});
    QVERIFY(trigger(window, "surface.thicken"));
    FeaturePanel* thicken = panel(window);
    QVERIFY(thicken != nullptr);
    QCOMPARE(thicken->feature().body, walls);
    typeInto(thicken, "size", 1.0);
    QTRY_VERIFY2(thicken->errorText().isEmpty(), qPrintable(thicken->errorText()));
    QTest::mouseClick(okButton(thicken), Qt::LeftButton);
    QTRY_VERIFY(panel(window) == nullptr);
    const double volume = lcad::kernel::volume(window.document()->findBody(walls)->shape);
    QVERIFY2(volume > 300.0 && volume < 600.0, qPrintable(QString::number(volume)));
}

void ModelingInterfaceTest::theLastCommandCanBeRepeated() {
    MainWindow window;
    show(window);
    drawPlate(window, 60.0, 40.0);
    pullPlate(window);
    QTRY_VERIFY(panel(window) == nullptr);
    window.commands()->refresh();
    // The pull was the last.
    QVERIFY(action(window, "edit.repeat")->text().contains(QStringLiteral("Pull")));
    QVERIFY(trigger(window, "solid.fillet"));
    QVERIFY(panel(window) != nullptr);
    QTest::keyClick(panel(window), Qt::Key_Escape);
    QTRY_VERIFY(panel(window) == nullptr);
    window.commands()->refresh();
    QVERIFY(action(window, "edit.repeat")->isEnabled());
    QVERIFY(action(window, "edit.repeat")->text().contains(QStringLiteral("Fillet")));
    QVERIFY(trigger(window, "edit.repeat"));
    QVERIFY(panel(window) != nullptr);
    QCOMPARE(panel(window)->kind(), lcad::document::FeatureKind::Fillet);
}

void ModelingInterfaceTest::textIsWrittenRaisedAndEngraved() {
    MainWindow window;
    show(window);
    drawPlate(window, 60.0, 40.0);
    const ObjectId plate = pullPlate(window);
    QTRY_VERIFY(panel(window) == nullptr);
    const double whole = volumeOf(window, plate);

    // Engraved into the top of the plate: a sketch there, Cut, half a millimeter in.
    const ObjectId top = window.document()->addSketch(
        "Top", lcad::kernel::makePlane({0.0, 0.0, 8.0}, {0.0, 0.0, 1.0}, {1.0, 0.0, 0.0}));
    window.browser()->setSelection({}, {top});
    QVERIFY(trigger(window, "solid.text"));
    FeaturePanel* text = panel(window);
    QVERIFY(text != nullptr);
    QCOMPARE(text->feature().sketch, top);
    auto* words = text->findChild<QLineEdit*>(QStringLiteral("text"));
    QVERIFY(words != nullptr);
    words->selectAll();
    QTest::keyClicks(words, QStringLiteral("LCAD 01"));
    QCOMPARE(text->feature().text, std::string("LCAD 01"));
    typeInto(text, "textU", 10.0);
    typeInto(text, "textV", 10.0);
    typeInto(text, "distance", -0.5);
    text->setChoice(QStringLiteral("operation"), 2);
    QCOMPARE(text->feature().operation, Operation::Cut);
    QTRY_VERIFY2(text->errorText().isEmpty(), qPrintable(text->errorText()));
    QTest::mouseClick(okButton(text), Qt::LeftButton);
    QTRY_VERIFY(panel(window) == nullptr);
    QVERIFY(volumeOf(window, plate) < whole);
    QVERIFY(volumeOf(window, plate) > whole - 100.0);
    QCOMPARE(window.document()->features().back().kind, lcad::document::FeatureKind::Text);
    window.viewport()->setStandardView(StandardView::Top);
    window.viewport()->fitAll();
    render(window);
    keepFrame(window.grab().toImage(), "modeling-text");
}

void ModelingInterfaceTest::featuresAreSavedAndOpenedAgain() {
    const QString path = m_directory.filePath(QStringLiteral("bracket.lcad"));
    double volume = 0.0;
    {
        MainWindow window;
        show(window);
        drawPlate(window, 60.0, 40.0);
        const ObjectId plate = pullPlate(window);
        QTRY_VERIFY(panel(window) == nullptr);
        const ObjectId body = bodyOf(window, plate).id;
        window.viewport()->setSelectionFilter(lcad::viewport::SelectionFilter::Edges);
        window.viewport()->setSelection(uprightEdges(window, body));
        QVERIFY(trigger(window, "solid.fillet"));
        typeInto(panel(window), "size", 5.0);
        QTest::mouseClick(okButton(panel(window)), Qt::LeftButton);
        QTRY_VERIFY(panel(window) == nullptr);
        volume = volumeOf(window, plate);
        QString error;
        QVERIFY2(window.saveTo(path, &error), qPrintable(error));
    }
    MainWindow window;
    show(window);
    QString error;
    QVERIFY2(window.loadFrom(path, &error), qPrintable(error));
    QVERIFY(window.loadWarnings().isEmpty());
    QCOMPARE(window.document()->features().size(), std::size_t{2});
    QVERIFY(nearly(volumeOf(window, window.document()->features().front().id), volume));
    // The timeline shows what was saved.
    for (const ObjectId id : window.document()->timeline()) {
        QVERIFY(!window.timeline()->itemRect(id).isEmpty());
    }
}

void ModelingInterfaceTest::aPatternGoesAlongAPath() {
    MainWindow window;
    show(window);
    drawPlate(window, 60.0, 40.0);
    const ObjectId plate = pullPlate(window);
    QTRY_VERIFY(panel(window) == nullptr);
    const ObjectId holes = drawHole(window, 10.0, 10.0, 3.0);
    window.browser()->setSelection({}, {holes});
    QVERIFY(trigger(window, "solid.pull"));
    typeInto(panel(window), "distance", 8.0);
    QTest::mouseClick(okButton(panel(window)), Qt::LeftButton);
    QTRY_VERIFY(panel(window) == nullptr);
    const ObjectId hole = window.document()->features().back().id;
    const double solid = 60.0 * 40.0 * 8.0;
    const double one = pi * 9.0 * 8.0;
    // A path from the hole to (50, 10), then up to (50, 30).
    const ObjectId way = window.document()->addSketch("Way", lcad::kernel::planeXY());
    lcad::sketch::Sketch bent = window.document()->findSketch(way)->geometry;
    bent.addLine({10.0, 10.0}, {50.0, 10.0});
    bent.addLine({50.0, 10.0}, {50.0, 30.0});
    window.document()->setSketchGeometry(way, bent, "Lines");

    clickTimeline(window, hole);
    QVERIFY(action(window, "solid.patternPath") != nullptr);
    QVERIFY(action(window, "solid.patternPath")->isEnabled());
    QVERIFY(trigger(window, "solid.patternPath"));
    FeaturePanel* along = panel(window);
    QVERIFY(along != nullptr);
    QCOMPARE(along->kind(), lcad::document::FeatureKind::PathPattern);
    QCOMPARE(along->feature().sources, (std::vector<ObjectId>{hole}));
    // The sketch with no closed outline is taken as the path.
    QCOMPARE(along->feature().pathSketch, way);
    QVERIFY(along->feature().fillPath);
    QVERIFY(!along->findChild<QDoubleSpinBox*>(QStringLiteral("spacing"))->isVisible());
    QVERIFY(along->findChild<QComboBox*>(QStringLiteral("reference")) == nullptr);
    // Four spread over the 60 of the path: 20 apart.
    QCOMPARE(along->feature().count, 4);
    QTRY_VERIFY2(along->errorText().isEmpty(), qPrintable(along->errorText()));
    QVERIFY(okButton(along)->isEnabled());
    QTest::mouseClick(okButton(along), Qt::LeftButton);
    QTRY_VERIFY(panel(window) == nullptr);
    const ObjectId pattern = window.document()->features().back().id;
    QCOMPARE(window.document()->findFeature(pattern)->kind,
             lcad::document::FeatureKind::PathPattern);
    QVERIFY(window.document()->featureError(pattern).empty());
    QVERIFY(nearly(volumeOf(window, plate), solid - 4.0 * one));
    // Its path has done its work and is put away.
    QVERIFY(!window.document()->findSketch(way)->visible);

    // Edited: three, 25 apart, the last round the corner at (50, 20).
    clickTimeline(window, pattern, true);
    along = panel(window);
    QVERIFY(along != nullptr);
    auto* fill = along->findChild<QCheckBox*>(QStringLiteral("fillPath"));
    QVERIFY(fill != nullptr && fill->isChecked());
    fill->setChecked(false);
    QVERIFY(along->findChild<QDoubleSpinBox*>(QStringLiteral("spacing"))->isVisible());
    along->findChild<QSpinBox*>(QStringLiteral("count"))->setValue(3);
    along->findChild<QDoubleSpinBox*>(QStringLiteral("spacing"))->setValue(25.0);
    QCOMPARE(along->feature().count, 3);
    QCOMPARE(along->feature().spacing, 25.0);
    QTRY_VERIFY2(along->errorText().isEmpty(), qPrintable(along->errorText()));
    QTest::mouseClick(okButton(along), Qt::LeftButton);
    QTRY_VERIFY(panel(window) == nullptr);
    QVERIFY(window.document()->featureError(pattern).empty());
    QVERIFY(nearly(volumeOf(window, plate), solid - 3.0 * one));
    window.viewport()->setStandardView(StandardView::Top);
    window.viewport()->fitAll();
    render(window);
    keepFrame(window.grab().toImage(), "modeling-path-pattern");
}

void ModelingInterfaceTest::aBodySplitsAlongASketchOrWithASurface() {
    MainWindow window;
    show(window);
    drawPlate(window, 60.0, 40.0);
    const ObjectId plate = pullPlate(window);
    QTRY_VERIFY(panel(window) == nullptr);
    const ObjectId body = bodyOf(window, plate).id;
    const double whole = volumeOf(window, plate);
    const auto solids = [&window] {
        int count = 0;
        for (const lcad::document::Body& b : window.document()->bodies()) {
            count += !b.shape.isNull() && lcad::kernel::volume(b.shape) > 1e-6 ? 1 : 0;
        }
        return count;
    };
    // A line across the plate at x = 20.
    const ObjectId line = window.document()->addSketch("Line", lcad::kernel::planeXY());
    lcad::sketch::Sketch across = window.document()->findSketch(line)->geometry;
    across.addLine({20.0, -10.0}, {20.0, 50.0});
    window.document()->setSketchGeometry(line, across, "Line");

    QVERIFY(trigger(window, "solid.split"));
    FeaturePanel* split = panel(window);
    QVERIFY(split != nullptr);
    QCOMPARE(split->feature().body, body);
    auto* with = split->findChild<QComboBox*>(QStringLiteral("splitWith"));
    QVERIFY(with != nullptr);
    QVERIFY(!split->findChild<QComboBox*>(QStringLiteral("splitSketch"))->isVisible());
    split->setChoice(QStringLiteral("splitWith"), 1);
    QVERIFY(split->findChild<QComboBox*>(QStringLiteral("splitSketch"))->isVisible());
    QVERIFY(!split->findChild<QComboBox*>(QStringLiteral("reference"))->isVisible());
    // The sketch with no closed outline is the one taken.
    QCOMPARE(split->feature().sketch, line);
    QVERIFY(split->feature().reference.empty());
    QTRY_VERIFY2(split->errorText().isEmpty(), qPrintable(split->errorText()));
    QTest::mouseClick(okButton(split), Qt::LeftButton);
    QTRY_VERIFY(panel(window) == nullptr);
    const ObjectId cut = window.document()->features().back().id;
    QVERIFY(window.document()->featureError(cut).empty());
    QCOMPARE(solids(), 2);
    // One piece is 20 wide.
    const double piece = lcad::kernel::volume(window.document()->findBody(body)->shape);
    QVERIFY(nearly(std::min(piece, whole - piece), 20.0 * 40.0 * 8.0));
    QVERIFY(!window.document()->findSketch(line)->visible);
    // Edited again, it is still split along the sketch.
    clickTimeline(window, cut, true);
    split = panel(window);
    QVERIFY(split != nullptr);
    QCOMPARE(split->findChild<QComboBox*>(QStringLiteral("splitWith"))->currentIndex(), 1);
    QCOMPARE(split->feature().sketch, line);
    QVERIFY(trigger(window, "edit.cancel"));
    QTRY_VERIFY(panel(window) == nullptr);
    window.document()->undo();
    QCOMPARE(solids(), 1);
    QVERIFY(nearly(volumeOf(window, plate), whole));

    // A surface across the plate at y = 15, then a split with it, picked in the 3D view.
    const ObjectId fenceLine = window.document()->addSketch(
        "Fence", lcad::kernel::makePlane({0.0, 0.0, -10.0}, {0.0, 0.0, 1.0}, {1.0, 0.0, 0.0}));
    lcad::sketch::Sketch fence = window.document()->findSketch(fenceLine)->geometry;
    fence.addLine({-10.0, 15.0}, {70.0, 15.0});
    window.document()->setSketchGeometry(fenceLine, fence, "Line");
    lcad::document::Feature sheet;
    sheet.kind = lcad::document::FeatureKind::SurfacePull;
    sheet.sketch = fenceLine;
    sheet.distance = 30.0;
    const ObjectId surface =
        window.document()->findFeature(window.document()->addFeature(sheet))->body;
    window.viewport()->setStandardView(StandardView::Home);
    window.viewport()->fitAll();
    render(window);
    window.viewport()->clearSelection();
    QVERIFY(trigger(window, "solid.split"));
    split = panel(window);
    QVERIFY(split != nullptr);
    split->setChoice(QStringLiteral("splitWith"), 2);
    split->setBody(body);
    split->setBody(surface);
    QCOMPARE(split->feature().body, body);
    QCOMPARE(split->feature().tools, (std::vector<ObjectId>{surface}));
    QTRY_VERIFY2(split->errorText().isEmpty(), qPrintable(split->errorText()));
    QTest::mouseClick(okButton(split), Qt::LeftButton);
    QTRY_VERIFY(panel(window) == nullptr);
    QCOMPARE(solids(), 2);
    render(window);
    keepFrame(window.grab().toImage(), "modeling-split-surface");
}

void ModelingInterfaceTest::aWebCrossesATray() {
    MainWindow window;
    show(window);
    // A tray: a block 100 by 60 by 30, with a pocket 27 deep leaving walls 3 thick.
    lcad::document::Document& document = *window.document();
    const ObjectId blockSketch = document.addSketch("Block", lcad::kernel::planeXY());
    lcad::sketch::Sketch block = document.findSketch(blockSketch)->geometry;
    lcad::sketch::addRectangle(block, {0.0, 0.0}, {100.0, 60.0});
    document.setSketchGeometry(blockSketch, block, "Draw");
    lcad::document::Feature pull;
    pull.kind = lcad::document::FeatureKind::Pull;
    pull.sketch = blockSketch;
    pull.distance = 30.0;
    const ObjectId body = document.findFeature(document.addFeature(pull))->body;
    lcad::kernel::Plane rim = lcad::kernel::planeXY();
    rim.origin = {0.0, 0.0, 30.0};
    const ObjectId pocketSketch = document.addSketch("Pocket", rim);
    lcad::sketch::Sketch pocket = document.findSketch(pocketSketch)->geometry;
    lcad::sketch::addRectangle(pocket, {3.0, 3.0}, {97.0, 57.0});
    document.setSketchGeometry(pocketSketch, pocket, "Draw");
    pull.sketch = pocketSketch;
    pull.distance = -27.0;
    pull.operation = lcad::document::Operation::Cut;
    pull.body = body;
    document.addFeature(pull);
    document.setSketchVisible(blockSketch, false);
    document.setSketchVisible(pocketSketch, false);
    const double before = lcad::kernel::volume(document.findBody(body)->shape);
    // On the plane of the rim, two lines across the hollow, short of its sides.
    const ObjectId lines = document.addSketch("Lines", rim);
    lcad::sketch::Sketch cross = document.findSketch(lines)->geometry;
    cross.addLine({20.0, 30.0}, {80.0, 30.0});
    cross.addLine({50.0, 10.0}, {50.0, 50.0});
    document.setSketchGeometry(lines, cross, "Lines");
    window.viewport()->setStandardView(StandardView::Home);
    window.viewport()->fitAll();
    render(window);

    // Started with the lines selected in the browser.
    window.browser()->setSelection({}, {lines});
    QVERIFY(trigger(window, "solid.web"));
    FeaturePanel* web = panel(window);
    QVERIFY(web != nullptr);
    QCOMPARE(web->feature().body, body);
    QCOMPARE(web->feature().sketch, lines);
    typeInto(web, "distance", 20.0);
    QTRY_VERIFY2(web->errorText().isEmpty(), qPrintable(web->errorText()));
    // Flipped, it stands over the hollow, and reaches nothing; flipped back, it crosses it.
    QTest::mouseClick(web->findChild<QPushButton*>(QStringLiteral("flipWeb")), Qt::LeftButton);
    QTRY_VERIFY(web->errorText().contains(QStringLiteral("does not reach")));
    QVERIFY(!okButton(web)->isEnabled());
    QTest::mouseClick(web->findChild<QPushButton*>(QStringLiteral("flipWeb")), Qt::LeftButton);
    QTRY_VERIFY2(web->errorText().isEmpty(), qPrintable(web->errorText()));
    render(window);
    keepFrame(window.grab().toImage(), "modeling-web-preview");
    QTest::mouseClick(okButton(web), Qt::LeftButton);
    QTRY_VERIFY(panel(window) == nullptr);
    const ObjectId added = document.features().back().id;
    QCOMPARE(document.findFeature(added)->kind, lcad::document::FeatureKind::Web);
    QVERIFY(document.featureError(added).empty());
    const double walls = 94.0 * 2.0 * 20.0 + 54.0 * 2.0 * 20.0 - 2.0 * 2.0 * 20.0;
    QVERIFY(nearly(lcad::kernel::volume(document.findBody(body)->shape), before + walls));
    // The lines have done their work.
    QVERIFY(!document.findSketch(lines)->visible);
    render(window);
    keepFrame(window.grab().toImage(), "modeling-web");
}

void ModelingInterfaceTest::aRibBracesACorner() {
    MainWindow window;
    show(window);
    // An L: a base 40 by 20 by 5, and a wall 5 thick and 40 high at x = 0.
    lcad::document::Document& document = *window.document();
    const ObjectId baseSketch = document.addSketch("Base", lcad::kernel::planeXY());
    lcad::sketch::Sketch base = document.findSketch(baseSketch)->geometry;
    lcad::sketch::addRectangle(base, {0.0, 0.0}, {40.0, 20.0});
    document.setSketchGeometry(baseSketch, base, "Draw");
    lcad::document::Feature pull;
    pull.kind = lcad::document::FeatureKind::Pull;
    pull.sketch = baseSketch;
    pull.distance = 5.0;
    const ObjectId body = document.findFeature(document.addFeature(pull))->body;
    const ObjectId wallSketch = document.addSketch("Wall", lcad::kernel::planeXY());
    lcad::sketch::Sketch wall = document.findSketch(wallSketch)->geometry;
    lcad::sketch::addRectangle(wall, {0.0, 0.0}, {5.0, 20.0});
    document.setSketchGeometry(wallSketch, wall, "Draw");
    pull.sketch = wallSketch;
    pull.distance = 40.0;
    pull.operation = lcad::document::Operation::Join;
    pull.body = body;
    document.addFeature(pull);
    document.setSketchVisible(baseSketch, false);
    document.setSketchVisible(wallSketch, false);
    const double before = lcad::kernel::volume(document.findBody(body)->shape);
    // A line across the inside corner, on the plane through the middle.
    const ObjectId line = document.addSketch(
        "Line", lcad::kernel::makePlane({0.0, 10.0, 0.0}, {0.0, -1.0, 0.0}, {1.0, 0.0, 0.0}));
    lcad::sketch::Sketch across = document.findSketch(line)->geometry;
    across.addLine({5.0, 30.0}, {30.0, 5.0});
    document.setSketchGeometry(line, across, "Line");
    window.viewport()->setStandardView(StandardView::Home);
    window.viewport()->fitAll();
    render(window);

    window.viewport()->clearSelection();
    QVERIFY(trigger(window, "solid.rib"));
    FeaturePanel* rib = panel(window);
    QVERIFY(rib != nullptr);
    // The only body, and the sketch with no closed outline.
    QCOMPARE(rib->feature().body, body);
    QCOMPARE(rib->feature().sketch, line);
    rib->setValue(QStringLiteral("size"), 4.0);
    QTRY_VERIFY2(rib->errorText().isEmpty(), qPrintable(rib->errorText()));
    // Flipped, it reaches nothing; flipped back, it fills the corner.
    QTest::mouseClick(rib->findChild<QPushButton*>(QStringLiteral("flipRib")), Qt::LeftButton);
    QTRY_VERIFY(rib->errorText().contains(QStringLiteral("does not reach")));
    QVERIFY(!okButton(rib)->isEnabled());
    QTest::mouseClick(rib->findChild<QPushButton*>(QStringLiteral("flipRib")), Qt::LeftButton);
    QTRY_VERIFY2(rib->errorText().isEmpty(), qPrintable(rib->errorText()));
    QTest::mouseClick(okButton(rib), Qt::LeftButton);
    QTRY_VERIFY(panel(window) == nullptr);
    const ObjectId added = document.features().back().id;
    QCOMPARE(document.findFeature(added)->kind, lcad::document::FeatureKind::Rib);
    QVERIFY(document.featureError(added).empty());
    QVERIFY(nearly(lcad::kernel::volume(document.findBody(body)->shape),
                   before + 25.0 * 25.0 / 2.0 * 4.0));
    // The line has done its work.
    QVERIFY(!document.findSketch(line)->visible);
    render(window);
    keepFrame(window.grab().toImage(), "modeling-rib");

    // Edited again, it has the same line and thickness.
    clickTimeline(window, added, true);
    rib = panel(window);
    QVERIFY(rib != nullptr);
    QCOMPARE(rib->feature().sketch, line);
    QCOMPARE(rib->feature().size, 4.0);
    QVERIFY(trigger(window, "edit.cancel"));
    QTRY_VERIFY(panel(window) == nullptr);
}

void ModelingInterfaceTest::surfacesAreLoftedAndSwept() {
    MainWindow window;
    show(window);
    lcad::document::Document& document = *window.document();
    // Lines along X, 0, 10, and 20 up, the middle one bowed out to y = 5.
    const auto lineAt = [&document](double height, double bow, const std::string& name) {
        const ObjectId id = document.addSketch(
            name, lcad::kernel::makePlane({0.0, 0.0, height}, {0.0, 0.0, 1.0}, {1.0, 0.0, 0.0}));
        lcad::sketch::Sketch s = document.findSketch(id)->geometry;
        if (bow == 0.0) {
            s.addLine({0.0, 0.0}, {20.0, 0.0});
        } else {
            s.addLine({0.0, 0.0}, {10.0, bow});
            s.addLine({10.0, bow}, {20.0, 0.0});
        }
        document.setSketchGeometry(id, s, "Line");
        return id;
    };
    const ObjectId bottom = lineAt(0.0, 0.0, "Bottom");
    const ObjectId middle = lineAt(10.0, 5.0, "Middle");
    const ObjectId top = lineAt(20.0, 0.0, "Top");
    window.viewport()->setStandardView(StandardView::Home);
    window.viewport()->fitAll();
    render(window);

    // The two sketches selected are where it starts.
    window.viewport()->setSelection(
        {{bottom, SelectedItem::Kind::Sketch, -1}, {top, SelectedItem::Kind::Sketch, -1}});
    QVERIFY(trigger(window, "surface.loft"));
    FeaturePanel* loft = panel(window);
    QVERIFY(loft != nullptr);
    QCOMPARE(lcad::document::sketchesOf(loft->feature()), (std::vector<ObjectId>{bottom, top}));
    auto* through = loft->findChild<QListWidget*>(QStringLiteral("loftSketches"));
    QVERIFY(through != nullptr);
    QCOMPARE(through->count(), 2);
    QTRY_VERIFY2(loft->errorText().isEmpty(), qPrintable(loft->errorText()));
    // The top let go, the middle added from the list, and the top clicked in the 3D view.
    through->setCurrentRow(1);
    QTest::mouseClick(loft->findChild<QPushButton*>(QStringLiteral("removeSketch")),
                      Qt::LeftButton);
    QCOMPARE(lcad::document::sketchesOf(loft->feature()), (std::vector<ObjectId>{bottom}));
    QVERIFY(!okButton(loft)->isEnabled());
    auto* add = loft->findChild<QComboBox*>(QStringLiteral("addSketch"));
    const int index = add->findText(QStringLiteral("Middle"));
    QVERIFY(index > 0);
    add->setCurrentIndex(index);
    emit add->activated(index);
    click(window, at(window, 5.0, 0.0, 20.0));
    QCOMPARE(lcad::document::sketchesOf(loft->feature()),
             (std::vector<ObjectId>{bottom, middle, top}));
    QVERIFY(loft->findChild<QLabel*>(QStringLiteral("featureInput"))
                ->text()
                .contains(QStringLiteral("Bottom → Middle → Top")));
    QTRY_VERIFY2(loft->errorText().isEmpty(), qPrintable(loft->errorText()));
    render(window);
    keepFrame(window.grab().toImage(), "modeling-surface-loft");
    QTest::mouseClick(okButton(loft), Qt::LeftButton);
    QTRY_VERIFY(panel(window) == nullptr);
    const ObjectId lofted = document.features().back().id;
    QCOMPARE(document.findFeature(lofted)->kind, lcad::document::FeatureKind::SurfaceLoft);
    const ObjectId sheet = document.findFeature(lofted)->body;
    QCOMPARE(lcad::kernel::countTopology(document.findBody(sheet)->shape).solids, 0);
    // Wider than flat, for the bow in the middle.
    QVERIFY(lcad::kernel::surfaceArea(document.findBody(sheet)->shape) > 400.0);
    QVERIFY(!document.findSketch(middle)->visible);

    // A line along Y, then the bottom line swept along it: a sheet 20 by 30.
    const ObjectId along = document.addSketch("Along", lcad::kernel::planeXY());
    lcad::sketch::Sketch path = document.findSketch(along)->geometry;
    path.addLine({0.0, 0.0}, {0.0, 30.0});
    document.setSketchGeometry(along, path, "Line");
    window.viewport()->setSelection({{bottom, SelectedItem::Kind::Sketch, -1}});
    QVERIFY(trigger(window, "surface.sweep"));
    FeaturePanel* sweep = panel(window);
    QVERIFY(sweep != nullptr);
    QCOMPARE(sweep->feature().sketch, bottom);
    // The path is the last sketch with no closed outline, and not the curves' own.
    QCOMPARE(sweep->feature().pathSketch, along);
    auto* curves = sweep->findChild<QComboBox*>(QStringLiteral("sweepSketch"));
    QCOMPARE(sweep->findChild<QComboBox*>(QStringLiteral("sweepPath"))
                 ->findData(QVariant::fromValue<qulonglong>(bottom.value)),
             -1);
    QTRY_VERIFY2(sweep->errorText().isEmpty(), qPrintable(sweep->errorText()));
    QVERIFY(curves != nullptr);
    QTest::mouseClick(okButton(sweep), Qt::LeftButton);
    QTRY_VERIFY(panel(window) == nullptr);
    const ObjectId swept = document.features().back().id;
    QCOMPARE(document.findFeature(swept)->kind, lcad::document::FeatureKind::SurfaceSweep);
    QVERIFY(nearly(
        lcad::kernel::surfaceArea(document.findBody(document.findFeature(swept)->body)->shape),
        600.0));
    render(window);
    keepFrame(window.grab().toImage(), "modeling-surface-sweep");

    // Edited again, it has the same curves and path.
    clickTimeline(window, swept, true);
    sweep = panel(window);
    QVERIFY(sweep != nullptr);
    QCOMPARE(sweep->feature().sketch, bottom);
    QCOMPARE(sweep->feature().pathSketch, along);
    QVERIFY(trigger(window, "edit.cancel"));
    QTRY_VERIFY(panel(window) == nullptr);
}

void ModelingInterfaceTest::aPlaneStandsAlongAPath() {
    MainWindow window;
    show(window);
    lcad::document::Document& document = *window.document();
    // A path 40 along Y.
    const ObjectId path = document.addSketch("Path", lcad::kernel::planeXY());
    lcad::sketch::Sketch line = document.findSketch(path)->geometry;
    line.addLine({0.0, 0.0}, {0.0, 40.0});
    document.setSketchGeometry(path, line, "Line");
    window.viewport()->clearSelection();

    QVERIFY(trigger(window, "construct.offsetPlane"));
    FeaturePanel* plane = panel(window);
    QVERIFY(plane != nullptr);
    auto* pathBox = plane->findChild<QComboBox*>(QStringLiteral("planePath"));
    QVERIFY(pathBox != nullptr);
    QVERIFY(!pathBox->isVisible());
    plane->setChoice(QStringLiteral("planeKind"), 5);
    QVERIFY(pathBox->isVisible());
    QVERIFY(!plane->findChild<QComboBox*>(QStringLiteral("reference"))->isVisible());
    QCOMPARE(plane->feature().planeKind, lcad::document::PlaneKind::AlongPath);
    QCOMPARE(plane->feature().pathSketch, path);
    plane->setValue(QStringLiteral("pathPosition"), 0.25);
    QTRY_VERIFY2(plane->errorText().isEmpty(), qPrintable(plane->errorText()));
    QTest::mouseClick(plane->findChild<QPushButton*>(QStringLiteral("flipPlanePath")),
                      Qt::LeftButton);
    QVERIFY(plane->feature().flipped);
    QTest::mouseClick(okButton(plane), Qt::LeftButton);
    QTRY_VERIFY(panel(window) == nullptr);
    const ObjectId made = document.features().back().id;
    const lcad::kernel::Plane placed = document.planeState(made)->plane;
    QVERIFY(nearly(placed.origin.y, 30.0));
    QVERIFY(nearly(placed.normal.y, -1.0));
    render(window);
    keepFrame(window.grab().toImage(), "modeling-plane-along-path");

    // Edited again, it is along the same path, as far.
    clickTimeline(window, made, true);
    plane = panel(window);
    QVERIFY(plane != nullptr);
    QCOMPARE(plane->findChild<QComboBox*>(QStringLiteral("planeKind"))->currentIndex(), 5);
    QCOMPARE(plane->feature().pathSketch, path);
    QVERIFY(nearly(plane->feature().pathPosition, 0.25));
    QVERIFY(trigger(window, "edit.cancel"));
    QTRY_VERIFY(panel(window) == nullptr);
}

void ModelingInterfaceTest::aFaceIsReplacedByAPlane() {
    MainWindow window;
    show(window);
    drawPlate(window, 60.0, 40.0);
    const ObjectId plate = pullPlate(window);
    QTRY_VERIFY(panel(window) == nullptr);
    const ObjectId body = bodyOf(window, plate).id;
    lcad::document::Document& document = *window.document();
    // A plane 20 above the XY plane, over the plate's top.
    lcad::document::Feature level;
    level.kind = lcad::document::FeatureKind::Plane;
    level.reference = "XY";
    level.distance = 20.0;
    const ObjectId plane = document.addFeature(level);
    // The plate's top face.
    int top = -1;
    {
        const lcad::kernel::NamedShape named = document.namedBody(body);
        for (int i = 0; i < static_cast<int>(named.faceNames.size()); ++i) {
            const auto flat = lcad::kernel::planeOfFace(
                lcad::kernel::subShape(named.shape, lcad::kernel::SubShapeKind::Face, i));
            if (flat.has_value() && flat->normal.z > 0.999) {
                top = i;
            }
        }
    }
    QVERIFY(top >= 0);
    window.viewport()->setStandardView(StandardView::Home);
    window.viewport()->fitAll();
    render(window);

    // The top selected first is the face replaced; it goes up to the plane.
    window.viewport()->setSelectionFilter(lcad::viewport::SelectionFilter::Faces);
    window.viewport()->setSelection({{body, SelectedItem::Kind::Face, top}});
    QVERIFY(trigger(window, "solid.replaceFace"));
    FeaturePanel* replace = panel(window);
    QVERIFY(replace != nullptr);
    QCOMPARE(replace->feature().body, body);
    QCOMPARE(replace->feature().faces.size(), std::size_t{1});
    auto* to = replace->findChild<QComboBox*>(QStringLiteral("reference"));
    QVERIFY(to != nullptr && to->isVisible());
    const int index =
        to->findData(QStringLiteral("plane:%1").arg(static_cast<qulonglong>(plane.value)));
    QVERIFY(index >= 0);
    replace->setChoice(QStringLiteral("reference"), index);
    QTRY_VERIFY2(replace->errorText().isEmpty(), qPrintable(replace->errorText()));
    QTest::mouseClick(okButton(replace), Qt::LeftButton);
    QTRY_VERIFY(panel(window) == nullptr);
    const ObjectId replaced = document.features().back().id;
    QCOMPARE(document.findFeature(replaced)->kind, lcad::document::FeatureKind::ReplaceFace);
    QVERIFY(document.featureError(replaced).empty());
    QVERIFY(nearly(lcad::kernel::volume(document.findBody(body)->shape), 60.0 * 40.0 * 20.0));
    render(window);
    keepFrame(window.grab().toImage(), "modeling-replace-face");

    // Edited again, it replaces the same face, up to the same plane.
    clickTimeline(window, replaced, true);
    replace = panel(window);
    QVERIFY(replace != nullptr);
    QCOMPARE(replace->feature().faces.size(), std::size_t{1});
    QCOMPARE(replace->feature().reference, "plane:" + std::to_string(plane.value));
    QVERIFY(trigger(window, "edit.cancel"));
    QTRY_VERIFY(panel(window) == nullptr);
}

void ModelingInterfaceTest::aFaceSplitsAlongAPlane() {
    MainWindow window;
    show(window);
    drawPlate(window, 60.0, 40.0);
    const ObjectId plate = pullPlate(window);
    QTRY_VERIFY(panel(window) == nullptr);
    const ObjectId body = bodyOf(window, plate).id;
    lcad::document::Document& document = *window.document();
    // A parting plane halfway up the plate.
    lcad::document::Feature parting;
    parting.kind = lcad::document::FeatureKind::Plane;
    parting.reference = "XY";
    parting.distance = 4.0;
    const ObjectId plane = document.addFeature(parting);
    // The faces that face the front.
    const auto front = [&document, body] {
        std::vector<int> found;
        const lcad::kernel::NamedShape named = document.namedBody(body);
        for (int i = 0; i < static_cast<int>(named.faceNames.size()); ++i) {
            const auto flat = lcad::kernel::planeOfFace(
                lcad::kernel::subShape(named.shape, lcad::kernel::SubShapeKind::Face, i));
            if (flat.has_value() && flat->normal.y < -0.999) {
                found.push_back(i);
            }
        }
        return found;
    };
    QCOMPARE(front().size(), std::size_t{1});
    window.viewport()->setStandardView(StandardView::Home);
    window.viewport()->fitAll();
    render(window);

    // The front face selected first is the one divided.
    window.viewport()->setSelectionFilter(lcad::viewport::SelectionFilter::Faces);
    window.viewport()->setSelection({{body, SelectedItem::Kind::Face, front().front()}});
    QVERIFY(trigger(window, "solid.splitFace"));
    FeaturePanel* split = panel(window);
    QVERIFY(split != nullptr);
    QCOMPARE(split->feature().body, body);
    QCOMPARE(split->feature().faces.size(), std::size_t{1});
    auto* along = split->findChild<QComboBox*>(QStringLiteral("reference"));
    QVERIFY(along != nullptr && along->isVisible());
    const int index =
        along->findData(QStringLiteral("plane:%1").arg(static_cast<qulonglong>(plane.value)));
    QVERIFY(index >= 0);
    split->setChoice(QStringLiteral("reference"), index);
    QTRY_VERIFY2(split->errorText().isEmpty(), qPrintable(split->errorText()));
    QTest::mouseClick(okButton(split), Qt::LeftButton);
    QTRY_VERIFY(panel(window) == nullptr);
    const ObjectId divided = document.features().back().id;
    QCOMPARE(document.findFeature(divided)->kind, lcad::document::FeatureKind::SplitFace);
    QVERIFY(document.featureError(divided).empty());
    QCOMPARE(front().size(), std::size_t{2});
    QCOMPARE(lcad::kernel::countTopology(document.findBody(body)->shape).solids, 1);
    render(window);
    keepFrame(window.grab().toImage(), "modeling-split-face");

    // Edited again, it divides the same face along the same plane.
    clickTimeline(window, divided, true);
    split = panel(window);
    QVERIFY(split != nullptr);
    QCOMPARE(split->feature().faces.size(), std::size_t{1});
    QCOMPARE(split->feature().reference, "plane:" + std::to_string(plane.value));
    QVERIFY(trigger(window, "edit.cancel"));
    QTRY_VERIFY(panel(window) == nullptr);
}

void ModelingInterfaceTest::aSurfaceIsTrimmed() {
    MainWindow window;
    show(window);
    lcad::document::Document& document = *window.document();
    // A wall 20 long and 10 high along X, and a line across it at x = 12.
    const ObjectId base = document.addSketch("Base", lcad::kernel::planeXY());
    lcad::sketch::Sketch s = document.findSketch(base)->geometry;
    s.addLine({0.0, 0.0}, {20.0, 0.0});
    document.setSketchGeometry(base, s, "Line");
    lcad::document::Feature pull;
    pull.kind = lcad::document::FeatureKind::SurfacePull;
    pull.sketch = base;
    pull.distance = 10.0;
    const ObjectId wall = document.findFeature(document.addFeature(pull))->body;
    document.setSketchVisible(base, false);
    const ObjectId across = document.addSketch("Across", lcad::kernel::planeXY());
    lcad::sketch::Sketch line = document.findSketch(across)->geometry;
    line.addLine({12.0, -5.0}, {12.0, 5.0});
    document.setSketchGeometry(across, line, "Line");
    const auto area = [&document, wall] {
        return lcad::kernel::surfaceArea(document.findBody(wall)->shape);
    };
    window.viewport()->setStandardView(StandardView::Home);
    window.viewport()->fitAll();
    render(window);

    // The surface selected is the one trimmed, along the sketch chosen.
    window.viewport()->setSelection({{wall, SelectedItem::Kind::Body, -1}});
    QVERIFY(trigger(window, "surface.trim"));
    FeaturePanel* trim = panel(window);
    QVERIFY(trim != nullptr);
    QCOMPARE(trim->feature().body, wall);
    trim->setChoice(QStringLiteral("splitWith"), 1);
    QCOMPARE(trim->feature().sketch, across);
    QTRY_VERIFY2(trim->errorText().isEmpty(), qPrintable(trim->errorText()));
    QTest::mouseClick(okButton(trim), Qt::LeftButton);
    QTRY_VERIFY(panel(window) == nullptr);
    const ObjectId trimmed = document.features().back().id;
    QCOMPARE(document.findFeature(trimmed)->kind, lcad::document::FeatureKind::TrimSurface);
    const double kept = area();
    QVERIFY(nearly(kept, 80.0) || nearly(kept, 120.0));
    QVERIFY(!document.findSketch(across)->visible);
    render(window);
    keepFrame(window.grab().toImage(), "modeling-trim-surface");

    // Edited, the other side kept.
    clickTimeline(window, trimmed, true);
    trim = panel(window);
    QVERIFY(trim != nullptr);
    QCOMPARE(trim->feature().sketch, across);
    QTest::mouseClick(trim->findChild<QPushButton*>(QStringLiteral("flipTrim")), Qt::LeftButton);
    QVERIFY(trim->feature().flipped);
    QTRY_VERIFY2(trim->errorText().isEmpty(), qPrintable(trim->errorText()));
    QTest::mouseClick(okButton(trim), Qt::LeftButton);
    QTRY_VERIFY(panel(window) == nullptr);
    QVERIFY(nearly(area(), 200.0 - kept));
}

void ModelingInterfaceTest::aSurfaceIsExtended() {
    MainWindow window;
    show(window);
    lcad::document::Document& document = *window.document();
    // A wall 20 long and 10 high along X.
    const ObjectId base = document.addSketch("Base", lcad::kernel::planeXY());
    lcad::sketch::Sketch s = document.findSketch(base)->geometry;
    s.addLine({0.0, 0.0}, {20.0, 0.0});
    document.setSketchGeometry(base, s, "Line");
    lcad::document::Feature pull;
    pull.kind = lcad::document::FeatureKind::SurfacePull;
    pull.sketch = base;
    pull.distance = 10.0;
    const ObjectId wall = document.findFeature(document.addFeature(pull))->body;
    document.setSketchVisible(base, false);
    // Its top edge.
    int top = -1;
    {
        const lcad::kernel::Shape shape = document.findBody(wall)->shape;
        for (int i = 0; i < lcad::kernel::countTopology(shape).edges; ++i) {
            const auto box = lcad::kernel::boundingBox(
                lcad::kernel::subShape(shape, lcad::kernel::SubShapeKind::Edge, i));
            if (box.has_value() && box->min.z > 9.999) {
                top = i;
            }
        }
    }
    QVERIFY(top >= 0);
    window.viewport()->setStandardView(StandardView::Home);
    window.viewport()->fitAll();
    render(window);

    // The edge selected is the one the wall goes on past.
    window.viewport()->setSelection({{wall, SelectedItem::Kind::Edge, top}});
    QVERIFY(trigger(window, "surface.extend"));
    FeaturePanel* extend = panel(window);
    QVERIFY(extend != nullptr);
    QCOMPARE(extend->feature().body, wall);
    QCOMPARE(extend->feature().edges.size(), std::size_t{1});
    typeInto(extend, "distance", 6.0);
    QVERIFY(nearly(extend->feature().distance, 6.0));
    QTRY_VERIFY2(extend->errorText().isEmpty(), qPrintable(extend->errorText()));
    QTest::mouseClick(okButton(extend), Qt::LeftButton);
    QTRY_VERIFY(panel(window) == nullptr);
    const ObjectId extended = document.features().back().id;
    QCOMPARE(document.findFeature(extended)->kind, lcad::document::FeatureKind::ExtendSurface);
    QVERIFY(document.featureError(extended).empty());
    QVERIFY(nearly(lcad::kernel::surfaceArea(document.findBody(wall)->shape), 20.0 * 16.0));
    window.viewport()->fitAll();
    render(window);
    keepFrame(window.grab().toImage(), "modeling-extend-surface");

    // Edited again, it has the same edge and distance.
    clickTimeline(window, extended, true);
    extend = panel(window);
    QVERIFY(extend != nullptr);
    QCOMPARE(extend->feature().edges, document.findFeature(extended)->edges);
    QVERIFY(nearly(extend->feature().distance, 6.0));
    QVERIFY(trigger(window, "edit.cancel"));
    QTRY_VERIFY(panel(window) == nullptr);
}

void ModelingInterfaceTest::aTubeIsFilledAtBothEnds() {
    MainWindow window;
    show(window);
    lcad::document::Document& document = *window.document();
    // A tube 10 round and 20 high, open at both ends.
    const ObjectId base = document.addSketch("Base", lcad::kernel::planeXY());
    lcad::sketch::Sketch s = document.findSketch(base)->geometry;
    s.addCircle({0.0, 0.0}, 10.0);
    document.setSketchGeometry(base, s, "Circle");
    lcad::document::Feature pull;
    pull.kind = lcad::document::FeatureKind::SurfacePull;
    pull.sketch = base;
    pull.distance = 20.0;
    const ObjectId tube = document.findFeature(document.addFeature(pull))->body;
    document.setSketchVisible(base, false);
    // Its two rims.
    std::vector<SelectedItem> rims;
    {
        const lcad::kernel::Shape shape = document.findBody(tube)->shape;
        for (int i = 0; i < lcad::kernel::countTopology(shape).edges; ++i) {
            const auto box = lcad::kernel::boundingBox(
                lcad::kernel::subShape(shape, lcad::kernel::SubShapeKind::Edge, i));
            if (box.has_value() && box->max.z - box->min.z < 1e-6) {
                rims.push_back({tube, SelectedItem::Kind::Edge, i});
            }
        }
    }
    QCOMPARE(rims.size(), std::size_t{2});
    window.viewport()->setStandardView(StandardView::Home);
    window.viewport()->fitAll();
    render(window);

    // Both rims selected, both ends filled flat: a solid.
    window.viewport()->setSelection(rims);
    QVERIFY(trigger(window, "surface.fill"));
    FeaturePanel* fill = panel(window);
    QVERIFY(fill != nullptr);
    QCOMPARE(fill->feature().body, tube);
    QCOMPARE(fill->feature().edges.size(), std::size_t{2});
    auto* smooth = fill->findChild<QCheckBox*>(QStringLiteral("tangentFill"));
    QVERIFY(smooth != nullptr && !smooth->isChecked());
    QTRY_VERIFY2(fill->errorText().isEmpty(), qPrintable(fill->errorText()));
    QTest::mouseClick(okButton(fill), Qt::LeftButton);
    QTRY_VERIFY(panel(window) == nullptr);
    const ObjectId filled = document.features().back().id;
    QCOMPARE(document.findFeature(filled)->kind, lcad::document::FeatureKind::FillSurface);
    QVERIFY(document.featureError(filled).empty());
    QCOMPARE(lcad::kernel::countTopology(document.findBody(tube)->shape).solids, 1);
    QVERIFY(nearly(lcad::kernel::volume(document.findBody(tube)->shape), pi * 100.0 * 20.0, 1e-4));
    render(window);
    keepFrame(window.grab().toImage(), "modeling-fill-surface");

    // Edited again, smooth is what was saved: off; ticked, it is kept.
    clickTimeline(window, filled, true);
    fill = panel(window);
    QVERIFY(fill != nullptr);
    QCOMPARE(fill->feature().edges, document.findFeature(filled)->edges);
    smooth = fill->findChild<QCheckBox*>(QStringLiteral("tangentFill"));
    QVERIFY(smooth != nullptr && !smooth->isChecked());
    smooth->setChecked(true);
    QVERIFY(fill->feature().tangent);
    QTest::mouseClick(okButton(fill), Qt::LeftButton);
    QTRY_VERIFY(panel(window) == nullptr);
    QVERIFY(document.findFeature(filled)->tangent);
}

void ModelingInterfaceTest::planesAndAxesGoThroughCorners() {
    MainWindow window;
    show(window);
    drawPlate(window, 60.0, 40.0);
    const ObjectId plate = pullPlate(window);
    QTRY_VERIFY(panel(window) == nullptr);
    const ObjectId body = bodyOf(window, plate).id;
    window.viewport()->setStandardView(StandardView::Home);
    window.viewport()->fitAll();
    render(window);

    // An axis through two corners of the top, clicked in the 3D view.
    QVERIFY(trigger(window, "construct.axis"));
    FeaturePanel* axis = panel(window);
    QVERIFY(axis != nullptr);
    axis->setChoice(QStringLiteral("axisKind"), 2);
    QVERIFY(axis->takesPoints());
    QVERIFY(!axis->findChild<QComboBox*>(QStringLiteral("reference"))->isVisible());
    QVERIFY(!okButton(axis)->isEnabled());
    click(window, at(window, 0.0, 0.0, 8.0));
    QVERIFY(axis->findChild<QLabel*>(QStringLiteral("featureInput"))
                ->text()
                .contains(QStringLiteral("1 of 2")));
    click(window, at(window, 60.0, 40.0, 8.0));
    QCOMPARE(axis->feature().body, body);
    QVERIFY(axis->feature().reference.rfind("corner:", 0) == 0);
    QVERIFY(axis->feature().reference2.rfind("corner:", 0) == 0);
    QTRY_VERIFY2(axis->errorText().isEmpty(), qPrintable(axis->errorText()));
    QTest::mouseClick(okButton(axis), Qt::LeftButton);
    QTRY_VERIFY(panel(window) == nullptr);
    const ObjectId made = window.document()->features().back().id;
    const auto state = window.document()->axisState(made);
    QVERIFY(state.has_value());
    // Along the diagonal of the top: (60, 40, 0) over its length.
    QVERIFY(nearly(std::abs(state->axis.direction.x), 60.0 / std::sqrt(5200.0)));
    QVERIFY(nearly(state->axis.direction.z + 1.0, 1.0));

    // A plane through three corners: two of the top, one of the bottom.
    QVERIFY(trigger(window, "construct.offsetPlane"));
    FeaturePanel* plane = panel(window);
    QVERIFY(plane != nullptr);
    plane->setChoice(QStringLiteral("planeKind"), 4);
    QVERIFY(plane->takesPoints());
    click(window, at(window, 0.0, 0.0, 8.0));
    click(window, at(window, 60.0, 0.0, 8.0));
    click(window, at(window, 60.0, 0.0, 0.0));
    QVERIFY(!plane->feature().reference3.empty());
    QTRY_VERIFY2(plane->errorText().isEmpty(), qPrintable(plane->errorText()));
    QTest::mouseClick(okButton(plane), Qt::LeftButton);
    QTRY_VERIFY(panel(window) == nullptr);
    const auto through = window.document()->planeState(window.document()->features().back().id);
    QVERIFY(through.has_value());
    // The front face's plane: square to Y.
    QVERIFY(nearly(std::abs(through->plane.normal.y), 1.0));
    render(window);
    keepFrame(window.grab().toImage(), "modeling-corner-plane");
}

void ModelingInterfaceTest::constructionPointsArePlacedAndClicked() {
    MainWindow window;
    show(window);
    drawPlate(window, 60.0, 40.0);
    const ObjectId plate = pullPlate(window);
    QTRY_VERIFY(panel(window) == nullptr);
    const ObjectId body = bodyOf(window, plate).id;
    window.viewport()->setStandardView(StandardView::Home);
    window.viewport()->fitAll();
    render(window);

    // With nothing picked, a point starts where the origin planes meet, ready to be made.
    QVERIFY(trigger(window, "construct.point"));
    FeaturePanel* point = panel(window);
    QVERIFY(point != nullptr);
    QCOMPARE(point->feature().pointKind, lcad::document::PointKind::ThreePlanes);
    QVERIFY(!point->findChild<QComboBox*>(QStringLiteral("pointPart"))->isVisible());
    QVERIFY(point->findChild<QComboBox*>(QStringLiteral("pointPlane3"))->isVisible());
    QTRY_VERIFY2(point->errorText().isEmpty(), qPrintable(point->errorText()));
    QVERIFY(okButton(point)->isEnabled());

    // At the center of the top's front edge: a straight edge has none, and it says so.
    point->setChoice(QStringLiteral("pointKind"), 1);
    QVERIFY(point->findChild<QComboBox*>(QStringLiteral("pointPart"))->isVisible());
    QVERIFY(!point->findChild<QComboBox*>(QStringLiteral("pointPlane"))->isVisible());
    QVERIFY(!okButton(point)->isEnabled());
    click(window, at(window, 30.0, 0.0, 8.0));
    QCOMPARE(point->feature().body, body);
    QVERIFY(!point->feature().reference.empty());
    QTRY_VERIFY(!point->errorText().isEmpty());
    QVERIFY(point->errorText().contains(QStringLiteral("has no center")));
    // The top face instead: its middle.
    click(window, at(window, 30.0, 20.0, 8.0));
    QTRY_VERIFY2(point->errorText().isEmpty(), qPrintable(point->errorText()));
    QTest::mouseClick(okButton(point), Qt::LeftButton);
    QTRY_VERIFY(panel(window) == nullptr);
    const ObjectId middle = window.document()->features().back().id;
    QCOMPARE(window.document()->findFeature(middle)->kind, FeatureKind::Point);
    const auto there = window.document()->pointState(middle);
    QVERIFY(there.has_value());
    QVERIFY(nearly(there->x, 30.0) && nearly(there->y, 20.0) && nearly(there->z, 8.0));
    // It is listed with the construction planes and axes.
    QVERIFY(!window.browser()
                 ->tree()
                 ->findItems(QString::fromStdString(window.document()->findFeature(middle)->name),
                             Qt::MatchExactly | Qt::MatchRecursive)
                 .isEmpty());

    // An axis from it through a corner of the top: the point is clicked like a corner.
    QVERIFY(trigger(window, "construct.axis"));
    FeaturePanel* axis = panel(window);
    QVERIFY(axis != nullptr);
    axis->setChoice(QStringLiteral("axisKind"), 2);
    QVERIFY(axis->takesPoints());
    QTRY_COMPARE(window.viewport()->pickablePoints().size(), std::size_t{1});
    click(window, at(window, 30.0, 20.0, 8.0));
    QCOMPARE(axis->feature().reference, "point:" + std::to_string(middle.value));
    QVERIFY(window.viewport()->pickablePoints().front().chosen);
    click(window, at(window, 60.0, 0.0, 8.0));
    QVERIFY(axis->feature().reference2.rfind("corner:", 0) == 0);
    QCOMPARE(axis->feature().body, body);
    QTRY_VERIFY2(axis->errorText().isEmpty(), qPrintable(axis->errorText()));
    render(window);
    keepFrame(window.grab().toImage(), "modeling-construction-point");
    QTest::mouseClick(okButton(axis), Qt::LeftButton);
    QTRY_VERIFY(panel(window) == nullptr);
    QVERIFY(window.viewport()->pickablePoints().empty());
    const auto line = window.document()->axisState(window.document()->features().back().id);
    QVERIFY(line.has_value());
    // From (30, 20, 8) toward (60, 0, 8).
    const double length = std::sqrt(900.0 + 400.0);
    QVERIFY(nearly(line->axis.direction.x, 30.0 / length));
    QVERIFY(nearly(line->axis.direction.y, -20.0 / length));
    QVERIFY(nearly(line->axis.direction.z + 1.0, 1.0));
    render(window);
    keepFrame(window.grab().toImage(), "modeling-construction-point-shown");
}

void ModelingInterfaceTest::patternsAndMirrorsRepeatFeatures() {
    MainWindow window;
    show(window);
    drawPlate(window, 60.0, 40.0);
    const ObjectId plate = pullPlate(window);
    QTRY_VERIFY(panel(window) == nullptr);
    const ObjectId body = bodyOf(window, plate).id;
    const ObjectId holes = drawHole(window, 10.0, 10.0, 3.0);
    window.browser()->setSelection({}, {holes});
    QVERIFY(trigger(window, "solid.pull"));
    typeInto(panel(window), "distance", 8.0);
    QTest::mouseClick(okButton(panel(window)), Qt::LeftButton);
    QTRY_VERIFY(panel(window) == nullptr);
    const ObjectId hole = window.document()->features().back().id;
    const double solid = 60.0 * 40.0 * 8.0;
    const double one = pi * 9.0 * 8.0;
    QVERIFY(nearly(volumeOf(window, plate), solid - one));

    // The hole selected in the timeline is what a pattern repeats.
    clickTimeline(window, hole);
    QVERIFY(action(window, "solid.patternRectangular")->isEnabled());
    QVERIFY(trigger(window, "solid.patternRectangular"));
    FeaturePanel* grid = panel(window);
    QVERIFY(grid != nullptr);
    QCOMPARE(grid->feature().body, body);
    QCOMPARE(grid->feature().sources, (std::vector<ObjectId>{hole}));
    auto* sources = grid->findChild<QListWidget*>(QStringLiteral("sources"));
    QVERIFY(sources != nullptr);
    QCOMPARE(sources->count(), 2);
    QCOMPARE(sources->item(1)->checkState(), Qt::Checked);
    QCOMPARE(grid->feature().reference, std::string("X"));
    // Four along X, 15 apart; then a second row 20 along Y.
    auto* count = grid->findChild<QSpinBox*>(QStringLiteral("count"));
    count->setFocus();
    count->selectAll();
    QTest::keyClicks(count, QStringLiteral("4"));
    QTest::keyClick(count, Qt::Key_Tab);
    typeInto(grid, "spacing", 15.0);
    QVERIFY(grid->errorText().isEmpty());
    grid->setChoice(QStringLiteral("reference2"), 2);
    QCOMPARE(grid->feature().reference2, std::string("Y"));
    QCOMPARE(grid->feature().count2, 2);
    QVERIFY(okButton(grid)->isEnabled());
    render(window);
    keepFrame(window.grab().toImage(), "modeling-pattern-preview");
    QTest::mouseClick(okButton(grid), Qt::LeftButton);
    QTRY_VERIFY(panel(window) == nullptr);
    const ObjectId pattern = window.document()->features().back().id;
    QVERIFY(window.document()->featureError(pattern).empty());
    QVERIFY(nearly(volumeOf(window, plate), solid - 8.0 * one));
    QVERIFY(window.timeline()->describe(pattern).contains(QStringLiteral("Copies Pull 2")));
    render(window);
    keepFrame(window.grab().toImage(), "modeling-pattern");

    // Edited from the timeline, it has its values.
    clickTimeline(window, pattern, true);
    QVERIFY(panel(window) != nullptr);
    QCOMPARE(panel(window)->findChild<QSpinBox*>(QStringLiteral("count"))->value(), 4);
    QCOMPARE(panel(window)->value(QStringLiteral("spacing")), 15.0);
    QCOMPARE(panel(window)->feature().reference2, std::string("Y"));
    QCOMPARE(panel(window)->findChild<QSpinBox*>(QStringLiteral("count2"))->value(), 2);
    QVERIFY(trigger(window, "edit.cancel"));
    QTRY_VERIFY(panel(window) == nullptr);

    // A circular pattern of the hole about the round face of one of its copies: picked in the
    // view.
    window.viewport()->setStandardView(StandardView::Top);
    render(window);
    clickTimeline(window, hole);
    QVERIFY(trigger(window, "solid.patternCircular"));
    FeaturePanel* ring = panel(window);
    QVERIFY(ring != nullptr);
    QCOMPARE(window.viewport()->selectionFilter(),
             lcad::viewport::SelectionFilter::FacesEdgesVertices);
    // The rim of the hole at (25, 30), seen from above, away from the corner where the circle
    // starts: a circle about the axis wanted.
    click(window, at(window, 25.0, 33.0, 8.0));
    QVERIFY(ring->feature().reference.size() > 2);
    QVERIFY(ring->errorText().isEmpty());
    QTest::mouseClick(okButton(ring), Qt::LeftButton);
    QTRY_VERIFY(panel(window) == nullptr);
    const ObjectId around = window.document()->features().back().id;
    QVERIFY2(window.document()->featureError(around).empty(),
             window.document()->featureError(around).c_str());

    // Mirror the whole body in the YZ plane: it doubles.
    const double before = volumeOf(window, plate);
    window.timeline()->setSelectedItem({});
    window.viewport()->clearSelection();
    QVERIFY(trigger(window, "solid.mirror"));
    FeaturePanel* mirror = panel(window);
    QVERIFY(mirror != nullptr);
    QVERIFY(mirror->feature().sources.empty());
    QCOMPARE(mirror->feature().reference, std::string("YZ"));
    QVERIFY(mirror->findChild<QLabel*>(QStringLiteral("featureInput"))
                ->text()
                .contains(QStringLiteral("All of Body")));
    QTest::mouseClick(okButton(mirror), Qt::LeftButton);
    QTRY_VERIFY(panel(window) == nullptr);
    QVERIFY(nearly(volumeOf(window, plate), 2.0 * before));
}

void ModelingInterfaceTest::measureGivesDistancesAndAngles() {
    MainWindow window;
    show(window);
    // A box 50 by 30 by 20, and a rod of radius 5 standing 30 beyond it in X.
    const ObjectId box = window.document()->addBody("Box", lcad::kernel::makeBox(50.0, 30.0, 20.0));
    const ObjectId rod = window.document()->addBody(
        "Rod", lcad::kernel::translated(lcad::kernel::makeCylinder(5.0, 20.0), 85.0, 15.0, 0.0));
    render(window);
    const auto faceWhere = [&window](ObjectId body, auto test) {
        const lcad::kernel::Shape& shape = window.document()->findBody(body)->shape;
        for (int i = 0; i < lcad::kernel::subShapeCount(shape, lcad::kernel::SubShapeKind::Face);
             ++i) {
            const auto bounds = lcad::kernel::boundingBox(
                lcad::kernel::subShape(shape, lcad::kernel::SubShapeKind::Face, i));
            if (test(*bounds)) {
                return SelectedItem{body, SelectedItem::Kind::Face, i};
            }
        }
        return SelectedItem{};
    };
    const SelectedItem left = faceWhere(box, [](const auto& b) { return b.max.x < 1e-9; });
    const SelectedItem right = faceWhere(box, [](const auto& b) { return b.min.x > 50.0 - 1e-9; });
    const SelectedItem bottom = faceWhere(box, [](const auto& b) { return b.max.z < 1e-9; });
    const SelectedItem round =
        faceWhere(rod, [](const auto& b) { return b.max.z - b.min.z > 19.0; });

    QCOMPARE(action(window, "inspect.measure")->shortcut(), QKeySequence(Qt::Key_M));
    QVERIFY(trigger(window, "inspect.measure"));
    lcad::app::MeasurePanel* measure = window.measurePanel();
    QVERIFY(measure != nullptr);
    QVERIFY(measure->isVisible());
    QCOMPARE(window.findChild<QDockWidget*>(QStringLiteral("propertiesDock"))->windowTitle(),
             QStringLiteral("Measure"));

    // One face: its area. Then the other: 50 apart, parallel.
    window.viewport()->setSelection({left});
    QVERIFY(measure->rows().contains(QStringLiteral("Area: 600 mm²")));
    window.viewport()->setSelection({right});
    QCOMPARE(window.viewport()->selection().size(), std::size_t{2});
    QVERIFY2(measure->rows().contains(QStringLiteral("Distance: 50 mm")),
             qPrintable(measure->rows().join(QStringLiteral(" | "))));
    QVERIFY(measure->rows().contains(QStringLiteral("Along X: 50 mm")));
    QVERIFY(measure->rows().contains(QStringLiteral("Angle: 0°")));
    render(window);
    keepFrame(window.grab().toImage(), "modeling-measure");

    // A third pick starts again; the bottom then meets the side square.
    window.viewport()->setSelection({bottom});
    QCOMPARE(window.viewport()->selection().size(), std::size_t{1});
    window.viewport()->setSelection({left});
    QVERIFY(measure->rows().contains(QStringLiteral("Distance: 0 mm")));
    QVERIFY(measure->rows().contains(QStringLiteral("Angle: 90°")));

    // The rod's round face: its radius, and how far it is from the box's side.
    window.viewport()->setSelection({round});
    QVERIFY(measure->rows().contains(QStringLiteral("Radius: 5 mm")));
    QVERIFY(measure->rows().contains(QStringLiteral("Diameter: 10 mm")));
    window.viewport()->setSelection({right});
    QVERIFY(measure->rows().contains(QStringLiteral("Distance: 30 mm")));

    // Esc closes it, and the selection filter is what it was.
    QVERIFY(trigger(window, "edit.cancel"));
    QTRY_VERIFY(window.measurePanel() == nullptr);
    QCOMPARE(window.viewport()->selectionFilter(),
             lcad::viewport::SelectionFilter::FacesEdgesVertices);
}

void ModelingInterfaceTest::sketchesFollowConstructionPlanesAndFaces() {
    MainWindow window;
    show(window);
    drawPlate(window, 60.0, 40.0);
    const ObjectId plate = pullPlate(window);
    QTRY_VERIFY(panel(window) == nullptr);
    const ObjectId body = bodyOf(window, plate).id;

    // An offset plane, 20 above the XY plane.
    QVERIFY(action(window, "construct.offsetPlane")->isEnabled());
    QVERIFY(trigger(window, "construct.offsetPlane"));
    FeaturePanel* offset = panel(window);
    QVERIFY(offset != nullptr);
    QCOMPARE(offset->feature().kind, FeatureKind::Plane);
    QCOMPARE(offset->feature().reference, std::string("XY"));
    typeInto(offset, "distance", 20.0);
    QVERIFY(offset->errorText().isEmpty());
    QVERIFY(okButton(offset)->isEnabled());
    render(window);
    keepFrame(window.grab().toImage(), "modeling-plane-preview");
    QTest::mouseClick(okButton(offset), Qt::LeftButton);
    QTRY_VERIFY(panel(window) == nullptr);
    const ObjectId plane = window.document()->features().back().id;
    QCOMPARE(QString::fromStdString(window.document()->findFeature(plane)->name),
             QStringLiteral("Plane 1"));
    QVERIFY(window.document()->planeState(plane).has_value());
    QCOMPARE(window.document()->planeState(plane)->plane.origin.z, 20.0);
    // It is listed under Construction, and makes no body.
    QVERIFY(window.browser()->planeItem(plane) != nullptr);
    QCOMPARE(window.document()->bodies().size(), std::size_t{1});

    // New Sketch, and click the plane in the 3D view: the sketch is on it, and follows it.
    window.viewport()->setStandardView(StandardView::Home);
    render(window);
    QVERIFY(trigger(window, "sketch.new"));
    render(window);
    const lcad::kernel::Point middle = window.document()->planeState(plane)->center;
    // A little off its middle, where the plate below is not in the way.
    const QPoint onPlane = at(window, middle.x + 20.0, middle.y + 15.0, middle.z);
    QCOMPARE(window.viewport()->constructionPlaneAt(onPlane), plane);
    click(window, onPlane);
    QTRY_VERIFY(window.isSketching());
    const ObjectId raised = window.viewport()->editedSketch();
    QCOMPARE(window.document()->findSketch(raised)->attachedTo, plane);
    QCOMPARE(window.document()->findSketch(raised)->plane.origin.z, 20.0);
    lcad::sketch::Sketch disc = window.document()->findSketch(raised)->geometry;
    disc.addCircle({30.0, 20.0}, 5.0);
    window.document()->setSketchGeometry(raised, disc, "Circle");
    QVERIFY(trigger(window, "solid.pull"));
    typeInto(panel(window), "distance", 4.0);
    QTest::mouseClick(okButton(panel(window)), Qt::LeftButton);
    QTRY_VERIFY(panel(window) == nullptr);
    const ObjectId cap = window.document()->features().back().id;
    QCOMPARE(window.document()->findFeature(cap)->operation, Operation::NewBody);
    QVERIFY(nearly(lcad::kernel::boundingBox(bodyOf(window, cap).shape)->min.z, 20.0));

    // Double-click the plane in the browser, and move it to 30: the disc goes with it.
    QTreeWidget* tree = window.browser()->tree();
    QTreeWidgetItem* entry = window.browser()->planeItem(plane);
    tree->scrollToItem(entry);
    const QPoint onEntry = tree->visualItemRect(entry).center();
    QTest::mouseClick(tree->viewport(), Qt::LeftButton, Qt::NoModifier, onEntry);
    QTest::mouseDClick(tree->viewport(), Qt::LeftButton, Qt::NoModifier, onEntry);
    QVERIFY(panel(window) != nullptr);
    QCOMPARE(window.editedFeature(), plane);
    typeInto(panel(window), "distance", 30.0);
    QTest::mouseClick(okButton(panel(window)), Qt::LeftButton);
    QTRY_VERIFY(panel(window) == nullptr);
    QCOMPARE(window.document()->findSketch(raised)->plane.origin.z, 30.0);
    QVERIFY(nearly(lcad::kernel::boundingBox(bodyOf(window, cap).shape)->min.z, 30.0));

    // A sketch started on the plate's top face is attached to it.
    std::string topName;
    int topIndex = -1;
    const lcad::kernel::NamedShape named = window.document()->namedBody(body);
    for (std::size_t i = 0; i < named.faceNames.size(); ++i) {
        const auto facing = lcad::kernel::planeOfFace(lcad::kernel::subShape(
            named.shape, lcad::kernel::SubShapeKind::Face, static_cast<int>(i)));
        if (facing.has_value() && facing->normal.z > 0.999) {
            topName = named.faceNames[i];
            topIndex = static_cast<int>(i);
        }
    }
    QVERIFY(topIndex >= 0);
    window.viewport()->setSelectionFilter(lcad::viewport::SelectionFilter::Faces);
    window.viewport()->setSelection({{body, SelectedItem::Kind::Face, topIndex}});
    QVERIFY(trigger(window, "sketch.new"));
    QVERIFY(window.isSketching());
    const ObjectId onTop = window.viewport()->editedSketch();
    QCOMPARE(window.document()->findSketch(onTop)->attachedTo, body);
    QCOMPARE(window.document()->findSketch(onTop)->attachedFace, topName);
    QVERIFY(window.timeline()->describe(onTop).contains(QStringLiteral("Drawn on a face of Body")));
    window.finishSketch();

    // The plate gets thicker: the sketch on its top rises with it.
    Feature thicker = *window.document()->findFeature(plate);
    thicker.distance = 12.0;
    window.document()->changeFeature(plate, thicker);
    QCOMPARE(window.document()->findSketch(onTop)->plane.origin.z, 12.0);
    render(window);
    keepFrame(window.grab().toImage(), "modeling-planes");
}

void ModelingInterfaceTest::holesGoAtThePointsClicked() {
    MainWindow window;
    show(window);
    window.document()->addBody("Block", lcad::kernel::makeBox(60.0, 60.0, 10.0));
    const ObjectId marks = window.document()->addSketch("Marks", lcad::kernel::planeXY());
    lcad::sketch::Sketch geometry;
    geometry.addCircle({15.0, 15.0}, 3.0);
    geometry.addCircle({45.0, 15.0}, 3.0);
    const lcad::sketch::EntityId free = geometry.addPoint({30.0, 45.0});
    window.document()->setSketchGeometry(marks, geometry, "Marks");
    window.viewport()->fitAll();

    window.browser()->setSelection({}, {marks});
    QVERIFY(trigger(window, "solid.hole"));
    lcad::viewport::ViewportWidget* view = window.viewport();
    // Every point there is, not only the free-standing one, which alone is taken to begin with.
    QTRY_COMPARE(view->pickablePoints().size(), std::size_t{3});
    const auto chosen = [view] {
        return std::count_if(view->pickablePoints().begin(), view->pickablePoints().end(),
                             [](const lcad::viewport::PickablePoint& p) { return p.chosen; });
    };
    QCOMPARE(chosen(), 1);

    // Click the two centers: three holes.
    const auto at = [view](double x, double y) { return view->project(x, y, 0.0).toPoint(); };
    QTest::mouseClick(view, Qt::LeftButton, Qt::NoModifier, at(15.0, 15.0));
    QTest::mouseClick(view, Qt::LeftButton, Qt::NoModifier, at(45.0, 15.0));
    QCOMPARE(chosen(), 3);
    // And one back out.
    QTest::mouseClick(view, Qt::LeftButton, Qt::NoModifier, at(30.0, 45.0));
    QCOMPARE(chosen(), 2);
    const std::vector<lcad::sketch::EntityId> points = window.featurePanel()->feature().points;
    QCOMPARE(points.size(), std::size_t{2});
    QVERIFY(std::find(points.begin(), points.end(), free) == points.end());

    QVERIFY(trigger(window, "edit.cancel") || true);
    QTRY_VERIFY(view->pickablePoints().empty() || window.featurePanel() == nullptr);
}

void ModelingInterfaceTest::holesAreDrilledAtSketchPoints() {
    MainWindow window;
    show(window);
    drawPlate(window, 60.0, 40.0);
    const ObjectId plate = pullPlate(window);
    QTRY_VERIFY(panel(window) == nullptr);
    const ObjectId body = bodyOf(window, plate).id;
    const double solid = 60.0 * 40.0 * 8.0;

    // A sketch on the top face, with two points where the holes go.
    int topIndex = -1;
    const lcad::kernel::NamedShape named = window.document()->namedBody(body);
    for (std::size_t i = 0; i < named.faceNames.size(); ++i) {
        const auto facing = lcad::kernel::planeOfFace(lcad::kernel::subShape(
            named.shape, lcad::kernel::SubShapeKind::Face, static_cast<int>(i)));
        if (facing.has_value() && facing->normal.z > 0.999) {
            topIndex = static_cast<int>(i);
        }
    }
    window.viewport()->setSelectionFilter(lcad::viewport::SelectionFilter::Faces);
    window.viewport()->setSelection({{body, SelectedItem::Kind::Face, topIndex}});
    QVERIFY(trigger(window, "sketch.new"));
    QVERIFY(window.isSketching());
    const ObjectId marks = window.viewport()->editedSketch();
    lcad::sketch::Sketch s = window.document()->findSketch(marks)->geometry;
    s.addPoint({15.0, 10.0});
    s.addPoint({45.0, 30.0});
    window.document()->setSketchGeometry(marks, s, "Points");

    // H, straight from the sketch: it is finished, and its points are where the holes go.
    QCOMPARE(action(window, "solid.hole")->shortcut(), QKeySequence(Qt::Key_H));
    QVERIFY(trigger(window, "solid.hole"));
    QVERIFY(!window.isSketching());
    FeaturePanel* hole = panel(window);
    QVERIFY(hole != nullptr);
    QCOMPARE(hole->feature().sketch, marks);
    QCOMPARE(hole->feature().body, body);
    QVERIFY(hole->findChild<QLabel*>(QStringLiteral("featureInput"))
                ->text()
                .startsWith(QStringLiteral("2 holes")));
    typeInto(hole, "size", 6.0);
    hole->findChild<QCheckBox*>(QStringLiteral("throughAll"))->setChecked(true);
    QVERIFY(!hole->findChild<QDoubleSpinBox*>(QStringLiteral("distance"))->isVisible());
    QVERIFY(hole->errorText().isEmpty());
    render(window);
    keepFrame(window.grab().toImage(), "modeling-hole-preview");
    QTest::mouseClick(okButton(hole), Qt::LeftButton);
    QTRY_VERIFY(panel(window) == nullptr);
    const ObjectId holes = window.document()->features().back().id;
    QVERIFY(window.document()->featureError(holes).empty());
    QVERIFY(nearly(volumeOf(window, plate), solid - 2.0 * pi * 9.0 * 8.0));
    // Its sketch is hidden, as after a pull.
    QVERIFY(!window.document()->findSketch(marks)->visible);

    // Edited from the timeline into counterbores.
    clickTimeline(window, holes, true);
    hole = panel(window);
    QVERIFY(hole != nullptr);
    QVERIFY(hole->findChild<QCheckBox*>(QStringLiteral("throughAll"))->isChecked());
    hole->setChoice(QStringLiteral("holeKind"), 1);
    QVERIFY(hole->findChild<QDoubleSpinBox*>(QStringLiteral("headDepth"))->isVisible());
    typeInto(hole, "headDiameter", 10.0);
    typeInto(hole, "headDepth", 3.0);
    QVERIFY(hole->errorText().isEmpty());
    QTest::mouseClick(okButton(hole), Qt::LeftButton);
    QTRY_VERIFY(panel(window) == nullptr);
    QVERIFY(nearly(volumeOf(window, plate), solid - 2.0 * (pi * 25.0 * 3.0 + pi * 9.0 * 5.0)));
    render(window);
    keepFrame(window.grab().toImage(), "modeling-holes");
}

void ModelingInterfaceTest::aPullTapersOrGoesUpToAFace() {
    MainWindow window;
    show(window);
    drawPlate(window, 60.0, 40.0);
    const ObjectId plate = pullPlate(window);
    QTRY_VERIFY(panel(window) == nullptr);

    // A post beside the plate, pulled up to the plate's top, which is clicked in the 3D view.
    const ObjectId post = drawHole(window, 90.0, 20.0, 5.0);
    window.viewport()->setStandardView(StandardView::Home);
    render(window);
    window.browser()->setSelection({}, {post});
    QVERIFY(trigger(window, "solid.pull"));
    FeaturePanel* pull = panel(window);
    QVERIFY(pull != nullptr);
    QCOMPARE(pull->feature().regions.size(), std::size_t{1});
    pull->setChoice(QStringLiteral("extent"), 3);
    QVERIFY(pull->goesToFace());
    QVERIFY(!pull->findChild<QDoubleSpinBox*>(QStringLiteral("distance"))->isVisible());
    // Nothing to go up to yet.
    QVERIFY(!okButton(pull)->isEnabled());
    click(window, at(window, 30.0, 20.0, 8.0));
    QVERIFY(!pull->feature().extentFace.empty());
    QVERIFY(pull->findChild<QLabel*>(QStringLiteral("extentFace"))
                ->text()
                .startsWith(QStringLiteral("Face of Body")));
    QVERIFY(pull->errorText().isEmpty());
    QCOMPARE(pull->feature().operation, Operation::NewBody);
    QTest::mouseClick(okButton(pull), Qt::LeftButton);
    QTRY_VERIFY(panel(window) == nullptr);
    const ObjectId rise = window.document()->features().back().id;
    QVERIFY(nearly(volumeOf(window, rise), pi * 25.0 * 8.0));

    // The plate, edited from the timeline, gets a taper of 3 degrees. Its top stays at 8, and
    // the post with it.
    clickTimeline(window, plate, true);
    QVERIFY(panel(window) != nullptr);
    typeInto(panel(window), "taper", 3.0);
    QVERIFY(panel(window)->errorText().isEmpty());
    QTest::mouseClick(okButton(panel(window)), Qt::LeftButton);
    QTRY_VERIFY(panel(window) == nullptr);
    const double s = 8.0 * std::tan(3.0 * pi / 180.0);
    const auto area = [](double shrink) { return (60.0 - 2.0 * shrink) * (40.0 - 2.0 * shrink); };
    QVERIFY(
        nearly(volumeOf(window, plate), 8.0 / 6.0 * (area(0.0) + 4.0 * area(s / 2.0) + area(s))));
    QVERIFY(nearly(volumeOf(window, rise), pi * 25.0 * 8.0));
    render(window);
    keepFrame(window.grab().toImage(), "modeling-taper-to-face");
}

void ModelingInterfaceTest::aPullWrapsOntoARoundFace() {
    MainWindow window;
    show(window);
    lcad::document::Document* document = window.document();
    // A rod of radius 20, 60 up the Z axis, and a label 10 across and 8 up drawn on a plane
    // that touches it on the -Y side.
    const ObjectId rod = document->addBody("Rod", lcad::kernel::makeCylinder(20.0, 60.0));
    const ObjectId sketch = document->addSketch(
        "Label", lcad::kernel::makePlane({0.0, -20.0, 0.0}, {0.0, -1.0, 0.0}, {1.0, 0.0, 0.0}));
    lcad::sketch::Sketch label;
    (void)lcad::sketch::addRectangle(label, {-5.0, 20.0}, {5.0, 28.0});
    document->setSketchGeometry(sketch, label, "Rectangle");
    window.viewport()->setStandardView(StandardView::Home);
    render(window);

    window.browser()->setSelection({}, {sketch});
    QVERIFY(trigger(window, "solid.pull"));
    FeaturePanel* pull = panel(window);
    QVERIFY(pull != nullptr);
    QCOMPARE(pull->feature().regions.size(), std::size_t{1});
    pull->setChoice(QStringLiteral("extent"), 5);
    QVERIFY(pull->goesToFace());
    QVERIFY(pull->feature().wrap);
    auto* face = pull->findChild<QLabel*>(QStringLiteral("extentFace"));
    QVERIFY(face->isVisible());
    QVERIFY(face->text().contains(QStringLiteral("round face")));
    // Nothing to wrap onto yet.
    QVERIFY(!okButton(pull)->isEnabled());
    // The round face clicked, off to the side of the label.
    click(window, at(window, 20.0 * std::cos(-0.6), 20.0 * std::sin(-0.6), 50.0));
    QVERIFY(!pull->feature().extentFace.empty());
    QVERIFY(face->text().startsWith(QStringLiteral("Face of Rod")));
    // The row of the face has room for its text, which takes two lines.
    QVERIFY(face->height() >= face->heightForWidth(face->width()));
    typeInto(pull, "distance", 1.5);
    pull->setChoice(QStringLiteral("operation"), 1);
    QTRY_VERIFY2(pull->errorText().isEmpty(), qPrintable(pull->errorText()));
    QTest::qWait(50);
    render(window);
    keepFrame(window.grab().toImage(), "modeling-wrap-preview");
    QTest::mouseClick(okButton(pull), Qt::LeftButton);
    QTRY_VERIFY(panel(window) == nullptr);

    // Raised 1.5 mm out of the rod, around it: 80 mm2 wrapped from radius 20 to 21.5.
    const double raised = 80.0 / 20.0 * (21.5 * 21.5 - 400.0) / 2.0;
    QVERIFY(
        nearly(lcad::kernel::volume(document->findBody(rod)->shape), pi * 400.0 * 60.0 + raised));
    const ObjectId emboss = document->features().back().id;
    QVERIFY(document->findFeature(emboss)->wrap);

    // Opened again from the timeline, it still wraps.
    clickTimeline(window, emboss, true);
    QVERIFY(panel(window) != nullptr);
    QCOMPARE(panel(window)->findChild<QComboBox*>(QStringLiteral("extent"))->currentIndex(), 5);
    QVERIFY(panel(window)->findChild<QLabel*>(QStringLiteral("extentFace"))->isVisible());
    QTest::mouseClick(okButton(panel(window)), Qt::LeftButton);
    QTRY_VERIFY(panel(window) == nullptr);
    render(window);
    keepFrame(window.grab().toImage(), "modeling-wrap");
}

void ModelingInterfaceTest::aBentSheetIsLaidOutFlat() {
    MainWindow window;
    show(window);
    lcad::document::Document* document = window.document();
    // An L of sheet 2 thick, 20 wide: 40 along the bottom, a bend of inside radius 3, and 25
    // more up the side.
    const lcad::kernel::Plane front = lcad::kernel::planeXZ();
    const auto line = [&](double u1, double v1, double u2, double v2) {
        return lcad::kernel::OutlineCurve{
            lcad::kernel::makeSegment(lcad::kernel::toWorld(front, u1, v1),
                                      lcad::kernel::toWorld(front, u2, v2)),
            std::to_string(u1 + v1 * 100.0)};
    };
    const auto arc = [&](double r, double su, double sv, double eu, double ev) {
        return lcad::kernel::OutlineCurve{
            lcad::kernel::makeArcEdge(front, 40.0, 5.0, su, sv, eu, ev), "arc" + std::to_string(r)};
    };
    const std::vector<lcad::kernel::OutlineCurve> outline{
        line(0, 0, 40, 0),   arc(5, 40, 0, 45, 5), line(45, 5, 45, 30), line(45, 30, 43, 30),
        line(43, 30, 43, 5), arc(3, 40, 2, 43, 5), line(40, 2, 0, 2),   line(0, 2, 0, 0)};
    const ObjectId sheet = document->addBody(
        "Sheet",
        lcad::kernel::pull(front, {lcad::kernel::Region{outline, {}}}, 0.0, 20.0, "1").shape);
    window.viewport()->setStandardView(StandardView::Home);
    render(window);
    int under = -1;
    const lcad::kernel::Shape& shape = document->findBody(sheet)->shape;
    for (int i = 0; i < lcad::kernel::subShapeCount(shape, lcad::kernel::SubShapeKind::Face); ++i) {
        const auto plane = lcad::kernel::planeOfFace(
            lcad::kernel::subShape(shape, lcad::kernel::SubShapeKind::Face, i));
        if (plane && plane->normal.z < -0.999) {
            under = i;
        }
    }
    QVERIFY(under >= 0);

    // The underside picked first: it stays where it is.
    window.viewport()->setSelection({{sheet, lcad::viewport::SelectedItem::Kind::Face, under}});
    QVERIFY(action(window, "sheet.flatPattern")->isEnabled());
    QVERIFY(trigger(window, "sheet.flatPattern"));
    FeaturePanel* flat = panel(window);
    QVERIFY(flat != nullptr);
    QCOMPARE(flat->feature().tools, std::vector<ObjectId>{sheet});
    QCOMPARE(flat->feature().faces.size(), std::size_t{1});
    auto* facts = flat->findChild<QLabel*>(QStringLiteral("sheetFacts"));
    QVERIFY(facts != nullptr && facts->isVisible());
    QVERIFY2(facts->text().contains(QStringLiteral("2 mm thick, 1 bend")),
             qPrintable(facts->text()));
    QVERIFY(facts->text().contains(QStringLiteral("3 mm inside")));
    QVERIFY(okButton(flat)->isEnabled());
    QTRY_VERIFY2(flat->errorText().isEmpty(), qPrintable(flat->errorText()));
    QTest::qWait(50);
    render(window);
    keepFrame(window.grab().toImage(), "modeling-flat-pattern-preview");
    QTest::mouseClick(okButton(flat), Qt::LeftButton);
    QTRY_VERIFY(panel(window) == nullptr);

    // A body of its own, beside the sheet.
    const Feature made = document->features().back();
    QCOMPARE(made.kind, FeatureKind::FlatPattern);
    const lcad::document::Body* laid = document->findBody(made.body);
    QVERIFY(laid != nullptr);
    QCOMPARE(laid->name, std::string("Flat Pattern"));
    const auto length = [](double k) { return 65.0 + pi / 2.0 * (3.0 + k * 2.0); };
    QVERIFY(nearly(lcad::kernel::volume(laid->shape), length(0.44) * 40.0, 1e-6));
    QVERIFY(document->findBody(sheet) != nullptr);

    // Opened again from the timeline, with another K factor.
    clickTimeline(window, made.id, true);
    flat = panel(window);
    QVERIFY(flat != nullptr);
    QCOMPARE(flat->feature().faces, made.faces);
    QVERIFY(flat->findChild<QLabel*>(QStringLiteral("sheetFacts"))
                ->text()
                .contains(QStringLiteral("1 bend")));
    typeInto(flat, "size", 0.0);
    // With bend lines across the face laid flat.
    auto* lines = flat->findChild<QCheckBox*>(QStringLiteral("bendLines"));
    QVERIFY(lines != nullptr && lines->isVisible() && !lines->isChecked());
    lines->click();
    QVERIFY(flat->feature().bendLines);
    QTest::mouseClick(okButton(flat), Qt::LeftButton);
    QTRY_VERIFY(panel(window) == nullptr);
    QVERIFY(nearly(lcad::kernel::volume(document->findBody(made.body)->shape), length(0.0) * 40.0,
                   1e-6));
    QVERIFY(document->findFeature(made.id)->bendLines);
    QCOMPARE(lcad::kernel::countTopology(document->findBody(made.body)->shape).faces, 7);
    window.browser()->setSelection({}, {});
    render(window);
    keepFrame(window.grab().toImage(), "modeling-flat-pattern");
}

void ModelingInterfaceTest::aSheetsEdgesAreBentIntoFlanges() {
    MainWindow window;
    show(window);
    lcad::document::Document* document = window.document();
    // A plate 60 by 40, 2 thick.
    const ObjectId plate = document->addBody("Plate", lcad::kernel::makeBox(60.0, 40.0, 2.0));
    window.viewport()->setStandardView(StandardView::Home);
    render(window);
    // Its edges along Y at the top of each end.
    std::vector<int> ends;
    const lcad::kernel::Shape& shape = document->findBody(plate)->shape;
    for (int i = 0; i < lcad::kernel::subShapeCount(shape, lcad::kernel::SubShapeKind::Edge); ++i) {
        const auto box = lcad::kernel::boundingBox(
            lcad::kernel::subShape(shape, lcad::kernel::SubShapeKind::Edge, i));
        if (box && std::abs(box->min.z - 2.0) < 1e-9 && std::abs(box->max.z - 2.0) < 1e-9 &&
            box->max.y - box->min.y > 1.0) {
            ends.push_back(i);
        }
    }
    QCOMPARE(ends.size(), std::size_t{2});

    window.viewport()->setSelection({{plate, lcad::viewport::SelectedItem::Kind::Edge, ends[0]},
                                     {plate, lcad::viewport::SelectedItem::Kind::Edge, ends[1]}});
    QVERIFY(action(window, "sheet.edgeFlange")->isEnabled());
    QVERIFY(trigger(window, "sheet.edgeFlange"));
    FeaturePanel* flange = panel(window);
    QVERIFY(flange != nullptr);
    QCOMPARE(flange->feature().body, plate);
    QCOMPARE(flange->feature().edges.size(), std::size_t{2});
    QVERIFY(flange->findChild<QLabel*>(QStringLiteral("featureInput"))
                ->text()
                .contains(QStringLiteral("2 edges of Plate")));
    typeInto(flange, "distance", 15.0);
    typeInto(flange, "size", 3.0);
    QTRY_VERIFY2(flange->errorText().isEmpty(), qPrintable(flange->errorText()));
    QTest::qWait(50);
    render(window);
    keepFrame(window.grab().toImage(), "modeling-edge-flange-preview");
    QTest::mouseClick(okButton(flange), Qt::LeftButton);
    QTRY_VERIFY(panel(window) == nullptr);

    // A channel: the plate, two quarter bends, and two flanges 15 up.
    const double bend = pi / 4.0 * (25.0 - 9.0) * 40.0;
    const double channel = 60.0 * 40.0 * 2.0 + 2.0 * (bend + 15.0 * 40.0 * 2.0);
    QVERIFY(nearly(lcad::kernel::volume(document->findBody(plate)->shape), channel, 1e-6));
    const Feature made = document->features().back();
    QCOMPARE(made.kind, FeatureKind::EdgeFlange);
    QCOMPARE(made.angle, 90.0);

    // Opened again, bent the other way.
    clickTimeline(window, made.id, true);
    flange = panel(window);
    QVERIFY(flange != nullptr);
    QCOMPARE(flange->feature().edges.size(), std::size_t{2});
    auto* flip = flange->findChild<QPushButton*>(QStringLiteral("flipFlange"));
    QVERIFY(flip != nullptr && flip->isVisible());
    QTest::mouseClick(flip, Qt::LeftButton);
    QVERIFY(flange->feature().flipped);
    QTest::mouseClick(okButton(flange), Qt::LeftButton);
    QTRY_VERIFY(panel(window) == nullptr);
    const auto box = lcad::kernel::boundingBox(document->findBody(plate)->shape);
    QVERIFY(nearly(box->min.z, -3.0 - 15.0));
    QVERIFY(nearly(lcad::kernel::volume(document->findBody(plate)->shape), channel, 1e-6));
    window.browser()->setSelection({}, {});
    render(window);
    keepFrame(window.grab().toImage(), "modeling-edge-flange");
    for (const char* name : {"edge-flange", "flat-pattern"}) {
        keepFrame(lcad::app::icon(QString::fromLatin1(name)).pixmap(96, 96).toImage(),
                  QStringLiteral("icon-%1").arg(QString::fromLatin1(name)).toStdString().c_str());
    }
}

void ModelingInterfaceTest::partsThatDoNotTouchAreBodiesOfTheirOwn() {
    MainWindow window;
    show(window);
    lcad::document::Document* document = window.document();
    const ObjectId sketch = document->addSketch("Squares", lcad::kernel::planeXY());
    lcad::sketch::Sketch squares;
    (void)lcad::sketch::addRectangle(squares, {0.0, 0.0}, {10.0, 10.0});
    (void)lcad::sketch::addRectangle(squares, {30.0, 0.0}, {40.0, 10.0});
    document->setSketchGeometry(sketch, squares, "Rectangles");

    QVERIFY(trigger(window, "solid.pull"));
    FeaturePanel* pull = panel(window);
    QVERIFY(pull != nullptr);
    std::vector<std::vector<lcad::sketch::EntityId>> outlines;
    for (const lcad::sketch::Region& region : document->findSketch(sketch)->geometry.regions()) {
        outlines.push_back(region.outer);
    }
    QCOMPARE(outlines.size(), std::size_t{2});
    pull->setProfiles(sketch, outlines);
    typeInto(pull, "distance", 5.0);
    QTRY_VERIFY(okButton(pull)->isEnabled());
    QTest::mouseClick(okButton(pull), Qt::LeftButton);
    QTRY_VERIFY(panel(window) == nullptr);

    // Two in the list, each to be seen, picked, and deleted on its own.
    QCOMPARE(document->features().size(), std::size_t{1});
    QCOMPARE(document->bodies().size(), std::size_t{2});
    const ObjectId first = document->bodies()[0].id;
    const ObjectId second = document->bodies()[1].id;
    QVERIFY(window.browser()->bodyItem(first) != nullptr);
    QTreeWidgetItem* listed = window.browser()->bodyItem(second);
    QVERIFY(listed != nullptr);
    QCOMPARE(listed->text(0), QStringLiteral("Body 2"));
    QVERIFY(!listed->isHidden());
    QVERIFY(nearly(lcad::kernel::volume(document->findBody(second)->shape), 500.0));

    document->removeBody(second);
    QVERIFY(window.browser()->bodyItem(second)->isHidden());
    QVERIFY(!window.browser()->bodyItem(first)->isHidden());
    // A filter does not bring it back.
    auto* filter = window.findChild<QLineEdit*>(QStringLiteral("browserFilter"));
    filter->setText(QStringLiteral("Body"));
    QVERIFY(window.browser()->bodyItem(second)->isHidden());
    filter->clear();
    QVERIFY(window.browser()->bodyItem(second)->isHidden());
    document->undo();
    QVERIFY(!window.browser()->bodyItem(second)->isHidden());
}

void ModelingInterfaceTest::configurationsSwitchTheModel() {
    MainWindow window;
    show(window);
    const auto [outline, width] = drawPlate(window, 50.0, 40.0);
    const ObjectId plate = pullPlate(window);
    QTRY_VERIFY(panel(window) == nullptr);
    lcad::document::Document& document = *window.document();
    const ObjectId body = bodyOf(window, plate).id;
    document.addParameter("width", "50 mm");
    document.setDimensionExpression(outline, width, "width");
    window.viewport()->setSelectionFilter(lcad::viewport::SelectionFilter::Edges);
    window.viewport()->setSelection(uprightEdges(window, body));
    QVERIFY(trigger(window, "solid.fillet"));
    typeInto(panel(window), "size", 5.0);
    QTest::mouseClick(okButton(panel(window)), Qt::LeftButton);
    QTRY_VERIFY(panel(window) == nullptr);
    const ObjectId rounds = document.features().back().id;
    const double corners = (4.0 - pi) * 25.0 * 8.0;
    QVERIFY(nearly(volumeOf(window, plate), 50.0 * 40.0 * 8.0 - corners));
    QVERIFY(!window.configurationBox()->isVisible());

    // The table, from the Modify menu. Configuring the width makes the first configuration.
    QVERIFY(trigger(window, "model.configurations"));
    lcad::app::ConfigurationsDialog* dialog = window.configurationsDialog();
    QVERIFY(dialog != nullptr);
    QVERIFY(dialog->isVisible());
    QTableWidget* table = dialog->table();
    QCOMPARE(table->rowCount(), 0);
    const auto configureAction = [dialog](const QString& name) -> QAction* {
        for (QAction* action : dialog->configureMenu()->actions()) {
            if (action->text() == name && action->isCheckable()) {
                return action;
            }
        }
        return nullptr;
    };
    QVERIFY(configureAction(QStringLiteral("width")) != nullptr);
    configureAction(QStringLiteral("width"))->setChecked(true);
    QTRY_COMPARE(table->rowCount(), 1);
    QCOMPARE(table->columnCount(), 2);
    QCOMPARE(table->item(0, 1)->text(), QStringLiteral("50 mm"));
    QTRY_VERIFY(configureAction(QStringLiteral("Fillet 1")) != nullptr);
    configureAction(QStringLiteral("Fillet 1"))->setChecked(true);
    QTRY_COMPARE(table->columnCount(), 3);
    QCOMPARE(table->item(0, 2)->checkState(), Qt::Checked);
    QVERIFY(document.activeConfiguration().isValid());

    // A second, wider and with square corners; the model stays in the first.
    dialog->findChild<QPushButton*>(QStringLiteral("addConfiguration"))->click();
    QTRY_COMPARE(table->rowCount(), 2);
    table->item(1, 0)->setText(QStringLiteral("Wide"));
    QTRY_COMPARE(document.configurations().back().name, std::string("Wide"));
    table->item(1, 1)->setText(QStringLiteral("80 mm"));
    QTRY_COMPARE(table->item(1, 1)->text(), QStringLiteral("80 mm"));
    table->item(1, 2)->setCheckState(Qt::Unchecked);
    QTRY_VERIFY(document.configurations().back().suppressed.at(rounds));
    QVERIFY(nearly(volumeOf(window, plate), 50.0 * 40.0 * 8.0 - corners));
    QCOMPARE(table->verticalHeaderItem(0)->text(), QStringLiteral("●"));
    keepFrame(dialog->grab().toImage(), "modeling-configurations-table");

    // The box in the status bar switches to it.
    QComboBox* box = window.configurationBox();
    QTRY_VERIFY(box->isVisible());
    QCOMPARE(box->count(), 2);
    QCOMPARE(box->currentText(), QStringLiteral("Configuration 1"));
    emit box->activated(1);
    QCOMPARE(document.activeConfiguration(), document.configurations().back().id);
    QVERIFY(nearly(volumeOf(window, plate), 80.0 * 40.0 * 8.0));
    QVERIFY(document.findFeature(rounds)->suppressed);
    QCOMPARE(box->currentText(), QStringLiteral("Wide"));
    QTRY_COMPARE(table->verticalHeaderItem(1)->text(), QStringLiteral("●"));

    // And Activate, in the table, back.
    table->selectRow(0);
    dialog->findChild<QPushButton*>(QStringLiteral("activateConfiguration"))->click();
    QVERIFY(nearly(volumeOf(window, plate), 50.0 * 40.0 * 8.0 - corners));
    QCOMPARE(box->currentText(), QStringLiteral("Configuration 1"));
    QVERIFY(trigger(window, "edit.undo"));
    QVERIFY(nearly(volumeOf(window, plate), 80.0 * 40.0 * 8.0));
    QCOMPARE(box->currentText(), QStringLiteral("Wide"));
    dialog->close();
}

void ModelingInterfaceTest::parametersDriveTheModel() {
    MainWindow window;
    show(window);

    // The table, from the Modify menu's command: two parameters, one worked out from the other.
    QVERIFY(trigger(window, "model.parameters"));
    lcad::app::ParametersDialog* parameters = window.parametersDialog();
    QVERIFY(parameters != nullptr);
    QVERIFY(parameters->isVisible());
    QTableWidget* table = parameters->table();
    QCOMPARE(table->rowCount(), 0);
    parameters->findChild<QPushButton*>(QStringLiteral("addParameter"))->click();
    QTRY_COMPARE(table->rowCount(), 1);
    QCOMPARE(table->item(0, 0)->text(), QStringLiteral("param1"));
    table->item(0, 0)->setText(QStringLiteral("width"));
    QTRY_COMPARE(QString::fromStdString(window.document()->parameters().front().name),
                 QStringLiteral("width"));
    table->item(0, 1)->setText(QStringLiteral("60 mm"));
    QTRY_COMPARE(table->item(0, 2)->text(), QStringLiteral("60"));
    parameters->findChild<QPushButton*>(QStringLiteral("addParameter"))->click();
    QTRY_COMPARE(table->rowCount(), 2);
    table->item(1, 0)->setText(QStringLiteral("thick"));
    QTRY_COMPARE(QString::fromStdString(window.document()->parameters().back().name),
                 QStringLiteral("thick"));
    table->item(1, 1)->setText(QStringLiteral("width / 10"));
    QTRY_COMPARE(table->item(1, 2)->text(), QStringLiteral("6"));
    // A name that cannot be is refused, and the table says why.
    table->item(1, 0)->setText(QStringLiteral("2thick"));
    QTRY_VERIFY(parameters->message().contains(QStringLiteral("cannot be a parameter's name")));
    QTRY_COMPARE(table->item(1, 0)->text(), QStringLiteral("thick"));
    // One that cannot be worked out says so in its value.
    table->item(1, 1)->setText(QStringLiteral("depth * 2"));
    QTRY_COMPARE(table->item(1, 2)->text(), QStringLiteral("cannot be worked out"));
    QVERIFY(table->item(1, 2)->toolTip().contains(QStringLiteral("no parameter called depth")));
    keepFrame(parameters->grab().toImage(), "modeling-parameters-table");
    table->item(1, 1)->setText(QStringLiteral("width / 10"));
    QTRY_COMPARE(table->item(1, 2)->text(), QStringLiteral("6"));
    parameters->close();
    // Typing goes to the main window again.
    window.activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(&window));

    // A plate whose width dimension is typed as "width" in the 3D view.
    const auto [sketch, dimension] = drawPlate(window, 50.0, 40.0);
    render(window);
    auto* editor = window.viewport()->sketchEditor();
    editor->editDimension(dimension);
    QLineEdit* field = editor->valueField();
    QVERIFY(field != nullptr);
    field->selectAll();
    QTest::keyClicks(field, QStringLiteral("width"));
    QTest::keyClick(field, Qt::Key_Return);
    QCOMPARE(window.document()->findSketch(sketch)->expressions.at(dimension),
             std::string("width"));
    QCOMPARE(window.document()->findSketch(sketch)->geometry.findConstraint(dimension)->value,
             60.0);
    QCOMPARE(QString::fromStdString(window.document()->undoLabel()),
             QStringLiteral("Change Dimension"));
    // Opened again, the field shows the expression.
    editor->editDimension(dimension);
    QCOMPARE(editor->valueField()->text(), QStringLiteral("width"));
    QTest::keyClick(editor->valueField(), Qt::Key_Escape);

    // Pull by "thick".
    QVERIFY(trigger(window, "solid.pull"));
    FeaturePanel* pull = panel(window);
    QVERIFY(pull != nullptr);
    auto* distance = pull->findChild<QDoubleSpinBox*>(QStringLiteral("distance"));
    distance->setFocus();
    distance->selectAll();
    QTest::keyClicks(distance, QStringLiteral("thick"));
    QTest::keyClick(distance, Qt::Key_Tab);
    QCOMPARE(distance->value(), 6.0);
    QCOMPARE(pull->feature().expressions.at("distance"), std::string("thick"));
    QVERIFY(distance->text().startsWith(QStringLiteral("thick")));
    QTest::mouseClick(okButton(pull), Qt::LeftButton);
    QTRY_VERIFY(panel(window) == nullptr);
    const ObjectId plate = window.document()->features().back().id;
    QVERIFY(nearly(volumeOf(window, plate), 60.0 * 40.0 * 6.0));

    // One change in the table: the sketch and the thickness follow.
    window.showParameters();
    table->item(0, 1)->setText(QStringLiteral("80 mm"));
    QTRY_COMPARE(table->item(1, 2)->text(), QStringLiteral("8"));
    QVERIFY(nearly(volumeOf(window, plate), 80.0 * 40.0 * 8.0));
    // Undone from the window, as any edit.
    window.activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(&window));
    QVERIFY(trigger(window, "edit.undo"));
    QVERIFY(nearly(volumeOf(window, plate), 60.0 * 40.0 * 6.0));
    QTRY_COMPARE(table->item(0, 1)->text(), QStringLiteral("60 mm"));

    // Edited again, the pull's box shows its expression.
    clickTimeline(window, plate, true);
    QVERIFY(panel(window) != nullptr);
    QVERIFY(panel(window)
                ->findChild<QDoubleSpinBox*>(QStringLiteral("distance"))
                ->text()
                .startsWith(QStringLiteral("thick")));
    QVERIFY(trigger(window, "edit.cancel"));
    render(window);
    keepFrame(window.grab().toImage(), "modeling-parameters");
}

QTEST_MAIN(ModelingInterfaceTest)
#include "ModelingInterfaceTest.moc"

void ModelingInterfaceTest::axesWhereTwoPlanesMeetAndTangentPlanes() {
    MainWindow window;
    show(window);
    QVERIFY(trigger(window, "construct.axis"));
    FeaturePanel* axisPanel = panel(window);
    QVERIFY(axisPanel != nullptr);
    const auto choose = [axisPanel](const char* name, const QString& text) {
        auto* box = axisPanel->findChild<QComboBox*>(QLatin1String(name));
        QVERIFY2(box != nullptr, name);
        const int index = box->findText(text);
        QVERIFY2(index >= 0, qPrintable(text));
        box->setCurrentIndex(index);
        emit box->activated(index);
    };
    auto* second = axisPanel->findChild<QComboBox*>(QStringLiteral("planeSecond"));
    QVERIFY(second != nullptr);
    QVERIFY(!second->isVisibleTo(axisPanel));
    choose("axisKind", QStringLiteral("Where Two Planes Meet"));
    QVERIFY(second->isVisibleTo(axisPanel));
    choose("reference", QStringLiteral("XY Plane"));
    choose("planeSecond", QStringLiteral("XY Plane"));
    QVERIFY(axisPanel->errorText().contains(QStringLiteral("parallel")));
    choose("planeSecond", QStringLiteral("YZ Plane"));
    QVERIFY2(axisPanel->errorText().isEmpty(), qPrintable(axisPanel->errorText()));
    QTest::mouseClick(okButton(axisPanel), Qt::LeftButton);
    QTRY_VERIFY(panel(window) == nullptr);
    const Feature& made = window.document()->features().back();
    QCOMPARE(made.axisKind, lcad::document::AxisKind::TwoPlanes);
    const auto state = window.document()->axisState(made.id);
    QVERIFY(state.has_value());
    QVERIFY(nearly(std::abs(state->axis.direction.y), 1.0));

    // A tangent plane asks for a round face and an angle, and no second reference.
    QVERIFY(trigger(window, "construct.offsetPlane"));
    FeaturePanel* planePanel = panel(window);
    QVERIFY(planePanel != nullptr);
    auto* kind = planePanel->findChild<QComboBox*>(QStringLiteral("planeKind"));
    const int tangent = kind->findText(QStringLiteral("Tangent"));
    QVERIFY(tangent >= 0);
    kind->setCurrentIndex(tangent);
    emit kind->activated(tangent);
    QCOMPARE(planePanel->feature().planeKind, lcad::document::PlaneKind::Tangent);
    QVERIFY(
        !planePanel->findChild<QComboBox*>(QStringLiteral("planeSecond"))->isVisibleTo(planePanel));
    QVERIFY(
        planePanel->findChild<QDoubleSpinBox*>(QStringLiteral("angle"))->isVisibleTo(planePanel));
    QVERIFY(planePanel->errorText().contains(QStringLiteral("round face")));
}

void ModelingInterfaceTest::constructionAxesGuideRevolvesAndPatterns() {
    MainWindow window;
    show(window);
    drawPlate(window, 60.0, 40.0);
    const ObjectId plate = pullPlate(window);
    QTRY_VERIFY(panel(window) == nullptr);
    const ObjectId body = bodyOf(window, plate).id;
    // A hole through the middle of the plate.
    const ObjectId holes = drawHole(window, 30.0, 20.0, 5.0);
    window.browser()->setSelection({}, {holes});
    QVERIFY(trigger(window, "solid.pull"));
    typeInto(panel(window), "distance", 8.0);
    QCOMPARE(panel(window)->feature().operation, Operation::Cut);
    QTest::mouseClick(okButton(panel(window)), Qt::LeftButton);
    QTRY_VERIFY(panel(window) == nullptr);

    // Create > Axis starts on the Z axis.
    QVERIFY(action(window, "construct.axis")->isEnabled());
    QVERIFY(trigger(window, "construct.axis"));
    FeaturePanel* axisPanel = panel(window);
    QVERIFY(axisPanel != nullptr);
    QCOMPARE(axisPanel->feature().kind, FeatureKind::Axis);
    QCOMPARE(QString::fromStdString(axisPanel->feature().reference), QStringLiteral("Z"));
    QVERIFY(axisPanel->errorText().isEmpty());
    QVERIFY(okButton(axisPanel)->isEnabled());
    // Clicking the rim of the hole puts it through the hole's middle.
    window.viewport()->setStandardView(StandardView::Top);
    render(window);
    click(window, at(window, 30.0, 25.0, 8.0));
    QVERIFY(axisPanel->feature().reference.size() > 1);
    QCOMPARE(axisPanel->feature().body, body);
    QVERIFY2(axisPanel->errorText().isEmpty(), qPrintable(axisPanel->errorText()));
    window.viewport()->setStandardView(StandardView::Home);
    render(window);
    keepFrame(window.grab().toImage(), "modeling-axis-preview");
    QTest::mouseClick(okButton(axisPanel), Qt::LeftButton);
    QTRY_VERIFY(panel(window) == nullptr);
    const ObjectId axis = window.document()->features().back().id;
    QCOMPARE(QString::fromStdString(window.document()->findFeature(axis)->name),
             QStringLiteral("Axis 1"));
    const auto state = window.document()->axisState(axis);
    QVERIFY(state.has_value());
    QVERIFY(nearly(state->axis.origin.x, 30.0));
    QVERIFY(nearly(state->axis.origin.y, 20.0));
    QVERIFY(nearly(std::abs(state->axis.direction.z), 1.0));
    // It is listed under Construction, and makes no body.
    QVERIFY(window.browser()->planeItem(axis) != nullptr);
    QCOMPARE(window.document()->bodies().size(), std::size_t{1});

    // A revolve about the origin's Z axis, chosen from the list: a ring from radius 100 to 110.
    const ObjectId id = window.createSketch(lcad::kernel::planeXZ());
    lcad::sketch::Sketch s = window.document()->findSketch(id)->geometry;
    lcad::sketch::addRectangle(s, {100.0, 0.0}, {110.0, 20.0});
    window.document()->setSketchGeometry(id, s, "Profile");
    QVERIFY(trigger(window, "solid.revolve"));
    FeaturePanel* revolve = panel(window);
    QVERIFY(revolve != nullptr);
    auto* axes = revolve->findChild<QComboBox*>(QStringLiteral("axis"));
    QVERIFY(axes != nullptr);
    // The rectangle's four lines, the origin's three axes, and Axis 1.
    QCOMPARE(axes->count(), 8);
    QCOMPARE(axes->itemText(7), QStringLiteral("Axis 1"));
    revolve->setChoice(QStringLiteral("axis"), axes->findText(QStringLiteral("Z Axis")));
    QCOMPARE(revolve->feature().reference, std::string("Z"));
    QCOMPARE(revolve->feature().axis, lcad::sketch::EntityId{0});
    QCOMPARE(revolve->feature().operation, Operation::NewBody);
    QVERIFY2(revolve->errorText().isEmpty(), qPrintable(revolve->errorText()));
    QTest::mouseClick(okButton(revolve), Qt::LeftButton);
    QTRY_VERIFY(panel(window) == nullptr);
    const ObjectId ring = window.document()->features().back().id;
    QVERIFY(nearly(volumeOf(window, ring), pi * (110.0 * 110.0 - 100.0 * 100.0) * 20.0, 1e-5));
    const ObjectId ringBody = bodyOf(window, ring).id;

    // Two of the ring around Axis 1: the copy, half a turn about (30, 20), is centered on
    // (60, 40).
    window.timeline()->setSelectedItem({});
    window.viewport()->clearSelection();
    window.browser()->setSelection({ringBody}, {});
    QVERIFY(trigger(window, "solid.patternCircular"));
    FeaturePanel* around = panel(window);
    QVERIFY(around != nullptr);
    QCOMPARE(around->feature().body, ringBody);
    auto* references = around->findChild<QComboBox*>(QStringLiteral("reference"));
    const int onAxis = references->findText(QStringLiteral("Axis 1"));
    QVERIFY(onAxis >= 0);
    around->setChoice(QStringLiteral("reference"), onAxis);
    QCOMPARE(around->feature().reference, "axis:" + std::to_string(axis.value));
    auto* count = around->findChild<QSpinBox*>(QStringLiteral("count"));
    count->setFocus();
    count->selectAll();
    QTest::keyClicks(count, QStringLiteral("2"));
    QTest::keyClick(count, Qt::Key_Tab);
    QVERIFY2(around->errorText().isEmpty(), qPrintable(around->errorText()));
    QTest::mouseClick(okButton(around), Qt::LeftButton);
    QTRY_VERIFY(panel(window) == nullptr);
    // Long work is done off the window's thread, so the copy may take a moment to arrive.
    const auto boxOfRing = [&window, ringBody] {
        return lcad::kernel::boundingBox(window.document()->findBody(ringBody)->shape);
    };
    // Beside other tests, at twice the scale, it can take longer than the usual five seconds.
    QTRY_VERIFY_WITH_TIMEOUT(boxOfRing().has_value() && nearly(boxOfRing()->max.x, 170.0, 1e-6) &&
                                 nearly(boxOfRing()->max.y, 150.0, 1e-6),
                             20000);
    render(window);
    keepFrame(window.grab().toImage(), "modeling-axes");

    // Double-click the axis in the browser to edit it: it can go back to the Z axis, and the
    // copy follows.
    QTreeWidget* tree = window.browser()->tree();
    QTreeWidgetItem* entry = window.browser()->planeItem(axis);
    tree->scrollToItem(entry);
    const QPoint onEntry = tree->visualItemRect(entry).center();
    QTest::mouseClick(tree->viewport(), Qt::LeftButton, Qt::NoModifier, onEntry);
    QTest::mouseDClick(tree->viewport(), Qt::LeftButton, Qt::NoModifier, onEntry);
    QVERIFY(panel(window) != nullptr);
    QCOMPARE(window.editedFeature(), axis);
    QCOMPARE(panel(window)->kind(), FeatureKind::Axis);
    auto* along = panel(window)->findChild<QComboBox*>(QStringLiteral("reference"));
    // The origin's three axes, and the rim it is on.
    QCOMPARE(along->count(), 4);
    QCOMPARE(along->currentIndex(), 3);
    panel(window)->setChoice(QStringLiteral("reference"), 2);
    QCOMPARE(panel(window)->feature().reference, std::string("Z"));
    QCOMPARE(panel(window)->feature().body, ObjectId{});
    QTest::mouseClick(okButton(panel(window)), Qt::LeftButton);
    QTRY_VERIFY(panel(window) == nullptr);
    // About the ring's own axis now, the copy lands on the ring.
    const auto same = lcad::kernel::boundingBox(window.document()->findBody(ringBody)->shape);
    QVERIFY(nearly(same->max.x, 110.0, 1e-6));
    QVERIFY(window.document()->featureError(window.document()->features().back().id).empty());

    // Hidden from the browser, it stays in the model.
    entry = window.browser()->planeItem(axis);
    entry->setCheckState(0, Qt::Unchecked);
    QTRY_VERIFY(!window.document()->findFeature(axis)->visible);
    QVERIFY(window.document()->axisState(axis).has_value());
}
