"""Download the build tools into tools/ (never committed).

    python tools/scripts/fetch_toolchain.py [--force]

- tools/msvc7.0/: Visual C++ .NET 2002 (VC 7.0) compiler, linker and
  headers, from the MSVC-7.0-Portable archive that decomp.me also uses.
  This is cl 13.00.9466, the VC 7.0 retail build. The game was built with
  the XDK 4242 compiler, 13.00.9254, which is not freely available, so
  9466 is the nearest match; see docs/build.md.
- tools/ninja/: ninja 1.12.1 for Windows.

Each archive is pinned by SHA-256 and extracted with Python's
safe tar/zip handling. No XDK file is fetched or needed.
"""

import argparse
import hashlib
import io
import os
import sys
import tarfile
import urllib.request
import zipfile

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
TOOLS = os.path.join(ROOT, "tools")

DOWNLOADS = [
    {
        "name": "msvc7.0",
        "url": "https://github.com/roblabla/MSVC-7.0-Portable/releases/download/release/msvc7.0.tar.gz",
        "sha256": "9b995af7ff4b31f7d8cc91194f54e21a0a07ff6be360a94e9aa3686649b3f072",
        "check": "Bin/LINK.EXE",
    },
    {
        "name": "ninja",
        "url": "https://github.com/ninja-build/ninja/releases/download/v1.12.1/ninja-win.zip",
        "sha256": "f550fec705b6d6ff58f2db3c374c2277a37691678d6aba463adcbb129108467a",
        "check": "ninja.exe",
        "windows_only": True,
    },
]


def fetch(d, force):
    dest = os.path.join(TOOLS, d["name"])
    if os.path.exists(os.path.join(dest, d["check"])) and not force:
        print(f"{d['name']}: already present")
        return
    print(f"{d['name']}: downloading {d['url']}")
    with urllib.request.urlopen(d["url"]) as r:
        blob = r.read()
    got = hashlib.sha256(blob).hexdigest()
    if got != d["sha256"]:
        sys.exit(f"{d['name']}: sha256 {got}, expected {d['sha256']}; not extracting")
    os.makedirs(dest, exist_ok=True)
    if d["url"].endswith(".zip"):
        with zipfile.ZipFile(io.BytesIO(blob)) as z:
            for m in z.namelist():
                if os.path.isabs(m) or ".." in m.replace("\\", "/").split("/"):
                    sys.exit(f"{d['name']}: unsafe path {m} in archive")
            z.extractall(dest)
    else:
        with tarfile.open(fileobj=io.BytesIO(blob), mode="r:gz") as t:
            t.extractall(dest, filter="data")
    if not os.path.exists(os.path.join(dest, d["check"])):
        sys.exit(f"{d['name']}: {d['check']} missing after extraction")
    print(f"{d['name']}: extracted to tools/{d['name']}/")


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--force", action="store_true", help="download again even if present")
    a = ap.parse_args()
    for d in DOWNLOADS:
        if d.get("windows_only") and os.name != "nt":
            print(f"{d['name']}: skipped (install it from your package manager)")
            continue
        fetch(d, a.force)
    return 0


if __name__ == "__main__":
    sys.exit(main())
