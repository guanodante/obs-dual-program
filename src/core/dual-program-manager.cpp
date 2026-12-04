#include "dual-program-manager.h"

#include <obs-module.h>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMetaObject>
#include <functional>

namespace DualProgram {

DualProgramManager::DualProgramManager(QObject *parent)
    : QObject(parent)
{
    initFilterPresets();
}

DualProgramManager::~DualProgramManager()
{
    shutdown();
}

void DualProgramManager::initFilterPresets()
{
    m_filterPresets = {
        {QStringLiteral("Color"), QStringLiteral("color_filter_v2"), QStringLiteral("DP_Color"),
         QStringLiteral("{\"contrast\":0.15,\"saturation\":0.15}")},
        {QStringLiteral("B/N"), QStringLiteral("color_filter_v2"), QStringLiteral("DP_BlancoNegro"),
         QStringLiteral("{\"saturation\":-1.0}")},
        {QStringLiteral("Blur"), QStringLiteral("blur_filter"), QStringLiteral("DP_Desenfoque"),
         QStringLiteral("{}")},
        {QStringLiteral("Chroma"), QStringLiteral("chroma_key_filter_v2"), QStringLiteral("DP_ChromaKey"),
         QStringLiteral("{}")},
        {QStringLiteral("Recorte"), QStringLiteral("crop_filter"), QStringLiteral("DP_Recorte"),
         QStringLiteral("{\"top\":60,\"bottom\":60}")},
        {QStringLiteral("Nitidez"), QStringLiteral("sharpness_filter_v2"), QStringLiteral("DP_Nitidez"),
         QStringLiteral("{\"sharpness\":0.15}")}
    };
}

bool DualProgramManager::initialize()
{
    if (m_initialized) {
        return true;
    }
    m_initialized = true;

    // Default setup:
    // Program 1 = Streaming + Control Tradicional de Escenas
    // Program 2 = Circuito Cerrado (CCTV) + Control por Ulanzi D200
    m_bus1 = new ProgramBus(BusId::Program1, BusRole::Streaming, ControlMode::TraditionalScenes, this);
    m_bus2 = new ProgramBus(BusId::Program2, BusRole::CircuitoCerrado, ControlMode::UlanziD200, this);

    m_bus1->initialize();
    m_bus2->initialize();

    m_sharedPool = new SharedPool(this);
    m_dskEngine = new DskEngine(m_bus1, m_bus2, this);
    m_outputRouter = new OutputRouter(m_bus1, m_bus2, this);
    m_ulanziHid = new UlanziD200Hid(this);
    m_wsBridge = new UlanziWsBridge(this);

    connect(m_bus1, &ProgramBus::programSceneChanged, this, [this](const QString &scene) {
        if (m_sharedPool && m_sharedPool->mirrorScenesEnabled() &&
            m_bus1->controlMode() == ControlMode::TraditionalScenes) {
            m_bus2->transitionToScene(scene);
        }
        refreshUlanziAndBroadcast();
    });
    connect(m_bus2, &ProgramBus::programSceneChanged, this, [this](const QString &scene) {
        if (m_sharedPool && m_sharedPool->mirrorScenesEnabled() &&
            m_bus2->controlMode() == ControlMode::TraditionalScenes) {
            m_bus1->transitionToScene(scene);
        }
        refreshUlanziAndBroadcast();
    });

    connect(m_bus1, &ProgramBus::previewSceneChanged, this, [this]() { refreshUlanziAndBroadcast(); });
    connect(m_bus2, &ProgramBus::previewSceneChanged, this, [this]() { refreshUlanziAndBroadcast(); });
    connect(m_bus1, &ProgramBus::filtersChanged, this, [this]() { refreshUlanziAndBroadcast(); });
    connect(m_bus2, &ProgramBus::filtersChanged, this, [this]() { refreshUlanziAndBroadcast(); });
    connect(m_dskEngine, &DskEngine::slotsChanged, this, [this]() { refreshUlanziAndBroadcast(); });
    connect(m_dskEngine, &DskEngine::slotStateChanged, this, [this]() { refreshUlanziAndBroadcast(); });
    connect(m_outputRouter, &OutputRouter::outputStateChanged, this, [this]() { refreshUlanziAndBroadcast(); });
    connect(m_sharedPool, &SharedPool::inventoryChanged, this, [this]() { refreshUlanziAndBroadcast(); });

    connect(m_ulanziHid, &UlanziD200Hid::connectionChanged, this, [this]() {
        refreshUlanziAndBroadcast();
    });
    connect(m_ulanziHid, &UlanziD200Hid::keyPressed, this, [this](int keyIdx, bool pressed) {
        if (pressed) {
            QMetaObject::invokeMethod(
                this,
                [this, keyIdx]() { triggerUlanziKey(keyIdx); },
                Qt::QueuedConnection);
        }
    });

    connect(m_wsBridge, &UlanziWsBridge::commandReceived, this, &DualProgramManager::handleBridgeCommand);
    connect(m_wsBridge, &UlanziWsBridge::clientCountChanged, this, [this]() { emit stateUpdated(); });

    loadConfig();
    registerHotkeys();

    m_wsBridge->start(4456);
    m_ulanziHid->start();
    refreshUlanziAndBroadcast();

    return true;
}

void DualProgramManager::shutdown()
{
    saveConfig();
    unregisterHotkeys();

    if (m_ulanziHid) {
        m_ulanziHid->stop();
    }
    if (m_wsBridge) {
        m_wsBridge->stop();
    }
    if (m_outputRouter) {
        m_outputRouter->shutdown();
    }
    if (m_dskEngine) {
        m_dskEngine->shutdown();
    }
    if (m_bus1) {
        m_bus1->shutdown();
    }
    if (m_bus2) {
        m_bus2->shutdown();
    }
}

ProgramBus *DualProgramManager::traditionalBus() const
{
    if (m_bus1 && m_bus1->controlMode() == ControlMode::TraditionalScenes) return m_bus1;
    if (m_bus2 && m_bus2->controlMode() == ControlMode::TraditionalScenes) return m_bus2;
    return m_bus1;
}

ProgramBus *DualProgramManager::ulanziBus() const
{
    if (m_bus2 && m_bus2->controlMode() == ControlMode::UlanziD200) return m_bus2;
    if (m_bus1 && m_bus1->controlMode() == ControlMode::UlanziD200) return m_bus1;
    return m_bus2;
}

ProgramBus *DualProgramManager::streamingBus() const
{
    if (m_bus1 && m_bus1->role() == BusRole::Streaming) return m_bus1;
    if (m_bus2 && m_bus2->role() == BusRole::Streaming) return m_bus2;
    return m_bus1;
}

ProgramBus *DualProgramManager::cctvBus() const
{
    if (m_bus2 && m_bus2->role() == BusRole::CircuitoCerrado) return m_bus2;
    if (m_bus1 && m_bus1->role() == BusRole::CircuitoCerrado) return m_bus1;
    return m_bus2;
}

void DualProgramManager::swapControlModes()
{
    if (!m_bus1 || !m_bus2) {
        return;
    }
    const ControlMode m1 = m_bus1->controlMode();
    const ControlMode m2 = m_bus2->controlMode();
    m_bus1->setControlMode(m2);
    m_bus2->setControlMode(m1);

    // Sync the newly traditional bus with OBS current scene
    obs_source_t *cur = obs_frontend_get_current_scene();
    if (cur) {
        const char *name = obs_source_get_name(cur);
        if (name && *name && traditionalBus()) {
            traditionalBus()->onObsFrontendSceneChanged(QString::fromUtf8(name));
        }
        obs_source_release(cur);
    }
    refreshUlanziAndBroadcast();
}

void DualProgramManager::swapRoles()
{
    if (!m_bus1 || !m_bus2) {
        return;
    }
    const BusRole r1 = m_bus1->role();
    const BusRole r2 = m_bus2->role();
    m_bus1->setRole(r2);
    m_bus2->setRole(r1);
    refreshUlanziAndBroadcast();
}

void DualProgramManager::setUlanziPage(int page)
{
    const int clamped = ((page % 4) + 4) % 4;
    if (m_ulanziPage != clamped) {
        m_ulanziPage = clamped;
        emit ulanziPageChanged(m_ulanziPage);
        refreshUlanziAndBroadcast();
    }
}

void DualProgramManager::nextUlanziPage()
{
    setUlanziPage((m_ulanziPage + 1) % 4);
}

QList<UlanziKeyVisual> DualProgramManager::buildUlanziKeyVisuals() const
{
    QList<UlanziKeyVisual> keys;
    keys.reserve(UlanziD200Hid::kKeyCount);

    ProgramBus *uBus = ulanziBus();
    ProgramBus *tBus = traditionalBus();
    const QStringList scenes = m_sharedPool ? m_sharedPool->listScenes() : QStringList();
    const QList<DskSlot> dskSlots = m_dskEngine ? m_dskEngine->slotsList() : QList<DskSlot>();
    const QString uProg = uBus ? uBus->programSceneName() : QString();
    const QString uPrev = uBus ? uBus->previewSceneName() : QString();
    const int uBusMask = (uBus && uBus->id() == BusId::Program1) ? 1 : 2;

    for (int i = 0; i < UlanziD200Hid::kKeyCount; ++i) {
        UlanziKeyVisual k;
        k.keyIndex = i;

        if (i == 13) {
            k.title = QStringLiteral("Pág %1/4").arg(m_ulanziPage + 1);
            k.subtitle = QStringLiteral("Siguiente");
            k.borderColor = QColor(120, 140, 175);
            k.fillColor = QColor(36, 44, 58);
            keys.append(k);
            continue;
        }

        if (m_ulanziPage == 0) {
            // Page 0: Escenas (0..7), Plecas rápidas (8..10), Transición (11), Traer Escena (12)
            if (i < 8) {
                if (i < scenes.size()) {
                    const QString &sc = scenes[i];
                    k.title = sc;
                    if (sc == uProg) {
                        k.subtitle = QStringLiteral("EN VIVO");
                        k.borderColor = QColor(218, 45, 45);
                        k.fillColor = QColor(75, 24, 24);
                        k.active = true;
                    } else if (sc == uPrev) {
                        k.subtitle = QStringLiteral("PREVIO");
                        k.borderColor = QColor(42, 180, 75);
                        k.fillColor = QColor(22, 60, 32);
                    } else {
                        k.subtitle = uBus && uBus->role() == BusRole::CircuitoCerrado
                                         ? QStringLiteral("CCTV")
                                         : QStringLiteral("STREAM");
                    }
                } else {
                    k.title = QStringLiteral("Escena %1").arg(i + 1);
                    k.subtitle = QStringLiteral("Vacío");
                }
            } else if (i >= 8 && i <= 10) {
                const int dIdx = i - 8;
                if (dIdx < dskSlots.size()) {
                    const auto &s = dskSlots[dIdx];
                    const bool on = (uBusMask == 1) ? s.activeP1 : s.activeP2;
                    k.title = s.name;
                    k.subtitle = on ? QStringLiteral("DSK ON") : QStringLiteral("DSK OFF");
                    k.active = on;
                    k.borderColor = on ? QColor(38, 155, 240) : QColor(75, 85, 100);
                    k.fillColor = on ? QColor(22, 55, 82) : QColor(34, 38, 46);
                } else {
                    k.title = QStringLiteral("Pleca %1").arg(dIdx + 1);
                    k.subtitle = QStringLiteral("Sin asignar");
                }
            } else if (i == 11) {
                k.title = QStringLiteral("TRANS");
                k.subtitle = QStringLiteral("Prev->Prog");
                k.borderColor = QColor(225, 155, 40);
                k.fillColor = QColor(58, 44, 22);
            } else if (i == 12) {
                k.title = QStringLiteral("Compartir");
                k.subtitle = tBus ? tBus->programSceneName() : QStringLiteral("Desde P1");
                k.borderColor = QColor(90, 175, 210);
                k.fillColor = QColor(28, 48, 58);
            }
        } else if (m_ulanziPage == 1) {
            // Page 1: DSK Plecas (0..9), Limpiar Bus (10), Limpiar Ambos (11), Mirror (12)
            if (i < 10) {
                if (i < dskSlots.size()) {
                    const auto &s = dskSlots[i];
                    const bool on = (uBusMask == 1) ? s.activeP1 : s.activeP2;
                    k.title = s.name;
                    k.subtitle = on ? QStringLiteral("ACTIVA") : QStringLiteral("INACTIVA");
                    k.active = on;
                    k.borderColor = on ? QColor(38, 155, 240) : QColor(75, 85, 100);
                    k.fillColor = on ? QColor(22, 55, 82) : QColor(34, 38, 46);
                } else {
                    k.title = QStringLiteral("DSK %1").arg(i + 1);
                    k.subtitle = QStringLiteral("Libre");
                }
            } else if (i == 10) {
                k.title = QStringLiteral("Limpiar");
                k.subtitle = uBus ? uBus->displayName() : QStringLiteral("Bus");
                k.borderColor = QColor(210, 80, 60);
            } else if (i == 11) {
                k.title = QStringLiteral("Limpiar");
                k.subtitle = QStringLiteral("Ambos DSK");
                k.borderColor = QColor(220, 45, 45);
            } else if (i == 12) {
                const bool mirror = m_sharedPool && m_sharedPool->mirrorScenesEnabled();
                k.title = QStringLiteral("Mirror");
                k.subtitle = mirror ? QStringLiteral("SYNC ON") : QStringLiteral("SYNC OFF");
                k.active = mirror;
                k.borderColor = mirror ? QColor(42, 180, 75) : QColor(80, 85, 95);
            }
        } else if (m_ulanziPage == 2) {
            // Page 2: Filtros (0..5), Exeldro DSK Hotkeys (6..9), Swap Control (12)
            if (i < m_filterPresets.size()) {
                const auto &fp = m_filterPresets[i];
                const bool on = uBus && uBus->isFilterActiveOnProgram(fp.filterName);
                k.title = fp.label;
                k.subtitle = on ? QStringLiteral("FILTRO ON") : QStringLiteral("FILTRO OFF");
                k.active = on;
                k.borderColor = on ? QColor(235, 175, 45) : QColor(75, 80, 92);
                k.fillColor = on ? QColor(65, 50, 22) : QColor(34, 37, 44);
            } else if (i >= 6 && i <= 9) {
                const auto exHotkeys = m_dskEngine ? m_dskEngine->listExeldroDskHotkeys() : QList<ExeldroHotkeyInfo>();
                const int hIdx = i - 6;
                if (hIdx < exHotkeys.size()) {
                    k.title = QStringLiteral("Exeldro %1").arg(hIdx + 1);
                    k.subtitle = exHotkeys[hIdx].description.left(14);
                    k.borderColor = QColor(145, 110, 210);
                } else {
                    k.title = QStringLiteral("Exeldro %1").arg(hIdx + 1);
                    k.subtitle = QStringLiteral("DSK Ext");
                }
            } else if (i == 12) {
                k.title = QStringLiteral("Swap Ctrl");
                k.subtitle = QStringLiteral("P1 <-> P2");
                k.borderColor = QColor(90, 175, 210);
            }
        } else {
            // Page 3: Salidas & Fuentes compartidas
            const BusId uId = uBus ? uBus->id() : BusId::Program2;
            if (i == 0) {
                const bool open = m_outputRouter && m_outputRouter->isProjectorOpen(uId);
                k.title = QStringLiteral("Proyector");
                k.subtitle = open ? QStringLiteral("ABIERTO") : QStringLiteral("CERRADO");
                k.active = open;
                k.borderColor = open ? QColor(42, 180, 75) : QColor(75, 85, 100);
            } else if (i == 1) {
                const bool st = m_outputRouter && m_outputRouter->isBusStreaming(uId);
                k.title = QStringLiteral("Stream P2");
                k.subtitle = st ? QStringLiteral("EN VIVO") : QStringLiteral("OFF");
                k.active = st;
                k.borderColor = st ? QColor(218, 45, 45) : QColor(75, 85, 100);
            } else if (i == 2) {
                const bool rec = m_outputRouter && m_outputRouter->isBusRecording(uId);
                k.title = QStringLiteral("Grabar P2");
                k.subtitle = rec ? QStringLiteral("REC") : QStringLiteral("OFF");
                k.active = rec;
                k.borderColor = rec ? QColor(218, 45, 45) : QColor(75, 85, 100);
            } else if (i == 3) {
                const bool vcam = m_outputRouter && m_outputRouter->isVirtualCameraActive();
                k.title = QStringLiteral("Cam Virtual");
                k.subtitle = vcam ? QStringLiteral("ON") : QStringLiteral("OFF");
                k.active = vcam;
                k.borderColor = vcam ? QColor(38, 155, 240) : QColor(75, 85, 100);
            } else if (i >= 4 && i <= 9) {
                const QStringList shared = m_sharedPool ? m_sharedPool->sharedSources() : QStringList();
                const int sIdx = i - 4;
                if (sIdx < shared.size()) {
                    k.title = shared[sIdx];
                    k.subtitle = QStringLiteral("Compartida");
                    k.borderColor = QColor(90, 175, 210);
                } else {
                    k.title = QStringLiteral("Fuente %1").arg(sIdx + 1);
                    k.subtitle = QStringLiteral("Libre");
                }
            }
        }

        keys.append(k);
    }

    return keys;
}

void DualProgramManager::triggerUlanziKey(int keyIndex)
{
    if (keyIndex < 0 || keyIndex >= UlanziD200Hid::kKeyCount) {
        return;
    }
    if (keyIndex == 13) {
        nextUlanziPage();
        return;
    }

    ProgramBus *uBus = ulanziBus();
    ProgramBus *tBus = traditionalBus();
    if (!uBus) {
        return;
    }
    const int uBusMask = (uBus->id() == BusId::Program1) ? 1 : 2;
    const QStringList scenes = m_sharedPool ? m_sharedPool->listScenes() : QStringList();
    const QList<DskSlot> dskSlots = m_dskEngine ? m_dskEngine->slotsList() : QList<DskSlot>();

    if (m_ulanziPage == 0) {
        if (keyIndex < 8 && keyIndex < scenes.size()) {
            uBus->transitionToScene(scenes[keyIndex]);
        } else if (keyIndex >= 8 && keyIndex <= 10) {
            const int dIdx = keyIndex - 8;
            if (dIdx < dskSlots.size() && m_dskEngine) {
                m_dskEngine->toggleSlot(dskSlots[dIdx].id, uBusMask);
            }
        } else if (keyIndex == 11) {
            uBus->transitionPreviewToProgram();
        } else if (keyIndex == 12 && m_sharedPool && tBus) {
            m_sharedPool->shareActiveScene(tBus, uBus, true);
        }
    } else if (m_ulanziPage == 1) {
        if (keyIndex < 10 && keyIndex < dskSlots.size() && m_dskEngine) {
            m_dskEngine->toggleSlot(dskSlots[keyIndex].id, uBusMask);
        } else if (keyIndex == 10 && m_dskEngine) {
            m_dskEngine->clearAll(uBusMask);
        } else if (keyIndex == 11 && m_dskEngine) {
            m_dskEngine->clearAll(3);
        } else if (keyIndex == 12 && m_sharedPool) {
            m_sharedPool->setMirrorScenesEnabled(!m_sharedPool->mirrorScenesEnabled());
        }
    } else if (m_ulanziPage == 2) {
        if (keyIndex < m_filterPresets.size()) {
            toggleFilterPresetOnBus(uBus->id(), keyIndex);
        } else if (keyIndex >= 6 && keyIndex <= 9 && m_dskEngine) {
            const auto exHotkeys = m_dskEngine->listExeldroDskHotkeys();
            const int hIdx = keyIndex - 6;
            if (hIdx < exHotkeys.size()) {
                m_dskEngine->triggerExeldroHotkey(exHotkeys[hIdx].hotkeyId);
            }
        } else if (keyIndex == 12) {
            swapControlModes();
        }
    } else {
        const BusId uId = uBus->id();
        if (keyIndex == 0 && m_outputRouter) {
            if (m_outputRouter->isProjectorOpen(uId)) {
                m_outputRouter->closeProjector(uId);
            } else {
                m_outputRouter->openProjector(uId, m_cctvMonitorIndex, m_cctvFullscreen);
            }
        } else if (keyIndex == 1 && m_outputRouter) {
            if (m_outputRouter->isBusStreaming(uId)) {
                m_outputRouter->stopBusStream(uId);
            } else {
                m_outputRouter->startBusStream(uId, m_p2StreamCfg);
            }
        } else if (keyIndex == 2 && m_outputRouter) {
            if (m_outputRouter->isBusRecording(uId)) {
                m_outputRouter->stopBusRecord(uId);
            } else {
                m_outputRouter->startBusRecord(uId, m_p2RecordCfg);
            }
        } else if (keyIndex == 3 && m_outputRouter) {
            m_outputRouter->toggleVirtualCameraForBus(uId);
        } else if (keyIndex >= 4 && keyIndex <= 9 && m_sharedPool) {
            const QStringList shared = m_sharedPool->sharedSources();
            const int sIdx = keyIndex - 4;
            if (sIdx < shared.size()) {
                // Toggle visibility on active scene of uBus
                const auto items = m_sharedPool->listSceneItems(uBus->programSceneName());
                bool newVis = true;
                for (const auto &it : items) {
                    if (it.sourceName == shared[sIdx]) {
                        newVis = !it.visible;
                        break;
                    }
                }
                m_sharedPool->toggleSourceVisibleEverywhere(shared[sIdx], newVis);
            }
        }
    }

    refreshUlanziAndBroadcast();
}

void DualProgramManager::toggleFilterPresetOnBus(BusId busId, int presetIndex)
{
    if (presetIndex < 0 || presetIndex >= m_filterPresets.size()) {
        return;
    }
    ProgramBus *bus = (busId == BusId::Program1) ? m_bus1 : m_bus2;
    if (!bus) {
        return;
    }
    const auto &fp = m_filterPresets[presetIndex];
    const bool currentlyOn = bus->isFilterActiveOnProgram(fp.filterName);
    bus->applyOrToggleFilterOnProgram(fp.filterId, fp.filterName, !currentlyOn, fp.defaultSettingsJson);
}

void DualProgramManager::onObsFrontendEvent(enum obs_frontend_event event)
{
    if (event == OBS_FRONTEND_EVENT_SCENE_CHANGED) {
        obs_source_t *cur = obs_frontend_get_current_scene();
        if (cur) {
            const char *name = obs_source_get_name(cur);
            if (name && *name) {
                const QString qName = QString::fromUtf8(name);
                if (m_bus1) m_bus1->onObsFrontendSceneChanged(qName);
                if (m_bus2) m_bus2->onObsFrontendSceneChanged(qName);
            }
            obs_source_release(cur);
        }
    } else if (event == OBS_FRONTEND_EVENT_PREVIEW_SCENE_CHANGED) {
        obs_source_t *prev = obs_frontend_get_current_preview_scene();
        if (prev) {
            const char *name = obs_source_get_name(prev);
            if (name && *name) {
                const QString qName = QString::fromUtf8(name);
                if (m_bus1) m_bus1->onObsFrontendPreviewChanged(qName);
                if (m_bus2) m_bus2->onObsFrontendPreviewChanged(qName);
            }
            obs_source_release(prev);
        }
    } else if (event == OBS_FRONTEND_EVENT_SCENE_LIST_CHANGED ||
               event == OBS_FRONTEND_EVENT_SCENE_COLLECTION_CHANGED) {
        refreshUlanziAndBroadcast();
    } else if (event == OBS_FRONTEND_EVENT_EXIT) {
        shutdown();
    }
}

void DualProgramManager::registerHotkeys()
{
    auto addHk = [this](const char *name, const char *desc, std::function<void()> fn) {
        auto *cb = new std::function<void()>(std::move(fn));
        obs_hotkey_id id = obs_hotkey_register_frontend(
            name,
            desc,
            [](void *data, obs_hotkey_id, obs_hotkey_t *, bool pressed) {
                if (pressed && data) {
                    (*static_cast<std::function<void()> *>(data))();
                }
            },
            cb);
        m_hotkeyIds.push_back(id);
    };

    addHk("dual_program.swap_control", "Dual Program: Intercambiar Control (Tradicional <-> Ulanzi D200)",
          [this]() { QMetaObject::invokeMethod(this, [this]() { swapControlModes(); }, Qt::QueuedConnection); });
    addHk("dual_program.share_to_cctv", "Dual Program: Compartir Escena Stream -> Circuito Cerrado",
          [this]() {
              QMetaObject::invokeMethod(this, [this]() {
                  if (m_sharedPool) m_sharedPool->shareActiveScene(streamingBus(), cctvBus(), true);
              }, Qt::QueuedConnection);
          });
    addHk("dual_program.toggle_cctv_projector", "Dual Program: Abrir/Cerrar Proyector Circuito Cerrado",
          [this]() {
              QMetaObject::invokeMethod(this, [this]() {
                  if (!m_outputRouter || !cctvBus()) return;
                  const BusId id = cctvBus()->id();
                  if (m_outputRouter->isProjectorOpen(id)) m_outputRouter->closeProjector(id);
                  else m_outputRouter->openProjector(id, m_cctvMonitorIndex, m_cctvFullscreen);
              }, Qt::QueuedConnection);
          });
    addHk("dual_program.clear_all_dsk", "Dual Program: Limpiar todas las Plecas DSK",
          [this]() {
              QMetaObject::invokeMethod(this, [this]() {
                  if (m_dskEngine) m_dskEngine->clearAll(3);
              }, Qt::QueuedConnection);
          });
    addHk("dual_program.ulanzi_next_page", "Dual Program: Ulanzi D200 Siguiente Página",
          [this]() { QMetaObject::invokeMethod(this, [this]() { nextUlanziPage(); }, Qt::QueuedConnection); });
}

void DualProgramManager::unregisterHotkeys()
{
    for (obs_hotkey_id id : m_hotkeyIds) {
        obs_hotkey_unregister(id);
    }
    m_hotkeyIds.clear();
}

void DualProgramManager::handleBridgeCommand(const QString &jsonCmd)
{
    const QJsonDocument doc = QJsonDocument::fromJson(jsonCmd.toUtf8());
    if (!doc.isObject()) {
        return;
    }
    const QJsonObject obj = doc.object();
    const QString action = obj.value(QStringLiteral("action")).toString();

    if (action == QStringLiteral("switch_scene")) {
        const int busNum = obj.value(QStringLiteral("bus")).toInt(2);
        const QString scene = obj.value(QStringLiteral("scene")).toString();
        const bool tr = obj.value(QStringLiteral("transition")).toBool(true);
        ProgramBus *bus = (busNum == 1) ? m_bus1 : m_bus2;
        if (bus && !scene.isEmpty()) {
            if (tr) bus->transitionToScene(scene);
            else bus->cutToScene(scene);
        }
    } else if (action == QStringLiteral("dsk_toggle") && m_dskEngine) {
        const QString slotId = obj.value(QStringLiteral("slot")).toString();
        const int mask = obj.value(QStringLiteral("bus_mask")).toInt(3);
        m_dskEngine->toggleSlot(slotId, mask);
    } else if (action == QStringLiteral("dsk_set") && m_dskEngine) {
        const QString slotId = obj.value(QStringLiteral("slot")).toString();
        const bool active = obj.value(QStringLiteral("active")).toBool(true);
        const int mask = obj.value(QStringLiteral("bus_mask")).toInt(3);
        m_dskEngine->setSlotActive(slotId, active, mask);
    } else if (action == QStringLiteral("share_scene") && m_sharedPool) {
        const int from = obj.value(QStringLiteral("from")).toInt(1);
        const int to = obj.value(QStringLiteral("to")).toInt(2);
        m_sharedPool->shareActiveScene(from == 1 ? m_bus1 : m_bus2, to == 1 ? m_bus1 : m_bus2, true);
    } else if (action == QStringLiteral("swap_control")) {
        swapControlModes();
    } else if (action == QStringLiteral("ulanzi_key")) {
        triggerUlanziKey(obj.value(QStringLiteral("key")).toInt(-1));
    } else if (action == QStringLiteral("ulanzi_page")) {
        setUlanziPage(obj.value(QStringLiteral("page")).toInt(0));
    } else if (action == QStringLiteral("filter_toggle")) {
        const int busNum = obj.value(QStringLiteral("bus")).toInt(2);
        const QString filterId = obj.value(QStringLiteral("filter_id")).toString();
        const QString name = obj.value(QStringLiteral("name")).toString();
        ProgramBus *bus = (busNum == 1) ? m_bus1 : m_bus2;
        if (bus && !filterId.isEmpty() && !name.isEmpty()) {
            const bool cur = bus->isFilterActiveOnProgram(name);
            bus->applyOrToggleFilterOnProgram(filterId, name, !cur);
        }
    }
}

QString DualProgramManager::buildStatusJson() const
{
    QJsonObject root;
    auto serializeBus = [](ProgramBus *b) {
        QJsonObject o;
        if (!b) return o;
        o[QStringLiteral("program")] = b->programSceneName();
        o[QStringLiteral("preview")] = b->previewSceneName();
        o[QStringLiteral("role")] = (b->role() == BusRole::Streaming) ? QStringLiteral("streaming") : QStringLiteral("cctv");
        o[QStringLiteral("control")] = (b->controlMode() == ControlMode::TraditionalScenes) ? QStringLiteral("traditional") : QStringLiteral("ulanzi_d200");
        o[QStringLiteral("transition")] = b->transitionId();
        o[QStringLiteral("duration_ms")] = b->transitionDurationMs();
        return o;
    };
    root[QStringLiteral("program1")] = serializeBus(m_bus1);
    root[QStringLiteral("program2")] = serializeBus(m_bus2);
    root[QStringLiteral("ulanzi_page")] = m_ulanziPage;
    root[QStringLiteral("ulanzi_hid_connected")] = m_ulanziHid ? m_ulanziHid->isConnected() : false;

    QJsonArray dskArr;
    if (m_dskEngine) {
        for (const auto &s : m_dskEngine->slotsList()) {
            QJsonObject d;
            d[QStringLiteral("id")] = s.id;
            d[QStringLiteral("name")] = s.name;
            d[QStringLiteral("source")] = s.sourceName;
            d[QStringLiteral("target")] = static_cast<int>(s.target);
            d[QStringLiteral("active_p1")] = s.activeP1;
            d[QStringLiteral("active_p2")] = s.activeP2;
            dskArr.append(d);
        }
    }
    root[QStringLiteral("dsk")] = dskArr;

    return QString::fromUtf8(QJsonDocument(root).toJson(QJsonDocument::Compact));
}

void DualProgramManager::refreshUlanziAndBroadcast()
{
    const QString state = buildStatusJson();
    if (m_wsBridge) {
        m_wsBridge->broadcastStateJson(state);
    }
    if (m_ulanziHid && m_ulanziHid->isConnected()) {
        m_ulanziHid->updateKeyVisuals(buildUlanziKeyVisuals());
    }
    emit stateUpdated();
}

void DualProgramManager::saveConfig()
{
    char *cfgPathRaw = obs_module_config_path("dual-program-config.json");
    if (!cfgPathRaw) {
        return;
    }
    const QString cfgPath = QString::fromUtf8(cfgPathRaw);
    bfree(cfgPathRaw);

    QFileInfo fi(cfgPath);
    QDir().mkpath(fi.absolutePath());

    QJsonObject root;
    if (m_bus1) {
        root[QStringLiteral("bus1_role")] = static_cast<int>(m_bus1->role());
        root[QStringLiteral("bus1_ctrl")] = static_cast<int>(m_bus1->controlMode());
        root[QStringLiteral("bus1_transition")] = m_bus1->transitionId();
        root[QStringLiteral("bus1_duration")] = m_bus1->transitionDurationMs();
    }
    if (m_bus2) {
        root[QStringLiteral("bus2_role")] = static_cast<int>(m_bus2->role());
        root[QStringLiteral("bus2_ctrl")] = static_cast<int>(m_bus2->controlMode());
        root[QStringLiteral("bus2_transition")] = m_bus2->transitionId();
        root[QStringLiteral("bus2_duration")] = m_bus2->transitionDurationMs();
    }
    if (m_sharedPool) {
        root[QStringLiteral("mirror_scenes")] = m_sharedPool->mirrorScenesEnabled();
        root[QStringLiteral("shared_sources")] = QJsonArray::fromStringList(m_sharedPool->sharedSources());
    }
    if (m_dskEngine) {
        root[QStringLiteral("dsk_json")] = m_dskEngine->serializeToJson();
    }
    root[QStringLiteral("p2_rtmp_url")] = m_p2StreamCfg.rtmpUrl;
    root[QStringLiteral("p2_stream_key")] = m_p2StreamCfg.streamKey;
    root[QStringLiteral("p2_bitrate")] = m_p2StreamCfg.videoBitrateKbps;
    root[QStringLiteral("p2_encoder")] = m_p2StreamCfg.encoderId;
    root[QStringLiteral("p2_rec_folder")] = m_p2RecordCfg.outputFolder;
    root[QStringLiteral("cctv_monitor")] = m_cctvMonitorIndex;
    root[QStringLiteral("cctv_fullscreen")] = m_cctvFullscreen;

    QFile file(cfgPath);
    if (file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        file.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
        file.close();
    }
}

void DualProgramManager::loadConfig()
{
    char *cfgPathRaw = obs_module_config_path("dual-program-config.json");
    if (!cfgPathRaw) {
        return;
    }
    const QString cfgPath = QString::fromUtf8(cfgPathRaw);
    bfree(cfgPathRaw);

    QFile file(cfgPath);
    if (!file.open(QIODevice::ReadOnly)) {
        return;
    }
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    file.close();
    if (!doc.isObject()) {
        return;
    }

    const QJsonObject root = doc.object();
    if (m_bus1) {
        m_bus1->setRole(static_cast<BusRole>(root.value(QStringLiteral("bus1_role")).toInt(0)));
        m_bus1->setControlMode(static_cast<ControlMode>(root.value(QStringLiteral("bus1_ctrl")).toInt(0)));
        m_bus1->setTransitionId(root.value(QStringLiteral("bus1_transition")).toString(QStringLiteral("fade_transition")));
        m_bus1->setTransitionDurationMs(root.value(QStringLiteral("bus1_duration")).toInt(350));
    }
    if (m_bus2) {
        m_bus2->setRole(static_cast<BusRole>(root.value(QStringLiteral("bus2_role")).toInt(1)));
        m_bus2->setControlMode(static_cast<ControlMode>(root.value(QStringLiteral("bus2_ctrl")).toInt(1)));
        m_bus2->setTransitionId(root.value(QStringLiteral("bus2_transition")).toString(QStringLiteral("fade_transition")));
        m_bus2->setTransitionDurationMs(root.value(QStringLiteral("bus2_duration")).toInt(350));
    }
    if (m_sharedPool) {
        m_sharedPool->setMirrorScenesEnabled(root.value(QStringLiteral("mirror_scenes")).toBool(false));
        QStringList shared;
        for (const QJsonValue &v : root.value(QStringLiteral("shared_sources")).toArray()) {
            shared.append(v.toString());
        }
        m_sharedPool->setSharedSources(shared);
    }
    if (m_dskEngine && root.contains(QStringLiteral("dsk_json"))) {
        m_dskEngine->loadFromJson(root.value(QStringLiteral("dsk_json")).toString());
    }

    m_p2StreamCfg.rtmpUrl = root.value(QStringLiteral("p2_rtmp_url")).toString(m_p2StreamCfg.rtmpUrl);
    m_p2StreamCfg.streamKey = root.value(QStringLiteral("p2_stream_key")).toString();
    m_p2StreamCfg.videoBitrateKbps = root.value(QStringLiteral("p2_bitrate")).toInt(4500);
    m_p2StreamCfg.encoderId = root.value(QStringLiteral("p2_encoder")).toString(QStringLiteral("obs_x264"));
    m_p2RecordCfg.outputFolder = root.value(QStringLiteral("p2_rec_folder")).toString();
    m_cctvMonitorIndex = root.value(QStringLiteral("cctv_monitor")).toInt(0);
    m_cctvFullscreen = root.value(QStringLiteral("cctv_fullscreen")).toBool(true);
}

} // namespace DualProgram
