# Build the Mini Database Engine.
#   make        -> build ./mdb (or mdb.exe on Windows)
#   make run    -> build and start the REPL
#   make demo   -> build and run demo.sql
#   make clean  -> remove build artifacts

CXX      ?= g++
CXXFLAGS ?= -std=c++14 -O2 -Wall -Wextra
SRC       = $(wildcard src/*.cpp)
BIN       = mdb

ifeq ($(OS),Windows_NT)
  BIN := mdb.exe
endif

$(BIN): $(SRC)
	$(CXX) $(CXXFLAGS) $(SRC) -o $(BIN)

run: $(BIN)
	./$(BIN)

demo: $(BIN)
	./$(BIN) demo_data < demo.sql

clean:
	rm -f $(BIN)
	rm -rf data demo_data

.PHONY: run demo clean
