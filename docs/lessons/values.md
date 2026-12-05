## Five kinds of value

Energetic Z has a deliberately small set of scalar types:

| Type | Examples | Stored as |
|---|---|---|
| `INTEGER` | `42`, `-7`, `1000` | 64-bit signed integer |
| `DECIMAL` | `3.14`, `1.5e3`, `.5` | C `double` |
| `TEXT` | `"hello"`, `'hello'` | immutable string |
| `YESNO` | `YES`, `NO`, `TRUE`, `FALSE` | boolean |
| `NOTHING` | `NOTHING`, `NULL` | absence of a value |

Keywords are case-insensitive. `SET`, `set` and `Set` all work. Names are case-sensitive, so `name` and `Name` are different variables.

```ez
SET name TO "Ada";
SET age TO 36;
SET pi TO 3.14159;
SET ready TO YES;
SET missing TO NOTHING;

SHOW name, age, pi, ready;
SHOW missing;
```

```console
Ada 36 3.14159 YES
NOTHING
```

## SET and type inference

A variable gets its type from its first assignment:

```ez
SET count TO 3;          -- INTEGER
SET price TO 19.99;      -- DECIMAL
SET label TO "item";     -- TEXT
SET active TO YES;       -- YESNO
```

You can widen a number later; assigning a decimal to an integer variable makes it `DECIMAL`:

```ez
SET x TO 1;
SET x TO 2.5;
SHOW x;                  -- 2.5
```

Assigning an incompatible type is a compile error. `ez check` catches it before anything runs.

```ez
SET x TO 1;
SET x TO "one";          -- compile error: x is used as INTEGER and as TEXT
```

## Text

Both quote styles work, and the usual escapes are available:

```ez
SHOW 'single quotes work too';
SHOW "a\tb";             -- a    b
SHOW "line one\nline two";
SHOW "she said \"hi\"";
```

Text joins with `+`:

```ez
SET n TO 3;
SHOW "I have " + n + " apples.";
-- I have 3 apples.
```

The right-hand side is converted for display as part of the concatenation. Numbers keep their type rules; `+` is only concatenation when at least one side is `TEXT`.

## Comments

```ez
-- a line comment
SET x TO 1;  -- a trailing comment

/*
   a block comment
   across several lines
*/
```

## Reading input

`ASK` reads one line into an existing variable. The target's current type decides how the line is parsed:

```ez
SET name TO "";
ASK "What is your name? " INTO name;
SHOW "Hello, " + name + "!";
```

```console
$ ./ez run greet.ez
What is your name? Ada
Hello, Ada!
```

For numbers, set the variable first so the parser knows what to expect:

```ez
SET age TO 0;
ASK "How old are you? " INTO age;
SHOW "Next year you will be " + (age + 1) + ".";
```

A variable used only with `ASK` reads as `TEXT`.

> **Try it:** write a program that asks for a name and a favourite number, then prints a sentence using both. If the number input is not a whole number, the runtime will complain.
