# ============================================================
# Makefile — Simulador de Kernel & Scheduling Engine
# Compilador: g++ con C++17 y soporte POSIX threads (-pthread)
# ============================================================

CXX      := g++
CXXFLAGS := -std=c++17 -Wall -Wextra -Iinclude -pthread
SRC      := $(wildcard src/*.cpp)
OBJ      := $(SRC:.cpp=.o)
TARGET   := scheduler

.PHONY: all clean gui

all: $(TARGET)

$(TARGET): $(OBJ)
	$(CXX) $(CXXFLAGS) -o $@ $^

# Cada .o depende también de los headers: si cambia un .h, se recompila
src/%.o: src/%.cpp $(wildcard include/*.h)
	$(CXX) $(CXXFLAGS) -c $< -o $@

# ---- BONUS: ventana gráfica con Raylib (opcional) ----------
# `make gui` compila todo de nuevo con -DWITH_GUI más gui/gui.cpp
# y genera el binario aparte `scheduler_gui`. `make` normal no
# necesita Raylib. RAYLIB = carpeta con include/ y lib/ de Raylib.
RAYLIB     ?= $(HOME)/raylib
GUI_TARGET := scheduler_gui

gui: $(SRC) gui/gui.cpp $(wildcard include/*.h)
	$(CXX) $(CXXFLAGS) -DWITH_GUI -I$(RAYLIB)/include -o $(GUI_TARGET) \
	    $(SRC) gui/gui.cpp $(RAYLIB)/lib/libraylib.a -lm -ldl

clean:
	rm -f src/*.o $(TARGET) $(GUI_TARGET)
