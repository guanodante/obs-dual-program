#include "dsk-panel.h"

#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QVBoxLayout>

namespace DualProgram {

DskPanel::DskPanel(DualProgramManager *manager, QWidget *parent)
    : QWidget(parent), m_manager(manager)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(4, 4, 4, 4);
    root->setSpacing(6);

    // 1. DSK Plecas list (Traditional OBS list + footer buttons)
    auto *dskGroup = new QGroupBox(QStringLiteral("Downstream Keyer — Plecas y Overlays"), this);
    auto *dskLay = new QVBoxLayout(dskGroup);
    dskLay->setContentsMargins(6, 6, 6, 6);
    dskLay->setSpacing(4);

    m_slotList = new QListWidget(dskGroup);
    m_slotList->setMinimumHeight(110);
    connect(m_slotList, &QListWidget::currentRowChanged, this, &DskPanel::onSlotSelectionChanged);
    connect(m_slotList, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem *) {
        onToggleBoth();
    });
    dskLay->addWidget(m_slotList);

    auto *footer = new QHBoxLayout();
    footer->setSpacing(2);
    auto makeToolBtn = [dskGroup](const QString &text, const char *themeId, const QString &tip) {
        auto *b = new QToolButton(dskGroup);
        b->setText(text);
        b->setToolTip(tip);
        b->setProperty("themeID", themeId);
        b->setAutoRaise(true);
        return b;
    };
    m_btnAdd = makeToolBtn(QStringLiteral("+"), "addIconSmall", QStringLiteral("Agregar Pleca DSK"));
    m_btnRemove = makeToolBtn(QStringLiteral("-"), "removeIconSmall", QStringLiteral("Eliminar Pleca DSK"));
    m_btnUp = makeToolBtn(QStringLiteral("↑"), "upArrowIconSmall", QStringLiteral("Subir capa"));
    m_btnDown = makeToolBtn(QStringLiteral("↓"), "downArrowIconSmall", QStringLiteral("Bajar capa"));

    connect(m_btnAdd, &QToolButton::clicked, this, &DskPanel::onAddSlot);
    connect(m_btnRemove, &QToolButton::clicked, this, &DskPanel::onRemoveSlot);
    connect(m_btnUp, &QToolButton::clicked, this, &DskPanel::onMoveUp);
    connect(m_btnDown, &QToolButton::clicked, this, &DskPanel::onMoveDown);

    m_btnClearAll = new QPushButton(QStringLiteral("Limpiar Todo"), dskGroup);
    connect(m_btnClearAll, &QPushButton::clicked, this, &DskPanel::onClearAll);

    footer->addWidget(m_btnAdd);
    footer->addWidget(m_btnRemove);
    footer->addWidget(m_btnUp);
    footer->addWidget(m_btnDown);
    footer->addStretch();
    footer->addWidget(m_btnClearAll);
    dskLay->addLayout(footer);

    // Quick activation buttons for selected pleca
    auto *actRow = new QHBoxLayout();
    m_btnToggleP1 = new QPushButton(QStringLiteral("P1 (Stream)"), dskGroup);
    m_btnToggleP1->setCheckable(true);
    m_btnToggleP2 = new QPushButton(QStringLiteral("P2 (CCTV)"), dskGroup);
    m_btnToggleP2->setCheckable(true);
    m_btnToggleBoth = new QPushButton(QStringLiteral("Ambos"), dskGroup);
    connect(m_btnToggleP1, &QPushButton::clicked, this, &DskPanel::onToggleP1);
    connect(m_btnToggleP2, &QPushButton::clicked, this, &DskPanel::onToggleP2);
    connect(m_btnToggleBoth, &QPushButton::clicked, this, &DskPanel::onToggleBoth);
    actRow->addWidget(m_btnToggleP1);
    actRow->addWidget(m_btnToggleP2);
    actRow->addWidget(m_btnToggleBoth);
    dskLay->addLayout(actRow);

    // Properties row for selected pleca
    auto *propForm = new QFormLayout();
    propForm->setContentsMargins(0, 2, 0, 0);
    propForm->setSpacing(4);

    m_comboTarget = new QComboBox(dskGroup);
    m_comboTarget->addItem(QStringLiteral("Solo Program 1 (Streaming)"), static_cast<int>(DskTarget::Program1Only));
    m_comboTarget->addItem(QStringLiteral("Solo Program 2 (Circuito Cerrado)"), static_cast<int>(DskTarget::Program2Only));
    m_comboTarget->addItem(QStringLiteral("Ambos Programs (Compartido)"), static_cast<int>(DskTarget::BothShared));
    connect(m_comboTarget, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &DskPanel::onTargetChanged);

    auto *trRow = new QHBoxLayout();
    m_comboTransition = new QComboBox(dskGroup);
    m_comboTransition->addItem(QStringLiteral("Desvanecimiento (Fade)"), QStringLiteral("fade_transition"));
    m_comboTransition->addItem(QStringLiteral("Corte (Cut)"), QStringLiteral("cut_transition"));
    m_comboTransition->addItem(QStringLiteral("Deslizar (Slide)"), QStringLiteral("slide_transition"));
    m_comboTransition->addItem(QStringLiteral("Barrido (Swipe)"), QStringLiteral("swipe_transition"));
    connect(m_comboTransition, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &DskPanel::onTransitionChanged);

    m_spinDuration = new QSpinBox(dskGroup);
    m_spinDuration->setRange(0, 5000);
    m_spinDuration->setSingleStep(50);
    m_spinDuration->setSuffix(QStringLiteral(" ms"));
    connect(m_spinDuration, QOverload<int>::of(&QSpinBox::valueChanged),
            this, &DskPanel::onTransitionChanged);

    trRow->addWidget(m_comboTransition, 1);
    trRow->addWidget(m_spinDuration);

    m_spinAutoHide = new QSpinBox(dskGroup);
    m_spinAutoHide->setRange(0, 120000);
    m_spinAutoHide->setSingleStep(1000);
    m_spinAutoHide->setSuffix(QStringLiteral(" ms (0=manual)"));
    connect(m_spinAutoHide, QOverload<int>::of(&QSpinBox::valueChanged),
            this, &DskPanel::onTransitionChanged);

    propForm->addRow(QStringLiteral("Destino:"), m_comboTarget);
    propForm->addRow(QStringLiteral("Transición:"), trRow);
    propForm->addRow(QStringLiteral("Auto-ocultar:"), m_spinAutoHide);
    dskLay->addLayout(propForm);

    root->addWidget(dskGroup);

    // 2. Effects & Filters Rack
    auto *fxGroup = new QGroupBox(QStringLiteral("Efectos y Filtros Rápidos"), this);
    auto *fxLay = new QVBoxLayout(fxGroup);
    fxLay->setContentsMargins(6, 6, 6, 6);
    fxLay->setSpacing(4);

    m_comboFilterTarget = new QComboBox(fxGroup);
    m_comboFilterTarget->addItem(QStringLiteral("Aplicar a Program 2 (Circuito Cerrado)"), 2);
    m_comboFilterTarget->addItem(QStringLiteral("Aplicar a Program 1 (Streaming)"), 1);
    m_comboFilterTarget->addItem(QStringLiteral("Aplicar a Pleca DSK seleccionada"), 0);
    fxLay->addWidget(m_comboFilterTarget);

    auto *fxBtns = new QHBoxLayout();
    fxBtns->setSpacing(4);
    const auto presets = m_manager ? m_manager->quickFilterPresets() : QList<QuickFilterPreset>();
    for (int i = 0; i < presets.size(); ++i) {
        auto *btn = new QPushButton(presets[i].label, fxGroup);
        connect(btn, &QPushButton::clicked, this, [this, i]() { onApplyFilterPreset(i); });
        fxBtns->addWidget(btn);
    }
    fxLay->addLayout(fxBtns);

    m_activeFiltersList = new QListWidget(fxGroup);
    m_activeFiltersList->setMaximumHeight(68);
    fxLay->addWidget(m_activeFiltersList);

    root->addWidget(fxGroup);

    // 3. Exeldro Downstream Keyer Bridge
    auto *exGroup = new QGroupBox(QStringLiteral("Puente Downstream Keyer (Exeldro)"), this);
    auto *exLay = new QVBoxLayout(exGroup);
    exLay->setContentsMargins(6, 6, 6, 6);
    exLay->setSpacing(4);

    m_lblExeldroStatus = new QLabel(exGroup);
    exLay->addWidget(m_lblExeldroStatus);

    auto *exRow = new QHBoxLayout();
    m_comboExeldroHotkeys = new QComboBox(exGroup);
    m_btnExeldroTrigger = new QPushButton(QStringLiteral("Ejecutar DSK"), exGroup);
    connect(m_btnExeldroTrigger, &QPushButton::clicked, this, &DskPanel::onTriggerExeldroHotkey);
    exRow->addWidget(m_comboExeldroHotkeys, 1);
    exRow->addWidget(m_btnExeldroTrigger);
    exLay->addLayout(exRow);

    root->addWidget(exGroup);

    refresh();
}

QString DskPanel::selectedSlotId() const
{
    QListWidgetItem *item = m_slotList->currentItem();
    return item ? item->data(Qt::UserRole).toString() : QString();
}

void DskPanel::refresh()
{
    if (!m_manager || !m_manager->dskEngine()) {
        return;
    }

    const QString prevSelected = selectedSlotId();
    m_slotList->blockSignals(true);
    m_slotList->clear();

    const auto slotsList = m_manager->dskEngine()->slotsList();
    int restoreRow = -1;
    for (int i = 0; i < slotsList.size(); ++i) {
        const auto &s = slotsList[i];
        QString targetTag = QStringLiteral("P1+P2");
        if (s.target == DskTarget::Program1Only) targetTag = QStringLiteral("P1");
        else if (s.target == DskTarget::Program2Only) targetTag = QStringLiteral("P2");

        QString stateTag;
        if (s.activeP1 && s.activeP2) stateTag = QStringLiteral("[EN VIVO: P1+P2]");
        else if (s.activeP1) stateTag = QStringLiteral("[EN VIVO: P1]");
        else if (s.activeP2) stateTag = QStringLiteral("[EN VIVO: P2]");
        else stateTag = QStringLiteral("[OFF]");

        auto *item = new QListWidgetItem(
            QStringLiteral("%1  (%2 · %3)  %4").arg(s.name, s.sourceName, targetTag, stateTag));
        item->setData(Qt::UserRole, s.id);
        if (s.activeP1 || s.activeP2) {
            item->setForeground(QColor(80, 190, 255));
        }
        m_slotList->addItem(item);
        if (s.id == prevSelected) {
            restoreRow = i;
        }
    }
    if (restoreRow >= 0) {
        m_slotList->setCurrentRow(restoreRow);
    } else if (!slotsList.isEmpty()) {
        m_slotList->setCurrentRow(0);
    }
    m_slotList->blockSignals(false);

    onSlotSelectionChanged();

    // Refresh Exeldro DSK bridge status
    const bool present = m_manager->dskEngine()->isExeldroDskPresent();
    m_lblExeldroStatus->setText(
        present ? QStringLiteral("Plugin downstream-keyer.dll detectado (listo para recibir instrucciones)")
                : QStringLiteral("Plugin Exeldro no detectado (usando DSK dual integrado)"));

    m_comboExeldroHotkeys->clear();
    const auto hotkeys = m_manager->dskEngine()->listExeldroDskHotkeys();
    for (const auto &hk : hotkeys) {
        m_comboExeldroHotkeys->addItem(hk.description, static_cast<qulonglong>(hk.hotkeyId));
    }
    m_btnExeldroTrigger->setEnabled(!hotkeys.isEmpty());
}

void DskPanel::onSlotSelectionChanged()
{
    if (!m_manager || !m_manager->dskEngine()) {
        return;
    }
    const DskSlot *slot = m_manager->dskEngine()->findSlot(selectedSlotId());

    const bool hasSlot = (slot != nullptr);
    m_comboTarget->setEnabled(hasSlot);
    m_comboTransition->setEnabled(hasSlot);
    m_spinDuration->setEnabled(hasSlot);
    m_spinAutoHide->setEnabled(hasSlot);
    m_btnToggleP1->setEnabled(hasSlot);
    m_btnToggleP2->setEnabled(hasSlot);
    m_btnToggleBoth->setEnabled(hasSlot);

    if (!slot) {
        m_btnToggleP1->setChecked(false);
        m_btnToggleP2->setChecked(false);
        m_activeFiltersList->clear();
        return;
    }

    m_comboTarget->blockSignals(true);
    const int targetIdx = m_comboTarget->findData(static_cast<int>(slot->target));
    if (targetIdx >= 0) m_comboTarget->setCurrentIndex(targetIdx);
    m_comboTarget->blockSignals(false);

    m_comboTransition->blockSignals(true);
    const int trIdx = m_comboTransition->findData(slot->transitionId);
    if (trIdx >= 0) m_comboTransition->setCurrentIndex(trIdx);
    m_comboTransition->blockSignals(false);

    m_spinDuration->blockSignals(true);
    m_spinDuration->setValue(slot->transitionDurationMs);
    m_spinDuration->blockSignals(false);

    m_spinAutoHide->blockSignals(true);
    m_spinAutoHide->setValue(slot->autoHideMs);
    m_spinAutoHide->blockSignals(false);

    m_btnToggleP1->setChecked(slot->activeP1);
    m_btnToggleP2->setChecked(slot->activeP2);

    // Update active filters preview
    m_activeFiltersList->clear();
    const QStringList slotFilters = m_manager->dskEngine()->listFiltersOnSource(slot->sourceName);
    for (const QString &f : slotFilters) {
        m_activeFiltersList->addItem(QStringLiteral("[Pleca] %1").arg(f));
    }
    if (m_manager->bus2()) {
        for (const QString &f : m_manager->bus2()->activeProgramFilters()) {
            m_activeFiltersList->addItem(QStringLiteral("[P2] %1").arg(f));
        }
    }
}

void DskPanel::onAddSlot()
{
    if (!m_manager || !m_manager->dskEngine() || !m_manager->sharedPool()) {
        return;
    }

    QDialog dlg(this);
    dlg.setWindowTitle(QStringLiteral("Agregar Pleca / Overlay DSK"));
    auto *form = new QFormLayout(&dlg);

    auto *editName = new QLineEdit(&dlg);
    editName->setPlaceholderText(QStringLiteral("Ej: Pleca Principal"));

    auto *comboSrc = new QComboBox(&dlg);
    for (const QString &sc : m_manager->sharedPool()->listScenes()) {
        comboSrc->addItem(QStringLiteral("[Escena] %1").arg(sc), sc);
    }
    for (const QString &sr : m_manager->sharedPool()->listSources()) {
        comboSrc->addItem(sr, sr);
    }

    auto *comboTarget = new QComboBox(&dlg);
    comboTarget->addItem(QStringLiteral("Ambos Programs (Compartido)"), static_cast<int>(DskTarget::BothShared));
    comboTarget->addItem(QStringLiteral("Solo Program 1 (Streaming)"), static_cast<int>(DskTarget::Program1Only));
    comboTarget->addItem(QStringLiteral("Solo Program 2 (Circuito Cerrado)"), static_cast<int>(DskTarget::Program2Only));

    form->addRow(QStringLiteral("Nombre:"), editName);
    form->addRow(QStringLiteral("Escena / Fuente:"), comboSrc);
    form->addRow(QStringLiteral("Destino:"), comboTarget);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    form->addRow(buttons);

    if (dlg.exec() == QDialog::Accepted && comboSrc->count() > 0) {
        DskSlot slot;
        slot.sourceName = comboSrc->currentData().toString();
        slot.name = editName->text().trimmed().isEmpty() ? slot.sourceName : editName->text().trimmed();
        slot.target = static_cast<DskTarget>(comboTarget->currentData().toInt());
        m_manager->dskEngine()->addSlot(slot);
        refresh();
    }
}

void DskPanel::onRemoveSlot()
{
    if (!m_manager || !m_manager->dskEngine()) {
        return;
    }
    const QString id = selectedSlotId();
    if (!id.isEmpty()) {
        m_manager->dskEngine()->removeSlot(id);
        refresh();
    }
}

void DskPanel::onMoveUp()
{
    if (!m_manager || !m_manager->dskEngine()) {
        return;
    }
    const int row = m_slotList->currentRow();
    if (row > 0 && m_manager->dskEngine()->moveSlot(row, row - 1)) {
        refresh();
        m_slotList->setCurrentRow(row - 1);
    }
}

void DskPanel::onMoveDown()
{
    if (!m_manager || !m_manager->dskEngine()) {
        return;
    }
    const int row = m_slotList->currentRow();
    if (row >= 0 && row + 1 < m_slotList->count() &&
        m_manager->dskEngine()->moveSlot(row, row + 1)) {
        refresh();
        m_slotList->setCurrentRow(row + 1);
    }
}

void DskPanel::onTargetChanged(int)
{
    if (!m_manager || !m_manager->dskEngine()) {
        return;
    }
    const DskSlot *cur = m_manager->dskEngine()->findSlot(selectedSlotId());
    if (!cur) {
        return;
    }
    DskSlot updated = *cur;
    updated.target = static_cast<DskTarget>(m_comboTarget->currentData().toInt());
    m_manager->dskEngine()->updateSlot(updated);
    refresh();
}

void DskPanel::onTransitionChanged()
{
    if (!m_manager || !m_manager->dskEngine()) {
        return;
    }
    const DskSlot *cur = m_manager->dskEngine()->findSlot(selectedSlotId());
    if (!cur) {
        return;
    }
    DskSlot updated = *cur;
    updated.transitionId = m_comboTransition->currentData().toString();
    updated.transitionDurationMs = m_spinDuration->value();
    updated.autoHideMs = m_spinAutoHide->value();
    m_manager->dskEngine()->updateSlot(updated);
}

void DskPanel::onToggleP1()
{
    const QString id = selectedSlotId();
    if (!id.isEmpty() && m_manager && m_manager->dskEngine()) {
        m_manager->dskEngine()->toggleSlot(id, 1);
        refresh();
    }
}

void DskPanel::onToggleP2()
{
    const QString id = selectedSlotId();
    if (!id.isEmpty() && m_manager && m_manager->dskEngine()) {
        m_manager->dskEngine()->toggleSlot(id, 2);
        refresh();
    }
}

void DskPanel::onToggleBoth()
{
    const QString id = selectedSlotId();
    if (!id.isEmpty() && m_manager && m_manager->dskEngine()) {
        m_manager->dskEngine()->toggleSlot(id, 3);
        refresh();
    }
}

void DskPanel::onClearAll()
{
    if (m_manager && m_manager->dskEngine()) {
        m_manager->dskEngine()->clearAll(3);
        refresh();
    }
}

void DskPanel::onApplyFilterPreset(int presetIndex)
{
    if (!m_manager) {
        return;
    }
    const int target = m_comboFilterTarget->currentData().toInt();
    if (target == 1) {
        m_manager->toggleFilterPresetOnBus(BusId::Program1, presetIndex);
    } else if (target == 2) {
        m_manager->toggleFilterPresetOnBus(BusId::Program2, presetIndex);
    } else if (target == 0 && m_manager->dskEngine()) {
        const QString id = selectedSlotId();
        const auto presets = m_manager->quickFilterPresets();
        if (!id.isEmpty() && presetIndex >= 0 && presetIndex < presets.size()) {
            const auto &fp = presets[presetIndex];
            const DskSlot *s = m_manager->dskEngine()->findSlot(id);
            if (s) {
                const QStringList cur = m_manager->dskEngine()->listFiltersOnSource(s->sourceName);
                const bool alreadyOn = cur.contains(QStringLiteral("%1 (ON)").arg(fp.filterName));
                m_manager->dskEngine()->applyFilterToSlotSource(id, fp.filterId, fp.filterName, !alreadyOn);
            }
        }
    }
    onSlotSelectionChanged();
}

void DskPanel::onTriggerExeldroHotkey()
{
    if (!m_manager || !m_manager->dskEngine()) {
        return;
    }
    const uint64_t id = m_comboExeldroHotkeys->currentData().toULongLong();
    m_manager->dskEngine()->triggerExeldroHotkey(id);
}

} // namespace DualProgram
