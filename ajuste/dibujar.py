"""Dibuja un recorrido de att48 con matplotlib (PNG, PDF o SVG según la extensión).

La longitud del título la calcula verificar.py, no el programa en C++.

Uso:
    python3 ajuste/dibujar.py att48.tsp att48.opt.tour recorrido.png
    python3 ajuste/dibujar.py att48.tsp 1,8,38,...,9 recorrido.png
    ./att48_ga --quiet | python3 ajuste/dibujar.py att48.tsp - recorrido.png
        ("-" toma el tour de la línea RESULT que imprime el programa)
"""
import sys

import matplotlib

matplotlib.use("Agg")  # sin ventana: solo escribe el archivo
import matplotlib.pyplot as plt

from verificar import read_coords, read_tour_file, tour_length


def read_tour_arg(arg):
    if arg == "-":
        line = next((l for l in sys.stdin if l.startswith("RESULT ")), None)
        if line is None:
            sys.exit("No se encontro la linea RESULT en la entrada estandar")
        fields = dict(kv.split("=", 1) for kv in line.split()[1:])
        return [int(c) for c in fields["tour"].split(",")]
    if "," in arg:
        return [int(c) for c in arg.split(",")]
    return read_tour_file(arg)


def plot(coords, tour, length, out_path):
    cycle = tour + tour[:1]  # cierra el ciclo volviendo a la ciudad inicial
    xs = [coords[c][0] for c in cycle]
    ys = [coords[c][1] for c in cycle]

    fig, ax = plt.subplots(figsize=(10, 7))
    ax.plot(xs, ys, "-", color="#2563eb", linewidth=1.8, zorder=1)
    ax.scatter(xs[1:], ys[1:], s=22, color="#111827", zorder=2)
    ax.scatter(xs[0], ys[0], s=80, color="#dc2626", zorder=3, label="Inicio (ciudad %d)" % tour[0])
    for c in tour:
        ax.annotate(str(c), coords[c], xytext=(4, 4), textcoords="offset points",
                    fontsize=8, color="#374151")

    ax.set_title("Recorrido att48 — longitud %d" % length)
    ax.set_aspect("equal")  # misma escala en x e y para no deformar el mapa
    ax.set_xlabel("x")
    ax.set_ylabel("y")
    ax.legend(loc="lower right")
    fig.tight_layout()
    fig.savefig(out_path, dpi=150)
    plt.close(fig)


def main():
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    tsp_path, tour_arg, out_path = sys.argv[1:]
    coords = read_coords(tsp_path)
    tour = read_tour_arg(tour_arg)
    length = tour_length(tsp_path, tour, coords)  # también valida la permutación
    plot(coords, tour, length, out_path)
    print("%s (longitud %d)" % (out_path, length))


if __name__ == "__main__":
    main()
