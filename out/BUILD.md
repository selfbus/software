# out bauen (ab Version 3.43)

```bash
SDCC_DIR=/pfad/zu/sdcc-3.1.0 ./build.sh          # alle Varianten
SDCC_DIR=/pfad/zu/sdcc-3.1.0 ./build.sh out8_h   # nur eine
```

Ergebnis: `build/<Variante>.hex`. `build.sh` kompiliert die `lib_lpc922` aus dem Quelltext
mit `LIB_SENDGA_TABLE` mit. Die vorgebaute `fb_lpc922.lib` und das Eclipse-Projekt passen
deshalb nicht mehr. Empfohlen ist SDCC 3.1.0 (siehe `../in8/BUILD.md`).

| Variante | Ausgänge | Optionen |
|---|---|---|
| out8 | 8 | – |
| out8_h | 8 | Handbedienung |
| out8_z | 8 | Nullspannungsschaltung |
| out8_h_z | 8 | Handbedienung, Nullspannungsschaltung |
| out8_BISTAB | 8 | bistabile Relais (Schieberegister) |
| out4 | 4 | – |
| out4_h | 4 | Handbedienung |
| out4_z | 4 | Nullspannungsschaltung |
| out4_IO_BISTAB | 4 | bistabile Relais direkt am Port |

Code-Grenze 0x1C80: dahinter liegen im userram der Ringspeicher (0x1C80) und die
Phase der Nullspannungsschaltung (`phisave`, 0x1CC0).

## Änderungen in 3.43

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
- RC-Kalibrierung (Terminal `+`/`-`) entfernt. Die Phase der Nullspannungsschaltung
  (Terminal `<`/`>`, `w`) liegt jetzt auf 0x1CC0 und muss nach dem Update neu eingestellt werden.

**Noch nicht auf Hardware getestet.**

## Änderungen in 3.42

- Rückmeldungen und Antworten auf Lese-Anfragen gehen an die erste Gruppenadresse des
  Objekts. Bisher wurde nur der Eintrag Nr. `objno` der Assoziationstabelle geprüft.
- Objektwerte stimmen nach Busspannungswiederkehr und nach Handbedienung mit den Relais überein.
- Verknüpfung „UND mit Rückführung“ umgesetzt.
- Sperren „ausschalten/einschalten“ beachtet den Öffnerbetrieb.
- Zusatzfunktion ohne zugeordneten Ausgang schreibt nicht mehr in fremden Speicher.
- Portzustand wird reihum in 32 Plätzen im Flash (0x1C80–0x1CBF) gespeichert: 32-fache
  Lebensdauer. Der alte Platz 0x1D99 war zugleich der letzte Eintrag einer vollen
  Assoziationstabelle und wird nur noch beim ersten Start nach dem Update gelesen.
- Nullspannungsschaltung: Interrupt flankengetriggert; ohne Nulldurchgangssignal wird nach
  ca. 50 ms trotzdem geschaltet.
- Bistabil (Schieberegister): höchstens 5 Versuche, wenn das Rücklesen nicht stimmt.
- out4: Handbedienung toggelte nach dem Start jeden Ausgang einmal und reagierte dann
  nicht mehr; Bitzuordnung für bistabile Relais am Schieberegister korrigiert.

Nicht umgesetzt: Zusatzfunktion „Zwangsstellung“ der Jung-Applikation.
**Noch nicht auf Hardware getestet.**
