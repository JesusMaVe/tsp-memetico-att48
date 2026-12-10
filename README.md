# Algoritmo genético memético para el TSP — att48

Resolución del problema del agente viajero (TSP) para la instancia **att48** de TSPLIB (48 capitales de
EE. UU.) mediante un **algoritmo genético memético** (algoritmo genético + búsqueda local 2-opt).

La configuración final alcanza el óptimo publicado de **10628**.

## Requisitos

- Compilador de C++17 (`g++` o `clang++`)
- Python 3 (solo para reproducir el ajuste)
- matplotlib (solo para `make dibujar`): `python3 -m venv .venv && .venv/bin/pip install matplotlib`

## Compilación y ejecución

```bash
make
./att48_ga          # usa att48.tsp con los parámetros ajustados
./att48_ga --help   # lista de opciones
```

## Reproducir el ajuste de parámetros

```bash
python3 ajuste/ajuste.py                              # barrido y regenera resultados
python3 ajuste/verificar.py att48.tsp att48.opt.tour  # imprime 10628
```

## Dibujar el recorrido

```bash
make dibujar   # ejecuta el AG y guarda el mejor recorrido en recorrido.png
```

## Estructura

| Archivo | Contenido |
|---|---|
| `att48_ga.cpp` | Código fuente (C++17) |
| `att48.tsp` | Instancia TSPLIB |
| `att48.opt.tour` | Recorrido óptimo publicado |
| `ajuste/ajuste.py` | Barrido de parámetros (fases A, B y C) |
| `ajuste/verificar.py` | Verificador independiente de recorridos |
| `ajuste/dibujar.py` | Dibuja un recorrido con matplotlib |
