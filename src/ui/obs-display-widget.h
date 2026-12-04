#pragma once

#include "../core/program-bus.h"

#include <obs.h>
#include <QWidget>

namespace DualProgram {

class ObsDisplayWidget : public QWidget {
    Q_OBJECT

public:
    explicit ObsDisplayWidget(QWidget *parent = nullptr);
    ~ObsDisplayWidget() override;

    void setBus(ProgramBus *bus);
    ProgramBus *bus() const { return m_bus; }

    QPaintEngine *paintEngine() const override { return nullptr; }

protected:
    void showEvent(QShowEvent *event) override;
    void hideEvent(QHideEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private:
    void createDisplay();
    void destroyDisplay();
    void updateDisplaySize();
    static void drawCallback(void *data, uint32_t cx, uint32_t cy);

    ProgramBus *m_bus = nullptr;
    obs_display_t *m_display = nullptr;
};

} // namespace DualProgram
