# Third-party components and attribution

## VoodooSDHCI

The driver is a modified version of **VoodooSDHCI**, published by Voodoo Labs.

* Upstream: <https://github.com/coolstar/VoodooSDHCI>
* Base commit: `be8dc240a3b979d629660daea0d59c108ea86311` (not PGP-signed)
* License: GNU General Public License, version 2 or any later version

Copyright notices retained in `src/License.h` and reproduced here:

```
Copyright 2009 Voodoo Labs
Created by james francis toy iv, 18 April 2009
Previously worked on by: Forest Godfrey, type11, Reggie McMurtrey
```

Original Linux code copyrights carried by upstream:

```
Copyright (C) 2005-2007 Pierre Ossman, All Rights Reserved.
Copyright (C) 2002 Hewlett-Packard Company
```

Acknowledgements carried by upstream:

```
Many thanks to Alessandro Rubini and Jonathan Corbet!
Based strongly on code by:
Author: Yong-iL Joh <tolkien@mizi.com>
Author: Andrew Christian, 15 May 2002
```

## Linux kernel `sdhci-pci.c`

`reference/sdhci-pci-linux-2.6.32.c` is a read-only copy of
`drivers/mmc/host/sdhci-pci.c` from the official Linux kernel tag `v2.6.32`,
licensed GPL-2.0. It is included for reference only: it is not compiled, not
linked, and contributes no code to the shipped binary beyond the two register
values described in `MODIFICATIONS.md` (PCI config byte `0xAE |= 0x47` and MMIO
byte `0xC0 |= 1`), which are facts about the hardware, not expressive code.

* Kernel repository: <https://github.com/torvalds/linux>
* Blob hash verified against the official GitHub API:
  `e0356644d1aa4592faa28ccccb485d5cab944087`

## This port

```
Copyright (C) 2026 Mattia (GitHub: matti157)
AI-assisted editing and analysis, developed and tested on the owner's hardware.
```

Released under GPL-2.0-or-later, the same license as upstream. See `LICENSE` and
`licenses/GPL-2.0.txt`.

## GNU General Public License

`licenses/GPL-2.0.txt` is the verbatim text of GNU GPL version 2, as published
by the Free Software Foundation. The copy included here was taken from a local
verified upstream source checkout; its contents were verified to be the full
verbatim license text:

* first line: `GNU GENERAL PUBLIC LICENSE`
* second line: `Version 2, June 1991`
* address line: `51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA`
* 339 lines, ending with the "How to Apply These Terms to Your New Programs"
  section and the `Gnomovision` sample notice.

The authoritative source is the Free Software Foundation:
<https://www.gnu.org/licenses/old-licenses/gpl-2.0.txt>. If you want the license
text from that source instead, it is textually identical to the copy shipped
here.

## Apple

No Apple source code, header, SDK file, system binary, kernel binary, kext or
firmware is redistributed in this package. The project builds against the Mac OS
X 10.6 SDK that ships with Xcode; that SDK is not included. "Mac OS X", "OS X"
are trademarks of Apple Inc.  "Lion" is a product name of Apple Inc.;
no Lion build is offered by this project.

## Trademarks

HP, Pavilion and Jmicron are trademarks of their respective owners. This
project is independent and unaffiliated.
