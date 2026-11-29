CXX      ?= g++
CXXFLAGS ?= -O2 -std=c++17

.PHONY: all run ajuste verificar clean

all: att48_ga

att48_ga: att48_ga.cpp
	$(CXX) $(CXXFLAGS) att48_ga.cpp -o att48_ga

run: att48_ga
	./att48_ga

ajuste: att48_ga
	python3 ajuste/ajuste.py

verificar:
	python3 ajuste/verificar.py att48.tsp att48.opt.tour

clean:
	rm -f att48_ga
