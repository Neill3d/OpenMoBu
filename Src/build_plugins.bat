@echo off
rem Build OpenMoBu plugins for the given MotionBuilder versions.
rem
rem   build_plugins.bat 2026
rem   build_plugins.bat 2025 2026 2027
rem   build_plugins.bat all            - every version of the installer
rem
rem MotionBuilder 2020 uses the 2019 plugins, there is no separate build for it.
rem A failed version doesn't stop the others, see the summary at the end.
rem
rem The SDK is taken from ADSK_MOBU_<version>_64, or from the default
rem "C:\Program Files\Autodesk\MotionBuilder <version>" when the variable is not set or has no SDK.
rem PRODUCT_VERSION.txt is switched for the build and restored at the end.
rem
rem   Build\cmake_<version>        - CMake build tree, one per version
rem   Build\bin\<version>\plugins  - the result, used by Setup_Compiler\OpenMoBu.iss
rem   Build\redist               - Visual C++ runtime setup of this Visual Studio, included into the installer

setlocal EnableExtensions DisableDelayedExpansion

set "SRC=%~dp0"
set "SRC=%SRC:~0,-1%"
for %%I in ("%SRC%\..\Build") do set "BUILD=%%~fI"
set "VERSION_FILE=%SRC%\PRODUCT_VERSION.txt"
set "VERSION_BACKUP=%TEMP%\openmobu_product_version_%RANDOM%.txt"
set "CONFIG=Release"
set "ALL_VERSIONS=2017 2018 2019 2022 2023 2024 2025 2026 2027"
set "RESULT=0"
set "SUMMARY="
set "INTERACTIVE="

where cmake >nul 2>nul
if errorlevel 1 (
    echo ERROR: cmake is not found in PATH
    exit /b 1
)

set "VERSIONS=%*"
if not defined VERSIONS (
    set "INTERACTIVE=1"
    set /p "VERSIONS=MotionBuilder version(s) to build, for example 2026 2027, or all: "
)
if not defined VERSIONS exit /b 1
if /i "%VERSIONS%"=="all" set "VERSIONS=%ALL_VERSIONS%"

copy /y "%VERSION_FILE%" "%VERSION_BACKUP%" >nul
if errorlevel 1 (
    echo ERROR: can't back up %VERSION_FILE%
    exit /b 1
)

for %%V in (%VERSIONS%) do call :build_version %%V

copy /y "%VERSION_BACKUP%" "%VERSION_FILE%" >nul
if errorlevel 1 (
    echo ERROR: can't restore %VERSION_FILE%, the original is in "%VERSION_BACKUP%"
    set "RESULT=1"
) else (
    del "%VERSION_BACKUP%"
)

call :copy_redist

echo.
echo ==== Summary:%SUMMARY%
if defined INTERACTIVE pause
exit /b %RESULT%


:copy_redist
set "REDIST="
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
set "REDIST_LIST=%TEMP%\openmobu_redist_%RANDOM%.txt"
if exist "%VSWHERE%" (
    "%VSWHERE%" -latest -products * -version "[17.0,18.0)" -find VC\Redist\MSVC\v143\vc_redist.x64.exe >"%REDIST_LIST%"
    set /p REDIST=<"%REDIST_LIST%"
    del "%REDIST_LIST%"
)
if not defined REDIST (
    echo ERROR: vc_redist.x64.exe is not found in Visual Studio 2022
    goto :redist_failed
)
if not exist "%BUILD%\redist" mkdir "%BUILD%\redist"
copy /y "%REDIST%" "%BUILD%\redist\vc_redist.x64.exe" >nul
if errorlevel 1 (
    echo ERROR: can't copy "%REDIST%"
    goto :redist_failed
)
exit /b 0

:redist_failed
set "SUMMARY=%SUMMARY% vc_redist-FAILED"
set "RESULT=1"
exit /b 1


:build_version
set "VERSION=%~1"
echo.
echo ==== MotionBuilder %VERSION%

echo(%VERSION%| findstr /r /x "20[0-9][0-9]" >nul
if errorlevel 1 (
    echo ERROR: "%VERSION%" is not a MotionBuilder version
    goto :failed
)

rem ---- find the SDK
set "MOBU="
call set "MOBU=%%ADSK_MOBU_%VERSION%_64%%"
if not defined ADSK_MOBU_%VERSION%_64 set "MOBU="
if defined MOBU if not exist "%MOBU%\OpenRealitySDK\include\fbsdk\fbsdk.h" (
    echo ADSK_MOBU_%VERSION%_64 has no OpenRealitySDK: "%MOBU%"
    set "MOBU="
)
if not defined MOBU set "MOBU=%ProgramFiles%\Autodesk\MotionBuilder %VERSION%"
if not exist "%MOBU%\OpenRealitySDK\include\fbsdk\fbsdk.h" (
    echo ERROR: OpenRealitySDK is not found, set ADSK_MOBU_%VERSION%_64 to the MotionBuilder folder
    goto :failed
)
set "SDK=%MOBU%\OpenRealitySDK"
echo SDK: %SDK%

rem ---- no line end, the text goes into the PRODUCT_VERSION compile definition
<nul >"%VERSION_FILE%" set /p "=%VERSION%"

rem ---- configure and build, files are compiled in parallel with one process limit for all projects
set "TREE=%BUILD%\cmake_%VERSION%"
set "GTEST="
if exist "%BUILD%\_deps\googletest-src\CMakeLists.txt" set "GTEST=-DFETCHCONTENT_SOURCE_DIR_GOOGLETEST=%BUILD:\=/%/_deps/googletest-src"

cmake -S "%SRC%" -B "%TREE%" -G "Visual Studio 17 2022" -A x64 "-DOPENREALITY_ROOT=%SDK:\=/%" -DCOPY_TO_PLUGINS=ON "%GTEST%"
if errorlevel 1 (
    echo ERROR: CMake configuration failed
    goto :failed
)

cmake --build "%TREE%" --config %CONFIG% --parallel -- /v:m /nologo /p:UseMultiToolTask=true /p:EnforceProcessCountAcrossBuilds=true
if errorlevel 1 (
    echo ERROR: build failed
    goto :failed
)

rem ---- copy only after everything is built
xcopy "%TREE%\bin\%VERSION%\plugins" "%BUILD%\bin\%VERSION%\plugins" /e /i /y /q
if errorlevel 1 (
    echo ERROR: can't copy plugins, is MotionBuilder %VERSION% running?
    goto :failed
)

echo Plugins are in %BUILD%\bin\%VERSION%\plugins
set "SUMMARY=%SUMMARY% %VERSION%-OK"
exit /b 0

:failed
set "SUMMARY=%SUMMARY% %VERSION%-FAILED"
set "RESULT=1"
exit /b 1
