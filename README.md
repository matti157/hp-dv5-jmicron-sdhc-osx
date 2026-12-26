# HP dv5 SD card reader driver for OS X

This driver makes the built-in SD card reader of the **HP Pavilion dv5** work on **Mac OS X 10.6.8 Snow Leopard** and **OS X 10.7.5 Lion**. Insert a card and it appears in the Finder. The light next to the slot turns on while data is moving.

> 💡 **Did you install OS X with the [Snow Leopard](https://github.com/matti157/osx-snow-leopard-on-hp-DV5) or [Lion](https://github.com/matti157/osx-lion-on-hp-DV5) stick?** Then you already have this driver. There is nothing to do here.

## ✅ What works

| Feature | Status |
| --- | --- |
| Reading and writing SD and SDHC cards | ✅ Works (2 GB SD, 16 GB SDHC) |
| Inserting, ejecting and reinserting a card | ✅ Works |
| Activity light | ✅ Works |
| LOCK switch on the card | ✅ Respected: a locked card is read-only |
| Loading at startup | ✅ Works |
| Card left in the reader during sleep | ❔ Not tested |
| SDXC cards (more than 32 GB) | ❔ Not tested |
| MMC, Memory Stick, xD | ❌ Not supported |

Tested on one laptop, an **HP Pavilion dv5-1170el**, with the 64-bit kernel. Most tests were done on 10.6.8. On 10.7.5 the same file loads at startup, and the owner confirmed that the reader works.

## 🔍 Is it the right driver for your laptop?

It only works with the JMicron reader that has the PCI ID `197b:2382`. To check, open Terminal and run:

```sh
ioreg -l -w0 | grep 'pci197b,2382'
```

If you see one or more lines, you have the same reader. If nothing appears, this driver will not do anything on your laptop. Other laptops with this reader might work, but none has been tested.

## 🚀 Install

⚠️ This is a kernel driver: have a backup, and a way to start the laptop if something goes wrong.

1. Download `JMicronSDHC-v1.0.1-10.6.8.tar.gz` from the [latest release](https://github.com/matti157/hp-dv5-jmicron-sdhc-osx/releases/latest). It is good for Lion too, despite the name. Safari on these systems is too old for GitHub, so use another computer and copy the file with a USB stick.
2. Double-click the file to unpack it. Then open Terminal, type `cd ` with a space after it, drag the unpacked folder onto the window and press Enter.
3. Copy the driver and set its permissions:
   ```sh
   sudo cp -R bundle/JMicronSDHC.kext /System/Library/Extensions/
   sudo chown -R root:wheel /System/Library/Extensions/JMicronSDHC.kext
   sudo chmod -R 755 /System/Library/Extensions/JMicronSDHC.kext
   ```
4. Rebuild the driver cache with the line for your system:
   ```sh
   sudo kextcache -system-mkext               # Snow Leopard 10.6.8
   sudo kextcache -system-prelinked-kernel    # Lion 10.7.5
   ```
5. Restart and insert a card. 🎉

Updating, removing the driver, or the card does not appear? See the [installation guide](docs/INSTALL.md).

## 💳 Using it

Always **eject the card in the Finder before pulling it out**, as with a USB stick. Pulling out a mounted card can damage the files on it.

## 🔧 How it works

Snow Leopard has no driver for this reader. Apple's `AppleSDXC` only handles a Broadcom chip, and `JMicronATA` handles a different JMicron device.

The reader follows the standard SD host interface (SDHCI), but it also needs two JMicron-specific settings that a generic driver does not know. This driver:

1. **Turns the card slot on**, by setting bits in PCI register `0xAE` and controller register `0xC0`. It puts the original values back when it is unloaded.
2. **Looks for a card every second** and starts it at 400 kHz, then switches to 25 MHz with 4 data lines.
3. **Moves data in pieces of up to 32 KiB** with DMA, through a buffer below 4 GB because the chip only understands 32-bit addresses.
4. **Gives up after about one second** if the card stops answering, instead of freezing the system.

The laptop shows the same reader twice, as `197b:2381` and `197b:2382`. The driver uses only the second one, because the two must not be used together.

It is based on [VoodooSDHCI](https://github.com/coolstar/VoodooSDHCI). Every change is listed in [MODIFICATIONS.md](MODIFICATIONS.md).

## 📚 More

| Document | Contents |
| --- | --- |
| [Installation guide](docs/INSTALL.md) | Update, check, remove, solve problems |
| [Building](docs/BUILD.md) | Compile the driver with Xcode 4.2, make a release |
| [Modifications](MODIFICATIONS.md) | What changed compared to VoodooSDHCI |
| [Sources and licenses](docs/SOURCES.md) | Origin of every file, checksums, copyright |
| [Changelog](CHANGELOG.md) | Versions |
| [Contributing](CONTRIBUTING.md) | How to report a problem or propose a change |

Related: [Wi-Fi driver with touch button for the same laptop](https://github.com/matti157/hp-dv5-osx-intel-wifi-airport-with-touch-button).

## 🙏 Credits and license

Thanks to **Voodoo Labs** and the authors of VoodooSDHCI, and to the Linux developers whose SDHCI driver showed how to turn this chip on.

License: **GNU GPL version 2 or later**, like the original ([LICENSE](LICENSE)). A hobby project, provided as is and without warranty. HP, JMicron and Apple are not involved, and no Apple software is included.
