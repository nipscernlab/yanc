#!/usr/bin/env python3
"""Hold the log of --sarif to what the tool said on the terminal (#269).

    python3 Scripts/check_sarif.py <log.sarif> <terminal.txt> [<folder or source>]

<terminal.txt> is the output of the same run. The last argument is, for
cppcomp and yanc, the folder it ran in (default: the current one), and for
cmmcomp and asmcomp, whose messages do not name the file, the source. For yanc,
which gathers the logs of the tools it runs, the file of such a message is not
compared, only that it is there. Every error and warning of the text must be in the log, in the
same order, with the same file, line and words, and the log must have nothing
else. The log's members are the ones proposed for the laboratory's API standard
(nipscernlab/.github#38, section 6.2 of API.md). Prints what is wrong and
exits with 1, or prints nothing.
"""

import json
import os
import re
import sys
from urllib.parse import unquote

LEVEL = {"error": "error", "erro": "error", "warning": "warning", "atenção": "warning"}
# file:line: error: text, or file: error: text (the whole program)
SAID = re.compile(r"^(.+?)(?::(\d+))?: (error|erro|warning|atenção): (.*)$")

# cmmcomp and asmcomp: "Error on line 12: text", or the line in another kind of sentence,
# which stays whole without it ("Syntax error on line 12. ...")
CMM_SAID = re.compile(
    r"^(Error|Erro|Heads up|Warning|Atenção)(?: (?:on line|na linha) (\d+))?: (.*)$"
)
CMM_LINE = re.compile(
    r"^(Syntax error|Erro de sintaxe|Internal error[^:]*|Erro interno[^:]*?),? (?:on line|na "
    r"linha) (\d+)(\..*)$"
)
CMM_FUNC = re.compile(
    r"^(?:Error in function|Erro na função|Error in the #arrayo|Erro no #arrayo) "
)
# asmcomp, about a file of data: the line and the name stay in the sentence
CMM_DATA = re.compile(r"(?:(\d+) (?:of|do) (?:file|arquivo)|(?:in file|no arquivo)) '([^']*)'")
ANY_FILE = "the file is not in the message"
# ... and what is not about the program's text, so has no file
CMM_NO_FILE = re.compile(
    r"couldn't open the file|não rolou de abrir|names the processor|dá nome ao processador|"
    r"next to (?:cmm|asm)comp's|ao lado da pasta bin/|where the heck|cadê o arquivo|"
    r"could not open|não consegui abrir|source scanner stopped|leitor do código-fonte"
)


def said_in_sentences(lines, source, folder=None):
    said = []
    for text in lines:
        named = SAID.match(text) if folder else None  # yanc: cppcomp's
        if named and not CMM_SAID.match(text):
            said.append(
                (
                    LEVEL[named[3]],
                    os.path.join(folder, named[1]),
                    int(named[2]) if named[2] else None,
                    named[4],
                )
            )
            continue
        if folder and text.startswith("yanc: "):
            said.append(("error", None, None, text[len("yanc: ") :]))
            continue
        m, whole = CMM_SAID.match(text), CMM_LINE.match(text)
        if m:
            level, line, words = "error" if m[1].startswith("Err") else "warning", m[2], m[3]
        elif whole:
            level, line, words = "error", whole[2], whole[1] + whole[3]
        elif CMM_FUNC.match(text):
            level, line, words = "error", None, text
        else:
            continue
        data = CMM_DATA.search(words)
        if data:
            line, file = data[1], ANY_FILE
        else:
            file = None if CMM_NO_FILE.search(words) else source
        said.append((level, file, int(line) if line else None, words))
    # the warnings are on stdout and the error, always the last, on stderr: in
    # one file the two may come out of order
    return sorted(said, key=lambda one: one[0] == "error")


def fail(text):
    sys.exit(f"check_sarif: {text}")


def members(what, value, needed, optional=()):
    if not isinstance(value, dict):
        fail(f"{what} is not an object")
    if not set(needed) <= set(value) <= set(needed) | set(optional):
        fail(f"{what} has the members {sorted(value)}")


def path_of(uri):
    if not uri.startswith("file:///"):
        fail(f"not a file URI: {uri}")
    if not re.fullmatch(r"(?:[A-Za-z0-9._~/:-]|%[0-9A-F]{2})*", uri):
        fail(f"not percent-encoded: {uri}")
    path = unquote(uri[len("file://") :], errors="strict")
    return path[1:] if re.match(r"/[A-Za-z]:", path) else path


def main():
    log = json.loads(open(sys.argv[1], "rb").read().decode("utf-8"))
    folder = sys.argv[3] if len(sys.argv) > 3 else "."
    members("the log", log, ["version", "runs"])
    if log["version"] != "2.1.0" or len(log["runs"]) != 1:
        fail("not a SARIF 2.1.0 log with one run")
    run = log["runs"][0]
    members("the run", run, ["tool", "language", "results"])
    members("the tool", run["tool"], ["driver"])
    members("the driver", run["tool"]["driver"], ["name", "version"])
    tool = run["tool"]["driver"]["name"]
    if run["language"] not in ("en", "pt"):
        fail(f"the language is {run['language']}")

    found = []
    for one in run["results"]:
        members("a result", one, ["level", "message", "locations"])
        members("a message", one["message"], ["text"])
        if one["level"] not in ("error", "warning") or len(one["locations"]) > 1:
            fail(f"the result {one}")
        file = line = None
        for place in one["locations"]:
            members("a location", place, ["physicalLocation"])
            where = place["physicalLocation"]
            members("a place", where, ["artifactLocation"], ["region"])
            members("an artifact", where["artifactLocation"], ["uri"])
            file = path_of(where["artifactLocation"]["uri"])
            if not os.path.isfile(file):
                fail(f"there is no file {file}")
            if "region" in where:
                members("a region", where["region"], ["startLine"])
                line = where["region"]["startLine"]
                if type(line) is not int or line < 1:
                    fail(f"the line {line}")
        found.append((one["level"], file, line, one["message"]["text"]))

    said = []
    lines = open(sys.argv[2], encoding="utf-8", errors="replace").read().splitlines()
    if tool in ("cmmcomp", "asmcomp"):
        said, lines = said_in_sentences(lines, folder), []
    elif tool == "yanc":
        said, lines = said_in_sentences(lines, ANY_FILE, folder), []
    for text in lines:
        m = SAID.match(text)
        if m:
            file = None if m[1] == tool else os.path.join(folder, m[1])
            said.append((LEVEL[m[3]], file, int(m[2]) if m[2] else None, m[4]))
        elif text.startswith(tool + ": "):  # an error of the run: the words alone
            said.append(("error", None, None, text[len(tool) + 2 :]))

    if len(found) != len(said):
        fail(f"{len(said)} on the terminal and {len(found)} in the log")
    for a, b in zip(said, found, strict=False):
        same_file = (
            a[1] is b[1]
            if a[1] is None or b[1] is None
            else a[1] is ANY_FILE or os.path.samefile(a[1], b[1])
        )
        if (a[0], a[2], a[3]) != (b[0], b[2], b[3]) or not same_file:
            fail(f"the terminal says {a} and the log {b}")


if __name__ == "__main__":
    main()
