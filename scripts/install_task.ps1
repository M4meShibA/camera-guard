<#
ログオンしたときに、見守りスクリプトを自動で始める「タスク」を登録する。
使い方:  powershell -ExecutionPolicy Bypass -File scripts\install_task.ps1
外すとき: powershell -ExecutionPolicy Bypass -File scripts\uninstall_task.ps1
※ 映像ウィンドウを出す場合は、ログオンしている間だけ動く。登録に失敗したら、管理者として実行する。
#>
param([string]$TaskName = "camera-guard")

$root = Split-Path -Parent $PSScriptRoot
$script = Join-Path $root "scripts\run_guard.ps1"

$action = New-ScheduledTaskAction -Execute "powershell.exe" `
    -Argument "-NoProfile -ExecutionPolicy Bypass -File `"$script`"" -WorkingDirectory $root
$trigger = New-ScheduledTaskTrigger -AtLogOn -User $env:USERNAME
$settings = New-ScheduledTaskSettingsSet -AllowStartIfOnBatteries -DontStopIfGoingOnBatteries `
    -StartWhenAvailable -ExecutionTimeLimit ([TimeSpan]::Zero) `
    -RestartCount 3 -RestartInterval (New-TimeSpan -Minutes 1)

Register-ScheduledTask -TaskName $TaskName -Action $action -Trigger $trigger -Settings $settings `
    -Description "camera-guard を、ログオン時に起動する" -Force | Out-Null
Write-Host "タスク '$TaskName' を登録しました。次にログオンしたときから、自動で始まります。"
