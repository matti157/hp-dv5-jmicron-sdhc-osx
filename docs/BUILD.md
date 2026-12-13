# Building

The kernel extension is built and linked on macOS. There is no cross-compiler
requirement and no dependency to install: the only prerequisites are Xcode and
the Mac OS X 10.6 SDK.

## Prerequisites

| Tool | Path used by default | Override |
| --- | --- | --- |
| Mac OS X 10.6 SDK | `/Developer/SDKs/MacOSX10.6.sdk` | `OSX_SDK` |
| Compiler | `/Developer/usr/bin/clang` (Xcode 4.2) | `MAC_CC` |
| Linker | `/Developer/usr/bin/ld` | `MAC_LD` |

`Xcode 4.2` is the toolchain the shipped binary was produced with: it provides
`clang` and a `ld` that supports `-kext`, plus `libkmod.a` in the 10.6 SDK.

## Build

From the root of the repository on the Mac:

```sh
sh scripts/build-macos.sh            # read-only driver, the default
sh scripts/build-macos.sh writable   # write support enabled
```

The read-only build defines `READONLY_DRIVER`, so any write is refused with
`kIOReturnNotWritable` and the driver publishes `DV5ReadOnly = true`. Use it
while you are gaining confidence in a change. **The binary published in
`bundle/` is a `writable` build.**

The script:

* refuses to run if the SDK or `libkmod.a` is missing;
* refuses to overwrite an existing bundle, so you must move `build/` aside
  first if it exists;
* compiles `src/VoodooSDHC.cpp` with the same flags as the original build
  (`-arch x86_64 -mkernel -nostdinc -isysroot <SDK> -DKERNEL -DKERNEL_PRIVATE
  -DUSE_SDMA=1 [-DDV5_WRITABLE=1] -mmacosx-version-min=10.6 -O2 -Wall`);
* generates the tiny `info.c` that declares the kernel module entry points and
  the bundle version `1.1d1`;
* links with `ld -kext -arch x86_64 -macosx_version_min 10.6` against
  `libkmod.a`;
* copies `src/Info.plist` in place, sets `755` on directories and the
  executable and `644` on the plist;
* prints the MD5 and SHA-256 of the executable.

It writes only inside `build/`, never into `/S/L_E`, and never installs or loads
anything. It does not use SSH and does not contact the network.

Output:

```
build/JMicronSDHC.kext/Contents/MacOS/VoodooSDHC
build/JMicronSDHC.kext/Contents/Info.plist
```

## Validate without installing

```sh
kextutil -n -t build/JMicronSDHC.kext
```

`-n` resolves and checks dependencies against the running kernel without
loading; `-t` runs the bundle self test. Prepend `sudo -A` only if the tool
reports that it needs privileges. Neither form installs the kext.

To try it in memory without touching `/S/L/E`:

```sh
sudo -A kextutil -t build/JMicronSDHC.kext
```

Unload it again with `kextutil -d` or a reboot. Installing into
`/System/Library/Extensions` is described in `INSTALL.md` and is a separate,
deliberate step.

## Reproducibility

Byte-identical output is not promised, because it depends on the exact clang,
linker and SDK build. What is guaranteed is the correspondence between the
sources in `src/` and the shipped executable, which the CI job
`scripts/check_source.py` and the on-Mac script
`scripts/verify-corresponding-source-macos.sh` both check. See
`docs/SOURCE_PROVENANCE.md`.

## Building on Linux

There is no supported Linux build. The source uses IOKit and Mach headers from
the Mac SDK and must be compiled against that SDK. Kernel extensions cannot be
linked with an ELF toolchain; `ld64.lld` does not support `-kext`.
