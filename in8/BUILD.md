# in8 bauen (ab Version 3.13)

Die Firmware wird mit `build.sh` gebaut. Das Skript kompiliert die `lib_lpc922`
aus dem Quelltext mit und baut **ohne `--stack-auto`**. Die vorgebaute
`lib_lpc922/Release/fb_lpc922.lib` und das Eclipse-Projekt passen deshalb nicht
mehr zu dieser Firmware.

```bash
./build.sh            # alle Typen
./build.sh 0x0E 3     # nur bestimmte Typen
```

Ergebnis: `build/in8_<TYPE>.hex`. Der Linker bricht ab, wenn der Code über 0x1C00 hinausgeht.

## Compiler

Empfohlen ist **SDCC 3.1.0**, also dieselbe Generation, mit der die bisherigen Releases gebaut wurden.
Das vorkompilierte Paket `sdcc-3.1.0-i386-unknown-linux2.5.tar.bz2` von SourceForge
läuft auf 64-Bit-Linux, wenn die i386-Laufzeitbibliotheken installiert sind:

```bash
SDCC_DIR=/pfad/zu/sdcc ./build.sh
```

Mit SDCC 4.x wird der Code ca. 20 % größer. Die Typen 1–0x0D passen dann trotzdem.
Die 4TE-Vollvariante 0x0E passt nur ohne Terminal und nur, wenn bis 0x1CC0 gelinkt wird.
Die 2TE-Vollvariante 0x0F passt gar nicht.

## Typen

| TYPE | Gehäuse | Wertgeber | Zähler | Dimmer | zyklisch |
|------|---------|:-:|:-:|:-:|:-:|
| 1    | 4TE | x |   | x | x |
| 2    | 4TE | x | x |   | x |
| 3    | 4TE | x |   | x |   |
| 4    | 4TE |   | x | x | x |
| 5    | 4TE |   | x | x |   |
| 6    | 4TE (in4) | x |   | x | x |
| 7    | 4TE (in4) |   | x | x | x |
| 8    | 2TE | x |   | x | x |
| 9    | 2TE | x | x |   |   |
| 0x0A | 2TE | x |   | x |   |
| 0x0B | 2TE |   | x | x | x |
| 0x0C | 2TE |   | x | x |   |
| 0x0D | 2TE | x | x |   | x |
| **0x0E** | 4TE | x | x | x | x |
| **0x0F** | 2TE | x | x | x | x |

## Schalter der lib_lpc922

`build.sh` setzt für alle Module die folgenden Schalter. Ohne sie verhält sich
die lib wie bisher, andere Geräte sind also nicht betroffen.

| Schalter | Wirkung |
|---|---|
| `LIB_NO_ADC_RESPONSE` | keine Antwort auf ADC-Read der ETS (spart ca. 73 B) |
| `LIB_OBJVAL_16BIT` | `read_obj_value()` liefert 16 statt 32 Bit |
| `LIB_NO_STACK_AUTO` | Funktionen, die auch der Interrupt nutzt, sind reentrant; Puffer liegen im idata |
| `LIB_SENDGA_TABLE` | Sende-GA = erste Zuordnung des Objekts in der Assoziationstabelle (bisher wurde nur Eintrag Nr. `objno` geprüft) |

## Änderungen in 3.13

- Neue Vollvarianten 0x0E/0x0F.
- Entprellung: Ist der Pegel nach der Entprellzeit nicht stabil, wird er nicht mehr
  übernommen. Vorher entstand dadurch eine Flanke, die es am Eingang nie gab.
- Zähler 2: Der Sync-Eingang nutzt jetzt die Torzeit von Zähler 2 (0xDA) statt der von Zähler 1.
- Dimmen: Bei Wiederholungsfaktor 0 wird nicht mehr alle 65 ms gesendet, sondern gar nicht wiederholt.
- Telegramme gehen bei vollem Sendepuffer nicht mehr verloren, `write_send()` wartet.
- Zählerwerte werden mit gesperrten Interrupts geschrieben, damit nie ein halb geschriebener Wert gesendet wird.
  Der Schaltzähler zählt nur an Eingang 1 und 2.
- lib: Sende-GA über die Assoziationstabelle; ein Memory-Write mit falscher Längenangabe wird ignoriert.
- Codegröße: Bau ohne `--stack-auto`, Hilfsfunktionen für EEPROM-Zugriffe, 16-Bit-Objektwerte.
- Terminal (RS232/Kalibrierung) bleibt aktiv, außer bei SDCC ≥ 4 in den Vollvarianten.

**Noch nicht auf Hardware getestet.**
