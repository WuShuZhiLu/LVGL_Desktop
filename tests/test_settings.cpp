/**
 * @file    test_settings.cpp
 * @brief   运行时设置读写/换行裁剪/重新加载
 */
#include <ldesk/settings.h>

#include <cstdio>
#include <cstring>
#include <unistd.h>

namespace
{
int failed = 0;

#define CHECK(cond)                                                       \
    do                                                                    \
    {                                                                     \
        if (!(cond))                                                      \
        {                                                                 \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);        \
            failed++;                                                     \
        }                                                                 \
    } while (0)

const char *kPath = "/tmp/ldesk_test_settings.ini";

void write_file(const char *text)
{
    FILE *f = fopen(kPath, "w");
    if (f == nullptr) return;
    fputs(text, f);
    fclose(f);
}

} /* namespace */

int main()
{
    unlink(kPath);

    /* 首次写入并持久化 */
    CHECK(ldesk_settings_init(kPath) == 0);
    CHECK(ldesk_settings_set("theme.mode", "light") == LDESK_OK);
    CHECK(ldesk_settings_set("i18n.locale", "zh_CN") == LDESK_OK);
    CHECK(strcmp(ldesk_settings_get("theme.mode", ""), "light") == 0);
    CHECK(strcmp(ldesk_settings_get("i18n.locale", ""), "zh_CN") == 0);
    CHECK(strcmp(ldesk_settings_get("missing.key", "fallback"), "fallback") == 0);

    /* 外部进程改写后,init(nullptr) 必须重新读盘,且值不带换行 */
    write_file("theme.mode=dark\n"
               "i18n.locale=en_US\n");
    CHECK(ldesk_settings_init(nullptr) == 0);
    CHECK(strcmp(ldesk_settings_get("theme.mode", ""), "dark") == 0);
    CHECK(strcmp(ldesk_settings_get("i18n.locale", ""), "en_US") == 0);

    /* 带行内注释和 Windows 换行也要干净 */
    write_file("theme.mode = light ; comment\r\n"
               "i18n.locale = zh_CN\r\n");
    CHECK(ldesk_settings_init(nullptr) == 0);
    CHECK(strcmp(ldesk_settings_get("theme.mode", ""), "light") == 0);
    CHECK(strcmp(ldesk_settings_get("i18n.locale", ""), "zh_CN") == 0);

    unlink(kPath);
    if (failed == 0)
    {
        printf("all tests passed\n");
        return 0;
    }
    printf("%d checks failed\n", failed);
    return 1;
}
