/**
 * @file    conf.h
 * @brief   ldesk 配置解析模块
 * @note    解析 INI 风格配置文件,支持 [section] / key = value / ';' 注释,
 *          未出现的键保持代码内默认值
 * @version 0.1.0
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
    std::string connector = "DSI-1";  ///< DRM connector 名称,空串表示第一个已连接的
    int width  = 0;                   ///< 期望宽度,0 表示使用 preferred mode
    int height = 0;                   ///< 期望高度,0 表示使用 preferred mode
    int rotation = 0;                 ///< 旋转角度,取值 0/90/180/270
    int dpi = 0;                      ///< 0 表示 auto,从 EDID 物理尺寸计算
};

/**
 * @brief UI 相关配置
 */
struct ConfUi
{
    float scale = 1.0f;               ///< 全局缩放比
    std::string theme = "dark";      ///< 主题名
    std::string taskbar_pos = "bottom";
};

/**
 * @brief 输入设备配置,设备路径,auto 表示自动扫描 evdev
 */
struct ConfInput
{
    std::string touch   = "auto";
    std::string mouse   = "auto";
    std::string keyboard = "auto";
    std::string softkey = "auto";
};

/**
 * @brief 加速器配置
 */
struct ConfAccel
{
    std::string rga = "auto";        ///< auto/on/off
};

/**
 * @brief 应用目录配置
 */
struct ConfApps
{
    std::string dir = "/opt/ldesk/apps";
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
