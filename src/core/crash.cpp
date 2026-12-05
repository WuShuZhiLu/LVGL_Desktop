/**
 * @file    crash.cpp
 * @brief   Fatal-signal backtrace reporting for field diagnostics
 */
#include <ldesk/core/crash.h>

#include <csignal>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <dlfcn.h>
#include <execinfo.h>
#include <ucontext.h>
#include <unistd.h>

namespace
{

const char *g_tag = "ldesk";
volatile sig_atomic_t g_in_handler = 0;

void write_text(const char *text, size_t len)
{
    ssize_t ignored = write(STDERR_FILENO, text, len);
    (void)ignored;
}

void report_line(const char *fmt, ...)
{
    char buf[256];
    va_list args;
    va_start(args, fmt);
    int n = vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);
    if (n > 0)
    {
        size_t len = (size_t)n;
        if (len >= sizeof(buf)) len = sizeof(buf) - 1;
        write_text(buf, len);
    }
}

void report_module(const char *label, void *address)
{
    if (address == nullptr) return;
    Dl_info info = {};
    if (dladdr(address, &info) != 0 && info.dli_fname != nullptr)
    {
        const uintptr_t offset = (uintptr_t)address - (uintptr_t)info.dli_fbase;
        report_line("%s: %s+0x%lx (base=%p)%s%s\n", label, info.dli_fname,
                    (unsigned long)offset, info.dli_fbase,
                    info.dli_sname != nullptr ? " " : "",
                    info.dli_sname != nullptr ? info.dli_sname : "");
    }
    else
    {
        report_line("%s: %p\n", label, address);
    }
}

void crash_handler(int sig, siginfo_t *info, void *context)
{
    if (g_in_handler != 0)
    {
        _exit(128 + sig);
    }
    g_in_handler = 1;

    report_line("\n%s: fatal signal %d (%s)\n", g_tag, sig, strsignal(sig));
    if (info != nullptr)
    {
        report_line("%s: fault address %p\n", g_tag, info->si_addr);
    }

    void *pc = nullptr;
    void *lr = nullptr;
#if defined(__aarch64__)
    if (context != nullptr)
    {
        auto *uc = static_cast<ucontext_t *>(context);
        pc = (void *)uc->uc_mcontext.pc;
        lr = (void *)uc->uc_mcontext.regs[30];
    }
#elif defined(__x86_64__)
    if (context != nullptr)
    {
        auto *uc = static_cast<ucontext_t *>(context);
        pc = (void *)uc->uc_mcontext.gregs[REG_RIP];
    }
#endif
    report_module("pc", pc);
    report_module("lr", lr);

    report_line("%s: backtrace:\n", g_tag);
    void *frames[64];
    const int count = backtrace(frames, 64);
    backtrace_symbols_fd(frames, count, STDERR_FILENO);

    /* Let the kernel produce the usual core dump / exit status. */
    signal(sig, SIG_DFL);
    raise(sig);
    _exit(128 + sig);
}

} /* namespace */

extern "C" void ldesk_install_crash_handlers(const char *tag)
{
    if (tag != nullptr && tag[0] != '\0')
    {
        g_tag = tag;
    }
    const int signals[] = {SIGSEGV, SIGABRT, SIGBUS, SIGILL, SIGFPE};
    for (int sig : signals)
    {
        struct sigaction action = {};
        action.sa_sigaction = crash_handler;
        sigemptyset(&action.sa_mask);
        action.sa_flags = SA_SIGINFO | SA_RESETHAND;
        sigaction(sig, &action, nullptr);
    }
}
