# AladdinCore

**"Nasiras Rache" (deutsche PC-Version) modern auf heutigem Windows.** Mod by RatchCore.

> [!IMPORTANT]
> **Inoffizielles Fanprojekt, keine Kooperation mit Disney. Alle Rechte an Aladdin und am Spiel liegen bei Disney.**
> Das Spiel ist **nicht enthalten**. Du musst es selbst legal besitzen und wählst im Launcher den Ordner,
> in dem es installiert oder entpackt ist. Erst dann funktioniert die Modernisierung.
> Siehe [Rechtliches](#rechtliches).

![Der Launcher](docs/launcher.png)

## Installieren

1. Unter [Releases](../../releases/latest) die Datei **AladdinCore.exe** laden und in einen eigenen Ordner legen, zum Beispiel `C:\Spiele\AladdinCore` (nicht unter "Programme"). Du brauchst dort rund 500 MB Platz.
2. Starten und den **Hinweis bestätigen**.
3. **Ordner wählen**: der Ordner, in dem dein Spiel installiert oder entpackt ist (dort liegt die `Aladdin.exe`). Hast du nur die CD oder ein ISO-Abbild deiner CD, nimm **CD oder ISO**.
4. Der Launcher legt daneben im Ordner `Spiel` eine Arbeitskopie an. Deine Originaldateien bleiben unverändert. Außerdem lädt er einmalig [dgVoodoo2](https://github.com/dege-diosg/dgVoodoo2) (9 MB) direkt beim Autor und prüft die Datei.
5. Anzeige wählen, **Spielen**.

Die Datei ist nicht signiert, deshalb fragt Windows beim ersten Start eventuell nach ("Weitere Informationen", "Trotzdem ausführen"). Die SHA-256-Prüfsumme steht bei jeder Datei auf der Release-Seite.

**Voraussetzungen:** Windows 10 oder 11 und die deutsche PC-Version. Andere Ausgaben erkennt der Launcher und lehnt sie ab.

## Updates

Der Launcher sieht beim Start auf GitHub nach. Gibt es eine neue Version, erscheint unten rechts **Update installieren**. Ein Klick lädt sie, prüft die Prüfsumme und startet den Launcher neu. Spiel, Einstellungen und Spielstände bleiben erhalten.

## Was drin ist (1.0)

- Randloses Vollbild oder verschiebbares Fenster, scharf bis WQHD
- Direkt ins Startmenü, ohne Intros
- Neues Startmenü, neue Spielstände mit Karten und frei getippten Namen, neue Lebensanzeige, neues Pausenmenü
- Alles mit Maus und Tastatur bedienbar
- Freie Mauskamera wie in heutigen Third-Person-Spielen
- Vierfache Sichtweite
- Beim Raustabben läuft das Spiel weiter und die Maus ist frei

Durchgespielt ist es noch nicht: Die meisten Level und Gamepads sind kaum getestet. Fehler gern unter Issues melden.

## Steuerung

| Taste | Aktion |
|---|---|
| Maus | Kamera |
| W A S D | Laufen |
| Leertaste | Springen |
| Umschalt | Rutschen im Lauf, Ducken im Stand |
| G halten | Schleichen |
| E | Aktion, Säbel ziehen und wegstecken |
| Linksklick | Angreifen |
| Rechtsklick | Blocken mit gezogenem Säbel |
| F halten | Umsehen |
| Esc | Pause |

## Eigene Bilder

Lege sie neben die `AladdinCore.exe`, alle sind freiwillig: `art.png` (Launcher und Ladebild), `start.png` (Startmenü), `portrait.png` (Gesicht in der Lebensanzeige). Ohne `start.png` zeigt das Startmenü zuerst eine gezeichnete Wüstennacht und später eine Aufnahme, die auf deinem PC aus deinem eigenen Spiel entsteht.

## Deinstallieren

Den Ordner löschen. Die Spielstände liegen in `Spiel\slots.crd` und `Spiel\slots.nam`. Einstellungen stehen in der Registry unter `HKEY_CURRENT_USER\Software\AladdinRemaster`.

## Aufbau

| Ordner | Inhalt |
|---|---|
| `launcher/` | Launcher (C#/WPF): Einrichtung, Updates, Ladebild |
| `fix/` | Die Modernisierung (C). Sie lädt als `aal.dll` mit dem Spiel und reicht den Ton an die Originaldatei weiter |
| `tools/` | Testen und Untersuchen, siehe [UEBERGABE.md](UEBERGABE.md) für Entwickler |
| `build.ps1` | Baut beides zu einer `AladdinCore.exe`, braucht [LLVM-MinGW](https://github.com/mstorsjo/llvm-mingw) |

Neue Version veröffentlichen: Versionsnummer in `launcher/Update.cs` erhöhen, Abschnitt in `CHANGELOG.md` schreiben und ein passendes Tag wie `v1.1` hochladen. GitHub baut die Datei dann aus diesem Quellcode und veröffentlicht sie.

## Rechtliches

- **Inoffizielles, nicht-kommerzielles Fanprojekt.** Nicht mit Disney verbunden und von Disney weder genehmigt noch unterstützt.
- **Alle Rechte** an Aladdin, den Figuren, den Marken und dem Originalspiel liegen bei Disney und den jeweiligen Inhabern.
- **Keine Spielinhalte.** Weder dieses Repository noch die Downloads enthalten Spieldateien, Bilder, Ton oder Programmteile des Spiels.
- **Eigenes Spiel erforderlich.** Nutze den Launcher nur mit einem Spiel, das du selbst legal besitzt, und beachte das Recht deines Landes. Gib die Arbeitskopie nicht weiter.
- **dgVoodoo2** ist von Dege und gehört nicht zu diesem Projekt.
- **Ohne Gewähr.** Nutzung auf eigene Verantwortung. Unser eigener Code steht unter der [PolyForm Noncommercial License](LICENSE).

## English

AladdinCore modernises the **German** PC version of "Aladdin in Nasira's Revenge" for current Windows: borderless or windowed display, new menus, free mouse camera, longer draw distance. **The game is not included.** This is an unofficial fan project, not affiliated with or endorsed by Disney. All rights to Aladdin and the game belong to Disney. You must legally own the game and select its folder in the launcher. Download `AladdinCore.exe` from [Releases](../../releases/latest), tick the notice, choose your game folder, play. Updates are offered inside the launcher.
