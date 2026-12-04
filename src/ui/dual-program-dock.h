#pragma once

#include "../core/dual-program-manager.h"

#include <QCheckBox>
#include <QComboBox>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QSpinBox>
#include <QTabWidget>
#include <QToolButton>
#include <QWidget>

namespace DualProgram {

class ObsDisplayWidget;
class DskPanel;
class UlanziPanel;

class DualProgramDock : public QWidget {
    Q_OBJECT

public:
    explicit DualProgramDock(DualProgramManager *manager, QWidget *parent = nullptr);
    ~DualProgramDock() override = default;

public slots:
    void refreshAll();

private slots:
    void onSwapControl();
    void onSwapRoles();
    void onSceneSelected(QListWidgetItem *item);
    void onSceneDoubleClicked(QListWidgetItem *item);
    void onAddScene();
    void onLoadToP1();
    void onLoadToP2();
    void onShareP1ToP2();
    void onShareP2ToP1();
    void onMirrorToggled(bool checked);

    void onAddExistingSource();
    void onRemoveSourceItem();
    void onMoveSourceUp();
    void onMoveSourceDown();
    void onToggleSourceVisibility();
    void onToggleSourceShared();

private:
    QString selectedSceneName() const;
    void refreshHeader();
    void refreshScenesList();
    void refreshSourcesList();

    DualProgramManager *m_manager = nullptr;

    QLabel *m_lblP1Header = nullptr;
    QLabel *m_lblP2Header = nullptr;
    QPushButton *m_btnSwapControl = nullptr;
    QPushButton *m_btnSwapRoles = nullptr;

    ObsDisplayWidget *m_dispP1 = nullptr;
    ObsDisplayWidget *m_dispP2 = nullptr;
    QLabel *m_lblP1Scene = nullptr;
    QLabel *m_lblP2Scene = nullptr;
    QComboBox *m_comboP1Trans = nullptr;
    QComboBox *m_comboP2Trans = nullptr;

    QTabWidget *m_tabs = nullptr;

    // Tab 1: Traditional OBS Scenes & Sources
    QComboBox *m_comboActiveEditBus = nullptr;
    QCheckBox *m_chkMirror = nullptr;
    QListWidget *m_listScenes = nullptr;
    QListWidget *m_listSources = nullptr;

    // Tab 2: DSK & Filters
    DskPanel *m_dskPanel = nullptr;

    // Tab 3: Ulanzi D200 & Outputs
    UlanziPanel *m_ulanziPanel = nullptr;
};

} // namespace DualProgram
