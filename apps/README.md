# Apps written in ez-lang

These programs are built with the same `ez` compiler, in plain `.ez` source.

## ezdo

`apps/todo.ez` is **ezdo**, a small task manager that stores tasks in a text file. It uses `ARGS`, lists, `TRY` / `CATCH`, file I/O and string builtins; there is no C in the application itself.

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

### Commands

| Command | What it does |
|---|---|
| `add <task...>` | Append a task (the remaining words are joined with spaces) |
| `list [all\|open\|done]` | Show tasks; the default filter is `all` |
| `done <n>` | Mark task `n` finished |
| `undone <n>` | Reopen task `n` |
| `remove <n>` | Delete task `n` |
| `clear` | Delete every task |
| `help` | Show usage |

Tasks are numbered from 1. Filtered lists keep the real task numbers, so `list open` may show `1`, `3`, `4` and you can still pass those numbers to `done`, `undone` or `remove`. `ls`, `rm` and `open` work as aliases for `list`, `remove` and `undone`.

### Choosing the database

The default file is `.ezdo` in the current directory. Pass `--file PATH` or `-f PATH` **before** the command to use another file:

```console
$ ./ez run apps/todo.ez --file ~/tasks.ezdo add Call Ada
$ ./ez run apps/todo.ez -f ~/tasks.ezdo list
```

The file is one task per line:

```text
[ ] an open task
[x] a finished task
```

Writes replace the whole file, so the format stays easy to edit by hand. A missing file is treated as an empty task list.

### Build a standalone binary

```console
$ ./ez build apps/todo.ez -o ezdo
$ ./ezdo add "Try ez-lang"
$ ./ezdo list
```
