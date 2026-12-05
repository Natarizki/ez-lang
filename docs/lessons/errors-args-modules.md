## Command-line arguments

`ARGS` is a `LIST OF TEXT` containing the arguments after the program name.

```ez
-- greet.ez
WHEN COUNT(ARGS) = 0 THEN
  SHOW "usage: ez run greet.ez <name>";
OTHERWISE
  SHOW "Hello, " + ARGS[0] + "!";
END;
```

```console
$ ./ez run greet.ez Ada
Hello, Ada!
$ ./ez run greet.ez
usage: ez run greet.ez <name>
```

The shell removes quoting before `ez` sees it, so `./ez run app.ez "two words"` arrives as one element. To join several arguments back into a sentence, iterate from an index and concatenate with spaces — that is exactly what ezdo's `join_from` does.

## TRY and CATCH

Runtime errors are recoverable:

```ez
TRY
  SET note TO READ_FILE("missing.txt");
  SHOW note;
CATCH err
  SHOW "could not read: " + err;
END;
```

```console
could not read: line 2: cannot open 'missing.txt': No such file or directory
```

The catch variable is `TEXT` and receives the error message, including the source line. The exact `strerror` wording depends on the operating system.

Things that can be caught include:

- a missing file
- division or modulo by zero
- a list index out of range
- a failed `CAST`
- using a null object

Compile-time errors are not catchable. `TRY` only wraps code that type-checks.

A `TRY` body can contain as many statements as you need. Execution jumps to `CATCH` on the first runtime error.

## Modules with USE

Put shared functions in their own file:

```ez
-- mathx.ez
MAKE square WITH n INTEGER AS INTEGER
  GIVE n * n;
END;
```

Then include it:

```ez
-- main.ez
USE "mathx.ez";

SHOW square(5);       -- 25
```

`USE` is textual inclusion with three useful rules:

- Paths are resolved relative to the file containing the `USE`.
- A file is included only once, even if several files use it.
- A cycle is a compile error, not an infinite loop.

Modules share the same top-level program. There is no namespace or export list.

> **Try it:** build a tiny calculator. Read two numbers and an operator from `ARGS`, use `TRY` around the division, and print either the result or a friendly error.
