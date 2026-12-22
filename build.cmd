@echo off
setlocal EnableExtensions
cd /d "%~dp0"

set "VCVARS="
for /f "usebackq delims=" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath 2^>nul`) do set "VSROOT=%%i"
if defined VSROOT if exist "%VSROOT%\VC\Auxiliary\Build\vcvars64.bat" set "VCVARS=%VSROOT%\VC\Auxiliary\Build\vcvars64.bat"
if not defined VCVARS if exist "%ProgramFiles%\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" set "VCVARS=%ProgramFiles%\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat"
if not defined VCVARS (
  echo Visual Studio C++ build tools not found.
  exit /b 1
)
call "%VCVARS%" >nul
if errorlevel 1 exit /b 1

set "COMMON=/nologo /std:c++20 /EHsc /O2 /MD /utf-8 /W3 /DUNICODE /D_UNICODE /D_CRT_SECURE_NO_WARNINGS /DWIN32_LEAN_AND_MEAN /DNOMINMAX /Ithird_party /Ithird_party\enet\include"
set "LIBS=ws2_32.lib winmm.lib user32.lib gdi32.lib shell32.lib advapi32.lib psapi.lib dwmapi.lib comctl32.lib"
set "ENET_SRC=third_party\enet\src\callbacks.c third_party\enet\src\compress.c third_party\enet\src\host.c third_party\enet\src\list.c third_party\enet\src\packet.c third_party\enet\src\peer.c third_party\enet\src\protocol.c third_party\enet\src\win32.c"
set "CORE_SRC=src\Core\Platform.cpp src\Core\Encoding.cpp src\Core\Logger.cpp src\Core\Config.cpp src\Core\Evaluation.cpp src\Core\Report.cpp src\Metrics\LatencyHistogram.cpp src\Metrics\MetricsCollector.cpp src\Protocol\PacketCodec.cpp src\Authentication\GuestAuth.cpp src\WorldManager\WorldManager.cpp src\LoadTesting\LoadTestManager.cpp src\Monitoring\HealthMonitor.cpp src\Diagnostics\ConsistencyAnalyzer.cpp src\Networking\ENetTransport.cpp src\BotManager\BotManager.cpp src\BotManager\BotManagerEvents.cpp"

if not exist .build\obj\enet mkdir .build\obj\enet
if not exist .build\obj\core mkdir .build\obj\core
if not exist .build\obj\gui mkdir .build\obj\gui
if not exist .build\obj\tests mkdir .build\obj\tests
if not exist bin mkdir bin
if not exist tests\bin mkdir tests\bin

echo [1/5] Compiling ENet...
cl /nologo /O2 /MD /TC /D_CRT_SECURE_NO_WARNINGS /D_ENET_BUILDING_LIB /Ithird_party\enet\include /Fo.build\obj\enet\ /c %ENET_SRC%
if errorlevel 1 exit /b 1

echo [2/5] Compiling MultiBot core...
cl %COMMON% /Fo.build\obj\core\ /c %CORE_SRC%
if errorlevel 1 exit /b 1

echo [3/5] Building MultiBot.exe...
if exist GUI\GuiMain.cpp (
  cl %COMMON% /Fo.build\obj\gui\ /c GUI\GuiMain.cpp GUI\Components\Draw.cpp GUI\Views\Views.cpp GUI\ViewModels\GuiState.cpp
  if errorlevel 1 exit /b 1
  cl /nologo /Fe:bin\MultiBot.exe .build\obj\gui\*.obj .build\obj\core\*.obj .build\obj\enet\*.obj %LIBS% /link /SUBSYSTEM:WINDOWS
  if errorlevel 1 exit /b 1
) else (
  echo GUI not present yet, skipping application link.
)

echo [4/5] Building unit tests...
cl %COMMON% /Fo.build\obj\tests\ /c tests\test_protocol.cpp
if errorlevel 1 exit /b 1
cl /nologo /Fe:tests\bin\test_protocol.exe .build\obj\tests\test_protocol.obj .build\obj\core\*.obj .build\obj\enet\*.obj %LIBS%
if errorlevel 1 exit /b 1

echo [5/5] Building live smoke test...
if exist tests\live_smoke.cpp (
  cl %COMMON% /Fo.build\obj\tests\ /c tests\live_smoke.cpp
  if errorlevel 1 exit /b 1
  cl /nologo /Fe:tests\bin\live_smoke.exe .build\obj\tests\live_smoke.obj .build\obj\core\*.obj .build\obj\enet\*.obj %LIBS%
  if errorlevel 1 exit /b 1
)

echo Build completed.
exit /b 0
