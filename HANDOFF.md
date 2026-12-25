# HANDOFF - C0PYC4T

**Stand (25.12.2026):** 3.0 = TWIN SCAN (core/Twin.cpp, Tabellen core/Panels.cpp). Kerntests und Selbsttest grün, alles am
simulierten Synth. Auf echter Hardware noch nicht gelaufen: TWIN SCAN, ONE VOICE, READ BACK, das Fourm-Profil.

## Offen
- Erste echte TWIN-SCAN-Aufnahme (Take 5) auswerten: `python3 twin.py <ZIP> <Ordner> --fit` im privaten LAB (nicht in diesem
  Repo: die Auswertung bleibt privat). Zuerst nachsehen: `runCheck`, `twin.oneVoice`, `twin.readBack` in profile.json.
- Tabellen prüfen, sobald jemand aufnimmt: Fourm, Prophet 12, Prophet-5 / -10, Prophet 6, Rev2 (Nummern aus den MIDI-Dokumenten
  des Herstellers, Ruhewerte teils angenommen). NO EFFECT / NOT TAKEN im Report nennt falsche Nummern.
- LAB: bisher nur F1VE als Plugin. Nächste: PROBLEM 12, DIGGATONI (hat MACHINE SCAN statt TWIN SCAN).

## Entscheidungen
- C0PYC4T gratis und offen, Auswertung (Vergleich mit dem Plugin, Punktzahl, Korrekturkurven) privat.
- TWIN SCAN ist die erste Wahl; SOUND MATCH, QUICK / NORMAL / FINE und DEEP SCAN bleiben als Einzelteile.
- Zeiten: SHORT ca. 25, NORMAL ca. 45, LONG bis 95 min.

## Fehler, die schon passiert sind (jeder ist jetzt eine Prüfung)
- Zwei Knöpfe auf derselben Nummer (LEARN) -> `mappingClash`, START weigert sich.
- Langsame Filter-Attacks abgeschnitten -> feste Haltezeit, Zeit am Filter gemessen.
- Nur ein Oszillator mit einer Welle aufgenommen -> INIT unberührt und jeder Knopf.
- Jede Note kam von einer anderen Stimme -> ONE VOICE.
- Rauschen / Schläge bekamen eine "Tonhöhe" und sahen jedes Mal anders aus -> `periodic` in Twin.cpp.

## Befehle
    cmake -S tests -B /tmp/cct && cmake --build /tmp/cct && /tmp/cct/core_tests
    cmake -B build -DC0PYC4T_SNAPSHOT=ON && cmake --build build --target CopycatShot && CopycatShot --selftest
    TWIN=1 IDLE=1 FLOWSTEP=3 CopycatShot out.png 0.7      (die Ansicht RECORD als Bild)
    CopycatShot film <Ordner>                             (der Film der SWTD-AUDIO-Seite, 480 Bilder)
