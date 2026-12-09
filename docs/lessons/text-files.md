## The builtin toolbox

There is no `import` for these. They are always available, and their names are case-insensitive.

| Call | Result |
|---|---|
| `LEN(s)` | length of `s` in bytes (`INTEGER`) |
| `UPPER(s)`, `LOWER(s)` | case conversion |
| `TRIM(s)` | strip leading and trailing whitespace |
| `SUBSTR(s, start, len)` | substring; `start` is 0-based and clamped |
| `CONTAINS(s, needle)` | `YESNO` |
| `REPLACE(s, old, new)` | replace every occurrence |
| `ABS(n)` | absolute value, keeping the numeric type |
| `SQRT(n)`, `POW(a, b)` | `DECIMAL` |
| `FLOOR(n)`, `CEIL(n)`, `ROUND(n)` | `INTEGER` |
| `MIN(a, b)`, `MAX(a, b)` | smaller/larger number |
| `SIN(n)`, `COS(n)`, `TAN(n)` | `DECIMAL` (radians) |
| `ASIN(n)`, `ACOS(n)`, `ATAN(n)` | `DECIMAL` (radians) |
| `ATAN2(y, x)` | `DECIMAL` (radians, full circle) |
| `PI()` | `DECIMAL` (3.14159...) |
| `RANDOM()` | `DECIMAL` in [0, 1) |
| `RANDOM_INT(n)` | `INTEGER` in [0, n) |
| `WRITE_BYTES(path, header, bytes)` | write `header` then a `LIST OF INTEGER` of byte values |

```ez
SHOW LEN("ez-lang");              -- 7
SHOW UPPER("ez lang");            -- EZ LANG
SHOW TRIM("  padded  ");          -- padded
SHOW SUBSTR("abcdef", 1, 3);      -- bcd
SHOW CONTAINS("ez-lang", "lang"); -- YES
SHOW REPLACE("banana", "a", "o"); -- bonono
SHOW SQRT(16);                    -- 4
SHOW POW(2, 8);                   -- 256
SHOW ROUND(2.5);                  -- 3
SHOW PI();                        -- 3.14159265358979
SHOW SIN(PI() / 2);               -- 1
SHOW COS(PI());                   -- -1
SHOW ATAN2(1, 1);                 -- 0.785398... (PI/4)
SHOW RANDOM();                    -- 0.123456...
SHOW RANDOM_INT(6);               -- 0..5
```

`SUBSTR` is forgiving. A negative start becomes `0`, a negative length becomes `0`, and a length past the end is clamped. Indexing a list is **not** forgiving; that raises a runtime error.

## Writing files

```ez
DO WRITE_FILE("note.txt", "first line\n");
DO APPEND_FILE("note.txt", "second line\n");
```

- `WRITE_FILE(path, text)` replaces the file, creating it if needed.
- `APPEND_FILE(path, text)` appends, creating it if needed.
- `WRITE_BYTES(path, header, bytes)` writes binary data: the `header` text, then one byte per list value (only the low 8 bits are used). This is how the 3D renderer in lesson 17 writes PPM images.
- All three return `NOTHING`, so call them with `DO`.
- Paths are resolved from the current working directory, not from the `.ez` source file.

## Reading files

```ez
SET note TO READ_FILE("note.txt");
SHOW note;
SHOW "bytes: " + LEN(note);
```

```console
first line
second line
bytes: 23
```

`READ_FILE` returns the **whole** file as one `TEXT`. To work line by line, split it yourself with `SUBSTR` — or borrow the `split_lines` function from ezdo in lesson 16.

A missing or unreadable file raises a runtime error. The next lesson shows how to catch it.

> **Try it:** write three lines to `greeting.txt`, read the file back, and print it in uppercase with `UPPER(READ_FILE("greeting.txt"))`.
