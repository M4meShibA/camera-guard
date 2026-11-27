# camera-guard

監視カメラ向けの侵入検知システム(C++)。開発中。

## 今の状態(第1週)

- [x] フォルダ構成・CMake
- [x] 設定ファイル(config.json)の読み込みと確認
- [x] ログ出力(画面+ファイル)
- [x] 映像取得・自動再接続(第2週。カメラ番号・動画ファイル。RTSPは今後)
- [x] 人の検出(YOLO11n、OpenCVのDNN機能)と、枠の表示(第3週)
- [x] 検出と映像表示のスレッド分離(第4週。検出は最新の1枚だけを処理し、古いフレームは捨てる)
- [x] 検知エリアの判定と、滞留時間による侵入判定(第5週。人の足元がエリア内に一定時間いたら侵入)
- [x] 侵入時のスナップショット保存と、Discord通知(連発防止つき)(第7〜8週)
- [x] イベント履歴(SQLite)と、管理画面(Python / Streamlit)(第9週)
- [x] 自動再起動・固まったときの検出(第10週。見守りスクリプト、ハートビート)
- [x] 動き検知で、動きがないときはAIの検出を休止(CPU節約)(第11週)
- [x] 人ごとの追跡(ID)と、人ごとの滞留時間での侵入判定(第12週)
- [ ] RTSP対応(OpenCVのffmpeg対応が必要)

## ビルド(Windows)

必要なもの: Visual Studio 2026(C++によるデスクトップ開発。CMake付き)、Git、vcpkg
(別にCMakeを入れる場合は、Visual Studio 2026に対応した4.2以上)

```bat
:: vcpkgを入れる(最初の1回だけ)
git clone https://github.com/microsoft/vcpkg C:\vcpkg
C:\vcpkg\bootstrap-vcpkg.bat

:: このフォルダで、「x64 Native Tools Command Prompt for VS 2026」を開いて実行
cmake -B build -S . -DCMAKE_TOOLCHAIN_FILE=C:/vcpkg/scripts/buildsystems/vcpkg.cmake
cmake --build build --config Release
```

最初の cmake は、ライブラリのビルドで数分〜十数分かかります。

## 実行

```bat
copy config\config.example.json config\config.json
chcp 65001
build\Release\camera_guard.exe
```

- プロジェクトの一番上のフォルダで実行してください(設定ファイルの相対パスのため)。
- `chcp 65001` は、コマンドプロンプトの日本語の文字化けを防ぎます。
- `config/config.json` は `.gitignore` で除外してあります。Webhook URLなどの秘密情報はここに書き、GitHubには公開しないでください。公開してよいのは `config.example.json` だけです。

## テスト

外部ライブラリなしの、簡単なテストがあります(エリア判定・滞留時間)。

```bat
cmake --build build_cli --config Release
build_cli\Release\zone_tests.exe
```

`ALL TESTS PASSED` と出れば成功です。通知まわり(連発防止・再送)のテストは `notifier_tests.exe`、履歴の保存(SQLite)のテストは `event_store_tests.exe`、生存の合図のテストは `heartbeat_tests.exe` です。

## 検知エリアの設定(config.json の zone)

| 項目 | 意味 |
|---|---|
| `points` | エリアの頂点。画面の幅・高さを1.0とした座標 `[x, y]`(3点以上) |
| `dwell_seconds` | この秒数、エリア内にいたら侵入と判定 |
| `release_seconds` | 人が見えなくなってから、この秒数たったら「いなくなった」とみなす |

## 通知の設定(Discord)

1. 自分のDiscordサーバーで、通知を受け取りたいチャンネルの設定を開く(連携サービス → ウェブフック → 新しいウェブフック)。
2. 「ウェブフックURLをコピー」を押す。
3. `config/config.json` の `notify.discord_webhook_url` に貼り付ける。

**このURLは秘密情報です。** `config.json` は `.gitignore` で除外してあります。公開・共有しないでください。
もし漏れたら、Discord側でそのウェブフックを削除して、作り直してください。

| 項目 | 意味 |
|---|---|
| `discord_webhook_url` | 空のままなら、通知は送らず、画像の保存だけ行う |
| `cooldown_seconds` | 前回の通知から、この秒数が過ぎるまで、次の通知を送らない |
| `snapshot_dir` | 侵入時の画像の保存先(人が映るので、公開しない) |

## 管理画面(Python / Streamlit)

C++の本体が `data/camera_guard.db`(SQLite)に、起動・侵入・カメラの切断と復帰を記録します。
管理画面は、それを読み取りだけで表示します。本体と管理画面は、**ファイル(SQLite・画像)だけでつながっていて**、片方が止まっても、もう一方は影響を受けません。

```bat
python -m venv .venv
.venv\Scripts\activate
pip install -r dashboard\requirements.txt
streamlit run dashboard/app.py --server.address localhost
```

- **`--server.address localhost` を必ず付けてください。** 付けないと、同じネットワークの他の人からも見られる可能性があります(侵入時の画像には人が映ります)。
- `camera_guard.exe` は、プロジェクトの一番上のフォルダから実行してください(画像のパスが、そこからの相対のため)。
- 管理画面のテスト: `python dashboard/test_db.py`

## 常時稼働(自動再起動)

`scripts/run_guard.ps1`(見守りスクリプト)が、`camera_guard.exe` を起動して、見守ります。

```bat
powershell -ExecutionPolicy Bypass -File scripts\run_guard.ps1
```

| 状況 | 見守りスクリプトの動き |
|---|---|
| `q` / Esc / Ctrl+C で、正常に終了(終了コード0) | 見守りも終わる |
| 設定ファイルやモデルの問題で、起動に失敗(終了コード10) | 再起動しても直らないので、見守りも終わる |
| クラッシュ、強制終了(タスクマネージャーでの終了は1)など | 5秒待って、起動し直す。続けて落ちるときは、待ち時間を2倍ずつ増やす(最大120秒) |
| 落ちずに、固まって動かない | 本体が書く「生きています」の合図(`data/heartbeat.txt`)が60秒止まったら、強制終了して、起動し直す |

見守りの記録は `logs/supervisor.log` に残ります。

### 映像ウィンドウなしで動かす
`config.json` に、次を書くと、映像ウィンドウを出さずに動きます(CPUの節約)。終了は Ctrl+C です。

```json
"display": { "show_window": false }
```

### Windowsの設定(24時間動かすとき)
- 電源の設定で、スリープを「なし」にする。
- Windows Updateの、自動再起動の時間を、監視が不要な時間帯にする(アクティブ時間の設定)。
- 有線LANを使う。ノートPCは、常に電源につなぎ、熱がこもらないようにする。

### ログオン時に、自動で始める(任意)
```bat
powershell -ExecutionPolicy Bypass -File scripts\install_task.ps1
```
外すときは `scripts\uninstall_task.ps1` を実行します。

## 長時間稼働テスト(メモリ・CPUの記録とグラフ)

`camera_guard` を、見守りスクリプトの下で動かしながら、別の画面で記録ツールを動かします。

```bat
:: 画面1: 見守りスクリプトで、camera_guard を動かす
powershell -ExecutionPolicy Bypass -File scripts\run_guard.ps1

:: 画面2: メモリ・CPU・スレッド数・ハンドル数を、1分ごとにCSVへ記録する
pip install -r tools\requirements.txt
python tools\monitor_resources.py
```

- 24〜72時間たったら、画面2で Ctrl+C を押します。`logs/resources.png`(グラフ)と `logs/resources_summary.md`(結果の表)ができます。実行中も、1時間ごとに更新されます。
- 途中で落ちて再起動されても、記録は続きます(グラフに赤い点線で出ます)。
- READMEに載せるときは、`python tools\plot_resources.py logs\resources.csv --out-dir docs` で、`docs/` に出力できます。
- 記録ツールのテスト: `python tools/test_plot.py`

## 測定結果

測定したPC: (CPU・メモリを書く)

| 設定 | 1回の検出にかかった時間(infer) |
|---|---|
| Debugビルド / 入力640 | 10,000 ms 以上 |
| Releaseビルド / 入力640 | 約 1,100 ms |
| Releaseビルド / 入力320 | 約 500 ms |

> 学び: 最適化のないDebugビルドは、AIの推論で、とても遅くなる。Releaseにして、入力サイズを小さくすると、実用の速さに近づく。

長時間稼働テストの結果(24〜72時間): (ここに `logs/resources_summary.md` の表と、グラフを貼る)

## 人ごとの追跡(トラッキング)

検出された人に、番号(ID)を付けて追いかけ、**人ごとに**エリア内にいる時間を数えます。

- 従来の方式は「エリア内に誰かいる」時間を数えていたため、Aさんが1秒、続けてBさんが1秒、エリアを横切ると、「2秒いた」として、**誤って侵入と判定**しました。人ごとの方式では、誰も2秒いなければ、侵入になりません(`tests/tracker_test.cpp` に、この場面のテストがあります)。
- 追跡は、検出された枠の**重なり具合(IoU)**で、前回の人と今回の人を結びつけます(重なりが大きい組み合わせから順に)。
- 画面には、人ごとに `ID3  2.1s` のように、番号とエリア内にいる時間が出ます。
- 通知は、侵入1回ごとに送ります(連発防止あり)。通知と履歴には、エリア内の人数とIDが残ります。

| 項目(`tracking`) | 意味 |
|---|---|
| `enabled` | `false` にすると、追跡せず、「エリア内に誰かいる」時間で判定する(従来の方式) |
| `iou_threshold` | 前回の人と同じ人とみなす、枠の重なり具合の下限(0.0〜1.0) |
| `max_age_seconds` | この秒数、見えない人は、追跡をやめる |

追跡のテスト: `tracker_tests.exe`

**限界:** 枠の重なりだけで追うので、人が交差したり、重なったりすると、番号が入れ替わることがあります。検出が1秒に2回ほどと少ないため、速く動く人は、別の人として扱われることもあります。

## 動き検知(CPUの節約)

AIの検出は重いので、**動きがないときは休ませます**。画面を小さくして、ゆっくり更新する背景と比べる、とても軽い処理で、動きを調べます。

- 動きがあった、または人が見えている間は、AIの検出を動かします。
- 動きと人がなくなってから `hold_seconds` 秒たったら、検出を休止します。
- 画面の下に、検出の状態が `[ON]` / `[IDLE]` で出ます。

| 項目(`motion`) | 意味 |
|---|---|
| `enabled` | `false` にすると、動き検知を使わず、常にAIの検出を動かす |
| `pixel_threshold` | 明るさが、これ以上変わった画素を「変化」とみなす(1〜255)。小さいほど敏感 |
| `min_changed_ratio` | 変化した画素が、画面のこの割合以上なら「動き」(0.0〜1.0)。小さいほど敏感 |
| `hold_seconds` | 動き・人がなくなってから、この秒数は検出を続ける |

動き検知のテスト: `motion_tests.exe`

### 効果の測定(CPU使用率、約3.4時間の連続稼働)

| 設定 | CPU使用率(平均) |
|---|---|
| 動き検知なし(常にAIの検出を動かす) | 約 69 % |
| 動き検知あり | (測定後に記入) |

## 映像入力(config.json の camera.source)

| 書き方 | 意味 |
|---|---|
| `"0"` | PCのカメラ(0番)。2台目以降は `"1"`, `"2"` |
| `"C:/dev/test.mp4"` | 動画ファイル(最後まで再生すると「切断」扱いになり、再接続のテストになる) |
| `"rtsp://..."` | ネットワークカメラ(今後対応) |

- 映像ウィンドウで `q` か `Esc` を押すと終了します。
- 初回のビルドは、OpenCVのビルドで長く(数十分)かかります。

## モデルの用意(人の検出)

モデルのファイル(`models/yolo11n.onnx`)は、公開リポジトリには含めていません。次の方法で作ります。

```bat
pip install ultralytics
yolo export model=yolo11n.pt format=onnx imgsz=640
```

できた `yolo11n.onnx` を `models/` に置いてください。

> ライセンスの注意: YOLO11(Ultralytics)は AGPL-3.0 です。個人の学習・ポートフォリオ用途で使っています。
> 商品として配布する場合は、商用ライセンスの購入か、別のモデルへの差し替えが必要です。
> 検出部分は `IDetector` という共通の形にしてあり、別のモデルに差し替えられる作りです。

## フォルダ構成

```
camera-guard/
├─ CMakeLists.txt
├─ vcpkg.json
├─ config/        設定ファイル
├─ src/
│  ├─ main.cpp
│  ├─ common/     設定・ログ(第1週)
│  ├─ capture/    RTSP取得・再接続(第2週)
│  ├─ detector/   推論(第3〜4週)
│  ├─ tracker/    簡易トラッキング(第6週)
│  ├─ zone/       エリア・滞留判定(第5〜6週)
│  └─ notifier/   通知・スナップショット(第7〜8週)
├─ tests/
└─ dashboard/     Python/Streamlit(第9〜10週)
```
