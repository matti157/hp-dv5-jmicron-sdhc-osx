# Installation guide

The quick steps are in the [README](../README.md#-install). This page covers updating, checking, removing and solving problems.

## Contents

1. [Before you start](#1-before-you-start)
2. [Install or update](#2-install-or-update)
3. [Check that it works](#3-check-that-it-works)
4. [Remove the driver](#4-remove-the-driver)
5. [Problems](#5-problems)

## 1. Before you start

* You need Mac OS X 10.6.8 or OS X 10.7.5 with the 64-bit kernel. `uname -m` must print `x86_64`.
* Your reader must be the JMicron `197b:2382`: see [the check in the README](../README.md#-is-it-the-right-driver-for-your-laptop).
* Have a backup, and a way to start the laptop without its internal disk.

To make sure the download is intact, open Terminal in the unpacked folder and run this. Every line must end with `OK`.

```sh
shasum -a 256 -c SHA256SUMS
```

## 2. Install or update

Run everything from the unpacked folder.

1. **If an older copy is installed**, move it to your home folder first:
   ```sh
   sudo mv /System/Library/Extensions/JMicronSDHC.kext ~/JMicronSDHC-old.kext
   ```
2. **Copy the driver** and set owner and permissions:
   ```sh
   sudo cp -R bundle/JMicronSDHC.kext /System/Library/Extensions/
   sudo chown -R root:wheel /System/Library/Extensions/JMicronSDHC.kext
   sudo chmod -R 755 /System/Library/Extensions/JMicronSDHC.kext
   ```
3. **Test it without loading it.** The answer must say that the driver *appears to be loadable*:
   ```sh
   kextutil -n -t /System/Library/Extensions/JMicronSDHC.kext
   ```
4. **Rebuild the driver cache** with the line for your system:
   ```sh
   sudo kextcache -system-mkext               # Snow Leopard 10.6.8
   sudo kextcache -system-prelinked-kernel    # Lion 10.7.5
   ```
5. **Restart.**

## 3. Check that it works

```sh
kextstat | grep JMicronSDHC
grep DV5SDHC /var/log/kernel.log | tail
```

The first command shows that the driver is loaded. The second shows its messages:

| Message | Meaning |
| --- | --- |
| `DV5SDHC: started 197b:2382, ...` | The driver found the reader and turned it on |
| `DV5SDHC: card ready HC=1 blocks=30147584` | A card is ready. `HC=1` is an SDHC card, `HC=0` a standard SD card. Multiply the blocks by 512 to get the size in bytes |
| `DV5SDHC: transfer failed ...` | A read or write went wrong |
| `reset timeout`, `clock timeout`, `CMD... failed` | The reader or the card did not answer |

## 4. Remove the driver

1. Move it out of the system folder. To go back to an older copy, move that one in instead.
   ```sh
   sudo mv /System/Library/Extensions/JMicronSDHC.kext ~/
   ```
2. Rebuild the driver cache, as in step 4 above.
3. Restart.

The driver changes no other file and writes nothing permanent to the hardware.

## 5. Problems

**The card does not appear.** Check that the driver is loaded (section 3), then take the card out and insert it again. If `started` is in the log but `card ready` never appears, try another card of 32 GB or less.

**The card appears but cannot be written.** Look at the LOCK switch on its side. OS X also opens cards in NTFS format as read-only.

**The files are damaged after pulling out the card.** The card was still mounted. Open Disk Utility and use *Repair Disk*. Next time, eject it first.

**`disk0` is not the internal disk any more.** On this laptop, a card that is already inserted at startup can become `disk0`. Run `diskutil list` and read the names before you use any command that writes to a disk.

**There is also a `JMicronATA.kext`.** That is Apple's driver for another JMicron device. Leave it alone.

Still stuck? [Open an issue](https://github.com/matti157/hp-dv5-jmicron-sdhc-osx/issues).
