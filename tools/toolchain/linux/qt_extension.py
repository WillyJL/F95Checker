# Installs a Qt extension like qtwebengine, which Qt moved out of the main repository in 6.8 and
# aqtinstall can't install yet: qt_extension.py <name> <qt version> <qt dir>
import hashlib
import pathlib
import re
import sys
import tempfile
import urllib.request
import xml.etree.ElementTree as ET

import py7zr

REPO = "https://download.qt.io/online/qtsdkrepository/linux_x64/extensions"
PACKAGE = "linux_gcc_64"
ARCH = "x86_64"


def fetch(url: str) -> bytes:
    with urllib.request.urlopen(url, timeout=60) as response:
        return response.read()


def main(name: str, version: str, qt_dir: pathlib.Path):
    base = f"{REPO}/{name}/{version.replace('.', '')}"
    # One folder per installer repository revision, the newest has the current archives
    revisions = re.findall(r'href="(\d+)/"', fetch(f"{base}/").decode())
    if not revisions:
        raise SystemExit(f"No {name} {version} in {base}")
    base = f"{base}/{max(revisions, key=int)}/{ARCH}"

    updates = ET.fromstring(fetch(f"{base}/Updates.xml"))
    for package in updates.iter("PackageUpdate"):
        package_name = package.findtext("Name")
        if not package_name.endswith(f".{PACKAGE}") or "debug_information" in package_name:
            continue
        package_version = package.findtext("Version")
        for operation in package.iter("Operation"):
            if operation.get("name") != "Extract":
                continue
            target, archive = (arg.text for arg in operation.iter("Argument"))
            target = qt_dir / target.removeprefix("@TargetDir@/")
            url = f"{base}/{package_name}/{package_version}{archive}"
            print(f"{archive} -> {target}", flush=True)
            with tempfile.TemporaryDirectory() as temp:
                path = pathlib.Path(temp) / archive
                path.write_bytes(fetch(url))
                expected = fetch(f"{url}.sha1").decode().split()[0]
                actual = hashlib.sha1(path.read_bytes()).hexdigest()
                if actual != expected:
                    raise SystemExit(f"{archive} SHA1 is {actual}, expected {expected}")
                with py7zr.SevenZipFile(path) as archive_file:
                    archive_file.extractall(target)
        return
    raise SystemExit(f"No {PACKAGE} package for {name} {version}")


if __name__ == "__main__":
    if len(sys.argv) != 4:
        raise SystemExit("Usage: qt_extension.py <name> <qt version> <qt dir>")
    main(sys.argv[1], sys.argv[2], pathlib.Path(sys.argv[3]))
