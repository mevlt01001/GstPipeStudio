#!/usr/bin/env python3
"""qt_notices.py – writes packaging/licenses/Qt-third-party.txt: the work of others inside the Qt that the package carries,
with its licences.

  qt_notices.py <folder with the source of qtbase>      (after another Qt version in scripts/setup/qt.sh)
"""
import glob
import json
import os
import sys

CARRIED = {"qtcore", "qtgui", "qtwidgets", "qtdbus"}
# Of other systems, or of what scripts/setup/qt.sh and packaging/CMakeLists.txt leave out.
NOT_CARRIED = {"d3d12memoryallocator", "vulkanmemoryallocator", "vulkan-xml-spec", "android-native-style", "android-gradle-wrapper", "iaccessible2",
               "dejayvu", "wintab", "qeventdispatcher_cf", "rhi-miniengine-d3d12-mipmap", "cocoa-platform-plugin", "libjpeg"}
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "packaging", "licenses", "Qt-third-party.txt")
HEAD = """The Qt libraries that come with GstPipeStudio hold the work of others: what it is, whose it is, and its licence.
Some of these are Ubuntu's own libraries when Qt was built with them (zlib, libpng, FreeType, HarfBuzz, PCRE2).
"""


def as_list(value):
    return value if isinstance(value, list) else [value] if value else []


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    texts, parts = {}, []
    for path in sorted(glob.glob(os.path.join(sys.argv[1], "src", "**", "qt_attribution.json"), recursive=True)):
        with open(path, encoding="utf-8") as f:
            described = json.loads(f.read(), strict=False)  # some have line ends inside a text
        for part in as_list(described):
            if part["QDocModule"] not in CARRIED or part["Id"] in NOT_CARRIED:
                continue
            parts.append(part)
            for name in as_list(part.get("LicenseFile") or part.get("LicenseFiles")):
                with open(os.path.join(os.path.dirname(path), name), encoding="utf-8", errors="replace") as f:
                    texts.setdefault(f.read().strip().replace("\f", ""), []).append(part["Name"])
    with open(OUT, "w", encoding="utf-8") as out:
        out.write(HEAD)
        for part in sorted(parts, key=lambda p: p["Name"].lower()):
            title = " ".join(filter(None, [part["Name"], part.get("Version")]))
            out.write("\n" + "\n".join(filter(None, [title, part.get("Homepage"), f"Licence: {part['License']}"])) + "\n")
            for line in as_list(part.get("Copyright")):
                out.write("".join(f"  {l.strip()}\n" for l in line.strip().splitlines()))
        for text, names in sorted(texts.items(), key=lambda t: t[1][0].lower()):
            out.write(f"\n{'=' * 80}\nThe licence of {', '.join(dict.fromkeys(names))}\n{'=' * 80}\n\n{text}\n")
    print(f"{os.path.relpath(OUT)}: {len(parts)} parts, {len(texts)} licence texts")


if __name__ == "__main__":
    main()
