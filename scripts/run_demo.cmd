@echo off
setlocal EnableExtensions

set "SCRIPT_DIR=%~dp0"
pushd "%SCRIPT_DIR%.."
if errorlevel 1 exit /b 1

set "CONFIG=configs\host.yaml"
set "BUILD_CONFIG=Debug"
set "POSITIONAL_INDEX=0"

:parse_args
if "%~1"=="" goto run

if /I "%~1"=="-Config" (
    if "%~2"=="" (
        echo Missing value for -Config
        popd
        exit /b 2
    )
    set "CONFIG=%~2"
    shift
    shift
    goto parse_args
)

if /I "%~1"=="-BuildConfig" (
    if "%~2"=="" (
        echo Missing value for -BuildConfig
        popd
        exit /b 2
    )
    set "BUILD_CONFIG=%~2"
    shift
    shift
    goto parse_args
)

if "%POSITIONAL_INDEX%"=="0" (
    set "CONFIG=%~1"
    set "POSITIONAL_INDEX=1"
) else (
    if "%POSITIONAL_INDEX%"=="1" (
        set "BUILD_CONFIG=%~1"
        set "POSITIONAL_INDEX=2"
    ) else (
        echo Unexpected argument: %~1
        popd
        exit /b 2
    )
)

shift
goto parse_args

:run
cmake -S . -B build
if errorlevel 1 goto fail

cmake --build build --config "%BUILD_CONFIG%"
if errorlevel 1 goto fail

".\build\%BUILD_CONFIG%\secsgem_cli.exe" --config "%CONFIG%"
set "EXITCODE=%ERRORLEVEL%"
popd
exit /b %EXITCODE%

:fail
set "EXITCODE=%ERRORLEVEL%"
popd
exit /b %EXITCODE%
