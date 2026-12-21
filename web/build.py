#!/usr/bin/env python3
"""Serve one verified release to fm1-emu and fm1-dock's stock web installer."""
import hashlib
import json
from pathlib import Path
import shutil
import sys
import urllib.request

root = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root / "tools"))
import fm1_install

site = root / "out/site"
if site.exists():
    shutil.rmtree(site)
shutil.copytree(root / "web/site", site)
# The videos live in docs/media; the README links to the site's copies, because GitHub's file view
# won't play large videos. The tutorial page plays its own copy.
(site / "media").mkdir()
for video in (root / "docs/media").glob("*.mp4"):
    shutil.copyfile(video, site / "media" / video.name)
shutil.copyfile(root / "docs/media/oxide-tutorial.mp4", site / "tutorial/oxide-tutorial.mp4")


def download(url, digest, path):
    with urllib.request.urlopen(url, timeout=60) as response:
        data = response.read()
    if hashlib.sha256(data).hexdigest() != digest:
        raise SystemExit(f"Unexpected SHA-256 for {url}")
    path.write_bytes(data)


# Keep the upstream module layout: fm1install.js resolves its own catalogue
# relative to import.meta.url. No patches to the updater or its UI.
rev = "2358f4f54eb515f7dc9096b0ee8c732c1b96ac8e"
for name, digest in {
    "dock.js": "139db6352f8e5aace97137f868c0abaae4bc226660ca8b95c53207c366f5850a",
    "install/fm1install.js": "c3b885669fcedf7465679d8a4807a5449be56892ec54ea82f274d3afbc6876ce",
    "install/fm1ota.js": "d770fc406e063b056d9c0c00786c17d7f8e49d9a9a9cc4823a054070390ee989",
    "install/ports.js": "47304b6cce149a24bf5ade270c895d83ddb8d367c06ec03553f7389aa97a282f",
}.items():
    download(f"https://raw.githubusercontent.com/joakimeriksson/fm1-dock/{rev}/docs/{name}",
             digest, site / name)

release = json.loads((site / "release.json").read_text())
url = "https://github.com/toonvank/fm1-oxide/releases/download/{tag}/{file}".format(**release)
package = site / release["file"]
download(url, release["sha256"], package)
product, image = fm1_install.load_package(package, force=False)
if product != release["product"] or fm1_install.package_board(image) != "fm1":
    raise SystemExit("Unexpected firmware identity or board")
fw = site / "fw"
fw.mkdir()
shutil.copyfile(package, fw / package.name)
entry = dict(release, name="OXIDE", version=release["tag"], size=package.stat().st_size)
(fw / "index.json").write_text(json.dumps({"firmwares": {"oxide": entry}}))
print("Verified", product, url)
