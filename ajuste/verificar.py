"""Verificador independiente de tours para instancias TSPLIB con EDGE_WEIGHT_TYPE ATT.

No reutiliza nada del programa en C++: lee la instancia y recalcula la distancia
pseudo-euclidiana ATT por su cuenta.

Uso:
    python3 ajuste/verificar.py att48.tsp att48.opt.tour
    python3 ajuste/verificar.py att48.tsp 1,8,38,...,9
"""
import math
import sys


def read_coords(tsp_path):
    """Devuelve {ciudad (1..n): (x, y)} leyendo NODE_COORD_SECTION."""
    coords = {}
    in_section = False
    with open(tsp_path) as f:
        for line in f:
            line = line.strip()
            if line.startswith("NODE_COORD_SECTION"):
                in_section = True
            elif in_section and line and line != "EOF":
                i, x, y = line.split()
                coords[int(i)] = (float(x), float(y))
    return coords


def att_distance(a, b):
    """Distancia ATT de TSPLIB: r = sqrt((dx²+dy²)/10); t = nint(r); t+1 si t < r."""
    r = math.sqrt(((a[0] - b[0]) ** 2 + (a[1] - b[1]) ** 2) / 10.0)
    t = int(math.floor(r + 0.5))
    return t + 1 if t < r else t


def tour_length(tsp_path, tour, coords=None):
    """Longitud del ciclo cerrado; lanza ValueError si el tour no es permutación de 1..n."""
    coords = coords or read_coords(tsp_path)
    if sorted(tour) != sorted(coords):
        raise ValueError("el tour no es una permutacion de las %d ciudades" % len(coords))
    n = len(tour)
    return sum(att_distance(coords[tour[i]], coords[tour[(i + 1) % n]]) for i in range(n))


def read_tour_file(path):
    """Lee TOUR_SECTION de un archivo .tour de TSPLIB."""
    tour, in_section = [], False
    with open(path) as f:
        for line in f:
            line = line.strip()
            if line.startswith("TOUR_SECTION"):
                in_section = True
            elif in_section:
                if line in ("-1", "EOF"):
                    break
                tour.append(int(line))
    return tour


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    arg = sys.argv[2]
    tour = [int(c) for c in arg.split(",")] if "," in arg else read_tour_file(arg)
    print(tour_length(sys.argv[1], tour))
