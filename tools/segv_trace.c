/*
 * SIGSEGV backtrace helper for the live KiCad integration test.
 *
 * Loaded with LD_PRELOAD only by the exact-source smoke runner. It prints a
 * native backtrace to stderr before exiting, avoiding ptrace and host-managed
 * core-dump storage restrictions in GitHub Actions containers.
 */
#define _GNU_SOURCE
#include <execinfo.h>
#include <signal.h>
#include <stdint.h>
#include <stddef.h>
#include <unistd.h>

static void write_text(const char *text, size_t length)
{
    while (length > 0)
    {
        const ssize_t written = write(STDERR_FILENO, text, length);
        if (written <= 0)
            return;
        text += (size_t)written;
        length -= (size_t)written;
    }
}

static void write_unsigned(unsigned int value)
{
    char buffer[16];
    size_t count = 0;

    do
    {
        buffer[count++] = (char)('0' + value % 10U);
        value /= 10U;
    } while (value && count < sizeof(buffer));

    while (count > 0)
        write_text(&buffer[--count], 1);
}

static void write_hex(uintptr_t value)
{
    static const char digits[] = "0123456789abcdef";
    char buffer[2U * sizeof(value)];
    size_t count = 0;

    do
    {
        buffer[count++] = digits[value & 0x0fU];
        value >>= 4U;
    } while (value && count < sizeof(buffer));

    while (count > 0)
        write_text(&buffer[--count], 1);
}

static void kua_segv_handler(int signal_number, siginfo_t *info, void *context)
{
    (void)context;

    write_text("\n[kua-segv] signal=", sizeof("\n[kua-segv] signal=") - 1U);
    write_unsigned((unsigned int)signal_number);
    write_text(" address=0x", sizeof(" address=0x") - 1U);
    write_hex(info ? (uintptr_t)info->si_addr : 0U);
    write_text("\n[kua-segv] native backtrace:\n",
               sizeof("\n[kua-segv] native backtrace:\n") - 1U);

    void *frames[64];
    const int frame_count = backtrace(frames, (int)(sizeof(frames) / sizeof(frames[0])));
    if (frame_count > 0)
        backtrace_symbols_fd(frames, frame_count, STDERR_FILENO);

    write_text("[kua-segv] end backtrace\n",
               sizeof("[kua-segv] end backtrace\n") - 1U);
    _exit(128 + signal_number);
}

__attribute__((constructor)) static void kua_install_segv_handler(void)
{
    /* Resolve the unwinder before the process enters its event loop. */
    void *warmup[1];
    (void)backtrace(warmup, 1);

    struct sigaction action = {0};
    action.sa_sigaction = kua_segv_handler;
    sigemptyset(&action.sa_mask);
    action.sa_flags = SA_SIGINFO | SA_RESETHAND;
    (void)sigaction(SIGSEGV, &action, NULL);
}
