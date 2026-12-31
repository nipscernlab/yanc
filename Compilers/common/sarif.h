// ----------------------------------------------------------------------------
// The errors and warnings of a tool as data: a SARIF 2.1.0 log (#269) --------
// ----------------------------------------------------------------------------
// The text on the terminal is for a person. With --sarif <file> the tool also
// writes what it found to a file, with the file, the line, the severity and
// the text apart, so that a program (AURORA) does not search for sentences.
// The members are the ones proposed for the laboratory's API standard
// (nipscernlab/.github#38, section 6.2 of API.md), and the file is written
// however the tool ends.
// ----------------------------------------------------------------------------

#ifndef SARIF_H
#define SARIF_H

#include <stdarg.h>

// the log goes to `path` when the tool ends; `source` is the program, which
// the log may not overwrite. Ends the tool with a message if it cannot write.
void sarif_open(const char *path, const char *source, const char *tool, const char *version);

// one problem: level is "error" or "warning"; file NULL when it belongs to no
// file, line 0 when it belongs to no line. The text is formatted from fmt; a
// "<tool>: " at its start and the end of line are left out. Does nothing
// without sarif_open.
void sarif_add(const char *level, const char *file, int line, const char *fmt, va_list ap);

// the same, with the text ready
void sarif_text(const char *level, const char *file, int line, const char *text);

// the same for a tool that says the place inside the sentence, in either
// language: "Error on line 12: ...", "Error: x.v, line 3: ..." or "Error: line 5
// of file 'gain.txt' ...". The line goes to the log as a number, and the
// sentence without it, nor the "Error: " or "Heads up: " the level says; the
// line of a data file stays in the sentence too. `source` is the file the
// problem is in (NULL: none).
void sarif_sentence(const char *level, const char *source, const char *fmt, va_list ap);

// the problems in the log another tool wrote (yanc: the tools it runs), which
// is removed. Nothing when there is none.
void sarif_take(const char *path);

// the tool did its work. Without this call a log with no error gets one: the
// tool ended by a way that recorded nothing (out of memory, for example)
void sarif_done(void);

// writes the log now: for an end that skips the atexit handlers (abort)
void sarif_flush(void);

#endif
