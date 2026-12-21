# So funktioniert der Koreanisch-Patch für Wii U

[English](en.md) · [한국어](ko.md) · [日本語](ja.md) · [简体中文](zh_cn.md) · [繁體中文](zh_tw.md) · [Français](fr.md) · **Deutsch** · [Italiano](it.md) · [Español](es.md) · [Português](pt.md) · [Nederlands](nl.md) · [Русский](ru.md)

Diese Seite erklärt, woher das Koreanisch kommt, warum der Download keine Dateien von Nintendo enthält, was der Installer auf dem System tut und wie GamePad auf Koreanisch und das SD-Schrift-Plugin funktionieren. Um den Patch zu installieren, musst du das nicht wissen. Dafür gibt es die [README](../readme/de.md).

## 1. Was geändert werden muss

Die Systemsoftware der Wii U besteht aus mehreren Titeln im internen Speicher des Systems (MLC). Die Texte, Bilder und Schriften sind Dateien darin:

| Was | Wo (Beispiele) | Dateiart |
|---|---|---|
| Systemschrift | Titel `0005001B10042400`, `content/CafeStd.ttf` | TrueType-Schrift |
| Texte der Systemeinstellungen, Nutzereinstellungen … | `content/Common/Message/AllMessage.szs` | MSBT-Dateien in einem SARC-Archiv, mit Yaz0 komprimiert |
| HOME-Menü, Fehlerbildschirme | `Hbm.pack`, `erreula.pack` | Archive mit Layouts und Texten |
| App-Namen | `meta/meta.xml` | XML |
| Miiverse, Nintendo eShop, Internet-Browser, Kontoeinstellungen | `.oma` | Archive des NWF-Frameworks, mit zlib-komprimierten Teilen |
| vorinstallierte Apps wie Mii-Maker oder Datenübertragung | `.msbt`, `.msbt.zlb`, `.sgarc` | MSBT, einzeln oder gepackt |
| elektronische Bedienungsanleitungen | `.bfma` | Archive mit zlib-komprimierten Seiten und JPEG-Bildern |
| Wii U Chat | `content/art/FE/<Sprache>.data` | eine eigene Stringtabelle (NLOC) |

Japanische, amerikanische und europäische Systeme haben für dieselbe App verschiedene Titel (die Title-ID unterscheidet sich in einer Ziffer: 0 Japan, 1 Amerika, 2 Europa), und die Dateien darin sind nicht genau gleich. Das veröffentlichte Paket umfasst 697 Dateien der drei Regionen.

## 2. Die koreanischen Texte

Die Übersetzung liegt als Text in `translations/`: für jede Meldung ihr Label in der japanischen Datei und der koreanische Satz. Steuer-Tags (Farben, Variablen wie ein Nutzername, Zeilenumbrüche) werden als `{group:kind:value}` geschrieben und müssen dort bleiben, wo das Original sie hat. Sätze, die es nur in der amerikanischen und europäischen Software gibt oder deren Tags dort anders angeordnet sind, werden aus dem Englischen übersetzt (`translations/regional/`).

Die Werkzeuge setzen diese Sätze wieder in die eigenen Dateien des Systems ein und ändern sonst nichts: In einer MSBT-Datei wird nur der Textblock neu aufgebaut, die anderen Blöcke bleiben Byte für Byte gleich. Vor einer Veröffentlichung laufen Prüfungen über alles:

- `tools/fitcheck.py` misst jeden Satz mit der Schrift und dem Textfeld seines Layouts (BFLYT) und meldet Text, der nicht hineinpassen würde.
- `tools/trcheck.py` prüft, ob Tags paarweise vorkommen, die Abstände, die Partikeln nach Variablen und die Begriffe des Glossars.
- `tools/manual.py` setzt die Seiten der Bedienungsanleitungen neu, und `tools/manual_overlap.py` sucht koreanische Zeilen, die jetzt ein Bild verdecken.

Begriffe und Stil folgen dem offiziellen koreanischen 3DS von Nintendo ([Stilrichtlinie](../style-guide-ko.md), auf Koreanisch).

## 3. Koreanische Schriftzeichen

Jede Wii U hat schon eine koreanische Schrift, `CafeKr.ttf`, aber die Systemsoftware zeichnet die meisten Texte mit der Standardschrift `CafeStd.ttf`, die kein Hangul hat. `tools/font_merge.py` erstellt eine neue `CafeStd.ttf`: das Original plus die Umrisse aller 11.172 Hangul-Silben (und der Kompatibilitäts-Jamo) aus `CafeKr.ttf`. Die Zeichen, die schon vorhanden waren, ändern sich nicht.

Im Paket ist diese Schrift nicht als Schrift gespeichert. Ihr Unterschied (siehe unten) nennt `CafeKr.ttf` als zweite Quelle, also werden die Hangul-Umrisse auf dem System aus der eigenen `CafeKr.ttf` des Systems kopiert.

## 4. Koreanische Bilder

Manche Texte sind Bilder: die Ladelogos von Miiverse, Nintendo eShop und Internet-Browser, der Startbildschirm der Datenübertragung, die Fernseher-Anleitungsbilder in den Systemeinstellungen und Nutzereinstellungen und Bilder in den Bedienungsanleitungen. Für jedes gibt es ein fertiges koreanisches Bild (einen „Master“). Das Repository enthält die Master nicht, weil sie über die Bilder von Nintendo gezeichnet sind. Es enthält den **XOR-Unterschied** zwischen jedem Master und der Originaltextur des Systems (`translations/images/diff/`). Nur mit demselben Original ergibt der Unterschied wieder den Master, und dessen SHA-1 wird geprüft.

`tools/texture.py` kodiert den Master dann wie das Original: gleiche Größe, gleiches GX2-Format, gleiches Tiling und Swizzling. Blöcke von 4×4 Pixeln, die sich nicht geändert haben, behalten die Original-Bytes. Ein Master kommt in jede Region und jeden Sprachplatz desselben Archivs.

## 5. Ein Paket aus Unterschieden

Der Patch wird einmal vom Maintainer aus den Originaldateien der drei Regionen gebaut: `tools/build_release.py` erstellt die koreanischen Dateien, und `tools/kpkg.py build` vergleicht jede mit ihrem Original und schreibt nur den **Unterschied**. Das Format ist in [package-format.md](../package-format.md) (auf Koreanisch) genau beschrieben. Kurz gesagt:

- `manifest.txt` listet jede Datei auf: ihren Pfad, den SHA-1 des Originals, wie die Datei gepackt ist, den SHA-1 des Ergebnisses und den Namen ihres Unterschieds.
- Ein Unterschied (`.kdf`) ist eine Liste aus drei Operationen, die das Ergebnis von vorne aufbauen: **COPY** ein Stück einer Quelle, **ADD** neue Bytes, **FILL** mit einem Byte. Quelle 0 ist die Originaldatei des Systems. Weitere Quellen (`ref`) sind andere Dateien des Systems, etwa `CafeKr.ttf` für die Schrift.

### Unterschiede zwischen entpackten Dateien

Viele Dateien sind komprimiert. Ein paar geänderte Sätze ändern fast jedes komprimierte Byte, deshalb wäre ein Unterschied zwischen den komprimierten Dateien so groß wie die Datei und würde die Bytes von Nintendo enthalten. Darum werden die Unterschiede zwischen den **entpackten** Inhalten gebildet: Yaz0 (`.szs`) wird zu seinem SARC-Archiv entpackt, zlib zu seinem Inhalt. Das System entpackt sein Original auf dieselbe Weise, wendet den Unterschied an, prüft den SHA-1 des Ergebnisses und packt es wieder.

Manche Dateien haben komprimierte Teile **im Inneren**: die zlib-Seiten einer Bedienungsanleitung, die Yaz0-Layouts in einer `.pack`, den zlib-Rumpf einer NWF-`.oma`. Für sie gibt es eine zweite Art von Unterschied, **KDF2**:

- *Abgeleitete Quellen* sind Teile des Originals, die auf dem System entpackt werden und die COPY dann benutzen kann. So werden die Teile von Nintendo, die sich nicht geändert haben, vom System genommen, nicht aus dem Paket.
- In einer *GROUP* bauen die Operationen einen entpackten Teil auf, und das System komprimiert ihn wieder (zlib, oder Yaz0 und LH mit den eigenen Kompressoren der Engine).

Das Ergebnis wird über die ganze Datei geprüft, komprimierte Teile eingeschlossen. Das funktioniert nur, wenn der Kompressor des Systems genau dieselben Bytes liefert wie der Build des Maintainers, deshalb erzeugen die Build-Werkzeuge diese Teile mit genau denselben Kompressoren. Sollte das zlib des Systems einmal andere Bytes liefern, würde der SHA-1 nicht passen und die Datei würde nicht installiert: sicher, aber nicht installiert.

Der Builder bricht ab, wenn ein ganzes Mitglied einer Nintendo-Datei (64 Bytes oder mehr) in ADD landen würde, und er warnt bei jedem längeren Stück Original-Bytes, das er dort findet. Das veröffentlichte Paket hat 424 Unterschiedsdateien (34 davon KDF2), insgesamt etwa 235 MB.

### Ein Paket für drei Regionen

Eine Datei einer anderen Region hat einen anderen Pfad, und ein Pfad, den es auf dem System nicht gibt, wird stillschweigend übersprungen. Derselbe Pfad mit anderem Inhalt (eine andere Systemversion) bekommt eine eigene **Variante**, die am SHA-1 des Originals erkannt wird. So dient ein Paket japanischen, amerikanischen und europäischen Systemen.

Eine Variante ist besonders. Manche Systeme haben noch die koreanische `CafeStd.ttf` eines Community-Patches von 2022. Für diese Schrift hat das Paket eine Variante, deren Ergebnis dieselbe Datei ist (ihr Unterschied ist ein einziges COPY): Der Installer lässt die Schrift, wie sie ist, und installiert alles andere. Auch die Wiederherstellung lässt sie unverändert.

## 6. Auf dem System: der Installer

Der Installer **Korean Patch** (`kopatch.wuhb`) ist eine Aroma-App. Er bindet den internen Speicher über MochaPayload (libmocha) ein, liest Region und Systemversion und sieht sich jede Datei des Pakets an:

| Zustand | Bedeutung | Was passiert |
|---|---|---|
| Original | der SHA-1 eines bekannten Originals | wird installiert |
| gepatcht | entpackt ist es das bekannte Ergebnis | wird übersprungen |
| alter Patch | das Ergebnis einer früheren Version des Patches | wird aktualisiert, mit der Sicherung als Original |
| unbekannt | nichts davon | wird nicht angerührt |
| fehlt | nicht auf diesem System | wird übersprungen |

### Alles oder nichts

Bevor die erste Datei geschrieben wird, wird alles nur lesend geprüft: der Zustand jeder Datei, die Unterschiedsdateien und ihr SHA-1, die Orte für die Sicherung, Reste eines abgebrochenen Laufs und der freie Platz auf der SD Card und im internen Speicher. Ist eine Datei nicht bereit, wird **nichts** installiert, und der Bildschirm sagt, warum. Die Systemschrift ist immer die erste Datei, also hat das System nie koreanische Texte ohne koreanische Schriftzeichen.

Das Schreiben beginnt erst, wenn **A** drei Sekunden lang gedrückt gehalten wurde. Währenddessen sind die HOME-Taste und das automatische Ausschalten gesperrt. (Keine App kann die POWER-Taste sperren.)

### Eine Datei

1. Das Original wird entpackt, der Unterschied angewendet und das Ergebnis mit seinem SHA-1 geprüft, alles im Arbeitsspeicher.
2. Das Ergebnis wird wieder gepackt, noch einmal entpackt und erneut geprüft.
3. Das Original wird nach `SD:/wiiu/kopatch/backup/<gleicher Pfad>` kopiert, zurückgelesen und geprüft. Eine schon vorhandene Sicherung wird nur benutzt, wenn sie genau dieses Original ist. Die Sicherung eines anderen wird nie überschrieben.
4. Die neue Datei wird neben die alte als `<Datei>.kptmp` geschrieben, zurückgelesen und geprüft. Sie bekommt Besitzer, Gruppe und Rechte des Originals.
5. Die alte Datei wird in `<Datei>.kpold` umbenannt, die neue in den richtigen Namen, und `<Datei>.kpold` wird gelöscht.

So ist zu jedem Zeitpunkt entweder das Original oder das fertige Ergebnis auf dem System. Fällt mittendrin der Strom aus, findet der Installer bei seinem nächsten Start die Dateien `.kptmp` und `.kpold` und repariert den Zustand:

| Gefunden | Bedeutung | Reparatur |
|---|---|---|
| Datei + `.kptmp` | die neue Datei wurde nicht fertig | `.kptmp` löschen |
| nur `.kpold` | zwischen den beiden Umbenennungen angehalten | `.kpold` wieder in den richtigen Namen umbenennen |
| Datei + `.kpold` | die neue Datei ist an ihrem Platz | `.kpold` löschen (ist die Datei defekt und `.kpold` eine bekannte Datei: `.kpold` zurücksetzen) |
| nur `.kptmp` | die Datei fehlt, nur die neue Kopie ist übrig | `.kptmp` benutzen, wenn es das Ergebnis ist, sonst die Sicherung kopieren |

Jeder Schritt wird in `SD:/wiiu/kopatch/log.txt` geschrieben.

### Wiederherstellen

**X: Restore from backup** (aus der Sicherung wiederherstellen) schreibt die Sicherungen auf dieselbe sichere Weise zurück, aber nur über Dateien, die dieses Paket als sein Ergebnis kennt. Eine Datei, die sich seitdem geändert hat (zum Beispiel durch eine Systemaktualisierung), wird nicht mit einer alten Sicherung überschrieben. Die Sicherungen werden nicht gelöscht.

Ist das SD-Schrift-Plugin `kopatch-font.wps` installiert, bietet die Wiederherstellung auch an, es abzuschalten: Nach einer Wiederherstellung ohne Fehler benennt sie die Datei in `kopatch-font.wps.off` um. Aroma lädt nur `.wps`-Dateien, und nur beim Start des Systems. Eine spätere Installation bietet an, es wieder einzuschalten. Diese beiden Namen sind die einzigen Dateien auf der SD Card, die der Installer umbenennt.

### Warum der Strom getrennt werden muss

Das System lädt seine Systemschriften beim Start in den Arbeitsspeicher, und die Apps nehmen sie von dort. Eine neue `CafeStd.ttf` wird daher erst nach einem Neustart benutzt. Auf dem getesteten System erschien sie erst, nachdem das Netzkabel herausgezogen worden war, deshalb verlangt die Anleitung das. Der Installer vergleicht den SHA-1 der Schrift im Arbeitsspeicher mit der Datei und zeigt, ob die neue Schrift benutzt wird.

## 7. Ohne Änderungen am System: kopatch-font

Das Aroma-Plugin `kopatch-font.wps` arbeitet nur im Arbeitsspeicher:

- **Schrift.** Apps bekommen die Standardschrift mit `OSGetSharedData`. Das Plugin antwortet stattdessen mit einer Kopie von `SD:/wiiu/kopatch/CafeStd.ttf`, wenn diese Datei eine vollständige Schrift von 100 KB bis 16 MB ist und nicht genau die Schrift, die das System schon hat.
- **Chinesische Schriftzeichen.** Eine Schrift mit chinesischen Schriftzeichen (`CafeStd-cn.ttf`) wird nur der Systemsoftware gegeben (Title-IDs `00050010…` und `00050030…`), nie Spielen: Mit ihr verlor ein Spiel die Leerzeichen zwischen englischen Wörtern. Standardmäßig wird sie nur benutzt, wenn in unserer separaten mehrsprachigen Tastatur die chinesische Eingabe eingeschaltet ist.
- **Namen.** Wenn das Wii U-Menü, das Tagesprotokoll oder eine andere App `meta.xml` oder die Symboldatenbank des Menüs liest, ersetzen die Namen in `SD:/wiiu/kopatch/names.txt` die Namen der System-Apps.

Ohne das Plugin ist alles wie vorher. Die Schriftdatei ist nicht im Download: Jeder erstellt sie mit `tools/font_merge.py` aus den Schriften seines eigenen Systems.

## 8. GamePad auf Koreanisch

Das GamePad zeichnet manche Bildschirme selbst, ohne das System: die TV-Fernbedienung, den Schnellstart und einige Anleitungen, etwa die zum Empfang von Mitteilungen. Ihre Bilder sind im GamePad gespeichert, ein Satz für seine Sprache. Das System hat eine Kopie des Satzes jeder Sprache, `lang_NN.bin` (Titel `0005001010044000`, `…4100`, `…4200`), und schickt sie an das GamePad, wenn sich die Sprache ändert.

GamePad auf Koreanisch geht denselben Weg:

1. Es liest die `lang_NN.bin` des Systems für die Sprache des GamePad und wendet den Patch `ko_NN.kpd` von der SD Card an. Der Patch ist ein XOR-Unterschied (Format KOGP 1). Ohne die Datei des Systems ist er überhaupt kein Bild.
2. Original und Ergebnis müssen den SHA-256 haben, den die App kennt (13 Sprachen, Version der Sprachdaten 0x1702). Die Datei wird auch im Inneren geprüft: ihr Header, ein CRC32 für jeden Block, ihre Tabelle und ihre Bilder. **Im Zweifel bricht es ab, ohne zu schreiben.**
3. Das GamePad muss dieselbe Version melden, einen Akkustand von mindestens 4 und ein eingestecktes Ladegerät. Der Nutzer bestätigt, indem er das Ladegerät herauszieht und wieder einsteckt und dann drei Tasten drückt, die der Fernseher zeigt, weil der GamePad-Bildschirm beim Empfangen dunkel wird.
4. Die eigene Funktion des Systems für einen Sprachwechsel sendet die Datei (etwa drei Minuten). Bei einem Fehler, einer Trennung oder einer Zeitüberschreitung bricht die App ab und versucht es nicht von selbst erneut.
5. Kurz bevor die neuen Daten eingeschaltet werden, wird das GamePad noch einmal ausgelesen. Nach dem Umschalten prüft die App, dass das GamePad jetzt seine andere Speicherbank benutzt.

Ein Detail: Sind die ersten vier Bytes der Datei (Sprache, Version und ein letztes Byte) dieselben wie die des GamePad, sendet das System nichts. Deshalb ändert die App nur dieses letzte Byte, auf die Nummer des Vorgangs. Das System liest es weder als Sprache noch als Version.

**원본으로 되돌리기** (zurück zum Original) sendet die originale `lang_NN.bin` des Systems auf dieselbe Weise. Die Firmware des GamePad wird nie angerührt. Wenn aber beim Schreiben der Sprachdaten der Strom oder die Verbindung verloren geht, können die Bildschirme des GamePad defekt bleiben, und es gibt möglicherweise keinen offiziellen Weg, sie zu reparieren. Die App wurde nur mit einem GamePad getestet.

## 9. Was nicht geändert wird

Sprache und Region des Systems, Nutzer, Mii- und Speicherdaten, Spiele, vWii, die koreanische Schrift `CafeKr.ttf` und die Firmware des GamePad. Was geändert wird und wie man es rückgängig macht, steht in der [README](../readme/de.md#was-geändert-wird).

## Wo es im Quellcode steht

| Thema | Datei |
|---|---|
| Texte in MSBT, SARC, Packs | `tools/msbt.py`, `tools/container.py`, `tools/build_pack.py`, `tools/apps.py` |
| Text, der nicht passt, weitere Prüfungen | `tools/fitcheck.py`, `tools/trcheck.py`, `tools/lint.py` |
| Schrift | `tools/font_merge.py` |
| Bilder | `tools/build_images.py`, `tools/texture.py`, `tools/masters.py` |
| Bedienungsanleitungen | `tools/manual.py` |
| Paket-Builder | `tools/kpkg.py`, `tools/kpkg_diff.py`, `tools/kpkg_wrap.py` |
| Anwenden, Prüfen, Sichern, Wiederherstellen, Reparieren | `engine/src/install.c`, `engine/src/diff.c`, `engine/src/wrap.c` |
| Bildschirme des Installers und Aufrufe des Systems | `homebrew/src/ui.c`, `homebrew/src/platform_wiiu.c` |
| GamePad auf Koreanisch | `homebrew/gamepad-write/core/langcore.c`, `homebrew/gamepad-write/source/pad.c` |
| SD-Schrift-Plugin | `sdfont/src/main.cpp` |
