# Contributing

Open an issue before proposing a major change. Preserve upstream license notices and keep pull requests focused.

Include laptop model, PCI ID/subsystem, exact OS X version/build, architecture, card type/capacity, temporary or installed loading, and a minimal redacted reproduction. Never attach card contents, disk images, Apple system bundles, complete logs, passwords or private identifiers.

Before a pull request:

```sh
python3 scripts/check_source.py
sh -n scripts/build-macos.sh scripts/verify-corresponding-source-macos.sh scripts/package-release.sh
```

Lion 10.7 support is not present; it requires a separate ABI review and tested build.
