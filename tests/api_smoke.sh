#!/usr/bin/env bash
# api_smoke.sh - Automated API Smoke Test Suite for C++ HTTP Backend
set -e

echo "Starting scheduler_server..."
./scheduler_server 127.0.0.1 8000 &
SERVER_PID=$!
sleep 2

cleanup() {
    echo "Stopping scheduler_server (PID: $SERVER_PID)..."
    kill $SERVER_PID 2>/dev/null || true
}
trap cleanup EXIT

echo "1. Testing GET / ..."
curl -s -f http://127.0.0.1:8000/ > /dev/null
echo "GET / OK"

echo "2. Testing cyclic DAG returns 400..."
HTTP_CODE=$(curl -s -o /dev/null -w "%{http_code}" -X POST http://127.0.0.1:8000/workflow/validate \
  -H "Content-Type: application/json" \
  -d '{"workflow_id":"c1","name":"Cycle","number_of_workers":2,"tasks":[{"task_id":"A","name":"A","duration":2,"dependencies":["B"]},{"task_id":"B","name":"B","duration":2,"dependencies":["A"]}]}')
if [ "$HTTP_CODE" -ne 400 ]; then
  echo "Expected 400, got $HTTP_CODE"
  exit 1
fi
echo "Cyclic DAG returned 400 OK"

echo "3. Testing /workflow/critical-path on research_workflow.json..."
CP_OUT=$(curl -s -X POST http://127.0.0.1:8000/workflow/critical-path \
  -H "Content-Type: application/json" \
  --data-binary @sample_data/research_workflow.json)
echo "$CP_OUT" | grep -q '"project_duration":30' || { echo "CPM failed duration check"; exit 1; }
echo "$CP_OUT" | grep -q 'T2' && echo "$CP_OUT" | grep -q 'T5' || { echo "CPM failed path check"; exit 1; }
echo "Critical path OK"

echo "4. Testing /schedule/greedy on greedy_suboptimal.json (expected 10.0)..."
G_OUT=$(curl -s -X POST http://127.0.0.1:8000/schedule/greedy \
  -H "Content-Type: application/json" \
  -d "{\"workflow\": $(cat sample_data/greedy_suboptimal.json), \"priority_policy\": \"CRITICAL_PATH\"}")
echo "$G_OUT" | grep -q '"makespan":10' || { echo "Greedy failed"; exit 1; }
echo "Greedy OK (makespan: 10)"

echo "5. Testing /schedule/branch-and-bound on greedy_suboptimal.json (expected 9.0, proven: true)..."
BNB_OUT=$(curl -s -X POST http://127.0.0.1:8000/schedule/branch-and-bound \
  -H "Content-Type: application/json" \
  -d "{\"workflow\": $(cat sample_data/greedy_suboptimal.json)}")
echo "$BNB_OUT" | grep -q '"makespan":9' || { echo "B&B failed makespan"; exit 1; }
echo "$BNB_OUT" | grep -q '"optimality_proven":true' || { echo "B&B failed proven optimality"; exit 1; }
echo "Branch & Bound OK (makespan: 9, proven: true)"

echo "6. Testing Graham Anomaly (LIST policy): m=3 (12.0) vs m=4 (15.0)..."
# m=3
WF3=$(cat sample_data/graham_anomaly.json | sed 's/"number_of_workers": 2/"number_of_workers": 3/')
RES3=$(curl -s -X POST http://127.0.0.1:8000/schedule/greedy \
  -H "Content-Type: application/json" \
  -d "{\"workflow\": $WF3, \"priority_policy\": \"LIST\"}")
echo "$RES3" | grep -q '"makespan":12' || { echo "Graham m=3 failed"; exit 1; }

# m=4
WF4=$(cat sample_data/graham_anomaly.json | sed 's/"number_of_workers": 2/"number_of_workers": 4/')
RES4=$(curl -s -X POST http://127.0.0.1:8000/schedule/greedy \
  -H "Content-Type: application/json" \
  -d "{\"workflow\": $WF4, \"priority_policy\": \"LIST\"}")
echo "$RES4" | grep -q '"makespan":15' || { echo "Graham m=4 failed"; exit 1; }
echo "Graham Anomaly OK (m=3: 12, m=4: 15)"

echo "ALL API SMOKE TESTS PASSED CLEANLY!"
