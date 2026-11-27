"""
Guarda el log serie de la demo (Wokwi) y comprueba los criterios C1 a C5 de
docs/diseno.md (sección 8).

Requisitos: wokwi.toml con rfc2217ServerPort = 4000 y pyserial (incluido en el
Python de ESP-IDF).

Uso:
  1. En una terminal, dentro de demo_heap:
       C:\\Espressif\\tools\\python\\v6.0\\venv\\Scripts\\python.exe guardar_log.py --etiqueta prueba1
  2. En VS Code: Wokwi: Start Simulator.
  3. Se detiene solo con "FIN DE LA DEMO" (o con Ctrl+C).
     Quedan en logs/:
       log_AAAAMMDD_HHMMSS_<etiqueta>.txt          log completo + resumen al final
       log_AAAAMMDD_HHMMSS_<etiqueta>_monitor.csv  líneas CSV de tMonitor
       log_AAAAMMDD_HHMMSS_<etiqueta>_reserva.csv  líneas RESERVA

Analizar logs ya guardados (sin conectar):
  python guardar_log.py --analizar logs/log_A.txt
  python guardar_log.py --analizar logs/log_A.txt logs/log_B.txt   (C5 compara las dos corridas)
"""

import argparse
import re
import sys
import time
from datetime import datetime
from pathlib import Path

CABECERA_MONITOR = "tick,escenario,libre,mayor,minimo,F,fallos,perdidos,hwm"
CABECERA_RESERVA = "tick,escenario,X,libre,mayor,libre_reg,huecos_reg,resultado"

PAT_MONITOR = re.compile(r"^(\d+),([AB]),(\d+),(\d+),(\d+),([\d.]+),(\d+),(\d+),(\d+)$")
PAT_RESERVA = re.compile(r"^RESERVA,(\d+),([AB]),(\d+),(\d+),(\d+),(\d+),(\d+),(OK|FALLO)$")
PAT_ESCENARIO = re.compile(r"^ESCENARIO,([AB]),inicio,(\d+),(\d+),([\d.]+)$")
PAT_SEMILLA = re.compile(r"^SEMILLA,(\d+),suma100,(\d+)$")
PAT_LIMPIEZA = re.compile(r"^LIMPIEZA,A,(\d+),(\d+)$")
PAT_RESUMEN = re.compile(r"^RESUMEN,([AB]),(\d+),([\d.]+),(\d+),(\d+),(\d+)(?:,(\d+))?$")
PAT_TOTALES = re.compile(r"^\s+free (\d+) allocated \d+ min_free \d+ largest_free_block (\d+)")
FIN = "FIN DE LA DEMO"

# C2: muestras del monitor que pueden coincidir con la sonda reteniendo X.
# La sonda imprime RESERVA después de liberar X, así que se toleran las
# muestras tomadas en [tick_reserva - VENTANA_ANTES, tick_reserva + VENTANA_DESPUES].
VENTANA_ANTES = 50
VENTANA_DESPUES = 1000
HWM_MINIMO = 512   # C4
# C1 (rev. 27/11, diseno.md 12.1): margen frente a la capacidad de la región y al
# redondeo de TLSF (subclases de 4096 B entre 64 y 128 KiB).
MARGEN_M = 8192


class Analizador:
    def __init__(self):
        self.monitor = []      # (tick, esc, libre, mayor, minimo, F, fallos, perdidos, hwm)
        self.reservas = []     # (tick, esc, X, libre, mayor, libre_reg, huecos_reg, ok)
        self.inicio = {}       # esc -> (libre, mayor, F0)
        self.semillas = []     # suma100 por escenario, en orden de aparición
        self.limpieza = None   # (libre, mayor)
        self.resumen = {}      # esc -> dict
        self.totales_arranque = None   # (free, largest) de heap_caps_print_heap_info
        self.en_totales = False
        self.reinicios = 0
        self.fin = False
        self.params = {}     # parámetros con que se compiló (1.ª línea del firmware)

    def linea(self, texto):
        t = texto.strip()
        if texto.strip() == "Totals:":
            self.en_totales = True
            return
        if self.en_totales:
            self.en_totales = False
            m = PAT_TOTALES.match(texto)
            if m and self.totales_arranque is None:
                self.totales_arranque = (int(m.group(1)), int(m.group(2)))
        if t.startswith("rst:") or "Guru Meditation" in t:
            self.reinicios += 1
        if t.startswith("ESP-IDF ") and "X_RESERVA=" in t and not self.params:
            self.params = dict(re.findall(r"(\w+)=([\w.]+)", t))
        if t == FIN:
            self.fin = True
        m = PAT_MONITOR.match(t)
        if m:
            g = m.groups()
            self.monitor.append((int(g[0]), g[1], int(g[2]), int(g[3]), int(g[4]),
                                 float(g[5]), int(g[6]), int(g[7]), int(g[8])))
            return
        m = PAT_RESERVA.match(t)
        if m:
            g = m.groups()
            self.reservas.append((int(g[0]), g[1], int(g[2]), int(g[3]), int(g[4]),
                                  int(g[5]), int(g[6]), g[7] == "OK"))
            return
        m = PAT_ESCENARIO.match(t)
        if m:
            self.inicio[m.group(1)] = (int(m.group(2)), int(m.group(3)), float(m.group(4)))
            return
        m = PAT_SEMILLA.match(t)
        if m:
            self.semillas.append(int(m.group(2)))
            return
        m = PAT_LIMPIEZA.match(t)
        if m:
            self.limpieza = (int(m.group(1)), int(m.group(2)))
            return
        m = PAT_RESUMEN.match(t)
        if m:
            g = m.groups()
            self.resumen[g[0]] = {
                "mayor_min": int(g[1]), "F_max": float(g[2]), "fallos": int(g[3]),
                "perdidos": int(g[4]), "hwm_min": int(g[5]),
                "desbordes_ret": int(g[6]) if g[6] is not None else None,
            }

    # ------------------------------------------------------------------ criterios
    def c1(self):
        """C1 vigente (rev. 27/11, diseno.md 12.3): criterio contrafactual exacto.
        Una reserva de A falla por fragmentación si, con toda la memoria libre de la región
        principal unida en un solo bloque, TLSF sí podría servirla:
            FALLO  y  mayor < X <= fit_tlsf(libre_reg).
        Se informa también el criterio anterior (margen M), solo como referencia."""
        a = [r for r in self.reservas if r[1] == "A"]
        if not a:
            return None, "sin líneas RESERVA de A"
        # r = (tick, esc, X, libre, mayor, libre_reg, huecos_reg, ok)
        fallos = [r for r in a if not r[7]]
        evid = [r for r in fallos if r[4] < r[2] <= fit_tlsf(r[5])]
        por_capacidad = [r for r in fallos if r[2] > fit_tlsf(r[5])]
        con_m = [r for r in fallos if r[5] >= r[2] + MARGEN_M and r[6] >= MARGEN_M]
        detalle = (f"{len(a)} reservas en A, {len(fallos)} fallidas: {len(evid)} por fragmentación "
                   f"(mayor < X <= fit(libre_reg)), {len(por_capacidad)} por capacidad "
                   f"(X > fit(libre_reg)). huecos_reg máx={max(r[6] for r in a)} B. "
                   f"[Referencia, criterio anterior con M={MARGEN_M} B: {len(con_m)} cumplen]")
        if evid:
            r = evid[0]
            detalle += (f". Evidencia: RESERVA tick={r[0]} X={r[2]} mayor={r[4]} "
                        f"libre_reg={r[5]} (fit={fit_tlsf(r[5])}) huecos_reg={r[6]}")
        return bool(evid), detalle

    def c2(self):
        """En B, libre y mayor no bajan respecto a la línea inicio de B."""
        if "B" not in self.inicio:
            return None, "sin línea ESCENARIO,B,inicio"
        libre0, mayor0, _ = self.inicio["B"]
        ticks_res = [r[0] for r in self.reservas if r[1] == "B"]
        b = [m for m in self.monitor if m[1] == "B"]
        if not b:
            return None, "sin líneas CSV de B"
        tolerados, violaciones = 0, []
        for m in b:
            if m[2] < libre0 or m[3] < mayor0:
                if any(t - VENTANA_ANTES <= m[0] <= t + VENTANA_DESPUES for t in ticks_res):
                    tolerados += 1
                else:
                    violaciones.append(m)
        detalle = (f"{len(b)} muestras de B; inicio libre={libre0} mayor={mayor0}; "
                   f"bajadas toleradas (sonda reteniendo X)={tolerados}; violaciones={len(violaciones)}")
        if violaciones:
            v = violaciones[0]
            detalle += f". Primera violación: tick={v[0]} libre={v[2]} mayor={v[3]}"
        return not violaciones, detalle

    def c3(self):
        r = self.resumen.get("B")
        if r is None:
            return None, "sin RESUMEN de B"
        ok = r["fallos"] == 0 and r["perdidos"] == 0
        return ok, f"B: fallos={r['fallos']} perdidos={r['perdidos']}"

    def c4(self):
        if not self.resumen:
            return None, "sin líneas RESUMEN"
        partes = [f"{e}: hwm_min={r['hwm_min']} B" for e, r in sorted(self.resumen.items())]
        ok = all(r["hwm_min"] >= HWM_MINIMO for r in self.resumen.values())
        return ok, "; ".join(partes) + f" (mínimo exigido {HWM_MINIMO} B)"


def comprobar_c5(analizadores, nombres):
    """Dos corridas dan el mismo suma100 Y la misma secuencia de RESERVA y del monitor
    (diseno.md, 12.2)."""
    if len(analizadores) < 2:
        a = analizadores[0]
        if not a.semillas:
            return None, "sin línea SEMILLA"
        return None, (f"suma100={a.semillas} (para C5 hay que comparar dos corridas: "
                      f"--analizar log1 log2)")
    ref, ref_n = analizadores[0], Path(nombres[0]).name
    partes, ok = [], True
    for a, n in zip(analizadores[1:], nombres[1:]):
        n = Path(n).name
        sem = tuple(a.semillas) == tuple(ref.semillas) and len(ref.semillas) > 0
        res = a.reservas == ref.reservas and len(ref.reservas) > 0
        mon = a.monitor == ref.monitor and len(ref.monitor) > 0
        ok = ok and sem and res and mon
        dif = ""
        if not res:
            k = next((i for i, (x, y) in enumerate(zip(ref.reservas, a.reservas)) if x != y),
                     min(len(ref.reservas), len(a.reservas)))
            dif = f" (primera RESERVA distinta: n.º {k + 1})"
        partes.append(f"{ref_n} vs {n}: suma100 {'igual' if sem else 'DISTINTA'}, "
                      f"RESERVA {len(ref.reservas)}/{len(a.reservas)} "
                      f"{'idénticas' if res else 'DISTINTAS' + dif}, monitor "
                      f"{len(ref.monitor)}/{len(a.monitor)} {'idénticas' if mon else 'DISTINTAS'}")
    return ok, "; ".join(partes)


def fit_tlsf(size):
    """Tamaño que TLSF garantiza poder reservar con un bloque libre de 'size' bytes.
    Réplica de tlsf_fit_size() (ESP-IDF v6.0, components/heap/tlsf/tlsf.c:246) para
    regiones de hasta 256 KiB, donde sl_index_count = 16 (tlsf.c:45-50): se redondea
    hacia abajo al intervalo de su subclase = 2^floor(log2(size)) / 16."""
    if size <= 0:
        return 0
    intervalo = (1 << (size.bit_length() - 1)) // 16
    return size & ~(intervalo - 1)


def siguiente_palanca(a):
    """Qué palanca toca según los parámetros con que realmente se compiló el log."""
    p = a.params
    if not p:
        return "No se ven los parámetros del firmware: revisar que el log esté completo."
    vl, r = int(p.get("VIDA_LARGA_CADA", "0")), int(p.get("R", "8"))
    if vl == 0:
        return "Siguiente palanca registrada: 2 (VIDA_LARGA_CADA = 16)."
    if r < 16:
        return "Siguiente palanca registrada: 3 (RETENCION_MAX = 16)."
    return ("Las tres palancas registradas ya están aplicadas (VL=%d, R=%d): no queda palanca "
            "registrada -> decisión del estudiante (PASOS_FASE5.md, paso 4)." % (vl, r))


def contrafactual(a, paso=512):
    """ANÁLISIS INFORMATIVO (no es el C1 vigente): criterio contrafactual exacto.
    Una reserva de X falla por fragmentación si, con toda la memoria libre de la región
    unida en un solo bloque, TLSF sí podría servirla:  mayor < X <= fit_tlsf(libre_reg).
    Cuenta, para cada X candidato, cuántas reservas de A lo cumplirían."""
    a_res = [r for r in a.reservas if r[1] == "A"]
    techo_b = fit_tlsf(a.inicio["B"][1]) if "B" in a.inicio else None
    lo = min(r[4] for r in a_res) + 1
    hi = max(fit_tlsf(r[5]) for r in a_res)
    rango = []
    for x in range(lo - lo % paso + paso, hi + 1, paso):
        if techo_b is not None and x >= techo_b:
            continue
        n = sum(1 for r in a_res if r[4] < x <= fit_tlsf(r[5]))
        rango.append((n, x))
    if not rango or max(n for n, _ in rango) == 0:
        return "[Informativo] Contrafactual: ningún X fallaría por fragmentación con estos datos."
    m = max(n for n, _ in rango)
    xs = [x for n, x in rango if n == m]
    ejemplos = [r for r in a_res if r[4] < xs[len(xs) // 2] <= fit_tlsf(r[5])][:3]
    det = "; ".join(f"tick {r[0]}: mayor={r[4]} libre_reg={r[5]} (fit={fit_tlsf(r[5])}) huecos={r[6]}"
                    for r in ejemplos)
    return (f"[Informativo, NO es el C1 vigente] Contrafactual exacto (mayor < X <= fit(libre_reg)): "
            f"con X en {xs[0]}..{xs[-1]} B fallarían por fragmentación {m} de {len(a_res)} reservas "
            f"(límite B: X < {techo_b}). Ej.: {det}")


def sugerir_x(a, paso=1024):
    """Calibración (Fase 5, palanca 1). Para cada X candidato cuenta las reservas de A
    en las que una reserva de X habría fallado CON evidencia de C1:
        mayor < X  y  X <= libre_reg - M  y  huecos_reg >= M.
    En B, X debe quedar por debajo del bloque mayor del inicio, con margen M.
    Es una estimación: cambiar X altera un poco el propio heap, así que el X
    elegido se confirma con una corrida nueva."""
    a_res = [r for r in a.reservas if r[1] == "A"]
    if not a_res:
        return "sin líneas RESERVA de A"
    validas = [r for r in a_res if r[6] >= MARGEN_M]
    lineas = [f"Reservas de A con huecos_reg >= M ({MARGEN_M} B): {len(validas)} de {len(a_res)}"]
    if not validas:
        lineas.append("Ningún X puede cumplir C1 (margen M) con estos datos: los huecos no alcanzan M.")
        lineas.append(siguiente_palanca(a))
        lineas.append(contrafactual(a))
        return "\n".join(lineas)
    techo_b = a.inicio["B"][1] - MARGEN_M if "B" in a.inicio else None
    lo = min(r[4] for r in validas) + 1
    hi = max(r[5] - MARGEN_M for r in validas)
    candidatos = []
    for x in range(lo - lo % paso + paso, hi + 1, paso):
        if techo_b is not None and x > techo_b:
            continue
        n = sum(1 for r in validas if r[4] < x <= r[5] - MARGEN_M)
        candidatos.append((n, x))
    if not candidatos:
        lineas.append("Ningún X cabe en la ventana respetando el límite de B.")
        return "\n".join(lineas)
    mejor_n = max(c[0] for c in candidatos)
    mejores = [x for n, x in candidatos if n == mejor_n]
    x_sug = mejores[len(mejores) // 2]   # el centro del rango óptimo: más margen a ambos lados
    lineas.append(f"Límite por B: X <= {techo_b} B" if techo_b else "Sin datos de B")
    lineas.append(f"X candidatos con más reservas que prueban C1 ({mejor_n}): "
                  f"{mejores[0]}..{mejores[-1]} B -> sugerido X_RESERVA = {x_sug}")
    return "\n".join(lineas)


def texto_resultado(ok):
    return {True: "CUMPLE", False: "NO CUMPLE", None: "SIN DATOS"}[ok]


def resumen(analizadores, nombres):
    a = analizadores[0]
    r = ["", "===== RESUMEN DE VERIFICACION (docs/diseno.md, sección 8) =====",
         "Archivo(s): " + ", ".join(str(n) for n in nombres)]
    if a.params:
        r.append("Parámetros compilados: " + " ".join(f"{k}={v}" for k, v in a.params.items()))
    else:
        r.append("Parámetros compilados: (no se vio la línea de arranque; ¿log incompleto?)")
    r.append(f"Demo completa (FIN DE LA DEMO): {'sí' if a.fin else 'NO'}; "
             f"arranques/fallos (rst: o Guru Meditation): {a.reinicios} (1 = arranque normal)")
    if a.totales_arranque:
        r.append(f"Heap al arrancar: libre={a.totales_arranque[0]} B, "
                 f"mayor={a.totales_arranque[1]} B")
    for e, (libre, mayor, f0) in sorted(a.inicio.items()):
        r.append(f"Inicio {e}: libre={libre} B, mayor={mayor} B, F0={f0:.3f}")
    if a.limpieza:
        txt = f"Limpieza de A: libre={a.limpieza[0]} B, mayor={a.limpieza[1]} B"
        if a.totales_arranque:
            dif = a.totales_arranque[0] - a.limpieza[0]
            txt += f" (diferencia con el arranque: {dif} B; > 0 indica memoria no liberada)"
        r.append(txt)
    for e, d in sorted(a.resumen.items()):
        r.append(f"RESUMEN {e}: " + ", ".join(f"{k}={v}" for k, v in d.items()))
    for nombre, fn in (("C1", a.c1), ("C2", a.c2), ("C3", a.c3), ("C4", a.c4)):
        ok, det = fn()
        r.append(f"{nombre} {texto_resultado(ok)}: {det}")
    ok, det = comprobar_c5(analizadores, nombres)
    r.append(f"C5 {texto_resultado(ok)}: {det}")
    r.append("C6 se comprueba aparte: compilación sin advertencias y búsqueda de palabras clave.")
    return "\n".join(r)


def exportar_csv(a, base):
    with open(f"{base}_monitor.csv", "w", encoding="utf-8") as f:
        f.write(CABECERA_MONITOR + "\n")
        for m in a.monitor:
            f.write(",".join(str(x) if not isinstance(x, float) else f"{x:.3f}" for x in m) + "\n")
    with open(f"{base}_reserva.csv", "w", encoding="utf-8") as f:
        f.write(CABECERA_RESERVA + "\n")
        for r in a.reservas:
            f.write(",".join(str(x) for x in r[:7]) + ("," + ("OK" if r[7] else "FALLO")) + "\n")


def analizar_archivo(ruta):
    a = Analizador()
    with open(ruta, encoding="utf-8", errors="replace") as f:
        for linea in f:
            if linea.startswith("===== RESUMEN DE VERIFICACION"):
                break
            a.linea(linea.rstrip("\r\n"))
    return a


def conectar(url):
    import serial
    print(f"Esperando la simulación en {url} ... (Ctrl+C para cancelar)")
    intentos = 0
    try:
        while True:
            try:
                return serial.serial_for_url(url, baudrate=115200, timeout=0.5)
            except (serial.SerialException, OSError):
                intentos += 1
                if intentos % 5 == 0:
                    print(f"  ...sin conexión ({intentos} s). ¿Está corriendo Wokwi con "
                          "rfc2217ServerPort = 4000?")
            time.sleep(1)
    except KeyboardInterrupt:
        print("Cancelado.")
        sys.exit(1)


def capturar(url, etiqueta):
    carpeta = Path(__file__).parent / "logs"
    carpeta.mkdir(exist_ok=True)
    sufijo = f"_{etiqueta}" if etiqueta else ""
    archivo = carpeta / f"log_{datetime.now():%Y%m%d_%H%M%S}{sufijo}.txt"
    puerto = conectar(url)
    print(f"Conectado. Guardando en {archivo}")
    a = Analizador()
    pendiente = ""
    with open(archivo, "w", encoding="utf-8") as f:
        try:
            while not a.fin:
                datos = puerto.read(1024)
                if not datos:
                    continue
                pendiente += datos.decode("utf-8", errors="replace")
                *completas, pendiente = pendiente.split("\n")
                for linea in completas:
                    linea = linea.rstrip("\r")
                    f.write(linea + "\n")
                    print(linea)
                    a.linea(linea)
                f.flush()
        except KeyboardInterrupt:
            print("Detenido con Ctrl+C.")
        finally:
            puerto.close()
            texto = resumen([a], [archivo])
            f.write(texto + "\n")
            print(texto)
    exportar_csv(a, str(archivo.with_suffix("")))
    print(f"CSV: {archivo.with_suffix('')}_monitor.csv y _reserva.csv")


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--url", default="rfc2217://localhost:4000")
    p.add_argument("--etiqueta", default="", help="texto que se agrega al nombre del log")
    p.add_argument("--analizar", nargs="+", metavar="LOG",
                   help="no conecta: analiza uno o más logs ya guardados")
    p.add_argument("--sugerir-x", metavar="LOG",
                   help="calibración: sugiere X_RESERVA a partir de un log (Fase 5)")
    args = p.parse_args()

    if args.sugerir_x:
        print(sugerir_x(analizar_archivo(args.sugerir_x)))
        return 0

    if args.analizar:
        analizadores = [analizar_archivo(r) for r in args.analizar]
        print(resumen(analizadores, args.analizar))
        for ruta, a in zip(args.analizar, analizadores):
            exportar_csv(a, str(Path(ruta).with_suffix("")))
        return 0

    capturar(args.url, args.etiqueta)
    return 0


if __name__ == "__main__":
    sys.exit(main())
