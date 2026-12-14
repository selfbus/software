# out bauen (ab Version 3.42)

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
