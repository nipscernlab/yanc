# Adding an API

An API of `yanc` ([The API](CONTRACT.md)) is one entry of the table `apis[]` in
`Compilers/Driver/api.c`. The manifest, `yanc.list_apis`, `yanc.describe` and the
check of the parameters all come from that table.

1. **Name it** `namespace.verb_noun`, by section 9 of the
   [standard](https://github.com/nipscernlab/.github/blob/main/API.md). The
   namespace `yanc` is for the APIs about `yanc` itself.
2. **Add the entry**, in its place by name. Its text is read by someone, or by an
   agent, who has only it to decide whether to call: say what the API is for, what
   it guarantees and what it does not do. A new API starts `experimental`, with a
   version below `1.0.0`, unless its form is settled. `since` is the release that
   will first have it.
3. **Add the parameters**, in a `param` table. The schema and the check come from
   it. It has strings only today: a parameter of another kind, or with a limit on
   its value, needs both `schema_of_params` and `check_params` to know it.
4. **Write the function** `run`. It returns the data, built with `json.h`, or
   `NULL` after `refuse()`. Nothing of it is freed one by one: `handle()` gives
   the memory of the call back. It never writes to standard output, which carries
   the responses only.
5. **An API that runs another program** has to stop it at `timeout_ms`:
   `execute()` only looks at the clock when the API ends.
6. **Declare its errors** in `errors`. A new reason also goes in `reasons[]`, in
   alphabetical order, and in [ERRORS.md](ERRORS.md), in the section of its status.
7. **Write its examples**, at least one, and one for each error a caller will
   meet. They run as tests.
8. **Write the manifest again** and read what changed in it:

   ```sh
   make && bin/yanc manifest > docs/manifest.json
   ```

   In a Unix shell, MSYS2 on Windows: PowerShell writes the file in another
   encoding.
9. **Run the tests** at the end of [The API](CONTRACT.md#how-it-is-checked), and say
   the change in the CHANGELOG.

A change of an API that exists follows section 2 of the standard: what breaks a
caller is a new major version. The manifest has the version of `yanc` too, so
it is written again at each release.
