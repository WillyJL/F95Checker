#!/usr/bin/env python3
# Repackages the browser extensions into browser/<browser>.zip, with the icon font from resources
# copied into them first: tools/browser/dist.py
import os
import pathlib
import sys

import ziparch

repo = pathlib.Path(__file__).resolve().parents[2]

BROWSERS = ("chrome", "firefox")


# Keeps the old file and its date when nothing changed, the build reconfigures when the zips change
def replace_if_changed(tmp, out):
    if out.is_file() and out.read_bytes() == tmp.read_bytes():
        return False
    os.replace(tmp, out)
    return True


def main():
    fonts = sorted(repo.glob("resources/fonts/materialdesignicons-webfont.*.ttf"))
    if len(fonts) != 1:
        sys.exit(f"Expected one icon font in resources/fonts, found: {[f.name for f in fonts]}")
    font = fonts[0].read_bytes()

    browser = repo / "browser"
    for name in BROWSERS:
        src = browser / name
        font_out = src / "fonts/mdi-webfont.ttf"
        if not font_out.is_file() or font_out.read_bytes() != font:
            font_out.write_bytes(font)
        out = browser / (name + ziparch.ZIP_ARCH_EXTENSION)
        tmp = out.with_name(out.name + ".tmp")
        try:
            ziparch.compress_tree_ziparch(src, tmp)
            changed = replace_if_changed(tmp, out)
        finally:
            tmp.unlink(missing_ok=True)
        print(f"{out.relative_to(repo)}{'' if changed else ' (unchanged)'}")


if __name__ == "__main__":
    main()
