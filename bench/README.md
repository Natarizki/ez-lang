# ez-lang benchmarks

Six programs adapted from the [Computer Language Benchmarks Game](https://benchmarksgame-team.pages.debian.net/benchmarksgame/) (CLBG) and the [hanabi1224/Programming-Language-Benchmarks](https://github.com/hanabi1224/Programming-Language-Benchmarks) collection. Each one has a `.ez` source and a `.out` file holding the expected checksum.

| Program | Stresses | Default | Expected |
|---|---|---|---|
| `fib.ez` | deep recursion | `fib(35)` called 3 times | `27682395` |
| `nbody.ez` | `DECIMAL` records + methods | 10,000 steps | `-0.169075164`, `-0.169016441` |
| `spectral-norm.ez` | numeric lists, nested loops | `n = 200` | `1.274223601` |
| `fannkuch-redux.ez` | integer lists, permutations | `n = 10` | `73196`, `Pfannkuchen(10) = 38` |
| `nsieve.ez` | sieve over boxed booleans | 3 sizes from 320000 | `27608`, `14683`, `7837` |
| `nqueens.ez` | backtracking over lists | `n = 11` | `2680` |

Run them all with:

```console
$ make bench
```

or directly:

```console
$ BENCH_RUNS=5 ./bench/run.sh
$ BENCH_ONLY=fib,nbody ./bench/run.sh
```

`run.sh` compiles each program with `ez build`, so compilation time is excluded from the measurement. It then runs the program `BENCH_RUNS` times (default 3) and reports the fastest run. Outputs are verified on every run: `nbody` and `spectral-norm` numerically to `1e-6`, everything else byte-for-byte.

The programs accept their size as an optional argument:

```console
$ ./ez run bench/fannkuch-redux.ez 9
$ ./ez run bench/nbody.ez 50000
```

## Provenance and differences

- `nbody`, `spectral-norm`, `fannkuch-redux` and `nsieve` follow the CLBG reference algorithms and use the usual CLBG sizes and checksums. `nbody` and `spectral-norm` use the CLBG expected values; `fannkuch-redux` uses the incremental permutation generator from the Swift entry, with `2 * i < k` instead of a shift; `spectral-norm` evaluates `A(i, j)` on demand instead of storing the matrix.
- `fib` is the usual recursive Fibonacci microbenchmark.
- `nqueens` is a classic backtracking benchmark that is not part of CLBG; it counts solutions rather than printing a board.
- `nbody` is written with `CREATE TYPE` records and methods (`pull`, `move`, `kinetic`, `potential`) to exercise the object model on a numerically meaningful workload.
- ez-lang lists hold boxed values, so array-heavy benchmarks pay a conversion cost per element access. These numbers measure the language as it exists, not hand-tuned C.

The expected outputs were checked against the upstream C implementations where those exist (CLBG `nbody`, `spectral-norm`, `fannkuch-redux`, `nsieve`) and against an independent C implementation for `nqueens`.
