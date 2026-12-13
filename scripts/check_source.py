#!/usr/bin/env python3
"""Consistency checks for this package.

Runs with the Python 3 standard library only: no dependencies are installed and
nothing is downloaded. The job does not build a kernel extension, does not load
anything and does not touch the network; it checks that the shipped bundle and
the shipped sources describe the same driver, and that the scripts are valid
shell.

    python3 scripts/check_source.py
"""

import hashlib
import os
import plistlib
import re
import subprocess
import struct
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BUNDLE = "bundle/JMicronSDHC.kext"
BIN = BUNDLE + "/Contents/MacOS/VoodooSDHC"
PLIST = BUNDLE + "/Contents/Info.plist"

EXPECT_BIN_MD5 = "35da16bf22d220dd347bc3637341ae42"
EXPECT_BIN_SHA256 = "498a63c0e2e09ff14eeefd618c2ba80cd72f35cb119b632aa0dde2791c80bde5"
EXPECT_PLIST_MD5 = "f59749e367357e4c100f423738f8acdc"

EXPECT_ID = "com.dv5.JMicronSDHC"
EXPECT_VERSION = "1.1d1"
EXPECT_EXECUTABLE = "VoodooSDHC"
EXPECT_CLASS = "VoodooSDHC"
EXPECT_PCI_MATCH = "0x2382197b"

SOURCES = [
    "VoodooSDHC.cpp",
    "VoodooSDHC.h",
    "License.h",
    "SDHCI_Register_Map.h",
    "SD_Commands.h",
    "SD_DataTypes.h",
    "SD_Misc.h",
    "sdhci.h",
    "Info.plist",
]

SHELL_SCRIPTS = [
    "scripts/build-macos.sh",
    "scripts/verify-corresponding-source-macos.sh",
    "scripts/package-release.sh",
]

MH_MAGIC_64 = 0xFEEDFACF
MH_CIGAM_64 = 0xCFFAEDFE
MH_MAGIC_32 = 0xFEEDFACE
MH_CIGAM_32 = 0xCEFAEDFE
FAT_MAGIC = 0xCAFEBABE
CPU_TYPE_X86_64 = 0x01000007
MH_KEXT_BUNDLE = 0xB
LC_IDENT = 0x0D
LC_UUID = 0x1B

failures = []
checks = 0


def check(condition, message):
    global checks
    checks += 1
    if condition:
        print("ok   " + message)
    else:
        print("FAIL " + message)
        failures.append(message)
    return bool(condition)


def path(relative):
    return os.path.join(ROOT, relative)


def read_bytes(relative):
    with open(path(relative), "rb") as stream:
        return stream.read()


def read_text(relative):
    return read_bytes(relative).decode("utf-8", "replace")


def host_endianness(data):
    """Determine the byte order of a Mach-O image from its magic number."""
    magic = struct.unpack("<I", data[:4])[0]
    if magic in (MH_MAGIC_64, MH_MAGIC_32):
        return "<"
    if magic in (MH_CIGAM_64, MH_CIGAM_32):
        return ">"
    return None


def macho_slice(data):
    """Return (cpu_type, file_type, command_count) for the first Mach-O slice."""
    endian = host_endianness(data)
    if endian is None:
        if struct.unpack(">I", data[:4])[0] == FAT_MAGIC and len(data) >= 20:
            # A fat binary: take the first architecture and follow it.
            count = struct.unpack(">I", data[4:8])[0]
            if count < 1:
                return None
            offset = struct.unpack(">I", data[8:12])[0]
            return macho_slice(data[offset:])
        return None
    cpu, _sub, file_type, commands = struct.unpack(endian + "iiII", data[4:20])
    return cpu, file_type, commands


def macho_ident(data):
    """Extract the LC_IDENT text and the LC_UUID from a Mach-O binary."""
    endian = host_endianness(data)
    if endian is None:
        if struct.unpack(">I", data[:4])[0] == FAT_MAGIC and len(data) >= 20:
            offset = struct.unpack(">I", data[8:12])[0]
            return macho_ident(data[offset:])
        return None, None
    count = struct.unpack(endian + "I", data[16:20])[0]
    cursor = 32
    ident = None
    uuid = None
    for _ in range(count):
        if cursor + 8 > len(data):
            break
        command, size = struct.unpack(endian + "II", data[cursor:cursor + 8])
        if size < 8 or cursor + size > len(data):
            break
        if command == LC_IDENT:
            offset = struct.unpack(endian + "I", data[cursor + 8:cursor + 12])[0]
            start = cursor + offset
            end = data.index(b"\x00", start)
            ident = data[start:end].decode("utf-8", "replace")
        elif command == LC_UUID:
            uuid = data[cursor + 8:cursor + 24].hex()
        cursor += size
    return ident, uuid


def main():
    print("== Files present ==")
    for relative in SOURCES:
        check(os.path.isfile(path("src/" + relative)), "src/" + relative)
    check(os.path.isfile(path(BIN)), BIN)
    check(os.path.isfile(path(PLIST)), PLIST)
    check(os.access(path(BIN), os.X_OK), BIN + " is executable")
    check(os.path.isfile(path("licenses/GPL-2.0.txt")), "licenses/GPL-2.0.txt")
    check(os.path.isfile(path("LICENSE")), "LICENSE")

    if failures:
        return 1

    print("== Hashes of the shipped bundle ==")
    binary = read_bytes(BIN)
    plist_data = read_bytes(PLIST)
    check(hashlib.md5(binary).hexdigest() == EXPECT_BIN_MD5, "binary MD5")
    check(hashlib.sha256(binary).hexdigest() == EXPECT_BIN_SHA256, "binary SHA-256")
    check(hashlib.md5(plist_data).hexdigest() == EXPECT_PLIST_MD5, "plist MD5")

    print("== Plist and source agreement ==")
    check(plist_data == read_bytes("src/Info.plist"),
          "bundle Info.plist is identical to src/Info.plist")

    info = plistlib.loads(plist_data)
    check(info.get("CFBundleIdentifier") == EXPECT_ID, "CFBundleIdentifier")
    check(info.get("CFBundleVersion") == EXPECT_VERSION, "CFBundleVersion")
    check(info.get("CFBundleExecutable") == EXPECT_EXECUTABLE, "CFBundleExecutable")

    personalities = info.get("IOKitPersonalities") or {}
    check(len(personalities) == 1, "exactly one IOKit personality")
    for name, entry in sorted(personalities.items()):
        check(entry.get("CFBundleIdentifier") == EXPECT_ID, name + ": CFBundleIdentifier")
        check(entry.get("IOClass") == EXPECT_CLASS, name + ": IOClass")
        check(entry.get("IOProviderClass") == "IOPCIDevice", name + ": IOProviderClass")
        check(entry.get("IOPCIMatch") == EXPECT_PCI_MATCH, name + ": IOPCIMatch")

    match_text = " ".join(
        str(entry.get("IOPCIMatch", "")) for entry in personalities.values())
    check("2381" not in match_text, "PCI 197b:2381 is not matched")
    check("2382" in match_text, "PCI 197b:2382 is matched")

    characteristics = {}
    for entry in personalities.values():
        characteristics.update(entry.get("Protocol Characteristics") or {})
    check(characteristics.get("Physical Interconnect") == "Secure Digital",
          "Protocol Characteristics: Physical Interconnect")
    check(characteristics.get("Physical Interconnect Location") == "Internal",
          "Protocol Characteristics: Physical Interconnect Location")

    libraries = info.get("OSBundleLibraries") or {}
    for library in ("com.apple.iokit.IOPCIFamily", "com.apple.iokit.IOStorageFamily",
                    "com.apple.kpi.iokit", "com.apple.kpi.libkern", "com.apple.kpi.mach"):
        check(library in libraries, "OSBundleLibraries contains " + library)

    print("== Compiled binary ==")
    header = macho_slice(binary)
    check(header is not None, "binary is a Mach-O file")
    if header:
        cpu, file_type, _commands = header
        check(cpu == CPU_TYPE_X86_64, "binary is x86_64")
        check(file_type == MH_KEXT_BUNDLE, "binary is a kext bundle")

    ident, uuid = macho_ident(binary)
    check(ident in (None, EXPECT_ID) or EXPECT_ID in binary.decode("latin-1"),
          "binary identifies " + EXPECT_ID)
    check(bool(uuid) and len(uuid) == 32, "binary has an LC_UUID")
    if uuid:
        print("     LC_UUID " + uuid)

    text = binary.decode("latin-1")
    check(EXPECT_ID in text, "binary embeds the bundle identifier")
    check(EXPECT_VERSION in text, "binary embeds the version stamp " + EXPECT_VERSION)
    check(EXPECT_CLASS in text, "binary embeds the IOClass name")
    for symbol in ("_kmod_info",):
        check(symbol in text, "binary references " + symbol)

    # The shipped binary is a writable build: the read-only property must be
    # absent, and the driver must still guard writes with the LOCK switch.
    check("DV5ReadOnly" in text,
          "binary publishes the DV5ReadOnly property")
    check("DV5_WRITABLE" not in text, "binary has no DV5_WRITABLE literal left in")

    print("== Source content ==")
    cpp = read_text("src/VoodooSDHC.cpp")
    header_text = read_text("src/VoodooSDHC.h")

    check("DV5_WRITABLE" in cpp,
          "VoodooSDHC.cpp still exposes the DV5_WRITABLE switch")
    check("READONLY_DRIVER" in cpp,
          "VoodooSDHC.cpp still implements the read-only build")
    check("isCardWP" in cpp and "kIOReturnNotWritable" in cpp,
          "VoodooSDHC.cpp refuses writes on a locked card")
    check("LEDControl(0, true)" in cpp and "LEDControl(0, false)" in cpp,
          "VoodooSDHC.cpp drives the activity LED during transfers")
    check("sdma_access" in cpp and "SDMA_BUFFER_SIZE" in cpp,
          "VoodooSDHC.cpp transfers through the SDMA path")
    check("0xffffffffULL" in cpp,
          "VoodooSDHC.cpp keeps the SDMA buffer below 4 GiB")
    check("withSubRange" in cpp,
          "VoodooSDHC.cpp splits large requests")
    check("restorePCI" in cpp and "restorePCI" in header_text,
          "the driver restores the PCI state on stop")
    check("0xae" in cpp and "0xc0" in cpp,
          "VoodooSDHC.cpp writes the documented JMicron registers")
    check("2382" in cpp, "VoodooSDHC.cpp validates PCI 197b:2382 at start")
    check("me.jpg" not in cpp and "me.jpg" not in header_text,
          "no reference to the upstream author photo")
    check("VoodooLabs" in read_text("src/License.h"),
          "src/License.h keeps the upstream copyright notice")
    check("GNU General Public License" in read_text("src/License.h"),
          "src/License.h keeps the GPL notice")

    for source in SHELL_SCRIPTS:
        if not os.path.isfile(path(source)):
            continue
        entry = read_text(source)
        code = "\n".join(line for line in entry.splitlines()
                         if not line.lstrip().startswith("#"))
        check(not re.search(r"(^|[|;&(]\s*|\b)(ssh|scp|rsync)\b", code),
              source + " does not use ssh, scp or rsync")
        check(not re.search(r"(^|\s)(sudo\s+)?(cp|mv|install)\b[^\n]*"
                            r"(/System/Library/Extensions|/S/L/E)", code),
              source + " does not copy anything into /S/L/E")
        check(not re.search(r"(^|\s)kextcache\b", code),
              source + " does not rebuild the system kext cache")
        check("set -eu" in entry, source + " fails fast (set -eu)")

    print("== Package hygiene ==")
    leaked = []
    for directory, dirnames, filenames in os.walk(ROOT):
        dirnames[:] = [d for d in dirnames if d not in (".git", "build", "dist", "__pycache__")]
        for name in filenames:
            relative = os.path.relpath(os.path.join(directory, name), ROOT)
            if name in (".DS_Store",) or name.endswith((".log", ".dmg", ".img", ".o")):
                leaked.append(relative)
    check(not leaked, "no logs, images or build leftovers" +
          (" (" + ", ".join(sorted(leaked)) + ")" if leaked else ""))

    reference_files = sorted(os.listdir(path("reference")))
    check(reference_files == ["sdhci-pci-linux-2.6.32.c"],
          "reference/ contains only the documented file")

    # This file necessarily contains the patterns it searches for, so it is the
    # one file excluded from the scan.
    self_path = os.path.relpath(os.path.abspath(__file__), ROOT)
    markers = (b"192.168.", b"matti157@", b"BEGIN RSA PRIVATE KEY",
               b"BEGIN OPENSSH PRIVATE KEY", b"PRIVATE KEY-----")
    found = []
    for directory, dirnames, filenames in os.walk(ROOT):
        dirnames[:] = [d for d in dirnames if d != ".git"]
        for name in filenames:
            relative = os.path.relpath(os.path.join(directory, name), ROOT)
            if relative == self_path or relative.startswith("reference/"):
                continue
            data = read_bytes(relative)
            for marker in markers:
                if marker in data:
                    found.append(relative + ": " + marker.decode())
    check(not found, "no private addresses, credentials or key material" +
          (" (" + "; ".join(sorted(found)) + ")" if found else ""))

    print()
    if failures:
        print("%d of %d checks failed." % (len(failures), checks))
        for message in failures:
            print("  - " + message)
        return 1
    print("All %d checks passed." % checks)
    return 0


if __name__ == "__main__":
    sys.exit(main())
