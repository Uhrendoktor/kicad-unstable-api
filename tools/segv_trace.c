/*
 * SIGSEGV backtrace helper for the live KiCad integration test.
 *
 * Loaded with LD_PRELOAD only by the exact-source smoke runner. It prints a
 * native backtrace to stderr before exiting, avoiding ptrace and host-managed
 * core-dump storage restrictions in GitHub Actions containers.
 */
#define _GNU_SOURCE
#include <execinfo.h>
#include <dlfcn.h>
#include <signal.h>
#include <stdint.h>
#include <stddef.h>
#include <unistd.h>
#include <ucontext.h>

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

static void write_cstring(const char *text)
{
    if (!text)
        return;

    size_t length = 0;
    while (text[length] != '\0')
        ++length;
    write_text(text, length);
}

static void kua_segv_handler(int signal_number, siginfo_t *info, void *context)
{
    uintptr_t program_counter = 0;
    uintptr_t return_address = 0;

#if defined(__x86_64__)
    if (context)
    {
        const ucontext_t *state = (const ucontext_t *)context;
        program_counter = (uintptr_t)state->uc_mcontext.gregs[REG_RIP];

        /*
         * A faulting indirect CALL through a null pointer pushes its return
         * address before transferring to RIP=0. The interrupted RSP therefore
         * points at the caller's return address even when backtrace() cannot
         * unwind through the signal frame.
         */
        const uintptr_t stack_pointer = (uintptr_t)state->uc_mcontext.gregs[REG_RSP];
        if (stack_pointer)
            return_address = *(const uintptr_t *)stack_pointer;
    }
#elif defined(__aarch64__)
    if (context)
    {
        const ucontext_t *state = (const ucontext_t *)context;
        program_counter = (uintptr_t)state->uc_mcontext.pc;
    }
#endif

    write_text("\\n[kua-segv] signal=", sizeof("\\n[kua-segv] signal=") - 1U);
    write_unsigned((unsigned int)signal_number);
    write_text(" code=", sizeof(" code=") - 1U);
    write_unsigned((unsigned int)(info ? info->si_code : 0));
    write_text(" address=0x", sizeof(" address=0x") - 1U);
    write_hex(info ? (uintptr_t)info->si_addr : 0U);
    write_text("\\n[kua-segv] pc=0x", sizeof("\\n[kua-segv] pc=0x") - 1U);
    write_hex(program_counter);

    write_text("\\n[kua-segv] return_pc=0x", sizeof("\\n[kua-segv] return_pc=0x") - 1U);
    write_hex(return_address);

    Dl_info module_info;
    const uintptr_t lookup_address = return_address > 0 ? return_address - 1U : 0U;
    if (lookup_address && dladdr((void *)lookup_address, &module_info))
    {
        write_text(" module=", sizeof(" module=") - 1U);
        write_cstring(module_info.dli_fname);
        write_text(" offset=0x", sizeof(" offset=0x") - 1U);
        write_hex(lookup_address - (uintptr_t)module_info.dli_fbase);
        write_text(" symbol=", sizeof(" symbol=") - 1U);
        write_cstring(module_info.dli_sname ? module_info.dli_sname : "<unknown>");
    }

    write_text("\\n[kua-segv] native backtrace:\\n",
               sizeof("\\n[kua-segv] native backtrace:\\n") - 1U);
    void *frames[64];
    const int frame_count = backtrace(frames, (int)(sizeof(frames) / sizeof(frames[0])));
    if (frame_count > 0)
        backtrace_symbols_fd(frames, frame_count, STDERR_FILENO);

    write_text("[kua-segv] end backtrace\\n",
               sizeof("[kua-segv] end backtrace\\n") - 1U);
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
