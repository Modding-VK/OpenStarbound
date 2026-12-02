@echo off
set client=client_distribution
if exist %client% rmdir %client% /S /Q

mkdir %client%
mkdir %client%\storage
mkdir %client%\mods
mkdir %client%\logs
mkdir %client%\assets
mkdir %client%\win
echo 211820 > %client%\win\steam_appid.txt

set server=server_distribution
if exist %server% rmdir %server% /S /Q
xcopy %client% %server% /E /I

.\dist\asset_packer.exe -c scripts\packing.config assets\opensb %client%\assets\opensb.pak
call scripts\ci\assert_opensb_lightmap.bat .\dist\asset_unpacker.exe %client%\assets\opensb.pak
if errorlevel 1 exit /b 1

for /f "delims=" %%f in (scripts\ci\windows\files_client.txt) do (
    xcopy "%%f" "%client%\win\" /Y
)

REM Tracy Client: pack worldgen probes into win\ (U1 / TD-05 W-A).
REM Fail hard if a listed probe is missing so tip-final cannot succeed without it.
if "%STAR_DIAGNOSTIC_TRACY%"=="1" (
    if exist scripts\ci\windows\files_client_tracy_probes.txt (
        for /f "delims=" %%f in (scripts\ci\windows\files_client_tracy_probes.txt) do (
            if not exist "%%f" (
                echo ::error::Tracy probe missing for Client pack: %%f
                exit /b 1
            )
            xcopy "%%f" "%client%\win\" /Y
            if errorlevel 1 exit /b 1
        )
    )
)

REM Non-tracy All-DevOnly / Client (A5-N3): pack G1–G3 GL probes when GL compute is ON
REM in windows-release-ci. Hard-fail if G1 (gl_compute) is absent from dist\.
if not "%STAR_DIAGNOSTIC_TRACY%"=="1" (
    if exist scripts\ci\windows\files_client_gl_probes.txt (
        for /f "delims=" %%f in (scripts\ci\windows\files_client_gl_probes.txt) do (
            if not exist "%%f" (
                echo ::error::GL probe missing for non-tracy Client/All-DevOnly pack: %%f
                exit /b 1
            )
            xcopy "%%f" "%client%\win\" /Y
            if errorlevel 1 exit /b 1
        )
    )
)

set "vcpkg_build_dir=build\windows-release"
if "%STAR_DIAGNOSTIC_TRACY%"=="1" set "vcpkg_build_dir=build\windows-tracy"
if exist "%vcpkg_build_dir%\vcpkg_installed\x64-windows-mixed-md-clang\bin\SDL3.pdb" (
    xcopy "%vcpkg_build_dir%\vcpkg_installed\x64-windows-mixed-md-clang\bin\SDL3.pdb" "%client%\win\" /Y
)

.\dist\asset_packer.exe -c scripts\packing.config -s assets\opensb %server%\assets\opensb.pak
call scripts\ci\assert_opensb_lightmap.bat .\dist\asset_unpacker.exe %server%\assets\opensb.pak
if errorlevel 1 exit /b 1

for /f "delims=" %%f in (scripts\ci\windows\files_server.txt) do (
    xcopy "%%f" "%server%\win\" /Y
)

set win=windows
if exist %win% rmdir %win% /S /Q
xcopy %client% %win% /E /I /Y
xcopy %server% %win% /E /I /Y

if /I "%~1"=="--skip-archives" goto :eof

7z -bb3 -mtp=2 -mm=Deflate64 -mx=9 a client.zip -r %client%
7z -bb3 -mtp=2 -mm=Deflate64 -mx=9 a server.zip -r %server%
