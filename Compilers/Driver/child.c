// ----------------------------------------------------------------------------
// Another program, with a deadline (see child.h) ------------------------------
// ----------------------------------------------------------------------------

#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif

#include <stdlib.h>
#include <string.h>

#include "child.h"
#include "../common/xstr.h"

#ifdef _WIN32
#include <windows.h>

char *child_quote(const char *s) {
    if (*s && !strpbrk(s, " \t\"")) {
        return (char *)s;
    }
    char *q = xmalloc(2 * strlen(s) + 3), *o = q;
    *o++ = '"';
    for (const char *c = s;; c++) {
        int bs = 0;
        while (*c == '\\') {
            bs++;
            c++;
        }
        if (!*c) {
            for (int i = 0; i < 2 * bs; i++) {
                *o++ = '\\';
            }
            break;
        }
        if (*c == '"') {
            for (int i = 0; i < 2 * bs + 1; i++) {
                *o++ = '\\';
            }
            *o++ = '"';
        } else {
            for (int i = 0; i < bs; i++) {
                *o++ = '\\';
            }
            *o++ = *c;
        }
    }
    *o++ = '"';
    *o = 0;
    return q;
}

// The child is in a job, and so is every program it starts: ending the job ends
// them all. It starts suspended, so that none is born outside.
int child_run(const char *const *argv, long timeout_ms) {
    SECURITY_ATTRIBUTES inherit = {sizeof inherit, NULL, TRUE};
    STARTUPINFOA start = {0};
    PROCESS_INFORMATION p;
    char *line = xstrdup("");
    int rc = CHILD_NOT_STARTED;
    for (int i = 0; argv[i]; i++) {
        char *q = child_quote(argv[i]), *longer = xasprintf("%s%s%s", line, i ? " " : "", q);
        if (q != argv[i]) {
            free(q);
        }
        free(line);
        line = longer;
    }
    HANDLE nul = CreateFileA("NUL", GENERIC_READ | GENERIC_WRITE,
                             FILE_SHARE_READ | FILE_SHARE_WRITE, &inherit, OPEN_EXISTING, 0, NULL);
    HANDLE job = CreateJobObjectA(NULL, NULL);
    start.cb = sizeof start;
    start.dwFlags = STARTF_USESTDHANDLES;
    start.hStdInput = start.hStdOutput = start.hStdError = nul;
    if (nul != INVALID_HANDLE_VALUE && job &&
        CreateProcessA(argv[0], line, NULL, NULL, TRUE, CREATE_SUSPENDED | CREATE_NO_WINDOW, NULL,
                       NULL, &start, &p)) {
        DWORD code = 0;
        if (!AssignProcessToJobObject(job, p.hProcess)) {
            TerminateProcess(p.hProcess, 1);
        } else {
            ResumeThread(p.hThread);
            if (WaitForSingleObject(p.hProcess, (DWORD)timeout_ms) == WAIT_OBJECT_0 &&
                GetExitCodeProcess(p.hProcess, &code)) {
                rc = (int)(code & 0x7fffffff);
            } else {
                TerminateJobObject(job, 1);
                rc = CHILD_KILLED;
            }
        }
        WaitForSingleObject(p.hProcess, 5000); // its files are closed only when it is gone
        CloseHandle(p.hThread);
        CloseHandle(p.hProcess);
    }
    if (job) {
        CloseHandle(job);
    }
    if (nul != INVALID_HANDLE_VALUE) {
        CloseHandle(nul);
    }
    free(line);
    return rc;
}

#else
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <time.h>
#include <unistd.h>
#include <sys/wait.h>

static long long now_ms(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (long long)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

// the child leads a process group, and the programs it starts are in it:
// killing the group ends them all
int child_run(const char *const *argv, long timeout_ms) {
    long long end = now_ms() + timeout_ms;
    long nap = 200000; // ns; grows to 5 ms
    int status;
    pid_t pid = fork();
    if (pid < 0) {
        return CHILD_NOT_STARTED;
    }
    if (pid == 0) {
        int nul = open("/dev/null", O_RDWR);
        setpgid(0, 0);
        if (nul < 0) {
            _exit(127);
        }
        dup2(nul, 0);
        dup2(nul, 1);
        dup2(nul, 2);
        if (nul > 2) {
            close(nul);
        }
        execv(argv[0], (char *const *)argv);
        _exit(127);
    }
    setpgid(pid, pid); // in both, whichever runs first
    for (;;) {
        pid_t done = waitpid(pid, &status, WNOHANG);
        if (done == pid) {
            break;
        }
        if (done < 0 && errno != EINTR) {
            return CHILD_NOT_STARTED;
        }
        if (now_ms() >= end) {
            kill(-pid, SIGKILL);
            while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {
            }
            return CHILD_KILLED;
        }
        struct timespec t = {0, nap};
        nanosleep(&t, NULL);
        if (nap < 5000000) {
            nap *= 2;
        }
    }
    if (!WIFEXITED(status)) {
        return 128;
    }
    return WEXITSTATUS(status) == 127 ? CHILD_NOT_STARTED : WEXITSTATUS(status);
}
#endif
