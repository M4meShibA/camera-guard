<#
camera_guard.exe を見守って、落ちたら自動で起動し直す(見守りスクリプト)。

使い方(プロジェクトの一番上のフォルダで):
    powershell -ExecutionPolicy Bypass -File scripts\run_guard.ps1

終了コードで、次のように動く:
    0   : 正常に終了した(q / Esc / Ctrl+C)。見守りも終わる
    1   : 起動に失敗した(設定ファイルやモデルの問題)。再起動しても直らないので、見守りも終わる
    その他: クラッシュなど。待ってから、起動し直す(続けて落ちるときは、待ち時間を2倍ずつ増やす。最大120秒)

固まったとき(落ちずに、動かなくなったとき)も検出する:
    本体は、設定の watchdog.heartbeat_path(既定: data\heartbeat.txt)に「生きています」の合図を書き続ける。
    その更新が StaleSeconds 秒止まったら、固まったと判断して、強制終了し、起動し直す。
#>
param(
    [string]$Exe = "build_cli\Release\camera_guard.exe",
    [string]$Config = "config\config.json",
    [string]$Heartbeat = "",   # 合図のファイル。空なら、設定ファイルの watchdog.heartbeat_path を使う
    [int]$StaleSeconds = 60,   # 合図がこの秒数、止まったら「固まった」とみなす
    [int]$GraceSeconds = 30    # 起動してから、この秒数は、合図がなくても待つ(モデルの読み込み時間)
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
Set-Location $root

New-Item -ItemType Directory -Force -Path (Join-Path $root "logs") | Out-Null
$logFile = Join-Path $root "logs\supervisor.log"

function Write-Log([string]$message) {
    $line = "[{0}] {1}" -f (Get-Date -Format "yyyy-MM-dd HH:mm:ss"), $message
    Write-Host $line
    Add-Content -Path $logFile -Value $line -Encoding UTF8
}

# 本体が合図を書く場所を返す(本体と同じ設定ファイルを読む)
function Get-HeartbeatPath {
    $path = $Heartbeat
    if (-not $path) {
        try {
            $json = Get-Content -Path ([IO.Path]::Combine($root, $Config)) -Raw -Encoding UTF8 | ConvertFrom-Json
            $path = [string]$json.watchdog.heartbeat_path
        } catch { }   # 設定ファイルの問題は、本体が起動に失敗して知らせる
    }
    if (-not $path) { $path = "data\heartbeat.txt" }   # 本体の既定値と同じ
    return [IO.Path]::Combine($root, $path)            # 絶対パスなら、そのまま使う
}

$exePath = Join-Path $root $Exe
if (-not (Test-Path $exePath)) {
    Write-Log "実行ファイルが見つかりません: $exePath"
    exit 1
}

$wait = 5          # 落ちたあと、次の起動まで待つ秒数
$maxWait = 120

Write-Log "見守りを始めます(止めるには、camera_guardの画面で q を押すか、Ctrl+C)"

while ($true) {
    $started = Get-Date
    Write-Log "camera_guard を起動します"
    $heartbeatPath = Get-HeartbeatPath   # 本体は起動のたびに設定を読むので、ここでも読み直す
    $quotedConfig = '"' + $Config + '"'
    $proc = Start-Process -FilePath $exePath -ArgumentList $quotedConfig -WorkingDirectory $root -PassThru -NoNewWindow
    $null = $proc.Handle   # 終了コードを、あとで読めるようにする(PowerShellの決まり)

    # 動いている間、5秒ごとに、合図が止まっていないかを見る
    $hung = $false
    while (-not $proc.HasExited) {
        Start-Sleep -Seconds 5
        if ($proc.HasExited) { break }
        $sinceStart = ((Get-Date) - $started).TotalSeconds
        if ($sinceStart -gt $GraceSeconds) {
            $alive = $false
            if (Test-Path $heartbeatPath) {
                $lastBeat = (Get-Item $heartbeatPath).LastWriteTime
                # 今回の起動より新しく、かつ、StaleSeconds 以内に更新されていれば、生きている
                $alive = ($lastBeat -gt $started) -and (((Get-Date) - $lastBeat).TotalSeconds -lt $StaleSeconds)
            }
            if (-not $alive) {
                $hung = $true
                Write-Log "合図が $StaleSeconds 秒以上止まっています。固まったと判断して、強制終了します"
                try { $proc.Kill() } catch { }
                break
            }
        }
    }
    $proc.WaitForExit()
    $code = $proc.ExitCode
    $ranSeconds = ((Get-Date) - $started).TotalSeconds

    if (-not $hung) {
        if ($code -eq 0) {
            Write-Log "正常に終了しました。見守りを終わります"
            break
        }
        if ($code -eq 10) {
            Write-Log "起動に失敗しました(設定ファイル・モデル・ログを確認してください)。再起動しても直らないので、見守りを終わります"
            exit 1
        }
    }

    Write-Log "予期しない停止です(終了コード: $code, 動いた時間: $([int]$ranSeconds)秒)。$wait 秒後に起動し直します"
    Start-Sleep -Seconds $wait
    if ($ranSeconds -gt 60) { $wait = 5 } else { $wait = [Math]::Min($wait * 2, $maxWait) }
}
