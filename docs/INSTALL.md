# Installation

This describes how to install the driver on a machine that is already running
Mac OS X 10.6.8. Nothing here happens automatically: every command is run by
you, and no step deletes anything.

## Before you start

* Confirm the reader is the one this driver matches:

  ```sh
  ioreg -p IOService -n J381 -w0 | head -20
  system_profiler SPPCIDataType | grep -A3 -i jmicron
  ```

  You should see PCI ID `197b:2382` (function 0). The alternative function
  `197b:2381` is intentionally not matched.

* Identify your volumes with `diskutil list` **before** doing anything.
  On this hardware the BSD numbering is not stable across boots: a card inserted
  at boot has been observed becoming `disk0` while the internal SSD became
  `disk1`. Never assume `disk0` is the internal disk.

* Keep a rollback path ready. Read the "Disabling / rolling back" section below
  first, and note the current bundle path.

## Install

1. Move any existing copy aside, do not delete it:

   ```sh
   sudo mkdir -p /Users/Shared/sdhc-rollback
   sudo mv /System/Library/Extensions/JMicronSDHC.kext \
           /Users/Shared/sdhc-rollback/JMicronSDHC.kext.$(date +%Y%m%d-%H%M%S) 2>/dev/null || true
   ```

2. Copy the bundle:

   ```sh
   sudo cp -R JMicronSDHC.kext /System/Library/Extensions/
   ```

3. Set ownership and permissions. The tested machine used `root:wheel`,
   directories and the executable `755`, the plist `644`:

   ```sh
   sudo chown -R root:wheel /System/Library/Extensions/JMicronSDHC.kext
   sudo chmod -R 755 /System/Library/Extensions/JMicronSDHC.kext
   sudo chmod 644 /System/Library/Extensions/JMicronSDHC.kext/Contents/Info.plist
   ```

4. Validate the bundle before relying on it. `kextutil -n` checks dependencies
   without loading anything, and `-t` runs the self test:

   ```sh
   kextutil -n -t /System/Library/Extensions/JMicronSDHC.kext
   ```

   `sudo -A` is only needed if the tool asks for privileged access; on the tested
   machine `kextutil -n -t` worked without it. If you do use `sudo`, pass `-A` so
   that a graphical prompt is used instead of a password on the command line.

   You are looking for *appears to be loadable*. On 10.6.8 the libraries in
   `OSBundleLibraries` resolve against the running kernel.

5. Rebuild the kext caches. Either of the following works; the second is the
   one used on the tested machine:

   ```sh
   sudo kextcache -system-caches
   sudo kextcache -system-mkext
   ```

6. Reboot, then verify:

   ```sh
   kextstat | grep -i dv5
   dmesg | grep DV5SDHC
   ```

   A successful start logs a line containing `DV5SDHC: started 197b:2382`. On
   card insertion and after the card initialises, a second line reports the
   capacity in blocks.

7. Insert a card and check it appears:

   ```sh
   diskutil list
   diskutil info -plist /Volumes/<YOUR_CARD>
   ```

   The volume should report the reader as internal and, if the card is not
   write-protected, as writable.

## The LOCK switch

The driver honours the card's physical write-protect switch. `diskutil info`
reports the volume as read-only, and write attempts are refused with
`kIOReturnNotWritable`. Do not force writes on a locked card.

## Removing a card

**Unmount before removing the card.** Ejecting the volume with `diskutil eject`
and then pulling the card is the safe sequence. Pulling a mounted card produces
transfer errors; on the tested machine the reader recovered after the card was
re-inserted, but data loss is still possible, especially when the LOCK switch is
off.

## Disabling / rolling back

The kext does not touch anything outside `/System/Library/Extensions`, and the
driver restores the PCI configuration bits it changed when it is unloaded.
Rollback is therefore the same operation as install, in reverse:

1. Move the bundle out of `/S/L/E` (move, never delete):

   ```sh
   sudo mv /System/Library/Extensions/JMicronSDHC.kext /Users/Shared/sdhc-rollback/
   ```

2. If you have an older bundle, move it back into place instead.
3. Rebuild the caches: `sudo kextcache -system-mkext`.
4. Reboot.

If you kept the kext loaded without rebooting, `sudo kextunload
/System/Library/Extensions/JMicronSDHC.kext` unloads it and restores the PCI
state; reboot if in doubt.

## Do not confuse this driver with `JMicronATA.kext`

`JMicronATA.kext` is a storage controller driver for IDE/ATA on `197b:2368`. It
is unrelated to the card reader and must not be modified, removed or extended to
cover `197b:2381`. Both can be installed at the same time; they bind different
PCI functions.

## Known limitations

* Cards larger than the tested ones: SDXC was never tested, MMC is not
  implemented.
* Sleep/wake was not tested with the reader.
* The maximum bus clock is 25 MHz on a 4-bit bus.
* No performance figure is published.
* One transfer is split into 32 KiB chunks and each chunk is completed by
  polling, so a card that stops responding stalls that request until the
  timeout, not the whole system.
