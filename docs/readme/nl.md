[English](../../README.md) · [한국어](ko.md) · [日本語](ja.md) · [简体中文](zh_cn.md) · [繁體中文](zh_tw.md) · [Français](fr.md) · [Deutsch](de.md) · [Italiano](it.md) · [Español](es.md) · [Português](pt.md) · **Nederlands** · [Русский](ru.md)

# Koreaanse patch voor Wii U

De Wii U is nooit in Korea verkocht, dus de systeemsoftware heeft geen Koreaans. Deze patch toont de systeemsoftware van Japanse, Amerikaanse en Europese systemen in het Koreaans: het Wii U-menu, de Systeeminstellingen, de Gebruikersinstellingen, het Ouderlijk toezicht, de Vriendenlijst, Miiverse, Nintendo eShop, het HOME-menu en meer. Hij kan ook Koreaanse afbeeldingen op het scherm van de Wii U GamePad zetten.

> [!CAUTION]
> **Koreaans op het scherm van de GamePad brengt een risico met zich mee.** Het schrijft de taalafbeeldingen van de GamePad, niet de firmware. Maar als de stroom of de verbinding wegvalt tijdens het schrijven, kan het scherm van de GamePad kapot blijven, en misschien is er geen officiële manier om het te herstellen. De app bewaart de originele afbeeldingen van het systeem en kan ze op elk moment terugschrijven. Het is op een echt systeem getest met **maar één GamePad**. Gebruik op eigen risico. Zie [GamePad in het Koreaans](#gamepad-in-het-koreaans).
>
> **Gaat het mis, dan is de enige bekende reparatie hardwarewerk:** de GamePad openen, aan de flashchip (Micron 25Q256A) solderen of hem lossolderen, en de flash opnieuw schrijven met een SPI-programmer. Gebruik het alleen als je dat accepteert. Bronnen: [WiiUBrew: GamePad](https://wiiubrew.org/wiki/GamePad) · [GBAtemp: Gamepad repair guide / tools](https://gbatemp.net/threads/idea-gamepad-repair-guide-tools.665684/) · [Kuribo64: WiiU gamepad haxing](https://kuribo64.net/board/thread.php?pid=79544) · [NESdev: Hacking the Wii U Gamepad](https://forums.nesdev.org/viewtopic.php?t=25464)

> [!IMPORTANT]
> **Getest op een echt systeem: maar één Japanse Wii U** (systeem 5.5.5 J, Aroma-build van 2026-07-04, één GamePad). Amerikaanse en Europese systemen zijn **alleen op een pc** gecontroleerd (Cemu 2.6, en de patch installeren en terugzetten op kopieën van de originele bestanden). **Ze zijn niet op een echt systeem getest.** Zie [Wat er getest is](#wat-er-getest-is).

## Afbeeldingen

Op een echte Japanse Wii U, opgenomen met een capturekaart:

| Wii U-menu | HOME-menu |
|---|---|
| ![Wii U-menu](../images/real-wiiu-menu.png) | ![HOME-menu](../images/real-home-menu.png) |
| **Systeeminstellingen** | **Gebruikersinstellingen** |
| ![Systeeminstellingen](../images/real-system-settings.png) | ![Gebruikersinstellingen](../images/real-user-settings.png) |
| **Dagelijks logboek** | **Dagelijks logboek, één dag** |
| ![Dagelijks logboek](../images/real-daily-log-month.png) | ![Dagelijks logboek, één dag](../images/real-daily-log-day.png) |
| **Vriendenlijst** | **Downloadbeheer** |
| ![Vriendenlijst](../images/real-friend-list.png) | ![Downloadbeheer](../images/real-download-management.png) |
| **Miiverse** (op een vervangende server) | |
| ![Miiverse](../images/real-miiverse.png) | |

De Network ID in twee afbeeldingen is onscherp gemaakt. Namen van spellen en van community's blijven zoals ze zijn.

Foto's van de echte GamePad met **GamePad in het Koreaans**:

| Tv-afstandsbediening | Snelstart, met de naam van een spel |
|---|---|
| ![Tv-afstandsbediening](../images/gamepad-tv-remote.jpg) | ![Snelstart, met de naam van een spel](../images/gamepad-quick-start-name.jpg) |
| **Instellingen voor Snelstart** | **Uitleg over Snelstart (1)** |
| ![Instellingen voor Snelstart](../images/gamepad-quick-start-settings.jpg) | ![Uitleg over Snelstart (1)](../images/gamepad-quick-start-guide-1.jpg) |
| **Uitleg over Snelstart (2)** | **Uitleg over het ontvangen van meldingen** |
| ![Uitleg over Snelstart (2)](../images/gamepad-quick-start-guide-2.jpg) | ![Uitleg over het ontvangen van meldingen](../images/gamepad-notifications-guide.jpg) |

Amerikaanse en Europese systeemsoftware in de **emulator Cemu** (geen echt systeem):

| | Amerikaans | Europees |
|---|---|---|
| Systeeminstellingen (GamePad-scherm) | ![Amerikaanse Systeeminstellingen](../images/emu-settings-usa.png) | ![Europese Systeeminstellingen](../images/emu-settings-eur.png) |
| Ouderlijk toezicht | ![Amerikaans Ouderlijk toezicht](../images/emu-parental-controls-usa.png) | ![Europees Ouderlijk toezicht](../images/emu-parental-controls-eur.png) |
| Gezondheids- en veiligheidsinformatie | ![Amerikaanse gezondheids- en veiligheidsinformatie](../images/emu-health-and-safety-usa.png) | ![Europese gezondheids- en veiligheidsinformatie](../images/emu-health-and-safety-eur.png) |

De schermen van het installatieprogramma **Korean Patch**. De twee startschermen zijn opgenomen op dezelfde Japanse Wii U nadat de patch was geïnstalleerd (283 bestanden op een Japanse console). De andere zijn geen foto's: ze zijn op een pc getekend met de eigen tekencode van het installatieprogramma (`homebrew/src/gfx.cpp`, met het testprogramma in `homebrew/host_stub/`) en de lettertypen van een systeem, met een korte voorbeeldlijst van 11 bestanden (het echte pakket heeft er 697):

| Startscherm | Startscherm, in het Engels (knop −) |
|---|---|
| ![Startscherm](../images/real-installer-main-ko.png) | ![Startscherm, in het Engels](../images/real-installer-main-en.png) |
| **Houd A ingedrukt om te beginnen** | **Houd A ingedrukt om te beginnen, in het Engels** |
| ![Houd A ingedrukt om te beginnen](../images/installer-confirm-ko.png) | ![Houd A ingedrukt om te beginnen, in het Engels](../images/installer-confirm-en.png) |
| **Tijdens het schrijven** | **Terugzetten, met de SD-lettertypeplug-in** |
| ![Tijdens het schrijven](../images/installer-progress-ko.png) | ![Terugzetten, met de SD-lettertypeplug-in](../images/installer-restore-ko.png) |
| **Klaar** | **Klaar, in het Engels** |
| ![Klaar](../images/installer-report-ko.png) | ![Klaar, in het Engels](../images/installer-report-en.png) |

> [!WARNING]
> **Deze patch vervangt systeembestanden van de Wii U**: het systeemlettertype en de berichtbestanden van systeemapps. Is een bestand fout, dan start het Wii U-menu misschien niet meer. Maak vóór de installatie een back-up van het systeem (NAND, en als dat kan ook de MLC) en zorg voor een manier om het te herstellen die ook zonder het Wii U-menu werkt, zoals [UDPIH](https://github.com/GaryOderNichts/udpih) met [recovery_menu](https://github.com/GaryOderNichts/recovery_menu).

> [!NOTE]
> **Er zitten geen bestanden van Nintendo in deze repository.** Ze bevat de Koreaanse teksten, de verschillen van de Koreaanse afbeeldingen met de eigen afbeeldingen van het systeem, en de tools. De download bevat de programma's en de verschillen tussen de originele bestanden van het systeem en de Koreaanse bestanden. De Koreaanse bestanden worden op je eigen systeem gemaakt uit de bestanden van dat systeem.

## Functies

- **Koreaanse systeemsoftware**: Wii U-menu, Systeeminstellingen, Ouderlijk toezicht, Gebruikersinstellingen, Dagelijks logboek, Meldingen, Vriendenlijst, HOME-menu, foutschermen en appnamen, en de ingebouwde apps Mii Maker, Systeemoverdracht, Systeemupdate, Downloadbeheer, Internetbrowser, Nintendo eShop, Miiverse, Accountinstellingen en Wii U Chat
- **Een nieuwe vertaling.** Ze volgt de woorden en de stijl van de officiële Koreaanse 3DS van Nintendo, alsof Nintendo de Wii U in Korea had uitgebracht. Er zijn geen vertalingen of lettertypen uit Koreaanse patches van anderen gebruikt
- **Koreaanse letters**: alle 11.172 Hangul-lettergrepen uit het Koreaanse lettertype dat al op elke Wii U staat (`CafeKr.ttf`) worden toegevoegd aan het standaard systeemlettertype (`CafeStd.ttf`), zodat ook in het Koreaans getypte namen en bijnamen worden getoond
- **Koreaans in afbeeldingen**: de laadlogo's van Miiverse, Nintendo eShop en de Internetbrowser, het startscherm van Systeemoverdracht, en de tv-uitlegafbeeldingen van de Systeeminstellingen en de Gebruikersinstellingen
- **Japanse, Amerikaanse en Europese systemen**. Koreaans wordt getoond, op welke taal het systeem ook is ingesteld
- **Twee manieren om het te gebruiken**: installeer het op het systeem met de installatieapp, of laad het Koreaanse lettertype en de appnamen van de SD-kaart met de plug-in `kopatch-font` (er wordt niets naar het systeem geschreven)
- **GamePad in het Koreaans** (optioneel): Koreaanse afbeeldingen op het scherm van de GamePad, en met één knop de originele afbeeldingen terug
- De gebruiksvoorwaarden blijven in de originele taal (een vertaling heeft geen juridische kracht). Hun titels, knoppen en de menu's die ze openen zijn in het Koreaans

## Installatie in het kort

1. Je hebt een Japanse, Amerikaanse of Europese Wii U nodig met [Aroma](https://wiiu.hacks.guide/aroma/getting-started) en een SD-kaart die als FAT32 is geformatteerd en ongeveer 1 GB vrij heeft.
2. Maak een back-up van het systeem en zorg voor een manier om het te herstellen (zie hierboven).
3. Download de zip bij **Releases** en kopieer de map `wiiu` naar de hoofdmap van de SD-kaart. Daarin staan:
   - `wiiu/apps/kopatch.wuhb`: het installatieprogramma **Korean Patch**. Het bevat ook **GamePad in het Koreaans**
   - `wiiu/apps/kopatch-backup.wuhb`: **Korean Patch Backup**, dat de systeembestanden die de patch vervangt kopieert naar `wiiu/kopatch/console-backup-N` op de SD-kaart. Het leest het systeem alleen uit
   - `wiiu/apps/kopatch-gamepad.wuhb`: **GamePad Check**, dat alleen leest (zie hieronder)
   - `wiiu/kopatch/`: het pakket (`manifest.txt` en `diffs/`) voor alle drie de regio's, `backup-list.txt` voor Korean Patch Backup, en `gamepad/ko_00.kpd` … `ko_12.kpd` voor GamePad in het Koreaans
4. Start de Wii U met Aroma. Start eventueel eerst **Korean Patch Backup** en bewaar de map ervan op je pc.
5. Open **Korean Patch** vanuit het Wii U-menu.
6. Controleer de lijst, druk op **A** en houd **A** drie seconden ingedrukt om te beginnen. Zet het systeem niet uit en haal de SD-kaart er niet uit tot het klaar is.
7. Als alles zonder problemen klaar is, druk je op **B** om terug te gaan naar het Wii U-menu. Zet het systeem uit met de POWER-knop, haal de stekker uit het stopcontact, wacht 10 seconden, steek hem er weer in en zet het systeem aan. Op het geteste systeem verscheen het nieuwe lettertype pas nadat de netadapter uit het stopcontact was gehaald, dus sla deze stap niet over.

Het installatieprogramma controleert elk bestand voordat het dat bestand verandert. Is een bestand niet het origineel dat het verwacht (een andere regio, een andere systeemversie, een andere patch), dan installeert het niets en zegt het waarom. Het installatieprogramma bewaart een back-up van de originelen in `wiiu/kopatch/backup/`; **X: Restore from backup** (terugzetten uit back-up) zet ze terug. Verwijder deze map niet. Staat de plug-in `kopatch-font.wps` op de SD-kaart, dan biedt het terugzetten ook aan om hem uit te zetten (**Y**, standaard ja): hij wordt hernoemd naar `kopatch-font.wps.off`, wat na een herstart werkt. Een latere installatie biedt aan om hem weer aan te zetten. De schermen van het installatieprogramma zijn in het Koreaans; met de knop − schakel je ze naar het Engels. Bestanden die een andere patch heeft veranderd, worden naar `wiiu/kopatch/backup-other/` gekopieerd. Druk je op het installatiescherm op **X**, dan downloadt het installatieprogramma de originelen van de server van Nintendo, zet ze terug en installeert. Terugzetten doet hetzelfde voor bestanden zonder back-up (internet nodig; nog niet op een echt systeem geprobeerd).

### Zonder het systeem te veranderen: de SD-lettertypeplug-in

De zip bevat ook de map `optional-sd-font-plugin`. De Aroma-plug-in `kopatch-font.wps` (zet hem in `wiiu/environments/aroma/plugins/`) geeft apps het lettertype `wiiu/kopatch/CafeStd.ttf` van de SD-kaart in plaats van het lettertype van het systeem, en vervangt de namen van systeemapps door de namen in `wiiu/kopatch/names.txt`. Hij schrijft niets naar het systeem. Zonder de plug-in is alles zoals eerst.

- **Het lettertypebestand zit niet in de download.** Maak het op een pc uit de lettertypen van je eigen systeem: kopieer `CafeStd.ttf` en `CafeKr.ttf` uit `storage_mlc/sys/title/0005001b/10042400/content/` van je systeem (bijvoorbeeld via FTP), voer dan `python tools/font_merge.py --std CafeStd.ttf --kr CafeKr.ttf --out CafeStd-ko.ttf` uit (Python 3.11 en `pip install fonttools`) en kopieer het resultaat naar de SD-kaart als `wiiu/kopatch/CafeStd.ttf`.
- Is dat bestand precies het lettertype dat het systeem al heeft (bijvoorbeeld nadat je de patch hebt geïnstalleerd), dan vervangt de plug-in niets.
- **Chinese tekens** (voor tekst die met een Chinees toetsenbord is getypt, zoals mapnamen): maak `wiiu/kopatch/CafeStd-cn.ttf` op dezelfde manier, met daarbij `--cn CafeCn.ttf` (uit dezelfde map). De instelling **Chinese characters** van de plug-in bepaalt wanneer het wordt gebruikt: *with the Chinese keyboard* (standaard: alleen als een aparte meertalige toetsenbordplug-in Chinese invoer heeft aangezet in `wiiu/ukbd_settings.txt`), *off* of *on*. De wijziging geldt vanaf de volgende start van het systeem. Dit lettertype wordt alleen aan de systeemsoftware gegeven, nooit aan spellen: daarmee verloor een spel (Wii Sports Club) de spaties tussen Engelse woorden.

## GamePad in het Koreaans

> [!WARNING]
> - Het schrijft de **taalafbeeldingen** van de GamePad. Het raakt de firmware van de GamePad niet aan.
> - Als de stroom of de verbinding met de GamePad wegvalt tijdens het schrijven, kan het scherm van de GamePad kapot blijven. **Misschien is er geen officiële manier om het te herstellen.**
> - Het Koreaanse bestand wordt op het systeem gemaakt uit het eigen afbeeldingsbestand van het systeem, en beide worden met bekende waarden vergeleken voordat er iets wordt verzonden. **원본으로 되돌리기** (terug naar het origineel) schrijft op elk moment de originele afbeeldingen van het systeem opnieuw.
> - Het is op een echt systeem getest met **maar één GamePad**.
> - Gebruik op eigen risico.

1. Start eerst eventueel **GamePad Check** (`kopatch-gamepad.wuhb`). Het leest alleen en slaat wat de GamePad meldt, en de kopieën van de GamePad-gegevens die op het systeem staan, op in een nieuwe map `wiiu/kopatch/gamepad-backup-N` op de SD-kaart.
2. Controleer dat `wiiu/kopatch/gamepad/` op de SD-kaart het bestand voor de taal van je GamePad heeft (`ko_NN.kpd`; de zip heeft ze alle 13).
3. Open **Korean Patch** en druk op **+** (**+: 게임패드 한국어**, "+: GamePad Koreaans"). De knop is er wanneer het installatieprogramma Koreaans kan tonen, dus nadat de patch is geïnstalleerd of met de SD-lettertypeplug-in.
4. Kies **한국어로 바꾸기** (naar Koreaans veranderen). De app controleert de oplader (haal hem eruit, druk op A, steek hem er weer in) en daarna de tv: het scherm van de GamePad gaat uit tijdens het schrijven, dus de stappen worden op de tv getoond. Druk op de drie knoppen die de tv toont. Daarna begint het schrijven.
5. Het schrijven duurt ongeveer drie minuten. Houd de GamePad dicht bij het systeem en de oplader erin, en zet niets uit.
6. **원본으로 되돌리기** (terug naar het origineel) schrijft de originele afbeeldingen van het systeem op dezelfde manier opnieuw.

Alleen GamePads waarvan de taalgegevens de versie hebben die de app kent (0x1702), worden geaccepteerd. Als de taal van het systeem wordt veranderd, krijgt de GamePad weer de originele afbeeldingen van het systeem. Voer het dan opnieuw uit. Is een resultaat niet zeker, start het systeem dan opnieuw op en open het weer: het laat zien welke afbeeldingen de GamePad nu heeft. Alles wordt bijgehouden in `wiiu/kopatch/gamepad/log.txt`.

## Wat er verandert

| Waar | Wat | Ongedaan maken |
|---|---|---|
| Systeemgeheugen (MLC), met het installatieprogramma | het systeemlettertype `CafeStd.ttf`, berichtbestanden, appnamen (`meta.xml`), handleidingen en enkele afbeeldingsbestanden van de systeemapps. De precieze lijst staat in `manifest.txt` | **X: Restore from backup** in het installatieprogramma, of de bestanden uit `wiiu/kopatch/backup/` terugkopiëren |
| SD-kaart, `wiiu/kopatch/` | het pakket, de back-up van de originelen, `log.txt` | verwijderen **na** het terugzetten |
| SD-kaart, `wiiu/environments/aroma/plugins/` (alleen met de plug-in) | `kopatch-font.wps` | het bestand verwijderen, of uitzetten met **X: Restore from backup** (hernoemt het naar `kopatch-font.wps.off`) |
| GamePad (alleen met GamePad in het Koreaans) | de taalafbeeldingen | **원본으로 되돌리기** (terug naar het origineel) |

Niet veranderd: de taal en regio van het systeem, gebruikers, Mii's en opgeslagen gegevens, spellen, vWii (Wii-modus), het Koreaanse lettertype `CafeKr.ttf` en de firmware van de GamePad.

Als `CafeStd.ttf` het Koreaanse lettertype van een oudere communitypatch uit 2022 is, laat het installatieprogramma dat lettertype zoals het is en installeert het de rest; bij herstellen blijft dat lettertype ook ongewijzigd.

Stopt het systeem midden in het installatieprogramma, dan staat er in de meeste gevallen nog een heel bestand op het systeem, en ruimt het installatieprogramma op bij de volgende start. Start het Wii U-menu niet op, gebruik dan je hersteltool en de back-up op de SD-kaart. [docs/INSTALL.md](../INSTALL.md) (in het Koreaans) legt de risico's, de belangrijkste bestanden en het herstel uitgebreid uit.

## Wat er getest is

> [!IMPORTANT]
> Het installatieprogramma van v1.1 is niet op een echt systeem gestart. De resultaten op een echt systeem hieronder zijn van v1.0.

| Systeem | Systeemversie | Homebrew | Wat er getest is |
|---|---|---|---|
| Wii U, Japan, met één GamePad | 5.5.5 J | Aroma, build van 2026-07-04 | op het echte systeem: het installatieprogramma (alle bestanden van de patch, in meerdere stappen geïnstalleerd), Korean Patch Backup, GamePad Check, GamePad in het Koreaans (naar Koreaans en terug naar het origineel), en de SD-lettertypeplug-in (Wii U-menu, en Wii Sports Club met de standaardinstelling) |
| Cemu 2.6 op een pc, Amerikaanse en Europese systeembestanden | de nieuwste van de updateserver van Nintendo | geen | de Koreaanse schermen van de systeemsoftware; het pakket installeren en terugzetten op kopieën van de originele bestanden (de teruggezette bestanden waren gelijk aan de originelen) |

De download is na deze tests gemaakt, met dezelfde tools en vertalingen en enkele latere verbeteringen van de vertaling. Als geheel is hij alleen op een pc gecontroleerd.

**Verder is er niets op een echt systeem getest.** Daaronder vallen:

- Amerikaanse en Europese systemen. Die zijn alleen op een pc gecontroleerd
- andere GamePads dan de geteste
- andere systeemversies, en andere versies van Aroma

Het Wii U-menu zelf start niet in Cemu (fout 157-9999), dus het is alleen op het echte Japanse systeem gecontroleerd.

Probeer je het op een ander systeem, open dan een issue en laat weten hoe het ging.

## Geen bestanden van Nintendo

Deze repository en de download bevatten geen programma's, lettertypen of volledige bestanden van Nintendo. De patch bevat de Koreaanse teksten en de verschillen met de eigen bestanden van het systeem, en die zijn alleen samen met die bestanden bruikbaar. Elk origineel bestand wordt vóór gebruik gecontroleerd, en elk resultaat daarna. Deel de bestanden die op je systeem zijn gemaakt, je back-ups en de GamePad-gegevens (`eeprom.bin` hoort bij jouw GamePad) niet met anderen, en voeg ze niet toe aan issues.

## Hoe het werkt

Hoe de patch wordt gemaakt uit de eigen bestanden van je systeem, hoe het installatieprogramma systeembestanden veilig vervangt en hoe GamePad in het Koreaans en de SD-lettertypeplug-in werken.

**[Lees hoe het werkt](../how-it-works/nl.md)**

## Voor ontwikkelaars

| Map | Inhoud |
|---|---|
| `translations/` | de Koreaanse teksten (Japans label → Koreaans), de woordenlijst, de recepten en verschillen voor afbeeldingen |
| `tools/` | de patch bouwen uit je eigen originele bestanden, de controles (overloop, tags, stijl), het maken van het pakket, het maken van het lettertype |
| `engine/` | de engine van het installatieprogramma in C: verschillen, controles, back-up en terugzetten |
| `homebrew/` | het installatieprogramma met GamePad in het Koreaans, Korean Patch Backup en GamePad Check (Aroma, `.wuhb`) |
| `sdfont/` | de SD-lettertypeplug-in `kopatch-font` (Aroma, `.wps`) |
| `tests/` | tests die op een pc draaien |

Bouwen: [docs/DEVELOPMENT.md](../DEVELOPMENT.md) en [docs/BUILD-PACKAGE.md](../BUILD-PACKAGE.md) (in het Koreaans). De tool waarmee de Koreaanse GamePad-afbeeldingen zijn gemaakt, zit niet in deze repository; de bestanden `ko_NN.kpd` zitten in de download.

## Credits

- De code en documentatie in deze repository zijn geschreven met Claude (Anthropic) via Claude Code. Zie [CREDITS.md](../../CREDITS.md).
- De woorden en de stijl volgen de officiële Koreaanse 3DS van Nintendo.
- Het handschrift in één afbeelding (de foto van Wii U Chat in de Gebruikersinstellingen) gebruikt Nanum Pen Script (NAVER, SIL Open Font License 1.1). Het lettertype zelf zit er niet bij.

## Licentie

[MIT License](../../LICENSE). De programma's in de download bevatten ook bibliotheken met hun eigen licenties: zie [THIRD_PARTY.md](../../THIRD_PARTY.md).

Dit is een onofficieel fanproject van hamsterb0t. Het wordt niet gemaakt of ondersteund door Nintendo. Wii U, Wii U GamePad, Miiverse en Nintendo eShop zijn handelsmerken van Nintendo. Gebruik op eigen risico en maak een back-up.
