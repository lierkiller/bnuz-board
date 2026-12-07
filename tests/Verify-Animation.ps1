param([ValidateSet('Auto','Top')][string]$Edge='Auto',[switch]$RequireSmooth)
$ErrorActionPreference='Stop'
$probe=Join-Path $PSScriptRoot 'Inspect-Board.ps1'
$dir=Join-Path $PSScriptRoot 'animation-data'
New-Item -ItemType Directory -Path $dir -Force | Out-Null
Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
public static class AnimationTestPlacement {
 [StructLayout(LayoutKind.Sequential)] public struct Point {public int X,Y;}
 [DllImport("user32.dll")] public static extern bool GetCursorPos(out Point p);
 [DllImport("user32.dll")] public static extern int GetSystemMetrics(int n);
 public static int X(){Point p;GetCursorPos(out p);return p.X<=440?GetSystemMetrics(0)-440:0;}
}
'@
$windowX=if($Edge -eq 'Top'){500}else{[AnimationTestPlacement]::X()}
$windowY=if($Edge -eq 'Top'){0}else{150}
$dimension=if($Edge -eq 'Top'){'H'}else{'W'}
$maximum=if($Edge -eq 'Top'){620}else{440}
$tag=if($Edge -eq 'Top'){'-top'}else{''}
$settings=[IO.File]::ReadAllText((Join-Path $PSScriptRoot 'ui-settings.vina')).Replace('windowX : 500',"windowX : $windowX").Replace('windowY : 150',"windowY : $windowY")
[IO.File]::WriteAllText((Join-Path $dir 'Board.vina'),$settings,[Text.UTF8Encoding]::new($false))
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'ui-fixture.vina') -Destination (Join-Path $dir 'Data.vina')
$info=[Diagnostics.ProcessStartInfo]::new((Join-Path $PSScriptRoot '..\x64\Upgrade\BNUZ公告待办.exe'))
$info.UseShellExecute=$false
$info.Environment['POGGET_BOARD_DATA_DIR']=$dir;$info.Environment['POGGET_BOARD_OFFLINE']='1'
$p=[Diagnostics.Process]::Start($info)
try {
    [Threading.Thread]::Sleep(1800)
    $initial=(& $probe -Mode BoardInfo -ProcessId $p.Id)|ConvertFrom-Json
    if($initial.$dimension -ne 8){throw '初始收起未完成'}
    $p.Refresh();$beforeMemory=$p.WorkingSet64
    $trace=& $probe -Mode TraceMotion -ProcessId $p.Id
    [IO.File]::WriteAllText((Join-Path $PSScriptRoot "animation$tag-frames.csv"),$trace,[Text.UTF8Encoding]::new($false))
    $rows=$trace|ConvertFrom-Csv
    $opening=@($rows|Where-Object {[int]$_.Ms -lt 400})
    $openFrames=@($opening|ForEach-Object {[int]$_.$dimension}|Sort-Object -Unique)
    $closing=@($rows|Where-Object {[int]$_.Ms -gt 650})
    $closeFrames=@($closing|ForEach-Object {[int]$_.$dimension}|Sort-Object -Unique)
    if($openFrames.Count -lt 5 -or $closeFrames.Count -lt 5){throw "动画缺少连续中间帧：展开$($openFrames.Count)，收起$($closeFrames.Count)"}
    if($RequireSmooth -and $openFrames.Count -lt 16){throw "高刷新率屏幕展开采样不足：仅 $($openFrames.Count) 个不同位置，需要至少 16 个"}
    if([int]$rows[-1].$dimension -ne 8){throw '动画结束未回到细条'}
    foreach($row in $rows){
        $edgeCorrect=if($Edge -eq 'Top'){[int]$row.Y -eq 0}elseif($windowX -eq 0){[int]$row.X -eq 0}else{[int]$row.X+[int]$row.W -eq $windowX+440}
        if(-not $edgeCorrect -or [int]$row.$dimension -lt 8 -or [int]$row.$dimension -gt $maximum){throw '动画视口溢出'}
    }
    $reverse=& $probe -Mode TraceReverse -ProcessId $p.Id
    [IO.File]::WriteAllText((Join-Path $PSScriptRoot "animation$tag-reverse.csv"),$reverse,[Text.UTF8Encoding]::new($false))
    $reverseRows=$reverse|ConvertFrom-Csv
    $reversed=@($reverseRows|Where-Object {$_.Reversed -eq '1'})
    if(-not $reversed.Count){throw '未覆盖收起中反向展开'}
    $at=[int]$reversed[0].Ms
    if(-not @($reversed|Where-Object {[int]$_.Ms -le $at+300 -and [int]$_.$dimension -eq $maximum}).Count){throw '反向展开未完成'}
    & $probe -Mode TraceCapture -ProcessId $p.Id -OutputPath (Join-Path $PSScriptRoot "animation$tag-midpoint.png")
    & $probe -Mode Capture -ProcessId $p.Id -OutputPath (Join-Path $PSScriptRoot "animation$tag-full.png")|Out-Null
    & $probe -Mode HideNative -ProcessId $p.Id
    [Threading.Thread]::Sleep(1200)
    $p.Refresh();$idleStart=$p.TotalProcessorTime.TotalMilliseconds
    [Threading.Thread]::Sleep(1200)
    $p.Refresh();$idleCpuMs=$p.TotalProcessorTime.TotalMilliseconds-$idleStart
    if($idleCpuMs -gt 80){throw "动画结束后空闲 CPU 偏高：1.2 秒内耗用 $idleCpuMs 毫秒"}
    $p.Refresh()
    $timing=@{OpenDistinctFrames=$openFrames.Count;CloseDistinctFrames=$closeFrames.Count;Reversal=$true;FinalExtent=[int]$rows[-1].$dimension;IdleCpuMsPer1200Ms=[math]::Round($idleCpuMs,1);MemoryBeforeMB=[math]::Round($beforeMemory/1MB,1);MemoryAfterMB=[math]::Round($p.WorkingSet64/1MB,1)}
    $timing|ConvertTo-Json|Set-Content -LiteralPath (Join-Path $PSScriptRoot "animation$tag-result.json")
    $timing|ConvertTo-Json
    [Threading.Thread]::Sleep(1300)
    & $probe -Mode CloseDuringAnimation -ProcessId $p.Id
    if(-not $p.WaitForExit(3000)){throw '动画中关闭未退出'}
    $saved=[IO.File]::ReadAllText((Join-Path $dir 'Board.vina'))
    if($saved -notmatch "windowX\s*:\s*$windowX\s*," -or $saved -notmatch "windowY\s*:\s*$windowY\s*,"){throw '动画中关闭保存了中间位置'}
    '真实窗口中间帧／屏幕内裁剪／收起中反向展开验证通过'
    '动画中关闭保存完整展开位置通过'
} finally {
    if(-not $p.HasExited){& $probe -Mode Close -ProcessId $p.Id;[void]$p.WaitForExit(3000)}
}
