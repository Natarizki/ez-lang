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
```

`SUBSTR` is forgiving. A negative start becomes `0`, a negative length becomes `0`, and a length past the end is clamped. Indexing a list is **not** forgiving; that raises a runtime error.

## Writing files

```ez
DO WRITE_FILE("note.txt", "first line\n");
DO APPEND_FILE("note.txt", "second line\n");
```

- `WRITE_FILE(path, text)` replaces the file, creating it if needed.
- `APPEND_FILE(path, text)` appends, creating it if needed.
- Both return `NOTHING`, so call them with `DO`.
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

`READ_FILE` returns the **whole** file as one `TEXT`. To work line by line, split it yourself with `SUBSTR` — or borrow the `split_lines` function from ezdo in lesson 13.

A missing or unreadable file raises a runtime error. The next lesson shows how to catch it.

> **Try it:** write three lines to `greeting.txt`, read the file back, and print it in uppercase with `UPPER(READ_FILE("greeting.txt"))`.
