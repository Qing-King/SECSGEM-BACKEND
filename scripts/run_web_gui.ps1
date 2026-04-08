param(
    [string]$Config = "configs/host.yaml",
    [string]$Host = "127.0.0.1",
    [int]$Port = 8080,
    [switch]$NoBrowser
)

$ErrorActionPreference = "Stop"

cmake -S . -B build
cmake --build build --target secsgem_web_gui --config Debug

$arguments = @(
    "--config", $Config,
    "--http-host", $Host,
    "--http-port", $Port
)

if ($NoBrowser) {
    $arguments += "--no-browser"
}

& "build\Debug\secsgem_web_gui.exe" @arguments
