@echo off
rem ---------------------------------------------------------------------------
rem Shared environment for the build scripts.
rem Edit the two paths below if your ESP-IDF lives somewhere else.
rem ---------------------------------------------------------------------------
set "REPO_ROOT=%~dp0.."
pushd "%REPO_ROOT%" >nul
set "REPO_ROOT=%CD%"
popd >nul

set "IDF_PATH_DEFAULT=D:\Espressif\frameworks\esp-idf-v5.3.5"
if not defined IDF_PATH set "IDF_PATH=%IDF_PATH_DEFAULT%"
if not defined IDF_PYTHON_ENV_PATH set "IDF_PYTHON_ENV_PATH=D:\Espressif\python_env\idf5.3_py3.11_env"

set "TARGET=esp32-s3-devkit"
set "IDF_EXPORT=%IDF_PATH%\export.bat"

if not exist "%IDF_EXPORT%" (
    echo [ERROR] ESP-IDF not found at %IDF_PATH%
    echo         Set IDF_PATH to your esp-idf-v5.3.x folder.
    exit /b 1
)
