[English](../../README.md) · [한국어](ko.md) · [日本語](ja.md) · [简体中文](zh_cn.md) · [繁體中文](zh_tw.md) · [Français](fr.md) · [Deutsch](de.md) · [Italiano](it.md) · [Español](es.md) · **Português** · [Nederlands](nl.md) · [Русский](ru.md)

# Patch coreano para a Wii U

A Wii U nunca foi vendida na Coreia, por isso o software do sistema não tem coreano. Este patch mostra em coreano o software do sistema das consolas japonesas, americanas e europeias: o Menu Wii U, as Definições da Consola, as Definições de Utilizador, o Controlo Parental, a Lista de Amigos, o Miiverse, a Nintendo eShop, o Menu HOME e mais. Também pode pôr imagens em coreano no ecrã do Wii U GamePad.

> [!CAUTION]
> **O coreano no ecrã do GamePad tem um risco.** Escreve as imagens de idioma do GamePad, não o firmware. Mas se a energia ou a ligação falhar durante a escrita, o ecrã do GamePad pode ficar estragado, e pode não haver nenhuma forma oficial de o reparar. A aplicação guarda as imagens originais da consola e pode voltar a escrevê-las a qualquer momento. Foi testada numa consola real com **um só GamePad**. Usa-a por tua conta e risco. Vê [GamePad em coreano](#gamepad-em-coreano).
>
> **Se se estragar, a única reparação conhecida é de hardware:** abrir o GamePad, soldar ao chip flash (Micron 25Q256A) ou dessoldá-lo e reescrever a flash com um programador SPI. Use apenas se aceitar isso. Referências: [WiiUBrew: GamePad](https://wiiubrew.org/wiki/GamePad) · [GBAtemp: Gamepad repair guide / tools](https://gbatemp.net/threads/idea-gamepad-repair-guide-tools.665684/) · [Kuribo64: WiiU gamepad haxing](https://kuribo64.net/board/thread.php?pid=79544) · [NESdev: Hacking the Wii U Gamepad](https://forums.nesdev.org/viewtopic.php?t=25464)

> [!IMPORTANT]
> **Testado numa consola real: só uma Wii U japonesa** (sistema 5.5.5 J, Aroma na compilação de 2026-07-04, um GamePad). As consolas americanas e europeias foram verificadas **só num PC** (Cemu 2.6, e instalação e restauro do patch em cópias dos ficheiros originais). **Não foram testadas numa consola real.** Vê [O que foi testado](#o-que-foi-testado).

## Imagens

Numa Wii U japonesa real, capturadas com uma placa de captura:

| Menu Wii U | Menu HOME |
|---|---|
| ![Menu Wii U](../images/real-wiiu-menu.png) | ![Menu HOME](../images/real-home-menu.png) |
| **Definições da Consola** | **Definições de Utilizador** |
| ![Definições da Consola](../images/real-system-settings.png) | ![Definições de Utilizador](../images/real-user-settings.png) |
| **Registo Diário** | **Registo Diário, um dia** |
| ![Registo Diário](../images/real-daily-log-month.png) | ![Registo Diário, um dia](../images/real-daily-log-day.png) |
| **Lista de Amigos** | **Gestão de Transferências** |
| ![Lista de Amigos](../images/real-friend-list.png) | ![Gestão de Transferências](../images/real-download-management.png) |
| **Miiverse** (num servidor alternativo) | |
| ![Miiverse](../images/real-miiverse.png) | |

O ID da Nintendo Network em duas imagens está desfocado. Os nomes dos jogos e das comunidades ficam como estão.

Fotografias do GamePad real com **GamePad em coreano**:

| Comando da TV | Início rápido, com o nome de um jogo |
|---|---|
| ![Comando da TV](../images/gamepad-tv-remote.jpg) | ![Início rápido, com o nome de um jogo](../images/gamepad-quick-start-name.jpg) |
| **Definições do início rápido** | **Guia do início rápido (1)** |
| ![Definições do início rápido](../images/gamepad-quick-start-settings.jpg) | ![Guia do início rápido (1)](../images/gamepad-quick-start-guide-1.jpg) |
| **Guia do início rápido (2)** | **Guia para receber notificações** |
| ![Guia do início rápido (2)](../images/gamepad-quick-start-guide-2.jpg) | ![Guia para receber notificações](../images/gamepad-notifications-guide.jpg) |

Software do sistema americano e europeu no **emulador Cemu** (não é uma consola real):

| | Americano | Europeu |
|---|---|---|
| Definições da Consola (ecrã do GamePad) | ![Definições da Consola americanas](../images/emu-settings-usa.png) | ![Definições da Consola europeias](../images/emu-settings-eur.png) |
| Controlo Parental | ![Controlo Parental americano](../images/emu-parental-controls-usa.png) | ![Controlo Parental europeu](../images/emu-parental-controls-eur.png) |
| Informações sobre Saúde e Segurança | ![Informações sobre Saúde e Segurança americanas](../images/emu-health-and-safety-usa.png) | ![Informações sobre Saúde e Segurança europeias](../images/emu-health-and-safety-eur.png) |

Os ecrãs do instalador **Korean Patch**. Os dois ecrãs iniciais foram capturados na mesma Wii U japonesa depois de instalar o patch (283 ficheiros numa consola japonesa). Os outros não são fotografias: foram desenhados num PC pelo próprio código de desenho do instalador (`homebrew/src/gfx.cpp`, com o programa de teste em `homebrew/host_stub/`) e pelos tipos de letra de uma consola, com uma lista de exemplo curta de 11 ficheiros (o pacote real tem 697):

| Ecrã inicial | Ecrã inicial, em inglês (botão −) |
|---|---|
| ![Ecrã inicial](../images/real-installer-main-ko.png) | ![Ecrã inicial, em inglês](../images/real-installer-main-en.png) |
| **Mantém A premido para começar** | **Mantém A premido para começar, em inglês** |
| ![Mantém A premido para começar](../images/installer-confirm-ko.png) | ![Mantém A premido para começar, em inglês](../images/installer-confirm-en.png) |
| **Durante a escrita** | **Restauro, com o plugin de tipo de letra no SD** |
| ![Durante a escrita](../images/installer-progress-ko.png) | ![Restauro, com o plugin de tipo de letra no SD](../images/installer-restore-ko.png) |
| **Terminado** | **Terminado, em inglês** |
| ![Terminado](../images/installer-report-ko.png) | ![Terminado, em inglês](../images/installer-report-en.png) |

> [!WARNING]
> **Este patch substitui ficheiros do sistema da consola**: o tipo de letra do sistema e os ficheiros de mensagens das aplicações do sistema. Se um ficheiro estiver errado, o Menu Wii U pode deixar de arrancar. Antes de instalar, faz uma cópia de segurança da consola (a NAND e, se puderes, a MLC) e prepara uma forma de a reparar que funcione mesmo sem o Menu Wii U, como o [UDPIH](https://github.com/GaryOderNichts/udpih) com o [recovery_menu](https://github.com/GaryOderNichts/recovery_menu).

> [!NOTE]
> **Não há ficheiros da Nintendo neste repositório.** Contém os textos em coreano, as diferenças entre as imagens em coreano e as imagens da própria consola, e as ferramentas. A transferência contém os programas e as diferenças entre os ficheiros originais da consola e os ficheiros em coreano. Os ficheiros em coreano são criados na tua consola a partir dos ficheiros dela.

## O que faz

- **Software do sistema em coreano**: Menu Wii U, Definições da Consola, Controlo Parental, Definições de Utilizador, Registo Diário, Notificações, Lista de Amigos, Menu HOME, ecrãs de erro e nomes das aplicações, e as aplicações incluídas Editor Mii, Transferência de Dados, Atualização da Consola, Gestão de Transferências, Navegador de Internet, Nintendo eShop, Miiverse, Definições da Conta e Wii U Chat
- **Uma tradução nova.** Segue os termos e o estilo da 3DS coreana oficial da Nintendo, como se a Nintendo tivesse lançado a Wii U na Coreia. Não foram usadas traduções nem tipos de letra de patches coreanos de outras pessoas
- **Letras coreanas**: as 11 172 sílabas hangul do tipo de letra coreano que já existe em todas as Wii U (`CafeKr.ttf`) são acrescentadas ao tipo de letra padrão do sistema (`CafeStd.ttf`), por isso também aparecem os nomes e alcunhas escritos em coreano
- **Coreano nas imagens**: os logótipos de carregamento do Miiverse, da Nintendo eShop e do Navegador de Internet, o ecrã inicial da Transferência de Dados e as imagens de guia na TV das Definições da Consola e das Definições de Utilizador
- **Consolas japonesas, americanas e europeias**. O coreano aparece seja qual for o idioma da consola
- **Duas formas de usar**: instalar na consola com a aplicação de instalação, ou carregar o tipo de letra coreano e os nomes das aplicações a partir do cartão SD com o plugin `kopatch-font` (nada é escrito na consola)
- **GamePad em coreano** (opcional): imagens em coreano no ecrã do GamePad, e as imagens originais de volta com um só botão
- Os termos de utilização ficam no idioma original (uma tradução não tem valor legal). Os títulos, os botões e os menus que os abrem estão em coreano

## Instalação em resumo

1. Precisas de uma Wii U japonesa, americana ou europeia com o [Aroma](https://wiiu.hacks.guide/aroma/getting-started) e de um cartão SD formatado em FAT32 com cerca de 1 GB livre.
2. Faz uma cópia de segurança da consola e prepara uma forma de a reparar (vê acima).
3. Transfere o zip a partir de **Releases** e copia a pasta `wiiu` para a raiz do cartão SD. Contém:
   - `wiiu/apps/kopatch.wuhb`: o instalador **Korean Patch**. Também tem o **GamePad em coreano**
   - `wiiu/apps/kopatch-backup.wuhb`: o **Korean Patch Backup**, que copia os ficheiros da consola que o patch substitui para `wiiu/kopatch/console-backup-N` no cartão SD. Só lê a consola
   - `wiiu/apps/kopatch-gamepad.wuhb`: o **GamePad Check**, que só lê (vê abaixo)
   - `wiiu/kopatch/`: o pacote (`manifest.txt` e `diffs/`) para as três regiões, `backup-list.txt` para o Korean Patch Backup e `gamepad/ko_00.kpd` … `ko_12.kpd` para o GamePad em coreano
4. Inicia a Wii U com o Aroma. Se quiseres, executa primeiro o **Korean Patch Backup** e guarda a pasta dele no teu PC.
5. Abre **Korean Patch** no Menu Wii U.
6. Verifica a lista, prime **A** e mantém **A** premido durante três segundos para começar. Não desligues a consola nem tires o cartão SD até terminar.
7. Quando terminar sem problemas, carrega em **B** para voltar ao menu Wii U. Desliga a consola com o botão POWER, tira o cabo de alimentação da tomada, espera 10 segundos, volta a ligá-lo e liga a consola. Na consola testada, o novo tipo de letra só apareceu depois de desligar o transformador da tomada, por isso não saltes este passo.

O instalador verifica cada ficheiro antes de o alterar. Se um ficheiro não for o original que espera (outra região, outra versão do sistema, outro patch), não instala nada e diz-te porquê. O instalador guarda uma cópia de segurança dos originais em `wiiu/kopatch/backup/`; **X: Restore from backup** (restaurar a partir da cópia de segurança) volta a pô-los no lugar. Não apagues esta pasta. Se o plugin `kopatch-font.wps` estiver no cartão SD, o restauro também oferece desativá-lo (**Y**, sim por predefinição): muda-lhe o nome para `kopatch-font.wps.off`, o que tem efeito depois de reiniciar. Uma instalação posterior oferece voltar a ativá-lo. Os ecrãs do instalador estão em coreano; o botão − muda-os para inglês. Os ficheiros alterados por outro patch são copiados para `wiiu/kopatch/backup-other/`. Se premires **X** no ecrã de instalação, o instalador descarrega os originais do servidor da Nintendo, repõe-nos e instala. Ao restaurar faz o mesmo para os ficheiros sem cópia de segurança (precisa de Internet; ainda não testado numa consola real).

### Sem alterar a consola: plugin de tipo de letra no SD

O zip também tem a pasta `optional-sd-font-plugin`. O plugin do Aroma `kopatch-font.wps` (põe-no em `wiiu/environments/aroma/plugins/`) dá às aplicações o tipo de letra `wiiu/kopatch/CafeStd.ttf` do cartão SD em vez do tipo de letra da consola, e substitui os nomes das aplicações do sistema pelos nomes em `wiiu/kopatch/names.txt`. Não escreve nada na consola. Sem o plugin, fica tudo como antes.

- **O ficheiro do tipo de letra não está na transferência.** Cria-o num PC a partir dos tipos de letra da tua própria consola: copia `CafeStd.ttf` e `CafeKr.ttf` de `storage_mlc/sys/title/0005001b/10042400/content/` da tua consola (por exemplo, por FTP), depois executa `python tools/font_merge.py --std CafeStd.ttf --kr CafeKr.ttf --out CafeStd-ko.ttf` (Python 3.11 e `pip install fonttools`) e copia o resultado para o cartão SD como `wiiu/kopatch/CafeStd.ttf`.
- Se esse ficheiro for exatamente o tipo de letra que a consola já tem (por exemplo, depois de instalares o patch), o plugin não substitui nada.
- **Caracteres chineses** (para texto escrito com um teclado chinês, como nomes de pastas): cria `wiiu/kopatch/CafeStd-cn.ttf` da mesma forma, acrescentando `--cn CafeCn.ttf` (da mesma pasta). A definição do plugin **Chinese characters** decide quando é usado: *with the Chinese keyboard* (predefinição: só quando um plugin de teclado multilingue à parte tem a escrita em chinês ativada em `wiiu/ukbd_settings.txt`), *off* ou *on*. A alteração aplica-se a partir do próximo arranque da consola. Este tipo de letra só é dado ao software do sistema, nunca aos jogos: com ele, um jogo (Wii Sports Club) perdeu os espaços entre as palavras em inglês.

## GamePad em coreano

> [!WARNING]
> - Escreve as **imagens de idioma** do GamePad. Não mexe no firmware do GamePad.
> - Se a energia ou a ligação ao GamePad falhar durante a escrita, o ecrã do GamePad pode ficar estragado. **Pode não haver nenhuma forma oficial de o reparar.**
> - O ficheiro em coreano é criado na consola a partir do ficheiro de imagens dela, e os dois são comparados com valores conhecidos antes de se enviar alguma coisa. **원본으로 되돌리기** (voltar ao original) volta a escrever as imagens originais da consola a qualquer momento.
> - Foi testado numa consola real com **um só GamePad**.
> - Usa-o por tua conta e risco.

1. Se quiseres, executa primeiro o **GamePad Check** (`kopatch-gamepad.wuhb`). Só lê, e guarda o que o GamePad comunica e as cópias dos dados do GamePad que a consola tem numa pasta nova `wiiu/kopatch/gamepad-backup-N` no cartão SD.
2. Confirma que `wiiu/kopatch/gamepad/` no cartão SD tem o ficheiro para o idioma do teu GamePad (`ko_NN.kpd`; o zip tem os 13).
3. Abre **Korean Patch** e prime **+** (**+: 게임패드 한국어**, GamePad em coreano). O botão aparece quando o instalador consegue mostrar coreano, ou seja, depois de instalares o patch ou com o plugin de tipo de letra no SD.
4. Escolhe **한국어로 바꾸기** (mudar para coreano). A aplicação verifica o carregador (desliga-o, prime A e volta a ligá-lo) e depois a TV: o ecrã do GamePad desliga-se durante a escrita, por isso os passos aparecem na TV. Prime os três botões que a TV mostra. Depois, a escrita começa.
5. A escrita demora cerca de três minutos. Mantém o GamePad perto da consola e o carregador ligado, e não desligues nada.
6. **원본으로 되돌리기** (voltar ao original) volta a escrever as imagens originais da consola da mesma forma.

Só são aceites GamePads cujos dados de idioma têm a versão que a aplicação conhece (0x1702). Se o idioma da consola for alterado, o GamePad volta a receber as imagens originais da consola. Nesse caso, fá-lo outra vez. Se um resultado não for certo, reinicia a consola e volta a abrir a aplicação: mostra que imagens o GamePad tem agora. Tudo é registado em `wiiu/kopatch/gamepad/log.txt`.

## O que é alterado

| Onde | O quê | Como desfazer |
|---|---|---|
| Memória da consola (MLC), com o instalador | o tipo de letra do sistema `CafeStd.ttf`, ficheiros de mensagens, nomes das aplicações (`meta.xml`), manuais e alguns ficheiros de imagens das aplicações do sistema. A lista exata está em `manifest.txt` | **X: Restore from backup** (restaurar a partir da cópia de segurança) no instalador, ou copia de volta os ficheiros de `wiiu/kopatch/backup/` |
| Cartão SD, `wiiu/kopatch/` | o pacote, a cópia de segurança dos originais, `log.txt` | apaga-o **depois** de restaurar |
| Cartão SD, `wiiu/environments/aroma/plugins/` (só com o plugin) | `kopatch-font.wps` | apaga o ficheiro, ou desativa-o com **X: Restore from backup** (muda-lhe o nome para `kopatch-font.wps.off`) |
| GamePad (só com GamePad em coreano) | as imagens de idioma | **원본으로 되돌리기** (voltar ao original) |

Não é alterado: o idioma e a região da consola, os utilizadores, os Mii e os dados guardados, os jogos, a vWii (modo Wii), o tipo de letra coreano `CafeKr.ttf` e o firmware do GamePad.

Se `CafeStd.ttf` for o tipo de letra coreano de um patch comunitário antigo de 2022, o instalador deixa esse tipo de letra como está e instala o resto; ao restaurar, esse tipo de letra também fica igual.

Se a consola parar a meio do instalador, na maioria dos casos continua a haver um ficheiro completo na consola, e o instalador faz a limpeza no seu próximo arranque. Se o Menu Wii U não arrancar, usa a tua ferramenta de reparação e a cópia de segurança no cartão SD. [docs/INSTALL.md](../INSTALL.md) (em coreano) explica em pormenor os riscos, os ficheiros mais importantes e a reparação.

## O que foi testado

> [!IMPORTANT]
> O instalador da v1.1 não foi executado numa consola real. Os resultados em consola real abaixo são da v1.0.

| Consola | Sistema | Homebrew | O que foi testado |
|---|---|---|---|
| Wii U japonesa, com um GamePad | 5.5.5 J | Aroma, compilação de 2026-07-04 | na consola real: o instalador (todos os ficheiros do patch, instalados em vários passos), Korean Patch Backup, GamePad Check, GamePad em coreano (mudar para coreano e voltar ao original) e o plugin de tipo de letra no SD (Menu Wii U, e Wii Sports Club com a definição predefinida) |
| Cemu 2.6 num PC, ficheiros do sistema americanos e europeus | os mais recentes do servidor de atualizações da Nintendo | nenhum | os ecrãs em coreano do software do sistema; instalação e restauro do pacote em cópias dos ficheiros originais (os ficheiros restaurados eram iguais aos originais) |

A transferência foi criada depois destes testes, com as mesmas ferramentas e traduções e algumas correções posteriores da tradução. No seu conjunto, só foi verificada num PC.

**Mais nada foi testado numa consola real.** Isto inclui:

- consolas americanas e europeias. Só foram verificadas num PC
- outros GamePads além do que foi testado
- outras versões do sistema e outras versões do Aroma

O próprio Menu Wii U não arranca no Cemu (erro 157-9999), por isso só foi verificado na consola japonesa real.

Se experimentares noutra consola, abre uma issue e conta como correu.

## Sem ficheiros da Nintendo

Nem este repositório nem a transferência contêm programas, tipos de letra ou ficheiros completos da Nintendo. O patch contém os textos em coreano e as diferenças em relação aos ficheiros da própria consola, e só servem em conjunto com esses ficheiros. Cada ficheiro original é verificado antes de ser usado, e cada resultado depois. Não partilhes os ficheiros criados na tua consola, as tuas cópias de segurança nem os dados do GamePad (`eeprom.bin` pertence ao teu GamePad), e não os anexes a issues.

## Como funciona

Como o patch é criado a partir dos ficheiros da tua própria consola, como o instalador substitui os ficheiros do sistema em segurança e como funcionam o GamePad em coreano e o plugin de tipo de letra no SD.

**[Ler como funciona](../how-it-works/pt.md)**

## Para programadores

| Pasta | Conteúdo |
|---|---|
| `translations/` | os textos em coreano (etiqueta japonesa → coreano), o glossário, as receitas e diferenças para as imagens |
| `tools/` | criar o patch a partir dos teus próprios ficheiros originais, as verificações (texto a mais, etiquetas, estilo), o criador do pacote, o criador do tipo de letra |
| `engine/` | o motor do instalador em C: diferenças, verificações, cópia de segurança e restauro |
| `homebrew/` | o instalador com o GamePad em coreano, o Korean Patch Backup e o GamePad Check (Aroma, `.wuhb`) |
| `sdfont/` | o plugin de tipo de letra no SD `kopatch-font` (Aroma, `.wps`) |
| `tests/` | testes que correm num PC |

Como compilar: [docs/DEVELOPMENT.md](../DEVELOPMENT.md) e [docs/BUILD-PACKAGE.md](../BUILD-PACKAGE.md) (em coreano). A ferramenta que criou as imagens em coreano do GamePad não está neste repositório; os ficheiros `ko_NN.kpd` estão na transferência.

## Créditos

- O código e a documentação deste repositório foram escritos com o Claude (Anthropic) através do Claude Code. Vê [CREDITS.md](../../CREDITS.md).
- Os termos e o estilo seguem a 3DS coreana oficial da Nintendo.
- A letra manuscrita numa imagem (a fotografia do Wii U Chat nas Definições de Utilizador) usa o Nanum Pen Script (NAVER, SIL Open Font License 1.1). O tipo de letra em si não está incluído.

## Licença

[MIT License](../../LICENSE). Os programas na transferência também contêm bibliotecas com as suas próprias licenças: vê [THIRD_PARTY.md](../../THIRD_PARTY.md).

Este é um projeto de fãs não oficial de hamsterb0t. Não é feito nem apoiado pela Nintendo. Wii U, Wii U GamePad, Miiverse e Nintendo eShop são marcas da Nintendo. Usa-o por tua conta e risco e guarda uma cópia de segurança.
