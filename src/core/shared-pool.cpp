#include "shared-pool.h"

#include <obs-frontend-api.h>
#include <obs.h>

namespace DualProgram {

SharedPool::SharedPool(QObject *parent)
    : QObject(parent)
{
}

QStringList SharedPool::listScenes() const
{
    QStringList result;
    struct obs_frontend_source_list scenes = {};
    obs_frontend_get_scenes(&scenes);
    for (size_t i = 0; i < scenes.sources.num; ++i) {
        obs_source_t *src = scenes.sources.array[i];
        const char *name = obs_source_get_name(src);
        if (name && *name) {
            result.append(QString::fromUtf8(name));
        }
    }
    obs_frontend_source_list_free(&scenes);
    return result;
}

QStringList SharedPool::listSources() const
{
    QStringList result;
    obs_enum_sources(
        [](void *param, obs_source_t *src) -> bool {
            auto *list = static_cast<QStringList *>(param);
            if (!src) {
                return true;
            }
            const enum obs_source_type type = obs_source_get_type(src);
            if (type == OBS_SOURCE_TYPE_INPUT) {
                const char *name = obs_source_get_name(src);
                if (name && *name) {
                    list->append(QString::fromUtf8(name));
                }
            }
            return true;
        },
        &result);
    return result;
}

QList<SceneItemInfo> SharedPool::listSceneItems(const QString &sceneName) const
{
    QList<SceneItemInfo> items;
    if (sceneName.isEmpty()) {
        return items;
    }

    obs_source_t *sceneSrc = obs_get_source_by_name(sceneName.toUtf8().constData());
    if (!sceneSrc) {
        return items;
    }

    obs_scene_t *scene = obs_scene_from_source(sceneSrc);
    if (scene) {
        struct EnumCtx {
            QList<SceneItemInfo> *out;
            const QSet<QString> *sharedSet;
        } ctx{&items, &m_sharedSources};

        obs_scene_enum_items(
            scene,
            [](obs_scene_t *, obs_sceneitem_t *item, void *param) -> bool {
                auto *c = static_cast<EnumCtx *>(param);
                obs_source_t *src = obs_sceneitem_get_source(item);
                if (!src) {
                    return true;
                }
                SceneItemInfo info;
                info.itemId = obs_sceneitem_get_id(item);
                const char *name = obs_source_get_name(src);
                const char *id = obs_source_get_id(src);
                info.sourceName = name ? QString::fromUtf8(name) : QString();
                info.sourceId = id ? QString::fromUtf8(id) : QString();
                info.visible = obs_sceneitem_visible(item);
                info.muted = obs_source_muted(src);
                info.isShared = c->sharedSet->contains(info.sourceName);
                c->out->append(info);
                return true;
            },
            &ctx);
    }

    obs_source_release(sceneSrc);
    return items;
}

bool SharedPool::createScene(const QString &sceneName)
{
    if (sceneName.trimmed().isEmpty()) {
        return false;
    }
    obs_source_t *existing = obs_get_source_by_name(sceneName.toUtf8().constData());
    if (existing) {
        obs_source_release(existing);
        return false;
    }
    obs_scene_t *scene = obs_scene_create(sceneName.toUtf8().constData());
    if (!scene) {
        return false;
    }
    obs_scene_release(scene);
    emit inventoryChanged();
    return true;
}

bool SharedPool::addExistingSourceToScene(const QString &sceneName, const QString &sourceName, bool visible)
{
    if (sceneName.isEmpty() || sourceName.isEmpty()) {
        return false;
    }

    obs_source_t *sceneSrc = obs_get_source_by_name(sceneName.toUtf8().constData());
    obs_source_t *itemSrc = obs_get_source_by_name(sourceName.toUtf8().constData());
    if (!sceneSrc || !itemSrc) {
        if (sceneSrc) obs_source_release(sceneSrc);
        if (itemSrc) obs_source_release(itemSrc);
        return false;
    }

    bool ok = false;
    obs_scene_t *scene = obs_scene_from_source(sceneSrc);
    if (scene) {
        obs_sceneitem_t *item = obs_scene_add(scene, itemSrc);
        if (item) {
            obs_sceneitem_set_visible(item, visible);
            ok = true;
        }
    }

    obs_source_release(itemSrc);
    obs_source_release(sceneSrc);

    if (ok) {
        emit inventoryChanged();
    }
    return ok;
}

bool SharedPool::removeSceneItem(const QString &sceneName, int64_t itemId)
{
    obs_source_t *sceneSrc = obs_get_source_by_name(sceneName.toUtf8().constData());
    if (!sceneSrc) {
        return false;
    }
    bool ok = false;
    obs_scene_t *scene = obs_scene_from_source(sceneSrc);
    if (scene) {
        obs_sceneitem_t *item = obs_scene_find_sceneitem_by_id(scene, itemId);
        if (item) {
            obs_sceneitem_remove(item);
            ok = true;
        }
    }
    obs_source_release(sceneSrc);
    if (ok) {
        emit inventoryChanged();
    }
    return ok;
}

bool SharedPool::moveSceneItem(const QString &sceneName, int64_t itemId, bool up)
{
    obs_source_t *sceneSrc = obs_get_source_by_name(sceneName.toUtf8().constData());
    if (!sceneSrc) {
        return false;
    }
    bool ok = false;
    obs_scene_t *scene = obs_scene_from_source(sceneSrc);
    if (scene) {
        obs_sceneitem_t *item = obs_scene_find_sceneitem_by_id(scene, itemId);
        if (item) {
            // OBS list displays top-most layer first; moving "up" in UI means OBS_ORDER_MOVE_UP
            obs_sceneitem_set_order(item, up ? OBS_ORDER_MOVE_UP : OBS_ORDER_MOVE_DOWN);
            ok = true;
        }
    }
    obs_source_release(sceneSrc);
    if (ok) {
        emit inventoryChanged();
    }
    return ok;
}

bool SharedPool::setSceneItemVisible(const QString &sceneName, int64_t itemId, bool visible)
{
    obs_source_t *sceneSrc = obs_get_source_by_name(sceneName.toUtf8().constData());
    if (!sceneSrc) {
        return false;
    }

    bool ok = false;
    QString targetSourceName;
    obs_scene_t *scene = obs_scene_from_source(sceneSrc);
    if (scene) {
        obs_sceneitem_t *item = obs_scene_find_sceneitem_by_id(scene, itemId);
        if (item) {
            obs_sceneitem_set_visible(item, visible);
            obs_source_t *src = obs_sceneitem_get_source(item);
            if (src) {
                const char *n = obs_source_get_name(src);
                if (n) targetSourceName = QString::fromUtf8(n);
            }
            ok = true;
        }
    }
    obs_source_release(sceneSrc);

    if (ok && !targetSourceName.isEmpty() && m_sharedSources.contains(targetSourceName)) {
        toggleSourceVisibleEverywhere(targetSourceName, visible);
    }
    if (ok) {
        emit inventoryChanged();
    }
    return ok;
}

bool SharedPool::toggleSourceVisibleEverywhere(const QString &sourceName, bool visible)
{
    if (sourceName.isEmpty()) {
        return false;
    }
    struct UpdateCtx {
        QByteArray targetName;
        bool visible;
    } ctx{sourceName.toUtf8(), visible};

    struct obs_frontend_source_list scenes = {};
    obs_frontend_get_scenes(&scenes);
    for (size_t i = 0; i < scenes.sources.num; ++i) {
        obs_scene_t *scene = obs_scene_from_source(scenes.sources.array[i]);
        if (!scene) {
            continue;
        }
        obs_scene_enum_items(
            scene,
            [](obs_scene_t *, obs_sceneitem_t *item, void *param) -> bool {
                auto *c = static_cast<UpdateCtx *>(param);
                obs_source_t *src = obs_sceneitem_get_source(item);
                if (src) {
                    const char *name = obs_source_get_name(src);
                    if (name && c->targetName == name) {
                        obs_sceneitem_set_visible(item, c->visible);
                    }
                }
                return true;
            },
            &ctx);
    }
    obs_frontend_source_list_free(&scenes);
    emit inventoryChanged();
    return true;
}

bool SharedPool::setSourceMuted(const QString &sourceName, bool muted)
{
    if (sourceName.isEmpty()) {
        return false;
    }
    obs_source_t *src = obs_get_source_by_name(sourceName.toUtf8().constData());
    if (!src) {
        return false;
    }
    obs_source_set_muted(src, muted);
    obs_source_release(src);
    emit inventoryChanged();
    return true;
}

void SharedPool::markSourceShared(const QString &sourceName, bool shared)
{
    if (sourceName.isEmpty()) {
        return;
    }
    if (shared) {
        m_sharedSources.insert(sourceName);
    } else {
        m_sharedSources.remove(sourceName);
    }
    emit sharedSourcesChanged();
}

bool SharedPool::isSourceShared(const QString &sourceName) const
{
    return m_sharedSources.contains(sourceName);
}

QStringList SharedPool::sharedSources() const
{
    return m_sharedSources.values();
}

void SharedPool::setSharedSources(const QStringList &sources)
{
    m_sharedSources = QSet<QString>(sources.begin(), sources.end());
    emit sharedSourcesChanged();
}

void SharedPool::shareActiveScene(ProgramBus *fromBus, ProgramBus *toBus, bool useTransition)
{
    if (!fromBus || !toBus) {
        return;
    }
    const QString scene = fromBus->programSceneName();
    if (scene.isEmpty()) {
        return;
    }
    if (useTransition) {
        toBus->transitionToScene(scene);
    } else {
        toBus->cutToScene(scene);
    }
}

void SharedPool::cloneSceneForIndependentBus(const QString &sourceSceneName, const QString &newSceneName)
{
    if (sourceSceneName.isEmpty() || newSceneName.trimmed().isEmpty()) {
        return;
    }
    obs_source_t *origSrc = obs_get_source_by_name(sourceSceneName.toUtf8().constData());
    if (!origSrc) {
        return;
    }
    obs_scene_t *origScene = obs_scene_from_source(origSrc);
    obs_scene_t *newScene = obs_scene_create(newSceneName.toUtf8().constData());
    if (origScene && newScene) {
        obs_scene_enum_items(
            origScene,
            [](obs_scene_t *, obs_sceneitem_t *item, void *param) -> bool {
                auto *dst = static_cast<obs_scene_t *>(param);
                obs_source_t *child = obs_sceneitem_get_source(item);
                if (child) {
                    obs_sceneitem_t *added = obs_scene_add(dst, child);
                    if (added) {
                        obs_sceneitem_set_visible(added, obs_sceneitem_visible(item));
                        struct obs_transform_info info = {};
                        obs_sceneitem_get_info2(item, &info);
                        obs_sceneitem_set_info2(added, &info);
                    }
                }
                return true;
            },
            newScene);
    }
    if (newScene) obs_scene_release(newScene);
    obs_source_release(origSrc);
    emit inventoryChanged();
}

void SharedPool::setMirrorScenesEnabled(bool enabled)
{
    if (m_mirrorScenes != enabled) {
        m_mirrorScenes = enabled;
        emit mirrorScenesChanged(enabled);
    }
}

} // namespace DualProgram
