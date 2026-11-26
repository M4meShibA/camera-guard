<#
登録した「camera-guard」のタスクを外す。
使い方:  powershell -ExecutionPolicy Bypass -File scripts\uninstall_task.ps1
#>
param([string]$TaskName = "camera-guard")

Unregister-ScheduledTask -TaskName $TaskName -Confirm:$false
Write-Host "タスク '$TaskName' を外しました。"
