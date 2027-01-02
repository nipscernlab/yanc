#!/usr/bin/env python3
"""check_api.py <yanc> [-- <compiler and sources>]: yanc's own tests of its API

The conformance cases of the laboratory's standard (tests/conformance) are the
same for every program. Here is what section 19 of the standard leaves to each
one: the APIs that compile, the limits at the limit and one past it, the
versioned manifest against the one the code makes, the examples and their
schemas, the catalogue of errors (docs/ERRORS.md) against the
reasons in the code, the command line and the call record.

After `--` comes the command that builds yanc, with no -o: with it the deadline
and the size of an output are tested too, on builds with other limits. The other
tools have to be beside <yanc>, which runs them. Says what does not match
and exits 1; 0 when all does.
"""

import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time
from concurrent.futures import ThreadPoolExecutor

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
RECORD = [
    "time",
    "level",
    "id",
    "method",
    "outcome",
    "status",
    "reason",
    "duration_us",
    "trace_id",
    "span_id",
    "parent_span_id",
    "client",
    "replayed",
    "message",
]
problems, checks = [], 0
seen = set()  # every (status, reason) that came back


def check(ok, what):
    global checks
    checks += 1
    if not ok:
        problems.append(what)


def run(args, data=b"", **env):
    clean = {k: v for k, v in os.environ.items() if not k.startswith("YANC_")}
    return subprocess.run(args, input=data, capture_output=True, timeout=60, env={**clean, **env})


def session(yanc, lines, **env):
    done = run([yanc, "serve", "--stdio"], b"".join(line + b"\n" for line in lines), **env)
    found = [json.loads(line) for line in done.stdout.split(b"\n")[:-1]]
    check(
        done.returncode == 0 and len(found) == len(lines),
        f"{len(lines)} lines got {len(found)} responses, exit {done.returncode}",
    )
    for one in found:
        reason_of(one)
    return found, done.stderr.decode("utf-8").splitlines()


def request(method, params=None, ident=1):
    return json.dumps(
        {"jsonrpc": "2.0", "id": ident, "method": method, "params": params or {}}
    ).encode()


def reason_of(message):
    data = message.get("error", {}).get("data")
    if data:
        seen.add((data["status"], data["reason"]))
    return data["reason"] if data else "ok"


def limits(yanc, manifest):
    limit = manifest["capabilities"]["limits"]
    call = request("yanc.list_apis")
    size, depth, ident = (
        limit["max_request_bytes"],
        limit["max_nesting_depth"],
        limit["max_id_string_bytes"],
    )

    def nested(levels):  # the request and params are two of them
        return call.replace(
            b'"params": {}', b'"params": {"a": ' + b"[" * (levels - 2) + b"]" * (levels - 2) + b"}"
        )

    lines = [
        call.ljust(size),
        call.ljust(size + 1),
        call.ljust(size) + b"\r",
        b"x" * (4 * size),
        call,
        nested(depth),
        nested(depth + 1),
        request("yanc.list_apis", ident="i" * ident),
        request("yanc.list_apis", ident="i" * (ident + 1)),
        request("yanc.list_apis", ident="\u00e9" * (ident // 2)),
        request("yanc.list_apis", ident="\u00e9" * (ident // 2) + "i"),
    ]
    wanted = [
        "ok",
        "REQUEST_TOO_LARGE",
        "ok",
        "REQUEST_TOO_LARGE",
        "ok",
        "UNKNOWN_FIELD",
        "NESTING_TOO_DEEP",
        "ok",
        "INVALID_ID",
        "ok",
        "INVALID_ID",
    ]
    found, _ = session(yanc, lines)
    got = [reason_of(one) for one in found]
    check(got == wanted, f"the limits: {got}, not {wanted}")
    # the largest request there is, all of it wrong: the error stays small
    many = b'{"jsonrpc":"2.0","id":1,"method":"yanc.manifest","params":{%s}}' % b",".join(
        b'"%06d":1' % i for i in range(90000)
    )
    found, _ = session(yanc, [many, many.replace(b'"000001"', b'"000000"')])
    got = [reason_of(one) for one in found]
    check(
        got == ["UNKNOWN_FIELD", "DUPLICATE_MEMBER"],
        f"a request with 90000 unknown parameters: {got}",
    )
    check(all(len(json.dumps(one)) < 65536 for one in found), "an error grew with the request")
    check(
        found[0]["error"]["data"]["details"][-1].get("omitted") == 90000 - 15,
        "the details left out are not counted",
    )


KEYWORDS = {
    "type",
    "properties",
    "required",
    "additionalProperties",
    "items",
    "enum",
    "$ref",
    "description",
    "default",
    "minimum",
    "maximum",
    "minLength",
    "maxLength",
    "maxItems",
    "pattern",
}
TYPES = {"object": dict, "array": list, "string": str, "boolean": bool, "null": type(None)}


def fits(value, schema, defs, where):
    """JSON Schema 2020-12, with the keywords yanc's schemas have: any other is a problem."""
    check(set(schema) <= KEYWORDS, f"{where}: this test does not know {set(schema) - KEYWORDS}")
    if "$ref" in schema:
        fits(value, defs[schema["$ref"].removeprefix("#/$defs/")], defs, where)
    kinds = schema.get("type", [])
    kinds = kinds if isinstance(kinds, list) else [kinds]
    check(
        not kinds
        or any(
            isinstance(value, TYPES[k])
            if k in TYPES
            else type(value) is int or k == "number" and type(value) is float
            for k in kinds
        ),
        f"{where}: not of the type {kinds}",
    )
    check(
        "enum" not in schema or value in schema["enum"], f"{where}: not one of {schema.get('enum')}"
    )
    if type(value) is int:
        check(
            schema.get("minimum", value) <= value <= schema.get("maximum", value),
            f"{where}: out of range",
        )
    if isinstance(value, str):
        check(
            schema.get("minLength", 0) <= len(value) <= schema.get("maxLength", len(value)),
            f"{where}: length",
        )
        check(re.search(schema.get("pattern", ""), value), f"{where}: not of the pattern")
    if isinstance(value, dict):
        rules = schema.get("properties", {})
        check(
            set(schema.get("required", [])) <= set(value), f"{where}: a required member is missing"
        )
        check(
            schema.get("additionalProperties", True) or set(value) <= set(rules),
            f"{where}: a member its schema does not have",
        )
        for name in set(rules) & set(value):
            fits(value[name], rules[name], defs, f"{where}/{name}")
    if isinstance(value, list) and "items" in schema:
        for i, one in enumerate(value):
            fits(one, schema["items"], defs, f"{where}/{i}")


def without(value, pointers):
    value = json.loads(json.dumps(value))
    for pointer in pointers:
        *path, last = pointer.split("/")[1:]
        inside = value
        for name in path:
            inside = inside[name]
        del inside[last]
    return value


def examples(yanc, manifest):
    for api in manifest["apis"]:
        found, _ = session(yanc, [request(api["name"], one["params"]) for one in api["examples"]])
        for one, message in zip(api["examples"], found, strict=False):
            if not one.get("runs_in_ci", True):  # it names a file of someone: its form alone
                fits(one["params"], api["params"], manifest["$defs"], one["description"])
                fits(one["result"], api["result"], manifest["$defs"], one["description"])
                continue
            where = f"{api['name']}: {one['description']}"
            fits(one["params"], api["params"], manifest["$defs"], where)
            if "error" in one:
                data = message.get("error", {}).get("data", {})
                check(
                    {k: data.get(k) for k in ("status", "reason")} == one["error"],
                    f"{where}: not the error it says",
                )
                check(one["error"] in api["errors"], f"{where}: an error the API does not declare")
            elif "result" not in message:
                check(False, f"{where}: gave {reason_of(message)}")
            else:
                data = message["result"]["data"]
                check(
                    without(data, one["vary"]) == without(one["result"], one["vary"]),
                    f"{where}: not the result it says",
                )
                fits(data, api["result"], manifest["$defs"], where)


def catalogue(manifest):
    """docs/ERRORS.md: a section a status, and in it a row a reason."""
    with open(os.path.join(ROOT, "docs", "ERRORS.md"), encoding="utf-8") as f:
        text = f.read()
    said, section, sections = {}, None, []
    for line in text.splitlines():
        if line.startswith("## "):
            section = line[3:].strip()
            sections.append(section)
        row = re.match(r"\| `([A-Z0-9_]+)` \|", line)
        if row:
            said[row[1]] = section
    errors = manifest["errors"]
    wanted = {one["reason"]: one["status"] for one in errors["reasons"]}
    wanted.update(dict.fromkeys(errors["warnings"], "Warnings"))
    check(
        said == wanted,
        f"docs/ERRORS.md and the code differ: {sorted(set(said.items()) ^ set(wanted.items()))}",
    )
    check(
        sections == [one["status"] for one in errors["statuses"]] + ["Warnings"],
        "docs/ERRORS.md: a section for each status, in order",
    )


def command_line(yanc):
    call, listing = [yanc, "call"], "yanc.list_apis"
    for args, data, code in (
        ([listing], b"", 0),
        ([listing, "{}"], b"", 0),
        ([listing, "-"], b"{\n}\n", 0),
        ([listing, "-"], b"\xef\xbb\xbf{}\r\n", 0),
        ([listing, "-"], b"", 10),
        ([listing, "{"], b"", 10),
        ([listing, "-"], b" " * 3000000, 16),
        (["yanc.nothing"], b"", 11),
        (['a"b\\\u00e9'], b"", 11),
        ([listing, "[]"], b"", 10),
        (
            [listing, '{"_meta":{"idempotency_key":"8e03978e-40d5-43e8-bc93-6894a57f9324"}}'],
            b"",
            19,
        ),
    ):
        done = run(call + args, data)
        lines = done.stdout.split(b"\n")
        check(
            done.returncode == code and len(lines) == 2 and lines[1] == b"",
            f"yanc call {args}: exit {done.returncode}, not {code}",
        )
        message = json.loads(lines[0])
        reason_of(message)
        check(
            ("result" in message) == (code == 0),
            f"yanc call {args}: the response and the exit code differ",
        )
    for args in (
        ["call"],
        ["call", "a", "{}", "b"],
        ["serve"],
        ["serve", "--http"],
        ["manifest", "x"],
    ):
        done = run([yanc, *args])
        check(
            done.returncode == 2 and not done.stdout and done.stderr,
            f"yanc {args}: not a usage error",
        )
    for name in ("YANC_LOG", "YANC_LOG_FORMAT"):
        done = run([yanc, "call", listing], **{name: "loud"})
        check(
            done.returncode == 2 and not done.stdout and name.encode() in done.stderr,
            f"{name}=loud is not refused",
        )


def call_record(yanc):
    secret = "only-in-the-parameters"
    lines = [
        request(
            "yanc.list_apis",
            {
                "_meta": {
                    "client": {"name": "test", "version": "1"},
                    "traceparent": "00-" + "a" * 32 + "-" + "b" * 16 + "-01",
                }
            },
            "x",
        ),
        request("yanc.describe", {"api": secret}),
        b"{",
        b"",
    ]
    found, log = session(yanc, lines, YANC_LOG_FORMAT="json")
    records = [json.loads(line) for line in log]
    check(
        [list(one) for one in records] == [RECORD] * 4,
        "the call record: one a line, with the members of section 16 in order",
    )
    check(
        [(r["id"], r["outcome"], r["reason"]) for r in records]
        == [
            ("x", "ok", None),
            (1, "error", "API_NOT_FOUND"),
            (None, "error", "PARSE_ERROR"),
            (None, "error", "PARSE_ERROR"),
        ],
        "the call record: outcomes",
    )
    first = records[0]
    check(
        (first["trace_id"], first["parent_span_id"], first["client"])
        == ("a" * 32, "b" * 16, {"name": "test", "version": "1"}),
        "the call record: the caller",
    )
    metas = [
        one["result"]["meta"] if "result" in one else one["error"]["data"]["meta"] for one in found
    ]
    check(
        [(m["trace_id"], m["span_id"]) for m in metas]
        == [(r["trace_id"], r["span_id"]) for r in records],
        "the call record: not the identifiers of `meta`",
    )
    check(len({r["span_id"] for r in records}) == 4, "a span_id is repeated")
    _, text = session(yanc, lines)
    check(
        len(text) == 4
        and all(re.match(r'time="[^"]*Z" level="info" id=', one) for one in text)
        and 'client="test/1"' in text[0],
        "the call record as text",
    )
    check(secret not in "".join(log + text), "the call record holds a parameter")
    _, trace = session(yanc, lines, YANC_LOG="trace")
    check(len(trace) == 12 and secret in "".join(trace), "YANC_LOG=trace: the messages")


SOURCES = {
    "good.cmm": "#NUIOIN 1\n#NUIOOU 1\nvoid main()\n{\n    out(0, in(0) + 1);\n}\n",
    "wrong.cmm": "void main()\n{\n    out(0, zz);\n}\n",
    "interrupt.cmm": "#NUIOIN 1\n#NUIOOU 1\nvoid main()\n{\n    #PRACA\n    out(0, in(0));\n}\n",
    "sub/user.cpp": '#include "lib.h"\nvoid main() { out(0, f(in(0))); }\n',
    "sub/lost.cpp": "void main() { out(0, foo); }\n",
    "inc/lib.h": "inline int f(int x) { double d = x; return (int)d; }\n",
    "many.cpp": "void main() {\n"
    + "".join(f"    double d{i} = {i}; out(0, (int)d{i});\n" for i in range(210))
    + "    out(0, foo);\n}\n",
    "float.cmm": "#NUBITS 40\nvoid main()\n{\n    out(0, sqrt(in(0)));\n}\n",
}


def compiling(yanc, manifest):
    """The APIs that compile: sections 6 and 11.1 of the standard, in real calls."""
    schemas = {api["name"]: api["result"] for api in manifest["apis"]}
    with tempfile.TemporaryDirectory(
        prefix="yanc ol\u00e1 "
    ) as top:  # a space and a letter that is not ASCII
        top = os.path.realpath(top)
        source, elsewhere = os.path.join(top, "src"), os.path.join(top, "other")
        for name, text in SOURCES.items():
            path = os.path.join(source, name)
            os.makedirs(os.path.dirname(path), exist_ok=True)
            with open(path, "w", encoding="utf-8", newline="\n") as f:
                f.write(text)
        shutil.copytree(os.path.join(source, "inc"), elsewhere)

        def call(at, api, file, succeeded=True, **more):
            """The output of one call, `results` replacing the log; checks what holds for all."""
            out = os.path.join(top, f"out{at}")
            os.makedirs(out, exist_ok=True)
            params = {"source_dir": source, "file": file, "output_dir": out, **more}
            done = run([yanc, "call", api, "-"], json.dumps(params).encode())
            message, where = json.loads(done.stdout), f"{api} {file} {more}"
            reason_of(message)
            if "error" in message:
                check(False, f"{where}: {message['error']}")
                return {"results": [], "files": [], "warnings": [], "run": {}}
            data = message["result"]["data"]
            fits(data, schemas[api], {}, where)
            check(
                (data["succeeded"], done.returncode) == (succeeded, 0 if succeeded else 3),
                f"{where}: succeeded and the exit code",
            )
            log = data["diagnostics"]["runs"][0]
            check(
                (data["diagnostics"]["version"], log["language"])
                == ("2.1.0", more.get("language", "en")),
                f"{where}: the log",
            )
            check(
                any(one["level"] == "error" for one in log["results"]) != succeeded,
                f"{where}: succeeded and the errors differ",
            )
            places = [
                one["locations"][0]["physicalLocation"]["artifactLocation"]
                for one in log["results"]
                if one["locations"]
            ]
            check(
                {p["uriBaseId"] for p in places if "uriBaseId" in p}
                == set(log.get("originalUriBaseIds", {})),
                f"{where}: the bases",
            )
            on_disk = set(os.listdir(out))
            check(
                not any(name.startswith(".yanc-") for name in on_disk),
                f"{where}: a temporary file stayed",
            )
            check(
                {one["path"] for one in data["files"]} == (on_disk if succeeded else set()),
                f"{where}: the files listed are not the ones there",
            )
            return {
                "circuit": data.get("dedicated_circuit"),
                "results": log["results"],
                "files": data["files"],
                "warnings": message["result"]["warnings"],
                "run": log,
            }

        def place(one):
            where = (
                one["locations"][0]["physicalLocation"]
                if one["locations"]
                else {"artifactLocation": {}}
            )
            return (
                where["artifactLocation"].get("uriBaseId"),
                where["artifactLocation"].get("uri"),
                where.get("region", {}).get("startLine"),
            )

        compile_, build = "sapho.compile_source", "sapho.build_processor"
        jobs = {
            "asm": (compile_, "good.cmm"),
            "all": (build, "good.cmm", True, {"clock_mhz": 50, "cycles": 1e2}),
            "wrong": (compile_, "wrong.cmm", False),
            "wrong_pt": (build, "wrong.cmm", False, {"language": "pt"}),
            "absolute": (compile_, os.path.join(source, "wrong.cmm"), False),
            "lost": (compile_, "sub/lost.cpp", False),
            "include": (build, "sub/user.cpp", True, {"include_dirs": ["inc"]}),
            "outside": (compile_, "sub/user.cpp", True, {"include_dirs": [elsewhere]}),
            "many": (compile_, "many.cpp", False),
            "float": (build, "float.cmm", False),
            "speed": (
                build,
                "good.cmm",
                True,
                {"dedicated_circuit": "speed", "single_file": True, "vhdl": True},
            ),
            "size": (build, "good.cmm", True, {"dedicated_circuit": "size", "measure": True}),
            "none": (build, "interrupt.cmm", False, {"dedicated_circuit": "size"}),
        }
        with ThreadPoolExecutor(5) as pool:
            got = {
                name: pool.submit(
                    call, name, job[0], job[1], *job[2:3], **(job[3] if len(job) > 3 else {})
                )
                for name, job in jobs.items()
            }
            got = {name: one.result() for name, one in got.items()}
        check(
            [one["kind"] for one in got["asm"]["files"]]
            == ["assembly", "variable_table", "line_table", "source_text"],
            "the files of an assembly",
        )
        check(
            len(got["all"]["files"]) == 11
            and {"processor", "testbench", "data_memory"}
            <= {one["kind"] for one in got["all"]["files"]},
            "the files of a processor",
        )
        new = {
            "single_file",
            "single_file_testbench",
            "single_file_vhdl",
            "dedicated_circuit",
            "dedicated_circuit_testbench",
            "dedicated_circuit_vhdl",
        }
        kinds = {
            name: {one["kind"] for one in got[name]["files"]} for name in ("all", "speed", "size")
        }
        check(
            kinds["speed"] - kinds["all"] == new
            and kinds["size"] - kinds["all"]
            == {"dedicated_circuit", "dedicated_circuit_testbench"},
            f"the files of the circuits: {kinds}",
        )
        check(
            got["all"]["circuit"] is None and got["none"]["circuit"] is None,
            "a dedicated circuit nobody asked for, or not made",
        )
        speed, size = got["speed"]["circuit"], got["size"]["circuit"]
        check(
            not speed["measured"]
            and speed["circuit"]["luts"] is None
            and speed["verdict"].startswith("likely_"),
            f"the circuit with nothing measured: {speed}",
        )
        check(
            size["measured"]
            == (shutil.which("yosys") is not None)
            == isinstance(size["circuit"]["luts"], int),
            f"the circuit measured: {size}",
        )
        # a file of an earlier call in the same folder is not one of this call
        again = session(
            yanc,
            [
                request(
                    build,
                    {
                        "source_dir": source,
                        "file": "good.cmm",
                        "output_dir": os.path.join(top, "outspeed"),
                    },
                )
            ],
        )[0][0]
        check(
            {one["kind"] for one in again["result"]["data"]["files"]} == kinds["all"],
            "the files of an earlier call",
        )
        check(
            [place(one) for one in got["wrong"]["results"]] == [("source_dir", "wrong.cmm", 3)],
            f"where an error is: {got['wrong']['results']}",
        )
        check(
            got["wrong"]["results"][0]["message"] != got["wrong_pt"]["results"][0]["message"],
            "`language` does not change the text",
        )
        uri = place(got["absolute"]["results"][0])
        check(
            uri[0] is None
            and uri[1].startswith("file:///")
            and uri[1].endswith("/src/wrong.cmm")
            and "yanc%20ol%C3%A1" in uri[1],
            f"the place of a file sent as an absolute path: {uri}",
        )
        check(
            [place(one) for one in got["lost"]["results"]] == [("source_dir", "sub/lost.cpp", 1)],
            f"a file in a folder: {got['lost']['results']}",
        )
        check(
            [place(one) for one in got["include"]["results"]] == [("source_dir", "inc/lib.h", 1)],
            f"a header inside source_dir: {got['include']['results']}",
        )
        outside = got["outside"]["results"]
        check(
            len(outside) == 1
            and outside[0]["locations"] == []
            and outside[0]["message"]["text"].startswith("lib.h:1: "),
            f"a header the caller has no folder for: {outside}",
        )
        many = got["many"]
        check(
            len(many["results"]) == 200 and many["results"][-1]["level"] == "error",
            "the limit of the diagnostics keeps the error",
        )
        check(
            [one["reason"] for one in many["warnings"]] == ["DIAGNOSTICS_OMITTED"]
            and many["warnings"][0]["message"].startswith("11 "),
            f"the diagnostics left out: {many['warnings']}",
        )
        check(len(got["float"]["results"]) >= 1, "an error with no line")

        out = os.path.join(top, "outasm")
        good = {"source_dir": source, "file": "good.cmm", "output_dir": out}
        for change, reason, field in (
            ({"source_dir": "src"}, "INVALID_VALUE", "/source_dir"),
            ({"output_dir": "."}, "INVALID_VALUE", "/output_dir"),
            ({"file": "good.txt"}, "INVALID_VALUE", "/file"),
            ({"file": ""}, "INVALID_VALUE", "/file"),
            ({"file": "a\0.cmm"}, "INVALID_VALUE", "/file"),
            ({"file": "a" * 5000 + ".cmm"}, "INVALID_VALUE", "/file"),
            ({"language": "fr"}, "INVALID_VALUE", "/language"),
            ({"include_dirs": ["inc"]}, "INVALID_VALUE", "/include_dirs"),
            ({"include_dirs": ["inc", ""]}, "INVALID_VALUE", "/include_dirs/1"),
            ({"include_dirs": ["inc", 1]}, "INVALID_TYPE", "/include_dirs/1"),
            ({"include_dirs": "inc"}, "INVALID_TYPE", "/include_dirs"),
            ({"cycles": 0}, "INVALID_VALUE", "/cycles"),
            ({"cycles": 2000000001}, "INVALID_VALUE", "/cycles"),
            ({"cycles": 1.5}, "INVALID_TYPE", "/cycles"),
            ({"dedicated_circuit": "small"}, "INVALID_VALUE", "/dedicated_circuit"),
            ({"vhdl": True}, "INVALID_VALUE", "/vhdl"),
            ({"measure": True, "single_file": True}, "INVALID_VALUE", "/measure"),
            ({"single_file": 1}, "INVALID_TYPE", "/single_file"),
            ({"clock_mhz": "50"}, "INVALID_TYPE", "/clock_mhz"),
            ({"file": "none.cmm"}, "PATH_NOT_FOUND", "/file"),
            ({"source_dir": os.path.join(top, "none")}, "PATH_NOT_FOUND", "/source_dir"),
            ({"output_dir": os.path.join(top, "none")}, "PATH_NOT_FOUND", "/output_dir"),
        ):
            message = session(yanc, [request(build, {**good, **change})])[0][0]
            details = message.get("error", {}).get("data", {}).get("details", [{}])
            check(
                (reason_of(message), details[0].get("field")) == (reason, field),
                f"{list(change)}: {reason_of(message)} {details[0].get('field')}, not {reason} "
                f"{field}",
            )
        if os.name != "nt" and os.getuid() != 0:
            os.chmod(out, 0o500)
            check(
                reason_of(session(yanc, [request(build, good)])[0][0]) == "PATH_NOT_USABLE",
                "a folder nothing can be written in",
            )
            os.chmod(out, 0o700)


def other_limits(build, yanc):
    """The deadline and the size of an output, on builds with other limits."""
    found, _ = session(yanc, [request("yanc.list_apis")])
    size = len(json.dumps(found[0]["result"]["data"], separators=(",", ":")))
    with tempfile.TemporaryDirectory() as folder:

        def made(name, define):
            path = os.path.join(folder, name + (".exe" if os.name == "nt" else ""))
            done = subprocess.run(
                [*build, "-D" + define, "-o", path], capture_output=True, text=True
            )
            return path if done.returncode == 0 else done.stderr

        wanted = {
            "late": ("API_TIMEOUT_MS=0", "TIMEOUT"),
            "fits": (f"API_MAX_OUTPUT_BYTES={size}", "ok"),
            "long": (f"API_MAX_OUTPUT_BYTES={size - 1}", "RESPONSE_TOO_LARGE"),
        }
        with ThreadPoolExecutor(3) as pool:
            paths = list(pool.map(lambda name: made(name, wanted[name][0]), wanted))
        for (define, reason), path in zip(wanted.values(), paths, strict=False):
            if not os.path.exists(path):
                check(False, f"{define}: yanc was not built: {path[-300:]}")
                continue
            message = session(path, [request("yanc.list_apis")])[0][0]
            check(reason_of(message) == reason, f"{define}: {reason_of(message)}, not {reason}")
            if reason == "RESPONSE_TOO_LARGE":
                detail = message["error"]["data"]["details"][0]
                check(
                    (detail["limit"], detail["actual"]) == (size - 1, size), f"{define}: {detail}"
                )


SLEEPER = r"""
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#define nap() Sleep(3000)
#else
#include <unistd.h>
#define nap() sleep(3)
#endif
int main(int argc, char **argv)
{
    char mark[4096];
    FILE *f;
    (void)argc;
    snprintf(mark, sizeof mark, "%.4000s.awake", argv[0]);
    nap();
    if ((f = fopen(mark, "w"))) fclose(f);
    return 0;
}
"""


def deadline(build):
    """A compiler that does not end is stopped at the deadline, with the programs it started."""
    exe = ".exe" if os.name == "nt" else ""
    with tempfile.TemporaryDirectory() as folder:
        yanc, tool, text = (
            os.path.join(folder, name) for name in ("yanc" + exe, "cmmcomp" + exe, "sleeper.c")
        )
        with open(text, "w", encoding="ascii") as f:
            f.write(SLEEPER)
        for command in (
            [*build, "-DAPI_BUILD_TIMEOUT_MS=1000", "-o", yanc],
            [build[0], "-o", tool, text],
        ):
            done = subprocess.run(command, capture_output=True, text=True)
            if done.returncode:
                check(False, f"the deadline: not built: {done.stderr[-300:]}")
                return
        with open(os.path.join(folder, "a.cmm"), "w", encoding="ascii") as f:
            f.write(SOURCES["good.cmm"])
        out = os.path.join(folder, "out")
        os.mkdir(out)
        begin = time.monotonic()
        found, _ = session(
            yanc,
            [
                request(
                    "sapho.compile_source",
                    {"source_dir": folder, "file": "a.cmm", "output_dir": out},
                ),
                request("yanc.list_apis"),
            ],
        )
        took = time.monotonic() - begin
        check(
            [reason_of(one) for one in found] == ["TIMEOUT", "ok"] and 1 <= took < 2.8,
            f"the deadline: {[reason_of(one) for one in found]} in {took:.1f} s",
        )
        check(os.listdir(out) == [], f"the deadline: left {os.listdir(out)}")
        time.sleep(max(0, 3.6 - took))
        check(
            not os.path.exists(tool + ".awake")
            and not os.path.exists(os.path.join(folder, "cmmcomp.awake")),
            "the deadline: the compiler was still running",
        )


def main():
    args = sys.argv[1:]
    build = args[args.index("--") + 1 :] if "--" in args else []
    if not args or args[0] == "--":
        sys.exit(__doc__)
    yanc = os.path.abspath(args[0])
    written = run([yanc, "manifest"])
    manifest = json.loads(written.stdout)
    with open(os.path.join(ROOT, "docs", "manifest.json"), "rb") as f:
        check(
            f.read().replace(b"\r\n", b"\n") == written.stdout,
            "docs/manifest.json is not what `yanc manifest` writes: write it again",
        )
    check(
        session(yanc, [request("yanc.manifest")])[0][0]["result"]["data"] == manifest,
        "yanc.manifest and `yanc manifest` differ",
    )
    limits(yanc, manifest)
    examples(yanc, manifest)
    compiling(yanc, manifest)
    catalogue(manifest)
    command_line(yanc)
    call_record(yanc)
    if build:
        other_limits(build, yanc)
        deadline(build)
    declared = {(one["status"], one["reason"]) for one in manifest["errors"]["reasons"]}
    check(seen <= declared, f"not in the catalogue: {seen - declared}")
    for one in problems:
        print("check_api:", one)
    print(f"check_api: {checks - len(problems)} of {checks} checks passed")
    sys.exit(1 if problems else 0)


if __name__ == "__main__":
    main()
