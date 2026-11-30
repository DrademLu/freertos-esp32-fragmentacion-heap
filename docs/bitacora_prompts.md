# Bitácora de prompts y uso crítico de la IA

Herramienta: Claude Code (modelo Claude Opus 5.5) en VS Code. Cada entrada registra qué se pidió, qué entregó la IA, qué se verificó y qué errores se detectaron y corrigieron.

**Cómo leer los prompts.** El campo **Prompt literal** transcribe lo que el estudiante escribió en la conversación, sin retoques; algunos se resumen y así se indica. Varios de esos mensajes son breves porque se apoyaban en documentos ya entregados a la IA (la guía, el plan, `diseno.md` o los logs). Para que el requerimiento se entienda sin la conversación, el campo **Requerimiento técnico** lo expresa en términos técnicos: entradas, restricciones y salidas esperadas. Esa reformulación se redactó el 30/11/2026, a partir de lo que efectivamente se pidió y de los documentos adjuntos; **no es el texto que recibió la IA**. La única excepción es la Entrada 3, cuyo prompt literal ya es la especificación técnica completa.

**Recuento de errores o supuestos de la IA (al 28/11/2026): 13.** No se cuentan las verificaciones ni las decisiones aceptadas.

| Entrada | Errores o supuestos | Cuáles |
| --- | --- | --- |
| 1 (Fase 1) | 4 | Versión de ESP-IDF asumida; circuito supuesto sin verificar; predicción F ≈ 0 (medido 0.434); afirmación de que el pool solo afectaba a B |
| 2 (Fase 3) | 1 | El primer C1 no distinguía la fragmentación de la división en regiones |
| 3 (Fase 4) | 4 | Patrones del checklist con falsos positivos; C1 con falso positivo (redondeo de TLSF); estimación de memoria sin las pilas estáticas; faltaba la etiqueta [D1]. El uso de `esperar_periodo` se aceptó (no es error) |
| 4 (criterios) | 1 | Leyenda de la figura encima de los datos |
| 5 (Fase 5) | 3 | `--sugerir-x` con un consejo fijo; el script no registraba los parámetros del log; la predicción de que la vida larga bastaba para alcanzar M |

## Entrada 1 — Fase 1: preparación del entorno (21/11/2026)

**Prompt literal:** "Ocupo llevar a cabo este proyecto [guía], para el cual está planteado el siguiente plan [plan Tema 3]… primero será necesario empezar el plan de trabajo."

**Requerimiento técnico:**
- *Entradas:* `Proyecto_Final_SEmbebidos_RTOS.pdf` (Tema 3, Tabla 1) y `Proyecto_Final_RTOS_Tema3.md` (plan, fases e hipótesis).
- *Tarea:* ejecutar la Fase 1 del plan (entorno), sin escribir todavía el firmware de la demostración, que depende del diseño registrado.
- *Restricciones:* C con ESP-IDF y FreeRTOS, sin APIs de Arduino; partir del `diagram.json` del curso, sin componentes nuevos; target `esp32`.
- *Salidas esperadas:*
  1. Proyecto ESP-IDF compilable (`CMakeLists.txt`, `sdkconfig.defaults`, `wokwi.toml` apuntando a `build/`).
  2. Firmware de prueba que valide las métricas que usará la demo: `heap_caps_print_heap_info(MALLOC_CAP_8BIT)`, `heap_caps_get_free_size()`, `heap_caps_get_largest_free_block()`, y una prueba controlada de huecos que confirme que `mayor` reacciona a la fragmentación.
  3. Registro de los hechos verificados del entorno y una guía de comprobación manual en Wokwi.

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

**Prompt literal:** "…revisa la guía, el punto 3 es el que estamos trabajando, y el plan de trabajo… de manera que continuemos por el camino que mejor se ajuste a lo solicitado."

**Requerimiento técnico:**
- *Entradas:* sección III.2 de la guía ("tabla de tareas, mecanismos y resultado esperado, registrada en el repositorio antes de generar código"), la demostración mínima del Tema 3 ("provocar fragmentación con asignaciones de tamaño variable y mostrar la solución con memoria estática o pools"), la tabla de diseño del plan y los hechos medidos en la Fase 1 (F₀ = 0.434, cuatro regiones no contiguas).
- *Tarea:* redactar `docs/diseno.md` para que el estudiante lo revise y lo registre antes de pedir código.
- *Contenido exigido:*
  1. Tabla de tareas (nombre, prioridad, núcleo, periodo) y de recursos (colas, *pool*, pilas, memoria estimada).
  2. Decisiones numeradas (D1…Dn), cada una con alternativa y justificación, para aceptarlas o rechazarlas una por una.
  3. Hipótesis falsable para los escenarios A (`malloc`/`free` de tamaño variable) y B (*pool* estático de bloques fijos).
  4. Formato exacto de la salida serie y criterios de verificación C1…C6 comprobables en el log.
  5. Parámetros como `#define` y palancas de calibración de X fijadas de antemano.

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

## Entrada 3 — Fase 4: código de la demostración (22/11/2026)

**Prompt literal:** la especificación del paso 1 de `PASOS_FASE4.md`, pegada tal cual y sin cambios en la misma conversación de Claude Code (no en una nueva, como recomendaba la guía de la fase). Texto completo:

```text
Genera el firmware de la demostración descrita en docs/diseno.md (léelo completo antes de empezar;
es el diseño registrado y NO se puede cambiar). Si algo del diseño es imposible o ambiguo, dilo y
pregunta en lugar de cambiarlo.

Entorno: ESP-IDF v6.0, C, ESP32 en Wokwi. Prohibido usar APIs de Arduino (setup, loop, delay, Serial).
Archivos que debes generar o sustituir:
  - main/main.c (sustituye la prueba de la Fase 1; esa prueba queda en el historial de git)
  - sdkconfig.defaults solo si hace falta algo más que CONFIG_FREERTOS_HZ=1000 (justifícalo)
  - guardar_log.py (ver al final)

Parámetros: todos como #define al inicio de main.c, con los nombres y valores de la sección 9 de
diseno.md (TAM_MIN, TAM_MAX, SEMILLA, PERIODO_PRODUCTOR_MS, RETENCION_MAX, VIDA_LARGA_CADA,
VIDA_LARGA_CICLOS, POOL_N, POOL_TAM_BLOQUE, X_RESERVA, DURACION_ESCENARIO_S) y DEMO_ESCENARIO
(A, B o AB; por defecto AB).

Tareas: exactamente las de la sección 3 (nombre, prioridad, núcleo y periodo). Pilas de 3072 B
(en ESP-IDF el tamaño va en BYTES). En A se crean con xTaskCreatePinnedToCore; en B, con
xTaskCreateStatic y buffers estáticos (StaticTask_t y StackType_t[3072]), fijadas al mismo núcleo.
Colas qMensajes (32) y qLibres (POOL_N) con xQueueCreateStatic en los dos escenarios.

Generador pseudoaleatorio: LCG propio de 32 bits, x = 1664525*x + 1013904223, usando los bits altos.
Cada tarea tiene su propio estado inicializado con SEMILLA, para que la secuencia no dependa de la
planificación. No usar rand(). Tamaño = TAM_MIN + valor % (TAM_MAX - TAM_MIN + 1).

tConsumidor: un "ciclo" es un mensaje recibido. Guarda los mensajes retenidos en un arreglo local
con un contador de ciclos restantes (1..RETENCION_MAX, o VIDA_LARGA_CICLOS para 1 de cada
VIDA_LARGA_CADA mensajes si VIDA_LARGA_CADA > 0). Si el arreglo se llena, libera el mensaje de
inmediato y lo cuenta en un contador aparte que se imprime en el RESUMEN.

Escenario A: el productor hace malloc(tamaño exacto) y comprueba NULL (si es NULL, cuenta en
"perdidos" y sigue). El consumidor hace free().
Escenario B: pool estático de POOL_N x POOL_TAM_BLOQUE en .bss; al inicio se cargan todos los
punteros en qLibres. El productor toma un bloque con xQueueReceive(qLibres, &p, 0); si no hay,
cuenta en "perdidos". El consumidor devuelve el bloque con xQueueSend a qLibres. NUNCA free() sobre
un bloque del pool.

tReservaGrande: justo antes de malloc(X_RESERVA) mide libre y mayor (heap_caps_get_free_size y
heap_caps_get_largest_free_block con MALLOC_CAP_8BIT), y libre_reg y huecos_reg con
heap_caps_walk(MALLOC_CAP_8BIT, ...):
  - región principal = la región con mayor (end - start) según walker_heap_into_t;
  - libre_reg = suma de los bloques libres de esa región; mayor_reg = su bloque libre más grande;
    huecos_reg = libre_reg - mayor_reg;
  - el callback solo acumula en una estructura (sin printf ni malloc dentro) y devuelve true.
Después llama a malloc(X_RESERVA), comprueba NULL, imprime la línea RESERVA, escribe el bloque con
memset y lo libera.

Salida serie: exactamente los formatos de la sección 5 de diseno.md (encabezado,
heap_caps_print_heap_info al arrancar, línea ESCENARIO, línea SEMILLA, CSV de tMonitor cada 1 s
con su encabezado, línea RESERVA, línea LIMPIEZA,A,libre,mayor tras la limpieza de A, líneas
RESUMEN) y una línea final "FIN DE LA DEMO". F con 3 decimales. %zu para size_t y PRIu32 para
uint32_t. hwm = el mínimo de uxTaskGetStackHighWaterMark (bytes) de las cuatro tareas.
La línea SEMILLA calcula la suma de los 100 primeros tamaños con un LCG aparte, para que no
dependa de la ejecución.

Secuencia y limpieza (sección 6): app_main orquesta. Al terminar cada escenario se avisa a las
tareas que paren (por ejemplo, con un event group estático). El productor deja de producir, el
consumidor vacía qMensajes y libera todo lo retenido, tReservaGrande libera X si lo tiene, y cada
tarea confirma y termina. Entre A y B no debe quedar memoria perdida (comprobar con LIMPIEZA).

Comentarios: comenta cada decisión de memoria y marca con la etiqueta [Dn] de la sección 0 de
diseno.md la línea donde se aplica cada decisión (por ejemplo, // [D7] cola estática...).

guardar_log.py: se conecta a rfc2217://localhost:4000 (reintenta hasta que la simulación esté
corriendo), guarda el log en logs/log_AAAAMMDD_HHMMSS_<etiqueta>.txt, se detiene con
"FIN DE LA DEMO" o Ctrl+C, separa las líneas CSV y RESERVA en dos .csv y escribe un resumen con
la comprobación de C1 a C5 tal como están definidos en la sección 8 de diseno.md. Debe poder
analizar un log ya guardado con --analizar. Solo usa pyserial (incluido en el Python de ESP-IDF).
```

**Comprobación previa de la IA:** antes de generar código verificó que el diseño estaba registrado (commit `4ae7b33`, 22/11 14:35, ya subido) y leyó `docs/diseno.md` completo. También comprobó en el código fuente de ESP-IDF v6.0 que `heap_caps_walk` y `xTaskCreateStaticPinnedToCore` existen, que `StackType_t` es `uint8_t` (3072 elementos = 3072 B) y que `heap_caps_walk` mantiene el heap bloqueado mientras llama al *callback*.

**Qué entregó la IA:**
- `main/main.c`: sustituye la prueba de la Fase 1.
- `guardar_log.py`: captura, CSV y comprobación de C1 a C5. La IA lo probó con un log sintético.
- `sdkconfig.defaults` sin cambios: no hizo falta ninguna opción más.

**Compilación:** 0 advertencias.

**Ambigüedades del diseño y cómo las resolvió la IA** (el estudiante debe revisarlas: aceptar o pedir cambio):

| # | Ambigüedad o desviación | Resolución de la IA | Por qué |
| --- | --- | --- | --- |
| 1 | La sección 2 define `huecos_reg = libre_reg − mayor_reg`, pero la 11.4 dice `libre_reg − mayor` | Usó `mayor_reg` (sección 2 y especificación) | Así `huecos_reg` solo depende de la región principal |
| 2 | La especificación pide imprimir en el `RESUMEN` el contador de retenidos desbordados, pero el formato de la sección 5 no tiene ese campo | Lo agregó como **último** campo: `RESUMEN,esc,mayor_min,F_max,fallos,perdidos,hwm_min,desbordes_ret` | Los seis primeros campos conservan la posición del diseño |
| 3 | La sección 5 dice que el `RESUMEN` se imprime al cierre de cada escenario; la sección 6 dice que los dos se imprimen al final | Imprime los dos al final, antes de `FIN DE LA DEMO` | Cumple las dos lecturas |
| 4 | `DEMO_ESCENARIO` con los valores `A`, `B` o `AB` obligaría a definir macros llamadas `A` y `B`, que chocan con cualquier identificador | Usó `DEMO_A`, `DEMO_B` y `DEMO_AB` | Evita colisiones de nombres |
| 5 | Si `qMensajes` está llena, el productor no tiene dónde dejar el mensaje (caso no previsto en el diseño) | Libera el mensaje y lo cuenta en `perdidos` | No debería ocurrir: el consumidor tiene prioridad 4 y la cola, 32 huecos. Si ocurre, C3 lo detecta |
| 6 | El diseño dice "se borran las tareas" | Cada tarea anota su `hwm`, avisa por el *event group* y se suspende; `app_main` las borra cuando todas confirmaron | Si una tarea se borrara a sí misma, `tMonitor` podría consultar la pila de una tarea ya borrada |
| 7 | La primera línea del log agrega los parámetros (`X_RESERVA`, `R`, `VIDA_LARGA_*`, pool, periodo, duración) | Añadido a la línea de encabezado | Cada log de calibración queda autodescrito |

**Observaciones de la IA sobre el diseño** (para la Fase 5 y la discusión; no se cambió nada):

1. **La estimación de la sección 4 era optimista.** El mapa del enlazador muestra que `_heap_start` pasó de `0x3FFB33A0` a `0x3FFBC760`: la región principal pierde 37 824 B, no 24 KB. Son el pool (24 576 B), las pilas estáticas de B (D8: 4 × 3072 = 12 288 B), los TCB (400 B) y las colas. La región principal queda en unos 145.5 KB. En A, además, las cuatro pilas dinámicas salen del heap. X = 120 000 B sigue estando por debajo, pero el margen es menor de lo previsto. Se confirma con `ESCENARIO,A,inicio` y `ESCENARIO,B,inicio`.
2. **C5, tal como está especificado, es trivial.** `suma100` se calcula con un LCG aparte, así que siempre da 52 374 (valor calculado por la IA). Prueba que la semilla es fija, pero no que el flujo real se repita. Una prueba más fuerte sería comparar la secuencia de líneas `RESERVA` entre dos corridas, aunque esas líneas pueden variar por la temporización entre núcleos. Conviene decidirlo antes de escribir la metodología.
3. **El tamaño y la retención están correlacionados.** El productor y el consumidor usan el mismo LCG con la misma semilla. El mensaje k tiene tamaño `32 + v_k % 993` y retención `1 + v_k % 8`, con el mismo valor `v_k`. Primeros valores: tamaños 376, 123, 873, 928, 91 y retenciones 2, 5, 5, 2, 8. Estadísticamente la dependencia es débil (993 y 8 son coprimos), pero conviene mencionarla o usar una semilla distinta en el consumidor.

**Verificación (22/11/2026):**

- **Compilación:** 0 advertencias (C6, primera parte).
- **Corridas en Wokwi:** se usan `log_20261122_150943_f4_prueba1.txt` y `log_20261122_152229_f4_prueba2.txt`, que están completas: llegan a `FIN DE LA DEMO`, con un solo `rst:` y ningún `Guru Meditation`. Se descartan `log_20261122_150909_f4_prueba1.txt` y `log_20261122_152144_f4_prueba2.txt` porque están incompletas: la captura se detuvo antes del final.
- **Resumen de `guardar_log.py --analizar` sobre las dos corridas completas:**

| Medida | A | B |
| --- | --- | --- |
| Heap al arrancar (libre / mayor) | 266 020 / 131 072 B | — |
| Inicio del escenario (libre / mayor / F₀) | 253 284 / 122 880 B / 0.515 | 266 020 / 131 072 B / 0.507 |
| `mayor` mínimo | 118 784 B | 131 072 B (constante) |
| `huecos_reg` máximo | 2 560 B | — |
| Reservas grandes fallidas | 10 de 12 | 0 de 12 |
| `perdidos` | 0 | 0 |
| `hwm_min` | 2 060 B | 1 996 B |
| `LIMPIEZA,A` | 266 020 / 131 072 B: igual al arranque, 0 B perdidos | — |
| `SEMILLA,suma100` | 52 374 en las dos corridas (el valor previsto) | 52 374 |

  Según el script, C1 a C5 dan "CUMPLE". **Pero C1 es un falso positivo** (error 2 de la tabla siguiente).

- **Checklist de palabras clave (paso 5),** ejecutado por el estudiante (`logs/SalidaCOmparacionmanual.txt`):
  - `taskENTER_CRITICAL()`, `esp_get_free_heap_size`, `heap_1` a `heap_5`, `configTOTAL_HEAP_SIZE`, pila en palabras (`* 4`): ninguna coincidencia.
  - `malloc(`: las dos llamadas reales (líneas 240 y 419) van seguidas de la comprobación de `NULL`; las demás coincidencias son comentarios.
  - `free(`: solo en la línea 189 (rama que no es del pool, dentro de `liberar_mensaje`) y en la 425 (búfer X); el resto son comentarios.
  - `printf` con `%u` o `%d`: los `%u` llevan conversión explícita (`(unsigned)`) y los `%d` reciben macros enteras.
  - `delay(` y `rand(`: solo falsos positivos (ver error 1).
- **Revisión manual (paso 5):** el estudiante confirmó los seis puntos:
  - el *callback* sin `printf` ni `malloc`;
  - la región elegida por `end − start`;
  - prioridades, núcleos y periodos iguales a la sección 3;
  - `xTaskCreateStaticPinnedToCore` en B;
  - las etiquetas `[Dn]` en su sitio;
  - periodos fijos.

  Matices que añadió la IA a esa revisión: errores 3 y 4.

**Errores de la IA detectados:**

| # | Error | Cómo se detectó | Por qué está mal | Corrección |
| --- | --- | --- | --- | --- |
| 1 | Los patrones del checklist de `PASOS_FASE4.md` (generado por la IA) dan falsos positivos: `delay\(` coincide con `vTaskDelay(` (líneas 531 y 581) y `rand\(` con un comentario (línea 156) | Salida del checklist ejecutado por el estudiante | Un checklist con falsos positivos obliga a revisar a mano y puede esconder un `delay(` real de Arduino entre los `vTaskDelay` | Usar patrones con límite de palabra, `(?<![A-Za-z_])delay\(` y `(?<![A-Za-z_])s?rand\(`, y descartar los comentarios. Se comprobó a mano que los dos `vTaskDelay` son esperas únicas, no periodos (`defensa_codigo.md`, sección 10) |
| 2 | **C1 da un falso positivo** con los criterios que la propia IA formuló. `RESERVA,35091,A,120000,249680,118784,121696,0,FALLO` cumple `libre_reg > X > mayor` con **`huecos_reg = 0`**: no hay fragmentación. Además, en las 10 reservas fallidas `huecos_reg` ≤ 2 560 B y `libre_reg − X` ≤ 3 716 B | La IA revisó una por una las líneas `RESERVA` de los logs del estudiante después de que el script diera "CUMPLE" | `mayor` (`heap_caps_get_largest_free_block`) es el tamaño que TLSF **garantiza** reservar, redondeado hacia abajo a su subclase de 4 KiB (verificado en `multi_heap.c:434` y en `tlsf_fit_size`, `tlsf.c:246`). Con X = 120 000 B la región principal (unos 123 KB libres durante A) está casi llena: la reserva falla por falta de capacidad y por el redondeo de TLSF, no por huecos. El criterio no exigía margen frente a ninguno de los dos efectos | **Pendiente (Fase 5), a decidir por el estudiante.** Propuesta: exigir en C1 un margen M (por ejemplo, 8 KiB, mayor que la subclase de TLSF y que cualquier mensaje), es decir, `libre_reg ≥ X + M` y `huecos_reg ≥ M`. Luego aplicar las palancas en el orden registrado: bajar X dentro de la ventana y, como con R = 8 los huecos no pasan de 2.5 KB, activar los mensajes de vida larga. Actualizar `guardar_log.py` para que C1 aplique ese margen |
| 3 | La estimación de la sección 4 del diseño (bloque mayor de B ≈ 147 KB) solo restó el pool y omitió las pilas estáticas de D8 (12 KB) y los TCB | Mapa del enlazador (`_heap_start` = `0x3FFBC760`) y `ESCENARIO,B,inicio` = 131 072 B | Con el margen sobrestimado, X = 120 000 quedó casi en el límite de la región, lo que contribuyó al error 2 | Ya registrado como observación 1; la calibración de la Fase 5 usa los valores medidos, no la estimación |
| 4 | Las etiquetas `[D1]` y `[D13]` no aparecen en el código | Conteo de etiquetas en `main.c` | D13 (versión de ESP-IDF) no tiene una línea de código propia. D1 (métrica) sí la tiene: `indice_f` y el cálculo de la región principal en `tReservaGrande` | Agregar el comentario `[D1]` en `indice_f` y en el cálculo de `libre_reg` / `huecos_reg` (solo comentarios; no cambia el binario). Anotar que D13 se aplica en el entorno, no en el código |
| 5 | La revisión manual pedía "periodos con `xTaskDelayUntil`", pero la sonda y el monitor usan `esperar_periodo` (`xEventGroupWaitBits` con un instante objetivo fijo) | Revisión de las líneas 202, 388 y 444 | No es un error de comportamiento: el periodo es fijo, sin deriva, y además las tareas responden al instante a `BIT_PARAR`. Pero el checklist, tal como estaba escrito, no lo contemplaba | Se acepta, con la justificación de `defensa_codigo.md`, sección 10 |

**Material para la defensa:** `docs/defensa_codigo.md`, con los fragmentos del código, la evidencia medida y las preguntas probables.

## Entrada 4 — Revisión de criterios y preparación de la calibración (27/11/2026)

**Prompt literal (resumen):** "1. Hecho [commit de la Fase 4]. 2. Usa el margen para C1. C5, ¿cómo se reforzaría? 3. Prepara la guía [Fase 5]. 4. Hazlo [marco teórico]. 5. Informe en la plantilla de LaTeX; diapositivas, solo el contenido."

**Requerimiento técnico:**
1. **Commit de la Fase 4** registrado (`410a42f`). No requiere acción de la IA.
2. **C1 con margen.** Redefinir C1 con un margen M = 8192 B, mayor que la subclase de TLSF (4096 B) y que cualquier mensaje: una reserva fallida solo prueba fragmentación si `libre_reg ≥ X + M` y `huecos_reg ≥ M`. Actualizar `diseno.md` (fila C1 y sección 12.1, con fecha) y la función `c1()` de `guardar_log.py`.
3. **C5 reforzado.** Proponer cómo reforzarlo: `suma100` sale de un LCG aparte y es constante por construcción, así que no prueba que el flujo se repita.
4. **Guía de la Fase 5** (`PASOS_FASE5.md`): procedimiento de calibración con las palancas en el orden registrado (X dentro de la ventana → `VIDA_LARGA_CADA = 16` → `RETENCION_MAX = 16`), con recompilación y verificación del log después de cada cambio.
5. **Marco teórico** (Sección II del informe): heap_1 a heap_5 frente a `heap_caps`/`multi_heap` (TLSF, comprobado en el código de v6.0), IRAM/DRAM/PSRAM y `MALLOC_CAP_*`, fragmentación interna y externa con el índice F, y asignación estática frente a dinámica.
6. **Informe** en la plantilla IEEEtran del curso, con valores pendientes marcados con `\pend{}`, y **contenido de las diapositivas**, sin diseño gráfico.

**Decisiones del estudiante:**
- Acepta el margen M en C1.
- Pregunta cómo reforzar C5.

**Qué hizo la IA:**

| Cambio | Archivo | Justificación |
| --- | --- | --- |
| C1 pasa a ser `libre_reg ≥ X + M` y `huecos_reg ≥ M`, con M = 8192 B | `diseno.md` (fila C1 y sección 12.1), `guardar_log.py` | Corrige el falso positivo de la Entrada 3 (error 2). Con los logs de la Fase 4, C1 pasa a "NO CUMPLE": 0 de 10 fallos tienen margen, lo cual es correcto porque los huecos no superan 2.5 KB |
| C5 compara además la secuencia completa de `RESERVA` y del monitor entre dos corridas | `diseno.md` (fila C5 y sección 12.2), `guardar_log.py` | Antes de proponerlo, la IA comprobó que las dos corridas de la Fase 4 son idénticas byte a byte: 24 de 24 `RESERVA` y 120 de 120 líneas del monitor, ticks incluidos. No hace falta cambiar el firmware. El alcance (Wokwi es determinista; en hardware real solo se repetiría la tendencia) queda anotado para la discusión |
| Comentarios `[D1]` en `indice_f` y en el cálculo de `huecos_reg` | `main/main.c` | Error 4 de la Entrada 3. Solo comentarios; se recompiló con 0 advertencias |
| Opción `--sugerir-x LOG` | `guardar_log.py` | Para cada X candidato cuenta cuántas reservas de A habrían probado C1 (`mayor < X ≤ libre_reg − M` y `huecos_reg ≥ M`), con X por debajo del bloque mayor de B menos M. Con los logs de la Fase 4 responde que **ningún X sirve**: la palanca 1 sola no alcanza |
| `graficas.py` | nuevo | Genera tres figuras a partir de un log (`heap_mayor`, `heap_deltaf`, `heap_huecos`) con el mismo analizador que verifica C1 a C5. Paleta validada para daltonismo; series distinguibles también en gris |
| `PASOS_FASE5.md` | nuevo | Guía de la calibración |

**Error de la IA corregido durante esta entrada:** la primera versión de `heap_mayor.png` tenía la leyenda encima de los datos de A y la etiqueta de X encima de los marcadores. Se detectó al revisar la imagen y se corrigió: la leyenda va debajo de los paneles y X pasa a la leyenda.

## Entrada 5 — Fase 5: calibración (27/11/2026)

**Prompt literal (resumen):** el estudiante pegó la salida de `--sugerir-x` y de `--analizar` de sus corridas y pidió: "modifica pasos fases en base a los resultados que se muestran y los logs obtenidos".

**Requerimiento técnico:**
- *Entradas:* salidas de `guardar_log.py --analizar` y `--sugerir-x` sobre las corridas de calibración (`logs/log_20261127_*`).
- *Tarea:* actualizar `PASOS_FASE5.md` según lo medido.
  1. Validar cada log con su línea de parámetros (`X_RESERVA`, `R`, `VIDA_LARGA_CADA`) y descartar las corridas que no correspondan al binario esperado.
  2. Determinar qué palanca sigue, o si ya se agotaron.
  3. Si C1 sigue sin cumplirse con todas las palancas, proponer alternativas justificadas con el comportamiento del asignador (`tlsf_fit_size()`, `multi_heap.c`) para que el estudiante decida.
  4. Proponer el valor final de X y las corridas definitivas para C5.

**Corridas** (los parámetros reales se leen en la primera línea de cada log):

| Log | Etiqueta | Parámetros reales | Válido | huecos_reg máx | Fallos A | Contrafactual (informativo) | Decisión |
| --- | --- | --- | --- | --- | --- | --- | --- |
| `20261122_150943` | f4_prueba1 | X=120000, R=8, VL=0 | Sí | 2 560 B | 10/12, sin margen | 1/12 | Palanca 2 |
| `20261127_110540` | f5_vl16_obs | R=8, **VL=0** | **No**: no se recompiló | — | — | — | Repetir (paso 1) |
| `20261127_111057` | f5_vl16_r16_obs | R=8, **VL=0** | **No**: no se recompiló | — | — | — | — |
| `20261127_111558` | f5_vl16_r16_obs | R=16, VL=16 | **No**: incompleto | — | — | — | — |
| `20261127_111609` | f5_vl16_r16_obs | X=120000, R=16, VL=16 | Sí | 4 892 B | 12/12, todos por capacidad (`libre_reg` < X) | **9/12** con X entre 111 104 y 114 688 B | Palancas agotadas → decisión (paso 3) |
| `20261127_112924` | f5_vl16_r8 | X=120000, R=8, VL=16 | Sí | 3 660 B | 12/12, todos por capacidad | 6/12 con X entre 115 200 y 118 784 B | Palanca 3 (ya medida en `111609`) |
| `20261127_114439` / `114838` | f5_final1 / f5_final2 | **X=112640**, R=16, VL=16 | Sí | 4 892 B | 9/12, **los 9 por fragmentación** | — (C1 vigente) | Corridas finales: C1 a C5 CUMPLEN |

**Error de procedimiento (no de la IA):** dos corridas etiquetadas como de vida larga se ejecutaron con el binario anterior, sin recompilar o sin reiniciar Wokwi. Lo detectó la IA al leer la línea de parámetros de cada log; el log `110540` es idéntico byte a byte al de la Fase 4.

**Errores de la IA detectados y corregidos:**

| # | Error | Cómo se detectó | Corrección |
| --- | --- | --- | --- |
| 1 | `--sugerir-x` siempre recomendaba "aplicar la palanca 2", aunque ya estuvieran aplicadas las tres. El mensaje era fijo y no leía los parámetros del log | El estudiante obtuvo el mismo consejo con VL=16 y R=16 | El script lee la línea de parámetros (`Parámetros compilados:`) e indica la palanca siguiente, o que no queda ninguna |
| 2 | El script no permitía saber con qué parámetros se había generado un log, y por eso los errores de recompilación pasaron inadvertidos | Revisión de las primeras líneas de los logs | `Parámetros compilados:` en el resumen; la guía exige comprobarlo después de cada corrida |
| 3 | La predicción de la sección 11.4 del diseño ("los mensajes de vida larga agrandan la ventana de huecos lo suficiente") se cumplió solo en parte: los huecos pasaron de 2.6 a 4.9 KB, pero no llegaron a M = 8 KiB | Corrida `111609` | Se documenta. Se propone el criterio contrafactual (abajo); decide el estudiante |

**Hechos verificados para la nueva propuesta de C1:**
- En `tlsf.c:45-50` (ESP-IDF v6.0): `sl_index_count = 16` para regiones de hasta 256 KiB. Por tanto, entre 64 y 128 KiB la subclase mide 65 536 / 16 = **4 096 B**, lo que coincide con todos los valores medidos (121 696 → 118 784; 113 704 → 110 592).
- `fit_tlsf()` en `guardar_log.py` replica `tlsf_fit_size()`. El criterio contrafactual (`FALLO` con `mayor < X ≤ fit(libre_reg)`) **rechaza** el falso positivo de la Fase 4 (tick 35091: `fit(121696)` = 118 784 < X).

**Decisión del estudiante:** opción **B** (C1 contrafactual exacto). La aplicó al correr las finales con X = 112 640 B, el valor sugerido para esa opción, y la IA la formalizó el 27/11 en `diseno.md` (sección 12.3 y fila C1) y en `guardar_log.py` (función `c1`). El criterio anterior con M se sigue informando como referencia. El commit de la Fase 4 se hizo (`410a42f`) y los logs inválidos se movieron a `logs/descartados/`.

**Lo que hizo la IA a continuación (paso 5):**
- Regeneró las tres figuras con `f5_final1`. En `heap_huecos.png` quitó el umbral M, que ya no es el criterio, y marcó con × los fallos por fragmentación. La primera versión tenía la leyenda encima de las barras; se corrigió al revisar la imagen.
- Escribió `docs/fase5_resultados.md`.
- Rellenó todos los `\pend{}` del informe. Agregó la ecuación del criterio contrafactual a la metodología, con la declaración de que se adoptó después de ver los datos, y recortó el resumen a 246 palabras.
- Completó los [F5] de la presentación.

**Observación para la discusión:** con el criterio contrafactual, incluso la corrida sin palancas tiene 1 fallo atribuible a la fragmentación (tick 50091 de f4). Por eso C1 por sí solo no mide cuánta fragmentación hay: el dato que lo cuantifica es el recuento 1 → 6 → 9 de 12.
