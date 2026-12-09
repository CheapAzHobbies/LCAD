// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <lcad/document/Document.h>

#include <QDialog>

class QLabel;
class QMenu;
class QTableWidget;
class QTableWidgetItem;

namespace lcad::app {

/// The configuration table: a row for each configuration of the design, and a column for each
/// parameter and feature they set. A parameter's cell holds the expression it takes in that
/// configuration; a feature's is checked where it is applied, unchecked where it is suppressed.
/// The active configuration is marked, and the model is in it: a double-click on a row's mark,
/// or Activate, puts the model in another. Each edit is an undo step of the document.
class ConfigurationsDialog : public QDialog {
    Q_OBJECT

public:
    explicit ConfigurationsDialog(QWidget* parent = nullptr);
    ~ConfigurationsDialog() override;

    /// Shows a document's configurations and follows them. The document has to stay alive
    /// until another one, or nullptr, is set.
    void setDocument(document::Document* document);
    [[nodiscard]] QTableWidget* table() const { return m_table; }
    /// The menu that chooses what the configurations set: a checkable entry for each parameter
    /// and each feature.
    [[nodiscard]] QMenu* configureMenu() const { return m_configure; }
    /// What the last edit that was refused was refused for, or an empty string.
    [[nodiscard]] QString message() const;

    /// Adds a configuration, which sets what the others do to what the model has now.
    void addConfiguration();
    /// Deletes the configurations whose rows are selected, as one undo step.
    void removeSelected();
    /// Puts the model in the configuration of the current row.
    void activateSelected();

private:
    void refresh();
    void fillConfigureMenu();
    void onItemChanged(QTableWidgetItem* item);
    void configure(document::ObjectId id, bool parameter, bool configured);

    document::Document* m_document = nullptr;
    document::Document::ListenerId m_listener = 0;
    QTableWidget* m_table;
    QMenu* m_configure;
    QLabel* m_message;
    /// What each column after the name is: a parameter, or a feature.
    std::vector<std::pair<document::ObjectId, bool>> m_columns;
    bool m_filling = false;
    bool m_refreshQueued = false;
};

} // namespace lcad::app
