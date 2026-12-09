## Two places to fail

A program can fail before it runs, or while it runs.

- **Compile time.** The parser or the checker rejects the source. `ez check` reports it, and `ez run` never reaches the C compiler.
- **Runtime.** The compiled program hits something it cannot do, such as an index past the end of a list. The runtime prints an error and exits with status 1.

Compile-time errors are cheaper to fix, so make the checker your first move:

```console
$ ./ez check file.ez
```

## Anatomy of a compile error

Save this as `broken.ez`:

```ez
SET name TO "Ada"
SHOW name;
```

Check it:

```console
$ ./ez check broken.ez
broken.ez:2:1: error: expected ';' but found SHOW
  2 | SHOW name;
    | ^
```

Four pieces matter:

| Piece | Meaning |
|---|---|
| `broken.ez:2:1` | file, line and column |
| `expected ';'` | what the parser wanted |
| `but found SHOW` | what it got instead |
| the source line and `^` | exactly where to look |

Statements end in `;`. When the parser sees a statement keyword where it expected a semicolon, this is the message you get.

Fix the file and the checker confirms it is valid:

```console
$ ./ez check hello.ez
ok: hello.ez
```

That command parses and type-checks only. It does not run the program and does not call the C compiler. `ez run` performs the same check before compiling, so a type error is reported by `ez`, not by `cc`.

## The checker suggests names

When a name is almost right, the message includes a suggestion. For a variable:

```ez
SET total TO 1;
SHOW totl;
```

```console
$ ./ez check suggest.ez
suggest.ez:2:6: error: unknown variable 'totl' (did you mean 'total'?)
  2 | SHOW totl;
    |      ^
```

For a function:

```ez
MAKE greet WITH name TEXT
  SHOW "Hello, " + name;
END;
DO gret("Ada");
```

```console
fn.ez:4:4: error: unknown function 'gret' (did you mean 'greet'?)
  4 | DO gret("Ada");
    |    ^
```

For a field:

```ez
CREATE TYPE point (x INTEGER, y INTEGER);
SET p TO point(1, 2);
SHOW p.xx;
```

```console
field.ez:3:7: error: type 'point' has no field named 'xx' (did you mean 'x'?)
  3 | SHOW p.xx;
    |       ^
```

Tables get the same treatment: a misspelled column in a `SELECT` comes back with the column you probably meant.

## Errors worth recognising

| Message | Usually means |
|---|---|
| `expected ';' but found ...` | a missing semicolon before that statement |
| `unknown variable 'x'` | a typo, or the variable is out of scope |
| `variable 'x' is used as INTEGER and as TEXT` | one name was given two incompatible types |
| `WHEN needs a YESNO condition, not INTEGER` | numbers are not truthy in this language |
| `unknown function 'f'` | a typo, or the function was never declared |
| `type 'point' has no field named 'y'` | a misspelled field on a record |

Two scope rules catch people early. First, every branch and loop body is its own block:

```ez
WHEN YES THEN
  SET local TO 1;
END;
SHOW local;
```

```console
scopebad.ez:4:6: error: unknown variable 'local'
  4 | SHOW local;
    |      ^
```

Create `local` before the `WHEN` if it should survive the branch. Second, functions cannot see top-level variables:

```ez
SET tax TO 0.2;

MAKE total WITH price DECIMAL AS DECIMAL
  GIVE price + price * tax;
END;
```

The checker reports `unknown variable 'tax'` inside the function. Pass `tax` as a parameter instead.

## Runtime errors

The runtime has no file and column information, so its messages use the line number recorded by the generated C:

```ez
SET xs TO [1, 2];
SHOW xs[5];
```

```console
$ ./ez run index.ez
error: line 2: list index out of range
```

Other common runtime errors:

- `division by zero` from `/`, `DIV`, `%` or `MOD`
- `cannot convert text to INTEGER` from a failed `CAST`
- `cannot open 'missing.txt': No such file or directory`
- `null object` when a method is called on a missing object

Wrap risky work in `TRY` / `CATCH` to keep control:

```ez
SET xs TO [1, 2];
TRY
  SHOW xs[5];
CATCH err
  SHOW "caught: " + err;
END;
```

```console
caught: line 3: list index out of range
```

The catch variable is `TEXT` and includes the line number. Compile-time errors cannot be caught, because the program never runs.

## A debugging checklist

When something is wrong, work in this order:

1. Run `ez check file.ez`. Fix every compile error first.
2. Cut the program down until the failure disappears, then add pieces back.
3. `SHOW` the values just before the failing line.
4. Wrap the risky call in `TRY` / `CATCH` and print `err`.
5. If `cc` complains, inspect the generated C with `ez c file.ez`.

`SHOW` writes to standard output and `ez run` passes it straight through, so a few temporary `SHOW` lines are often faster than a debugger.

## When the C compiler complains

`ez run` and `ez build` call `$CC` on the generated C. If that step fails, `ez` prints `error: C compilation failed` after the compiler's own diagnostics.

The generated file carries `#line` directives, so those diagnostics point back at your `.ez` source instead of the cached C file. That is why a C error can name `hello.ez:3` even though `cc` never saw `hello.ez`.

```console
$ ./ez c hello.ez | head -3
/* Generated by ez-lang 0.7.0. Do not edit. */
#include "ezrt.h"

```

If a diagnostic points at the generated C rather than your source, you have found a compiler bug. Keep the `.ez` file and the output of `ez c`; together they are a complete reproduction.

> **Try it:** break one of your earlier programs on purpose. Remove a semicolon, misspell a variable, use a number in a `WHEN`, and index a list past its end. Fix each error in turn, using the message rather than guessing.
