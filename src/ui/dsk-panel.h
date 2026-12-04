#pragma once

#include "../core/dual-program-manager.h"

#include <QCheckBox>
#include <QComboBox>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QSpinBox>
#include <QToolButton>
#include <QWidget>

namespace DualProgram {

class DskPanel : public QWidget {
    Q_OBJECT

public:
    explicit DskPanel(DualProgramManager *manager, QWidget *parent = nullptr);

    void refresh();

private slots:
    void onAddSlot();
    void onRemoveSlot();
    void onMoveUp();
    void onMoveDown();
    void onSlotSelectionChanged();
    void onTargetChanged(int index);
    void onTransitionChanged();
    void onToggleP1();
    void onToggleP2();
    void onToggleBoth();
    void onClearAll();
    void onApplyFilterPreset(int presetIndex);
    void onTriggerExeldroHotkey();

private:
    QString selectedSlotId() const;

    DualProgramManager *m_manager = nullptr;

    QListWidget *m_slotList = nullptr;
    QToolButton *m_btnAdd = nullptr;
    QToolButton *m_btnRemove = nullptr;
    QToolButton *m_btnUp = nullptr;
    QToolButton *m_btnDown = nullptr;
    QPushButton *m_btnClearAll = nullptr;

    QComboBox *m_comboTarget = nullptr;
    QComboBox *m_comboTransition = nullptr;
    QSpinBox *m_spinDuration = nullptr;
    QSpinBox *m_spinAutoHide = nullptr;

    QPushButton *m_btnToggleP1 = nullptr;
    QPushButton *m_btnToggleP2 = nullptr;
    QPushButton *m_btnToggleBoth = nullptr;

    QComboBox *m_comboFilterTarget = nullptr;
    QListWidget *m_activeFiltersList = nullptr;

    QLabel *m_lblExeldroStatus = nullptr;
    QComboBox *m_comboExeldroHotkeys = nullptr;
    QPushButton *m_btnExeldroTrigger = nullptr;
};

} // namespace DualProgram
