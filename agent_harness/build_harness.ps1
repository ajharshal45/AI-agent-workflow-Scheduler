# agent_harness/build_harness.ps1 - Compiles the standalone Live Multi-Agent Execution Harness

$gpp = "g++"
$winlibsPath = "$env:LOCALAPPDATA\Microsoft\WinGet\Packages\BrechtSanders.WinLibs.POSIX.UCRT_Microsoft.Winget.Source_8wekyb3d8bbwe\mingw64\bin\g++.exe"
if (Test-Path $winlibsPath) {
    $gpp = $winlibsPath
} elseif (Get-Command "x86_64-w64-mingw32-g++.exe" -ErrorAction SilentlyContinue) {
    $gpp = "x86_64-w64-mingw32-g++.exe"
}

$core = @(
    "src/dag.cpp",
    "src/validator.cpp",
    "src/cycle_detect.cpp",
    "src/topo_sort.cpp",
    "src/critical_path.cpp",
    "src/greedy.cpp",
    "src/serial_sgs.cpp",
    "src/backtrack.cpp",
    "src/bnb.cpp",
    "src/json_reader.cpp",
    "src/random_dag.cpp",
    "src/benchmark.cpp",
    "src/visuals.cpp",
    "src/token_tracker.cpp",
    "src/cost_optimizer.cpp"
)

$harness = @(
    "agent_harness/src/main.cpp",
    "agent_harness/src/llm_client.cpp",
    "agent_harness/src/agent_dispatcher.cpp"
)

Write-Host "==========================================================" -ForegroundColor Cyan
Write-Host "  Compiling C++17 Live Multi-Agent Execution Harness ...  " -ForegroundColor Cyan
Write-Host "==========================================================" -ForegroundColor Cyan

$target = "agent_harness_runner.exe"
if (Test-Path $target) {
    Remove-Item -Force $target -ErrorAction SilentlyContinue
}

& $gpp -std=c++17 -O2 -Wall -Wextra -static -static-libgcc -static-libstdc++ -Iinclude -Ithird_party -Iagent_harness/include -o $target $harness $core
if ($LASTEXITCODE -ne 0) {
    Write-Host "Failed to build agent_harness_runner.exe" -ForegroundColor Red
    exit 1
}

Write-Host "SUCCESS: Built agent_harness_runner.exe" -ForegroundColor Green
