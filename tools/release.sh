#!/bin/sh
# Builds the download from the last commit, on Ubuntu 24.04: tools/release.sh OUT_DIR
# Always in the same folder and with the same versions, so that everyone who runs it gets the
# same files, byte for byte. GitHub runs this too: .github/workflows/release.yml
# Needs: git, zip, rustup and g++-mingw-w64-x86-64-win32.
set -eu
RUST=1.100.1
VISE=f7af7c8d46e415b46e5e8013a2dcfb96a3d71090 # v1.2.2
export TZ=UTC LC_ALL=C CARGO_HOME=/tmp/dmvi-build/cargo
unset RUSTFLAGS NO_RUST SHEET MORE CARGO_TARGET_DIR || true

repo=$(cd "$(dirname "$0")/.." && pwd)
mkdir -p "$1"; out=$(cd "$1" && pwd)
b=/tmp/dmvi-build
rm -rf "$b"; mkdir -p "$b/dmvi" "$b/vise"
git -C "$repo" archive HEAD | tar -x -C "$b/dmvi"
git -C "$b/vise" init -q
git -C "$b/vise" fetch -q --depth 1 https://github.com/letilav0/VISE "$VISE"
git -C "$b/vise" checkout -q FETCH_HEAD

rustup toolchain install "$RUST" --profile minimal --target x86_64-pc-windows-gnu
export RUSTUP_TOOLCHAIN=$RUST
(cd "$b/dmvi/src/letter-sheet" && cargo fetch --locked)
(cd "$b/dmvi/src" && V="$b/vise" CARGO_NET_OFFLINE=true MORE=-Wl,--no-insert-timestamp sh build.sh)

version=$(sed -n 's/.*kVersion.*"\(.*\)".*/\1/p' "$b/dmvi/src/dmvi.cpp" | head -1)
[ -n "$version" ]
p=$b/zip
mkdir -p "$p/plugins" "$p/scripts" "$p/licenses/letter-sheet"
cd "$b/dmvi"
cp src/dmvi.asi "$p/plugins/"
cp scripts/dmvi.luau "$p/scripts/"
cp LICENSE NOTICES.txt "$p/"
cp docs/package-readme.txt "$p/README.txt"
cp licenses/* "$p/licenses/"
cp src/letter-sheet/LICENSE-* src/letter-sheet/THIRD_PARTY_NOTICES.md "$p/licenses/letter-sheet/"
find "$p" -type d -exec chmod 755 {} + ; find "$p" -type f -exec chmod 644 {} +
find "$p" -exec touch -d "@$(git -C "$repo" log -1 --format=%ct)" {} +
name=DMVI-$version.zip
rm -f "$out/$name"
(cd "$p" && find . -type f | sort | zip -qX "$out/$name" -@)
(cd "$out" && sha256sum "$name" > SHA256SUMS.txt && cat SHA256SUMS.txt)
sha256sum "$p/plugins/dmvi.asi" "$p/scripts/dmvi.luau"
