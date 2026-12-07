param([switch]$Tests,[switch]$App)
# 构建 + 测试辅助脚本（巧克力 2026-12-07 改版用）
$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent
$msb="C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\MSBuild\Current\Bin\amd64\MSBuild.exe"
$log=Join-Path $PSScriptRoot 'build-restyle.txt'
if($Tests){
  & $msb (Join-Path $PSScriptRoot 'ScheduleTests.vcxproj') /p:Configuration=Release /p:Platform=x64 "/p:OutDir=$PSScriptRoot\bin\\" /v:minimal /nologo /clp:ErrorsOnly *> $log
  if($LASTEXITCODE -ne 0){ Get-Content $log | Select-String 'error C|error LNK|错误' | Select-Object -First 25 | ForEach-Object { $_.Line }; throw 'tests build failed' }
  $dir=Join-Path $PSScriptRoot 'regression-model'
  if(-not (Test-Path $dir)){ New-Item -ItemType Directory $dir | Out-Null }
  $env:POGGET_BOARD_DATA_DIR=$dir
  # 工作区内产物继承 Low 完整性标签，直接运行会 0xC0000142；复制到 TEMP 再跑
  $runner=Join-Path $env:TEMP 'pb-ScheduleTests.exe'
  Copy-Item (Join-Path $PSScriptRoot 'bin\ScheduleTests.exe') $runner -Force
  $out=& $runner 2>&1
  "exit $LASTEXITCODE"
  $out | Where-Object { $_ -match 'FAIL' }
  $out | Select-Object -Last 1
}
if($App){
  # 输出到 x64\Restyle，避开正在运行的 x64\Release 产物
  & $msb (Join-Path $root 'PoggetBoard.vcxproj') /p:Configuration=Release /p:Platform=x64 "/p:OutDir=$root\x64\Restyle\\" "/p:IntDir=$root\x64\RestyleObj\\" /v:minimal /nologo /clp:ErrorsOnly *> $log
  if($LASTEXITCODE -ne 0){ Get-Content $log | Select-String 'error C|error LNK|错误' | Select-Object -First 25 | ForEach-Object { $_.Line }; throw 'app build failed' }
  icacls (Join-Path $root 'x64\Restyle\BNUZ公告待办.exe') /setintegritylevel Medium | Out-Null
  'app build ok'
}
