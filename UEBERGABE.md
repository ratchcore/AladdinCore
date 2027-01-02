# Übergabe AladdinCore

Stand: 2. Januar 2027, Version 1.0 veröffentlicht. Diese Datei enthält alles, was man zum Weitermachen braucht. Die Anleitung für Spieler steht in der [README](README.md).

## 1. Worum es geht

AladdinCore modernisiert die **deutsche PC-Version** von "Aladdin in Nasiras Rache" (Programm vom 24.10.2000) für heutiges Windows. Es ist kein Nachbau: Das Originalprogramm läuft, und unsere DLL hängt sich an rund 30 Stellen ein. Das Spiel wird nie mitgeliefert.

Das hat sich der Projektinhaber (RatchCore) gewünscht, und so soll es bleiben:

- Ein eigener Launcher, der sich selbst über GitHub aktualisiert. Der Disney-Hinweis ist darin markiert, der Spieler wählt seinen Spielordner selbst.
- Randloses Vollbild oder ein verschiebbares Fenster mit wählbarer Größe. Kein Umschalten der Bildschirmauflösung, denn dabei wurde der Bildschirm kurz schwarz.
- Keine Intros, direkt ins Startmenü, davor ein eigenes Ladebild.
- Alles ist mit der Maus bedienbar. Im Spiel Steuerung wie in einem modernen Third-Person-Spiel.
- Umschalt rutscht im Lauf und duckt im Stand, schleicht aber **nie**. Schleichen liegt auf G.
- Rechtsklick blockt nur mit gezogenem Säbel. E ist Aktion und zieht den Säbel oder steckt ihn weg.
- Beim Raustabben läuft das Spiel weiter, auch der Ton. Die Maus ist dann frei und wird erst durch einen Klick ins Spiel wieder eingefangen.
- Moderne, scharfe Oberfläche bis WQHD: Startmenü, Spielstände mit frei getipptem Namen, Lebensanzeige, Pausenmenü.
- Das Mausgefühl der Kamera ist abgenommen ("funktioniert super"). Nicht ohne Anlass ändern.

## 2. Arbeitsweise

- Antworten auf Deutsch, Ergebnis zuerst, kurz, ganze Sätze. Kommentare im Code sind auf Deutsch ohne Umlaute.
- Umkehrbare Schritte einfach machen und danach berichten. Vor Veröffentlichungen fragen.
- Aussehen immer am Screenshot prüfen, nie nur am Protokoll. Bei der Gestaltung ist "modern" der Maßstab.
- Spieltests nur nach Absprache. In Tests nur Aladdin auf 20 % Lautstärke stellen, nicht ganz Windows. Das Testskript macht das von selbst.
- Commits laufen unter `ratchcore <373604607+ratchcore@users.noreply.github.com>`. Nie eine echte E-Mail-Adresse verwenden.

## 3. Neuen Rechner einrichten

Nötig sind Windows 10 oder 11, Git, die eigene deutsche PC-Version (installiert, entpackt, als CD oder ISO) und ein Compiler:

```powershell
winget install MartinStorsjo.LLVM-MinGW.UCRT
git clone https://github.com/ratchcore/AladdinCore.git
cd AladdinCore
git config user.name ratchcore
git config user.email 373604607+ratchcore@users.noreply.github.com
```

Der C#-Compiler gehört zu Windows. Wer mit einem anderen GitHub-Konto arbeitet, nimmt dessen Namen und noreply-Adresse.

**Bauen** (Ergebnis: `bau\AladdinCore.exe`, eine einzige Datei mit eingebetteter DLL):

```powershell
powershell -ExecutionPolicy Bypass -File build.ps1
```

**Testordner anlegen**, einmalig. Das Original wird nur gelesen, die Kopie (rund 500 MB) landet in `test\Spiel`, und dgVoodoo2 wird geladen:

```powershell
powershell -ExecutionPolicy Bypass -File tools\test.ps1 -Spiel "D:\Mein Aladdin"
```

`bau\`, `test\` und `fertig\` stehen in `.gitignore`.

## 4. Testen

`tools\test.ps1` baut, startet das Spiel, führt Schritte aus und legt Bilder nach `test\bilder` (Übersicht: `uebersicht.png`). Dieser Ablauf ist am 2. Januar 2027 mit leeren Spielständen in WQHD durchgelaufen, vom Startmenü bis ins Pausenmenü:

```powershell
powershell -ExecutionPolicy Bypass -File tools\test.ps1 "menu focus shot:start move:60:154 w1 click w4 shot:slots move:74:132 w0.5 click w2 key:enter w3 play w4 shot:spiel key:esc w2 shot:pause"
```

Mit `-Fenster -Breite 1280 -Hoehe 720` läuft es im Fenster, mit `-OhneBau` ohne neuen Bau.

| Schritt | Wirkung |
|---|---|
| `w1.5` | warten (Sekunden) |
| `menu` / `play` | warten bis zum Startmenü / bis man Aladdin steuert (überspringt Szenen mit Esc) |
| `focus` | Spielfenster durch einen Klick auf eine leere Stelle nach vorn holen |
| `move:x:y` | Zeiger setzen, in Spielkoordinaten 320 x 240 |
| `rel:dx:dy` | echte relative Mausbewegung, nötig für die Kamera |
| `click`, `rclick`, `rdown`, `rup` | Maustasten |
| `key:enter` | `enter`, `esc`, `left`, `right`, `up`, `down` |
| `hold:11:1200` | Taste nach Scancode (hex) halten, mehrere mit `+`. W=11, A=1e, S=1f, D=20, Umschalt=2a, Leertaste=39, E=12, G=22, F=21 |
| `type:TEXT` | Buchstaben tippen |
| `alttab` | raustabben |
| `shot:name`, `screen:name` | Bild des Spielfensters / des ganzen Bildschirms |
| `poke:adresse:wert` | Speicher setzen (beides hex) |
| `sprite:1b`, `dump:name` | Sprite oder alle Texturen als `.raw` speichern, mit `tools\raw2png.ps1` ansehen |

Auf diesem Skript noch nicht geprüft sind `-Fenster`, `type`, `poke`, `sprite`, `dump`, `alttab` und `raw2png.ps1`. Die Vorgängerskripte konnten das, der Umbau dieser Teile ist aber ungetestet.

Nützliche Werte zum Testen:

- `poke:4b261c:00031800` schaltet im Speicher alle Level des ersten Spielstands frei. Erst setzen, wenn die Levelauswahl offen ist. Der Kampf mit Razul liegt sieben Schritte nach rechts.
- `poke:4b1e28:15`, danach `poke:52bdac:2` zeigt das Ende eines Levels mit der Speicherfrage.

Umgebungsvariablen der DLL: `ALADDINFIX_DEBUG=1` (ausführliches Protokoll, Testbefehle aus `cmd.txt`, Absturzstelle), `ALADDINFIX_VOLUME=20`, `ALADDINFIX_NOUI=1` (ohne neue Oberfläche), `ALADDINFIX_NOFAR=1` (ohne größere Sichtweite). Eine leere Datei `AladdinFix.debug` neben der `Aladdin.exe` schaltet Protokoll und 20 % Lautstärke auch beim Start über den Launcher ein. Danach wieder löschen.

Schalter des Launchers: `--install <ordner oder iso>`, `--apply <breite> <hoehe> <voll|fenster>`, `--play`, `--shot <datei.png>` (Bild des Launchers, so entsteht `docs/launcher.png`).

### Lehren aus bisherigen Fehlern

- Die Maus auch mit echten Bewegungen (`rel`) testen. Nur gesetzte Zeiger verdeckten, dass das Spiel die Maus exklusiv hielt.
- Tasten nie über SendInput ans Spiel geben. Sie gingen verloren, sobald sich die echte Maus bewegte. Deshalb schreibt `mouse.h` sie direkt in den Tastaturzustand.
- "Läuft im Hintergrund weiter" am Bild prüfen: Spiel und Ton liefen, aber dgVoodoo zeigte kein neues Bild.
- Läuft Claude als Windows-App, sind dessen Änderungen an `HKEY_CURRENT_USER` oft nur für die App sichtbar. Der Launcher des Nutzers sieht dann andere Werte. Im Zweifel über eine Verknüpfung mit `explorer.exe` starten.
- Klicks gelten erst, wenn das Startmenü wirklich steht. Sonst landen sie im Ladebild.

## 5. Veröffentlichen

1. `App.Version` in `launcher/Update.cs` erhöhen, zum Beispiel auf `1.1`.
2. In `CHANGELOG.md` oben einen Abschnitt `## 1.1` schreiben. Er wird zum Text der Veröffentlichung.
3. Commit nach `main`, dann das Tag setzen:

```powershell
git push
git tag v1.1
git push origin v1.1
```

GitHub Actions (`.github/workflows/release.yml`) prüft Version und Changelog, baut auf einem frischen Windows und veröffentlicht `AladdinCore.exe`. Nach etwa anderthalb Minuten ist sie online. Die Launcher fragen `releases/latest` ab, vergleichen die Version und prüfen die SHA-256-Summe, die GitHub zur Datei angibt. Die Datei muss immer `AladdinCore.exe` heißen und das Repository `ratchcore/AladdinCore` bleiben, sonst finden alte Launcher keine Updates mehr.

**Update testen:** `build.ps1 -Out test\alt -Define ALT` baut denselben Launcher mit der Versionsnummer 0.9. Er muss das Update anbieten, sich austauschen und neu starten. Von 0.9 auf 1.0 hat das mit der echten Veröffentlichung funktioniert.

Seit 1.0 sind nur der Schalter `--apply`, die Werkzeuge in `tools/` und diese Übergabe dazugekommen. Dafür ist keine neue Version nötig.

## 6. Aufbau

**Launcher** (C# 5, WPF, ohne Visual Studio): `Launcher.cs` mit Einrichtung, Konfiguration, gezeichneter Kulisse und Ladebild, `Window.cs` mit Fenster, Hinweis, Ordnerwahl und Start, `Update.cs` mit Updates und dgVoodoo2.

- Erkennt die Ausgabe am Zeitstempel im Programmkopf (`KnownBuild`) und lehnt andere ab, weil unsere Adressen fest sind.
- Kopiert das Spiel nach `Spiel` neben dem Launcher. Spielstände (`slots.*`) werden nie überschrieben.
- Lädt dgVoodoo2 2.87.8 mit fester Prüfsumme beim Autor. Wir liefern es bewusst nicht mit, weil die Bedingungen zur Weitergabe nicht eindeutig geklärt sind.
- Schreibt `dgVoodoo.conf` und die Einstellungen bei jedem Start neu.
- Registry: `HKEY_CURRENT_USER\Software\AladdinRemaster`. Der alte Projektname bleibt, damit Einstellungen erhalten bleiben. Unter `Launcher` stehen unsere Werte, unter `Registry` die des Spiels. `HDPath` bestimmt, in welchem Ordner Spielstände landen.

**DLL** (C, 32 Bit, Ordner `fix/`): Sie heißt `aal.dll` wie die Tonbibliothek des Spiels und reicht deren Aufrufe an `aal_orig.dll` weiter (`aal.def`). `fix.c` bindet alle anderen Dateien ein:

| Datei | Aufgabe |
|---|---|
| `fix.c` | Einstieg, Umleitung der Registry von HKLM nach HKCU (keine Adminrechte nötig) |
| `wide.h` | Breitbild im 3D-Bild |
| `mouse.h` | Menümaus, Regler ziehen, Tasten einspeisen, Fenster, Raustabben, `detour()` |
| `third.h` | Kamera mit der Maus, WASD und die übrige Steuerung |
| `far.h` | vierfache Sichtweite, alle Levelzonen zeichnen |
| `sound.h`, `volume.h` | Ton im Hintergrund, Testlautstärke |
| `ui.h` | Zeichnen in die Liste des Spiels, scharfe Schrift, Startmenü, Testbefehle |
| `backdrop.h` | Wüstennacht, Aufnahme `start.png` beim ersten Spielen |
| `hud.h` | Lebensanzeige, Bossanzeige |
| `save.h` | Spielstände, Namen, Levelauswahl, Speicherfrage |
| `pause.h` | Pausenmenü und Optionen in der Pause |

`detour(adresse, erwartete Bytes, Anzahl, neue Funktion)` leitet eine Funktion um und gibt das Original zurück. Stimmen die Bytes nicht, passiert nichts. Die Bytes müssen ganze Befehle sein, mindestens fünf, ohne relative Sprünge. `tools\disasm.ps1` zeigt Befehle, Bytes, Aufrufer und Texte aus der eigenen `Aladdin.exe`.

Das Prinzip der neuen Menüs: Der Ablauf bleibt beim Spiel. Wir lassen seine Funktion rechnen, verwerfen ihre Bilder und zeichnen den Zustand selbst.

## 7. Was wir über das Spiel wissen

30 Bilder pro Sekunde, DirectDraw und Direct3D (IDirect3DDevice3), Menüs in 320 x 240 oder 512 x 240. Alle Adressen hex. Im Code stehen sie bei ihrer Verwendung.

**Zeichnen**

- Zeichenliste der Oberfläche: `524ec0`. Der neueste Eintrag wird zuerst gezeichnet, Vorderes also zuerst einreihen. `427020` zeichnet alle Listen einmal je Bild.
- Zeichen-Flag Bit 4 auslassen: Es nutzt nur den Blauanteil der Farbe, dadurch wird Gold grau.
- Gerät `4af68c`, Bildpuffer `4af69c`, DirectDraw `4af684`, Bildgröße `4afd2c` / `4afd30`. Vor dem Lesen des Bildpuffers EndScene aufrufen, danach BeginScene.
- Sprite n: `*(4adf94) + 20 * (*(int*)52fda0 + 2n)`. Nummern: Münze 1b, Groschen 1c, Edelstein 1d, Apfel 39 und 3a, Schlüssel 3, Kuchen 3d, Flasche 3e, Blume 3f.
- Schrift: `448a80` zeichnet ein Zeichen. Der Akzent folgt dem Buchstaben, `$` sind die Umlautpunkte ("Mu$nzen").

**Spielzustand**

- `4b1e28` Zustand (4 = Spielen), `4ac6ec` Szene läuft, `622694` Spieler, `6226a0` Kamera, `622628` Blickziel. Orte: 4096 = eine Kachel, Winkel: 4096 = eine Umdrehung.
- `622844` ungleich 0: Säbel gezogen. Tastenbelegung ab `4b1ec8`. Die Kreistaste rutscht im Lauf, blockt im Stand mit Säbel und schleicht ohne.
- Welt `4b25cc`, Level `4b25d0`, Art `4b25d8` (1 = Boss).
- Münzen `52bdd0` / gesamt `52bd9c`, Groschen `4b25b0` / `52af40`, Feinde `4b258c` / `52bd7c`, Edelsteine `52bdc0`, Äpfel `52bddc`, Schlüssel `4b25a8` (>> 12), Kuchen, Flasche, Blume `52bdd6`, `52bdd8`, `52bdda`.

**Pause**

- `4b0200` Pause an, `52bde8` Phase (1 öffnet, 2 offen, 0 schließt), `52bda6` Auswahl (1 Optionen, 2 Weiter, 3 Beenden), `52bda7` Unterseite (0 Menü, 1 Optionen, 4 Beenden-Frage), `52bd74` Ja/Nein.
- Regler: `4342a0` und `434420` im Startmenü, `434850` und `434930` in der Pause.
- Lange Optionslisten scrollen. Deshalb verfolgt ein Klick den Eintrag über seinen Text, nicht über seine Position.

**Spielstände**

- `slots.crd` ist das Original. Lange Namen stehen in unserer `slots.nam`. Das Original speicherte nur in den nächsten freien Platz, das behebt `hookWrite` in `save.h`.

## 8. Geprüft und nicht geprüft

Geprüft in WQHD randlos und im Fenster 1280x720: Startmenü, Optionen, Spielstände, Level 1, Kampf mit Razul, Pausenmenü mit allen Optionen, Raustabben, Einrichtung aus Ordner und ISO, Ablehnung falscher Ordner und Ausgaben, Update.

Nicht geprüft:

- fast alle übrigen Level und Bosse, kein kompletter Durchlauf
- Gamepad
- Fenster 1600x900, andere Seitenverhältnisse wie 21:9, Windows 10, AMD- und Intel-Grafik
- Rechner ohne Entwicklerwerkzeuge und Windows-Skalierung über 100 %

## 9. Offene Punkte

Einen festen nächsten Auftrag gibt es nicht. Bekannt sind:

1. Andere Level durchspielen. Am ehesten zeigen sich dort Fehler bei Kamera, Sichtweite und Lebensanzeige.
2. Originalvideos und alte Menübilder werden auf 16:9 noch in die Breite gezogen.
3. Bossgesichter in der Lebensanzeige sind leicht kantig, weil sie aus kleinen Sprites hochgerechnet werden.
4. Ein Absturz in einem frühen Testlauf beim Entwickeln des Pausenmenüs, damals noch mit der DLL ohne dieses Menü. Ursache unbekannt, seitdem im Spiel nicht wieder gesehen.
5. Schließt man das Spielfenster über das X, steht am Ende des Testprotokolls eine Zugriffsverletzung. Das Spiel endet trotzdem mit Code 0. Nicht untersucht.
6. Die Datei ist nicht signiert, daher die Warnung von Windows beim ersten Start.
7. Andere Sprachausgaben bräuchten eigene Adressen.

## 10. Was nicht im Repository liegt

- **Das Spiel.** Jeder Entwickler braucht seine eigene legale Kopie.
- **`art.png`, `start.png`, `portrait.png`.** Private Bilder des Projektinhabers für Launcher, Startmenü und Lebensanzeige, teils Disney-Material. Ohne sie greifen die eigenen Zeichnungen, so wie bei allen Spielern. Zum Entwickeln fehlt nichts.
- **Spielstände.** Im Test einfach neu anlegen.
