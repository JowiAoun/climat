#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Jowi Aoun
# SPDX-License-Identifier: GPL-3.0-or-later
"""Packs the GNOME Shell extension into the zip that GNOME installs.

    scripts/extension-pack.py climat-gnome-extension.zip

The release attaches it for `gnome-extensions install`, and the same file is the
one to upload to extensions.gnome.org. The same tree always gives the same bytes:
the order of the files is fixed, and so is the date on them.
"""

import pathlib
import sys
import zipfile

ROOT = pathlib.Path(__file__).resolve().parent.parent
EXTENSION = ROOT / "packaging/gnome-shell/climat@JowiAoun.github.io"

FILES = [
    "metadata.json",
    "extension.js",
    "prefs.js",
    "stylesheet.css",
    "schemas/org.gnome.shell.extensions.climat.gschema.xml",
]

# What glib-compile-schemas leaves behind when the folder is linked into a home
# folder. GNOME makes its own on install.
IGNORED = ["schemas/gschemas.compiled"]


def main() -> int:
    if len(sys.argv) != 2:
        print("usage: scripts/extension-pack.py <output.zip>", file=sys.stderr)
        return 2

    # A new module has to be added to the list, or the extension would ship
    # without it and fail to load.
    there = {str(p.relative_to(EXTENSION)) for p in EXTENSION.rglob("*") if p.is_file()}
    if there - set(IGNORED) != set(FILES):
        odd = sorted((there - set(IGNORED)) ^ set(FILES))
        print(f"extension-pack: not in both the folder and the list: {', '.join(odd)}",
              file=sys.stderr)
        return 1

    sources = [(name, EXTENSION / name) for name in FILES]
    sources.append(("LICENSE", ROOT / "LICENSE"))

    out = pathlib.Path(sys.argv[1])
    out.parent.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as archive:
        for name, source in sources:
            info = zipfile.ZipInfo(name, date_time=(1980, 1, 1, 0, 0, 0))
            info.compress_type = zipfile.ZIP_DEFLATED
            info.external_attr = 0o644 << 16
            archive.writestr(info, source.read_bytes())

    print(f"extension-pack: wrote {out}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
