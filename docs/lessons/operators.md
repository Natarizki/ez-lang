## Arithmetic

```ez
SHOW 7 + 2;        -- 9
SHOW 7 - 2;        -- 5
SHOW 7 * 2;        -- 14
SHOW 7 / 2;        -- 3.5
SHOW 7 DIV 2;      -- 3
SHOW 7 % 2;        -- 1
SHOW 7 MOD 2;      -- 1
```

Two rules are worth memorising:

- `/` **always** produces a `DECIMAL`, so `8 / 2` is the decimal `4`, not an integer.
- `DIV`, `%` and `MOD` always produce an `INTEGER`. `%` and `MOD` mean the same thing.

Integer division truncates toward zero. Dividing by zero raises a runtime error that can be caught with `TRY` / `CATCH` (lesson 11).

Integer overflow wraps around using two's-complement arithmetic, so it is well defined rather than undefined behaviour.

## Comparisons

```ez
SHOW 5 = 5;        -- YES
SHOW 5 <> 4;       -- YES
SHOW 5 < 6;        -- YES
SHOW 5 <= 5;       -- YES
SHOW 5 > 4;        -- YES
SHOW 5 >= 5;       -- YES
```

Comparisons work across numeric types:

```ez
SHOW 1 = 1.0;      -- YES
```

Text compares lexicographically:

```ez
SHOW "a" < "b";    -- YES
SHOW "Ada" = "Ada"; -- YES
```

Use `=` for equality and `<>` for inequality. There is no `==` or `!=`.

## Logic

```ez
SHOW YES AND NO;   -- NO
SHOW YES OR NO;    -- YES
SHOW NOT NO;       -- YES
```

`AND` and `OR` operate on `YESNO` values. Conditions do not accept numbers as truthy values, so `WHEN 1 THEN` is a compile error.

## Precedence

From loosest to tightest:

1. `OR`
2. `AND`
3. `NOT`
4. comparisons (`= <> < <= > >=`)
5. `+` and `-`
6. `*`, `/`, `DIV`, `%`, `MOD`
7. unary minus and `CAST`

When in doubt, use parentheses:

```ez
SHOW 1 + 2 * 3;        -- 7
SHOW (1 + 2) * 3;      -- 9
SHOW 2 + 3 = 5;        -- YES, compared as (2 + 3) = 5
SHOW NOT 1 = 2;        -- YES, parsed as NOT (1 = 2)
```

## Casting

`CAST` converts between scalar types:

```ez
SHOW CAST "42" AS INTEGER;      -- 42
SHOW CAST 3.9 AS INTEGER;       -- 3   (truncates)
SHOW CAST 5 AS TEXT;            -- 5
SHOW CAST "3.25" AS DECIMAL;    -- 3.25
SHOW CAST "YES" AS YESNO;       -- YES
SHOW CAST 0 AS YESNO;           -- NO
SHOW CAST (2 + 3) AS TEXT;      -- 5
```

`CAST` binds tightly. Arithmetic outside the cast happens after the conversion:

```ez
SHOW CAST 2 AS TEXT + 3;        -- 23, parsed as (CAST 2 AS TEXT) + 3
SHOW CAST (2 + 3) AS TEXT;      -- 5
```

Converting text that is not a number is a runtime error, not a compile error:

```console
$ ./ez run bad.ez
error: line 1: cannot convert text to INTEGER
```

> **Try it:** write a program that sets `minutes` to 137, prints the hours with `DIV`, and prints the leftover minutes with `MOD`.
