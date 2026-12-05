## Why another language?

Most languages make you choose between reading like prose and running like a machine. Energetic Z borrows its keywords from SQL, keeps the grammar small, and transpiles every program to C. The source stays friendly; the binary is native.

```ez
-- hello.ez
SET name TO "World";
SHOW "Hello, " + name + "!";
```

```console
$ ./ez run hello.ez
Hello, World!
```

No interpreter loop. No virtual machine. `ez` writes a C file, calls your C compiler, and runs the result.

> **The name:** Energetic Z is written **ez-lang** in a terminal, uses the `.ez` file extension, and is pronounced “easy lang” if you are in a hurry.

## What makes it different?

- **SQL-shaped statements.** You `SET`, `SHOW`, `SELECT`, `INSERT` and `CREATE TABLE` instead of memorising punctuation.
- **Small on purpose.** One branching statement, three loop forms, one record model, and a handful of builtins.
- **Native output.** Programs become readable C with `#line` directives, so errors point back to your `.ez` source.
- **No imports required.** The standard library is tiny and built in. `USE` is only for your own files.
- **A real toolchain.** `ez run`, `ez build`, `ez check` and `ez c` work the same way on a laptop, a server or Termux.

## What you will learn

This course starts at `SET` and ends with a working CLI. Along the way you will meet every feature in the language:

1. Values, variables, operators and `CAST`
2. `WHEN`, `WHILE`, `REPEAT` and `FOR EACH`
3. Functions, recursion, lists and SQL-style tables
4. Text builtins, file I/O, `TRY` / `CATCH`, `ARGS` and `USE`
5. Records, methods, `SELF` and reference semantics
6. Debugging, the generated C, performance and testing
7. **ezdo** — the task manager that ships in `apps/todo.ez`

Every lesson has runnable code. Copy a block, save it as `lesson.ez`, and run it with `./ez run lesson.ez`.

> **Try it now:** if you already cloned the repository, run `./ez run examples/hello.ez`. If not, the next lesson builds everything from scratch.
