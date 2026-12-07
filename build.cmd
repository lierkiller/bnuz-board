@echo off
rem PoggetBoard 一键编译脚本
rem 本机只装了 VS 2026 BuildTools，平台工具集为 v145（不是模板里的 v143）。
rem 用法: build.cmd [Debug|Release]   默认 Release

setlocal
set CONFIG=%1
if "%CONFIG%"=="" set CONFIG=Release

set MSBUILD="C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\MSBuild\Current\Bin\amd64\MSBuild.exe"
if not exist %MSBUILD% (
    echo [x] 找不到 MSBuild: %MSBUILD%
    echo     请修改本脚本里的 MSBUILD 路径，或从 "Developer Command Prompt" 里手动跑 msbuild。
    exit /b 1
)

%MSBUILD% "%~dp0PoggetBoard.sln" /p:Configuration=%CONFIG% /p:Platform=x64 /v:minimal /nologo
if errorlevel 1 (
    echo.
    echo [x] 编译失败
    exit /b 1
)
echo.
echo [v] 编译成功 -^> %~dp0x64\%CONFIG%\BNUZ公告待办.exe

rem --- fix the mandatory integrity label of the produced exe -----------------
rem Files that live inside the DSH workspace (F:\MyWorld\WorkArea) INHERIT the
rem "Low mandatory level" label, so every exe built here runs as a Low-integrity
rem process. A Low process cannot write to %APPDATA% (ACCESS_DENIED 5), which makes
rem PoggetBoard silently lose settings/todos/read-state, and makes Edge refuse the
rem URL handoff ("existing instance is running with elevated permissions").
rem Relabeling the exe to Medium puts it back on equal footing. See README #19.
icacls "%~dp0x64\%CONFIG%\BNUZ公告待办.exe" /setintegritylevel Medium >nul
if errorlevel 1 echo [!] icacls relabel failed - the exe will run at Low integrity, see README #19
endlocal
