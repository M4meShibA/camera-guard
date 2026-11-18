# camera-guard

監視カメラ向けの侵入検知システム(C++)。開発中。

## 今の状態(第1週)

- [x] フォルダ構成・CMake
- [x] 設定ファイル(config.json)の読み込みと確認
- [x] ログ出力(画面+ファイル)
- [x] 映像取得・自動再接続(第2週。カメラ番号・動画ファイル。RTSPは今後)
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
