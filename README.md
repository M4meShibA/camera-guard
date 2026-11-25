# camera-guard

監視カメラ向けの侵入検知システム(C++)。開発中。

## 今の状態(第1週)

- [x] フォルダ構成・CMake
- [x] 設定ファイル(config.json)の読み込みと確認
- [x] ログ出力(画面+ファイル)
- [x] 映像取得・自動再接続(第2週。カメラ番号・動画ファイル。RTSPは今後)
- [x] 人の検出(YOLO11n、OpenCVのDNN機能)と、枠の表示(第3週)
- [x] 検出と映像表示のスレッド分離(第4週。検出は最新の1枚だけを処理し、古いフレームは捨てる)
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
