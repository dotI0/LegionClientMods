@echo off
setlocal
if not "%~1"=="" if /I not "%~1"=="--all" (
    echo Usage: build.cmd [--all]
    exit /b 1
)
where cl.exe >nul 2>&1
if errorlevel 1 (
    echo Open the x64 Native Tools Command Prompt for Visual Studio first.
    exit /b 1
)
where rc.exe >nul 2>&1
if errorlevel 1 (
    echo The Windows SDK resource compiler rc.exe is required.
    exit /b 1
)
set "SRC=%~dp0"
for %%D in ("%SRC%..") do set "PACKAGE=%%~fD"
set "WORK=%TEMP%\WoWLoginFix-26972-%RANDOM%-%RANDOM%"
mkdir "%WORK%" || exit /b 1
pushd "%SRC%" || exit /b 1
rc.exe /nologo /fo "%WORK%\Launcher.res" Launcher.rc
set "RC_STATUS=%ERRORLEVEL%"
popd
if not "%RC_STATUS%"=="0" exit /b 1
pushd "%WORK%" || exit /b 1
cl.exe /nologo /std:c++17 /W4 /EHsc /O2 /MT "%SRC%Loader.cpp" "%SRC%Cache.cpp" "%SRC%RememberedLogin.cpp" comdlg32.lib user32.lib crypt32.lib credui.lib /link /OUT:LegionClientModsLauncher.exe Launcher.res
if errorlevel 1 goto failed
cl.exe /nologo /std:c++17 /W4 /EHsc /O2 /MT /DWOW_LOGIN_REPAIR /LD "%SRC%WowLoginProbe.cpp" "%SRC%WatcherRepair.cpp" "%SRC%CharacterLimit.cpp" "%SRC%LoginFill.cpp" "%SRC%RememberedLogin.cpp" user32.lib crypt32.lib credui.lib /link /OUT:LegionClientMods.dll
if errorlevel 1 goto failed
copy /Y "LegionClientMods.dll" "%PACKAGE%\LegionClientMods.dll" >nul || goto package_failed
copy /Y "LegionClientModsLauncher.exe" "%PACKAGE%\LegionClientModsLauncher.exe" >nul || goto package_failed
echo Built files in "%PACKAGE%"

popd
exit /b 0

:package_failed
echo Could not copy the built files to "%PACKAGE%".
echo The built files are available in "%WORK%".

:failed
popd
exit /b 1
