# in8 bauen (ab Version 3.14)

Die Firmware wird mit `build.sh` gebaut. Das Skript kompiliert die `lib_lpc922`
aus dem Quelltext mit und baut **ohne `--stack-auto`**. Die vorgebaute
`lib_lpc922/Release/fb_lpc922.lib` und das Eclipse-Projekt passen deshalb nicht
mehr zu dieser Firmware.

```bash
./build.sh            # alle Typen
./build.sh 0x0E 0x11  # nur bestimmte Typen
```

Ergebnis: `build/in8_<TYPE>.hex`. Der Code darf bis 0x1CFF reichen, sonst bricht der Linker ab.
Die userram-Seite ab 0x1C00 wird im Betrieb nicht beschrieben (die lib schreibt nur 0x00xx und
0x01xx). Ab 3.14 gibt es keinen Kalibrierwert (Terminal) mehr.

## Compiler

Empfohlen ist **SDCC 3.1.0**, also dieselbe Generation, mit der die bisherigen Releases gebaut wurden.
Das vorkompilierte Paket `sdcc-3.1.0-i386-unknown-linux2.5.tar.bz2` von SourceForge
läuft auf 64-Bit-Linux, wenn die i386-Laufzeitbibliotheken installiert sind:

```bash
SDCC_DIR=/pfad/zu/sdcc ./build.sh
```

Mit SDCC 4.x wird der Code ca. 20 % größer. Die 4TE-Varianten passen dann nur ohne
Terminal und nur, wenn bis 0x1CC0 gelinkt wird; die 2TE-Varianten passen gar nicht.

## Typen

Ab 3.13 gibt es nur noch Vollvarianten mit Wertgeber, Zähler und Dimmer. Je Hardware
gibt es zwei Varianten. Der in8 wird mit der Jung-Applikation 2118 programmiert, und die
kennt bei „Schalten“ nur die Parameter für zyklisches Senden. Die Varianten ohne
zyklisches Senden nutzen diese Parameter für die **2. Schaltebene**: Objekt x.2 schaltet
nach der eingestellten Verzögerung. In der ETS steht dabei weiterhin „zyklisch senden“.

| TYPE | Hardware  | Schalten           | Release-Datei            | Größe  |
| ---- | --------- | ------------------ | ------------------------ | ------ |
| 0x0E | 4TE       | zyklisch senden    | `in8_4wzdyE-3.14.hex`      | 7347 B |
| 0x0F | 2TE       | zyklisch senden    | `in8_2wzdyF-3.14.hex`      | 7411 B |
| 0x10 | 4TE (in4) | zyklisch senden    | `in8_4_4io_wzdy10-3.14.hex` | 7347 B |
| 0x11 | 4TE       | 2. Schaltebene     | `in8_4wzd_11-3.14.hex`     | 7263 B |
| 0x12 | 2TE       | 2. Schaltebene     | `in8_2wzd_12-3.14.hex`     | 7331 B |
| 0x13 | 4TE (in4) | 2. Schaltebene     | `in8_4_4io_wzd_13-3.14.hex` | 7263 B |

Größen mit SDCC 3.1.0, verfügbar sind 7424 B. Die bisherigen Teilvarianten 1–0x0D
gibt es ab 3.13 nicht mehr, sie liegen in den älteren Release-Ordnern.

## Schalter der lib_lpc922

`build.sh` setzt für alle Module die folgenden Schalter. Ohne sie verhält sich
die lib wie bisher, andere Geräte sind also nicht betroffen.

| Schalter              | Wirkung                                                                                                          |
| --------------------- | ---------------------------------------------------------------------------------------------------------------- |
| `LIB_NO_ADC_RESPONSE` | keine Antwort auf ADC-Read der ETS (spart ca. 73 B)                                                              |
| `LIB_OBJVAL_16BIT`    | `read_obj_value()` liefert 16 statt 32 Bit                                                                       |
| `LIB_NO_STACK_AUTO`   | Funktionen, die auch der Interrupt nutzt, sind reentrant                                                         |
| `LIB_SENDGA_TABLE`    | Sende-GA = erste Zuordnung des Objekts in der Assoziationstabelle (bisher wurde nur Eintrag Nr. `objno` geprüft) |

## Änderungen in 3.14

- lib nach KNX-Spec (Transportschicht Style 3, TP1-Sicherungsschicht):
  - Folgenummern werden geprüft: Wiederholung → nur T_ACK, falsche Nummer → T_NAK,
    Daten von fremden Absendern werden ignoriert. T_NAK hat jetzt den richtigen Wert 0xC3.
  - Eigene Antworten zählen die Folgenummer erst beim T_ACK der Gegenseite hoch; ohne
    T_ACK nach 3 s bis zu 3 Wiederholungen, dann Abbau. Verbindungs-Timeout 6 s
    (`tl_tick()` alle 65 ms, auch im laufenden Betrieb).
  - Fremder Verbindungsaufbau während offener Verbindung → T_Disconnect an den Absender.
  - NACK nur noch, wenn das Gerät adressiert ist; Paritätsfehler → NACK am Telegrammende.
  - BUSY und NAK+BUSY werden erkannt (Wiederholung nach 150 Bitzeiten); Busfrei-Zeit 53 statt ca. 79 Bitzeiten.
  - Wiederholte Telegramme (Repeat-Flag) werden nur quittiert, nicht ein zweites Mal ausgeführt.
  - Memory-Read mit mehr als 12 Byte oder unzulässiger Adresse → Antwort mit Anzahl 0
    (bisher Pufferüberlauf).
  - A_Restart erst nach gesendetem T_ACK, auch verbindungslos; unbekannte Dienste werden quittiert;
    DeviceDescriptor-Typ ≠ 0 → „nicht unterstützt“; 7-Bit-Objekte nicht mehr abgeschnitten.
- Terminal und RC-Kalibrierung entfernt (Platz für die lib), Code-Grenze 0x1D00.
- Lichtszenennebenstelle mit Speicherfunktion: nur noch Abruf der Szene (Platz);
  Speichern per langem Druck entfällt wieder.

**Noch nicht auf Hardware getestet.**

## Änderungen in 3.13

- Nur noch 6 Vollvarianten (0x0E–0x13) statt der Teilvarianten 1–0x0D.
- Entprellung: Ist der Pegel nach der Entprellzeit nicht stabil, wird er nicht mehr
  übernommen. Vorher entstand dadurch eine Flanke, die es am Eingang nie gab.
- Zähler 2: Der Sync-Eingang nutzt jetzt die Torzeit von Zähler 2 (0xDA) statt der von Zähler 1.
- Dimmen: Bei Wiederholungsfaktor 0 wird nicht mehr alle 65 ms gesendet, sondern gar nicht wiederholt.
- Telegramme gehen bei vollem Sendepuffer nicht mehr verloren, `write_send()` wartet.
- Zählerwerte werden mit gesperrten Interrupts geschrieben, damit nie ein halb geschriebener Wert gesendet wird.
  Der Schaltzähler zählt nur an Eingang 1 und 2.
- lib: Sende-GA über die Assoziationstabelle; ein Memory-Write mit falscher Längenangabe wird ignoriert.
- Abgleich mit der Jung-Applikation 2118:
  - Schalten, Ende der Sperrung: Parameter aus 0xD8 statt aus „Zyklisch senden“ (0xD5);
    Beginn und Ende der Sperrung senden auf x.1 und x.2.
  - Jalousie: AUF/AB beim Sperren nicht mehr vertauscht; Busspannungswiederkehr sendet auf
    das Langzeitobjekt; „keine Funktion“ sendet nichts mehr.
  - Dimmen: „Telegrammwiederholung = NEIN“ wird beachtet.
  - Zyklisch senden: Faktor bis 127 und Basis bis 1,2 h (bisher 63 und 17 s).
  - Jalousie-Zeiten: Basis bis 34 s.
  - Temperaturwertgeber bis 40 °C (bisher abgeschnitten bei 31).
  - Wertgeber: nur „Wert bei fallender Flanke senden“ sendet den richtigen Wert.
  - Schaltzähler: „kein Telegramm“ bei maximalem Zählerstand wird beachtet.
  - Neu: Lichtszenennebenstelle mit Speicherfunktion (kurz = abrufen, lang = beim Loslassen speichern).
- lib: Memory-Write nur noch auf 0x00xx und 0x01xx (sonst Schreiben in die Code-Seite 0x1Cxx).
- Codegröße: Bau ohne `--stack-auto`, Hilfsfunktionen für EEPROM-Zugriffe, 16-Bit-Objektwerte.
- Terminal (RS232/Kalibrierung) bleibt aktiv, außer bei SDCC ≥ 4 in den Vollvarianten.
