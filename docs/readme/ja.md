[English](../../README.md) · [한국어](ko.md) · **日本語** · [简体中文](zh_cn.md) · [繁體中文](zh_tw.md) · [Français](fr.md) · [Deutsch](de.md) · [Italiano](it.md) · [Español](es.md) · [Português](pt.md) · [Nederlands](nl.md) · [Русский](ru.md)

# Wii U 韓国語パッチ

Wii Uは韓国で発売されなかったため、システムソフトウェアに韓国語がありません。このパッチは、日本・アメリカ・ヨーロッパの本体のシステムソフトウェアを韓国語で表示します。対象はWii Uメニュー、本体設定、ユーザー設定、保護者による使用制限、フレンドリスト、Miiverse、ニンテンドーeショップ、HOMEボタンメニューなどです。Wii U GamePadの画面に韓国語の画像を入れることもできます。

> [!CAUTION]
> **GamePad画面の韓国語化には危険があります。** 書きこむのはGamePadの言語画像で、ファームウェアではありません。しかし、書きこみ中に電源や接続が切れると、GamePadの画面表示がこわれたままになることがあり、公式の修理方法がない場合もあります。アプリは本体の元の画像を残しておき、いつでも書きもどせます。実機では **GamePad 1台だけ** でテストしました。自己責任で使ってください。くわしくは [GamePadの韓国語化](#gamepadの韓国語化) をご覧ください。
>
> **壊れた場合、知られている修理方法はハードウェア作業だけです。** GamePadを分解し、フラッシュチップ（Micron 25Q256A）にはんだ付けするか取り外して、SPIプログラマーでフラッシュを書き直す必要があります。これを受け入れられる場合にだけ使ってください。参考：[WiiUBrew: GamePad](https://wiiubrew.org/wiki/GamePad) · [GBAtemp: Gamepad repair guide / tools](https://gbatemp.net/threads/idea-gamepad-repair-guide-tools.665684/) · [Kuribo64: WiiU gamepad haxing](https://kuribo64.net/board/thread.php?pid=79544) · [NESdev: Hacking the Wii U Gamepad](https://forums.nesdev.org/viewtopic.php?t=25464)

> [!IMPORTANT]
> **実機でのテストは日本のWii U 1台だけです**（システム 5.5.5 J、2026-07-04 ビルドのAroma、GamePad 1台）。アメリカ・ヨーロッパの本体は **PCでのみ** 確認しました（Cemu 2.6、および元のファイルのコピーにパッチをインストールして元に戻す確認）。**実機ではテストしていません。** [テストした環境](#テストした環境) をご覧ください。

## 画面

実際の日本のWii Uで、キャプチャーボードで撮った画面です。

| Wii Uメニュー | HOMEボタンメニュー |
|---|---|
| ![Wii Uメニュー](../images/real-wiiu-menu.png) | ![HOMEボタンメニュー](../images/real-home-menu.png) |
| **本体設定** | **ユーザー設定** |
| ![本体設定](../images/real-system-settings.png) | ![ユーザー設定](../images/real-user-settings.png) |
| **プレイの記録** | **プレイの記録（1日分）** |
| ![プレイの記録](../images/real-daily-log-month.png) | ![プレイの記録（1日分）](../images/real-daily-log-day.png) |
| **フレンドリスト** | **ダウンロード管理** |
| ![フレンドリスト](../images/real-friend-list.png) | ![ダウンロード管理](../images/real-download-management.png) |
| **Miiverse**（代替サーバー） | |
| ![Miiverse](../images/real-miiverse.png) | |

2枚の画像のネットワークIDはぼかしてあります。ゲームとコミュニティの名前は元のままです。

**GamePadの韓国語化** を使った実物のGamePadの写真です。

| テレビリモコン | クイックスタート（ゲーム名の表示） |
|---|---|
| ![テレビリモコン](../images/gamepad-tv-remote.jpg) | ![クイックスタート（ゲーム名の表示）](../images/gamepad-quick-start-name.jpg) |
| **クイックスタートの設定** | **クイックスタートの案内（1）** |
| ![クイックスタートの設定](../images/gamepad-quick-start-settings.jpg) | ![クイックスタートの案内（1）](../images/gamepad-quick-start-guide-1.jpg) |
| **クイックスタートの案内（2）** | **お知らせの受信の案内** |
| ![クイックスタートの案内（2）](../images/gamepad-quick-start-guide-2.jpg) | ![お知らせの受信の案内](../images/gamepad-notifications-guide.jpg) |

アメリカ版・ヨーロッパ版のシステムソフトウェアを **エミュレーターCemu** で撮った画面です（実機ではありません）。

| | アメリカ版 | ヨーロッパ版 |
|---|---|---|
| 本体設定（GamePadの画面） | ![アメリカ版の本体設定](../images/emu-settings-usa.png) | ![ヨーロッパ版の本体設定](../images/emu-settings-eur.png) |
| 保護者による使用制限 | ![アメリカ版の保護者による使用制限](../images/emu-parental-controls-usa.png) | ![ヨーロッパ版の保護者による使用制限](../images/emu-parental-controls-eur.png) |
| 安全に使用するために | ![アメリカ版の「安全に使用するために」](../images/emu-health-and-safety-usa.png) | ![ヨーロッパ版の「安全に使用するために」](../images/emu-health-and-safety-eur.png) |

インストーラー **Korean Patch** の画面です。開始画面の2枚は、同じ日本版Wii Uでパッチを入れたあとにキャプチャーしました（日本版の本体ではファイル283個）。ほかは写真ではありません。インストーラー自身の描画コード（`homebrew/src/gfx.cpp`、テストプログラムは `homebrew/host_stub/`）と本体のフォントを使って、PCで描いたものです。ファイルの一覧は11個だけの短い例です（実際のパッケージは697個）。

| 開始画面 | 開始画面（英語、− ボタン） |
|---|---|
| ![開始画面](../images/real-installer-main-ko.png) | ![開始画面（英語）](../images/real-installer-main-en.png) |
| **Aを押しつづけて開始** | **Aを押しつづけて開始（英語）** |
| ![Aを押しつづけて開始](../images/installer-confirm-ko.png) | ![Aを押しつづけて開始（英語）](../images/installer-confirm-en.png) |
| **書きこみ中** | **復元（SDフォントプラグインがあるとき）** |
| ![書きこみ中](../images/installer-progress-ko.png) | ![復元（SDフォントプラグインがあるとき）](../images/installer-restore-ko.png) |
| **完了** | **完了（英語）** |
| ![完了](../images/installer-report-ko.png) | ![完了（英語）](../images/installer-report-en.png) |

> [!WARNING]
> **このパッチは本体のシステムファイルを書きかえます。** システムフォントと、システムアプリのメッセージファイルです。ファイルが正しくないと、Wii Uメニューが起動しなくなることがあります。インストールの前に本体をバックアップし（NAND、できればMLCも）、Wii Uメニューが起動しなくても使える修復手段（たとえば [UDPIH](https://github.com/GaryOderNichts/udpih) と [recovery_menu](https://github.com/GaryOderNichts/recovery_menu)）を用意してください。

> [!NOTE]
> **このリポジトリには任天堂のファイルは入っていません。** 入っているのは韓国語の文章、本体の画像に対する韓国語の画像の差分、そしてツールです。配布ファイルには、プログラムと、本体の元のファイルと韓国語のファイルとの差分が入っています。韓国語のファイルは、自分の本体の上で本体のファイルから作ります。

## できること

- **システムソフトウェアの韓国語化**：Wii Uメニュー、本体設定、保護者による使用制限、ユーザー設定、プレイの記録、お知らせ、フレンドリスト、HOMEボタンメニュー、エラー画面、アプリ名、そして内蔵アプリのMiiスタジオ、引っ越し、本体更新、ダウンロード管理、インターネットブラウザー、ニンテンドーeショップ、Miiverse、アカウント設定、Wii U チャット
- **新しく訳しました。** 任天堂がWii Uを韓国で発売していたらこうなっていた、と思えるように、任天堂公式の韓国版3DSの用語と文体に合わせています。ほかの人が作った韓国語パッチの翻訳やフォントは使っていません
- **ハングルの文字**：どのWii Uにも最初から入っている韓国語フォント（`CafeKr.ttf`）のハングル11,172字を、標準のシステムフォント（`CafeStd.ttf`）に追加します。ハングルで入力した名前やニックネームも表示されます
- **画像の中の韓国語**：Miiverse、ニンテンドーeショップ、インターネットブラウザーの読みこみ中のロゴ、引っ越しの開始画面、本体設定とユーザー設定のテレビ案内の画像
- **日本・アメリカ・ヨーロッパの本体**。本体の言語設定に関係なく韓国語で表示されます
- **2つの使いかた**：インストーラーアプリで本体にインストールする方法と、プラグイン `kopatch-font` で韓国語フォントとアプリ名をSDカードから読みこむ方法（本体には何も書きこみません）
- **GamePadの韓国語化**（任意）：GamePadの画面に韓国語の画像を入れ、ボタンひとつで元の画像に戻せます
- 利用規約の本文は元の言語のままです（翻訳には法的な効力がないため）。規約のタイトル、ボタン、規約を開くメニューは韓国語です

## インストールの流れ

1. [Aroma](https://wiiu.hacks.guide/aroma/getting-started) が入った日本・アメリカ・ヨーロッパのWii Uと、FAT32でフォーマットし、空きが約1GBあるSDカードが必要です。
2. 本体をバックアップし、修復手段を用意します（上の注意をご覧ください）。
3. **Releases** からzipをダウンロードし、フォルダー `wiiu` をSDカードのルート（いちばん上）にコピーします。中身は次のとおりです。
   - `wiiu/apps/kopatch.wuhb`：インストーラー **Korean Patch**。**GamePadの韓国語化** もこのアプリに入っています
   - `wiiu/apps/kopatch-backup.wuhb`：**Korean Patch Backup**。パッチが書きかえる本体のファイルを、SDカードの `wiiu/kopatch/console-backup-N` にコピーします。本体は読み取るだけです
   - `wiiu/apps/kopatch-gamepad.wuhb`：読み取るだけの **GamePad Check**（下記参照）
   - `wiiu/kopatch/`：3地域すべてのパッケージ（`manifest.txt` と `diffs/`）、Korean Patch Backup が使う `backup-list.txt`、GamePadの韓国語化に使う `gamepad/ko_00.kpd` … `ko_12.kpd`
4. AromaでWii Uを起動します。必要なら先に **Korean Patch Backup** を実行し、そのフォルダーをPCに保管しておいてください。
5. Wii Uメニューから **Korean Patch** を開きます。
6. 一覧を確認して **A** を押し、**A** を3秒間押しつづけると始まります。終わるまで電源を切ったり、SDカードを抜いたりしないでください。
7. 問題なく終わったら、**B**を押してWii Uメニューに戻ります。POWERボタンで本体の電源を切り、電源コードを抜いて10秒待ってからもう一度差し込み、本体の電源を入れます。テストした本体では、ACアダプターを抜いたあとでようやく新しいフォントが表示されたので、この手順は省かないでください。

インストーラーは、ファイルを書きかえる前にひとつずつ確認します。想定した元のファイルと違うもの（ほかの地域、ほかのシステムバージョン、ほかのパッチ）があれば、何もインストールせずに理由を表示します。**以前にほかの韓国語パッチを使ったことがあるなら、先に元のファイルに戻してください。** インストーラーは元のファイルのバックアップを `wiiu/kopatch/backup/` に保存し、**X: Restore from backup**（バックアップから復元）で元に戻します。このフォルダーは削除しないでください。SDカードにプラグイン `kopatch-font.wps` があれば、復元のときにそれもオフにするかを選べます（**Y**、最初は「はい」）。名前を `kopatch-font.wps.off` に変え、再起動すると反映されます。あとでインストールするときに、またオンにするかを選べます。インストーラーの画面は韓国語で、− ボタンで英語に切りかえられます。

### 本体を変えない方法：SDフォントプラグイン

zipにはフォルダー `optional-sd-font-plugin` も入っています。Aromaプラグイン `kopatch-font.wps`（`wiiu/environments/aroma/plugins/` に入れます）は、本体のフォントの代わりにSDカードの `wiiu/kopatch/CafeStd.ttf` をアプリに渡し、システムアプリの名前を `wiiu/kopatch/names.txt` の名前に置きかえます。本体には何も書きこみません。プラグインがなければ、すべて元どおりです。

- **フォントファイルは配布ファイルに入っていません。** 自分の本体のフォントからPCで作ります。本体の `storage_mlc/sys/title/0005001b/10042400/content/` から `CafeStd.ttf` と `CafeKr.ttf` をコピーし（たとえばFTPで）、`python tools/font_merge.py --std CafeStd.ttf --kr CafeKr.ttf --out CafeStd-ko.ttf` を実行して（Python 3.11 と `pip install fonttools`）、できたファイルをSDカードに `wiiu/kopatch/CafeStd.ttf` という名前でコピーします。
- そのファイルが本体にすでにあるフォントとまったく同じなら（たとえばパッチをインストールしたあと）、プラグインは何も置きかえません。
- **漢字**（中国語キーボードで入力した文字、たとえばフォルダー名）：同じ方法に `--cn CafeCn.ttf`（同じフォルダーにあります）を加えて `wiiu/kopatch/CafeStd-cn.ttf` を作ります。いつ使うかはプラグインの設定 **Chinese characters** で決めます：*with the Chinese keyboard*（初期値：別の多言語キーボードプラグインが `wiiu/ukbd_settings.txt` で中国語入力をオンにしているときだけ）、*off*、*on*。変更は本体を次に起動したときから有効になります。このフォントはシステムソフトウェアにだけ渡し、ゲームには決して渡しません。このフォントを使ったところ、ゲーム（Wii Sports Club）で英単語の間のスペースがなくなったためです。

## GamePadの韓国語化

> [!WARNING]
> - GamePadの **言語画像** を書きこみます。GamePadのファームウェアにはさわりません。
> - 書きこみ中に電源やGamePadとの接続が切れると、GamePadの画面表示がこわれたままになることがあります。**公式の修理方法がない場合があります。**
> - 韓国語のファイルは本体の画像ファイルから本体の上で作り、何かを送る前に両方のファイルを既知の値と照合します。**원본으로 되돌리기**（元に戻す）で、いつでも本体の元の画像を書きこみなおせます。
> - 実機では **GamePad 1台だけ** でテストしました。
> - 自己責任で使ってください。

1. 必要なら、先に **GamePad Check**（`kopatch-gamepad.wuhb`）を実行します。読み取るだけのアプリで、GamePadが返す情報と、本体にあるGamePadデータのコピーを、SDカードの新しいフォルダー `wiiu/kopatch/gamepad-backup-N` に保存します。
2. SDカードの `wiiu/kopatch/gamepad/` に、自分のGamePadの言語に合ったファイル（`ko_NN.kpd`。zipには13個すべて入っています）があることを確認します。
3. **Korean Patch** を開き、**+**（**+: 게임패드 한국어**、GamePad韓国語）を押します。このボタンは、インストーラーが韓国語を表示できるとき、つまりパッチをインストールしたあとか、SDフォントプラグインを使っているときに表示されます。
4. **한국어로 바꾸기**（韓国語にする）を選びます。アプリは充電器を確認し（抜いてAを押し、また差す）、つづいてテレビを確認します。書きこみ中はGamePadの画面が消えるため、手順はテレビに表示されます。テレビに表示されるボタン3つを押すと、書きこみが始まります。
5. 書きこみには約3分かかります。GamePadを本体の近くに置き、充電器を差したまま、何も電源を切らないでください。
6. **원본으로 되돌리기**（元に戻す）は、同じ手順で本体の元の画像を書きこみなおします。

アプリが知っているバージョン（0x1702）の言語データを持つGamePadだけを受けつけます。本体の言語を変えると、GamePadには本体の元の画像がふたたび入ります。そのときはもう一度実行してください。結果がはっきりしないときは、本体を再起動してからもう一度開いてください。いまGamePadにどの画像が入っているかを表示します。すべての記録は `wiiu/kopatch/gamepad/log.txt` に残ります。

## 変更される内容

| 場所 | 内容 | 元に戻す方法 |
|---|---|---|
| 本体メモリー（MLC）、インストーラーを使う場合 | システムフォント `CafeStd.ttf`、システムアプリのメッセージファイル、アプリ名（`meta.xml`）、電子説明書、一部の画像ファイル。正確な一覧は `manifest.txt` | インストーラーの **X: Restore from backup**、または `wiiu/kopatch/backup/` のファイルを元に戻す |
| SDカード、`wiiu/kopatch/` | パッケージ、元のファイルのバックアップ、`log.txt` | 復元した **あとで** 削除する |
| SDカード、`wiiu/environments/aroma/plugins/`（プラグインを使う場合のみ） | `kopatch-font.wps` | ファイルを削除する、または **X: Restore from backup** でオフにする（名前を `kopatch-font.wps.off` に変える） |
| GamePad（GamePadの韓国語化を使う場合のみ） | 言語画像 | **원본으로 되돌리기**（元に戻す） |

変更されないもの：本体の言語と地域、ユーザー・Mii・セーブデータ、ゲーム、vWii（Wiiモード）、韓国語フォント `CafeKr.ttf`、GamePadのファームウェア。

`CafeStd.ttf` が2022年の以前の韓国語化パッチのフォントの場合、インストーラーはそのフォントをそのまま残し、ほかのファイルをインストールします。元に戻すときも、そのフォントはそのまま残ります。

インストーラーの途中で本体が止まっても、ほとんどの場合は本体に完全なファイルが残り、次にインストーラーを起動したときに片づけます。Wii Uメニューが起動しないときは、用意した修復手段とSDカードのバックアップを使ってください。危険、特に重要なファイル、修復方法は [docs/INSTALL.md](../INSTALL.md)（韓国語）にくわしく書いてあります。

## テストした環境

| 本体 | システム | Homebrew | テストした内容 |
|---|---|---|---|
| Wii U（日本）、GamePad 1台 | 5.5.5 J | Aroma、2026-07-04 ビルド | 実機で：インストーラー（パッチの全ファイルを何回かに分けてインストール）、Korean Patch Backup、GamePad Check、GamePadの韓国語化（韓国語にする、元に戻す）、SDフォントプラグイン（Wii Uメニュー、および初期設定でのWii Sports Club） |
| PC上のCemu 2.6、アメリカ版・ヨーロッパ版のシステムファイル | 任天堂の更新サーバーの最新版 | なし | システムソフトウェアの韓国語の画面、元のファイルのコピーへのパッケージのインストールと復元（復元したファイルは元のファイルと同じでした） |

配布ファイルはこれらのテストのあとに、同じツールと翻訳（その後に直した翻訳の一部を含む）で作りました。配布ファイル全体としては、PCでのみ確認しています。

**これ以外は実機でテストしていません。** たとえば次のものです。

- アメリカ・ヨーロッパの本体。PCでのみ確認しました
- テストした1台以外のGamePad
- ほかのシステムバージョン、ほかのバージョンのAroma

Wii Uメニュー自体はCemuで起動しない（エラー 157-9999）ため、実際の日本の本体でのみ確認しました。

ほかの本体で試した場合は、issueを開いて結果を教えてください。

## 任天堂のファイルは含まれていません

このリポジトリにも配布ファイルにも、任天堂のプログラム、フォント、ファイルそのものは入っていません。パッチに入っているのは韓国語の文章と本体のファイルとの差分で、本体のファイルと組み合わせないと役に立ちません。元のファイルは使う前に、できたファイルは作ったあとに、すべて検査します。自分の本体で作ったファイル、バックアップ、GamePadのデータ（`eeprom.bin` はあなたのGamePad固有のもの）は、ほかの人と共有したり、issueに添付したりしないでください。

## しくみ

自分の本体のファイルからパッチを作るしくみ、インストーラーがシステムファイルを安全に書きかえる方法、GamePadの韓国語化とSDフォントプラグインの動きを説明しています。

**[しくみを読む](../how-it-works/ja.md)**

## 開発者向け

| フォルダー | 内容 |
|---|---|
| `translations/` | 韓国語の文章（日本版のラベル → 韓国語）、用語集、画像用のレシピと差分 |
| `tools/` | 自分の元のファイルからのパッチのビルド、検査（文字のはみ出し、タグ、文体）、パッケージの作成、フォントの作成 |
| `engine/` | インストーラーのCエンジン：差分、確認、バックアップと復元 |
| `homebrew/` | GamePadの韓国語化を含むインストーラー、Korean Patch Backup、GamePad Check（Aroma、`.wuhb`） |
| `sdfont/` | SDフォントプラグイン `kopatch-font`（Aroma、`.wps`） |
| `tests/` | PCで動かすテスト |

ビルドの方法：[docs/DEVELOPMENT.md](../DEVELOPMENT.md) と [docs/BUILD-PACKAGE.md](../BUILD-PACKAGE.md)（韓国語）。韓国語のGamePad画像を作ったツールはこのリポジトリに入っていません。`ko_NN.kpd` ファイルは配布ファイルに入っています。

## クレジット

- このリポジトリのコードと文書は、Claude（Anthropic）を使い、Claude Code で書かれました。[CREDITS.md](../../CREDITS.md) をご覧ください。
- 用語と文体は、任天堂公式の韓国版3DSに合わせています。
- 画像1枚（ユーザー設定のWii U チャットの写真）の手書き文字には、Nanum Pen Script（NAVER、SIL Open Font License 1.1）を使っています。フォント自体は入っていません。

## ライセンス

[MIT License](../../LICENSE)。配布ファイルのプログラムには、それぞれ独自のライセンスを持つライブラリも含まれています。[THIRD_PARTY.md](../../THIRD_PARTY.md) をご覧ください。

hamsterb0tによる非公式のファンプロジェクトです。任天堂が制作・サポートするものではありません。Wii U、Wii U GamePad、Miiverse、ニンテンドーeショップは任天堂の商標です。自己責任で使い、バックアップを取っておいてください。
