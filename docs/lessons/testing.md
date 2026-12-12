## A harness instead of a framework

Energetic Z programs are native binaries with deterministic output, so the repository does not need a test framework. `tests/run.sh` is a POSIX shell script that runs the compiler and compares results. `make test` builds `ez` and then runs the whole suite.

At the time of writing, the suite reports:

```console
$ make test
...
140 passed, 0 failed
```

There are four kinds of check.

| Kind | Location | What it proves |
|---|---|---|
| Golden output | `tests/cases/*.ez` + `.out` | a program runs and prints exactly the expected text |
| Compile-time error | `tests/cases/errors/*.ez` + `.err` | invalid source is rejected with the right message |
| Runtime error | `tests/cases/runtime/*.ez` + `.err` | a failing program exits non-zero with the right message |
| Integration | inside `tests/run.sh` | `ez build`, `ARGS`, ezdo, `ez c`, `ez help`, `ez lesson` and `ez version` work |

## A golden-output test

A test is a pair of files. The program:

```ez
-- tests/cases/initials.ez
MAKE initials WITH first TEXT, last TEXT AS TEXT
  GIVE SUBSTR(first, 0, 1) + SUBSTR(last, 0, 1);
END;

SHOW initials("Ada", "Lovelace");
```

The expected output:

```text
AL
```

Create both and run the suite:

```console
$ printf 'AL\n' > tests/cases/initials.out
$ make test
...
140 passed, 0 failed
```

The harness runs every `tests/cases/*.ez` that has a matching `.out`, captures stdout and stderr together, and compares the whole string. It also requires exit status 0.

If the test needs input, add a `.in` file with the same base name. The harness pipes it to stdin:

```ez
-- tests/cases/greet.ez
SET name TO "";
ASK "Name? " INTO name;
SHOW "Hello, " + name + "!";
```

The file `tests/cases/greet.in` contains:

```text
Ada
```

The file `tests/cases/greet.out` contains:

```text
Name? Hello, Ada!
```

The prompt and the result share a line because `ASK` does not add a newline after its prompt.

## A compile-time error test

Error tests live under `tests/cases/errors/`. The `.err` file contains a substring that must appear in the output of `ez check`; the check must also exit non-zero.

```ez
-- tests/cases/errors/scope.ez
WHEN YES THEN
  SET local TO 1;
END;
SHOW local;
```

The file `tests/cases/errors/scope.err` contains:

```text
unknown variable 'local'
```

```console
$ ./ez check tests/cases/errors/scope.ez
tests/cases/errors/scope.ez:4:6: error: unknown variable 'local'
  4 | SHOW local;
    |      ^
```

The harness only needs a distinctive fragment, not the full line. Keep it specific enough that a different error cannot satisfy the test.

## A runtime error test

Runtime tests live under `tests/cases/runtime/`. The harness runs the program, requires a non-zero exit, and looks for the `.err` fragment.

```ez
-- tests/cases/runtime/index.ez
SET xs TO [1, 2];
SHOW xs[5];
```

The file `tests/cases/runtime/index.err` contains:

```text
list index out of range
```

```console
$ ./ez run tests/cases/runtime/index.ez
error: line 2: list index out of range
```

## What else the suite covers

`tests/run.sh` does more than compare golden files:

- builds `tests/cases/hello.ez` into a native binary and runs it
- passes arguments to `ez run` and to a built binary, checking `ARGS`
- drives ezdo through add, list, done, undone, remove, clear, and a bad index
- checks that `ez c` emits `#include "ezrt.h"` and `#line`
- checks `ez version`

That is why the suite catches problems a pure output test would miss: a broken build path, arguments arriving in the wrong order, or a cache regression.

## Running and debugging the suite

Run it from the repository root:

```console
$ make test
```

Point it at another compiler with `EZ`:

```console
$ EZ=/path/to/ez sh tests/run.sh
```

`EZ` defaults to `./ez`. The harness creates `tests/.tmp` and removes it on exit, so file-writing tests have a scratch directory.

When a test fails, the harness prints the expected and actual values:

```text
FAIL: initials (exit 0)
  expected: AL
  got:      LA
```

Run the failing case by hand, then compare it with the `.out` file. For error tests, run `ez check` or `ez run` directly. If the harness itself is suspicious, trace it:

```console
$ sh -x tests/run.sh
```

## Keep tests small and deterministic

- One behaviour per file. A failure should point at one idea.
- Fixed inputs and fixed outputs. No timestamps, random values or absolute paths.
- Use `tests/.tmp/<name>.txt` for file I/O; the directory is recreated on every run.
- Prefer `SHOW` one value per line, so a mismatch is easy to read.
- Add an error test whenever you add a new diagnostic.

## Optional: run under sanitizers

On a toolchain that ships AddressSanitizer and UBSan, build the program and its runtime with both enabled. Use a fresh cache so the runtime object is instrumented too:

```console
$ EZ_CACHE_DIR=/tmp/ez-san CC="cc -fsanitize=address,undefined" \
    ./ez build apps/todo.ez -o /tmp/ezdo-san
$ /tmp/ezdo-san --file /tmp/ezdo-test add "Check for leaks"
```

Then exercise the program. A clean exit with no sanitizer report is a useful extra signal, especially around lists, strings and records. This is a manual check, not part of `make test`.

> **Try it:** add the `initials` test exactly as shown, run `make test`, then change the function to `SUBSTR(last, 0, 1) + SUBSTR(first, 0, 1)` and watch the failure. Restore it and confirm the suite is green again.
