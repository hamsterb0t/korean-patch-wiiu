[English](../../README.md) · [한국어](ko.md) · [日本語](ja.md) · **简体中文** · [繁體中文](zh_tw.md) · [Français](fr.md) · [Deutsch](de.md) · [Italiano](it.md) · [Español](es.md) · [Português](pt.md) · [Nederlands](nl.md) · [Русский](ru.md)

# Wii U 韩语补丁

Wii U 从未在韩国发售，所以系统软件里没有韩语。这个补丁让日版、美版和欧版主机的系统软件以韩语显示，包括 Wii U 菜单、主机设置、用户设置、家长控制、好友列表、Miiverse、Nintendo eShop、HOME 菜单等。它也可以把韩语图片放到 Wii U GamePad 的屏幕上。

> [!CAUTION]
> **GamePad 屏幕韩语显示有风险。** 它写入的是 GamePad 的语言图片，而不是固件。但如果写入过程中断电或断开连接，GamePad 的屏幕可能会一直处于损坏状态，而且可能没有官方的修复方法。应用会保留主机的原始图片，随时可以写回。实机上**只用一台 GamePad** 测试过。使用风险自负。详见 [GamePad 韩语显示](#gamepad-韩语显示)。
>
> **一旦损坏，目前已知的修复方法只有硬件操作：**拆开 GamePad，焊接（或拆下）其闪存芯片（Micron 25Q256A），再用 SPI 编程器重写闪存。只有能接受这一点时才使用。参考：[WiiUBrew: GamePad](https://wiiubrew.org/wiki/GamePad) · [GBAtemp: Gamepad repair guide / tools](https://gbatemp.net/threads/idea-gamepad-repair-guide-tools.665684/) · [Kuribo64: WiiU gamepad haxing](https://kuribo64.net/board/thread.php?pid=79544) · [NESdev: Hacking the Wii U Gamepad](https://forums.nesdev.org/viewtopic.php?t=25464)

> [!IMPORTANT]
> **实机测试只有一台日版 Wii U**（系统 5.5.5 J，2026-07-04 构建的 Aroma，一台 GamePad）。美版和欧版主机**只在电脑上**检查过（Cemu 2.6，以及在原始文件的副本上安装和还原补丁）。**它们没有在实机上测试过。** 见 [测试过的环境](#测试过的环境)。

## 画面

在实际的日版 Wii U 上用采集卡截取：

| Wii U 菜单 | HOME 菜单 |
|---|---|
| ![Wii U 菜单](../images/real-wiiu-menu.png) | ![HOME 菜单](../images/real-home-menu.png) |
| **主机设置** | **用户设置** |
| ![主机设置](../images/real-system-settings.png) | ![用户设置](../images/real-user-settings.png) |
| **每日记录** | **每日记录（某一天）** |
| ![每日记录](../images/real-daily-log-month.png) | ![每日记录（某一天）](../images/real-daily-log-day.png) |
| **好友列表** | **下载管理** |
| ![好友列表](../images/real-friend-list.png) | ![下载管理](../images/real-download-management.png) |
| **Miiverse**（替代服务器） | |
| ![Miiverse](../images/real-miiverse.png) | |

其中两张图片中的 Network ID 已模糊处理。游戏和社区的名称保持原样。

使用 **GamePad 韩语显示** 后的实物 GamePad 照片：

| 电视遥控器 | 快速启动（显示游戏名称） |
|---|---|
| ![电视遥控器](../images/gamepad-tv-remote.jpg) | ![快速启动（显示游戏名称）](../images/gamepad-quick-start-name.jpg) |
| **快速启动设置** | **快速启动说明 (1)** |
| ![快速启动设置](../images/gamepad-quick-start-settings.jpg) | ![快速启动说明 (1)](../images/gamepad-quick-start-guide-1.jpg) |
| **快速启动说明 (2)** | **接收通知的说明** |
| ![快速启动说明 (2)](../images/gamepad-quick-start-guide-2.jpg) | ![接收通知的说明](../images/gamepad-notifications-guide.jpg) |

美版和欧版系统软件在 **Cemu 模拟器** 中的画面（不是实机）：

| | 美版 | 欧版 |
|---|---|---|
| 主机设置（GamePad 屏幕） | ![美版主机设置](../images/emu-settings-usa.png) | ![欧版主机设置](../images/emu-settings-eur.png) |
| 家长控制 | ![美版家长控制](../images/emu-parental-controls-usa.png) | ![欧版家长控制](../images/emu-parental-controls-eur.png) |
| 健康与安全须知 | ![美版健康与安全须知](../images/emu-health-and-safety-usa.png) | ![欧版健康与安全须知](../images/emu-health-and-safety-eur.png) |

安装器 **Korean Patch** 的画面。两张开始画面是在同一台日版 Wii U 上装好补丁后截取的（日版主机为 283 个文件）。其余的不是照片，而是在电脑上用安装器自己的绘图代码（`homebrew/src/gfx.cpp`，测试程序在 `homebrew/host_stub/`）和主机的字体绘制的，文件列表是只有 11 个文件的简短示例（实际的补丁包有 697 个）：

| 开始画面 | 开始画面（英语，− 按钮） |
|---|---|
| ![开始画面](../images/real-installer-main-ko.png) | ![开始画面（英语）](../images/real-installer-main-en.png) |
| **按住 A 开始** | **按住 A 开始（英语）** |
| ![按住 A 开始](../images/installer-confirm-ko.png) | ![按住 A 开始（英语）](../images/installer-confirm-en.png) |
| **写入中** | **恢复（有 SD 字体插件时）** |
| ![写入中](../images/installer-progress-ko.png) | ![恢复（有 SD 字体插件时）](../images/installer-restore-ko.png) |
| **完成** | **完成（英语）** |
| ![完成](../images/installer-report-ko.png) | ![完成（英语）](../images/installer-report-en.png) |

> [!WARNING]
> **这个补丁会替换主机的系统文件**：系统字体和系统应用的消息文件。如果文件有误，Wii U 菜单可能再也无法启动。安装前请备份主机（NAND，如有可能也备份 MLC），并准备好不依赖 Wii U 菜单也能使用的修复手段，例如 [UDPIH](https://github.com/GaryOderNichts/udpih) 配合 [recovery_menu](https://github.com/GaryOderNichts/recovery_menu)。

> [!NOTE]
> **本仓库中没有任天堂的文件。** 仓库里是韩语文本、韩语图片相对于主机自身图片的差异数据，以及工具。下载文件中是程序，以及主机原始文件与韩语文件之间的差异数据。韩语文件是在你的主机上，用主机自身的文件制作的。

## 功能

- **系统软件韩语化**：Wii U 菜单、主机设置、家长控制、用户设置、每日记录、通知、好友列表、HOME 菜单、错误画面和应用名称，以及内置应用 Mii 工作室、主机数据迁移、系统更新、下载管理、网络浏览器、Nintendo eShop、Miiverse、账户设置和 Wii U Chat
- **全新翻译。** 沿用任天堂官方韩版 3DS 的用语和文风，就像任天堂在韩国发售了 Wii U 一样。没有使用他人韩语补丁的翻译或字体
- **韩文字符**：把每台 Wii U 都自带的韩语字体（`CafeKr.ttf`）中全部 11,172 个韩文音节加入标准系统字体（`CafeStd.ttf`），用韩文输入的名字和昵称也能显示
- **图片中的韩语**：Miiverse、Nintendo eShop 和网络浏览器的加载标志，主机数据迁移的开始画面，以及主机设置和用户设置中的电视说明图片
- **日版、美版和欧版主机**。无论主机设置为哪种语言，都会显示韩语
- **两种使用方式**：用安装器应用安装到主机上，或者用插件 `kopatch-font` 从 SD 卡加载韩语字体和应用名称（不会向主机写入任何内容）
- **GamePad 韩语显示**（可选）：把韩语图片放到 GamePad 屏幕上，按一个按钮即可恢复原始图片
- 使用条款正文保留原文（译文没有法律效力）。条款的标题、按钮和打开条款的菜单是韩语

## 安装概要

1. 需要一台装有 [Aroma](https://wiiu.hacks.guide/aroma/getting-started) 的日版、美版或欧版 Wii U，以及一张格式化为 FAT32、约有 1 GB 可用空间的 SD 卡。
2. 备份主机并准备好修复手段（见上文）。
3. 从 **Releases** 下载 zip，把文件夹 `wiiu` 复制到 SD 卡根目录。其中包括：
   - `wiiu/apps/kopatch.wuhb`：安装器 **Korean Patch**。**GamePad 韩语显示** 也在其中
   - `wiiu/apps/kopatch-backup.wuhb`：**Korean Patch Backup**，把补丁要替换的主机文件复制到 SD 卡上的 `wiiu/kopatch/console-backup-N`。它只读取主机
   - `wiiu/apps/kopatch-gamepad.wuhb`：**GamePad Check**，只读取数据（见下文）
   - `wiiu/kopatch/`：包含全部三个地区的补丁包（`manifest.txt` 和 `diffs/`）、Korean Patch Backup 使用的 `backup-list.txt`，以及 GamePad 韩语显示使用的 `gamepad/ko_00.kpd` … `ko_12.kpd`
4. 用 Aroma 启动 Wii U。如果愿意，可以先运行 **Korean Patch Backup**，并把它生成的文件夹保存到电脑上。
5. 从 Wii U 菜单打开 **Korean Patch**。
6. 确认列表，按 **A**，然后按住 **A** 三秒开始。完成之前不要关闭主机，也不要取出 SD 卡。
7. 顺利完成后，按 **B** 回到 Wii U 菜单。用 POWER 键关闭主机，拔下电源线，等待 10 秒，再插回去并打开主机。在测试的主机上，要拔下电源适配器之后新字体才出现，所以请不要跳过这一步。

安装器在更改每个文件之前都会先检查。如果某个文件不是预期的原始文件（其他地区、其他系统版本、其他补丁），它不会安装任何内容，并说明原因。 安装器会把原始文件备份到 `wiiu/kopatch/backup/`；用 **X: Restore from backup**（从备份恢复）可以放回原处。请不要删除这个文件夹。如果 SD 卡上有插件 `kopatch-font.wps`，恢复时还可以选择把它也关闭（**Y**，默认为“是”）：它会被改名为 `kopatch-font.wps.off`，重启后生效。以后再次安装时，可以选择重新启用它。安装器的画面是韩语；按 − 按钮可以切换为英语。被其他补丁改过的文件会复制到 `wiiu/kopatch/backup-other/`。在安装画面按 **X**，安装器会从任天堂服务器下载原始文件放回原处后再安装。恢复时，没有备份的文件也用同样的方法处理（需要联网；尚未在实机上试过）。

### 不更改主机的方式：SD 字体插件

zip 中还有文件夹 `optional-sd-font-plugin`。Aroma 插件 `kopatch-font.wps`（放到 `wiiu/environments/aroma/plugins/`）让应用使用 SD 卡上的字体 `wiiu/kopatch/CafeStd.ttf`，而不是主机的字体，并把系统应用的名称换成 `wiiu/kopatch/names.txt` 中的名称。它不会向主机写入任何内容。不用插件时，一切和原来一样。

- **字体文件不在下载文件中。** 请在电脑上用你自己主机的字体制作：从主机的 `storage_mlc/sys/title/0005001b/10042400/content/` 复制 `CafeStd.ttf` 和 `CafeKr.ttf`（例如通过 FTP），然后运行 `python tools/font_merge.py --std CafeStd.ttf --kr CafeKr.ttf --out CafeStd-ko.ttf`（需要 Python 3.11 和 `pip install fonttools`），再把结果以 `wiiu/kopatch/CafeStd.ttf` 的名称复制到 SD 卡。
- 如果这个文件和主机上已有的字体完全相同（例如安装补丁之后），插件不会替换任何东西。
- **汉字**（用于中文键盘输入的文字，例如文件夹名称）：用同样的方法，加上 `--cn CafeCn.ttf`（在同一个文件夹中），制作 `wiiu/kopatch/CafeStd-cn.ttf`。插件设置 **Chinese characters** 决定何时使用它：*with the Chinese keyboard*（默认：只有当另一个多语言键盘插件在 `wiiu/ukbd_settings.txt` 中开启了中文输入时）、*off* 或 *on*。更改从下次启动主机时开始生效。这个字体只提供给系统软件，绝不提供给游戏：使用它时，一款游戏（Wii Sports Club）中英文单词之间的空格消失了。

## GamePad 韩语显示

> [!WARNING]
> - 它写入的是 GamePad 的**语言图片**，不会动 GamePad 的固件。
> - 如果写入过程中断电或与 GamePad 的连接中断，GamePad 的屏幕可能会一直处于损坏状态。**可能没有官方的修复方法。**
> - 韩语文件是在主机上用主机自身的图片文件制作的，发送任何内容之前，两个文件都会与已知数值核对。**원본으로 되돌리기**（恢复原样）随时可以把主机的原始图片重新写入。
> - 实机上**只用一台 GamePad** 测试过。
> - 使用风险自负。

1. 可以先运行 **GamePad Check**（`kopatch-gamepad.wuhb`）。它只读取数据，把 GamePad 报告的信息和主机上的 GamePad 数据副本保存到 SD 卡上的新文件夹 `wiiu/kopatch/gamepad-backup-N`。
2. 确认 SD 卡的 `wiiu/kopatch/gamepad/` 中有与你的 GamePad 语言对应的文件（`ko_NN.kpd`；zip 中全部 13 个都有）。
3. 打开 **Korean Patch**，按 **+**（**+: 게임패드 한국어**，即“+：GamePad 韩语”）。安装器能显示韩语时才有这个按钮，也就是安装补丁之后，或者使用 SD 字体插件时。
4. 选择 **한국어로 바꾸기**（改为韩语）。应用会先检查充电器（拔下，按 A，再插上），再检查电视：写入时 GamePad 屏幕会熄灭，所以步骤显示在电视上。按下电视上显示的三个按钮后，写入就会开始。
5. 写入大约需要三分钟。请把 GamePad 放在主机附近，保持充电器插着，不要关闭任何设备。
6. **원본으로 되돌리기**（恢复原样）用同样的方式把主机的原始图片重新写入。

只接受语言数据版本为应用已知版本（0x1702）的 GamePad。如果更改了主机语言，GamePad 会重新得到主机的原始图片。这时请再运行一次。如果结果不确定，请重新启动主机后再打开：它会显示 GamePad 现在有哪种图片。所有内容都会写入 `wiiu/kopatch/gamepad/log.txt`。

## 会更改什么

| 位置 | 内容 | 如何恢复 |
|---|---|---|
| 主机内存（MLC），使用安装器时 | 系统字体 `CafeStd.ttf`、系统应用的消息文件、应用名称（`meta.xml`）、电子说明书和部分图片文件。确切列表见 `manifest.txt` | 安装器中的 **X: Restore from backup**，或把 `wiiu/kopatch/backup/` 中的文件复制回去 |
| SD 卡，`wiiu/kopatch/` | 补丁包、原始文件的备份、`log.txt` | 恢复**之后**再删除 |
| SD 卡，`wiiu/environments/aroma/plugins/`（仅在使用插件时） | `kopatch-font.wps` | 删除该文件，或用 **X: Restore from backup** 关闭它（改名为 `kopatch-font.wps.off`） |
| GamePad（仅在使用 GamePad 韩语显示时） | 语言图片 | **원본으로 되돌리기**（恢复原样） |

不会更改：主机的语言和地区、用户、Mii 和存档数据、游戏、vWii（Wii 模式）、韩语字体 `CafeKr.ttf`，以及 GamePad 的固件。

如果 `CafeStd.ttf` 是 2022 年旧版韩语补丁的字体，安装程序会保留该字体并安装其余文件；恢复时也会保留该字体。

如果主机在安装器运行中途停止，大多数情况下主机上仍会留下完整的文件，安装器下次启动时会进行清理。如果 Wii U 菜单无法启动，请使用你的修复工具和 SD 卡上的备份。[docs/INSTALL.md](../INSTALL.md)（韩语）详细说明了风险、最重要的文件以及修复方法。

## 测试过的环境

> [!IMPORTANT]
> v1.1 的安装器尚未在实机上运行过。下面的实机测试结果来自 v1.0。

| 主机 | 系统 | 自制软件 | 测试内容 |
|---|---|---|---|
| Wii U 日版，一台 GamePad | 5.5.5 J | Aroma，2026-07-04 构建 | 在实机上：安装器（补丁的全部文件，分几次安装）、Korean Patch Backup、GamePad Check、GamePad 韩语显示（改为韩语和恢复原样），以及 SD 字体插件（Wii U 菜单，以及默认设置下的 Wii Sports Club） |
| 电脑上的 Cemu 2.6，美版和欧版系统文件 | 任天堂更新服务器上的最新版 | 无 | 系统软件的韩语画面；在原始文件的副本上安装和还原补丁包（还原后的文件与原始文件相同） |

下载文件是在这些测试之后，用相同的工具和翻译（包括之后对翻译的一些修改）制作的。下载文件整体只在电脑上检查过。

**其他一切都没有在实机上测试过。** 其中包括：

- 美版和欧版主机。只在电脑上检查过
- 测试所用那一台以外的 GamePad
- 其他系统版本，以及其他版本的 Aroma

Wii U 菜单本身在 Cemu 中无法启动（错误 157-9999），所以只在实际的日版主机上检查过。

如果你在其他主机上试用了，请开一个 issue 告诉我们结果。

## 不含任天堂的文件

本仓库和下载文件都不包含任天堂的程序、字体或完整文件。补丁中是韩语文本和与主机自身文件的差异数据，只有配合这些文件才有用。每个原始文件在使用前都会检查，每个结果在生成后也会检查。请不要分享在你主机上生成的文件、你的备份或 GamePad 数据（`eeprom.bin` 只属于你的那台 GamePad），也不要把它们附加到 issue 中。

## 工作原理

介绍补丁如何用你主机自身的文件制作、安装器如何安全地替换系统文件，以及 GamePad 韩语显示和 SD 字体插件如何工作。

**[阅读工作原理](../how-it-works/zh_cn.md)**

## 开发者信息

| 文件夹 | 内容 |
|---|---|
| `translations/` | 韩语文本（日文标签 → 韩语）、术语表、图片用的配方和差异数据 |
| `tools/` | 用你自己的原始文件构建补丁、检查（文字溢出、标签、文风）、打包工具、字体制作工具 |
| `engine/` | 安装器的 C 引擎：差异数据、检查、备份和恢复 |
| `homebrew/` | 带 GamePad 韩语显示的安装器、Korean Patch Backup 和 GamePad Check（Aroma，`.wuhb`） |
| `sdfont/` | SD 字体插件 `kopatch-font`（Aroma，`.wps`） |
| `tests/` | 在电脑上运行的测试 |

构建方法：[docs/DEVELOPMENT.md](../DEVELOPMENT.md) 和 [docs/BUILD-PACKAGE.md](../BUILD-PACKAGE.md)（韩语）。制作韩语 GamePad 图片的工具不在本仓库中；`ko_NN.kpd` 文件在下载文件中。

## 致谢

- 本仓库的代码和文档是借助 Claude（Anthropic）、使用 Claude Code 编写的。详见 [CREDITS.md](../../CREDITS.md)。
- 用语和文风沿用任天堂官方韩版 3DS。
- 一张图片（用户设置中的 Wii U Chat 照片）里的手写字使用了 Nanum Pen Script（NAVER，SIL Open Font License 1.1）。字体本身不包含在内。

## 许可证

[MIT License](../../LICENSE)。下载文件中的程序还包含有各自许可证的库：见 [THIRD_PARTY.md](../../THIRD_PARTY.md)。

这是 hamsterb0t 的非官方爱好者项目，并非由任天堂制作或支持。Wii U、Wii U GamePad、Miiverse 和 Nintendo eShop 是任天堂的商标。使用风险自负，请做好备份。
