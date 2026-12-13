# Legal notes

## Nature of the project

This is a **hobby project**, provided **as is**, without warranty of any kind.
It was written to solve one person's problem on one laptop. It is not a product,
it is not supported commercially, and no one is obliged to fix it.

The author is **not affiliated with** HP, Jmicron Technology, Apple Inc.,
Voodoo Labs, or the upstream VoodooSDHCI authors. The names of those parties
appear here only to describe the hardware and to give proper attribution.

## License

The driver source and the published binary are distributed under the **GNU
General Public License, version 2 or any later version**, inherited from
upstream VoodooSDHCI. See `LICENSE` and `licenses/GPL-2.0.txt`.

This means, in particular:

* you may use, study, modify and redistribute the driver;
* if you redistribute it, or a modified version, you must pass on the same
  license and make the corresponding source available;
* there is no warranty.

The corresponding source of the shipped binary is the `src/` directory of this
package. `docs/SOURCE_PROVENANCE.md` explains exactly which files were changed.

## Apple software and terms

Using this driver requires a working installation of Mac OS X. That operating
system is **not** distributed here, and nothing in this package grants any right
to it. Installing or running Mac OS X on non-Apple hardware may conflict with
the Apple software licence terms for that copy of the operating system. That is
the responsibility of the person who installs it. This package does not include,
circumvent, or patch any Apple software; it does not include any Apple file, key,
or firmware.

No Apple source code, Apple SDK content, Apple kernel binary, Apple kext or
Apple firmware is redistributed in this package.

## Hardware

The kext writes two documented register values on the JMicron controller of the
tested laptop, and restores them on unload:

* PCI configuration byte `0xAE`, OR-ed with `0x47` (PMOS power);
* an MMIO byte at controller offset `0xC0`, OR-ed with `1` (MMC interface).

Both are read-modify-write operations that preserve every other bit, and both
are reverted by `restorePCI()` when the driver stops. No firmware is flashed, no
EEPROM or BIOS settings are modified, and no serial number, MAC address or
device-unique identifier is read or stored.

## Data

The driver is a block storage driver. It reads and writes the media you insert.
It does not interpret, transmit, log or copy file contents. Nothing in the driver
writes to the network, and the driver has no networking dependency.

The tests described in `README.md` created one file on the test card and removed
it again, with the owner's authorisation. No card content is published here.

## What this package deliberately does not contain

* No private logs, no kernel logs, no dmesg output.
* No credentials, passwords, keys or network identifiers.
* No card images, no disk images of any machine.
* No photo, icon or document whose copyright was not verified.
* No private Xcode project files, user settings or personal paths.
* No Apple SDK files, Apple kexts, kernel binaries or firmware.
* No third-party binary other than the kext built from the sources in `src/`.

## Reporting

If you believe something in this package infringes a right you hold, please open
an issue without attaching the disputed material, or use the private
vulnerability reporting route described in `SECURITY.md` for confidential
matters.
