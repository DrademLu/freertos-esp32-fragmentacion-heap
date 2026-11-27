# Fase 5: resultados de la calibración y corridas finales (27/11/2026)

Fuente: `guardar_log.py --analizar logs/log_20261127_114439_f5_final1.txt logs/log_20261127_114838_f5_final2.txt`. Son los valores que usan el informe (`Proyecto_F_DE`) y la presentación (`Presentacion/presentacion.html`).

## Parámetros finales

`X_RESERVA` = 112 640 B · `VIDA_LARGA_CADA` = 16 · `VIDA_LARGA_CICLOS` = 100 · `RETENCION_MAX` = 16 · `POOL_N` = 24 × 1024 B · periodo 50 ms · 60 s por escenario.

## Recorrido de las palancas (criterio contrafactual con el mejor X de cada corrida)

| Corrida | Parámetros | huecos_reg máx | Fallos por fragmentación (mejor X) | Rango de X |
| --- | --- | --- | --- | --- |
| `20261122_150943_f4_prueba1` | R=8, VL=0 | 2 560 B | 1 de 12 | 119 296–122 880 B |
| `20261127_112924_f5_vl16_r8` | R=8, VL=16 | 3 660 B | 6 de 12 | 115 200–118 784 B |
| `20261127_111609_f5_vl16_r16_obs` | R=16, VL=16 | 4 892 B | 9 de 12 | 111 104–114 688 B |
| **`f5_final1` / `f5_final2`** | **X=112640**, R=16, VL=16 | 4 892 B | **9 de 9 fallos** (0 por capacidad) | — |

Cambiar X no alteró el heap: las líneas `RESERVA` de la corrida final tienen los mismos `libre`, `mayor`, `libre_reg` y `huecos_reg` que la `111609`, y solo cambia el resultado OK/FALLO. La razón es que un `malloc` fallido no reserva nada, y uno exitoso se libera de inmediato.

## Criterios C1 a C6 (corridas finales)

| # | Resultado | Evidencia |
| --- | --- | --- |
| C1 | CUMPLE | 9 fallos, los 9 con `mayor < X ≤ fit(libre_reg)`. Ejemplo: `RESERVA,10091,A,112640,246520,110592,118596,4892,FALLO` → fit(118 596) = 114 688 ≥ X, y mayor = 110 592 < X |
| C2 | CUMPLE | 60 muestras de B, 0 bajadas; `libre` = 266 020 B y `mayor` = 131 072 B constantes |
| C3 | CUMPLE | B: 0 fallos, 0 mensajes perdidos, 0 desbordes de retenidos |
| C4 | CUMPLE | `hwm_min`: A = 2 056 B, B = 1 964 B (≥ 512 B) |
| C5 | CUMPLE | `suma100` = 52 374 en ambas; 24/24 `RESERVA` y 120/120 líneas del monitor idénticas |
| C6 | CUMPLE | 0 advertencias (Fase 4; desde entonces solo cambiaron `#define` y comentarios); checklist de palabras clave en la Entrada 3 de la bitácora |

## Otros valores para el informe

| Medida | Valor |
| --- | --- |
| Heap al arrancar (libre / mayor) | 266 020 / 131 072 B |
| Inicio de A (libre / mayor / F₀) | 253 284 / 122 880 B / 0.515 |
| Inicio de B (libre / mayor / F₀) | 266 020 / 131 072 B / 0.507 |
| `mayor` en A | entre 110 592 y 118 784 B (mínimo 110 592) |
| F máximo en A / ΔF máximo | 0.553 / 0.038 |
| `LIMPIEZA,A` | 266 020 / 131 072 B, igual al arranque (0 B perdidos) |
| Costo de B | pool 24 576 B + pilas estáticas 12 288 B; aprovechamiento medio 51.6 % |

## Figuras

Generadas con `python graficas.py logs/log_20261127_114439_f5_final1.txt --salida ../Proyecto_F_DE/Figuras`: `heap_mayor.png`, `heap_huecos.png` (las × marcan los fallos por fragmentación) y `heap_deltaf.png`.

Pendiente del estudiante: captura de Wokwi con una línea `RESERVA,...,A,...,FALLO` de la corrida final → `docs/capturas/f5_reserva_fallo.png`.
