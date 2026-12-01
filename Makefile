CXX ?= g++
CXXFLAGS = -std=c++17 -O2 -Wall -Wextra -Iinclude
SERVER_CXXFLAGS = $(CXXFLAGS) -Ithird_party

SRCS_CORE = src/dag.cpp \
            src/validator.cpp \
            src/cycle_detect.cpp \
            src/topo_sort.cpp \
            src/critical_path.cpp \
            src/greedy.cpp \
            src/serial_sgs.cpp \
            src/backtrack.cpp \
            src/bnb.cpp \
            src/json_reader.cpp \
            src/random_dag.cpp \
            src/benchmark.cpp \
            src/visuals.cpp \
            src/token_tracker.cpp \
            src/cost_optimizer.cpp

MAIN_SRC = src/main.cpp
TEST_SRC = tests/test_main.cpp
SERVER_SRC = src/server.cpp

ifeq ($(OS),Windows_NT)
    TARGET = scheduler.exe
    TEST_TARGET = test_runner.exe
    SERVER_TARGET = scheduler_server.exe
    SERVER_LIBS = -lws2_32 -lmswsock -lcrypt32
    RM_CMD = cmd /c del /Q /F $(TARGET) $(TEST_TARGET) $(SERVER_TARGET) *.o 2>nul || cd .
else
    TARGET = scheduler
    TEST_TARGET = test_runner
    SERVER_TARGET = scheduler_server
    SERVER_LIBS = -lpthread
    RM_CMD = rm -f $(TARGET) $(TEST_TARGET) $(SERVER_TARGET) *.o
endif

all: $(TARGET) $(TEST_TARGET) $(SERVER_TARGET)

$(TARGET): $(SRCS_CORE) $(MAIN_SRC)
	$(CXX) $(CXXFLAGS) -o $@ $(SRCS_CORE) $(MAIN_SRC)

$(TEST_TARGET): $(SRCS_CORE) $(TEST_SRC)
	$(CXX) $(CXXFLAGS) -o $@ $(SRCS_CORE) $(TEST_SRC)

$(SERVER_TARGET): $(SRCS_CORE) $(SERVER_SRC)
	$(CXX) $(SERVER_CXXFLAGS) -o $@ $(SRCS_CORE) $(SERVER_SRC) $(SERVER_LIBS)

test: $(TEST_TARGET)
ifeq ($(OS),Windows_NT)
	.\$(TEST_TARGET)
else
	./$(TEST_TARGET)
endif

clean:
	-$(RM_CMD)

.PHONY: all test clean
