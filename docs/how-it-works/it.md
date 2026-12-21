# Come funziona la Patch coreana per Wii U

[English](en.md) · [한국어](ko.md) · [日本語](ja.md) · [简体中文](zh_cn.md) · [繁體中文](zh_tw.md) · [Français](fr.md) · [Deutsch](de.md) · **Italiano** · [Español](es.md) · [Português](pt.md) · [Nederlands](nl.md) · [Русский](ru.md)

Questa pagina spiega da dove viene il coreano, perché il download non contiene file di Nintendo, cosa fa l'installer sulla console e come funzionano GamePad in coreano e il plugin del carattere su SD. Non ti serve per installare la patch. Per quello c'è il [README](../readme/it.md).

## 1. Cosa bisogna cambiare

Il software di sistema della Wii U è un insieme di titoli nella memoria interna della console (MLC). I testi, le immagini e i caratteri sono file al loro interno:

| Cosa | Dove (esempi) | Tipo di file |
|---|---|---|
| carattere di sistema | titolo `0005001B10042400`, `content/CafeStd.ttf` | carattere TrueType |
| messaggi delle Impostazioni della console, delle Impostazioni utente … | `content/Common/Message/AllMessage.szs` | file MSBT in un archivio SARC, compresso con Yaz0 |
| menu HOME, schermate di errore | `Hbm.pack`, `erreula.pack` | archivi con layout e messaggi |
| nomi delle app | `meta/meta.xml` | XML |
| Miiverse, Nintendo eShop, Browser Internet, Impostazioni account | `.oma` | archivi del framework NWF, con parti compresse con zlib |
| app incluse come Editor Mii o Trasferimento dati | `.msbt`, `.msbt.zlb`, `.sgarc` | MSBT, da solo o in un archivio |
| manuali elettronici | `.bfma` | archivi con pagine compresse con zlib e immagini JPEG |
| Wii U Chat | `content/art/FE/<lingua>.data` | una tabella di stringhe tutta sua (NLOC) |

Le console giapponesi, americane ed europee hanno titoli diversi per la stessa app (l'ID del titolo differisce per una cifra: 0 Giappone, 1 Americhe, 2 Europa), e i file al loro interno non sono esattamente uguali. Il pacchetto pubblicato copre 697 file delle tre regioni.

## 2. I testi in coreano

La traduzione è conservata come testo in `translations/`: per ogni messaggio, la sua etichetta nel file giapponese e la frase in coreano. I tag di controllo (colori, variabili come il nome di un utente, a capo) si scrivono `{group:kind:value}` e devono restare dove li ha l'originale. Le frasi che esistono solo nel software americano ed europeo, o i cui tag lì sono disposti in modo diverso, sono tradotte dall'inglese (`translations/regional/`).

Gli strumenti rimettono queste frasi nei file propri della console e non cambiano nient'altro: in un file MSBT viene ricostruito solo il blocco del testo, gli altri blocchi restano uguali byte per byte. Prima di una pubblicazione, su tutto vengono eseguiti dei controlli:

- `tools/fitcheck.py` misura ogni frase con il carattere e la casella di testo del suo layout (BFLYT) e segnala il testo che non ci starebbe.
- `tools/trcheck.py` controlla che i tag siano a coppie, gli spazi, le particelle dopo le variabili e i termini del glossario.
- `tools/manual.py` reimpagina le pagine dei manuali, e `tools/manual_overlap.py` cerca le righe in coreano che ora coprono un'immagine.

Termini e stile seguono il 3DS coreano ufficiale di Nintendo ([guida di stile](../style-guide-ko.md), in coreano).

## 3. Le lettere coreane

Ogni Wii U ha già un carattere coreano, `CafeKr.ttf`, ma il software di sistema disegna la maggior parte dei testi con il carattere standard `CafeStd.ttf`, che non ha l'hangul. `tools/font_merge.py` crea un nuovo `CafeStd.ttf`: l'originale, più i contorni di tutte le 11.172 sillabe hangul (e dei jamo di compatibilità) di `CafeKr.ttf`. Le lettere che c'erano già non cambiano.

Nel pacchetto questo carattere non è salvato come carattere. La sua differenza (vedi sotto) indica `CafeKr.ttf` come seconda fonte, quindi i contorni hangul vengono copiati sulla console dal `CafeKr.ttf` della console stessa.

## 4. Le immagini in coreano

Alcuni testi sono immagini: i loghi di caricamento di Miiverse, Nintendo eShop e Browser Internet, la schermata iniziale del Trasferimento dati, le immagini guida sulla TV nelle Impostazioni della console e nelle Impostazioni utente, e immagini nei manuali. Per ognuna esiste un'immagine in coreano finita (un "master"). Il repository non contiene i master, perché sono disegnati sopra le immagini di Nintendo. Contiene la **differenza XOR** tra ogni master e la texture originale della console (`translations/images/diff/`). Solo con lo stesso originale la differenza restituisce il master, e il suo SHA-1 viene controllato.

`tools/texture.py` codifica poi il master come l'originale: stessa dimensione, stesso formato GX2, stesso tiling e swizzling. I blocchi di 4×4 pixel che non sono cambiati mantengono i byte originali. Un master va in ogni regione e in ogni posto per lingua dello stesso archivio.

## 5. Un pacchetto fatto di differenze

La patch viene creata una sola volta dal maintainer, a partire dai file originali delle tre regioni: `tools/build_release.py` crea i file in coreano, e `tools/kpkg.py build` confronta ciascuno con il suo originale e scrive solo la **differenza**. Il formato è descritto con precisione in [package-format.md](../package-format.md) (in coreano). In breve:

- `manifest.txt` elenca ogni file: il suo percorso, lo SHA-1 dell'originale, come è compresso il file, lo SHA-1 del risultato e il nome della sua differenza.
- Una differenza (`.kdf`) è una lista di tre operazioni che costruiscono il risultato dall'inizio: **COPY** un pezzo di una fonte, **ADD** byte nuovi, **FILL** con un solo byte. La fonte 0 è il file originale della console. Altre fonti (`ref`) sono altri file della console, come `CafeKr.ttf` per il carattere.

### Differenze tra file decompressi

Molti file sono compressi. Poche frasi cambiate cambiano quasi ogni byte compresso, quindi una differenza tra i file compressi sarebbe grande quanto il file e conterrebbe i byte di Nintendo. Per questo le differenze vengono fatte tra i contenuti **decompressi**: Yaz0 (`.szs`) viene decompresso nel suo archivio SARC, zlib nel suo contenuto. La console decomprime il suo originale allo stesso modo, applica la differenza, controlla lo SHA-1 del risultato e lo comprime di nuovo.

Alcuni file hanno parti compresse **al loro interno**: le pagine zlib di un manuale, i layout Yaz0 dentro un `.pack`, il corpo zlib di un `.oma` NWF. Per questi c'è un secondo tipo di differenza, **KDF2**:

- Le *fonti derivate* sono parti dell'originale, decompresse sulla console, che COPY può poi usare. Così le parti di Nintendo che non sono cambiate vengono prese dalla console, non dal pacchetto.
- In un *GROUP*, le operazioni costruiscono una parte decompressa, e la console la comprime di nuovo (zlib, oppure Yaz0 e LH con i compressori propri del motore).

Il risultato viene controllato sull'intero file, parti compresse incluse. Questo funziona solo se il compressore della console produce esattamente gli stessi byte della build del maintainer, quindi gli strumenti di build creano queste parti proprio con gli stessi compressori. Se lo zlib della console producesse un giorno byte diversi, lo SHA-1 non corrisponderebbe e il file non verrebbe installato: sicuro, ma non installato.

Il builder si ferma se un intero membro di un file di Nintendo (64 byte o più) finisse in ADD, e avvisa per ogni pezzo più lungo di byte originali che vi trova. Il pacchetto pubblicato ha 424 file di differenze (34 dei quali KDF2), circa 235 MB in tutto.

### Un pacchetto per tre regioni

Un file di un'altra regione ha un altro percorso, e un percorso che non è sulla console viene saltato senza dire nulla. Lo stesso percorso con un altro contenuto (un'altra versione del sistema) riceve una **variante** separata, riconosciuta dallo SHA-1 dell'originale. Così un solo pacchetto serve le console giapponesi, americane ed europee.

Una variante è speciale. Alcune console hanno ancora il `CafeStd.ttf` coreano di una patch amatoriale del 2022. Per quel carattere il pacchetto ha una variante il cui risultato è lo stesso file (la sua differenza è un solo COPY): l'installer lascia il carattere così com'è e installa tutto il resto. Anche il ripristino lo lascia.

## 6. Sulla console: l'installer

L'installer **Korean Patch** (`kopatch.wuhb`) è un'app di Aroma. Monta la memoria interna tramite MochaPayload (libmocha), legge la regione e la versione del sistema, ed esamina ogni file del pacchetto:

| Stato | Significato | Cosa succede |
|---|---|---|
| originale | lo SHA-1 di un originale noto | installato |
| con la patch | decompresso, è il risultato noto | saltato |
| patch vecchia | il risultato di una versione precedente della patch | aggiornato, con il backup come originale |
| sconosciuto | nessuno di questi | non toccato |
| assente | non è su questa console | saltato |

### Tutto o niente

Prima che venga scritto il primo file, tutto viene controllato solo in lettura: lo stato di ogni file, i file di differenze e il loro SHA-1, i posti per i backup, i resti di un'esecuzione interrotta e lo spazio libero sulla scheda SD e nella memoria interna. Se anche un solo file non è pronto, non viene installato **nulla** e lo schermo dice perché. Il carattere di sistema è sempre il primo file, così la console non ha mai messaggi in coreano senza lettere coreane.

La scrittura inizia solo dopo aver tenuto premuto **A** per tre secondi. Nel frattempo il pulsante HOME e lo spegnimento automatico sono bloccati. (Nessuna app può bloccare il pulsante POWER.)

### Un file

1. L'originale viene decompresso, la differenza applicata e il risultato controllato con il suo SHA-1, tutto in memoria.
2. Il risultato viene compresso di nuovo, decompresso un'altra volta e controllato di nuovo.
3. L'originale viene copiato in `SD:/wiiu/kopatch/backup/<stesso percorso>`, riletto e controllato. Un backup già presente viene usato solo se è questo originale. Il backup di qualcun altro non viene mai sovrascritto.
4. Il nuovo file viene scritto accanto a quello vecchio come `<file>.kptmp`, riletto e controllato. Riceve il proprietario, il gruppo e i permessi dell'originale.
5. Il vecchio file viene rinominato in `<file>.kpold`, il nuovo prende il nome vero, e `<file>.kpold` viene eliminato.

Così in ogni momento sulla console c'è o l'originale o il risultato finito. Se la corrente si interrompe a metà, l'installer trova i file `.kptmp` e `.kpold` al suo avvio successivo e ripara lo stato:

| Trovato | Significato | Riparazione |
|---|---|---|
| file + `.kptmp` | il nuovo file non era finito | eliminare `.kptmp` |
| solo `.kpold` | fermato tra le due rinominazioni | ridare a `.kpold` il nome vero |
| file + `.kpold` | il nuovo file è al suo posto | eliminare `.kpold` (se il file è danneggiato e `.kpold` è un file noto: rimettere `.kpold`) |
| solo `.kptmp` | il file manca, resta solo la nuova copia | usare `.kptmp` se è il risultato, altrimenti copiare il backup |

Ogni passaggio viene scritto in `SD:/wiiu/kopatch/log.txt`.

### Il ripristino

**X: Restore from backup** (ripristina dal backup) riscrive i backup nello stesso modo sicuro, ma solo sopra i file che questo pacchetto riconosce come suo risultato. Un file che nel frattempo è cambiato (per esempio con un aggiornamento del sistema) non viene sovrascritto con un vecchio backup. I backup non vengono eliminati.

Se è installato il plugin del carattere su SD `kopatch-font.wps`, il ripristino propone anche di disattivarlo: dopo un ripristino senza errori rinomina il file in `kopatch-font.wps.off`. Aroma carica solo i file `.wps`, e solo all'avvio della console. Un'installazione successiva propone di riattivarlo. Questi due nomi sono gli unici file sulla scheda SD che l'installer rinomina.

### Perché bisogna togliere la corrente

La console carica i suoi caratteri di sistema in memoria all'avvio, e le app li prendono da lì. Un nuovo `CafeStd.ttf` viene quindi usato solo dopo un riavvio. Sulla console provata è apparso solo dopo aver scollegato il cavo di alimentazione, ed è per questo che la guida lo chiede. L'installer confronta lo SHA-1 del carattere in memoria con il file e mostra se il nuovo carattere è in uso.

## 7. Senza modificare la console: kopatch-font

Il plugin di Aroma `kopatch-font.wps` lavora solo in memoria:

- **Carattere.** Le app ottengono il carattere standard con `OSGetSharedData`. Il plugin risponde invece con una copia di `SD:/wiiu/kopatch/CafeStd.ttf`, se quel file è un carattere completo da 100 KB a 16 MB e non è proprio il carattere che la console ha già.
- **Caratteri cinesi.** Un carattere con i caratteri cinesi (`CafeStd-cn.ttf`) viene dato solo al software di sistema (ID dei titoli `00050010…` e `00050030…`), mai ai giochi: con esso, un gioco ha perso gli spazi tra le parole inglesi. Per impostazione predefinita viene usato solo quando l'inserimento in cinese è attivato nella nostra Tastiera multilingue, un programma separato.
- **Nomi.** Quando il menu Wii U, il Registro attività o un'altra app legge `meta.xml` o il database delle icone del menu, i nomi in `SD:/wiiu/kopatch/names.txt` sostituiscono i nomi delle app di sistema.

Senza il plugin tutto è come prima. Il file del carattere non è nel download: ognuno lo crea con `tools/font_merge.py` a partire dai caratteri della propria console.

## 8. GamePad in coreano

Il GamePad disegna da solo alcune schermate, senza la console: il Telecomando TV, l'Avvio rapido e alcune guide, come quella sulla ricezione delle notifiche. Le loro immagini sono salvate nel GamePad, un set per la sua lingua. La console ha una copia del set di ogni lingua, `lang_NN.bin` (titoli `0005001010044000`, `…4100`, `…4200`), e la invia al GamePad quando la lingua cambia.

GamePad in coreano segue la stessa strada:

1. Legge il `lang_NN.bin` della console per la lingua del GamePad e applica la patch `ko_NN.kpd` dalla scheda SD. La patch è una differenza XOR (formato KOGP 1). Senza il file della console non è nessuna immagine.
2. L'originale e il risultato devono avere lo SHA-256 che l'app conosce (13 lingue, versione dei dati della lingua 0x1702). Il file viene controllato anche all'interno: l'intestazione, un CRC32 per ogni blocco, la tabella e le immagini. **Nel dubbio, si ferma senza scrivere.**
3. Il GamePad deve indicare la stessa versione, un livello della batteria di almeno 4 e il caricabatterie collegato. L'utente conferma staccando e ricollegando il caricabatterie, e poi premendo tre pulsanti mostrati sulla TV, perché lo schermo del GamePad si spegne durante la ricezione.
4. La funzione propria della console per il cambio di lingua invia il file (circa tre minuti). In caso di errore, disconnessione o tempo scaduto, l'app si ferma e non riprova da sola.
5. Subito prima che i nuovi dati vengano attivati, il GamePad viene letto di nuovo. Dopo il cambio, l'app controlla che il GamePad usi ora l'altro suo banco di memoria.

Un dettaglio: se i primi quattro byte del file (lingua, versione e un ultimo byte) sono uguali a quelli del GamePad, il sistema non invia nulla. Per questo l'app cambia solo quell'ultimo byte, mettendoci il numero dell'operazione. La console non lo legge né come lingua né come versione.

**원본으로 되돌리기** (torna all'originale) invia allo stesso modo il `lang_NN.bin` originale della console. Il firmware del GamePad non viene mai toccato. Ma se durante la scrittura dei dati della lingua si perde l'alimentazione o la connessione, le schermate del GamePad potrebbero restare danneggiate, e potrebbe non esserci un modo ufficiale per ripararle. L'app è stata provata con un solo GamePad.

## 9. Cosa non viene modificato

La lingua e la regione della console, gli utenti, i Mii e i dati di salvataggio, i giochi, la vWii, il carattere coreano `CafeKr.ttf` e il firmware del GamePad. Cosa viene modificato e come annullarlo è elencato nel [README](../readme/it.md#cosa-viene-modificato).

## Dove trovarlo nel codice sorgente

| Argomento | File |
|---|---|
| testi in MSBT, SARC, pack | `tools/msbt.py`, `tools/container.py`, `tools/build_pack.py`, `tools/apps.py` |
| testo che non ci sta, altri controlli | `tools/fitcheck.py`, `tools/trcheck.py`, `tools/lint.py` |
| carattere | `tools/font_merge.py` |
| immagini | `tools/build_images.py`, `tools/texture.py`, `tools/masters.py` |
| manuali | `tools/manual.py` |
| builder del pacchetto | `tools/kpkg.py`, `tools/kpkg_diff.py`, `tools/kpkg_wrap.py` |
| applicare, controllare, fare il backup, ripristinare, riparare | `engine/src/install.c`, `engine/src/diff.c`, `engine/src/wrap.c` |
| schermate dell'installer e chiamate alla console | `homebrew/src/ui.c`, `homebrew/src/platform_wiiu.c` |
| GamePad in coreano | `homebrew/gamepad-write/core/langcore.c`, `homebrew/gamepad-write/source/pad.c` |
| plugin del carattere su SD | `sdfont/src/main.cpp` |
