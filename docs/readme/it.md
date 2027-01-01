[English](../../README.md) · [한국어](ko.md) · [日本語](ja.md) · [简体中文](zh_cn.md) · [繁體中文](zh_tw.md) · [Français](fr.md) · [Deutsch](de.md) · **Italiano** · [Español](es.md) · [Português](pt.md) · [Nederlands](nl.md) · [Русский](ru.md)

# Patch coreana per Wii U

La Wii U non è mai stata venduta in Corea, quindi il suo software di sistema non è disponibile in coreano. Questa patch mostra in coreano il software di sistema delle console giapponesi, americane ed europee: il menu Wii U, le Impostazioni della console, le Impostazioni utente, il Filtro famiglia, la Lista amici, Miiverse, Nintendo eShop, il menu HOME e altro. Può anche mettere immagini in coreano sullo schermo del Wii U GamePad.

> [!CAUTION]
> **Il coreano sullo schermo del GamePad comporta un rischio.** Vengono scritte le immagini della lingua del GamePad, non il suo firmware. Ma se durante la scrittura si perde l'alimentazione o la connessione, lo schermo del GamePad potrebbe restare danneggiato, e potrebbe non esserci un modo ufficiale per ripararlo. L'app conserva le immagini originali della console e può riscriverle in qualsiasi momento. È stata provata su una console vera con **un solo GamePad**. Usala a tuo rischio. Vedi [GamePad in coreano](#gamepad-in-coreano).
>
> **Se si rompe, l'unica riparazione nota è un intervento hardware:** aprire il GamePad, saldare sul chip flash (Micron 25Q256A) o dissaldarlo, e riscrivere la flash con un programmatore SPI. Usalo solo se lo accetti. Riferimenti: [WiiUBrew: GamePad](https://wiiubrew.org/wiki/GamePad) · [GBAtemp: Gamepad repair guide / tools](https://gbatemp.net/threads/idea-gamepad-repair-guide-tools.665684/) · [Kuribo64: WiiU gamepad haxing](https://kuribo64.net/board/thread.php?pid=79544) · [NESdev: Hacking the Wii U Gamepad](https://forums.nesdev.org/viewtopic.php?t=25464)

> [!IMPORTANT]
> **Provata su una console vera: solo una Wii U giapponese** (sistema 5.5.5 J, Aroma nella build del 2026-07-04, un GamePad). Le console americane ed europee sono state controllate **solo su PC** (Cemu 2.6, e installazione e ripristino della patch su copie dei file originali). **Non sono state provate su una console vera.** Vedi [Cosa è stato provato](#cosa-è-stato-provato).

## Immagini

Su una Wii U giapponese vera, catturate con una scheda di acquisizione:

| Menu Wii U | Menu HOME |
|---|---|
| ![Menu Wii U](../images/real-wiiu-menu.png) | ![Menu HOME](../images/real-home-menu.png) |
| **Impostazioni della console** | **Impostazioni utente** |
| ![Impostazioni della console](../images/real-system-settings.png) | ![Impostazioni utente](../images/real-user-settings.png) |
| **Registro attività** | **Registro attività, un giorno** |
| ![Registro attività](../images/real-daily-log-month.png) | ![Registro attività, un giorno](../images/real-daily-log-day.png) |
| **Lista amici** | **Gestione download** |
| ![Lista amici](../images/real-friend-list.png) | ![Gestione download](../images/real-download-management.png) |
| **Miiverse** (su un server sostitutivo) | |
| ![Miiverse](../images/real-miiverse.png) | |

L'ID Nintendo Network in due immagini è sfocato. I nomi dei giochi e delle community restano come sono.

Foto del GamePad vero con **GamePad in coreano**:

| Telecomando TV | Avvio rapido, con il nome di un gioco |
|---|---|
| ![Telecomando TV](../images/gamepad-tv-remote.jpg) | ![Avvio rapido, con il nome di un gioco](../images/gamepad-quick-start-name.jpg) |
| **Impostazioni dell'avvio rapido** | **Guida all'avvio rapido (1)** |
| ![Impostazioni dell'avvio rapido](../images/gamepad-quick-start-settings.jpg) | ![Guida all'avvio rapido (1)](../images/gamepad-quick-start-guide-1.jpg) |
| **Guida all'avvio rapido (2)** | **Guida alla ricezione delle notifiche** |
| ![Guida all'avvio rapido (2)](../images/gamepad-quick-start-guide-2.jpg) | ![Guida alla ricezione delle notifiche](../images/gamepad-notifications-guide.jpg) |

Software di sistema americano ed europeo nell'**emulatore Cemu** (non una console vera):

| | Americano | Europeo |
|---|---|---|
| Impostazioni della console (schermo del GamePad) | ![Impostazioni della console americane](../images/emu-settings-usa.png) | ![Impostazioni della console europee](../images/emu-settings-eur.png) |
| Filtro famiglia | ![Filtro famiglia americano](../images/emu-parental-controls-usa.png) | ![Filtro famiglia europeo](../images/emu-parental-controls-eur.png) |
| Informazioni per la salute e la sicurezza | ![Informazioni per la salute e la sicurezza americane](../images/emu-health-and-safety-usa.png) | ![Informazioni per la salute e la sicurezza europee](../images/emu-health-and-safety-eur.png) |

Le schermate dell'installer **Korean Patch**. Le due schermate iniziali sono state catturate sulla stessa Wii U giapponese dopo l'installazione della patch (283 file su una console giapponese). Le altre non sono foto: sono state disegnate su un PC dal codice di disegno dell'installer stesso (`homebrew/src/gfx.cpp`, con il programma di prova in `homebrew/host_stub/`) e con i caratteri di una console, con un breve elenco di esempio di 11 file (il pacchetto vero ne ha 697):

| Schermata iniziale | Schermata iniziale, in inglese (pulsante −) |
|---|---|
| ![Schermata iniziale](../images/real-installer-main-ko.png) | ![Schermata iniziale, in inglese](../images/real-installer-main-en.png) |
| **Tieni premuto A per iniziare** | **Tieni premuto A per iniziare, in inglese** |
| ![Tieni premuto A per iniziare](../images/installer-confirm-ko.png) | ![Tieni premuto A per iniziare, in inglese](../images/installer-confirm-en.png) |
| **Durante la scrittura** | **Ripristino, con il plugin del carattere su SD** |
| ![Durante la scrittura](../images/installer-progress-ko.png) | ![Ripristino, con il plugin del carattere su SD](../images/installer-restore-ko.png) |
| **Finito** | **Finito, in inglese** |
| ![Finito](../images/installer-report-ko.png) | ![Finito, in inglese](../images/installer-report-en.png) |

> [!WARNING]
> **Questa patch sostituisce file di sistema della console**: il carattere di sistema e i file dei messaggi delle app di sistema. Se un file è sbagliato, il menu Wii U potrebbe non avviarsi più. Prima di installare, fai un backup della console (NAND e, se puoi, MLC) e prepara un modo per ripararla che funzioni anche senza il menu Wii U, per esempio [UDPIH](https://github.com/GaryOderNichts/udpih) con [recovery_menu](https://github.com/GaryOderNichts/recovery_menu).

> [!NOTE]
> **In questo repository non ci sono file di Nintendo.** Contiene i testi in coreano, le differenze tra le immagini in coreano e le immagini proprie della console, e gli strumenti. Il download contiene i programmi e le differenze tra i file originali della console e i file in coreano. I file in coreano vengono creati sulla tua console a partire dai suoi stessi file.

## Cosa fa

- **Software di sistema in coreano**: menu Wii U, Impostazioni della console, Filtro famiglia, Impostazioni utente, Registro attività, Notifiche, Lista amici, menu HOME, schermate di errore e nomi delle app, e le app incluse Editor Mii, Trasferimento dati, Aggiornamento della console, Gestione download, Browser Internet, Nintendo eShop, Miiverse, Impostazioni account e Wii U Chat
- **Una traduzione nuova.** Segue i termini e lo stile del 3DS coreano ufficiale di Nintendo, come se Nintendo avesse pubblicato la Wii U in Corea. Non sono state usate traduzioni o caratteri delle patch coreane di altre persone
- **Lettere coreane**: tutte le 11.172 sillabe hangul del carattere coreano già presente su ogni Wii U (`CafeKr.ttf`) vengono aggiunte al carattere di sistema standard (`CafeStd.ttf`), così si vedono anche i nomi e i nickname scritti in coreano
- **Coreano nelle immagini**: i loghi di caricamento di Miiverse, Nintendo eShop e Browser Internet, la schermata iniziale del Trasferimento dati e le immagini guida sulla TV delle Impostazioni della console e delle Impostazioni utente
- **Console giapponesi, americane ed europee**. Il coreano viene mostrato qualunque sia la lingua impostata sulla console
- **Due modi d'uso**: installarla sulla console con l'app di installazione, oppure caricare il carattere coreano e i nomi delle app dalla scheda SD con il plugin `kopatch-font` (sulla console non viene scritto nulla)
- **GamePad in coreano** (facoltativo): immagini in coreano sullo schermo del GamePad, e ritorno alle immagini originali con un solo pulsante
- I termini di utilizzo restano nella lingua originale (una traduzione non ha valore legale). I loro titoli, i pulsanti e i menu che li aprono sono in coreano

## Installazione in breve

1. Serve una Wii U giapponese, americana o europea con [Aroma](https://wiiu.hacks.guide/aroma/getting-started) e una scheda SD formattata in FAT32 con circa 1 GB libero.
2. Fai un backup della console e prepara un modo per ripararla (vedi sopra).
3. Scarica lo zip da **Releases** e copia la cartella `wiiu` nella cartella principale della scheda SD. Contiene:
   - `wiiu/apps/kopatch.wuhb`: l'installer **Korean Patch**. Contiene anche **GamePad in coreano**
   - `wiiu/apps/kopatch-backup.wuhb`: **Korean Patch Backup**, che copia i file della console sostituiti dalla patch in `wiiu/kopatch/console-backup-N` sulla scheda SD. Si limita a leggere la console
   - `wiiu/apps/kopatch-gamepad.wuhb`: **GamePad Check**, che legge soltanto (vedi sotto)
   - `wiiu/kopatch/`: il pacchetto (`manifest.txt` e `diffs/`) per tutte e tre le regioni, `backup-list.txt` per Korean Patch Backup e `gamepad/ko_00.kpd` … `ko_12.kpd` per GamePad in coreano
4. Avvia la Wii U con Aroma. Se vuoi, avvia prima **Korean Patch Backup** e conserva la sua cartella sul tuo PC.
5. Apri **Korean Patch** dal menu Wii U.
6. Controlla l'elenco, premi **A** e tieni premuto **A** per tre secondi per iniziare. Non spegnere la console e non togliere la scheda SD finché non ha finito.
7. Quando finisce senza problemi, premi **B** per tornare al menu Wii U. Spegni la console con il pulsante POWER, scollega il cavo di alimentazione, aspetta 10 secondi, ricollegalo e accendi la console. Sulla console provata, il nuovo carattere è apparso solo dopo aver scollegato l'alimentatore, quindi non saltare questo passaggio.

L'installer controlla ogni file prima di modificarlo. Se un file non è l'originale che si aspetta (un'altra regione, un'altra versione del sistema, un'altra patch), non installa nulla e ti dice perché. L'installer conserva un backup degli originali in `wiiu/kopatch/backup/`; **X: Restore from backup** (ripristina dal backup) li rimette al loro posto. Non eliminare questa cartella. Se il plugin `kopatch-font.wps` è sulla scheda SD, il ripristino propone anche di disattivarlo (**Y**, sì per impostazione predefinita): lo rinomina in `kopatch-font.wps.off`, e la modifica vale dopo un riavvio. Un'installazione successiva propone di riattivarlo. Le schermate dell'installer sono in coreano; il pulsante − le passa all'inglese. I file modificati da un'altra patch vengono copiati in `wiiu/kopatch/backup-other/`. Se premi **X** nella schermata di installazione, l'installer scarica gli originali dal server Nintendo, li rimette a posto e installa. Il ripristino fa lo stesso per i file senza backup (serve Internet; non ancora provato su una console vera).

### Senza modificare la console: plugin del carattere su SD

Lo zip contiene anche la cartella `optional-sd-font-plugin`. Il plugin di Aroma `kopatch-font.wps` (da mettere in `wiiu/environments/aroma/plugins/`) dà alle app il carattere `wiiu/kopatch/CafeStd.ttf` dalla scheda SD al posto del carattere della console, e sostituisce i nomi delle app di sistema con i nomi in `wiiu/kopatch/names.txt`. Non scrive nulla sulla console. Senza il plugin, tutto è come prima.

- **Il file del carattere non è nel download.** Crealo su un PC a partire dai caratteri della tua console: copia `CafeStd.ttf` e `CafeKr.ttf` da `storage_mlc/sys/title/0005001b/10042400/content/` della tua console (per esempio via FTP), poi esegui `python tools/font_merge.py --std CafeStd.ttf --kr CafeKr.ttf --out CafeStd-ko.ttf` (Python 3.11 e `pip install fonttools`) e copia il risultato sulla scheda SD come `wiiu/kopatch/CafeStd.ttf`.
- Se quel file è esattamente il carattere che la console ha già (per esempio dopo aver installato la patch), il plugin non sostituisce nulla.
- **Caratteri cinesi** (per il testo scritto con una tastiera cinese, come i nomi delle cartelle): crea `wiiu/kopatch/CafeStd-cn.ttf` allo stesso modo, aggiungendo `--cn CafeCn.ttf` (dalla stessa cartella). L'impostazione del plugin **Chinese characters** decide quando viene usato: *with the Chinese keyboard* (predefinito: solo quando un plugin separato di tastiera multilingue ha attivato l'inserimento in cinese in `wiiu/ukbd_settings.txt`), *off* oppure *on*. La modifica vale dal successivo avvio della console. Questo carattere viene dato solo al software di sistema, mai ai giochi: con esso, un gioco (Wii Sports Club) ha perso gli spazi tra le parole inglesi.

## GamePad in coreano

> [!WARNING]
> - Vengono scritte le **immagini della lingua** del GamePad. Il firmware del GamePad non viene toccato.
> - Se durante la scrittura si perde l'alimentazione o la connessione con il GamePad, lo schermo del GamePad potrebbe restare danneggiato. **Potrebbe non esserci un modo ufficiale per ripararlo.**
> - Il file in coreano viene creato sulla console a partire dal suo stesso file di immagini, ed entrambi vengono confrontati con valori noti prima di inviare qualsiasi cosa. **원본으로 되돌리기** (torna all'originale) riscrive in qualsiasi momento le immagini originali della console.
> - È stato provato su una console vera con **un solo GamePad**.
> - Usalo a tuo rischio.

1. Se vuoi, avvia prima **GamePad Check** (`kopatch-gamepad.wuhb`). L'app legge soltanto e salva ciò che il GamePad comunica e le copie dei dati del GamePad presenti nella console in una nuova cartella `wiiu/kopatch/gamepad-backup-N` sulla scheda SD.
2. Assicurati che `wiiu/kopatch/gamepad/` sulla scheda SD contenga il file per la lingua del tuo GamePad (`ko_NN.kpd`; lo zip li contiene tutti e 13).
3. Apri **Korean Patch** e premi **+** (**+: 게임패드 한국어**, GamePad in coreano). Il pulsante c'è quando l'installer può mostrare il coreano, cioè dopo aver installato la patch oppure con il plugin del carattere su SD.
4. Scegli **한국어로 바꾸기** (passa al coreano). L'app controlla il caricabatterie (staccalo, premi A, ricollegalo), poi la TV: lo schermo del GamePad si spegne durante la scrittura, quindi i passaggi vengono mostrati sulla TV. Premi i tre pulsanti che la TV mostra. Poi inizia la scrittura.
5. La scrittura dura circa tre minuti. Tieni il GamePad vicino alla console, lascia il caricabatterie collegato e non spegnere nulla.
6. **원본으로 되돌리기** (torna all'originale) riscrive allo stesso modo le immagini originali della console.

Vengono accettati solo i GamePad i cui dati della lingua hanno la versione che l'app conosce (0x1702). Se si cambia la lingua della console, il GamePad riceve di nuovo le immagini originali della console. In quel caso ripeti l'operazione. Se un risultato non è sicuro, riavvia la console e apri di nuovo l'app: mostra quali immagini ha ora il GamePad. Tutto viene scritto in `wiiu/kopatch/gamepad/log.txt`.

## Cosa viene modificato

| Dove | Cosa | Come annullare |
|---|---|---|
| Memoria della console (MLC), con l'installer | il carattere di sistema `CafeStd.ttf`, i file dei messaggi, i nomi delle app (`meta.xml`), i manuali e alcuni file di immagini delle app di sistema. L'elenco esatto è in `manifest.txt` | **X: Restore from backup** (ripristina dal backup) nell'installer, oppure ricopiare i file da `wiiu/kopatch/backup/` |
| Scheda SD, `wiiu/kopatch/` | il pacchetto, il backup degli originali, `log.txt` | eliminarla **dopo** il ripristino |
| Scheda SD, `wiiu/environments/aroma/plugins/` (solo con il plugin) | `kopatch-font.wps` | eliminare il file, oppure disattivarlo con **X: Restore from backup** (lo rinomina in `kopatch-font.wps.off`) |
| GamePad (solo con GamePad in coreano) | le sue immagini della lingua | **원본으로 되돌리기** (torna all'originale) |

Non vengono modificati: lingua e regione della console, utenti, Mii e dati di salvataggio, giochi, vWii (modalità Wii), il carattere coreano `CafeKr.ttf` e il firmware del GamePad.

Se `CafeStd.ttf` è il font coreano di una vecchia patch amatoriale del 2022, il programma di installazione lascia quel font così com'è e installa il resto; anche il ripristino lascia quel font invariato.

Se la console si ferma a metà dell'installazione, nella maggior parte dei casi sulla console resta comunque un file completo, e l'installer fa pulizia al suo avvio successivo. Se il menu Wii U non si avvia, usa il tuo strumento di riparazione e il backup sulla scheda SD. [docs/INSTALL.md](../INSTALL.md) (in coreano) spiega in dettaglio i rischi, i file più importanti e la riparazione.

## Cosa è stato provato

> [!IMPORTANT]
> L'installer della v1.1 non è stato avviato su una console vera. I risultati su console vera qui sotto sono della v1.0.

| Console | Sistema | Homebrew | Cosa è stato provato |
|---|---|---|---|
| Wii U, Giappone, con un GamePad | 5.5.5 J | Aroma, build del 2026-07-04 | sulla console vera: l'installer (tutti i file della patch, installati in più passaggi), Korean Patch Backup, GamePad Check, GamePad in coreano (passaggio al coreano e ritorno all'originale) e il plugin del carattere su SD (menu Wii U, e Wii Sports Club con l'impostazione predefinita) |
| Cemu 2.6 su PC, file di sistema americani ed europei | i più recenti dal server degli aggiornamenti di Nintendo | nessuno | le schermate in coreano del software di sistema; installazione e ripristino del pacchetto su copie dei file originali (i file ripristinati erano identici agli originali) |

Il download è stato creato dopo queste prove, con gli stessi strumenti e le stesse traduzioni, più alcune correzioni successive della traduzione. Nel suo insieme è stato controllato solo su PC.

**Nient'altro è stato provato su una console vera.** In particolare:

- le console americane ed europee. Sono state controllate solo su PC
- GamePad diversi da quello provato
- altre versioni del sistema e altre versioni di Aroma

Il menu Wii U stesso non si avvia in Cemu (errore 157-9999), quindi è stato controllato solo sulla console giapponese vera.

Se la provi su un'altra console, apri una issue e racconta com'è andata.

## Nessun file di Nintendo

Né questo repository né il download contengono programmi, caratteri o file interi di Nintendo. La patch contiene i testi in coreano e le differenze rispetto ai file propri della console, e servono solo insieme a quei file. Ogni file originale viene controllato prima dell'uso e ogni risultato dopo. Non condividere i file creati sulla tua console, i tuoi backup o i dati del GamePad (`eeprom.bin` appartiene al tuo GamePad), e non allegarli alle issue.

## Come funziona

Come la patch viene creata dai file della tua console, come l'installer sostituisce i file di sistema in modo sicuro e come funzionano GamePad in coreano e il plugin del carattere su SD.

**[Leggi come funziona](../how-it-works/it.md)**

## Per gli sviluppatori

| Cartella | Contenuto |
|---|---|
| `translations/` | i testi in coreano (etichetta giapponese → coreano), il glossario, le ricette e le differenze per le immagini |
| `tools/` | creazione della patch dai tuoi file originali, i controlli (testo troppo lungo, tag, stile), la creazione del pacchetto, la creazione del carattere |
| `engine/` | il motore dell'installer in C: differenze, controlli, backup e ripristino |
| `homebrew/` | l'installer con GamePad in coreano, Korean Patch Backup e GamePad Check (Aroma, `.wuhb`) |
| `sdfont/` | il plugin del carattere su SD `kopatch-font` (Aroma, `.wps`) |
| `tests/` | test da eseguire su PC |

Come compilare: [docs/DEVELOPMENT.md](../DEVELOPMENT.md) e [docs/BUILD-PACKAGE.md](../BUILD-PACKAGE.md) (in coreano). Lo strumento che ha creato le immagini in coreano del GamePad non è in questo repository; i file `ko_NN.kpd` sono nel download.

## Crediti

- Il codice e la documentazione di questo repository sono stati scritti con Claude (Anthropic) usando Claude Code. Vedi [CREDITS.md](../../CREDITS.md).
- Termini e stile seguono il 3DS coreano ufficiale di Nintendo.
- La scrittura a mano in un'immagine (la foto di Wii U Chat nelle Impostazioni utente) usa Nanum Pen Script (NAVER, SIL Open Font License 1.1). Il carattere stesso non è incluso.

## Licenza

[MIT License](../../LICENSE). I programmi del download contengono anche librerie con le proprie licenze: vedi [THIRD_PARTY.md](../../THIRD_PARTY.md).

Questo è un progetto amatoriale non ufficiale di hamsterb0t. Non è prodotto né supportato da Nintendo. Wii U, Wii U GamePad, Miiverse e Nintendo eShop sono marchi di Nintendo. Usalo a tuo rischio e conserva un backup.
