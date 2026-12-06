# SPDX-License-Identifier: Apache-2.0
"""Configure the private Huawei backend in the temporary vendor image staging tree."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import xml.etree.ElementTree as ET


def configure_radio(vendor: Path) -> None:
    manifest = vendor / "etc/vintf/manifest.xml"
    tree = ET.parse(manifest)
    instances = []
    for hal in tree.getroot().findall("hal"):
        if hal.findtext("name") != "android.hardware.radio":
            continue
        for interface in hal.findall("interface"):
            if interface.findtext("name") == "IRadio":
                instances.extend(interface.findall("instance"))
        for node in hal.findall("fqname"):
            if node.text in ("@1.1::IRadio/slot1", "@1.1::IRadio/slot2"):
                node.text = node.text.replace("/slot", "/balong")
    if sorted(node.text for node in instances) != ["slot1", "slot2"]:
        raise ValueError("Unexpected Huawei IRadio instance layout")
    for node in instances:
        node.text = node.text.replace("slot", "balong")
    manifest_tmp = manifest.with_suffix(".marie.tmp")
    tree.write(manifest_tmp, encoding="utf-8", xml_declaration=True)
    manifest_tmp.replace(manifest)

    # rild runs with AT_SECURE, so the linker ignores process-wide preloads.
    # Change just libril's standard IRadio registration import. The Huawei
    # extension HAL imports and the original VNDK 28 library remain intact.
    client = vendor / "lib64/libril.so"
    original = "_ZN7android8hardware5radio4V1_16IRadio17registerAsServiceERKNSt3__112basic_stringIcNS4_11char_traitsIcEENS4_9allocatorIcEEEE"
    if client.read_bytes().count(original.encode() + b"\x00") != 1:
        raise ValueError("Unexpected Huawei libril registration import")
    top = Path(__file__).resolve().parents[4]
    patchelf = top / "prebuilts/extract-tools/linux-x86/bin/patchelf-0_18"
    with tempfile.TemporaryDirectory(dir=client.parent) as tmp:
        staged = Path(tmp) / client.name
        shutil.copy2(client, staged)
        names = Path(tmp) / "radio.map"
        names.write_text(f"{original} marieRegisterLegacyRadio\n")
        subprocess.run([patchelf, "--rename-dynamic-symbols", names, staged], check=True)
        subprocess.run([patchelf, "--add-needed", "libmarie-ril-instance.so", staged], check=True)
        staged.replace(client)
