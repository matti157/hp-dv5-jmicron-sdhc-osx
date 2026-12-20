#!/bin/sh
set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
cd "$ROOT"

VERSION="${1:-1.0.1}"
DIST="$ROOT/dist"
NAME="JMicronSDHC-v${VERSION}-10.6.8"
ARCHIVE="$DIST/$NAME.tar.gz"

mkdir -p "$DIST"
[ -e "$ARCHIVE" ] && { echo "Refusing to overwrite $ARCHIVE" >&2; exit 1; }

TMP="$DIST/.stage-$NAME"
[ -e "$TMP" ] && rm -rf "$TMP"
mkdir -p "$TMP/$NAME"

cp -R README.md CHANGELOG.md CONTRIBUTING.md SECURITY.md LICENSE MODIFICATIONS.md \
    src bundle docs licenses reference scripts .github \
    "$TMP/$NAME/"

cd "$TMP/$NAME"
if command -v sha256sum >/dev/null 2>&1; then
    find bundle src scripts -type f -exec sha256sum {} + | sed 's#  \(.*\)#  \1#' > SHA256SUMS
else
    find bundle src scripts -type f -exec shasum -a 256 {} + > SHA256SUMS
fi
cd "$TMP"
tar czf "$ARCHIVE" "$NAME"
rm -rf "$TMP"

echo "Created $ARCHIVE"
if command -v sha256sum >/dev/null 2>&1; then
    sha256sum "$ARCHIVE"
else
    shasum -a 256 "$ARCHIVE"
fi
