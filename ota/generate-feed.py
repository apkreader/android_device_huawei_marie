#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Generate the LineageOS Updater feed from a final signed marie release ZIP."""

import argparse
import hashlib
import json
import re
from pathlib import Path
from urllib.parse import quote
from zipfile import ZipFile


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("zip", type=Path)
    parser.add_argument("tag", help="GitHub release tag containing the ZIP")
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    name = args.zip.name
    build = re.fullmatch(r"lineage-([0-9.]+)-[0-9]{8}-([A-Za-z0-9_]+)-marie\.zip", name)
    if not build:
        parser.error("expected a lineage-VERSION-DATE-TYPE-marie.zip release asset")

    with ZipFile(args.zip) as package:
        metadata = dict(line.split("=", 1) for line in
                        package.read("META-INF/com/android/metadata").decode().splitlines())
    if "marie" not in metadata["pre-device"].split(",") or metadata["ota-type"] != "BLOCK":
        parser.error("expected a marie block OTA")
    if "pre-build" in metadata or "pre-build-incremental" in metadata:
        parser.error("the public feed requires a full OTA")

    digest = hashlib.sha256()
    with args.zip.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
    asset = {
        "filename": name,
        "os_patch_level": metadata["post-security-patch-level"],
        "os_sdk_level": int(metadata["post-sdk-level"]),
        "sha256": digest.hexdigest(),
        "size": args.zip.stat().st_size,
        "url": ("https://github.com/apkreader/android_device_huawei_marie/releases/download/"
                + quote(args.tag, safe="") + "/" + quote(name)),
    }
    entry = {"datetime": int(metadata["post-timestamp"]), "files": [asset],
             "type": build[2].lower(), "version": build[1]}
    args.output.write_text(json.dumps([entry], indent=2) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
