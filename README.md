# msx_-future — openMSX + V9968 (MSX2++ VDP) エミュレーション

このリポジトリは、Linux 等で動作する MSX エミュレータ [openMSX](https://github.com/openMSX/openMSX)
に、hra! 氏が提唱する MSX2++ 用 VDP **V9968**
([hra1129/V9968_Cartridge](https://github.com/hra1129/V9968_Cartridge)) のエミュレーションを
追加したものです。

- `openMSX/` … openMSX 本体（upstream コミット `1682d556a5e5` を取り込み、V9968 対応を追加）
- `tests/v9968/` … V9968 機能の自動テストと RTL 照合スクリプト（`rtl/tb_cmd_speed.v` はコマンド速度の測定ベンチ）
- `tests/arcl/` … ARCL（MCP）インタフェースのテスト
- `arcl_common_spec.md` … ARCL 共通仕様 v0.6（12 章 統一プロファイル）

仕様の一次資料は V9968_Cartridge リポジトリの
`doc/manual/V9968_MSX-VIDEO_Technical_data_Book(.pdf/_EN.pdf)`（2026.10 版）です。
データブックに記載がない、あるいは「TBC」となっている細部は同リポジトリの RTL
(`fpga/V9968_Cartridge_TangNano20K/src/v9968/*.v`) に合わせています。

## ビルド

```bash
sudo apt-get install g++ make python3 libsdl2-dev libsdl2-ttf-dev tcl-dev libglew-dev \
    libgl-dev libpng-dev zlib1g-dev libogg-dev libvorbis-dev libtheora-dev libasound2-dev
```

```bash
cd openMSX
```

```bash
./configure && make -j$(nproc)
```

```bash
sudo make install
```

`make install` で `/opt/openMSX` にインストールされ、C-BIOS を使った V9968 搭載マシン定義も
一緒にインストールされます（`Contrib/cbios/`）。

## 実行

V9968 を内蔵した MSX2+ 相当のマシン（C-BIOS 使用、システム ROM 不要）を 2 種類用意しています。

| マシン名 | 内容 |
|---|---|
| `C-BIOS_MSX2++_V9968` | 国際版キーボード |
| `C-BIOS_V9968_JP` | 日本語キーボード（V9968 サンプルの readme が想定しているマシン名） |

```bash
openmsx -machine C-BIOS_V9968_JP -cart spr3_demo.rom
```

V9968 のサンプル ROM（`doc/manual/V9968_samples.zip`）は 8 本ともこの環境で動作を確認しています。

実機の MSX のシステム ROM を使う場合は、そのマシン定義 XML の `<VDP>` を次のように書き換えると
V9968 搭載機になります（ポート #9C の追加、`version` と `vram` の変更）。

```xml
<VDP id="VDP">
  <io base="0x98" num="5" type="O"/>
  <io base="0x98" num="2" type="I"/>
  <io base="0x9C" num="1" type="I"/>
  <version>V9968</version>
  <vram>256</vram>
</VDP>
```

### カートリッジとして（2 台目の VDP、#88）

V9968 Cartridge を本体 VDP とは別の 2 台目の VDP として、どのマシンにも挿せます。
拡張 `HRA_V9968` が V9968（ポート #88-#8C、デバイス名 `V9968`）と System Controller を、
`geo3d88` が Geo3D（#8D/#8F）を追加します。

```bash
openmsx -machine C-BIOS_MSX2+ -ext HRA_V9968 -ext geo3d88 -cart game.rom
```

V9968 の画面は別のビデオソースです。`set videosource V9968` で切り替え、`set videosource MSX` で
本体 VDP の画面に戻ります（GFX9000 と同じ仕組みで、Settings → Video の「Video source to display」からも選べます）。
デバッガ（ImGui）の VDP レジスタ・パレット・ビットマップ・スプライトの各ウィンドウには VDP の選択欄が出ます。
Tcl のデバッガブルは `V9968 regs`、`V9968 VRAM`、`physical V9968 VRAM` などの名前になります。
本体 VDP の割り込みとカートリッジの割り込みは同じ /INT 線につながります。

## Windows 版

Linux 版と同じソースから作る Windows 版（x64）です。V9968、Geo3D、System Controller、2 台目の VDP、
ImGui デバッガ、ARCL の MCP サーバまで Linux 版と同じ機能が使えます。
同じテストが Windows でも通ること、セーブステートが Linux と Windows の間で互換であることを CI で確かめています。
移植の経緯と検証結果は [windows_port_plan.md](windows_port_plan.md) にあります。

### 入手

GitHub Actions の CI（`.github/workflows/ci.yml`）の `msvc` ジョブが、push のたびに配布物を作ります。
リポジトリの Actions タブで成功した「CI (Linux / MinGW / Windows)」の実行を開き、Artifacts から
`openmsx-v9968-windows-x64-packages` をダウンロードしてください（GitHub の既定では 90 日で消えます）。

| ファイル | 内容 |
|---|---|
| `openmsx-v9968-22.0.<番号>-windows-vc-x64-bin.zip` | 展開してそのまま使える版 |
| `…-bin-msi.zip` | MSI インストーラ |
| `…-pdb.zip` | デバッグ情報（クラッシュの解析用。通常は不要） |

`<番号>` は CI の実行番号で、大きいほど新しい版です。

### インストール

- **zip 版**：好きな場所（例：`C:\openMSX-V9968`）に展開します。インストール作業もレジストリへの書き込みもありません。
- **MSI 版**：`…-bin.msi` を実行すると `C:\Program Files\openMSX V9968` に入り、スタートメニューに「openMSX V9968」ができます。
  新しい版の MSI を入れると前の版を置き換えます。アンインストールは「設定 → アプリ」から行います。

どちらにも次のものが入っています。

| ファイル・フォルダ | 内容 |
|---|---|
| `openmsx.exe` | 通常の openMSX（ウィンドウアプリ） |
| `openmsx-mcp.exe` | MCP クライアントから起動する用のコンソール版（中身は同じ） |
| `share\machines` | V9968 搭載マシン 2 種（`C-BIOS_MSX2++_V9968`、`C-BIOS_V9968_JP`）を含む C-BIOS のマシン |
| `share\extensions` | `HRA_V9968`（2 台目の VDP）、`geo3d`、`geo3d88` を含む拡張 |
| `doc\v9968` | この README と ARCL 仕様書 |

注意：

- **署名していません。** 初回起動時に SmartScreen の「Windows によって PC が保護されました」が出たら、
  「詳細情報」→「実行」で起動できます。ウイルス対策ソフトが警告することもあります。
- **upstream の openMSX とは別の製品として入ります。** インストール先・スタートメニュー・MSI の製品コードが別なので、
  両方入れても互いに上書き・アンインストールしません。ただし**ユーザーデータは共有**します
  （`Documents\openMSX`：設定 `share\settings.xml`、セーブステート `savestates`、System Controller の
  フラッシュなどの永続データ `persistent`）。upstream の openMSX で設定を変えるとこちらにも反映されます。
- Catapult（upstream の GUI ランチャー）は含みません。マシンや拡張はコマンドラインか、openMSX の画面上のメニュー
  （ImGui）で選びます。

### 実行

スタートメニューの「openMSX V9968」、またはコマンドプロンプトから起動します。オプションは Linux 版と同じです。

```bat
cd "C:\Program Files\openMSX V9968"
openmsx -machine C-BIOS_V9968_JP -cart spr3_demo.rom
openmsx -machine C-BIOS_MSX2+ -ext HRA_V9968 -ext geo3d88 -cart game.rom
```

- 既定のマシンを V9968 機にしたいときは、openMSX のコンソール（F10）で `set default_machine C-BIOS_V9968_JP` とします。
- `openmsx.exe` はウィンドウアプリですが、コマンドプロンプトから起動するとメッセージはそのコンソールに出ます。
  `openmsx ... > log.txt 2>&1` のようにリダイレクトしたときはファイルに入ります（upstream の openMSX ではリダイレクトした
  出力が失われていたのを直しています）。

### MCP クライアントへの登録

MCP には `openmsx-mcp.exe` を使います（PE ヘッダのサブシステムだけを「コンソール」に変えた `openmsx.exe` のコピーで、
標準入出力が必ずつながります。GUI 版の `openmsx.exe` でも動きますが、こちらを推奨します）。
オプションの意味は [AI 向けインタフェース](#ai-向けインタフェースarcl--mcp) を見てください。

Claude Code（Windows 版）：

```bat
claude mcp add openmsx -- "C:\Program Files\openMSX V9968\openmsx-mcp.exe" -mcp -mcp-layers L0,L1 -machine C-BIOS_V9968_JP -mcp-root "%USERPROFILE%\Pictures\openmsx"
```

Claude Desktop などの JSON 設定（Claude Desktop は `%APPDATA%\Claude\claude_desktop_config.json`）。JSON の中では `\` を `\\` と書きます。

```json
{"mcpServers": {"openmsx": {"command": "C:\\Program Files\\openMSX V9968\\openmsx-mcp.exe",
  "args": ["-mcp", "-mcp-layers", "L0,L1", "-machine", "C-BIOS_V9968_JP",
           "-mcp-root", "C:\\Users\\<ユーザー名>\\Pictures\\openmsx"]}}}
```

- `arcl_screenshot` の `path` で保存する場所は `-mcp-root` で決めます。指定しないと MCP クライアントが openMSX を起動した
  ときのカレントディレクトリ（クライアントによっては書き込めない場所）になるので、指定しておくのが安全です。
- openMSX 自身のメッセージは stderr に出ます。stderr が無いときは `%TEMP%\openmsx-mcp.log` に書きます
  （場所は `arcl_status` の `openmsx_log` で分かります）。うまく動かないときはまずこれを見てください。
- MCP クライアントを終了すると openMSX も終了します。
- `arcl_save_state` のセーブステートは `Documents\openMSX\savestates` に入ります。Linux で作ったものもそのまま読めます。

### 自分でビルドする（MSVC）

Visual Studio 2022（「C++ によるデスクトップ開発」ワークロード）、Python 3、Git が必要です。
「Developer Command Prompt for VS 2022」で、このリポジトリの `openMSX` フォルダに移って次を実行します。

```bat
python build\thirdparty_download.py windows
msbuild -m "-p:Configuration=Release;Platform=x64" build\3rdparty\3rdparty.sln
msbuild -m "-p:Configuration=Release;Platform=x64" build\msvc\openmsx.sln
```

1 行目はサードパーティライブラリ（SDL2、GLEW、Tcl、FreeType など）のソースの取得、2 行目はそのビルドで、
最初の 1 回だけ必要です。実行ファイルは `derived\x64-VC-Release\install\openmsx.exe` にできます。
続けて、MCP 用の exe とデータフォルダを用意します。

```bat
python build\pe_subsystem.py derived\x64-VC-Release\install\openmsx.exe derived\x64-VC-Release\install\openmsx-mcp.exe console
xcopy /E /I /Q /Y share derived\x64-VC-Release\install\share
xcopy /E /I /Q /Y Contrib\cbios derived\x64-VC-Release\install\share\machines
```

配布物（zip と MSI）を作るには [WiX Toolset v3](https://github.com/wixtoolset/wix3/releases) の `bin` を PATH に入れて次を実行します。
`derived\x64-VC-Release\package-windows` にできます。`V9968_BUILD` は版数の最後の数字です（MSI で上書きインストールするときは前より大きくします）。

```bat
set PYTHONPATH=build
set V9968_BUILD=1
python build\package-windows\packagezip.py x64 Release NOCATAPULT
python build\package-windows\packagemsi.py x64 Release NOCATAPULT
```

Linux 上で Windows 版をクロスビルドすることもできます（MinGW-w64。CI の `mingw` ジョブと同じ）。
コンパイラは make の引数ではなく環境変数で渡します（引数で渡すと、ホスト用にビルドすべき pkg-config までクロスコンパイルされて失敗します）。

```bash
sudo apt-get install mingw-w64 make python3 pkg-config
```

```bash
cd openMSX
```

```bash
CC=x86_64-w64-mingw32-gcc-posix CXX=x86_64-w64-mingw32-g++-posix make -j$(nproc) staticbindist OPENMSX_TARGET_CPU=x86_64 OPENMSX_TARGET_OS=mingw-w64
```

`derived/x86_64-mingw-w64-opt-3rd/bindist/install/` に `openmsx.exe` と `share` ができます。

### Windows でテストする

テストは Linux と同じスクリプトです。Python 3 と Pillow（`pip install pillow`）を入れ、リポジトリの直下で実行します。
openMSX は `openMSX\derived\*\install\openmsx-mcp.exe` などを自動で探します（`--openmsx` で指定も可）。

```bat
python tests\v9968\run_tests.py
python tests\arcl\test_arcl.py
python tests\arcl\smoke_mcp.py --openmsx openMSX\derived\x64-VC-Release\install\openmsx-mcp.exe
```

OpenGL が使えない環境（リモートデスクトップの一部、GPU の無い仮想マシンや CI）では `--no-gpu` を付けます。
スクリーンショットを使う検査だけを SKIP し、それ以外はすべて実行します。

`tests\crossos\` には OS 間の確認用のスクリプトがあります。

| スクリプト | 内容 |
|---|---|
| `xos_state.py save DIR` / `load DIR` | セーブステートを作る／読み込んで、保存時点と 100 フレーム後の状態（CPU・VDP・メモリ・VRAM）が作った OS と一致するか比べる。`tests\crossos\data\linux` は Linux で作ったもの |
| `flash_persist.py` | System Controller のフラッシュが openMSX の再起動後も残るか |
| `imgui_shot.py OUT.png` | ImGui デバッガの V9968 レジスタとパレットのウィンドウを撮る（目視確認用） |
| `speed.py` | ノースロットルでのエミュレーション速度（参考値） |
| `log_files.py` | CI のジョブログ経由でファイルを受け渡す（成果物をダウンロードできない環境用） |

### 既知の制限

- 音の出力は CI では確かめていません（CI に音声デバイスがないため）。実機の Windows で確認してください。
- 画面の検証は CI では Mesa（llvmpipe、ソフトウェア OpenGL）で行っています。実 GPU のドライバでの表示は個別に確認が必要です。
- x64 のみです（32 ビット版、ARM64 版は作っていません）。
- コード署名をしていません（上の SmartScreen の注意を参照）。
- ユーザーデータ（`Documents\openMSX`）は upstream の openMSX と共有です。
- RTL 照合スクリプト（`tests/v9968/geo3d_rtl_compare.sh`、`rtl/tb_cmd_speed.v`）は Windows ではネイティブに動きません。下の WSL2 で実行してください。

### WSL2 での RTL 照合

RTL 照合（[Geo3D と RTL の照合](#geo3d-と-rtl-の照合)、[コマンド実行速度](#コマンド実行速度)）には iverilog と z80asm を使うため、
Windows では WSL2 の Ubuntu で Linux 版として実行します。

```bat
wsl --install -d Ubuntu
```

Ubuntu の中で、リポジトリを WSL のファイルシステム（`~` の下）に clone し（`/mnt/c` の下だとビルドが大幅に遅くなります）、
[ビルド](#ビルド) の手順で Linux 版をビルドしてから、照合に必要なものを入れて実行します。

```bash
sudo apt-get install iverilog z80asm python3-pip xvfb
```

```bash
pip install --user --break-system-packages z80
```

```bash
sh tests/v9968/geo3d_rtl_compare.sh ~/geo3d_work
```

Windows 11 の WSL2 は GUI（WSLg）にも対応しているので、Linux 版の openMSX をそのまま画面付きで動かすこともできます。

## AI 向けインタフェース（ARCL / MCP）

[ARCL 共通仕様 v0.6](arcl_common_spec.md) の MCP サーバを openMSX 本体に組み込んでいます（P0〜P1、L2、`arcl_audio_record`）。
12 章「統一プロファイル」に合わせてあり、`arcl_status` の `arcl_spec` は `"0.6"` です。
AI が考えている間は機械が進まず、時間はフレーム単位で AI が進めます。

```bash
openmsx -mcp -mcp-layers L0,L1 -machine C-BIOS_V9968_JP
```

| オプション | 内容 |
|---|---|
| `-mcp` | stdin/stdout で MCP（JSON-RPC、1 行 1 メッセージ）を受け付ける。openMSX 自身の出力は stderr へ回す |
| `-mcp-layers <list>` | 公開するレイヤ（`L0,L1,L2` / `l0,l1` / `0,1,2` / `all`、大文字小文字は区別しない）。`control` は常に公開。既定は `L0`。無効なレイヤの tool は `tools/list` に出ず、呼ぶと JSON-RPC -32602 |
| `-mcp-start stopped\|running` | 起動時の状態（既定 `stopped`：フレーム 0 で停止） |
| `-mcp-root <dir>` | `arcl_screenshot`・`arcl_save_state`・`arcl_audio_record` の `path` の置き場所（既定はカレントディレクトリ。絶対パスと `..` は拒否） |

ハブ（XNR hub など）から起動するときは、openMSX のオプションが 1 文字ダッシュ（`-mcp`、`-mcp-layers`）である点だけ機種ごとの起動行で吸収してください。

Claude Code などの MCP クライアントには、例えば次のように登録します。

```json
{"mcpServers": {"openmsx": {"command": "/opt/openMSX/bin/openmsx",
  "args": ["-mcp", "-mcp-layers", "L0,L1", "-machine", "C-BIOS_V9968_JP"]}}}
```

Windows での登録方法（`openmsx-mcp.exe`）は [MCP クライアントへの登録](#mcp-クライアントへの登録) を見てください。

- openMSX 自身のメッセージは stderr に出ます。stderr が無いときは `%TEMP%\openmsx-mcp.log`（Windows）に書きます（`arcl_status` の `openmsx_log` で場所が分かります）。
- MCP の出力はバイナリで、改行は `\n` のまま（Windows でも `\r\n` には変換しません）。
- `path` は OS によらず同じ規則です：`/` 区切りの相対パスのみ。`..`、`:`（ドライブ名・代替データストリーム）、
  `\`、Windows のデバイス名（`CON`、`NUL`、`COM1` など）、末尾が空白や `.` の名前は拒否します（`path_denied`）。

| レイヤ | tool |
|---|---|
| control | `arcl_run`（`frames`、`until_break`、L1 有効時は `text_match`）・`arcl_pause`・`arcl_resume`・`arcl_status`（`machine` = `"msx"`）・`arcl_reset`・`arcl_save_state`・`arcl_load_state`（`slot` か `path`） |
| l0 | `arcl_screenshot`（`x`/`y`/`w`/`h` 切り出し、`scale` 整数倍・最近傍、`grid`、`path`/`inline`）・`arcl_key`・`arcl_type`・`arcl_mouse`・`arcl_joypad`・`arcl_clear_input`・`arcl_input_state`・`arcl_input_macro`・`arcl_audio_record` |
| l1 | `arcl_console_read`（SCREEN 0 の 40/80 桁・SCREEN 1 を VRAM から UTF-8 で、BIOS のカーソル位置付き。グラフィックモードでは `lines` が空）・`arcl_command`（入力 → プロンプト復帰まで実行 → 出力行） |
| l2 | `arcl_registers`・`arcl_write_registers`（指定したものだけ）・`arcl_read_mem`/`arcl_write_mem`（`space` で `memory`・`VRAM`・`ioports` などのデバッガブルを指定）・`arcl_disasm`・`arcl_stack`・`arcl_breakpoint`（add/remove/clear/list、`type` = exec/read/write/access、`length`、`space` = memory/io）・`arcl_step`（`count`、`over` で CALL/RST/ブロック命令/HALT をまとめて実行） |

- **応答**（12.1/12.2）：成功は JSON のテキストと `structuredContent`（画像は MCP の image ブロック）。tool の失敗は
  `isError: true` と `{"error": {"code", "message"}}`（`bad_argument`・`unknown_key`・`layer_disabled`・`limit_exceeded`・
  `unsupported`・`not_found`・`path_denied`・`busy`・`internal`）。すべての応答に `machine`（`"msx"`）・`frame`（VDP の
  フレーム番号。リセットで 0、ステートのロードで保存時の値に戻る）・`state`（`paused` / `running`）・`running` が付きます。
  未知の tool・公開していない tool・型の違う引数は JSON-RPC -32602、読めない行は -32700 で、次の行から受け付け続けます。
- **時間**（12.3）：量子は VDP のフレーム（垂直同期 1 回）。機械を進める tool（`arcl_run`、`tap`、`arcl_type`、
  `arcl_command`、`arcl_input_macro`、`arcl_audio_record`、`arcl_step`）は `frames_used` と `stop_reason`
  （`frames` / `text_match` / `breakpoint` / `step`）を返します。ホストの最高速で進め、フレームの先頭で CPU ブレークにより
  正確に止めます。`text_match` は呼んだ後に新しく現れた文字だけに反応します（画面に元からある文字は数えません）。
- **番地**（12.4）：整数か、`0x`・`$`・`#` を前に、または `h` を後ろに付けた 16 進文字列。何も付かない文字列（`"4036"`）は
  `bad_argument` です（以前は 10 進として読んでいました）。応答の番地とレジスタ値は `"0x4036"` の形（小文字）で、
  そのまま入力に使えます。バイト列は読み書きとも `data`（小文字 16 進、`arcl_read_mem` は読みやすい `dump` も付く）。
- **画面**：MCP 有効時は全フレームを描画するので、停止した時点のフレームがそのまま撮れます。座標は openMSX の
  生出力（枠付き 320×240、512 ドット/インターレース時は 640×480、`source_width`/`source_height`）で、MSX の表示領域を
  `display_area` で返します。撮れるのは表示中のビデオソースです（V9968 カートリッジの画面は `set videosource V9968` 後）。
  ステートと一緒にその時の画面も保存するので、`arcl_load_state` の直後でも撮れます。`grid` は元の画面のドット数での間隔で、`true` は 8 です。
- **入力**（12.5/12.6）：キー名は大文字小文字を区別せず、応答は小文字の正式名です。
  共通名 `a`–`z` `0`–`9` `return`（`enter`）`space` `escape`（`esc`）`backspace`（`bs`）`tab` `shift` `ctrl`
  `up` `down` `left` `right` `home` `insert`（`ins`）`delete`（`del`）`f1`–`f10`（`f6`–`f10` は SHIFT + `f1`–`f5`）、
  記号キー `minus` `equal` `comma` `period` `slash` `semicolon` `colon` `at` `leftbracket` `rightbracket` `backslash`（`yen`）
  `caret` `underscore`（機械のキー配列で決まり、その配列に単独のキーが無い記号は、それを打つ SHIFT + キー。例：国際配列の `colon` は SHIFT + `;`）。
  MSX だけのキー：`graph` `code`（`kana`）`caps` `stop` `select` `kp0`–`kp9` `kp*` `kp+` `kp/` `kp-` `kp,` `kp.`、
  それと `"row,bit"`（キーマトリクスの位置）。`tap` は既定 1 フレームで、ちょうど `frames` だけ進めます。
  ジョイスティック・マウスは `port` 0（A、既定）/ 1（B）で、未接続ならそのポートに自動で接続します。
  `arcl_joypad` は `button`（`up` `down` `left` `right` `a` `b`）。`arcl_mouse` の `move` は時間を進めません。
  `arcl_type` は打てた数 `typed` と配列に無くて捨てた数 `dropped` を返します。押したままの入力は `arcl_input_state` の
  `keys`・`joypad`（ポートごと）・`mouse` で読み戻せ、人間のキー操作と同じキーマトリクスに合流します（`matrix_keys`）。
- **ステート**（12.9）：`slot`（`[A-Za-z0-9_-]` 64 文字まで）は openMSX の savestates フォルダのファイル
  （`~/.openMSX/savestates/<slot>.oms`、Windows は `Documents\openMSX\savestates`）で、プロセスが終わっても残り、
  同じ名前は上書きです。`path` を渡すと `-mcp-root` の下のファイルに保存します。応答は `slot` と `path`。
- **デバッグ（L2）**（12.10）：ブレークポイントと watchpoint の発火は命令単位で正確に止まります（フレーム境界まで待ちません）。
  機械を進める tool は `until_break: true` を渡したときだけ発火で止まり、`stop_reason: "breakpoint"` と `break`
  （`id` `type` `pc` `address` `size` `value` `is_write`、逆アセンブルの `instruction`、一文の `description`）を返します。
  渡さなければ発火しても止まりません（発火回数は数えます）。`arcl_resume` で連続実行中の発火はデバッガと同じく機械を止め（`state` は `"paused"`）、次に時間を進めるまで `arcl_status` と `arcl_pause` の応答に同じ形の `break` が入ります（`arcl_status` の `last_break` は最後の発火を時間を進めた後も残します）。
  `add` は `id` を返し、`remove` は `id` を受け取ります。ステップオーバーの途中で利用者のブレークポイントに当たると
  （`until_break` 付きなら）`breakpoint` として報告します。
  watchpoint が見るのは Z80 のアクセス（メモリと I/O ポート）だけで、VDP のコマンドエンジンや Geo3D による VRAM の
  書き換えは対象外です。コードへの read watchpoint は命令フェッチでも発火します。I/O の番地は下位 8 ビットで報告します。`pc` は発火した命令の先頭の番地、`size` は常に 1（1 バイトごとの発火）です。
  watchpoint が 1 つも無いときは openMSX 本来の高速経路のままです。ブレークポイントはステートのロードやリセットの後も
  張り直されます。フレーム境界で止まった直後は CPU が HALT 中のことが多く、そのときの `arcl_step` は HALT の
  1 サイクルになります（`arcl_registers` の `halted` で分かります）。
- **マクロ**（12.7）：`arcl_input_macro` の各ステップは `{"tool": "arcl_key", "args": {...}}` で単体 tool と同じ引数です。
  先に全ステップを検査し（だめなら何も実行せず `steps_completed: 0`）、実行中は失敗したステップで止まって
  `steps_completed`・`failed_step`・`error` を返します（巻き戻しはしません）。応答は `steps_completed`・`frames_used`（合計）・
  `results`（各ステップの応答）。上限は 256 ステップ・36000 フレーム。
- **音**（12.8）：`arcl_audio_record {frames, path?}` は openMSX の録音（`record -audioonly`）で混合出力を録りながら
  `frames` だけ進め、`peak` `rms` `silent` `first_sound_sample` `rate` `samples` を返します。openMSX のミキサーは
  512 サンプル単位で出すので、`samples` は 512 の倍数です（44.1 kHz で最大約 12 ms 短い）。
- **以前の形**：`arcl_save_state {name}`、`arcl_joypad {buttons, port 1|2}`、`arcl_mouse {port "A"|"B"}`、
  `arcl_write_mem {data_hex}`、`arcl_breakpoint {bp_id}`、`max_frames`、マクロの平らな引数と `op` も当面受け付けます
  （応答は v0.6 の形です）。

**再現できる範囲**（仕様 4.8）：同じステートを `arcl_load_state` し、同じフレームに同じ入力を与えて
`arcl_run` / `tap` / `arcl_type` / `arcl_input_macro` で進めると、同じフレーム列になります（入力は openMSX の
記録されるコマンドとして与えるため、リプレイ・巻き戻しにも載ります）。再現しないもの：`arcl_resume` で連続実行中に
与えた入力の着弾時刻、ホストのキーボード・マウス・ジョイスティック、ホストの時計を使うデバイス。

未実装：`arcl_snapshot`、L3、`arcl_rewind`/`arcl_speed`、`arcl_link`（12.12、契約のみ）、`msx_*` 固有 tool。

注意：C-BIOS は起動直後の数秒間に打たれたキーを取りこぼすことがあります（`type` を使った openMSX 単体でも同じ）。
起動後しばらく `arcl_run` してから入力してください。1 フレームだけの `tap` も取りこぼすことがあります。

## 実装した V9968 の機能

リセット直後は互換モード（R#21 V58=1）で V9958 と同じに振る舞い、
ポート #9C の bit7=0 で LockExtReg を解除して R#21 の V58 を 0 にすると拡張モードになります。

| 分類 | 内容 | データブック |
|---|---|---|
| I/O | Port#4 (#9C)：割り込み要因の読み出し (CI/LI/FI)、1 を書いた要因のクリア、LockExtReg | 2.7, 10.5 |
| レジスタ | R#20 (S16 CEIE FIL EPAL SP3 ILNS SVNS HS)、R#21 (V58、bit7-1 固定値)、ロック中は書き込み無視 | 3.1 |
| レジスタ | 互換モードでのテーブルアドレス A17 のマスク、V58=1 書き込み時の A17 クリア、R#25 SPS は拡張モードかつロック解除中のみ書き込み可、R#17 は Port#3 から書けない、R#22/24/31/59-63 は未実装 | 3 |
| ステータス | S#1 の ID（互換 00010 / 拡張 00011）、S#2 bit3/2 = 1、S#10-15 = FFh、S#0 は F=1 の間 5S を 0 で返す | 4 |
| VRAM | 4MB（256KB (18 bit) × 16 バンク。R#28 = CPU、R#29 = 背景（bit3-0）とスプライト（bit7-4）、R#30 = コマンドの転送元（bit3-0、LFMM のフォントも）と転送先（bit7-4）。書き込み専用、ロック中と V58=1 では書き込み無視、V58=1 を書くと全バンク 0、書いた時点から反映。アドレスの折り返しはバンク内）、R#14 の A17、アドレスの折り返し（14/17/18 bit）、CPU アクセスは取りこぼさない（実機は WAIT）、G6/G7 のインターリーブ（A17 は対象外） | 2.2, 11 |
| パレット | 256 エントリ × RGB 各 5 bit、EPAL=1 の 3 バイト書き込み形式と 8 bit オートインクリメント、EPAL=0 の 3→5 bit 展開 | 7 |
| 画面 | Graphic7 + EPAL（1 バイト = パレット番号、R#7 もパレット番号）、R#2 の A17 によるページ 2/3 表示、FIL（フラットインターレース）、Text1/Multicolor の M3 ドントケア | 5, 7.4 |
| スプライト | S16（モード 1/2 でも 1 ラインに 16 枚）、SVNS（R#23 の影響を受けない）、SPS（表示優先順位の巡回）、EPAL 時のモード 2 パレットセット、SCREEN8（EPAL=0）はモード 1/2/3 とも固定 16 色（モード 3 の半透明は有効） | 6.2, 6.4.4, 6.7, 7.4 |
| スプライト | **モード 3**：64 枚・1 ライン 16 枚、1 ドット 4bit のパターンシート (PX/PY/PTS)、サイズ SZ、任意倍率 (MGX/MGY、RTL と同じ逆数テーブル方式)、SVNS=0 の Y は 10 bit 符号付き（-256〜255 を 256 ラインの周回上に表示、bit9≠bit8 は非表示）、左右/上下反転、半透明 (25/50/75%)、パレットセット、衝突判定、G6/G7 での VRAM フラット配置 | 6.5, 6.6 |
| コマンド | 座標レジスタ拡張 (SX 12bit / SY 13bit / DY・NY 11bit / NX 11bit)、拡張モードの 256KB 座標系 | 3.5, 8.1 |
| コマンド | **LRMM**（回転・拡大縮小転送、R#47-50 回転ベクトル、R#51-58 参照ウィンドウ、XHR）、**LFMC**、**LFMM**（R#32-34 フォントアドレス、R#12 背景色、SCREEN7/8 のフォントは CPU と同じインターリーブで読む、DIY=1 で Y=0 を越えた文字は残りの行のフォントを読み飛ばす、終了時は DY・NY が開始値で DX が次の文字位置）。互換モードでは STOP 扱い | 8.14-8.17 |
| コマンド | FG4（どの画面モードでも Graphic4 形式で描画。SCREEN0〜4 では R#25 CMD=1 のときだけ動く）、予約論理演算 = IMP/TIMP、T 系の透明判定はソースのバイト全体 | 8.1 |
| 割り込み | コマンド終了割り込み (CEIE)、ILNS（R#19 を絶対ライン番号として扱う） | 10 |
| その他 | コマンド実行速度（通常モード・HS、表示中・ブランキング中を RTL で実測した値）、セーブステート対応（VRAM は使ったバンクだけ保存、VRAM 4MB 対応前のステートも読める）、Tcl のデバッガブル `physical VRAM` は 4MB（バンク n は n×256KB から）、`VRAM` は R#28 のバンクの CPU から見た内容 | 3.1, 11.6 |
| デバッガ (ImGui) | VDP レジスタ（R#20/R#21 の各ビットと説明、拡張モード時の R#2/4/6/10/11/14 の A17、R#28-30 の VRAM バンク、R#33-45 の拡張ビット、R#47-58 の LRMM ベクトル/ウィンドウ、Port#4、VRAM ポインタ 18bit）、パレットエディタ（256 エントリ × RGB 5bit の表示と編集）、ビットマップビューア（背景バンクの 256KB の 8/4 ページ、スプライトモード 3 時の G6/G7 フラット配置、G7+EPAL のパレット表示）、スプライトビューア（スプライトバンクを表示、SCREEN8 の固定色、スプライトモード 3：属性テーブル 64 枚、パターンシート PTS 0-7 をパレットセット指定で表示、選択スプライトのパターン範囲を表示） | |
| Geo3D | 3D コプロセッサ geo3d v2.0（ポート #9D 索引/状態・#9F データ）。即時モード（頂点の回転・平行移動・透視投影）と Phase-2 エンジン（頂点/辺/面/テクスチャ座標ストリーム、クリッピング、背面カリング、陰影、画家のアルゴリズム、LINE による面塗り（SCREEN8 では RTL と同じく、塗りつぶしの 1 行を 1 行の HMMV として HMMV の速さで描く）、LRMM によるテクスチャ、v2.0 の 1023 要素・拡張モード・VFIRST/EFIRST/FFIRST）。エンジンの処理時間も RTL のクロック単位で再現（各コマンドが用意できる時刻、1 エントリの保持レジスタ、1 クロック 1 レジスタの書き込み、CE 立ち下がり待ち、R_DRAIN で RUN busy 解除） | 9 |
| System Controller | I/O #40-#4F（拡張 I/O、ID #80）。デバイス選択 #01、Config ROM 読み書き機能 #01、8MB SPI フラッシュ（永続化）の読み出し・書き込み・64KB 消去・チップ消去・ステータス（BUSY）・ページ書き込み/読み出し（256 バイトバッファ、境界超過エラー #4E）、能力識別 #4F=#A1。コマンド実行中は応答しない動作とフラッシュの書き込み/消去時間も再現 | doc/spec/system_controller.md |

### データブックと RTL が異なる箇所の扱い

- **Graphic7 (EPAL=0) のスプライト色**：データブックは 2026-11-14 に訂正され、RTL と同じく
  モード 1/2/3 とも V9938 と同じ固定 16 色（パレットセットは無視、モード 3 の半透明は有効）になりました。
  これに合わせています。EPAL=1 のときはパレット経由です。
- **FG4 と R#25 CMD**：データブック（3 章の R#45、8 章）は「FG4=1 ならどの画面モードでもコマンドが動く」と
  していますが、RTL（2026-11-14）は SCREEN0〜4 では CMD=0 なら動きません（V9958 と同じ）。**RTL** に合わせています。
- **MGX=0**：データブックの「最大 256 ドット」に従っています（RTL では非表示になります）。
- **モード 3 のパターンがページ境界をまたぐ場合**：データブックの「同じページの先頭に戻る」に従っています。
- **LFMC で NX が 8 の倍数でない場合**：データブックの「残りのビットは捨てて次のラインは新しいバイトから」に従っています。
- パレットの初期値は RTL と同じく、16 色の初期パレットを 256 エントリに繰り返して設定します。

### 未実装・制限

- 2 台目の VDP の画面を本体 VDP の画面と重ねて（スーパーインポーズで）表示することはできません。
  ビデオソースの切り替えで片方ずつ表示します。
- R#18 の表示位置調整、ハードウェアのタイミングの細部は V9958 の実装をそのまま使っています。
- コマンド実行速度は「表示中（VRAM アクセスタイミング B のみ空き）」と「ブランキング中（A・B とも空き）」の
  2 通りの平均値です。CPU の VRAM アクセスやスプライト取り込みとの競合までは再現していません。
  CPU 転送系のコマンド（LMMC/HMMC/LFMC/LMCM）は CPU 側の速度で決まるため即時処理です。

## テスト

```bash
python3 tests/v9968/run_tests.py --samples path/to/V9968_samples
```

openMSX を Tcl スクリプトで動かし、ポート (#98-#9C) を直接操作してレジスタ・VRAM・割り込み・
スクリーンショットを検査します（ディスプレイが無い環境では `xvfb-run` を使います）。
`--samples` を付けるとサンプル ROM 8 本も起動してスクリーンショットを保存します。
openMSX は `openMSX/derived/*/bin/openmsx` のうち最も新しくビルドされたものを使います（`--openmsx` で指定も可）。

| テスト | 内容 |
|---|---|
| `t_basic.tcl` | Port#4・ロック・R#20/21・S#1 ID・R#2 の A17・256KB VRAM のインターリーブ・EPAL パレット・G7 EPAL 表示 |
| `t_cmd.tcl` | 拡張座標（DY>1023）・Port#4 の CI・LFMC（終了時のレジスタ、X 端、互換モードでは無視）・LFMM（上端の読み飛ばし、SCREEN8 のインターリーブ）・FG4（SCREEN1 で CMD=0/1）・G7 での PSET（LINE/LRMM は Geo3D の RTL 照合で検査） |
| `t_fil.tcl` | FIL（フラットインターレース） |
| `t_irq.tcl` | CEIE・ILNS・割り込み要因のクリア |
| `t_geo3d_fill.tcl` | Geo3D の面塗り：SCREEN8 では 1 行が HMMV の速さ、SCREEN12 では LINE の速さ（どちらも RTL の値と比較）、描く画素は同じ |
| `t_vram4m.tcl` | VRAM 4MB：R#28-30 の書き込み条件（互換モード・ロック・V58=1 でのクリア）、CPU のバンクと折り返し、HMMM/HMMV の転送元/転送先バンク、LFMM のフォントバンク、背景バンクの表示、スプライトバンク、セーブステート |
| `t_sprite.tcl` | S16・SVNS・SPS（ロック中の書き込み無視）・S#0 の 5S と F・パレットセット・スプライトモード 3（SVNS=0 の周回の継ぎ目、SCREEN8 の固定色） |
| `t_speed.tcl` | コマンド実行速度を RTL の実測値と比較 |
| `t_wait.tcl` | WAIT（`v9968_wait`）：3.58MHz では変化なし、オフは Z80 本来の時間、28.6MHz/1GHz での OUT/IN の待ち時間、LMMC/HMMC/LFMC を TR を見ない OTIR で送っても欠けず RTL と同じ時間 |
| `t_sysctl.tcl` | System Controller と Config ROM |
| `t_geo3d_imm.tcl` | Geo3D 即時モード（300 ベクトル） |
| `t_vdp2.tcl` | 2 台目 VDP（`C-BIOS_MSX2+` + `HRA_V9968` + `geo3d88`、ポート #88-#8F、ビデオソース） |

テストのマシンは既定で `C-BIOS_MSX2++_V9968` です。1 行目に `# openmsx-args: ...` と書いたテストはその引数で起動します。

OpenGL が使えない環境（GPU の無い CI など）では `--no-gpu` を付けると `renderer none` で動かし、
スクリーンショットを使う検査だけを SKIP として、それ以外はすべて実行します（`tests/arcl/test_arcl.py` も同じ）。
Windows での実行は [Windows でテストする](#windows-でテストする) を見てください。

### コマンド実行速度

V9968 のコマンドエンジンの速度は、hra! 氏の未改変 `vdp_command.v` / `vdp_command_cache.v` を
`vdp_vram_interface.v` と同じアクセスタイミング（16 クロック周期のタイミング A・B）につないだ
ベンチ `tests/v9968/rtl/tb_cmd_speed.v` で 85.9MHz クロック数を実測し、コマンドごとに
1 ドット（バイト）あたりと 1 ラインあたりのコストとして `VDPCmdEngineV9968.cc` に入れています。

```bash
iverilog -g2005 -o tbspeed.vvp tests/v9968/rtl/tb_cmd_speed.v \
    <V9968_Cartridge>/fpga/V9968_Cartridge_TangNano20K/src/v9968/vdp_command.v \
    <V9968_Cartridge>/fpga/V9968_Cartridge_TangNano20K/src/v9968/vdp_command_cache.v
vvp -n tbspeed.vvp +cmd=80 +nx=64 +ny=16 +hs=0 +slots=1 +mode=g4   # LMMV、通常モード、表示中
```

`t_speed.tcl`（`run_tests.py` に含まれます）は openMSX 上の実行時間をこの実測値と比べます
（LMMV/HMMV/LMMM/HMMM、通常・HS、表示中・ブランキング中、誤差 2% 以内）。

### WAIT（VDP が CPU を待たせる）

実機の V9968 Cartridge は、VDP のポート（#98〜#9C、カートリッジとしては #88〜#8C）への Z80 の I/O アクセスを、
VDP が処理し終えるまで毎回 /WAIT で止めます（RTL `msx_slot.v`）。この時間を設定 `v9968_wait` で再現します。

```
set v9968_wait on    ;# 既定。実機と同じく CPU を待たせる
set v9968_wait off   ;# 待たせない（以前の動作。CPU クロックを上げるとそのぶん速く動く）
```

- 3.58MHz の Z80 では VDP のほうが速いため、オンでもオフでも実行時間は同じです（I/O サイクルの中で間に合う）。
  `z80_freq` を上げたときに効きます。
- 待つ長さ（85.9MHz クロック、/IORQ から /WAIT 解除まで）: 書き込み 14、読み出し 9。
  前の VRAM アクセス（#98 の読み書き、読み出しアドレス設定後の先読み）が終わっていなければ、その終わりまで延びます。
  CPU の VRAM アクセスは 8 ライン（4 バイト/ライン）のキャッシュ（`vdp_command_cache.v`）を通り、
  ヒットなら数クロック、ミスなら 16 クロック周期のメモリアクセスタイミングと SDRAM の読み出しを待ちます。
- LMMC/HMMC/LFMC 実行中で TR=0 のときの R#44 書き込み（#99 直接・#9B 間接）は TR=1 まで保留されます
  （`vdp_cpu_interface.v` の color_write_hold）。オンのときはこの 3 コマンドも RTL の速さで動きます
  （1 バイトを受けてから TR=1 に戻るまで、通常モード・表示中・SCREEN5 で HMMC 168、LMMC 約 340、LFMC 約 91 クロック。
  `tb_cmd_speed.v +feed=1` で測った値）。TR を見ずに OTIR で送っても 1 バイトも欠けず、時間は RTL（`tests/v9968/rtl/tb_cpu_xfer.v`、
  Z80 のアクセスを msx_slot から vdp_command まで通したもの）と 4% 以内で一致します。
  オフのときは以前のまま（3 コマンドは 1 バイトを即時に処理し、TR は 1 のまま）。
- モデル（`openMSX/src/video/V9968WaitModel.hh`）は、hra! 氏の未改変 RTL を同じ順序のアクセスで動かすベンチ
  `tests/v9968/rtl/tb_cpu_wait.v` と、1 アクセスごとのクロック数が一致することを確かめています
  （連続 VRAM 書き込み・読み出し、キャッシュ追い出し、アイドル時のフラッシュ、レジスタ・ステータス、表示中/ブランキング中）。

```bash
tests/v9968/rtl/wait_rtl_compare.sh <V9968_Cartridge>   # iverilog と g++ が必要
# CPU 転送コマンド（例: HMMC 通常モード 64x8 を OTIR で）
V=<V9968_Cartridge>/fpga/V9968_Cartridge_TangNano20K/src
iverilog -g2012 -o x.vvp tests/v9968/rtl/tb_cpu_xfer.v $V/msx_slot/msx_slot.v \
    $V/v9968/vdp_cpu_interface.v $V/v9968/vdp_command_cache.v $V/v9968/vdp_vram_interface.v $V/v9968/vdp_command.v
vvp -n x.vvp +cmd=F0 +nx=64 +ny=8 +hs=0 +bytes=255     # XFER <R#46 から CE=0 までのクロック数>
```

再現していないもの: コマンドエンジン自身のキャッシュ使用との競合、1 ラインに 1 回の VRAM リフレッシュ、
表示中の BG/スプライト読み出しの正確なパターン（表示中はタイミング A をすべて表示が使うものとして扱います）。

### ARCL（MCP）

```bash
python3 tests/arcl/test_arcl.py
```

テスト用の MCP クライアント（`tests/arcl/mcp_client.py`）で openMSX を `-mcp` 付きで起動し、仕様 12 章（v0.6）の形と 9 章の受入条件
（`arcl_run` だけでプロンプトまで到達、save → 操作 → load → 同じ操作で画面が一致、連続実行中の撮影、
切り出し + 拡大の寸法、押下状態の読み戻し）と、レイヤの制限、入力、マクロ、コンソール、`arcl_command`、
L2（実行ブレークポイント、メモリ書き込み・I/O 読み出しの watchpoint と発火元の報告、ステップ実行とステップオーバー、
メモリ・レジスタの読み書き、ロード後のブレークポイント）を検査します。
コンソールの検査には小さなテスト用カートリッジ（`tests/arcl/shell.asm`、ビルド済み `shell.rom`）を使います。
`xvfb-run` は stderr を stdout に混ぜて MCP の通信路を壊すため、ディスプレイが無い環境では Xvfb を直接起動します。

### CI（GitHub Actions）

`.github/workflows/ci.yml` が push ごとに 4 つのジョブを実行します。新しい push があると古い実行は取り消します。

| ジョブ | 内容 |
|---|---|
| `linux` | Ubuntu でビルドして `/opt/openMSX` にインストールし、全テスト（Xvfb + Mesa、スクリーンショット検査を含む）、MCP スモークテスト、セーブステート・フラッシュ・ImGui の確認 |
| `mingw` | Linux 上で Windows 版をクロスビルド（MinGW-w64、`make staticbindist`）。サードパーティライブラリはキャッシュ |
| `msvc` | Windows で MSVC ビルド、全テスト（GPU なし／Mesa あり）、OS 間のセーブステート、zip と MSI の作成とインストール確認 |
| `xos` | `linux` のビルドで、`msvc` が Windows で作ったセーブステートを読み込んで同じように動くことを確認 |

### Geo3D と RTL の照合

```bash
sh tests/v9968/geo3d_rtl_compare.sh /tmp/geo3d_work
```

次の 3 点を確認します（iverilog・z80asm・Python の `z80` パッケージが必要、1 時間ほどかかります）。

1. Geo3D のコアが参照モデルのコマンドログとバイト単位で一致する（辺・面・テクスチャ・v2.0 の 4 セット、約 16 万行）
2. 公式 RTL（hra! 氏のリポジトリの `geo3d_engine.v`）も同じログを出す。さらに各コマンドと RUN 終了の
   エンジンクロックが RTL と一定差（-4、数え始めの位置の違い）で一致する（159,636 コマンド・478 RUN）
3. GEO3D テクスチャデモ（実際の Z80 プログラム）の通信を、hra! 氏の未改変 `vdp_command.v` + Geo3D RTL の
   シミュレーションと、この openMSX の両方で実行し、VRAM の 131 フレームがバイト単位で一致する。
   これは Geo3D と V9968 の LINE/LRMM 実装をまとめて実機 RTL と突き合わせる検査です。
   RTL のベンチと同じく HS=1 で実行します。最も長い RUN は RTL 3.1ms に対し openMSX 3.6ms
   （HS=0 では 38.6ms）です。

このほか、Geo3D を使ったゲーム VECTOR RAID（alexmoncks/V9968_Cartridge の
`geo3d/game/release/GEO3D_SHOOTER_98.ROM`）が `-romtype ASCII16` で動作することを確認しています。

## 変更したファイル (openMSX)

| ファイル | 内容 |
|---|---|
| `src/video/VDP.cc/.hh` | V9968 バージョン、Port#4、R#20/R#21、ロック、256 エントリパレット、VRAM ポインタ、ILNS、CEIE、セーブステート、MSX エンジン（T9769）の I/O ウェイトを #98 の VDP だけに適用 |
| `src/video/VDPCmdEngineV9968.cc`（新規） | V9968 用コマンドエンジン（全 16 コマンド、RTL で実測した実行速度） |
| `src/video/VDPCmdEngine.cc/.hh` | V9968 用エンジンへの切り替え、追加レジスタ |
| `src/video/SpriteChecker.cc/.hh` | S16/SVNS/SPS/パレットセット、スプライトモード 3 |
| `src/video/SpriteConverter.hh` | パレットセット、モード 3 の描画（半透明合成） |
| `src/video/SDLRasterizer.cc/.hh`, `BitmapConverter.cc/.hh` | 15bit パレット、G7 EPAL、A17 ページ、FIL、SP3 時のフラット VRAM 表示 |
| `src/video/DisplayMode.hh` | SP3 フラグ（スプライトモード 3 / G6・G7 のフラット配置） |
| `src/video/VDPVRAM.cc/.hh` | 256KB × 16 バンク（各ウィンドウがバンクを持つ）、インターリーブで A17 を保持、セーブステートは使ったバンクだけ保存 |
| `src/video/Renderer.hh` ほか | 15bit パレット更新の通知 |
| `src/imgui/ImGuiVdpRegs.cc/.hh`, `ImGuiPalette.cc/.hh`, `ImGuiBitmapViewer.cc/.hh`, `ImGuiSpriteViewer.cc/.hh` | デバッガの V9968 対応（レジスタ、256 色パレット、256KB VRAM、スプライトモード 3） |
| `src/V9968SystemController.cc/.hh`（新規） | System Controller（I/O #40-#4F）と Config ROM |
| `src/video/Geo3DCore.cc/.hh`（新規、Alex Moncks 氏作・Hesoten 氏がエンジンクロックを追加・MIT） | Geo3D のコア |
| `src/video/Geo3D.cc/.hh`（新規、Alex Moncks 氏作をもとにタイミング部分を書き直し・MIT） | Geo3D の openMSX デバイス |
| `tools/geo3d_replay.cc`, `tools/geo3d_smoke.tcl`, `share/extensions/geo3d.xml`, `geo3d88.xml`（同上） | 照合用ツール、拡張機能定義（他機種に Geo3D を追加する場合 `-ext geo3d`） |
| `src/MSXSwitchedDevice.hh`, `src/MSXDeviceSwitch.cc` | 拡張 I/O で別 ID が選ばれたことをデバイスへ通知 |
| `Contrib/cbios/C-BIOS_MSX2++_V9968.xml`, `C-BIOS_V9968_JP.xml`（新規） | V9968 搭載マシン（System Controller・Geo3D 付き） |
| `share/extensions/HRA_V9968.xml`（新規） | 2 台目の VDP としての V9968 Cartridge（#88-#8C）と System Controller |
| `src/MSXMotherBoard.hh`, `src/imgui/ImGuiUtils.cc/.hh` | デバイス一覧の取得、デバッガの VDP 選択欄 |
| `src/events/ArclMcpServer.cc/.hh`, `ArclJson.cc/.hh`, `ArclStdio.cc/.hh`（新規） | ARCL の MCP サーバ、JSON、MCP の標準入出力（POSIX 版と Windows 版） |
| `src/main.cc` | Windows：パイプやファイルにリダイレクトされた stdout/stderr をコンソールに付け替えない（GUI 版での MCP、`> log.txt`） |
| `build/pe_subsystem.py`（新規） | `openmsx.exe` からコンソール版 `openmsx-mcp.exe` を作る |
| `build/package-windows/*.py`, `openmsx.wxs`, `openmsx1033.wxl` | Windows の配布物：`openmsx-mcp.exe`・V9968 の文書の同梱、Catapult なしの MSI、upstream と別製品の MSI、WiX の失敗で止める |
| `build/msvc/openmsx.vcxproj(.filters)`, `src/meson.build` | 追加したソースファイルの登録 |
| `src/CommandLineParser.cc/.hh`, `src/events/CliConnection.cc/.hh` | `-mcp` 系オプション、接続のコマンド処理を派生クラスで差し替え可能に |
| `src/video/PostProcessor.cc/.hh`, `VideoLayer.hh`, `src/input/Keyboard.hh`, `MSXJoystick.cc/.hh`, `Mouse.hh` | ARCL 用：生フレームの取得、`type` の入力中判定、ジョイスティック・マウスへの入力 |

## ライセンス

openMSX は GPL-2.0 です（`openMSX/doc/GPL.txt`）。V9968 の仕様・RTL は hra! 氏の
V9968_Cartridge リポジトリのものを参照しています。

Geo3D 関連のファイル（`src/video/Geo3D*.cc/.hh`、`tools/geo3d_*`、`share/extensions/geo3d*.xml`）は
Alex Moncks 氏の作品で、MIT ライセンスです（Copyright (c) 2026 Alex Moncks、各ファイル冒頭の
SPDX 表示のとおり）。[alexmoncks/openMSX](https://github.com/alexmoncks/openMSX) の `geo3d-v2.0`
ブランチ（コミット `67811936b`）から取り込みました。`Geo3DCore` はエンジンクロックを加えた
Hesoten 氏の [blueMSX-plus](https://github.com/Hesoten/blueMSX-plus) `experimental/v9968-geo3d-v2.0`
ブランチ（コミット `da1c7bd6b50a`）の版で、こちらも MIT です。MIT は GPL-2.0 と両立します。
