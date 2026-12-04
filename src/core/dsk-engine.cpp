#include "dsk-engine.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QUuid>

namespace DualProgram {

namespace {
constexpr int kFirstDskGlobalChannel = 12;
constexpr int kMaxDskGlobalChannel = MAX_CHANNELS - 1;
}

DskEngine::DskEngine(ProgramBus *bus1, ProgramBus *bus2, QObject *parent)
    : QObject(parent), m_bus1(bus1), m_bus2(bus2)
{
}

DskEngine::~DskEngine()
{
    shutdown();
}

void DskEngine::shutdown()
{
    const auto keys = m_runtime.keys();
    for (const QString &id : keys) {
        releaseRuntime(id);
    }
    m_runtime.clear();
    if (m_bus1) m_bus1->clearDskChannels();
    if (m_bus2) m_bus2->clearDskChannels();
}

const DskSlot *DskEngine::findSlot(const QString &slotId) const
{
    for (const auto &s : m_slots) {
        if (s.id == slotId) {
            return &s;
        }
    }
    return nullptr;
}

QString DskEngine::addSlot(const DskSlot &slot)
{
    DskSlot copy = slot;
    if (copy.id.isEmpty()) {
        copy.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    }
    if (copy.name.isEmpty()) {
        copy.name = copy.sourceName.isEmpty()
                        ? QStringLiteral("Pleca %1").arg(m_slots.size() + 1)
                        : copy.sourceName;
    }
    m_slots.append(copy);
    syncSlotRuntime(m_slots.size() - 1);
    emit slotsChanged();
    return copy.id;
}

bool DskEngine::updateSlot(const DskSlot &slot)
{
    for (int i = 0; i < m_slots.size(); ++i) {
        if (m_slots[i].id == slot.id) {
            m_slots[i] = slot;
            syncSlotRuntime(i);
            emit slotsChanged();
            return true;
        }
    }
    return false;
}

bool DskEngine::removeSlot(const QString &slotId)
{
    for (int i = 0; i < m_slots.size(); ++i) {
        if (m_slots[i].id == slotId) {
            releaseRuntime(slotId);
            m_slots.removeAt(i);
            // Re-sync remaining slots' channel indices
            for (int j = 0; j < m_slots.size(); ++j) {
                syncSlotRuntime(j);
            }
            emit slotsChanged();
            return true;
        }
    }
    return false;
}

bool DskEngine::moveSlot(int fromIndex, int toIndex)
{
    if (fromIndex < 0 || fromIndex >= m_slots.size() ||
        toIndex < 0 || toIndex >= m_slots.size() || fromIndex == toIndex) {
        return false;
    }
    m_slots.move(fromIndex, toIndex);
    for (int i = 0; i < m_slots.size(); ++i) {
        syncSlotRuntime(i);
    }
    emit slotsChanged();
    return true;
}

int DskEngine::allocateFreeGlobalChannel() const
{
    for (int ch = kMaxDskGlobalChannel; ch >= kFirstDskGlobalChannel; --ch) {
        obs_source_t *existing = obs_get_output_source(static_cast<uint32_t>(ch));
        if (!existing) {
            return ch;
        }
        obs_source_release(existing);
    }
    return -1;
}

void DskEngine::ensureTransitions(int index)
{
    if (index < 0 || index >= m_slots.size()) {
        return;
    }
    const DskSlot &slot = m_slots[index];
    RuntimeChannel &rt = m_runtime[slot.id];

    const QByteArray trId = slot.transitionId.isEmpty()
                                ? QByteArray("fade_transition")
                                : slot.transitionId.toUtf8();

    auto recreateIfNeeded = [&](obs_source_t *&tr, const char *suffix) {
        if (tr) {
            const char *curId = obs_source_get_id(tr);
            if (curId && trId == curId) {
                return;
            }
            obs_source_release(tr);
            tr = nullptr;
        }
        const QString name = QStringLiteral("DualProgram_DSK_%1_%2").arg(slot.id, QString::fromLatin1(suffix));
        tr = obs_source_create_private(trId.constData(), name.toUtf8().constData(), nullptr);
        if (!tr) {
            tr = obs_source_create_private("cut_transition", name.toUtf8().constData(), nullptr);
        }
    };

    recreateIfNeeded(rt.transitionP1, "P1");
    recreateIfNeeded(rt.transitionP2, "P2");

    if (!rt.autoHideTimerP1) {
        rt.autoHideTimerP1 = new QTimer(this);
        rt.autoHideTimerP1->setSingleShot(true);
        const QString idCopy = slot.id;
        connect(rt.autoHideTimerP1, &QTimer::timeout, this, [this, idCopy]() {
            setSlotActive(idCopy, false, 1);
        });
    }
    if (!rt.autoHideTimerP2) {
        rt.autoHideTimerP2 = new QTimer(this);
        rt.autoHideTimerP2->setSingleShot(true);
        const QString idCopy = slot.id;
        connect(rt.autoHideTimerP2, &QTimer::timeout, this, [this, idCopy]() {
            setSlotActive(idCopy, false, 2);
        });
    }
}

void DskEngine::syncSlotRuntime(int index)
{
    if (index < 0 || index >= m_slots.size()) {
        return;
    }
    ensureTransitions(index);

    const DskSlot &slot = m_slots[index];
    RuntimeChannel &rt = m_runtime[slot.id];

    const bool allowP1 = (slot.target == DskTarget::Program1Only || slot.target == DskTarget::BothShared);
    const bool allowP2 = (slot.target == DskTarget::Program2Only || slot.target == DskTarget::BothShared);

    if (m_bus1) {
        m_bus1->setDskChannelSource(index, allowP1 ? rt.transitionP1 : nullptr);
        if (allowP1 && m_bus1->syncToObsMainProgram()) {
            if (rt.obsGlobalChannel < 0) {
                rt.obsGlobalChannel = allocateFreeGlobalChannel();
            }
            if (rt.obsGlobalChannel >= 0) {
                obs_set_output_source(static_cast<uint32_t>(rt.obsGlobalChannel), rt.transitionP1);
            }
        } else if (rt.obsGlobalChannel >= 0) {
            obs_set_output_source(static_cast<uint32_t>(rt.obsGlobalChannel), nullptr);
            rt.obsGlobalChannel = -1;
        }
    }

    if (m_bus2) {
        m_bus2->setDskChannelSource(index, allowP2 ? rt.transitionP2 : nullptr);
    }
}

void DskEngine::releaseRuntime(const QString &slotId)
{
    if (!m_runtime.contains(slotId)) {
        return;
    }
    RuntimeChannel &rt = m_runtime[slotId];
    if (rt.obsGlobalChannel >= 0) {
        obs_set_output_source(static_cast<uint32_t>(rt.obsGlobalChannel), nullptr);
        rt.obsGlobalChannel = -1;
    }
    if (rt.transitionP1) {
        obs_source_release(rt.transitionP1);
        rt.transitionP1 = nullptr;
    }
    if (rt.transitionP2) {
        obs_source_release(rt.transitionP2);
        rt.transitionP2 = nullptr;
    }
    if (rt.autoHideTimerP1) {
        rt.autoHideTimerP1->stop();
        rt.autoHideTimerP1->deleteLater();
        rt.autoHideTimerP1 = nullptr;
    }
    if (rt.autoHideTimerP2) {
        rt.autoHideTimerP2->stop();
        rt.autoHideTimerP2->deleteLater();
        rt.autoHideTimerP2 = nullptr;
    }
    m_runtime.remove(slotId);
}

void DskEngine::applyTransitionState(obs_source_t *transition, const QString &sourceName,
                                     bool active, const QString &transitionId, int durationMs)
{
    if (!transition) {
        return;
    }
    obs_source_t *targetSrc = nullptr;
    if (active && !sourceName.isEmpty()) {
        targetSrc = obs_get_source_by_name(sourceName.toUtf8().constData());
    }

    if (transitionId == QStringLiteral("cut_transition") || durationMs <= 0) {
        obs_transition_set(transition, targetSrc);
    } else {
        obs_transition_start(
            transition,
            OBS_TRANSITION_MODE_AUTO,
            static_cast<uint32_t>(durationMs),
            targetSrc);
    }

    if (targetSrc) {
        obs_source_release(targetSrc);
    }
}

void DskEngine::setSlotActive(const QString &slotId, bool active, int busMask)
{
    for (int i = 0; i < m_slots.size(); ++i) {
        if (m_slots[i].id != slotId) {
            continue;
        }
        DskSlot &slot = m_slots[i];
        syncSlotRuntime(i);
        RuntimeChannel &rt = m_runtime[slotId];

        const bool targetP1 = (busMask & 1) &&
                              (slot.target == DskTarget::Program1Only || slot.target == DskTarget::BothShared);
        const bool targetP2 = (busMask & 2) &&
                              (slot.target == DskTarget::Program2Only || slot.target == DskTarget::BothShared);

        if (targetP1) {
            slot.activeP1 = active;
            applyTransitionState(rt.transitionP1, slot.sourceName, active,
                                 slot.transitionId, slot.transitionDurationMs);
            if (active && slot.autoHideMs > 0 && rt.autoHideTimerP1) {
                rt.autoHideTimerP1->start(slot.autoHideMs);
            } else if (!active && rt.autoHideTimerP1) {
                rt.autoHideTimerP1->stop();
            }
        } else if (slot.target == DskTarget::Program2Only && slot.activeP1) {
            slot.activeP1 = false;
            applyTransitionState(rt.transitionP1, slot.sourceName, false,
                                 slot.transitionId, 0);
        }

        if (targetP2) {
            slot.activeP2 = active;
            applyTransitionState(rt.transitionP2, slot.sourceName, active,
                                 slot.transitionId, slot.transitionDurationMs);
            if (active && slot.autoHideMs > 0 && rt.autoHideTimerP2) {
                rt.autoHideTimerP2->start(slot.autoHideMs);
            } else if (!active && rt.autoHideTimerP2) {
                rt.autoHideTimerP2->stop();
            }
        } else if (slot.target == DskTarget::Program1Only && slot.activeP2) {
            slot.activeP2 = false;
            applyTransitionState(rt.transitionP2, slot.sourceName, false,
                                 slot.transitionId, 0);
        }

        // Apply optional attached filter if configured
        if (!slot.attachedFilterId.isEmpty() && !slot.attachedFilterName.isEmpty()) {
            applyFilterToSlotSource(slot.id, slot.attachedFilterId, slot.attachedFilterName,
                                    active && slot.filterEnabled);
        }

        emit slotStateChanged(slot.id, slot.activeP1, slot.activeP2);
        return;
    }
}

void DskEngine::toggleSlot(const QString &slotId, int busMask)
{
    const DskSlot *slot = findSlot(slotId);
    if (!slot) {
        return;
    }
    bool currentlyActive = false;
    if ((busMask & 1) && (slot->target == DskTarget::Program1Only || slot->target == DskTarget::BothShared)) {
        currentlyActive |= slot->activeP1;
    }
    if ((busMask & 2) && (slot->target == DskTarget::Program2Only || slot->target == DskTarget::BothShared)) {
        currentlyActive |= slot->activeP2;
    }
    setSlotActive(slotId, !currentlyActive, busMask);
}

void DskEngine::clearAll(int busMask)
{
    for (const auto &s : m_slots) {
        setSlotActive(s.id, false, busMask);
    }
}

void DskEngine::applyFilterToSlotSource(const QString &slotId, const QString &filterId,
                                        const QString &filterName, bool enable)
{
    const DskSlot *slot = findSlot(slotId);
    if (!slot || slot->sourceName.isEmpty() || filterName.isEmpty()) {
        return;
    }

    obs_source_t *src = obs_get_source_by_name(slot->sourceName.toUtf8().constData());
    if (!src) {
        return;
    }

    obs_source_t *existing = obs_source_get_filter_by_name(src, filterName.toUtf8().constData());
    if (!existing && enable && !filterId.isEmpty()) {
        obs_source_t *created = obs_source_create(filterId.toUtf8().constData(),
                                                  filterName.toUtf8().constData(),
                                                  nullptr,
                                                  nullptr);
        if (created) {
            obs_source_filter_add(src, created);
            obs_source_set_enabled(created, true);
            obs_source_release(created);
        }
    } else if (existing) {
        obs_source_set_enabled(existing, enable);
        obs_source_release(existing);
    }

    obs_source_release(src);
}

QStringList DskEngine::listFiltersOnSource(const QString &sourceName) const
{
    QStringList names;
    if (sourceName.isEmpty()) {
        return names;
    }
    obs_source_t *src = obs_get_source_by_name(sourceName.toUtf8().constData());
    if (!src) {
        return names;
    }

    obs_source_enum_filters(
        src,
        [](obs_source_t *, obs_source_t *filter, void *param) {
            auto *out = static_cast<QStringList *>(param);
            if (!filter) {
                return;
            }
            const char *name = obs_source_get_name(filter);
            if (name && *name) {
                const bool enabled = obs_source_enabled(filter);
                out->append(QStringLiteral("%1 (%2)")
                                .arg(QString::fromUtf8(name),
                                     enabled ? QStringLiteral("ON") : QStringLiteral("OFF")));
            }
        },
        &names);

    obs_source_release(src);
    return names;
}

bool DskEngine::isExeldroDskPresent() const
{
    bool found = false;
    obs_enum_modules(
        [](void *param, obs_module_t *module) {
            auto *flag = static_cast<bool *>(param);
            const char *file = obs_get_module_file_name(module);
            if (file && QString::fromUtf8(file).contains(QStringLiteral("downstream-keyer"), Qt::CaseInsensitive)) {
                *flag = true;
            }
        },
        &found);
    return found;
}

QList<ExeldroHotkeyInfo> DskEngine::listExeldroDskHotkeys() const
{
    QList<ExeldroHotkeyInfo> list;
    obs_enum_hotkeys(
        [](void *data, obs_hotkey_id id, obs_hotkey_t *key) -> bool {
            auto *out = static_cast<QList<ExeldroHotkeyInfo> *>(data);
            const char *name = obs_hotkey_get_name(key);
            const char *desc = obs_hotkey_get_description(key);
            const QString qName = name ? QString::fromUtf8(name) : QString();
            const QString qDesc = desc ? QString::fromUtf8(desc) : QString();
            if (qName.contains(QStringLiteral("downstream"), Qt::CaseInsensitive) ||
                qName.contains(QStringLiteral("dsk"), Qt::CaseInsensitive) ||
                qDesc.contains(QStringLiteral("DSK"), Qt::CaseInsensitive) ||
                qDesc.contains(QStringLiteral("Downstream"), Qt::CaseInsensitive)) {
                ExeldroHotkeyInfo info;
                info.hotkeyId = static_cast<uint64_t>(id);
                info.name = qName;
                info.description = qDesc.isEmpty() ? qName : qDesc;
                out->append(info);
            }
            return true;
        },
        &list);
    return list;
}

bool DskEngine::triggerExeldroHotkey(uint64_t hotkeyId)
{
    if (hotkeyId == 0) {
        return false;
    }
    const auto id = static_cast<obs_hotkey_id>(hotkeyId);
    obs_hotkey_trigger_routed_callback(id, true);
    obs_hotkey_trigger_routed_callback(id, false);
    return true;
}

QString DskEngine::serializeToJson() const
{
    QJsonArray arr;
    for (const auto &s : m_slots) {
        QJsonObject obj;
        obj[QStringLiteral("id")] = s.id;
        obj[QStringLiteral("name")] = s.name;
        obj[QStringLiteral("sourceName")] = s.sourceName;
        obj[QStringLiteral("target")] = static_cast<int>(s.target);
        obj[QStringLiteral("transitionId")] = s.transitionId;
        obj[QStringLiteral("transitionDurationMs")] = s.transitionDurationMs;
        obj[QStringLiteral("autoHideMs")] = s.autoHideMs;
        obj[QStringLiteral("attachedFilterId")] = s.attachedFilterId;
        obj[QStringLiteral("attachedFilterName")] = s.attachedFilterName;
        obj[QStringLiteral("filterEnabled")] = s.filterEnabled;
        arr.append(obj);
    }
    return QString::fromUtf8(QJsonDocument(arr).toJson(QJsonDocument::Compact));
}

void DskEngine::loadFromJson(const QString &json)
{
    shutdown();
    m_slots.clear();

    const QJsonDocument doc = QJsonDocument::fromJson(json.toUtf8());
    if (!doc.isArray()) {
        emit slotsChanged();
        return;
    }

    const QJsonArray arr = doc.array();
    for (const QJsonValue &val : arr) {
        if (!val.isObject()) {
            continue;
        }
        const QJsonObject obj = val.toObject();
        DskSlot s;
        s.id = obj.value(QStringLiteral("id")).toString();
        if (s.id.isEmpty()) {
            s.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        }
        s.name = obj.value(QStringLiteral("name")).toString();
        s.sourceName = obj.value(QStringLiteral("sourceName")).toString();
        s.target = static_cast<DskTarget>(obj.value(QStringLiteral("target")).toInt(2));
        s.transitionId = obj.value(QStringLiteral("transitionId")).toString(QStringLiteral("fade_transition"));
        s.transitionDurationMs = obj.value(QStringLiteral("transitionDurationMs")).toInt(300);
        s.autoHideMs = obj.value(QStringLiteral("autoHideMs")).toInt(0);
        s.attachedFilterId = obj.value(QStringLiteral("attachedFilterId")).toString();
        s.attachedFilterName = obj.value(QStringLiteral("attachedFilterName")).toString();
        s.filterEnabled = obj.value(QStringLiteral("filterEnabled")).toBool(false);
        m_slots.append(s);
    }

    for (int i = 0; i < m_slots.size(); ++i) {
        syncSlotRuntime(i);
    }
    emit slotsChanged();
}

} // namespace DualProgram
