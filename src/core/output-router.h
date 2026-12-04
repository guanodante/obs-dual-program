#pragma once

#include "program-bus.h"

#include <obs.h>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QWidget>

namespace DualProgram {

class ObsDisplayWidget;

struct StreamOutputConfig {
    QString rtmpUrl = QStringLiteral("rtmp://a.rtmp.youtube.com/live2");
    QString streamKey;
    int videoBitrateKbps = 4500;
    int audioBitrateKbps = 160;
    QString encoderId = QStringLiteral("obs_x264"); // or jim_nvenc
};

struct RecordOutputConfig {
    QString outputFolder;
    QString format = QStringLiteral("mkv");
    int videoBitrateKbps = 8000;
    int audioBitrateKbps = 192;
};

class BusProjectorWindow : public QWidget {
    Q_OBJECT

public:
    explicit BusProjectorWindow(ProgramBus *bus, QWidget *parent = nullptr);
    ~BusProjectorWindow() override;

    void openOnScreen(int screenIndex, bool fullscreen);

signals:
    void closed();

protected:
    void keyPressEvent(QKeyEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void closeEvent(QCloseEvent *event) override;

private:
    ProgramBus *m_bus = nullptr;
    ObsDisplayWidget *m_display = nullptr;
    bool m_fullscreen = false;
};

class OutputRouter : public QObject {
    Q_OBJECT

public:
    explicit OutputRouter(ProgramBus *bus1, ProgramBus *bus2, QObject *parent = nullptr);
    ~OutputRouter() override;

    void shutdown();

    // 1. Proyector Pantalla Completa / Ventana (HDMI / Monitor / Capturadora)
    void openProjector(BusId busId, int screenIndex, bool fullscreen);
    void closeProjector(BusId busId);
    bool isProjectorOpen(BusId busId) const;

    // 2. Salida de Stream / Grabación independiente por Bus
    bool startBusStream(BusId busId, const StreamOutputConfig &cfg);
    void stopBusStream(BusId busId);
    bool isBusStreaming(BusId busId) const;

    bool startBusRecord(BusId busId, const RecordOutputConfig &cfg);
    void stopBusRecord(BusId busId);
    bool isBusRecording(BusId busId) const;

    // 3. Fuente compartible / Cámara Virtual
    // Creates or selects an internal scene containing Dual Bus Source so VirtualCam / NDI can consume it
    bool ensureSharedOutputScene(BusId busId, const QString &sceneName);
    bool toggleVirtualCameraForBus(BusId busId);
    bool isVirtualCameraActive() const;

signals:
    void outputStateChanged();
    void outputError(const QString &message);

private:
    struct BusOutputHandles {
        QPointer<BusProjectorWindow> projector;
        obs_output_t *streamOutput = nullptr;
        obs_service_t *streamService = nullptr;
        obs_encoder_t *streamVideoEnc = nullptr;
        obs_encoder_t *streamAudioEnc = nullptr;

        obs_output_t *recordOutput = nullptr;
        obs_encoder_t *recordVideoEnc = nullptr;
        obs_encoder_t *recordAudioEnc = nullptr;
    };

    ProgramBus *busFor(BusId busId) const;
    BusOutputHandles &handlesFor(BusId busId);
    const BusOutputHandles &handlesFor(BusId busId) const;
    obs_encoder_t *createVideoEncoder(const QString &preferredId, const QString &name,
                                      int bitrateKbps, video_t *video) const;
    obs_encoder_t *createAudioEncoder(const QString &name, int bitrateKbps) const;

    ProgramBus *m_bus1 = nullptr;
    ProgramBus *m_bus2 = nullptr;
    BusOutputHandles m_h1;
    BusOutputHandles m_h2;
};

} // namespace DualProgram
