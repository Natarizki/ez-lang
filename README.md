# ez-lang

**Energetic Z** — a tiny, SQL-flavored programming language that compiles to C.

ez-lang reads like a sentence, borrows its keywords from SQL, and runs at native speed because every program becomes a C file and then a real binary.

```sql
-- hello.ez
SET name TO "World";
SHOW "Hello, " + name + "!";
```

```console
$ make
$ ./ez run examples/hello.ez
Hello, World!
```

This is **milestone 7**: the compiler, expressions, input/output, blocks, loops, functions, recursion, lists, tables and SQL-style queries, builtins, file I/O, command-line arguments, modules, `TRY` / `CATCH`, and user-defined records with methods — all on the full transpile-to-C toolchain. It ships with a benchmark suite adapted from the Computer Language Benchmarks Game, compiler errors that suggest the name you probably meant, a complete task-manager CLI written in ez-lang itself, a signed Termux package repository, and an eighteen-lesson course embedded in the `ez` binary.

---

## Install

### Termux (pkg / apt)

Termux users can install the compiler from the project's signed APT repository:

```console
$ curl -fsSL https://natarizki.github.io/ez-lang/apt/ez-lang.gpg -o $PREFIX/etc/apt/trusted.gpg.d/ez-lang.gpg
$ echo "deb https://natarizki.github.io/ez-lang/apt stable main" > $PREFIX/etc/apt/sources.list.d/ez-lang.list
$ pkg update
$ pkg install ez-lang
$ ez version
ez 0.9.0 - Energetic Z
```

The public key is installed in apt's trusted keyring, and apt verifies the repository's signed `InRelease` metadata on every update. The hosted package is built for Termux `aarch64`. Installing it pulls in `clang` (or uses an existing `gcc`) because `ez` needs a C compiler at runtime. Examples are installed in `$PREFIX/share/ez-lang/examples`, manual pages in `$PREFIX/share/man` (`man ez`, `man ez-lesson`), and the full GPLv3 text in `$PREFIX/share/doc/ez-lang/LICENSE`.

### Build from source

ez-lang is written in C11 and has no dependencies beyond a C compiler and `make`.

```console
$ make
$ ./ez version
ez 0.9.0 - Energetic Z
```

The `ez` binary embeds its runtime, so it is the only file you need to keep. To install it for the current prefix:

```console
$ make install PREFIX=$PREFIX
```

`make install` also copies the examples to `$PREFIX/share/ez-lang/examples`.

## Commands

| Command | What it does |
|---|---|
| `ez run file.ez [args...]` | Compile to a cached native binary and run it |
| `ez build file.ez [-o out]` | Compile to a standalone binary |
| `ez c file.ez` | Print the generated C source |
| `ez check file.ez` | Parse and type-check without compiling |
| `ez lesson [number\|slug]` | List the course or read a lesson offline |
| `ez version` | Print the version |
| `ez help` | Show usage, examples and the lesson commands |

`ez run` caches compiled programs in `~/.cache/ez` (or `$XDG_CACHE_HOME/ez`). The cache key includes the source, the runtime and the compiler build, so editing a program recompiles it automatically.

The C compiler is taken from `$CC` (default: `cc`).

---

## Other languages' styles (pilot: Python + Rust)

ez-lang's core stays SQL-flavored, but two familiar styles compile to the same
programs — added two languages at a time, starting with the Python + Rust pilot:

| Style | ez spelling |
|---|---|
| Comments | `--`, `//`, `#` to end of line; `/* ... */` |
| Assign | `SET x TO 1;` · `let mut x = 1;` · `x = 1;` · `x := 1;` |
| Print | `SHOW x;` · `print(x);` · `println!(x);` |
| Functions | `MAKE f WITH a INTEGER AS INTEGER ... END;` · `fn f(a: INTEGER) -> INTEGER { RETURN a; }` · `def f(a: INTEGER) -> INTEGER: ... END;` |
| Conditionals | `WHEN c THEN ... OTHERWISE ... END;` · `if c { ... } else { ... }` · `if c: ... END;` (plus `elif`) |
| Loops | `FOR EACH x IN xs ... END;` · `for x in xs { ... }` · `for i in 0..n { ... }` |
| Ranges | `0..n`, `0..=n`, `range(n)`, `range(a, b)` (list of `INTEGER`) |
| Conditional expr | `cond ? a : b` · `a if cond else b` (same line) |
| Pattern match | `MATCH x WHEN 1 THEN ... OTHERWISE ... END;` · `match x { 1 => { ... }, _ => { ... } }` |
| Lists | `len(xs)`, `APPEND(xs, v)` alongside `COUNT` / `ADD v TO xs` |

```ez
fn plus(a: INTEGER, b: INTEGER) -> INTEGER {
  RETURN a + b;
}

let mut total = 0;
for i in 0..=3 {
  total = total + i;
}
if total = 6 {
  println!(plus(total, 1));
}
```

ez keywords stay reserved in every style (`add` is `ADD`, for example), and
blocks still end with `END;` unless you use braces. More language pairs follow
only after the current pair stays stable. See `tests/cases/pilot.ez`.

---

## Tutorial

New to the language? The **[eighteen-lesson tutorial](https://natarizki.github.io/ez-lang/)** walks from `SET` and `SHOW` through lists, tables, files, objects, debugging, performance, testing, the `ezdo` CLI, and a software 3D renderer.

The same lessons are compiled into the binary, so you can learn without a browser:

```console
$ ez lesson
$ ez lesson 1
$ ez lesson software-3d
$ man ez-lesson
$ man ez-lesson-welcome
```

![A spinning colored cube rendered by ez-lang](docs/assets/software3d.gif)

The site is plain HTML, CSS and JavaScript. Its source lives in [`docs/`](docs/) and is published with GitHub Pages. Preview it locally with:

```console
$ python3 -m http.server -d docs
# open http://localhost:8000
```

---

## The language

Keywords are case-insensitive, so `SET`, `set` and `Set` all work. Names are case-sensitive. Statements end with `;`. Comments start with `--` or live between `/*` and `*/`.

### Values

| Type | Examples | Notes |
|---|---|---|
| `INTEGER` | `42`, `-7`, `1000` | 64-bit signed |
| `DECIMAL` | `3.14`, `1.5e3`, `.5` | C `double` |
| `TEXT` | `"hello"`, `'hello'` | immutable, escapes: `\n \t \r \\ \" \' \0` |
| `YESNO` | `YES`, `NO`, `TRUE`, `FALSE` | boolean |
| `NOTHING` | `NOTHING`, `NULL` | null / absence |
| user type | `point(3, 4)` | a record declared with `CREATE TYPE` |

`SHOW` prints values separated by spaces and ends with a newline:

```sql
SHOW "one", 2, YES;
-- one 2 YES
```

### Variables

```sql
SET name TO "Ada";
SET age TO 36;
SET price TO 19.99;
SET ready TO YES;
SET nothing TO NOTHING;
```

A variable gets its type from its first assignment. Assigning a `DECIMAL` to an `INTEGER` variable widens it to `DECIMAL`; assigning an incompatible type is a compile error.

```sql
SET x TO 1;      -- INTEGER
SET x TO 2.5;    -- now DECIMAL
SHOW x;          -- 2.5
```

Using a variable before it is set is also a compile error. Variables are zero-initialized in the generated C, but the checker still asks you to set them first.

### Input

```sql
SET name TO "";
ASK "What is your name? " INTO name;
SHOW "Hello, " + name + "!";
```

The target's type decides how the input is read. Set it first to choose:

```sql
SET age TO 0;                 -- INTEGER
ASK "How old are you? " INTO age;

SET price TO 0.0;             -- DECIMAL
ASK "Price? " INTO price;

SET ok TO NO;                 -- YESNO
ASK "Continue? " INTO ok;

SET name TO "";               -- TEXT
ASK "Name? " INTO name;
```

A variable that is only ever used with `ASK` reads as `TEXT`.

### Operators

```sql
SHOW 7 + 2;        -- 9
SHOW 7 - 2;        -- 5
SHOW 7 * 2;        -- 14
SHOW 7 / 2;        -- 3.5   (/ always gives DECIMAL)
SHOW 7 DIV 2;      -- 3     (integer division)
SHOW 7 % 2;        -- 1     (remainder, same as MOD)
SHOW 7 MOD 2;      -- 1

SHOW 5 = 5;        -- YES
SHOW 5 <> 4;       -- YES
SHOW 5 < 6;        -- YES
SHOW 5 <= 5;       -- YES
SHOW 5 > 4;        -- YES
SHOW 5 >= 5;       -- YES

SHOW YES AND NO;   -- NO
SHOW YES OR NO;    -- YES
SHOW NOT NO;       -- YES
```

Text joins with `+`:

```sql
SET n TO 3;
SHOW "I have " + n + " apples.";
-- I have 3 apples.
```

Numeric rules:

- `INTEGER` with `INTEGER` stays `INTEGER` for `+ - *`.
- Any `DECIMAL` operand makes the result `DECIMAL`.
- `/` always produces `DECIMAL`.
- `DIV`, `%` and `MOD` always produce `INTEGER`.
- Comparisons work across numeric types.
- Text compares lexicographically.
- `YESNO` supports `=` and `<>`; use `AND`, `OR`, `NOT` for logic.
- Integer overflow wraps around (two's complement), so it is well defined.

### Casting

```sql
SHOW CAST "42" AS INTEGER;    -- 42
SHOW CAST 3.9 AS INTEGER;     -- 3  (truncates)
SHOW CAST 5 AS TEXT;          -- 5
SHOW CAST "3.25" AS DECIMAL;  -- 3.25
SHOW CAST "YES" AS YESNO;     -- YES
SHOW CAST 0 AS YESNO;         -- NO
```

`CAST` binds tightly. To cast a whole expression, use parentheses:

```sql
SHOW CAST (2 + 3) AS TEXT;    -- 5
```

Converting text that is not a number is a runtime error with the source line:

```console
$ ./ez run bad.ez
error: line 1: cannot convert text to INTEGER
```

---

## Compiler errors

Compile-time errors show the file, line and column, then the offending line with a caret:

```console
$ ./ez check typo.ez
typo.ez:2:6: error: unknown variable 'totl' (did you mean 'total'?)
  2 | SHOW totl;
    |      ^
```

When a name is close to something that exists, the checker suggests it. This works for variables, functions, object fields, methods, types, tables and table columns. The same caret view is used for type mismatches, arity errors, use-before-set and the rest of the checker's diagnostics.

---

## Lists

A list is written with square brackets:

```sql
SET xs TO [3, 1, 2];
SHOW COUNT(xs);               -- 3
SHOW xs[0];                   -- 3   (indexing starts at 0)
SHOW xs[COUNT(xs) - 1];       -- 2
```

`ADD value TO list;` appends, `COUNT(list)` returns the length, and `list[i]` reads an element. An index outside `0 .. COUNT(list) - 1` is a runtime error.

`SET list[i] TO value;` replaces an element in place. The value must match the list's element type:

```sql
SET xs TO [3, 1, 2];
SET xs[1] TO 40;
SHOW xs;                      -- [3, 40, 2]

ADD 4 TO xs;
SHOW xs;                      -- [3, 40, 2, 4]

FOR EACH x IN xs
  SHOW x;
END;
```

Assigning outside the existing range is a runtime error; `ADD` is how a list grows.

A list has one element type. Numeric lists may mix `INTEGER` and `DECIMAL`, which makes a `LIST OF DECIMAL`. An empty `[]` takes its type from the first `ADD`:

```sql
SET names TO [];
ADD "Ada" TO names;
ADD "Bob" TO names;
SHOW names;                   -- [Ada, Bob]
```

Lists can be parameters and return values using `LIST OF <type>`:

```sql
MAKE total WITH nums LIST OF INTEGER AS INTEGER
  SET sum TO 0;
  FOR EACH n IN nums
    SET sum TO sum + n;
  END;
  GIVE sum;
END;

SHOW total([10, 20, 30]);     -- 60
```

Nested lists are not supported in this milestone, and `ASK` cannot read into a list.

## Tables and queries

Tables are declared at the top level:

```sql
CREATE TABLE people (name TEXT, age INTEGER, city TEXT);
INSERT INTO people VALUES ("Ada", 36, "London");
INSERT INTO people VALUES ("Bob", 25, "Paris");
INSERT INTO people VALUES ("Cara", 41, "London");
```

`SELECT` reads rows. It prints a header, then one line per row, with columns joined by ` | `:

```sql
SELECT * FROM people;
-- name | age | city
-- Ada | 36 | London
-- Bob | 25 | Paris
-- Cara | 41 | London

SELECT name, age FROM people WHERE age >= 25;
SELECT name FROM people ORDER BY name;
SELECT name, age FROM people ORDER BY age DESC LIMIT 2;
SELECT COUNT(*) FROM people;                 -- 4
SELECT COUNT(*) FROM people WHERE age > 30;  -- 2
```

- `WHERE` filters rows and must be `YESNO`.
- `ORDER BY column [ASC|DESC]` sorts; `ASC` is the default.
- `LIMIT n` keeps the first `n` rows after filtering and sorting.
- `COUNT(*)` prints a single number.
- Column names take precedence over variables inside `WHERE`.
- Tables are global, and `CREATE TABLE` may appear anywhere at the top level.
- `INSERT` checks the number and types of its values.

## Builtins

A small set of built-in functions covers text and math. Names are case-insensitive, and a user function with the same name takes precedence.

| Call | Result |
|---|---|
| `LEN(s)` | byte length of `s` (`INTEGER`) |
| `UPPER(s)`, `LOWER(s)` | case conversion |
| `TRIM(s)` | strip leading and trailing whitespace |
| `SUBSTR(s, start, len)` | substring; `start` is 0-based and clamped |
| `CONTAINS(s, needle)` | `YESNO` |
| `REPLACE(s, old, new)` | replace every occurrence; an empty `old` returns `s` |
| `ABS(n)` | absolute value, keeping the numeric type |
| `SQRT(n)`, `POW(a, b)` | `DECIMAL` |
| `FLOOR(n)`, `CEIL(n)`, `ROUND(n)` | `INTEGER` |
| `MIN(a, b)`, `MAX(a, b)` | smaller/larger; `INTEGER` if both are, else `DECIMAL` |
| `SIN(n)`, `COS(n)`, `TAN(n)` | trigonometry in radians (`DECIMAL`) |
| `ASIN(n)`, `ACOS(n)`, `ATAN(n)` | inverse trigonometry (`DECIMAL`) |
| `ATAN2(y, x)` | angle of the vector `(x, y)`, full circle |
| `PI()` | `3.14159265358979...` |
| `RANDOM()` | uniform `DECIMAL` in `[0, 1)` |
| `RANDOM_INT(n)` | uniform `INTEGER` in `[0, n)` |

```sql
SHOW UPPER(TRIM("  hi  "));   -- HI
SHOW SUBSTR("abcdef", 1, 3);  -- bcd
SHOW ROUND(2.5);              -- 3
SHOW ROUND(SIN(PI() / 2));    -- 1
SHOW ROUND(COS(PI()));        -- -1
```

## Files

```sql
DO WRITE_FILE("note.txt", "first line\n");
DO APPEND_FILE("note.txt", "second line\n");
SET note TO READ_FILE("note.txt");
SHOW note;
```

- `READ_FILE(path)` returns the whole file as `TEXT`.
- `WRITE_FILE(path, text)` replaces the file; `APPEND_FILE(path, text)` appends.
- `WRITE_BYTES(path, header, bytes)` writes a binary file: the `header` text followed by `bytes`, a `LIST OF INTEGER` where only the low 8 bits of each value are written.
- All writers return `NOTHING`, so call them with `DO`.
- A file that cannot be opened raises a runtime error that `TRY` can catch.

## Command-line arguments

`ARGS` is a `LIST OF TEXT` holding the arguments after the program name:

```console
$ ./ez run examples/args.ez one two
arguments: 2
  one
  two
```

```sql
FOR EACH a IN ARGS
  SHOW a;
END;
```

`ez run file.ez a b` forwards `a` and `b`; a binary built with `ez build` receives them directly.

## Modules with USE

`USE "file.ez";` splices another source file into the program at that point. It must appear at the top level.

```sql
-- greetlib.ez
MAKE greet WITH name TEXT
  SHOW "Hello, " + name + "!";
END;
```

```sql
-- use.ez
USE "greetlib.ez";
DO greet("World");
```

- Relative paths are resolved from the file containing the `USE`.
- A file is included at most once, even if several files `USE` it.
- A circular `USE` is a compile error.
- Functions and tables from the included file are visible to the rest of the program.

## Errors with TRY and CATCH

```sql
TRY
  SHOW 10 DIV 0;
CATCH err
  SHOW "caught: " + err;
END;
```

```
caught: line 2: division by zero
```

- The `TRY` block runs normally until a runtime error occurs.
- On an error, control jumps to the `CATCH` block and `err` is a `TEXT` message such as `line 2: division by zero`.
- `TRY` blocks may be nested and may appear inside functions.
- A `GIVE` inside a `TRY` still returns from the function.
- An error raised inside a `CATCH` block is not caught by the same `TRY`; it propagates outward or ends the program.
- An uncaught error keeps the usual form: `error: line 2: division by zero`.

---

## Blocks and decisions

```sql
WHEN condition THEN
  -- statements
OTHERWISE
  -- statements
END;
```

The condition must be `YESNO`. `OTHERWISE` is optional. Nest a `WHEN` inside `OTHERWISE` for an else-if chain:

```sql
WHEN score >= 90 THEN
  SHOW "A";
OTHERWISE
  WHEN score >= 80 THEN
    SHOW "B";
  OTHERWISE
    SHOW "C";
  END;
END;
```

## Loops

`REPEAT` runs a block a fixed number of times:

```sql
REPEAT 3 TIMES
  SHOW "again";
END;
```

`WHILE` repeats while a `YESNO` condition is true:

```sql
SET n TO 0;
WHILE n < 3
  SHOW n;
  SET n TO n + 1;
END;
```

`FOR EACH` counts inclusively over a numeric range:

```sql
SET total TO 0;
FOR EACH i FROM 1 TO 5
  SET total TO total + i;
END;
SHOW total;      -- 15
```

- The loop variable is an `INTEGER` and is scoped to the loop.
- `FROM` is inclusive and `TO` is inclusive.
- If `FROM` is greater than `TO`, the loop runs zero times.
- Decimal bounds are converted to whole numbers.
- The end bound is evaluated once, before the loop starts.

## Functions

```sql
MAKE add WITH a INTEGER, b INTEGER AS INTEGER
  GIVE a + b;
END;

SHOW add(2, 3);      -- 5
```

- `MAKE name WITH ... AS ...` defines a function.
- `WITH` lists the parameters; each parameter may have a type.
- `AS` gives the return type.
- `GIVE` returns a value.
- Call a function with `name(arguments)`.
- Functions may be defined after they are used.
- Functions may call themselves and each other.

Annotations are optional. When they are left out, ez-lang infers them:

```sql
MAKE twice WITH x
  GIVE x * 2;
END;

SHOW twice(21);      -- 42
```

Here `x` becomes `INTEGER` because the call passes `21`, and the return type becomes `INTEGER` because `GIVE` returns `x * 2`. Add annotations when the type cannot be inferred, when a recursive function has no non-recursive `GIVE`, or simply when you want the signature to be obvious:

```sql
MAKE fact WITH n INTEGER AS INTEGER
  WHEN n <= 1 THEN
    GIVE 1;
  OTHERWISE
    GIVE n * fact(n - 1);
  END;
END;
```

A function with no `GIVE` returns `NOTHING`:

```sql
MAKE greet WITH name TEXT
  SHOW "Hello, " + name;
END;

DO greet("Ada");
```

`DO` evaluates an expression and discards the result. It is the natural way to call a function that does not return a useful value. `SHOW greet("Ada");` also works and prints `NOTHING` after the function runs.

Functions see their parameters and local variables only. Top-level variables are not visible inside a function; pass them as arguments instead.

### Scope

Each `WHEN` branch and each loop body is its own block. `SET` finds an existing variable in an enclosing scope and assigns to it; if the name is new, it creates a variable in the current block.

```sql
SET total TO 0;
FOR EACH i FROM 1 TO 3
  SET total TO total + i;    -- assigns the outer total
END;
SHOW total;                  -- 6
```

A variable first created inside a block does not exist after the block ends:

```sql
WHEN YES THEN
  SET local TO 1;
END;
SHOW local;                  -- compile error: unknown variable 'local'
```

---

## Objects with CREATE TYPE

A type is a record: a fixed set of named, scalar fields. Create one with `CREATE TYPE`, then construct a value by calling the type name.

```sql
CREATE TYPE point (x INTEGER, y INTEGER);

SET p TO point(3, 4);
SHOW p;             -- point { x = 3, y = 4 }
SHOW p.x;           -- 3
SET p.x TO 10;      -- assign a field
```

Fields may be `INTEGER`, `DECIMAL`, `TEXT` or `YESNO`. Lists, tables and other objects cannot be fields.

### Methods

A method is a function attached to a type. Define one with `MAKE type.method`; inside the body, `SELF` is the receiver.

```sql
MAKE point.move WITH dx INTEGER, dy INTEGER
  SET SELF.x TO SELF.x + dx;
  SET SELF.y TO SELF.y + dy;
END;

MAKE point.length AS DECIMAL
  GIVE SQRT(SELF.x * SELF.x + SELF.y * SELF.y);
END;

DO p.move(1, 2);
SHOW p;             -- point { x = 4, y = 6 }
SHOW p.length();    -- 7.21110255092798
```

- Call a method with `value.method(arguments)`.
- Methods may read and write `SELF`'s fields and call other methods.
- Parameters and return types may be object types, for example `MAKE point.shifted WITH dx INTEGER AS point`.
- Methods are not free functions: `move` is only reachable through a value of type `point`.
- Ordinary functions may also take and return objects.

### Reference semantics

Objects are references. Assigning one to another variable, passing it to a function, or returning it does not copy the fields; both names refer to the same object.

```sql
SET q TO p;
SET q.x TO 99;
SHOW p.x;           -- 99
```

Write a method that constructs and returns a new object when you want a copy (see `examples/objects.ez`).

### Limits

- No inheritance and no dynamic dispatch.
- No equality or ordering on objects; compare fields instead.
- Objects cannot be cast, used in arithmetic, stored in lists or tables, or joined to text.
- A function declared to return an object but reaching no `GIVE` returns a null object; using it raises the catchable runtime error `null object`.

---

## Examples

| File | Shows |
|---|---|
| `examples/hello.ez` | text and variables |
| `examples/math.ez` | numbers, casts and comparisons |
| `examples/ask.ez` | reading input |
| `examples/temperature.ez` | Celsius to Fahrenheit |
| `examples/fizzbuzz.ez` | loops and nested `WHEN` |
| `examples/factorial.ez` | recursion |
| `examples/tables.ez` | nested `FOR EACH` loops |
| `examples/list.ez` | lists, `ADD`, `COUNT` and `FOR EACH ... IN` |
| `examples/primes.ez` | list element assignment with a sieve |
| `examples/query.ez` | tables and `SELECT` queries |
| `examples/builtins.ez` | string and math builtins |
| `examples/files.ez` | reading and writing files (creates `ez_note.txt`) |
| `examples/args.ez` | command-line arguments |
| `examples/trycatch.ez` | `TRY` / `CATCH` and runtime errors |
| `examples/use.ez` | importing a module with `USE` (uses `greetlib.ez`) |
| `examples/objects.ez` | records, fields, methods and `SELF` |
| `examples/software3d.ez` | a dependency-free 3D software renderer (writes PPM frames) |

```console
$ printf '6\n' | ./ez run examples/factorial.ez
n? 6! = 720
```

---

## Apps

`apps/` holds complete command-line programs written in ez-lang. **ezdo** is a small task manager built with `ARGS`, lists, `TRY` / `CATCH`, file I/O and text builtins:

```console
$ ./ez run apps/todo.ez add Buy milk
added: Buy milk
$ ./ez run apps/todo.ez add Ship the release
added: Ship the release
$ ./ez run apps/todo.ez list
  1. [ ] Buy milk
  2. [ ] Ship the release
$ ./ez run apps/todo.ez done 2
done: Ship the release
$ ./ez run apps/todo.ez list open
  1. [ ] Buy milk
```

It supports `add`, `list [all|open|done]`, `done`, `undone`, `remove`, `clear` and `help`; use `--file PATH` before the command to choose the task file (default `.ezdo`). Build it as a standalone binary with `./ez build apps/todo.ez -o ezdo`. See [`apps/README.md`](apps/README.md) for details.

---

## Benchmarks

`bench/` contains six programs adapted from the [Computer Language Benchmarks Game](https://benchmarksgame-team.pages.debian.net/benchmarksgame/) and the [hanabi1224 benchmark suite](https://github.com/hanabi1224/Programming-Language-Benchmarks). They exercise recursion, floating-point records and methods, boxed numeric lists, permutation generation, sieving and backtracking.

| Program | Stresses | Default input | Reference output |
|---|---|---|---|
| `fib.ez` | deep recursion | `fib(35)` called 3 times | `27682395` |
| `nbody.ez` | `DECIMAL` records + methods | 10,000 steps | `-0.169075164`, `-0.169016441` |
| `spectral-norm.ez` | numeric lists, nested loops | `n = 200` | `1.274223601` |
| `fannkuch-redux.ez` | integer lists, permutations | `n = 10` | `73196`, `Pfannkuchen(10) = 38` |
| `nsieve.ez` | sieve over boxed booleans | 3 sizes from 320000 | `27608`, `14683`, `7837` |
| `nqueens.ez` | backtracking over lists | `n = 11` | `2680` |

Every program accepts its size as an optional argument, so you can scale it:

```console
$ ./ez run bench/fannkuch-redux.ez 9
```

Run the whole suite with:

```console
$ make bench
benchmark              best   runs   result
---------------- ---------- ------   ------
fannkuch-redux       2663 ms      3   ok
fib                   349 ms      3   ok
nbody                  29 ms      3   ok
nqueens               247 ms      3   ok
nsieve                 87 ms      3   ok
spectral-norm          43 ms      3   ok

6 benchmarks, all outputs verified
```

`bench/run.sh` builds each program with `ez build` first, so compilation is excluded from the timing, then runs it `BENCH_RUNS` times (default 3) and reports the fastest run. Outputs are checked on every run: `nbody` and `spectral-norm` numerically to `1e-6`, everything else byte-for-byte. Use `BENCH_RUNS=5 ./bench/run.sh` for more samples and `BENCH_ONLY=fib,nbody ./bench/run.sh` for a subset. Timings depend on the machine and C compiler.

The programs stay close to the reference algorithms. `fannkuch-redux` uses the incremental permutation generator from the Swift entry, with `2 * i < k` in place of a shift; `nbody` models each planet as a `CREATE TYPE` record and gravity as methods; `spectral-norm` evaluates `A(i, j)` on demand instead of storing the matrix. These are honest end-to-end measurements of ez-lang code compiled to C, not hand-tuned C microkernels.

---

## How it works

```
hello.ez ──lexer──▶ tokens ──parser──▶ AST ──type check──▶ C ──cc -O2──▶ native binary
```

- The compiler is a hand-written lexer, recursive-descent parser and small type checker.
- The checker uses scopes and a lenient fixpoint pass to infer variable, parameter and return types, then a strict pass for use-before-set and type errors.
- Diagnostics carry the file, line, column, source line and caret; unknown names are matched against nearby declarations with an edit-distance search and reported as `did you mean ...?`.
- Generated C is readable and keeps `#line` directives, so C compiler and runtime errors point at your `.ez` line.
- Scalar variables become plain C `int64_t`, `double`, `bool` or `EzStr *`; there is no interpreter loop and no boxing on the fast path.
- Lists and tables use small growable runtime containers of boxed values; indexed reads and writes become `ez_list_get` / `ez_list_set`, and `SELECT` is compiled to a plain loop with an optional stable merge sort over row indices.
- `USE` is expanded before checking, with include-once and cycle detection; every AST node remembers its source file so errors and `#line` directives point at the right file.
- `TRY` / `CATCH` uses `setjmp` / `longjmp` with a small frame stack; locals that live across a `TRY` are marked `volatile` so the jump is well defined.
- Objects become small C structs with a reference count; `void *` is the runtime object type, field access is a typed struct dereference, and each type gets a constructor, a retain/release pair, and a `SHOW` helper.
- Functions become C functions with forward declarations, so recursion works naturally.
- Memory follows V's autofree idea: heap values are reference-counted, parameters are borrowed (retained for the call), and generated code releases owned strings, lists, and objects when their lexical scope ends, when a variable is reassigned, and before `GIVE` returns. String literals and `ARGS` are permanent roots.
- The runtime (`ezrt.h` / `ezrt.c`) is embedded in the `ez` binary and written to the cache on first use.

Try `./ez c examples/fizzbuzz.ez` to see the generated C.

## Project layout

```
ez-lang/
├── Makefile
├── src/
│   ├── main.c      CLI, cache, compile pipeline
│   ├── util.c      buffers, errors, files, paths
│   ├── lexer.c     tokens
│   ├── parser.c    AST
│   ├── check.c     scopes, type inference and checking
│   └── codegen.c   C emitter
├── runtime/
│   ├── ezrt.h      value types and helpers
│   └── ezrt.c      refcounted strings/lists, conversions, I/O
├── tools/embed.c          embeds the runtime into the compiler
├── tools/embed_lessons.c  embeds the lessons for `ez lesson`
├── tools/lessons_to_man.c converts the lessons into man(7) pages
├── man/ez.1               top-level ez(1) manual page
├── examples/       hello, math, ask, temperature, fizzbuzz, factorial, tables, list, primes, query, builtins, files, args, trycatch, use, objects, software3d
├── apps/           complete programs written in ez-lang (ezdo task manager)
├── docs/           static tutorial site published with GitHub Pages
├── bench/          CLBG-derived benchmark programs, expected outputs and run.sh
├── tests/          golden tests, compile-error tests, runtime-error tests
└── README.md
```

## Tests

```console
$ make test
141 passed, 0 failed
```

The suite covers arithmetic, decimals, text, casts, booleans, input, precedence, `WHEN`, all three loops, functions, recursion, scoping, lists and list element assignment, tables, `SELECT` queries, builtins, trigonometry, random numbers, file and binary I/O, `ARGS`, `USE`, `TRY` / `CATCH`, records and methods, autofree aliasing, compile errors, runtime errors, did-you-mean hints, the `ezdo` app, `ez build`, `ez c`, `ez help`, `ez lesson`, and generated man pages. `make bench` separately verifies the benchmark checksums.

## Roadmap

- **M1** — compiler, expressions, I/O, control flow *(done)*
- **M2** — functions, recursion, scoping *(done)*
- **M3** — lists, tables, `SELECT ... FROM ... WHERE ... ORDER BY ... LIMIT` *(done)*
- **M4** — string/math builtins, file I/O, `ARGS`, `USE`, `TRY` / `CATCH` *(done)*
- **M5** — records and methods with `CREATE TYPE` and `SELF` *(done)*
- **M6** — CLBG-derived benchmarks, did-you-mean errors, list element assignment, more examples and documentation *(done)*
- **M7** — signed Termux/APT packaging, GPLv3 license, and offline `ez lesson` / `ez help` *(done)*
- **M8** — V-style scope-based autofree replacing the bump arena *(done)*

The syntax stays the same as the language grows; the engine stays a transpiler to C.

---

## License

ez-lang is free software licensed under the **GNU General Public License, version 3 only** (`GPL-3.0-only`). See [`LICENSE`](LICENSE) for the full text.

You may redistribute and/or modify it under the terms of the GPLv3. It comes with no warranty, to the extent permitted by law.
