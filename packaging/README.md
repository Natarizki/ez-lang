# Packaging

This folder builds the `.deb` and the signed APT repository served at:

```text
https://natarizki.github.io/ez-lang/apt
```

The repository is signed with OpenPGP. `make-repo.sh` writes `InRelease`,
`Release.gpg` and the exported public keys; the private key stays outside the
repository.

## Layout

```text
packaging/
  build-deb.sh             build one .deb
  make-repo.sh             build the .deb, sign, and regenerate docs/apt
  apt-key.fingerprint      fingerprint of the repository signing key
docs/apt/
  dists/stable/InRelease
  dists/stable/Release
  dists/stable/Release.gpg
  dists/stable/main/binary-<arch>/Packages
  dists/stable/main/binary-<arch>/Packages.gz
  ez-lang.gpg              binary public key
  ez-lang.asc              ASCII-armored public key
  pool/main/e/ez-lang/ez-lang_<version>-<revision>_<arch>.deb
```

`Packages` is regenerated from every `.deb` for the target architecture, newest
first. Keep older `.deb` files in the pool so users can downgrade.

## Build the package

```console
$ ./packaging/build-deb.sh
```

Environment variables:

| Variable | Default |
|---|---|
| `VERSION` | `0.8.0` |
| `REVISION` | `1` |
| `ARCH` | `dpkg --print-architecture` |
| `PREFIX` | Termux `$PREFIX`, otherwise `/usr` |
| `OUT` | `docs/apt/pool/main/e/ez-lang` |

The package installs:

- `$PREFIX/bin/ez`
- `$PREFIX/share/ez-lang/examples/*.ez`
- `$PREFIX/share/doc/ez-lang/README.md`
- `$PREFIX/share/doc/ez-lang/LICENSE` (GPLv3)
- `$PREFIX/share/man/man1/ez.1`
- `$PREFIX/share/man/man7/ez-lesson*.7`

The lessons are embedded in the `ez` binary, so no separate documentation
directory is needed for `ez lesson`.

## Create the signing key

The default keyring is `~/.gnupg-ez-lang`. Create it once and keep the private
key backed up and out of the repository:

```console
$ export GNUPGHOME=$HOME/.gnupg-ez-lang
$ umask 077
$ mkdir -p "$GNUPGHOME"
$ chmod 700 "$GNUPGHOME"
$ gpg --batch --pinentry-mode loopback --passphrase '' \
      --quick-generate-key 'ez-lang APT repository <natarizki@users.noreply.github.com>' \
      rsa4096 sign 0
```

Copy the fingerprint into `packaging/apt-key.fingerprint`:

```console
$ gpg --batch --list-secret-keys --with-colons |
      awk -F: '$1 == "fpr" { print $10; exit }' |
      tee packaging/apt-key.fingerprint
```

The key has no expiry and is used only for signing repository metadata. Never
commit `$GNUPGHOME` or the private key. The generated revocation certificate is
inside `$GNUPGHOME/openpgp-revocs.d/`; store it with the key backup.

`make-repo.sh` uses the first secret key by default, or the key named in
`packaging/apt-key.fingerprint`. Override the keyring or key when needed:

```console
$ GNUPGHOME=/secure/ez-lang-keyring \
  SIGNING_KEY=<fingerprint-or-email> \
  ./packaging/make-repo.sh
```

## Regenerate the signed APT repository

```console
$ ./packaging/make-repo.sh
```

The script:

1. builds a new `.deb` with `build-deb.sh`;
2. rebuilds `Packages` and `Packages.gz` over every matching `.deb`;
3. writes `Release` with checksums;
4. signs it to produce `InRelease` and `Release.gpg`;
5. exports `ez-lang.gpg` and `ez-lang.asc`;
6. verifies the detached signature.

Then commit the changes under `docs/apt/` and push. GitHub Pages publishes them
automatically.

When you release a new version, bump the default `VERSION` in `build-deb.sh`
(and usually `REVISION`) and run the script again. Keep the old `.deb` files.

## Test locally

Use a throwaway apt state so your system lists are untouched:

```console
$ t=$(mktemp -d)
$ echo "deb file://$PWD/docs/apt stable main" > "$t/sources.list"
$ apt-get -o Dir::Etc::sourcelist="$t/sources.list" \
          -o Dir::Etc::sourceparts=- \
          -o Dir::Etc::trusted="$PWD/docs/apt/ez-lang.gpg" \
          -o Dir::State::lists="$t/lists" \
          -o Dir::Cache="$t/cache" update
```

To install it for real from the hosted repository on Termux:

```console
$ curl -fsSL https://natarizki.github.io/ez-lang/apt/ez-lang.gpg -o $PREFIX/etc/apt/trusted.gpg.d/ez-lang.gpg
$ echo "deb https://natarizki.github.io/ez-lang/apt stable main" > $PREFIX/etc/apt/sources.list.d/ez-lang.list
$ pkg update
$ pkg install ez-lang
```

## Debian and Ubuntu

`build-deb.sh` works on a normal Debian/Ubuntu host too. It defaults to
`PREFIX=/usr` and the host architecture:

```console
$ ./packaging/build-deb.sh
$ sudo apt install ./docs/apt/pool/main/e/ez-lang/ez-lang_0.8.0-1_amd64.deb
```

Do not mix Debian and Termux packages in the same repository directory: their
architectures (`arm64` vs `aarch64`) and C libraries (glibc vs bionic) differ.

## Official Termux repository

The hosted repository makes `pkg install ez-lang` work today. Getting the
package into the **official** Termux repository is a separate step: it needs a
tagged source release and a pull request against
[termux/termux-packages](https://github.com/termux/termux-packages). The recipe
is small because ez-lang builds with plain `make`:

```sh
TERMUX_PKG_HOMEPAGE=https://github.com/Natarizki/ez-lang
TERMUX_PKG_DESCRIPTION="Energetic Z, a tiny SQL-flavored language that compiles to C"
TERMUX_PKG_LICENSE="GPL-3.0-only"
TERMUX_PKG_MAINTAINER="@Natarizki"
TERMUX_PKG_VERSION=0.8.0
TERMUX_PKG_SRCURL=https://github.com/Natarizki/ez-lang/archive/refs/tags/v${TERMUX_PKG_VERSION}.tar.gz
TERMUX_PKG_SHA256=...
TERMUX_PKG_DEPENDS="clang"
TERMUX_PKG_BUILD_IN_SRC=true

termux_step_make() {
    make ez man
}

termux_step_make_install() {
    install -Dm755 ez "$TERMUX_PREFIX/bin/ez"
    install -d "$TERMUX_PREFIX/share/ez-lang/examples"
    install -m644 examples/*.ez "$TERMUX_PREFIX/share/ez-lang/examples/"
    install -Dm644 LICENSE "$TERMUX_PREFIX/share/doc/ez-lang/LICENSE"
    install -Dm644 man/ez.1 "$TERMUX_PREFIX/share/man/man1/ez.1"
    install -d "$TERMUX_PREFIX/share/man/man7"
    install -m644 build/man/man7/*.7 "$TERMUX_PREFIX/share/man/man7/"
}
```

## License

ez-lang is licensed under `GPL-3.0-only`. The full text is in the repository
root as `LICENSE` and is installed with the package.
