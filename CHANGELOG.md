# Changelog

## 1.0.1

* Release packaging fix only: the `v1.0.0` GitHub release was published without
  its archive attached and, being immutable, could not be corrected.
* `v1.0.1` attaches `JMicronSDHC-v1.0.1-10.6.8.tar.gz` as a release asset.
* The kext binary, `Info.plist` and source are unchanged from 1.0.0
  (bundle version stays `1.1d1`; SHA-256 values in the README still apply).

## 1.0.0

* Initial public release for Mac OS X 10.6.8 x86_64.
* JMicron PCI `197b:2382` SD/MMC host support.
* SD 2 GB read/write, reinsertion and reboot validation.
* Owner-reported SDHC 16 GB read/write confirmation.
* Activity LED support visually confirmed on the HP Pavilion dv5-1170el.
* Lion 10.7 support planned only; no Lion build shipped.
