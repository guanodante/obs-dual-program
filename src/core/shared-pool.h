#pragma once

#include "program-bus.h"

#include <QObject>
#include <QString>
#include <QStringList>
#include <QSet>
#include <QList>

namespace DualProgram {

struct SceneItemInfo {
    int64_t itemId = 0;
    QString sourceName;
    QString sourceId;
    bool visible = true;
    bool muted = false;
    bool isShared = false;
};

class SharedPool : public QObject {
    Q_OBJECT

public:
    explicit SharedPool(QObject *parent = nullptr);

    QStringList listScenes() const;
    QStringList listSources() const;
    QList<SceneItemInfo> listSceneItems(const QString &sceneName) const;

    bool createScene(const QString &sceneName);
    bool addExistingSourceToScene(const QString &sceneName, const QString &sourceName, bool visible = true);
    bool removeSceneItem(const QString &sceneName, int64_t itemId);
    bool moveSceneItem(const QString &sceneName, int64_t itemId, bool up);
    bool setSceneItemVisible(const QString &sceneName, int64_t itemId, bool visible);
    bool toggleSourceVisibleEverywhere(const QString &sourceName, bool visible);
    bool setSourceMuted(const QString &sourceName, bool muted);

    // Sharing between Program 1 and Program 2
    void markSourceShared(const QString &sourceName, bool shared);
    bool isSourceShared(const QString &sourceName) const;
    QStringList sharedSources() const;
    void setSharedSources(const QStringList &sources);

    void shareActiveScene(ProgramBus *fromBus, ProgramBus *toBus, bool useTransition = true);
    void cloneSceneForIndependentBus(const QString &sourceSceneName, const QString &newSceneName);

    bool mirrorScenesEnabled() const { return m_mirrorScenes; }
    void setMirrorScenesEnabled(bool enabled);

signals:
    void inventoryChanged();
    void sharedSourcesChanged();
    void mirrorScenesChanged(bool enabled);

private:
    QSet<QString> m_sharedSources;
    bool m_mirrorScenes = false;
};

} // namespace DualProgram
