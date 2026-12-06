# SPDX-License-Identifier: Apache-2.0
"""Configure the private Huawei backend in the temporary vendor image staging tree."""
from pathlib import Path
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
