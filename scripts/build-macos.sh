#!/bin/sh
# Build JMicronSDHC.kext on macOS with Xcode 4.2 and the Mac OS X 10.6 SDK.
#
#   sh scripts/build-macos.sh [readonly|writable]
#
# Default is a read-only build, which refuses every write to the card.
# The shipped bundle in ../bundle is a *writable* build.
#
# This script is standalone: no SSH, no network, no installation, no writes
# outside build/. It never touches /System/Library/Extensions.
set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
cd "$ROOT"

MODE=${1:-readonly}
case "$MODE" in
    readonly) FLAGS= ;;
    writable) FLAGS=-DDV5_WRITABLE=1 ;;
    *) echo "usage: $0 [readonly|writable]" >&2; exit 2 ;;
esac

: "${OSX_SDK:=/Developer/SDKs/MacOSX10.6.sdk}"
: "${MAC_CC:=/Developer/usr/bin/clang}"
: "${MAC_LD:=/Developer/usr/bin/ld}"

[ -d "$OSX_SDK" ] || { echo "Missing Mac OS X 10.6 SDK at $OSX_SDK (set OSX_SDK)." >&2; exit 1; }
[ -f "$OSX_SDK/usr/lib/libkmod.a" ] || { echo "Missing $OSX_SDK/usr/lib/libkmod.a; check the SDK." >&2; exit 1; }
[ -x "$MAC_CC" ] || { echo "Missing compiler at $MAC_CC (set MAC_CC)." >&2; exit 1; }
[ -x "$MAC_LD" ] || { echo "Missing linker at $MAC_LD (set MAC_LD)." >&2; exit 1; }
command -v md5 >/dev/null 2>&1 || { echo 'md5 not found.' >&2; exit 1; }
command -v shasum >/dev/null 2>&1 || { echo 'shasum not found.' >&2; exit 1; }

for f in VoodooSDHC.cpp VoodooSDHC.h Info.plist License.h \
         SDHCI_Register_Map.h SD_Commands.h SD_DataTypes.h SD_Misc.h sdhci.h; do
    [ -f "src/$f" ] || { echo "Missing source file src/$f." >&2; exit 1; }
done

B=build/JMicronSDHC.kext
if [ -e "$B" ]; then
    echo "Refusing to overwrite $B. Move build/ aside first." >&2
    exit 1
fi
mkdir -p build "$B/Contents/MacOS"

# Bundle version and kernel module entry points. Kept identical to the original
# build so the executable keeps declaring 1.1d1.
cat > build/info.c <<'EOF'
#include <mach/mach_types.h>
extern kern_return_t _start(kmod_info_t *, void *);
extern kern_return_t _stop(kmod_info_t *, void *);
KMOD_EXPLICIT_DECL(com.dv5.JMicronSDHC, "1.1d1", _start, _stop)
__private_extern__ kmod_start_func_t *_realmain = 0;
__private_extern__ kmod_stop_func_t *_antimain = 0;
__private_extern__ int _kext_apple_cc = __APPLE_CC__;
EOF

echo "Compiling VoodooSDHC.cpp ($MODE) ..."
"$MAC_CC" -arch x86_64 -mkernel -nostdinc -isysroot "$OSX_SDK" \
    -I"$OSX_SDK/System/Library/Frameworks/Kernel.framework/Headers" \
    -DKERNEL -DKERNEL_PRIVATE -DUSE_SDMA=1 $FLAGS -mmacosx-version-min=10.6 \
    -O2 -Wall -Wno-overloaded-virtual -Wno-mismatched-tags \
    -c src/VoodooSDHC.cpp -o build/VoodooSDHC.o

echo "Compiling info.c ..."
"$MAC_CC" -arch x86_64 -mkernel -nostdinc -isysroot "$OSX_SDK" \
    -I"$OSX_SDK/System/Library/Frameworks/Kernel.framework/Headers" \
    -DKERNEL -DKERNEL_PRIVATE -mmacosx-version-min=10.6 \
    -c build/info.c -o build/info.o

echo "Linking $B ..."
"$MAC_LD" -kext -arch x86_64 -macosx_version_min 10.6 \
    -o "$B/Contents/MacOS/VoodooSDHC" build/info.o build/VoodooSDHC.o \
    "$OSX_SDK/usr/lib/libkmod.a"

cp src/Info.plist "$B/Contents/Info.plist"
chmod -R 755 "$B"
chmod 644 "$B/Contents/Info.plist"

echo
echo "Built $B ($MODE)."
echo "MD5     $(md5 -q "$B/Contents/MacOS/VoodooSDHC")"
echo "SHA-256 $(shasum -a 256 "$B/Contents/MacOS/VoodooSDHC" | awk '{print $1}')"
echo
echo "This script did not install or load anything. To validate without"
echo "installing, run: kextutil -n -t $B"
