# HANDOFF - C0PYC4T

**Stand (26.12.2026):** nach der ersten echten TWIN-SCAN-Aufnahme eines Take 5 (3.0): Take-5-Tabelle berichtigt, Höchstwerte werden
geprüft (MAP CHECK, READ BACK), INIT-Daten erst nach GO. Am echten Synth noch nicht bestätigt: dass NRPN-Werte über 127 für
SHAPE, RESONANCE, LFO RATE, REVERB, FX ankommen (für ENV 1 AMOUNT tun sie es). MAP CHECK sagt es und startet sonst nicht.

## Take 5: was die echten Daten sagen (nicht das Handbuch)
- 0-255: 10/15 SHAPE (254), 31 RESONANCE, 18 FX TIME, 20 FX MISC, 25-28 REVERB, 61/68 LFO RATE. 0-127: 19 FX MIX, 24, 32-35.
- **19 ist FX MIX (Byte 47; bei 0 trocken), 18 ist FX TIME (Byte 48)** - im Handbuch und in den Aufnahmen bis 3.0 vertauscht:
  dort heißt "FX PARAMETER 1" MIX und "FX MIX" TIME.
- INIT: Säge = 84, Reverb 40 / 40 / 127 / 40, LFO 134-135. FX TYPE 1-12.
- DRIVE war im Profil immer 32; in den Aufnahmen mit 35 war OVERDRIVE per LEARN darauf gelegt. `mendDevice` stellt es zurück.
- `sysex/init.syx` bis 3.0: der Sound VOR dem Laden des INIT (nicht verwenden). Unberührte Werte darin stimmen trotzdem.

## Offen
- Neue Take-5-Aufnahme: zuerst `runCheck`, `twin.initSame`, `twin.readBack` (sent / arrived / soundsUpTo) ansehen.
- Nimmt der Take 5 per NRPN nichts über 127: Einstellung als SysEx in den Edit-Buffer (`F0 01 35 03 ... F7`), nie `02` (löscht Sounds).
- Übrige Tabellen beim ersten Gerät prüfen: Fourm, Prophet-5 / -10, Prophet 6, Rev2 (dort FX MIX gegen PARAMETER 1 hören!).
  Prophet 12: 0-127-Regler gegen die Liste in PROBLEM-12 (396 Werkssounds) geprüft, passen. READ BACK meldet zu kurze Bereiche.
- LAB: bisher nur F1VE als Plugin. Nächste: PROBLEM 12, DIGGATONI (hat MACHINE SCAN statt TWIN SCAN).

## Entscheidungen
- C0PYC4T gratis und offen, Auswertung (Vergleich mit dem Plugin, Punktzahl, Korrekturkurven) privat, nicht in diesem Repo.
- TWIN SCAN ist die erste Wahl; SOUND MATCH, QUICK / NORMAL / FINE und DEEP SCAN bleiben als Einzelteile.

## Fehler, die schon passiert sind (jeder ist jetzt eine Prüfung)
- Zwei Knöpfe auf derselben Nummer (LEARN) -> `mappingClash`. Bereich aus dem Handbuch zu kurz -> `evaluateTops`, `readBackFaults`.
- Alte Projekte bringen alte Tabellen mit -> `panelBuiltIn`, `mendDevice`. VINTAGE auf einer Stimme -> `times 5`.
- Rauschen bekam eine "Tonhöhe" -> `periodic` in Twin.cpp.

## Befehle
    cmake -S tests -B /tmp/cct && cmake --build /tmp/cct && /tmp/cct/core_tests
    cmake -B build -DC0PYC4T_SNAPSHOT=ON && cmake --build build --target CopycatShot && CopycatShot --selftest
