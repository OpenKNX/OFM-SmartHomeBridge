# Matter bridge – tests

Two levels, as in OFM-Network (`test/README.md` there):

## Host unit tests (`../native/`)

```sh
test/native/run.sh
```

- Compiles `src/MatterConvert.h` (KNX ↔ Matter conversions, dimmer decision, setup passcode) with the host
  compiler, `-Wall -Wextra -Werror`, AddressSanitizer and UBSan.
- `mini_test.h` is the harness of OFM-Network (`TEST`, `CHECK`, `CHECK_EQ`).

## Hardware-in-the-loop test (`hil/`)

Board: Adafruit Feather ESP32 V2. Two ways to run it:

### A. All device types with the ETS mock (no ETS, no KNX bus needed)

Firmware env `develop_Adafruit_Feather_ESP32_V2_MATTER_MOCK` (OAM-SmartHomeBridge): `-D OPENBUS_ETS_MOCK` loads the
compiled-in configuration `src/EtsMock.cpp` instead of the ETS configuration in the flash (OGM-Common
`doc/ETS-Mock.md`). The flash is not written: after the test, flash the normal env again and the board runs with its
ETS configuration (Matter endpoints of channels the mock does not use stay stored with their ids; the channels of the
mock get new endpoints, they are replaced again by the normal firmware).

The KNX side is followed on the device: the mock firmware logs every telegram of a linked KO
(`EtsMock: KO <nr> send|recv <hex>`), the console command `mock ko <nr> <hex>` simulates a received telegram. The
test uses the web console socket (`ws://<ip>/openbus/ws`, no reset of the board, reconnects after WLAN hiccups).

```sh
pio run -e develop_Adafruit_Feather_ESP32_V2_MATTER_MOCK -t upload     # in OAM-SmartHomeBridge
cd test/hil && npm install
node matter_selftest.mjs --mock --ip <ip> [--code <pairing code>] [--only <name>] [--debug]
pio run -e develop_Adafruit_Feather_ESP32_V2_MATTER -t upload          # back to the ETS configuration
```

Mock channels (KO n of channel c = KO number 410 + 9·(c−1) + (n−1), group addresses 30/(n−1)/c, KO 9: 31/0/c):

| Ch. | Type (ETS) | Matter | Configuration |
|---|---|---|---|
| 1 | Ein-/Ausschaltbares Gerät (10) | On/Off Plug-in Unit | KO1 switch, KO2 status |
| 2 | Licht, Dimmer (20/1) | Dimmable Light | switch-on: last brightness |
| 3 | Steckdose (11) | On/Off Plug-in Unit | |
| 4 | Jalousie (30) | Window Covering (Tilt) | stop KO, position always |
| 5 | Rollladen (31) | Window Covering | stop KO, up/down KO at 0/100 % |
| 6 | Lüfter (80) | Fan | automatic (KO3/KO4) |
| 7 | Tür (91) | Window Covering (Door) | percent, stop |
| 8 | Garagentor (92) | Window Covering (Garage Door) | open/close KO5, status bit "opened" |
| 9 | Schloss (12) | Door Lock | lock = 0 / locked = 0 |
| 10 | Alarm Kontakt (70/0) | Contact Sensor | |
| 11 | Licht, RGB (20/2) | Extended Color Light | switch KO, switch-on: switch KO only |
| 12 | Markise (32) | Window Covering (Awning) | |
| 13 | Fenster (90) | Window Covering (Window) | percent |
| 14–19 | Alarm Bewegung, Präsenz, Wasser, Rauch, CO2, CO (70/1–6) | Occupancy (2×), Water Leak, Smoke CO (2×), Air Quality | |
| 20–22 | Anzeige Temperatur, Feuchte, Helligkeit (60/0–2) | Temperature, Humidity, Light Sensor | |
| 23 | Thermostat (50) | Thermostat | heating + cooling, bit KOs |
| 24 | Thermostat (50) | Thermostat | heating only, HVAC KO (DPT 20.105) |
| 25 | Lüfter (80) | Fan | without automatic |
| 26 | Szene (40) | On/Off Plug-in Unit | scene 5 |
| 27 | Licht, schaltbar (20/0) | On/Off Light | |
| 28 | Anzeige Regen (60/3) | – | no Matter type: no endpoint |

### B. Own ETS configuration (KNXnet/IP routing)

Env `develop_Adafruit_Feather_ESP32_V2_MATTER`, KNX IP over WiFi; the test watches and sends KNXnet/IP routing
telegrams (multicast). Only switch and dimmer: ETS channel with KO1 = switch / brightness, KO2 = feedback.

```sh
node matter_selftest.mjs --switch <endpoint>:<switch GA>:<feedback GA> --dimmer <endpoint>:<brightness GA>:<feedback GA>
```

### Setup

1. Build and flash (the first build compiles ESP-IDF and connectedhomeip, see `doc/matter/Matter-Konzept.md`).
   **Coming from the HomeKit firmware (other partition table):** erase the NVS once
   (`esptool.py --port <port> erase_region 0x9000 0x40000`) and set up WiFi again (`net wifi set`).
   **Coming from the first Matter version (64 KB NVS):** erase only the NVS extension, WiFi and fabrics stay
   (`esptool.py --port <port> erase_region 0x19000 0x30000`).
2. WiFi on the device, IP address from the console (`net`), pairing code from the web page `/matter` or `mt code`.
3. Node.js ≥ 22 (web socket of the mock transport). The first run needs `--code`; the controller keeps its fabric in
   `.matter-hil-storage` (git-ignored), later runs do not need it.

Without `--ip` the controller finds the bridge with mDNS and uses IPv6. `--reset` forgets the bridge; on the device
`mt reset` deletes all fabrics and creates a new passcode / discriminator (new pairing code, `mt code`).

**macOS:** the terminal app needs the "Local Network" permission (multicast for KNXnet/IP and mDNS).

### Why matter.js and not chip-tool

chip-tool has no macOS package; building it needs the whole connectedhomeip tree. matter.js is a complete Matter
controller on npm (pinned version in `package.json`), the test needs only Node.js.

### Tests

| Test | Checks |
|---|---|
| commission | Commissioning on the IP network with the manual pairing code (no BLE) |
| parts_list | Aggregator (endpoint 1) lists the bridged endpoints, each with device type Bridged Node (0x13) |
| mock_endpoints | (mock) every channel has its endpoint with the expected device type and NodeLabel = channel name; rain has none |
| switch_matter_to_knx, plug_…, light_switch_… | On / Off from Matter → exactly one KNX telegram each with 1 / 0 |
| switch_knx_to_matter, plug_…, light_switch_… | KNX status → OnOff attribute; no echo telegram back to KNX |
| switch_burst | 20 fast toggles: ≤ 20 telegrams (changes are combined in the OpenBUS loop), last telegram = final state |
| dimmer_matter_to_knx | MoveToLevelWithOnOff 127 → 50 %; Off → 0 % |
| dimmer_on_off_one_telegram | On → one telegram (ETS switch-on value), Off → one telegram 0 % |
| dimmer_knx_to_matter | KNX 25 % → On + CurrentLevel 64; KNX 0 % → Off, level stays 64; no echo |
| rgb_knx_to_matter | KNX RGB 0x0000FF + switch status → CurrentHue 169, Saturation 254, Level 254, On; no echo |
| rgb_matter_to_knx | MoveToHueAndSaturation red → RGB 0xFF0000; Off / On → switch KO only; MoveToLevel 127 → 0x800000 |
| jalousie_matter_to_knx | GoToLiftPercentage 40 % → position 40 %; GoToTiltPercentage 30 % → slat 30 % |
| jalousie_knx_to_matter | position / slat status → current + target; moving down → OperationalStatus closing; no echo |
| jalousie_stop_while_moving | moving to 100 %, status 70 %: StopMotion → position 70 % (stops the actuator) |
| rolladen_up_down | UpOrOpen → up/down KO 0, DownOrClose → 1, 25 % → position KO |
| rolladen_stop_telegram | UpOrOpen while moving → stop KO, no up/down telegram |
| markise | 40 % → position KO, status → current, Type Awning |
| tuer_…, fenster_… | Matter 0 % (open) → KNX 100 %, 70 % → 30 %; KNX 100 % → 0, 20 % → 8000, opening status; no echo |
| garage_matter_to_knx / _knx_to_matter | UpOrOpen → open/close KO 0, DownOrClose → 1; status bit opened → 0 / closed → 10000 |
| fan_matter_to_knx | FanMode High → switch 1, Auto → automatic 1, Off → automatic 0 + switch 0, PercentSetting 50 → switch 1 |
| fan_knx_to_matter | switch status → High + PercentCurrent 100, automatic status → Auto, both off → Off; no echo |
| fan_without_auto | sequence Off/High; Auto → switch 1, mode shows High, no automatic telegram |
| lock_matter_to_knx | LockDoor / UnlockDoor (timed invoke) → KO 0 / 1 |
| lock_knx_to_matter | status → Locked / Unlocked, blocked → NotFullyLocked; no echo |
| scene | On → exactly one scene telegram (scene 5 = 4), OnOff back to false |
| alarm_contact, _motion, _presence, _leak, _smoke, _co2, _co | KNX alarm 1 / 0 → StateValue, Occupancy, SmokeState / COState Critical, AirQuality Poor / Good |
| display_temperature, _humidity, _lux | 21.5 °C → 2150, 45 % → 4500, 1000 lx → 30001 (±2, DPT 9 rounding) |
| thermostat_matter_to_knx | heating setpoint 22.5 °C, SystemMode Cool / Heat / Off → heating + cooling KOs, cooling setpoint 24 °C |
| thermostat_knx_to_matter | current temperature, setpoint → both setpoints, mode status → SystemMode, heating active → RunningState; no echo |
| thermostat_hvac | heating only: Heat → HVAC 1, Off → 6, Cool refused; HVAC status 1 / 6 → Heat / Off |

Last run (2026-12-02, mock firmware): 46 tests, 0 failed (two runs in a row).

Manual checks (console): `mt mem` before and after a test run (heap leak), restart → same endpoint ids (`mt ep`),
Apple Home / Home Assistant as second controller (multi admin): open the pairing with the button on `/matter`
(5 minutes), the KNX programming mode (PROG button, open as long as the mode is on) or `mt open`.
