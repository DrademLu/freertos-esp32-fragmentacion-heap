# Defensa del código: fragmentos que conviene saber explicar

Guía para la exposición y la ronda de preguntas: "lo hizo la IA" no es una respuesta válida. Cada sección indica **dónde está** (líneas de `main/main.c` según el commit de la Fase 4), **qué hace**, **por qué está así** y **qué pregunta puede venir**. Los números medidos salen de `logs/log_20261122_150943_f4_prueba1.txt`.

Orden sugerido para la exposición: 1 → 4 → 5 → 7 → 9 → 10. El resto sirve de reserva para las preguntas.

---

## 1. La memoria estática se paga al enlazar (líneas 98, 115–116, 634)

```c
static uint8_t s_pool[POOL_N][POOL_TAM_BLOQUE] __attribute__((aligned(4)));  // [D5] .bss
static StaticTask_t s_tcb[N_TAREAS];                                          // [D8]
static StackType_t  s_pila[N_TAREAS][PILA_TAREA];                             // [D8]
s_qMensajes = xQueueCreateStatic(LONG_Q_MENSAJES, sizeof(uint8_t *), s_qMensajes_buf, &s_qMensajes_ctrl); // [D7]
```

- **Qué hace:** son variables globales sin inicializar, así que el enlazador las coloca en `.bss`. Existen desde el arranque, también durante el escenario A.
- **Por qué importa:** en el ESP32 la región principal del heap empieza justo donde termina `.bss` (`_heap_start = _bss_end` en el mapa del enlazador). Todo lo estático **se resta del heap**:

| | Fase 1 (sin pool) | Fase 4 (pool, pilas y colas estáticas) |
| --- | --- | --- |
| Inicio de la región principal | `0x3FFB33A0` | `0x3FFBC760` |
| Tamaño de la región principal | 183 392 B | 145 568 B (−37 824 B) |

- **Pregunta probable:** "¿La memoria estática es gratis?" No: se reserva para siempre, aunque no se use, y achica el heap disponible para el resto del programa. Es el costo de B que se reporta (24 KB del pool, más 12 KB de pilas).

## 2. La pila se da en bytes (línea `#define PILA_TAREA 3072`)

- En ESP-IDF, `StackType_t` es `uint8_t` (`portmacro.h` de Xtensa), así que `StackType_t[3072]` ocupa 3072 B y `xTaskCreatePinnedToCore(..., 3072, ...)` pide 3072 B.
- En FreeRTOS "puro", el tamaño se da en **palabras**: con `2048 * 4` se pedirían 8 KB. Es un error típico de la IA (tabla del plan).
- **Evidencia:** `hwm_min` = 2060 B en A y 1996 B en B (criterio C4 ≥ 512 B). Las pilas usan como máximo unos 1.1 KB de sus 3 KB.

## 3. Generador pseudoaleatorio propio (línea 159)

```c
*estado = 1664525u * (*estado) + 1013904223u;
return *estado >> 16;
```

- **Por qué no `rand()`:** sin una semilla fija y un estado propio, las corridas no se pueden repetir (C5). Además, el estado global de `rand()` lo compartirían varias tareas.
- **Por qué los 16 bits altos:** en un LCG módulo 2³², los bits bajos tienen periodos muy cortos; el bit 0, por ejemplo, alterna 0, 1, 0, 1.
- **Por qué un estado por tarea:** la secuencia de tamaños no depende de cómo el planificador intercale las tareas.

## 4. Productor: dos formas de obtener memoria (líneas 240 y 247)

```c
msg = malloc(tam);                                   // A: tamaño exacto
if (msg == NULL) { s_stats.perdidos++; }             // [D6] se cuenta y se sigue
...
if (xQueueReceive(s_qLibres, &msg, 0) != pdTRUE) {   // B: bloque fijo, espera 0
```

- **A:** reservas de 32 a 1024 B; al liberarse en otro orden, dejan huecos de tamaños distintos. Este es el mecanismo de la fragmentación externa.
- **B:** siempre bloques de 1024 B. Cualquier bloque libre sirve para cualquier mensaje, así que no puede haber fragmentación externa. El precio es la **interna**: un mensaje de 32 B ocupa 1024 B (51.6 % de aprovechamiento medio).
- **Por qué espera 0 (D6):** el productor representa la adquisición del sensor, que tiene plazo. Si se bloqueara esperando un bloque, perdería su periodo.
- **Por qué `qLibres` no necesita mutex:** las colas de FreeRTOS ya son seguras entre tareas y entre núcleos (usan secciones críticas internas). Dos tareas no pueden sacar el mismo puntero.

## 5. Un bloque del pool nunca llega a `free()` (línea 179)

```c
static void liberar_mensaje(uint8_t *p)
{
    if (es_del_pool(p)) { xQueueSend(s_qLibres, &p, 0); }   // vuelve a la lista de libres
    else                { free(p); }                         // solo memoria del heap
}
```

- **Decide por la dirección del puntero, no por el escenario.** Aunque una variable de escenario quedara mal, un puntero del pool no puede llegar a `free()`.
- **Qué pasaría si llegara:** `free()` buscaría la cabecera TLSF que el asignador escribe justo antes de cada bloque. Un bloque del pool no tiene esa cabecera, así que se corrompen las estructuras del heap y el programa cae más tarde, lejos de la causa (normalmente en un `Guru Meditation` difícil de rastrear).

## 6. Consumidor: liberar en otro orden (línea 297)

```c
for (int i = 0; i < n;) {
    if (--ret[i].restantes == 0) { liberar_mensaje(ret[i].p); ret[i] = ret[--n]; }
    else { i++; }
}
```

- Un "ciclo" es un mensaje recibido. Cada mensaje vive de 1 a R ciclos (R = 8), así que los mensajes **no se liberan en el orden en que se reservaron**. Si se liberaran en orden (FIFO), el heap funcionaría casi como una pila y no quedarían huecos.
- `ret[i] = ret[--n]` rellena el hueco del arreglo con el último elemento: O(1), sin desplazar nada.
- `VIDA_LARGA_CADA` (línea 313) es la palanca 2 de calibración: un bloque que vive mucho en una dirección alta deja como huecos todo lo que se libera debajo de él.

## 7. La sonda mide antes de pedir (líneas 361, 405, 411 y 419)

```c
static bool acumular_bloque(walker_heap_into_t heap, walker_block_info_t bloque, void *usuario)
{   ...                       // solo suma: sin printf ni malloc
    if (!bloque.used) { reg->libre += bloque.size; ... }
    return true;
}
...
heap_caps_walk(MALLOC_CAP_8BIT, acumular_bloque, &rec);   // recorre bloque por bloque
if (tam > tam_max) { ... }                                 // región principal = mayor end - start
uint8_t *buf = malloc(X_RESERVA);                          // el intento, después de medir
```

- **Por qué el *callback* no imprime ni reserva:** `heap_caps_walk` lo llama con el heap **bloqueado** (`multi_heap_internal_lock`). Un `printf` puede necesitar memoria, y un `malloc` intentaría tomar el mismo bloqueo: el resultado es un interbloqueo o una corrupción del heap.
- **Por qué medir por región (D9):** `libre` suma cuatro regiones no contiguas. Solo `libre_reg` indica si la región donde se pide X tenía memoria suficiente.
- **Por qué la región se elige por tamaño y no por dirección:** la dirección cambia al compilar. Pasó de `0x3FFB33A0` a `0x3FFBC760` solo por agregar el pool.
- **Por qué se libera X antes de imprimir:** para retener los 120 KB el menor tiempo posible. Así una muestra de `tMonitor` casi nunca coincide con la sonda (en las corridas, 0 coincidencias en B).

## 8. Estadísticas sin mutex (línea 124, `stats_t`)

- Cada campo tiene **un solo escritor**: `fallos` lo escribe la sonda, `perdidos` el productor, etc. Los demás solo lo leen.
- En el ESP32, leer o escribir un entero de 32 bits alineado es una operación atómica, así que un lector nunca ve un valor a medias.
- `volatile` obliga al compilador a releer el valor de memoria, porque otra tarea, en otro núcleo, puede cambiarlo.
- **Límite que hay que reconocer:** esto basta para contadores con un solo escritor. Con dos escritores, `x++` (leer, sumar, escribir) **no** es atómico y haría falta una sección crítica (`taskENTER_CRITICAL(&spinlock)`, que en ESP-IDF lleva *spinlock*) o una operación atómica.

## 9. Parada ordenada y limpieza (líneas 214, 522, 585 y 614)

```c
xEventGroupSetBits(s_eg, BIT_PARAR);                       // app_main avisa
... xEventGroupWaitBits(s_eg, BITS_FIN, ...);              // espera las 4 confirmaciones
static void terminar_tarea(...) { ...; xEventGroupSetBits(s_eg, bit_fin); vTaskSuspend(NULL); }
vTaskDelete(s_h[i]);                                       // app_main borra cuando todas confirmaron
```

- **Orden:** el productor deja de producir, el consumidor vacía la cola y libera lo retenido, y la sonda nunca queda reteniendo X.
- **Por qué las tareas se suspenden en vez de borrarse solas:** si una tarea se borrara a sí misma, `tMonitor` podría pedir el margen de pila de una tarea que ya no existe (uso de memoria liberada).
- **Evidencia:** `LIMPIEZA,A,266020,131072` coincide **exactamente** con el heap del arranque (`free 266020`, `largest_free_block 131072`): 0 B perdidos. TLSF fusiona los bloques libres vecinos (*coalescing*) y la fragmentación de A desaparece al liberar todo. La fragmentación es un problema **mientras** hay datos vivos.

## 10. Periodos fijos sin deriva (líneas 202 y 264) y los dos `vTaskDelay`

- El productor usa `xTaskDelayUntil` (línea 264): el periodo se mide desde el despertar anterior, no desde que termina el trabajo, así que no acumula deriva.
- La sonda y el monitor usan `esperar_periodo` (línea 202): mantienen un instante objetivo `proximo` que avanza un periodo cada vez, igual que `xTaskDelayUntil`. La diferencia es que esperan con `xEventGroupWaitBits`, así que se despiertan **en el acto** con `BIT_PARAR` en lugar de dormir hasta 5 s más.
- Los dos `vTaskDelay` de `app_main` (líneas 531 y 581) **no son periodos**: uno es la espera única de 60 s del escenario y el otro da tiempo a la tarea *idle* para liberar las pilas. Por eso no importa que acumulen deriva. La búsqueda de `delay\(` del checklist los encuentra porque el patrón también coincide con `vTaskDelay(`.

## 11. La pregunta más difícil: "¿por qué falla si la región tiene más de X libres?"

Línea del log de A:

```
RESERVA,35091,A,120000,249680,118784,121696,0,FALLO
```

- La región principal tenía **121 696 B libres** y **ningún hueco** (`huecos_reg = 0`): toda esa memoria estaba en un único bloque de 121 696 B, mayor que X = 120 000. Aun así, `malloc(120000)` falló.
- **Causa: TLSF organiza los bloques libres en clases de tamaño.** Para garantizar un tiempo de reserva O(1), redondea la petición hacia arriba hasta su clase y solo busca en las clases que garantizan que el bloque alcance. Un bloque de la misma clase que la petición, aunque sea algo mayor, no se considera. Por eso `heap_caps_get_largest_free_block` informa 118 784 B, el mayor tamaño que TLSF **garantiza** poder reservar, y no 121 696 B.
- **Verificado en el código fuente de ESP-IDF v6.0:** `components/heap/multi_heap.c:434` calcula `largest_free_block = tlsf_fit_size(...)`. `tlsf_fit_size` (`components/heap/tlsf/tlsf.c:246`) redondea hacia abajo al intervalo de la subclase, con el comentario *"because it's GoodFit, allocable size is one range lower"*. Con los datos medidos: 121 696 B redondeado a múltiplos de 4096 da 118 784 B. Es decir, entre 64 KiB y 128 KiB las subclases miden 4 KiB.
- **Consecuencia:** esa reserva falló por estar casi en el límite de la región y por el redondeo de clases de TLSF, **no por fragmentación**. Por eso el C1 de esta corrida era un falso positivo (bitácora, Entrada 3). El C1 final lo descarta: exige `mayor < X ≤ fit(libre_reg)`, y aquí `fit(121696)` = 118 784 < X = 120 000. Es decir, ni con la memoria unida habría cabido X, así que el fallo no es por fragmentación.
- **Para la discusión:** TLSF elige un tiempo acotado (bueno para tiempo real) a cambio de no aprovechar la memoria al máximo. Es la misma tensión entre tiempo y memoria del artículo de Masmano et al.

---

## 12. La pregunta incómoda: "¿no cambiaron C1 después de ver los datos?"

Sí, y se declara. La respuesta tiene tres partes:

1. **Por qué hizo falta.** Las tres palancas registradas (X, vida larga y R = 16) se aplicaron en orden. Los huecos llegaron a 4.9 KB, y el margen M = 8 KiB, elegido a mano como dos subclases, resultó inalcanzable (bitácora, Entrada 5).
2. **Por qué el criterio nuevo no está ajustado a los datos.** Sale del código del asignador: `fit()` replica `tlsf_fit_size()` (`tlsf.c:246`, 16 subclases según `tlsf.c:45-50`). Responde exactamente a la pregunta "¿habría cabido X si la memoria libre estuviera unida?". Además, sigue rechazando el falso positivo de la Fase 4.
3. **Qué muestra.** Con la misma regla en todas las corridas, los fallos por fragmentación pasan de 1 a 6 y a 9 de 12 al añadir las palancas. La fragmentación es moderada (≤ 4.9 KB), pero suficiente porque la región trabaja con poco margen.

Evidencia en pantalla: `docs/capturas/f5_reserva_fallo.png`, con las líneas de los ticks 50091 (FALLO), 55091 (OK) y 60091 (FALLO).

## Preguntas rápidas (respuesta en una línea)

| Pregunta | Respuesta |
| --- | --- |
| ¿Por qué ESP-IDF no usa heap_4? | ESP-IDF reemplaza los heap_1 a heap_5 de FreeRTOS por `heap_caps`, que maneja varias regiones con capacidades distintas (DRAM, IRAM, PSRAM) y usa TLSF por región |
| ¿Qué es `MALLOC_CAP_8BIT`? | Memoria accesible byte a byte, la que usa `malloc`. Excluye la IRAM que solo admite accesos de 32 bits |
| ¿Por qué F no empieza en 0? | Porque `libre` suma 4 regiones no contiguas: F₀ = 0.515 en A sin ninguna fragmentación. Por eso se reporta ΔF |
| ¿Por qué las colas son estáticas también en A? | Para que en A el heap cambie **solo** por los mensajes (D7) |
| ¿Qué pasa si se llena `qMensajes`? | El productor libera el mensaje y lo cuenta en `perdidos`. En las corridas fue 0 |
| ¿Cómo se sabe que no hay fugas? | `LIMPIEZA` coincide al byte con el heap del arranque |
| ¿El pool tiene algún costo? | Sí: 24 KB reservados siempre y un aprovechamiento interno medio del 51.6 % |
