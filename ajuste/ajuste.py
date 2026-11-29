"""Ajuste empírico de los parámetros del AG para att48.

Ejecuta el programa compilado (./att48_ga) con 30 semillas por configuración y
escribe ajuste/resultados.csv (cada corrida) y ajuste/resultados.md (tablas).
Cada tour devuelto se valida con verificar.py; si alguno es inválido, aborta.

Diseño (un factor a la vez):
  Fase A — AG puro (--pls 0): se ajustan pop, pc, pm, ts y elite en ese orden.
           En cada factor se conserva el valor de menor gap medio (desempate:
           menor tiempo medio) antes de pasar al siguiente.
  Fase B — AG memético: con lo mejor de la fase A se barre --pls. Se elige la
           menor pls con >= 29/30 corridas en el óptimo (si ninguna, la de más
           aciertos).
  Fase C — Validación fuera de muestra: la configuración final se corre con
           100 semillas nuevas (31–130) que no se usaron para elegirla.

Uso (desde la raíz del proyecto, tras compilar):
    python3 ajuste/ajuste.py
"""
import csv
import os
import statistics
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

from verificar import read_coords, read_tour_file, tour_length

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BINARY = os.path.join(ROOT, "att48_ga.exe" if os.name == "nt" else "att48_ga")
INSTANCE = os.path.join(ROOT, "att48.tsp")
OUT_DIR = os.path.join(ROOT, "ajuste")
# Longitud del recorrido óptimo publicado, recalculada por el verificador.
OPTIMUM = tour_length(INSTANCE, read_tour_file(os.path.join(ROOT, "att48.opt.tour")))
SEEDS = range(1, 31)
VALIDATION_SEEDS = range(31, 131)
T_975_DF29 = 2.045       # cuantil 0.975 de la t de Student con 29 g.l. (n = 30)
BUDGET = {"gens": 3000, "stall": 500}

BASE = {"pop": 200, "pc": 0.9, "pm": 0.15, "ts": 3, "elite": 2, "pls": 0.0}
PHASE_A = [
    ("pop", [50, 100, 200, 400]),
    ("pc", [0.0, 0.6, 0.8, 0.9, 1.0]),
    ("pm", [0.0, 0.05, 0.15, 0.3, 0.5, 0.7, 1.0]),
    ("ts", [2, 3, 5, 7]),
    ("elite", [0, 1, 2, 5]),
]
PHASE_B = ("pls", [0.0, 0.02, 0.05, 0.1, 0.25, 0.5, 1.0])
MIN_HITS = 29

COORDS = read_coords(INSTANCE)


def run_once(config, seed):
    args = [BINARY, INSTANCE, "--quiet", "--seed", str(seed)]
    for key, value in {**BUDGET, **config}.items():
        args += ["--" + key, str(value)]
    out = subprocess.run(args, capture_output=True, text=True, check=True).stdout
    line = next(l for l in out.splitlines() if l.startswith("RESULT "))
    fields = dict(kv.split("=", 1) for kv in line.split()[1:])
    tour = [int(c) for c in fields["tour"].split(",")]
    best = int(fields["best"])
    verified = tour_length(INSTANCE, tour, COORDS)
    if verified != best:
        sys.exit("Tour invalido: seed=%d config=%s (programa %d, verificador %d)"
                 % (seed, config, best, verified))
    return {"seed": seed, "best": best, "gen_best": int(fields["gen_best"]),
            "gens": int(fields["gens"]), "time": float(fields["time"]), "valido": True}


def run_config(pool, config, seeds=SEEDS):
    return list(pool.map(lambda s: run_once(config, s), seeds))


def summarize(runs):
    bests = [r["best"] for r in runs]
    return {
        "hits": sum(b == OPTIMUM for b in bests),
        "mean": statistics.mean(bests),
        "best": min(bests),
        "worst": max(bests),
        "n": len(bests),
        "std": statistics.stdev(bests),   # desviación estándar muestral
        # Semiamplitud del IC al 95 % de la media (t de Student; con n=100 se usa 1.98).
        "ci95": (T_975_DF29 if len(bests) == 30 else 1.98) * statistics.stdev(bests) / len(bests) ** 0.5,
        "gap": 100.0 * (statistics.mean(bests) - OPTIMUM) / OPTIMUM,
        "gen_best": statistics.mean(r["gen_best"] for r in runs),
        "time": statistics.mean(r["time"] for r in runs),
        "valid": sum(r["valido"] for r in runs),
    }


def label(config):
    return " ".join("%s=%s" % kv for kv in config.items())


def table(title, factor, rows, chosen):
    lines = ["### " + title, "",
             "| %s | Corridas en el óptimo | Media ± IC 95 %% | Mejor | Peor | Desv. est. | Gap medio | Gen. del mejor | Tiempo CPU medio | Válidos |" % factor,
             "|---|---|---|---|---|---|---|---|---|---|"]
    for value, s in rows:
        mark = " **(elegido)**" if value == chosen else ""
        lines.append("| %s%s | %d/%d | %.1f ± %.1f | %d | %d | %.1f | %.2f %% | %.0f | %.3f s | %d/%d |"
                     % (value, mark, s["hits"], s["n"], s["mean"], s["ci95"], s["best"], s["worst"], s["std"],
                        s["gap"], s["gen_best"], s["time"], s["valid"], s["n"]))
    return lines + [""]


def main():
    if not os.path.exists(BINARY):
        sys.exit("Compila primero: g++ -O2 -std=c++17 att48_ga.cpp -o att48_ga")

    csv_rows, md = [], ["# Resultados del ajuste de parámetros (att48)", "",
                        "Generado por `python3 ajuste/ajuste.py`. 30 semillas (1–30) por configuración; "
                        "presupuesto `--gens %d --stall %d`. Óptimo: %d. Tiempo = CPU por corrida." % (BUDGET["gens"], BUDGET["stall"], OPTIMUM), ""]
    config = dict(BASE)

    def sweep(phase, factor, values, pick):
        rows = []
        for value in values:
            trial = {**config, factor: value}
            runs = run_config(pool, trial)
            for r in runs:
                csv_rows.append({"fase": phase, "config": label(trial), **r})
            rows.append((value, summarize(runs)))
            s = rows[-1][1]
            print("%s %-6s=%-5s optimo %2d/30  gap %.2f %%  cpu %.3f s"
                  % (phase, factor, value, s["hits"], s["gap"], s["time"]), flush=True)
        return rows, pick(rows)

    with ThreadPoolExecutor(max_workers=os.cpu_count()) as pool:
        md += ["## Fase A — AG puro (sin 2-opt, `--pls 0`)", "",
               "Base inicial: %s. Cada factor se fija en su mejor valor antes del siguiente." % label(BASE), ""]
        for factor, values in PHASE_A:
            rows, chosen = sweep("A", factor, values,
                                 lambda rows: min(rows, key=lambda r: (r[1]["gap"], r[1]["time"]))[0])
            config[factor] = chosen
            md += table("Factor `%s`" % factor, factor, rows, chosen)

        def pick_pls(rows):
            ok = [r for r in rows if r[1]["hits"] >= MIN_HITS]
            return (min(ok, key=lambda r: r[0]) if ok
                    else max(rows, key=lambda r: (r[1]["hits"], -r[1]["gap"])))[0]

        factor, values = PHASE_B
        md += ["## Fase B — AG memético (2-opt con probabilidad `pls`)", "",
               "Parámetros de la fase A: %s. Criterio: menor `pls` con ≥ %d/30 corridas en el óptimo."
               % (label({k: v for k, v in config.items() if k != "pls"}), MIN_HITS), ""]
        rows, chosen = sweep("B", factor, values, pick_pls)
        config[factor] = chosen
        md += table("Factor `pls`", factor, rows, chosen)

        md += ["## Fase C — Validación fuera de muestra", "",
               "La configuración final, con %d semillas nuevas (%d–%d) que no participaron en el ajuste."
               % (len(VALIDATION_SEEDS), VALIDATION_SEEDS[0], VALIDATION_SEEDS[-1]), ""]
        runs = run_config(pool, config, VALIDATION_SEEDS)
        for r in runs:
            csv_rows.append({"fase": "C", "config": label(config), **r})
        summary = summarize(runs)
        print("C final  optimo %2d/%d  gap %.4f %%" % (summary["hits"], summary["n"], summary["gap"]))
        md += table("Configuración final", "pls", [(config["pls"], summary)], None)

    md += ["## Configuración final", "", "`%s`" % label(config), ""]

    with open(os.path.join(OUT_DIR, "resultados.csv"), "w", newline="") as f:
        writer = csv.DictWriter(f, fieldnames=["fase", "config", "seed", "best", "gen_best",
                                               "gens", "time", "valido"])
        writer.writeheader()
        writer.writerows(csv_rows)
    with open(os.path.join(OUT_DIR, "resultados.md"), "w") as f:
        f.write("\n".join(md))
    print("Configuracion final:", label(config))


if __name__ == "__main__":
    main()
