#include "output-router.h"
#include "../ui/obs-display-widget.h"

#include <obs-frontend-api.h>
#include <QApplication>
#include <QCloseEvent>
#include <QDateTime>
#include <QDir>
#include <QKeyEvent>
#include <QScreen>
#include <QStandardPaths>
#include <QVBoxLayout>

namespace DualProgram {

// ==================== BusProjectorWindow ====================

BusProjectorWindow::BusProjectorWindow(ProgramBus *bus, QWidget *parent)
    : QWidget(parent, Qt::Window), m_bus(bus)
{
    setAttribute(Qt::WA_DeleteOnClose, false);
    setStyleSheet(QStringLiteral("background-color: #000000;"));
    setWindowTitle(bus ? QStringLiteral("Proyector - %1").arg(bus->displayName())
                       : QStringLiteral("Proyector Dual Program"));

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    m_display = new ObsDisplayWidget(this);
    m_display->setBus(bus);
    layout->addWidget(m_display);
}

BusProjectorWindow::~BusProjectorWindow() = default;

void BusProjectorWindow::openOnScreen(int screenIndex, bool fullscreen)
{
    m_fullscreen = fullscreen;
    const QList<QScreen *> screens = QGuiApplication::screens();
    QScreen *targetScreen = (screenIndex >= 0 && screenIndex < screens.size())
                                ? screens[screenIndex]
                                : QGuiApplication::primaryScreen();

    if (fullscreen && targetScreen) {
        setWindowFlags(Qt::Window | Qt::FramelessWindowHint);
        setGeometry(targetScreen->geometry());
        showFullScreen();
    } else {
        setWindowFlags(Qt::Window);
        if (targetScreen) {
            const QRect avail = targetScreen->availableGeometry();
            resize(1280, 720);
            move(avail.center() - rect().center());
        } else {
            resize(1280, 720);
        }
        showNormal();
    }
    raise();
    activateWindow();
}

void BusProjectorWindow::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Escape) {
        close();
        return;
    }
    QWidget::keyPressEvent(event);
}

void BusProjectorWindow::mouseDoubleClickEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        if (isFullScreen()) {
            setWindowFlags(Qt::Window);
            showNormal();
            resize(1280, 720);
        } else {
            setWindowFlags(Qt::Window | Qt::FramelessWindowHint);
            showFullScreen();
        }
    }
    QWidget::mouseDoubleClickEvent(event);
}

void BusProjectorWindow::closeEvent(QCloseEvent *event)
{
    emit closed();
    QWidget::closeEvent(event);
}

// ==================== OutputRouter ====================

OutputRouter::OutputRouter(ProgramBus *bus1, ProgramBus *bus2, QObject *parent)
    : QObject(parent), m_bus1(bus1), m_bus2(bus2)
{
}

OutputRouter::~OutputRouter()
{
    shutdown();
}

void OutputRouter::shutdown()
{
    stopBusStream(BusId::Program1);
    stopBusStream(BusId::Program2);
    stopBusRecord(BusId::Program1);
    stopBusRecord(BusId::Program2);
    closeProjector(BusId::Program1);
    closeProjector(BusId::Program2);
}

ProgramBus *OutputRouter::busFor(BusId busId) const
{
    return (busId == BusId::Program1) ? m_bus1 : m_bus2;
}

OutputRouter::BusOutputHandles &OutputRouter::handlesFor(BusId busId)
{
    return (busId == BusId::Program1) ? m_h1 : m_h2;
}

const OutputRouter::BusOutputHandles &OutputRouter::handlesFor(BusId busId) const
{
    return (busId == BusId::Program1) ? m_h1 : m_h2;
}

void OutputRouter::openProjector(BusId busId, int screenIndex, bool fullscreen)
{
    ProgramBus *bus = busFor(busId);
    if (!bus) {
        return;
    }
    BusOutputHandles &h = handlesFor(busId);
    if (!h.projector) {
        h.projector = new BusProjectorWindow(bus, nullptr);
        connect(h.projector, &BusProjectorWindow::closed, this, [this]() {
            emit outputStateChanged();
        });
    }
    h.projector->openOnScreen(screenIndex, fullscreen);
    emit outputStateChanged();
}

void OutputRouter::closeProjector(BusId busId)
{
    BusOutputHandles &h = handlesFor(busId);
    if (h.projector) {
        h.projector->close();
        h.projector->deleteLater();
        h.projector = nullptr;
        emit outputStateChanged();
    }
}

bool OutputRouter::isProjectorOpen(BusId busId) const
{
    const BusOutputHandles &h = handlesFor(busId);
    return h.projector && h.projector->isVisible();
}

obs_encoder_t *OutputRouter::createVideoEncoder(const QString &preferredId, const QString &name,
                                                int bitrateKbps, video_t *video) const
{
    if (!video) {
        return nullptr;
    }

    obs_data_t *settings = obs_data_create();
    obs_data_set_int(settings, "bitrate", bitrateKbps);
    obs_data_set_string(settings, "rate_control", "CBR");
    obs_data_set_int(settings, "keyint_sec", 2);
    if (preferredId == QStringLiteral("obs_x264")) {
        obs_data_set_string(settings, "preset", "veryfast");
        obs_data_set_string(settings, "profile", "high");
    }

    obs_encoder_t *enc = obs_video_encoder_create(preferredId.toUtf8().constData(),
                                                  name.toUtf8().constData(),
                                                  settings,
                                                  nullptr);
    if (!enc && preferredId != QStringLiteral("obs_x264")) {
        enc = obs_video_encoder_create("obs_x264", name.toUtf8().constData(), settings, nullptr);
    }
    obs_data_release(settings);

    if (enc) {
        obs_encoder_set_video(enc, video);
    }
    return enc;
}

obs_encoder_t *OutputRouter::createAudioEncoder(const QString &name, int bitrateKbps) const
{
    obs_data_t *settings = obs_data_create();
    obs_data_set_int(settings, "bitrate", bitrateKbps);
    obs_encoder_t *enc = obs_audio_encoder_create("ffmpeg_aac",
                                                  name.toUtf8().constData(),
                                                  settings,
                                                  0,
                                                  nullptr);
    obs_data_release(settings);
    if (enc) {
        obs_encoder_set_audio(enc, obs_get_audio());
    }
    return enc;
}

bool OutputRouter::startBusStream(BusId busId, const StreamOutputConfig &cfg)
{
    ProgramBus *bus = busFor(busId);
    if (!bus || !bus->video()) {
        emit outputError(QStringLiteral("El bus de video no está inicializado."));
        return false;
    }
    if (cfg.rtmpUrl.trimmed().isEmpty() || cfg.streamKey.trimmed().isEmpty()) {
        emit outputError(QStringLiteral("Falta URL RTMP o Stream Key para la salida independiente."));
        return false;
    }

    stopBusStream(busId);
    BusOutputHandles &h = handlesFor(busId);

    const QString prefix = (busId == BusId::Program1) ? QStringLiteral("P1") : QStringLiteral("P2");

    obs_data_t *svcSettings = obs_data_create();
    obs_data_set_string(svcSettings, "server", cfg.rtmpUrl.trimmed().toUtf8().constData());
    obs_data_set_string(svcSettings, "key", cfg.streamKey.trimmed().toUtf8().constData());
    h.streamService = obs_service_create("rtmp_custom",
                                         QStringLiteral("DualProg_Svc_%1").arg(prefix).toUtf8().constData(),
                                         svcSettings,
                                         nullptr);
    obs_data_release(svcSettings);

    h.streamVideoEnc = createVideoEncoder(cfg.encoderId,
                                          QStringLiteral("DualProg_VEnc_Stream_%1").arg(prefix),
                                          cfg.videoBitrateKbps,
                                          bus->video());
    h.streamAudioEnc = createAudioEncoder(QStringLiteral("DualProg_AEnc_Stream_%1").arg(prefix),
                                          cfg.audioBitrateKbps);
    h.streamOutput = obs_output_create("rtmp_output",
                                       QStringLiteral("DualProg_RTMP_%1").arg(prefix).toUtf8().constData(),
                                       nullptr,
                                       nullptr);

    if (!h.streamService || !h.streamVideoEnc || !h.streamAudioEnc || !h.streamOutput) {
        stopBusStream(busId);
        emit outputError(QStringLiteral("No se pudieron crear los codificadores o la salida RTMP."));
        return false;
    }

    obs_output_set_video_encoder(h.streamOutput, h.streamVideoEnc);
    obs_output_set_audio_encoder(h.streamOutput, h.streamAudioEnc, 0);
    obs_output_set_service(h.streamOutput, h.streamService);

    if (!obs_output_start(h.streamOutput)) {
        const char *err = obs_output_get_last_error(h.streamOutput);
        const QString msg = err ? QString::fromUtf8(err) : QStringLiteral("Error al iniciar salida RTMP");
        stopBusStream(busId);
        emit outputError(msg);
        return false;
    }

    emit outputStateChanged();
    return true;
}

void OutputRouter::stopBusStream(BusId busId)
{
    BusOutputHandles &h = handlesFor(busId);
    if (h.streamOutput) {
        if (obs_output_active(h.streamOutput)) {
            obs_output_stop(h.streamOutput);
        }
        obs_output_release(h.streamOutput);
        h.streamOutput = nullptr;
    }
    if (h.streamVideoEnc) {
        obs_encoder_release(h.streamVideoEnc);
        h.streamVideoEnc = nullptr;
    }
    if (h.streamAudioEnc) {
        obs_encoder_release(h.streamAudioEnc);
        h.streamAudioEnc = nullptr;
    }
    if (h.streamService) {
        obs_service_release(h.streamService);
        h.streamService = nullptr;
    }
    emit outputStateChanged();
}

bool OutputRouter::isBusStreaming(BusId busId) const
{
    const BusOutputHandles &h = handlesFor(busId);
    return h.streamOutput && obs_output_active(h.streamOutput);
}

bool OutputRouter::startBusRecord(BusId busId, const RecordOutputConfig &cfg)
{
    ProgramBus *bus = busFor(busId);
    if (!bus || !bus->video()) {
        emit outputError(QStringLiteral("El bus de video no está inicializado."));
        return false;
    }

    stopBusRecord(busId);
    BusOutputHandles &h = handlesFor(busId);
    const QString prefix = (busId == BusId::Program1) ? QStringLiteral("P1") : QStringLiteral("P2");

    QString folder = cfg.outputFolder.trimmed();
    if (folder.isEmpty()) {
        folder = QStandardPaths::writableLocation(QStandardPaths::MoviesLocation);
    }
    QDir().mkpath(folder);
    const QString stamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd_HH-mm-ss"));
    const QString ext = cfg.format.isEmpty() ? QStringLiteral("mkv") : cfg.format;
    const QString filePath = QDir(folder).filePath(QStringLiteral("%1_%2.%3").arg(prefix, stamp, ext));

    obs_data_t *recSettings = obs_data_create();
    obs_data_set_string(recSettings, "path", filePath.toUtf8().constData());

    h.recordVideoEnc = createVideoEncoder(QStringLiteral("obs_x264"),
                                          QStringLiteral("DualProg_VEnc_Rec_%1").arg(prefix),
                                          cfg.videoBitrateKbps,
                                          bus->video());
    h.recordAudioEnc = createAudioEncoder(QStringLiteral("DualProg_AEnc_Rec_%1").arg(prefix),
                                          cfg.audioBitrateKbps);
    h.recordOutput = obs_output_create("ffmpeg_muxer",
                                       QStringLiteral("DualProg_Rec_%1").arg(prefix).toUtf8().constData(),
                                       recSettings,
                                       nullptr);
    obs_data_release(recSettings);

    if (!h.recordVideoEnc || !h.recordAudioEnc || !h.recordOutput) {
        stopBusRecord(busId);
        emit outputError(QStringLiteral("No se pudo crear la salida de grabación independiente."));
        return false;
    }

    obs_output_set_video_encoder(h.recordOutput, h.recordVideoEnc);
    obs_output_set_audio_encoder(h.recordOutput, h.recordAudioEnc, 0);

    if (!obs_output_start(h.recordOutput)) {
        const char *err = obs_output_get_last_error(h.recordOutput);
        const QString msg = err ? QString::fromUtf8(err) : QStringLiteral("Error al iniciar grabación");
        stopBusRecord(busId);
        emit outputError(msg);
        return false;
    }

    emit outputStateChanged();
    return true;
}

void OutputRouter::stopBusRecord(BusId busId)
{
    BusOutputHandles &h = handlesFor(busId);
    if (h.recordOutput) {
        if (obs_output_active(h.recordOutput)) {
            obs_output_stop(h.recordOutput);
        }
        obs_output_release(h.recordOutput);
        h.recordOutput = nullptr;
    }
    if (h.recordVideoEnc) {
        obs_encoder_release(h.recordVideoEnc);
        h.recordVideoEnc = nullptr;
    }
    if (h.recordAudioEnc) {
        obs_encoder_release(h.recordAudioEnc);
        h.recordAudioEnc = nullptr;
    }
    emit outputStateChanged();
}

bool OutputRouter::isBusRecording(BusId busId) const
{
    const BusOutputHandles &h = handlesFor(busId);
    return h.recordOutput && obs_output_active(h.recordOutput);
}

bool OutputRouter::ensureSharedOutputScene(BusId busId, const QString &sceneName)
{
    if (sceneName.trimmed().isEmpty()) {
        return false;
    }

    obs_source_t *existingScene = obs_get_source_by_name(sceneName.toUtf8().constData());
    obs_scene_t *scene = nullptr;
    if (existingScene) {
        scene = obs_scene_from_source(existingScene);
    } else {
        scene = obs_scene_create(sceneName.toUtf8().constData());
    }

    if (!scene) {
        if (existingScene) obs_source_release(existingScene);
        return false;
    }

    const QString sourceName = (busId == BusId::Program1)
                                   ? QStringLiteral("Fuente Compartida - Program 1")
                                   : QStringLiteral("Fuente Compartida - Program 2");
    obs_source_t *busSrc = obs_get_source_by_name(sourceName.toUtf8().constData());
    if (!busSrc) {
        obs_data_t *settings = obs_data_create();
        obs_data_set_int(settings, "bus_index", static_cast<int>(busId));
        busSrc = obs_source_create("obs_dual_program_bus_source",
                                   sourceName.toUtf8().constData(),
                                   settings,
                                   nullptr);
        obs_data_release(settings);
        if (busSrc) {
            obs_scene_add(scene, busSrc);
        }
    }

    if (busSrc) obs_source_release(busSrc);
    if (existingScene) {
        obs_source_release(existingScene);
    } else {
        obs_scene_release(scene);
    }
    emit outputStateChanged();
    return true;
}

bool OutputRouter::toggleVirtualCameraForBus(BusId busId)
{
    const QString vcamScene = (busId == BusId::Program1)
                                  ? QStringLiteral("[Salida Virtual] Program 1")
                                  : QStringLiteral("[Salida Virtual] Program 2");
    ensureSharedOutputScene(busId, vcamScene);

    if (obs_frontend_virtualcam_active()) {
        obs_frontend_stop_virtualcam();
    } else {
        obs_frontend_start_virtualcam();
    }
    emit outputStateChanged();
    return obs_frontend_virtualcam_active();
}

bool OutputRouter::isVirtualCameraActive() const
{
    return obs_frontend_virtualcam_active();
}

} // namespace DualProgram
