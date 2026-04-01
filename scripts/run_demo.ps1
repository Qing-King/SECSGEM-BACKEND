param(
    [string]$Config = "configs/host.yaml",
    [string]$BuildConfig = "Debug"
)

cmake -S . -B build
if ($LASTEXITCODE -ne 0) {
    exit $LASTEXITCODE
}

cmake --build build --config $BuildConfig
if ($LASTEXITCODE -ne 0) {
    exit $LASTEXITCODE
}

& ".\build\$BuildConfig\secsgem_cli.exe" --config $Config
exit $LASTEXITCODE
