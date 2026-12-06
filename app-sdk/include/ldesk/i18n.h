/**
 * @file    i18n.h
 * @brief   多语言翻译服务(纯数据,Shell/插件共用)
 */
#ifndef LDESK_I18N_H
#define LDESK_I18N_H

#ifdef __cplusplus
extern "C" {
#endif

#define LDESK_LANG_DIR "/opt/ldesk/lang"

int  ldesk_i18n_init(const char *lang_dir, const char *locale);
int  ldesk_i18n_set_locale(const char *locale);
const char *ldesk_i18n_locale(void);
/** 找不到 key 时回退 en_US,仍找不到则返回 key 本身 */
const char *ldesk_i18n_tr(const char *key);

#ifdef __cplusplus
}
#endif

#endif
