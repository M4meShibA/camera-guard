# camera-guard

[![tests](https://github.com/M4meShibA/camera-guard/actions/workflows/tests.yml/badge.svg)](https://github.com/M4meShibA/camera-guard/actions/workflows/tests.yml)

C++で作った、**監視カメラ向けの侵入検知システム**です。カメラの映像から人を検出し、指定したエリアに人がいたら、画像を保存して、Discordに通知します。

「動くデモ」ではなく、**止まらずに動き続けること**を意識して作りました(自動再接続、固まったときの検出と再起動、長時間の連続稼働の測定)。

> **開発中のプロジェクトです。** 学習とポートフォリオが目的で、防犯機器として販売・利用するためのものではありません(「限界」と「ライセンス」を参照)。

![実行中の画面](docs/screenshot.png)

実際の画面です。エリアに2.1秒いた人を、侵入と判定しています。背景は、プライバシーのためにぼかしています。

## できること

- **カメラ入力**:PCのカメラ、または動画ファイル。カメラの映像が切れたら、自動で再接続します。動画ファイルは、元の速さで再生し、最後まで行ったら先頭から繰り返します。
- **スマホもカメラにできます**:iPhoneの映像(Camoを使用)で、人の検出からDiscordへの通知まで確認しました。
- **人の検出**:YOLO11n(OpenCVのDNN機能)で、人だけを検出します。
- **動き検知**:動きがないときは、重いAIの検出を休ませて、CPUを節約します。
- **追跡**:検出した人に番号(ID)を付けて、**人ごとに**エリア内にいる時間を数えます。
- **侵入判定**:同じ人が、エリア内に一定時間いたら、侵入と判定します。顔認識など、個人を特定する機能は、ありません。
- **通知**:侵入した瞬間の画像を保存して、Discordに送ります(連発防止、失敗時の再送つき)。
- **履歴と管理画面**:出来事をSQLiteに記録し、Python(Streamlit)の管理画面で見られます。
- **自動再起動**:見守りスクリプトが、落ちたら起動し直し、固まったことも検出して、強制終了してから起動し直します。
- **長時間稼働の測定**:メモリ・CPU・スレッド数・ハンドル数を記録して、グラフにします。

## 全体の構成

```mermaid
flowchart LR
    CAM["カメラ"] --> CAP["映像取得スレッド<br/>切れたら自動で再接続"]
    CAP --> MAIN["メインループ<br/>表示・判定"]
    MAIN --> MOT["動き検知"]
    MOT -->|"動きあり"| DET["検出スレッド<br/>YOLO11n"]
    DET --> TRK["追跡(ID付与)"]
    TRK --> ZONE["エリア判定<br/>人ごとの滞留時間"]
    ZONE --> EVT{"侵入"}
    EVT --> SNAP["画像を保存"]
    EVT --> NOTI["通知スレッド<br/>Discord・再送"]
    EVT --> DB[("SQLite<br/>履歴")]
    DB --> DASH["管理画面<br/>Streamlit"]
    SUP["見守りスクリプト<br/>PowerShell"] -. "起動・再起動" .-> MAIN
    MAIN -. "生存の合図" .-> SUP
```

C++の本体と、Pythonの管理画面は、**SQLiteと画像ファイルだけでつながっています**(ネットワーク通信は使いません)。片方が止まっても、もう一方は影響を受けません。

## 設計のポイント

- **スレッドを分けています。** 映像取得、AIの検出、通知の送信は、別のスレッドです。AIの検出に約0.5秒かかっても、映像の表示は止まりません。検出スレッドは、**最新の1枚だけ**を処理して、古いフレームは捨てます(遅れが溜まらない)。
- **ロジックを、OpenCVから切り離しています。** 動きの分析、追跡、エリア判定、連発防止などの中心は、OpenCVに依存しない形にして、**単体テストで動作を確かめています**。
- **壊れても、立ち直る作りです。** 映像が切れても自動で再接続し、本体が落ちたら見守りスクリプトが起動し直します。落ちずに固まった場合は、本体が書く「生存の合図」(`data/heartbeat.txt`)が止まったことで気づき、強制終了して起動し直します。
- **秘密情報を、公開しない作りです。** Webhook URLなどは `config/config.json` にだけ書き、`.gitignore` で除外しています。ログにも出しません。
- **記録の失敗で、監視を止めません。** SQLiteへの書き込みに失敗しても、本体は動き続けます。

## 動作環境

Windows 10 / 11(カメラ入力にDirectShow(名前で指定したカメラはMedia Foundation)、見守りにPowerShellを使っています)。GPUは不要です。

必要なもの:Visual Studio 2026(「C++によるデスクトップ開発」)、Git、[vcpkg](https://github.com/microsoft/vcpkg)、Python 3(管理画面・測定ツール用)

## 使い方

### 1. ビルド

```powershell
git clone https://github.com/M4meShibA/camera-guard
cd camera-guard
cmake -B build_cli -S . -DCMAKE_TOOLCHAIN_FILE=C:/vcpkg/scripts/buildsystems/vcpkg.cmake
cmake --build build_cli --config Release
```

最初のcmakeは、OpenCVのビルドで、数十分かかります。**Debugビルドは、AIの検出がとても遅い**(1回10秒以上)ので、必ずReleaseを使ってください。

### 2. モデルの用意

モデルのファイル(`models/yolo11n.onnx`)は、ライセンスの都合で、このリポジトリに含めていません。

```powershell
pip install ultralytics
yolo export model=yolo11n.pt format=onnx imgsz=320   # 速度を優先する場合。精度を優先するなら 640
```

できた `yolo11n.onnx` を `models/` に置きます。`imgsz` を変えたときは、`config.json` の `detector.input_size` も、同じ値にします。

### 3. 設定

```powershell
copy config\config.example.json config\config.json
```

`config.json` を開いて、次を設定します。

- `notify.discord_webhook_url`:Discordの通知先(空のままなら、通知せず、画像の保存だけ行います)。**このURLは秘密情報です。公開しないでください。**
- `zone.points`:検知エリアの頂点。画面の幅・高さを1.0とした座標 `[x, y]`(3点以上)。人の**足元**(枠の下辺の中央)がこの中にあるかで判定します。カメラに近い人は足が画面の下に切れるので、下端は `1.0` まで広げておくと見逃しません。

### 4. 実行

```powershell
# 見守りスクリプトの下で動かす(落ちたら起動し直す)
powershell -ExecutionPolicy Bypass -File scripts\run_guard.ps1

# または、直接
build_cli\Release\camera_guard.exe
```

終了は、映像ウィンドウで `q` か `Esc`(または Ctrl+C)です。

### 5. 管理画面

```powershell
python -m venv .venv
.venv\Scripts\activate
pip install -r dashboard\requirements.txt
streamlit run dashboard/app.py
```

`.streamlit/config.toml` の設定で、**このPCの中だけ**で見られます。侵入時の画像には人が映るので、この設定は変えないでください。別のフォルダから起動するなどして設定が効いていないときは、画面は何も表示せずに止まります。

## 設定ファイル(`config/config.json`)

主な項目です。全体は `config/config.example.json` にあります。

| セクション | 項目 | 既定値 | 意味 |
|---|---|---|---|
| `camera` | `source` | `"0"` | カメラ番号、カメラの名前(`"name:Camo"` のように書く)、または動画ファイルのパス |
| | `reconnect_interval_ms` | 3000 | 映像が切れたとき、再接続を試す間隔 |
| `detector` | `model_path` | `models/yolo11n.onnx` | モデルのファイル |
| | `confidence_threshold` | 0.5 | これ未満の自信の検出は捨てる |
| | `input_size` | 640 | モデルの入力サイズ(書き出し時の `imgsz` と同じ値) |
| `motion` | `enabled` | true | 動き検知を使う(false なら、常にAIの検出を動かす) |
| | `pixel_threshold` | 25 | 明るさがこれ以上変わった画素を「変化」とみなす(小さいほど敏感) |
| | `min_changed_ratio` | 0.005 | 変化した画素が、画面のこの割合以上なら「動き」(小さいほど敏感) |
| | `hold_seconds` | 5.0 | 動き・人がなくなってから、この秒数は検出を続ける |
| `tracking` | `enabled` | true | 人ごとに追跡する(false なら、「エリア内に誰かいる」時間で判定) |
| | `iou_threshold` | 0.2 | 同じ人とみなす、枠の重なり具合の下限 |
| | `max_age_seconds` | 1.5 | この秒数、見えない人は追跡をやめる |
| `zone` | `points` | 長方形 | 検知エリアの頂点(画面の幅・高さを1.0とした座標) |
| | `dwell_seconds` | 2.0 | 同じ人がこの秒数いたら、侵入と判定 |
| | `release_seconds` | 1.5 | 見えなくなってからこの秒数で、「出た」とみなす |
| `notify` | `discord_webhook_url` | 空 | 通知先(秘密情報) |
| | `cooldown_seconds` | 60 | 前回の通知から、この秒数は次の通知を送らない |
| | `snapshot_dir` | `snapshots` | 侵入時の画像の保存先 |
| | `snapshot_keep_days` | 30 | 撮影からこの日数より古い画像を、自動で消す(0なら消さない) |
| `storage` | `db_path` | `data/camera_guard.db` | 履歴(SQLite)の保存先 |
| `display` | `show_window` | true | false にすると、映像ウィンドウなしで動く(常時稼働向け) |
| `watchdog` | `heartbeat_path` | `data/heartbeat.txt` | 生存の合図を書くファイル |

## 常時稼働

`scripts/run_guard.ps1` が、本体を見守ります。

| 状況 | 動き |
|---|---|
| 正常に終了(終了コード0) | 見守りも終わる |
| 起動に失敗(終了コード10。設定やモデルの問題) | 再起動しても直らないので、見守りも終わる |
| クラッシュ、強制終了など | 5秒待って起動し直す。続けて落ちるときは、待ち時間を2倍ずつ増やす(最大120秒) |
| 落ちずに固まった | 生存の合図が60秒止まったら、強制終了して起動し直す(起動した直後は、約30秒たっても最初の合図がないとき) |
| 映像取得が固まった、AIの検出が続けて失敗する | 本体が生存の合図を止めるので、上と同じく起動し直す |

カメラの映像が10秒届かないとき、真っ黒な映像が10秒続いたとき、AIの検出が続けて失敗したときは、Discordにも通知します。真っ黒なときは、カメラの不調のこともあるので、自動でカメラを開き直します(直らなければ5分ごと)。レンズがふさがれたときや、部屋が真っ暗なときも、「見えていない」と通知します。

24時間動かすときは、電源の設定で**スリープを無効**にし、Windows Updateの自動再起動の時間を外してください。ログオン時に自動で始める登録(任意)は、`scripts/install_task.ps1` です。

## 測定結果

測定したPC:12th Gen Intel Core i7-1255U(メモリ: **15.7GB**)、CPUのみ(GPUなし)

### AIの検出1回にかかる時間

| 設定 | 検出1回の時間 |
|---|---|
| Debugビルド / 入力640 | 10,000 ms 以上 |
| Releaseビルド / 入力640 | 約 1,100 ms |
| Releaseビルド / 入力320 | 約 500 ms |

最適化のないDebugビルドは、AIの推論で、極端に遅くなります。Releaseにして、入力サイズを小さくすると、実用の速さに近づきました。

### 長時間稼働(メモリ・CPU・ハンドル数)

| 測定 | 内容 | メモリ | CPU(平均) | ハンドル数 |
|---|---|---|---|---|
| 動き検知なし | 3.4時間の連続稼働(常にAIの検出を動かす) | 約75MBで一定(+0.01 MB/時間) | 約 69 % | 約676で一定 |
| 動き検知あり | **15.1時間**の連続稼働(2026-11-27 21:41〜11-28 12:48。再起動0回、記録の空白なし) | 約46.5MBで一定(-0.04 MB/時間) | **約 2.1 %**(待機中は 1.4〜1.9 %) | 621で一定 |

![15.1時間の連続稼働](docs/resources.png)

**注意して読んでください。**

- 動き検知ありの15.1時間は、**ほとんどが「誰も映らない待機」の時間**です。CPU 約2.1%は、その条件の数字です。AIの検出が動いている場面は、最初の約2.5時間に数回と、終わりの数分だけでした。検出が動き続けるときの様子は、1行目の測定(CPU 約69%、メモリは増えず)で確認しています。
- 検出が動いた直後も、メモリは、約67〜77MBから、約46MBに戻りました。
- **確認中の点:** テストの終わり(侵入と通知があった直後)に、ハンドル数が621から687へ、一時的に上がっていました。通知の送信(通信)による一時的なものと考えていますが、**元に戻ることの確認は、まだ行っていません。**
- 記録・グラフ作成には、`tools/` のスクリプトを使いました(`pip install -r tools\requirements.txt` のあと、`python tools/monitor_resources.py`)。

## テスト

OpenCVなしで動く、簡単なテストがあります。GitHubにプッシュするたびに、GitHub Actionsでも自動で動きます(本体のビルドと、カメラを使う確認は、含みません)。

```powershell
build_cli\Release\zone_tests.exe          # 点が多角形の内側か、滞留時間の判定
build_cli\Release\tracker_tests.exe       # 追跡(ID)、人ごとの滞留時間
build_cli\Release\monitor_tests.exe       # 検出の間隔が長いときの、侵入の判定
build_cli\Release\health_tests.exe        # カメラ・検出の異常に気づく判断
build_cli\Release\motion_tests.exe        # 動き検知、検出を休ませる判断
build_cli\Release\notifier_tests.exe      # 連発防止、通知の再送、安全な停止
build_cli\Release\event_store_tests.exe   # SQLiteへの記録(SQLインジェクションの試しを含む)
build_cli\Release\snapshot_cleaner_tests.exe  # 古い画像の自動削除
build_cli\Release\heartbeat_tests.exe     # 生存の合図
build_cli\Release\camera_source_tests.exe # カメラの指定の読み分け、動画の再生の速さ
python dashboard/test_db.py               # 管理画面のデータ読み取り
python tools/test_plot.py                 # 測定結果の集計・グラフ(先に pip install -r tools\requirements.txt)
```

たとえば `tracker_tests` には、「Aさんが1秒、続けてBさんが1秒、エリアを横切る」場面があります。人ごとに数えない方式は、これを「2秒いた」として侵入と誤判定し、人ごとに数える方式は、侵入と判定しません。

## フォルダ構成

```
camera-guard/
├─ CMakeLists.txt
├─ vcpkg.json
├─ config/config.example.json     設定の例(config.json は、公開しない)
├─ src/
│  ├─ main.cpp
│  ├─ common/       設定・ログ・時刻・生存の合図
│  ├─ capture/      映像取得(自動再接続)
│  ├─ detector/     人の検出、動き検知、検出を休ませる判断
│  ├─ tracker/      追跡(ID付与)
│  ├─ zone/         エリア判定、滞留時間(人ごと)
│  ├─ notifier/     画像の保存、Discord通知、連発防止
│  └─ storage/      イベント履歴(SQLite)
├─ tests/           単体テスト
├─ dashboard/       管理画面(Python / Streamlit)
├─ scripts/         見守りスクリプト(PowerShell)
├─ tools/           長時間稼働の記録・グラフ
└─ docs/            READMEに載せる画像
```

## 限界と、今後の課題

- **カメラは、PCのカメラか動画ファイルだけです。** スマホは、PCのカメラとして見せるアプリを使えばつながります(iPhoneとCamoで、短い時間だけ確認。長時間の稼働は未確認)。ネットワークカメラ(RTSP)には、まだ対応していません。
- **追跡は簡単な方式(枠の重なり)です。** 人が交差したり、重なったりすると、IDが入れ替わることがあります。検出が1秒に2回ほどなので、速く動く人は、別の人として扱われることもあります。
- **動き検知は、カーテンの揺れや照明の変化にも反応します。** 感度は、設定で調整できます。
- **検出の精度は、保証できません。** 入力サイズを小さくしているので、遠くの人は検出しにくくなります。見逃しや誤報があります。防犯を保証するものではありません。
- Windows専用です。管理画面には、認証がありません(自分のPCの中だけで使う前提です)。
- 今後:RTSP対応、検出エンジンの高速化(ONNX Runtime、OpenVINO)、単体テストのGoogleTestへの移行。

## プライバシーについて

人が映る映像と画像を扱います。

- 顔認識など、個人を特定する機能はありません。
- 侵入時の画像(`snapshots/`)と、履歴(`data/`)は、**公開しません**(`.gitignore` で除外)。
- 侵入時の画像は、30日たつと自動で消えます(`notify.snapshot_keep_days` で変更できます)。消すのは、本体の起動時と、そのあと1日ごとです。本体を動かしていない間は、消えません。履歴の記録は残ります。
- 通知を使うと、**人が映った画像が、Discordのサーバーに送られます。** 自分だけが見られるチャンネルを使ってください。
- 他人が映る場所には、カメラを向けないでください。人が映る映像を、業務などで使うときは、法律や、掲示などの手続きを、専門家に確認してください。

## AIの利用について

このプロジェクトの**コードの大部分は、AIアシスタント(Claude)が書いたものを、もとにしています。**
要件の決定(何を作るか、顔認識はしない、通知の方法など)、環境構築とデバッグ、実機での動作確認、測定、公開前の確認は、私が行いました。コードの内容は、完成後に、1ファイルずつ読み解いて、自分の言葉で説明できるように、学習を進めています。

## ライセンス

- 検出モデルの YOLO11(Ultralytics)は **AGPL-3.0** です。このリポジトリには、モデルのファイルを含めていません。個人の学習・ポートフォリオとして使っています。**商品として配布・販売する場合は、商用ライセンスの契約か、別のモデルへの差し替えが必要です。** 検出部分は `IDetector` という共通の形にしてあり、差し替えられる作りです。
- このリポジトリの自分のコード: **MITライセンス**です(`LICENSE` を参照)。ただし、検出モデルの YOLO11 や、依存ライブラリには、それぞれのライセンスが適用されます。
- 依存ライブラリ(OpenCV、spdlog、nlohmann/json、libcurl、SQLite、Streamlitなど)は、それぞれのライセンスに従います。
