/**
 * @file    sim_display_backend.h
 * @brief   In-memory display backend for host/qemu app-host diagnostics
 */
#ifndef LDESK_DISPLAY_SIM_DISPLAY_BACKEND_H
#define LDESK_DISPLAY_SIM_DISPLAY_BACKEND_H

#include <ldesk/display/display_backend.h>

#include <cstdint>
#include <vector>

namespace ldesk
{

class SimDisplayBackend final : public IDisplayBackend
{
public:
    bool init(const ConfDisplay &conf) override;
    lv_display_t *create_display() override;
    int width() const override { return m_logical_w; }
    int height() const override { return m_logical_h; }
    int dpi() const override { return 0; }
    void deinit() override;

private:
    static void flush_cb(lv_display_t *disp, const lv_area_t *area,
                         uint8_t *px_map);

    int m_physical_w = 800;
    int m_physical_h = 480;
    int m_logical_w = 800;
    int m_logical_h = 480;
    int m_rotation = 0;
    lv_display_t *m_disp = nullptr;
    std::vector<uint8_t> m_draw_buf;
};

} /* namespace ldesk */

#endif /* LDESK_DISPLAY_SIM_DISPLAY_BACKEND_H */
