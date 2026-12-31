// api -- yanc for another program: the API standard of the laboratory, version
// 1.0.0 (nipscernlab/.github, API.md), over standard input and output.
//
//   yanc call <method> [params | -]     one call, its response on stdout
//   yanc serve --stdio                  a session: a request a line, a response a line
//   yanc manifest                       what a caller needs to know, docs/manifest.json
//
// What yanc adds to the standard is in docs/CONTRACT.md, and the steps to add
// an API in docs/ADDING_AN_API.md.

#ifndef API_H
#define API_H

// The three commands. The exit code, or -1 when argv[1] is none of them.
int api_main(int argc, char **argv);

#endif
