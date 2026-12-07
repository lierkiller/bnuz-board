$ErrorActionPreference='Stop'
$probe=Join-Path $PSScriptRoot 'Inspect-Board.ps1'
$binary=Join-Path $PSScriptRoot '..\x64\Upgrade\BNUZ公告待办.exe'
$info=[Diagnostics.ProcessStartInfo]::new($binary);$info.UseShellExecute=$false
$info.Environment['POGGET_BOARD_DATA_DIR']=Join-Path $PSScriptRoot 'ui-data'
$info.Environment['POGGET_BOARD_OFFLINE']='1'
$p=[Diagnostics.Process]::Start($info)
$p.Id | Set-Content -LiteralPath (Join-Path $PSScriptRoot 'ui-process.txt')
[Threading.Thread]::Sleep(600)
try {
    Write-Host '步骤：呼出窗口'; & $probe -Mode Raise -ProcessId $p.Id
    Write-Host '步骤：点击任务日期'; & $probe -Mode Click -ProcessId $p.Id -X 375 -Y 265
    [Threading.Thread]::Sleep(200)
    Write-Host '步骤：确认弹窗'; $state=(& $probe -Mode Info -ProcessId $p.Id)|ConvertFrom-Json
    if(-not $state.Dialog){throw '日期编辑器未打开'}
    Write-Host '步骤：父窗口重绘'; & $probe -Mode Repaint -ProcessId $p.Id
    Write-Host '步骤：选择日期'; & $probe -Mode Date -ProcessId $p.Id -Text '2026-11-05'
    Write-Host '步骤：选择时刻'; & $probe -Mode Time -ProcessId $p.Id -X 13 -Y 45
    Write-Host '步骤：确定保存'; & $probe -Mode Command -ProcessId $p.Id -Command 1
    [Threading.Thread]::Sleep(350)
    if($p.HasExited){throw ('日期弹窗返回后进程退出，退出码 '+$p.ExitCode)}
    $data=[IO.File]::ReadAllText((Join-Path $PSScriptRoot 'ui-data\Data.vina'))
    if($data -notmatch '(?s)Todo_second\{[^}]*dueDate\s*:\s*"2026-11-05"[^}]*dueMinute\s*:\s*825'){throw '改期保存断言失败'}
    '日期弹窗重绘／返回／改期保存通过'
} catch {
    if($p.HasExited){Write-Host ('候选进程退出码：'+$p.ExitCode)}
    throw
}
