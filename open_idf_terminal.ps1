# open_idf_terminal.ps1
# 功能：退出 Conda，然后加载原来能正常使用的 ESP-IDF 环境

Write-Host "=== ESP-IDF Project Terminal ===" -ForegroundColor Cyan

# 1. 退出 Conda 环境
if ($env:CONDA_DEFAULT_ENV -or $env:CONDA_PREFIX) {
    Write-Host "Detected Conda environment: $env:CONDA_DEFAULT_ENV" -ForegroundColor Yellow
    Write-Host "Deactivating Conda..." -ForegroundColor Yellow

    if (Get-Command conda -ErrorAction SilentlyContinue) {
        while ($env:CONDA_SHLVL -and [int]$env:CONDA_SHLVL -gt 0) {
            conda deactivate
        }
    }
}

# 2. 加载你原来能编译运行的 ESP-IDF 环境
$IDF_ENV_SCRIPT = "E:\ESP32\idf_env.ps1"

if (-not (Test-Path $IDF_ENV_SCRIPT)) {
    Write-Host "Cannot find ESP-IDF env script: $IDF_ENV_SCRIPT" -ForegroundColor Red
    return
}

Write-Host "Loading ESP-IDF env: $IDF_ENV_SCRIPT" -ForegroundColor Green
. $IDF_ENV_SCRIPT

# 3. 回到当前项目根目录
Set-Location $PSScriptRoot

Write-Host "Current project: $(Get-Location)" -ForegroundColor Green
Write-Host "IDF_PATH: $env:IDF_PATH" -ForegroundColor Green
Write-Host "IDF_TOOLS_PATH: $env:IDF_TOOLS_PATH" -ForegroundColor Green
Write-Host "You can now run: idf.py build" -ForegroundColor Cyan