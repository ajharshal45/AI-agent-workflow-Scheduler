# build.ps1 - Compiles all C++17 targets without requiring make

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

Write-Host "=================================================" -ForegroundColor Cyan
Write-Host "   Compiling C++17 AI Agent Workflow Scheduler   " -ForegroundColor Cyan
Write-Host "=================================================" -ForegroundColor Cyan

function Safe-Prepare-Output($target) {
    if (Test-Path $target) {
        try {
            Remove-Item -Force $target -ErrorAction Stop
        } catch {
            $old = "$target.old.exe"
            if (Test-Path $old) { Remove-Item -Force $old -ErrorAction SilentlyContinue }
            Move-Item -Path $target -Destination $old -Force -ErrorAction SilentlyContinue
        }
    }
}

Write-Host "[1/3] Building scheduler.exe (CLI)..." -ForegroundColor Yellow
Safe-Prepare-Output "scheduler.exe"
& $gpp -std=c++17 -O2 -Wall -Wextra -static -static-libgcc -static-libstdc++ -Iinclude -o scheduler.exe $core src/main.cpp
if ($LASTEXITCODE -ne 0) {
    Write-Host "Failed to build scheduler.exe" -ForegroundColor Red
    exit 1
}

Write-Host "[2/3] Building test_runner.exe (Tests)..." -ForegroundColor Yellow
Safe-Prepare-Output "test_runner.exe"
& $gpp -std=c++17 -O2 -Wall -Wextra -static -static-libgcc -static-libstdc++ -Iinclude -o test_runner.exe $core tests/test_main.cpp
if ($LASTEXITCODE -ne 0) {
    Write-Host "Failed to build test_runner.exe" -ForegroundColor Red
    exit 1
}

Write-Host "[3/3] Building scheduler_server.exe (HTTP Backend)..." -ForegroundColor Yellow
Safe-Prepare-Output "scheduler_server.exe"
& $gpp -std=c++17 -O2 -Wall -Wextra -static -static-libgcc -static-libstdc++ -Iinclude -Ithird_party -o scheduler_server.exe $core src/server.cpp -lws2_32 -lmswsock -lcrypt32
if ($LASTEXITCODE -ne 0) {
    Write-Host "Failed to build scheduler_server.exe" -ForegroundColor Red
    exit 1
}

Write-Host "=================================================" -ForegroundColor Green
Write-Host "   SUCCESS: All 3 binaries built cleanly!        " -ForegroundColor Green
Write-Host "   - scheduler.exe        (CLI)                  " -ForegroundColor Green
Write-Host "   - test_runner.exe      (Unit & Integration)   " -ForegroundColor Green
Write-Host "   - scheduler_server.exe (HTTP Backend API)     " -ForegroundColor Green
Write-Host "=================================================" -ForegroundColor Green
