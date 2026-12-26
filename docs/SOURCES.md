# Sources and licenses

## Where the files come from

| Files | Origin |
| --- | --- |
| `src/VoodooSDHC.cpp`, `src/VoodooSDHC.h`, `src/Info.plist` | VoodooSDHCI, modified for this reader ([what changed](../MODIFICATIONS.md)) |
| `src/License.h`, `src/SDHCI_Register_Map.h`, `src/SD_Commands.h`, `src/SD_DataTypes.h`, `src/SD_Misc.h`, `src/sdhci.h` | VoodooSDHCI, unchanged |
| `bundle/JMicronSDHC.kext` | Compiled from `src/` with Xcode 4.2 and the 10.6 SDK (`writable` build) |
| `reference/sdhci-pci-linux-2.6.32.c` | Linux 2.6.32, `drivers/mmc/host/sdhci-pci.c`. Not compiled: it documents how the chip is turned on |
| `licenses/GPL-2.0.txt` | Text of the GNU GPL version 2 |

* **VoodooSDHCI**: <https://github.com/coolstar/VoodooSDHCI>, commit `be8dc240a3b979d629660daea0d59c108ea86311` (not signed by its author).
* **Linux file**: Git blob `e0356644d1aa4592faa28ccccb485d5cab944087`, compared with the official repository.

## Checksums of the driver

The compiled file is exactly the one that was tested. It has not been rebuilt since, and it is the same in v1.0.0, v1.0.1 and in the Snow Leopard and Lion sticks.

| File in `JMicronSDHC.kext/Contents/` | Checksum |
| --- | --- |
| `MacOS/VoodooSDHC` | SHA-256 `498a63c0e2e09ff14eeefd618c2ba80cd72f35cb119b632aa0dde2791c80bde5` |
| `MacOS/VoodooSDHC` | MD5 `35da16bf22d220dd347bc3637341ae42` |
| `Info.plist` | MD5 `f59749e367357e4c100f423738f8acdc` |

## License

The driver is released under the **GNU General Public License, version 2 or any later version**, like VoodooSDHCI. You can use it, change it and share it. If you share it, keep the same license and make the source available. There is no warranty. Full text: [LICENSE](../LICENSE).

## Copyright

This port:

```
Copyright (C) 2026 Mattia (GitHub: matti157)
Developed with AI-assisted editing and analysis, tested on the owner's laptop.
```

VoodooSDHCI, from `src/License.h`:

```
Copyright 2009 Voodoo Labs
Created by james francis toy iv, 18 April 2009
Previously worked on by: Forest Godfrey, type11, Reggie McMurtrey
```

Linux code used by VoodooSDHCI:

```
Copyright (C) 2005-2007 Pierre Ossman, All Rights Reserved.
Copyright (C) 2002 Hewlett-Packard Company
```

VoodooSDHCI also thanks Alessandro Rubini and Jonathan Corbet, and is based on code by Yong-iL Joh and Andrew Christian.

## Legal notes

* This is an independent hobby project. HP, JMicron, Apple and Voodoo Labs are not involved and do not endorse it. Their names and trademarks belong to them and are used only to describe hardware and software.
* No Apple file is included: no code, SDK, kext or firmware.
* Installing OS X on a computer not made by Apple may conflict with Apple's license terms. That is the responsibility of the person who does it.
* The driver does not collect or send anything. It only reads and writes the card you insert.

If you think something here infringes your rights, please open an issue without attaching the material, or use the private route in [SECURITY.md](../SECURITY.md).
