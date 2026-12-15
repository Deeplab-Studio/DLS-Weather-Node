#!/usr/bin/env python3
"""DLS Weather Node - surum paketi uretici.

Ne yapar:
  1. include/version.h'tan surumu okur (tek kaynak).
  2. 5 PlatformIO hedefini derler (copy_firmware.py docs/firmware/<env>/ yazar).
  3. Ciktiyi surumlu dizine kopyalar:
        release/firmware/v<surum>/<env>/manifest.json
        release/firmware/v<surum>/<env>/firmware.bin ...
  4. release/firmware/index.json'i gunceller (eski surumler korunur).
  5. release/index.html'i docs/index.html'den kopyalar.

Kullanim:
    python3 scripts/release.py              # derle + paketle
    python3 scripts/release.py --deploy     # paketle + sunucuya gonder
    python3 scripts/release.py --deploy --host root@94.16.106.114 --dest /var/www/flasher

Neden sunucuya kopyaliyoruz: GitHub release asset'lerinde CORS basligi yok;
flasher sayfasi (wx.dlab.tr/flasher) ayni origin'den cekmek zorunda.
GitHub Releases ise elle indirmek isteyenler icin arsiv olarak kalir.
"""

import argparse
import json
import os
import re
import shutil
import subprocess
import sys
from datetime import date

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
RELEASE_DIR = os.path.join(ROOT, "release")

ENVS = [
    "esp32_wroom",
    "esp32c3_super_mini",
    "esp32s2_super_mini",
    "esp32s3_super_mini",
    "esp32s3_devkit",
]

# Dizinde tutulacak en fazla surum sayisi. Diskte sinirsiz buyumesin.
MAX_VERSIONS = 8


def read_version() -> str:
    path = os.path.join(ROOT, "include", "version.h")
    with open(path, encoding="utf-8") as f:
        m = re.search(r'DLS_FW_VERSION\s+"([^"]+)"', f.read())
    if not m:
        raise SystemExit("version.h icinde DLS_FW_VERSION bulunamadi")
    return m.group(1)


def build(env: str) -> None:
    print(f"\n=== derleniyor: {env} ===")
    pio = shutil.which("pio") or os.path.expanduser("~/.platformio/penv/bin/pio")
    r = subprocess.run([pio, "run", "-e", env], cwd=ROOT)
    if r.returncode != 0:
        raise SystemExit(f"derleme basarisiz: {env}")


def copy_env(version: str, env: str) -> None:
    src = os.path.join(ROOT, "docs", "firmware", env)
    dst = os.path.join(RELEASE_DIR, "firmware", f"v{version}", env)
    if not os.path.isdir(src):
        raise SystemExit(f"derleme ciktisi yok: {src}")

    os.makedirs(dst, exist_ok=True)
    for name in os.listdir(src):
        if name.endswith((".bin", ".json")):
            shutil.copy2(os.path.join(src, name), os.path.join(dst, name))
    print(f"  {env} -> release/firmware/v{version}/{env}/")


def update_index(version: str) -> None:
    idx_path = os.path.join(RELEASE_DIR, "firmware", "index.json")
    versions = []
    if os.path.exists(idx_path):
        with open(idx_path, encoding="utf-8") as f:
            versions = json.load(f).get("versions", [])

    # Ayni surum tekrar gelirse guncelle, yeni giris ekleme.
    versions = [v for v in versions if v.get("version") != version]
    versions.insert(0, {"version": version, "date": date.today().isoformat()})

    # En fazla MAX_VERSIONS tut; eklenen diski de temizle.
    for old in versions[MAX_VERSIONS:]:
        d = os.path.join(RELEASE_DIR, "firmware", f"v{old['version']}")
        if os.path.isdir(d):
            shutil.rmtree(d)
            print(f"  eski surum silindi: v{old['version']}")
    versions = versions[:MAX_VERSIONS]

    os.makedirs(os.path.dirname(idx_path), exist_ok=True)
    with open(idx_path, "w", encoding="utf-8") as f:
        json.dump({"versions": versions}, f, indent=2)
    print(f"  index.json guncellendi: {[v['version'] for v in versions]}")


def copy_flasher() -> None:
    src = os.path.join(ROOT, "docs", "index.html")
    dst = os.path.join(RELEASE_DIR, "index.html")
    os.makedirs(RELEASE_DIR, exist_ok=True)
    shutil.copy2(src, dst)
    print("  index.html -> release/")


def deploy(host: str, dest: str) -> None:
    base = dest.rstrip("/")
    # 1) Sayfayi ve surum dizinlerini gonder. --delete YOK: eski surumler
    #    sunucuda kalsin (geri donme icin).
    subprocess.run(
        ["ssh", host, f"mkdir -p {base}/firmware"],
        check=True,
    )
    subprocess.run(
        ["rsync", "-az", "--delete",
         os.path.join(RELEASE_DIR, "index.html"),
         f"{host}:{base}/index.html"],
        check=True,
    )
    subprocess.run(
        ["rsync", "-az",
         os.path.join(RELEASE_DIR, "firmware") + "/",
         f"{host}:{base}/firmware/"],
        check=True,
    )
    print(f"  sunucuya gonderildi: {host}:{base}")


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--deploy", action="store_true", help="sunucuya da gonder")
    ap.add_argument("--host", default="root@94.16.106.114")
    ap.add_argument("--dest", default="/var/www/flasher")
    ap.add_argument("--no-build", action="store_true", help="derlemeyi atla (mevcut ciktiyi paketle)")
    args = ap.parse_args()

    version = read_version()
    print(f"Surum: {version}")

    if not args.no_build:
        for env in ENVS:
            build(env)

    for env in ENVS:
        copy_env(version, env)

    update_index(version)
    copy_flasher()

    if args.deploy:
        deploy(args.host, args.dest)

    print("\nBitti. Surum:", version)


if __name__ == "__main__":
    sys.exit(main())
