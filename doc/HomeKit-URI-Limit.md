# HomeKit: Aktualisierungsprobleme bei vielen Geräten (URI-Limit des esp_http_server)

Stand: 2026-11-29, Branch `v2dev-esp-homekit` (HomeKit mit dem Espressif HomeKit SDK statt HomeSpan)

## Symptom

- Mit 10 Geräten funktionierte alles.
- Mit 50 Geräten zeigt die Home App häufig „Aktualisieren…“ bzw. „Keine Antwort“.
- Ein einzelnes Gerät lässt sich trotzdem schalten und zeigt danach den richtigen Zustand.

## Nachweis

Mit der Diagnose (`hk stats`, `hk debug`, Seite `/homekit`) werden abgewiesene Anfragen des HAP-Servers gezählt
und geloggt. Am Gerät mit 50 Geräten:

```
HomeKit: Request rejected: URI longer than 512 characters (socket 57, total 1)
```

Die IDF-Logs der vorkompilierten Arduino-Libs sind auf ERROR begrenzt (`CONFIG_LOG_MAXIMUM_LEVEL=1`), die Warnung
des httpd („URI length … greater than supported“) erscheint deshalb nicht. Die Diagnose registriert eigene
Fehlerhandler (`httpd_register_err_handler`) für 400, 414, 431 und 500.

## Ursache

Die Home App liest die Zustände aller sichtbaren Geräte mit einer einzigen Anfrage:

```
GET /characteristics?id=2.10,3.10,3.11,4.10,4.11,4.12,...
```

Jede Kennung `aid.iid` braucht etwa 6–7 Zeichen. Bei 50 Geräten mit 1–3 Merkmalen ist die URL deutlich länger
als 512 Zeichen.

- Das HomeKit SDK startet eine eigene Instanz des ESP-IDF `esp_http_server` (Port 8080, `hap_platform_httpd.c`).
- Der `esp_http_server` ist in den Arduino-Libs vorkompiliert mit `CONFIG_HTTPD_MAX_URI_LEN=512` und
  `CONFIG_HTTPD_MAX_REQ_HDR_LEN=1024`.
- Seit IDF 5.5 gibt es zwar `httpd_config_t.max_uri_len` zur Laufzeit, die URI wird aber weiterhin in das feste Feld
  `httpd_req_t.uri[CONFIG_HTTPD_MAX_URI_LEN + 1]` kopiert und vorher mit `sizeof(r->uri)` geprüft
  (`httpd_parse.c`, `verify_url`). Größere Werte sind damit zur Laufzeit nicht möglich.
- HomeSpan hatte einen eigenen HTTP-Parser mit 8 KB Puffer, deshalb trat das Problem dort nicht auf.

Einzelnes Schalten (`PUT /characteristics`, Daten im Body) und Abfragen weniger Geräte sind nicht betroffen.

## OpenBUS Webserver (OFM-Network)

`Webserver_ESP32.cpp` ist ein Wrapper um denselben vorkompilierten `esp_http_server` (Port 80, Routing,
WebSockets, Async-Handler). Er hat dieselben Grenzen, nutzt aber nur kurze URLs. Den HomeKit-Server auf den OpenBUS
Webserver umzustellen hilft deshalb nicht; HomeKit braucht außerdem einen eigenen Port (mDNS) und die
Verschlüsselung pro Socket (recv/send-Override). Nur die RP2040-Variante hat einen eigenen Parser.

## Lösungsvarianten

| Variante | Beschreibung | Bewertung |
|---|---|---|
| A | `esp_http_server` aus den IDF-Quellen (passend zur IDF-Version der Arduino-Libs) in die Firmware bauen, mit größerem `CONFIG_HTTPD_MAX_URI_LEN` (z. B. 2048). Alle Quellen, die `httpd_req_t` verwenden, müssen mit demselben Wert übersetzt werden. | gewählt |
| B | Nur HomeKit: in `hap_httpd_recv` (SDK) zu lange `GET /characteristics` nach dem Entschlüsseln umschreiben und die ID-Liste pro Socket zwischenspeichern, dazu eine Änderung im GET-Handler des SDK. | tiefer Eingriff in SDK-Interna |
| C | Arduino-Libs mit eigener sdkconfig neu bauen (pioarduino `custom_sdkconfig`). | langsame Builds, der IDF-Pfad in OGM-Common blockiert `OPENBUS_WEBSERVER` |

### Voraussetzungen für Variante A

Laut Map-File (`release_REG1_LAN_TP_BASE`) verwenden nur diese Teile `httpd_req_t`:

- `libesp_http_server.a` selbst (`httpd_main`, `httpd_parse`, `httpd_sess`, `httpd_txrx`, `httpd_uri`, `httpd_ws`, `ctrl_sock`)
- das HomeKit SDK (aus den Quellen gebaut)
- OFM-Network (aus den Quellen gebaut)

Andere vorkompilierte Nutzer (`protocomm_httpd`, `esp_https_server`) sind nicht gelinkt. Damit können alle
Nutzer mit demselben Wert übersetzt werden. Der Wert aus `sdkconfig.h` muss dafür global ersetzt werden; der
selbst gebaute Server muss vor der Lib-Version gelinkt werden, damit deren Objekte nicht hinzugezogen werden.

Kosten: das größere `uri`-Feld je Anfrage-Struktur (eine je Server-Instanz) und der größere Scratch-Puffer,
zusammen wenige KB RAM.

## Umsetzung (Variante A)

- `scripts/esp_http_server.py` (OFM-SmartHomeBridge), zwei Teile:
  - **pre-Script der Anwendung:** schreibt `$BUILD_DIR/openbus_httpd_config.h` (ersetzt `CONFIG_HTTPD_MAX_URI_LEN`,
    optional `CONFIG_HTTPD_MAX_REQ_HDR_LEN`) und stellt ihn mit `-include` allen Quellen voran. Da `sdkconfig.h`
    `#pragma once` hat, sehen alle Quellen denselben Wert.
  - **Library-Build** (aufgerufen aus `scripts/esp_homekit_sdk.py`): lädt die Quellen von `esp_http_server` des
    IDF-Commits, aus dem die Arduino-Libs gebaut sind (`versions.txt`, z. B. v5.5.5 `b774170ff46`), prüft, dass
    `esp_http_server.h` der Libs identisch ist, und baut `libopenbus_esp_http_server.a`. Die Lib steht vor
    `-lesp_http_server` des Frameworks, dessen Objekte werden nicht mehr gelinkt.
- Aktivierung in OAM-SmartHomeBridge (`platformio.custom.ini`, Abschnitt `[custom_ESP32]`):
  ```ini
  extra_scripts =
    pre:lib/OFM-SmartHomeBridge/scripts/esp_http_server.py
    ${ESP32.extra_scripts}
  custom_httpd_max_uri_len = 5120
  ```
- Prüfung im Build: Map-File enthält nur noch `libopenbus_esp_http_server.a(...)`, `compile_commands.json` zeigt
  das `-include` für OFM-Network, HomeKit SDK und httpd, `httpd_parse.c.o` enthält den neuen Wert statt 512/513.
- Das Script liegt vorerst in OFM-SmartHomeBridge; es ist allgemein und kann nach OGM-Common verschoben werden.
- Beim Hinzufügen von Libraries im Map-File prüfen, dass keine weiteren vorkompilierten Nutzer von `httpd_req_t`
  (z. B. `protocomm_httpd`, `esp_https_server`) gelinkt werden.

## Messung am Gerät (51 Accessories inkl. Bridge, 2026-11-29)

```
Read requests: 55, longest URI 578 characters (115 characteristics), last 25, limit 4096
Longest possible read URI: 678 characters (50 devices, 130 readable characteristics)
Estimate for 99 devices: about 1320 characters (current mix), at most 2719 (all like the largest device)
Heap: free 71928, min free 56368, largest block 38900, PSRAM free 1959596
```

Die längste tatsächliche Anfrage (578) lag knapp über dem alten Limit. 4096 reicht auch für 99 Geräte des
größten Typs; bei 149 Kanälen nur mit Thermostaten/Jalousien wären es ca. 4,5 KB (`custom_httpd_max_uri_len`
dann erhöhen).

## Event-Benachrichtigungen

Das SDK baut jede Event-Nachricht in einem festen 1024-Byte-Puffer ohne Flush (`hap_send_notification`). Ändern
sich viele Merkmale gleichzeitig (Szene, Zentral-Aus), werden Teile verworfen und die Nachricht ist unvollständig.
Außerdem wurden je Auslöser nur `max_event_notif_chars` Einträge verarbeitet, der Rest wartete auf die nächste
Änderung.

Ersetzt durch `sdk/esp_hap_notifications.c` (Linker `--wrap=hap_http_send_notif`, in die SDK-Lib gebaut):
wachsender Puffer (PSRAM bevorzugt), höchstens 32 Merkmale je Nachricht, die Warteschlange wird bei jedem
Aufruf vollständig geleert. `max_event_notif_chars` bestimmt nur noch die Größe der Warteschlange (200).

## Messung mit 100 Geräten (101 Accessories, 2026-11-29)

```
Database: 101 accessories, 202 services, 904 characteristics
Controllers: 2 paired, 1 sessions (connects 4, disconnects 3)
Read requests: 523, longest URI 567 characters (112 characteristics), last 271, limit 4096
Longest possible read URI: 1517 characters (100 devices, 297 readable characteristics)
Rejected requests: URI too long 0 (max 4096), header too large 0 (max 1024), bad request 0, other 0
Stack: 5712 of 12288
Heap: free 64696, min free 44356, largest block 29684, PSRAM free 1881184
```

- Die längste Anfrage (567 Zeichen) hängt von der Ansicht in der Home App ab, nicht direkt von der Gerätezahl
  (siehe Messung mit 149 Geräten: 1172 Zeichen).
- Die Schätzung aus der Datenbank (1517 Zeichen) stimmt mit der Hochrechnung aus 50 Geräten (1499) überein.
- Interner Heap gegenüber 50 Geräten: ca. 7 KB weniger frei, Minimum 44 KB; die SDK-Objekte liegen im PSRAM
  (ca. 80 KB mehr belegt).

## Messung mit 149 Geräten (150 Accessories = Maximum einer HomeKit-Bridge, 2026-11-29)

```
Database: 150 accessories, 300 services, 1308 characteristics
Controllers: 2 paired, 1 sessions (connects 3, disconnects 2)
Read requests: 680, longest URI 1172 characters (233 characteristics), last 25, limit 4096
Longest possible read URI: 2177 characters (149 devices, 407 readable characteristics)
Rejected requests: URI too long 0 (max 4096), header too large 0 (max 1024), bad request 0, other 0
Stack: 5712 of 12288
Heap: free 56620, min free 34564, largest block 29684, PSRAM free 1808308
```

- Längste tatsächliche Anfrage 1172 Zeichen (233 Merkmale), kurz danach 1628 Zeichen (309 Merkmale) bei
  möglichen 2177 (407 Merkmale): die Home App liest bis zu ca. 75 % aller lesbaren Merkmale in einer Anfrage.
- Theoretisches Maximum der Applikation (149 Kanäle, alle mit 5 lesbaren Merkmalen, dreistellige aid): ca.
  149 × 5 × 6 + 47 ≈ 4500 Zeichen, also über 4096. Nur relevant, wenn fast alle Kanäle Thermostate/Jalousien sind.
- Interner Heap: Minimum frei 34,5 KB (50 Geräte: 56 KB, 100 Geräte: 44 KB), PSRAM ca. 150 KB belegt.

### Festlegung: 5120 Zeichen

Wegen des theoretischen Maximums (ca. 4500 Zeichen) und der Messung (bis ca. 75 % aller lesbaren Merkmale in einer
Anfrage) ist `custom_httpd_max_uri_len = 5120` gesetzt. Kosten gegenüber 4096: ca. 1 KB RAM je Server-Instanz
(HomeKit und OpenBUS Webserver).

Hinweis zum Build: SCons erkennt den per `-include` eingebundenen Header nicht als Abhängigkeit. Die Werte stehen
deshalb zusätzlich als Define (`OPENBUS_HTTPD_LIMITS`) in der Kommandozeile, eine Änderung übersetzt alle Quellen neu.
