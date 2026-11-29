# OpenBUS Smart Home Bridge

Die OpenBUS Smart Home Bridge erlaubt KNX Geräte über Apple Home und Amazon Alexa zu steuern.

## Features
- Homekit Unterstützung 
- Hue Emulation für Amazon Alex für: Schaltbare und dimmbare Lampen
- Hue Emulation für Rollanden und Jalousien, dargestellt als dimmbare Lampen
- SW-Updates können über WLAN (OTA) eigespielt werden

# Release Notes
- 0.7 Feature: HomeKit mit dem Espressif HomeKit SDK statt HomeSpan, bis zu 149 HomeKit Geräte (HomeKit Maximum: 150 Accessories pro Bridge). Kopplung und Geräte-IDs werden beim ersten Start übernommen.
- 0.6 Breaking Change: Limit auf 60 Geräte
- 0.6 Feature: Preview Web Visu
- 0.5 Fix: Fehler im Memory Layout der Produktdatenbank
- 0.4.2 Fix: Vertauschte Auf-/Zu-Richtung bei Tür, Fenster und Garagentor (sowohl beim Senden auf KNX als auch bei der Rückmeldung an HomeKit)
- 0.4.1 Fix: Fehler bei Schloss während Sperrvorgang bei benutzerdefinierten Bildern im Display (nicht relevant für SmartHomeBridge)
- 0.4 Benutzerdefinierte Prozentwerte für Dimmer
- 0.4 Gerätetype Schloss hinzugefügt
- 0.3.1 Fix: Absturz bei deaktivierten Geräten
- 0.2 ISO-8859-1 Support for KO's
- 0.2 ISO-8859-15 Support for Parameter
- 0.2 Das Thermostat kann nun auch mit HVAC Ein- bzw. Ausgang umgehen
- 0.2 Das Thermostat kann nun auch den aktuellen Heiz- bzw. Kühlstatus anhand der Soll-, Ist-Temperatur und dem Betriebsmodus berechnen.
- 0.2 Bugfix: Thermostat falsche Statusanzeigen

### Unterstützte Geräte

- Schalten
- Steckdose
- Lampe (Schaltbar, Dimmbar, RGB)
- Jalousie (In Alexa als dimmbare Lampe dargestellbar)
- Rolladen (In Alexa als dimmbare Lampe dargestellbar)
- Markise (In Alexa als dimmbare Lampe dargestellbar)
- Thermostat (Nur Homekit)
- Anzeige (Temperatur, Luftfeuchtigkeit, Helligkeit) (Nur Homekit)
- Kontakt (Nur Homekit)
- Bewegungsmelder (Nur Homekit)
- Präsenzmelder (Nur Homekit)
- Leckmelder (Nur Homekit)
- Rauchmelder (Nur Homekit)
- Kohlendioxidmelder (Nur Homekit)
- Kohlenmonoxidmelder (Nur Homekit)
- Lüfter (In Alexa als schaltbare Lampe dargestellbar)
- Fenster (Mit oder ohne Motorantrieb) (Nur Homekit)
- Tür (Mit oder ohne Motorantrieb) (Nur Homekit)
- Garagentor (Mit oder ohne Motorantrieb) (Nur Homekit)

## HW

Empfohlene Hardware:

- [Adafruit ESP32 Feather V2 - 8MB Flash + 2 MB PSRAM](https://www.adafruit.com/product/5400)
- [NanoBCU](https://github.com/OpenKNX/OpenKNX/wiki/NanoBCU) Bezugsquelle: [https://muster.ing-dom.de](https://muster.ing-dom.de/Busankoppler/NanoBCU-Standard.html)
- USB Netzteil (Notwendig, das der Strom der NanoBCU nicht ausreichend ist)

Am Besten verlötet man die NanoBCU wie im Foto mit einer 6 poligen Pfostenleiste.


| ![ESP32 FeatherV2 Aufbau - Ansicht 2](doc/pic/FeatherV2-2.jpg) | ![ESP32 FeatherV2 Aufbau - Ansicht 1](doc/pic/FeatherV2-1.jpg) | ![ESP32 FeatherV2 Aufbau - Ansicht 3](doc/pic/FeatherV2-3.jpg) |
|-|-|-|

Dabei müssen folgende Pins verlötet werden:

| NanoBCU | ESP32           |
|---------|-----------------|
| KNX     | NC              |
| GND     | GND             | 
| SAV     | GPIO26 (A0)     |
| RX      | GPIO25 (A1)     |
| TX      | GPIO34 (A2)     |
| 5V      | nicht verbinden |

![ESP32 Feahter V2 Pinout](doc/pic/adafruit_products_Adafruit_ESP32_Feather_V2_Pinout.jpg)

Die KNX Klemme kann mit Doppelseitigem Klebeband ebenfalls auf dem Board plaziert werden und mit einem Stück Installationsdraht mit den GND und KNX Pin der NanoBCU verlötet werden.

Andere ESP32 Hardware kann benutzt werden, die Firmeware muss dafür aber selber angepasst werden. Achtung: bei Boards ohne PSRAM dürfen maximal 50 Kanäle definiert werden.

### Optional: Zusätzlicher Prog Taster und LED

An Pin GPIO 7 (RX) und/oder GPIO 20 (am Stecker) kann jeweils ein zusätzlicher Taster angeschlossen werden. Dieser muss gegen GND schalten.

An PIN GPIO 8 (TX) und/oder GPIO 22 (am Stecker) kann mit einem 100 Ohm Wiederstand eine LED (Anode) angeschlossen werden. Die Kathode mit GND verbinden.

## Firmware

Eine vorkomplierte Firmware ist hier ... zu finden. ZIP Datei herunterladen, entpacken und der Anleitung im Readme folgen.

## Anwenderdokumentation

Die Anwenderdokumentation ist [hier](./src/Baggages/Help_de-DE/BRI-Doc.md) zu finden.

---

This repository is derived from the OpenKNX project. Credits to all OpenKNX contributors.
