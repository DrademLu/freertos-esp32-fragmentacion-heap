"""
Genera las figuras del informe a partir de un log de la demo (Fase 5).

Usa el mismo analizador que guardar_log.py, así que las cifras de las figuras
salen del mismo log que se verifica con C1 a C5.

Requisitos: matplotlib (el Python del sistema; el de ESP-IDF no lo trae).
Uso:
  python graficas.py logs/log_AAAAMMDD_HHMMSS_<etiqueta>.txt
  python graficas.py logs/log_... --salida ../Proyecto_F_DE/Figuras

Figuras (PNG, 300 dpi, ancho de una columna IEEE):
  heap_mayor.png   bloque libre mayor en el tiempo, A y B, con X y las reservas
  heap_deltaf.png  ΔF = F − F0 en el tiempo, A y B
  heap_huecos.png  huecos_reg en cada reserva grande, A y B; × = falló por fragmentación (C1)
"""

import argparse
from pathlib import Path

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt

from guardar_log import analizar_archivo, fit_tlsf

# Paleta validada (dataviz, validate_palette.js: CVD ΔE 26.6, normal 35.2).
# El naranja queda < 3:1 sobre blanco: por eso cada serie lleva etiqueta
# directa y un estilo de línea/marcador distinto (también sirve en gris).
AZUL = "#257de0"     # escenario A
NARANJA = "#f47230"  # escenario B
TINTA = "#333333"    # texto y referencias (X, M)
REJILLA = "#e6e6e6"

ANCHO_COL = 3.5      # pulgadas: una columna IEEE


def estilo():
    plt.rcParams.update({
        "font.size": 8, "axes.titlesize": 8, "axes.labelsize": 8,
        "xtick.labelsize": 7, "ytick.labelsize": 7, "legend.fontsize": 7,
        "axes.edgecolor": "#999999", "axes.linewidth": 0.6,
        "axes.spines.top": False, "axes.spines.right": False,
        "axes.grid": True, "grid.color": REJILLA, "grid.linewidth": 0.5,
        "lines.linewidth": 1.4, "savefig.dpi": 300, "savefig.bbox": "tight",
        "text.color": TINTA, "axes.labelcolor": TINTA,
        "xtick.color": TINTA, "ytick.color": TINTA,
    })


def serie(a, esc):
    """Monitor del escenario: tiempo (s) desde el inicio del escenario."""
    m = [x for x in a.monitor if x[1] == esc]
    if not m:
        return None
    t0 = m[0][0] - 1000   # la 1.ª muestra llega 1 s después del inicio
    return m, t0


def fig_mayor(a, salida):
    fig, ejes = plt.subplots(1, 2, figsize=(ANCHO_COL * 2, 2.2), sharey=True)
    x_res = None
    for ax, esc, color, ls in ((ejes[0], "A", AZUL, "-"), (ejes[1], "B", NARANJA, "--")):
        s = serie(a, esc)
        if s is None:
            ax.set_title(f"Escenario {esc}: sin datos")
            continue
        m, t0 = s
        t = [(x[0] - t0) / 1000 for x in m]
        ax.plot(t, [x[3] / 1024 for x in m], color=color, ls=ls, label="bloque libre mayor")
        res = [r for r in a.reservas if r[1] == esc]
        if res:
            x_res = res[0][2]
            tr = [(r[0] - t0) / 1000 for r in res]
            ax.scatter(tr, [r[5] / 1024 for r in res], s=14, marker="o", facecolor="white",
                       edgecolor=TINTA, linewidth=0.8, zorder=3, label="libre en la región")
            fallos = [(ti, r[4] / 1024) for ti, r in zip(tr, res) if not r[7]]
            if fallos:
                ax.scatter(*zip(*fallos), s=22, marker="x", color=TINTA, linewidth=1.0,
                           zorder=4, label="reserva de X fallida")
            # X va en la leyenda: una etiqueta sobre la línea chocaba con los datos de A.
            ax.axhline(x_res / 1024, color=TINTA, lw=0.8, ls=":",
                       label=f"X = {x_res / 1024:.1f} KiB (reserva grande)")
        ax.set_title(f"Escenario {esc} ({'malloc/free' if esc == 'A' else 'pool estático'})")
        ax.set_xlabel("Tiempo (s)")
    ejes[0].set_ylabel("Memoria (KiB)")
    # Leyenda fuera del área de datos, debajo de los dos paneles.
    manejadores, etiquetas = ejes[0].get_legend_handles_labels()
    fig.tight_layout(rect=(0, 0.1, 1, 1))
    fig.legend(manejadores, etiquetas, loc="lower center", ncol=4, frameon=False)
    fig.savefig(salida / "heap_mayor.png")
    plt.close(fig)


def fig_deltaf(a, salida):
    fig, ax = plt.subplots(figsize=(ANCHO_COL, 2.0))
    for esc, color, ls in (("A", AZUL, "-"), ("B", NARANJA, "--")):
        s = serie(a, esc)
        if s is None or esc not in a.inicio:
            continue
        m, t0 = s
        f0 = a.inicio[esc][2]
        t = [(x[0] - t0) / 1000 for x in m]
        df = [x[5] - f0 for x in m]
        ax.plot(t, df, color=color, ls=ls)
        ax.annotate(f"{esc}", xy=(t[-1], df[-1]), xytext=(3, 0), textcoords="offset points",
                    va="center", fontsize=7, color=TINTA)
    ax.axhline(0, color="#999999", lw=0.6)
    ax.set_xlabel("Tiempo desde el inicio del escenario (s)")
    ax.set_ylabel(r"$\Delta F = F - F_0$")
    fig.tight_layout()
    fig.savefig(salida / "heap_deltaf.png")
    plt.close(fig)


def fig_huecos(a, salida):
    fig, ax = plt.subplots(figsize=(ANCHO_COL, 2.3))
    ancho = 0.4
    for k, (esc, color, rel) in enumerate((("A", AZUL, None), ("B", NARANJA, "////"))):
        res = [r for r in a.reservas if r[1] == esc]
        if not res:
            continue
        # Barras de altura 0: se dice en la leyenda para que no parezca un dato faltante.
        etiqueta = f"Escenario {esc}" + (" (0 B en todas)" if all(r[6] == 0 for r in res) else "")
        xs = [i + 1 + (k - 0.5) * ancho for i in range(len(res))]
        ax.bar(xs, [r[6] / 1024 for r in res], width=ancho - 0.05, color=color,
               hatch=rel, edgecolor="white", linewidth=0.5, label=etiqueta)
    # C1 vigente (diseno.md 12.3): se marcan las reservas de A que fallaron por fragmentación,
    # es decir, mayor < X <= fit(libre_reg). Ya no se dibuja el margen M (criterio anterior).
    res_a = [r for r in a.reservas if r[1] == "A"]
    frag = [(i + 1 - 0.5 * ancho, r[6] / 1024) for i, r in enumerate(res_a)
            if not r[7] and r[4] < r[2] <= fit_tlsf(r[5])]
    if frag:
        xs_f, ys_f = zip(*frag)
        ax.scatter(xs_f, [y + 0.35 for y in ys_f], marker="x", s=20, color=TINTA, linewidth=1.0,
                   zorder=3, label="falló por fragmentación")
    ax.set_xlabel("Reserva grande (n.º, cada 5 s)")
    ax.set_ylabel("Huecos en la región (KiB)")
    # Leyenda fuera del área de datos (debajo), para no tapar las barras.
    fig.tight_layout(rect=(0, 0.14, 1, 1))
    fig.legend(*ax.get_legend_handles_labels(), loc="lower center", ncol=3, frameon=False,
               fontsize=6.5)
    fig.savefig(salida / "heap_huecos.png")
    plt.close(fig)


def main():
    p = argparse.ArgumentParser(description=__doc__,
                                formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("log")
    p.add_argument("--salida", default=str(Path(__file__).parent / "logs" / "graficas"))
    args = p.parse_args()
    salida = Path(args.salida)
    salida.mkdir(parents=True, exist_ok=True)
    estilo()
    a = analizar_archivo(args.log)
    fig_mayor(a, salida)
    fig_deltaf(a, salida)
    fig_huecos(a, salida)
    print(f"Figuras en {salida}: heap_mayor.png, heap_deltaf.png, heap_huecos.png")


if __name__ == "__main__":
    main()
