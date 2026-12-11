# Huawei P30 lite (marie)

Device configuration for LineageOS 24.0 (Android 17) running our Linux 6.12
kernel port.

Huawei's stock kernel is stuck on Android 9 / Linux 4.9, so this tree replaces
it with a Linux 6.12 kernel (`lineage-24.0_6.12.x`) and builds the full ROM —
including `vendor.img`, HWC3/minigbm, AIDL Wi-Fi (`IWifi`, `wpa_supplicant`,
`hostapd`), `libminijail`, and the kernel — natively through LineageOS
(`breakfast marie && mka`).

## Status

Working on Linux 6.12 (cold-boot SELinux Enforcing):

- **Display**: 1080 x 2312 @ 60 Hz via `simpledrm` with zero-copy CMA direct
  scanout on Kirin 710 DSS V320, real hardware VBlank (`GIC SPI 245`), and
  HWC3 DRM (`task_profiles SFMainPolicy`)
- **GPU**: Mali-G51 hardware acceleration via Linux 6.12 `panfrost` + Mesa
  24.3.4 Gallium Panfrost (OpenGL ES 3.1 + EGL, ACE-Lite coherency,
  413–999 MHz `devfreq`)
- **Wi-Fi**: Hi1102 dual-band 2.4/5 GHz 802.11ac via Linux 6.12 `cfg80211`
  driver port with Android 17 AIDL `IWifi` HAL, `wpa_supplicant` v2.12
  (WPA3-SAE & WPA2-PSK), and `hostapd`
- **CPU / Power**: 8-core SMP (4 x Cortex-A73 + 4 x Cortex-A53) with Kirin 710
  `cpufreq`, AIDL Power HAL, HI6555v200 PMIC battery/USB charging, power/volume
  keys, PMIC `reboot-mode`
- **Input / Backlight**: Synaptics TD4320 ZeroFlash SPI touchscreen, TI LM36274
  backlight via `android.hardware.lights-service.marie`
- **Vibration**: Android's AIDL vibrator service drives the motor through LDO31.
  A 450 ms pulse was verified on the phone with SELinux enforcing.
- **Sensors**: Accelerometer, gyro, compass, light and proximity work in Android.
- **GPS**: Got a fix indoors on the MAR-LX1B.
- **Audio**: Native 64-bit HIDL 7.1 primary audio HAL (`HI6555v2` + `TFA9874`),
  AOSP Effects 7.0, and AIDL V6 Bluetooth Audio HAL (speaker, microphone, and
  Bluetooth A2DP + AVRCP absolute volume)
- **Bluetooth**: Hi1102 BFGX Bluetooth over `uart4` (`5 Mbps` @ `108.13 MHz`)
  with pairing, A2DP audio (SBC/AAC), and AVRCP volume/media controls
- **Cameras** work on the MAR-LX1B. Main, front and ultrawide support 8 MP
  capture. The main camera supports tap-to-focus. The depth sensor outputs 640 × 480.
- **Flashlight**: Quick Settings torch with 4-level brightness via
  `leds-marie-flash` and Android 17 AIDL V4 `ICameraProvider` HAL
- **Security**: Hardware File-Based Encryption (FBE), TrustCore TEE with UFS
  RPMB, Hardware Keymaster 3.0, Hardware Gatekeeper (PIN / Pattern / Password
  lock & unlock), `/sec_storage`, SELinux Enforcing
- **System / Storage**: Native BPF & FUSE-BPF, `/storage/emulated/0`,
  screenshots, OMX/Configstore, live USB ADB, 2 GB ZRAM swap
- **Recovery**: LineageOS Recovery works on both stock 4.9 and Linux 6.12
  kernels (UI + touch + ADB + `adb sideload`). LineageOS itself targets Linux
  6.12 exclusively.

Still work in progress on Linux 6.12:

- **Baseband / RIL**: Both slots report their IMEI and Balong baseband version through
  HIDL 1.6. The ROM builds AOSP's radio daemon from source and uses Huawei's stock RIL library.
  The HIDL 1.3 radio config service reports slot status and modem capabilities.
  On-device testing confirmed SIM PIN unlock in slot 1 without a reboot,
  responsive SIM settings, and three distinct networks in a manual scan.
  Manual LTE selection reached the modem. Slot 1 data works on Vodafone Germany (EDGE).
  LTE data, calls, SMS and slot 2 registration are untested.
  Restarting the radio daemon can leave the modem unavailable until a reboot.
  Emergency dialing is unsupported.
- **microSD**

The hardware base is MAR-L21B 9.1.0.399 (C431). The boot image uses header
version 1 and belongs on the 24 MiB `kernel` partition. The 32 MiB
`recovery_ramdisk` partition uses `recovery.img`.

## Building

1. Sync LineageOS 24.0 with `local_manifest.xml`.
2. Apply the tree patches: `python3 device/huawei/marie/apply-patches.py`
3. Extract vendor blobs from a stock EMUI 9.1.0.399 vendor dump:
   `cd device/huawei/marie && ./extract-files.py /path/to/vendor_dump`
4. Build recovery and flashable OTA zip:
   ```sh
   source build/envsetup.sh
   breakfast marie
   mka recoveryimage bacon
   ```

## OTA updates

See the [OTA update instructions](ota/README.md).

## Hardware

| Component | Details |
| --- | --- |
| Models | MAR-LX1B / MAR-L21B |
| SoC | HiSilicon Kirin 710 |
| CPU | 4 x Cortex-A73 + 4 x Cortex-A53 |
| GPU | Mali-G51 (Panfrost + Mesa 24.3.4) |
| RAM | 6 GB on the development device |
| Display | 1080 x 2312 @ 60 Hz, 480 dpi |
| Kernel | Linux 6.12 (`lineage-24.0_6.12.x`), 4 KiB pages |
| Shipping Android version | 9 (API 28) |
| Partition layout | Physical, non-A/B |

## Sources

| Repository | Checkout path | Branch |
| --- | --- | --- |
| [Device](https://github.com/apkreader/android_device_huawei_marie) | `device/huawei/marie` | `lineage-24.0` |
| [Vendor](https://github.com/apkreader/android_vendor_huawei_marie) | `vendor/huawei/marie` | `lineage-24.0` |
| [Kernel](https://github.com/apkreader/android_kernel_huawei_kirin710) | `kernel/huawei/kirin710` | `lineage-24.0_6.12.x` |
