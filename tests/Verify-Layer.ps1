param([string]$Binary=(Join-Path $PSScriptRoot '..\x64\Upgrade\BNUZ公告待办.exe'),[switch]$Pinned,[switch]$CheckFullscreen)
$ErrorActionPreference='Stop'
$dir=Join-Path $PSScriptRoot 'layer-data'
New-Item -ItemType Directory -Path $dir -Force | Out-Null
$settings=[IO.File]::ReadAllText((Join-Path $PSScriptRoot 'ui-settings.vina')).Replace('windowY : 150','windowY : 0')
if($Pinned){$settings=$settings.Replace('desktopLayer : true','desktopLayer : false')}
[IO.File]::WriteAllText((Join-Path $dir 'Board.vina'),$settings,[Text.UTF8Encoding]::new($false))
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'ui-fixture.vina') -Destination (Join-Path $dir 'Data.vina')
$info=[Diagnostics.ProcessStartInfo]::new($Binary)
$info.UseShellExecute=$false
$info.Environment['POGGET_BOARD_DATA_DIR']=$dir
$info.Environment['POGGET_BOARD_OFFLINE']='1'
$p=[Diagnostics.Process]::Start($info)
$cover=$null
try {
    [Threading.Thread]::Sleep(1800)
    $probe=Join-Path $PSScriptRoot 'Inspect-Board.ps1'
    $state=(& $probe -Mode BoardInfo -ProcessId $p.Id)|ConvertFrom-Json
    Add-Type -TypeDefinition @'
using System; using System.Runtime.InteropServices;
public static class LayerRead {
 [StructLayout(LayoutKind.Sequential)] public struct Rect {public int L,T,R,B;}
 [StructLayout(LayoutKind.Sequential)] public struct Point {public int X,Y;}
 [DllImport("user32.dll",EntryPoint="GetWindowLongPtrW")] public static extern IntPtr Style(IntPtr h,int n);
 [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
 [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
 [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h,out Rect r);
 [DllImport("user32.dll")] public static extern bool GetCursorPos(out Point p);
 [DllImport("user32.dll")] public static extern bool GetClipCursor(out Rect r);
 [DllImport("user32.dll")] public static extern bool SetCursorPos(int x,int y);
}
'@
    $handle=[IntPtr]$state.Handle
    function Is-Topmost {return ([LayerRead]::Style($handle,-20).ToInt64() -band 8) -ne 0}
    function Height { $r=[LayerRead+Rect]::new();[void][LayerRead]::GetWindowRect($handle,[ref]$r);return $r.B-$r.T }
    function Pump([int]$milliseconds) {
        $watch=[Diagnostics.Stopwatch]::StartNew()
        while($watch.ElapsedMilliseconds -lt $milliseconds){[Windows.Forms.Application]::DoEvents();[Threading.Thread]::Sleep(20)}
    }
    if((Is-Topmost) -ne [bool]$Pinned){throw '贴边层级与保存设置不符'}
    if($state.H -ne 8){throw '贴边收起尺寸错误'}
    '贴边遵循保存的层级，通过'
    & $probe -Mode Tray -ProcessId $p.Id
    [Threading.Thread]::Sleep(250)
    if(-not (Is-Topmost)){throw '托盘手动唤出失败'}
    [Threading.Thread]::Sleep(2600)
    if((Is-Topmost) -ne [bool]$Pinned){throw '托盘临时置顶没有恢复原设置'}
    '托盘手动唤出及恢复层级，通过'
    if(-not $CheckFullscreen){return}
    Add-Type -AssemblyName System.Windows.Forms
    $previousForeground=[LayerRead]::GetForegroundWindow()
    $previousPointer=[LayerRead+Point]::new();[void][LayerRead]::GetCursorPos([ref]$previousPointer)
    $clip=[LayerRead+Rect]::new();[void][LayerRead]::GetClipCursor([ref]$clip)
    if($clip.R-$clip.L -le 1 -or $clip.B-$clip.T -le 1){throw '当前鼠标被其他程序锁定，不能执行鼠标交互验证'}
    $cover=[Windows.Forms.Form]::new()
    $cover.Text='PoggetBoard 隔离全屏验证'
    $cover.FormBorderStyle=[Windows.Forms.FormBorderStyle]::None
    $cover.StartPosition=[Windows.Forms.FormStartPosition]::Manual
    $cover.Bounds=[Windows.Forms.Screen]::FromHandle($handle).Bounds
    $cover.TopMost=$true
    $cover.Show();$cover.Activate();[void][LayerRead]::SetForegroundWindow($cover.Handle);Pump 200
    if([LayerRead]::GetForegroundWindow() -ne $cover.Handle){throw "测试全屏窗口未获得前台：期望 $($cover.Handle)，实际 $([LayerRead]::GetForegroundWindow())"}
    [void][LayerRead]::SetCursorPos(600,3)
    Pump 1400
    if((Is-Topmost) -or (Height) -ne 8){throw '全屏期间没有降层并收起'}
    & $probe -Mode Tray -ProcessId $p.Id
    & $probe -Mode Click -ProcessId $p.Id -X 100 -Y 3
    Pump 400
    if((Is-Topmost) -or (Height) -ne 8){throw '全屏期间仍可误触展开'}
    if([LayerRead]::GetForegroundWindow() -ne $cover.Handle){throw '全屏窗口失去了前台焦点'}
    '全屏暂停置顶、悬停、点击和托盘唤出，且不抢焦点，通过'
    $cover.Bounds=[Drawing.Rectangle]::new(500,0,440,200)
    Pump 1400
    if((Is-Topmost) -ne [bool]$Pinned){throw '退出全屏没有恢复层级设置'}
    if(-not $Pinned) {
        Pump 400
        if((Height) -ne 8){throw '被普通窗口遮挡时仍然按鼠标坐标展开'}
        '普通窗口遮挡边条时不触发，通过'
    }
    '退出全屏恢复保存的层级，通过'
} finally {
    if($cover) {
        $restore=[LayerRead]::GetForegroundWindow() -eq $cover.Handle
        $cover.Close();$cover.Dispose()
        if($restore){[void][LayerRead]::SetForegroundWindow($previousForeground);[void][LayerRead]::SetCursorPos($previousPointer.X,$previousPointer.Y)}
    }
    if(-not $p.HasExited){& (Join-Path $PSScriptRoot 'Inspect-Board.ps1') -Mode Close -ProcessId $p.Id;[void]$p.WaitForExit(3000)}
}
