## Program shape

```ez
-- comments start with two dashes
SET x TO 10;
SHOW "x is " + x;

MAKE double WITH n INTEGER AS INTEGER
  GIVE n * 2;
END;

SHOW double(x);
```

Statements end with `;`. Keywords are case-insensitive. Names are case-sensitive.

## Types

| Type | Literals |
|---|---|
| `INTEGER` | `42`, `-7` |
| `DECIMAL` | `3.14`, `1.5e3`, `.5` |
| `TEXT` | `"hello"`, `'hello'` |
| `YESNO` | `YES`, `NO`, `TRUE`, `FALSE` |
| `NOTHING` | `NOTHING`, `NULL` |
| user type | `point(3, 4)` |

## Statements

| Statement | Example |
|---|---|
| Set | `SET name TO "Ada";` |
| Set list element | `SET xs[0] TO 9;` |
| Set field | `SET p.x TO 10;` |
| Show | `SHOW "n =", n;` |
| Ask | `ASK "Name? " INTO name;` |
| Decide | `WHEN ok THEN ... OTHERWISE ... END;` |
| Counted loop | `REPEAT 3 TIMES ... END;` |
| Conditional loop | `WHILE n > 0 ... END;` |
| Range loop | `FOR EACH i FROM 1 TO 5 ... END;` |
| List loop | `FOR EACH x IN xs ... END;` |
| Function | `MAKE f WITH a INTEGER AS INTEGER ... END;` |
| Return | `GIVE value;` |
| Call for effect | `DO f(x);` |
| Append | `ADD value TO xs;` |
| Error handling | `TRY ... CATCH err ... END;` |
| Include | `USE "file.ez";` |
| Table | `CREATE TABLE t (a INTEGER);` |
| Insert | `INSERT INTO t VALUES (1);` |
| Query | `SELECT * FROM t WHERE a > 0;` |

## Operators

| Group | Operators |
|---|---|
| Arithmetic | `+ - * /` |
| Integer | `DIV % MOD` |
| Compare | `= <> < <= > >=` |
| Logic | `AND OR NOT` |
| Cast | `CAST value AS TYPE` |
| Text join | `+` |

`/` always returns `DECIMAL`; `DIV`, `%` and `MOD` return `INTEGER`. Parentheses are always allowed.

## Lists and tables

```ez
SET xs TO [3, 1, 2];
ADD 4 TO xs;
SET xs[0] TO 9;
SHOW COUNT(xs);        -- 4
SHOW xs[1];            -- 1

CREATE TABLE people (name TEXT, age INTEGER);
INSERT INTO people VALUES ("Ada", 36);
SELECT name FROM people WHERE age >= 18 ORDER BY name LIMIT 5;
SELECT COUNT(*) FROM people;
```

## Builtins

```text
LEN UPPER LOWER TRIM SUBSTR CONTAINS REPLACE
ABS SQRT POW FLOOR CEIL ROUND MIN MAX
SIN COS TAN ASIN ACOS ATAN ATAN2 PI
RANDOM RANDOM_INT
READ_FILE WRITE_FILE APPEND_FILE WRITE_BYTES
RANGE APPEND   (also: ranges 0..n, 0..=n; len(x) for text or lists)
```

Pilot styles (Python + Rust spellings, same semantics): `//` and `#` comments,
`let mut x = 1;` / `x = 1;`, `print(x);` / `println!(x);`,
`fn f(a: INTEGER) -> INTEGER { RETURN a; }`, `if c { ... } elif d { ... } else { ... }`,
`for x in xs { ... }`, `cond ? a : b`, `a if cond else b`, and
`MATCH x WHEN 1 THEN ... OTHERWISE ... END;` (or braced `match x { 1 => { ... }, _ => { ... } }`).

## Objects

```ez
CREATE TYPE point (x INTEGER, y INTEGER);

MAKE point.move WITH dx INTEGER
  SET SELF.x TO SELF.x + dx;
END;

SET p TO point(3, 4);
DO p.move(2);
SHOW p.x;              -- 5
```

## CLI

| Command | Purpose |
|---|---|
| `ez run file.ez [args]` | Compile, cache, run |
| `ez build file.ez -o out` | Build a native binary |
| `ez check file.ez` | Type-check only |
| `ez c file.ez` | Print generated C |
| `ez lesson [n\|slug]` | List or read lessons offline |
| `ez version` | Version |
| `ez help` | Usage and lesson commands |

## Where next

- [Full README](https://github.com/Natarizki/ez-lang#readme) — every feature in reference form
- [Examples](https://github.com/Natarizki/ez-lang/tree/main/examples) — small programs for each area
- [Benchmarks](https://github.com/Natarizki/ez-lang/tree/main/bench) — six CLBG-derived programs
- [ezdo source](https://github.com/Natarizki/ez-lang/blob/main/apps/todo.ez) — the capstone app
- [Compiler source](https://github.com/Natarizki/ez-lang/tree/main/src) — lexer, parser, checker, codegen

> **Keep going:** the best way to learn a language is to build something slightly too ambitious with it. You now have the whole language.
