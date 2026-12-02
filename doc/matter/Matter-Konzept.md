# Matter Bridge – Konzept

Stand: 2026-11-30 · Branch `v2dev-matter` (OFM-SmartHomeBridge + OAM-SmartHomeBridge) · Status: Entwurf zur Abstimmung

Stories: [Matter-Stories.md](Matter-Stories.md)

## 1. Ziel

Die SmartHomeBridge bekommt eine Matter Bridge, die alle KNX-Kanäle als *bridged devices* nach Matter
abbildet (Apple Home, Google Home, Home Assistant, Alexa über Matter).

Erster Test:

- Die ETS-Applikation bleibt unverändert.
- Mit `-D OPENBUS_MATTER` wird statt HomeKit und Hue nur die Matter Bridge gestartet. Die ETS-Parameter
  `HomeKitEnabled` und `HueEnabled` werden dann ignoriert. WebVisu bleibt aktiv.
- Zielhardware ist das Adafruit Feather ESP32 V2 (8 MB Flash, 2 MB PSRAM, WLAN, KNX IP über WLAN).

Nicht Teil des ersten Tests: ETS-Parameter für Matter, HomeKit und Matter gleichzeitig, mehr als 30 Geräte,
Ethernet-Hardware (REG1), zertifizierte Vendor-/Product-ID, OTA über Matter.

## 2. Ausgewertete Quellen

| Quelle | Ergebnis |
|---|---|
| Espressif-Blog „Matter Bridge for non-Matter devices“ | Architektur: Endpoint 0 Root Node, Endpoint 1 Aggregator, je Fremdgerät ein Endpoint mit Device Type *Bridged Node* (0x0013) + Funktionstyp, Cluster *Bridged Device Basic Information* (0x0039). |
| CHIP `examples/bridge-app/esp32` | Low-Level-Variante mit `DECLARE_DYNAMIC_ENDPOINT`, `emberAfSetDynamicEndpoint`, externen Attribut-Callbacks. Nur On/Off, keine Persistenz, keine Thread-Sicherheit, Prototyp. Ein eigenes ESP-IDF-/CHIP-Build wäre nötig. **Für uns nicht geeignet.** |
| esp-matter (`esp_matter_bridge`) | High-Level-Variante: `esp_matter_bridge::create_device()` / `resume_device()` / `remove_device()` legt Bridged-Node-Endpoints dynamisch an und speichert Endpoint-ID und Device-Type im NVS. Device-Typen über `esp_matter::endpoint::<typ>::add()` / `::create()`. **Das nehmen wir.** |
| Installiertes Framework (pioarduino, Arduino-ESP32 **3.3.12**, ESP-IDF **5.5.5**) | Enthält vorkompiliert `esp_matter` **1.5.1**, `esp_matter_bridge` und die Arduino-Library `Matter`. Die vorkompilierte Konfiguration ist aber fest (30 Geräte, BLE an, internes RAM für CHIP/mbedTLS, alle Cluster). |

**Entscheidung: eigener Build.** ESP-IDF, die Arduino-Libs und esp-matter (inkl. connectedhomeip) werden aus den
Quellen gebaut, über den pioarduino-„Hybrid Compile“ (`custom_sdkconfig`, wie OGM-Common `platformio.esp32idf.ini`,
siehe `lib/OGM-Common/scripts/idf/idf-build-architecture.md`). esp-matter kommt als IDF-Komponente dazu
(`custom_component_add = espressif/esp_matter@1.5.1`). Damit sind alle Matter-, CHIP- und IDF-Optionen über
Kconfig einstellbar. Das Ergebnis ersetzt die Libs im Framework-Paket. Eine Env ohne `custom_sdkconfig`
installiert danach das Originalpaket neu.

Erkenntnisse aus dem Eigenbuild:

| Thema | Ergebnis |
|---|---|
| `gn` / connectedhomeip | Nicht nötig. Die Registry-Komponente baut CHIP über CMake. |
| Hauptkomponente | esp-matter linkt die Komponente `main`. Im Lib-Build von pioarduino heißt sie `.dummy` → `board_build.cmake_extra_args = -DEXECUTABLE_COMPONENT_NAME=.dummy`. |
| App-Build-Flags im IDF-Build | Die `build_flags` der Env landen auch im IDF-Build (`-D SOC_TOUCH_SENSOR_NUM=0` brach esp-modbus) → in der Matter-Env entfernt. |
| Cluster-Auswahl | Jeder Cluster hat `CONFIG_SUPPORT_<X>_CLUSTER`. Nicht benötigte Cluster (Medien, Energie, Haushaltsgeräte, Kamera, Closure …) sind aus. Closure-Control kompiliert mit GCC 14 / gnu++2b nicht. |
| Endpoint-Limit | `CONFIG_ESP_MATTER_MAX_DYNAMIC_ENDPOINT_COUNT=151` → 149 Geräte (Root + Aggregator abgezogen) = alle Kanäle der ETS-Applikation. |

## 3. Architektur

Das Muster ist dasselbe wie bei HomeKit (siehe `doc/architecture-ai.md`). Die Bridge-Klasse ist Factory und
Infrastruktur, die Fachlogik liegt je Gerätetyp in einer eigenen Klasse im Geräteordner.

**Unterschied zu HomeKit: Es gibt keinen SDK-Wrapper.** HomeKit braucht `HomeKitSdk/*`
(Accessory/Service/Characteristic im HomeSpan-Stil). Bei Matter rufen die Geräteklassen die esp-matter-API
direkt auf (`esp_matter::endpoint::*`, `esp_matter::cluster::*`, `esp_matter::attribute::update`,
`chip::app::Clusters::*`). Gemeinsam genutzt werden nur die Bridge-Infrastruktur (`MatterBridge`) und reine
Umrechnungsfunktionen (`MatterConvert.h`).

```
SmartHomeBridgeModule
  ├─ #ifdef OPENBUS_MATTER → addBridge(new MatterBridge())      (HomeKit/Hue nicht)
  ├─ #else                 → HomeKitBridge / HueBridge laut ETS
  └─ WebVisuBridge (unverändert)

MatterBridge : BridgeBase                         src/MatterBridge.{h,cpp}
  ├─ initialize(): Node (Endpoint 0) + Aggregator (Endpoint 1), esp_matter_bridge::initialize()
  ├─ createSwitch/createDimmer/... : new MatterSwitch(...) → channel.add(...)
  ├─ start(): veraltete Endpoints entfernen, Matter.begin()
  ├─ loop(): Befehls-Queue abarbeiten (Matter → KNX)
  └─ Konsole "mt …", Webseite (Pairing-Code/QR), getInformation()

Geräteklassen (Fachlogik, direkte esp-matter-Aufrufe)
  Switch/MatterSwitch      Dimmer/MatterDimmer      RGB/MatterRGB
  Jalousie/MatterJalousie  Rolladen/MatterRolladen  Thermostat/MatterThermostat
  Display/MatterDisplay    Alarm/MatterAlarm        Fan/MatterFan
  DoorWindow/MatterDoorWindow  Scene/MatterScene    Lock/MatterLock
  (Klassennamen MatterThermostatDevice / MatterFanDevice: MatterThermostat und MatterFan gibt es schon in der
   Arduino-Matter-Library)

MatterConvert.h   reine Funktionen (KNX-Wert ↔ Matter-Wert), ohne Arduino-/SDK-Abhängigkeit → Host-Tests
```

Alle Matter-Dateien stehen unter `#ifdef OPENBUS_MATTER` (zusätzlich zu `SMARTHOMEBRIDGE_DEVICESONLY`).
Ohne das Define bleibt der Build byte-identisch zu heute.

### 3.1 Einstieg in die Arduino-Matter-Library

Die Arduino-Library `Matter` übernimmt Dinge, die wir nicht nachbauen wollen: WLAN-Stack-Init passend zu CHIP
(Linker-Wrap `InitWiFiStack`), `esp_matter::start()`, DNS-SD-Neustart bei IP-Wechsel, BLE-Policy,
Pairing-Code/QR (`Matter.getManualPairingCode()`, `getOnboardingQRCodeUrl()`), `decommission()`,
`setSetupPasscode()` und `setSetupDiscriminator()`.

Den Node legt dort `ArduinoMatter::_init()` an. Die Methode ist `protected static` und nur für die
Arduino-Endpoint-Klassen freigegeben. Zugriff bekommen wir über eine abgeleitete Klasse, ohne die Library zu
patchen:

```cpp
class MatterNodeAccess : public ArduinoMatter { public: static void init() { _init(); } };
```

Die Callbacks von `node::create()` liefern `priv_data` als `MatterEndPoint*` und rufen bei `PRE_UPDATE` dessen
`attributeChangeCB()` auf. Unsere Geräteklassen erben deshalb zusätzlich von `MatterEndPoint` und übergeben
`this` als `priv_data` beim Anlegen des Endpoints. Das Routing der Attributänderungen kommt damit ohne eigenen
Dispatcher aus.

### 3.2 Geräteklasse – Muster (Beispiel Switch)

```cpp
class MatterSwitch : public SwitchBridge, public MatterEndPoint
{
    esp_matter_bridge::device_t* _device = nullptr;
public:
    void setup(uint8_t _channelIndex) override;   // Endpoint anlegen/fortsetzen: on_off_light | on_off_plug_in_unit
    void setPower(bool on) override;              // KNX → Matter: attribute::update(OnOff::Id, OnOff::Attributes::OnOff::Id)
    bool attributeChangeCB(uint16_t ep, uint32_t cluster, uint32_t attr, esp_matter_attr_val_t* val) override;
                                                  // Matter → KNX: nur in die Queue, Ausführung in loop()
};
```

- `setup()` holt sich über `MatterBridge` den Endpoint: `resume_device()`, wenn für den Kanal mit demselben
  Device-Type schon ein Endpoint gespeichert ist, sonst `create_device()`. Dann folgen die Device-Type-
  spezifischen Cluster (`on_off_light::add(ep, &cfg)` o. ä.), NodeLabel = Kanalname (UTF-8) und Reachable = true.
- Mapping KNX-Gerätetyp → Matter siehe Kapitel 5.

### 3.3 Threads und Nebenläufigkeit

| Richtung | Thread | Regel |
|---|---|---|
| Matter → KNX (`attributeChangeCB`, PRE_UPDATE) | CHIP-Task | **Nie** direkt `_channel->commandX()` aufrufen. Ein kleines Kommando (`device*`, cluster, attribute, Wert) in eine FreeRTOS-Queue der `MatterBridge` legen und `true` zurückgeben. `MatterBridge::loop()` führt es im OpenBUS-Loop aus. |
| KNX → Matter (`setPower()` usw.) | OpenBUS-Loop | `esp_matter::attribute::update()` unter `esp_matter::lock::ScopedChipStackLock`. Ob `update()` intern selbst sperrt, prüft Story M0.3. |
| Echo | – | `attribute::update()` kann denselben PRE_UPDATE-Callback auslösen. Die Geräteklasse unterdrückt Callbacks während ihres eigenen Updates (Flag) und sendet nicht doppelt auf den Bus. Verifikation in M1.3. |

### 3.4 Endpoints und Persistenz

Matter-Controller merken sich Räume, Namen und Automationen je **Endpoint-ID**. Die IDs müssen deshalb über
Neustart und ETS-Programmierung stabil bleiben.

- `esp_matter_bridge` speichert je Endpoint `{parent, endpoint_id, device_type_id}` im NVS.
- Die `MatterBridge` speichert zusätzlich im NVS-Namespace `obmatter` die Zuordnung Kanal → Endpoint-ID
  (Key `c<kanal>`).
- Endpoints werden erst **nach** `esp_matter::start()` angelegt bzw. fortgesetzt: `endpoint::resume()` verlangt
  eine ID kleiner als der Zähler `min_unused_endpoint_id`, und den liest esp-matter erst in `start()` aus dem NVS.
  Die Geräteklassen melden sich deshalb in `setup()` nur an. `MatterBridge::start()` ruft `Matter.begin()` auf und
  legt danach die Endpoints an (`endpoint::enable()` meldet sie den Controllern).
- Start:
  1. Gespeicherte Zuordnung vorhanden und Device-Type gleich → `resume_device()` (gleiche ID).
  2. Device-Type geändert → `remove_device()` + `create_device()` (neue ID, der Controller sieht ein neues Gerät).
  3. Nach `createChannels()`: gespeicherte Endpoints ohne Kanal → `remove_device()` + `erase_bridged_device_info()`.
- Limit: `MAX_BRIDGED_DEVICE_COUNT` (62 mit dem eigenen Build). Weitere Kanäle werden nicht exportiert und mit einer
  Warnung auf Konsole und Webseite gemeldet.
- Werksreset (`mt reset`): `esp_matter_bridge::factory_reset()`, Zuordnung löschen, `Matter.decommission()`.

### 3.5 Netzwerk und Commissioning

- Das OpenBUS-Netzwerkmodul bleibt Herr über WLAN und LAN. Matter startet erst in `start()`, also wenn
  `openbusNetwork.connected()` true ist (bestehender Ablauf in `SmartHomeBridgeModule::loop()`).
- **Commissioning on-network**, kein BLE: `Matter.setBLECommissioningEnabled(false)` vor `Matter.begin()`.
  Das Gerät ist schon im Netz, und BLE kostet auf dem ESP32 viel internes RAM.
- **IPv6 ist Pflicht** (Link-Local reicht). OFM-Network aktiviert IPv6 heute nicht. Das muss nachgerüstet
  werden (`WiFi.enableIPv6()` bzw. `ETH.enableIPv6()` vor `begin`, Story M0.3).
- mDNS: OFM-Network nutzt `MDNS.begin(hostname)`, CHIP veröffentlicht `_matter._tcp` /
  `_matterc._udp`. Beide sollen dieselbe mDNS-Komponente nutzen. Verifikation in M0.3.
- Setup-Daten: Im ersten Test nehmen wir die Test-Daten des vorkompilierten Example-Providers
  (Passcode 20202021, Discriminator 3840, Test-DAC, VID 0xFFF1 / PID 0x8000). Controller zeigen
  „nicht zertifiziertes Gerät“.

  Danach (M1.4): Passcode und Discriminator werden beim ersten Start zufällig erzeugt, im NVS gespeichert und
  vor `begin()` gesetzt (`setSetupPasscode()` / `setSetupDiscriminator()`). Pairing-Code und QR-URL erscheinen
  auf der Konsole, Pairing-Code und QR-Code (bei offenem Pairing) auf der Webseite.

  Pairing (Commissioning-Fenster): offen, solange der KNX-Programmiermodus an ist; über die Webseite oder
  `mt open` für 5 Minuten ohne Programmiermodus. Ohne Fabric öffnet der Stack das Fenster nach dem Start selbst.

### 3.6 Speicher (internes RAM und PSRAM)

Das knappe interne RAM (ca. 320 KB DRAM auf dem ESP32) ist das Hauptrisiko. Mit dem eigenen Build wird das über
Kconfig gelöst, ohne Linker-Wraps:

| # | Maßnahme | Kconfig / Umsetzung |
|---|---|---|
| 1 | esp-matter-Datenmodell (Endpoints, Cluster, Attribute) ins PSRAM | `CONFIG_ESP_MATTER_MEM_ALLOC_MODE_EXTERNAL=y` |
| 2 | CHIP-Allokationen (`chip::Platform::MemoryAlloc`) ins PSRAM | `CONFIG_CHIP_MEM_ALLOC_MODE_EXTERNAL=y` |
| 3 | mbedTLS (CASE/PASE-Sessions, Zertifikate) ins PSRAM | `CONFIG_MBEDTLS_EXTERNAL_MEM_ALLOC=y` |
| 4 | Kein Bluetooth | `CONFIG_BT_ENABLED=n`, `CONFIG_ENABLE_CHIPOBLE=n`, Commissioning über das IP-Netz |
| 5 | Kein Thread, keine CHIP-Shell, kein OTA-Requestor, keine unbenutzten Cluster | `CONFIG_ENABLE_MATTER_OVER_THREAD=n`, `CONFIG_OPENTHREAD_ENABLED=n`, `CONFIG_ENABLE_CHIP_SHELL=n`, `CONFIG_ENABLE_OTA_REQUESTOR=n`, `CONFIG_SUPPORT_<X>_CLUSTER=n` |
| 6 | Eigene Objekte | Geräteklassen über `operator new` → `HS_MALLOC` (wie `ChannelBridge`). Ein Kommando Matter → KNX belegt keinen Heap (Werte im Geräteobjekt). |
| 7 | Kein HomeKit/Hue im Matter-Build | `scripts/esp_homekit_sdk.py` überspringt den SDK-Build, HomeKit-/Hue-Quellen sind mit `!defined(OPENBUS_MATTER)` ausgeblendet |
| 8 | Internes 8-Bit-DRAM für den WLAN-Treiber freihalten | `CONFIG_SPIRAM_TRY_ALLOCATE_WIFI_LWIP=y`, `CONFIG_ESP_WIFI_STATIC_RX_BUFFER_NUM=4`, `..._DYNAMIC_RX/TX_BUFFER_NUM=16` (Werte der Arduino-Matter-Lib; deren eigene WLAN-Init greift nicht, weil OpenBUS das WLAN vorher startet) |
| 9 | Sockets | `CONFIG_LWIP_MAX_SOCKETS=24`. Mit 16 bekam der Webserver neben Matter keinen Socket mehr (`httpd_server_init … (105)`). |
| 10 | Statische Daten (`.bss`) von esp-matter/CHIP ins PSRAM (ca. 86 KB: `Server`, `InteractionModelEngine`, Cluster-Server, …) | `CONFIG_SPIRAM_ALLOW_BSS_SEG_EXTERNAL_MEMORY=y` (verschiebt auch `.bss` von lwIP, net80211, pp) und das Linker-Fragment `components/openbus_extram/linker.lf` in OAM-SmartHomeBridge (`libespressif__esp_matter.a` → `extram_bss`) |
| 11 | PSRAM beim Boot initialisieren | `CONFIG_SPIRAM_BOOT_HW_INIT=y`, `CONFIG_SPIRAM_BOOT_INIT=y`. Arduino initialisiert das PSRAM sonst erst in `initArduino()`: `.bss` im PSRAM wird dann nicht genullt und die C++-Konstruktoren laufen vorher (Absturz `LoadProhibited` in `netif_invoke_ext_callback`). Ohne PSRAM startet der Matter-Build nicht. |
| 12 | OGM-Common-Facade `openbus` (5,7 KB) ins PSRAM | `EXT_RAM_BSS_ATTR` in `OGM-Common/src/OpenBUS/Facade.cpp`, nur auf dem ESP32 mit `CONFIG_SPIRAM_ALLOW_BSS_SEG_EXTERNAL_MEMORY` und `CONFIG_SPIRAM_BOOT_INIT` (andere Builds unverändert). Kein ESP32-Code mit gesperrtem Cache (IRAM-ISR) greift auf die Facade zu. |

**Kconfig-Auswahlgruppen:** pioarduino ersetzt Einträge des Arduino-sdkconfig-Templates zeilenweise. Bei einer
Auswahlgruppe (z. B. `..._MEM_ALLOC_MODE_DEFAULT/INTERNAL/EXTERNAL`) bleibt die alte Auswahl stehen und die zuletzt
genannte gewinnt. Deshalb werden die anderen Mitglieder in `custom_sdkconfig` ausdrücklich abgeschaltet
(`'# CONFIG_… is not set'` in Hochkommas). Kontrolle im erzeugten `sdkconfig.<env>`. Im 1. Stand griffen die
Punkte 1 und 2 deshalb nicht.

**Messung auf dem Adafruit-Board (1. Stand, 62 Endpoints):** Vor dem Matter-Start waren 29 KB 8-Bit-DRAM frei, danach nur
noch wenige KB. `heap_caps_get_free_size(MALLOC_CAP_INTERNAL)` zählt IRAM mit und zeigte trotzdem „39 KB frei“. Folge:
IPv6-Pakete über ca. 900 Byte wurden nicht gesendet (`esp_wifi_internal_tx` → `ESP_ERR_NO_MEM` → lwIP `ERR_MEM`). Das
betraf auch Ping6 (≥ 851 Byte Payload), während IPv4-Echos funktionierten, weil sie den RX-Puffer wiederverwenden.
Commissioning und einzelne Attribute gingen, große Reports und Subscriptions nicht. `mt mem` zeigt deshalb 8-Bit-DRAM
und DMA getrennt.

**Messung nach den Punkten 10 und 11 (62 Endpoints, kommissioniert, 1 Fabric):** 93 KB 8-Bit-DRAM frei (Minimum 92 KB,
größter Block 90 KB), PSRAM 1,59 MB frei. Statisch belegtes DRAM 53 KB statt 140 KB. Die große PartsList (62
Endpoints mit NodeLabel) wird gelesen, keine `ERR_MEM` mehr.

Nach Punkt 12: 96,6 KB 8-Bit-DRAM frei (Minimum 96 KB), PSRAM 1,59 MB frei.

Task-Stacks bleiben im internen RAM. Was statisch noch im DRAM liegt (ca. 36 KB):
FreeRTOS 5,3 KB, WLAN/PHY-Blobs 5,5 KB, Arduino-Core 3,3 KB, OFM-Network 2,6 KB, LogicModule 2,4 KB, mDNS 2,1 KB,
ArduinoOTA 1,8 KB, FileTransfer 1,7 KB. Messwerte über die Konsole `mt mem` und `mem`.

### 3.6a ESP32-P4 (AB-SmartHouse AB-IP-1TP)

Env `develop_AB_ESP32_P4_1TP_MATTER` (OAM-SmartHomeBridge): KNX TP + Ethernet, Matter über Ethernet
(`CONFIG_ENABLE_WIFI_STATION=n`, `CONFIG_ENABLE_ETHERNET_TELEMETRY=y`), 16 MB Flash, Tabelle
`esp_partition_16MB_matter.csv`. Baut (Flash 2,16 MB = 51 % des App-Slots), auf Hardware nicht getestet.
Chip-Revision v3.x → Board `esp32-p4_r3` (`esp32-p4` wäre für Revisionen vor v3; eine Firmware für die falsche Revision startet nicht).

RAM: Die nullinitialisierten Daten von esp-matter/CHIP (`.bss`, ~150 KB, größter Block die Farbsteuerung mit ~40 KB:
Übergangszustände für jedes der 151 möglichen Endpoints) liegen auf dem P4 im internen SRAM. Die Linker-Fragment-Zuordnung
`components/openbus_extram` (auf dem ESP32/Feather: ~137 KB im PSRAM) greift im Linker-Template des P4 nicht. Unkritisch:
der P4 hat 768 KB internes SRAM, die Build-Anzeige „52 %“ bezieht sich auf die 320 KB aus der Board-Definition.

Nötige Anpassungen:
- `esp_wifi_remote`/`esp_hosted` (WLAN über Co-Prozessor) aus den Arduino-Komponenten entfernt (Versionskonflikt
  mit esp-matter), `CONFIG_ESP_HOSTED_ENABLED` aus.
- CHIP-Kconfig kennt keinen GPIO-Bereich für den P4 (kconfgen bricht ab): Komponente `components/openbus_kconfig`.
- OFM-Network: WLAN-Ereignisse nur, wenn der Chip WLAN hat (`SOC_WIFI_SUPPORTED || CONFIG_ESP_HOSTED_ENABLED`).
- Der Arduino-Core liefert esp-matter und qrcode für den P4 nicht mit: OGM-Common `idf_export_components.py`
  (`custom_idf_export`) holt Header, Defines und Bibliotheken aus dem IDF-Build. qrcode ist in der
  Arduino-Komponentenliste für den P4 per Regel ausgeschlossen: entfernt und ohne Regel neu hinzugefügt.
- OGM-Common `create_esp32_image.py`: App im Factory-Image am Offset der ersten App-Partition (vorher fest 0x10000,
  falsch für beide Matter-Tabellen), doppelte `boot_app0.bin` nur einmal.

### 3.7 Flash und Partitionen

`esp_partition_8MB_matter.csv` (nur Matter-Env):

| Partition | Offset | Größe | Zweck |
|---|---|---|---|
| nvs | 0x9000 | 256 KB | Matter: Fabrics, Schlüssel, ACL, Bridge-Endpoints, Attribute; OpenBUS/WLAN |
| otadata | 0x49000 | 8 KB | OTA |
| app0 / app1 | 0x50000 / 0x390000 | je 3,25 MB | Firmware (OTA) |
| spiffs | 0x6D0000 | 960 KB | LittleFS (Bilder WebVisu) |
| coredump | 0x7C0000 | 64 KB | |
| openbus / knx / other | 0x7D0000… | wie bisher | |

`esp_partition_16MB_matter.csv` (16 MB Flash, z. B. ESP32-P4; eigenes Layout, nicht OTA-kompatibel zur
`esp32_16mb.csv` von OGM-Common, die IP-Router und NeoPixel nutzen):

| Partition | Offset | Größe | Reserve |
|---|---|---|---|
| nvs | 0x9000 | 404 KB | 149 Endpoints ≈ 15 % der 12 726 Einträge |
| otadata | 0x6E000 | 8 KB | |
| coredump | 0x70000 | 64 KB | |
| knx / openbus | 0x80000 / 0x90000 | je 64 KB | doppelt so groß wie in den anderen Tabellen |
| app0 / app1 | 0xA0000 / 0x4A0000 | je 4 MB | Matter-Firmware ≈ 2,4 MB (≈ 58 %) |
| spiffs | 0x8A0000 | 7,3 MB | LittleFS: Bilder WebVisu, eigene Icons |
| other | 0xFF0000 | 64 KB | |

Kein `phy_init`: Auch eine WLAN-Variante nimmt die PHY-Init-Daten aus der Firmware (ohne
`CONFIG_ESP_PHY_INIT_DATA_IN_PARTITION`), die Funkkalibrierung liegt im NVS.

**NVS-Größe:** Je Bridge-Endpoint belegt Matter etwa 12 NVS-Einträge (gemessen: 149 Endpoints → 1885 Einträge
gesamt). Mit 64 KB (2016 Einträge) lief der NVS bei 149 Kanälen voll. Der Arduino-Core löscht beim Start die ganze
NVS-Partition, wenn keine Seite mehr frei ist (`initArduino()`, `ESP_ERR_NVS_NO_FREE_PAGES`): Fabrics, Schlüssel,
Endpoints und Pairing-Code waren danach weg. Deshalb 256 KB (8064 Einträge), und `createEndpoint()` legt keinen
Endpoint mehr an, wenn weniger als 2 Seiten + 32 Einträge frei sind (Fehler im Log, Gerät „nicht exportiert“).

**Umstieg von der 64-KB-Tabelle** (erste Matter-Testversion): nur die Erweiterung löschen, der bisherige NVS-Inhalt
(WLAN, Fabrics) bleibt: `esptool.py erase_region 0x19000 0x30000`, danach flashen.

Nicht OTA-kompatibel zur HomeKit-Tabelle (anderes Layout): Wechsel nur per USB. **Beim Wechsel von der HomeKit-Tabelle muss die
NVS-Partition einmal gelöscht werden** (`esptool.py erase_region 0x9000 0x40000`, danach WLAN neu einrichten). Der neue
NVS-Bereich überdeckt die alte otadata und den Anfang der alten App. Ohne Löschen wird das NVS inkonsistent: Auf dem
Testboard ging so der Namespace `WIFI` verloren, die HomeKit-Reste blieben stehen.

## 4. Build-Konfiguration (OAM-SmartHomeBridge)

- `platformio.ini`: `lib/OGM-Common/platformio.esp32idf.ini` in `extra_configs`.
- `platformio.custom.ini`: Abschnitt `[matter]` (Build-Flags, `custom_sdkconfig`, `custom_component_add/remove`,
  Skriptliste) und `env:develop_Adafruit_Feather_ESP32_V2_MATTER`. `custom_idf_build`, `custom_sdkconfig` und
  `custom_component_*` müssen direkt im `[env:*]` stehen (pioarduino liest nur diesen Abschnitt).
- Skriptliste: wie `[esp32idf]` von OGM-Common, aber mit `prepare_webassets.py` statt des Webassets-Guards (die
  Bridge hat einen Webserver).
- Erster Build: ca. 1 h (IDF + connectedhomeip). Danach normale Build-Zeiten, solange `custom_sdkconfig` gleich bleibt.

## 5. Mapping KNX-Gerätetyp → Matter

| KNX-Kanal (`ParamBRI_CHDeviceType`) | HomeKit heute | Matter Device Type | Cluster / Anmerkungen |
|---|---|---|---|
| 10 Schalter, 11 Steckdose | Switch / Outlet | On/Off Plug-in Unit (0x010A) | OnOff |
| 20 Licht schaltbar | LightBulb | On/Off Light (0x0100) | OnOff |
| 20 Licht dimmbar | LightBulb + Brightness | Dimmable Light (0x0101) | OnOff, LevelControl (1–254 ↔ 0–100 %) |
| 20 Licht RGB | LightBulb + Hue/Sat | Extended Color Light (0x010D) | OnOff, LevelControl, ColorControl HS + XY + CT (der Device Type verlangt CT, CT wird als RGB-Näherung gesendet) |
| 30 Jalousie | WindowCovering (+Tilt) | Window Covering (0x0202) | Lift + Tilt, `Percent100ths`, Matter: 0 = offen, 10000 = zu |
| 31/32 Rollladen, Markise | WindowCovering | Window Covering (0x0202) | Lift; KNX 0 % = offen = Matter 0 (keine Invertierung); Markise Typ *Awning* |
| 40 Szene | LightBulb (Taster) | On/Off Plug-in Unit | Einschalten löst die Szene aus, der Rückfall auf Aus erfolgt automatisch (wie Hue) |
| 41 Medien | – | – | nicht unterstützt (wie HomeKit) |
| 50 Thermostat | Thermostat | Thermostat (0x0301) | LocalTemperature, Heating/Cooling Setpoint, SystemMode, RunningState (0,01 °C). Der eine KNX-Sollwert ist Heating- und Cooling-Setpoint (DeadBand 0), Auto nur mit Heizen + Kühlen |
| 60 Temperatur | TemperatureSensor | Temperature Sensor (0x0302) | MeasuredValue 0,01 °C |
| 61 Luftfeuchte | HumiditySensor | Humidity Sensor (0x0307) | 0,01 % |
| 62 Helligkeit | LightSensor | Light Sensor (0x0106) | `10000·log10(lux)+1` |
| 70 Alarm Kontakt | ContactSensor | Contact Sensor (0x0015) | BooleanState StateValue = Kontakt geschlossen = !KNX-Alarm (KNX „erkannt“ ist der offene Kontakt, wie HomeKit) |
| 70 Alarm Bewegung / Anwesenheit | Motion / Occupancy | Occupancy Sensor (0x0107) | Occupancy |
| 70 Alarm Leck | LeakSensor | Water Leak Detector (0x0043) | BooleanState |
| 70 Alarm Rauch / CO | Smoke / CO | Smoke CO Alarm (0x0076) | SmokeState / COState |
| 70 Alarm CO2 | CarbonDioxideSensor | Air Quality Sensor (0x002C) | AirQuality: Alarm → *Poor*, sonst *Good*. Kein CO2-Concentration-Cluster (KNX liefert keinen ppm-Wert) |
| 80 Lüfter | Fan | Fan (0x002B) | FanMode Off/On/Auto |
| 90/91 Fenster, Tür | Window / Door | Window Covering (0x0202) | Entschieden in M2.9: Closure-Cluster sind abgeschaltet. KNX 100 % = offen = Matter 0 (invertiert). Hinderniserkennung nicht abbildbar |
| 92 Garagentor | GarageDoorOpener | Window Covering (0x0202) | wie Fenster/Tür, Typ RollerShadeExterior / RollerShutter |
| 12 Schloss | LockMechanism | Door Lock (0x000A) | LockState, Lock/Unlock-Commands über die Door-Lock-App-Callbacks, ohne PIN. Blockiert → NotFullyLocked |

## 6. Teststrategie

Das Vorgehen folgt OFM-Network (`test/README.md`):

1. **Host-Unit-Tests** (`OFM-SmartHomeBridge/test/native/`, `mini_test.h`, ASan/UBSan, `-Werror`): alle
   Umrechnungen in `MatterConvert.h` (Prozent ↔ Level, Prozent ↔ Percent100ths mit Invertierung,
   Temperatur ↔ 0,01 °C inkl. Rundung und Grenzwerte, Lux ↔ log-Skala, RGB ↔ HS/XY, Thermostat-Modi,
   Fan-Modi, Lock-States). Läuft ohne Hardware.
2. **Build-Checks**: die Matter-Env, die bestehende HomeKit-Env (`develop_Adafruit_Feather_ESP32_V2`,
   Regressionscheck) und `release_REG1_LAN_TP_BASE` müssen kompilieren. Flash- und RAM-Werte werden im
   Story-Abschluss notiert.
3. **Hardware-in-the-loop** (Adafruit-Board, `test/hil/matter_selftest.mjs`, Node.js mit matter.js als Controller):
   - Controller: matter.js (npm, Version fest). chip-tool gibt es für macOS nicht als Paket.
   - KNX-Seite: Das Board läuft mit `KNX_IP_WIFI`. Das Skript sendet und empfängt KNXnet/IP-Routing-
     Telegramme (cEMI über UDP-Multicast 224.0.23.12:3671) und braucht keine KNX-Hardware.
   - Ablauf je Gerätetyp: Commissioning → PartsList des Aggregators prüfen → Matter-Befehl → erwartetes
     KNX-Telegramm → KNX-Status-Telegramm → Matter-Attribut lesen bzw. Subscription-Report.
   - Zusatztests: Neustart (gleiche Endpoint-IDs, Fabric bleibt), Heap-Leak (`mt mem` vor und nach
     100 Befehlen), Limit 31. Kanal, Werksreset.
   - Testkonfiguration: eine feste ETS-Testkonfiguration (je Gerätetyp ein Kanal, feste GAs), dokumentiert in
     `test/hil/README.md`.
   - Bekannte Lücken werden wie in OFM-Network als **XFAIL** geführt.
4. **Manuelle Abnahme**: Apple Home und Home Assistant, optional Google Home (braucht eine registrierte
   Test-VID in der Google Developer Console).

## 7. Vorgehen je Story (BMAD-artig)

1. **Implementierung** (Dev): Code, Host-Tests, Build aller Envs, HIL-Test soweit möglich.
2. **Source Review** (eigener Review-Agent ohne Implementierungskontext): Review gegen dieses Konzept,
   `architecture-ai.md` und die Story-ACs. Checkliste:
   - Fachlogik liegt in der Geräteklasse.
   - Guards `OPENBUS_MATTER` sind gesetzt.
   - Allokationen laufen über `HS_*`.
   - Die Thread-Regel (3.3) ist eingehalten.
   - Es gibt keine Regression ohne Define.
3. Findings beheben, danach Test auf dem Adafruit-Board, Messwerte (Flash, Heap intern/PSRAM) in der Story
   eintragen, Status *done*.

## 8. Risiken und offene Punkte

| Risiko | Auswirkung | Gegenmaßnahme / Story |
|---|---|---|
| Internes RAM reicht nicht (Matter + KNX + Webserver + WebVisu) | Abstürze, keine Sessions | PSRAM-Wraps (M0.2), BLE aus, Messung in jeder Story; notfalls WebVisu im Matter-Build abschalten |
| `Matter.begin()` initialisiert WLAN parallel zum OpenBUS-Netzwerkmodul | Verbindungsabbruch | Spike M0.3. Die Arduino-Beispiele starten WLAN auch vor `Matter.begin()`. |
| 30-Geräte-Limit (vorkompiliert) | große Installationen | Warnung; später eigener Lib-Build mit höherem `MAX_DYNAMIC_ENDPOINT_COUNT` (eigene Epic, nicht im ersten Test) |
| Echo bzw. Doppelsenden durch `attribute::update()` | doppelte Telegramme | Flag-Unterdrückung, HIL-Test zählt Telegramme (M1.3) |
| Test-DAC / Test-VID | Warnhinweis, Google nur mit Developer-Registrierung | für den Test ok, ein Release braucht eine eigene Klärung |
| NVS-Größe / Partitionswechsel | kein OTA zwischen HomeKit- und Matter-Firmware | eigene Partitionstabelle nur in der Matter-Env (M0.1) |
| Closure-Gerätetypen in Controllern | Tür/Garage evtl. nicht bedienbar | Entscheidung in M2.9 nach Test |
