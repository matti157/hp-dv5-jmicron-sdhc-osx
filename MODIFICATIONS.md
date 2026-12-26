# Modifications compared to VoodooSDHCI

Starting point: [VoodooSDHCI](https://github.com/coolstar/VoodooSDHCI), commit `be8dc240a3b979d629660daea0d59c108ea86311`.

Changed files: `VoodooSDHC.cpp`, `VoodooSDHC.h` and `Info.plist`. The other source files are the originals. Part of the difference in `VoodooSDHC.cpp` is only formatting, plus the removal of old functions that nothing called.

The changes were written with AI assistance, compiled on the owner's laptop and tested on its card reader.

## In short

The original driver was made for other readers. This one is for a single chip. It turns that chip on correctly, puts everything back when it stops, never waits forever, and drives the activity light.

## 1. Only one reader is matched

* `IOPCIMatch` is now `0x2382197b`, which means PCI `197b:2382`. It was a pair of Intel IDs.
* `start()` reads the ID again from the chip and stops if it is different.
* PCI `197b:2381`, the other interface of the same reader, is left out on purpose.
* The bundle identifier is now `com.dv5.JMicronSDHC`.
* `Protocol Characteristics` says *Secure Digital*, *Internal*. Without it, `diskutil info -plist` crashes on 10.6 with a `BusProtocol=nil` error.

## 2. Turning the chip on and off

* **Power**: PCI register `0xAE` is OR-ed with `0x47`.
* **Card interface**: controller register `0xC0` is OR-ed with `1`.
* Both values come from the Linux 2.6.32 driver ([copy](reference/sdhci-pci-linux-2.6.32.c)).
* `restorePCI()` puts back the original values, the PCI command register and the power state when the driver stops. The original driver restored nothing.
* `stop()` runs on the driver's own work loop and removes the timer cleanly, so the driver can be unloaded.

## 3. Reading and writing

* All transfers use **SDMA** with a contiguous buffer **below 4 GB**, aligned to 32 KiB. The chip only understands 32-bit addresses. If such a buffer is not available, the driver does not start.
* Large requests are split into pieces of **32 KiB**. The request is completed only when all the pieces are done.
* The driver waits for the end of a transfer by **polling with a limit**: 10,000 checks, 100 µs apart, about one second. An error stops the wait at once. The interrupt line is not used.
* The command and data circuits are reset after every transfer, as this revision of the chip requires.
* Block numbers, lengths and direction are checked before each request.
* Writing is refused if the card is locked, or if the driver was built read-only.

## 4. Starting a card

* The card starts at 400 kHz and then goes to 25 MHz with a 4-bit bus. The clock divider is calculated from what the chip declares, with a guard against division by zero.
* `CMD8` and its answer tell old cards from new ones. `ACMD41` is repeated at most 100 times. Bit 30 of the answer identifies SDHC cards.
* The size is calculated for both formats of the card register (CSD 1 and 2), so the last block is right on SDHC too.
* A card without a valid address (RCA 0) is refused.
* A card inserted while the laptop is on goes through the same steps as one present at startup.
* Waiting for a reset or for the clock always has a limit. The original could wait forever.

## 5. Locks and memory

* Every allocation of memory and locks is checked, and an error undoes what was already done.
* A separate lock protects the card state, which the timer checks every second.
* `free()` releases the register map, the buffer, the locks and the work loop. The original forgot some of them.

## 6. Activity light

Bit 0 of the host control register (`0x28`) turns on just before a transfer and off right after it, also when the transfer fails. The other bits are not touched.

## 7. Log and build options

* The driver logs when it starts, when a card is ready, and when something goes wrong. It never logs the contents of a card.
* `DV5_WRITABLE` enables writing. Without it the build is read-only.
* `DV5ReadOnly` and `DV5TransferMode` in `ioreg` show how the loaded driver was built.

## What was not done

* No firmware was changed or included.
* Memory Stick and xD were not added.
* No special handling was added for a card that stays in the reader during sleep. The reader works after the laptop wakes up, but this specific case was not tested.
* The compiled driver was not rebuilt after the last hardware test, so the published file is the tested one.
