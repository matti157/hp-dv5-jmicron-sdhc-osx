# HP dv5 SD Card Reader for OS X

A small JMicron SD/MMC host controller driver for OS X on the HP Pavilion
dv5-1170el, derived from the community VoodooSDHCI driver.

* **Repository:** <https://github.com/matti157/hp-dv5-jmicron-sdhc-osx>
* **Technical repository name:** `hp-dv5-jmicron-sdhc-osx`
* **Release:** `v1.0.1` (same kext as `v1.0.0`; see [CHANGELOG.md](CHANGELOG.md))
* **Kext bundle version:** `1.1d1` (kept unchanged so it still matches the tested binary)
* **Bundle identifier:** `com.dv5.JMicronSDHC`
* **Executable:** `VoodooSDHC` (x86_64 kernel extension)

This release targets **Mac OS X 10.6.8 (10K549), x86_64 only**. That is the
operating system it was built and tested on, and the only one it is offered for.

This is a **hobby, as-is project**. It is not affiliated with, endorsed by or
supported by HP, Jmicron Technology, Apple Inc., Voodoo Labs or the upstream
VoodooSDHCI authors. See [docs/LEGAL.md](docs/LEGAL.md) before using it.

## What this is

The HP Pavilion dv5-1170el exposes an SD/MMC reader behind a JMicron
JMB38x controller at PCI `197b:2382` (function 0 of the reader). Mac OS X 10.6
ships no driver for that PCI ID: `AppleSDXC.kext` matches only Broadcom
`pci14e4,16bc`, and `JMicronATA.kext` covers IDE/ATA `197b:2368`, not the card
reader. This kext binds `197b:2382` and implements a minimal SDHCI host
controller on top of `IOBlockStorageDevice`, so that a card inserted in the
reader appears as a normal disk.

The alternative interface of the same hardware, PCI `197b:2381`, is
**deliberately not enabled**: it is another function of the same controller and
must not be claimed at the same time. Media types such as Memory Stick and xD
are not implemented by this port.

## Tested configuration (and nothing more)

Everything below was observed on one machine. Treat it as a single data point,
not as a compatibility statement.

| Item | Value |
| --- | --- |
| Machine | HP Pavilion dv5-1170el |
| Operating system | Mac OS X 10.6.8 (build 10K549), x86_64 kernel |
| Boot loader | Clover r5176 (legacy) |
| PCI ID claimed | `197b:2382`, function 0 |
| Card used for read/write tests | SD 2 GB FAT32 (Toshiba) |
| Card used for an additional owner-reported read/write test | SDHC 16 GB |
| Transfer mode | SDMA, bounded polling, 32 KiB chunks |
| Max clock used | 25 MHz, 4-bit bus |

**Owner-reported, not independently re-measured by this project:** reading and
writing an SDHC 16 GB card. Please read that as an owner report, not as a
laboratory result.

## What is not claimed

* No SDXC, no MMC, no eMMC.
* No Memory Stick, no xD.
* Sleep/wake behaviour of the reader is **not verified**.
* Maximum clock is 25 MHz with a 4-bit bus; no performance measurement was
  performed and there is **no universal compatibility claim** for other
  JMicron-based readers or other HP models.
* Only PCI `197b:2382` is matched, on purpose.
* Not for OS X Lion. See below.

## OS X Lion (10.7): planned only, not available

Support for **OS X 10.7 Lion** is a **planned future build**. It is **not
available**, **not built** and **not tested**, and **no Lion artifact, tag,
release asset or binary exists** in this repository or in the v1.0.0 or v1.0.1 releases.

Nothing in this repository should be read as a Lion claim. Lion uses a different
kernel extension ABI, so a Lion build would be a separate artifact with its own
source revision, its own verification and its own release number. There is no
release name, tag or file name for it yet, and this document deliberately does
not invent one.

Until such a release exists, the **only** supported configuration remains:

| | |
| --- | --- |
| OS | Mac OS X 10.6.8 (10K549) |
| Architecture | x86_64 |
| Machine | HP Pavilion dv5-1170el |

## Layout

| Path | Content |
| --- | --- |
| `src/` | The complete corresponding source of the shipped binary (`VoodooSDHC.cpp`, headers, `License.h`) |
| `bundle/JMicronSDHC.kext/` | The exact tested, already compiled bundle (binary + `Info.plist`) |
| `docs/` | Installation, build, third-party and legal notes |
| `scripts/` | Standalone build and packaging scripts |
| `licenses/` | GNU General Public License version 2 |
| `reference/` | Read-only reference material used to derive the JMicron init sequence |
| `MODIFICATIONS.md` | Every change made on top of the upstream VoodooSDHCI source |
| `docs/SOURCE_PROVENANCE.md` | Where the sources and the binary come from, with hashes |

## Hashes of the shipped binary

```
MD5     (Contents/MacOS/VoodooSDHC) 35da16bf22d220dd347bc3637341ae42
SHA-256 (Contents/MacOS/VoodooSDHC) 498a63c0e2e09ff14eeefd618c2ba80cd72f35cb119b632aa0dde2791c80bde5
MD5     (Contents/Info.plist)       f59749e367357e4c100f423738f8acdc
```

`SHA256SUMS` in the release archive lists the same values and can be checked
with `sha256sum -c SHA256SUMS` or `shasum -a 256 -c SHA256SUMS`.

## Quick start

Read [docs/INSTALL.md](docs/INSTALL.md) first. The short version:

1. Move any existing copy of the bundle **aside**, never delete it.
2. Copy `JMicronSDHC.kext` into `/System/Library/Extensions/`.
3. Fix ownership and permissions, rebuild the kext caches.
4. Reboot and confirm the reader and the card.
5. To roll back, move the bundle out of `/S/L/E` again and rebuild the caches.

Nothing in this project installs itself and no script touches `/S/L/E` for you.

## Building

The source is plain C++ for the 10.6 kernel SDK. A standalone script builds and
links the kext on a Mac with Xcode 4.2:

```sh
sh scripts/build-macos.sh            # read-only driver (default)
sh scripts/build-macos.sh writable   # read-only protection disabled
```

It never uses SSH, never installs anything, and writes only inside `build/`.
See [docs/BUILD.md](docs/BUILD.md).

## Support and contributions

* Please read [CONTRIBUTING.md](CONTRIBUTING.md) before opening an issue.
* Security-related reports: see [SECURITY.md](SECURITY.md).
* Never attach private logs, disk images, Apple system files, card contents or
  credentials to an issue.
