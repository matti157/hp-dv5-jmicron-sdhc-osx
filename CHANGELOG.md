# Changelog

## Documentation update, December 2026

* All the documents were rewritten to be shorter and easier to follow.
* **Lion:** the driver of v1.0.1 also works on OS X 10.7.5. It is the same file, no new build is needed.
* **Sleep:** the owner confirmed that the reader works after the laptop wakes up.
* The installation commands now use the right path inside the release archive.
* **Snow Leopard:** the cache command now includes `-local-root`. Without it the startup cache held every installed driver, about 47 MB instead of 10.

The driver has not changed.

## 1.0.1

* Attached the release archive, which was missing from v1.0.0.
* Same driver and same source as 1.0.0.

## 1.0.0

* First public version, tested on Mac OS X 10.6.8.
* Reads and writes SD and SDHC cards on the JMicron `197b:2382` reader.
* The activity light works.
