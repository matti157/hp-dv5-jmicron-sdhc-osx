# Contributing

Reports from other laptops with the JMicron `197b:2382` reader are very welcome, also if everything works.

## Report a problem

[Open an issue](https://github.com/matti157/hp-dv5-jmicron-sdhc-osx/issues/new/choose) with:

* laptop model and OS X version;
* PCI ID of the reader ([how to find it](README.md#-is-it-the-right-driver-for-your-laptop));
* type and size of the card;
* what you did, what you expected and what happened;
* the `DV5SDHC` lines of the log: `grep DV5SDHC /var/log/kernel.log | tail -20`.

Please do not attach complete logs, files from the card, disk images, Apple files or passwords.

## Propose a change

For a big change, open an issue first so we can talk about it. Keep each pull request about one thing, and leave the original license notices in place.

Before sending it, run:

```sh
python3 scripts/check_source.py
sh -n scripts/build-macos.sh scripts/verify-corresponding-source-macos.sh scripts/package-release.sh
```

If you change the driver, say on which laptop and with which cards you tried it. See [Building](docs/BUILD.md).
