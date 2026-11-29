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
