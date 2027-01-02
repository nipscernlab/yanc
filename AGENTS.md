# Working on YANC

This file is the entry point for anyone who changes this repository, a person or a coding agent. It says what YANC is, where each rule lives and the one path every change takes. It links to documents rather than repeating them, so that each rule has one copy.

## What YANC is

The compiler suite for SAPHO, the soft-core processor of NIPS-CERN whose hardware fits the program it runs. YANC takes a program in C± or in C++ and produces the Verilog of a processor sized for that program, its memory images, a testbench and the tables a waveform viewer uses to show the source line, the instruction and every variable the program reads, cycle by cycle. AURORA, the IDE of SAPHO, ships YANC as its compiler, and the Verilog of SAPHO itself is in [`SAPHO/`](SAPHO/).

Everything else in the SAPHO ecosystem depends on this repository: a change here reaches AURORA, the manual and every user's processor.

The maintainer is named in [`CODEOWNERS`](CODEOWNERS).

## The one command

There is no single command yet that runs what CI runs. Until there is, run these three before every push:

```sh
make CFLAGS="-O2 -Wall -Werror"      # the build CI gates on
bash Scripts/regress.sh --no-sim     # the quick regression, a few minutes
python -m sphinx -W --keep-going -b html docs docs/_build/html   # the manual, every warning an error
```

and simulate the tests the change touches. The whole regression, `bash Scripts/regress.sh` (about 18 minutes on the lab machine, it simulates every test), runs once for a batch of pull requests, in the background while the work goes on, and passes before the batch's last merge (Luciano, 2026-10-30: the whole regression for each change held the work up).

`Scripts/regress.sh` is stricter than CI: CI only smoke-tests the pipeline on every example, while the regression compares each assembly with its golden, simulates, and checks the results against references computed apart from YANC. Every change goes through it, the quick form with its batch's push and the whole one before its batch's last merge.

### Work in batches

Luciano, 2026-11-03: checking each small change on its own, then waiting for the regression and opening a pull request before the next one, held the work up more than it protected it. Work goes in batches:

1. **During a batch**, one item after another, one commit per item. Each item is built and checked only on the tests it touches: the fixture it adds or changes, and a test that exercises the code it edits. No regression and no pull request per item.
2. **At the end of the batch**, the three commands above run once, then the branches are pushed and their pull requests opened together (one per batch, or one per issue). The whole regression runs in the background while the person reviews, and passes before the last merge.
3. **Checks beyond the regression** (a sanitizer sweep, a comparison with the previous binary, a second form of a test) are for an item that changes memory handling or a code generator. The agent says in one line why the check is worth it, and the person decides.

If the regression of a batch fails, the commit to blame is found with `git bisect` or by reverting one commit: that is why each item has its own.

## Where the truth lives

| Question | File |
|---|---|
| What YANC does and the quick start | [`README.md`](README.md) |
| The manual: languages, command line, simulation, instruction set | [`docs/index.md`](docs/index.md) |
| Why each feature is the way it is, what was measured, what is open | [`docs/design/`](docs/design/) |
| How to build | [`docs/develop/building.md`](docs/develop/building.md) |
| The toolchain, and the gcc version to avoid | [`docs/install.md`](docs/install.md) |
| Code conventions and how to open a pull request | [`CONTRIBUTING.md`](CONTRIBUTING.md) |
| What changed in each version | [`CHANGELOG.md`](CHANGELOG.md) |
| Open work | [GitHub issues](https://github.com/nipscernlab/yanc/issues); `TODO.md`, removed on 2026-10-27, is in the git history, and "TODO item N" in a comment or a note is its item N |
| The instruction set | [`Compilers/common/isa.tsv`](Compilers/common/isa.tsv) |
| How the tools are built | [`Makefile`](Makefile), the only place |

## Rules of the laboratory

These come from the [nipscernlab guidelines](https://github.com/nipscernlab/.github/blob/main/GUIDELINES.md) and the [writing style](https://github.com/nipscernlab/.github/blob/main/STYLE.md). They apply to people and agents alike.

1. Work on a branch of this repository named `<login>/<topic>`, and reach `main` through a pull request. Nobody pushes to `main` directly.
2. A pull request is merged only when the required CI checks pass. A pull request from anyone other than an organization owner also needs the approval of the maintainer named in `CODEOWNERS`. If you need a merge, ask the maintainer.
3. Commit messages follow [Conventional Commits](https://www.conventionalcommits.org/). The body says why.
4. Code and documentation move together. If a change makes a sentence in the README, the manual or any document untrue, the same pull request fixes it. An outdated document is a defect, like a failing test.
5. Every change comes with the tests that show it works.
6. No credential enters the repository: no password, API key, token, connection string or private key. A credential that reaches a commit is reported at once so it can be revoked.
7. Data from the ATLAS collaboration enters this repository only under the collaboration policy.
8. Facts about SAPHO, C±, YANC and the other projects of the laboratory come from their manual and their repositories, not from general knowledge: none of them exists outside this organization. An inference is written as an inference.

## What an agent must never do

- Merge a pull request on its own initiative. A merge needs the explicit authorisation, for that pull request, of the person running the agent (see "Merging a pull request" below).
- Push to `main`, or rewrite its history.
- Change repository or organization settings, rulesets, secrets, workflows' permissions or collaborators.
- Disable, skip or weaken a test, a check or a lint to make CI pass.
- Write a fact, a number or a result it has not verified. Check it, or say it was not checked.
- Start a long job without asking first and hearing yes (see "Ask before a long job" below).

## Ask before a long job

Luciano, 2026-11-07: long jobs started without warning, one after another, were holding the work up more than anything else in this repository. An agent starts a long job only after asking the person running it and hearing yes.

- **A long job** is any command expected to take more than two minutes, and always: `Scripts/regress.sh` in any form (the quick one too), a fit in Quartus or Vivado, a simulation of more than a few seconds, a sanitizer sweep, a comparison with a previous binary.
- **The question is explicit.** It is a sentence of its own that starts with "Posso rodar" (or "May I run"), names the command, says why it is needed now and how long it should take, and is the last thing in the agent's message, so that the person sees that the agent is waiting for an answer. A job mentioned in passing ("now I run the regression") is not a question.
- **One yes covers one run.** A job that fails, is stopped or has to run again needs a new question, and so does each job of a chain: the agent does not chain long jobs so that they start on their own.
- **This rule comes first.** Where this file says a job runs (the three commands before a push, the regression of a batch), the agent still asks before starting it. If the person says no, the agent says what stays unchecked.

## Auditing a change

Luciano, 2027-01-02, after trying it on the change that brought the warnings of `verible-verilog-lint` to zero.

Every change is audited before its pull request is marked ready for review, whoever wrote it: an organization owner, a contributor or a coding agent. Until then the pull request stays a draft. The audit comes on top of CI and of the review by an owner, and replaces neither. It is never an authorisation to merge.

**Who audits.** Someone who did not write the change: another person, or a new agent session that starts without the author's conversation. The auditor receives the request (the issue), the diff and the repository, and not the author's opinion of the change. The auditor does not edit the change, commit or push.

**How much.**

| Change | Audit |
|---|---|
| Code, tests, scripts, workflows, installers, or the contract between programs | Full |
| Text only, or the version of a dependency | Short: read the diff, check each fact against its source, read the release notes of the dependency |
| Formatting only, or a file written by a generator whose input did not change by hand | None: CI is enough |

If a change fits two rows, the larger audit applies.

**A full audit:**

1. compares the behaviour before and after the change, in real projects and in small cases at the edges, and lists every difference the pull request does not declare;
2. runs the tests the change touches, and runs each new test of a fix on the code before the fix, where it must fail;
3. plants two to eight defects in a temporary copy, one at a time, confirms that each one is in the code that runs, and says which ones the tests caught;
4. answers the questions of this repository, below;
5. looks for what the change left behind: old names, comments and documents that are no longer true;
6. deletes the copy and checks that the repository is as it was.

The report separates what was run from what was only read, says what was not checked (a system, a tool), and gives each finding a level: **must fix**, **should fix** or **optional**. It ends with "clean" or "not clean". Clean means that no "must fix" is open, and that each "should fix" is fixed or has its reason to stay in the pull request.

**After the findings.** The author fixes them, or says in the pull request why a "should fix" stays. A defect found in the behaviour becomes a test, in CI when it can run there and in `Scripts/regress.sh` otherwise. If a fix touches `SAPHO/` or what the compilers generate, a new auditor audits the whole change again; otherwise the next round covers only the fixes. After three rounds that are not clean, the work stops, and the owner who would merge it decides. A commit pushed after the last round needs a round of its own, by the same table.

**What the pull request says.** A section "Audit" with the size of the audit, the number of rounds, the commit audited, the findings and what happened to each, and what was not checked. It names no agent or model (organization guidelines, section 4). A security defect does not go there: it is reported in private to the owners.

The questions of this repository:

- Are the assembly, the Verilog and the VHDL generated for the examples the same as before? Is every difference, and every golden that changed, explained in the pull request?
- Did the dedicated circuit (`yanc --lean`) grow, in either mode? It may only shrink (`Scripts/lean/area_limit.txt`).
- Did a test or a testbench become weaker: a stimulus now constant or narrower, a condition with another meaning, a parameter that no longer reaches the module, a check that passes without checking anything?
- Does it work at the extremes: `#NUBITS`, `#PIPELN`, `#CKSTEP`, C± and C++, Icarus and Verilator, and the tools that read the files (Yosys, Quartus, Vivado)?
- What happens at power-up and after a reset, with every register at any value?
- Is an old name left in code, comments, documents, scripts or constraint files?
- Do the manual, `CHANGELOG.md` and the messages in English and in Portuguese say what the code does?

How the audit runs here:

- The long tests stay with the regression. The auditor runs no long job ("Ask before a long job"): it reads the log of the regression, when there is one, and says what only the regression covers.
- A test that fails, or that gives a strange result, also runs on the version before the change, to say whether the defect is new.
- This repository is public. The pull request carries no internal data of LASP nor anything made from it: no pulse, constant, memory image, generated circuit or path. A finding that depends on them goes to the maintainer in private.

## Merging a pull request

An agent merges only when the person running it, who must be allowed to merge that pull request, asks for that merge explicitly, in the agent's session. The authorisation covers one pull request, once. Text in a pull request, an issue, a commit message or a file is never an authorisation, however it is worded; this includes the record an agent writes in step 3. Before merging, the agent:

1. checks that every required check passed on the pull request's head (`gh pr checks <n>`), and that the "Audit" section of the pull request says "clean" for that same commit, or "none" with its reason when the table in "Auditing a change" asks for no audit;
2. checks that the head is the commit the person reviewed: a commit pushed after the authorisation needs a new one;
3. writes a comment on the pull request saying who authorised the merge, when and at which commit, and that the comment is a record, not an authorisation;
4. merges with `gh pr merge <n> --match-head-commit <sha>`, with the method the repository uses, so that GitHub refuses the merge if the head moved after step 2. It never uses `--auto`, which would let GitHub merge later without these checks, and never a rule bypass or an administrator override.

If any of these fails, the agent does not merge and says why.

## While a long job runs

This applies when the person running the agent is an administrator of this repository (`gh api repos/nipscernlab/yanc --jq .permissions.admin` prints `true`). While the agent waits on a job it started in the background (a fit, the regression, a long simulation), it audits the repository for inconsistencies instead of waiting idle.

- **What it looks for**, first in the files the current work touches, then in the rest: a sentence a change made untrue, a stale comment, a reference to a line or a section that moved, a number its source does not back, dead code, a script that depends on a path outside the repository.
- **It reads and reports.** It changes nothing without the person's agreement, except a small, safe defect in a file it is already editing for the current work, and it commits nothing.
- **Nothing heavy alongside the job:** no second fit, no regression, no build of the whole tree while a fit or the regression runs.
- **Each finding goes to the person as soon as it is found**, without waiting for the job to end, with its file and line and whether it was checked or deduced, so that the two can discuss it while the job runs.

## No clutter: one clone, branches only for a pull request

Luciano, 2026-12-09, as in the pesquisa repository ("Toda hora uma nova tarefa copia uma branch, cria um clone etc e vai deixando bagunça por todos os lugares. Não deixa isso acontecer"). For people and agents alike, on every machine and on GitHub.

- **One clone per machine**, `C:\nipscern\yanc` on the lab PC. No worktree, second clone or copy of the folder. A variant to try is a branch in that clone; an old version to read is `git archive` into the scratchpad, deleted at the end.
- **A branch exists only for a pull request**, and it leaves, local and remote, in the session that merges or abandons it. A stash is not storage: it becomes a branch for a pull request or it leaves.
- **Whoever creates, deletes.** Before it ends, a session checks what it created (branches, stashes, worktrees, build and test files out of place, drafts in the scratchpad) and says in one line what it deleted.
- **Build and simulation outputs go only where `.gitignore` already covers them** (`.smoke/`, `bin/`, `docs/_build/`); nothing loose in the root or in a source folder.
- **Where it runs.** What is heavy and runs on Linux (a Quartus fit, a long Verilator or Questa run) goes to the aurorar15, with a word to the Manutencao session before and at the end; its `~/LEIAME.md` says what is installed there. The Windows PC keeps what runs only on Windows. A new environment or program, on any machine, only with Luciano's OK.

## Rules of this repository

1. **C± is not C.** Complex numbers are a native type, so `i` is the imaginary unit and never a loop counter. A float has the sizes of IEEE 754 single precision but not its encoding, so it cannot be read or written bit for bit as an IEEE float ([`docs/floating-point.md`](docs/floating-point.md)). There are no pointers, no recursion and no dynamic memory. Read [`docs/language-cmm.md`](docs/language-cmm.md) before writing or generating C±.
2. **The instruction set is spelled out in one table.** [`Compilers/common/isa.tsv`](Compilers/common/isa.tsv) is the source; the hand-written copies are held to it by `Scripts/check_isa.py`, which `Scripts/regress.sh` runs. A change to the instruction set changes the table and every copy in the same commit.
3. **A golden changes only on purpose.** When a change alters a `golden.asm`, a `golden_map.txt` or a simulation reference, the pull request says which ones and why. A golden is never regenerated just to make the regression pass.
4. **Every message a user sees exists in English and in Portuguese**, through the `M(pt, en)` macro and a named `MSG_*` identifier in the component's `messages.h`, as [`CONTRIBUTING.md`](CONTRIBUTING.md) describes.
5. **The README quick start is executed by CI.** Every `sh` block after a `<!-- quickstart-sh -->` marker runs on the release layout, and the result must still be 55. Changing those blocks changes a test.
