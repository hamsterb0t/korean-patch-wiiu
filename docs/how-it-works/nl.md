# Hoe de Koreaanse patch voor Wii U werkt

[English](en.md) · [한국어](ko.md) · [日本語](ja.md) · [简体中文](zh_cn.md) · [繁體中文](zh_tw.md) · [Français](fr.md) · [Deutsch](de.md) · [Italiano](it.md) · [Español](es.md) · [Português](pt.md) · **Nederlands** · [Русский](ru.md)

Deze pagina legt uit waar het Koreaans vandaan komt, waarom er geen bestanden van Nintendo in de download zitten, wat het installatieprogramma op het systeem doet en hoe GamePad in het Koreaans en de SD-lettertypeplug-in werken. Je hebt deze pagina niet nodig om de patch te installeren. Zie daarvoor de [README](../readme/nl.md).

## 1. Wat er moet veranderen

De systeemsoftware van de Wii U is een reeks titels (titles) in het systeemgeheugen (MLC). De teksten, afbeeldingen en lettertypen zijn bestanden daarin:

| Wat | Waar (voorbeelden) | Soort bestand |
|---|---|---|
| systeemlettertype | titel `0005001B10042400`, `content/CafeStd.ttf` | TrueType-lettertype |
| berichten van de Systeeminstellingen, Gebruikersinstellingen … | `content/Common/Message/AllMessage.szs` | MSBT-bestanden in een SARC-archief, gecomprimeerd met Yaz0 |
| HOME-menu, foutschermen | `Hbm.pack`, `erreula.pack` | archieven met lay-outs en berichten |
| appnamen | `meta/meta.xml` | XML |
| Miiverse, Nintendo eShop, Internetbrowser, Accountinstellingen | `.oma` | archieven van het NWF-framework, met delen gecomprimeerd met zlib |
| ingebouwde apps zoals Mii Maker of Systeemoverdracht | `.msbt`, `.msbt.zlb`, `.sgarc` | MSBT, los of verpakt |
| elektronische handleidingen | `.bfma` | archieven met met zlib gecomprimeerde pagina's en JPEG-afbeeldingen |
| Wii U Chat | `content/art/FE/<language>.data` | een eigen tabel met teksten (NLOC) |

Japanse, Amerikaanse en Europese systemen hebben verschillende titels voor dezelfde app (de titel-ID verschilt in één cijfer: 0 Japan, 1 Amerika, 2 Europa), en de bestanden daarin zijn niet precies hetzelfde. Het uitgebrachte pakket omvat 697 bestanden van de drie regio's.

## 2. De Koreaanse teksten

De vertaling wordt als tekst bewaard in `translations/`: voor elk bericht het label in het Japanse bestand en de Koreaanse zin. Besturingstags (kleuren, variabelen zoals een gebruikersnaam, regeleinden) worden geschreven als `{group:kind:value}` en moeten blijven staan waar het origineel ze heeft. Zinnen die alleen in de Amerikaanse en Europese software bestaan, of waarvan de tags daar anders staan, zijn uit het Engels vertaald (`translations/regional/`).

De tools zetten deze zinnen terug in de eigen bestanden van het systeem en veranderen verder niets: in een MSBT-bestand wordt alleen het tekstblok opnieuw opgebouwd, de andere blokken blijven byte voor byte gelijk. Vóór een uitgave wordt alles gecontroleerd:

- `tools/fitcheck.py` meet elke zin met het lettertype en het tekstvak van de lay-out (BFLYT) en meldt tekst die niet zou passen.
- `tools/trcheck.py` controleert of tags in paren voorkomen, de spaties, de partikels na variabelen en de termen van de woordenlijst.
- `tools/manual.py` deelt de pagina's van de handleidingen opnieuw in, en `tools/manual_overlap.py` zoekt Koreaanse regels die nu een afbeelding bedekken.

De woorden en de stijl volgen de officiële Koreaanse 3DS van Nintendo ([stijlgids](../style-guide-ko.md), in het Koreaans).

## 3. Koreaanse letters

Elke Wii U heeft al een Koreaans lettertype, `CafeKr.ttf`, maar de systeemsoftware tekent de meeste tekst met het standaardlettertype `CafeStd.ttf`, dat geen Hangul heeft. `tools/font_merge.py` maakt een nieuwe `CafeStd.ttf`: het origineel, plus de contouren van alle 11.172 Hangul-lettergrepen (en de compatibiliteits-jamo) uit `CafeKr.ttf`. De letters die er al waren, veranderen niet.

In het pakket wordt dit lettertype niet als lettertype bewaard. Het verschilbestand ervan (zie hieronder) noemt `CafeKr.ttf` als tweede bron, dus de contouren van het Hangul worden op het systeem gekopieerd uit de eigen `CafeKr.ttf` van het systeem.

## 4. Koreaanse afbeeldingen

Sommige teksten zijn afbeeldingen: de laadlogo's van Miiverse, Nintendo eShop en de Internetbrowser, het startscherm van Systeemoverdracht, de tv-uitlegafbeeldingen in de Systeeminstellingen en de Gebruikersinstellingen, en afbeeldingen in de handleidingen. Voor elk daarvan is er een afgewerkte Koreaanse afbeelding (een "master"). De repository bevat de masters niet, omdat ze over de afbeeldingen van Nintendo heen zijn getekend. Ze bevat het **XOR-verschil** tussen elke master en de originele textuur van het systeem (`translations/images/diff/`). Alleen met hetzelfde origineel geeft het verschil de master terug, en de SHA-1 daarvan wordt gecontroleerd.

Daarna codeert `tools/texture.py` de master net als het origineel: dezelfde grootte, hetzelfde GX2-formaat, dezelfde tiling en swizzling. Blokken van 4×4 pixels die niet veranderd zijn, houden de originele bytes. Eén master gaat in elke regio en elk taalvak van hetzelfde archief.

## 5. Een pakket van verschillen

De patch wordt één keer gebouwd door de beheerder, uit de originele bestanden van de drie regio's: `tools/build_release.py` maakt de Koreaanse bestanden, en `tools/kpkg.py build` vergelijkt elk ervan met het origineel en schrijft alleen het **verschil**. Het formaat staat precies beschreven in [package-format.md](../package-format.md) (in het Koreaans). In het kort:

- `manifest.txt` somt elk bestand op: het pad, de SHA-1 van het origineel, hoe het bestand verpakt is, de SHA-1 van het resultaat en de naam van het verschilbestand.
- Een verschil (`.kdf`) is een lijst van drie bewerkingen die het resultaat vanaf het begin opbouwen: **COPY** een stuk van een bron, **ADD** nieuwe bytes, **FILL** met één byte. Bron 0 is het originele bestand van het systeem. Verdere bronnen (`ref`) zijn andere bestanden van het systeem, zoals `CafeKr.ttf` voor het lettertype.

### Verschillen tussen uitgepakte bestanden

Veel bestanden zijn gecomprimeerd. Een paar veranderde zinnen veranderen bijna elke gecomprimeerde byte, dus een verschil tussen de gecomprimeerde bestanden zou zo groot zijn als het bestand en bytes van Nintendo bevatten. Daarom worden de verschillen gemaakt tussen de **uitgepakte** inhoud: Yaz0 (`.szs`) wordt uitgepakt tot het SARC-archief, zlib tot de inhoud. Het systeem pakt zijn origineel op dezelfde manier uit, past het verschil toe, controleert de SHA-1 van het resultaat en verpakt het opnieuw.

Sommige bestanden hebben gecomprimeerde delen **binnenin**: de zlib-pagina's van een handleiding, de Yaz0-lay-outs in een `.pack`, de zlib-inhoud van een NWF-`.oma`. Daarvoor is er een tweede soort verschil, **KDF2**:

- *Afgeleide bronnen* zijn delen van het origineel, uitgepakt op het systeem, die COPY daarna kan gebruiken. Zo worden de delen van Nintendo die niet veranderd zijn van het systeem genomen, niet uit het pakket.
- In een *GROUP* bouwen de bewerkingen een uitgepakt deel op, en het systeem comprimeert het opnieuw (zlib, of Yaz0 en LH met de eigen compressors van de engine).

Het resultaat wordt over het hele bestand gecontroleerd, de gecomprimeerde delen inbegrepen. Dat werkt alleen als de compressor van het systeem precies dezelfde bytes geeft als de build van de beheerder, dus de buildtools maken deze delen met precies dezelfde compressors. Mocht de zlib van het systeem ooit andere bytes geven, dan klopt de SHA-1 niet en wordt het bestand niet geïnstalleerd: veilig, maar niet geïnstalleerd.

De builder stopt als een volledig onderdeel van een Nintendo-bestand (64 bytes of meer) in ADD terecht zou komen, en waarschuwt voor elk langer stuk originele bytes dat hij daar vindt. Het uitgebrachte pakket heeft 424 verschilbestanden (waarvan 34 KDF2), samen ongeveer 235 MB.

### Eén pakket voor drie regio's

Een bestand van een andere regio heeft een ander pad, en een pad dat niet op het systeem staat, wordt zonder melding overgeslagen. Hetzelfde pad met een andere inhoud (een andere systeemversie) krijgt een aparte **variant**, herkend aan de SHA-1 van het origineel. Zo dient één pakket voor Japanse, Amerikaanse en Europese systemen.

Eén variant is bijzonder. Sommige systemen hebben nog de Koreaanse `CafeStd.ttf` van een communitypatch uit 2022. Voor dat lettertype heeft het pakket een variant waarvan het resultaat hetzelfde bestand is (het verschil is één enkele COPY): het installatieprogramma laat het lettertype zoals het is en installeert al het andere. Terugzetten laat het ook staan.

## 6. Op het systeem: het installatieprogramma

Het installatieprogramma **Korean Patch** (`kopatch.wuhb`) is een Aroma-app. Het koppelt het systeemgeheugen via MochaPayload (libmocha), leest de regio en de systeemversie, en bekijkt elk bestand van het pakket:

| Toestand | Betekenis | Wat er gebeurt |
|---|---|---|
| origineel | de SHA-1 van een bekend origineel | geïnstalleerd |
| gepatcht | uitgepakt is het het bekende resultaat | overgeslagen |
| oude patch | het resultaat van een eerdere versie van de patch | bijgewerkt, met de back-up als origineel |
| onbekend | geen van deze | niet aangeraakt |
| afwezig | niet op dit systeem | overgeslagen |

### Alles of niets

Voordat het eerste bestand wordt geschreven, wordt alles alleen-lezend gecontroleerd: de toestand van elk bestand, de verschilbestanden en hun SHA-1, de plekken voor de back-up, resten van een onderbroken uitvoering, en de vrije ruimte op de SD-kaart en in het systeemgeheugen. Is één bestand niet klaar, dan wordt er **niets** geïnstalleerd en zegt het scherm waarom. Het systeemlettertype is altijd het eerste bestand, dus het systeem heeft nooit Koreaanse berichten zonder Koreaanse letters.

Het schrijven begint pas nadat **A** drie seconden is ingedrukt gehouden. Intussen zijn de HOME-knop en het automatisch uitschakelen geblokkeerd. (Geen enkele app kan de POWER-knop blokkeren.)

### Eén bestand

1. Het origineel wordt uitgepakt, het verschil toegepast en het resultaat gecontroleerd met zijn SHA-1, allemaal in het geheugen.
2. Het resultaat wordt opnieuw verpakt, nog eens uitgepakt en opnieuw gecontroleerd.
3. Het origineel wordt gekopieerd naar `SD:/wiiu/kopatch/backup/<same path>`, teruggelezen en gecontroleerd. Een back-up die er al is, wordt alleen gebruikt als het dit origineel is. De back-up van iemand anders wordt nooit overschreven.
4. Het nieuwe bestand wordt naast het oude geschreven als `<file>.kptmp`, teruggelezen en gecontroleerd. Het krijgt de eigenaar, de groep en de rechten van het origineel.
5. Het oude bestand wordt hernoemd naar `<file>.kpold`, het nieuwe naar de echte naam, en `<file>.kpold` wordt verwijderd.

Zo staat op elk moment het origineel of het afgewerkte resultaat op het systeem. Valt de stroom halverwege weg, dan vindt het installatieprogramma bij de volgende start de bestanden `.kptmp` en `.kpold` en herstelt het de toestand:

| Gevonden | Betekenis | Herstel |
|---|---|---|
| bestand + `.kptmp` | het nieuwe bestand was niet af | `.kptmp` verwijderen |
| alleen `.kpold` | gestopt tussen de twee hernoemingen | `.kpold` terug naar de echte naam |
| bestand + `.kpold` | het nieuwe bestand staat op zijn plaats | `.kpold` verwijderen (als het bestand kapot is en `.kpold` een bekend bestand is: `.kpold` terugzetten) |
| alleen `.kptmp` | het bestand ontbreekt, alleen de nieuwe kopie is er nog | `.kptmp` gebruiken als dat het resultaat is, anders de back-up kopiëren |

Elke stap wordt geschreven naar `SD:/wiiu/kopatch/log.txt`.

### Terugzetten

**X: Restore from backup** (terugzetten uit back-up) schrijft de back-ups op dezelfde veilige manier terug, maar alleen over bestanden die dit pakket als zijn resultaat kent. Een bestand dat sindsdien veranderd is (bijvoorbeeld door een systeemupdate), wordt niet overschreven met een oude back-up. De back-ups worden niet verwijderd.

Is de SD-lettertypeplug-in `kopatch-font.wps` geïnstalleerd, dan biedt het terugzetten ook aan om hem uit te zetten: na een terugzetting zonder fouten hernoemt het het bestand naar `kopatch-font.wps.off`. Aroma laadt alleen `.wps`-bestanden, en alleen wanneer het systeem start. Een latere installatie biedt aan om hem weer aan te zetten. Deze twee namen zijn de enige bestanden op de SD-kaart die het installatieprogramma hernoemt.

### Waarom de stroom eraf moet

Het systeem laadt zijn systeemlettertypen in het geheugen wanneer het start, en apps nemen ze daaruit. Een nieuwe `CafeStd.ttf` wordt daarom pas na een herstart gebruikt. Op het geteste systeem verscheen het pas nadat de stekker uit het stopcontact was gehaald, en daarom vragen de instructies dat. Het installatieprogramma vergelijkt de SHA-1 van het lettertype in het geheugen met het bestand en laat zien of het nieuwe lettertype in gebruik is.

## 7. Zonder het systeem te veranderen: kopatch-font

De Aroma-plug-in `kopatch-font.wps` werkt alleen in het geheugen:

- **Lettertype.** Apps krijgen het standaardlettertype met `OSGetSharedData`. De plug-in antwoordt in plaats daarvan met een kopie van `SD:/wiiu/kopatch/CafeStd.ttf`, als dat bestand een volledig lettertype van 100 KB tot 16 MB is en niet precies het lettertype dat het systeem al heeft.
- **Chinese tekens.** Een lettertype met Chinese tekens (`CafeStd-cn.ttf`) wordt alleen aan de systeemsoftware gegeven (titel-ID's `00050010…` en `00050030…`), nooit aan spellen: daarmee verloor een spel de spaties tussen Engelse woorden. Standaard wordt het alleen gebruikt als Chinese invoer is aangezet in ons aparte meertalige toetsenbord.
- **Namen.** Wanneer het Wii U-menu, het Dagelijks logboek of een andere app `meta.xml` of de pictogramdatabase van het menu leest, vervangen de namen in `SD:/wiiu/kopatch/names.txt` de namen van de systeemapps.

Zonder de plug-in is alles zoals eerst. Het lettertypebestand zit niet in de download: iedereen maakt het met `tools/font_merge.py` uit de lettertypen van zijn eigen systeem.

## 8. GamePad in het Koreaans

De GamePad tekent sommige schermen zelf, zonder het systeem: de Tv-afstandsbediening, Snelstart en enkele uitlegschermen, zoals dat over het ontvangen van meldingen. De afbeeldingen daarvan staan in de GamePad, één set voor zijn taal. Het systeem heeft een kopie van de set van elke taal, `lang_NN.bin` (titels `0005001010044000`, `…4100`, `…4200`), en stuurt die naar de GamePad wanneer de taal verandert.

GamePad in het Koreaans gaat op dezelfde manier:

1. Het leest de `lang_NN.bin` van het systeem voor de taal van de GamePad en past de patch `ko_NN.kpd` van de SD-kaart toe. De patch is een XOR-verschil (formaat KOGP 1). Zonder het bestand van het systeem is het helemaal geen afbeelding.
2. Het origineel en het resultaat moeten de SHA-256 hebben die de app kent (13 talen, versie van de taalgegevens 0x1702). Het bestand wordt ook vanbinnen gecontroleerd: de header, een CRC32 voor elk blok, de tabel en de afbeeldingen. **Bij twijfel stopt het zonder te schrijven.**
3. De GamePad moet dezelfde versie melden, een batterijniveau van minstens 4 en de oplader erin. De gebruiker bevestigt door de oplader eruit te halen en er weer in te steken, en daarna door op drie knoppen te drukken die op de tv worden getoond, omdat het scherm van de GamePad donker wordt tijdens het ontvangen.
4. De eigen functie van het systeem voor een taalwijziging verstuurt het bestand (ongeveer drie minuten). Bij een fout, een verbroken verbinding of een time-out stopt de app en probeert ze het niet zelf opnieuw.
5. Vlak voordat de nieuwe gegevens worden ingeschakeld, wordt de GamePad opnieuw gelezen. Na het omschakelen controleert de app dat de GamePad nu zijn andere opslagbank gebruikt.

Eén detail: als de eerste vier bytes van het bestand (taal, versie en een laatste byte) gelijk zijn aan die van de GamePad, verstuurt het systeem niets. Daarom verandert de app alleen die laatste byte, in het nummer van de taak. Het systeem leest die niet als taal of versie.

**원본으로 되돌리기** (terug naar het origineel) verstuurt de originele `lang_NN.bin` van het systeem op dezelfde manier. De firmware van de GamePad wordt nooit aangeraakt. Maar als de stroom of de verbinding wegvalt terwijl de taalgegevens worden geschreven, kunnen de schermen van de GamePad kapot blijven, en misschien is er geen officiële manier om ze te herstellen. De app is met maar één GamePad getest.

## 9. Wat er niet verandert

De taal en regio van het systeem, gebruikers, Mii's en opgeslagen gegevens, spellen, vWii, het Koreaanse lettertype `CafeKr.ttf` en de firmware van de GamePad. Wat er verandert en hoe je het ongedaan maakt, staat in de [README](../readme/nl.md#wat-er-verandert).

## Waar je het vindt in de broncode

| Onderwerp | Bestand |
|---|---|
| teksten in MSBT, SARC, packs | `tools/msbt.py`, `tools/container.py`, `tools/build_pack.py`, `tools/apps.py` |
| tekst die niet past, andere controles | `tools/fitcheck.py`, `tools/trcheck.py`, `tools/lint.py` |
| lettertype | `tools/font_merge.py` |
| afbeeldingen | `tools/build_images.py`, `tools/texture.py`, `tools/masters.py` |
| handleidingen | `tools/manual.py` |
| pakketbouwer | `tools/kpkg.py`, `tools/kpkg_diff.py`, `tools/kpkg_wrap.py` |
| toepassen, controleren, back-up, terugzetten, herstellen | `engine/src/install.c`, `engine/src/diff.c`, `engine/src/wrap.c` |
| schermen van het installatieprogramma en aanroepen van het systeem | `homebrew/src/ui.c`, `homebrew/src/platform_wiiu.c` |
| GamePad in het Koreaans | `homebrew/gamepad-write/core/langcore.c`, `homebrew/gamepad-write/source/pad.c` |
| SD-lettertypeplug-in | `sdfont/src/main.cpp` |
