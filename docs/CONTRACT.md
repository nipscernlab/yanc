# The API

`yanc` answers to another program, an IDE, a script or an agent, through the
[API standard](https://github.com/nipscernlab/.github/blob/main/API.md) of the
laboratory, version **1.0.0**. The standard says the form of a request, of a
response and of an error; this page says only what `yanc` adds to it.

Five APIs, three of them the ones every program of the laboratory has:

| API | Returns |
|---|---|
| `sapho.compile_source` | the errors and warnings of a C± or C++ program, and its assembly |
| `sapho.build_processor` | the same, and the processor: the Verilog, the memories, the testbench; if asked, one file, the dedicated circuit and VHDL |
| `yanc.list_apis` | the name, version, summary and stability of each API |
| `yanc.describe` | all there is to know about the API named in `api` |
| `yanc.manifest` | the whole manifest, the file [manifest.json](manifest.json) |

## Compiling

```json
{"source_dir": "/home/ana/gain", "file": "gain.cmm", "output_dir": "/home/ana/build", "language": "pt"}
```

| Parameter | |
|---|---|
| `source_dir` | the folder relative paths start from, an absolute path |
| `file` | the `.cmm` or `.cpp`, absolute or relative to `source_dir` |
| `output_dir` | the folder for the files, an absolute path; it has to exist |
| `language` | `en` (the default) or `pt`, for the text of the diagnostics |
| `include_dirs` | C++ only: the folders of `-I`, absolute or relative to `source_dir` |
| `clock_mhz`, `cycles` | `sapho.build_processor` only: `-f` and `-c` of the command line |
| `single_file` | `sapho.build_processor` only: `true` is `--single` |
| `dedicated_circuit` | `sapho.build_processor` only: `none` (the default), `speed` or `size`, as `--lean=` |
| `vhdl` | `true` is `--vhdl`; it needs one of the two above |
| `measure` | `true` counts the logic with Yosys; it needs a `dedicated_circuit` |

The output has three members, and that of `sapho.build_processor` a fourth:

- `succeeded`: `false` when the program has an error. **That is a result, not an
  error of the call**, and `yanc call` then ends with 3.
- `diagnostics`: the errors and warnings, a SARIF 2.1.0 log. A file inside a
  folder of the call has its path relative to it, with the name of the parameter
  in `uriBaseId`. A header of yanc has the base `PROGRAM`. A file in none of
  them has no location, and the text begins with its name and line. A line is
  given when the compiler knows it, a column never, and there is no `ruleId`
  yet. At most 200 are returned, the errors first to stay.
- `files`: what was written in `output_dir`, each with its `kind`. It is empty
  when `succeeded` is `false`, and nothing in the folder is then to be used.
- `dedicated_circuit`: the comparison [`--lean`](command-line.md#the-dedicated-circuit---lean)
  prints, in numbers, or `null` when the call did not ask for the circuit.
  `verdict` is `worth_it` (no larger, and faster), `little_to_gain`,
  `area_for_speed` or `not_worth_it` when the logic was measured, and
  `likely_smaller` or `likely_larger`, a guess, when it was not. `speedup` is an
  estimate. Without Yosys on the PATH `measured` is `false` and the counts are
  `null`, even with `measure`. A program that has no dedicated circuit, as one with
  an interrupt, is an error of the program: `succeeded` is `false`, and the same
  call without `dedicated_circuit` gives the processor.

Give each program its own `output_dir`: some of the files
([the list](command-line.md)) do not carry its name.

The two APIs are `experimental`. Their form is the one proposed for version
1.1.0 of the standard
([nipscernlab/.github#38](https://github.com/nipscernlab/.github/pull/38)), not
merged yet, and follows it if it changes.

## Calling it

```sh
yanc call yanc.list_apis                                 # one call
yanc call yanc.describe '{"api": "yanc.manifest"}'       # with parameters
echo '{"api": "yanc.manifest"}' | yanc call yanc.describe -     # the same, from standard input
yanc serve --stdio                                       # a session: a request a line, a response a line
yanc manifest                                            # the manifest, indented
```

The response is one line of JSON on standard output, and the call record one
line on standard error. In Windows PowerShell 5.1, which takes the quotes out
of an argument, send the parameters through `-`.

A session answers one request at a time, in the order they came, and ends with
the input. In a session:

```
{"jsonrpc":"2.0","id":1,"method":"yanc.describe","params":{"api":"yanc.manifest"}}
```

## What it offers

| | |
|---|---|
| Transport | `stdio` only |
| Cancellation | no |
| Idempotency keys | no: a request with one is refused |
| Language | English, whatever `--lang` and `YANC_LANG` say; the diagnostics, the one of `language` |
| Characters | a response is ASCII, with every other character as `\uXXXX` |

## Limits

| Limit | Value |
|---|---|
| `max_request_bytes` | 1048576 |
| `max_nesting_depth` | 64 |
| `max_id_string_bytes` | 256 |
| `default_max_output_bytes` | 1048576 |
| `default_timeout_ms` | 5000 |

`sapho.compile_source` has 60000 ms, and `sapho.build_processor` 300000 ms, for the
time Yosys takes. At the deadline the compiler is stopped,
with every program it started, and the answer is `TIMEOUT`: no call is left
running, and there is no `max_abandoned_workers`.

## Exit codes

`yanc call` ends with 0, with 3 when the program compiled has an error, or with 10
to 25, one code a status:
[Errors of the API](ERRORS.md) has them. The three commands end with 2 when the
command line is wrong, and with 1 when the output cannot be written. The exit
codes of a compilation are not these: see [The command line](command-line.md).

## The call record

| Variable | Values |
|---|---|
| `YANC_LOG` | `info` (the default), `debug` (the same today) or `trace`, which also writes the messages themselves |
| `YANC_LOG_FORMAT` | `text` (the default) or `json` |

The program that opens a session reads standard error, or sends it to a file: a
pipe nobody reads fills, and `yanc` then waits on it.

## Errors and warnings

`yanc` adds two reasons to the ones of the standard, `PATH_NOT_FOUND` and
`PATH_NOT_USABLE`, and the warning `DIAGNOSTICS_OMITTED`.
[Errors of the API](ERRORS.md) lists them all.

## How it is checked

`tests/conformance/cases.json` is the copy of the cases of the standard, and
`run_cases.py`, beside it, the runner of the standard. `Scripts/check_api.py`
has yanc's own tests. CI and `Scripts/regress.sh` run both:

```sh
python3 tests/conformance/run_cases.py --program yanc -- bin/yanc serve --stdio
python3 Scripts/check_api.py bin/yanc
```
