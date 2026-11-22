# Proyecto Final RTOS — Tema 3: Gestión de memoria en FreeRTOS y ESP-IDF

Actualizado: 17 de noviembre de 2026

## Resumen

La demostración prueba que, con asignación dinámica de tamaño variable, el heap se fragmenta: la memoria libre total sigue alta, pero el bloque libre más grande cae hasta que una reserva grande falla. Con el mismo flujo de datos sobre un pool estático de bloques fijos, el heap no cambia y no hay fallos.

- **Hipótesis medible:** en el escenario dinámico se registra al menos un instante con *libre total > tamaño pedido* y *bloque libre mayor < tamaño pedido*, es decir, una reserva que falla por fragmentación y no por falta de memoria.
- **Relación con el nodo del curso:** los mensajes de lectura del sensor y del log que circulan por colas son el caso real. Pasarlos de `malloc` a un pool estático es la mejora que se propone para el nodo.
- **Plataforma:** ESP32 en Wokwi, C con ESP-IDF v5.x, circuito base `hardware/diagram.json` sin componentes nuevos (la demo solo usa el monitor serie).
- **Punto clave para la defensa:** ESP-IDF no usa heap_1 a heap_5 de FreeRTOS. Usa su propio asignador por capacidades (`heap_caps`), y eso se explica en el marco teórico.

## Tabla de diseño

Cuatro tareas corren el mismo flujo de datos en dos escenarios: A con `malloc`/`free` de tamaño variable y B con un pool estático de bloques fijos. Esta tabla se registra en el repositorio (`docs/diseno.md`) y se hace commit **antes** de pedir código a la IA.

| Tarea | Prioridad | Núcleo | Periodo | Función | Escenario A (dinámico) | Escenario B (pool estático) |
| --- | --- | --- | --- | --- | --- | --- |
| `tProductor` | 5 | 1 | 50 ms | Simula lecturas del sensor: genera mensajes de 32 a 1024 B con una secuencia pseudoaleatoria de semilla fija | `malloc(tamaño exacto)` y envía el puntero a `qMensajes` | Toma un bloque del pool (`qLibres`) y envía el puntero a `qMensajes` |
| `tConsumidor` | 4 | 1 | Por evento | Simula el log: recibe el mensaje y lo retiene un número variable de ciclos antes de liberarlo, para que las liberaciones no sigan el orden de las reservas | `free()` del puntero | Devuelve el bloque a `qLibres` |
| `tReservaGrande` | 3 | 1 | 5 s | Simula un búfer grande (por ejemplo, un envío por red): pide *X* bytes contiguos, los usa y los libera | `malloc(X)`; registra éxito o fallo | Igual que A: es la sonda que muestra si el heap sigue sano |
| `tMonitor` | 2 | 0 | 1 s | Imprime una línea CSV con tick y métricas | — | — |

**Recursos y mecanismos**

| Recurso | Tipo | Tamaño | Uso |
| --- | --- | --- | --- |
| `qMensajes` | Cola FreeRTOS de punteros | 32 elementos | Productor → consumidor |
| `qLibres` | Cola FreeRTOS de punteros | N = 24 elementos | Lista de bloques libres del pool; es segura entre tareas sin mutex adicional |
| Pool | Arreglo estático en `.bss` | 24 × 1024 B | Solo escenario B; no sale del heap |
| Pilas de tareas | `xTaskCreateStatic` en B, `xTaskCreatePinnedToCore` en A | 3072 B cada una | En ESP-IDF el tamaño de pila se da en **bytes**, no en palabras |

**Métricas que imprime `tMonitor`** (una línea CSV por segundo: `tick,escenario,libre,mayor,minimo,F,fallos,hwm`)

| Métrica | Función de ESP-IDF | Qué muestra |
| --- | --- | --- |
| Libre total (B) | `heap_caps_get_free_size(MALLOC_CAP_8BIT)` | Memoria libre sumando todos los huecos |
| Bloque libre mayor (B) | `heap_caps_get_largest_free_block(MALLOC_CAP_8BIT)` | El hueco contiguo más grande: la métrica clave |
| Mínimo histórico (B) | `heap_caps_get_minimum_free_size(MALLOC_CAP_8BIT)` | El peor momento desde el arranque |
| Índice de fragmentación F | 1 − mayor / libre | 0 = sin fragmentar; cerca de 1 = muy fragmentado |
| Reservas fallidas | Contador propio | Veces que `malloc` devolvió `NULL` |
| Margen de pila (B) | `uxTaskGetStackHighWaterMark()` | Que ninguna pila esté al límite |

**Resultado esperado**

| Escenario | Libre total | Bloque libre mayor | F | Reserva grande de X B |
| --- | --- | --- | --- | --- |
| A, dinámico | Se mantiene alto | Cae con el tiempo | Sube | Falla al menos una vez con libre total > X |
| B, pool | Constante tras el arranque | Constante | Estable y bajo | Siempre tiene éxito |

Los valores 24 bloques, 1024 B, 50 ms y X son parámetros iniciales. X se fija en la fase de calibración: debe quedar entre el bloque libre mayor y el libre total que se midan en A. El costo de B también se reporta: 24 KB reservados siempre y fragmentación interna (un mensaje de 32 B ocupa un bloque de 1024 B).

## Escenarios y criterios de verificación

Un solo firmware corre los dos escenarios seguidos, 60 s cada uno, para que la demo en vivo quepa en 5 minutos. El escenario se elige con `#define DEMO_ESCENARIO` (A, B o ambos en secuencia).

1. **Arranque:** `heap_caps_print_heap_info(MALLOC_CAP_8BIT)` imprime las regiones del heap (DRAM, D/IRAM). Sirve como figura para explicar `heap_caps` en el informe.
2. **Escenario A, 60 s:** se crean las tareas con memoria dinámica y corre el flujo con `malloc`/`free`. Al terminar, se liberan todos los mensajes y se borran las tareas.
3. **Escenario B, 60 s:** se crean las tareas con `xTaskCreateStatic` y el flujo usa el pool.
4. **Cierre:** se imprime un resumen por escenario con mínimo de bloque mayor, F máximo y reservas fallidas.

**Criterios de verificación** (cada uno se comprueba con el log, no con el código)

| # | Criterio | Cómo se comprueba |
| --- | --- | --- |
| C1 | En A hay fragmentación externa demostrada | Existe una línea con `libre > X`, `mayor < X` y una reserva grande fallida |
| C2 | En B el heap no cambia por el flujo de mensajes | `mayor` y `libre` no disminuyen a lo largo de los 60 s |
| C3 | En B no hay reservas fallidas | Contador de fallos = 0 |
| C4 | Ninguna pila está al límite | Margen de pila ≥ 512 B en todas las tareas |
| C5 | El log es reproducible | Dos corridas seguidas dan la misma secuencia de tamaños (semilla fija) |
| C6 | El código cumple las reglas del proyecto | Compila con ESP-IDF v5.x sin advertencias; ninguna API de Arduino |

Orden de verificación, como en clase: primero el comportamiento en Wokwi (C1 a C5) y después la revisión del código por palabras clave (`malloc` sin comprobar `NULL`, `free` de un bloque del pool, `taskENTER_CRITICAL` sin argumento, `delay(`, `Serial.`).

Tiempos: si se mide cuánto tarda cada reserva con `esp_timer_get_time()`, se reporta solo como comparación entre A y B, porque Wokwi no reproduce la temporización exacta del chip.

## Especificación para la IA y errores a vigilar

La especificación se entrega a la IA tal cual y se guarda en la bitácora de prompts. Borrador:

```text
Genera un proyecto ESP-IDF v5.x en C para ESP32 (sin APIs de Arduino) que se ejecuta en Wokwi.
Objetivo: comparar fragmentación del heap entre asignación dinámica y un pool estático.
Tareas (nombre, prioridad, núcleo, periodo): ver tabla adjunta; respetar exactamente esos valores.
Escenario A: el productor usa malloc del tamaño exacto (32 a 1024 B, LCG con semilla 12345);
  el consumidor retiene cada mensaje entre 1 y 8 ciclos (misma LCG) antes de free().
Escenario B: pool estático de 24 bloques de 1024 B en .bss; lista de libres en una cola FreeRTOS;
  tareas creadas con xTaskCreateStatic; nunca llamar free() sobre un bloque del pool.
Cada 5 s una tarea pide malloc(X) con X configurable por #define, y registra éxito o fallo.
Monitor cada 1 s: imprime CSV tick,escenario,libre,mayor,minimo,F,fallos,hwm usando
  heap_caps_get_free_size, heap_caps_get_largest_free_block y heap_caps_get_minimum_free_size
  con MALLOC_CAP_8BIT, y uxTaskGetStackHighWaterMark.
Comprobar NULL tras cada malloc. Usar %u o %zu para size_t. Comentar cada decisión de memoria.
```

**Errores típicos de la IA en este tema** (cada uno que aparezca se documenta en la sección de uso crítico de la IA)

| Error | Por qué está mal | Corrección |
| --- | --- | --- |
| Proponer heap_4 o heap_5 como opción de configuración | ESP-IDF no usa esos archivos; usa `heap_caps` sobre `multi_heap` | Explicarlo en el marco teórico y quitarlo del código |
| Medir solo con `esp_get_free_heap_size()` | Da el libre total; no muestra la fragmentación | Añadir `heap_caps_get_largest_free_block()` |
| Pila dada en palabras (`2048 * 4`) | En ESP-IDF el tamaño de pila va en bytes | Usar bytes y verificar con el margen de pila |
| Pool sin protección entre tareas | Dos tareas pueden tomar el mismo bloque | Lista de libres en una cola FreeRTOS |
| `free()` sobre un bloque del pool | Corrompe el heap | Devolver el bloque a la cola de libres |
| `malloc` sin comprobar `NULL` | El fallo que se quiere medir hace caer el programa | Contar el fallo y seguir |
| Usar `rand()` sin semilla fija | Las corridas no se pueden repetir | LCG propio con semilla fija |
| APIs de Arduino (`delay`, `Serial`, `setup`) | El proyecto las prohíbe | `vTaskDelay`, `printf`/`ESP_LOGI`, `app_main` |

Punto a confirmar: en ESP-IDF v5.x el asignador interno de `multi_heap` está basado en TLSF. Verificarlo en el código fuente del componente `heap` de la versión que se use antes de afirmarlo en el informe.

## Plan de trabajo

El plan ocupa 18 días de trabajo y da al informe 4 días, porque vale el 30 % de la nota. Si la fecha de entrega deja menos tiempo, se recortan primero las fases 2 y 6, nunca el control de diseño.

| Días | Fase | Qué se hace |
| --- | --- | --- |
| 1–2 | 1. Preparación del entorno | Repo, ESP-IDF v5.x y Wokwi; prueba de métricas de heap; confirmar `psramSize` |
| 3–5 | 2. Marco teórico | Responder las preguntas guía de la Tabla 1 con 6 o más referencias |
| 6 | 3. Diseño de la demostración | Tabla de diseño en `docs/diseno.md`, con commit antes de usar la IA |
| — | **Control: diseño registrado** | Sin este commit no se pide código a la IA |
| 7–9 | 4. Código con IA y verificación | Especificación a la IA, revisión con el checklist, bitácora de prompts |
| 10–11 | 5. Calibración y mediciones | Calibrar X; correr A y B; exportar CSV y graficar libre, mayor y F |
| — | **Control: criterios C1 a C6 cumplidos** | Sin esto no se escriben los resultados |
| 12–15 | 6. Informe IEEE | Artículo de 4 a 6 páginas con todas las secciones obligatorias |
| 16–17 | 7. Exposición y repositorio | 12 diapositivas como máximo, README del repo, ensayo con cronómetro |
| 18 | 8. Entrega y ensayo de preguntas | ZIP con diapositivas, informe y bitácora, más el enlace al repositorio |

**Checklist de entregables**

- [ ] Repositorio con `diagram.json`, `wokwi.toml`, `docs/diseno.md`, código comentado y README con lo que se debe observar
- [ ] Bitácora de prompts con cada error de la IA detectado y su corrección
- [ ] Logs CSV de A y B y las gráficas de libre total, bloque libre mayor y F en el tiempo
- [ ] Informe IEEE (PDF) con resumen de 150 a 250 palabras, discusión de limitaciones de Wokwi y declaración de uso de IA
- [ ] Diapositivas (PDF), máximo 12, para 12 a 15 minutos
- [ ] Demo en vivo de 5 minutos ensayada
- [ ] ZIP con el nombre completo y enlace al repositorio
- [ ] Ensayo de la defensa: explicar cualquier línea del código elegida al azar

## Referencias de partida

El informe pide al menos seis referencias, tres de ellas primarias. Las cuatro primeras son primarias.

1. M. S. Johnstone y P. R. Wilson, "The memory fragmentation problem: solved?", *Proc. ISMM*, 1998.
2. P. R. Wilson, M. S. Johnstone, M. Neely y D. Boles, "Dynamic storage allocation: A survey and critical review", *Proc. IWMM*, 1995.
3. M. Masmano, I. Ripoll, A. Crespo y J. Real, "TLSF: A new dynamic memory allocator for real-time systems", *Proc. ECRTS*, 2004.
4. Espressif, *ESP-IDF Programming Guide*, sección [Heap Memory Allocation](https://docs.espressif.com/projects/esp-idf/en/v5.5.5/api-reference/system/mem_alloc.html) (usar la página de la versión exacta del proyecto).
5. R. Barry, *Mastering the FreeRTOS Real Time Kernel*, capítulo de gestión del heap (heap_1 a heap_5 y asignación estática).
6. Espressif, *ESP32 Technical Reference Manual*, capítulo de memoria del sistema (IRAM, DRAM, memoria externa).
7. Wokwi, documentación de ESP32: atributo `psramSize` y limitaciones del simulador.

Antes de citar cada artículo, revisar los datos bibliográficos en IEEE Xplore o en la ACM Digital Library: aquí están de memoria.
