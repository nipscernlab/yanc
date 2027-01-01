// exe_dir -- the folders a tool finds next to its own executable. See exe_dir.h.

#include "exe_dir.h"
#include "xstr.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#ifdef _WIN32
#include <direct.h>
// declared here instead of pulling in <windows.h>, whose macros (IN, OUT,
// ERROR, ...) collide with names in the compilers (as console_utf8.c does)
__declspec(dllimport) unsigned long __stdcall GetModuleFileNameA(void *module, char *name,
                                                                 unsigned long size);
#else
#include <unistd.h>
#endif

static int make_one(const char *path) {
    struct stat st;
    if (stat(path, &st) == 0) {
        return (st.st_mode & S_IFDIR) ? 0 : -1;
    }
#ifdef _WIN32
    return _mkdir(path);
#else
    return mkdir(path, 0755);
#endif
}

int make_dir(const char *path) // as mkdir -p: every missing level
{
    char *p = xstrdup(path); // any length: a cut path made another folder (#108 A22)
    for (char *c = p + 1; *c; c++) {
        if ((*c == '/' || *c == '\\') && c[-1] != ':') {
            char keep = *c;
            *c = 0;
            make_one(p);
            *c = keep;
        }
    }
    int r = make_one(p);
    free(p);
    return r;
}

char *abs_path(const char *path) {
    // the system allocates a path of any length (#108 A22); the path as given
    // when it cannot (a file not there yet)
#ifdef _WIN32
    char *sys = _fullpath(NULL, path, 0);
#else
    char *sys = realpath(path, NULL);
#endif
    char *r = xstrdup(sys ? sys : path);
    free(sys);
    for (char *c = r; *c; c++) {
        if (*c == '\\') {
            *c = '/';
        }
    }
    return r;
}

char *dir_of(const char *path) {
    char *d = abs_path(path);
    if (!d) {
        return NULL;
    }
    char *s = strrchr(d, '/');
    if (s && s != d && s[-1] != ':') {
        *s = 0; // keep "/" and "C:/" whole
    } else if (s) {
        s[1] = 0;
    }
    return d;
}

char *rel_path(const char *from_dir, const char *to_dir) {
    char *f = abs_path(from_dir), *t = abs_path(to_dir);
    if (!f || !t) {
        free(f);
        return t;
    }
    // compare component by component (case-insensitive on Windows paths)
    size_t i = 0, last = 0;
    for (;; i++) {
        char a = f[i], b = t[i];
#ifdef _WIN32
        if (a >= 'A' && a <= 'Z') {
            a += 32;
        }
        if (b >= 'A' && b <= 'Z') {
            b += 32;
        }
#endif
        if ((a == '/' || a == 0) && (b == '/' || b == 0)) {
            last = i;
        }
        if (a != b || a == 0) {
            break;
        }
    }
    if (last == 0 && !(f[0] == '/' && t[0] == '/')) {
        free(f);
        return t;
    } // another drive: absolute
    if (f[last] == 0 && t[last] == 0) {
        free(f);
        free(t);
        return xstrdup(".");
    }
    // one ".." per component of from_dir past the common part
    int ups = 0;
    for (size_t k = last; f[k]; k++) {
        if (f[k] == '/' && f[k + 1]) {
            ups++;
        }
    }
    if (f[last] == 0) {
        ups = 0;
    }
    const char *rest = t[last] == '/' ? t + last + 1 : t + last;
    char *r = xmalloc(3 * (size_t)ups + strlen(rest) + 2);
    r[0] = 0;
    for (int k = 0; k < ups; k++) {
        strcat(r, k ? "/.." : "..");
    }
    if (*rest) {
        if (ups) {
            strcat(r, "/");
        }
        strcat(r, rest);
    }
    if (!r[0]) {
        strcpy(r, ".");
    }
    free(f);
    free(t);
    return r;
}

char *path_stem(const char *path) {
    const char *b = path;
    for (const char *c = path; *c; c++) {
        if (*c == '/' || *c == '\\') {
            b = c + 1;
        }
    }
    const char *dot = strrchr(b, '.');
    size_t n = dot ? (size_t)(dot - b) : strlen(b);
    char *r = xmalloc(n + 1);
    memcpy(r, b, n);
    r[n] = 0;
    return r;
}

char *path_dir(const char *path) {
    const char *b = NULL;
    for (const char *c = path; *c; c++) {
        if (*c == '/' || *c == '\\') {
            b = c;
        }
    }
    if (!b) {
        return xstrdup(".");
    }
    if (b == path) {
        return xstrdup("/"); // "/prog.cmm"
    }
    size_t n = (size_t)(b - path);
    char *r = xmalloc(n + 1);
    memcpy(r, path, n);
    r[n] = 0;
    return r;
}

const char *exe_dir(void) {
    static char dir[4096];
    static int done = 0;
    if (done) {
        return dir;
    }
    done = 1;

#ifdef _WIN32
    unsigned long n = GetModuleFileNameA(NULL, dir, sizeof(dir) - 1);
    if (n == 0 || n >= sizeof(dir) - 1) {
        dir[0] = 0;
        return dir;
    }
    dir[n] = 0;
#else
    // /proc/self/exe names the real file, through any symbolic link on the PATH
    ssize_t n = readlink("/proc/self/exe", dir, sizeof(dir) - 1);
    if (n <= 0) {
        dir[0] = 0;
        return dir;
    }
    dir[n] = 0;
#endif
    for (char *c = dir; *c; c++) {
        if (*c == '\\') {
            *c = '/';
        }
    }
    char *slash = strrchr(dir, '/');
    if (slash) {
        *slash = 0;
    } else {
        dir[0] = 0;
    }
    return dir;
}

char *exe_find_dir(const char *const *candidates) {
    const char *base = exe_dir();
    if (!base[0]) {
        return NULL;
    }
    for (int i = 0; candidates[i]; i++) {
        char *path = xasprintf("%s/%s", base, candidates[i]);
        struct stat st;
        if (stat(path, &st) == 0 && (st.st_mode & S_IFDIR)) {
            return path;
        }
        free(path);
    }
    return NULL;
}
