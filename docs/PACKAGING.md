# Release / packaging

Create the release archive for a version:

```sh
sh scripts/package-release.sh 1.0.1
```

The script runs on any POSIX shell with `python3` and standard tools available,
on Linux or macOS. It never installs, never uses SSH, and never touches
`/System/Library/Extensions`.

## What goes into the archive

```
JMicronSDHC-v1.0.1-10.6.8/
  README.md, CHANGELOG.md, CONTRIBUTING.md, SECURITY.md
  LICENSE, MODIFICATIONS.md
  docs/                 INSTALL.md, BUILD.md, LEGAL.md, THIRD_PARTY.md,
                        SOURCE_PROVENANCE.md, PACKAGING.md
  scripts/              build-macos.sh, verify-corresponding-source-macos.sh,
                        package-release.sh, check_source.py
  src/                  the complete corresponding source
  bundle/               the tested, compiled JMicronSDHC.kext
  licenses/             GPL-2.0.txt
  reference/            sdhci-pci-linux-2.6.32.c
  SHA256SUMS            hashes of every file in the archive
```

The whole current history is deliberately **not** included, and neither are
build outputs, editor files or anything listed in `.gitignore`.

## Verification

The script assembles the archive from the working tree, so it reflects exactly
what is committed. After it finishes:

```sh
shasum -a 256 -c SHA256SUMS          # macOS
sha256sum -c SHA256SUMS              # Linux
```

Every line must report `OK`. `SHA256SUMS` covers the sources, the shipped
binary, the plist, the licenses and the documents, so a consumer can verify that
the source they build is the source of the binary they were given.

## Attaching a release

1. Commit the version bump in `CHANGELOG.md` and any source change.
2. Run `sh scripts/package-release.sh <version>`.
3. Verify `SHA256SUMS` inside the extracted archive.
4. Tag the commit `v<version>` and attach `dist/JMicronSDHC-v<version>-10.6.8.tar.gz`.
5. Record the archive's own SHA-256 in the release notes.

The bundle version inside `Info.plist` (`CFBundleVersion`) is kept in sync with
the tested binary rather than with the release tag. At v1.0.0 it is `1.1d1`,
which is the version the tested executable declares.
