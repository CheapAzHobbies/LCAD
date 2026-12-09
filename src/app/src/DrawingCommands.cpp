// SPDX-License-Identifier: GPL-3.0-or-later

// The workspaces, and the commands of the Drawing workspace.

#include <lcad/app/MainWindow.h>

#include <lcad/app/Commands.h>
#include <lcad/app/DrawingWorkspace.h>
#include <lcad/app/Icons.h>
#include <lcad/app/MachiningWorkspace.h>
#include <lcad/app/Theme.h>
#include <lcad/app/ToolbarCaptions.h>

#include <QComboBox>
#include <QDockWidget>
#include <QFileDialog>
#include <QFileInfo>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QStackedWidget>
#include <QStatusBar>
#include <QToolBar>
#include <QToolButton>

#include <array>
#include <tuple>

namespace lcad::app {

using viewport::SelectedItem;

void MainWindow::setWorkspace(Workspace workspace) {
    if (workspace == m_workspace) {
        return;
    }
    cancelCommand();
    if (isSketching()) {
        finishSketch();
    }
    m_workspace = workspace;
    const bool drawing = workspace == Workspace::Drawing;
    const bool machining = workspace == Workspace::Manufacture;
    m_drawings->setTool(DrawingWorkspace::Tool::Select);
    m_drawings->setShown(drawing);
    m_machining->setShown(machining);
    m_center->setCurrentWidget(drawing ? static_cast<QWidget*>(m_drawings->view()) : m_viewport);
    m_workspaceBox->setCurrentIndex(m_workspaceBox->findData(static_cast<int>(workspace)));
    updateMode();
    showInspector();
    fitInspector();
    fitToolbar();
    m_commands->refresh();
    if (drawing && m_drawings->drawing() == nullptr) {
        // A first look at a document's drawings: there is one to look at, if there is a model.
        if (!document()->bodies().empty()) {
            m_drawings->newDrawing();
        }
    }
    if (machining && m_machining->setup() == nullptr && !document()->bodies().empty()) {
        m_machining->newSetup();
    }
}

std::vector<document::OperationTarget> MainWindow::selectedTargets() const {
    std::vector<document::OperationTarget> targets;
    for (const SelectedItem& item : m_viewport->selection()) {
        if (item.kind == SelectedItem::Kind::Face) {
            const std::string name = nameOf(item);
            if (!name.empty()) {
                targets.push_back({item.body, item.path, name});
            }
        }
    }
    return targets;
}

void MainWindow::defineMachiningCommands() {
    const QString group = tr("Manufacture");
    const auto make = [&group](const char* id, const QString& text, const QString& description,
                               const char* iconName) {
        Command command;
        command.id = QString::fromLatin1(id);
        command.text = text;
        command.group = group;
        command.description = description;
        command.iconName = QString::fromLatin1(iconName);
        return command;
    };
    const auto hasSetup = [this] { return m_machining->setup() != nullptr; };

    Command c = make("manufacture.setup", tr("New &Setup"),
                     tr("Start a setup: the stock, the machine, and where zero is"), "setup");
    c.aliases = {tr("stock"), tr("machine"), tr("cam")};
    c.run = [this](bool) { m_machining->newSetup(); };
    m_commands->add(std::move(c));

    const auto operationCommand = [&](const char* id, const QString& text,
                                      const QString& description, const char* iconName,
                                      document::OperationKind kind) {
        Command command = make(id, text, description, iconName);
        command.run = [this, kind](bool) { m_machining->addOperation(kind, selectedTargets()); };
        return command;
    };
    c = operationCommand("manufacture.face", tr("&Face"), tr("Level the top of the stock"),
                         "operation-face", document::OperationKind::Face);
    c.aliases = {tr("facing"), tr("surface")};
    m_commands->add(std::move(c));
    c = operationCommand("manufacture.pocket", tr("&Pocket"),
                         tr("Clear the area of the floor face selected, around its islands"),
                         "operation-pocket", document::OperationKind::Pocket);
    c.aliases = {tr("clear"), tr("recess")};
    m_commands->add(std::move(c));
    c = operationCommand("manufacture.contour", tr("&Contour"),
                         tr("Cut around the outline of the face selected, down to it"),
                         "operation-contour", document::OperationKind::Contour);
    c.aliases = {tr("profile"), tr("outline"), tr("cut out")};
    m_commands->add(std::move(c));
    c = operationCommand("manufacture.drill", tr("&Drill"),
                         tr("Drill the round holes whose faces are selected"), "operation-drill",
                         document::OperationKind::Drill);
    c.aliases = {tr("hole"), tr("peck")};
    m_commands->add(std::move(c));

    c = make("manufacture.simulate", tr("S&imulate"),
             tr("Run the toolpaths on the stock, and look for what would go wrong"), "animate");
    c.aliases = {tr("verify"), tr("check"), tr("time")};
    c.run = [this](bool) { m_machining->simulate(); };
    c.isEnabled = hasSetup;
    m_commands->add(std::move(c));

    c = make("manufacture.export", tr("Write &G-code…"),
             tr("Write the toolpaths for the machine, once they pass every check"), "export");
    c.aliases = {tr("post"), tr("nc"), tr("gcode"), tr("cnc")};
    c.run = [this](bool) {
        QString error;
        // Before asking for a file name: no use choosing one for what will not be written.
        if (!m_machining->gcode(&error).has_value()) {
            QMessageBox::warning(this, tr("Could not write the G-code"), error);
            return;
        }
        const QString name =
            QString::fromStdString(m_machining->setup()->name) + QStringLiteral(".nc");
        QString path = QFileDialog::getSaveFileName(this, tr("Write G-code"), name,
                                                    tr("G-code files (*.nc *.gcode *.ngc)"));
        if (path.isEmpty()) {
            return;
        }
        if (!m_machining->exportTo(path, &error)) {
            QMessageBox::critical(this, tr("Could not write the G-code"), error);
            return;
        }
        statusBar()->showMessage(tr("Wrote %1").arg(QFileInfo(path).fileName()), 4000);
    };
    c.isEnabled = hasSetup;
    m_commands->add(std::move(c));
}

void MainWindow::createMachiningToolbar() {
    const auto action = [this](const char* id) { return m_commands->action(QLatin1String(id)); };
    QToolBar* toolbar = addToolBar(tr("Manufacture"));
    m_machiningToolbar = toolbar;
    toolbar->setObjectName(QStringLiteral("machiningToolbar"));
    toolbar->setProperty("tools", true);
    toolbar->setMovable(false);
    toolbar->setFloatable(false);
    toolbar->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    toolbar->setContextMenuPolicy(Qt::PreventContextMenu);
    const int iconSize = Theme::instance().tokens().iconSize;
    toolbar->setIconSize(QSize(iconSize, iconSize));
    toolbar->addAction(action("manufacture.setup"));
    toolbar->addSeparator();
    for (const char* id :
         {"manufacture.face", "manufacture.pocket", "manufacture.contour", "manufacture.drill"}) {
        toolbar->addAction(action(id));
    }
    toolbar->addSeparator();
    toolbar->addAction(action("manufacture.simulate"));
    toolbar->addAction(action("manufacture.export"));
    new ToolbarCaptions(toolbar, {tr("Setup"), tr("Operations"), tr("Output")});
    toolbar->hide();
}

QWidget* MainWindow::inspectorPanel() const {
    return m_inspectorStack->currentWidget();
}

void MainWindow::defineDrawingCommands() {
    const QString group = tr("Drawing");
    const auto make = [&group](const char* id, const QString& text, const QString& description,
                               const char* iconName) {
        Command command;
        command.id = QString::fromLatin1(id);
        command.text = text;
        command.group = group;
        command.description = description;
        command.iconName = QString::fromLatin1(iconName);
        return command;
    };
    const auto hasSheet = [this] { return m_drawings->drawing() != nullptr; };

    // What belongs to one workspace cannot be started from another.
    m_commands->setAvailability([this](const QString& id) {
        if (id.startsWith(QStringLiteral("workspace.")) || id.startsWith(QStringLiteral("file.")) ||
            id.startsWith(QStringLiteral("edit.")) || id.startsWith(QStringLiteral("window.")) ||
            id.startsWith(QStringLiteral("help."))) {
            return true;
        }
        const bool sheetCommand = id.startsWith(QStringLiteral("drawing."));
        const bool shopCommand = id.startsWith(QStringLiteral("manufacture."));
        switch (m_workspace) {
        case Workspace::Design:
            return !sheetCommand && !shopCommand;
        case Workspace::Drawing:
            // Dimension is the one command the model and the sheet share.
            return sheetCommand || id == QStringLiteral("sketch.dimension");
        case Workspace::Manufacture:
            // The 3D view is the same one as in Design, and turns and picks the same way.
            return shopCommand || id.startsWith(QStringLiteral("view.")) ||
                   id.startsWith(QStringLiteral("select."));
        }
        return true;
    });

    {
        Command c = make("workspace.design", tr("&Design"), tr("Model parts and assemblies"),
                         "new-component");
        c.aliases = {tr("workspace"), tr("model")};
        c.run = [this](bool) { setWorkspace(Workspace::Design); };
        m_commands->add(std::move(c));

        c = make("workspace.drawing", tr("&Drawing"), tr("Make engineering drawings of the model"),
                 "drawing");
        c.aliases = {tr("workspace"), tr("sheet"), tr("blueprint"), tr("2d")};
        c.run = [this](bool) { setWorkspace(Workspace::Drawing); };
        m_commands->add(std::move(c));

        c = make("workspace.manufacture", tr("&Manufacture"),
                 tr("Make toolpaths and G-code for a milling machine"), "cut-tool");
        c.aliases = {tr("workspace"), tr("cam"), tr("cnc"), tr("mill")};
        c.run = [this](bool) { setWorkspace(Workspace::Manufacture); };
        m_commands->add(std::move(c));

        c = make("drawing.new", tr("&New Drawing"),
                 tr("Start a sheet with standard views of the model"), "drawing");
        c.aliases = {tr("sheet"), tr("blueprint")};
        c.run = [this](bool) { m_drawings->newDrawing(); };
        m_commands->add(std::move(c));

        c = make("drawing.delete", tr("Delete &Drawing"), tr("Delete the sheet shown"), "delete");
        c.run = [this](bool) { document()->removeDrawing(m_drawings->drawing()->id); };
        c.isEnabled = hasSheet;
        m_commands->add(std::move(c));

        const std::array<std::tuple<const char*, QString, document::ViewKind>, 7> views{{
            {"drawing.view.front", tr("&Front"), document::ViewKind::Front},
            {"drawing.view.back", tr("&Back"), document::ViewKind::Back},
            {"drawing.view.top", tr("&Top"), document::ViewKind::Top},
            {"drawing.view.bottom", tr("B&ottom"), document::ViewKind::Bottom},
            {"drawing.view.left", tr("&Left"), document::ViewKind::Left},
            {"drawing.view.right", tr("&Right"), document::ViewKind::Right},
            {"drawing.view.isometric", tr("&Isometric"), document::ViewKind::Isometric},
        }};
        for (const auto& [id, text, kind] : views) {
            c = make(id, text, tr("Add a view of the model from this side"), "view");
            c.aliases = {tr("view"), tr("projection")};
            c.run = [this, kind](bool) { m_drawings->addView(kind); };
            c.isEnabled = hasSheet;
            m_commands->add(std::move(c));
        }

        const auto toolCommand = [&](const char* id, const QString& text,
                                     const QString& description, const char* iconName,
                                     DrawingWorkspace::Tool tool) {
            Command command = make(id, text, description, iconName);
            command.checkable = true;
            command.exclusiveGroup = QStringLiteral("drawingTool");
            command.run = [this, tool](bool) { m_drawings->setTool(tool); };
            command.isEnabled = hasSheet;
            command.isChecked = [this, tool] { return m_drawings->tool() == tool; };
            return command;
        };

        c = toolCommand("drawing.sectionUp", tr("Section, &Up"),
                        tr("Cut a view through with a line up it"), "section",
                        DrawingWorkspace::Tool::SectionUp);
        c.aliases = {tr("section"), tr("cut"), tr("hatch")};
        m_commands->add(std::move(c));

        c = toolCommand("drawing.sectionAcross", tr("Section, &Across"),
                        tr("Cut a view through with a line across it"), "section",
                        DrawingWorkspace::Tool::SectionAcross);
        c.aliases = {tr("section"), tr("cut"), tr("hatch")};
        m_commands->add(std::move(c));

        c = toolCommand("drawing.detail", tr("De&tail"), tr("Show a round part of a view larger"),
                        "detail", DrawingWorkspace::Tool::Detail);
        c.aliases = {tr("zoom"), tr("enlarge")};
        m_commands->add(std::move(c));

        c = toolCommand("drawing.auxiliary", tr("A&uxiliary View"),
                        tr("Look at a slanted face square on: click its edge in a view, then the "
                           "side the new view goes on"),
                        "auxiliary", DrawingWorkspace::Tool::Auxiliary);
        c.aliases = {tr("auxiliary"), tr("projected view"), tr("true shape"), tr("inclined")};
        m_commands->add(std::move(c));

        c = toolCommand("drawing.break", tr("B&reak View"),
                        tr("Draw a long part shorter: click where what is left out starts and "
                           "ends"),
                        "break", DrawingWorkspace::Tool::Break);
        c.aliases = {tr("break"), tr("broken view"), tr("shorten"), tr("long part")};
        m_commands->add(std::move(c));

        c = toolCommand("drawing.featureControl", tr("&Feature Control Frame"),
                        tr("Geometric tolerancing: how flat, square, or in place an edge or a "
                           "face has to be, and from which datums"),
                        "tolerance", DrawingWorkspace::Tool::FeatureControl);
        c.aliases = {tr("gd&t"),     tr("gdt"),      tr("geometric tolerance"),
                     tr("flatness"), tr("position"), tr("perpendicularity")};
        m_commands->add(std::move(c));

        c = toolCommand("drawing.datum", tr("&Datum Identifier"),
                        tr("Name an edge or a face a datum, by a letter, for tolerances to be "
                           "measured from"),
                        "datum", DrawingWorkspace::Tool::Datum);
        c.aliases = {tr("gd&t"), tr("gdt"), tr("datum feature"), tr("reference")};
        m_commands->add(std::move(c));

        c = toolCommand("drawing.surfaceFinish", tr("&Surface Finish"),
                        tr("How smooth a surface has to be, and whether it is machined"), "finish",
                        DrawingWorkspace::Tool::SurfaceFinish);
        c.aliases = {tr("surface texture"), tr("roughness"), tr("ra")};
        m_commands->add(std::move(c));

        c = toolCommand("drawing.weld", tr("&Weld Symbol"), tr("Say how a joint is welded"), "weld",
                        DrawingWorkspace::Tool::Weld);
        c.aliases = {tr("welding"), tr("fillet weld"), tr("groove weld")};
        m_commands->add(std::move(c));

        c = toolCommand("drawing.note", tr("N&ote"), tr("Put text on the sheet"), "note",
                        DrawingWorkspace::Tool::Note);
        c.aliases = {tr("text"), tr("label")};
        m_commands->add(std::move(c));

        c = toolCommand("drawing.balloon", tr("&Balloon"),
                        tr("Number a part to match the parts list, with a leader to it"), "balloon",
                        DrawingWorkspace::Tool::Balloon);
        c.aliases = {tr("item number"), tr("callout"), tr("bubble")};
        m_commands->add(std::move(c));

        const auto exportTo = [this](const QString& filter, const QString& suffix) {
            const QString base =
                QString::fromStdString(m_drawings->drawing()->name) + QLatin1Char('.') + suffix;
            QString path = QFileDialog::getSaveFileName(this, tr("Export Drawing"), base, filter);
            if (path.isEmpty()) {
                return;
            }
            if (QFileInfo(path).suffix().isEmpty()) {
                path += QLatin1Char('.') + suffix;
            }
            QString error;
            if (!m_drawings->exportTo(path, &error)) {
                QMessageBox::critical(this, tr("Could not export the drawing"), error);
                return;
            }
            statusBar()->showMessage(tr("Exported %1").arg(QFileInfo(path).fileName()), 4000);
        };

        c = make("drawing.exportPdf", tr("Export &PDF…"), tr("Write the sheet to a PDF file"),
                 "export");
        c.aliases = {tr("print"), tr("pdf")};
        c.run = [exportTo](bool) { exportTo(tr("PDF files (*.pdf)"), QStringLiteral("pdf")); };
        c.isEnabled = hasSheet;
        m_commands->add(std::move(c));

        c = make("drawing.exportDxf", tr("Export DX&F…"),
                 tr("Write the sheet to a DXF file, for other CAD programs and cutters"), "export");
        c.aliases = {tr("dxf"), tr("autocad")};
        c.run = [exportTo](bool) { exportTo(tr("DXF files (*.dxf)"), QStringLiteral("dxf")); };
        c.isEnabled = hasSheet;
        m_commands->add(std::move(c));
    }
}

void MainWindow::createDrawingToolbar() {
    const auto action = [this](const char* id) { return m_commands->action(QLatin1String(id)); };

    QToolBar* toolbar = addToolBar(tr("Drawing"));
    m_drawingToolbar = toolbar;
    toolbar->setObjectName(QStringLiteral("drawingToolbar"));
    toolbar->setProperty("tools", true);
    toolbar->setMovable(false);
    toolbar->setFloatable(false);
    toolbar->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    toolbar->setContextMenuPolicy(Qt::PreventContextMenu);
    const int iconSize = Theme::instance().tokens().iconSize;
    toolbar->setIconSize(QSize(iconSize, iconSize));

    toolbar->addAction(action("drawing.new"));
    auto* views = new QToolButton(toolbar);
    views->setObjectName(QStringLiteral("viewsButton"));
    views->setText(tr("View"));
    views->setToolTip(tr("Add a view of the model"));
    views->setIcon(icon(QStringLiteral("view")));
    views->setPopupMode(QToolButton::InstantPopup);
    views->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    views->setMenu(m_menuBar->findChild<QMenu*>(QStringLiteral("menu.addView")));
    toolbar->addWidget(views);
    toolbar->addSeparator();
    for (const char* id :
         {"drawing.sectionUp", "drawing.sectionAcross", "drawing.detail", "drawing.auxiliary",
          "drawing.break", "sketch.dimension", "drawing.note", "drawing.balloon"}) {
        toolbar->addAction(action(id));
    }
    auto* symbols = new QToolButton(toolbar);
    symbols->setObjectName(QStringLiteral("symbolsButton"));
    symbols->setText(tr("Symbol"));
    symbols->setToolTip(tr("Add a tolerance, a datum, a surface finish, or a weld symbol"));
    symbols->setIcon(icon(QStringLiteral("tolerance")));
    symbols->setPopupMode(QToolButton::InstantPopup);
    symbols->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    symbols->setMenu(m_menuBar->findChild<QMenu*>(QStringLiteral("menu.addSymbol")));
    toolbar->addWidget(symbols);
    toolbar->addSeparator();
    toolbar->addAction(action("drawing.exportPdf"));
    toolbar->addAction(action("drawing.exportDxf"));
    new ToolbarCaptions(toolbar, {tr("Sheet"), tr("Add"), tr("Export")});
    toolbar->hide();
}

} // namespace lcad::app
