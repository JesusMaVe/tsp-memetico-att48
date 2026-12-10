CXX      ?= g++
CXXFLAGS ?= -O2 -std=c++17
# Usa el entorno virtual del proyecto si existe (tiene matplotlib para `dibujar`).
PYTHON   ?= $(if $(wildcard .venv/bin/python),.venv/bin/python,python3)

.PHONY: all run ajuste verificar dibujar clean

all: att48_ga

att48_ga: att48_ga.cpp
	$(CXX) $(CXXFLAGS) att48_ga.cpp -o att48_ga

run: att48_ga
	./att48_ga

ajuste: att48_ga
	$(PYTHON) ajuste/ajuste.py

verificar:
	$(PYTHON) ajuste/verificar.py att48.tsp att48.opt.tour

dibujar: att48_ga
	./att48_ga --quiet | $(PYTHON) ajuste/dibujar.py att48.tsp - recorrido.png

clean:
	rm -f att48_ga recorrido.png
