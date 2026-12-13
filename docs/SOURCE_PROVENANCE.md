# Source provenance

This document records where every file in this package comes from, so that the
corresponding source of the shipped binary is unambiguous.

## Upstream

* Project: **VoodooSDHCI** by Voodoo Labs
* URL: <https://github.com/coolstar/VoodooSDHCI>
* Base commit: `be8dc240a3b979d629660daea0d59c108ea86311`
* Commit subject: *Add Thinkpad T520 SD card ID. Building project with Xcode 7.*
* Signature: the commit is **not** PGP-signed. No verified signature exists, and
  none is claimed here.
* License: GNU General Public License, version 2 **or any later version**.

## Files taken from upstream unchanged

| File | Notes |
| --- | --- |
| `src/License.h` | Copyright and license header, reproduced verbatim, included by every other file |
| `src/SD_DataTypes.h` | Data types |
| `src/SD_Misc.h` | Bit macros |
| `src/SD_Commands.h` | SD command and response definitions |
| `src/SDHCI_Register_Map.h` | SDHCI register map |
| `src/sdhci.h` | SDHCI constants |

## Files modified for this port

| File | Notes |
| --- | --- |
| `src/VoodooSDHC.cpp` | The driver itself; see `MODIFICATIONS.md` for the full list of changes |
| `src/VoodooSDHC.h` | New members for PCI state, locks and lifecycle; see `MODIFICATIONS.md` |
| `bundle/JMicronSDHC.kext/Contents/Info.plist` | PCI match narrowed to `197b:2382`, bundle identifier changed to `com.dv5.JMicronSDHC`, `Protocol Characteristics` added |

`Info.plist` is also kept in the bundle directory, because the bundle is the
artifact users install; the source side of the plist is the same file. There is
exactly one `Info.plist` in this package and it is byte-identical to the one
inside the shipped kext.

## Reference material (not compiled, not linked)

| File | Origin |
| --- | --- |
| `reference/sdhci-pci-linux-2.6.32.c` | Read-only copy of `drivers/mmc/host/sdhci-pci.c` from the official Linux kernel v2.6.32 tag, used to derive the JMicron power-up sequence (PCI config byte `0xAE \|= 0x47`, MMIO byte `0xC0 \|= 1`). The upstream blob hash was compared against the official GitHub API and matched `e0356644d1aa4592faa28ccccb485d5cab944087`. |
| `licenses/GPL-2.0.txt` | Verbatim GNU General Public License version 2, obtained from a local copy of the official text that was part of a verified upstream source checkout agent-side. |

No binary, archive, disk image, driver, kext, firmware or source file was
downloaded from an unofficial mirror for this project. The driver was compiled
locally from the sources in `src/` with Xcode 4.2 and the Mac OS X 10.6 SDK on
the test machine. No third-party binary is redistributed here other than the
kext built from these sources.

## The shipped binary

```
bundle/JMicronSDHC.kext/Contents/MacOS/VoodooSDHC
  Mach-O 64-bit x86_64 kext bundle
  MD5     35da16bf22d220dd347bc3637341ae42
  SHA-256 498a63c0e2e09ff14eeefd618c2ba80cd72f35cb119b632aa0dde2791c80bde5

bundle/JMicronSDHC.kext/Contents/Info.plist
  MD5 f59749e367357e4c100f423738f8acdc
```

The binary is the build that was installed on the test machine, booted
automatically, and used for the read/write, LOCK, reinsertion, reboot and LED
tests summarised in `README.md`. It is published unchanged. It was not rebuilt
after the last hardware test, so the hashes above and the tested hashes are the
same values.

## Reproducing the binary

The build is a two-step process:

1. On a Mac with Xcode 4.2 and the Mac OS X 10.6 SDK, run
   `sh scripts/build-macos.sh writable` (the shipped binary is a *writable*
   build, i.e. `-DDV5_WRITABLE=1`). The script links with `ld -kext` exactly like
   the original build, using the same compiler flags.
2. Compare the result with the published hashes.

A byte-identical rebuild is **not guaranteed**: it depends on the exact Xcode,
clang and linker versions, and on timestamps and ordering inside the toolchain.
What must match, and is checked by the CI job in `scripts/check_source.py`, is
that the sources in `src/` are the ones the shipped binary was built from, that
the identifiers and architecture agree, and that the plist next to the sources
is the plist inside the bundle.

The standalone command a maintainer must run on the Mac, when the repository has
been copied to that Mac, is:

```sh
sh scripts/verify-corresponding-source-macos.sh
```

It verifies the shipped hashes, checks that the bundle and the source tree agree,
reports the version stamp inside the compiled binary, and rebuilds the source
without writing anywhere except `build/`. See `docs/BUILD.md`.
