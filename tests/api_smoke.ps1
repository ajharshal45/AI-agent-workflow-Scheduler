# api_smoke.ps1 - Automated API Smoke Test Suite for C++ HTTP Backend
param(
    [switch]$NoStartServer
)

$ErrorActionPreference = "Stop"

$startedServerByScript = $false
$serverProcess = $null

$alreadyUp = $false
try {
    $testPing = Invoke-RestMethod -Uri "http://127.0.0.1:8000/" -Method Get -TimeoutSec 1 -ErrorAction SilentlyContinue
    if ($testPing.status -eq "operational") {
        $alreadyUp = $true
    }
} catch {}

if (-not $alreadyUp -and -not $NoStartServer) {
    Write-Host "=================================================" -ForegroundColor Cyan
    Write-Host "      Starting scheduler_server.exe ...          " -ForegroundColor Cyan
    Write-Host "=================================================" -ForegroundColor Cyan
    $serverProcess = Start-Process -FilePath ".\scheduler_server.exe" -ArgumentList "127.0.0.1", "8000" -PassThru
    $startedServerByScript = $true
    Start-Sleep -Seconds 2
}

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

    # 6. Graham anomaly with LIST policy (all 4 cases)
    Write-Host "[6/8] Testing Graham 1966 Anomalies (LIST policy)..."
    
    # Case 1: Adding workers
    $grahamWf = Get-Content "sample_data/graham_anomaly.json" -Raw | ConvertFrom-Json
    $grahamWf.number_of_workers = 3
    $req3 = @{ workflow = $grahamWf; priority_policy = "LIST" } | ConvertTo-Json -Depth 10
    $res3 = Invoke-RestMethod -Uri "http://127.0.0.1:8000/schedule/greedy" -Method Post -Body $req3 -ContentType "application/json"

    $grahamWf.number_of_workers = 4
    $req4 = @{ workflow = $grahamWf; priority_policy = "LIST" } | ConvertTo-Json -Depth 10
    $res4 = Invoke-RestMethod -Uri "http://127.0.0.1:8000/schedule/greedy" -Method Post -Body $req4 -ContentType "application/json"

    if ([Math]::Abs($res3.makespan - 12.0) -gt 1e-4 -or [Math]::Abs($res4.makespan - 15.0) -gt 1e-4) {
        throw "Graham anomaly 1 failed: m=3 gives $($res3.makespan) (expected 12.0), m=4 gives $($res4.makespan) (expected 15.0)"
    }
    Write-Host "      - Case 1 (Add worker): m=3 gives $($res3.makespan)s -> m=4 gives $($res4.makespan)s (OK)" -ForegroundColor Green

    # Case 2: Reduced durations
    $wfRed = Get-Content "sample_data/graham_reduced_durations.json" -Raw | ConvertFrom-Json
    $reqRed = @{ workflow = $wfRed; priority_policy = "LIST" } | ConvertTo-Json -Depth 10
    $resRed = Invoke-RestMethod -Uri "http://127.0.0.1:8000/schedule/greedy" -Method Post -Body $reqRed -ContentType "application/json"
    if ([Math]::Abs($resRed.makespan - 13.0) -gt 1e-4) {
        throw "Graham anomaly 2 failed: expected 13.0, got $($resRed.makespan)"
    }
    Write-Host "      - Case 2 (Reduce durations): m=3 gives $($resRed.makespan)s (Expected 13.0s) (OK)" -ForegroundColor Green

    # Case 3: Removed edges
    $wfRem = Get-Content "sample_data/graham_removed_edges.json" -Raw | ConvertFrom-Json
    $reqRem = @{ workflow = $wfRem; priority_policy = "LIST" } | ConvertTo-Json -Depth 10
    $resRem = Invoke-RestMethod -Uri "http://127.0.0.1:8000/schedule/greedy" -Method Post -Body $reqRem -ContentType "application/json"
    if ([Math]::Abs($resRem.makespan - 16.0) -gt 1e-4) {
        throw "Graham anomaly 3 failed: expected 16.0, got $($resRem.makespan)"
    }
    Write-Host "      - Case 3 (Remove edges): m=3 gives $($resRem.makespan)s (Expected 16.0s) (OK)" -ForegroundColor Green

    # Case 4: Reordered list
    $wfOrd = Get-Content "sample_data/graham_reordered_list.json" -Raw | ConvertFrom-Json
    $reqOrd = @{ workflow = $wfOrd; priority_policy = "LIST" } | ConvertTo-Json -Depth 10
    $resOrd = Invoke-RestMethod -Uri "http://127.0.0.1:8000/schedule/greedy" -Method Post -Body $reqOrd -ContentType "application/json"
    if ([Math]::Abs($resOrd.makespan - 14.0) -gt 1e-4) {
        throw "Graham anomaly 4 failed: expected 14.0, got $($resOrd.makespan)"
    }
    Write-Host "      - Case 4 (Reorder list): m=3 gives $($resOrd.makespan)s (Expected 14.0s) (OK)" -ForegroundColor Green

    # 7. Null-safety in JSON parsing
    Write-Host "[7/8] Testing JSON parser null-safety ('priority': null, 'name': null) ..." -NoNewline
    $nullPayload = @{
        workflow = @{
            workflow_id = "null_safety_test"
            name = $null
            number_of_workers = $null
            tasks = @(
                @{ task_id = "T1"; name = $null; duration = $null; priority = $null; dependencies = @() },
                @{ task_id = "T2"; dependencies = @("T1") }
            )
        }
        priority_policy = "CRITICAL_PATH"
    } | ConvertTo-Json -Depth 10

    $nullRes = Invoke-RestMethod -Uri "http://127.0.0.1:8000/schedule/greedy" -Method Post -Body $nullPayload -ContentType "application/json"
    if ($nullRes.tasks.Count -ne 2 -or $nullRes.makespan -le 0) {
        throw "Null safety test failed: tasks count=$($nullRes.tasks.Count), makespan=$($nullRes.makespan)"
    }
    Write-Host " OK (Parsed null fields without crashing, makespan: $($nullRes.makespan))" -ForegroundColor Green

    # 8. Regression test suite for known makespans
    Write-Host "[8/11] Testing Regression Guard for Known Makespans (m=1..4) ..." -NoNewline
    $regChecks = @(
        @{ file = "sample_data/diamond_workflow.json"; policy = "CRITICAL_PATH"; expected = @(20.0, 15.0, 15.0, 15.0) },
        @{ file = "sample_data/contention_workflow.json"; policy = "CRITICAL_PATH"; expected = @(31.0, 18.0, 16.0, 13.0) },
        @{ file = "sample_data/parallel_workflow.json"; policy = "LPT"; expected = @(33.0, 17.0, 11.0, 9.0) },
        @{ file = "sample_data/graham_anomaly.json"; policy = "CRITICAL_PATH"; expected = @(34.0, 18.0, 12.0, 12.0) },
        @{ file = "sample_data/research_workflow.json"; policy = "CRITICAL_PATH"; expected = @(35.0, 30.0, 30.0, 30.0) }
    )

    foreach ($rc in $regChecks) {
        $wfObj = Get-Content $rc.file -Raw | ConvertFrom-Json
        for ($m = 1; $m -le 4; $m++) {
            $wfObj.number_of_workers = $m
            $rcReq = @{ workflow = $wfObj; priority_policy = $rc.policy } | ConvertTo-Json -Depth 10
            $rcRes = Invoke-RestMethod -Uri "http://127.0.0.1:8000/schedule/greedy" -Method Post -Body $rcReq -ContentType "application/json"
            $exp = $rc.expected[$m - 1]
            if ([Math]::Abs($rcRes.makespan - $exp) -gt 1e-4) {
                throw "Regression failure on $($rc.file) with m=${m}: expected $exp, got $($rcRes.makespan)"
            }
        }
    }
    Write-Host " OK (All 20 regression instances matched expected values)" -ForegroundColor Green

    # 9. LLM Slots Validation Checks
    Write-Host "[9/12] Testing LLM Slot Validation (K=0 error, K>=W warning with 'cannot bind') ..." -NoNewline
    $k0Wf = @{
        workflow_id = "test_k0"
        name = "K0 Workflow"
        number_of_workers = 2
        k_llm_slots = 0
        tasks = @(
            @{ task_id = "T1"; name = "Task 1"; duration = 2.0; dependencies = @() }
        )
    } | ConvertTo-Json -Depth 5
    $k0Failed = $false
    try {
        $null = Invoke-RestMethod -Uri "http://127.0.0.1:8000/workflow/validate" -Method Post -Body $k0Wf -ContentType "application/json"
    } catch {
        if ($_.Exception.Response.StatusCode.value__ -eq 400) { $k0Failed = $true }
    }
    if (-not $k0Failed) { throw "Expected K=0 to return HTTP 400" }

    $kWarnWf = @{
        workflow_id = "test_kwarn"
        name = "K Warn Workflow"
        number_of_workers = 2
        k_llm_slots = 5
        tasks = @(
            @{ task_id = "T1"; name = "Task 1"; duration = 2.0; dependencies = @() }
        )
    } | ConvertTo-Json -Depth 5
    $warnResp = Invoke-RestMethod -Uri "http://127.0.0.1:8000/workflow/validate" -Method Post -Body $kWarnWf -ContentType "application/json"
    if ($warnResp.warnings.Count -lt 1 -or -not ($warnResp.warnings[0] -like "*cannot bind*")) {
        throw "Expected non-binding warning containing 'cannot bind' for K=5 > W=2"
    }

    $kWarnEqWf = @{
        workflow_id = "test_kwarn_eq"
        name = "K Warn Equal Workflow"
        number_of_workers = 2
        k_llm_slots = 2
        tasks = @(
            @{ task_id = "T1"; name = "Task 1"; duration = 2.0; dependencies = @() }
        )
    } | ConvertTo-Json -Depth 5
    $warnEqResp = Invoke-RestMethod -Uri "http://127.0.0.1:8000/workflow/validate" -Method Post -Body $kWarnEqWf -ContentType "application/json"
    if ($warnEqResp.warnings.Count -lt 1 -or -not ($warnEqResp.warnings[0] -like "*cannot bind*")) {
        throw "Expected non-binding warning containing 'cannot bind' for K=2 == W=2"
    }
    Write-Host " OK (K=0 rejected with 400, K>=W gave warning)" -ForegroundColor Green

    # 10. LLM Slot Greedy Scheduling on research_pipeline_llm.json
    Write-Host "[10/12] Testing LLM Slot Scheduling on research_pipeline_llm.json (K=1 vs K=2) ..." -NoNewline
    $rllmWf = Get-Content "sample_data/research_pipeline_llm.json" -Raw | ConvertFrom-Json
    $rllmWf.k_llm_slots = 1
    $reqK1 = @{ workflow = $rllmWf; priority_policy = "CRITICAL_PATH" } | ConvertTo-Json -Depth 10
    $resK1 = Invoke-RestMethod -Uri "http://127.0.0.1:8000/schedule/greedy" -Method Post -Body $reqK1 -ContentType "application/json"
    if ([Math]::Abs($resK1.makespan - 36.0) -gt 1e-4) {
        throw "Expected makespan 36.0 for K=1, got $($resK1.makespan)"
    }

    $rllmWf.k_llm_slots = 2
    $reqK2 = @{ workflow = $rllmWf; priority_policy = "CRITICAL_PATH" } | ConvertTo-Json -Depth 10
    $resK2 = Invoke-RestMethod -Uri "http://127.0.0.1:8000/schedule/greedy" -Method Post -Body $reqK2 -ContentType "application/json"
    if ([Math]::Abs($resK2.makespan - 27.0) -gt 1e-4) {
        throw "Expected makespan 27.0 for K=2, got $($resK2.makespan)"
    }
    Write-Host " OK (K=1 gives 36.0, K=2 gives 27.0)" -ForegroundColor Green

    # 11. Serial SGS with LFT and MINSLK policies
    Write-Host "[11/12] Testing Serial SGS with LFT and MINSLK policies ..." -NoNewline
    $serialReqLFT = @{
        workflow = $rllmWf
        priority_policy = "LFT"
        scheme = "serial"
    } | ConvertTo-Json -Depth 10
    $serialResLFT = Invoke-RestMethod -Uri "http://127.0.0.1:8000/schedule/greedy" -Method Post -Body $serialReqLFT -ContentType "application/json"
    if ($serialResLFT.algorithm -ne "Serial SGS" -or $serialResLFT.makespan -lt $serialResLFT.precedence_lower_bound) {
        throw "Serial SGS LFT failed: alg=$($serialResLFT.algorithm), makespan=$($serialResLFT.makespan)"
    }

    $serialReqMINSLK = @{
        workflow = $rllmWf
        priority_policy = "MINSLK"
        scheme = "serial"
    } | ConvertTo-Json -Depth 10
    $serialResMINSLK = Invoke-RestMethod -Uri "http://127.0.0.1:8000/schedule/greedy" -Method Post -Body $serialReqMINSLK -ContentType "application/json"
    if ($serialResMINSLK.algorithm -ne "Serial SGS" -or $serialResMINSLK.makespan -lt $serialResMINSLK.precedence_lower_bound) {
        throw "Serial SGS MINSLK failed: alg=$($serialResMINSLK.algorithm), makespan=$($serialResMINSLK.makespan)"
    }
    Write-Host " OK (Serial SGS with LFT & MINSLK executed successfully)" -ForegroundColor Green

    # 12. Research Pipeline LLM on W=4 (K=1->33, K=2->24, K=3->24, K unset->21)
    Write-Host "[12/12] Testing research_pipeline_llm_w4.json (K=1->33, K=2->24, K=3->24, K unset->21) ..." -NoNewline
    $w4Wf = Get-Content "sample_data/research_pipeline_llm_w4.json" -Raw | ConvertFrom-Json
    
    $w4Cases = @(
        @{ k = 1; expected = 33.0 },
        @{ k = 2; expected = 24.0 },
        @{ k = 3; expected = 24.0 },
        @{ k = $null; expected = 21.0 }
    )

    foreach ($c in $w4Cases) {
        $w4Wf.k_llm_slots = $c.k
        $w4Req = @{ workflow = $w4Wf; priority_policy = "CRITICAL_PATH"; scheme = "parallel" } | ConvertTo-Json -Depth 10
        $w4Res = Invoke-RestMethod -Uri "http://127.0.0.1:8000/schedule/greedy" -Method Post -Body $w4Req -ContentType "application/json"
        if ([Math]::Abs($w4Res.makespan - $c.expected) -gt 1e-4) {
            throw "W=4 K=$($c.k) failed: expected $($c.expected), got $($w4Res.makespan)"
        }
    }
    Write-Host " OK (W=4 matches all expected makespans)" -ForegroundColor Green

    # 13. Task 4 BnB with K slots (research_pipeline_llm.json W=2 K=1 -> 33, proven optimal)
    Write-Host "[13/13] Testing Branch and Bound with K slots (W=2, K=1 -> 33) ..."
    $rllmWfK1 = Get-Content "sample_data/research_pipeline_llm.json" -Raw | ConvertFrom-Json
    $rllmWfK1.k_llm_slots = 1
    $bnbReq = @{
        workflow = $rllmWfK1
        max_states = 1000000
        time_limit_sec = 20.0
    } | ConvertTo-Json -Depth 10
    $bnbRes = Invoke-RestMethod -Uri "http://127.0.0.1:8000/schedule/branch-and-bound" -Method Post -Body $bnbReq -ContentType "application/json"
    Write-Host "  -> BnB Response: makespan=$($bnbRes.makespan), states=$($bnbRes.states_explored), proven=$($bnbRes.optimality_proven), status=$($bnbRes.status)"
    if ([Math]::Abs($bnbRes.makespan - 33.0) -gt 1e-4 -or -not $bnbRes.optimality_proven) {
        throw "BnB W=2 K=1 failed: expected makespan 33.0 and proven optimal, got $($bnbRes.makespan), proven=$($bnbRes.optimality_proven)"
    }
    if ([Math]::Abs($bnbRes.llm_lower_bound - 25.0) -gt 1e-4) {
        throw "BnB W=2 K=1 LLM lower bound failed: expected 25.0, got $($bnbRes.llm_lower_bound)"
    }
    Write-Host " OK (BnB with K=1 gives 33.0 proven optimal, root LLM bound 25.0)" -ForegroundColor Green

    Write-Host "`n=================================================" -ForegroundColor Green
    Write-Host "     ALL API SMOKE TESTS PASSED CLEANLY (100%)    " -ForegroundColor Green
    Write-Host "=================================================" -ForegroundColor Green
} finally {
    if ($startedServerByScript -and $serverProcess) {
        Write-Host "Stopping scheduler_server.exe (PID: $($serverProcess.Id)) ..." -ForegroundColor Yellow
        Stop-Process -Id $serverProcess.Id -Force -ErrorAction SilentlyContinue
    }
}
