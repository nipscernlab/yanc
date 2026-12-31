// ----------------------------------------------------------------------------
// diagnostics: errors that stop cmmcomp, warnings and notes ------------------
// ----------------------------------------------------------------------------
// fmt is a MSG_* of messages.h; its arguments (the line number among them)
// are the ones the message takes, in its order.
// ----------------------------------------------------------------------------

#ifndef CMM_DIAG_H
#define CMM_DIAG_H

// the program being compiled, once it is open: the file of the problems that
// go to the log of --sarif
void diag_source(const char *path);

// prints the message on stderr, runs the hook fatal_hook set (if any), and
// ends cmmcomp with EXIT_FAILURE
void fatal(const char *fmt, ...)
#if defined(__GNUC__)
    __attribute__((noreturn, format(printf, 1, 2)))
#endif
    ;

// what fatal runs before it ends cmmcomp (NULL: nothing)
void fatal_hook(void (*fn)(void));

// prints a warning or a note on stdout (where golden_map.txt records it)
void warn(const char *fmt, ...)
#if defined(__GNUC__)
    __attribute__((format(printf, 1, 2)))
#endif
    ;

#endif // CMM_DIAG_H
