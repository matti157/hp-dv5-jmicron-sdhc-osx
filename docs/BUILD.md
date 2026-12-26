# Building

You do not need this to use the driver: a ready-made one is in every release.

## What you need

A Mac with **Xcode 4.2** and the **Mac OS X 10.6 SDK**. There is no Linux build: the driver needs Apple's headers and linker.

If your tools are not in the usual place, set these variables:

| Tool | Default path | Variable |
| --- | --- | --- |
| SDK | `/Developer/SDKs/MacOSX10.6.sdk` | `OSX_SDK` |
| Compiler | `/Developer/usr/bin/clang` | `MAC_CC` |
| Linker | `/Developer/usr/bin/ld` | `MAC_LD` |

## Build

```sh
sh scripts/build-macos.sh writable   # normal driver, like the released one
sh scripts/build-macos.sh            # read-only driver, for safe experiments
```

The read-only version refuses every write, so a bug cannot damage a card. To see which version is loaded, look at `DV5ReadOnly` in the output of `ioreg -l`.

The result is `build/JMicronSDHC.kext`. The script writes only in `build/`, installs nothing, and stops if that driver already exists: move `build/` away before building again.

## Try it without installing

```sh
sudo cp -R build/JMicronSDHC.kext /tmp/
sudo chown -R root:wheel /tmp/JMicronSDHC.kext
kextutil -n -t /tmp/JMicronSDHC.kext      # check only, nothing is loaded
sudo kextutil -t /tmp/JMicronSDHC.kext    # load it until the next restart
```

OS X only loads drivers that belong to `root:wheel`, which is why the copy is needed. If another version of the driver is already loaded, unload it first with `sudo kextunload -b com.dv5.JMicronSDHC`.

To install your build, follow the [installation guide](INSTALL.md) with this kext instead of the one in `bundle/`.

## Check your changes

```sh
python3 scripts/check_source.py                       # any computer; also runs on GitHub
sh scripts/verify-corresponding-source-macos.sh       # on the Mac, needs Python 3: checks the files, then rebuilds
```

Your build will probably not be byte-for-byte identical to the released one, because the result depends on the exact version of the tools.

## Make a release

1. Describe the changes in `CHANGELOG.md` and commit.
2. Run `sh scripts/package-release.sh <version>`. The archive appears in `dist/`, with the driver, the full source, the documents and a `SHA256SUMS` file.
3. Tag the commit `v<version>`, attach the archive to the release and write its SHA-256 in the notes.

If the driver itself changes, also update the expected checksums in `scripts/check_source.py`, `scripts/verify-corresponding-source-macos.sh` and [SOURCES.md](SOURCES.md).

The release number and the version inside the kext are separate. The kext still says `1.1d1`, because the compiled file has not changed since it was tested.
