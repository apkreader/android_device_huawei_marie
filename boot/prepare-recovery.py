#!/usr/bin/env python3
# Copyright (C) 2026 apkreader
# SPDX-License-Identifier: Apache-2.0
"""Prepare the Huawei Kirin 710 recovery ramdisk tree before mkbootfs."""

from pathlib import Path
import os
import sys


def main() -> None:
    if len(sys.argv) == 2:
        root = Path(sys.argv[1])
    elif len(sys.argv) == 1:
        root = Path(os.environ.get("OUT_DIR", "out")) / "target/product/marie/recovery/root"
    else:
        raise SystemExit(f"Usage: {sys.argv[0]} [recovery_root_out]")

    # Begin with the platform template even when recovery/root survived a build
    # with different gadget triggers.
    init_rc = root / "system/etc/init/hw/init.rc"
    template = Path("bootable/recovery/etc/init.rc").read_text()
    text = template.replace(
        "import /init.recovery.${ro.hardware}.rc",
        "import /init.recovery.kirin710.rc",
    )
    adb_trigger = "on property:sys.usb.config=adb && property:sys.usb.ffs.ready=1 && property:sys.usb.configfs=1\n"
    bind = "    write /config/usb_gadget/g1/UDC ${sys.usb.controller}\n"
    before, found, after = text.partition(adb_trigger)
    action, separator, following = after.partition("\n\n")
    if not found or bind.rstrip("\n") not in action.splitlines():
        raise SystemExit("Cannot locate recovery's configfs ADB controller bind")
    action = action.replace(bind, "    write /sys/devices/virtual/android_usb/android0/port_mode 2\n" + bind)
    text = before + found + action + separator + following
    serial_script = Path(__file__).with_name("recovery-usb-serial.sh")
    (root / "system/bin/marie-recovery-usb-serial.sh").write_bytes(serial_script.read_bytes())
    # Huawei can change the gadget strings during a mode switch. Publish the
    # serial after linking FunctionFS and immediately before each controller bind.
    if text.count(bind) != 3:
        raise SystemExit("Expected ADB, sideload and fastboot USB controller binds")
    prepare_serial = (
        "    exec u:r:recovery:s0 root root -- /system/bin/sh /system/bin/marie-recovery-usb-serial.sh\n"
        "    copy /tmp/marie-recovery-usb-serial /config/usb_gadget/g1/strings/0x409/serialnumber\n"
    )
    init_rc.write_text(text.replace(bind, prepare_serial + bind))

    # 2. Ensure 0644 mode on init.recovery.kirin710.rc, dereference /adb_keys
    #    (/product is unmounted in recovery), and keep ro.debuggable=1.
    kirin_rc = root / "init.recovery.kirin710.rc"
    if kirin_rc.exists():
        kirin_rc.chmod(0o644)

    adb_keys = root / "adb_keys"
    product_adb_keys = root.parent.parent / "product/etc/security/adb_keys"
    if adb_keys.is_symlink() and product_adb_keys.is_file():
        adb_keys.unlink()
        adb_keys.write_bytes(product_adb_keys.read_bytes())
        adb_keys.chmod(0o644)

    prop_path = root / "prop.default"
    prop = prop_path.read_text()
    prop = prop.replace("ro.debuggable=0", "ro.debuggable=1")
    prop_path.write_text(prop)


if __name__ == "__main__":
    main()
