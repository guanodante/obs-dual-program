#include "ulanzi-panel.h"

#include <QApplication>
#include <QFileDialog>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QMessageBox>
#include <QScreen>
#include <QStandardPaths>
#include <QVBoxLayout>

namespace DualProgram {

UlanziPanel::UlanziPanel(DualProgramManager *manager, QWidget *parent)
    : QWidget(parent), m_manager(manager)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(4, 4, 4, 4);
    root->setSpacing(6);

    // 1. Ulanzi D200 Hardware + WS Status & Pad
    auto *ulanziGroup = new QGroupBox(QStringLiteral("Controlador Ulanzi D200 (USB HID + Puente WS)"), this);
    auto *uLay = new QVBoxLayout(ulanziGroup);
    uLay->setContentsMargins(6, 6, 6, 6);
    uLay->setSpacing(4);

    auto *statusRow = new QHBoxLayout();
    m_lblHidStatus = new QLabel(ulanziGroup);
    m_lblWsStatus = new QLabel(ulanziGroup);
    statusRow->addWidget(m_lblHidStatus, 1);
    statusRow->addWidget(m_lblWsStatus);
    uLay->addLayout(statusRow);

    auto *ctrlRow = new QHBoxLayout();
    m_comboPage = new QComboBox(ulanziGroup);
    m_comboPage->addItem(QStringLiteral("Pág 1: Escenas"), 0);
    m_comboPage->addItem(QStringLiteral("Pág 2: Plecas DSK"), 1);
    m_comboPage->addItem(QStringLiteral("Pág 3: Efectos y Filtros"), 2);
    m_comboPage->addItem(QStringLiteral("Pág 4: Salidas y Fuentes"), 3);
    connect(m_comboPage, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &UlanziPanel::onPageComboChanged);

    auto *lblBri = new QLabel(QStringLiteral("Brillo:"), ulanziGroup);
    m_sliderBrightness = new QSlider(Qt::Horizontal, ulanziGroup);
    m_sliderBrightness->setRange(10, 100);
    m_sliderBrightness->setValue(85);
    m_sliderBrightness->setMaximumWidth(90);
    connect(m_sliderBrightness, &QSlider::valueChanged, this, &UlanziPanel::onBrightnessChanged);

    ctrlRow->addWidget(m_comboPage, 1);
    ctrlRow->addWidget(lblBri);
    ctrlRow->addWidget(m_sliderBrightness);
    uLay->addLayout(ctrlRow);

    // 5x3 D200 14-Key Visual Pad
    auto *grid = new QGridLayout();
    grid->setSpacing(4);
    for (int i = 0; i < UlanziD200Hid::kKeyCount; ++i) {
        auto *btn = new QPushButton(QStringLiteral("K%1").arg(i + 1), ulanziGroup);
        btn->setMinimumHeight(42);
        btn->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
        connect(btn, &QPushButton::clicked, this, [this, i]() {
            if (m_manager) {
                m_manager->triggerUlanziKey(i);
            }
        });
        m_keyButtons.append(btn);
        const int row = i / 5;
        const int col = i % 5;
        if (i == 13) {
            grid->addWidget(btn, row, col, 1, 2);
        } else {
            grid->addWidget(btn, row, col);
        }
    }
    uLay->addLayout(grid);
    root->addWidget(ulanziGroup);

    // 2. Output 1: Proyector Circuito Cerrado (HDMI / Monitor / Capturadora)
    auto *projGroup = new QGroupBox(QStringLiteral("Salida 1: Proyector Circuito Cerrado (HDMI / Monitor)"), this);
    auto *projLay = new QHBoxLayout(projGroup);
    projLay->setContentsMargins(6, 6, 6, 6);
    m_comboMonitors = new QComboBox(projGroup);
    m_chkFullscreen = new QCheckBox(QStringLiteral("Pantalla completa"), projGroup);
    m_chkFullscreen->setChecked(m_manager ? m_manager->cctvFullscreen() : true);
    m_btnProjector = new QPushButton(QStringLiteral("Abrir Proyector"), projGroup);
    connect(m_btnProjector, &QPushButton::clicked, this, &UlanziPanel::onOpenProjector);

    projLay->addWidget(m_comboMonitors, 1);
    projLay->addWidget(m_chkFullscreen);
    projLay->addWidget(m_btnProjector);
    root->addWidget(projGroup);

    // 3. Output 2: Stream y Grabación Independiente (Program 2 / Bus Independiente)
    auto *streamGroup = new QGroupBox(QStringLiteral("Salida 2: Stream y Grabación Independiente (Program 2)"), this);
    auto *streamForm = new QFormLayout(streamGroup);
    streamForm->setContentsMargins(6, 6, 6, 6);
    streamForm->setSpacing(4);

    m_editRtmpUrl = new QLineEdit(streamGroup);
    m_editStreamKey = new QLineEdit(streamGroup);
    m_editStreamKey->setEchoMode(QLineEdit::Password);

    auto *encRow = new QHBoxLayout();
    m_spinBitrate = new QSpinBox(streamGroup);
    m_spinBitrate->setRange(500, 25000);
    m_spinBitrate->setSingleStep(500);
    m_spinBitrate->setSuffix(QStringLiteral(" kbps"));
    m_comboEncoder = new QComboBox(streamGroup);
    m_comboEncoder->addItem(QStringLiteral("x264 (CPU)"), QStringLiteral("obs_x264"));
    m_comboEncoder->addItem(QStringLiteral("NVENC H.264"), QStringLiteral("jim_nvenc"));
    m_comboEncoder->addItem(QStringLiteral("QuickSync"), QStringLiteral("obs_qsv11"));
    m_btnStreamP2 = new QPushButton(QStringLiteral("Iniciar Stream P2"), streamGroup);
    connect(m_btnStreamP2, &QPushButton::clicked, this, &UlanziPanel::onToggleStreamP2);
    encRow->addWidget(m_spinBitrate);
    encRow->addWidget(m_comboEncoder);
    encRow->addWidget(m_btnStreamP2);

    auto *recRow = new QHBoxLayout();
    m_editRecordFolder = new QLineEdit(streamGroup);
    m_editRecordFolder->setPlaceholderText(QStandardPaths::writableLocation(QStandardPaths::MoviesLocation));
    auto *btnBrowse = new QPushButton(QStringLiteral("..."), streamGroup);
    btnBrowse->setMaximumWidth(32);
    connect(btnBrowse, &QPushButton::clicked, this, [this]() {
        const QString dir = QFileDialog::getExistingDirectory(this, QStringLiteral("Carpeta de grabación P2"));
        if (!dir.isEmpty()) m_editRecordFolder->setText(dir);
    });
    m_btnRecordP2 = new QPushButton(QStringLiteral("Grabar P2"), streamGroup);
    connect(m_btnRecordP2, &QPushButton::clicked, this, &UlanziPanel::onToggleRecordP2);
    recRow->addWidget(m_editRecordFolder, 1);
    recRow->addWidget(btnBrowse);
    recRow->addWidget(m_btnRecordP2);

    streamForm->addRow(QStringLiteral("Servidor RTMP:"), m_editRtmpUrl);
    streamForm->addRow(QStringLiteral("Stream Key:"), m_editStreamKey);
    streamForm->addRow(QStringLiteral("Codificador:"), encRow);
    streamForm->addRow(QStringLiteral("Grabación P2:"), recRow);
    root->addWidget(streamGroup);

    // 4. Output 3: Cámara Virtual y Fuente Compartible (NDI / Escenas)
    auto *vcamGroup = new QGroupBox(QStringLiteral("Salida 3: Cámara Virtual y Fuente Compartible (NDI / OBS)"), this);
    auto *vcamLay = new QHBoxLayout(vcamGroup);
    vcamLay->setContentsMargins(6, 6, 6, 6);
    m_btnSharedScene = new QPushButton(QStringLiteral("Crear Fuente/Escena P2"), vcamGroup);
    m_btnVirtualCam = new QPushButton(QStringLiteral("Iniciar Cámara Virtual"), vcamGroup);
    connect(m_btnSharedScene, &QPushButton::clicked, this, &UlanziPanel::onCreateSharedScene);
    connect(m_btnVirtualCam, &QPushButton::clicked, this, &UlanziPanel::onToggleVirtualCam);
    vcamLay->addWidget(m_btnSharedScene);
    vcamLay->addWidget(m_btnVirtualCam);
    root->addWidget(vcamGroup);

    if (m_manager) {
        const auto sCfg = m_manager->p2StreamConfig();
        m_editRtmpUrl->setText(sCfg.rtmpUrl);
        m_editStreamKey->setText(sCfg.streamKey);
        m_spinBitrate->setValue(sCfg.videoBitrateKbps);
        const int eIdx = m_comboEncoder->findData(sCfg.encoderId);
        if (eIdx >= 0) m_comboEncoder->setCurrentIndex(eIdx);
        m_editRecordFolder->setText(m_manager->p2RecordConfig().outputFolder);
    }

    refreshMonitors();
    refresh();
}

void UlanziPanel::refreshMonitors()
{
    m_comboMonitors->clear();
    const QList<QScreen *> screens = QGuiApplication::screens();
    for (int i = 0; i < screens.size(); ++i) {
        const QRect g = screens[i]->geometry();
        m_comboMonitors->addItem(
            QStringLiteral("Monitor %1 (%2x%3)").arg(i + 1).arg(g.width()).arg(g.height()),
            i);
    }
    if (m_manager) {
        const int idx = m_comboMonitors->findData(m_manager->cctvMonitorIndex());
        if (idx >= 0) m_comboMonitors->setCurrentIndex(idx);
    }
}

void UlanziPanel::refresh()
{
    if (!m_manager) {
        return;
    }

    if (m_manager->ulanziHid()) {
        m_lblHidStatus->setText(m_manager->ulanziHid()->statusText());
    }
    if (m_manager->wsBridge()) {
        const auto *ws = m_manager->wsBridge();
        m_lblWsStatus->setText(
            ws->isListening()
                ? QStringLiteral("WS :%1 (%2 cli)").arg(ws->port()).arg(ws->connectedClients())
                : QStringLiteral("WS OFF"));
    }

    m_comboPage->blockSignals(true);
    m_comboPage->setCurrentIndex(m_manager->ulanziPage());
    m_comboPage->blockSignals(false);

    const auto visuals = m_manager->buildUlanziKeyVisuals();
    for (int i = 0; i < visuals.size() && i < m_keyButtons.size(); ++i) {
        const auto &k = visuals[i];
        QPushButton *btn = m_keyButtons[i];
        const QString text = k.subtitle.isEmpty()
                                 ? k.title
                                 : QStringLiteral("%1\n[%2]").arg(k.title.left(14), k.subtitle);
        btn->setText(text);
        btn->setStyleSheet(
            QStringLiteral("QPushButton { border: 2px solid %1; background-color: %2; color: #f0f2f5; font-size: 10px; padding: 2px; }")
                .arg(k.borderColor.name(), k.fillColor.name()));
    }

    if (m_manager->outputRouter()) {
        const BusId cctvId = m_manager->cctvBus() ? m_manager->cctvBus()->id() : BusId::Program2;
        const bool projOpen = m_manager->outputRouter()->isProjectorOpen(cctvId);
        const bool stOn = m_manager->outputRouter()->isBusStreaming(cctvId);
        const bool recOn = m_manager->outputRouter()->isBusRecording(cctvId);
        const bool vcamOn = m_manager->outputRouter()->isVirtualCameraActive();

        m_btnProjector->setText(projOpen ? QStringLiteral("Cerrar Proyector") : QStringLiteral("Abrir Proyector"));
        m_btnStreamP2->setText(stOn ? QStringLiteral("Detener Stream P2") : QStringLiteral("Iniciar Stream P2"));
        m_btnRecordP2->setText(recOn ? QStringLiteral("Detener Grab. P2") : QStringLiteral("Grabar P2"));
        m_btnVirtualCam->setText(vcamOn ? QStringLiteral("Detener Cám. Virtual") : QStringLiteral("Iniciar Cám. Virtual"));
    }
}

void UlanziPanel::onPageComboChanged(int index)
{
    if (m_manager) {
        m_manager->setUlanziPage(index);
    }
}

void UlanziPanel::onBrightnessChanged(int value)
{
    if (m_manager && m_manager->ulanziHid()) {
        m_manager->ulanziHid()->setBrightness(value);
    }
}

void UlanziPanel::onOpenProjector()
{
    if (!m_manager || !m_manager->outputRouter()) {
        return;
    }
    const BusId cctvId = m_manager->cctvBus() ? m_manager->cctvBus()->id() : BusId::Program2;
    const int screenIdx = m_comboMonitors->currentData().toInt();
    const bool fs = m_chkFullscreen->isChecked();
    m_manager->setCctvMonitorIndex(screenIdx);
    m_manager->setCctvFullscreen(fs);

    if (m_manager->outputRouter()->isProjectorOpen(cctvId)) {
        m_manager->outputRouter()->closeProjector(cctvId);
    } else {
        m_manager->outputRouter()->openProjector(cctvId, screenIdx, fs);
    }
}

void UlanziPanel::onToggleStreamP2()
{
    if (!m_manager || !m_manager->outputRouter()) {
        return;
    }
    const BusId cctvId = m_manager->cctvBus() ? m_manager->cctvBus()->id() : BusId::Program2;
    if (m_manager->outputRouter()->isBusStreaming(cctvId)) {
        m_manager->outputRouter()->stopBusStream(cctvId);
        return;
    }

    StreamOutputConfig cfg;
    cfg.rtmpUrl = m_editRtmpUrl->text().trimmed();
    cfg.streamKey = m_editStreamKey->text().trimmed();
    cfg.videoBitrateKbps = m_spinBitrate->value();
    cfg.encoderId = m_comboEncoder->currentData().toString();
    m_manager->setP2StreamConfig(cfg);
    m_manager->outputRouter()->startBusStream(cctvId, cfg);
}

void UlanziPanel::onToggleRecordP2()
{
    if (!m_manager || !m_manager->outputRouter()) {
        return;
    }
    const BusId cctvId = m_manager->cctvBus() ? m_manager->cctvBus()->id() : BusId::Program2;
    if (m_manager->outputRouter()->isBusRecording(cctvId)) {
        m_manager->outputRouter()->stopBusRecord(cctvId);
        return;
    }

    RecordOutputConfig cfg;
    cfg.outputFolder = m_editRecordFolder->text().trimmed();
    m_manager->setP2RecordConfig(cfg);
    m_manager->outputRouter()->startBusRecord(cctvId, cfg);
}

void UlanziPanel::onToggleVirtualCam()
{
    if (!m_manager || !m_manager->outputRouter()) {
        return;
    }
    const BusId cctvId = m_manager->cctvBus() ? m_manager->cctvBus()->id() : BusId::Program2;
    m_manager->outputRouter()->toggleVirtualCameraForBus(cctvId);
}

void UlanziPanel::onCreateSharedScene()
{
    if (!m_manager || !m_manager->outputRouter()) {
        return;
    }
    const BusId cctvId = m_manager->cctvBus() ? m_manager->cctvBus()->id() : BusId::Program2;
    m_manager->outputRouter()->ensureSharedOutputScene(cctvId, QStringLiteral("[Salida Virtual] Program 2"));
    QMessageBox::information(
        this,
        QStringLiteral("Fuente Compartible Creada"),
        QStringLiteral("Se creó la escena '[Salida Virtual] Program 2' con la fuente 'Fuente Compartida - Program 2'.\n"
                       "Puedes usarla en NDI, Cámara Virtual o Source Record."));
}

} // namespace DualProgram
