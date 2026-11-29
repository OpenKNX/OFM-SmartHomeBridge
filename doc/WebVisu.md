# Web-Visualisierung (`/visu`)

Single Page App im OpenBUS-Webserver (OFM-Network), Menüpunkt **Visualisierung**.
Aktiv mit `-D OPENBUS_WEBSERVER -D OPENBUS_WEBVISU` und dem ETS-Parameter für den Webserver.

## Aufbau

| Teil | Datei | Weg zum Browser |
|---|---|---|
| Seite + Geräteliste | `src/WebVisuBridge.cpp` (`PageStream`) | `GET /visu`, `sendStreamAsync()` chunked, mit Seitenrahmen |
| App | `web/assets/visu.js` | `GET /visu/visu.js?v=<BUILD_TIMESTAMP>`, gzip aus Flash, gestreamt |
| Stil | `web/assets/visu.css` | `GET /visu/visu.css?v=<BUILD_TIMESTAMP>`, gzip aus Flash, gestreamt |
| Icons | `web/assets/visu_*.png`, `src/WebVisuBridge.cpp` (`handleImage`) | `GET /visu/img/<name>`: zuerst eine gleichnamige Datei in LittleFS (`/` oder `/icons`, Groß-/Kleinschreibung egal) – damit lassen sich die Icons überschreiben –, sonst das Icon aus der Firmware, sonst `missing_file.png`; alles gestreamt |
| Zustand + Befehle | `src/WebVisuBridge.cpp`, `src/*/WebVisu*.cpp` | UI-Socket `/openbus/ws`, Key `visu`, binär |

`web/assets/` wird wie bei OFM-Network von `OGM-Common/scripts/pio/prepare_webassets.py` minifiziert,
gezippt und als `WebAssets::visu_js_gz` / `visu_css_gz` nach `include/webassets.h` geschrieben.

### Speicher

- Die Seite enthält nur die **statische** Geräteliste (Kanal, Typ, Name). Sie wird **ein Gerät pro
  Stück** erzeugt: im RAM liegt nur der Stream-Kontext mit einer Zeile (~350 B, PSRAM via `HS_MALLOC`),
  unabhängig von der Geräteanzahl.
- JS/CSS/Icons gehen in Stücken aus dem Flash (bzw. LittleFS) raus, nichts wird als Ganzes geladen.
- In der Firmware stecken nur die Icons, die die Kanäle selbst erzeugen (`TypeNN[_x].png`), die ETS-Vorgaben `Bild1..3.png` und `missing_file.png`: 41 PNGs, ~39 KB, als rohe Bytes statt Base64.
- Zustände werden erst im `loop()` kodiert, wenn die Sendequeue Platz hat (`trySendBinaryMessage`).
  Geänderte Kanäle sind nur ein Bit (256 Bit gesamt). Ein Sendepuffer von 512 B (PSRAM).
- Eingehende Befehle landen ohne Allokation in einem Ring mit 8 × 9 B.
- Kein eigener WebSocket: der UI-Socket ist auf jeder Seite ohnehin offen, die Visu kostet keinen
  zusätzlichen Verbindungs-Slot.

### Threads

Die Stream-Erzeuger der Seite laufen je nach Plattform im httpd-Task (ESP32 heute) oder im Loop-Task.
Sie lesen deshalb nur Daten, die nach `start()` fest sind (Kanalzeiger, Namen, Typ). Alles Veränderliche
geht über den Socket und wird im Loop-Task gelesen.

## Protokoll

Alle Nachrichten laufen auf dem UI-Socket unter dem Key `visu`. Konstanten: `src/WebVisuWidgetBase.h`
(`WebVisuProtocol`), Gegenstück in `web/assets/visu.js`.

### Gerät → Browser (binärer Frame `visu:` + Bytes, Broadcast)

| Typ | Inhalt |
|---|---|
| `1` State | `[count]`, dann `count` Records: `[ch][flags][imgLen][img][valLen][val][extLen][ext]` |
| `2` Hello | `[bootId u32 LE][Kanalanzahl]` – weicht `bootId` von der Seite ab, lädt der Browser neu |

`flags`: `1` ein, `2` Icon einfärben, `4` Hauptfunktion per Klick schaltbar.
`img`/`val`: Bildname bzw. Anzeigetext (UTF-8, max. 64 B). `ext` je Typ:

| Typ | `ext` |
|---|---|
| 1 Schalter, 8 Anzeige | – |
| 2 Dimmer | Helligkeit |
| 3 RGB | Ein, R, G, B |
| 4 Szene | aktiviert |
| 5 Rollladen | Position, Bewegung (0 Ruhe, 1 auf, 2 ab) |
| 6 Jalousie | wie Rollladen + Lamelle |
| 7 Thermostat | Soll int16 LE (0,1 °), Ist int16 LE, Modus, Zustand |
| 9 Alarm | ausgelöst |
| 10 Lüfter | Ein, Automatik |
| 11 Tür/Fenster | Position, Bewegung (0 Ruhe, 1 schließt, 2 öffnet), blockiert |
| 12 Medien | Wiedergabe, Lautstärke, Titel (UTF-8, Rest) |
| 13 Schloss | Bits: 1 verriegelt, 2 blockiert, 4 entriegelt gerade, 8 verriegelt gerade |

Mehrere Records werden zu einer Nachricht (max. 512 B) gebündelt, höchstens 4 Nachrichten pro Loop.

### Browser → Gerät (Text-Frame `visu:` + ein Zeichen pro Byte)

`OpenBUS.send()` kennt nur Text. Jedes Byte wird als ein Zeichen gesendet; Zeichen ≥ 0x80 kommen als
zwei UTF-8-Bytes an und werden vom Gerät zurückgerechnet.

| Typ | Inhalt |
|---|---|
| `1` Hello | anmelden, kompletten Zustand anfordern (beim Verbinden) |
| `2` Befehl | `[ch][op][args]` |
| `3` Keep-Alive | angemeldet bleiben (alle 20 s) |

Ohne Hello/Keep-Alive seit 60 s sendet das Gerät keine Zustände mehr.

| op | Argumente |
|---|---|
| 1 Klick (Hauptfunktion) | – |
| 2 Ein/Aus | 0/1 |
| 3 Wert | 0–100: Helligkeit, Position, Lautstärke |
| 4 Lamelle | 0–100 |
| 5 Farbe | R, G, B |
| 6 Solltemperatur | int16 LE in 0,1 ° |
| 7 Modus | 0 Aus, 1 Heizen, 2 Kühlen, 3 Auto |
| 8 Automatik | 0/1 |
| 9 Szene aktivieren | – |
| 10 Wiedergabe | 0/1 |
| 11 / 12 | nächster / vorheriger Titel |
| 13 Schloss | 0 entriegeln, 1 verriegeln |

## Abhängigkeit OFM-Network

Die Seite nutzt `WebResponse::sendStreamAsync()` mit `setLayout(true)`. Dass der Seitenrahmen
(Navigation, `base.js` mit `window.OpenBUS`) auch um Streams gelegt wird, ist Phase 1 des Konzepts
`OFM-Network/doc/Konzept-Async-WebResponse.md`. Ohne Rahmen meldet die App „Seitenrahmen fehlt“.
