#pragma once

#include "program-bus.h"
#include "shared-pool.h"
#include "dsk-engine.h"
#include "output-router.h"
#include "../ulanzi/ulanzi-d200-hid.h"
#include "../ulanzi/ulanzi-ws-bridge.h"

#include <obs-frontend-api.h>
#include <QList>
#include <QObject>
#include <QString>
#include <vector>

namespace DualProgram {

struct QuickFilterPreset {
    QString label;
    QString filterId;
    QString filterName;
    QString defaultSettingsJson;
};

class DualProgramManager : public QObject {
    Q_OBJECT

public:
    explicit DualProgramManager(QObject *parent = nullptr);
    ~DualProgramManager() override;

    bool initialize();
    void shutdown();

    ProgramBus *bus1() const { return m_bus1; }
    ProgramBus *bus2() const { return m_bus2; }
    SharedPool *sharedPool() const { return m_sharedPool; }
    DskEngine *dskEngine() const { return m_dskEngine; }
    OutputRouter *outputRouter() const { return m_outputRouter; }
    UlanziD200Hid *ulanziHid() const { return m_ulanziHid; }
    UlanziWsBridge *wsBridge() const { return m_wsBridge; }

    ProgramBus *traditionalBus() const;
    ProgramBus *ulanziBus() const;
    ProgramBus *streamingBus() const;
    ProgramBus *cctvBus() const;

    void swapControlModes();
    void swapRoles();

    int ulanziPage() const { return m_ulanziPage; }
    void setUlanziPage(int page);
    void nextUlanziPage();
    QList<UlanziKeyVisual> buildUlanziKeyVisuals() const;
    void triggerUlanziKey(int keyIndex);

    QList<QuickFilterPreset> quickFilterPresets() const { return m_filterPresets; }
    void toggleFilterPresetOnBus(BusId busId, int presetIndex);

    void onObsFrontendEvent(enum obs_frontend_event event);

    void saveConfig();
    void loadConfig();

    QString buildStatusJson() const;
    void refreshUlanziAndBroadcast();

    // Persistent output settings
    StreamOutputConfig p2StreamConfig() const { return m_p2StreamCfg; }
    void setP2StreamConfig(const StreamOutputConfig &cfg) { m_p2StreamCfg = cfg; }
    RecordOutputConfig p2RecordConfig() const { return m_p2RecordCfg; }
    void setP2RecordConfig(const RecordOutputConfig &cfg) { m_p2RecordCfg = cfg; }
    int cctvMonitorIndex() const { return m_cctvMonitorIndex; }
    void setCctvMonitorIndex(int idx) { m_cctvMonitorIndex = idx; }
    bool cctvFullscreen() const { return m_cctvFullscreen; }
    void setCctvFullscreen(bool fs) { m_cctvFullscreen = fs; }

signals:
    void stateUpdated();
    void ulanziPageChanged(int page);

private:
    void initFilterPresets();
    void registerHotkeys();
    void unregisterHotkeys();
    void handleBridgeCommand(const QString &jsonCmd);

    ProgramBus *m_bus1 = nullptr;
    ProgramBus *m_bus2 = nullptr;
    SharedPool *m_sharedPool = nullptr;
    DskEngine *m_dskEngine = nullptr;
    OutputRouter *m_outputRouter = nullptr;
    UlanziD200Hid *m_ulanziHid = nullptr;
    UlanziWsBridge *m_wsBridge = nullptr;

    int m_ulanziPage = 0; // 0: Escenas, 1: Plecas DSK, 2: Filtros, 3: Salidas/Fuentes
    QList<QuickFilterPreset> m_filterPresets;
    std::vector<obs_hotkey_id> m_hotkeyIds;

    StreamOutputConfig m_p2StreamCfg;
    RecordOutputConfig m_p2RecordCfg;
    int m_cctvMonitorIndex = 0;
    bool m_cctvFullscreen = true;
    bool m_initialized = false;
};

} // namespace DualProgram
