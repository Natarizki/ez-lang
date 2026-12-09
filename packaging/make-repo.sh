#!/bin/sh
# Build the .deb and regenerate the signed APT repository served from docs/apt.
#
#   ./packaging/make-repo.sh
#
# The repository is signed with the key in $GNUPGHOME (default:
# ~/.gnupg-ez-lang) whose fingerprint is in packaging/apt-key.fingerprint.
# Override with:
#
#   GNUPGHOME=/path/to/keyring SIGNING_KEY=<fingerprint|email> ./packaging/make-repo.sh
#
# The private key must never be committed. Only the exported public key
# (docs/apt/ez-lang.gpg and docs/apt/ez-lang.asc) belongs in the repository.
set -eu

repo=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
arch=${ARCH:-$(dpkg --print-architecture)}
dist=stable
component=main
pkg=ez-lang
apt=$repo/docs/apt
pool=$apt/pool/main/e/$pkg

deb=$("$repo/packaging/build-deb.sh")

if ! command -v gpg >/dev/null 2>&1; then
  echo "error: gpg is required to sign the repository" >&2
  echo "       install it with: pkg install gnupg" >&2
  exit 1
fi

gnupghome=${GNUPGHOME:-$HOME/.gnupg-ez-lang}
if [ ! -d "$gnupghome" ]; then
  echo "error: signing keyring not found: $gnupghome" >&2
  echo "       create it with the instructions in packaging/README.md" >&2
  exit 1
fi
export GNUPGHOME="$gnupghome"

signing_key=${SIGNING_KEY:-}
if [ -z "$signing_key" ] && [ -f "$repo/packaging/apt-key.fingerprint" ]; then
  signing_key=$(sed -n '1p' "$repo/packaging/apt-key.fingerprint" | tr -d '[:space:]')
fi
if [ -z "$signing_key" ]; then
  signing_key=$(gpg --batch --list-secret-keys --with-colons 2>/dev/null |
    awk -F: '$1 == "fpr" { print $10; exit }')
fi
if [ -z "$signing_key" ] || ! gpg --batch --list-secret-keys "$signing_key" >/dev/null 2>&1; then
  echo "error: no usable secret signing key (set SIGNING_KEY or create one)" >&2
  exit 1
fi

bin=$apt/dists/$dist/$component/binary-$arch
mkdir -p "$bin"

# Rebuild Packages from every .deb of this architecture, newest first, so old
# versions stay in the pool and users can still downgrade.
tmp=$repo/build/deb-control
packages=$bin/Packages.tmp
: > "$packages"
first=1
for olddeb in $(find "$pool" -maxdepth 1 -type f -name "${pkg}_*_${arch}.deb" | sort -r); do
  [ -f "$olddeb" ] || continue
  if [ "$first" -eq 1 ]; then
    first=0
  else
    echo >> "$packages"
  fi
  rm -rf "$tmp"
  mkdir -p "$tmp"
  dpkg-deb -e "$olddeb" "$tmp"
  cat "$tmp/control"
  echo "Filename: pool/main/e/$pkg/$(basename "$olddeb")"
  echo "Size: $(wc -c < "$olddeb" | tr -d ' ')"
  echo "SHA256: $(sha256sum "$olddeb" | cut -d' ' -f1)"
done >> "$packages"
mv "$packages" "$bin/Packages"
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

gpg --batch --yes --no-tty --local-user "$signing_key" \
  --digest-algo SHA256 --clearsign -o "$apt/dists/$dist/InRelease" "$rel"
gpg --batch --yes --no-tty --local-user "$signing_key" \
  --digest-algo SHA256 --armor --detach-sign -o "$apt/dists/$dist/Release.gpg" "$rel"
gpg --batch --yes --no-tty --armor --export "$signing_key" > "$apt/ez-lang.asc"
gpg --batch --yes --no-tty --export "$signing_key" > "$apt/ez-lang.gpg"

gpg --batch --verify "$apt/dists/$dist/Release.gpg" "$rel" >/dev/null 2>&1

echo "repository: $apt"
echo "package:    $deb"
echo "key:        $signing_key"
