# Como funciona o Patch coreano para a Wii U

[English](en.md) · [한국어](ko.md) · [日本語](ja.md) · [简体中文](zh_cn.md) · [繁體中文](zh_tw.md) · [Français](fr.md) · [Deutsch](de.md) · [Italiano](it.md) · [Español](es.md) · **Português** · [Nederlands](nl.md) · [Русский](ru.md)

Esta página explica de onde vem o coreano, porque é que a transferência não contém ficheiros da Nintendo, o que o instalador faz na consola e como funcionam o GamePad em coreano e o plugin de tipo de letra no SD. Não precisas dela para instalar o patch. Para isso, vê o [README](../readme/pt.md).

## 1. O que tem de mudar

O software do sistema da Wii U é um conjunto de títulos na memória interna da consola (MLC). Os textos, as imagens e os tipos de letra são ficheiros dentro deles:

| O quê | Onde (exemplos) | Tipo de ficheiro |
|---|---|---|
| tipo de letra do sistema | título `0005001B10042400`, `content/CafeStd.ttf` | tipo de letra TrueType |
| mensagens das Definições da Consola, das Definições de Utilizador … | `content/Common/Message/AllMessage.szs` | ficheiros MSBT num arquivo SARC, comprimido com Yaz0 |
| Menu HOME, ecrãs de erro | `Hbm.pack`, `erreula.pack` | arquivos com layouts e mensagens |
| nomes das aplicações | `meta/meta.xml` | XML |
| Miiverse, Nintendo eShop, Navegador de Internet, Definições da Conta | `.oma` | arquivos da framework NWF, com partes comprimidas com zlib |
| aplicações incluídas como o Editor Mii ou a Transferência de Dados | `.msbt`, `.msbt.zlb`, `.sgarc` | MSBT, sozinho ou empacotado |
| manuais eletrónicos | `.bfma` | arquivos com páginas comprimidas com zlib e imagens JPEG |
| Wii U Chat | `content/art/FE/<idioma>.data` | uma tabela de cadeias própria (NLOC) |

As consolas japonesas, americanas e europeias têm títulos diferentes para a mesma aplicação (o ID do título difere num algarismo: 0 Japão, 1 Américas, 2 Europa), e os ficheiros lá dentro não são exatamente iguais. O pacote publicado abrange 697 ficheiros das três regiões.

## 2. Os textos em coreano

A tradução é guardada como texto em `translations/`: para cada mensagem, a sua etiqueta no ficheiro japonês e a frase em coreano. As etiquetas de controlo (cores, variáveis como o nome de um utilizador, quebras de linha) escrevem-se como `{group:kind:value}` e têm de ficar onde o original as tem. As frases que só existem no software americano e europeu, ou cujas etiquetas lá estão dispostas de outra forma, são traduzidas do inglês (`translations/regional/`).

As ferramentas voltam a pôr estas frases nos ficheiros da própria consola e não mudam mais nada: num ficheiro MSBT, só o bloco de texto é reconstruído, os outros blocos ficam iguais byte a byte. Antes de uma publicação, são feitas verificações sobre tudo:

- `tools/fitcheck.py` mede cada frase com o tipo de letra e a caixa de texto do seu layout (BFLYT) e assinala o texto que não caberia.
- `tools/trcheck.py` verifica se as etiquetas vêm aos pares, os espaços, as partículas depois das variáveis e os termos do glossário.
- `tools/manual.py` volta a paginar as páginas dos manuais, e `tools/manual_overlap.py` procura linhas em coreano que agora tapam uma imagem.

Os termos e o estilo seguem a 3DS coreana oficial da Nintendo ([guia de estilo](../style-guide-ko.md), em coreano).

## 3. As letras coreanas

Todas as Wii U já têm um tipo de letra coreano, `CafeKr.ttf`, mas o software do sistema desenha a maior parte dos textos com o tipo de letra padrão `CafeStd.ttf`, que não tem hangul. `tools/font_merge.py` cria um novo `CafeStd.ttf`: o original, mais os contornos de todas as 11 172 sílabas hangul (e dos jamo de compatibilidade) de `CafeKr.ttf`. As letras que já lá estavam não mudam.

No pacote, este tipo de letra não é guardado como tipo de letra. A sua diferença (vê abaixo) indica `CafeKr.ttf` como segunda fonte, por isso os contornos hangul são copiados na consola a partir do `CafeKr.ttf` da própria consola.

## 4. As imagens em coreano

Alguns textos são imagens: os logótipos de carregamento do Miiverse, da Nintendo eShop e do Navegador de Internet, o ecrã inicial da Transferência de Dados, as imagens de guia na TV das Definições da Consola e das Definições de Utilizador, e imagens nos manuais. Para cada uma existe uma imagem em coreano acabada (um "master"). O repositório não contém os masters, porque são desenhados por cima das imagens da Nintendo. Contém a **diferença XOR** entre cada master e a textura original da consola (`translations/images/diff/`). Só com o mesmo original a diferença devolve o master, e o seu SHA-1 é verificado.

Depois, `tools/texture.py` codifica o master como o original: o mesmo tamanho, o mesmo formato GX2, o mesmo tiling e swizzling. Os blocos de 4×4 píxeis que não mudaram mantêm os bytes originais. Um master vai para todas as regiões e todos os lugares de idioma do mesmo arquivo.

## 5. Um pacote feito de diferenças

O patch é criado uma só vez pelo responsável do projeto, a partir dos ficheiros originais das três regiões: `tools/build_release.py` cria os ficheiros em coreano, e `tools/kpkg.py build` compara cada um com o seu original e escreve só a **diferença**. O formato está descrito com exatidão em [package-format.md](../package-format.md) (em coreano). Em resumo:

- `manifest.txt` enumera cada ficheiro: o seu caminho, o SHA-1 do original, como o ficheiro está empacotado, o SHA-1 do resultado e o nome da sua diferença.
- Uma diferença (`.kdf`) é uma lista de três operações que constroem o resultado desde o início: **COPY** um pedaço de uma fonte, **ADD** bytes novos, **FILL** com um só byte. A fonte 0 é o ficheiro original da consola. Outras fontes (`ref`) são outros ficheiros da consola, como `CafeKr.ttf` para o tipo de letra.

### Diferenças entre ficheiros descomprimidos

Muitos ficheiros estão comprimidos. Algumas frases alteradas mudam quase todos os bytes comprimidos, por isso uma diferença entre os ficheiros comprimidos seria tão grande como o ficheiro e levaria os bytes da Nintendo. É por isso que as diferenças são feitas entre os conteúdos **descomprimidos**: Yaz0 (`.szs`) é descomprimido para o seu arquivo SARC, zlib para o seu conteúdo. A consola descomprime o seu original da mesma forma, aplica a diferença, verifica o SHA-1 do resultado e volta a comprimi-lo.

Alguns ficheiros têm partes comprimidas **lá dentro**: as páginas zlib de um manual, os layouts Yaz0 dentro de um `.pack`, o corpo zlib de um `.oma` da NWF. Para estes há um segundo tipo de diferença, **KDF2**:

- As *fontes derivadas* são partes do original, descomprimidas na consola, que o COPY pode depois usar. Assim, as partes da Nintendo que não mudaram são tiradas da consola, não do pacote.
- Num *GROUP*, as operações constroem uma parte descomprimida, e a consola volta a comprimi-la (zlib, ou Yaz0 e LH com os compressores próprios do motor).

O resultado é verificado sobre o ficheiro inteiro, partes comprimidas incluídas. Isso só funciona se o compressor da consola der exatamente os mesmos bytes que a compilação do responsável, por isso as ferramentas de compilação criam estas partes com exatamente os mesmos compressores. Se o zlib da consola alguma vez desse outros bytes, o SHA-1 não coincidiria e o ficheiro não seria instalado: seguro, mas não instalado.

O criador do pacote para se um membro inteiro de um ficheiro da Nintendo (64 bytes ou mais) fosse acabar em ADD, e avisa de cada pedaço mais longo de bytes originais que lá encontre. O pacote publicado tem 424 ficheiros de diferenças (34 deles KDF2), cerca de 235 MB no total.

### Um pacote para três regiões

Um ficheiro de outra região tem outro caminho, e um caminho que não existe na consola é saltado sem aviso. O mesmo caminho com outro conteúdo (outra versão do sistema) recebe uma **variante** à parte, reconhecida pelo SHA-1 do original. Assim, um só pacote serve consolas japonesas, americanas e europeias.

Há uma variante especial. Algumas consolas ainda têm o `CafeStd.ttf` coreano de um patch comunitário de 2022. Para esse tipo de letra, o pacote tem uma variante cujo resultado é o mesmo ficheiro (a sua diferença é um só COPY): o instalador deixa o tipo de letra como está e instala todo o resto. O restauro também o deixa.

## 6. Na consola: o instalador

O instalador **Korean Patch** (`kopatch.wuhb`) é uma aplicação do Aroma. Monta a memória interna através do MochaPayload (libmocha), lê a região e a versão do sistema e examina cada ficheiro do pacote:

| Estado | Significado | O que acontece |
|---|---|---|
| original | o SHA-1 de um original conhecido | é instalado |
| com o patch | descomprimido, é o resultado conhecido | é saltado |
| patch antigo | o resultado de uma versão anterior do patch | é atualizado, com a cópia de segurança como original |
| desconhecido | nenhum destes | não é tocado |
| ausente | não está nesta consola | é saltado |

### Tudo ou nada

Antes de o primeiro ficheiro ser escrito, tudo é verificado só por leitura: o estado de cada ficheiro, os ficheiros de diferenças e o seu SHA-1, os locais das cópias de segurança, restos de uma execução interrompida e o espaço livre no cartão SD e na memória interna. Se um só ficheiro não estiver pronto, **nada** é instalado e o ecrã diz porquê. O tipo de letra do sistema é sempre o primeiro ficheiro, por isso a consola nunca tem mensagens em coreano sem letras coreanas.

A escrita só começa depois de **A** ser mantido premido durante três segundos. Entretanto, o botão HOME e o desligar automático ficam bloqueados. (Nenhuma aplicação consegue bloquear o botão POWER.)

### Um ficheiro

1. O original é descomprimido, a diferença aplicada e o resultado verificado com o seu SHA-1, tudo em memória.
2. O resultado é comprimido outra vez, descomprimido mais uma vez e verificado de novo.
3. O original é copiado para `SD:/wiiu/kopatch/backup/<mesmo caminho>`, relido e verificado. Uma cópia de segurança que já lá esteja só é usada se for este original. A cópia de segurança de outra pessoa nunca é substituída.
4. O ficheiro novo é escrito ao lado do antigo como `<ficheiro>.kptmp`, relido e verificado. Recebe o dono, o grupo e as permissões do original.
5. O ficheiro antigo muda de nome para `<ficheiro>.kpold`, o novo passa a ter o nome verdadeiro, e `<ficheiro>.kpold` é apagado.

Assim, em qualquer momento está na consola ou o original ou o resultado acabado. Se a energia falhar a meio, o instalador encontra os ficheiros `.kptmp` e `.kpold` no seu próximo arranque e repara o estado:

| Encontrado | Significado | Reparação |
|---|---|---|
| ficheiro + `.kptmp` | o ficheiro novo não ficou acabado | apagar `.kptmp` |
| só `.kpold` | parou entre as duas mudanças de nome | dar outra vez o nome verdadeiro a `.kpold` |
| ficheiro + `.kpold` | o ficheiro novo está no lugar | apagar `.kpold` (se o ficheiro estiver estragado e `.kpold` for um ficheiro conhecido: repor `.kpold`) |
| só `.kptmp` | o ficheiro falta, só resta a cópia nova | usar `.kptmp` se for o resultado; senão, copiar a cópia de segurança |

Cada passo é registado em `SD:/wiiu/kopatch/log.txt`.

### O restauro

**X: Restore from backup** (restaurar a partir da cópia de segurança) volta a escrever as cópias de segurança da mesma forma segura, mas só por cima de ficheiros que este pacote reconhece como o seu resultado. Um ficheiro que entretanto mudou (por uma atualização do sistema, por exemplo) não é substituído por uma cópia de segurança antiga. As cópias de segurança não são apagadas.

Se o plugin de tipo de letra no SD `kopatch-font.wps` estiver instalado, o restauro também oferece desativá-lo: depois de um restauro sem falhas, muda o nome do ficheiro para `kopatch-font.wps.off`. O Aroma só carrega ficheiros `.wps`, e só quando a consola arranca. Uma instalação posterior oferece voltar a ativá-lo. Estes dois nomes são os únicos ficheiros no cartão SD cujo nome o instalador muda.

### Porque é preciso cortar a energia

A consola carrega os seus tipos de letra do sistema para a memória quando arranca, e as aplicações vão buscá-los aí. Por isso, um novo `CafeStd.ttf` só é usado depois de reiniciar. Na consola testada, só apareceu depois de tirar o cabo de alimentação da tomada, e é por isso que o guia o pede. O instalador compara o SHA-1 do tipo de letra em memória com o ficheiro e mostra se o novo tipo de letra está em uso.

## 7. Sem alterar a consola: kopatch-font

O plugin do Aroma `kopatch-font.wps` funciona só em memória:

- **Tipo de letra.** As aplicações obtêm o tipo de letra padrão com `OSGetSharedData`. O plugin responde em vez disso com uma cópia de `SD:/wiiu/kopatch/CafeStd.ttf`, se esse ficheiro for um tipo de letra completo de 100 KB a 16 MB e não for exatamente o tipo de letra que a consola já tem.
- **Caracteres chineses.** Um tipo de letra com caracteres chineses (`CafeStd-cn.ttf`) só é dado ao software do sistema (IDs de título `00050010…` e `00050030…`), nunca aos jogos: com ele, um jogo perdeu os espaços entre as palavras em inglês. Por predefinição, só é usado quando a escrita em chinês está ativada no nosso Teclado multilingue, um programa à parte.
- **Nomes.** Quando o Menu Wii U, o Registo Diário ou outra aplicação lê `meta.xml` ou a base de dados de ícones do menu, os nomes em `SD:/wiiu/kopatch/names.txt` substituem os nomes das aplicações do sistema.

Sem o plugin, fica tudo como antes. O ficheiro do tipo de letra não está na transferência: cada pessoa cria-o com `tools/font_merge.py` a partir dos tipos de letra da sua própria consola.

## 8. GamePad em coreano

O GamePad desenha ele próprio alguns ecrãs, sem a consola: o Comando da TV, o Início rápido e alguns guias, como o de receber notificações. As imagens deles estão guardadas no GamePad, um conjunto para o seu idioma. A consola tem uma cópia do conjunto de cada idioma, `lang_NN.bin` (títulos `0005001010044000`, `…4100`, `…4200`), e envia-a ao GamePad quando o idioma muda.

O GamePad em coreano segue o mesmo caminho:

1. Lê o `lang_NN.bin` da consola para o idioma do GamePad e aplica o patch `ko_NN.kpd` do cartão SD. O patch é uma diferença XOR (formato KOGP 1). Sem o ficheiro da consola, não é imagem nenhuma.
2. O original e o resultado têm de ter o SHA-256 que a aplicação conhece (13 idiomas, versão dos dados de idioma 0x1702). O ficheiro também é verificado por dentro: o cabeçalho, um CRC32 de cada bloco, a tabela e as imagens. **Na dúvida, para sem escrever.**
3. O GamePad tem de comunicar a mesma versão, um nível de bateria de pelo menos 4 e o carregador ligado. O utilizador confirma desligando e voltando a ligar o carregador e, depois, premindo três botões mostrados na TV, porque o ecrã do GamePad se apaga durante a receção.
4. A própria função da consola para mudar de idioma envia o ficheiro (cerca de três minutos). Se houver uma falha, uma desconexão ou o tempo se esgotar, a aplicação para e não volta a tentar sozinha.
5. Mesmo antes de os dados novos serem ativados, o GamePad é lido outra vez. Depois da mudança, a aplicação verifica se o GamePad usa agora o seu outro banco de armazenamento.

Um pormenor: se os primeiros quatro bytes do ficheiro (idioma, versão e um último byte) forem iguais aos do GamePad, o sistema não envia nada. Por isso, a aplicação muda só esse último byte, para o número da operação. A consola não o lê como idioma nem como versão.

**원본으로 되돌리기** (voltar ao original) envia da mesma forma o `lang_NN.bin` original da consola. O firmware do GamePad nunca é tocado. Mas se a energia ou a ligação falhar durante a escrita dos dados de idioma, os ecrãs do GamePad podem ficar estragados, e pode não haver nenhuma forma oficial de os reparar. A aplicação foi testada com um só GamePad.

## 9. O que não é alterado

O idioma e a região da consola, os utilizadores, os Mii e os dados guardados, os jogos, a vWii, o tipo de letra coreano `CafeKr.ttf` e o firmware do GamePad. O que é alterado e como desfazer está no [README](../readme/pt.md#o-que-é-alterado).

## Onde encontrar no código-fonte

| Assunto | Ficheiro |
|---|---|
| textos em MSBT, SARC, packs | `tools/msbt.py`, `tools/container.py`, `tools/build_pack.py`, `tools/apps.py` |
| texto que não cabe, outras verificações | `tools/fitcheck.py`, `tools/trcheck.py`, `tools/lint.py` |
| tipo de letra | `tools/font_merge.py` |
| imagens | `tools/build_images.py`, `tools/texture.py`, `tools/masters.py` |
| manuais | `tools/manual.py` |
| criador do pacote | `tools/kpkg.py`, `tools/kpkg_diff.py`, `tools/kpkg_wrap.py` |
| aplicar, verificar, cópia de segurança, restaurar, reparar | `engine/src/install.c`, `engine/src/diff.c`, `engine/src/wrap.c` |
| ecrãs do instalador e chamadas à consola | `homebrew/src/ui.c`, `homebrew/src/platform_wiiu.c` |
| GamePad em coreano | `homebrew/gamepad-write/core/langcore.c`, `homebrew/gamepad-write/source/pad.c` |
| plugin de tipo de letra no SD | `sdfont/src/main.cpp` |
