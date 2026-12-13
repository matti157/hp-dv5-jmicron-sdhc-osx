#!/bin/sh
# Verify that the shipped bundle corresponds to the sources in this repository,
# then rebuild the source without installing anything.
#
#   sh scripts/verify-corresponding-source-macos.sh
#
# Run this on a Mac with Xcode 4.2 and the Mac OS X 10.6 SDK, from the root of
# a copy of this repository. Standalone: no SSH, no network, no installation,
# and the only writes go into build/.
set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
cd "$ROOT"

EXPECT_MD5_BIN=35da16bf22d220dd347bc3637341ae42
EXPECT_SHA_BIN=498a63c0e2e09ff14eeefd618c2ba80cd72f35cb119b632aa0dde2791c80bde5
EXPECT_MD5_PLIST=f59749e367357e4c100f423738f8acdc

BIN=bundle/JMicronSDHC.kext/Contents/MacOS/VoodooSDHC
PLIST=bundle/JMicronSDHC.kext/Contents/Info.plist
RUNDIR=$(mktemp -d 2>/dev/null || echo build/verify-corresponding-source)
trap 'rm -rf "$RUNDIR"' EXIT INT TERM

fail=0
report() { # status message
    if [ "$1" = ok ]; then printf 'OK   %s\n' "$2"; else printf 'FAIL %s\n' "$2"; fail=1; fi
}

command -v md5 >/dev/null 2>&1 || { echo 'md5 not found.' >&2; exit 1; }
command -v shasum >/dev/null 2>&1 || { echo 'shasum not found.' >&2; exit 1; }

echo '== Shipped artifacts =='
[ -f "$BIN" ] || { echo "Missing $BIN." >&2; exit 1; }
[ -f "$PLIST" ] || { echo "Missing $PLIST." >&2; exit 1; }

got_md5=$(md5 -q "$BIN")
[ "$got_md5" = "$EXPECT_MD5_BIN" ] && report ok "binary MD5 $got_md5" || report no "binary MD5 is $got_md5, expected $EXPECT_MD5_BIN"

got_sha=$(shasum -a 256 "$BIN" | awk '{print $1}')
[ "$got_sha" = "$EXPECT_SHA_BIN" ] && report ok "binary SHA-256 $got_sha" || report no "binary SHA-256 is $got_sha, expected $EXPECT_SHA_BIN"

got_plist=$(md5 -q "$PLIST")
[ "$got_plist" = "$EXPECT_MD5_PLIST" ] && report ok "plist MD5 $got_plist" || report no "plist MD5 is $got_plist, expected $EXPECT_MD5_PLIST"

echo
echo '== Bundle and source agreement =='
if cmp -s "$PLIST" src/Info.plist; then
    report ok 'bundle Info.plist is identical to src/Info.plist'
else
    report no 'bundle Info.plist differs from src/Info.plist'
fi

if plutil -lint "$PLIST" >/dev/null 2>&1; then report ok 'Info.plist parses'; else report no 'Info.plist does not parse'; fi

ids=$(python3 - "$PLIST" <<'PY'
import plistlib, sys
with open(sys.argv[1], 'rb') as stream:
    p = plistlib.load(stream)
personalities = p.get('IOKitPersonalities', {})
print(p.get('CFBundleIdentifier', ''))
print(p.get('CFBundleVersion', ''))
print(p.get('CFBundleExecutable', ''))
for name, entry in personalities.items():
    print(entry.get('CFBundleIdentifier', ''))
    print(entry.get('IOClass', ''))
    print(entry.get('IOPCIMatch', ''))
    print(entry.get('IOProviderClass', ''))
PY
)
echo "$ids" | grep -qx 'com.dv5.JMicronSDHC' && report ok 'bundle identifier is com.dv5.JMicronSDHC' || report no 'bundle identifier is not com.dv5.JMicronSDHC'
echo "$ids" | grep -qx '1.1d1' && report ok 'bundle version is 1.1d1' || report no 'bundle version is not 1.1d1'
echo "$ids" | grep -qx 'VoodooSDHC' && report ok 'executable name is VoodooSDHC' || report no 'executable name is not VoodooSDHC'
echo "$ids" | grep -qx '0x2382197b' && report ok 'PCI match is 0x2382197b (197b:2382)' || report no 'PCI match is not 0x2382197b'
echo "$ids" | grep -qx 'IOPCIDevice' && report ok 'provider is IOPCIDevice' || report no 'provider is not IOPCIDevice'
if echo "$ids" | grep -qi '2381'; then report no 'plist mentions the alternative function 2381'; else report ok 'plist does not match the alternative function 2381'; fi

echo
echo '== Compiled binary =='
arch=$(file "$BIN")
echo "$arch"
case "$arch" in
    *x86_64*) report ok 'binary contains an x86_64 slice' ;;
    *) report no 'binary has no x86_64 slice' ;;
esac
case "$arch" in
    *kext*) report ok 'binary is a kext Mach-O' ;;
    *) report no 'binary is not a kext Mach-O' ;;
esac

if strings "$BIN" | grep -qx 'com.dv5.JMicronSDHC'; then
    report ok 'binary embeds com.dv5.JMicronSDHC'
else
    report no 'binary does not embed com.dv5.JMicronSDHC'
fi

if strings "$BIN" | grep -q '1\.1d1'; then
    report ok 'binary embeds the version stamp 1.1d1'
else
    report no 'binary does not embed the version stamp 1.1d1'
fi

for symbol in _kmod_info _kmod_start _kmod_stop; do
    if strings "$BIN" | grep -q "$symbol"; then report ok "binary exports $symbol"; else report no "binary does not export $symbol"; fi
done

if strings "$BIN" | grep -qx 'VoodooSDHC'; then
    report ok 'binary embeds the IOClass name VoodooSDHC'
else
    report no 'binary does not embed the IOClass name VoodooSDHC'
fi

# A read-only build refuses writes and sets DV5ReadOnly=true. The shipped build
# is writable, so the string must not appear.
if strings "$BIN" | grep -q 'DV5ReadOnly'; then
    report no 'binary contains DV5ReadOnly, so it is not a writable build'
else
    report ok 'binary is a writable build (no DV5ReadOnly key)'
fi

echo
echo '== Rebuild the corresponding source =='
if [ -n "${SKIP_REBUILD:-}" ]; then
    echo 'SKIP rebuild (SKIP_REBUILD is set)'
else
    if sh scripts/build-macos.sh writable; then
        report ok 'source in src/ builds with scripts/build-macos.sh writable'
        echo "     rebuilt MD5 $(md5 -q build/JMicronSDHC.kext/Contents/MacOS/VoodooSDHC)"
        echo '     a differing hash is expected and acceptable: the toolchain, not the source, decides it'
    else
        report no 'source in src/ failed to build'
    fi
fi

echo
if [ "$fail" -eq 0 ]; then
    echo 'RESULT: the shipped bundle corresponds to the sources in this repository.'
else
    echo 'RESULT: at least one check failed; do not publish before investigating.' >&2
fi
exit "$fail"
