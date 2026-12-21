@echo off
setlocal
if "%~2"=="" (
  echo Usage: build.cmd ^<OBS Studio 33.0.3 source root^> ^<OBS Qt SDK root^>
  exit /b 2
)
where cl >nul 2>&1 || (
  echo Run this in the VS 2022 x64 Native Tools Command Prompt.
  exit /b 2
)
set "OBS=%~f1"
set "QT=%~f2"
set "OUT=%~dp0build"
if not exist "%OBS%\libobs\obs-module.h" exit /b 2
if not exist "%QT%\lib\Qt6Widgets.lib" exit /b 2
if not exist "%OUT%" mkdir "%OUT%"
pushd "%OUT%" || exit /b
(
  echo #pragma once
  echo #define OBS_RELEASE_CANDIDATE 0
  echo #define OBS_BETA 0
) > obsconfig.h
lib /nologo /def:"%~dp0obs.def" /machine:x64 /out:obs.lib
if errorlevel 1 exit /b %errorlevel%
lib /nologo /def:"%~dp0obs-frontend-api.def" /machine:x64 /out:obs-frontend-api.lib
if errorlevel 1 exit /b %errorlevel%
cl /nologo /std:c++20 /permissive- /Zc:__cplusplus /utf-8 /EHsc /W4 /O2 /MD /DNDEBUG /DQT_NO_DEBUG /I"%OUT%" /I"%OBS%\libobs" /I"%OBS%\frontend\api" /I"%QT%\include" /I"%QT%\include\QtCore" /I"%QT%\include\QtGui" /I"%QT%\include\QtWidgets" /LD "%~dp0scene-health.cpp" /link /MACHINE:X64 /out:collection-health.dll obs.lib obs-frontend-api.lib "%QT%\lib\Qt6Core.lib" "%QT%\lib\Qt6Gui.lib" "%QT%\lib\Qt6Widgets.lib" pdh.lib
set "RESULT=%errorlevel%"
popd
exit /b %RESULT%
