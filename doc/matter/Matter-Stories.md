# Matter Bridge – Stories

Konzept: [Matter-Konzept.md](Matter-Konzept.md) · Branch `v2dev-matter`

Ablauf je Story (Konzept Kap. 7): **Implementierung → Source Review → Fixes → Test auf dem Adafruit-Board → done**.
Für jede Story gilt die Definition of Done:

- Envs bauen: `develop_Adafruit_Feather_ESP32_V2_MATTER`, `develop_Adafruit_Feather_ESP32_V2` (HomeKit,
  Regression), `release_REG1_LAN_TP_BASE`.
- Host-Tests sind grün.
- Das Review ist abgeschlossen und alle Findings sind erledigt oder begründet verworfen.
- Messwerte stehen in der Story: Flash, freier interner Heap / Minimum / größter Block, freies PSRAM.

**Erster Test (MVP)** = M0.1–M0.3, M1.1–M1.5, M2.1, M2.2.

| ID | Story | Abhängig von | MVP |
|---|---|---|---|
| M0.1 | Build-Env und `OPENBUS_MATTER` | – | ✔ |
| M0.2 | PSRAM für Matter | M0.1 | ✔ |
| M0.3 | Netzwerk: IPv6, Matter-Start neben dem Netzwerkmodul, BLE aus | M0.1 | ✔ |
| M1.1 | `MatterBridge`-Grundgerüst | M0.1 | ✔ |
| M1.2 | Endpoint-Lebenszyklus und Persistenz | M1.1 | ✔ |
| M1.3 | Threading: Befehls-Queue, Echo-Unterdrückung | M1.1 | ✔ |
| M1.4 | Commissioning-Daten, Konsole, Webseite | M1.1 | ✔ |
| M1.5 | Test-Infrastruktur (Host + HIL) | M1.1 | ✔ |
| M2.1 | Schalter / Steckdose / Licht schaltbar | M1.2, M1.3 | ✔ |
| M2.2 | Dimmer | M2.1 | ✔ |
| M2.3 | RGB-Licht | M2.2 | |
| M2.4 | Rollladen / Markise / Jalousie | M2.1 | |
| M2.5 | Anzeige: Temperatur / Feuchte / Helligkeit | M2.1 | |
| M2.6 | Alarm-Sensoren | M2.1 | |
| M2.7 | Thermostat | M2.5 | |
| M2.8 | Lüfter | M2.1 | |
| M2.9 | Fenster / Tür / Garagentor | M2.4 | |
| M2.10 | Schloss | M2.1 | |
| M2.11 | Szene | M2.1 | |
| M3.1 | Dauer- und Multi-Admin-Test | alle M2 | |
| M3.2 | Dokumentation | alle | |

---

## Epic M0 – Grundlagen

### M0.1 Build-Env und `OPENBUS_MATTER` (Eigenbuild)

**Als** Entwickler **möchte ich** eine Matter-Env, die ESP-IDF, die Arduino-Libs und esp-matter aus den Quellen baut
und statt HomeKit und Hue nur Matter startet, **damit** wir alle Matter-, CHIP- und IDF-Optionen selbst bestimmen.

Akzeptanzkriterien:

1. `platformio.ini` (OAM) lädt `platformio.esp32idf.ini`. `platformio.custom.ini` enthält `[matter]` und
   `env:develop_Adafruit_Feather_ESP32_V2_MATTER`. Die Env hat:
   - `custom_idf_build`, `custom_sdkconfig`, `custom_component_add = espressif/esp_matter@1.5.1` und
     `custom_component_remove`
   - `build_type = release`
   - `-DEXECUTABLE_COMPONENT_NAME=.dummy`
   - die Skriptliste mit `prepare_webassets.py` (Konzept Kap. 4)
2. `SmartHomeBridgeModule::setup()`:
   - Mit `#ifdef OPENBUS_MATTER` wird nur `MatterBridge` registriert, HomeKit/Hue nicht, unabhängig von den
     ETS-Parametern.
   - WebVisu bleibt.
   - Ohne das Define ist der Code unverändert.
3. `scripts/esp_homekit_sdk.py` überspringt den HomeKit-SDK-Build bei `OPENBUS_MATTER`. HomeKit- und Hue-Quellen
   sind mit `!defined(OPENBUS_MATTER)` geschützt.
4. Partitionstabelle `esp_partition_8MB_matter.csv` (NVS 64 KB, App je 3,5 MB).
5. Nicht benötigte Cluster (`CONFIG_SUPPORT_<X>_CLUSTER=n`) und Komponenten (RainMaker, Insights, Zigbee, SR, Modem)
   sind ausgeschaltet.

Tests:

- Build der Matter-Env und der HomeKit-Env (Regression).
- Flash- und IRAM/DRAM-Werte notieren.
- Boot-Log ohne Fehler.

### M0.2 PSRAM für Matter

**Als** Entwickler **möchte ich**, dass Matter möglichst viel im PSRAM allokiert, **damit** internes RAM für
Netzwerk, KNX und Webserver bleibt.

Akzeptanzkriterien:

1. `custom_sdkconfig` enthält `CONFIG_ESP_MATTER_MEM_ALLOC_MODE_EXTERNAL=y`, `CONFIG_CHIP_MEM_ALLOC_MODE_EXTERNAL=y`
   und `CONFIG_MBEDTLS_EXTERNAL_MEM_ALLOC=y`. Die generierte `sdkconfig.<env>` bestätigt die Werte.
2. BLE ist nicht im Build (`CONFIG_BT_ENABLED=n`, `CONFIG_ENABLE_CHIPOBLE=n`).
3. `mt mem` zeigt internen Heap (frei / Minimum / größter Block) und PSRAM.
4. Messung nach Boot, nach Commissioning und nach dem HIL-Lauf, Tabelle in dieser Story.

Tests: HIL-Lauf mit zwei Kanälen. `mt mem` vor und nach dem Lauf: kein Leck.

### M0.3 Netzwerk: IPv6, Matter-Start neben dem Netzwerkmodul, BLE aus

**Als** Anwender **möchte ich**, dass Matter das vom OpenBUS-Netzwerkmodul aufgebaute WLAN/LAN nutzt,
**damit** keine zweite Netzwerkkonfiguration nötig ist.

Akzeptanzkriterien:

1. IPv6 Link-Local: Bei WLAN legt CHIP die Adresse selbst an (`ConnectivityManagerImpl_WiFi`). OFM-Network wird
   für das MVP nicht geändert. Für Ethernet (REG1) muss OFM-Network IPv6 aktivieren, das ist eine eigene Story,
   wenn Ethernet drankommt.
2. `Matter.setBLECommissioningEnabled(false)` wird vor `Matter.begin()` aufgerufen. Der BT-Speicher ist
   freigegeben, nachgewiesen über den freien Heap vorher und nachher.
3. `Matter.begin()` wird erst nach `openbusNetwork.connected()` aufgerufen. Danach gilt:
   - Die WLAN-Verbindung bleibt bestehen.
   - Webserver, WebVisu und KNX IP funktionieren weiter.
   - Ein WLAN-Reconnect (Router aus und wieder an) stellt Matter wieder her.
4. mDNS: `_matterc._udp` (unkommissioniert) bzw. `_matter._tcp` sind sichtbar (`dns-sd -B`), der OpenBUS-Hostname auch.
5. Ob `esp_matter::attribute::update()` den CHIP-Lock selbst nimmt, ist geklärt (Quelle bzw. Test) und für
   M1.3 dokumentiert.

Tests: HIL: `dns-sd -B _matterc._udp`, Commissioning mit `matter_selftest.mjs`, WLAN-Reconnect,
Webserver-Selftest (`webserver_selftest.py`) mit laufendem Matter.

---

## Epic M1 – Bridge-Infrastruktur

### M1.1 `MatterBridge`-Grundgerüst

Akzeptanzkriterien:

1. `src/MatterBridge.{h,cpp}` : `BridgeBase`, im MVP mit `createSwitch()` und `createDimmer()`. Nicht unterstützte
   Typen liefern über `BridgeBase` `nullptr`.
2. `initialize()`:
   - `MatterNodeAccess::init()` legt den Node an (Konzept 3.1).
   - Anschließend werden der Aggregator (`endpoint::aggregator::create`) und
     `esp_matter_bridge::initialize()` angelegt.
   - Der Node-Label ist der Bridge-Name (UTF-8).
3. `start()` ruft `Matter.begin()` auf, danach `esp_matter_bridge::initialize()` und das Anlegen bzw. Fortsetzen
   der Endpoints (erst nach dem Start möglich, Konzept 3.4). `getInformation()` liefert den Status (commissioned,
   Fabrics, Anzahl der Geräte).
4. Die Klassen haben `operator new` → `HS_MALLOC`. Es gibt keinen SDK-Wrapper. Gemeinsamer Code für die
   Geräteklassen liegt nur in `MatterBridge` (Endpoint anlegen bzw. fortsetzen, Queue) und `MatterConvert.h`.
5. `doc/architecture-ai.md` ist um Matter ergänzt.

Tests: Build. Boot-Log zeigt Root-, Aggregator-Endpoint und Matter-Start.
HIL-Test `parts_list` (Aggregator Endpoint 1 mit den Bridged Nodes).

### M1.2 Endpoint-Lebenszyklus und Persistenz

Akzeptanzkriterien:

1. `MatterBridge::acquireEndpoint(channelIndex, deviceTypeId, MatterEndPoint* owner)` regelt das Anlegen bzw.
   Fortsetzen:
   - `resume_device()` bei gespeicherter Zuordnung und gleichem Device-Type.
   - Bei geändertem Device-Type `remove_device()` und danach `create_device()`.
   - Ohne Zuordnung `create_device()`.
   - Zuordnung Kanal → Endpoint im NVS-Namespace `obmatter`.
2. Nach `createChannels()` werden gespeicherte Endpoints ohne Kanal entfernt.
3. Über `MAX_BRIDGED_DEVICE_COUNT` (62) hinaus wird nicht exportiert. Es gibt eine Warnung im Log und in
   `getInformation()` und auf der Webseite.
4. Jeder Bridged-Node hat NodeLabel = Kanalname (UTF-8, max. 32 Zeichen, gekürzt) und Reachable = true.

Tests:

- HIL: Neustart → identische Endpoint-IDs (`parts-list` vorher und nachher).
- ETS: Kanal löschen → Endpoint ist weg. Typ ändern → neue ID.
- 63 Kanäle → 62 Endpoints und eine Warnung.

### M1.3 Threading: Befehls-Queue, Echo-Unterdrückung

Akzeptanzkriterien:

1. `attributeChangeCB()` der Geräteklassen speichert den neuen Wert nur im Geräteobjekt (unter einem Spinlock) und
   markiert das Gerät. Es gibt keine Heap-Allokation pro Kommando, und keine Queue kann voll laufen.
2. `MatterBridge::loop()` sendet im OpenBUS-Loop für markierte Geräte genau ein KNX-Kommando. Mehrere Änderungen
   seit dem letzten Loop werden zusammengefasst (letzter Wert gewinnt).
3. KNX → Matter-Updates laufen unter `ScopedChipStackLock`. `attribute::update()` sperrt selbst und ruft den
   PRE_UPDATE-Callback auf (Quellcode esp-matter 1.5.1). Das Echo-Flag wird deshalb unter dem Lock gesetzt.
4. Echo: Ein Update aus KNX erzeugt **kein** KNX-Telegramm. Ein Matter-Befehl erzeugt **genau ein** Telegramm.
5. Die Kommando-Struktur und die Echo-Logik sind ohne Arduino testbar (Host-Test).

Tests: Host-Test der Dimmer-Entscheidung (`MatterConvert::dimmerDecision`). HIL `switch_burst`: 20 schnelle
Toggles → höchstens 20 Telegramme, das letzte entspricht dem Endzustand. Ein KNX-Status erzeugt kein Telegramm.

### M1.4 Commissioning-Daten, Konsole, Webseite

Akzeptanzkriterien:

1. Beim ersten Start werden ein zufälliger gültiger Passcode (nicht in der Spec-Sperrliste, z. B. 11111111,
   12345678) und ein Discriminator erzeugt und im NVS gespeichert. Sie werden vor `begin()` gesetzt.
2. Konsole (`processCommand`, Präfix `mt`; `showHelp`):
   - `mt` → Status
   - `mt code` → Pairing-Code und QR-URL
   - `mt ep` → Endpoints mit Kanal, Typ und Name
   - `mt mem` → Heap intern und PSRAM
   - `mt open` → Commissioning-Fenster für 5 Minuten öffnen
   - `mt fabric` → Fabrics, IPK und gespeicherte CHIP-Schlüssel (Diagnose)
   - `mt reset` → Matter-Werksreset (Konzept 3.4)
3. Eigene Webseite `/matter` (Menüpunkt „Matter“): Status, manueller Code, Geräteliste (Kanal, Endpoint, Typ,
   Name). Button „Pairing“ öffnet das Commissioning-Fenster für 5 Minuten und bleibt gedrückt, solange es offen
   ist; erneut drücken schließt es. Bei offenem Fenster steht der QR-Code (SVG, im Gerät erzeugt) mit dem
   Kopplungscode daneben. Die Seite fragt `/matter/pairing` (JSON) alle 3 s ab und lädt bei einer Änderung neu.
4. Pairing im KNX-Programmiermodus: Solange der Programmiermodus an ist (PROG-Taste, ETS, Konsole), bleibt das
   Commissioning-Fenster offen (900 s, danach und nach einem erfolgreichen Pairing wieder geöffnet). Mit dem Ende
   des Programmiermodus schließt es. Der Web-Button ist in dieser Zeit gesperrt.
5. Hersteller und Produkt: `setVendorName("OpenBUS")`, Produktname aus dem Firmware-Namen,
   Seriennummer = KNX-Seriennummer bzw. MAC.

Tests: HIL: Commissioning mit dem angezeigten Code. `mt reset` → Gerät wieder kommissionierbar, alter
Controller verliert das Gerät.

### M1.5 Test-Infrastruktur (Host + HIL)

Akzeptanzkriterien:

1. `OFM-SmartHomeBridge/test/native/` (Muster OFM-Network):
   - `run.sh`, `mini_test.h`, Stubs.
   - Erste Tests für `MatterConvert.h` (Prozent ↔ Level, Prozent ↔ Percent100ths).
2. `test/hil/matter_selftest.mjs` (Node.js, matter.js als Controller) mit:
   - KNXnet/IP-Routing senden/empfangen (cEMI L_Data.ind, GroupValueWrite, DPT 1/5).
   - Commissioning über das IP-Netz, Lesen von Attributen und Senden von Befehlen.
   - PASS/FAIL/XFAIL, `--only`, Exit-Code.
3. `test/hil/README.md` beschreibt:
   - Controller: matter.js (npm, Version fest). chip-tool gibt es für macOS nicht als Paket.
   - ETS-Testkonfiguration (Kanalliste mit GAs).
   - macOS-Berechtigung „Lokales Netzwerk“.
4. Erste Testfälle: `commission`, `parts_list`, die Schalter- und Dimmer-Tests. Neustart-Persistenz und Heap-Leck
   werden manuell über die Konsole geprüft (`mt ep`, `mt mem`).
5. Alle Gerätetypen ohne ETS: Env `develop_Adafruit_Feather_ESP32_V2_MATTER_MOCK` lädt die einkompilierte
   Konfiguration `OAM-SmartHomeBridge/src/EtsMock.cpp` (OGM-Common `doc/ETS-Mock.md`, Flash bleibt unverändert);
   `matter_selftest.mjs --mock` prüft die KNX-Seite über die Webkonsole (KO-Trace, `mock ko`), kein Bus nötig.
   Im Mock-Build entfernt die Bridge keine verwaisten Endpoints, die Endpoints der übrigen Kanäle kommen mit der
   normalen Firmware mit derselben ID zurück.

---

## Epic M2 – Gerätetypen

Gemeinsame ACs für alle M2-Stories:

- Eigene Klasse `<Ordner>/Matter<Typ>.{h,cpp}`, abgeleitet von `<Typ>Bridge` und `MatterEndPoint`,
  direkte esp-matter-Aufrufe, `#ifdef OPENBUS_MATTER`.
- `MatterBridge::createXxx()` enthält nur `new` + `channel.add()`.
- Umrechnungen liegen in `MatterConvert.h` und haben Host-Tests (Grenzwerte, Rundung).
- HIL-Testfälle für beide Richtungen (Matter → KNX-Telegramm, KNX-Status → Matter-Attribut bzw. Report).
- Mapping laut Konzept Kap. 5. Abweichungen werden in der Story begründet.

### M2.1 Schalter / Steckdose / Licht schaltbar

- Typ 10/11 → On/Off Plug-in Unit, Typ 20 (Licht schaltbar) → On/Off Light.
- `setPower()` → OnOff. Befehle On/Off/Toggle → `commandPower()`.
- Tests: Host (keine Umrechnung, Echo-Logik). HIL `onoff on/off/toggle`, KNX-Status → `onoff read on-off`.
- Manuell: Apple Home und Home Assistant schalten.

### M2.2 Dimmer

- Dimmable Light: OnOff + LevelControl.
- Level 1–254 ↔ 0–100 %, mit `MoveToLevel(WithOnOff)` und Transition = 0. Ein Ausschalten ändert den
  gespeicherten Level nicht.
- Tests: Host Level ↔ Prozent (0, 1, 50, 99, 100 und Rundung). HIL `levelcontrol move-to-level`, KNX-Status.

### M2.3 RGB-Licht

- Extended Color Light: HS und XY → RGB (`setRGB`), RGB → HS/XY für den Status, Level aus der RGB-Helligkeit.
- Tests: Host-Farbkonvertierung (Primärfarben, Weiß, Roundtrip-Toleranz). HIL `colorcontrol move-to-hue-and-saturation`.
- Umsetzung `RGB/MatterRGB`: Der Device Type verlangt XY und Farbtemperatur, HS kommt als Feature dazu. Matter →
  KNX: Farbe im aktuellen ColorMode (HS, XY oder Farbtemperatur) bei voller Helligkeit, mit dem Level skaliert →
  ein RGB-Wert. Farbtemperatur wird als RGB-Näherung gesendet. Unveränderte Farbe beim Einschalten → nur
  `commandPower`. KNX → Matter: RGB → HS + Level (und XY), RGB 0 ändert nur den Ein-Zustand (wie HomeKit).

- **Stand:** auf dem Board getestet (HIL mit ETS-Mock, 2026-12-02): `rgb_knx_to_matter`, `rgb_matter_to_knx` grün. Einschalten über Matter folgt dem ETS-Einschaltverhalten (z. B. „Weiß“ sendet 0xFFFFFF statt des Schalt-KOs).

### M2.4 Rollladen / Markise / Jalousie

- Window Covering, Type Rollershade/Awning/Tilt-Blind.
- Lift (und bei Jalousie Tilt) in Percent100ths. Invertierung KNX (0 % = offen) ↔ Matter (0 = offen) prüfen.
- Kommandos: UpOrOpen, DownOrClose, StopMotion, GoToLiftPercentage, GoToTiltPercentage. OperationalStatus aus
  `setMovement()`.
- Tests: Host-Prozent-Umrechnung. HIL alle Kommandos, Fahrstatus.
- Umsetzung `Rolladen/MatterRolladen`, `Jalousie/MatterJalousie`: KNX 0 % = offen = Matter 0, keine Invertierung.
  Typ/EndProductType: Rollladen (31) RollerShadeExterior/RollerShutter, Markise (32) Awning/AwningTerracePatio,
  Jalousie (30) TiltBlindLiftAndTilt/ExteriorVenetianBlind mit Tilt (Lamellen 0–100 %). Die Kommandos setzt der
  CHIP-Server in die Target-Attribute um, die Bridge sendet daraus `commandPosition` / `commandSlatPosition`.
  StopMotion (Target = Current während der Fahrt) sendet die aktuelle Position, bei 0/100 % mit „Stopp
  verwenden“ das Stopp-Telegramm. OperationalStatus aus `setMovement()`; im Stillstand folgt das Target der
  Ist-Position.

- **Stand:** auf dem Board getestet (HIL mit ETS-Mock, 2026-12-02): Jalousie (Höhe, Lamelle, Fahrstatus, StopMotion während der Fahrt), Rollladen (Auf/Ab-KO bei 0/100 %, Stopp-KO während der Fahrt), Markise (Typ Awning) grün.

### M2.5 Anzeige: Temperatur / Feuchte / Helligkeit

- Temperature Sensor (0,01 °C, int16), Humidity Sensor (0,01 %), Light Sensor (log-Skala).
- Ungültige Werte → MeasuredValue `null`.
- Tests: Host (negative Temperaturen, 0 Lux, Maximalwerte). HIL `temperaturemeasurement read measured-value`.
- Umsetzung `Display/MatterDisplay`: nur Temperatur, Feuchte und Lux werden exportiert (wie HomeKit), andere
  Anzeigetypen legen kein Gerät an. Lux 0 → MeasuredValue 0 („zu dunkel“), < 1 lx → 1. Temperatur ohne
  Min/Max (null), weil KNX jeden DPT-9-Wert liefern kann.

- **Stand:** auf dem Board getestet (HIL mit ETS-Mock, 2026-12-02): Temperatur, Feuchte, Helligkeit grün; Anzeige ohne Matter-Typ (Regen) bekommt keinen Endpoint.

### M2.6 Alarm-Sensoren

- Contact → Contact Sensor (`setBooleanStateValue`), Bewegung und Anwesenheit → Occupancy Sensor,
  Leck → Water Leak Detector.
- Rauch und CO → Smoke CO Alarm. CO2 → Air Quality Sensor + CO2-Cluster (Alarm → AirQuality Poor).
- Tests: HIL je Untertyp, Subscription-Report bei einer Änderung.
- Umsetzung `Alarm/MatterAlarm`: Kontakt: KNX „erkannt“ (Alarm) ist der offene Kontakt (HomeKit
  CONTACT_NOT_DETECTED), BooleanState StateValue = !erkannt (true = Kontakt geschlossen). Bewegung → Occupancy
  Sensor mit Feature PIR, Anwesenheit → Feature Other. Rauch / CO → Smoke CO Alarm mit dem jeweiligen Feature,
  State Critical/Normal und ExpressedState. CO2 → Air Quality Sensor ohne CO2-Konzentrations-Cluster (KNX liefert
  nur den Alarm, keinen ppm-Wert).

- **Stand:** auf dem Board getestet (HIL mit ETS-Mock, 2026-12-02), alle sieben Untertypen grün. Fix: Kontakt / Wasser (BooleanState) und CO2 (AirQuality) sind in connectedhomeip code-gesteuerte Cluster, `attribute::update()` erreichte den Controller nicht — `MatterAlarm` setzt jetzt den Cluster selbst (`BooleanStateCluster::SetStateValue`, `AirQuality::Instance::UpdateAirQuality`).

### M2.7 Thermostat

- Thermostat: LocalTemperature, Occupied Heating/Cooling Setpoint, SystemMode (Off/Heat/Cool/Auto je nach
  ETS-Konfiguration), ThermostatRunningState aus `setCurrentState()`.
- Feature Map passend zur Kanalkonfiguration. Ein Setpoint vom Controller ruft den passenden KNX-Befehl auf.
- Tests: Host Modus-Mapping. HIL Setpoint schreiben, Modus wechseln, Ist-Temperatur.
- Umsetzung `Thermostat/MatterThermostat` (Klasse `MatterThermostatDevice`, `MatterThermostat` gibt es schon in
  der Arduino-Matter-Library): Features Heating/Cooling aus `ParamBRI_CHThermostatMode`, Auto nur wenn beides
  aktiv ist. **Ein KNX-Sollwert** wird als Heating- und Cooling-Setpoint angezeigt, MinSetpointDeadBand 0. Ein vom
  Controller geschriebener Setpoint (bei beiden geändert und Modus Kühlen: der Cooling-Setpoint) wird der neue
  KNX-Sollwert, der andere Setpoint folgt. Grenzen 5–35 °C. Ein SystemMode, den die ETS-Konfiguration nicht
  erlaubt (`commandMode` = false), springt auf den KNX-Modus zurück.

- **Stand:** auf dem Board getestet (HIL mit ETS-Mock, 2026-12-02): Heizen+Kühlen mit Bit-KOs und Heizen mit HVAC-KO grün (Setpoints, Modi, Ist-Temperatur, Kühlen abgelehnt ohne Kühlen). Fixes: `ThermostatRunningState` wird angelegt (vorher kam „Heizen aktiv“ nicht an); `KnxChannelThermostat` meldete einen neuen Sollwert den anderen Bridges als Ist-Temperatur und las beim Start die KOs der nicht konfigurierten Betriebsart.

### M2.8 Lüfter

- Fan: FanMode Off/On/Auto (`setPower`, `setAutomatic`). FanModeSequence Off/On/Auto ohne Stufen.
- Tests: HIL `fancontrol write fan-mode`.
- Umsetzung `Fan/MatterFan` (Klasse `MatterFanDevice`, Namenskonflikt wie beim Thermostat): FanModeSequence
  Off/High, mit Automatik Off/High/Auto. KNX ein = High (PercentSetting 100), aus = Off, Automatik = Auto.
  PercentSetting > 0 vom Controller schaltet ein. Off schaltet auch die Automatik aus.

- **Stand:** auf dem Board getestet (HIL mit ETS-Mock, 2026-12-02): mit und ohne Automatik grün. Fixes: Feature Auto (AUT) bei konfigurierter Automatik; ohne Automatik nimmt der CHIP-Server FanMode Auto trotzdem an → der Lüfter wird eingeschaltet und zeigt High; `KnxChannelFan` meldete die Automatik den anderen Bridges als Ein/Aus.

### M2.9 Fenster / Tür / Garagentor

- **Entscheidung zu Beginn:** Closure / Closure Panel (Matter 1.5) oder Window Covering. Kriterium ist die
  Bedienbarkeit in Apple Home und Home Assistant (vorab kurzer Test mit einem Kanal).
- Positionen, Fahrstatus und Hinderniserkennung abbilden.
- Tests: HIL Öffnen, Schließen, Position. Manuelle Controller-Prüfung.
- **Entscheidung:** Window Covering für alle drei Typen. Die Closure-Cluster sind in der sdkconfig abgeschaltet
  (`CONFIG_SUPPORT_CLOSURE_*_CLUSTER=n`), die Controller-Unterstützung ist unklar. Umsetzung
  `DoorWindow/MatterDoorWindow`: KNX-Position 100 % = offen = Matter 0 (invertiert zu den Rollläden).
  Fenster/Tür: Shutter/SwingingShutter, Garagentor: RollerShadeExterior/RollerShutter. Hinderniserkennung hat in
  Window Covering kein Attribut und wird nicht exportiert.

- **Stand:** auf dem Board getestet (HIL mit ETS-Mock, 2026-12-02): Tür und Fenster (Prozent), Garagentor (Auf/Zu-KO, Rückmeldung als Bit) in beiden Richtungen grün.

### M2.10 Schloss

- Door Lock ohne PIN/Benutzer: LockState (Locked/Unlocked/NotFullyLocked bei blockiert), Lock/Unlock-Commands,
  Locking/Unlocking als Zwischenzustand.
- Hinweis: Apple Home verlangt bei Schlössern eine Bestätigung. Das ist erwartetes Verhalten.
- Tests: Host State-Mapping. HIL `doorlock lock-door` / `unlock-door` (timed invoke).
- Umsetzung `Lock/MatterLock`: LockDoor/UnlockDoor laufen über die App-Callbacks des CHIP-Door-Lock-Servers
  (`emberAfPluginDoorLockOnDoorLockCommand` / `...Unlock...`, dazu `emberAfDoorLockClusterInitCallback`, den
  esp-matter von der Anwendung erwartet). Sie markieren das Gerät, der Loop sendet `commandLock`. Der LockState
  folgt der KNX-Rückmeldung. Locking/Unlocking hat in Matter keinen eigenen Zustand und wird ignoriert.

- **Stand:** auf dem Board getestet (HIL mit ETS-Mock, 2026-12-02): LockDoor / UnlockDoor (timed invoke), Status verriegelt / entriegelt / blockiert grün.

### M2.11 Szene

- On/Off Plug-in Unit: On → Szene auslösen, dann automatisch wieder Off (`setActivating(false)`).
- Tests: HIL On → genau ein Szenen-Telegramm, danach OnOff = false.
- Umsetzung `Scene/MatterScene`: On → `commandActivate`, OnOff bleibt an, bis der Kanal nach ca. 1 s
  `setActivating(false)` meldet. Ein Off vom Controller während der Aktivierung wird zurückgesetzt.

- **Stand:** auf dem Board getestet (HIL mit ETS-Mock, 2026-12-02): On → genau ein Szenen-Telegramm, OnOff danach wieder aus.

---

## Epic M3 – Abnahme

### M3.1 Dauer- und Multi-Admin-Test

- 24 h mit Subscriptions von zwei Controllern (Apple Home + Home Assistant, Multi-Admin über
  Pairing-Button, Programmiermodus oder `mt open` / „Gerät freigeben“).
- Kriterium: keine Resets (`coredump` leer), interner Heap-Minimum > 30 KB (Grenzwert in M0.2 festlegen),
  keine Loop-Zeit-Warnungen.
- 30 Endpoints gleichzeitig, KNX-Lastsimulation über das HIL-Skript (10 Telegramme/s).

### M3.2 Dokumentation

- `doc/Applikationsbeschreibung-SmartHomeBridge.md`: Matter-Abschnitt (Commissioning, Limits, unterstützte Geräte).
- README-Tabelle: Spalte Matter.
- `doc/architecture-ai.md`: Matter-Schicht und Thread-Regeln.

---

## Später (nicht im ersten Test)

- ETS-Parameter für Matter (Aktivierung, Pairing-Code-Anzeige, Koexistenz mit HomeKit, Matter statt `#define`).
- HomeKit und Matter gleichzeitig (RAM-Messung als Voraussetzung).
- Mehr als 30 Geräte über einen eigenen Framework-Lib-Build mit höherem `CONFIG_ESP_MATTER_MAX_DYNAMIC_ENDPOINT_COUNT`.
- REG1-LAN-Hardware (Matter über Ethernet, `selectNetwork(MATTER_NETWORK_ETHERNET)`).
- Eigene Vendor-/Product-ID, DAC und Zertifizierung, Matter-OTA.
