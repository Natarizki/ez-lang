#!/bin/sh
# Build the .deb and regenerate the APT repository served from docs/apt.
#
#   ./packaging/make-repo.sh
#
# The repository is intentionally unsigned. Users enable it with
# [trusted=yes] in their sources list.
set -eu

repo=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
arch=${ARCH:-$(dpkg --print-architecture)}
dist=stable
component=main
pkg=ez-lang
apt=$repo/docs/apt

deb=$("$repo/packaging/build-deb.sh")

bin=$apt/dists/$dist/$component/binary-$arch
mkdir -p "$bin"

tmp=$repo/build/deb-control
rm -rf "$tmp"
mkdir -p "$tmp"
dpkg-deb -e "$deb" "$tmp"

cp "$tmp/control" "$bin/Packages"
{
  echo "Filename: pool/main/e/$pkg/$(basename "$deb")"
  echo "Size: $(wc -c < "$deb" | tr -d ' ')"
  echo "SHA256: $(sha256sum "$deb" | cut -d' ' -f1)"
} >> "$bin/Packages"

gzip -9 -c "$bin/Packages" > "$bin/Packages.gz"

rel=$apt/dists/$dist/Release
{
  echo "Origin: ez-lang"
  echo "Label: ez-lang"
  echo "Suite: $dist"
  echo "Codename: $dist"
  echo "Architectures: $arch"
  echo "Components: $component"
  echo "Description: ez-lang APT repository"
  echo "Date: $(date -Ru)"
  echo "MD5Sum:"
  for f in "$component/binary-$arch/Packages" "$component/binary-$arch/Packages.gz"; do
    path=$apt/dists/$dist/$f
    echo " $(md5sum "$path" | cut -d' ' -f1) $(wc -c < "$path" | tr -d ' ') $f"
  done
  echo "SHA256:"
  for f in "$component/binary-$arch/Packages" "$component/binary-$arch/Packages.gz"; do
    path=$apt/dists/$dist/$f
    echo " $(sha256sum "$path" | cut -d' ' -f1) $(wc -c < "$path" | tr -d ' ') $f"
  done
} > "$rel"

echo "repository: $apt"
echo "package:    $deb"
