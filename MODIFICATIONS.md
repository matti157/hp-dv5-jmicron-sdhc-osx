# Modifications relative to upstream VoodooSDHCI

Upstream project: <https://github.com/coolstar/VoodooSDHCI>
Upstream commit used as the base: `be8dc240a3b979d629660daea0d59c108ea86311`
("Add Thinkpad T520 SD card ID. Building project with Xcode 7.")
The upstream commit is **not** PGP-signed; there is no verified signature to
report. The base commit object ID is recorded here so the exact starting point
can be reproduced.

The upstream tree was modified in place for this HP dv5 port. Files changed:
`VoodooSDHC.cpp`, `VoodooSDHC.h`, `Info.plist`. The other six files
(`License.h`, `SDHCI_Register_Map.h`, `SD_Commands.h`, `SD_DataTypes.h`,
`SD_Misc.h`, `sdhci.h`) are unmodified upstream files.

A large part of the file diff is whitespace: the modified `VoodooSDHC.cpp` was
reformatted (tabs to spaces) and several never-called upstream PIO helpers were
dropped. The behavioural changes are the ones listed below.

AI assistance: the changes were developed by the repository owner with
AI-assisted editing and analysis. Everything shipped here was compiled locally
and exercised on real hardware; see the "Verified" column and the test summary
in `README.md`.

## 1. Device binding

| Change | Verified |
| --- | --- |
| `IOPCIMatch` changed from `0x08221180 0x08231180` (Intel) to `0x2382197b`, i.e. PCI `197b:2382`, function 0 of the HP dv5 JMicron reader | Yes, on the tested machine |
| PCI `197b:2381` (the alternative interface of the same controller) deliberately not matched | Yes, by inspection of the shipped plist |
| `CFBundleIdentifier` changed from `VoodooSDHC` to `com.dv5.JMicronSDHC`, and the same ID added to the personality so the personality resolves to this bundle | Yes, kext loads as `com.dv5.JMicronSDHC` |
| Added the `Protocol Characteristics` dictionary (`Secure Digital`, `Internal`) | Yes |

The `Protocol Characteristics` keys are not cosmetic. On 10.6, `diskutil info
-plist` on a volume whose driver reports no bus protocol aborts with a
`BusProtocol=nil` exception. With the keys present the same command works and
reports an internal, writable reader.

## 2. PCI configuration and cleanup

| Change | Verified |
| --- | --- |
| `start()` now casts and validates the provider itself: the class and vendor IDs are re-read from configuration space and the driver refuses to start on anything but `197b:2382` | Yes |
| JMicron power-up sequence taken from the official Linux v2.6.32 `drivers/mmc/host/sdhci-pci.c`: read-modify-write of PCI config byte `0xAE` with `\| 0x47` (PMOS power) | Yes, prints the resulting value at start |
| MMIO byte at controller offset `0xC0` read-modify-write with `\| 1` (MMC interface enable) | Yes |
| The original values of both are saved in `start()` and written back by `restorePCI()`, which also clears the interrupt signallers and `PowerControl` | Yes, the values return to their original state after unload |
| PCI command register bits for memory space and bus master are enabled via `setMemoryEnable`/`setBusMasterEnable` and restored by `restorePCI()` | Yes |
| `stop()` no longer tears down the work loop from an arbitrary thread: it runs `stopAction()` through the work loop, cancels and releases the timer event source, and restores the PCI state | Yes, clean unload |

Upstream restored nothing: whatever it changed in PCI config space stayed
changed for the rest of the boot.

## 3. Transfer engine

| Change | Verified |
| --- | --- |
| All transfers go through `sdma_access()` using SDMA | Yes |
| SDMA buffer allocated with `inTaskWithPhysicalMask(kernel_task, kIODirectionInOut \| kIOMemoryPhysicallyContiguous, 65536, 0xffffffffULL)`, i.e. physically contiguous and **below 4 GiB**, then aligned so that the first segment used by the controller starts on a 32 KiB boundary. `start()` fails if the result would cross 4 GiB | Yes, on a machine whose kernel is x86_64 |
| Maximum transfer per command is 32 KiB (`BlockSize = 512 \| 0x3000`), so the block count register never exceeds what the hardware was tested with | Yes |
| Completion uses **bounded polling** (`waitIntStatus`, 10000 iterations of 100 us) and error interrupts abort the wait. The controller's interrupt line is not used for data completion | Yes |
| `doAsyncReadWrite` splits a request larger than 32 KiB into 32 KiB chunks with `IOSubMemoryDescriptor::withSubRange`, bounds checks block and count against `maxBlock` and the descriptor length, and completes the request only after all chunks succeeded | Yes, multi-megabyte reads and writes |
| `sdma_access()` rejects a write when the card's LOCK switch is set, and, in a read-only build, rejects every write | Yes, LOCK respected and reported |
| `CMD`/`DAT` circuits are reset after every request (SDHCI revision 0 requirement), and the LED is switched off on every return path | Yes |
| Read/write direction validated; unexpected direction returns `kIOReturnBadArgument` instead of proceeding | Yes |

## 4. Card initialisation

| Change | Verified |
| --- | --- |
| Clock setup rewritten (`calcClock`): the base clock is derived from the capabilities register, the smallest usable divider for the requested frequency is selected, and the internal clock is polled to stability with a bounded loop instead of an unbounded wait | Yes, 400 kHz for init and 25 MHz for transfers |
| Division-by-zero guard on the base clock and on the requested frequency | Yes |
| `Reset()` returns a result: bounded polling with an `IOLog` on timeout, instead of spinning indefinitely | Yes |
| `SD_SEND_IF_COND` (CMD8) is sent and its `0x1aa` echo validated; voltage and capacity arguments are chosen accordingly (`0x40ff8000` for v2 cards, `0x00ff8000` otherwise) | Yes |
| `SD_APP_OP_COND` (ACMD41) retried in a bounded loop, and `HC` (high capacity) taken from bit 30 | Yes |
| `maxBlock` derived from the CSD for both CSD version 1 and version 2, so the SDHC "last block" is correct | Yes; exercised with the 2 GB card, and owner-reported with a 16 GB SDHC card |
| RCA 0 rejected (an unset RCA would send commands to the wrong relative address) | Yes |
| Card-insert and write-protect state read from `PresentState` only after a successful reset and re-init | Yes |
| `reportMediaState` performs the full re-init on insertion, so a card inserted while running is recognised the same way as a card present at boot | Yes |
| Error status registers cleared between the probe step and the init sequence | Yes |

## 5. Concurrency and lifecycle

| Change | Verified |
| --- | --- |
| The `lock` wrapper's `init()` returns a result and the allocation failure is propagated instead of being ignored | Yes |
| `sdmaCond` and `mediaStateLock` allocation checked in `start()` | Yes |
| Media-state polling is serialised by `mediaStateLock` in addition to the controller lock | Yes |
| `free()` releases the register map, the SDMA buffer, both locks and the work loop, and calls `restorePCI()`; upstream leaked several of these | Yes |
| Timer event source verified after creation and before adding it to the work loop; partial failures unwind | Yes |
| `handleTimer` and the interrupt handlers are null-safe | Yes |

## 6. Activity LED

The LED next to the HP card reader is driven by the standard SDHCI host control
register, offset `0x28`, bit 0 (`LedControl`).

| Change | Verified |
| --- | --- |
| `LEDControl(0, true)` immediately before the read/write command in `sdma_access()`, `LEDControl(0, false)` right after the `CMD`/`DAT` reset, before every success and error return of the transfer | Yes, visually confirmed on the tested machine |
| All other host control bits are preserved: the helper only manipulates bit 0 of the register | Yes |

The LED therefore follows real transfers and goes dark between them. It was
verified that it lights during reads and turns off during pauses.

## 7. Diagnostics

| Change | Verified |
| --- | --- |
| One `IOLog` line on successful start reporting PCI ID, present state, capabilities, host version and both the PMOS and MMC values | Yes |
| One `IOLog` line when a card finishes initialising, reporting high-capacity and block count | Yes |
| `IOLog` on clock timeout, reset timeout, failed CMD, and failed transfer with status and error registers | Yes |
| Per-command tracing, register dumps and the upstream debug logging are compiled out and stayed out | Yes, by inspection of the shipped binary |

Nothing in the log path prints card data, file contents, keys or credentials.

## 8. Build-time options

| Change | Verified |
| --- | --- |
| `DV5_WRITABLE` disables `READONLY_DRIVER`: without it, every write is refused and `DV5ReadOnly` is published as an ioreg property | Yes |
| `DV5TransferMode` property published for diagnostics | Yes |

## What was deliberately *not* done

* PCI `197b:2381` was not added to the match list.
* No firmware was flashed and no controller firmware is shipped.
* Interrupt-driven transfers were not adopted; the implementation still polls
  with a bound, which is what the tested machine has been validated with.
* Memory Stick / xD paths were not written.
* The upstream `me.jpg` icon and the private Xcode project files are not part of
  this package.
* The shipped binary was not rebuilt after the last hardware test, so that the
  published hashes and the tested hashes stay identical.
