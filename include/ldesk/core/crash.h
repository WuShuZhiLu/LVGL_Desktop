/**
 * @file    crash.h
 * @brief   Minimal fatal-signal backtrace installer
 */
#ifndef LDESK_CORE_CRASH_H
#define LDESK_CORE_CRASH_H

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief  Install SIGSEGV/SIGABRT/SIGBUS/SIGILL/SIGFPE handlers that print a
 *         backtrace to stderr before re-raising the signal.
 * @param  tag  Prefix for the report, e.g. "ldesk" or "ldesk-app-host".
 */
void ldesk_install_crash_handlers(const char *tag);

#ifdef __cplusplus
}
#endif

#endif /* LDESK_CORE_CRASH_H */
