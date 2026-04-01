param(
    [int]$Iterations = 200,
    [int]$Warmup = 20,
    [uint32]$Ecid = 1,
    [string]$Value = "123",
    [uint16]$Port = 5002,
    [string]$BuildConfig = "Debug"
)

cmake -S . -B build
if ($LASTEXITCODE -ne 0) {
    exit $LASTEXITCODE
}

cmake --build build --config $BuildConfig --target secsgem_tests
if ($LASTEXITCODE -ne 0) {
    exit $LASTEXITCODE
}

& ".\build\$BuildConfig\secsgem_tests.exe" `
    --benchmark-s2f15 `
    --iterations $Iterations `
    --warmup $Warmup `
    --ecid $Ecid `
    --value $Value `
    --port $Port
exit $LASTEXITCODE
