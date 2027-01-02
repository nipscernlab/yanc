// ----------------------------------------------------------------------------
// the files asmcomp writes ---------------------------------------------------
// ----------------------------------------------------------------------------

#include "../Headers/messages.h"
#include "../Headers/output.h"

FILE *out_open(const char *path) {
    FILE *f = fopen(path, "w");
    if (f == NULL) {
        fatal(MSG_ERR_CANT_WRITE_FILE, path);
    }
    return f;
}

void out_close(FILE *f, const char *what) {
    // a full disk shows here: the last writes wait in memory until the close
    int failed = ferror(f);
    if (fclose(f) != 0 || failed) {
        fatal(MSG_ERR_CANT_WRITE_FILE, what);
    }
}
