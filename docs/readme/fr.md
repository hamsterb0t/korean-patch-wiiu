[English](../../README.md) · [한국어](ko.md) · [日本語](ja.md) · [简体中文](zh_cn.md) · [繁體中文](zh_tw.md) · **Français** · [Deutsch](de.md) · [Italiano](it.md) · [Español](es.md) · [Português](pt.md) · [Nederlands](nl.md) · [Русский](ru.md)

# Patch coréen pour Wii U

La Wii U n'a jamais été vendue en Corée, donc son logiciel système n'existe pas en coréen. Ce patch affiche en coréen le logiciel système des consoles japonaises, américaines et européennes : le menu Wii U, les Paramètres de la console, les Paramètres d'utilisateur, le Contrôle parental, la Liste d'amis, Miiverse, le Nintendo eShop, le menu HOME, etc. Il peut aussi mettre des images en coréen sur l'écran du Wii U GamePad.

> [!CAUTION]
> **Le coréen sur l'écran du GamePad comporte un risque.** Cette fonction écrit les images de langue du GamePad, pas son firmware. Mais si l'alimentation ou la connexion est coupée pendant l'écriture, l'écran du GamePad peut rester endommagé, et il n'existe peut-être aucun moyen officiel de le réparer. L'application garde les images d'origine de la console et peut les réécrire à tout moment. Elle a été testée sur une vraie console avec **un seul GamePad**. Utilisez-la à vos propres risques. Voir [GamePad en coréen](#gamepad-en-coréen).
>
> **En cas de panne, la seule réparation connue est matérielle :** ouvrir le GamePad, souder sur sa puce flash (Micron 25Q256A) ou la dessouder, puis réécrire la flash avec un programmateur SPI. N'utilisez le coréen sur le GamePad que si vous l'acceptez. Références : [WiiUBrew: GamePad](https://wiiubrew.org/wiki/GamePad) · [GBAtemp: Gamepad repair guide / tools](https://gbatemp.net/threads/idea-gamepad-repair-guide-tools.665684/) · [Kuribo64: WiiU gamepad haxing](https://kuribo64.net/board/thread.php?pid=79544) · [NESdev: Hacking the Wii U Gamepad](https://forums.nesdev.org/viewtopic.php?t=25464)

> [!IMPORTANT]
> **Testé sur une vraie console : une seule Wii U japonaise** (système 5.5.5 J, Aroma dans sa version du 2026-07-04, un GamePad). Les consoles américaines et européennes ont été vérifiées **uniquement sur PC** (Cemu 2.6, ainsi que l'installation et la restauration du patch sur des copies des fichiers d'origine). **Elles n'ont pas été testées sur une vraie console.** Voir [Ce qui a été testé](#ce-qui-a-été-testé).

## Images

Sur une vraie Wii U japonaise, capturées avec une carte d'acquisition :

| Menu Wii U | Menu HOME |
|---|---|
| ![Menu Wii U](../images/real-wiiu-menu.png) | ![Menu HOME](../images/real-home-menu.png) |
| **Paramètres de la console** | **Paramètres d'utilisateur** |
| ![Paramètres de la console](../images/real-system-settings.png) | ![Paramètres d'utilisateur](../images/real-user-settings.png) |
| **Journal** | **Journal, un jour** |
| ![Journal](../images/real-daily-log-month.png) | ![Journal, un jour](../images/real-daily-log-day.png) |
| **Liste d'amis** | **Gestion des téléchargements** |
| ![Liste d'amis](../images/real-friend-list.png) | ![Gestion des téléchargements](../images/real-download-management.png) |
| **Miiverse** (sur un serveur de remplacement) | |
| ![Miiverse](../images/real-miiverse.png) | |

L'identifiant Nintendo Network est flouté sur deux images. Les noms des jeux et des communautés restent tels quels.

Photos du vrai GamePad avec **GamePad en coréen** :

| Télécommande TV | Démarrage rapide, avec le nom d'un jeu |
|---|---|
| ![Télécommande TV](../images/gamepad-tv-remote.jpg) | ![Démarrage rapide, avec le nom d'un jeu](../images/gamepad-quick-start-name.jpg) |
| **Paramètres du démarrage rapide** | **Guide du démarrage rapide (1)** |
| ![Paramètres du démarrage rapide](../images/gamepad-quick-start-settings.jpg) | ![Guide du démarrage rapide (1)](../images/gamepad-quick-start-guide-1.jpg) |
| **Guide du démarrage rapide (2)** | **Guide de réception des notifications** |
| ![Guide du démarrage rapide (2)](../images/gamepad-quick-start-guide-2.jpg) | ![Guide de réception des notifications](../images/gamepad-notifications-guide.jpg) |

Logiciel système américain et européen dans l'**émulateur Cemu** (pas une vraie console) :

| | Américain | Européen |
|---|---|---|
| Paramètres de la console (écran du GamePad) | ![Paramètres de la console, version américaine](../images/emu-settings-usa.png) | ![Paramètres de la console, version européenne](../images/emu-settings-eur.png) |
| Contrôle parental | ![Contrôle parental, version américaine](../images/emu-parental-controls-usa.png) | ![Contrôle parental, version européenne](../images/emu-parental-controls-eur.png) |
| Informations sur la santé et la sécurité | ![Informations sur la santé et la sécurité, version américaine](../images/emu-health-and-safety-usa.png) | ![Informations sur la santé et la sécurité, version européenne](../images/emu-health-and-safety-eur.png) |

Les écrans de l'installateur **Korean Patch**. Les deux écrans d'accueil ont été capturés sur la même Wii U japonaise après l'installation du patch (283 fichiers sur une console japonaise). Les autres ne sont pas des photos : ils ont été dessinés sur un PC par le propre code de dessin de l'installateur (`homebrew/src/gfx.cpp`, avec le programme de test dans `homebrew/host_stub/`) et les polices d'une console, avec une courte liste d'exemple de 11 fichiers (le vrai paquet en a 697) :

| Écran d'accueil | Écran d'accueil, en anglais (bouton −) |
|---|---|
| ![Écran d'accueil](../images/real-installer-main-ko.png) | ![Écran d'accueil, en anglais](../images/real-installer-main-en.png) |
| **Maintenir A pour commencer** | **Maintenir A pour commencer, en anglais** |
| ![Maintenir A pour commencer](../images/installer-confirm-ko.png) | ![Maintenir A pour commencer, en anglais](../images/installer-confirm-en.png) |
| **Pendant l'écriture** | **Restauration, avec le plugin de police sur SD** |
| ![Pendant l'écriture](../images/installer-progress-ko.png) | ![Restauration, avec le plugin de police sur SD](../images/installer-restore-ko.png) |
| **Terminé** | **Terminé, en anglais** |
| ![Terminé](../images/installer-report-ko.png) | ![Terminé, en anglais](../images/installer-report-en.png) |

> [!WARNING]
> **Ce patch remplace des fichiers système de la console** : la police du système et les fichiers de messages des applications système. Si un fichier est incorrect, le menu Wii U risque de ne plus démarrer. Avant l'installation, faites une sauvegarde de la console (la NAND, et la MLC si possible) et préparez un moyen de réparation qui fonctionne même sans le menu Wii U, par exemple [UDPIH](https://github.com/GaryOderNichts/udpih) avec [recovery_menu](https://github.com/GaryOderNichts/recovery_menu).

> [!NOTE]
> **Ce dépôt ne contient aucun fichier de Nintendo.** Il contient les textes coréens, les différences entre les images coréennes et les images propres à la console, et les outils. Le téléchargement contient les programmes et les différences entre les fichiers d'origine de la console et les fichiers coréens. Les fichiers coréens sont créés sur votre console à partir de ses propres fichiers.

## Fonctions

- **Logiciel système en coréen** : menu Wii U, Paramètres de la console, Contrôle parental, Paramètres d'utilisateur, Journal, Notifications, Liste d'amis, menu HOME, écrans d'erreur et noms des applications, ainsi que les applications intégrées Éditeur Mii, Transfert de données, Mise à jour de la console, Gestion des téléchargements, Navigateur Internet, Nintendo eShop, Miiverse, Paramètres du compte et Wii U Chat
- **Une nouvelle traduction.** Elle suit les termes et le style de la 3DS coréenne officielle de Nintendo, comme si Nintendo avait sorti la Wii U en Corée. Aucune traduction ni police issue des patchs coréens d'autres personnes n'a été utilisée
- **Lettres coréennes** : les 11 172 syllabes hangul de la police coréenne déjà présente sur toutes les Wii U (`CafeKr.ttf`) sont ajoutées à la police système standard (`CafeStd.ttf`), donc les noms et pseudos saisis en coréen s'affichent aussi
- **Coréen dans les images** : les logos de chargement de Miiverse, du Nintendo eShop et du Navigateur Internet, l'écran de démarrage du Transfert de données, et les images de guide pour la télé dans les Paramètres de la console et les Paramètres d'utilisateur
- **Consoles japonaises, américaines et européennes**. Le coréen s'affiche quelle que soit la langue choisie sur la console
- **Deux façons de l'utiliser** : l'installer sur la console avec l'application d'installation, ou charger la police coréenne et les noms des applications depuis la carte SD avec le plugin `kopatch-font` (rien n'est écrit sur la console)
- **GamePad en coréen** (facultatif) : des images en coréen sur l'écran du GamePad, et retour aux images d'origine avec un seul bouton
- Les conditions d'utilisation restent dans la langue d'origine (une traduction n'a pas de valeur juridique). Leurs titres, leurs boutons et les menus qui les ouvrent sont en coréen

## Installation en bref

1. Il vous faut une Wii U japonaise, américaine ou européenne avec [Aroma](https://wiiu.hacks.guide/aroma/getting-started) et une carte SD formatée en FAT32 avec environ 1 Go d'espace libre.
2. Faites une sauvegarde de la console et préparez un moyen de réparation (voir plus haut).
3. Téléchargez le zip depuis **Releases** et copiez le dossier `wiiu` à la racine de la carte SD. Il contient :
   - `wiiu/apps/kopatch.wuhb` : l'installateur **Korean Patch**. Il contient aussi **GamePad en coréen**
   - `wiiu/apps/kopatch-backup.wuhb` : **Korean Patch Backup**, qui copie les fichiers de la console que le patch remplace dans `wiiu/kopatch/console-backup-N` sur la carte SD. Il ne fait que lire la console
   - `wiiu/apps/kopatch-gamepad.wuhb` : **GamePad Check**, qui ne fait que lire (voir plus bas)
   - `wiiu/kopatch/` : le paquet (`manifest.txt` et `diffs/`) pour les trois régions, `backup-list.txt` pour Korean Patch Backup, et `gamepad/ko_00.kpd` … `ko_12.kpd` pour GamePad en coréen
4. Démarrez la Wii U avec Aroma. Si vous le souhaitez, lancez d'abord **Korean Patch Backup** et conservez son dossier sur votre PC.
5. Ouvrez **Korean Patch** depuis le menu Wii U.
6. Vérifiez la liste, appuyez sur **A**, puis maintenez **A** pendant trois secondes pour lancer l'installation. N'éteignez pas la console et ne retirez pas la carte SD avant la fin.
7. Quand tout s'est terminé sans problème, appuyez sur **B** pour revenir au menu Wii U. Éteignez la console avec le bouton POWER, débranchez le câble d'alimentation, attendez 10 secondes, rebranchez-le et allumez la console. Sur la console testée, la nouvelle police n'est apparue qu'après avoir débranché l'adaptateur secteur : ne sautez donc pas cette étape.

L'installateur vérifie chaque fichier avant de le modifier. Si un fichier n'est pas l'original attendu (autre région, autre version du système, autre patch), il n'installe rien et vous dit pourquoi. L'installateur garde une sauvegarde des originaux dans `wiiu/kopatch/backup/` ; **X: Restore from backup** (restaurer la sauvegarde) les remet en place. Ne supprimez pas ce dossier. Si le plugin `kopatch-font.wps` est sur la carte SD, la restauration propose aussi de le désactiver (**Y**, oui par défaut) : il est renommé en `kopatch-font.wps.off`, ce qui prend effet après un redémarrage. Une installation ultérieure propose de le réactiver. Les écrans de l'installateur sont en coréen ; le bouton − les passe en anglais. Les fichiers modifiés par un autre patch sont copiés dans `wiiu/kopatch/backup-other/`. Si vous appuyez sur **X** à l'écran d'installation, l'installateur télécharge les originaux depuis le serveur de Nintendo, les remet en place puis installe. La restauration fait de même pour les fichiers sans sauvegarde (Internet requis ; pas encore essayé sur une vraie console).

### Sans modifier la console : le plugin de police sur SD

Le zip contient aussi le dossier `optional-sd-font-plugin`. Le plugin Aroma `kopatch-font.wps` (à placer dans `wiiu/environments/aroma/plugins/`) donne aux applications la police `wiiu/kopatch/CafeStd.ttf` de la carte SD à la place de la police de la console, et remplace les noms des applications système par ceux de `wiiu/kopatch/names.txt`. Il n'écrit rien sur la console. Sans le plugin, tout est comme avant.

- **Le fichier de police n'est pas dans le téléchargement.** Créez-le sur un PC à partir des polices de votre propre console : copiez `CafeStd.ttf` et `CafeKr.ttf` depuis `storage_mlc/sys/title/0005001b/10042400/content/` de votre console (par exemple par FTP), puis lancez `python tools/font_merge.py --std CafeStd.ttf --kr CafeKr.ttf --out CafeStd-ko.ttf` (Python 3.11 et `pip install fonttools`) et copiez le résultat sur la carte SD sous le nom `wiiu/kopatch/CafeStd.ttf`.
- Si ce fichier est exactement la police que la console a déjà (par exemple après l'installation du patch), le plugin ne remplace rien.
- **Caractères chinois** (pour le texte saisi avec un clavier chinois, comme les noms de dossiers) : créez `wiiu/kopatch/CafeStd-cn.ttf` de la même façon, en ajoutant `--cn CafeCn.ttf` (du même dossier). Le réglage du plugin **Chinese characters** décide quand elle est utilisée : *with the Chinese keyboard* (par défaut : seulement quand un plugin de clavier multilingue séparé a activé la saisie chinoise dans `wiiu/ukbd_settings.txt`), *off* ou *on*. Le changement prend effet au prochain démarrage de la console. Cette police n'est donnée qu'au logiciel système, jamais aux jeux : avec elle, un jeu (Wii Sports Club) a perdu les espaces entre les mots anglais.

## GamePad en coréen

> [!WARNING]
> - Cette fonction écrit les **images de langue** du GamePad. Elle ne touche pas au firmware du GamePad.
> - Si l'alimentation ou la connexion avec le GamePad est coupée pendant l'écriture, l'écran du GamePad peut rester endommagé. **Il n'existe peut-être aucun moyen officiel de le réparer.**
> - Le fichier coréen est créé sur la console à partir de son propre fichier d'images, et les deux fichiers sont comparés à des valeurs connues avant tout envoi. **원본으로 되돌리기** (Revenir à l'original) réécrit à tout moment les images d'origine de la console.
> - Elle a été testée sur une vraie console avec **un seul GamePad**.
> - Utilisez-la à vos propres risques.

1. Si vous le souhaitez, lancez d'abord **GamePad Check** (`kopatch-gamepad.wuhb`). Cette application ne fait que lire, et enregistre ce que le GamePad indique ainsi que les copies des données du GamePad présentes sur la console dans un nouveau dossier `wiiu/kopatch/gamepad-backup-N` de la carte SD.
2. Vérifiez que `wiiu/kopatch/gamepad/` sur la carte SD contient le fichier correspondant à la langue de votre GamePad (`ko_NN.kpd` ; le zip contient les 13).
3. Ouvrez **Korean Patch** et appuyez sur **+** (**+: 게임패드 한국어**, GamePad en coréen). Le bouton est présent quand l'installateur peut afficher le coréen, c'est-à-dire après l'installation du patch ou avec le plugin de police sur SD.
4. Choisissez **한국어로 바꾸기** (Passer au coréen). L'application vérifie le chargeur (débranchez-le, appuyez sur A, rebranchez-le), puis la télé : l'écran du GamePad s'éteint pendant l'écriture, donc les étapes s'affichent sur la télé. Appuyez sur les trois boutons indiqués sur la télé. L'écriture commence alors.
5. L'écriture prend environ trois minutes. Gardez le GamePad près de la console, le chargeur branché, et n'éteignez rien.
6. **원본으로 되돌리기** (Revenir à l'original) réécrit les images d'origine de la console de la même façon.

Seuls les GamePad dont les données de langue ont la version connue de l'application (0x1702) sont acceptés. Si la langue de la console est modifiée, le GamePad reçoit de nouveau les images d'origine de la console. Relancez alors l'opération. Si un résultat n'est pas certain, redémarrez la console et rouvrez l'application : elle indique quelles images le GamePad contient maintenant. Tout est noté dans `wiiu/kopatch/gamepad/log.txt`.

## Ce qui est modifié

| Emplacement | Contenu | Comment annuler |
|---|---|---|
| Mémoire de la console (MLC), avec l'installateur | la police système `CafeStd.ttf`, les fichiers de messages, les noms des applications (`meta.xml`), les modes d'emploi et quelques fichiers d'images des applications système. La liste exacte est dans `manifest.txt` | **X: Restore from backup** (restaurer la sauvegarde) dans l'installateur, ou recopier les fichiers de `wiiu/kopatch/backup/` |
| Carte SD, `wiiu/kopatch/` | le paquet, la sauvegarde des originaux, `log.txt` | le supprimer **après** la restauration |
| Carte SD, `wiiu/environments/aroma/plugins/` (uniquement avec le plugin) | `kopatch-font.wps` | supprimer le fichier, ou le désactiver avec **X: Restore from backup** (renommé en `kopatch-font.wps.off`) |
| GamePad (uniquement avec GamePad en coréen) | ses images de langue | **원본으로 되돌리기** (Revenir à l'original) |

Non modifiés : la langue et la région de la console, les utilisateurs, les Mii et les données de sauvegarde, les jeux, la vWii (mode Wii), la police coréenne `CafeKr.ttf` et le firmware du GamePad.

Si `CafeStd.ttf` est la police coréenne d'un ancien patch communautaire de 2022, l'installateur laisse cette police telle quelle et installe le reste ; la restauration laisse aussi cette police.

Si la console s'arrête au milieu de l'installation, un fichier complet reste dans la plupart des cas sur la console, et l'installateur fait le ménage à son démarrage suivant. Si le menu Wii U ne démarre pas, utilisez votre moyen de réparation et la sauvegarde de la carte SD. [docs/INSTALL.md](../INSTALL.md) (en coréen) explique en détail les risques, les fichiers les plus importants et la réparation.

## Ce qui a été testé

> [!IMPORTANT]
> L'installateur de la v1.1 n'a pas été lancé sur une vraie console. Les résultats sur console réelle ci-dessous sont ceux de la v1.0.

| Console | Système | Homebrew | Éléments testés |
|---|---|---|---|
| Wii U japonaise, avec un GamePad | 5.5.5 J | Aroma, version du 2026-07-04 | sur la vraie console : l'installateur (tous les fichiers du patch, installés en plusieurs étapes), Korean Patch Backup, GamePad Check, GamePad en coréen (passage au coréen et retour à l'original), et le plugin de police sur SD (menu Wii U, et Wii Sports Club avec le réglage par défaut) |
| Cemu 2.6 sur PC, fichiers système américains et européens | les plus récents du serveur de mise à jour de Nintendo | aucun | les écrans en coréen du logiciel système ; l'installation et la restauration du paquet sur des copies des fichiers d'origine (les fichiers restaurés étaient identiques aux originaux) |

Le téléchargement a été créé après ces tests, avec les mêmes outils et traductions, plus quelques corrections ultérieures de la traduction. Dans son ensemble, il n'a été vérifié que sur PC.

**Rien d'autre n'a été testé sur une vraie console.** Cela concerne notamment :

- les consoles américaines et européennes. Elles n'ont été vérifiées que sur PC
- d'autres GamePad que celui qui a été testé
- les autres versions du système, et les autres versions d'Aroma

Le menu Wii U lui-même ne démarre pas dans Cemu (erreur 157-9999), il n'a donc été vérifié que sur la vraie console japonaise.

Si vous l'essayez sur une autre console, merci d'ouvrir une issue pour dire comment cela s'est passé.

## Aucun fichier de Nintendo

Ni ce dépôt ni le téléchargement ne contiennent de programmes, de polices ou de fichiers complets de Nintendo. Le patch contient les textes coréens et les différences avec les fichiers propres à la console, et ils ne servent qu'avec ces fichiers. Chaque fichier d'origine est vérifié avant d'être utilisé, et chaque résultat l'est ensuite. Merci de ne pas partager les fichiers créés sur votre console, vos sauvegardes ni les données du GamePad (`eeprom.bin` appartient à votre GamePad), et de ne pas les joindre à des issues.

## Fonctionnement

Comment le patch est créé à partir des propres fichiers de votre console, comment l'installateur remplace les fichiers système en toute sécurité, et comment fonctionnent GamePad en coréen et le plugin de police sur SD.

**[Lire les explications](../how-it-works/fr.md)**

## Pour les développeurs

| Dossier | Contenu |
|---|---|
| `translations/` | les textes coréens (étiquette japonaise → coréen), le glossaire, les recettes et les différences pour les images |
| `tools/` | création du patch à partir de vos propres fichiers d'origine, les vérifications (débordement, balises, style), la création du paquet, la création de la police |
| `engine/` | le moteur de l'installateur en C : différences, vérifications, sauvegarde et restauration |
| `homebrew/` | l'installateur avec GamePad en coréen, Korean Patch Backup et GamePad Check (Aroma, `.wuhb`) |
| `sdfont/` | le plugin de police sur SD `kopatch-font` (Aroma, `.wps`) |
| `tests/` | tests à exécuter sur PC |

Compilation : [docs/DEVELOPMENT.md](../DEVELOPMENT.md) et [docs/BUILD-PACKAGE.md](../BUILD-PACKAGE.md) (en coréen). L'outil qui a créé les images coréennes du GamePad n'est pas dans ce dépôt ; les fichiers `ko_NN.kpd` sont dans le téléchargement.

## Crédits

- Le code et la documentation de ce dépôt ont été écrits avec Claude (Anthropic) au moyen de Claude Code. Voir [CREDITS.md](../../CREDITS.md).
- Les termes et le style suivent la 3DS coréenne officielle de Nintendo.
- L'écriture manuscrite d'une image (la photo de Wii U Chat dans les Paramètres d'utilisateur) utilise Nanum Pen Script (NAVER, SIL Open Font License 1.1). La police elle-même n'est pas incluse.

## Licence

[MIT License](../../LICENSE). Les programmes du téléchargement contiennent aussi des bibliothèques qui ont leurs propres licences : voir [THIRD_PARTY.md](../../THIRD_PARTY.md).

Ceci est un projet de fans non officiel de hamsterb0t. Il n'est ni créé ni pris en charge par Nintendo. Wii U, Wii U GamePad, Miiverse et Nintendo eShop sont des marques de Nintendo. Utilisez-le à vos propres risques et gardez une sauvegarde.
