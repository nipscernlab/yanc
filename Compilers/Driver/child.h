// child -- runs another program and waits for it, with a deadline: what an API
// that compiles needs (api_build.c). The driver's own steps, which have the
// terminal and no deadline, are in yanc.c.

#ifndef CHILD_H
#define CHILD_H

#define CHILD_NOT_STARTED (-1)
#define CHILD_KILLED      (-2)

// argv[0] is the program, NULL ends the list. It has no terminal: it reads
// nothing and what it prints is lost. Returns its exit code, CHILD_NOT_STARTED,
// or CHILD_KILLED when it did not end within timeout_ms: then it and every
// program it started are gone.
int child_run(const char *const *argv, long timeout_ms);

#ifdef _WIN32
// The Windows C runtime joins the arguments with spaces: this quotes one that
// needs it, by the rules its parser undoes (malloc, or s itself).
char *child_quote(const char *s);
#endif

#endif
