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

Board: Adafruit Feather ESP32 V2 (KNX IP over WiFi), OAM-SmartHomeBridge env
`develop_Adafruit_Feather_ESP32_V2_MATTER`.

1. Build and flash: `pio run -e develop_Adafruit_Feather_ESP32_V2_MATTER -t upload`
   (the first build compiles ESP-IDF and connectedhomeip, see `doc/matter/Matter-Konzept.md`).
   **Coming from the HomeKit firmware (other partition table):** erase the NVS once
   (`esptool.py --port <port> erase_region 0x9000 0x10000`) and set up WiFi again (`net wifi set`).
2. ETS: the test needs one switch channel and one dimmer channel with fixed group addresses
   (KO1 = switch / brightness, KO2 = feedback). Note the endpoint numbers from the console (`mt ep`).
3. WiFi on the device, IP address from the console (`net`), pairing code from `mt code`.
4. Install the controller (matter.js, Node.js ≥ 20) and run:

```sh
cd test/hil
npm install
node matter_selftest.mjs --code <manual pairing code> \
     --switch <endpoint>:<switch GA>:<feedback GA> --dimmer <endpoint>:<brightness GA>:<feedback GA>
```

Without `--ip` the controller finds the bridge with mDNS and uses IPv6 (the Matter stack of the bridge answers on IPv6;
`--ip` with the IPv4 address was not reachable in the test). The controller keeps its fabric in `.matter-hil-storage` (git-ignored). The next runs do not need `--code`.
`--reset` forgets the bridge; on the device `mt reset` deletes all fabrics and creates a new passcode / discriminator (new pairing code, `mt code`).

**macOS:** the terminal app needs the "Local Network" permission (multicast for KNXnet/IP and mDNS).

### Why matter.js and not chip-tool

chip-tool has no macOS package; building it needs the whole connectedhomeip tree. matter.js is a complete Matter
controller on npm (pinned version in `package.json`), the test needs only Node.js.

### Tests

| Test | Checks |
|---|---|
| commission | Commissioning on the IP network with the manual pairing code (no BLE) |
| parts_list | Aggregator (endpoint 1) lists the bridged endpoints, each with device type Bridged Node (0x13), NodeLabel = channel name |
| switch_matter_to_knx | On / Off from Matter → exactly one KNX telegram each with 1 / 0 |
| switch_knx_to_matter | KNX feedback → OnOff attribute; no echo telegram back to KNX |
| switch_burst | 20 fast toggles: ≤ 20 telegrams (changes are combined in the OpenBUS loop), last telegram = final state |
| dimmer_matter_to_knx | MoveToLevelWithOnOff 127 → 50 %; Off → 0 % |
| dimmer_knx_to_matter | KNX 25 % → On + CurrentLevel 64; KNX 0 % → Off, level stays 64; no echo |

Manual checks (console): `mt mem` before and after a test run (heap leak), restart → same endpoint ids (`mt ep`),
Apple Home / Home Assistant as second controller (multi admin): open the pairing with the button on `/matter`
(5 minutes), the KNX programming mode (PROG button, open as long as the mode is on) or `mt open`.
