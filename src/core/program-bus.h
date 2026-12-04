#pragma once

#include <obs.h>
#include <QObject>
#include <QString>
#include <QStringList>
#include <mutex>

namespace DualProgram {

enum class BusId {
    Program1 = 0,
    Program2 = 1
};

enum class BusRole {
    Streaming = 0,
    CircuitoCerrado = 1
};

enum class ControlMode {
    TraditionalScenes = 0,
    UlanziD200 = 1
};

struct BusFilterPreset {
    QString name;
    QString filterId;     // e.g. "color_filter_v2", "blur_filter", "chroma_key_filter_v2", "crop_filter"
    bool enabled = false;
    QString settingsJson;
};

class ProgramBus : public QObject {
    Q_OBJECT

public:
    explicit ProgramBus(BusId id, BusRole role, ControlMode controlMode, QObject *parent = nullptr);
    ~ProgramBus() override;

    bool initialize();
    void shutdown();

    BusId id() const { return m_id; }
    QString displayName() const;

    BusRole role() const { return m_role; }
    void setRole(BusRole role);

    ControlMode controlMode() const { return m_controlMode; }
    void setControlMode(ControlMode mode);

    bool syncToObsMainProgram() const { return m_syncToObsMain; }
    void setSyncToObsMainProgram(bool sync);

    obs_view_t *view() const { return m_view; }
    video_t *video() const { return m_video; }

    // Scene selection & transitions
    void setPreviewScene(const QString &sceneName);
    QString previewSceneName() const;

    void cutToScene(const QString &sceneName);
    void transitionToScene(const QString &sceneName);
    void transitionPreviewToProgram();
    QString programSceneName() const;

    // Transition configuration
    QString transitionId() const { return m_transitionId; }
    void setTransitionId(const QString &transitionId);
    int transitionDurationMs() const { return m_transitionDurationMs; }
    void setTransitionDurationMs(int ms);

    // DSK overlay channels on this bus's obs_view_t (channels 1..MAX_DSK_CHANNELS)
    void setDskChannelSource(int slotIndex, obs_source_t *source);
    void clearDskChannels();

    // Bus-level effects / filters applied to the active program scene or bus wrapper
    void applyOrToggleFilterOnProgram(const QString &filterId, const QString &filterDisplayName,
                                      bool enable, const QString &settingsJson = QString());
    bool isFilterActiveOnProgram(const QString &filterDisplayName) const;
    QStringList activeProgramFilters() const;

    // Called when OBS main program scene changes externally
    void onObsFrontendSceneChanged(const QString &sceneName);
    void onObsFrontendPreviewChanged(const QString &sceneName);

signals:
    void programSceneChanged(const QString &sceneName);
    void previewSceneChanged(const QString &sceneName);
    void roleChanged(BusRole role);
    void controlModeChanged(ControlMode mode);
    void filtersChanged();

private:
    obs_source_t *findSceneSourceByName(const QString &name) const;
    void ensureTransitionSource();

    BusId m_id;
    BusRole m_role;
    ControlMode m_controlMode;
    bool m_syncToObsMain = false;

    obs_view_t *m_view = nullptr;
    video_t *m_video = nullptr;
    obs_source_t *m_mainTransition = nullptr;

    QString m_transitionId = QStringLiteral("fade_transition");
    int m_transitionDurationMs = 350;

    QString m_programSceneName;
    QString m_previewSceneName;
    mutable std::mutex m_mutex;
};

} // namespace DualProgram
