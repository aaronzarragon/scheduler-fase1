# ============================================================
# Makefile — Simulador de Kernel & Scheduling Engine
# Compilador: g++ con C++17 y soporte POSIX threads (-pthread)
# ============================================================

CXX      := g++
CXXFLAGS := -std=c++17 -Wall -Wextra -Iinclude -pthread
SRC      := $(wildcard src/*.cpp)
OBJ      := $(SRC:.cpp=.o)
TARGET   := scheduler

.PHONY: all clean

all: $(TARGET)

$(TARGET): $(OBJ)
	$(CXX) $(CXXFLAGS) -o $@ $^

# Cada .o depende también de los headers: si cambia un .h, se recompila
src/%.o: src/%.cpp $(wildcard include/*.h)
	$(CXX) $(CXXFLAGS) -c $< -o $@

clean:
	rm -f src/*.o $(TARGET)
