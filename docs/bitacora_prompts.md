# Bitácora de prompts y uso crítico de la IA

Herramienta: Claude Code (modelo Claude Opus 5.5) en VS Code. Cada entrada registra qué se pidió, qué entregó la IA, qué se verificó y qué errores se detectaron y corrigieron.

## Entrada 1 — Fase 1: preparación del entorno (21/11/2026)

**Prompt:** "Ocupo llevar a cabo este proyecto [guía], para el cual está planteado el siguiente plan [plan Tema 3]… primero será necesario empezar el plan de trabajo."

**Qué entregó la IA:**
- La estructura del proyecto ESP-IDF (`CMakeLists.txt`, `sdkconfig.defaults`, `wokwi.toml`).
- La copia del `diagram.json` del curso.
- Un `main.c` de **prueba de entorno**: métricas de heap y una mini prueba de huecos de 4 KB. No es el código de la demostración, que se pedirá después del commit de `docs/diseno.md`.
- `docs/fase1_entorno.md` y `PASOS_FASE1.md`.

**Verificación:** compilación con 0 advertencias. El estudiante ejecutó la prueba en Wokwi siguiendo `PASOS_FASE1.md` (`logs/fase1_prueba.txt`).

**Errores o supuestos de la IA detectados:**

| # | Error o supuesto | Cómo se detectó | Corrección |
| --- | --- | --- | --- |
| 1 | La IA detectó que el entorno tiene ESP-IDF v6.0 y no v5.x como pide la guía. Siguió con v6.0 sin preguntar | Revisión del informe de la IA | Se mantiene v6.0, igual que en la Práctica 5, y se declara como desviación (`diseno.md`, sección 10) |
| 2 | La IA supuso, sin verificarlo, que el `diagram.json` de la Práctica 5 era el `hardware/diagram.json` del curso | El estudiante preguntó si la guía lo pedía o si la IA lo había asumido | El estudiante confirmó que sí es el circuito del curso |
| 3 | La IA predijo "F cercano a 0" en la etapa `inicio` | La medición en Wokwi dio F₀ = 0.434: el heap está repartido en cuatro regiones no contiguas | La métrica principal pasa a ser `mayor` frente a X, y F se reporta como ΔF = F − F₀ (`diseno.md`, sección 2) |
| 4 | La IA afirmó primero que el pool solo bajaba el heap en el escenario B | La propia IA lo revisó: el pool en `.bss` existe durante todo el firmware | Corregido en `fase1_entorno.md`. Además, el mapa del enlazador (`_heap_start = _bss_end`) mostró que el pool achica la región grande del heap, lo que limita a X (`diseno.md`, sección 4) |
| 5 | El plan decía "verificar que `multi_heap` usa TLSF" | Se revisó `components/heap/multi_heap.c` de v6.0 (`#include "tlsf.h"`) | Confirmado; ya se puede afirmar en el marco teórico |

## Entrada 2 — Fase 3: diseño de la demostración (22/11/2026)

**Prompt:** "…revisa la guía, el punto 3 es el que estamos trabajando, y el plan de trabajo… de manera que continuemos por el camino que mejor se ajuste a lo solicitado."

**Qué entregó la IA:** un borrador de `docs/diseno.md` basado en la tabla del plan y ajustado con los hallazgos de la Fase 1. Los cambios respecto al plan son:
- Colas estáticas en los dos escenarios.
- Línea `RESERVA` con `libre` y `mayor` medidos justo antes de cada `malloc(X)`.
- Columna `perdidos`.
- Línea `SEMILLA` para comprobar C5.
- Restricción sobre X.
- Palancas de calibración fijadas de antemano.

**Revisión del estudiante (22/11/2026):** se marcaron las decisiones D1 a D13 de la sección 0. Se aceptaron todas menos D4, que el estudiante dejó abierta para analizar si R cambiaba los resultados y si el diseño se alejaba de lo que pide la guía.

**Error de diseño detectado gracias a esa revisión:** el análisis de D4 (sección 11 de `diseno.md`) mostró que el C1 propuesto por la IA (`libre > X` y `mayor < X`) **no demostraba fragmentación**. `libre` suma cuatro regiones no contiguas, así que C1 podía cumplirse con los mensajes contiguos y sin ningún hueco. El defecto estaba en el diseño de la IA, que el estudiante ya había aceptado, y lo destapó la pregunta del estudiante.

**Corrección aceptada por el estudiante:**
1. Medir `libre_reg` y `huecos_reg` en la región principal con `heap_caps_walk()` (se comprobó que existe en v6.0, en `esp_heap_caps.h`).
2. Reformular C1 como `libre_reg > X > mayor`.
3. Cambiar el orden de las palancas a X → vida larga → R = 16.
4. Mantener R = 8.

Se revisaron D9 y D12. Todos los parámetros pasan a ser `#define`.

## Entradas siguientes

Para la Fase 4, se copia la especificación entregada a la IA tal cual, el código recibido, el resultado del checklist (comportamiento en Wokwi y búsqueda de palabras clave) y cada error con su corrección.
