#!/bin/sh
# Upload a raw firmware.bin through a recovery access point from a Mac, then go back to the home Wi-Fi.
#   scripts/ap-upload.sh <AP SSID> <keychain service> <firmware.bin> [extra curl args...]
#   e.g. scripts/ap-upload.sh SmallTV-Recovery smalltv-recovery-ap .pio/build/<env>/firmware.bin
# The AP password is read from the macOS login keychain (a generic password whose service is the
# second argument; add it once with `security add-generic-password -s <service> -a smalltv -w`).
# It is never printed. Joins the AP on en0, POSTs the file to http://192.168.4.1/update with
# X-SmallTV: 1, forgets the AP, cycles Wi-Fi power so macOS rejoins the home network, and waits
# until the internet answers. Put the device into recovery first (docs/use/recovery.md).
AP=$1; SVC=$2; F=$3; shift 3
PW=$(security find-generic-password -s "$SVC" -w) || { echo "no keychain $SVC"; exit 2; }
for t in 1 2 3 4 5 6; do out=$(networksetup -setairportnetwork en0 "$AP" "$PW" 2>&1); [ -z "$out" ] && { echo "joined (try $t)"; break; }; echo "try $t failed"; sleep 5; done
unset PW
ok=0; for i in $(seq 1 30); do curl -s -o /dev/null --max-time 2 http://192.168.4.1/ && { ok=1; break; }; sleep 1; done
echo "ap reachable: $ok"
if [ $ok = 1 ]; then
  # HTTP 000 = no reply (seen 2026-11-01: the first upload right after joining got none and nothing
  # was installed). Retry only then; a 4xx/5xx is the device's answer and is not retried.
  for u in 1 2 3; do
    out=$(curl -sS --max-time 120 -w '\nHTTP %{http_code}' -H 'X-SmallTV: 1' -F "firmware=@$F" "$@" http://192.168.4.1/update 2>&1)
    echo "$out" | tail -c 300; echo
    echo "$out" | tail -n1 | grep -q 'HTTP 000' || break
    echo "no reply (try $u), retrying"; sleep 3
  done
fi
networksetup -removepreferredwirelessnetwork en0 "$AP" >/dev/null 2>&1
networksetup -setairportpower en0 off; sleep 3; networksetup -setairportpower en0 on
back=0; for i in $(seq 1 60); do curl -s -o /dev/null --max-time 2 http://captive.apple.com && { back=1; break; }; sleep 1; done
echo "home back: $back"
