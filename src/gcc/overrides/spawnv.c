/* Modernized Win32 spawn wrappers for xgcc (replaces buggy gcc-2.7.2/config/winnt/spawnv.c). */

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <process.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

int hp48_get_exe_dir(char *buf, size_t buf_size) {
    DWORD n = GetModuleFileNameA(NULL, buf, (DWORD)(buf_size - 1));
    if (n == 0 || n >= (DWORD)(buf_size - 1)) {
        return 0;
    }
    buf[n] = '\0';
    for (int i = (int)n - 1; i >= 0; --i) {
        if (buf[i] == '\\' || buf[i] == '/') {
            buf[i + 1] = '\0';
            return 1;
        }
    }
    return 0;
}

static const char *const *fix_argv(char **argv) {
    int count = 0;
    while (argv[count] != NULL) {
        ++count;
    }

    char **out = (char **)malloc((size_t)(count + 1) * sizeof(char *));
    if (!out) {
        return (const char *const *)argv;
    }

    for (int i = 0; i < count; ++i) {
        const char *arg = argv[i];
        size_t len = strlen(arg);
        int needs_quotes = (len == 0);
        for (size_t k = 0; k < len; ++k) {
            if (arg[k] == ' ' || arg[k] == '\t' || arg[k] == '"') {
                needs_quotes = 1;
                break;
            }
        }

        if (!needs_quotes) {
            out[i] = argv[i];
            continue;
        }

        char *buf = (char *)malloc(2 * len + 4);
        if (!buf) {
            out[i] = argv[i];
            continue;
        }

        char *p = buf;
        *p++ = '"';
        for (size_t k = 0; k < len; ++k) {
            if (arg[k] == '"') {
                *p++ = '\\';
            }
            *p++ = arg[k];
        }
        *p++ = '"';
        *p = '\0';
        out[i] = buf;
    }
    out[count] = NULL;
    return (const char *const *)out;
}

intptr_t __spawnv(int mode, const char *cmdname, char **argv) {
    return _spawnv(mode, cmdname, fix_argv(argv));
}

intptr_t __spawnvp(int mode, const char *cmdname, char **argv) {
    return _spawnvp(mode, cmdname, fix_argv(argv));
}

intptr_t spawnve(int mode, const char *cmdname, char **argv, const char *const *envp) {
    return _spawnve(mode, cmdname, fix_argv(argv), envp);
}

intptr_t __spawnvpe(int mode, const char *cmdname, char **argv, const char *const *envp) {
    return _spawnvpe(mode, cmdname, fix_argv(argv), envp);
}
