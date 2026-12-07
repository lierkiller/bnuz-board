param([string]$Mode='Info',[int]$ProcessId=0,[string]$OutputPath='',[int]$X=0,[int]$Y=0,[int]$Command=0,[string]$Text='')
Add-Type -AssemblyName System.Drawing
Add-Type -TypeDefinition @'
using System;
using System.Text;
using System.Runtime.InteropServices;
public static class BoardProbe {
 public delegate bool EnumProc(IntPtr h,IntPtr p);
 [StructLayout(LayoutKind.Sequential)] public struct Rect {public int L,T,R,B;}
 [StructLayout(LayoutKind.Sequential)] public struct SystemTime {public ushort Year,Month,Weekday,Day,Hour,Minute,Second,Milliseconds;}
 [StructLayout(LayoutKind.Sequential)] public struct Point {public int X,Y;}
 [DllImport("user32.dll")] public static extern bool EnumWindows(EnumProc cb,IntPtr p);
 [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h,out uint p);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] public static extern int GetClassName(IntPtr h,StringBuilder s,int n);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] public static extern int GetWindowText(IntPtr h,StringBuilder s,int n);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] public static extern IntPtr FindWindow(string c,string t);
 [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h,out Rect r);
 [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h,IntPtr dc,uint f);
 [DllImport("user32.dll",EntryPoint="SendMessageW")] public static extern IntPtr SendMessage(IntPtr h,uint m,IntPtr w,IntPtr l);
 [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h,uint m,IntPtr w,IntPtr l);
 [DllImport("user32.dll")] public static extern bool SetCursorPos(int x,int y);
 [DllImport("user32.dll")] public static extern bool GetCursorPos(out Point p);
 [DllImport("user32.dll")] public static extern short GetAsyncKeyState(int key);
 [DllImport("user32.dll")] public static extern bool SetWindowPos(IntPtr h,IntPtr after,int x,int y,int w,int ht,uint flags);
 [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
 [DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr h,int mode);
 [DllImport("user32.dll")] public static extern IntPtr GetDlgItem(IntPtr h,int id);
 [DllImport("user32.dll",EntryPoint="SendMessageW")] public static extern IntPtr SendTime(IntPtr h,uint m,IntPtr w,ref SystemTime t);
 [DllImport("kernel32.dll")] public static extern IntPtr OpenProcess(uint access,bool inherit,uint id);
 [DllImport("kernel32.dll")] public static extern IntPtr VirtualAllocEx(IntPtr p,IntPtr addr,UIntPtr size,uint type,uint protect);
 [DllImport("kernel32.dll")] public static extern bool WriteProcessMemory(IntPtr p,IntPtr addr,byte[] data,UIntPtr size,out UIntPtr wrote);
 [DllImport("kernel32.dll")] public static extern bool VirtualFreeEx(IntPtr p,IntPtr addr,UIntPtr size,uint type);
 [DllImport("kernel32.dll")] public static extern bool CloseHandle(IntPtr h);
 public static void SendRemoteTime(IntPtr h,uint message,ref SystemTime time) {
  uint id;GetWindowThreadProcessId(h,out id);IntPtr process=OpenProcess(0x38,false,id);
  if(process==IntPtr.Zero)throw new InvalidOperationException("无法打开候选进程");
  int size=Marshal.SizeOf<SystemTime>();IntPtr local=Marshal.AllocHGlobal(size),remote=IntPtr.Zero;
  try {
   Marshal.StructureToPtr(time,local,false);byte[] bytes=new byte[size];Marshal.Copy(local,bytes,0,size);
   remote=VirtualAllocEx(process,IntPtr.Zero,(UIntPtr)size,0x3000,0x04);UIntPtr wrote;
   if(remote==IntPtr.Zero || !WriteProcessMemory(process,remote,bytes,(UIntPtr)size,out wrote))throw new InvalidOperationException("无法传递测试日期");
   SendMessage(h,message,IntPtr.Zero,remote);
  } finally {if(remote!=IntPtr.Zero)VirtualFreeEx(process,remote,UIntPtr.Zero,0x8000);Marshal.FreeHGlobal(local);CloseHandle(process);}
 }
 [DllImport("user32.dll")] public static extern int GetSystemMetrics(int n);
 [DllImport("user32.dll")] public static extern IntPtr WindowFromPoint(Point p);
 [DllImport("user32.dll",CharSet=CharSet.Unicode)] public static extern IntPtr GetProp(IntPtr h,string name);
 [DllImport("user32.dll")] public static extern void mouse_event(uint flags,uint dx,uint dy,uint data,IntPtr extra);
 public static IntPtr Find(uint pid,string cls) {IntPtr result=IntPtr.Zero;EnumWindows((h,p)=>{uint id;GetWindowThreadProcessId(h,out id);var s=new StringBuilder(256);GetClassName(h,s,256);if(id==pid && s.ToString()==cls){result=h;return false;}return true;},IntPtr.Zero);return result;}
 public static string TraceMotion(IntPtr h,int milliseconds,bool reverse) {return TraceMotion(h,milliseconds,reverse,null);}
 public static string TraceMotion(IntPtr h,int milliseconds,bool reverse,Action<IntPtr> capture) {
  var result=new StringBuilder("Ms,X,Y,W,H,Reversed,CursorX,CursorY,LeftDown\n");
  Rect initial;GetWindowRect(h,out initial);bool vertical=initial.B-initial.T<=8;int maximum=vertical?620:440;
  SendMessage(h,0xff7,IntPtr.Zero,(IntPtr)0x202);
  var watch=System.Diagnostics.Stopwatch.StartNew();bool full=false,reversed=false,captured=false;
  while(watch.ElapsedMilliseconds<milliseconds) {
   Rect r;GetWindowRect(h,out r);int width=r.R-r.L,height=r.B-r.T;
   int extent=vertical?height:width;
   if(extent==maximum)full=true;
   if(reverse && full && extent<maximum-10 && extent>20 && !reversed){SendMessage(h,0xff7,IntPtr.Zero,(IntPtr)0x202);reversed=true;}
   Point pointer;GetCursorPos(out pointer);
   result.Append(watch.ElapsedMilliseconds).Append(',').Append(r.L).Append(',').Append(r.T).Append(',').Append(width).Append(',').Append(height).Append(',').Append(reversed?1:0).Append(',').Append(pointer.X).Append(',').Append(pointer.Y).Append(',').Append((GetAsyncKeyState(1)&0x8000)!=0?1:0).Append('\n');
   if(capture!=null && !captured && watch.ElapsedMilliseconds>=80 && extent>8 && extent<maximum){captured=true;capture(h);}
   // 仅测试采样短暂忙等 1ms，避免后台 PowerShell 的 Sleep 被系统合并为 15.6ms。
   // 产品动画不使用忙等，也不更改进程或系统的计时分辨率。
   long next=watch.ElapsedTicks+System.Diagnostics.Stopwatch.Frequency/1000;
   while(watch.ElapsedTicks<next)System.Threading.Thread.SpinWait(32);
  }
  return result.ToString();
 }
 public static void CloseDuringAnimation(IntPtr h) {
  SendMessage(h,0xff7,IntPtr.Zero,(IntPtr)0x202);
  System.Threading.Thread.Sleep(70);
  SendMessage(h,0x10,IntPtr.Zero,IntPtr.Zero);
 }
}
'@
$board=[BoardProbe]::Find([uint32]$ProcessId,'Pogget.Vina.Board.Class')
for($attempt=0;$board -eq [IntPtr]::Zero -and $attempt -lt 30;$attempt++) {
 [Threading.Thread]::Sleep(100);$board=[BoardProbe]::Find([uint32]$ProcessId,'Pogget.Vina.Board.Class')
}
$dialog=[BoardProbe]::Find([uint32]$ProcessId,'Pogget.Board.SchedulePicker')
$target=$board
if($dialog -ne [IntPtr]::Zero){$target=$dialog}
if($Mode -eq 'BoardInfo'){$target=$board}
if($target -eq [IntPtr]::Zero){throw '找不到测试窗口'}
$rect=[BoardProbe+Rect]::new()
[void][BoardProbe]::GetWindowRect($target,[ref]$rect)
switch($Mode) {
 'Info' { [pscustomobject]@{Handle=$target.ToInt64();Dialog=($dialog -ne [IntPtr]::Zero);X=$rect.L;Y=$rect.T;W=$rect.R-$rect.L;H=$rect.B-$rect.T} | ConvertTo-Json -Compress }
 'BoardInfo' { [pscustomobject]@{Handle=$target.ToInt64();Dialog=($dialog -ne [IntPtr]::Zero);X=$rect.L;Y=$rect.T;W=$rect.R-$rect.L;H=$rect.B-$rect.T} | ConvertTo-Json -Compress }
 'DragInfo' { 'Test.LastDownY','Test.Hotspot','Test.DragBegin','Test.DragContinue','Test.DragEnd' | ForEach-Object {$_+': '+[BoardProbe]::GetProp($board,$_).ToInt64()} }
 'HitTest' { [BoardProbe]::SendMessage($board,0x84,[IntPtr]::Zero,[IntPtr]($Y*65536+$X)).ToInt64() }
 'Capture' {
  $bmp=[Drawing.Bitmap]::new($rect.R-$rect.L,$rect.B-$rect.T)
  $graphics=[Drawing.Graphics]::FromImage($bmp);$dc=$graphics.GetHdc()
  [void][BoardProbe]::PrintWindow($target,$dc,2);$graphics.ReleaseHdc($dc)
  $bmp.Save($OutputPath,[Drawing.Imaging.ImageFormat]::Png);$graphics.Dispose();$bmp.Dispose();$OutputPath
 }
 'CaptureScreen' {
  [void][BoardProbe]::SetForegroundWindow($target);[Threading.Thread]::Sleep(150)
  $bmp=[Drawing.Bitmap]::new($rect.R-$rect.L,$rect.B-$rect.T);$graphics=[Drawing.Graphics]::FromImage($bmp)
  $graphics.CopyFromScreen($rect.L,$rect.T,0,0,$bmp.Size)
  $bmp.Save($OutputPath,[Drawing.Imaging.ImageFormat]::Png);$graphics.Dispose();$bmp.Dispose();$OutputPath
 }
 'Command' { [void][BoardProbe]::PostMessage($target,0x111,[IntPtr]$Command,[IntPtr]::Zero) }
 'Date' {
  $date=[datetime]::ParseExact($Text,'yyyy-MM-dd',[Globalization.CultureInfo]::InvariantCulture)
  $st=[BoardProbe+SystemTime]::new();$st.Year=$date.Year;$st.Month=$date.Month;$st.Day=$date.Day
  [BoardProbe]::SendRemoteTime([BoardProbe]::GetDlgItem($target,100),0x1002,[ref]$st)
 }
 'Time' {
  [void][BoardProbe]::SendMessage([BoardProbe]::GetDlgItem($target,101),0xF1,[IntPtr]::Zero,[IntPtr]::Zero)
  [void][BoardProbe]::SendMessage($target,0x111,[IntPtr]101,[IntPtr]::Zero)
  $st=[BoardProbe+SystemTime]::new();$st.Year=2026;$st.Month=10;$st.Day=30;$st.Hour=$X;$st.Minute=$Y
  [BoardProbe]::SendRemoteTime([BoardProbe]::GetDlgItem($target,103),0x1002,[ref]$st)
 }
 'Type' {
  foreach($ch in $Text.ToCharArray()){[void][BoardProbe]::SendMessage($board,0x102,[IntPtr][int]$ch,[IntPtr]::Zero)}
 }
 'Key' { [void][BoardProbe]::SendMessage($board,0x100,[IntPtr]$Command,[IntPtr]::Zero) }
 'Close' { [void][BoardProbe]::PostMessage($target,0x10,[IntPtr]::Zero,[IntPtr]::Zero) }
 'Cursor' { [void][BoardProbe]::SetCursorPos($X,$Y) }
 'Raise' { [void][BoardProbe]::SendMessage($board,0x8002,[IntPtr]::Zero,[IntPtr]::Zero) }
 'Tray' { [void][BoardProbe]::SendMessage($board,0xff7,[IntPtr]::Zero,[IntPtr]0x202) }
 'TraceMotion' { [BoardProbe]::TraceMotion($board,1600,$false) }
 'TraceReverse' { [BoardProbe]::TraceMotion($board,2300,$true) }
 'CloseDuringAnimation' { [BoardProbe]::CloseDuringAnimation($board) }
 'TraceCapture' {
  $capture=[Action[IntPtr]]{
    param($handle)
    $frame=[BoardProbe+Rect]::new();[void][BoardProbe]::GetWindowRect($handle,[ref]$frame)
    $bmp=[Drawing.Bitmap]::new($frame.R-$frame.L,$frame.B-$frame.T);$graphics=[Drawing.Graphics]::FromImage($bmp);$dc=$graphics.GetHdc()
    [void][BoardProbe]::PrintWindow($handle,$dc,2);$graphics.ReleaseHdc($dc)
    $bmp.Save($OutputPath,[Drawing.Imaging.ImageFormat]::Png);$graphics.Dispose();$bmp.Dispose()
  }
  [BoardProbe]::TraceMotion($board,400,$false,$capture) | Out-Null
 }
 'HideNative' { [void][BoardProbe]::ShowWindow($board,0) }
 'Repaint' { [void][BoardProbe]::SendMessage($board,0xF,[IntPtr]::Zero,[IntPtr]::Zero) }
 'Click' {
  [void][BoardProbe]::PostMessage($board,0x200,[IntPtr]::Zero,[IntPtr]($Y*65536+$X))
  [void][BoardProbe]::PostMessage($board,0x201,[IntPtr]1,[IntPtr]($Y*65536+$X))
  [void][BoardProbe]::PostMessage($board,0x202,[IntPtr]::Zero,[IntPtr]($Y*65536+$X))
 }
 'Drag' {
  [void][BoardProbe]::SendMessage($board,0x8002,[IntPtr]::Zero,[IntPtr]::Zero)
  [Threading.Thread]::Sleep(60)
  [void][BoardProbe]::GetWindowRect($board,[ref]$rect)
  [void][BoardProbe]::SetCursorPos($rect.L+80,$rect.T+20)
  [Threading.Thread]::Sleep(40)
  $point=[BoardProbe+Point]::new();$point.X=$rect.L+80;$point.Y=$rect.T+20
  if([BoardProbe]::WindowFromPoint($point) -ne $board){throw '测试标题栏被其他窗口遮挡，未发送鼠标按键'}
  [BoardProbe]::mouse_event(2,0,0,0,[IntPtr]::Zero)
  try {
   [Threading.Thread]::Sleep(60)
   [void][BoardProbe]::SetCursorPos($X+80,$Y+20)
   [Threading.Thread]::Sleep(80)
  } finally {[BoardProbe]::mouse_event(4,0,0,0,[IntPtr]::Zero)}
  [Threading.Thread]::Sleep(100)
 }
}
