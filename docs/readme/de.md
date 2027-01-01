[English](../../README.md) · [한국어](ko.md) · [日本語](ja.md) · [简体中文](zh_cn.md) · [繁體中文](zh_tw.md) · [Français](fr.md) · **Deutsch** · [Italiano](it.md) · [Español](es.md) · [Português](pt.md) · [Nederlands](nl.md) · [Русский](ru.md)

# Koreanisch-Patch für Wii U

Die Wii U wurde nie in Korea verkauft, deshalb hat ihre Systemsoftware kein Koreanisch. Dieser Patch zeigt die Systemsoftware japanischer, amerikanischer und europäischer Systeme auf Koreanisch an: das Wii U-Menü, die Systemeinstellungen, die Nutzereinstellungen, die Altersbeschränkungen, die Freundesliste, Miiverse, Nintendo eShop, das HOME-Menü und mehr. Er kann auch koreanische Bilder auf den Bildschirm des Wii U GamePad bringen.

> [!CAUTION]
> **Koreanisch auf dem GamePad-Bildschirm ist mit einem Risiko verbunden.** Es werden die Sprachbilder des GamePad geschrieben, nicht seine Firmware. Wenn aber beim Schreiben der Strom oder die Verbindung verloren geht, kann der Bildschirm des GamePad defekt bleiben, und es gibt möglicherweise keinen offiziellen Weg, ihn zu reparieren. Die App behält die Originalbilder des Systems und kann sie jederzeit zurückschreiben. Auf einem echten System wurde sie **nur mit einem GamePad** getestet. Benutzung auf eigene Gefahr. Siehe [GamePad auf Koreanisch](#gamepad-auf-koreanisch).
>
> **Geht es schief, ist die einzige bekannte Reparatur Hardwarearbeit:** das GamePad öffnen, an seinen Flash-Chip (Micron 25Q256A) löten oder ihn auslöten und den Flash mit einem SPI-Programmer neu beschreiben. Verwende es nur, wenn du das in Kauf nimmst. Quellen: [WiiUBrew: GamePad](https://wiiubrew.org/wiki/GamePad) · [GBAtemp: Gamepad repair guide / tools](https://gbatemp.net/threads/idea-gamepad-repair-guide-tools.665684/) · [Kuribo64: WiiU gamepad haxing](https://kuribo64.net/board/thread.php?pid=79544) · [NESdev: Hacking the Wii U Gamepad](https://forums.nesdev.org/viewtopic.php?t=25464)

> [!IMPORTANT]
> **Auf einem echten System getestet: nur eine japanische Wii U** (System 5.5.5 J, Aroma-Build vom 2026-07-04, ein GamePad). Amerikanische und europäische Systeme wurden **nur am PC** geprüft (Cemu 2.6 sowie Installieren und Wiederherstellen des Patches an Kopien der Originaldateien). **Sie wurden nicht auf einem echten System getestet.** Siehe [Was getestet wurde](#was-getestet-wurde).

## Bilder

Auf einer echten japanischen Wii U, aufgenommen mit einer Capture-Karte:

| Wii U-Menü | HOME-Menü |
|---|---|
| ![Wii U-Menü](../images/real-wiiu-menu.png) | ![HOME-Menü](../images/real-home-menu.png) |
| **Systemeinstellungen** | **Nutzereinstellungen** |
| ![Systemeinstellungen](../images/real-system-settings.png) | ![Nutzereinstellungen](../images/real-user-settings.png) |
| **Tagesprotokoll** | **Tagesprotokoll, ein Tag** |
| ![Tagesprotokoll](../images/real-daily-log-month.png) | ![Tagesprotokoll, ein Tag](../images/real-daily-log-day.png) |
| **Freundesliste** | **Download-Verwaltung** |
| ![Freundesliste](../images/real-friend-list.png) | ![Download-Verwaltung](../images/real-download-management.png) |
| **Miiverse** (auf einem Ersatzserver) | |
| ![Miiverse](../images/real-miiverse.png) | |

Die Nintendo Network ID ist auf zwei Bildern unkenntlich gemacht. Namen von Spielen und Communitys bleiben, wie sie sind.

Fotos des echten GamePad mit **GamePad auf Koreanisch**:

| TV-Fernbedienung | Schnellstart, mit dem Namen eines Spiels |
|---|---|
| ![TV-Fernbedienung](../images/gamepad-tv-remote.jpg) | ![Schnellstart, mit dem Namen eines Spiels](../images/gamepad-quick-start-name.jpg) |
| **Schnellstart-Einstellungen** | **Schnellstart-Anleitung (1)** |
| ![Schnellstart-Einstellungen](../images/gamepad-quick-start-settings.jpg) | ![Schnellstart-Anleitung (1)](../images/gamepad-quick-start-guide-1.jpg) |
| **Schnellstart-Anleitung (2)** | **Anleitung zum Empfang von Mitteilungen** |
| ![Schnellstart-Anleitung (2)](../images/gamepad-quick-start-guide-2.jpg) | ![Anleitung zum Empfang von Mitteilungen](../images/gamepad-notifications-guide.jpg) |

Amerikanische und europäische Systemsoftware im **Emulator Cemu** (kein echtes System):

| | Amerikanisch | Europäisch |
|---|---|---|
| Systemeinstellungen (GamePad-Bildschirm) | ![Amerikanische Systemeinstellungen](../images/emu-settings-usa.png) | ![Europäische Systemeinstellungen](../images/emu-settings-eur.png) |
| Altersbeschränkungen | ![Amerikanische Altersbeschränkungen](../images/emu-parental-controls-usa.png) | ![Europäische Altersbeschränkungen](../images/emu-parental-controls-eur.png) |
| Gesundheits- und Sicherheitsinformationen | ![Amerikanische Gesundheits- und Sicherheitsinformationen](../images/emu-health-and-safety-usa.png) | ![Europäische Gesundheits- und Sicherheitsinformationen](../images/emu-health-and-safety-eur.png) |

Die Bildschirme des Installers **Korean Patch**. Die beiden Startbildschirme wurden auf derselben japanischen Wii U nach der Installation des Patches aufgenommen (283 Dateien bei einer japanischen Konsole). Die anderen sind keine Fotos: Sie wurden am PC mit dem eigenen Zeichencode des Installers (`homebrew/src/gfx.cpp`, mit dem Testprogramm in `homebrew/host_stub/`) und den Schriften eines Systems gezeichnet, mit einer kurzen Beispielliste von 11 Dateien (das echte Paket hat 697):

| Startbildschirm | Startbildschirm, auf Englisch (Taste −) |
|---|---|
| ![Startbildschirm](../images/real-installer-main-ko.png) | ![Startbildschirm, auf Englisch](../images/real-installer-main-en.png) |
| **A gedrückt halten zum Starten** | **A gedrückt halten zum Starten, auf Englisch** |
| ![A gedrückt halten zum Starten](../images/installer-confirm-ko.png) | ![A gedrückt halten zum Starten, auf Englisch](../images/installer-confirm-en.png) |
| **Beim Schreiben** | **Wiederherstellen, mit dem SD-Schrift-Plugin** |
| ![Beim Schreiben](../images/installer-progress-ko.png) | ![Wiederherstellen, mit dem SD-Schrift-Plugin](../images/installer-restore-ko.png) |
| **Fertig** | **Fertig, auf Englisch** |
| ![Fertig](../images/installer-report-ko.png) | ![Fertig, auf Englisch](../images/installer-report-en.png) |

> [!WARNING]
> **Dieser Patch ersetzt Systemdateien der Wii U**: die Systemschrift und die Textdateien der System-Apps. Ist eine Datei fehlerhaft, startet das Wii U-Menü möglicherweise nicht mehr. Mach vor der Installation eine Sicherung des Systems (NAND und, wenn möglich, MLC) und bereite einen Weg zur Reparatur vor, der auch ohne das Wii U-Menü funktioniert, zum Beispiel [UDPIH](https://github.com/GaryOderNichts/udpih) mit [recovery_menu](https://github.com/GaryOderNichts/recovery_menu).

> [!NOTE]
> **Dieses Repository enthält keine Dateien von Nintendo.** Es enthält die koreanischen Texte, die Unterschiede der koreanischen Bilder zu den eigenen Bildern des Systems und die Werkzeuge. Der Download enthält die Programme und die Unterschiede zwischen den Originaldateien des Systems und den koreanischen Dateien. Die koreanischen Dateien werden auf deinem System aus dessen eigenen Dateien erstellt.

## Funktionen

- **Koreanische Systemsoftware**: Wii U-Menü, Systemeinstellungen, Altersbeschränkungen, Nutzereinstellungen, Tagesprotokoll, Mitteilungen, Freundesliste, HOME-Menü, Fehlerbildschirme und App-Namen sowie die vorinstallierten Apps Mii-Maker, Datenübertragung, Systemaktualisierung, Download-Verwaltung, Internet-Browser, Nintendo eShop, Miiverse, Kontoeinstellungen und Wii U Chat
- **Eine neue Übersetzung.** Sie folgt den Begriffen und dem Stil des offiziellen koreanischen 3DS von Nintendo, als hätte Nintendo die Wii U in Korea veröffentlicht. Übersetzungen oder Schriften aus koreanischen Patches anderer Leute wurden nicht verwendet
- **Koreanische Schriftzeichen**: Alle 11.172 Hangul-Silben aus der koreanischen Schrift, die auf jeder Wii U schon vorhanden ist (`CafeKr.ttf`), werden der Standard-Systemschrift (`CafeStd.ttf`) hinzugefügt. So werden auch auf Koreanisch eingegebene Namen und Spitznamen angezeigt
- **Koreanisch in Bildern**: die Ladelogos von Miiverse, Nintendo eShop und Internet-Browser, der Startbildschirm der Datenübertragung und die Fernseher-Anleitungsbilder der Systemeinstellungen und Nutzereinstellungen
- **Japanische, amerikanische und europäische Systeme**. Koreanisch wird angezeigt, egal auf welche Sprache das System eingestellt ist
- **Zwei Wege**: mit der Installations-App auf dem System installieren, oder die koreanische Schrift und die App-Namen mit dem Plugin `kopatch-font` von der SD Card laden (auf das System wird nichts geschrieben)
- **GamePad auf Koreanisch** (optional): koreanische Bilder auf dem GamePad-Bildschirm, und mit einer Taste wieder die Originalbilder
- Die Nutzungsbedingungen bleiben in der Originalsprache (eine Übersetzung hat keine rechtliche Wirkung). Ihre Titel, Schaltflächen und die Menüs, die sie öffnen, sind auf Koreanisch

## Installation in Kürze

1. Du brauchst eine japanische, amerikanische oder europäische Wii U mit [Aroma](https://wiiu.hacks.guide/aroma/getting-started) und eine SD Card im Format FAT32 mit etwa 1 GB freiem Platz.
2. Mach eine Sicherung des Systems und bereite einen Weg zur Reparatur vor (siehe oben).
3. Lade die Zip-Datei unter **Releases** herunter und kopiere den Ordner `wiiu` ins Hauptverzeichnis der SD Card. Er enthält:
   - `wiiu/apps/kopatch.wuhb`: den Installer **Korean Patch**. Er enthält auch **GamePad auf Koreanisch**
   - `wiiu/apps/kopatch-backup.wuhb`: **Korean Patch Backup**, das die Systemdateien, die der Patch ersetzt, nach `wiiu/kopatch/console-backup-N` auf der SD Card kopiert. Es liest das System nur aus
   - `wiiu/apps/kopatch-gamepad.wuhb`: **GamePad Check**, das nur liest (siehe unten)
   - `wiiu/kopatch/`: das Paket (`manifest.txt` und `diffs/`) für alle drei Regionen, `backup-list.txt` für Korean Patch Backup und `gamepad/ko_00.kpd` … `ko_12.kpd` für GamePad auf Koreanisch
4. Starte die Wii U mit Aroma. Wenn du willst, starte zuerst **Korean Patch Backup** und bewahre dessen Ordner auf deinem PC auf.
5. Öffne **Korean Patch** im Wii U-Menü.
6. Prüfe die Liste, drücke **A** und halte **A** drei Sekunden lang gedrückt, um zu starten. Schalte das System nicht aus und nimm die SD Card nicht heraus, bis es fertig ist.
7. Wenn alles ohne Probleme fertig ist, drücke **B**, um zum Wii U-Menü zurückzukehren. Schalte das System mit der POWER-Taste aus, ziehe den Netzstecker, warte 10 Sekunden, stecke ihn wieder ein und schalte das System ein. Auf dem getesteten System erschien die neue Schrift erst, nachdem das Netzteil vom Strom getrennt worden war. Lass diesen Schritt also nicht aus.

Der Installer prüft jede Datei, bevor er sie ändert. Ist eine Datei nicht das erwartete Original (andere Region, andere Systemversion, anderer Patch), installiert er nichts und sagt dir, warum. Der Installer bewahrt eine Sicherung der Originale in `wiiu/kopatch/backup/` auf; **X: Restore from backup** (aus der Sicherung wiederherstellen) stellt sie wieder her. Lösche diesen Ordner nicht. Liegt das Plugin `kopatch-font.wps` auf der SD Card, bietet die Wiederherstellung auch an, es abzuschalten (**Y**, standardmäßig ja): Es wird in `kopatch-font.wps.off` umbenannt, was nach einem Neustart wirkt. Eine spätere Installation bietet an, es wieder einzuschalten. Die Bildschirme des Installers sind auf Koreanisch; die Taste − schaltet sie auf Englisch um. Von einem anderen Patch geänderte Dateien werden nach `wiiu/kopatch/backup-other/` kopiert. Drückst du auf dem Installationsbildschirm **X**, lädt der Installer die Originale vom Nintendo-Server, setzt sie zurück und installiert. Beim Wiederherstellen geschieht dasselbe für Dateien ohne Sicherung (Internet nötig; noch nicht auf echter Konsole getestet).

### Ohne Änderungen am System: SD-Schrift-Plugin

Die Zip-Datei enthält auch den Ordner `optional-sd-font-plugin`. Das Aroma-Plugin `kopatch-font.wps` (gehört nach `wiiu/environments/aroma/plugins/`) gibt Apps statt der Schrift des Systems die Schrift `wiiu/kopatch/CafeStd.ttf` von der SD Card und ersetzt die Namen der System-Apps durch die Namen in `wiiu/kopatch/names.txt`. Es schreibt nichts auf das System. Ohne das Plugin ist alles wie vorher.

- **Die Schriftdatei ist nicht im Download.** Erstelle sie am PC aus den Schriften deines eigenen Systems: Kopiere `CafeStd.ttf` und `CafeKr.ttf` aus `storage_mlc/sys/title/0005001b/10042400/content/` deines Systems (zum Beispiel per FTP), führe dann `python tools/font_merge.py --std CafeStd.ttf --kr CafeKr.ttf --out CafeStd-ko.ttf` aus (Python 3.11 und `pip install fonttools`) und kopiere das Ergebnis als `wiiu/kopatch/CafeStd.ttf` auf die SD Card.
- Ist diese Datei genau die Schrift, die das System schon hat (zum Beispiel nach der Installation des Patches), ersetzt das Plugin nichts.
- **Chinesische Schriftzeichen** (für Text, der mit einer chinesischen Tastatur eingegeben wurde, etwa Ordnernamen): Erstelle `wiiu/kopatch/CafeStd-cn.ttf` auf dieselbe Weise und füge `--cn CafeCn.ttf` (aus demselben Ordner) hinzu. Die Plugin-Einstellung **Chinese characters** legt fest, wann sie verwendet wird: *with the Chinese keyboard* (Standard: nur wenn ein separates mehrsprachiges Tastatur-Plugin die chinesische Eingabe in `wiiu/ukbd_settings.txt` eingeschaltet hat), *off* oder *on*. Die Änderung gilt ab dem nächsten Start des Systems. Diese Schrift wird nur der Systemsoftware gegeben, nie Spielen: Mit ihr verlor ein Spiel (Wii Sports Club) die Leerzeichen zwischen englischen Wörtern.

## GamePad auf Koreanisch

> [!WARNING]
> - Es werden die **Sprachbilder** des GamePad geschrieben. Die Firmware des GamePad wird nicht angerührt.
> - Wenn beim Schreiben der Strom oder die Verbindung zum GamePad verloren geht, kann der Bildschirm des GamePad defekt bleiben. **Es gibt möglicherweise keinen offiziellen Weg, ihn zu reparieren.**
> - Die koreanische Datei wird auf dem System aus dessen eigener Bilddatei erstellt, und beide werden mit bekannten Werten verglichen, bevor etwas gesendet wird. **원본으로 되돌리기** (zurück zum Original) schreibt jederzeit wieder die Originalbilder des Systems.
> - Auf einem echten System wurde es **nur mit einem GamePad** getestet.
> - Benutzung auf eigene Gefahr.

1. Wenn du willst, starte zuerst **GamePad Check** (`kopatch-gamepad.wuhb`). Die App liest nur und speichert, was das GamePad meldet, sowie die Kopien der GamePad-Daten im System in einem neuen Ordner `wiiu/kopatch/gamepad-backup-N` auf der SD Card.
2. Stelle sicher, dass `wiiu/kopatch/gamepad/` auf der SD Card die Datei für die Sprache deines GamePad enthält (`ko_NN.kpd`; die Zip-Datei enthält alle 13).
3. Öffne **Korean Patch** und drücke **+** (**+: 게임패드 한국어**, GamePad auf Koreanisch). Die Taste ist da, wenn der Installer Koreanisch anzeigen kann, also nach der Installation des Patches oder mit dem SD-Schrift-Plugin.
4. Wähle **한국어로 바꾸기** (auf Koreanisch umstellen). Die App prüft das Ladegerät (herausziehen, A drücken, wieder einstecken) und dann den Fernseher: Der GamePad-Bildschirm schaltet sich beim Schreiben aus, deshalb werden die Schritte auf dem Fernseher gezeigt. Drücke die drei Tasten, die der Fernseher zeigt. Dann beginnt das Schreiben.
5. Das Schreiben dauert etwa drei Minuten. Halte das GamePad nahe am System, lass das Ladegerät eingesteckt und schalte nichts aus.
6. **원본으로 되돌리기** (zurück zum Original) schreibt auf dieselbe Weise wieder die Originalbilder des Systems.

Es werden nur GamePads angenommen, deren Sprachdaten die Version haben, die die App kennt (0x1702). Wenn die Sprache des Systems geändert wird, bekommt das GamePad wieder die Originalbilder des Systems. Führe es dann noch einmal aus. Ist ein Ergebnis nicht sicher, starte das System neu und öffne die App wieder: Sie zeigt, welche Bilder das GamePad gerade hat. Alles wird in `wiiu/kopatch/gamepad/log.txt` geschrieben.

## Was geändert wird

| Ort | Inhalt | Rückgängig machen |
|---|---|---|
| Systemspeicher (MLC), mit dem Installer | die Systemschrift `CafeStd.ttf`, Textdateien, App-Namen (`meta.xml`), Bedienungsanleitungen und einige Bilddateien der System-Apps. Die genaue Liste steht in `manifest.txt` | **X: Restore from backup** (aus der Sicherung wiederherstellen) im Installer, oder die Dateien aus `wiiu/kopatch/backup/` zurückkopieren |
| SD Card, `wiiu/kopatch/` | das Paket, die Sicherung der Originale, `log.txt` | **nach** der Wiederherstellung löschen |
| SD Card, `wiiu/environments/aroma/plugins/` (nur mit dem Plugin) | `kopatch-font.wps` | die Datei löschen oder mit **X: Restore from backup** abschalten (benennt sie in `kopatch-font.wps.off` um) |
| GamePad (nur mit GamePad auf Koreanisch) | seine Sprachbilder | **원본으로 되돌리기** (zurück zum Original) |

Nicht geändert werden: Sprache und Region des Systems, Nutzer, Mii- und Speicherdaten, Spiele, vWii (Wii-Modus), die koreanische Schrift `CafeKr.ttf` und die Firmware des GamePad.

Ist `CafeStd.ttf` die koreanische Schriftart eines älteren Community-Patches von 2022, lässt das Installationsprogramm diese Schriftart unverändert und installiert den Rest; auch beim Wiederherstellen bleibt sie unverändert.

Bleibt das System mitten im Installer stehen, ist in den meisten Fällen trotzdem eine vollständige Datei auf dem System, und der Installer räumt bei seinem nächsten Start auf. Startet das Wii U-Menü nicht, benutze dein Reparaturwerkzeug und die Sicherung auf der SD Card. [docs/INSTALL.md](../INSTALL.md) (auf Koreanisch) erklärt die Risiken, die wichtigsten Dateien und die Reparatur im Detail.

## Was getestet wurde

> [!IMPORTANT]
> Der Installer der v1.1 wurde noch nicht auf einer echten Konsole gestartet. Die Ergebnisse auf echter Konsole unten stammen von v1.0.

| System | Systemversion | Homebrew | Was getestet wurde |
|---|---|---|---|
| Wii U, Japan, mit einem GamePad | 5.5.5 J | Aroma, Build vom 2026-07-04 | auf dem echten System: der Installer (alle Dateien des Patches, in mehreren Schritten installiert), Korean Patch Backup, GamePad Check, GamePad auf Koreanisch (auf Koreanisch umstellen und zurück zum Original) und das SD-Schrift-Plugin (Wii U-Menü sowie Wii Sports Club mit der Standardeinstellung) |
| Cemu 2.6 am PC, amerikanische und europäische Systemdateien | die neuesten vom Update-Server von Nintendo | keine | die koreanischen Bildschirme der Systemsoftware; Installieren und Wiederherstellen des Pakets an Kopien der Originaldateien (die wiederhergestellten Dateien waren mit den Originalen identisch) |

Der Download wurde nach diesen Tests erstellt, mit denselben Werkzeugen und Übersetzungen und einigen späteren Korrekturen der Übersetzung. Als Ganzes wurde er nur am PC geprüft.

**Alles andere wurde nicht auf einem echten System getestet.** Dazu gehören:

- amerikanische und europäische Systeme. Sie wurden nur am PC geprüft
- andere GamePads als das getestete
- andere Systemversionen und andere Versionen von Aroma

Das Wii U-Menü selbst startet in Cemu nicht (Fehler 157-9999), deshalb wurde es nur auf dem echten japanischen System geprüft.

Wenn du es auf einem anderen System ausprobierst, eröffne bitte ein Issue und berichte, wie es gelaufen ist.

## Keine Dateien von Nintendo

Weder dieses Repository noch der Download enthält Programme, Schriften oder vollständige Dateien von Nintendo. Der Patch enthält die koreanischen Texte und die Unterschiede zu den eigenen Dateien des Systems, und sie sind nur zusammen mit diesen Dateien nützlich. Jede Originaldatei wird vor der Verwendung geprüft, jedes Ergebnis danach. Bitte gib die auf deinem System erstellten Dateien, deine Sicherungen und die GamePad-Daten (`eeprom.bin` gehört zu deinem GamePad) nicht weiter und hänge sie nicht an Issues an.

## Wie es funktioniert

Wie der Patch aus den eigenen Dateien deines Systems entsteht, wie der Installer Systemdateien sicher ersetzt und wie GamePad auf Koreanisch und das SD-Schrift-Plugin funktionieren.

**[Funktionsweise lesen](../how-it-works/de.md)**

## Für Entwickler

| Ordner | Inhalt |
|---|---|
| `translations/` | die koreanischen Texte (japanisches Label → Koreanisch), das Glossar, die Rezepte und Unterschiede für Bilder |
| `tools/` | den Patch aus deinen eigenen Originaldateien erstellen, die Prüfungen (Überlauf, Tags, Stil), das Erstellen des Pakets, das Erstellen der Schrift |
| `engine/` | die Engine des Installers in C: Unterschiede, Prüfungen, Sicherung und Wiederherstellung |
| `homebrew/` | der Installer mit GamePad auf Koreanisch, Korean Patch Backup und GamePad Check (Aroma, `.wuhb`) |
| `sdfont/` | das SD-Schrift-Plugin `kopatch-font` (Aroma, `.wps`) |
| `tests/` | Tests, die am PC laufen |

Wie man baut: [docs/DEVELOPMENT.md](../DEVELOPMENT.md) und [docs/BUILD-PACKAGE.md](../BUILD-PACKAGE.md) (auf Koreanisch). Das Werkzeug, mit dem die koreanischen GamePad-Bilder erstellt wurden, ist nicht in diesem Repository; die Dateien `ko_NN.kpd` sind im Download.

## Credits

- Der Code und die Dokumentation in diesem Repository wurden mit Claude (Anthropic) unter Verwendung von Claude Code geschrieben. Siehe [CREDITS.md](../../CREDITS.md).
- Begriffe und Stil folgen dem offiziellen koreanischen 3DS von Nintendo.
- Die Handschrift in einem Bild (dem Wii U Chat-Foto in den Nutzereinstellungen) verwendet Nanum Pen Script (NAVER, SIL Open Font License 1.1). Die Schrift selbst ist nicht enthalten.

## Lizenz

[MIT License](../../LICENSE). Die Programme im Download enthalten auch Bibliotheken mit eigenen Lizenzen: siehe [THIRD_PARTY.md](../../THIRD_PARTY.md).

Dies ist ein inoffizielles Fanprojekt von hamsterb0t. Es wird nicht von Nintendo hergestellt oder unterstützt. Wii U, Wii U GamePad, Miiverse und Nintendo eShop sind Marken von Nintendo. Benutzung auf eigene Gefahr; mach eine Sicherung.
