# Windows 版 計画書・見積もり

対象：本リポジトリの openMSX + V9968 / Geo3D / System Controller / ImGui 対応 / ARCL（MCP, L0〜L2）
作成日：2026-11-03

## 1. 目的と前提

- **Linux 版はそのまま残す**。Windows 版は「同じソースから Windows 向けにもビルドできるようにする」形で作り、
  フォーク（別リポジトリ・別ブランチで別々に保守）にはしない。Linux 版の動作・テストは一切変えないことを条件とする。
- 成果物：Windows 用の実行ファイル一式（zip と MSI インストーラ）、Windows 上で通るテスト、Windows 向けの手順書。
- Windows 版で使えるようにする機能：Linux 版と同じ全機能（V9968、Geo3D、System Controller、2 台目 VDP、
  ImGui デバッガ、ARCL の MCP サーバ）。RTL との照合スクリプト（iverilog 使用）は開発者向けなので、Windows では
  WSL2 上で動かす扱いとし、ネイティブ対応は範囲外とする。

## 2. 方針の比較

| 案 | 内容 | 長所 | 短所 | 判断 |
|---|---|---|---|---|
| A. MSVC ネイティブビルド | 同じソースを Visual Studio 2022 の既存プロジェクト（`openMSX/build/msvc/`）でビルド | upstream openMSX の Windows 公式ビルドと同じ方式。デバッガが使え、配布物の作り方も upstream に揃う | Windows 機（または Windows の CI）が必要 | **採用（リリース用）** |
| B. MinGW-w64 クロスコンパイル | Linux 上で `make OPENMSX_TARGET_OS=mingw-w64` | Linux の CI だけで Windows 版のビルド確認ができる。この開発環境（Linux コンテナ）からも検証できる | 実行確認は Windows か Wine が必要。MSVC とはコンパイラの癖が違う | **採用（CI の早期検出用）** |
| C. WSL2 上で Linux 版を使う | 開発なし | すぐ使える | 「Windows 版」ではない。GUI・音・MCP クライアントとの連携が環境依存 | 当面の代替手段として手順書に記載のみ |

推奨は **A + B**：MSVC で配布物を作り、MinGW クロスビルドを Linux の CI に入れて「Linux 側の変更で Windows ビルドが壊れていないか」を毎回確かめる。

## 3. 現状調査の結果

upstream openMSX はもともと Windows に対応している（MSVC のソリューション、MinGW 用の makefile、
`build/package-windows/` の zip / MSI パッケージ作成）。問題は、**このリポジトリで追加した部分（約 6,900 行、57 ファイル）が
Windows では一度もビルド・実行されていない**こと。

| 箇所 | 状況 | Windows で必要な対応 |
|---|---|---|
| V9968 / Geo3D / System Controller / ImGui の追加コード | MSVC プロジェクト（`openmsx.vcxproj` と `.filters`）へのファイル登録は済み。標準 C++ のみ使用 | MSVC でのコンパイルエラー・警告の解消（GCC 前提の書き方があれば修正）。UTF-8 ソース（`/utf-8`）の確認 |
| ARCL MCP サーバ（`src/events/ArclMcpServer.cc`） | POSIX 依存あり：`dup` / `dup2` / `read` / `write` / `getpid`、stdin の `Poller::poll` | Windows 用の入出力層に分離（下記 4.3） |
| 実行ファイルの種類 | openMSX の Windows 版は GUI サブシステム（`SubSystem=Windows`、`-mwindows`） | MCP は stdin/stdout が必須。GUI サブシステムでも親プロセスがパイプを渡せば使えるが、確実ではないので **コンソールサブシステム版 `openmsx-mcp.exe` を別に作る**のが安全 |
| stdin 読み取りスレッドの終了 | Linux は `poll` で中断できる。Windows の既存 `StdioConnection` は中断できない（終了時に固まる恐れ） | `CancelSynchronousIo` か `PeekNamedPipe` による待ちで中断できるようにする |
| 標準出力の改行 | Windows の CRT は text モードで `\n` を `\r\n` に変換する | MCP 用の出力を `_setmode(_O_BINARY)` にする |
| `arcl_screenshot` の `path` の検証 | `..` と絶対パスを拒否 | Windows ではドライブ指定（`C:foo`）、UNC パス（`\\server\...`）、`\` 区切りも拒否する |
| openMSX のユーザーデータの場所 | Linux：`~/.openMSX`。Windows：`%USERPROFILE%\Documents\openMSX` | テストスクリプトのセーブステートや設定のパス、README の記述を両対応にする |
| テスト（`tests/v9968/run_tests.py`、`tests/arcl/`） | `xvfb-run` / `Xvfb`、`derived/*/bin/openmsx` を前提にしている | 実行ファイルの探し方（`openmsx.exe`、MSVC の出力先）、ディスプレイ不要時の処理を分岐 |
| テスト用カートリッジ `tests/arcl/shell.rom` | ビルド済みをリポジトリに含めている | 対応不要（z80asm は Windows では不要） |
| 配布物 | `build/install.py` は `Contrib/cbios` を machines に入れる | V9968 のマシン定義 2 つ、`HRA_V9968` / `geo3d` / `geo3d88` 拡張が zip・MSI に入ることを確認 |
| RTL 照合（`geo3d_rtl_compare.sh`、`rtl/tb_cmd_speed.v`） | sh・iverilog・z80asm 前提 | 範囲外（WSL2 で実行と記載） |

この開発環境（Linux コンテナ）には MinGW も Wine も入っておらず、Windows 機もつながっていない。
そのため Windows 上での実行確認には、利用者の Windows PC（Claude デスクトップアプリの Remote Control で
接続可能）か、GitHub Actions の Windows ランナーが必要。

## 4. 作業項目

### 4.1 フェーズ 0：環境準備
- Windows 機（または CI）に Visual Studio 2022（C++ ワークロード）、Python 3、Git を用意。
- upstream の手順どおりサードパーティライブラリ（SDL2、GLEW、Tcl、libpng、FreeType、Ogg/Vorbis/Theora など）を取得してビルド。
- Linux 側に MinGW-w64 を入れ、クロスビルドの土台を作る。

### 4.2 フェーズ 1：ビルドを通す
- MSVC（x64 Release / Debug）と MinGW-w64 で、追加コード全体をコンパイル・リンクする。
- MSVC 特有のエラー・警告を修正する（例：char16_t のリテラル配列、`std::ranges` の細部、未使用変数警告、`[[nodiscard]]`）。
- 修正は Linux でも同じコードでビルドが通る形にする（`#ifdef` は最小限）。

### 4.3 フェーズ 2：ARCL（MCP サーバ）の Windows 対応
- 入出力層を `ArclStdio`（POSIX 版 / Windows 版）に分け、サーバ本体から OS 依存を除く。
  - 標準出力の確保と、openMSX 自身の出力の逃がし先（Windows ではログファイル `%TEMP%\openmsx-mcp.log` か stderr）。
  - stdin の読み取りスレッドを中断可能にする。
  - 出力をバイナリモードにする。`getpid` を `_getpid` に置き換える。
- コンソールサブシステム版 `openmsx-mcp.exe` を追加ビルドする（中身は同じ、リンクオプションだけ違う）。
  GUI 版 `openmsx.exe` でも `-mcp` が動くかは調査項目とし、動かなければ README で mcp 版を案内する。
- `path` の検証を Windows のパス表記に対応させる。
- Claude Code / Claude Desktop の MCP 設定例（`.exe` のパス、JSON 内の `\` のエスケープ）を用意する。

### 4.4 フェーズ 3：テストを Windows で動かす
- `run_tests.py`、`test_arcl.py`、`mcp_client.py`：実行ファイルの探し方、Xvfb を使わない分岐、パス区切り、
  セーブステートの場所を両対応にする。
- Tcl テスト（`t_*.tcl`）は openMSX 内で動くので原則そのまま。スクリーンショットのパス（`SHOTDIR`）だけ確認する。

### 4.5 フェーズ 4：Windows 上での機能検証
- V9968 テスト一式（9 本と画像チェック）、ARCL テスト（L0〜L2 の全項目）。
- サンプル ROM 8 本、Geo3D のゲーム（VECTOR RAID）、2 台目 VDP、ImGui デバッガの各ウィンドウの目視確認。
- セーブステートの Linux ⇔ Windows 相互読み込み（openMSX のセーブステート形式は OS 非依存のはずだが確認する）。
- System Controller のフラッシュ（`v9968-configrom.flash`）の保存先と永続化。
- 速度：コマンドエンジン速度テスト（`t_speed.tcl`）と、実時間で遅れないことの確認。

### 4.6 フェーズ 5：配布物
- `build/package-windows/` で zip と MSI を作る。V9968 マシン定義と拡張、ARCL の仕様書（`arcl_common_spec.md`）を同梱。
- バージョン表記（例：`openMSX 22.0 + V9968`）。
- コード署名は範囲外（署名しない場合、SmartScreen の警告が出ることを README に記載）。

### 4.7 フェーズ 6：CI
- GitHub Actions：
  - Linux：既存のビルド + テストを維持（Linux 版を守る門番）。
  - Linux 上の MinGW クロスビルド（ビルドのみ）。
  - Windows（MSVC）：ビルド + テスト。GPU がないので OpenGL はソフトウェア実装（Mesa の llvmpipe）を使う。
- 配布物（zip / MSI）を CI の成果物として保存する。

### 4.8 フェーズ 7：ドキュメント
- README に Windows 節を追加：インストール、実行、MCP クライアント設定、テスト、既知の制限、WSL2 での RTL 照合。

## 5. 見積もり

単位は人日（1 人日 = 8 時間）。C++ と Windows 開発に慣れた開発者 1 名が作業する前提。
楽観 / 標準 / 悲観 の 3 点で見積もる。

| フェーズ | 内容 | 楽観 | 標準 | 悲観 |
|---|---|---:|---:|---:|
| 0 | 環境準備（Windows・MinGW・サードパーティ） | 0.5 | 1.0 | 2.0 |
| 1 | ビルドを通す（MSVC・MinGW） | 1.0 | 2.0 | 4.0 |
| 2 | ARCL の Windows 対応、mcp 版 exe | 2.0 | 3.0 | 5.0 |
| 3 | テストの Windows 対応 | 1.0 | 1.5 | 2.5 |
| 4 | Windows 上での機能検証と不具合修正 | 2.0 | 3.0 | 5.0 |
| 5 | 配布物（zip / MSI） | 0.5 | 1.0 | 2.0 |
| 6 | CI（Linux 維持・MinGW・Windows） | 1.0 | 1.5 | 3.0 |
| 7 | ドキュメント | 0.5 | 0.5 | 1.0 |
| | **小計** | **8.5** | **13.5** | **24.5** |
| | 予備（標準の約 15%） | — | 2.0 | — |
| | **合計** | **8.5** | **15.5** | **24.5** |

- 標準ケースで **約 15 人日（3 週間）**、カレンダー上は 3〜4 週間を見込む。
- 悲観ケースに振れる主な要因は、フェーズ 2（GUI サブシステムでの stdin/stdout）とフェーズ 4（Windows 特有の不具合、
  CI での OpenGL）。
- Claude がこの環境で進める場合、コード修正（フェーズ 1〜3、5〜7）の大半は Linux 上で進められる。ただし
  フェーズ 1・4 の実行確認には Windows 機か Windows CI が必須で、その待ち時間がカレンダー期間を左右する。
  人のレビューと Windows 上での目視確認（ImGui、音、ゲーム）は別途必要。

## 6. Linux 版を壊さないための決まりごと

1. **ソースは 1 本**。Windows 用の分岐は OS 依存の小さなファイル（例：`ArclStdioWin.cc` / `ArclStdioPosix.cc`）に閉じ込め、
   共通コードに `#ifdef _WIN32` を散らさない。
2. **Linux の CI が常に緑**であること。Windows 対応の変更も、マージ前に Linux のビルドと全テストを通す。
3. **ファイル名・ディレクトリ構成を変えない**。Linux 版の手順書・テストのパスはそのまま有効にする。
4. 改行コードは `.gitattributes` で固定する（`*.tcl` `*.py` `*.sh` `*.cc` `*.hh` は LF、`*.cmd` `*.bat` は CRLF）。
5. Linux と Windows の両方で同じテストを使う（OS ごとの別テストを作らない）。

## 7. リスクと対策

| リスク | 影響 | 対策 |
|---|---|---|
| GUI サブシステムの exe で stdin/stdout が使えない、または不安定 | MCP が動かない | コンソールサブシステム版 `openmsx-mcp.exe` を用意（フェーズ 2 に含めた） |
| stdin の読み取りが中断できず終了時に固まる | MCP クライアント終了時に openMSX が残る | `CancelSynchronousIo` などで中断。終了テストを追加 |
| Windows CI に GPU がなく OpenGL が使えない | CI で画面系テストが動かない | Mesa の llvmpipe（ソフトウェア OpenGL）を CI でだけ使う。だめなら画面系テストは手動確認に回す |
| MSVC と GCC の差（標準ライブラリ、警告の厳しさ） | ビルド修正が増える | MinGW の CI で早めに検出。修正は両方で通る書き方に |
| 署名のない exe への SmartScreen・ウイルス対策ソフトの警告 | 利用者の不安 | README に記載。署名が必要なら別途見積もり |
| 文字コード（日本語のパス・ファイル名、コンソール表示の文字化け） | 一部の機能やログが崩れる | 既存の UTF-8 マニフェスト（`ActiveCodePageUTF8.manifest`）を維持し、日本語パスでのテストを追加 |
| セーブステートの OS 間互換 | Linux で保存したものが Windows で読めない | フェーズ 4 で相互読み込みを確認。問題があれば記載のうえ修正 |

## 8. マイルストーンと受入基準

| マイルストーン | 受入基準 |
|---|---|
| M1 ビルド | MSVC（x64）と MinGW で警告なし（または既知の警告のみ）でビルドできる。Linux のビルドとテストは変化なし |
| M2 MCP | Windows で `openmsx-mcp.exe -mcp -mcp-layers all` を Claude Code / Claude Desktop に登録し、`tools/list`・`arcl_run`・`arcl_screenshot` が動く。クライアント終了で openMSX も終了する |
| M3 テスト | Windows で V9968 テスト全件・ARCL テスト全件がパス。サンプル ROM 8 本と VECTOR RAID が動く |
| M4 配布 | zip と MSI から入れた環境で M2・M3 が再現する |
| M5 CI | Linux・MinGW・Windows の 3 ジョブが緑。配布物が CI の成果物として取得できる |

## 9. 範囲外（必要なら別途見積もり）

- コード署名（証明書の取得と署名手順）
- ARM64 版 Windows 対応
- RTL 照合スクリプトの Windows ネイティブ対応（WSL2 で実行する前提）
- ARCL の未実装部分（`arcl_snapshot`、`arcl_audio_record`、L3、rewind/speed、`msx_*` 固有 tool）。
  これらは Linux・Windows 共通の機能追加として別に扱う

## 10. 進捗

### フェーズ 1（ビルドを通す）：完了（2026-11-03）

| ビルド | 結果 |
|---|---|
| MinGW-w64（Linux 上のクロスビルド、`make staticbindist`） | 成功。`openmsx.exe`（PE32+、x86-64、GUI）を生成。V9968 のマシン定義 2 つと `HRA_V9968` / `geo3d` / `geo3d88` 拡張も同梱される |
| MSVC（GitHub Actions、`windows-2022`、x64 Release） | 成功（`.github/workflows/ci.yml`）。実行ファイルは CI の成果物 `openmsx-msvc-x64-release` |

修正したもの：
- `ArclMcpServer.cc`：MSVC にない POSIX の入出力関数（`dup` / `dup2` / `read` / `write` / `getpid`）を Windows では CRT の関数に置き換え（暫定。フェーズ 2 で Windows 用の入出力層にする）。サイズ変換の警告 2 件。
- `ImGuiVdpRegs.cc`：`条件 ? tmpStrCat(...) : TemporaryString(...)` が MSVC ではコンパイルエラー（`TemporaryString` はムーブ不可）。それぞれ直接 return する形に変更。
- `Geo3DCore.cc`：変数の隠蔽（GCC の `-Wshadow`）と未初期化の誤検知（MSVC の C4701）。動作は変わらないことを参照モデルのログ 4 セットで確認。
- 本プロジェクトで追加・変更したコードに残る警告：なし（upstream 由来の警告はそのまま）。

CI について：
- 新しい push で古い実行を取り消す（Actions の時間の節約）。
- サードパーティライブラリは、ビルド直後にキャッシュへ保存する（openMSX のビルドが失敗しても作り直さない）。

この開発環境（Linux コンテナ）での MinGW ビルドの注意：
- ネットワークの制限で一部のダウンロード元（libsdl.org、xiph.org、zlib.net、pkg-config.freedesktop.org）に接続できない。GitHub のリリースや Ubuntu のアーカイブから同じファイルを取得し、openMSX が持つ SHA-256 と一致することを確かめて使った。
- libtheora 1.2.0 だけはどこからも取得できなかったため、このローカルの確認ビルドでは Laserdisc を外した（`build/configurations.py` を一時的に変更し、コミットはしていない）。MSVC の CI は Laserdisc を含めて全部ビルドしている。
- コンパイラは環境変数で渡す（`CC=x86_64-w64-mingw32-gcc-posix CXX=x86_64-w64-mingw32-g++-posix make staticbindist OPENMSX_TARGET_CPU=x86_64 OPENMSX_TARGET_OS=mingw-w64`）。make の引数で渡すと、ホスト用にビルドすべき pkg-config までクロスコンパイルされて失敗する。

### フェーズ 2（ARCL の Windows 対応）：完了（2026-11-03）

- `src/events/ArclStdio.cc/.hh`：MCP の入出力を OS ごとに分けた。Windows では stdout のハンドルを複製して MCP 専用にし、
  `WriteFile` でバイナリのまま書く。openMSX 自身の出力は stderr へ、stderr が無ければ `%TEMP%\openmsx-mcp.log` へ。
  stdin は `PeekNamedPipe` で待つので終了時に固まらない（パイプ以外の stdin は `CancelSynchronousIo` で中断）。Linux の動作は不変。
- `build/pe_subsystem.py`：`openmsx.exe` から PE ヘッダのサブシステムだけを変えたコンソール版 `openmsx-mcp.exe` を作る
  （MSVC・MinGW のどちらの exe にも使える）。
- `arcl_screenshot` の `path`：OS によらず同じ規則（`/` 区切りの相対パスのみ、`..`・`:`・`\`・Windows のデバイス名・
  末尾が空白や `.` の名前を拒否）。ほかの処理より先に検査する。
- `arcl_status` に `openmsx_log`（openMSX のメッセージの出力先）を追加。README に Windows の MCP 設定例。
- 調査項目だった「GUI 版 `openmsx.exe` で `-mcp` が動くか」：最初は動かなかった（クライアントのパイプが即座に閉じる）。
  原因は upstream の `main.cc` が Windows で起動時に親のコンソールへ接続し、stdout/stderr を `CONOUT$` に付け替えて
  いたこと（パイプが閉じる）。パイプやファイルにリダイレクトされているストリームは付け替えないように修正し（フェーズ 3 で実施）、
  GUI 版でも MCP が動くようになった。`openmsx > log.txt` の出力が失われる問題も同時に直る。

### フェーズ 3（テストの Windows 対応）：完了（2026-11-03）

- `run_tests.py` と `test_arcl.py` に `--no-gpu`（`renderer none` で実行し、スクリーンショットの検査だけ SKIP）。
- `lib.tcl`：`shot`（レンダラが無ければ SKIP）と `after_frame`（レンダラが無いときは次のフレームの先頭まで
  エミュレーション時間で待つ。`after frame` はレンダラが無いと発生しない）。
- 実行ファイルの自動検出（Windows の `openmsx-mcp.exe` / `openmsx.exe`、MinGW の bindist）、Tcl に渡すパスは `/` 区切り、
  セーブステートの後始末は openMSX が返すパス（＋サムネイル）で行う（`~/.openMSX` 決め打ちをやめた）。

Windows（GitHub Actions、MSVC x64 Release、GPU なし）での結果（実行 41573037830）：

| ステップ | 結果 |
|---|---|
| MCP スモークテスト（`openmsx-mcp.exe`） | 15 項目すべて PASS |
| MCP スモークテスト（`openmsx.exe`、GUI） | 15 項目すべて PASS |
| V9968 テスト（`--no-gpu`） | 84 PASS、失敗 0（スクリーンショット 18 件は SKIP） |
| ARCL テスト（`--no-gpu`） | 62 PASS、失敗 0（スクリーンショット 7 件は SKIP） |

Linux では従来どおり全件（スクリーンショット検査を含む）PASS。

### フェーズ 4（Windows 上での機能検証）：完了（2026-11-03）

GPU のない CI でも行える検証と、Mesa（llvmpipe、ソフトウェア OpenGL）を使った画面系の検証に分けて行った。
Mesa は mesa-dist-win 25.1.5 を SHA-256 を固定して取得し、テスト用のコピーにだけ入れる（配布物には入れない）。

| 項目 | 結果 |
|---|---|
| V9968 テスト（Mesa、スクリーンショット検査を含む） | 96 PASS、失敗 0、SKIP 0 |
| ARCL テスト（Mesa、スクリーンショット検査を含む） | 68 PASS、失敗 0、SKIP 0 |
| Linux で作ったセーブステートを Windows で読み込み | 保存時点と 100 フレーム後の状態（CPU・VDP・メモリ・256KB の VRAM）が一致。実行途中のコマンドを含む |
| Windows で作ったセーブステートを Linux で読み込み | 同上、一致 |
| スクリーンショットの OS 間比較（basic_epal、spr_s16on、vdp2_v9968、fil0） | Windows（Mesa）と Linux でピクセル単位まで同一 |
| ImGui デバッガ（V9968 レジスタ、256 色パレット） | Windows でも Linux と同じ内容で表示（`tests/crossos/imgui_shot.py`） |
| System Controller のフラッシュの永続化 | 書いた値が openMSX の再起動後に読める |
| エミュレーション速度（ノースロットル、renderer none） | Windows ランナー：アイドル 166 倍、コマンド実行中 78 倍。Linux コンテナ：114 倍、20 倍（参考値。マシンが違う） |

追加したテスト：`tests/crossos/`（`xos_state.py`、`flash_persist.py`、`speed.py`、`imgui_shot.py`、`log_files.py`）。
この開発環境からは CI の成果物（Azure Blob）をダウンロードできないため、セーブステートとスクリーンショットは
ジョブログに base64 で出力して取り出した（`log_files.py`）。

確認できていないこと：音の出力（CI には音声デバイスがない）、実 GPU での表示（Mesa のソフトウェア描画で代用）。

### フェーズ 5（配布物）：完了（2026-11-03）

- zip（`openmsx-v9968-22.0.<番号>-windows-vc-x64-bin.zip`）と MSI（`…-bin.msi`、`…-bin-msi.zip`）、PDB の zip。
  CI の成果物 `openmsx-v9968-windows-x64-packages`。
- Catapult は含めない（`packagemsi.py` で Catapult なしの MSI を作れるようにした）。
- upstream の openMSX とは別製品（UpgradeCode、インストール先 `C:\Program Files\openMSX V9968`、スタートメニュー）。
- `openmsx-mcp.exe`、`doc\v9968`（README、ARCL 仕様書）、V9968 のマシン定義と拡張を同梱。
- 版数は `22.0.<CI の実行番号>`（MSI の更新で前の版を置き換える）。
- CI で確認：zip を展開してそのまま MCP スモークテスト（2 機種）、MSI を無人インストール → スモークテスト →
  アンインストールしてファイルが残らないこと。WiX が失敗したらビルドを失敗にする（upstream は失敗を無視していた）。

### フェーズ 6（CI）：完了（2026-11-03）

`.github/workflows/ci.yml` に 4 ジョブ：`linux`（ビルド・インストール・全テスト）、`mingw`（Windows 版のクロスビルド）、
`msvc`（Windows のビルド・全テスト・配布物）、`xos`（Windows のセーブステートを Linux で読み込む）。
新しい push で古い実行を取り消し、サードパーティライブラリと ccache をキャッシュする。
最初の実行（41608479180）は 4 ジョブとも成功（所要時間：linux 25 分、mingw 19 分、msvc 40 分、xos 1 分未満）。
mingw ジョブは Laserdisc（libtheora）も含めて全部クロスビルドできる（この開発環境ではネットワークの制限で外していた）。

### フェーズ 7（ドキュメント）：完了（2026-11-03）

README に「Windows 版」の節を設けた：入手（CI の成果物）、インストール（zip / MSI、SmartScreen、upstream との関係と
共有されるユーザーデータの場所）、実行、MCP クライアントへの登録（Claude Code の `claude mcp add`、Claude Desktop の JSON、
`-mcp-root` の推奨、ログの場所）、自分でビルドする手順（MSVC、配布物の作成、Linux 上の MinGW クロスビルド）、
Windows でのテスト（`--no-gpu`、`tests/crossos/`）、既知の制限、WSL2 での RTL 照合。
ARCL とテストの節にあった Windows の記述はこの節にまとめ、「変更したファイル」に Windows 対応のファイルを追加した。
`.gitattributes` で `*.sh` `*.tcl` `*.py` `*.v` `*.asm` を LF に固定し、`tests/crossos/data/` を変換対象外にした
（Windows で `core.autocrlf=true` のまま clone してもテストが同じに動くように。既存ファイルの内容は変わらない）。

これで計画のフェーズ 0〜7 はすべて完了。範囲外（9 章）の項目は手を付けていない。
