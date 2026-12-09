## Install with apt (Termux)

On Termux you do not need to build anything. The project hosts a signed APT repository:

```console
$ curl -fsSL https://natarizki.github.io/ez-lang/apt/ez-lang.gpg -o $PREFIX/etc/apt/trusted.gpg.d/ez-lang.gpg
$ echo "deb https://natarizki.github.io/ez-lang/apt stable main" > $PREFIX/etc/apt/sources.list.d/ez-lang.list
$ pkg update
$ pkg install ez-lang
$ ez version
ez 0.7.1 - Energetic Z
```

The package is signed with the `ez-lang` repository key, which is installed in apt's trusted keyring. Keep the `deb` line on one line; a wrapped source entry makes apt report `Malformed entry`. The hosted package targets Termux `aarch64`. `ez` uses the C compiler at runtime, so the package depends on `clang` (or an existing `gcc`). Manual pages (`man ez`, `man ez-lesson`, `man ez-lesson-welcome`) are installed too, and examples land in `$PREFIX/share/ez-lang/examples`:

```console
$ ez run $PREFIX/share/ez-lang/examples/hello.ez
Hello, World!
```

To remove it later:

```console
$ pkg uninstall ez-lang
$ rm $PREFIX/etc/apt/sources.list.d/ez-lang.list
```

## What you need to build from source

Energetic Z is written in C11 and has no dependencies beyond a C compiler and `make`.

- A POSIX-ish terminal (Linux, macOS, Termux, WSL, the usual suspects)
- `cc` or `clang` on your `PATH`
- `make`

Check that a compiler is available:

```console
$ cc --version
```

## Build the compiler

```console
$ git clone https://github.com/Natarizki/ez-lang.git
$ cd ez-lang
$ make
```

That produces one important file: `./ez`. It embeds the runtime, so you can copy it to another machine with the same OS and architecture and keep using it.

```console
$ ./ez version
ez 0.7.1 - Energetic Z
$ ./ez lesson
```

The lessons are embedded in the binary, so `ez lesson` works offline. Use `ez lesson 1` or `ez lesson welcome` to read one.

> **Use another compiler:** `ez` calls `$CC` when compiling generated C. Try `CC=clang make` or `CC=gcc make`.

## Write your first program

Create `hello.ez`:

```ez
-- hello.ez
SET name TO "World";
SHOW "Hello, " + name + "!";
```

Run it:

```console
$ ./ez run hello.ez
Hello, World!
```

`ez run` compiles the program, caches the native binary, and executes it. Edit the source and the cache key changes, so the next run recompiles automatically. The cache lives in `~/.cache/ez` (or `$XDG_CACHE_HOME/ez`).

## The commands you will use

| Command | What it does |
|---|---|
| `ez run file.ez [args...]` | Compile, cache and run |
| `ez build file.ez -o app` | Produce a standalone binary |
| `ez check file.ez` | Parse and type-check without compiling |
| `ez c file.ez` | Print the generated C source |
| `ez lesson [number\|slug]` | List the course or read a lesson offline |

Build `hello.ez` as a normal executable:

```console
$ ./ez build hello.ez -o hello
$ ./hello
Hello, World!
```

Look at the C that came out:

```console
$ ./ez c hello.ez | head
```

The generated file is ordinary C with `#line` markers that point back at `hello.ez`. If the C compiler complains, the message still points at your ez-lang source.

## One more example

```ez
SET planet TO "Mars";
SET moons TO 2;

SHOW planet, "has", moons, "moons.";
```

```console
$ ./ez run mars.ez
Mars has 2 moons.
```

`SHOW` separates values with spaces and ends the line with a newline. That is the whole printing model.

> **Try it:** change `name` to your own name, run the program, then run `./ez check hello.ez` to see the type checker print `ok: hello.ez` without compiling anything.
