# Host build: the whole app except playing video, on any Linux PC.  make test | make snapshots LIST=my.m3u
CXX ?= clang++
CXXFLAGS ?= -std=c++20 -O2 -Wall -Wextra -Wno-misleading-indentation -Wno-unused-function -I. -isystem third_party
OUT = build
SRC = $(wildcard core/*.cpp ui/*.cpp) third_party/qrcodegen.cpp
OBJ = $(SRC:%.cpp=$(OUT)/%.o)
all: $(OUT)/run-tests $(OUT)/run-snapshot
$(OUT)/%.o: %.cpp $(wildcard core/*.hpp core/*.inc ui/*.hpp ui/*.inc)
	@mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) -c $< -o $@
$(OUT)/run-tests: $(OBJ) $(OUT)/tests/tests.o
	$(CXX) $(CXXFLAGS) $^ -o $@
$(OUT)/run-snapshot: $(OBJ) $(OUT)/platform/host/snapshot.o
	$(CXX) $(CXXFLAGS) $^ -o $@
test: $(OUT)/run-tests
	$(OUT)/run-tests
LIST ?= tests/sample.m3u
snapshots: $(OUT)/run-snapshot
	@mkdir -p $(OUT)/shots
	$(OUT)/run-snapshot $(LIST) $(OUT)/shots
clean:
	rm -rf $(OUT)
.PHONY: all test snapshots clean
