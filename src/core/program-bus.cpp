#include "program-bus.h"

#include <obs-frontend-api.h>
#include <util/platform.h>

namespace DualProgram {

namespace {
constexpr int kMaxDskOverlayChannels = 12;
}

ProgramBus::ProgramBus(BusId id, BusRole role, ControlMode controlMode, QObject *parent)
    : QObject(parent), m_id(id), m_role(role), m_controlMode(controlMode)
{
    m_syncToObsMain = (controlMode == ControlMode::TraditionalScenes);
}

ProgramBus::~ProgramBus()
{
    shutdown();
}

bool ProgramBus::initialize()
{
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_view) {
        return true;
    }

    m_view = obs_view_create();
    if (!m_view) {
        blog(LOG_ERROR, "[obs-dual-program] Failed to create obs_view for %s",
             qUtf8Printable(displayName()));
        return false;
    }

    struct obs_video_info ovi = {};
    if (!obs_get_video_info(&ovi)) {
        blog(LOG_WARNING, "[obs-dual-program] obs_get_video_info failed; using fallback 1920x1080@30");
        ovi.fps_num = 30;
        ovi.fps_den = 1;
        ovi.base_width = 1920;
        ovi.base_height = 1080;
        ovi.output_width = 1920;
        ovi.output_height = 1080;
        ovi.output_format = VIDEO_FORMAT_NV12;
        ovi.colorspace = VIDEO_CS_709;
        ovi.range = VIDEO_RANGE_PARTIAL;
        ovi.scale_type = OBS_SCALE_BICUBIC;
    }

    m_video = obs_view_add2(m_view, &ovi);
    if (!m_video) {
        blog(LOG_ERROR, "[obs-dual-program] obs_view_add2 failed for %s",
             qUtf8Printable(displayName()));
        obs_view_destroy(m_view);
        m_view = nullptr;
        return false;
    }

    ensureTransitionSource();

    // Seed with OBS current scene if available
    obs_source_t *current = obs_frontend_get_current_scene();
    if (current) {
        const char *name = obs_source_get_name(current);
        if (name && *name) {
            m_programSceneName = QString::fromUtf8(name);
            m_previewSceneName = m_programSceneName;
            if (m_mainTransition) {
                obs_transition_set(m_mainTransition, current);
            }
        }
        obs_source_release(current);
    }

    blog(LOG_INFO, "[obs-dual-program] Initialized %s (%dx%d)",
         qUtf8Printable(displayName()), ovi.base_width, ovi.base_height);
    return true;
}

void ProgramBus::shutdown()
{
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_view) {
        for (int i = 0; i <= kMaxDskOverlayChannels; ++i) {
            obs_view_set_source(m_view, static_cast<uint32_t>(i), nullptr);
        }
        obs_view_remove(m_view);
        obs_view_destroy(m_view);
        m_view = nullptr;
        m_video = nullptr;
    }

    if (m_mainTransition) {
        obs_source_release(m_mainTransition);
        m_mainTransition = nullptr;
    }
}

QString ProgramBus::displayName() const
{
    return (m_id == BusId::Program1) ? QStringLiteral("Program 1") : QStringLiteral("Program 2");
}

void ProgramBus::setRole(BusRole role)
{
    if (m_role != role) {
        m_role = role;
        emit roleChanged(role);
    }
}

void ProgramBus::setControlMode(ControlMode mode)
{
    if (m_controlMode != mode) {
        m_controlMode = mode;
        m_syncToObsMain = (mode == ControlMode::TraditionalScenes);
        emit controlModeChanged(mode);
    }
}

void ProgramBus::setSyncToObsMainProgram(bool sync)
{
    m_syncToObsMain = sync;
}

void ProgramBus::ensureTransitionSource()
{
    if (m_mainTransition) {
        return;
    }
    const QByteArray idBytes = m_transitionId.toUtf8();
    const QString trName = QStringLiteral("DualProgram_%1_Transition").arg(
        m_id == BusId::Program1 ? QStringLiteral("P1") : QStringLiteral("P2"));
    m_mainTransition = obs_source_create_private(idBytes.constData(), trName.toUtf8().constData(), nullptr);
    if (!m_mainTransition) {
        m_mainTransition = obs_source_create_private("cut_transition", trName.toUtf8().constData(), nullptr);
    }
    if (m_mainTransition && m_view) {
        obs_view_set_source(m_view, 0, m_mainTransition);
    }
}

obs_source_t *ProgramBus::findSceneSourceByName(const QString &name) const
{
    if (name.isEmpty()) {
        return nullptr;
    }
    obs_source_t *src = obs_get_source_by_name(name.toUtf8().constData());
    return src; // caller must obs_source_release
}

void ProgramBus::setPreviewScene(const QString &sceneName)
{
    if (sceneName.isEmpty()) {
        return;
    }
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_previewSceneName == sceneName) {
            return;
        }
        m_previewSceneName = sceneName;
    }

    if (m_syncToObsMain && obs_frontend_preview_program_mode_active()) {
        obs_source_t *src = findSceneSourceByName(sceneName);
        if (src) {
            obs_frontend_set_current_preview_scene(src);
            obs_source_release(src);
        }
    }

    emit previewSceneChanged(sceneName);
}

QString ProgramBus::previewSceneName() const
{
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_previewSceneName;
}

QString ProgramBus::programSceneName() const
{
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_programSceneName;
}

void ProgramBus::cutToScene(const QString &sceneName)
{
    if (sceneName.isEmpty()) {
        return;
    }

    obs_source_t *target = findSceneSourceByName(sceneName);
    if (!target) {
        return;
    }

    {
        std::lock_guard<std::mutex> lock(m_mutex);
        ensureTransitionSource();
        if (m_mainTransition) {
            obs_transition_set(m_mainTransition, target);
        }
        m_programSceneName = sceneName;
    }

    if (m_syncToObsMain) {
        obs_frontend_set_current_scene(target);
    }

    obs_source_release(target);
    emit programSceneChanged(sceneName);
}

void ProgramBus::transitionToScene(const QString &sceneName)
{
    if (sceneName.isEmpty()) {
        return;
    }

    obs_source_t *target = findSceneSourceByName(sceneName);
    if (!target) {
        return;
    }

    {
        std::lock_guard<std::mutex> lock(m_mutex);
        ensureTransitionSource();
        if (m_mainTransition) {
            if (m_transitionId == QStringLiteral("cut_transition")) {
                obs_transition_set(m_mainTransition, target);
            } else {
                obs_transition_start(
                    m_mainTransition,
                    OBS_TRANSITION_MODE_AUTO,
                    static_cast<uint32_t>(m_transitionDurationMs),
                    target);
            }
        }
        m_programSceneName = sceneName;
    }

    if (m_syncToObsMain) {
        obs_frontend_set_current_scene(target);
    }

    obs_source_release(target);
    emit programSceneChanged(sceneName);
}

void ProgramBus::transitionPreviewToProgram()
{
    QString preview;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        preview = m_previewSceneName;
    }
    if (!preview.isEmpty()) {
        transitionToScene(preview);
    }
}

void ProgramBus::setTransitionId(const QString &transitionId)
{
    if (transitionId.isEmpty()) {
        return;
    }

    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_transitionId == transitionId && m_mainTransition) {
        return;
    }
    m_transitionId = transitionId;

    obs_source_t *currentActive = nullptr;
    if (m_mainTransition) {
        currentActive = obs_transition_get_active_source(m_mainTransition);
        if (m_view) {
            obs_view_set_source(m_view, 0, nullptr);
        }
        obs_source_release(m_mainTransition);
        m_mainTransition = nullptr;
    }

    ensureTransitionSource();
    if (m_mainTransition && currentActive) {
        obs_transition_set(m_mainTransition, currentActive);
    } else if (m_mainTransition && !m_programSceneName.isEmpty()) {
        obs_source_t *scene = findSceneSourceByName(m_programSceneName);
        if (scene) {
            obs_transition_set(m_mainTransition, scene);
            obs_source_release(scene);
        }
    }

    if (currentActive) {
        obs_source_release(currentActive);
    }
}

void ProgramBus::setTransitionDurationMs(int ms)
{
    m_transitionDurationMs = (ms < 0) ? 0 : ms;
}

void ProgramBus::setDskChannelSource(int slotIndex, obs_source_t *source)
{
    if (!m_view || slotIndex < 0 || slotIndex >= kMaxDskOverlayChannels) {
        return;
    }
    obs_view_set_source(m_view, static_cast<uint32_t>(1 + slotIndex), source);
}

void ProgramBus::clearDskChannels()
{
    if (!m_view) {
        return;
    }
    for (int i = 0; i < kMaxDskOverlayChannels; ++i) {
        obs_view_set_source(m_view, static_cast<uint32_t>(1 + i), nullptr);
    }
}

void ProgramBus::applyOrToggleFilterOnProgram(const QString &filterId, const QString &filterDisplayName,
                                              bool enable, const QString &settingsJson)
{
    const QString sceneName = programSceneName();
    obs_source_t *sceneSrc = findSceneSourceByName(sceneName);
    if (!sceneSrc) {
        return;
    }

    const QByteArray nameBytes = filterDisplayName.toUtf8();
    obs_source_t *existing = obs_source_get_filter_by_name(sceneSrc, nameBytes.constData());
    if (!existing && enable) {
        obs_data_t *settings = nullptr;
        if (!settingsJson.isEmpty()) {
            settings = obs_data_create_from_json(settingsJson.toUtf8().constData());
        }
        obs_source_t *created = obs_source_create(filterId.toUtf8().constData(),
                                                  nameBytes.constData(),
                                                  settings,
                                                  nullptr);
        if (settings) {
            obs_data_release(settings);
        }
        if (created) {
            obs_source_filter_add(sceneSrc, created);
            obs_source_set_enabled(created, true);
            obs_source_release(created);
        }
    } else if (existing) {
        obs_source_set_enabled(existing, enable);
        obs_source_release(existing);
    }

    obs_source_release(sceneSrc);
    emit filtersChanged();
}

bool ProgramBus::isFilterActiveOnProgram(const QString &filterDisplayName) const
{
    const QString sceneName = programSceneName();
    obs_source_t *sceneSrc = findSceneSourceByName(sceneName);
    if (!sceneSrc) {
        return false;
    }
    obs_source_t *filter = obs_source_get_filter_by_name(sceneSrc, filterDisplayName.toUtf8().constData());
    bool enabled = false;
    if (filter) {
        enabled = obs_source_enabled(filter);
        obs_source_release(filter);
    }
    obs_source_release(sceneSrc);
    return enabled;
}

QStringList ProgramBus::activeProgramFilters() const
{
    QStringList result;
    const QString sceneName = programSceneName();
    obs_source_t *sceneSrc = findSceneSourceByName(sceneName);
    if (!sceneSrc) {
        return result;
    }

    obs_source_enum_filters(
        sceneSrc,
        [](obs_source_t *, obs_source_t *filter, void *param) {
            auto *list = static_cast<QStringList *>(param);
            if (filter && obs_source_enabled(filter)) {
                const char *n = obs_source_get_name(filter);
                if (n && *n) {
                    list->append(QString::fromUtf8(n));
                }
            }
        },
        &result);

    obs_source_release(sceneSrc);
    return result;
}

void ProgramBus::onObsFrontendSceneChanged(const QString &sceneName)
{
    if (!m_syncToObsMain || sceneName.isEmpty()) {
        return;
    }

    obs_source_t *target = findSceneSourceByName(sceneName);
    if (!target) {
        return;
    }

    {
        std::lock_guard<std::mutex> lock(m_mutex);
        ensureTransitionSource();
        if (m_mainTransition) {
            obs_transition_set(m_mainTransition, target);
        }
        m_programSceneName = sceneName;
    }

    obs_source_release(target);
    emit programSceneChanged(sceneName);
}

void ProgramBus::onObsFrontendPreviewChanged(const QString &sceneName)
{
    if (!m_syncToObsMain || sceneName.isEmpty()) {
        return;
    }

    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_previewSceneName == sceneName) {
            return;
        }
        m_previewSceneName = sceneName;
    }
    emit previewSceneChanged(sceneName);
}

} // namespace DualProgram
