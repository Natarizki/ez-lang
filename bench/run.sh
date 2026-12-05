#!/bin/sh
# ez-lang benchmark runner
#
#   ./bench/run.sh              build every bench/*.ez, verify output, time 3 runs
#   BENCH_RUNS=5 ./bench/run.sh time 5 runs and report the fastest
#   BENCH_ONLY=fib,nbody ...    run a subset
#
# Output checksums are verified against the matching .out file on every run.
# nbody and spectral-norm are compared numerically (1e-6); everything else is
# compared byte-for-byte.  Compilation time is excluded from the timings.

set -u

EZ=${EZ:-./ez}
BENCH=${BENCH:-bench}
RUNS=${BENCH_RUNS:-3}
ONLY=${BENCH_ONLY:-}

if [ -n "${TMPDIR:-}" ]; then
  TMPBASE=$TMPDIR
elif [ -d /tmp ] && [ -w /tmp ]; then
  TMPBASE=/tmp
else
  TMPBASE=/data/data/com.termux/files/usr/tmp
fi
TMP="$TMPBASE/ez-bench.$$"
rm -rf "$TMP"
mkdir -p "$TMP"
trap 'rm -rf "$TMP"' EXIT INT TERM

FLOAT_BENCHES=" nbody spectral-norm "

now_ms() {
  _n=$(date +%s%N 2>/dev/null || true)
  case "$_n" in
    '' | *[!0-9]*) echo $(( $(date +%s) * 1000 )) ;;
    *) echo $(( _n / 1000000 )) ;;
  esac
}

is_float_bench() {
  case "$FLOAT_BENCHES" in *" $1 "*) return 0 ;; *) return 1 ;; esac
}

# Numeric comparison of two files of one-number-per-line.
float_equal() {
  awk '
    NR == FNR { want[++n] = $1; next }
    {
      if (++m > n) exit 1
      d = $1 - want[m]
      if (d < 0) d = -d
      if (d > 1e-6) exit 1
    }
    END { exit (m == n) ? 0 : 1 }
  ' "$1" "$2"
}

pass=0
fail=0

printf '%-16s %10s %6s   %s\n' "benchmark" "best" "runs" "result"
printf '%-16s %10s %6s   %s\n' "----------------" "----------" "------" "------"

for src in "$BENCH"/*.ez; do
  [ -f "$src" ] || continue
  name=$(basename "$src" .ez)
  if [ -n "$ONLY" ]; then
    case ",$ONLY," in *",$name,"*) ;; *) continue ;; esac
  fi

  exp="$BENCH/$name.out"
  bin="$TMP/$name"

  if ! "$EZ" build "$src" -o "$bin" >"$TMP/build.log" 2>&1; then
    printf '%-16s %10s %6s   %s\n' "$name" "-" "0" "BUILD FAILED"
    sed 's/^/    /' "$TMP/build.log"
    fail=$((fail + 1))
    continue
  fi

  best=""
  done_runs=0
  bad=0

  i=1
  while [ "$i" -le "$RUNS" ]; do
    t0=$(now_ms)
    "$bin" >"$TMP/got" 2>"$TMP/err"
    rc=$?
    t1=$(now_ms)

    if [ "$rc" -ne 0 ]; then
      printf '%-16s %10s %6s   %s\n' "$name" "-" "$i" "RUN FAILED"
      sed 's/^/    /' "$TMP/err"
      bad=1
      break
    fi

    if is_float_bench "$name"; then
      float_equal "$exp" "$TMP/got" || { echo "--- expected"; cat "$exp"; echo "--- got"; cat "$TMP/got"; bad=1; }
    else
      if ! diff -u "$exp" "$TMP/got" >"$TMP/diff" 2>&1; then
        echo "MISMATCH: $name"
        sed 's/^/    /' "$TMP/diff"
        bad=1
      fi
    fi

    if [ "$bad" -ne 0 ]; then
      printf '%-16s %10s %6s   %s\n' "$name" "-" "$i" "WRONG OUTPUT"
      break
    fi

    ms=$((t1 - t0))
    if [ -z "$best" ] || [ "$ms" -lt "$best" ]; then
      best=$ms
    fi
    done_runs=$i
    i=$((i + 1))
  done

  if [ "$bad" -ne 0 ]; then
    fail=$((fail + 1))
  else
    printf '%-16s %8s ms %6s   %s\n' "$name" "$best" "$done_runs" "ok"
    pass=$((pass + 1))
  fi
done

echo
if [ "$fail" -eq 0 ]; then
  echo "$pass benchmarks, all outputs verified"
else
  echo "$pass passed, $fail failed"
fi
[ "$fail" -eq 0 ]
