#include "dual-program-dock.h"
#include "obs-display-widget.h"
#include "dsk-panel.h"
#include "ulanzi-panel.h"

#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QMessageBox>
#include <QSplitter>
#include <QVBoxLayout>

namespace DualProgram {

DualProgramDock::DualProgramDock(DualProgramManager *manager, QWidget *parent)
    : QWidget(parent), m_manager(manager)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(6, 6, 6, 6);
    root->setSpacing(6);

    // 1. Top Control & Role Bar (Traditional OBS compact toolbar)
    auto *topBar = new QHBoxLayout();
    topBar->setSpacing(4);

    m_btnSwapControl = new QPushButton(QStringLiteral("⇄ Intercambiar Control"), this);
    m_btnSwapRoles = new QPushButton(QStringLiteral("⇄ Intercambiar Rol"), this);
    connect(m_btnSwapControl, &QPushButton::clicked, this, &DualProgramDock::onSwapControl);
    connect(m_btnSwapRoles, &QPushButton::clicked, this, &DualProgramDock::onSwapRoles);

    topBar->addWidget(m_btnSwapControl);
    topBar->addWidget(m_btnSwapRoles);
    topBar->addStretch();
    root->addLayout(topBar);

    // 2. Dual Program Monitors (Traditional Studio Mode side-by-side layout)
    auto *monitorsRow = new QHBoxLayout();
    monitorsRow->setSpacing(6);

    auto buildMonitorBox = [this](ProgramBus *bus,
                                  ObsDisplayWidget *&dispOut,
                                  QLabel *&headerOut,
                                  QLabel *&sceneLblOut,
                                  QComboBox *&transComboOut,
                                  const QString &title) {
        auto *box = new QGroupBox(title, this);
        auto *lay = new QVBoxLayout(box);
        lay->setContentsMargins(4, 4, 4, 4);
        lay->setSpacing(4);

        headerOut = new QLabel(box);
        headerOut->setStyleSheet(
            QStringLiteral("background-color: #b82525; color: #ffffff; font-weight: bold; padding: 2px 6px;"));
        lay->addWidget(headerOut);

        dispOut = new ObsDisplayWidget(box);
        dispOut->setBus(bus);
        dispOut->setMinimumHeight(105);
        lay->addWidget(dispOut, 1);

        auto *ctrl = new QHBoxLayout();
        ctrl->setSpacing(3);
        sceneLblOut = new QLabel(QStringLiteral("Escena: -"), box);
        sceneLblOut->setMinimumWidth(60);

        transComboOut = new QComboBox(box);
        transComboOut->addItem(QStringLiteral("Fade"), QStringLiteral("fade_transition"));
        transComboOut->addItem(QStringLiteral("Cut"), QStringLiteral("cut_transition"));
        transComboOut->addItem(QStringLiteral("Slide"), QStringLiteral("slide_transition"));
        transComboOut->addItem(QStringLiteral("Swipe"), QStringLiteral("swipe_transition"));
        connect(transComboOut, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [bus, transComboOut](int) {
            if (bus) {
                bus->setTransitionId(transComboOut->currentData().toString());
            }
        });

        auto *btnTr = new QPushButton(QStringLiteral("Transición"), box);
        connect(btnTr, &QPushButton::clicked, this, [bus]() {
            if (bus) bus->transitionPreviewToProgram();
        });

        ctrl->addWidget(sceneLblOut, 1);
        ctrl->addWidget(transComboOut);
        ctrl->addWidget(btnTr);
        lay->addLayout(ctrl);

        return box;
    };

    monitorsRow->addWidget(buildMonitorBox(
        m_manager ? m_manager->bus1() : nullptr,
        m_dispP1, m_lblP1Header, m_lblP1Scene, m_comboP1Trans,
        QStringLiteral("PROGRAM 1")));

    monitorsRow->addWidget(buildMonitorBox(
        m_manager ? m_manager->bus2() : nullptr,
        m_dispP2, m_lblP2Header, m_lblP2Scene, m_comboP2Trans,
        QStringLiteral("PROGRAM 2")));

    root->addLayout(monitorsRow);

    // 3. Main OBS-style Tab Widget
    m_tabs = new QTabWidget(this);

    // --- Tab 1: Escenas y Fuentes ---
    auto *scenesTab = new QWidget(m_tabs);
    auto *scenesTabLay = new QVBoxLayout(scenesTab);
    scenesTabLay->setContentsMargins(4, 4, 4, 4);
    scenesTabLay->setSpacing(6);

    auto *shareBar = new QHBoxLayout();
    shareBar->setSpacing(4);
    m_comboActiveEditBus = new QComboBox(scenesTab);
    m_comboActiveEditBus->addItem(QStringLiteral("Controlando: Program 1"), 1);
    m_comboActiveEditBus->addItem(QStringLiteral("Controlando: Program 2"), 2);
    connect(m_comboActiveEditBus, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &DualProgramDock::refreshSourcesList);

    auto *btnLoadP1 = new QPushButton(QStringLiteral("Cargar → P1"), scenesTab);
    auto *btnLoadP2 = new QPushButton(QStringLiteral("Cargar → P2"), scenesTab);
    auto *btnShare12 = new QPushButton(QStringLiteral("Compartir P1 → P2"), scenesTab);
    auto *btnShare21 = new QPushButton(QStringLiteral("Compartir P2 → P1"), scenesTab);
    m_chkMirror = new QCheckBox(QStringLiteral("Sincronizar (Mirror)"), scenesTab);

    connect(btnLoadP1, &QPushButton::clicked, this, &DualProgramDock::onLoadToP1);
    connect(btnLoadP2, &QPushButton::clicked, this, &DualProgramDock::onLoadToP2);
    connect(btnShare12, &QPushButton::clicked, this, &DualProgramDock::onShareP1ToP2);
    connect(btnShare21, &QPushButton::clicked, this, &DualProgramDock::onShareP2ToP1);
    connect(m_chkMirror, &QCheckBox::toggled, this, &DualProgramDock::onMirrorToggled);

    shareBar->addWidget(m_comboActiveEditBus);
    shareBar->addWidget(btnLoadP1);
    shareBar->addWidget(btnLoadP2);
    shareBar->addWidget(btnShare12);
    shareBar->addWidget(btnShare21);
    shareBar->addWidget(m_chkMirror);
    scenesTabLay->addLayout(shareBar);

    auto *splitter = new QSplitter(Qt::Horizontal, scenesTab);

    // Left: Escenas (Traditional OBS GroupBox + QListWidget + Footer)
    auto *scenesGroup = new QGroupBox(QStringLiteral("Escenas"), splitter);
    auto *scLay = new QVBoxLayout(scenesGroup);
    scLay->setContentsMargins(4, 4, 4, 4);
    scLay->setSpacing(2);
    m_listScenes = new QListWidget(scenesGroup);
    connect(m_listScenes, &QListWidget::itemClicked, this, &DualProgramDock::onSceneSelected);
    connect(m_listScenes, &QListWidget::itemDoubleClicked, this, &DualProgramDock::onSceneDoubleClicked);
    scLay->addWidget(m_listScenes);

    auto *scFooter = new QHBoxLayout();
    scFooter->setSpacing(2);
    auto *btnAddScene = new QToolButton(scenesGroup);
    btnAddScene->setText(QStringLiteral("+"));
    btnAddScene->setProperty("themeID", "addIconSmall");
    btnAddScene->setToolTip(QStringLiteral("Crear nueva escena"));
    btnAddScene->setAutoRaise(true);
    connect(btnAddScene, &QToolButton::clicked, this, &DualProgramDock::onAddScene);
    scFooter->addWidget(btnAddScene);
    scFooter->addStretch();
    scLay->addLayout(scFooter);

    // Right: Fuentes (Traditional OBS GroupBox + QListWidget + Footer)
    auto *sourcesGroup = new QGroupBox(QStringLiteral("Fuentes (Compartir / Editar)"), splitter);
    auto *srLay = new QVBoxLayout(sourcesGroup);
    srLay->setContentsMargins(4, 4, 4, 4);
    srLay->setSpacing(2);
    m_listSources = new QListWidget(sourcesGroup);
    srLay->addWidget(m_listSources);

    auto *srFooter = new QHBoxLayout();
    srFooter->setSpacing(2);
    auto makeTool = [sourcesGroup](const QString &txt, const char *themeId, const QString &tip) {
        auto *b = new QToolButton(sourcesGroup);
        b->setText(txt);
        b->setProperty("themeID", themeId);
        b->setToolTip(tip);
        b->setAutoRaise(true);
        return b;
    };
    auto *btnAddSrc = makeTool(QStringLiteral("+"), "addIconSmall", QStringLiteral("Agregar fuente existente a la escena"));
    auto *btnRemSrc = makeTool(QStringLiteral("-"), "removeIconSmall", QStringLiteral("Quitar fuente de la escena"));
    auto *btnUpSrc = makeTool(QStringLiteral("↑"), "upArrowIconSmall", QStringLiteral("Subir fuente"));
    auto *btnDownSrc = makeTool(QStringLiteral("↓"), "downArrowIconSmall", QStringLiteral("Bajar fuente"));
    auto *btnVisSrc = new QPushButton(QStringLiteral("Ojo (Ver/Ocultar)"), sourcesGroup);
    auto *btnShareSrc = new QPushButton(QStringLiteral("Compartir P1↔P2"), sourcesGroup);

    connect(btnAddSrc, &QToolButton::clicked, this, &DualProgramDock::onAddExistingSource);
    connect(btnRemSrc, &QToolButton::clicked, this, &DualProgramDock::onRemoveSourceItem);
    connect(btnUpSrc, &QToolButton::clicked, this, &DualProgramDock::onMoveSourceUp);
    connect(btnDownSrc, &QToolButton::clicked, this, &DualProgramDock::onMoveSourceDown);
    connect(btnVisSrc, &QPushButton::clicked, this, &DualProgramDock::onToggleSourceVisibility);
    connect(btnShareSrc, &QPushButton::clicked, this, &DualProgramDock::onToggleSourceShared);

    srFooter->addWidget(btnAddSrc);
    srFooter->addWidget(btnRemSrc);
    srFooter->addWidget(btnUpSrc);
    srFooter->addWidget(btnDownSrc);
    srFooter->addStretch();
    srFooter->addWidget(btnVisSrc);
    srFooter->addWidget(btnShareSrc);
    srLay->addLayout(srFooter);

    splitter->addWidget(scenesGroup);
    splitter->addWidget(sourcesGroup);
    splitter->setStretchFactor(0, 1);
    splitter->setStretchFactor(1, 1);
    scenesTabLay->addWidget(splitter, 1);

    m_tabs->addTab(scenesTab, QStringLiteral("Escenas y Fuentes"));

    // --- Tab 2: Downstream Keyer (Plecas, Efectos y Filtros) ---
    m_dskPanel = new DskPanel(m_manager, m_tabs);
    m_tabs->addTab(m_dskPanel, QStringLiteral("Downstream Keyer y Filtros"));

    // --- Tab 3: Ulanzi D200 & Salidas ---
    m_ulanziPanel = new UlanziPanel(m_manager, m_tabs);
    m_tabs->addTab(m_ulanziPanel, QStringLiteral("Ulanzi D200 y Salidas"));

    root->addWidget(m_tabs, 1);

    if (m_manager) {
        connect(m_manager, &DualProgramManager::stateUpdated, this, &DualProgramDock::refreshAll);
        if (m_manager->outputRouter()) {
            connect(m_manager->outputRouter(), &OutputRouter::outputError, this, [this](const QString &msg) {
                QMessageBox::warning(this, QStringLiteral("Dual Program - Salida"), msg);
            });
        }
    }

    refreshAll();
}

void DualProgramDock::refreshAll()
{
    refreshHeader();
    refreshScenesList();
    refreshSourcesList();
    if (m_dskPanel) m_dskPanel->refresh();
    if (m_ulanziPanel) m_ulanziPanel->refresh();
}

void DualProgramDock::refreshHeader()
{
    if (!m_manager) {
        return;
    }

    auto formatBusBadge = [](ProgramBus *b, const QString &tag) {
        if (!b) return tag;
        const QString role = (b->role() == BusRole::Streaming)
                                 ? QStringLiteral("STREAMING")
                                 : QStringLiteral("CIRCUITO CERRADO");
        const QString ctrl = (b->controlMode() == ControlMode::TraditionalScenes)
                                 ? QStringLiteral("Control Tradicional")
                                 : QStringLiteral("Ulanzi D200");
        return QStringLiteral("%1 · %2 · [%3]").arg(tag, role, ctrl);
    };

    if (m_manager->bus1()) {
        m_lblP1Header->setText(formatBusBadge(m_manager->bus1(), QStringLiteral("P1")));
        m_lblP1Scene->setText(QStringLiteral("En vivo: %1").arg(m_manager->bus1()->programSceneName()));
    }
    if (m_manager->bus2()) {
        m_lblP2Header->setText(formatBusBadge(m_manager->bus2(), QStringLiteral("P2")));
        m_lblP2Scene->setText(QStringLiteral("En vivo: %1").arg(m_manager->bus2()->programSceneName()));
    }
    if (m_manager->sharedPool()) {
        m_chkMirror->blockSignals(true);
        m_chkMirror->setChecked(m_manager->sharedPool()->mirrorScenesEnabled());
        m_chkMirror->blockSignals(false);
    }
}

QString DualProgramDock::selectedSceneName() const
{
    QListWidgetItem *item = m_listScenes->currentItem();
    return item ? item->data(Qt::UserRole).toString() : QString();
}

void DualProgramDock::refreshScenesList()
{
    if (!m_manager || !m_manager->sharedPool()) {
        return;
    }

    const QString prev = selectedSceneName();
    const QString p1Scene = m_manager->bus1() ? m_manager->bus1()->programSceneName() : QString();
    const QString p2Scene = m_manager->bus2() ? m_manager->bus2()->programSceneName() : QString();

    m_listScenes->blockSignals(true);
    m_listScenes->clear();

    const QStringList scenes = m_manager->sharedPool()->listScenes();
    int restoreRow = -1;
    for (int i = 0; i < scenes.size(); ++i) {
        const QString &sc = scenes[i];
        QString badges;
        if (sc == p1Scene) badges += QStringLiteral(" [P1]");
        if (sc == p2Scene) badges += QStringLiteral(" [P2]");
        auto *item = new QListWidgetItem(sc + badges);
        item->setData(Qt::UserRole, sc);
        if (sc == p1Scene || sc == p2Scene) {
            QFont f = item->font();
            f.setBold(true);
            item->setFont(f);
        }
        m_listScenes->addItem(item);
        if (sc == prev) {
            restoreRow = i;
        }
    }
    if (restoreRow >= 0) {
        m_listScenes->setCurrentRow(restoreRow);
    } else if (!scenes.isEmpty()) {
        m_listScenes->setCurrentRow(0);
    }
    m_listScenes->blockSignals(false);
}

void DualProgramDock::refreshSourcesList()
{
    if (!m_manager || !m_manager->sharedPool()) {
        return;
    }

    QString targetScene = selectedSceneName();
    if (targetScene.isEmpty()) {
        const int busNum = m_comboActiveEditBus->currentData().toInt();
        ProgramBus *bus = (busNum == 1) ? m_manager->bus1() : m_manager->bus2();
        if (bus) targetScene = bus->programSceneName();
    }

    m_listSources->clear();
    if (targetScene.isEmpty()) {
        return;
    }

    const auto items = m_manager->sharedPool()->listSceneItems(targetScene);
    for (const auto &it : items) {
        const QString visIcon = it.visible ? QStringLiteral("[VER]") : QStringLiteral("[OCULTA]");
        const QString shTag = it.isShared ? QStringLiteral(" · [COMPARTIDA]") : QString();
        auto *li = new QListWidgetItem(
            QStringLiteral("%1 %2%3").arg(visIcon, it.sourceName, shTag));
        li->setData(Qt::UserRole, static_cast<qlonglong>(it.itemId));
        li->setData(Qt::UserRole + 1, it.sourceName);
        li->setData(Qt::UserRole + 2, it.visible);
        li->setData(Qt::UserRole + 3, targetScene);
        m_listSources->addItem(li);
    }
}

void DualProgramDock::onSwapControl()
{
    if (m_manager) m_manager->swapControlModes();
}

void DualProgramDock::onSwapRoles()
{
    if (m_manager) m_manager->swapRoles();
}

void DualProgramDock::onSceneSelected(QListWidgetItem *item)
{
    if (!item || !m_manager) {
        return;
    }
    const QString sc = item->data(Qt::UserRole).toString();
    const int busNum = m_comboActiveEditBus->currentData().toInt();
    ProgramBus *bus = (busNum == 1) ? m_manager->bus1() : m_manager->bus2();
    if (bus) {
        bus->setPreviewScene(sc);
    }
    refreshSourcesList();
}

void DualProgramDock::onSceneDoubleClicked(QListWidgetItem *item)
{
    if (!item || !m_manager) {
        return;
    }
    const QString sc = item->data(Qt::UserRole).toString();
    const int busNum = m_comboActiveEditBus->currentData().toInt();
    ProgramBus *bus = (busNum == 1) ? m_manager->bus1() : m_manager->bus2();
    if (bus) {
        bus->transitionToScene(sc);
    }
    refreshSourcesList();
}

void DualProgramDock::onAddScene()
{
    if (!m_manager || !m_manager->sharedPool()) {
        return;
    }
    bool ok = false;
    const QString name = QInputDialog::getText(
        this,
        QStringLiteral("Nueva Escena"),
        QStringLiteral("Nombre de la escena:"),
        QLineEdit::Normal,
        QString(),
        &ok);
    if (ok && !name.trimmed().isEmpty()) {
        m_manager->sharedPool()->createScene(name.trimmed());
        refreshAll();
    }
}

void DualProgramDock::onLoadToP1()
{
    const QString sc = selectedSceneName();
    if (!sc.isEmpty() && m_manager && m_manager->bus1()) {
        m_manager->bus1()->transitionToScene(sc);
    }
}

void DualProgramDock::onLoadToP2()
{
    const QString sc = selectedSceneName();
    if (!sc.isEmpty() && m_manager && m_manager->bus2()) {
        m_manager->bus2()->transitionToScene(sc);
    }
}

void DualProgramDock::onShareP1ToP2()
{
    if (m_manager && m_manager->sharedPool()) {
        m_manager->sharedPool()->shareActiveScene(m_manager->bus1(), m_manager->bus2(), true);
    }
}

void DualProgramDock::onShareP2ToP1()
{
    if (m_manager && m_manager->sharedPool()) {
        m_manager->sharedPool()->shareActiveScene(m_manager->bus2(), m_manager->bus1(), true);
    }
}

void DualProgramDock::onMirrorToggled(bool checked)
{
    if (m_manager && m_manager->sharedPool()) {
        m_manager->sharedPool()->setMirrorScenesEnabled(checked);
    }
}

void DualProgramDock::onAddExistingSource()
{
    if (!m_manager || !m_manager->sharedPool()) {
        return;
    }
    const QString targetScene = selectedSceneName();
    if (targetScene.isEmpty()) {
        return;
    }
    const QStringList sources = m_manager->sharedPool()->listSources();
    if (sources.isEmpty()) {
        return;
    }
    bool ok = false;
    const QString picked = QInputDialog::getItem(
        this,
        QStringLiteral("Cargar / Compartir Fuente"),
        QStringLiteral("Agregar fuente a '%1':").arg(targetScene),
        sources,
        0,
        false,
        &ok);
    if (ok && !picked.isEmpty()) {
        m_manager->sharedPool()->addExistingSourceToScene(targetScene, picked, true);
        refreshSourcesList();
    }
}

void DualProgramDock::onRemoveSourceItem()
{
    QListWidgetItem *cur = m_listSources->currentItem();
    if (!cur || !m_manager || !m_manager->sharedPool()) {
        return;
    }
    const QString scene = cur->data(Qt::UserRole + 3).toString();
    const int64_t itemId = cur->data(Qt::UserRole).toLongLong();
    m_manager->sharedPool()->removeSceneItem(scene, itemId);
    refreshSourcesList();
}

void DualProgramDock::onMoveSourceUp()
{
    QListWidgetItem *cur = m_listSources->currentItem();
    if (!cur || !m_manager || !m_manager->sharedPool()) {
        return;
    }
    const QString scene = cur->data(Qt::UserRole + 3).toString();
    const int64_t itemId = cur->data(Qt::UserRole).toLongLong();
    m_manager->sharedPool()->moveSceneItem(scene, itemId, true);
    refreshSourcesList();
}

void DualProgramDock::onMoveSourceDown()
{
    QListWidgetItem *cur = m_listSources->currentItem();
    if (!cur || !m_manager || !m_manager->sharedPool()) {
        return;
    }
    const QString scene = cur->data(Qt::UserRole + 3).toString();
    const int64_t itemId = cur->data(Qt::UserRole).toLongLong();
    m_manager->sharedPool()->moveSceneItem(scene, itemId, false);
    refreshSourcesList();
}

void DualProgramDock::onToggleSourceVisibility()
{
    QListWidgetItem *cur = m_listSources->currentItem();
    if (!cur || !m_manager || !m_manager->sharedPool()) {
        return;
    }
    const QString scene = cur->data(Qt::UserRole + 3).toString();
    const int64_t itemId = cur->data(Qt::UserRole).toLongLong();
    const bool visible = cur->data(Qt::UserRole + 2).toBool();
    m_manager->sharedPool()->setSceneItemVisible(scene, itemId, !visible);
    refreshSourcesList();
}

void DualProgramDock::onToggleSourceShared()
{
    QListWidgetItem *cur = m_listSources->currentItem();
    if (!cur || !m_manager || !m_manager->sharedPool()) {
        return;
    }
    const QString srcName = cur->data(Qt::UserRole + 1).toString();
    const bool currentlyShared = m_manager->sharedPool()->isSourceShared(srcName);
    m_manager->sharedPool()->markSourceShared(srcName, !currentlyShared);
    refreshSourcesList();
}

} // namespace DualProgram
