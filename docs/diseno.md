# Diseño de la demostración — Tema 3: Gestión de memoria en FreeRTOS y ESP-IDF

Versión 1. Este documento se registra con commit **antes** de pedir el código de la demostración a la IA (guía, Alcance 2; rúbrica, "Diseño de la demostración"). Parte de la tabla del plan (`docs/plan.md`, copia de `Proyecto_Final_RTOS_Tema3.md` del 17/11) y la ajusta con lo medido en la Fase 1 (`docs/fase1_entorno.md`).

## 0. Decisiones que debe confirmar el estudiante (antes del commit)

La rúbrica califica "decisiones propias, justificadas y registradas antes de usar la IA". En la defensa se puede preguntar por cualquiera de ellas. Para cada fila:

1. Leer la propuesta y la justificación (en la sección indicada).
2. Marcar **Acepto** o escribir el cambio en la columna "Decisión final".
3. Si se cambia algo, actualizar la sección correspondiente y anotarlo en la Entrada 2 de `bitacora_prompts.md`.

"Origen" indica de dónde viene la propuesta: **Plan** (decisión tuya en el plan del 17/11), **IA** (propuesta nueva de la IA tras la Fase 1) o **Acordada** (ya discutida y aceptada en la sesión).

| # | Decisión | Propuesta | Alternativa principal | Qué afecta | Origen | Sección | Decisión final |
| --- | --- | --- | --- | --- | --- | --- | --- |
| D1 | Métrica que sostiene las conclusiones | `mayor` frente a X; F solo como ΔF = F − F₀ | F sin restar F₀ como métrica principal | C1 y C2, gráficas, discusión | Acordada (22/11) | 2 | ☑ Acepto |
| D2 | Prioridades y núcleos | Productor 5, consumidor 4, sonda 3 (núcleo 1); monitor 2 (núcleo 0) | Todas las tareas en un solo núcleo | Interferencia del monitor en el flujo | Plan | 3 | ☑ Acepto ☐ Cambio: ___ |
| D3 | Flujo de mensajes | 32 a 1024 B uniforme, cada 50 ms, LCG con semilla 12345 | Rango más amplio o periodo menor (fragmenta más rápido) | Velocidad con que aparece la fragmentación | Plan | 3, 9 | ☑ Acepto ☐ Cambio: ___ |
| D4 | Retención del consumidor | 1 a R ciclos, con R = 8 | R = 16 desde el inicio | Mensajes vivos simultáneos y huecos | Plan | 3, 9 | ☑ Acepto R = 8, después del análisis de la sección 11 (22/11). Además se aceptan los puntos 1 a 3 de la sección 11.4, que modifican D9 y D12 |
| D5 | Tamaño del pool | N = 24 bloques de 1024 B (24 KB) | Bloques de varios tamaños (2 o 3 pools) para reducir la fragmentación interna | Costo de memoria de B y fragmentación interna (51.6 % de aprovechamiento) | Plan | 4, 7 | ☑ Acepto ☐ Cambio: ___ |
| D6 | Qué hace el productor si no hay memoria | Descarta el mensaje y lo cuenta en `perdidos` (espera 0) | Esperar un bloque libre con *timeout* | Plazo del productor; C3 | IA | 3 | ☑ Acepto ☐ Cambio: ___ |
| D7 | Colas | `xQueueCreateStatic` en los dos escenarios | Colas dinámicas en A, como en el nodo del curso | Que el heap de A solo cambie por los mensajes | IA | 4 | ☑ Acepto ☐ Cambio: ___ |
| D8 | Pilas de tareas | 3072 B; dinámicas en A y estáticas en B | Estáticas en ambos escenarios | Si las pilas forman parte de la fragmentación de A | Plan | 4 | ☑ Acepto ☐ Cambio: ___ |
| D9 | Evidencia de la reserva grande | Línea `RESERVA` con `libre`, `mayor`, `libre_reg` y `huecos_reg` medidos justo antes de `malloc(X)`; los dos últimos se obtienen con `heap_caps_walk` sobre la región principal | Usar solo el CSV del monitor | Solidez de C1 | IA (rev. 22/11) | 5 | ☑ Acepto (versión revisada, sección 11.4) |
| D10 | Margen de pila en el CSV | El mínimo de las cuatro tareas (`hwm`) | Una columna por tarea | Ancho del CSV; C4 | IA | 5 | ☑ Acepto ☐ Cambio: ___ |
| D11 | Ejecución | Un firmware, A y luego B, 60 s cada uno (`DEMO_ESCENARIO = AB`) | Dos firmwares separados | Duración de la demo en vivo (5 min) y punto de partida de A y B | Plan | 6 | ☑ Acepto ☐ Cambio: ___ |
| D12 | Calibración | Palancas en orden fijo: X → mensajes de vida larga → R = 16. Todas se configuran con `#define`, sin regenerar código | Ajustar libremente después de medir | Credibilidad de C1 (que no parezca ajuste a medida) | IA (rev. 22/11) | 9 | ☑ Acepto (versión revisada, sección 11.4) |
| D13 | Versión de ESP-IDF | v6.0, declarada como desviación | Instalar v5.5 con EIM | Cumplimiento literal de la guía | IA | 10 | ☑ Acepto ☐ Cambio: ___ |

Cuando todas las filas estén marcadas: commit con un mensaje como `Diseño de la demostración registrado (antes de usar la IA)`.

## 1. Qué pide la guía y cómo lo cubre el diseño

| Requisito de la guía | Cómo se cumple |
| --- | --- |
| Demostración mínima del Tema 3: "provocar fragmentación con asignaciones de tamaño variable y mostrar la solución con memoria estática o pools" | Escenario A (`malloc`/`free` de 32 a 1024 B) frente a escenario B (pool estático de bloques fijos), con el mismo flujo de datos |
| Preguntas guía: heap_1 a heap_5 frente a `heap_caps`; IRAM, DRAM y PSRAM; fragmentación; estática frente a dinámica | La demo imprime las regiones del heap (`heap_caps_print_heap_info`), mide la fragmentación con funciones de `heap_caps` y compara asignación dinámica con estática (`xTaskCreateStatic`, `xQueueCreateStatic`, pool en `.bss`). heap_1 a heap_5 se responden en el marco teórico (ESP-IDF no los usa) |
| Relación con el nodo del curso | El productor y el consumidor imitan las lecturas del sensor y el log que circulan por colas en el nodo de la Práctica 5 |
| C con ESP-IDF y FreeRTOS, sin Arduino | Criterio C6 |
| Circuito del curso (`hardware/diagram.json`) | Se usa sin cambios; la demo solo necesita el monitor serie |
| Evidencia medida (métricas de heap y stack) | CSV por segundo, una línea por cada reserva grande y un resumen final (sección 5) |
| Código comentado en los puntos que se discuten | Cada decisión de memoria lleva un comentario (especificación para la IA) |

## 2. Hipótesis y métrica principal

**Hipótesis:** en el escenario A se registra al menos una reserva grande de X bytes que falla mientras la **región principal** del heap tiene más de X bytes libres (`libre_reg > X`). Es decir, falla porque la memoria libre está repartida en huecos (fragmentación externa), no por falta de memoria. En el escenario B, con el mismo flujo, la misma reserva nunca falla.

**Región principal:** la región del heap de mayor tamaño (la que empieza en `_bss_end`, `0x3FFB33A0` en la Fase 1). Se identifica en tiempo de ejecución como la región con mayor `end − start` en `heap_caps_walk`. Se mide por separado porque `libre` suma regiones no contiguas que nunca pueden unirse, de modo que `libre > X` se cumpliría aun sin huecos (sección 11.3).

**Métrica principal:** el bloque libre mayor (`mayor`) comparado con X y con `libre_reg`, medido **justo antes** de cada `malloc(X)`. `huecos_reg = libre_reg − mayor_reg` es la memoria libre de la región que no forma parte de su bloque mayor.

**Métrica secundaria:** ΔF = F − F₀, con F = 1 − mayor/libre, donde F₀ es el valor al inicio de cada escenario. No se usa F sin restar F₀ porque la Fase 1 midió F₀ = 0.434 sin ninguna fragmentación: el heap del ESP32 está repartido en cuatro regiones no contiguas, así que `mayor` nunca puede igualar a `libre`. ΔF se calcula en el script de gráficas, así que el firmware imprime F sin cambios.

## 3. Tareas

| Tarea | Prioridad | Núcleo | Periodo | Función | Escenario A (dinámico) | Escenario B (pool estático) |
| --- | --- | --- | --- | --- | --- | --- |
| `tProductor` | 5 | 1 | 50 ms | Simula lecturas del sensor: genera mensajes de 32 a 1024 B con una LCG de semilla fija | `malloc(tamaño exacto)` y envía el puntero a `qMensajes`. Si `malloc` devuelve `NULL`, cuenta el mensaje como perdido y sigue | Toma un bloque de `qLibres` con espera 0 y envía el puntero a `qMensajes`. Si el pool está vacío, cuenta el mensaje como perdido y sigue |
| `tConsumidor` | 4 | 1 | Por evento | Simula el log: recibe el mensaje y lo retiene entre 1 y R ciclos (con la misma LCG) antes de liberarlo, para que las liberaciones no sigan el orden de las reservas. Un ciclo es un mensaje recibido. Si `VIDA_LARGA_CADA > 0`, uno de cada `VIDA_LARGA_CADA` mensajes se retiene `VIDA_LARGA_CICLOS` ciclos (palanca de calibración; desactivada al inicio) | `free()` del puntero | Devuelve el bloque a `qLibres`. Nunca llama a `free()` |
| `tReservaGrande` | 3 | 1 | 5 s | Simula un búfer grande, por ejemplo un envío por red. Es la sonda que mide si el heap sigue sano | Lee `libre` y `mayor`, recorre el heap con `heap_caps_walk` para obtener `libre_reg` y `huecos_reg`, llama a `malloc(X)`, imprime una línea `RESERVA`, escribe el bloque y lo libera | Igual que en A |
| `tMonitor` | 2 | 0 | 1 s | Imprime una línea CSV con las métricas | — | — |

Justificación de las prioridades: el productor tiene la prioridad más alta porque representa la adquisición, que tiene plazo. El consumidor va justo debajo para que la cola no se llene. La sonda y el monitor no deben interferir con el flujo. El monitor va en el núcleo 0 para que la impresión no altere la planificación del núcleo 1.

## 4. Recursos

| Recurso | Tipo | Tamaño | Decisión |
| --- | --- | --- | --- |
| `qMensajes` | Cola FreeRTOS de punteros, `xQueueCreateStatic` | 32 elementos | Estática en **ambos** escenarios, para que el heap solo cambie por los mensajes |
| `qLibres` | Cola FreeRTOS de punteros, `xQueueCreateStatic` | N = 24 elementos | Lista de bloques libres del pool. Es segura entre tareas sin mutex adicional |
| Pool | Arreglo estático en `.bss` | N × 1024 B = 24 KB | Solo lo usa B, pero existe durante todo el firmware |
| Pilas de tareas | A: `xTaskCreatePinnedToCore`; B: `xTaskCreateStatic` | 3072 B cada una (en ESP-IDF se dan en **bytes**) | En A, las pilas salen del heap; en B, de `.bss` |

**Restricción medida sobre X.** El mapa del enlazador muestra que la región grande del heap empieza en `_bss_end` (`0x3FFB33A0`). Por eso el pool de 24 KB en `.bss` resta unos 24 KB a esa región: el bloque mayor al arrancar pasará de 172 032 B a unos 147 KB. Entonces X debe cumplir:

```
en algún instante de A:   mayor  <  X  <  libre_reg      (la ventana es huecos_reg)
en todo B:                X  <  mayor al inicio de B
```

Si X fuera mayor que el bloque mayor al arrancar, la reserva fallaría sin fragmentación y C1 no probaría nada. Si X fuera mayor que `libre_reg`, fallaría por falta de memoria en la región. X se fija en la Fase 5 con el firmware definitivo, no con los números de la Fase 1.

## 5. Salida serie

1. **Arranque:** versión de ESP-IDF, `heap_caps_print_heap_info(MALLOC_CAP_8BIT)` y `ESCENARIO,<A|B>,inicio,libre,mayor,F0` (después de crear tareas y colas y antes de iniciar el flujo).
2. **CSV cada segundo (`tMonitor`):** `tick,escenario,libre,mayor,minimo,F,fallos,perdidos,hwm`
   - `fallos`: reservas grandes fallidas (acumulado del escenario).
   - `perdidos`: `malloc` con `NULL` en el productor (A) o pool vacío (B).
   - `hwm`: el menor margen de pila entre las cuatro tareas, en bytes.
3. **Cada reserva grande:** `RESERVA,tick,escenario,X,libre,mayor,libre_reg,huecos_reg,OK|FALLO`, con todos los valores medidos justo antes de `malloc(X)`. Esta línea, por sí sola, sirve de evidencia para C1.
4. **Reproducibilidad:** `SEMILLA,12345,suma100,<suma de los 100 primeros tamaños>` al inicio de cada escenario.
5. **Cierre de cada escenario:** `RESUMEN,escenario,mayor_min,F_max,fallos,perdidos,hwm_min`.

## 6. Escenarios

Un solo firmware corre los dos escenarios seguidos, 60 s cada uno, para que la demo en vivo quepa en 5 minutos. `#define DEMO_ESCENARIO` puede valer `A`, `B` o `AB` (por defecto `AB`).

1. **Arranque:** se imprimen las regiones del heap.
2. **Escenario A, 60 s.** Al terminar, el consumidor libera los mensajes retenidos, se borran las tareas y se espera a que la tarea *idle* libere sus pilas. Se imprime el heap después de la limpieza, para comprobar que vuelve casi al estado inicial gracias a la fusión de bloques libres (como en la Fase 1).
3. **Escenario B, 60 s:** se crean las tareas estáticas y el flujo usa el pool.
4. **Cierre:** se imprimen los dos `RESUMEN`.

## 7. Resultado esperado

| Escenario | Libre total | Bloque libre mayor | ΔF | Reserva grande de X B |
| --- | --- | --- | --- | --- |
| A, dinámico | Oscila según los mensajes retenidos; se mantiene por encima de X | Cae por debajo de X en algún momento; `huecos_reg` > 0 | > 0 | Falla al menos una vez con `libre_reg > X` |
| B, pool | Constante tras el arranque | Constante | ≈ 0 | Siempre tiene éxito |

**Costo de B, que se reporta:** 24 KB reservados siempre y fragmentación interna. El tamaño medio de un mensaje con distribución uniforme entre 32 y 1024 B es 528 B, así que cada bloque de 1024 B se aprovecha en un 51.6 % en promedio.

## 8. Criterios de verificación

Cada criterio se comprueba con el log, no con el código.

| # | Criterio | Cómo se comprueba |
| --- | --- | --- |
| C1 | En A hay fragmentación externa demostrada | *(Rev. 27/11, sección 12.3)* Existe al menos una línea `RESERVA,...,A,...,FALLO` con `mayor < X ≤ fit(libre_reg)`, donde `fit()` es el redondeo de TLSF (`tlsf_fit_size`): con toda la memoria libre de la región unida, TLSF sí podría servir X, de modo que falló solo porque estaba dividida. Versiones anteriores: 22/11 `libre_reg > X > mayor`; 27/11 margen M = 8192 B (sección 12.1) |
| C2 | En B el heap no cambia por el flujo de mensajes | En el CSV de B, `mayor` y `libre` no bajan en 60 s respecto a la línea `inicio` de B. Se toleran solo las muestras tomadas mientras `tReservaGrande` retiene X, que se identifican por el tick de su línea `RESERVA` |
| C3 | En B no hay fallos | `fallos = 0` y `perdidos = 0` en el `RESUMEN` de B |
| C4 | Ninguna pila está al límite | `hwm_min ≥ 512 B` en ambos escenarios |
| C5 | El log es reproducible | *(Rev. 27/11, sección 12)* Dos corridas seguidas con los mismos parámetros dan el mismo `SEMILLA,...,suma100` **y** la misma secuencia completa de líneas `RESERVA` y de líneas CSV del monitor (incluidos los ticks). Versión original (22/11): solo `suma100` |
| C6 | El código cumple las reglas del proyecto | Compila con ESP-IDF sin advertencias. La búsqueda de palabras clave no encuentra `delay(`, `Serial.`, `setup(`, `malloc` sin comprobar `NULL`, `free` de un bloque del pool ni `taskENTER_CRITICAL()` sin argumento |

Orden de verificación, como en clase: primero el comportamiento en Wokwi (C1 a C5) y después la revisión del código (C6).

## 9. Parámetros y palancas de calibración (fijadas de antemano)

Todos los parámetros son `#define` al inicio de `main.c`, de modo que calibrar no exige regenerar código.

| Parámetro (`#define`) | Valor inicial |
| --- | --- |
| `TAM_MIN`, `TAM_MAX` | 32 y 1024 B, uniforme, LCG con `SEMILLA` = 12345 |
| `PERIODO_PRODUCTOR_MS` | 50 ms |
| `RETENCION_MAX` (R) | 8 ciclos |
| `VIDA_LARGA_CADA`, `VIDA_LARGA_CICLOS` | 0 (desactivado) y 100 ciclos |
| `POOL_N`, `POOL_TAM_BLOQUE` | 24 bloques de 1024 B |
| `X_RESERVA` | Valor provisional de 120 000 B; se calibra en la Fase 5 según la restricción de la sección 4 |
| `DURACION_ESCENARIO_S` | 60 s |

Si con los valores iniciales A no muestra C1, se aplican estas palancas **en este orden** y cada cambio se anota en la bitácora con el log que lo motivó:

1. Ajustar X dentro de la ventana `mayor < X < libre_reg` observada en las líneas `RESERVA` de A.
2. Activar los mensajes de vida larga: `VIDA_LARGA_CADA` = 16, es decir, 1 de cada 16 mensajes se retiene 100 ciclos. Imita un registro histórico del nodo. Un bloque de vida larga en una dirección alta deja como huecos todo lo que se libera debajo de él, que es el mecanismo clásico de fragmentación externa (sección 11.4).
3. Subir la retención R de 8 a 16 ciclos.

Cualquier cambio en B debe mantener C3. Con vida larga y R = 8, en B hay a lo sumo unos 6 + 8 = 14 bloques ocupados de 24. Si la palanca 3 lleva esa cuenta cerca de N, se sube N y se reporta el costo.

## 10. Desviaciones declaradas

- Se usa ESP-IDF v6.0 en lugar de v5.x, igual que en la Práctica 5. Las funciones `heap_caps_*` y la creación estática de tareas y colas tienen la misma interfaz.
- No se usa PSRAM (`CONFIG_SPIRAM` desactivado), aunque Wokwi la simula con 4 MB por defecto. La fragmentación se mide en la DRAM interna, que es donde el nodo reserva sus mensajes.

## 11. Anexo: análisis de D4 (retención R) y del criterio C1

Pedido del estudiante en D4: "analizar la posible diferencia de resultados y la lejanía con el análisis solicitado". Las cifras de este anexo son **estimaciones**: se confirman o se descartan en la calibración (Fase 5).

### 11.1 Dónde caen los mensajes

En la Fase 1, 16 reservas de 4 KB bajaron `mayor` de 172 032 a 110 592 B, es decir, salieron de la **región grande** (`0x3FFB33A0`). En consecuencia, los mensajes de A también se reservarán allí. Dentro de esa región, TLSF corta los bloques pequeños de la zona baja y deja un único bloque libre al final (la "cola"). `mayor` es el tamaño de esa cola, y solo baja cuando un mensaje vivo queda en una dirección alta.

### 11.2 Diferencia entre R = 8 y R = 16

El productor genera 20 mensajes por segundo de 528 B en promedio. Un mensaje se libera después de k mensajes nuevos, con k entre 1 y R:

| | R = 8 | R = 16 |
| --- | --- | --- |
| Mensajes vivos (promedio / máximo) | 4.5 / 8 | 8.5 / 16 |
| Memoria viva (promedio / máximo) | ≈ 2.4 KB / ≈ 8 KB | ≈ 4.5 KB / ≈ 16 KB |
| Huecos entre mensajes vivos | Pocos y pequeños; TLSF los reutiliza pronto | Más y algo mayores |
| Caída esperada de `mayor` | Pequeña (unos pocos KB) | Del orden del doble |

R cambia la **magnitud** del efecto, pero no su **naturaleza**. Con cualquiera de los dos valores, la memoria viva es pequeña frente a la región de unos 147 KB.

### 11.3 La lejanía con el análisis solicitado (problema en C1)

La guía pide **provocar fragmentación**. Sin embargo, C1 (`libre > X` y `mayor < X`) puede cumplirse **sin que haya huecos**:

- `libre` suma las cuatro regiones del heap. Las otras tres aportan unos 128 KB que nunca pueden unirse con la región grande. Por eso `libre > X` se cumple casi siempre, haya o no fragmentación causada por el programa.
- Ejemplo: si hay 8 KB de mensajes vivos **contiguos** al inicio de la región grande, `mayor` ≈ 139 KB y `libre` ≈ 290 KB. Con X = 140 KB la reserva falla y C1 se cumple, pero no hay ningún hueco: la reserva falla por la memoria ocupada más la división fija en regiones, no por fragmentación.

Así, C1 tal como está escrito no distingue entre la fragmentación provocada y la división estructural del heap. Un evaluador atento puede objetarlo, y es justo lo que la demo debe probar.

### 11.4 Propuesta (aceptada por el estudiante el 22/11; ya aplicada en las secciones 2, 3, 4, 5, 7, 8 y 9)

1. **Medir dentro de la región grande.** Justo antes de `malloc(X)`, `tReservaGrande` recorre el heap con `heap_caps_walk(MALLOC_CAP_8BIT, ...)`, que existe en v6.0 (`esp_heap_caps.h`, línea 506). Así obtiene, solo para la región que contiene el bloque mayor, `libre_reg` (suma de bloques libres) y `huecos_reg` (`libre_reg − mayor`). La línea `RESERVA` añade esas dos columnas.
2. **Reformular C1:** existe una reserva fallida con `libre_reg > X > mayor`. Es decir, la región tenía memoria suficiente, pero repartida en huecos. Esta es la definición de fragmentación externa de Johnstone y Wilson, y ya no depende de las otras regiones.
3. **Revisar el orden de las palancas (D12).** Con el C1 reformulado, X tiene que caer en la ventana entre `mayor` y `libre_reg`, cuyo ancho es la suma de huecos. Lo que más agranda esa ventana no es R, sino **los mensajes de vida larga**: un bloque retenido mucho tiempo en una dirección alta deja como huecos todo lo que se libera debajo de él. Es el mecanismo clásico de fragmentación descrito en la literatura. Orden propuesto: X → mensajes de vida larga → R = 16.
4. **D4:** mantener **R = 8** como valor inicial, el del plan. R no es lo que acerca la demo al análisis solicitado; lo que la acerca es medir por región (punto 1) y los mensajes de vida larga (punto 3).

Las filas D4, D9 y D12 de la sección 0 registran este cambio.

## 12. Revisiones posteriores al registro (27/11/2026)

El diseño se registró el 22/11 (commit `4ae7b33`). Las corridas de la Fase 4 (`logs/log_20261122_150943_f4_prueba1.txt` y `log_20261122_152229_f4_prueba2.txt`) mostraron dos defectos de los criterios. Ambos se corrigieron **antes** de calibrar, con aprobación del estudiante (bitácora, Entrada 4). No cambia ninguna tarea, recurso ni parámetro: solo cómo se juzga la evidencia.

### 12.1 C1 exige un margen M = 8192 B

**Defecto:** la línea `RESERVA,35091,A,120000,249680,118784,121696,0,FALLO` cumplía el C1 original (`libre_reg > X > mayor`) con `huecos_reg = 0`, es decir, sin fragmentación. Dos efectos ajenos a los huecos bastan para que falle una reserva:

1. **Región casi llena:** con X = 120 000 B, a la región solo le sobraban unos pocos KB.
2. **Redondeo de TLSF:** `heap_caps_get_largest_free_block` devuelve `tlsf_fit_size()` (`components/heap/multi_heap.c:434`), el tamaño que TLSF garantiza reservar, redondeado hacia abajo a su subclase: 4096 B entre 64 y 128 KiB (`tlsf.c:246`, "because it's GoodFit, allocable size is one range lower"). Un bloque libre algo mayor que X, pero de la misma subclase, no sirve.

**Corrección:** se exige un margen M = 8192 B, que equivale a dos subclases de TLSF y a 8 mensajes del tamaño máximo:

```
C1:  RESERVA de A con FALLO,  libre_reg ≥ X + M  y  huecos_reg ≥ M
```

Así, si la región tenía al menos 8 KB más de lo pedido y al menos 8 KB repartidos en huecos, la reserva no falló por capacidad ni por redondeo, sino porque la memoria libre estaba dividida.

### 12.2 C5 compara el comportamiento completo, no solo la semilla

**Defecto:** `suma100` se calcula con un LCG aparte, así que vale 52 374 en cualquier corrida. Prueba que la semilla es fija, pero no que el heap se comporte igual.

**Corrección:** C5 exige además que dos corridas con los mismos parámetros produzcan la **misma secuencia de líneas `RESERVA`** (`libre`, `mayor`, `libre_reg`, `huecos_reg` y el resultado) y la **misma serie del monitor**, ticks incluidos. Las dos corridas de la Fase 4 ya lo cumplen: los 120 renglones del monitor y las 24 líneas `RESERVA` coinciden byte a byte.

**Alcance, para la discusión:** la igualdad exacta es posible porque Wokwi es determinista: misma entrada, misma intercalación de tareas. En un ESP32 real, la temporización entre núcleos y las interrupciones variarían la intercalación, y con ella las direcciones exactas. Lo reproducible en hardware sería la tendencia (`huecos_reg` y fallos), no cada valor.

### 12.3 C1 contrafactual exacto (decisión del estudiante, 27/11/2026)

**Motivo.** Con las tres palancas registradas aplicadas (`VIDA_LARGA_CADA` = 16, `RETENCION_MAX` = 16), `huecos_reg` llegó como máximo a 4 892 B. El margen M = 8192 B de la sección 12.1 resultó inalcanzable y ya no quedaban palancas (bitácora, Entrada 5). Se evaluaron tres opciones (`PASOS_FASE5.md`, paso 3): A, resultado negativo; B, criterio contrafactual; C, una palanca de carga nueva. El estudiante eligió la **B**.

**Criterio.** Una reserva de X falla por fragmentación cuando

```
FALLO  y  mayor < X ≤ fit(libre_reg)
```

`fit()` replica `tlsf_fit_size()` (`components/heap/tlsf/tlsf.c:246`): redondea hacia abajo al intervalo de la subclase, igual a 2^⌊log₂ tamaño⌋ / 16, porque `sl_index_count = 16` en regiones de hasta 256 KiB (`tlsf.c:45-50`). Entre 64 y 128 KiB el intervalo es de 4 096 B. Si toda la memoria libre de la región estuviera en un solo bloque, TLSF garantizaría `fit(libre_reg)` ≥ X y la reserva tendría éxito. Como falló, la causa es la división de esa memoria en huecos.

**Por qué no es un ajuste a los datos.**
1. El criterio se deduce del código fuente del asignador, no de los valores medidos. M = 8192 B era un margen de seguridad elegido a mano (dos subclases).
2. Rechaza el falso positivo de la Fase 4: en la línea de tick 35091, `fit(121696)` = 118 784 < X = 120 000.
3. Se aplica igual a todas las corridas. Sin palancas, con X en su mejor valor, solo 1 de 12 reservas fallaría por fragmentación; con vida larga y R = 8, 6 de 12; con vida larga y R = 16, 9 de 12.

**Transparencia.** Este cambio se decidió después de ver datos y se declara así en la metodología del informe y en la bitácora. La fragmentación que demuestra es pequeña (huecos ≤ 4.9 KB), pero suficiente para impedir una reserva grande cuando la región tiene un margen estrecho. Esa es la situación típica de un ESP32 con poca DRAM libre.

