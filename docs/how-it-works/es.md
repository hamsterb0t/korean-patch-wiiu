# Cómo funciona el Parche coreano para Wii U

[English](en.md) · [한국어](ko.md) · [日本語](ja.md) · [简体中文](zh_cn.md) · [繁體中文](zh_tw.md) · [Français](fr.md) · [Deutsch](de.md) · [Italiano](it.md) · **Español** · [Português](pt.md) · [Nederlands](nl.md) · [Русский](ru.md)

Esta página explica de dónde sale el coreano, por qué la descarga no contiene archivos de Nintendo, qué hace el instalador en la consola y cómo funcionan GamePad en coreano y el plugin de fuente en la SD. No necesitas leerla para instalar el parche. Para eso, consulta el [README](../readme/es.md).

## 1. Qué hay que cambiar

El software del sistema de la Wii U es un conjunto de títulos en la memoria interna de la consola (MLC). Los textos, las imágenes y las fuentes son archivos dentro de ellos:

| Qué | Dónde (ejemplos) | Tipo de archivo |
|---|---|---|
| fuente del sistema | título `0005001B10042400`, `content/CafeStd.ttf` | fuente TrueType |
| mensajes de la Configuración de la consola, la Configuración de usuario… | `content/Common/Message/AllMessage.szs` | archivos MSBT en un archivo SARC, comprimido con Yaz0 |
| menú HOME, pantallas de error | `Hbm.pack`, `erreula.pack` | archivos contenedores con diseños y mensajes |
| nombres de las aplicaciones | `meta/meta.xml` | XML |
| Miiverse, Nintendo eShop, Navegador de Internet, Configuración de la cuenta | `.oma` | archivos contenedores del framework NWF, con partes comprimidas con zlib |
| aplicaciones incluidas como Editor Mii o Transferencia de datos | `.msbt`, `.msbt.zlb`, `.sgarc` | MSBT, suelto o empaquetado |
| manuales electrónicos | `.bfma` | archivos contenedores con páginas comprimidas con zlib e imágenes JPEG |
| Wii U Chat | `content/art/FE/<idioma>.data` | una tabla de cadenas propia (NLOC) |

Las consolas japonesas, estadounidenses y europeas tienen títulos distintos para la misma aplicación (el ID de título se diferencia en una cifra: 0 Japón, 1 América, 2 Europa), y los archivos de dentro no son exactamente iguales. El paquete publicado cubre 697 archivos de las tres regiones.

## 2. Los textos en coreano

La traducción se guarda como texto en `translations/`: para cada mensaje, su etiqueta en el archivo japonés y la frase en coreano. Las etiquetas de control (colores, variables como un nombre de usuario, saltos de línea) se escriben como `{group:kind:value}` y tienen que quedarse donde las tiene el original. Las frases que solo existen en el software estadounidense y europeo, o cuyas etiquetas están colocadas allí de otra forma, se traducen del inglés (`translations/regional/`).

Las herramientas vuelven a poner estas frases en los propios archivos de la consola y no cambian nada más: en un archivo MSBT solo se reconstruye el bloque de texto, y los demás bloques se quedan igual byte a byte. Antes de una publicación, se hacen comprobaciones sobre todo:

- `tools/fitcheck.py` mide cada frase con la fuente y el cuadro de texto de su diseño (BFLYT) e informa del texto que no cabría.
- `tools/trcheck.py` comprueba que las etiquetas van por pares, los espacios, las partículas detrás de las variables y los términos del glosario.
- `tools/manual.py` vuelve a maquetar las páginas de los manuales, y `tools/manual_overlap.py` busca líneas en coreano que ahora tapan una imagen.

Los términos y el estilo siguen la 3DS coreana oficial de Nintendo ([guía de estilo](../style-guide-ko.md), en coreano).

## 3. Las letras coreanas

Todas las Wii U tienen ya una fuente coreana, `CafeKr.ttf`, pero el software del sistema dibuja la mayoría de los textos con la fuente estándar `CafeStd.ttf`, que no tiene hangul. `tools/font_merge.py` crea un `CafeStd.ttf` nuevo: el original, más los contornos de las 11 172 sílabas hangul (y de los jamo de compatibilidad) de `CafeKr.ttf`. Las letras que ya estaban no cambian.

En el paquete, esta fuente no se guarda como fuente. Su diferencia (ver más abajo) indica `CafeKr.ttf` como segunda fuente de datos, así que los contornos hangul se copian en la consola desde el propio `CafeKr.ttf` de la consola.

## 4. Las imágenes en coreano

Algunos textos son imágenes: los logotipos de carga de Miiverse, Nintendo eShop y el Navegador de Internet, la pantalla de inicio de la Transferencia de datos, las imágenes de guía en la TV de la Configuración de la consola y la Configuración de usuario, e imágenes de los manuales. Para cada una hay una imagen en coreano terminada (un «máster»). El repositorio no contiene los másteres, porque están dibujados encima de las imágenes de Nintendo. Contiene la **diferencia XOR** entre cada máster y la textura original de la consola (`translations/images/diff/`). Solo con el mismo original la diferencia devuelve el máster, y se comprueba su SHA-1.

Después, `tools/texture.py` codifica el máster igual que el original: mismo tamaño, mismo formato GX2, mismo tiling y swizzling. Los bloques de 4×4 píxeles que no han cambiado conservan los bytes originales. Un mismo máster va en todas las regiones y en todos los huecos de idioma del mismo archivo contenedor.

## 5. Un paquete hecho de diferencias

El responsable del proyecto crea el parche una sola vez, a partir de los archivos originales de las tres regiones: `tools/build_release.py` crea los archivos en coreano, y `tools/kpkg.py build` compara cada uno con su original y escribe solo la **diferencia**. El formato se describe con exactitud en [package-format.md](../package-format.md) (en coreano). En resumen:

- `manifest.txt` enumera cada archivo: su ruta, el SHA-1 del original, cómo está empaquetado el archivo, el SHA-1 del resultado y el nombre de su diferencia.
- Una diferencia (`.kdf`) es una lista de tres operaciones que construyen el resultado desde el principio: **COPY** un trozo de una fuente de datos, **ADD** bytes nuevos, **FILL** con un solo byte. La fuente de datos 0 es el archivo original de la consola. Otras fuentes de datos (`ref`) son otros archivos de la consola, como `CafeKr.ttf` para la fuente.

### Diferencias entre archivos descomprimidos

Muchos archivos están comprimidos. Unas pocas frases cambiadas cambian casi todos los bytes comprimidos, así que una diferencia entre los archivos comprimidos sería tan grande como el archivo y llevaría los bytes de Nintendo. Por eso las diferencias se hacen entre los contenidos **descomprimidos**: Yaz0 (`.szs`) se descomprime en su archivo SARC, y zlib en su contenido. La consola descomprime su original de la misma forma, aplica la diferencia, comprueba el SHA-1 del resultado y lo vuelve a comprimir.

Algunos archivos tienen partes comprimidas **dentro**: las páginas zlib de un manual, los diseños Yaz0 dentro de un `.pack`, el cuerpo zlib de un `.oma` de NWF. Para ellos hay un segundo tipo de diferencia, **KDF2**:

- Las *fuentes derivadas* son partes del original, descomprimidas en la consola, que luego puede usar COPY. Así, las partes de Nintendo que no han cambiado se toman de la consola, no del paquete.
- En un *GROUP*, las operaciones construyen una parte descomprimida, y la consola la vuelve a comprimir (zlib, o Yaz0 y LH con los compresores propios del motor).

El resultado se comprueba sobre el archivo entero, partes comprimidas incluidas. Eso solo funciona si el compresor de la consola da exactamente los mismos bytes que la compilación del responsable, así que las herramientas de compilación crean estas partes con exactamente los mismos compresores. Si alguna vez el zlib de la consola diera otros bytes, el SHA-1 no coincidiría y el archivo no se instalaría: seguro, pero sin instalar.

El creador del paquete se detiene si un miembro entero de un archivo de Nintendo (64 bytes o más) fuera a acabar en ADD, y avisa de cada trozo más largo de bytes originales que encuentre ahí. El paquete publicado tiene 424 archivos de diferencias (34 de ellos KDF2), unos 235 MB en total.

### Un paquete para tres regiones

Un archivo de otra región tiene otra ruta, y una ruta que no está en la consola se salta sin decir nada. La misma ruta con otro contenido (otra versión del sistema) recibe una **variante** aparte, que se reconoce por el SHA-1 del original. Así, un solo paquete sirve para consolas japonesas, estadounidenses y europeas.

Hay una variante especial. Algunas consolas todavía tienen el `CafeStd.ttf` coreano de un parche comunitario de 2022. Para esa fuente, el paquete tiene una variante cuyo resultado es el mismo archivo (su diferencia es un solo COPY): el instalador deja la fuente como está e instala todo lo demás. La restauración también la deja.

## 6. En la consola: el instalador

El instalador **Korean Patch** (`kopatch.wuhb`) es una aplicación de Aroma. Monta la memoria interna mediante MochaPayload (libmocha), lee la región y la versión del sistema, y examina cada archivo del paquete:

| Estado | Significado | Qué pasa |
|---|---|---|
| original | el SHA-1 de un original conocido | se instala |
| parcheado | descomprimido, es el resultado conocido | se salta |
| parche antiguo | el resultado de una versión anterior del parche | se actualiza, con la copia de seguridad como original |
| desconocido | ninguno de estos | no se toca |
| ausente | no está en esta consola | se salta |

### Todo o nada

Antes de escribir el primer archivo, se comprueba todo solo leyendo: el estado de cada archivo, los archivos de diferencias y su SHA-1, los lugares para las copias de seguridad, los restos de una ejecución interrumpida y el espacio libre en la tarjeta SD y en la memoria interna. Si un solo archivo no está listo, no se instala **nada** y la pantalla dice por qué. La fuente del sistema es siempre el primer archivo, así que la consola nunca tiene mensajes en coreano sin letras coreanas.

La escritura solo empieza después de mantener pulsado **A** tres segundos. Mientras tanto, el botón HOME y el apagado automático están bloqueados. (Ninguna aplicación puede bloquear el botón POWER).

### Un archivo

1. Se descomprime el original, se aplica la diferencia y se comprueba el resultado con su SHA-1, todo en memoria.
2. El resultado se vuelve a comprimir, se descomprime otra vez y se comprueba de nuevo.
3. El original se copia en `SD:/wiiu/kopatch/backup/<misma ruta>`, se vuelve a leer y se comprueba. Una copia de seguridad que ya esté ahí solo se usa si es este original. La copia de seguridad de otro nunca se sobrescribe.
4. El archivo nuevo se escribe junto al antiguo como `<archivo>.kptmp`, se vuelve a leer y se comprueba. Recibe el propietario, el grupo y los permisos del original.
5. El archivo antiguo se renombra a `<archivo>.kpold`, el nuevo al nombre real, y se borra `<archivo>.kpold`.

Así, en todo momento está en la consola o el original o el resultado terminado. Si se va la corriente a mitad, el instalador encuentra los archivos `.kptmp` y `.kpold` la próxima vez que se inicia y repara el estado:

| Encontrado | Significado | Reparación |
|---|---|---|
| archivo + `.kptmp` | el archivo nuevo no se terminó | borrar `.kptmp` |
| solo `.kpold` | se detuvo entre los dos renombrados | devolver a `.kpold` el nombre real |
| archivo + `.kpold` | el archivo nuevo está en su sitio | borrar `.kpold` (si el archivo está estropeado y `.kpold` es un archivo conocido: volver a poner `.kpold`) |
| solo `.kptmp` | falta el archivo, solo queda la copia nueva | usar `.kptmp` si es el resultado; si no, copiar la copia de seguridad |

Cada paso se escribe en `SD:/wiiu/kopatch/log.txt`.

### La restauración

**X: Restore from backup** (restaurar desde la copia de seguridad) vuelve a escribir las copias de seguridad de la misma forma segura, pero solo encima de archivos que este paquete reconoce como su resultado. Un archivo que ha cambiado desde entonces (por una actualización del sistema, por ejemplo) no se sobrescribe con una copia de seguridad antigua. Las copias de seguridad no se borran.

Si está instalado el plugin de fuente en la SD `kopatch-font.wps`, la restauración también ofrece desactivarlo: después de una restauración sin fallos, renombra el archivo a `kopatch-font.wps.off`. Aroma solo carga archivos `.wps`, y solo cuando arranca la consola. Una instalación posterior ofrece volver a activarlo. Estos dos nombres son los únicos archivos de la tarjeta SD que renombra el instalador.

### Por qué hay que cortar la corriente

La consola carga sus fuentes del sistema en la memoria al arrancar, y las aplicaciones las toman de ahí. Por eso un `CafeStd.ttf` nuevo solo se usa después de reiniciar. En la consola probada, solo apareció después de desenchufar el cable de alimentación, y por eso la guía lo pide. El instalador compara el SHA-1 de la fuente en memoria con el archivo y muestra si se está usando la fuente nueva.

## 7. Sin cambiar la consola: kopatch-font

El plugin de Aroma `kopatch-font.wps` trabaja solo en la memoria:

- **Fuente.** Las aplicaciones obtienen la fuente estándar con `OSGetSharedData`. El plugin responde en su lugar con una copia de `SD:/wiiu/kopatch/CafeStd.ttf`, si ese archivo es una fuente completa de entre 100 KB y 16 MB y no es exactamente la fuente que ya tiene la consola.
- **Caracteres chinos.** Una fuente con caracteres chinos (`CafeStd-cn.ttf`) solo se da al software del sistema (IDs de título `00050010…` y `00050030…`), nunca a los juegos: con ella, un juego perdió los espacios entre las palabras en inglés. Por defecto, solo se usa cuando la escritura en chino está activada en nuestro Teclado multilingüe, un programa aparte.
- **Nombres.** Cuando el menú de Wii U, el Registro diario u otra aplicación lee `meta.xml` o la base de datos de iconos del menú, los nombres de `SD:/wiiu/kopatch/names.txt` sustituyen a los nombres de las aplicaciones del sistema.

Sin el plugin, todo queda como antes. El archivo de fuente no está en la descarga: cada uno lo crea con `tools/font_merge.py` a partir de las fuentes de su propia consola.

## 8. GamePad en coreano

El GamePad dibuja él mismo algunas pantallas, sin la consola: el Mando de TV, el Inicio rápido y algunas guías, como la de recibir notificaciones. Sus imágenes están guardadas en el GamePad, un juego de imágenes para su idioma. La consola tiene una copia del juego de cada idioma, `lang_NN.bin` (títulos `0005001010044000`, `…4100`, `…4200`), y lo envía al GamePad cuando cambia el idioma.

GamePad en coreano sigue el mismo camino:

1. Lee el `lang_NN.bin` de la consola para el idioma del GamePad y aplica el parche `ko_NN.kpd` de la tarjeta SD. El parche es una diferencia XOR (formato KOGP 1). Sin el archivo de la consola, no es ninguna imagen.
2. El original y el resultado tienen que tener el SHA-256 que conoce la aplicación (13 idiomas, versión de los datos de idioma 0x1702). El archivo también se comprueba por dentro: su cabecera, un CRC32 de cada bloque, su tabla y sus imágenes. **Ante la duda, se detiene sin escribir.**
3. El GamePad tiene que informar de la misma versión, un nivel de batería de al menos 4 y el cargador conectado. El usuario confirma desconectando y volviendo a conectar el cargador, y luego pulsando tres botones que se muestran en la TV, porque la pantalla del GamePad se apaga mientras recibe.
4. La propia función de la consola para cambiar de idioma envía el archivo (unos tres minutos). Si hay un fallo, una desconexión o se agota el tiempo, la aplicación se detiene y no vuelve a intentarlo por sí sola.
5. Justo antes de activar los datos nuevos, se vuelve a leer el GamePad. Después del cambio, la aplicación comprueba que el GamePad usa ahora su otro banco de almacenamiento.

Un detalle: si los primeros cuatro bytes del archivo (idioma, versión y un último byte) son iguales a los del GamePad, el sistema no envía nada. Por eso la aplicación cambia solo ese último byte, al número de la operación. La consola no lo lee como idioma ni como versión.

**원본으로 되돌리기** (volver al original) envía de la misma forma el `lang_NN.bin` original de la consola. El firmware del GamePad nunca se toca. Pero si se corta la corriente o la conexión mientras se escriben los datos de idioma, las pantallas del GamePad pueden quedarse estropeadas, y puede que no haya ninguna forma oficial de repararlas. La aplicación se probó con un solo GamePad.

## 9. Qué no se cambia

El idioma y la región de la consola, los usuarios, los Mii y los datos de guardado, los juegos, vWii, la fuente coreana `CafeKr.ttf` y el firmware del GamePad. Qué cambia y cómo deshacerlo se indica en el [README](../readme/es.md#qué-cambia).

## Dónde encontrarlo en el código fuente

| Tema | Archivo |
|---|---|
| textos en MSBT, SARC, packs | `tools/msbt.py`, `tools/container.py`, `tools/build_pack.py`, `tools/apps.py` |
| texto que no cabe, otras comprobaciones | `tools/fitcheck.py`, `tools/trcheck.py`, `tools/lint.py` |
| fuente | `tools/font_merge.py` |
| imágenes | `tools/build_images.py`, `tools/texture.py`, `tools/masters.py` |
| manuales | `tools/manual.py` |
| creador del paquete | `tools/kpkg.py`, `tools/kpkg_diff.py`, `tools/kpkg_wrap.py` |
| aplicar, comprobar, copia de seguridad, restaurar, reparar | `engine/src/install.c`, `engine/src/diff.c`, `engine/src/wrap.c` |
| pantallas del instalador y llamadas a la consola | `homebrew/src/ui.c`, `homebrew/src/platform_wiiu.c` |
| GamePad en coreano | `homebrew/gamepad-write/core/langcore.c`, `homebrew/gamepad-write/source/pad.c` |
| plugin de fuente en la SD | `sdfont/src/main.cpp` |
