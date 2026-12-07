/**
 * @file    conf.h
 * @brief   ldesk 配置解析模块
 * @note    解析 INI 风格配置文件,支持 [section] / key = value / ';' 注释,
 *          未出现的键保持代码内默认值;
 *          顶层 include = <path> 可组合设备 profile 与面板 profile
 * @version 0.2.0
 * @date    2026-11-23
 */
#ifndef LDESK_CORE_CONF_H
#define LDESK_CORE_CONF_H

#include <string>

namespace ldesk
{

/**
 * @brief 显示相关配置
 */
struct ConfDisplay
{
    /**
     * @brief 显示后端,必须由开发者显式指定
     * @note  drm   : device 填 DRM connector 名,如 DSI-1/HDMI-A-1
     *        fbdev : device 填 framebuffer 节点,如 /dev/fb0
     */
    std::string backend = "drm";
    std::string device;               ///< DRM connector 名或 fbdev 节点,必填
    int width = 0;                    ///< 目标宽度(像素),必填
    int height = 0;                   ///< 目标高度(像素),必填
    int rotation = 0;                 ///< 用户视角顺时针角度:0/90/180/270
    float diagonal_in = 0.0f;         ///< 面板对角线英寸;0=按 EDID,没有则未知
};

/**
 * @brief UI 相关配置
 */
struct ConfUi
{
    float scale = 1.0f;               ///< 全局缩放比
    std::string theme = "dark";      ///< 主题名
    std::string taskbar_pos = "bottom";
    std::string wallpaper = "/opt/ldesk/wallpapers/tide.jpg"; ///< 桌面背景 PNG/JPG
    std::string wallpaper_dir = "/opt/ldesk/wallpapers"; ///< 设置页可选壁纸目录
};

/**
 * @brief 可选背光配置
 */
struct ConfBacklight
{
    std::string device = "none"; ///< none 或 /sys/class/backlight/<name>
};

/**
 * @brief 网络后端能力
 */
struct ConfNetwork
{
    std::string backend = "none"; ///< none | nm
};

/**
 * @brief 输入设备配置
 * @note  输入后端固定为 libinput;touch/mouse/keyboard 均可 auto
 */
struct ConfInput
{
    std::string touch = "auto";    ///< auto 或显式 /dev/input/eventN
    std::string mouse = "auto";    ///< auto 或显式节点;auto 需 REL_X/REL_Y/BTN_LEFT
    std::string keyboard = "auto"; ///< auto 或显式节点;auto 需完整字母键
    std::string softkey = "off";   ///< on/off

    /* 触摸校准:默认按面板原生坐标,旋转由 LVGL/display 处理 */
    bool touch_swap_xy  = false;   ///< 交换 X/Y 轴
    bool touch_invert_x = false;   ///< X 轴反向
    bool touch_invert_y = false;   ///< Y 轴反向
};

/**
 * @brief 加速器配置
 * @note  on = 必须调用成功,失败则启动报错退出;off = 只用 CPU。
 *        按板子能力显式配置,不做 auto 探测。
 */
struct ConfAccel
{
    std::string rga = "off";         ///< Rockchip RGA: on|off
    std::string dma_buf = "off";     ///< DMA-BUF scanout/draw buffers: on|off
    std::string mpp = "off";         ///< Rockchip MPP JPEG decode: on|off
    std::string dma2d = "off";       ///< DMA2D: on|off(尚未实现)
    std::string drm_plane = "off";   ///< DRM plane 合成: on|off(部分实现)
    std::string gpu = "off";         ///< GPU/EGL 合成: on|off(尚未实现)
};

/**
 * @brief 应用目录配置
 */
struct ConfApps
{
    std::string dir = "/opt/ldesk/apps";
    std::string runtime = "inprocess"; ///< inprocess | process
    std::string restart = "none";      ///< none | restart
};

/**
 * @brief 全量配置
 */
struct Conf
{
    ConfDisplay display;
    ConfUi      ui;
    ConfInput   input;
    ConfAccel   accel;
    ConfApps    apps;
    ConfBacklight backlight;
    ConfNetwork network;
};

/**
 * @brief  解析配置文件
 * @param  path  配置文件路径
 * @param  conf  [out] 解析结果,已有字段作为默认值
 * @return 0 成功;非 0 失败(文件不存在/无法读取)
 * @note   解析失败的行跳过,不中断;未知键忽略
 */
int conf_load(const char *path, Conf &conf);

} /* namespace ldesk */

#endif /* LDESK_CORE_CONF_H */
