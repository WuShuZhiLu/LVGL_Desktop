/**
 * @file    swipe_gesture.h
 * @brief   Shared follow-finger swipe controller for ldesk apps
 *
 * Behaviour:
 *   - left/right edge drag follows the finger and completes as "back";
 *   - bottom edge drag up follows the finger and completes as "home/close";
 *   - vertical list scrolling is not claimed; a scroll started before the
 *     claim is restored;
 *   - short drags rebound;
 *   - edge taps still click normally.
 *
 * The implementation is header-only so every app plugin can use it without
 * adding new exported host symbols. Tuning defaults match the file manager's
 * reviewed board behaviour.
 */
#ifndef LDESK_SWIPE_GESTURE_H
#define LDESK_SWIPE_GESTURE_H

#include <lvgl.h>

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>

namespace ldesk
{

class SwipeGesture
{
public:
    struct Config
    {
        lv_obj_t *root = nullptr;
        int width = 0;
        int height = 0;

        int edge = 36;
        int bottom_edge = 32;
        int claim_px = 6;
        float complete_ratio_x = 0.18f;
        float complete_ratio_y = 0.15f;
        float complete_velocity_x = 0.40f;
        float complete_velocity_y = 0.45f;

        int icon_size = 48;
        const lv_font_t *debug_font = nullptr;
        uint32_t backdrop_color = 0x000000;
        uint32_t dim_color = 0x888888;
        uint32_t debug_bg_color = 0x333333;

        std::function<bool()> can_start;
        std::function<void()> on_back;
        std::function<void()> on_home;
    };

    SwipeGesture() = default;
    ~SwipeGesture() { deinit(); }

    SwipeGesture(const SwipeGesture &) = delete;
    SwipeGesture &operator=(const SwipeGesture &) = delete;

    bool init(const Config &config)
    {
        deinit();
        m_cfg = config;
        if (m_cfg.root == nullptr) return false;

        for (lv_indev_t *indev = lv_indev_get_next(nullptr); indev != nullptr;
             indev = lv_indev_get_next(indev))
        {
            if (lv_indev_get_type(indev) != LV_INDEV_TYPE_POINTER) continue;
            m_indev = indev;
            lv_indev_add_event_cb(m_indev, event_cb, LV_EVENT_PRESSED, this);
            break;
        }
        if (m_indev == nullptr) return false;

        /* LVGL 9.2.2 does not deliver LV_EVENT_PRESSING to indev callbacks;
           poll the processed pointer position instead. 8 ms gives the
           follow-finger update two chances per 60 Hz frame without adding
           render work (invalidation is coalesced). */
        m_timer = lv_timer_create(timer_cb, 8, this);
        return true;
    }

    void deinit()
    {
        if (m_indev != nullptr)
        {
            lv_indev_remove_event_cb_with_user_data(m_indev, event_cb, this);
            m_indev = nullptr;
        }
        if (m_timer != nullptr)
        {
            lv_timer_delete(m_timer);
            m_timer = nullptr;
        }
        if (m_cfg.root != nullptr)
        {
            lv_anim_delete(m_cfg.root, nullptr);
            reset_root();
        }
        delete_backdrop();
        m_cfg.root = nullptr;
        m_scroll[0] = nullptr;
        m_scroll[1] = nullptr;
        reset_state();
    }

    /** Update the scroll containers after an app rebuilds its UI. */
    void set_scrolls(lv_obj_t *a, lv_obj_t *b = nullptr)
    {
        m_scroll[0] = a;
        m_scroll[1] = b;
    }

    bool active() const { return m_armed; }

private:
    enum class Action
    {
        None,
        Back,
        Home,
    };

    Config m_cfg;
    lv_indev_t *m_indev = nullptr;
    lv_timer_t *m_timer = nullptr;
    lv_obj_t *m_backdrop = nullptr;
    lv_obj_t *m_debug = nullptr;
    lv_obj_t *m_scroll[2] = {nullptr, nullptr};
    int m_scroll_x[2] = {0, 0};
    int m_scroll_y[2] = {0, 0};

    bool m_armed = false;
    bool m_dragging = false;
    bool m_completing = false;
    bool m_from_left = false;
    bool m_from_right = false;
    bool m_from_bottom = false;
    bool m_vertical = false;
    bool m_scroll_limit = false;
    bool m_has_applied = false;
    int m_last_dx = 0;
    int m_last_dy = 0;
    lv_point_t m_start = {};
    uint32_t m_start_ms = 0;
    int m_dx = 0;
    int m_dy = 0;
    Action m_action = Action::None;

    static bool debug_enabled()
    {
        const char *value = getenv("LDESK_GESTURE_DEBUG");
        return value != nullptr && strcmp(value, "1") == 0;
    }

    static void debug_log(const char *fmt, ...)
    {
        if (!debug_enabled()) return;
        va_list args;
        va_start(args, fmt);
        fprintf(stderr, "gesture: ");
        vfprintf(stderr, fmt, args);
        fputc('\n', stderr);
        va_end(args);
    }

    static void translate_x_cb(void *var, int32_t value)
    {
        lv_obj_set_style_translate_x(static_cast<lv_obj_t *>(var), value, 0);
    }

    static void translate_y_cb(void *var, int32_t value)
    {
        lv_obj_set_style_translate_y(static_cast<lv_obj_t *>(var), value, 0);
    }

    void restore_scroll_limit()
    {
        if (m_scroll_limit && m_indev != nullptr)
        {
            lv_indev_set_scroll_limit(m_indev, 10);
            m_scroll_limit = false;
        }
    }

    void capture_scroll()
    {
        for (int i = 0; i < 2; i++)
        {
            m_scroll_x[i] = m_scroll[i] != nullptr ? lv_obj_get_scroll_x(m_scroll[i]) : 0;
            m_scroll_y[i] = m_scroll[i] != nullptr ? lv_obj_get_scroll_y(m_scroll[i]) : 0;
        }
    }

    void restore_scroll()
    {
        for (int i = 0; i < 2; i++)
        {
            if (m_scroll[i] != nullptr)
            {
                lv_obj_scroll_to(m_scroll[i], m_scroll_x[i], m_scroll_y[i],
                                 LV_ANIM_OFF);
            }
        }
    }

    void reset_root()
    {
        if (m_cfg.root == nullptr) return;
        lv_obj_set_style_translate_x(m_cfg.root, 0, 0);
        lv_obj_set_style_translate_y(m_cfg.root, 0, 0);
        /* translate_x is folded into obj->coords by lv_obj_refr_pos(); reset
           x/y marks the position dirty so the next layout pass really moves it
           back. App roots use flex layout, so their x/y style is 0. */
        lv_obj_set_style_x(m_cfg.root, 0, 0);
        lv_obj_set_style_y(m_cfg.root, 0, 0);
        lv_obj_update_layout(m_cfg.root);
    }

    void reset_state()
    {
        restore_scroll_limit();
        m_armed = false;
        m_dragging = false;
        m_completing = false;
        m_from_left = false;
        m_from_right = false;
        m_from_bottom = false;
        m_vertical = false;
        m_dx = 0;
        m_dy = 0;
        m_action = Action::None;
        m_has_applied = false;
        m_last_dx = 0;
        m_last_dy = 0;
    }

    static lv_obj_t *line_points(lv_obj_t *parent,
                                 const lv_point_precise_t *points,
                                 uint32_t count, uint32_t color, int width)
    {
        lv_obj_t *line = lv_line_create(parent);
        auto *copy = static_cast<lv_point_precise_t *>(
            lv_malloc(sizeof(lv_point_precise_t) * count));
        if (copy == nullptr)
        {
            lv_obj_delete(line);
            return nullptr;
        }
        memcpy(copy, points, sizeof(lv_point_precise_t) * count);
        lv_line_set_points(line, copy, count);
        lv_obj_add_event_cb(line, [](lv_event_t *e) {
            lv_free(lv_event_get_user_data(e));
        }, LV_EVENT_DELETE, copy);
        lv_obj_set_style_line_color(line, lv_color_hex(color), 0);
        lv_obj_set_style_line_width(line, width, 0);
        lv_obj_set_style_line_rounded(line, true, 0);
        lv_obj_set_style_line_opa(line, LV_OPA_COVER, 0);
        return line;
    }

    static lv_obj_t *backdrop_icon_home(lv_obj_t *parent, uint32_t color, int size)
    {
        lv_obj_t *icon = lv_obj_create(parent);
        lv_obj_remove_style_all(icon);
        lv_obj_clear_flag(icon, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_clear_flag(icon, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_size(icon, size, size);
        const lv_value_precise_t h = size / 2;
        const lv_value_precise_t e = size - 1;
        lv_point_precise_t roof[] = {{1, h}, {h, 1}, {e, h}};
        lv_point_precise_t wall[] = {{3, h}, {3, e}, {e - 2, e}, {e - 2, h}};
        line_points(icon, roof, 3, color, 2);
        line_points(icon, wall, 4, color, 2);
        return icon;
    }

    static lv_obj_t *backdrop_icon_chevron(lv_obj_t *parent, uint32_t color,
                                           int size, bool left)
    {
        lv_obj_t *icon = lv_obj_create(parent);
        lv_obj_remove_style_all(icon);
        lv_obj_clear_flag(icon, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_clear_flag(icon, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_size(icon, size, size);
        const int x1 = left ? size - 4 : 4;
        const int x2 = left ? 4 : size - 4;
        lv_point_precise_t points[] = {{x1, 3}, {x2, size / 2}, {x1, size - 3}};
        line_points(icon, points, 3, color, 2);
        return icon;
    }

    void create_backdrop()
    {
        if (m_backdrop != nullptr || m_cfg.root == nullptr) return;
        lv_obj_t *parent = lv_obj_get_parent(m_cfg.root);
        if (parent == nullptr) parent = lv_screen_active();
        lv_obj_t *backdrop = lv_obj_create(parent);
        lv_obj_remove_style_all(backdrop);
        lv_obj_add_flag(backdrop, LV_OBJ_FLAG_IGNORE_LAYOUT);
        lv_obj_clear_flag(backdrop, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_clear_flag(backdrop, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_size(backdrop, lv_pct(100), lv_pct(100));
        lv_obj_set_pos(backdrop, 0, 0);
        lv_obj_set_style_bg_color(backdrop, lv_color_hex(m_cfg.backdrop_color), 0);
        lv_obj_set_style_bg_opa(backdrop, LV_OPA_COVER, 0);
        lv_obj_move_to_index(backdrop, lv_obj_get_index(m_cfg.root));
        m_backdrop = backdrop;

        if (m_vertical)
        {
            lv_obj_t *icon = backdrop_icon_home(backdrop, m_cfg.dim_color,
                                                m_cfg.icon_size);
            lv_obj_align(icon, LV_ALIGN_BOTTOM_MID, 0, -48);
        }
        else
        {
            const bool left = m_from_left || !m_from_right;
            lv_obj_t *icon = backdrop_icon_chevron(backdrop, m_cfg.dim_color,
                                                   m_cfg.icon_size, left);
            lv_obj_align(icon, left ? LV_ALIGN_LEFT_MID : LV_ALIGN_RIGHT_MID,
                         left ? 28 : -28, 0);
        }

        if (debug_enabled())
        {
            m_debug = lv_label_create(backdrop);
            if (m_cfg.debug_font != nullptr)
            {
                lv_obj_set_style_text_font(m_debug, m_cfg.debug_font, 0);
            }
            lv_obj_set_style_text_color(m_debug, lv_color_hex(m_cfg.dim_color), 0);
            lv_obj_set_style_bg_color(m_debug, lv_color_hex(m_cfg.debug_bg_color), 0);
            lv_obj_set_style_bg_opa(m_debug, LV_OPA_COVER, 0);
            lv_obj_set_style_pad_all(m_debug, 8, 0);
            lv_obj_set_style_radius(m_debug, 8, 0);
            lv_obj_align(m_debug, LV_ALIGN_TOP_LEFT, 12, 12);
        }
    }

    void delete_backdrop()
    {
        if (m_backdrop != nullptr)
        {
            lv_obj_delete(m_backdrop);
            m_backdrop = nullptr;
            m_debug = nullptr;
        }
    }

    void apply()
    {
        if (m_vertical)
        {
            const int dy = std::clamp(m_dy, -m_cfg.height, 0);
            if (m_has_applied && dy == m_last_dy) return;
            m_last_dy = dy;
            m_last_dx = 0;
            lv_obj_set_style_translate_y(m_cfg.root, dy, 0);
        }
        else
        {
            const int dx = std::clamp(m_dx, -m_cfg.width, m_cfg.width);
            if (m_has_applied && dx == m_last_dx) return;
            m_last_dx = dx;
            m_last_dy = 0;
            lv_obj_set_style_translate_x(m_cfg.root, dx, 0);
        }
        m_has_applied = true;

        if (m_debug != nullptr)
        {
            const uint32_t elapsed = lv_tick_get() - m_start_ms;
            const double v = elapsed > 0
                ? (double)std::max(std::abs(m_dx), std::abs(m_dy)) / elapsed
                : 0.0;
            lv_label_set_text_fmt(m_debug, "dx=%d dy=%d\nv=%.2f px/ms",
                                  m_dx, m_dy, v);
        }
    }

    void animate(bool complete)
    {
        m_completing = true;
        int target_x = 0;
        int target_y = 0;
        if (complete)
        {
            if (m_vertical) target_y = -m_cfg.height;
            else target_x = m_dx >= 0 ? m_cfg.width : -m_cfg.width;
        }

        lv_anim_t anim;
        lv_anim_init(&anim);
        lv_anim_set_var(&anim, m_cfg.root);
        lv_anim_set_user_data(&anim, this);
        lv_anim_set_duration(&anim, complete ? 180 : 200);
        lv_anim_set_path_cb(&anim, complete ? lv_anim_path_ease_in
                                            : lv_anim_path_ease_out);
        lv_anim_set_completed_cb(&anim, complete ? completed_cb : cancelled_cb);
        if (m_vertical)
        {
            lv_anim_set_values(&anim, m_dy, target_y);
            lv_anim_set_exec_cb(&anim, translate_y_cb);
        }
        else
        {
            lv_anim_set_values(&anim, m_dx, target_x);
            lv_anim_set_exec_cb(&anim, translate_x_cb);
        }
        lv_anim_start(&anim);
    }

    void finish()
    {
        if (!m_armed || m_completing) return;
        if (!m_dragging)
        {
            debug_log("end tap dx=%d dy=%d", m_dx, m_dy);
            reset_state();
            return;
        }

        const uint32_t elapsed = lv_tick_get() - m_start_ms;
        const double vx = elapsed > 0 ? (double)m_dx / elapsed : 0.0;
        const double vy = elapsed > 0 ? (double)m_dy / elapsed : 0.0;
        bool complete = false;
        if (m_vertical)
        {
            complete = std::abs(m_dy) > m_cfg.height * m_cfg.complete_ratio_y ||
                       std::abs(vy) > m_cfg.complete_velocity_y;
        }
        else
        {
            complete = std::abs(m_dx) > m_cfg.width * m_cfg.complete_ratio_x ||
                       std::abs(vx) > m_cfg.complete_velocity_x;
        }
        debug_log("end dx=%d dy=%d elapsed=%u vx=%.2f vy=%.2f drag=%d complete=%d",
                  m_dx, m_dy, elapsed, vx, vy, (int)m_dragging, (int)complete);
        animate(complete);
    }

    static void completed_cb(lv_anim_t *anim)
    {
        auto *self = static_cast<SwipeGesture *>(lv_anim_get_user_data(anim));
        if (self == nullptr) return;
        const Action action = self->m_action;
        /* Back rebuilds the page, so the root must be at 0 before the app
           rebuilds. Home leaves the app: keep it off-screen and let app-host
           reset the root when the process is resumed; snapping it back to the
           centre before yielding flashes the page over the desktop. */
        if (action != Action::Home) self->reset_root();
        self->delete_backdrop();
        self->reset_state();
        if (action == Action::Back)
        {
            if (self->m_cfg.on_back) self->m_cfg.on_back();
        }
        else if (action == Action::Home)
        {
            if (self->m_cfg.on_home) self->m_cfg.on_home();
        }
        if (debug_enabled())
        {
            lv_obj_t *root = self->m_cfg.root;
            lv_obj_t *scroll = self->m_scroll[0];
            fprintf(stderr,
                    "gesture: after action tx=%d ty=%d root_w=%d root_x=%d list_x=%d\n",
                    root != nullptr ? (int)lv_obj_get_style_translate_x(root, 0) : -1,
                    root != nullptr ? (int)lv_obj_get_style_translate_y(root, 0) : -1,
                    root != nullptr ? (int)lv_obj_get_width(root) : -1,
                    root != nullptr ? (int)lv_obj_get_x(root) : -1,
                    scroll != nullptr ? (int)lv_obj_get_scroll_x(scroll) : -1);
        }
    }

    static void cancelled_cb(lv_anim_t *anim)
    {
        auto *self = static_cast<SwipeGesture *>(lv_anim_get_user_data(anim));
        if (self == nullptr) return;
        self->reset_root();
        self->delete_backdrop();
        self->reset_state();
    }

    static void timer_cb(lv_timer_t *timer)
    {
        auto *self = static_cast<SwipeGesture *>(lv_timer_get_user_data(timer));
        if (self == nullptr || !self->m_armed || self->m_completing ||
            self->m_indev == nullptr)
        {
            return;
        }

        lv_point_t point = {};
        lv_indev_get_point(self->m_indev, &point);
        self->m_dx = point.x - self->m_start.x;
        self->m_dy = point.y - self->m_start.y;

        if (!self->m_dragging)
        {
            const int ax = std::abs(self->m_dx);
            const int ay = std::abs(self->m_dy);
            if (std::max(ax, ay) < self->m_cfg.claim_px) return;

            if (self->m_from_left && self->m_dx > 0 && ax > ay)
            {
                self->m_dragging = true;
                self->m_action = Action::Back;
            }
            else if (self->m_from_right && self->m_dx < 0 && ax > ay)
            {
                self->m_dragging = true;
                self->m_action = Action::Back;
            }
            else if (self->m_from_bottom && self->m_dy < 0 && ay > ax)
            {
                self->m_dragging = true;
                self->m_vertical = true;
                self->m_action = Action::Home;
            }
            else
            {
                self->m_armed = false;
                self->restore_scroll_limit();
                debug_log("not claimed dx=%d dy=%d (axis/direction)",
                          self->m_dx, self->m_dy);
                return;
            }

            self->restore_scroll();
            self->restore_scroll_limit();
            lv_indev_wait_release(self->m_indev);
            self->create_backdrop();
            debug_log("claim dx=%d dy=%d vertical=%d", self->m_dx, self->m_dy,
                      (int)self->m_vertical);
        }

        if (lv_indev_get_state(self->m_indev) == LV_INDEV_STATE_RELEASED)
        {
            self->finish();
            return;
        }
        self->apply();
    }

    static void event_cb(lv_event_t *event)
    {
        auto *self = static_cast<SwipeGesture *>(lv_event_get_user_data(event));
        if (self == nullptr) return;
        if (lv_event_get_code(event) != LV_EVENT_PRESSED) return;

        /* A new press can arrive before the 16 ms timer noticed the previous
           release. If that gesture never became a drag it is safe to re-arm. */
        if (self->m_armed && !self->m_dragging) self->reset_state();
        if (self->m_armed || self->m_completing) return;
        if (self->m_cfg.can_start && !self->m_cfg.can_start()) return;

        lv_indev_t *indev = lv_indev_active();
        if (indev == nullptr) return;
        lv_point_t point = {};
        lv_indev_get_point(indev, &point);

        self->m_from_left = point.x <= self->m_cfg.edge;
        self->m_from_right = point.x >= self->m_cfg.width - self->m_cfg.edge;
        self->m_from_bottom = point.y >= self->m_cfg.height - self->m_cfg.bottom_edge;
        if (!self->m_from_left && !self->m_from_right && !self->m_from_bottom)
        {
            return;
        }

        self->m_armed = true;
        self->m_dragging = false;
        self->m_completing = false;
        self->m_vertical = false;
        self->m_start = point;
        self->m_start_ms = lv_tick_get();
        self->m_dx = 0;
        self->m_dy = 0;
        self->m_action = Action::None;
        self->capture_scroll();
        lv_indev_set_scroll_limit(indev, 16);
        self->m_scroll_limit = true;
        debug_log("start x=%d y=%d left=%d right=%d bottom=%d",
                  point.x, point.y, (int)self->m_from_left,
                  (int)self->m_from_right, (int)self->m_from_bottom);
    }
};

} /* namespace ldesk */

#endif /* LDESK_SWIPE_GESTURE_H */
