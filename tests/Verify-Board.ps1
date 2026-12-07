param([string]$Binary=(Join-Path $PSScriptRoot '..\x64\Upgrade\BNUZ公告待办.exe'))
$ErrorActionPreference='Stop'
$root=$PSScriptRoot
function Invoke-IsolatedCheck([string]$exe,[string]$arguments,[string]$name) {
    $info=[Diagnostics.ProcessStartInfo]::new($exe,$arguments)
    $info.UseShellExecute=$false;$info.CreateNoWindow=$true
    $info.RedirectStandardOutput=$true;$info.RedirectStandardError=$true
    $info.Environment['POGGET_BOARD_DATA_DIR']=Join-Path $root $name
    $info.Environment['POGGET_BOARD_OFFLINE']='1'
    $process=[Diagnostics.Process]::Start($info)
    $outputTask=$process.StandardOutput.ReadToEndAsync()
    $errorTask=$process.StandardError.ReadToEndAsync()
    if(-not $process.WaitForExit(30000)){ $process.Kill();throw "$name 超时" }
    $out=$outputTask.Result;$err=$errorTask.Result
    [IO.File]::WriteAllText((Join-Path $root ($name+'.txt')),$out+$err,[Text.UTF8Encoding]::new($false))
    if($process.ExitCode -ne 0){throw "$name 失败：$out $err"}
    if($out -match 'DBG|\[x\]|FAIL:'){throw "$name 含有错误：$out"}
    Write-Host "$name 通过，退出码 $($process.ExitCode)"
    return $out
}
$model=Invoke-IsolatedCheck (Join-Path $root 'bin\ScheduleTests.exe') '' 'regression-model'
if($model -notmatch '0 failures'){throw '日期回归结果不完整'}
$store=Invoke-IsolatedCheck $Binary '--selftest-store' 'regression-store'
if($store -notmatch '全部通过'){throw '存储回归结果不完整'}
$parse=Invoke-IsolatedCheck $Binary '--selftest' 'regression-parse'
if($parse -notmatch '本地样例解析：20 条'){throw '离线解析未完成'}
'日期／贴边／存储兼容／现有离线回归全部通过'
