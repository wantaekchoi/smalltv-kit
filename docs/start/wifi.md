# Join Wi-Fi and see the first screen

English · [한국어](wifi.ko.md)

With no saved Wi-Fi, or none joined within 3 minutes (the saved one is tried again every 30 s), the device opens the access point `SmallTV-Setup` and shows a QR code that joins it. Saved Wi-Fi credentials are expected to survive a first install from stock (the firmware does not write the SDK area on purpose); this is not verified on hardware.

1. Scan the QR code with a phone, or join `SmallTV-Setup` with your `SETUP_AP_PASS` ([build](build.md)).
2. Open `http://192.168.4.1/`. The page "SmallTV 와이파이 설정" lists the networks; pick your home Wi-Fi (2.4 GHz only), enter its password and press "연결".
3. Once connected, the screen shows the device's address for 10 seconds. Write it down; it is the `<device address>` in the other pages. The device also answers at `smalltv-xxxx.local` (xxxx = the last four hex digits of its MAC, shown on screen with the IP).

The first screen is the weather face: time, date, temperature, 12-hour rain bars and a 5-day forecast, from Open-Meteo (no key). It needs the place: set 위도 and 경도 on the settings page.

If the ledger sector (0x3FA000) still holds the previous firmware's data, the first boot erases it and starts counting from 1.

Next: [open the settings page](../use/settings.md), put the full image on over the LAN ([update](../use/update.md)).
