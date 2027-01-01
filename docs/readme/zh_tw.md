[English](../../README.md) · [한국어](ko.md) · [日本語](ja.md) · [简体中文](zh_cn.md) · **繁體中文** · [Français](fr.md) · [Deutsch](de.md) · [Italiano](it.md) · [Español](es.md) · [Português](pt.md) · [Nederlands](nl.md) · [Русский](ru.md)

# Wii U 韓文修補

Wii U 從未在韓國發售，所以系統軟體沒有韓文。這個修補能讓日版、美版和歐版主機的系統軟體以韓文顯示：Wii U 選單、主機設定、使用者設定、家長監護、好友名單、Miiverse、Nintendo eShop、HOME 選單等。它也可以在 Wii U GamePad 的畫面上顯示韓文圖片。

> [!CAUTION]
> **在 GamePad 畫面上顯示韓文有風險。** 它寫入的是 GamePad 的語言圖片，不是韌體。但如果在寫入時斷電或連線中斷，GamePad 的畫面可能會一直處於損壞狀態，而且可能沒有官方的修復方法。應用程式會保留主機的原始圖片，隨時都能寫回去。實機上**只用一台 GamePad** 測試過。使用風險請自行承擔。詳見 [GamePad 韓文顯示](#gamepad-韓文顯示)。
>
> **一旦損壞，目前已知的修復方法只有硬體作業：**拆開 GamePad，焊接（或拆下）其快閃記憶體晶片（Micron 25Q256A），再用 SPI 燒錄器重寫快閃記憶體。只有能接受這一點時才使用。參考：[WiiUBrew: GamePad](https://wiiubrew.org/wiki/GamePad) · [GBAtemp: Gamepad repair guide / tools](https://gbatemp.net/threads/idea-gamepad-repair-guide-tools.665684/) · [Kuribo64: WiiU gamepad haxing](https://kuribo64.net/board/thread.php?pid=79544) · [NESdev: Hacking the Wii U Gamepad](https://forums.nesdev.org/viewtopic.php?t=25464)

> [!IMPORTANT]
> **實機測試只有一台日版 Wii U**（系統 5.5.5 J，2026-07-04 建置的 Aroma，一台 GamePad）。美版和歐版主機**只在電腦上**確認過（Cemu 2.6，以及在原始檔案的副本上安裝和還原修補）。**它們沒有在實機上測試過。** 請見 [測試過的環境](#測試過的環境)。

## 畫面

在實際的日版 Wii U 上用擷取卡擷取：

| Wii U 選單 | HOME 選單 |
|---|---|
| ![Wii U 選單](../images/real-wiiu-menu.png) | ![HOME 選單](../images/real-home-menu.png) |
| **主機設定** | **使用者設定** |
| ![主機設定](../images/real-system-settings.png) | ![使用者設定](../images/real-user-settings.png) |
| **每日記錄** | **每日記錄（某一天）** |
| ![每日記錄](../images/real-daily-log-month.png) | ![每日記錄（某一天）](../images/real-daily-log-day.png) |
| **好友名單** | **下載管理** |
| ![好友名單](../images/real-friend-list.png) | ![下載管理](../images/real-download-management.png) |
| **Miiverse**（替代伺服器） | |
| ![Miiverse](../images/real-miiverse.png) | |

其中兩張圖片的 Network ID 已模糊處理。遊戲和社群的名稱保持原樣。

使用 **GamePad 韓文顯示** 後的實際 GamePad 照片：

| 電視遙控器 | 快速啟動（顯示遊戲名稱） |
|---|---|
| ![電視遙控器](../images/gamepad-tv-remote.jpg) | ![快速啟動（顯示遊戲名稱）](../images/gamepad-quick-start-name.jpg) |
| **快速啟動設定** | **快速啟動說明 (1)** |
| ![快速啟動設定](../images/gamepad-quick-start-settings.jpg) | ![快速啟動說明 (1)](../images/gamepad-quick-start-guide-1.jpg) |
| **快速啟動說明 (2)** | **接收通知的說明** |
| ![快速啟動說明 (2)](../images/gamepad-quick-start-guide-2.jpg) | ![接收通知的說明](../images/gamepad-notifications-guide.jpg) |

美版和歐版系統軟體在 **Cemu 模擬器** 中的畫面（不是實機）：

| | 美版 | 歐版 |
|---|---|---|
| 主機設定（GamePad 畫面） | ![美版主機設定](../images/emu-settings-usa.png) | ![歐版主機設定](../images/emu-settings-eur.png) |
| 家長監護 | ![美版家長監護](../images/emu-parental-controls-usa.png) | ![歐版家長監護](../images/emu-parental-controls-eur.png) |
| 健康與安全注意事項 | ![美版健康與安全注意事項](../images/emu-health-and-safety-usa.png) | ![歐版健康與安全注意事項](../images/emu-health-and-safety-eur.png) |

安裝程式 **Korean Patch** 的畫面。兩張開始畫面是在同一台日版 Wii U 上裝好修補後擷取的（日版主機為 283 個檔案）。其餘的不是照片，而是在電腦上用安裝程式自己的繪圖程式碼（`homebrew/src/gfx.cpp`，測試程式在 `homebrew/host_stub/`）和主機的字型繪製的，檔案清單是只有 11 個檔案的簡短範例（實際的套件有 697 個）：

| 開始畫面 | 開始畫面（英文，− 按鈕） |
|---|---|
| ![開始畫面](../images/real-installer-main-ko.png) | ![開始畫面（英文）](../images/real-installer-main-en.png) |
| **按住 A 開始** | **按住 A 開始（英文）** |
| ![按住 A 開始](../images/installer-confirm-ko.png) | ![按住 A 開始（英文）](../images/installer-confirm-en.png) |
| **寫入中** | **還原（有 SD 字型外掛程式時）** |
| ![寫入中](../images/installer-progress-ko.png) | ![還原（有 SD 字型外掛程式時）](../images/installer-restore-ko.png) |
| **完成** | **完成（英文）** |
| ![完成](../images/installer-report-ko.png) | ![完成（英文）](../images/installer-report-en.png) |

> [!WARNING]
> **這個修補會替換主機的系統檔案**：系統字型和系統應用程式的訊息檔案。如果檔案有誤，Wii U 選單可能無法再啟動。安裝前請先備份主機（NAND，可以的話也備份 MLC），並準備一個在沒有 Wii U 選單時也能使用的修復方法，例如 [UDPIH](https://github.com/GaryOderNichts/udpih) 搭配 [recovery_menu](https://github.com/GaryOderNichts/recovery_menu)。

> [!NOTE]
> **這個儲存庫中沒有任天堂的檔案。** 其中是韓文文字、韓文圖片相對於主機自身圖片的差異資料，以及工具。下載檔案中是程式，以及主機原始檔案與韓文檔案之間的差異資料。韓文檔案是在你的主機上，用主機自身的檔案製作的。

## 功能

- **韓文系統軟體**：Wii U 選單、主機設定、家長監護、使用者設定、每日記錄、通知、好友名單、HOME 選單、錯誤畫面和應用程式名稱，以及內建應用程式 Mii 工作室、主機資料轉移、主機更新、下載管理、網際網路瀏覽器、Nintendo eShop、Miiverse、帳號設定和 Wii U Chat
- **全新的翻譯。** 依照任天堂官方韓版 3DS 的用語和文風，就像任天堂在韓國發售了 Wii U 一樣。沒有使用其他人韓文修補的翻譯或字型
- **韓文字**：把每台 Wii U 都已內建的韓文字型（`CafeKr.ttf`）中全部 11,172 個韓文音節加入標準系統字型（`CafeStd.ttf`），因此用韓文輸入的名稱和暱稱也能顯示
- **圖片中的韓文**：Miiverse、Nintendo eShop 和網際網路瀏覽器的載入標誌，主機資料轉移的開始畫面，以及主機設定和使用者設定的電視說明圖片
- **日版、美版和歐版主機**。無論主機設定為哪種語言，都會顯示韓文
- **兩種使用方式**：用安裝程式安裝到主機，或用外掛程式 `kopatch-font` 從 SD 卡載入韓文字型和應用程式名稱（不會寫入主機）
- **GamePad 韓文顯示**（選用）：在 GamePad 畫面上顯示韓文圖片，並可用一個按鈕還原原始圖片
- 使用條款的內文保留原文（翻譯沒有法律效力）。條款的標題、按鈕以及開啟條款的選單是韓文

## 安裝概要

1. 需要一台裝有 [Aroma](https://wiiu.hacks.guide/aroma/getting-started) 的日版、美版或歐版 Wii U，以及一張格式化為 FAT32、約有 1 GB 可用空間的 SD 卡。
2. 備份主機並準備修復方法（見上文）。
3. 從 **Releases** 下載 zip，把資料夾 `wiiu` 複製到 SD 卡的根目錄。其中包括：
   - `wiiu/apps/kopatch.wuhb`：安裝程式 **Korean Patch**。**GamePad 韓文顯示** 也在其中
   - `wiiu/apps/kopatch-backup.wuhb`：**Korean Patch Backup**，會把修補要替換的主機檔案複製到 SD 卡上的 `wiiu/kopatch/console-backup-N`。它只會讀取主機
   - `wiiu/apps/kopatch-gamepad.wuhb`：**GamePad Check**，只會讀取資料（見下文）
   - `wiiu/kopatch/`：包含全部三個地區的套件（`manifest.txt` 和 `diffs/`）、Korean Patch Backup 使用的 `backup-list.txt`，以及 GamePad 韓文顯示使用的 `gamepad/ko_00.kpd` … `ko_12.kpd`
4. 用 Aroma 啟動 Wii U。如果願意，可以先執行 **Korean Patch Backup**，並把它產生的資料夾保存在電腦上。
5. 從 Wii U 選單開啟 **Korean Patch**。
6. 確認清單，按 **A**，然後按住 **A** 三秒開始。完成前請不要關閉主機電源或取出 SD 卡。
7. 順利完成後，按 **B** 回到 Wii U 選單。用 POWER 鍵關閉主機電源，拔掉電源線，等待 10 秒，再插回去並開啟主機。在測試的主機上，要拔掉 AC 變壓器之後新字型才出現，所以請不要跳過這個步驟。

安裝程式在變更每個檔案前都會先檢查。如果某個檔案不是預期的原始檔案（其他地區、其他系統版本、其他修補），它不會安裝任何東西，並告訴你原因。 安裝程式會把原始檔案的備份保存在 `wiiu/kopatch/backup/`；**X: Restore from backup**（從備份還原）會把它們放回原處。請不要刪除這個資料夾。如果 SD 卡上有外掛程式 `kopatch-font.wps`，還原時也可以選擇把它關閉（**Y**，預設為「是」）：它會被改名為 `kopatch-font.wps.off`，重新啟動後生效。之後再次安裝時，可以選擇重新啟用它。安裝程式的畫面是韓文；按 − 按鈕可以切換為英文。被其他修補改過的檔案會複製到 `wiiu/kopatch/backup-other/`。在安裝畫面按 **X**，安裝程式會從任天堂伺服器下載原始檔案放回原處後再安裝。還原時，沒有備份的檔案也用同樣的方法處理（需要網路；尚未在實機上試過）。

### 不變更主機的方式：SD 字型外掛程式

zip 中還有資料夾 `optional-sd-font-plugin`。Aroma 外掛程式 `kopatch-font.wps`（放到 `wiiu/environments/aroma/plugins/`）會讓應用程式使用 SD 卡上的字型 `wiiu/kopatch/CafeStd.ttf`，而不是主機的字型，並把系統應用程式的名稱換成 `wiiu/kopatch/names.txt` 中的名稱。它不會寫入主機。不使用外掛程式時，一切都和原來一樣。

- **字型檔案不在下載檔案中。** 請在電腦上用你自己主機的字型製作：從主機的 `storage_mlc/sys/title/0005001b/10042400/content/` 複製 `CafeStd.ttf` 和 `CafeKr.ttf`（例如透過 FTP），然後執行 `python tools/font_merge.py --std CafeStd.ttf --kr CafeKr.ttf --out CafeStd-ko.ttf`（需要 Python 3.11 和 `pip install fonttools`），再把結果以 `wiiu/kopatch/CafeStd.ttf` 的名稱複製到 SD 卡。
- 如果這個檔案和主機上已有的字型完全相同（例如安裝修補之後），外掛程式不會替換任何東西。
- **漢字**（用中文鍵盤輸入的文字，例如資料夾名稱）：用同樣的方法，加上 `--cn CafeCn.ttf`（在同一個資料夾中），製作 `wiiu/kopatch/CafeStd-cn.ttf`。外掛程式設定 **Chinese characters** 決定何時使用它：*with the Chinese keyboard*（預設：只有在另一個多語言鍵盤外掛程式於 `wiiu/ukbd_settings.txt` 中開啟中文輸入時）、*off* 或 *on*。變更從下次啟動主機時開始生效。這個字型只提供給系統軟體，絕不提供給遊戲：使用它時，一款遊戲（Wii Sports Club）中英文單字之間的空格不見了。

## GamePad 韓文顯示

> [!WARNING]
> - 它寫入的是 GamePad 的**語言圖片**，不會動到 GamePad 的韌體。
> - 如果在寫入時斷電或與 GamePad 的連線中斷，GamePad 的畫面可能會一直處於損壞狀態。**可能沒有官方的修復方法。**
> - 韓文檔案是在主機上用主機自身的圖片檔案製作的，傳送任何資料前，兩個檔案都會與已知數值比對。**원본으로 되돌리기**（還原為原始圖片）隨時都能把主機的原始圖片重新寫回去。
> - 實機上**只用一台 GamePad** 測試過。
> - 使用風險請自行承擔。

1. 可以先執行 **GamePad Check**（`kopatch-gamepad.wuhb`）。它只會讀取資料，並把 GamePad 回報的資訊和主機上的 GamePad 資料副本存到 SD 卡上的新資料夾 `wiiu/kopatch/gamepad-backup-N`。
2. 確認 SD 卡的 `wiiu/kopatch/gamepad/` 中有符合你 GamePad 語言的檔案（`ko_NN.kpd`；zip 中 13 個都有）。
3. 開啟 **Korean Patch**，按 **+**（**+: 게임패드 한국어**，意思是「+：GamePad 韓文」）。安裝程式能顯示韓文時才會有這個按鈕，也就是安裝修補之後，或使用 SD 字型外掛程式時。
4. 選擇 **한국어로 바꾸기**（改為韓文）。應用程式會先檢查充電器（拔出、按 A、再插回），再檢查電視：寫入時 GamePad 畫面會關閉，所以步驟會顯示在電視上。按下電視上顯示的三個按鈕後，就會開始寫入。
5. 寫入大約需要三分鐘。請讓 GamePad 靠近主機並保持充電器插著，不要關閉任何裝置。
6. **원본으로 되돌리기**（還原為原始圖片）會用同樣的方式把主機的原始圖片重新寫回去。

只接受語言資料版本為應用程式已知版本（0x1702）的 GamePad。如果變更了主機語言，GamePad 會重新得到主機的原始圖片。這時請再執行一次。如果無法確定結果，請重新啟動主機後再開啟：它會顯示 GamePad 目前有哪種圖片。所有內容都會寫入 `wiiu/kopatch/gamepad/log.txt`。

## 會變更什麼

| 位置 | 內容 | 如何還原 |
|---|---|---|
| 主機記憶體（MLC），使用安裝程式時 | 系統字型 `CafeStd.ttf`、系統應用程式的訊息檔案、應用程式名稱（`meta.xml`）、電子說明書和部分圖片檔案。確切清單在 `manifest.txt` 中 | 安裝程式的 **X: Restore from backup**，或把 `wiiu/kopatch/backup/` 中的檔案複製回去 |
| SD 卡，`wiiu/kopatch/` | 套件、原始檔案的備份、`log.txt` | 還原**之後**再刪除 |
| SD 卡，`wiiu/environments/aroma/plugins/`（僅在使用外掛程式時） | `kopatch-font.wps` | 刪除該檔案，或用 **X: Restore from backup** 關閉它（改名為 `kopatch-font.wps.off`） |
| GamePad（僅在使用 GamePad 韓文顯示時） | 語言圖片 | **원본으로 되돌리기**（還原為原始圖片） |

不會變更：主機的語言和地區、使用者、Mii 和存檔資料、遊戲、vWii（Wii 模式）、韓文字型 `CafeKr.ttf`，以及 GamePad 的韌體。

如果 `CafeStd.ttf` 是 2022 年舊版韓文補丁的字型，安裝程式會保留該字型並安裝其餘檔案；還原時也會保留該字型。

如果主機在安裝程式執行中途停止，大多數情況下主機上仍會留下完整的檔案，安裝程式下次啟動時會清理。如果 Wii U 選單無法啟動，請使用你的修復工具和 SD 卡上的備份。[docs/INSTALL.md](../INSTALL.md)（韓文）詳細說明了風險、最重要的檔案以及修復方法。

## 測試過的環境

> [!IMPORTANT]
> v1.1 的安裝程式尚未在實機上執行過。下面的實機測試結果來自 v1.0。

| 主機 | 系統 | 自製軟體 | 測試內容 |
|---|---|---|---|
| Wii U 日版，一台 GamePad | 5.5.5 J | Aroma，2026-07-04 建置 | 在實機上：安裝程式（修補的全部檔案，分幾次安裝）、Korean Patch Backup、GamePad Check、GamePad 韓文顯示（改為韓文和還原為原始圖片），以及 SD 字型外掛程式（Wii U 選單，以及預設設定下的 Wii Sports Club） |
| 電腦上的 Cemu 2.6，美版和歐版系統檔案 | 任天堂更新伺服器上的最新版 | 無 | 系統軟體的韓文畫面；在原始檔案的副本上安裝和還原套件（還原後的檔案與原始檔案相同） |

下載檔案是在這些測試之後，用相同的工具和翻譯（包括之後對翻譯的一些修正）製作的。下載檔案整體只在電腦上確認過。

**其他一切都沒有在實機上測試過。** 其中包括：

- 美版和歐版主機。只在電腦上確認過
- 測試用的那一台以外的 GamePad
- 其他系統版本，以及其他版本的 Aroma

Wii U 選單本身無法在 Cemu 中啟動（錯誤 157-9999），所以只在實際的日版主機上確認過。

如果你在其他主機上試用了，請開一個 issue 告訴我們結果。

## 不含任天堂的檔案

這個儲存庫和下載檔案都不包含任天堂的程式、字型或完整檔案。修補中是韓文文字以及與主機自身檔案的差異資料，必須搭配那些檔案才有用。每個原始檔案在使用前都會檢查，每個結果在產生後也會檢查。請不要分享在你主機上製作的檔案、備份或 GamePad 資料（`eeprom.bin` 屬於你的 GamePad），也不要把它們附加到 issue 中。

## 運作原理

介紹修補如何用你主機自身的檔案製作、安裝程式如何安全地替換系統檔案，以及 GamePad 韓文顯示和 SD 字型外掛程式如何運作。

**[閱讀運作原理](../how-it-works/zh_tw.md)**

## 開發者資訊

| 資料夾 | 內容 |
|---|---|
| `translations/` | 韓文文字（日文標籤 → 韓文）、用語表、圖片用的製作規則和差異資料 |
| `tools/` | 用你自己的原始檔案建置修補、檢查（文字溢出、標籤、文風）、套件製作工具、字型製作工具 |
| `engine/` | 安裝程式的 C 語言引擎：差異資料、檢查、備份和還原 |
| `homebrew/` | 含 GamePad 韓文顯示的安裝程式、Korean Patch Backup 和 GamePad Check（Aroma，`.wuhb`） |
| `sdfont/` | SD 字型外掛程式 `kopatch-font`（Aroma，`.wps`） |
| `tests/` | 在電腦上執行的測試 |

建置方法：[docs/DEVELOPMENT.md](../DEVELOPMENT.md) 和 [docs/BUILD-PACKAGE.md](../BUILD-PACKAGE.md)（韓文）。製作韓文 GamePad 圖片的工具不在這個儲存庫中；`ko_NN.kpd` 檔案在下載檔案中。

## 致謝

- 這個儲存庫中的程式碼和文件是借助 Claude（Anthropic）、使用 Claude Code 撰寫的。詳見 [CREDITS.md](../../CREDITS.md)。
- 用語和文風依照任天堂官方韓版 3DS。
- 其中一張圖片（使用者設定中的 Wii U Chat 照片）的手寫字使用 Nanum Pen Script（NAVER，SIL Open Font License 1.1）。字型本身不包含在內。

## 授權條款

[MIT License](../../LICENSE)。下載檔案中的程式也包含各有授權條款的函式庫：請見 [THIRD_PARTY.md](../../THIRD_PARTY.md)。

這是 hamsterb0t 的非官方愛好者專案，並非由任天堂製作或支援。Wii U、Wii U GamePad、Miiverse 和 Nintendo eShop 是任天堂的商標。使用風險請自行承擔，並請做好備份。
