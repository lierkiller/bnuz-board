$ErrorActionPreference='Stop'
$probe=Join-Path $PSScriptRoot 'Inspect-Board.ps1'
$testProcessId=[int](Get-Content -LiteralPath (Join-Path $PSScriptRoot 'ui-process.txt'))
$checks=0
function Check([bool]$ok,[string]$message){if(-not $ok){throw $message};$script:checks++;Write-Host "通过：$message"}
function Probe([string]$mode,[int]$x=0,[int]$y=0,[string]$text='', [int]$command=0){& $probe -Mode $mode -ProcessId $testProcessId -X $x -Y $y -Text $text -Command $command;if($mode -in 'Click','Key'){[Threading.Thread]::Sleep(150);& $probe -Mode Repaint -ProcessId $testProcessId}}
function State { Probe 'BoardInfo' | ConvertFrom-Json }
function AwaitState([scriptblock]$condition,[string]$message) {
    $watch=[Diagnostics.Stopwatch]::StartNew();$ok=$false
    while($watch.ElapsedMilliseconds -lt 4000){$s=State;if(& $condition $s){$ok=$true;break};[Threading.Thread]::Sleep(100)}
    Check $ok $message
}
Probe 'Raise'
Probe 'Click' 194 176
Probe 'Click' 360 214
Probe 'Click' 400 214
Probe 'Click' 220 288
Probe 'Click' 100 557
Probe 'Type' -text '月历日期安排验证'
Probe 'Key' -command 13
[Threading.Thread]::Sleep(150)
$data=[IO.File]::ReadAllText((Join-Path $PSScriptRoot 'ui-data\Data.vina'))
Check ($data -match '(?s)text\s*:\s*"月历日期安排验证"[^}]*dueDate\s*:\s*"2026-11-05"') '月历选日新增保存'
Probe 'Click' 34 464
[Threading.Thread]::Sleep(150)
$data=[IO.File]::ReadAllText((Join-Path $PSScriptRoot 'ui-data\Data.vina'))
Check ($data -match '(?s)text\s*:\s*"月历日期安排验证"[^}]*done\s*:\s*true') '月历待办完成保存'
Probe 'Click' 350 176
[Threading.Thread]::Sleep(100)
$settings=[IO.File]::ReadAllText((Join-Path $PSScriptRoot 'ui-data\Board.vina'))
Check ($settings -match 'showCompleted\s*:\s*true') '完成项折叠开关保存'
Probe 'Drag' 0 120
Probe 'Cursor' 1100 700
[Threading.Thread]::Sleep(1100)
AwaitState {param($s) $s.W -eq 8 -and $s.X -eq 0} '左侧收起为屏内细条'
Check ((Probe 'HitTest' 4 250) -eq 1) '收起条点击属于客户区'
Probe 'Click' 4 40
[Threading.Thread]::Sleep(100)
AwaitState {param($s) $s.W -eq 440} '快速点击收起条展开'
Probe 'Cursor' 1100 700
AwaitState {param($s) $s.W -eq 8} '再次收起'
Probe 'Tray'
AwaitState {param($s) $s.W -eq 440} '托盘呼出收起窗口'
Probe 'Drag' 500 0
Probe 'Cursor' 1100 700
[Threading.Thread]::Sleep(1100)
AwaitState {param($s) $s.H -eq 8} '顶部收起'
Probe 'Cursor' 700 4
[Threading.Thread]::Sleep(350)
AwaitState {param($s) $s.H -eq 620} '顶部悬停展开'
Probe 'Click' 110 557
Probe 'Type' -text '输入防收起验证'
Probe 'Cursor' 1100 700
[Threading.Thread]::Sleep(1100)
Check ((State).H -eq 620) '输入期间不收起'
Probe 'Key' -command 27
Probe 'Click' 150 596
[Threading.Thread]::Sleep(150)
Probe 'Cursor' 1100 700
[Threading.Thread]::Sleep(1100)
$state=State
Check ($state.Dialog -and $state.H -eq 620) '日期弹窗期间不收起'
Probe 'Command' -command 2
[Threading.Thread]::Sleep(150)
Probe 'Close'
$p=Get-Process -Id $testProcessId -ErrorAction SilentlyContinue
if($p){[void]$p.WaitForExit(2000)}
$settings=[IO.File]::ReadAllText((Join-Path $PSScriptRoot 'ui-data\Board.vina'))
Check ($settings -match 'windowY\s*:\s*0' -and $settings -match 'windowH\s*:\s*620') '退出保存展开位置和尺寸'
"$checks 项交互回归全部通过"
