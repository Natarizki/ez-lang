#!/bin/sh
# ez-lang test runner
set -u

EZ=${EZ:-./ez}
CASES=tests/cases
TMP=tests/.tmp

rm -rf "$TMP"
mkdir -p "$TMP"
trap 'rm -rf "$TMP"' EXIT INT TERM

pass=0
fail=0

ok() { pass=$((pass + 1)); }

bad() {
  fail=$((fail + 1))
  echo "FAIL: $1"
  shift
  for line in "$@"; do echo "  $line"; done
}

# ---------- golden output tests ----------
for f in "$CASES"/*.ez; do
  [ -f "$f" ] || continue
  name=$(basename "$f" .ez)
  exp="$CASES/$name.out"
  [ -f "$exp" ] || continue
  if [ -f "$CASES/$name.in" ]; then
    got=$("$EZ" run "$f" < "$CASES/$name.in" 2>&1)
  else
    got=$("$EZ" run "$f" 2>&1)
  fi
  rc=$?
  want=$(cat "$exp")
  if [ "$rc" -eq 0 ] && [ "$got" = "$want" ]; then
    ok
  else
    bad "$name (exit $rc)" "expected: $want" "got:      $got"
  fi
done

# ---------- compile-time error tests ----------
for f in "$CASES"/errors/*.ez; do
  [ -f "$f" ] || continue
  name="errors/$(basename "$f" .ez)"
  needle=$(cat "${f%.ez}.err")
  got=$("$EZ" check "$f" 2>&1)
  rc=$?
  case "$got" in
    *"$needle"*) matched=1 ;;
    *) matched=0 ;;
  esac
  if [ "$rc" -ne 0 ] && [ "$matched" -eq 1 ]; then
    ok
  else
    bad "$name (exit $rc)" "wanted: $needle" "got:    $got"
  fi
done

# ---------- runtime error tests ----------
for f in "$CASES"/runtime/*.ez; do
  [ -f "$f" ] || continue
  name="runtime/$(basename "$f" .ez)"
  needle=$(cat "${f%.ez}.err")
  got=$("$EZ" run "$f" 2>&1)
  rc=$?
  case "$got" in
    *"$needle"*) matched=1 ;;
    *) matched=0 ;;
  esac
  if [ "$rc" -ne 0 ] && [ "$matched" -eq 1 ]; then
    ok
  else
    bad "$name (exit $rc)" "wanted: $needle" "got:    $got"
  fi
done

# ---------- build a native binary ----------
bin="$TMP/hello"
if "$EZ" build "$CASES/hello.ez" -o "$bin" >/dev/null 2>&1; then
  out=$("$bin" 2>&1)
  if [ "$out" = "Hello, World!" ]; then
    ok
  else
    bad "build" "binary printed: $out"
  fi
else
  bad "build" "ez build failed"
fi

# ---------- ARGS forwarding ----------
argsout=$("$EZ" run "$CASES/args.ez" one two 2>&1)
want="2
one
two"
if [ "$argsout" = "$want" ]; then
  ok
else
  bad "args" "got: $argsout"
fi

argsnone=$("$EZ" run "$CASES/args.ez" 2>&1)
if [ "$argsnone" = "0" ]; then
  ok
else
  bad "args empty" "got: $argsnone"
fi

# ---------- build a native binary with ARGS ----------
argbin="$TMP/argsbin"
if "$EZ" build "$CASES/args.ez" -o "$argbin" >/dev/null 2>&1; then
  bout=$("$argbin" x y 2>&1)
  wantb="2
x
y"
  if [ "$bout" = "$wantb" ]; then
    ok
  else
    bad "build args" "got: $bout"
  fi
else
  bad "build args" "ez build failed"
fi

# ---------- ezdo app ----------
db="$TMP/ezdo.tasks"
rm -f "$db"
out=$("$EZ" run apps/todo.ez --file "$db" add "Buy milk" 2>&1)
if [ "$out" = "added: Buy milk" ]; then ok; else bad "ezdo add" "got: $out"; fi

"$EZ" run apps/todo.ez --file "$db" add "Ship the release" >/dev/null 2>&1
out=$("$EZ" run apps/todo.ez --file "$db" list 2>&1)
want="  1. [ ] Buy milk
  2. [ ] Ship the release"
if [ "$out" = "$want" ]; then ok; else bad "ezdo list" "got: $out"; fi

out=$("$EZ" run apps/todo.ez --file "$db" done 2 2>&1)
if [ "$out" = "done: Ship the release" ]; then ok; else bad "ezdo done" "got: $out"; fi

out=$("$EZ" run apps/todo.ez --file "$db" list open 2>&1)
if [ "$out" = "  1. [ ] Buy milk" ]; then ok; else bad "ezdo list open" "got: $out"; fi

out=$("$EZ" run apps/todo.ez --file "$db" undone 2 2>&1)
if [ "$out" = "reopened: Ship the release" ]; then ok; else bad "ezdo undone" "got: $out"; fi

out=$("$EZ" run apps/todo.ez --file "$db" remove 1 2>&1)
if [ "$out" = "removed: Buy milk" ]; then ok; else bad "ezdo remove" "got: $out"; fi

out=$("$EZ" run apps/todo.ez --file "$db" list 2>&1)
if [ "$out" = "  1. [ ] Ship the release" ]; then ok; else bad "ezdo list after remove" "got: $out"; fi

out=$("$EZ" run apps/todo.ez --file "$db" done 99 2>&1)
if [ "$out" = "no task 99 (there are 1)" ]; then ok; else bad "ezdo bad index" "got: $out"; fi

out=$("$EZ" run apps/todo.ez --file "$db" clear 2>&1)
if [ "$out" = "cleared 1 task(s)" ]; then ok; else bad "ezdo clear" "got: $out"; fi

out=$("$EZ" run apps/todo.ez --file "$db" list 2>&1)
if [ "$out" = "no tasks yet" ]; then ok; else bad "ezdo empty" "got: $out"; fi

# ---------- generated C ----------
csrc=$("$EZ" c "$CASES/hello.ez" 2>&1)
case "$csrc" in *'#include "ezrt.h"'*) has_inc=1 ;; *) has_inc=0 ;; esac
case "$csrc" in *#line*) has_line=1 ;; *) has_line=0 ;; esac
if [ "$has_inc" -eq 1 ] && [ "$has_line" -eq 1 ]; then
  ok
else
  bad "ez c" "missing include or #line"
fi

# ---------- help and offline lessons ----------
helpout=$("$EZ" help 2>&1)
case "$helpout" in
  *"ez lesson"*"Learn offline:"*) ok ;;
  *) bad "help" "got: $helpout" ;;
esac

lessonlist=$("$EZ" lesson 2>&1)
case "$lessonlist" in
  *"Welcome to Energetic Z"*"A software 3D renderer"*"software-3d"*) ok ;;
  *) bad "lesson list" "got: $lessonlist" ;;
esac

lesson1=$("$EZ" lesson 1 2>&1)
case "$lesson1" in
  *"Lesson 1/18"*"Why another language?"*) ok ;;
  *) bad "lesson 1" "got: $lesson1" ;;
esac

lessonslug=$("$EZ" lesson software-3d 2>&1)
case "$lessonslug" in
  *"Lesson 17/18"*"From math to pixels"*) ok ;;
  *) bad "lesson slug" "got: $lessonslug" ;;
esac

lessonbad=$("$EZ" lesson no-such-lesson 2>&1)
rc=$?
case "$lessonbad" in
  *"unknown lesson"*)
    if [ "$rc" -ne 0 ]; then ok; else bad "lesson unknown exit" "got rc 0"; fi ;;
  *) bad "lesson unknown" "got: $lessonbad" ;;
esac

lessonrange=$("$EZ" lesson 999 2>&1)
rc=$?
case "$lessonrange" in
  *"out of range"*)
    if [ "$rc" -ne 0 ]; then ok; else bad "lesson range exit" "got rc 0"; fi ;;
  *) bad "lesson range" "got: $lessonrange" ;;
esac

# ---------- man pages ----------
if [ -f build/man/man1/ez.1 ] && [ -f build/man/man7/ez-lesson.7 ] && \
   [ -f build/man/man7/ez-lesson-software-3d.7 ]; then
  if grep -q 'Welcome to Energetic Z' build/man/man7/ez-lesson-welcome.7 && \
     grep -q 'From math to pixels' build/man/man7/ez-lesson-software-3d.7; then
    ok
  else
    bad "man pages" "missing expected lesson content"
  fi
else
  bad "man pages" "missing generated man files"
fi

# ---------- version ----------
v=$("$EZ" version 2>&1)
case "$v" in *"Energetic Z"*) ok ;; *) bad "version" "got: $v" ;; esac

echo
echo "$pass passed, $fail failed"
[ "$fail" -eq 0 ]
