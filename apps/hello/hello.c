/**
 * @file    hello.c
 * @brief   ldesk 示例插件应用:验证加载器与生命周期
 * @note    入口 ABI:int ldesk_app_main(lv_obj_t *parent);
 *          LVGL 符号由宿主进程导出,模块不链接任何库;
 *          回调用静态函数,保持 C/C++ 应用均可用此模板
 * @version 0.2.0
 * @date    2026-11-23
 */
#include <lvgl.h>

static int s_click_count = 0;

/**
 * @brief  按钮点击计数回调
 */
static void btn_click_cb(lv_event_t *e)
{
    s_click_count++;
    lv_obj_t *label = (lv_obj_t *)lv_event_get_user_data(e);
    lv_label_set_text_fmt(label, "clicked: %d", s_click_count);
}

/**
 * @brief  应用入口,把 UI 建在 parent 上
 */
int ldesk_app_main(lv_obj_t *parent)
{
    lv_obj_set_flex_flow(parent, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(parent, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);

    lv_obj_t *title = lv_label_create(parent);
    lv_label_set_text(title, "Hello, ldesk!");
    lv_obj_set_style_text_font(title, &lv_font_montserrat_28, 0);
    lv_obj_set_style_text_color(title, lv_color_hex(0xffffff), 0);

    lv_obj_t *btn = lv_button_create(parent);
    lv_obj_t *btn_label = lv_label_create(btn);
    lv_label_set_text(btn_label, "click me");
    lv_obj_add_event_cb(btn, btn_click_cb, LV_EVENT_CLICKED, btn_label);

    return 0;
}
