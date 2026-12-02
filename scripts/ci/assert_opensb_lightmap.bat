@echo off
REM Post-pack assert: opensb.pak must register shared texture lightMap
REM Usage: assert_opensb_lightmap.bat <asset_unpacker.exe> <opensb.pak>
setlocal EnableExtensions

if "%~2"=="" (
  echo usage: %~nx0 ^<asset_unpacker.exe^> ^<opensb.pak^>
  exit /b 2
)

set "UNPACKER=%~1"
set "PAK=%~2"

if not exist "%UNPACKER%" (
  echo ::error::assert_opensb_lightmap: unpacker missing: %UNPACKER%
  exit /b 1
)
if not exist "%PAK%" (
  echo ::error::assert_opensb_lightmap: pak missing: %PAK%
  exit /b 1
)

set "TMPDIR=%TEMP%\assert_opensb_lightmap_%RANDOM%%RANDOM%"
mkdir "%TMPDIR%\out" 2>nul
"%UNPACKER%" "%PAK%" "%TMPDIR%\out" >nul
if errorlevel 1 (
  echo ::error::assert_opensb_lightmap: unpack failed for %PAK%
  rmdir /S /Q "%TMPDIR%" 2>nul
  exit /b 1
)

set "CFG=%TMPDIR%\out\rendering\opengl.config"
if not exist "%CFG%" (
  echo ::error::assert_opensb_lightmap: %PAK% missing /rendering/opengl.config
  rmdir /S /Q "%TMPDIR%" 2>nul
  exit /b 1
)

REM STRICT: require quoted keys "textures" and "lightMap"
findstr /C:"\"textures\"" "%CFG%" >nul
if errorlevel 1 (
  echo ::error::assert_opensb_lightmap: %PAK% /rendering/opengl.config missing textures block
  rmdir /S /Q "%TMPDIR%" 2>nul
  exit /b 1
)

REM Fallback-stable literal used in opensb config: "lightMap":
findstr /C:"\"lightMap\":" "%CFG%" >nul
if errorlevel 1 (
  echo ::error::assert_opensb_lightmap: %PAK% /rendering/opengl.config missing textures.lightMap key
  rmdir /S /Q "%TMPDIR%" 2>nul
  exit /b 1
)

rmdir /S /Q "%TMPDIR%" 2>nul
echo assert_opensb_lightmap: OK (%PAK%)
exit /b 0
