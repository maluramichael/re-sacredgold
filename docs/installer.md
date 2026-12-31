# Setup (Stand 05.12.2026)

Meilenstein 16. Übernommen vom Setup in re-silver (Schwesterprojekt desselben Autors, `setup/` und `docs/installer.md` dort), angepasst an Sacred Gold: eigenes Win32-Programm statt Installer-Baukasten, Engine als Ressource, Prüfung der Spielfassung per Hash, Protokoll in `%TEMP%`.

## Was das Setup tut

`re-sacredgold-setup.exe` (Quellen in `setup/`) ist ein kleines Win32-Programm mit einem Dialog, gebaut wie die Engine (v141_xp, statische Runtime, Subsystem 5.01). Es enthält `sacred.exe` (`RCDATA` 2000) den Launcher `re-sacredgold-launcher.exe` (`RCDATA` 2001, `docs/launcher.md`) sowie `LICENSE` und `NOTICE` des Repos (`RCDATA` 2002 und 2003) als Ressourcen, keine Spieldateien.

1. Sacred-Gold-Ordner: vorbelegt aus dem eigenen Apps-Eintrag (letzte Installation), sonst aus der Registry von GOG (`HKLM\SOFTWARE\GOG.com\Games\1207658688`, Wert `path`, als 32-Bit-Programm unter `WOW6432Node`). Die Kennung 1207658688 steht in `goggame-1207658688.info` der Installation. Auf dem Entwicklungsrechner ist Sacred Gold nicht per GOG installiert, der Registry-Weg ist hier also nur von re-silver her belegt. "Browse..." wählt einen anderen Ordner.
2. Prüfung (`setup/game_check.cpp`): `PAK\texture.pak`, `World\sectors.wldx` und `scripts\us\global.res` oder `scripts\de\global.res` (deutsche Retail-Fassung) müssen da sein, sonst "No Sacred Gold installation" und Installieren bleibt aus. Danach SHA256 von `Sacred.exe` und `global.res` gegen die bekannten Fassungen. Unbekannt: Hinweis mit beiden Hashes im Fenster, Installieren erst nach Rückfrage.
3. Installieren nach `%LOCALAPPDATA%\Programs\re-sacredgold`: `re-sacredgold.exe`, `re-sacredgold-launcher.exe`, `LICENSE.txt` und `NOTICE.txt` (Apache-2.0 mit Nennung, Karte 3641), Kopie des Setups (für die Deinstallation), Verknüpfungen im Startmenü und auf Wunsch auf dem Desktop, Apps-Eintrag unter `HKCU\...\Uninstall\re-sacredgold` (Wert `SacredDir` merkt den Spielordner). `re-sacredgold` (Startmenü und Desktop) startet den Launcher ohne Argumente, er liest `SacredDir` selbst; `re-sacredgold (direct)` im Startmenü startet die Engine wie bisher mit `re-sacredgold.exe -data "<Spielordner>"`. Das Icon kommt aus dem `Sacred.exe` des Spielers. Mods liegen danach in `%LOCALAPPDATA%\Programs\re-sacredgold\mods` (`docs/mods.md`), der Launcher verwaltet sie. Nach dem Installieren im Fenster fragt das Setup, ob es den Launcher öffnen soll.
4. Deinstallieren (Knopf im Setup oder Apps-Eintrag): Engine, Launcher, `LICENSE.txt`, `NOTICE.txt`, beide Startmenü-Einträge, Desktop-Verknüpfung, `sacred.log` und Apps-Eintrag weg. `saves\`, `mods\`, `sacred.ini` und `launcher.ini` bleiben, dann bleibt auch der Ordner. Die Kopie des Setups löscht sich über ein rund 2 s wartendes `cmd` (`setup/uninstall.cpp`). Es startet erst unmittelbar vor dem Programmende (`run_setup`), also nach der Abschlussmeldung, auf allen drei Wegen (Knopf im Fenster, `/uninstall`, `/S /uninstall`), und mit dem Systemordner als Arbeitsordner, damit ein geerbter Programmordner das `rd` nicht aufhält (Karte 3458: vorher blieben Kopie und Ordner liegen, wenn niemand binnen 2 s auf OK klickte).

Still für Tests: `re-sacredgold-setup.exe /S /game <ordner> [/desktop] [/force]` und `/S /uninstall`. Exitcodes 0 ok, 1 Fehler, 2 unbekannte Fassung ohne `/force`, 3 keine Spieldaten. Protokoll immer in `%TEMP%\re-sacredgold-setup.log`. Versionsnummer: `uv run --no-project python -I tools/build.py --version 0.1.0`.

## Icon

Eigenes Icon `app/sacred.ico` (gezeichnet von `tools/make_icon.py`, Vorlage re-silver): dunkle Kachel, goldenes "S", rotes "re"-Abzeichen wie in allen re-Projekten, bei 16 und 24 px nur "re". Steckt als Ressource 1 in Engine, Launcher und Setup; das Fenster der Engine lädt es als Klassen-Icon (Titelleiste, Taskleiste), Launcher und Setup setzen es per `WM_SETICON`. Startmenü-Verknüpfung auf den Launcher zeigt auf dessen Icon, "re-sacredgold (direct)" und der Apps-Eintrag auf das der Engine. Alle Größen als 32-Bit-BMP (rc.exe aus SDK 7.1A lehnt PNG-Stufen ab). Geprüft 05.12.2026: `ExtractIconEx` findet das Icon in allen drei Exes und in der installierten Engine und im Launcher, Verknüpfungen und `DisplayIcon` zeigen auf die eigenen Exes.

## Entscheidungen

- **Pro Benutzer statt neben das Spiel:** Die Engine schreibt `sacred.log` (später Einstellungen und Spielstände) neben sich. Unter Program Files wäre das ohne Adminrechte nicht beschreibbar. Der Ordner des Spiels wird nur gelesen. Im Spielordner hieße die Engine außerdem fast wie das Original (`Sacred.exe`).
- **Kein Inno Setup oder NSIS:** wie re-silver. Das eigene Programm baut mit `tools/build.py` und startet wie die Engine auch unter XP. SHA256 über CryptoAPI (`PROV_RSA_AES`, ab XP SP3).
- **Manifest `asInvoker`:** Ohne Manifest hält Windows ein Programm mit "setup" im Namen für einen Installer und fragt per UAC nach Adminrechten.
- **Unsigniert:** SmartScreen warnt beim ersten Start einer heruntergeladenen Exe.

## Bekannte Fassungen

| Fassung | SHA256 `Sacred.exe` | SHA256 `scripts/us/global.res` |
|---|---|---|
| GOG 2.28 (Build 17769, Englisch und Deutsch gleich) | `db9b86a4...d971e74` | `6f8ea02d...0c619c5a` |

Vollständige Werte in `setup/game_check.cpp`, gemessen am 05.12.2026 mit `sha256sum` an der mit innoextract entpackten Fassung. Steam (andere `Sacred.exe` mit SteamStub, laut OpenSacred Issue 1484) und CD-Fassungen sind nicht geprüft, das Setup meldet sie als unbekannt.

## Tests (05.12.2026, Entwicklungsrechner, Windows 11)

- `sacred_test game_check` (`tests/test_game_check.cpp`): SHA256 against the vectors of FIPS 180-2, empty folder (`PAK\texture.pak` is missing), folder with other files (unknown, also spelled in other case), real game folder (GOG 2.28). Passed.
- `setup_uninstall_self_delete` und `setup_uninstall_paths` (06.12.2026): Deinstallation einer nachgebauten Installation in eigenen Temp-Ordnern, ohne Apps-Eintrag und ohne Fenster. Eine Wartezeit von 3,5 s steht für die offene Meldung, ein Griff ohne Löschfreigabe für die laufende Exe; danach müssen Kopie und Ordner verschwinden. Gegenprobe: mit dem alten sofortigen Start des `cmd` und ohne eigenen Arbeitsordner wird der Test jeweils rot. Dazu: von außen gestartet löscht das Setup direkt, bei laufendem Launcher wird nichts vorgemerkt.
- Still installiert mit `/S /game .local/game` (Exit 0): Ordner mit `re-sacredgold.exe` und Setup-Kopie, Apps-Eintrag mit `SacredDir`, Startmenü-Verknüpfung mit `-data "<ordner>"` und Icon aus `Sacred.exe`. Die installierte Engine startet über diese Argumente, lädt `texture.pak` und speichert ein Bild. Danach `/S /uninstall` (Exit 0): Ordner, Apps-Eintrag und Startmenü-Ordner weg.
- Mit Launcher erneut (05.12.2026, `docs/launcher.md`): still installiert (Exit 0), im Ordner `re-sacredgold.exe`, `re-sacredgold-launcher.exe` und Setup-Kopie; `re-sacredgold.lnk` zeigt auf den Launcher ohne Argumente, `re-sacredgold (direct).lnk` auf die Engine mit `-data`. Der installierte Launcher (Hintergrundmodus, Bild per `-shot`) findet den Spielordner über `SacredDir` und meldet GOG 2.28. `/S /uninstall` (Exit 0): Ordner, Startmenü-Ordner und Apps-Eintrag weg.
- `dumpbin /imports`: `sacred.exe` nur GDI32, USER32, KERNEL32; Setup SHELL32, ole32, USER32, ADVAPI32, KERNEL32. Beide mit Betriebssystem- und Subsystem-Version 5.01.
- Nicht geprüft: Fenster des Setups von Hand, Start auf dem XP-Testrechner (derzeit nicht verfügbar), echte GOG-Installation über die Registry.
