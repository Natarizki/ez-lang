#!/bin/sh
# Build a .deb for ez-lang.
#
#   ./packaging/build-deb.sh
#
# Environment:
#   VERSION   upstream version (default: 0.7.0)
#   REVISION  Debian revision  (default: 1)
#   ARCH      package architecture (default: dpkg --print-architecture)
#   PREFIX    install prefix (default: Termux $PREFIX, else /usr)
#   OUT       output directory for the .deb
set -eu
umask 022

repo=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)

version=${VERSION:-0.7.0}
revision=${REVISION:-1}
arch=${ARCH:-$(dpkg --print-architecture)}
pkg=ez-lang

if [ -z "${PREFIX:-}" ]; then
  if [ "$(uname -o 2>/dev/null || true)" = "Android" ]; then
    PREFIX=/data/data/com.termux/files/usr
  else
    PREFIX=/usr
  fi
fi
prefix=$PREFIX

out=${OUT:-$repo/docs/apt/pool/main/e/$pkg}
deb=$out/${pkg}_${version}-${revision}_${arch}.deb

make -C "$repo" ez >/dev/null

stage=$repo/build/deb-stage
rm -rf "$stage"
mkdir -p "$stage/DEBIAN" \
         "$stage$prefix/bin" \
         "$stage$prefix/share/doc/$pkg" \
         "$stage$prefix/share/$pkg/examples"

install -m 755 "$repo/ez" "$stage$prefix/bin/ez"
install -m 644 "$repo/README.md" "$stage$prefix/share/doc/$pkg/README.md"
install -m 644 "$repo/LICENSE" "$stage$prefix/share/doc/$pkg/LICENSE"
cp -R "$repo/examples/." "$stage$prefix/share/$pkg/examples/"
find "$stage$prefix/share/$pkg/examples" -type f -exec chmod 644 {} +

size=$(du -sk "$stage" | cut -f1)
cat > "$stage/DEBIAN/control" <<EOF
Package: $pkg
Version: $version-$revision
Architecture: $arch
Maintainer: Natarizki <natarizki@users.noreply.github.com>
Installed-Size: $size
Depends: clang | gcc
Section: devel
Priority: optional
Homepage: https://github.com/Natarizki/ez-lang
Description: Energetic Z, a tiny SQL-flavored language that compiles to C
 ez-lang (Energetic Z) is a small programming language with SQL-style
 keywords. Programs are transpiled to C and compiled to native binaries
 with the system C compiler.
 .
 This package installs the ez compiler and the example programs.
EOF

mkdir -p "$out"
dpkg-deb --root-owner-group --build "$stage" "$deb" >/dev/null
printf '%s\n' "$deb"
