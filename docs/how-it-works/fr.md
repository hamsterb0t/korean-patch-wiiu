# Fonctionnement du Patch coréen pour Wii U

[English](en.md) · [한국어](ko.md) · [日本語](ja.md) · [简体中文](zh_cn.md) · [繁體中文](zh_tw.md) · **Français** · [Deutsch](de.md) · [Italiano](it.md) · [Español](es.md) · [Português](pt.md) · [Nederlands](nl.md) · [Русский](ru.md)

Cette page explique d'où vient le coréen, pourquoi le téléchargement ne contient aucun fichier de Nintendo, ce que fait l'installateur sur la console, et comment fonctionnent GamePad en coréen et le plugin de police sur SD. Vous n'en avez pas besoin pour installer le patch. Pour cela, consultez le [README](../readme/fr.md).

## 1. Ce qui doit changer

Le logiciel système de la Wii U est un ensemble de titres dans la mémoire interne de la console (MLC). Les textes, les images et les polices sont des fichiers à l'intérieur de ces titres :

| Quoi | Où (exemples) | Type de fichier |
|---|---|---|
| police du système | titre `0005001B10042400`, `content/CafeStd.ttf` | police TrueType |
| messages des Paramètres de la console, des Paramètres d'utilisateur … | `content/Common/Message/AllMessage.szs` | fichiers MSBT dans une archive SARC, compressée en Yaz0 |
| menu HOME, écrans d'erreur | `Hbm.pack`, `erreula.pack` | archives avec des mises en page et des messages |
| noms des applications | `meta/meta.xml` | XML |
| Miiverse, Nintendo eShop, Navigateur Internet, Paramètres du compte | `.oma` | archives du framework NWF, avec des parties compressées en zlib |
| applications intégrées comme l'Éditeur Mii ou le Transfert de données | `.msbt`, `.msbt.zlb`, `.sgarc` | MSBT, seul ou regroupé |
| modes d'emploi électroniques | `.bfma` | archives avec des pages compressées en zlib et des images JPEG |
| Wii U Chat | `content/art/FE/<langue>.data` | une table de chaînes qui lui est propre (NLOC) |

Les consoles japonaises, américaines et européennes ont des titres différents pour la même application (l'ID de titre diffère d'un chiffre : 0 Japon, 1 Amériques, 2 Europe), et les fichiers qu'ils contiennent ne sont pas exactement les mêmes. Le paquet publié couvre 697 fichiers des trois régions.

## 2. Les textes coréens

La traduction est conservée sous forme de texte dans `translations/` : pour chaque message, son étiquette dans le fichier japonais et la phrase coréenne. Les balises de contrôle (couleurs, variables comme un nom d'utilisateur, retours à la ligne) s'écrivent `{group:kind:value}` et doivent rester là où l'original les a. Les phrases qui n'existent que dans le logiciel américain et européen, ou dont les balises y sont disposées autrement, sont traduites depuis l'anglais (`translations/regional/`).

Les outils remettent ces phrases dans les propres fichiers de la console et ne changent rien d'autre : dans un fichier MSBT, seul le bloc de texte est reconstruit, les autres blocs restent identiques octet pour octet. Avant une publication, des vérifications portent sur l'ensemble :

- `tools/fitcheck.py` mesure chaque phrase avec la police et la zone de texte de sa mise en page (BFLYT) et signale le texte qui ne tiendrait pas.
- `tools/trcheck.py` vérifie que les balises vont par paires, les espaces, les particules après les variables et les termes du glossaire.
- `tools/manual.py` remet en page les pages des modes d'emploi, et `tools/manual_overlap.py` cherche les lignes coréennes qui recouvrent désormais une image.

Les termes et le style suivent la 3DS coréenne officielle de Nintendo ([guide de style](../style-guide-ko.md), en coréen).

## 3. Les lettres coréennes

Toutes les Wii U ont déjà une police coréenne, `CafeKr.ttf`, mais le logiciel système dessine la plupart des textes avec la police standard `CafeStd.ttf`, qui n'a pas de hangul. `tools/font_merge.py` crée un nouveau `CafeStd.ttf` : l'original, plus les contours des 11 172 syllabes hangul (et des jamos de compatibilité) de `CafeKr.ttf`. Les lettres qui étaient déjà présentes ne changent pas.

Dans le paquet, cette police n'est pas stockée en tant que police. Sa différence (voir plus bas) désigne `CafeKr.ttf` comme deuxième source, donc les contours hangul sont copiés sur la console depuis le propre `CafeKr.ttf` de la console.

## 4. Les images coréennes

Certains textes sont des images : les logos de chargement de Miiverse, du Nintendo eShop et du Navigateur Internet, l'écran de démarrage du Transfert de données, les images de guide pour la télé dans les Paramètres de la console et les Paramètres d'utilisateur, et des images dans les modes d'emploi. Pour chacune, il existe une image coréenne terminée (un « master »). Le dépôt ne contient pas les masters, car ils sont dessinés par-dessus les images de Nintendo. Il contient la **différence XOR** entre chaque master et la texture d'origine de la console (`translations/images/diff/`). Ce n'est qu'avec le même original que la différence redonne le master, et son SHA-1 est vérifié.

`tools/texture.py` encode ensuite le master comme l'original : même taille, même format GX2, même tiling et même swizzling. Les blocs de 4×4 pixels qui n'ont pas changé gardent les octets d'origine. Un même master va dans chaque région et chaque emplacement de langue de la même archive.

## 5. Un paquet fait de différences

Le patch est créé une seule fois par le mainteneur, à partir des fichiers d'origine des trois régions : `tools/build_release.py` crée les fichiers coréens, et `tools/kpkg.py build` compare chacun d'eux à son original et n'écrit que la **différence**. Le format est décrit précisément dans [package-format.md](../package-format.md) (en coréen). En bref :

- `manifest.txt` liste chaque fichier : son chemin, le SHA-1 de l'original, la façon dont le fichier est compressé, le SHA-1 du résultat et le nom de sa différence.
- Une différence (`.kdf`) est une liste de trois opérations qui construisent le résultat depuis le début : **COPY** (copier un morceau d'une source), **ADD** (ajouter de nouveaux octets), **FILL** (remplir avec un seul octet). La source 0 est le fichier d'origine de la console. Les autres sources (`ref`) sont d'autres fichiers de la console, comme `CafeKr.ttf` pour la police.

### Des différences entre fichiers décompressés

Beaucoup de fichiers sont compressés. Quelques phrases modifiées changent presque chaque octet compressé, donc une différence entre les fichiers compressés serait aussi grande que le fichier et contiendrait les octets de Nintendo. C'est pourquoi les différences sont faites entre les contenus **décompressés** : Yaz0 (`.szs`) est décompressé en son archive SARC, zlib en son contenu. La console décompresse son original de la même façon, applique la différence, vérifie le SHA-1 du résultat et le recompresse.

Certains fichiers ont des parties compressées **à l'intérieur** : les pages zlib d'un mode d'emploi, les mises en page Yaz0 dans un `.pack`, le corps zlib d'un `.oma` NWF. Pour ceux-là, il existe un deuxième type de différence, **KDF2** :

- Les *sources dérivées* sont des parties de l'original, décompressées sur la console, que COPY peut ensuite utiliser. Ainsi, les parties de Nintendo qui n'ont pas changé sont prises sur la console, pas dans le paquet.
- Dans un *GROUP*, les opérations construisent une partie décompressée, et la console la recompresse (zlib, ou Yaz0 et LH avec les propres compresseurs du moteur).

Le résultat est vérifié sur le fichier entier, parties compressées comprises. Cela ne fonctionne que si le compresseur de la console donne exactement les mêmes octets que la compilation du mainteneur, c'est pourquoi les outils de compilation créent ces parties avec exactement les mêmes compresseurs. Si le zlib de la console donnait un jour d'autres octets, le SHA-1 ne correspondrait pas et le fichier ne serait pas installé : sans danger, mais pas installé.

Le constructeur s'arrête si un membre entier d'un fichier de Nintendo (64 octets ou plus) devait se retrouver dans ADD, et il avertit pour chaque morceau plus long d'octets d'origine qu'il y trouve. Le paquet publié contient 424 fichiers de différences (dont 34 en KDF2), environ 235 Mo au total.

### Un paquet pour trois régions

Un fichier d'une autre région a un autre chemin, et un chemin qui n'existe pas sur la console est ignoré sans un mot. Le même chemin avec un autre contenu (une autre version du système) reçoit une **variante** séparée, reconnue au SHA-1 de l'original. Ainsi, un seul paquet sert les consoles japonaises, américaines et européennes.

Une variante est particulière. Certaines consoles ont encore le `CafeStd.ttf` coréen d'un patch communautaire de 2022. Pour cette police, le paquet a une variante dont le résultat est le même fichier (sa différence est un seul COPY) : l'installateur laisse la police telle quelle et installe tout le reste. La restauration la laisse aussi.

## 6. Sur la console : l'installateur

L'installateur **Korean Patch** (`kopatch.wuhb`) est une application Aroma. Il monte la mémoire interne par MochaPayload (libmocha), lit la région et la version du système, et examine chaque fichier du paquet :

| État | Signification | Ce qui se passe |
|---|---|---|
| original | le SHA-1 d'un original connu | installé |
| patché | une fois décompressé, c'est le résultat connu | ignoré |
| ancien patch | le résultat d'une version antérieure du patch | mis à jour, avec la sauvegarde comme original |
| inconnu | rien de tout cela | pas touché |
| absent | pas sur cette console | ignoré |

### Tout ou rien

Avant que le premier fichier ne soit écrit, tout est vérifié en lecture seule : l'état de chaque fichier, les fichiers de différences et leur SHA-1, les emplacements de sauvegarde, les restes d'une exécution interrompue, et l'espace libre sur la carte SD et dans la mémoire interne. Si un seul fichier n'est pas prêt, **rien** n'est installé et l'écran dit pourquoi. La police système est toujours le premier fichier, donc la console n'a jamais de messages coréens sans lettres coréennes.

L'écriture ne commence qu'après avoir maintenu **A** pendant trois secondes. Pendant ce temps, le bouton HOME et l'arrêt automatique sont bloqués. (Aucune application ne peut bloquer le bouton POWER.)

### Un fichier

1. L'original est décompressé, la différence appliquée et le résultat vérifié avec son SHA-1, le tout en mémoire.
2. Le résultat est recompressé, décompressé encore une fois et vérifié à nouveau.
3. L'original est copié dans `SD:/wiiu/kopatch/backup/<même chemin>`, relu et vérifié. Une sauvegarde déjà présente n'est utilisée que si c'est cet original. La sauvegarde de quelqu'un d'autre n'est jamais écrasée.
4. Le nouveau fichier est écrit à côté de l'ancien sous le nom `<fichier>.kptmp`, relu et vérifié. Il reçoit le propriétaire, le groupe et les permissions de l'original.
5. L'ancien fichier est renommé en `<fichier>.kpold`, le nouveau prend le vrai nom, et `<fichier>.kpold` est supprimé.

Ainsi, à tout moment, soit l'original, soit le résultat terminé se trouve sur la console. Si le courant est coupé au milieu, l'installateur trouve les fichiers `.kptmp` et `.kpold` à son démarrage suivant et répare l'état :

| Trouvé | Signification | Réparation |
|---|---|---|
| fichier + `.kptmp` | le nouveau fichier n'était pas terminé | supprimer `.kptmp` |
| `.kpold` seul | arrêt entre les deux renommages | redonner le vrai nom à `.kpold` |
| fichier + `.kpold` | le nouveau fichier est en place | supprimer `.kpold` (si le fichier est abîmé et que `.kpold` est un fichier connu : remettre `.kpold`) |
| `.kptmp` seul | le fichier manque, seule la nouvelle copie reste | utiliser `.kptmp` si c'est le résultat, sinon copier la sauvegarde |

Chaque étape est notée dans `SD:/wiiu/kopatch/log.txt`.

### La restauration

**X: Restore from backup** (restaurer la sauvegarde) réécrit les sauvegardes de la même façon sûre, mais seulement par-dessus des fichiers que ce paquet reconnaît comme son résultat. Un fichier qui a changé depuis (par une mise à jour du système, par exemple) n'est pas écrasé par une ancienne sauvegarde. Les sauvegardes ne sont pas supprimées.

Si le plugin de police sur SD `kopatch-font.wps` est installé, la restauration propose aussi de le désactiver : après une restauration sans échec, elle renomme le fichier en `kopatch-font.wps.off`. Aroma ne charge que les fichiers `.wps`, et seulement au démarrage de la console. Une installation ultérieure propose de le réactiver. Ces deux noms sont les seuls fichiers de la carte SD que l'installateur renomme.

### Pourquoi il faut couper l'alimentation

La console charge ses polices système en mémoire au démarrage, et les applications les prennent là. Un nouveau `CafeStd.ttf` n'est donc utilisé qu'après un redémarrage. Sur la console testée, il n'est apparu qu'après avoir débranché le câble d'alimentation, c'est pourquoi le guide le demande. L'installateur compare le SHA-1 de la police en mémoire avec le fichier et indique si la nouvelle police est utilisée.

## 7. Sans modifier la console : kopatch-font

Le plugin Aroma `kopatch-font.wps` ne travaille qu'en mémoire :

- **Police.** Les applications obtiennent la police standard avec `OSGetSharedData`. Le plugin répond à la place avec une copie de `SD:/wiiu/kopatch/CafeStd.ttf`, si ce fichier est une police complète de 100 Ko à 16 Mo et n'est pas exactement la police que la console a déjà.
- **Caractères chinois.** Une police avec des caractères chinois (`CafeStd-cn.ttf`) n'est donnée qu'au logiciel système (ID de titre `00050010…` et `00050030…`), jamais aux jeux : avec elle, un jeu a perdu les espaces entre les mots anglais. Par défaut, elle n'est utilisée que lorsque la saisie chinoise est activée dans notre Clavier multilingue, un programme séparé.
- **Noms.** Quand le menu Wii U, le Journal ou une autre application lit `meta.xml` ou la base de données des icônes du menu, les noms de `SD:/wiiu/kopatch/names.txt` remplacent les noms des applications système.

Sans le plugin, tout est comme avant. Le fichier de police n'est pas dans le téléchargement : chacun le crée avec `tools/font_merge.py` à partir des polices de sa propre console.

## 8. GamePad en coréen

Le GamePad dessine lui-même certains écrans, sans la console : la Télécommande TV, le Démarrage rapide et certains guides, comme celui sur la réception des notifications. Leurs images sont stockées dans le GamePad, un jeu pour sa langue. La console a une copie du jeu de chaque langue, `lang_NN.bin` (titres `0005001010044000`, `…4100`, `…4200`), et l'envoie au GamePad quand la langue change.

GamePad en coréen procède de la même façon :

1. Il lit le `lang_NN.bin` de la console pour la langue du GamePad et applique le patch `ko_NN.kpd` de la carte SD. Le patch est une différence XOR (format KOGP 1). Sans le fichier de la console, ce n'est aucune image.
2. L'original et le résultat doivent avoir le SHA-256 que l'application connaît (13 langues, version des données de langue 0x1702). Le fichier est aussi vérifié à l'intérieur : son en-tête, un CRC32 pour chaque bloc, sa table et ses images. **En cas de doute, il s'arrête sans écrire.**
3. Le GamePad doit indiquer la même version, un niveau de batterie d'au moins 4 et le chargeur branché. L'utilisateur confirme en débranchant puis rebranchant le chargeur, puis en appuyant sur trois boutons affichés sur la télé, car l'écran du GamePad s'éteint pendant la réception.
4. La propre fonction de la console pour un changement de langue envoie le fichier (environ trois minutes). En cas d'échec, de déconnexion ou de délai dépassé, l'application s'arrête et ne réessaie pas d'elle-même.
5. Juste avant que les nouvelles données ne soient activées, le GamePad est relu. Après le basculement, l'application vérifie que le GamePad utilise maintenant son autre banque de stockage.

Un détail : si les quatre premiers octets du fichier (langue, version et un dernier octet) sont les mêmes que ceux du GamePad, le système n'envoie rien. L'application ne change donc que ce dernier octet, en y mettant le numéro de l'opération. La console ne le lit ni comme langue ni comme version.

**원본으로 되돌리기** (Revenir à l'original) envoie le `lang_NN.bin` d'origine de la console de la même façon. Le firmware du GamePad n'est jamais touché. Mais si l'alimentation ou la connexion est coupée pendant l'écriture des données de langue, les écrans du GamePad peuvent rester endommagés, et il n'existe peut-être aucun moyen officiel de les réparer. L'application n'a été testée qu'avec un seul GamePad.

## 9. Ce qui n'est pas modifié

La langue et la région de la console, les utilisateurs, les Mii et les données de sauvegarde, les jeux, la vWii, la police coréenne `CafeKr.ttf` et le firmware du GamePad. Ce qui est modifié et comment l'annuler est indiqué dans le [README](../readme/fr.md#ce-qui-est-modifié).

## Où le trouver dans le code source

| Sujet | Fichier |
|---|---|
| textes dans MSBT, SARC, packs | `tools/msbt.py`, `tools/container.py`, `tools/build_pack.py`, `tools/apps.py` |
| texte qui ne tient pas, autres vérifications | `tools/fitcheck.py`, `tools/trcheck.py`, `tools/lint.py` |
| police | `tools/font_merge.py` |
| images | `tools/build_images.py`, `tools/texture.py`, `tools/masters.py` |
| modes d'emploi | `tools/manual.py` |
| constructeur du paquet | `tools/kpkg.py`, `tools/kpkg_diff.py`, `tools/kpkg_wrap.py` |
| appliquer, vérifier, sauvegarder, restaurer, réparer | `engine/src/install.c`, `engine/src/diff.c`, `engine/src/wrap.c` |
| écrans de l'installateur et appels à la console | `homebrew/src/ui.c`, `homebrew/src/platform_wiiu.c` |
| GamePad en coréen | `homebrew/gamepad-write/core/langcore.c`, `homebrew/gamepad-write/source/pad.c` |
| plugin de police sur SD | `sdfont/src/main.cpp` |
