# api_smoke.ps1 - Automated API Smoke Test Suite for C++ HTTP Backend

$ErrorActionPreference = "Stop"

Write-Host "=================================================" -ForegroundColor Cyan
Write-Host "      Starting scheduler_server.exe ...          " -ForegroundColor Cyan
Write-Host "=================================================" -ForegroundColor Cyan

$serverProcess = Start-Process -FilePath ".\scheduler_server.exe" -ArgumentList "127.0.0.1", "8000" -PassThru
Start-Sleep -Seconds 2

try {
    # 1. Check GET /
    Write-Host "[1/6] Testing GET / ..." -NoNewline
    $health = Invoke-RestMethod -Uri "http://127.0.0.1:8000/" -Method Get
    if ($health.status -ne "operational") {
        throw "GET / failed, status: $($health.status)"
    }
    Write-Host " OK ($($health.project) v$($health.version))" -ForegroundColor Green

    # 2. Check Cyclic workflow returns 400
    Write-Host "[2/6] Testing POST /workflow/validate with cyclic DAG returns 400 ..." -NoNewline
    $cyclicJson = @{
        workflow_id = "cyclic_01"
        name = "Cyclic Workflow"
        number_of_workers = 2
        tasks = @(
            @{ task_id = "A"; name = "Task A"; duration = 2.0; dependencies = @("B") },
            @{ task_id = "B"; name = "Task B"; duration = 2.0; dependencies = @("A") }
        )
    } | ConvertTo-Json -Depth 5

    $returned400 = $false
    try {
        $null = Invoke-RestMethod -Uri "http://127.0.0.1:8000/workflow/validate" -Method Post -Body $cyclicJson -ContentType "application/json"
    } catch {
        if ($_.Exception.Response.StatusCode.value__ -eq 400) {
            $returned400 = $true
        } else {
            throw "Expected HTTP 400, got: $($_.Exception.Message)"
        }
    }
    if (-not $returned400) {
        throw "Cyclic workflow did not return HTTP 400!"
    }
    Write-Host " OK (HTTP 400 returned)" -ForegroundColor Green

    # 3. Critical Path on research_workflow.json (duration 30, path T2,T3,T4,T5)
    Write-Host "[3/6] Testing POST /workflow/critical-path on research_workflow.json ..." -NoNewline
    $researchWf = Get-Content "sample_data/research_workflow.json" -Raw
    $cpRes = Invoke-RestMethod -Uri "http://127.0.0.1:8000/workflow/critical-path" -Method Post -Body $researchWf -ContentType "application/json"
    $cpPathStr = ($cpRes.critical_path) -join ","
    if ([Math]::Abs($cpRes.project_duration - 30.0) -gt 1e-4 -or $cpPathStr -ne "T2,T3,T4,T5") {
        throw "CPM failed: duration=$($cpRes.project_duration), path=$cpPathStr"
    }
    Write-Host " OK (Duration: $($cpRes.project_duration), Path: $cpPathStr)" -ForegroundColor Green

    # 4. Greedy (CRITICAL_PATH) on greedy_suboptimal.json gives 10.0
    Write-Host "[4/6] Testing POST /schedule/greedy on greedy_suboptimal.json ..." -NoNewline
    $suboptWf = Get-Content "sample_data/greedy_suboptimal.json" -Raw | ConvertFrom-Json
    $greedyReq = @{
        workflow = $suboptWf
        priority_policy = "CRITICAL_PATH"
    } | ConvertTo-Json -Depth 10

    $greedyRes = Invoke-RestMethod -Uri "http://127.0.0.1:8000/schedule/greedy" -Method Post -Body $greedyReq -ContentType "application/json"
    if ([Math]::Abs($greedyRes.makespan - 10.0) -gt 1e-4) {
        throw "Greedy makespan mismatch: expected 10.0, got $($greedyRes.makespan)"
    }
    Write-Host " OK (Makespan: $($greedyRes.makespan))" -ForegroundColor Green

    # 5. Branch & Bound on greedy_suboptimal.json gives 9.0 and optimality_proven true
    Write-Host "[5/6] Testing POST /schedule/branch-and-bound on greedy_suboptimal.json ..." -NoNewline
    $bnbReq = @{
        workflow = $suboptWf
        max_states = 50000
        time_limit_sec = 5.0
    } | ConvertTo-Json -Depth 10

    $bnbRes = Invoke-RestMethod -Uri "http://127.0.0.1:8000/schedule/branch-and-bound" -Method Post -Body $bnbReq -ContentType "application/json"
    if ([Math]::Abs($bnbRes.makespan - 9.0) -gt 1e-4 -or -not $bnbRes.optimality_proven) {
        throw "B&B failed: makespan=$($bnbRes.makespan), proven=$($bnbRes.optimality_proven)"
    }
    Write-Host " OK (Makespan: $($bnbRes.makespan), Proven Optimal: $($bnbRes.optimality_proven))" -ForegroundColor Green

    # 6. Graham anomaly with LIST policy gives 12 for m=3 and 15 for m=4
    Write-Host "[6/6] Testing Graham Anomaly (LIST policy): m=3 (12.0) vs m=4 (15.0) ..." -NoNewline
    $grahamWf = Get-Content "sample_data/graham_anomaly.json" -Raw | ConvertFrom-Json

    $grahamWf.number_of_workers = 3
    $req3 = @{ workflow = $grahamWf; priority_policy = "LIST" } | ConvertTo-Json -Depth 10
    $res3 = Invoke-RestMethod -Uri "http://127.0.0.1:8000/schedule/greedy" -Method Post -Body $req3 -ContentType "application/json"

    $grahamWf.number_of_workers = 4
    $req4 = @{ workflow = $grahamWf; priority_policy = "LIST" } | ConvertTo-Json -Depth 10
    $res4 = Invoke-RestMethod -Uri "http://127.0.0.1:8000/schedule/greedy" -Method Post -Body $req4 -ContentType "application/json"

    if ([Math]::Abs($res3.makespan - 12.0) -gt 1e-4 -or [Math]::Abs($res4.makespan - 15.0) -gt 1e-4) {
        throw "Graham anomaly failed: m=3 gives $($res3.makespan) (expected 12.0), m=4 gives $($res4.makespan) (expected 15.0)"
    }
    Write-Host " OK (m=3: $($res3.makespan)s, m=4: $($res4.makespan)s)" -ForegroundColor Green

    Write-Host "`n=================================================" -ForegroundColor Green
    Write-Host "     ALL API SMOKE TESTS PASSED CLEANLY (100%)    " -ForegroundColor Green
    Write-Host "=================================================" -ForegroundColor Green
} finally {
    Write-Host "Stopping scheduler_server.exe (PID: $($serverProcess.Id)) ..." -ForegroundColor Yellow
    Stop-Process -Id $serverProcess.Id -Force -ErrorAction SilentlyContinue
}
