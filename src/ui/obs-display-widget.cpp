#include "obs-display-widget.h"

#include <graphics/graphics.h>
#include <QResizeEvent>
#include <QShowEvent>
#include <QWindow>

namespace DualProgram {

ObsDisplayWidget::ObsDisplayWidget(QWidget *parent)
    : QWidget(parent)
{
    setAttribute(Qt::WA_PaintOnScreen);
    setAttribute(Qt::WA_StaticContents);
    setAttribute(Qt::WA_NoSystemBackground);
    setAttribute(Qt::WA_OpaquePaintEvent);
    setAttribute(Qt::WA_DontCreateNativeAncestors);
    setAttribute(Qt::WA_NativeWindow);
    setMinimumSize(160, 90);
}

ObsDisplayWidget::~ObsDisplayWidget()
{
    destroyDisplay();
}

void ObsDisplayWidget::setBus(ProgramBus *bus)
{
    m_bus = bus;
}

void ObsDisplayWidget::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    createDisplay();
}

void ObsDisplayWidget::hideEvent(QHideEvent *event)
{
    destroyDisplay();
    QWidget::hideEvent(event);
}

void ObsDisplayWidget::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    updateDisplaySize();
}

void ObsDisplayWidget::createDisplay()
{
    if (m_display || !isVisible()) {
        return;
    }

    const qreal dpr = devicePixelRatioF();
    const uint32_t w = static_cast<uint32_t>(qMax(1, static_cast<int>(width() * dpr)));
    const uint32_t h = static_cast<uint32_t>(qMax(1, static_cast<int>(height() * dpr)));

    struct gs_init_data info = {};
    info.cx = w;
    info.cy = h;
    info.format = GS_BGRA;
    info.zsformat = GS_ZS_NONE;
    info.num_backbuffers = 2;

#if defined(_WIN32)
    info.window.hwnd = reinterpret_cast<void *>(winId());
#elif defined(__APPLE__)
    info.window.view = reinterpret_cast<void *>(winId());
#else
    info.window.id = static_cast<uint32_t>(winId());
#endif

    m_display = obs_display_create(&info, 0xFF141414);
    if (m_display) {
        obs_display_add_draw_callback(m_display, ObsDisplayWidget::drawCallback, this);
    }
}

void ObsDisplayWidget::destroyDisplay()
{
    if (m_display) {
        obs_display_remove_draw_callback(m_display, ObsDisplayWidget::drawCallback, this);
        obs_display_destroy(m_display);
        m_display = nullptr;
    }
}

void ObsDisplayWidget::updateDisplaySize()
{
    if (!m_display) {
        return;
    }
    const qreal dpr = devicePixelRatioF();
    const uint32_t w = static_cast<uint32_t>(qMax(1, static_cast<int>(width() * dpr)));
    const uint32_t h = static_cast<uint32_t>(qMax(1, static_cast<int>(height() * dpr)));
    obs_display_resize(m_display, w, h);
}

void ObsDisplayWidget::drawCallback(void *data, uint32_t cx, uint32_t cy)
{
    auto *self = static_cast<ObsDisplayWidget *>(data);
    if (!self || !self->m_bus) {
        return;
    }

    obs_view_t *view = self->m_bus->view();
    if (!view) {
        return;
    }

    struct obs_video_info ovi = {};
    if (!obs_get_video_info(&ovi) || ovi.base_width == 0 || ovi.base_height == 0) {
        ovi.base_width = 1920;
        ovi.base_height = 1080;
    }

    const float baseAspect = static_cast<float>(ovi.base_width) / static_cast<float>(ovi.base_height);
    const float winAspect = (cy > 0) ? (static_cast<float>(cx) / static_cast<float>(cy)) : baseAspect;

    uint32_t drawW = cx;
    uint32_t drawH = cy;
    int32_t drawX = 0;
    int32_t drawY = 0;

    if (winAspect > baseAspect) {
        drawW = static_cast<uint32_t>(static_cast<float>(cy) * baseAspect);
        drawX = static_cast<int32_t>((cx - drawW) / 2);
    } else {
        drawH = static_cast<uint32_t>(static_cast<float>(cx) / baseAspect);
        drawY = static_cast<int32_t>((cy - drawH) / 2);
    }

    gs_viewport_push();
    gs_projection_push();
    gs_set_viewport(drawX, drawY, static_cast<int>(drawW), static_cast<int>(drawH));
    gs_ortho(0.0f, static_cast<float>(ovi.base_width),
             0.0f, static_cast<float>(ovi.base_height),
             -100.0f, 100.0f);

    obs_view_render(view);

    gs_projection_pop();
    gs_viewport_pop();
}

} // namespace DualProgram
