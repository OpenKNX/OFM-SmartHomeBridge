# Gerätetypen

Diese Einstellung legt fest, welcher Gerätetyp verwendet wird.

<!-- DOCEND -->
Zur Auswahl stehen:

- Ein- Ausschaltbares Gerät 
- Steckdose
- Lampe
- Jalousie
- Rolladen
- Markise
- Thermostat
- Anzeige
- Alam
- Lüfter
- Fenster
- Tür
- Garagentor
- Szene
- Mediensteuerung

Mehr Informationen über die Geräte die angesteuert werden können, sind unter [Applikationsbeschreibung-Geräte](Applikationsbeschreibung-Geräte) zu finden.

## spezifische Geräteeinstellungen für Displays


<!-- DOC  HelpContext="BildEinAus" -->
### Benutzerdefiniertes Bild (Ein/Aus)

In diesem Abschnitt können benutzerspezifische Bilder für die Anzeige definiert werden.
Dabei kann für den Zustand Aus bzw. Ein jeweils ein anderes Bild konfiguriert werden.


<!-- DOC  HelpContext="BildProzent" -->
### Benutzerdefiniertes Bild (Prozent)

In diesem Abschnitt können benutzerspezifische Bilder für die Anzeige definiert werden.
Dabei können 3 Bilder, die abhängig vom Prozentwert sind, konfiguriert werden.

<!-- DOC  HelpContext="BildWert" -->
### Benutzerdefiniertes Bild (Wert)

In diesem Abschnitt können benutzerspezifische Bilder für die Anzeige definiert werden.
Dabei können 3 Bilder, die abhängig vom Wert sind, konfiguriert werden.

<!-- DOC  HelpContext="BildModus" -->
### Benutzerdefiniertes Bild (Modus)

In diesem Abschnitt können benutzerspezifische Bilder für die Anzeige definiert werden.
Dabei können 3 Bilder, die abhängig vom Modus und Zustand sind, konfiguriert werden.

<!-- DOC -->
#### Wert

Messwertgrenze für die Auswahl des Bildes.

<!-- DOC -->
#### Anzeigemodus und Statuseinfärbung

Legt fest, ob das jeweilige Bild eingefärbt wird:

- Keine Einfärbung (originale Bildfarbe)  
  Das Bild wird in der Originalfarbe angezeigt.
- Als AUS darstellen  
  Das Bild wird so eingefärbt, wie es im Zustand AUS dargestellt wird.
- Als EIN darstellen  
  Das Bild wird so eingefärbt, wie es im Zustand EIN dargestellt wird.

Bei einer Einfärbung empfiehlt es sich, die PNG-Datei monochrom mit Alpha-Kanal zu hinterlegen.

<!-- DOC -->
#### Bilddatei  

Bilddateien im PNG Format müssen zuerst in das Gerät übertragen werden.
Dies kann am einfachsten über den USB-Bildupload erfolgen.

- das Gerät mit dem USB-Port des Computers verbinden
- Doppelklick auf die PROG Taste
- -> Nun sollte ein Laufwerk sichtbar werden und die PROG LED leuchten
- In das Verzeichnis "Inbox" die Bilddateien kopieren
- Das Laufwerk auswerfen
- -> Die PROG LED beginnt zu flackern als Signal, dass die Dateien übertragen werden

Wenn ein Terminal mit dem Gerät verbunden ist, kann man über das Kommando "fs" den Inhalt des Dateisystems prüfen.
Hinweis: Das Laden der Bilddatei ignoriert die Groß- und Kleinschreibung.

Alternativer Upload über VS-Code:
- Das Projekt https://github.com/RealOpenBUS/OAM-TouchRound.git auschecken
- In Visual Studio Code mit installierter Extension "PlatformIO" den Ordner öffnen
- Die Konfiguration "env:release_RP2350" in der Fußzeile auswählen.
- In den Ordner "data" die gewünschten Dateien kopieren.
- Das Plugin PlatformIO auf der linken Seite auswählen
- Dateien über "Upload File System" hochladen
<!-- DOC Skip="1" -->
![PlatformIO File Upload](PlatformIOFileUpload.png)

Eine sehr gute Auswahl an monochromen Bildern die für Statuseinfärbungen verwendet werden können sind die Material Design Icons
[https://pictogrammers.com/library/mdi/](https://pictogrammers.com/library/mdi/).
Beim Export den Advanced Export verwenden und die in der ETS bei der Bilddatei angegebene Pixelanzahl verwenden.
<!-- DOCEND -->

### Alarm Geräte-Einstellungen

<!-- DOC -->
#### Roter Hintergrund

Über diese Einstellung kann bei Alarm Geräten der Bildschirmhintergrund rot eingefärbt werden.

<!-- DOC HelpContext="StatusInactive" -->
#### Statusanzeige Inaktiv

Text der bei einem Alarm Gerät angezeigt wird, wenn der Alarm inaktiv ist.

<!-- DOC HelpContext="StatusActive" -->
#### Statusanzeige Aktiv

Text der bei einem Alarm Gerät angezeigt wird, wenn der Alarm aktiv ist.

<!-- DOCEND -->
### Szene Geräte Einstellung

<!-- DOC -->
#### Szenen Lernfunktion

Einlernfunktion für Szenen aktivieren. 
Ist diese Option aktiv, wird durch Drücken länger als 4 Sekunden in der Detailseite-Anzeige ein Szenen Einlernsignal gesendet. 
Aktoren die das Einlernen unterstützen, speichern ihren aktuellen Zustand für die Szenennummer ab.

Achtung: Der lange Druck funktioniert nicht in der Hauptfunktion-Anzeige oder der Zellendarstellung.

<!-- DOCEND -->
### Schloss Geräte Einstellung


<!-- DOC -->
#### Drehrichtung zum Verriegeln

Optionen:
- links
- rechts

<!-- DOC -->
#### Verriegelt/Entriegelt anzeigen als

Optionen:
- Verriegelt/Entriegelt
- Zu/Offen