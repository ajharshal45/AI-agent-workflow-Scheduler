cmake_minimum_required(VERSION 3.14)
project(AI_Agent_Workflow_Scheduler CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(MSVC)
    add_compile_options(/O2 /W4)
else()
    add_compile_options(-O2 -Wall -Wextra)
endif()

include_directories(include third_party)

set(SRCS_CORE
    src/dag.cpp
    src/validator.cpp
    src/cycle_detect.cpp
    src/topo_sort.cpp
    src/critical_path.cpp
    src/greedy.cpp
    src/serial_sgs.cpp
    src/backtrack.cpp
    src/bnb.cpp
    src/json_reader.cpp
    src/random_dag.cpp
    src/benchmark.cpp
    src/visuals.cpp
    src/token_tracker.cpp
    src/cost_optimizer.cpp
)

add_executable(scheduler src/main.cpp ${SRCS_CORE})
add_executable(test_runner tests/test_main.cpp ${SRCS_CORE})
add_executable(scheduler_server src/server.cpp ${SRCS_CORE})

if(WIN32)
    target_link_libraries(scheduler_server ws2_32 mswsock crypt32)
else()
    target_link_libraries(scheduler_server pthread)
endif()

enable_testing()
add_test(NAME ComprehensiveTests COMMAND test_runner)
