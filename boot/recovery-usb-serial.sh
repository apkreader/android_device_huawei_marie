#!/system/bin/sh
# Use a stable USB serial even when the bootloader omits androidboot.serialno.
umask 077
output=/tmp/marie-recovery-usb-serial
[ -s "$output" ] && exit 0
for prop in ro.boot.serialno ro.serialno; do
    serial=$(getprop "$prop")
    case "$serial" in
        ''|unknown|*[!A-Za-z0-9_-]*) continue ;;
    esac
    [ "${#serial}" -le 64 ] && break
    serial=
done
case "$serial" in
    ''|unknown|*[!A-Za-z0-9_-]*)
        serial=$(tune2fs -l /dev/block/by-name/cache 2>/dev/null |
            sed -n 's/^Filesystem UUID:[[:space:]]*//p')
        case "$serial" in
            ''|*[!0-9a-fA-F-]*) serial=$(cat /proc/sys/kernel/random/boot_id) ;;
        esac
        ;;
esac
[ -n "$serial" ] && printf '%s' "$serial" > "$output"
