#pragma once

#include "program-bus.h"

#include <obs.h>
#include <QObject>
#include <QString>
#include <QList>
#include <QMap>
#include <QTimer>

namespace DualProgram {

enum class DskTarget {
    Program1Only = 0,
    Program2Only = 1,
    BothShared = 2
};

struct DskSlot {
    QString id;
    QString name;
    QString sourceName;          // Scene or Source used as pleca/overlay
    DskTarget target = DskTarget::BothShared;
    bool activeP1 = false;
    bool activeP2 = false;
    QString transitionId = QStringLiteral("fade_transition");
    int transitionDurationMs = 300;
    int autoHideMs = 0;          // 0 = manual

    // Optional attached effect / filter applied to the pleca or active program
    QString attachedFilterId;    // e.g. "color_filter_v2", "blur_filter", "chroma_key_filter_v2", "crop_filter"
    QString attachedFilterName;
    bool filterEnabled = false;
};

struct ExeldroHotkeyInfo {
    uint64_t hotkeyId = 0;
    QString name;
    QString description;
};

class DskEngine : public QObject {
    Q_OBJECT

public:
    explicit DskEngine(ProgramBus *bus1, ProgramBus *bus2, QObject *parent = nullptr);
    ~DskEngine() override;

    void shutdown();

    QList<DskSlot> slotsList() const { return m_slots; }
    int slotCount() const { return m_slots.size(); }
    const DskSlot *findSlot(const QString &slotId) const;

    QString addSlot(const DskSlot &slot);
    bool updateSlot(const DskSlot &slot);
    bool removeSlot(const QString &slotId);
    bool moveSlot(int fromIndex, int toIndex);

    // Control pleca ON/OFF independently or for both according to target/busFilter
    void setSlotActive(const QString &slotId, bool active, int busMask = 3); // bit 1 = P1, bit 2 = P2
    void toggleSlot(const QString &slotId, int busMask = 3);
    void clearAll(int busMask = 3);

    // Effects and filters on a DSK pleca source
    void applyFilterToSlotSource(const QString &slotId, const QString &filterId,
                                 const QString &filterName, bool enable);
    QStringList listFiltersOnSource(const QString &sourceName) const;

    // Exeldro Downstream Keyer bridge
    bool isExeldroDskPresent() const;
    QList<ExeldroHotkeyInfo> listExeldroDskHotkeys() const;
    bool triggerExeldroHotkey(uint64_t hotkeyId);

    // Persistence
    QString serializeToJson() const;
    void loadFromJson(const QString &json);

signals:
    void slotsChanged();
    void slotStateChanged(const QString &slotId, bool activeP1, bool activeP2);

private:
    struct RuntimeChannel {
        obs_source_t *transitionP1 = nullptr;
        obs_source_t *transitionP2 = nullptr;
        int obsGlobalChannel = -1; // -1 if not mounted on obs_set_output_source
        QTimer *autoHideTimerP1 = nullptr;
        QTimer *autoHideTimerP2 = nullptr;
    };

    void syncSlotRuntime(int index);
    void ensureTransitions(int index);
    void releaseRuntime(const QString &slotId);
    int allocateFreeGlobalChannel() const;
    void applyTransitionState(obs_source_t *transition, const QString &sourceName,
                              bool active, const QString &transitionId, int durationMs);

    ProgramBus *m_bus1 = nullptr;
    ProgramBus *m_bus2 = nullptr;
    QList<DskSlot> m_slots;
    QMap<QString, RuntimeChannel> m_runtime;
};

} // namespace DualProgram
