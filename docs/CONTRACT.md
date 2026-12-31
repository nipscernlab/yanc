# The API

`yanc` answers to another program, an IDE, a script or an agent, through the
[API standard](https://github.com/nipscernlab/.github/blob/main/API.md) of the
laboratory, version **1.0.0**. The standard says the form of a request, of a
response and of an error; this page says only what `yanc` adds to it.

**What it does today is to describe itself.** The three APIs are the ones every
program of the laboratory has:

| API | Parameters | Returns |
|---|---|---|
| `yanc.list_apis` | none | the name, version, summary and stability of each API |
| `yanc.describe` | `api`, a name | all there is to know about that API |
| `yanc.manifest` | none | the whole manifest, the file [manifest.json](manifest.json) |

Compiling through the API is the next step
([#269](https://github.com/nipscernlab/yanc/issues/269)). Until then a program
compiles with [the command line](command-line.md), and `--sarif` gives it the
errors and warnings [as data](messages.md#errors-and-warnings-as-data).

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
| Language | English in every message, whatever `--lang` and `YANC_LANG` say |
| Characters | a response is ASCII, with every other character as `\uXXXX` |

## Limits

| Limit | Value |
|---|---|
| `max_request_bytes` | 1048576 |
| `max_nesting_depth` | 64 |
| `max_id_string_bytes` | 256 |
| `default_max_output_bytes` | 1048576 |
| `default_timeout_ms` | 5000 |

The deadline is checked when the API ends, and a late result becomes `TIMEOUT`.
None of the three APIs waits for anything, so no call is left running, and there
is no `max_abandoned_workers`.

## Exit codes

`yanc call` ends with 0, or with 10 to 25, one code a status:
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

`yanc` has no reason and no warning of its own yet: the ones it answers with
are all of the standard. [Errors of the API](ERRORS.md) lists them.

## How it is checked

`tests/conformance/cases.json` is the copy of the cases of the standard, and
`run_cases.py`, beside it, the runner of the standard. `Scripts/check_api.py`
has yanc's own tests. CI and `Scripts/regress.sh` run both:

```sh
python3 tests/conformance/run_cases.py --program yanc -- bin/yanc serve --stdio
python3 Scripts/check_api.py bin/yanc
```
