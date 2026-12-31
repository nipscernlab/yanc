# Errors of the API

Every error the API of `yanc` answers with (`yanc call`, `yanc serve`; see
[The API](CONTRACT.md)). A program decides what to do from `status` and
`reason`; the message is for a person. The form of an error, the codes and the
meaning of each status are those of the
[API standard](https://github.com/nipscernlab/.github/blob/main/API.md) of the
laboratory, section 7.

The errors and warnings of a *compilation* are not here: they are in
[Messages](messages.md).

`Scripts/check_api.py` compares this page with the code: each reason is a row
in the section of its status.

## INVALID_ARGUMENT

The request is wrong whatever the state of the program: correct it before
sending it again. Exit code 10.

| Reason | When | What to do |
|---|---|---|
| `PARSE_ERROR` | the line is not one JSON value; an empty line too | send one JSON object on one line |
| `INVALID_UTF8` | the bytes are not UTF-8 | encode the request as UTF-8 |
| `NOT_AN_OBJECT` | the request is a number, a string, `true`, `false` or `null` | send an object |
| `DUPLICATE_MEMBER` | a name is repeated in an object, at any depth | send each member once |
| `NOTIFICATION_NOT_ACCEPTED` | the request has no `id` | add an `id` |
| `INVALID_ID` | `id` is not a string of 1 to 256 bytes nor an integer within ±9007199254740991 | use an integer or a short string |
| `INVALID_JSONRPC_VERSION` | `jsonrpc` is absent or not `"2.0"` | add `"jsonrpc": "2.0"` |
| `MISSING_METHOD` | the request has no `method` | name the method |
| `INVALID_METHOD_TYPE` | `method` is not a string | name the method as a string |
| `PARAMS_NOT_OBJECT` | `params` is not an object | send the parameters by name, or leave `params` out |
| `UNKNOWN_MEMBER` | the request has a member besides `jsonrpc`, `id`, `method` and `params` | remove it |
| `UNKNOWN_FIELD` | a parameter the API does not take, or a key `_meta` does not have | remove it |
| `MISSING_FIELD` | a required parameter is absent | add it |
| `INVALID_TYPE` | a parameter, or a key of `_meta`, has another JSON type | send the type in `expected` |
| `INVALID_VALUE` | `_meta.client` or `_meta.idempotency_key` is not in the form of the standard | send it as the hint shows |

## NOT_FOUND

Exit code 11.

| Reason | When | What to do |
|---|---|---|
| `METHOD_NOT_FOUND` | no API has the name in `method`; `suggestions`, in the detail, has the closest names | call `yanc.list_apis` for the names |
| `API_NOT_FOUND` | the same for the parameter `api` of `yanc.describe` | call `yanc.list_apis` for the names |
| `PATH_NOT_FOUND` | the source, `source_dir` or `output_dir` does not exist | send a path that exists |

## ALREADY_EXISTS

Not returned. Exit code 12.

## FAILED_PRECONDITION

Exit code 13.

| Reason | When | What to do |
|---|---|---|
| `PATH_NOT_USABLE` | the source cannot be read, or nothing can be written in `output_dir` | change the permissions, or send another path |

## UNAUTHENTICATED

Not returned: over standard input and output, the system decides who may call.
Exit code 14.

## PERMISSION_DENIED

Not returned. Exit code 15.

## RESOURCE_EXHAUSTED

A limit was passed. The detail has it in `limit`. Exit code 16.

| Reason | When | What to do |
|---|---|---|
| `REQUEST_TOO_LARGE` | the request has more than 1048576 bytes | pass large data by reference, as a path |
| `NESTING_TOO_DEEP` | more than 64 arrays and objects are open at once | flatten the parameters |
| `RESPONSE_TOO_LARGE` | the output passes the API's `max_output_bytes`; `actual` has its size | ask for less |

## DEADLINE_EXCEEDED

Exit code 17.

| Reason | When | What to do |
|---|---|---|
| `TIMEOUT` | the call passed the API's `timeout_ms`; `limit` and `actual` are in ms | ask for less, or call again later |

## UNAVAILABLE

Not returned. Exit code 18.

## UNIMPLEMENTED

The standard has it, and `yanc` does not offer it. Exit code 19.

| Reason | When | What to do |
|---|---|---|
| `BATCH_NOT_SUPPORTED` | the request is an array | send each request on its own line |
| `IDEMPOTENCY_NOT_SUPPORTED` | `_meta` has a well-formed `idempotency_key` | remove it |

## INTERNAL

A defect of `yanc`. Exit code 20.

| Reason | When | What to do |
|---|---|---|
| `PANIC` | an API ended with neither a result nor a declared error | [open an issue](https://github.com/nipscernlab/yanc/issues) with the request |

## UNKNOWN

Not returned. Exit code 21.

## CANCELLED

Not returned. Exit code 22.

## ABORTED

Not returned. Exit code 23.

## OUT_OF_RANGE

Not returned. Exit code 24.

## DATA_LOSS

Not returned. Exit code 25.

## Warnings

A warning comes with a result, in `warnings`, and refuses nothing.

| Warning | When |
|---|---|
| `DIAGNOSTICS_OMITTED` | the program has more than 200 errors and warnings: the message says how many were left out |
| `TRACEPARENT_IGNORED` | `_meta.traceparent` is not a version 00 trace context: the call started a new trace |
| `TRACESTATE_IGNORED` | `_meta.tracestate` is not a string of at most 512 bytes beside a valid `traceparent` |
