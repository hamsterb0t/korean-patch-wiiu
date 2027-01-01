[English](../../README.md) · [한국어](ko.md) · [日本語](ja.md) · [简体中文](zh_cn.md) · [繁體中文](zh_tw.md) · [Français](fr.md) · [Deutsch](de.md) · [Italiano](it.md) · **Español** · [Português](pt.md) · [Nederlands](nl.md) · [Русский](ru.md)

# Parche coreano para Wii U

La Wii U nunca salió a la venta en Corea, así que su software del sistema no tiene coreano. Este parche muestra en coreano el software del sistema de las consolas japonesas, estadounidenses y europeas: el menú de Wii U, la Configuración de la consola, la Configuración de usuario, el Control parental, la Lista de amigos, Miiverse, Nintendo eShop, el menú HOME y más. También puede poner imágenes en coreano en la pantalla del Wii U GamePad.

> [!CAUTION]
> **El coreano en la pantalla del GamePad tiene un riesgo.** Escribe las imágenes de idioma del GamePad, no su firmware. Pero si se corta la corriente o la conexión mientras escribe, la pantalla del GamePad puede quedarse estropeada, y puede que no haya ninguna forma oficial de repararla. La aplicación guarda las imágenes originales de la consola y puede volver a escribirlas en cualquier momento. Se probó en una consola real con **un solo GamePad**. Úsalo bajo tu propia responsabilidad. Consulta [GamePad en coreano](#gamepad-en-coreano).
>
> **Si se estropea, la única reparación conocida es de hardware:** abrir el GamePad, soldar a su chip flash (Micron 25Q256A) o desoldarlo y reescribir la flash con un programador SPI. Úsalo solo si lo aceptas. Referencias: [WiiUBrew: GamePad](https://wiiubrew.org/wiki/GamePad) · [GBAtemp: Gamepad repair guide / tools](https://gbatemp.net/threads/idea-gamepad-repair-guide-tools.665684/) · [Kuribo64: WiiU gamepad haxing](https://kuribo64.net/board/thread.php?pid=79544) · [NESdev: Hacking the Wii U Gamepad](https://forums.nesdev.org/viewtopic.php?t=25464)

> [!IMPORTANT]
> **Probado en una consola real: solo una Wii U japonesa** (sistema 5.5.5 J, Aroma en su compilación del 2026-07-04, un GamePad). Las consolas estadounidenses y europeas se comprobaron **solo en un PC** (Cemu 2.6, e instalando y restaurando el parche sobre copias de los archivos originales). **No se han probado en una consola real.** Consulta [Qué se ha probado](#qué-se-ha-probado).

## Imágenes

En una Wii U japonesa real, tomadas con una capturadora:

| Menú de Wii U | Menú HOME |
|---|---|
| ![Menú de Wii U](../images/real-wiiu-menu.png) | ![Menú HOME](../images/real-home-menu.png) |
| **Configuración de la consola** | **Configuración de usuario** |
| ![Configuración de la consola](../images/real-system-settings.png) | ![Configuración de usuario](../images/real-user-settings.png) |
| **Registro diario** | **Registro diario, un día** |
| ![Registro diario](../images/real-daily-log-month.png) | ![Registro diario, un día](../images/real-daily-log-day.png) |
| **Lista de amigos** | **Gestión de descargas** |
| ![Lista de amigos](../images/real-friend-list.png) | ![Gestión de descargas](../images/real-download-management.png) |
| **Miiverse** (en un servidor alternativo) | |
| ![Miiverse](../images/real-miiverse.png) | |

El ID de Nintendo Network de dos imágenes está difuminado. Los nombres de los juegos y de las comunidades se quedan como están.

Fotos del GamePad real con **GamePad en coreano**:

| Mando de TV | Inicio rápido, con el nombre de un juego |
|---|---|
| ![Mando de TV](../images/gamepad-tv-remote.jpg) | ![Inicio rápido, con el nombre de un juego](../images/gamepad-quick-start-name.jpg) |
| **Ajustes del inicio rápido** | **Guía del inicio rápido (1)** |
| ![Ajustes del inicio rápido](../images/gamepad-quick-start-settings.jpg) | ![Guía del inicio rápido (1)](../images/gamepad-quick-start-guide-1.jpg) |
| **Guía del inicio rápido (2)** | **Guía para recibir notificaciones** |
| ![Guía del inicio rápido (2)](../images/gamepad-quick-start-guide-2.jpg) | ![Guía para recibir notificaciones](../images/gamepad-notifications-guide.jpg) |

Software del sistema estadounidense y europeo en el **emulador Cemu** (no es una consola real):

| | Estadounidense | Europeo |
|---|---|---|
| Configuración de la consola (pantalla del GamePad) | ![Configuración de la consola estadounidense](../images/emu-settings-usa.png) | ![Configuración de la consola europea](../images/emu-settings-eur.png) |
| Control parental | ![Control parental estadounidense](../images/emu-parental-controls-usa.png) | ![Control parental europeo](../images/emu-parental-controls-eur.png) |
| Información sobre salud y seguridad | ![Información sobre salud y seguridad estadounidense](../images/emu-health-and-safety-usa.png) | ![Información sobre salud y seguridad europea](../images/emu-health-and-safety-eur.png) |

Las pantallas del instalador **Korean Patch**. Las dos pantallas de inicio se capturaron en la misma Wii U japonesa después de instalar el parche (283 archivos en una consola japonesa). Las demás no son fotos: se dibujaron en un PC con el propio código de dibujo del instalador (`homebrew/src/gfx.cpp`, con el programa de prueba en `homebrew/host_stub/`) y las fuentes de una consola, con una lista de ejemplo corta de 11 archivos (el paquete real tiene 697):

| Pantalla de inicio | Pantalla de inicio, en inglés (botón −) |
|---|---|
| ![Pantalla de inicio](../images/real-installer-main-ko.png) | ![Pantalla de inicio, en inglés](../images/real-installer-main-en.png) |
| **Mantén pulsado A para empezar** | **Mantén pulsado A para empezar, en inglés** |
| ![Mantén pulsado A para empezar](../images/installer-confirm-ko.png) | ![Mantén pulsado A para empezar, en inglés](../images/installer-confirm-en.png) |
| **Mientras escribe** | **Restauración, con el plugin de fuente en la SD** |
| ![Mientras escribe](../images/installer-progress-ko.png) | ![Restauración, con el plugin de fuente en la SD](../images/installer-restore-ko.png) |
| **Terminado** | **Terminado, en inglés** |
| ![Terminado](../images/installer-report-ko.png) | ![Terminado, en inglés](../images/installer-report-en.png) |

> [!WARNING]
> **Este parche sustituye archivos del sistema de la consola**: la fuente del sistema y los archivos de mensajes de las aplicaciones del sistema. Si un archivo está mal, puede que el menú de Wii U deje de arrancar. Antes de instalar, haz una copia de seguridad de la consola (la NAND y, si puedes, la MLC) y prepara una forma de repararla que funcione incluso sin el menú de Wii U, como [UDPIH](https://github.com/GaryOderNichts/udpih) con [recovery_menu](https://github.com/GaryOderNichts/recovery_menu).

> [!NOTE]
> **En este repositorio no hay archivos de Nintendo.** Contiene los textos en coreano, las diferencias entre las imágenes en coreano y las imágenes propias de la consola, y las herramientas. La descarga contiene los programas y las diferencias entre los archivos originales de la consola y los archivos en coreano. Los archivos en coreano se crean en tu consola a partir de sus propios archivos.

## Qué hace

- **Software del sistema en coreano**: el menú de Wii U, la Configuración de la consola, el Control parental, la Configuración de usuario, el Registro diario, las Notificaciones, la Lista de amigos, el menú HOME, las pantallas de error y los nombres de las aplicaciones, y las aplicaciones incluidas Editor Mii, Transferencia de datos, Actualización de la consola, Gestión de descargas, Navegador de Internet, Nintendo eShop, Miiverse, Configuración de la cuenta y Wii U Chat
- **Una traducción nueva.** Sigue los términos y el estilo de la 3DS coreana oficial de Nintendo, como si Nintendo hubiera lanzado la Wii U en Corea. No se usaron traducciones ni fuentes de parches coreanos de otras personas
- **Letras coreanas**: las 11 172 sílabas hangul de la fuente coreana que ya está en todas las Wii U (`CafeKr.ttf`) se añaden a la fuente estándar del sistema (`CafeStd.ttf`), así que también se ven los nombres y apodos escritos en coreano
- **Coreano en las imágenes**: los logotipos de carga de Miiverse, Nintendo eShop y el Navegador de Internet, la pantalla de inicio de la Transferencia de datos y las imágenes de guía en la TV de la Configuración de la consola y la Configuración de usuario
- **Consolas japonesas, estadounidenses y europeas**. El coreano se muestra sea cual sea el idioma de la consola
- **Dos formas de usarlo**: instalarlo en la consola con la aplicación de instalación, o cargar la fuente coreana y los nombres de las aplicaciones desde la tarjeta SD con el plugin `kopatch-font` (no se escribe nada en la consola)
- **GamePad en coreano** (opcional): imágenes en coreano en la pantalla del GamePad, y las imágenes originales de vuelta con un solo botón
- Las condiciones de uso se quedan en el idioma original (una traducción no tiene valor legal). Sus títulos, sus botones y los menús que las abren están en coreano

## Instalación en resumen

1. Necesitas una Wii U japonesa, estadounidense o europea con [Aroma](https://wiiu.hacks.guide/aroma/getting-started) y una tarjeta SD formateada en FAT32 con aproximadamente 1 GB libre.
2. Haz una copia de seguridad de la consola y prepara una forma de repararla (ver más arriba).
3. Descarga el zip desde **Releases** y copia la carpeta `wiiu` en la raíz de la tarjeta SD. Contiene:
   - `wiiu/apps/kopatch.wuhb`: el instalador **Korean Patch**. También incluye **GamePad en coreano**
   - `wiiu/apps/kopatch-backup.wuhb`: **Korean Patch Backup**, que copia en `wiiu/kopatch/console-backup-N` de la tarjeta SD los archivos de la consola que sustituye el parche. Solo lee la consola
   - `wiiu/apps/kopatch-gamepad.wuhb`: **GamePad Check**, que solo lee (ver más abajo)
   - `wiiu/kopatch/`: el paquete (`manifest.txt` y `diffs/`) para las tres regiones, `backup-list.txt` para Korean Patch Backup y `gamepad/ko_00.kpd` … `ko_12.kpd` para GamePad en coreano
4. Inicia la Wii U con Aroma. Si quieres, ejecuta primero **Korean Patch Backup** y guarda su carpeta en tu PC.
5. Abre **Korean Patch** desde el menú de Wii U.
6. Revisa la lista, pulsa **A** y mantén pulsado **A** tres segundos para empezar. No apagues la consola ni saques la tarjeta SD hasta que termine.
7. Cuando termine sin problemas, pulsa **B** para volver al menú de Wii U. Apaga la consola con el botón POWER, desenchufa el cable de alimentación, espera 10 segundos, vuelve a enchufarlo y enciende la consola. En la consola probada, la nueva fuente solo apareció después de desenchufar el adaptador de corriente, así que no te saltes este paso.

El instalador comprueba cada archivo antes de cambiarlo. Si un archivo no es el original que espera (otra región, otra versión del sistema, otro parche), no instala nada y te dice por qué. El instalador guarda una copia de seguridad de los originales en `wiiu/kopatch/backup/`; **X: Restore from backup** (restaurar desde la copia de seguridad) los vuelve a poner. No borres esta carpeta. Si el plugin `kopatch-font.wps` está en la tarjeta SD, la restauración también ofrece desactivarlo (**Y**, sí por defecto): lo renombra a `kopatch-font.wps.off`, y el cambio se aplica tras reiniciar. Una instalación posterior ofrece volver a activarlo. Las pantallas del instalador están en coreano; el botón − las cambia a inglés. Los archivos modificados por otro parche se copian en `wiiu/kopatch/backup-other/`. Si pulsas **X** en la pantalla de instalación, el instalador descarga los originales del servidor de Nintendo, los repone e instala. Al restaurar hace lo mismo con los archivos sin copia de seguridad (requiere Internet; sin probar aún en una consola real).

### Sin cambiar la consola: plugin de fuente en la SD

El zip también tiene la carpeta `optional-sd-font-plugin`. El plugin de Aroma `kopatch-font.wps` (se pone en `wiiu/environments/aroma/plugins/`) da a las aplicaciones la fuente `wiiu/kopatch/CafeStd.ttf` de la tarjeta SD en lugar de la fuente de la consola, y sustituye los nombres de las aplicaciones del sistema por los nombres de `wiiu/kopatch/names.txt`. No escribe nada en la consola. Sin el plugin, todo queda como antes.

- **El archivo de fuente no está en la descarga.** Créalo en un PC a partir de las fuentes de tu propia consola: copia `CafeStd.ttf` y `CafeKr.ttf` de `storage_mlc/sys/title/0005001b/10042400/content/` de tu consola (por ejemplo, por FTP), luego ejecuta `python tools/font_merge.py --std CafeStd.ttf --kr CafeKr.ttf --out CafeStd-ko.ttf` (Python 3.11 y `pip install fonttools`) y copia el resultado a la tarjeta SD como `wiiu/kopatch/CafeStd.ttf`.
- Si ese archivo es exactamente la fuente que ya tiene la consola (por ejemplo, después de instalar el parche), el plugin no sustituye nada.
- **Caracteres chinos** (para el texto escrito con un teclado chino, como los nombres de carpetas): crea `wiiu/kopatch/CafeStd-cn.ttf` de la misma forma, añadiendo `--cn CafeCn.ttf` (de la misma carpeta). El ajuste del plugin **Chinese characters** decide cuándo se usa: *with the Chinese keyboard* (por defecto: solo cuando un plugin de teclado multilingüe aparte tiene activada la escritura en chino en `wiiu/ukbd_settings.txt`), *off* u *on*. El cambio se aplica a partir del siguiente arranque de la consola. Esta fuente solo se da al software del sistema, nunca a los juegos: con ella, un juego (Wii Sports Club) perdió los espacios entre las palabras en inglés.

## GamePad en coreano

> [!WARNING]
> - Escribe las **imágenes de idioma** del GamePad. No toca el firmware del GamePad.
> - Si se corta la corriente o la conexión con el GamePad mientras escribe, la pantalla del GamePad puede quedarse estropeada. **Puede que no haya ninguna forma oficial de repararla.**
> - El archivo en coreano se crea en la consola a partir de su propio archivo de imágenes, y los dos se comparan con valores conocidos antes de enviar nada. **원본으로 되돌리기** (volver al original) vuelve a escribir las imágenes originales de la consola en cualquier momento.
> - Se probó en una consola real con **un solo GamePad**.
> - Úsalo bajo tu propia responsabilidad.

1. Si quieres, ejecuta primero **GamePad Check** (`kopatch-gamepad.wuhb`). Solo lee, y guarda lo que informa el GamePad y las copias de los datos del GamePad que tiene la consola en una carpeta nueva `wiiu/kopatch/gamepad-backup-N` de la tarjeta SD.
2. Asegúrate de que `wiiu/kopatch/gamepad/` en la tarjeta SD tiene el archivo para el idioma de tu GamePad (`ko_NN.kpd`; el zip tiene los 13).
3. Abre **Korean Patch** y pulsa **+** (**+: 게임패드 한국어**, GamePad en coreano). El botón aparece cuando el instalador puede mostrar coreano, es decir, después de instalar el parche o con el plugin de fuente en la SD.
4. Elige **한국어로 바꾸기** (cambiar a coreano). La aplicación comprueba el cargador (desconéctalo, pulsa A y vuelve a conectarlo) y luego la TV: la pantalla del GamePad se apaga mientras escribe, así que los pasos se muestran en la TV. Pulsa los tres botones que muestra la TV. Entonces empieza la escritura.
5. La escritura tarda unos tres minutos. Mantén el GamePad cerca de la consola y el cargador conectado, y no apagues nada.
6. **원본으로 되돌리기** (volver al original) vuelve a escribir las imágenes originales de la consola de la misma forma.

Solo se aceptan los GamePad cuyos datos de idioma tienen la versión que conoce la aplicación (0x1702). Si se cambia el idioma de la consola, el GamePad vuelve a recibir las imágenes originales de la consola. En ese caso, hazlo de nuevo. Si un resultado no es seguro, reinicia la consola y vuelve a abrir la aplicación: te muestra qué imágenes tiene ahora el GamePad. Todo se escribe en `wiiu/kopatch/gamepad/log.txt`.

## Qué cambia

| Dónde | Qué | Cómo deshacerlo |
|---|---|---|
| Memoria de la consola (MLC), con el instalador | la fuente del sistema `CafeStd.ttf`, archivos de mensajes, nombres de aplicaciones (`meta.xml`), manuales y algunos archivos de imágenes de las aplicaciones del sistema. La lista exacta está en `manifest.txt` | **X: Restore from backup** (restaurar desde la copia de seguridad) en el instalador, o vuelve a copiar los archivos de `wiiu/kopatch/backup/` |
| Tarjeta SD, `wiiu/kopatch/` | el paquete, la copia de seguridad de los originales, `log.txt` | bórralo **después** de restaurar |
| Tarjeta SD, `wiiu/environments/aroma/plugins/` (solo con el plugin) | `kopatch-font.wps` | borra el archivo, o desactívalo con **X: Restore from backup** (lo renombra a `kopatch-font.wps.off`) |
| GamePad (solo con GamePad en coreano) | sus imágenes de idioma | **원본으로 되돌리기** (volver al original) |

No cambia: el idioma y la región de la consola, los usuarios, los Mii y los datos de guardado, los juegos, vWii (modo Wii), la fuente coreana `CafeKr.ttf` ni el firmware del GamePad.

Si `CafeStd.ttf` es la fuente coreana de un parche comunitario antiguo de 2022, el instalador deja esa fuente como está e instala el resto; al restaurar, esa fuente también se deja igual.

Si la consola se detiene en mitad del instalador, en la mayoría de los casos sigue quedando un archivo completo en la consola, y el instalador lo limpia la próxima vez que se inicia. Si el menú de Wii U no arranca, usa tu herramienta de reparación y la copia de seguridad de la tarjeta SD. [docs/INSTALL.md](../INSTALL.md) (en coreano) explica en detalle los riesgos, los archivos más importantes y la reparación.

## Qué se ha probado

> [!IMPORTANT]
> El instalador de la v1.1 no se ha ejecutado en una consola real. Los resultados en consola real de abajo son de la v1.0.

| Consola | Sistema | Homebrew | Qué se probó |
|---|---|---|---|
| Wii U japonesa, con un GamePad | 5.5.5 J | Aroma, compilación del 2026-07-04 | en la consola real: el instalador (todos los archivos del parche, instalados en varios pasos), Korean Patch Backup, GamePad Check, GamePad en coreano (cambiar a coreano y volver al original) y el plugin de fuente en la SD (menú de Wii U, y Wii Sports Club con el ajuste por defecto) |
| Cemu 2.6 en un PC, archivos del sistema estadounidenses y europeos | los más recientes del servidor de actualizaciones de Nintendo | ninguno | las pantallas en coreano del software del sistema; instalar y restaurar el paquete sobre copias de los archivos originales (los archivos restaurados eran iguales a los originales) |

La descarga se creó después de estas pruebas, con las mismas herramientas y traducciones y algunas correcciones posteriores de la traducción. En su conjunto, solo se comprobó en un PC.

**No se ha probado nada más en una consola real.** Esto incluye:

- consolas estadounidenses y europeas. Solo se comprobaron en un PC
- otros GamePad distintos del probado
- otras versiones del sistema y otras versiones de Aroma

El propio menú de Wii U no arranca en Cemu (error 157-9999), así que solo se comprobó en la consola japonesa real.

Si lo pruebas en otra consola, abre una issue y cuenta qué tal ha ido.

## Sin archivos de Nintendo

Ni este repositorio ni la descarga contienen programas, fuentes o archivos completos de Nintendo. El parche contiene los textos en coreano y las diferencias con los archivos de la propia consola, y solo sirven junto con esos archivos. Cada archivo original se comprueba antes de usarlo y cada resultado, después. No compartas los archivos creados en tu consola, tus copias de seguridad ni los datos del GamePad (`eeprom.bin` es de tu GamePad), y no los adjuntes a ninguna issue.

## Cómo funciona

Cómo se crea el parche a partir de los propios archivos de tu consola, cómo el instalador sustituye los archivos del sistema de forma segura y cómo funcionan GamePad en coreano y el plugin de fuente en la SD.

**[Leer cómo funciona](../how-it-works/es.md)**

## Para desarrolladores

| Carpeta | Contenido |
|---|---|
| `translations/` | los textos en coreano (etiqueta japonesa → coreano), el glosario, las recetas y diferencias para las imágenes |
| `tools/` | crear el parche a partir de tus propios archivos originales, las comprobaciones (desbordamiento, etiquetas, estilo), el creador del paquete, el creador de la fuente |
| `engine/` | el motor del instalador en C: diferencias, comprobaciones, copia de seguridad y restauración |
| `homebrew/` | el instalador con GamePad en coreano, Korean Patch Backup y GamePad Check (Aroma, `.wuhb`) |
| `sdfont/` | el plugin de fuente en la SD `kopatch-font` (Aroma, `.wps`) |
| `tests/` | pruebas que se ejecutan en un PC |

Cómo compilar: [docs/DEVELOPMENT.md](../DEVELOPMENT.md) y [docs/BUILD-PACKAGE.md](../BUILD-PACKAGE.md) (en coreano). La herramienta que creó las imágenes en coreano del GamePad no está en este repositorio; los archivos `ko_NN.kpd` están en la descarga.

## Créditos

- El código y la documentación de este repositorio se escribieron con Claude (Anthropic) usando Claude Code. Consulta [CREDITS.md](../../CREDITS.md).
- Los términos y el estilo siguen la 3DS coreana oficial de Nintendo.
- La letra manuscrita de una imagen (la foto de Wii U Chat en la Configuración de usuario) usa Nanum Pen Script (NAVER, SIL Open Font License 1.1). La fuente en sí no está incluida.

## Licencia

[MIT License](../../LICENSE). Los programas de la descarga también contienen bibliotecas con sus propias licencias: consulta [THIRD_PARTY.md](../../THIRD_PARTY.md).

Este es un proyecto de fans no oficial de hamsterb0t. No está hecho ni respaldado por Nintendo. Wii U, Wii U GamePad, Miiverse y Nintendo eShop son marcas de Nintendo. Úsalo bajo tu propia responsabilidad y guarda una copia de seguridad.
