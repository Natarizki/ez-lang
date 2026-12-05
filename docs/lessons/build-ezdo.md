## Meet ezdo

The repository ships a real CLI written entirely in ez-lang: **ezdo**, a task manager. No C application code, no shell wrapper. It lives in [`apps/todo.ez`](https://github.com/Natarizki/ez-lang/blob/main/apps/todo.ez).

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
```

Supported commands:

| Command | What it does |
|---|---|
| `add <task...>` | Append a task |
| `list [all\|open\|done]` | Show tasks; default is `all` |
| `done <n>`, `undone <n>` | Change a task's status |
| `remove <n>` | Delete a task |
| `clear` | Delete every task |
| `help` | Show usage |

Tasks are numbered from 1. Filtered lists keep the real numbers, so `list open` might show `1`, `3` and `4`, and those same numbers still work with `done` and `remove`. `ls`, `rm` and `open` are aliases.

## Storage is deliberately boring

The database is a text file, one task per line:

```text
[ ] an open task
[x] a finished task
```

Default path: `.ezdo` in the current directory. Choose another file with `--file` or `-f` **before** the command:

```console
$ ./ez run apps/todo.ez --file ~/tasks.ezdo add Call Ada
$ ./ez run apps/todo.ez -f ~/tasks.ezdo list
```

A missing file is treated as an empty list. Writes replace the whole file. That keeps the format inspectable and the program small.

## The interesting parts

The app is built from the features in this course. Three helpers do most of the work.

**Split a file into lines** without a `SPLIT` builtin:

```ez
MAKE split_lines WITH src TEXT AS LIST OF TEXT
  SET out TO [];
  SET cur TO "";
  SET i TO 0;
  WHILE i < LEN(src)
    SET ch TO SUBSTR(src, i, 1);
    WHEN ch = "\n" THEN
      ADD cur TO out;
      SET cur TO "";
    OTHERWISE
      SET cur TO cur + ch;
    END;
    SET i TO i + 1;
  END;
  WHEN LEN(cur) > 0 THEN
    ADD cur TO out;
  END;
  GIVE out;
END;
```

**Load** catches a missing file and removes blank lines:

```ez
MAKE load WITH path TEXT AS LIST OF TEXT
  SET raw TO "";
  TRY
    SET raw TO READ_FILE(path);
  CATCH err
    GIVE clean_lines(split_lines(""));
  END;
  GIVE clean_lines(split_lines(raw));
END;
```

**Save** joins the lines back together and replaces the file:

```ez
MAKE join_lines WITH lines LIST OF TEXT AS TEXT
  SET out TO "";
  FOR EACH line IN lines
    SET out TO out + line + "\n";
  END;
  GIVE out;
END;

MAKE save WITH path TEXT, lines LIST OF TEXT
  DO WRITE_FILE(path, join_lines(lines));
END;
```

The command dispatcher is a nested `WHEN` chain. Each command is a function that loads the list, changes it, saves it, and prints one line of feedback. Deleting an element builds a new list without that index, because the language has no `REMOVE` builtin.

## Build it as a standalone binary

```console
$ ./ez build apps/todo.ez -o ezdo
$ ./ezdo add "Try Energetic Z"
$ ./ezdo list
  1. [ ] Try Energetic Z
```

The binary contains the whole runtime. Copy it to another machine with the same OS and CPU architecture, and it keeps working without `ez` installed.

## Extend it

Good next steps that need no new language features:

- Add a `search <word>` command using `CONTAINS`.
- Add priorities by storing `[!]` after the status marker.
- Add a `stats` command that counts open and done tasks.
- Add a `--quiet` flag and suppress the confirmation lines.
- Read a batch of tasks from a file and append them.

If you change the storage format, keep `load` and `save` in sync and add a test in `tests/run.sh`.

> **Ship it:** run `make test`, then `./ez build apps/todo.ez -o ezdo`. The tutorial is over; the source is yours now.
