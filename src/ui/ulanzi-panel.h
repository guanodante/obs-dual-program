#pragma once

#include "../core/dual-program-manager.h"

#include <QCheckBox>
#include <QComboBox>
#include <QLabel>
#include <QLineEdit>
#include <QList>
#include <QPushButton>
#include <QSlider>
#include <QSpinBox>
#include <QWidget>

namespace DualProgram {

class UlanziPanel : public QWidget {
    Q_OBJECT

public:
    explicit UlanziPanel(DualProgramManager *manager, QWidget *parent = nullptr);

    void refresh();

private slots:
    void onPageComboChanged(int index);
    void onBrightnessChanged(int value);
    void onOpenProjector();
    void onToggleStreamP2();
    void onToggleRecordP2();
    void onToggleVirtualCam();
    void onCreateSharedScene();

private:
    void refreshMonitors();

    DualProgramManager *m_manager = nullptr;

    QLabel *m_lblHidStatus = nullptr;
    QLabel *m_lblWsStatus = nullptr;
    QComboBox *m_comboPage = nullptr;
    QSlider *m_sliderBrightness = nullptr;
    QList<QPushButton *> m_keyButtons;

    // 3 Output modes for Program 2 (Circuito Cerrado / Independiente)
    QComboBox *m_comboMonitors = nullptr;
    QCheckBox *m_chkFullscreen = nullptr;
    QPushButton *m_btnProjector = nullptr;

    QLineEdit *m_editRtmpUrl = nullptr;
    QLineEdit *m_editStreamKey = nullptr;
    QSpinBox *m_spinBitrate = nullptr;
    QComboBox *m_comboEncoder = nullptr;
    QPushButton *m_btnStreamP2 = nullptr;

    QLineEdit *m_editRecordFolder = nullptr;
    QPushButton *m_btnRecordP2 = nullptr;

    QPushButton *m_btnVirtualCam = nullptr;
    QPushButton *m_btnSharedScene = nullptr;
};

} // namespace DualProgram
