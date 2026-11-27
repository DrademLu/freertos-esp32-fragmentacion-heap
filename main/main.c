/*
 * Proyecto final RTOS, tema 3: gestión de memoria en FreeRTOS y ESP-IDF.
 *
 * Demostración: el mismo flujo de mensajes (productor -> cola -> consumidor)
 * se ejecuta dos veces:
 *   - Escenario A: cada mensaje se reserva con malloc() de su tamaño exacto
 *     y se libera con free() -> el heap se fragmenta.
 *   - Escenario B: cada mensaje usa un bloque fijo de un pool estático en
 *     .bss -> el heap no cambia.
 * Una sonda (tReservaGrande) intenta cada 5 s reservar X bytes contiguos y
 * registra el estado del heap justo antes de intentarlo.
 *
 * Diseño registrado ANTES de generar este código: docs/diseno.md (commit
 * 4ae7b33). Las etiquetas [Dn] remiten a la tabla de decisiones de su
 * sección 0. Los formatos de salida son los de su sección 5.
 */
#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <stdlib.h>
#include <inttypes.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "freertos/event_groups.h"
#include "esp_heap_caps.h"
#include "esp_idf_version.h"

/* ========================================================================
 * Parámetros de la demo (diseno.md, sección 9). Calibrar = cambiar estos
 * valores; no hace falta tocar el resto del código. [D12]
 * ===================================================================== */
#define TAM_MIN                 32      /* [D3] tamaño mínimo de mensaje (B)      */
#define TAM_MAX                 1024    /* [D3] tamaño máximo de mensaje (B)      */
#define SEMILLA                 12345u  /* [D3] semilla fija -> corridas repetibles */
#define PERIODO_PRODUCTOR_MS    50      /* [D3] una "lectura del sensor" cada 50 ms */
#define RETENCION_MAX           16       /* [D4] R: retención de 1 a R ciclos       */
#define VIDA_LARGA_CADA         16       /* [D12] palanca 2: 0 = desactivada        */
#define VIDA_LARGA_CICLOS       100     /* [D12] ciclos de un mensaje de vida larga */
#define POOL_N                  24      /* [D5] bloques del pool                   */
#define POOL_TAM_BLOQUE         1024    /* [D5] tamaño de cada bloque (B)          */
#define X_RESERVA               112640  /* [D12] palanca 1: provisional, se calibra */
#define DURACION_ESCENARIO_S    60      /* [D11] duración de cada escenario        */

/* [D11] Escenarios a ejecutar: DEMO_A, DEMO_B o DEMO_AB (A y luego B). */
#define DEMO_A                  1
#define DEMO_B                  2
#define DEMO_AB                 (DEMO_A | DEMO_B)
#define DEMO_ESCENARIO          DEMO_AB

/* ========================================================================
 * Constantes internas (no son palancas de calibración)
 * ===================================================================== */
#define PILA_TAREA              3072    /* [D8] BYTES: en ESP-IDF StackType_t es uint8_t */
#define LONG_Q_MENSAJES         32      /* [D7] longitud de qMensajes              */
#define PERIODO_RESERVA_MS      5000    /* periodo de tReservaGrande               */
#define PERIODO_MONITOR_MS      1000    /* periodo de tMonitor                     */
#define RETENIDOS_CAP           48      /* capacidad del arreglo de retenidos del consumidor:
                                           R + VIDA_LARGA_CICLOS/VIDA_LARGA_CADA + margen */
#define MAX_REGIONES            8       /* regiones del heap que puede anotar el recorrido */
#define ESPERA_FIN_MS           5000    /* tiempo máximo para que las tareas confirmen la parada */

/* Prioridades y núcleos (diseno.md, sección 3). [D2] */
#define PRIO_PRODUCTOR          5
#define PRIO_CONSUMIDOR         4
#define PRIO_RESERVA            3
#define PRIO_MONITOR            2
#define NUCLEO_FLUJO            1       /* productor, consumidor y sonda           */
#define NUCLEO_MONITOR          0       /* la impresión no interfiere con el flujo */

/* Un mensaje nunca puede ser mayor que un bloque del pool. */
_Static_assert(TAM_MAX <= POOL_TAM_BLOQUE, "TAM_MAX debe caber en un bloque del pool");
_Static_assert(RETENCION_MAX >= 1 && RETENCION_MAX <= UINT16_MAX, "RETENCION_MAX fuera de rango");
_Static_assert(VIDA_LARGA_CICLOS <= UINT16_MAX, "VIDA_LARGA_CICLOS fuera de rango");

/* Bits del event group que coordina el arranque y la parada de cada escenario. */
#define BIT_INICIO      (1u << 0)   /* app_main: empieza el flujo                 */
#define BIT_PARAR       (1u << 1)   /* app_main: termina el escenario             */
#define BIT_FIN_PROD    (1u << 2)   /* tProductor ya no produce                   */
#define BIT_FIN_CONS    (1u << 3)   /* tConsumidor vació la cola y liberó todo    */
#define BIT_FIN_RES     (1u << 4)   /* tReservaGrande no retiene X                */
#define BIT_FIN_MON     (1u << 5)   /* tMonitor dejó de muestrear                 */
#define BITS_FIN        (BIT_FIN_PROD | BIT_FIN_CONS | BIT_FIN_RES | BIT_FIN_MON)
#define BITS_TODOS      (BIT_INICIO | BIT_PARAR | BITS_FIN)

typedef enum { ESC_A = 0, ESC_B = 1 } escenario_t;
enum { T_PROD = 0, T_CONS, T_RES, T_MON, N_TAREAS };

/* ========================================================================
 * Memoria estática
 * ===================================================================== */

/* [D5] Pool del escenario B: arreglo global sin inicializar -> va a .bss.
 * Se reserva al enlazar, así que existe durante todo el firmware (también
 * en A) y resta 24 KB a la región principal del heap, que empieza justo
 * donde termina .bss (_heap_start = _bss_end). */
static uint8_t s_pool[POOL_N][POOL_TAM_BLOQUE] __attribute__((aligned(4)));

/* [D7] Colas estáticas en los DOS escenarios: su almacenamiento está en
 * .bss y no en el heap, así que en A el heap solo cambia por los mensajes. */
static StaticQueue_t s_qMensajes_ctrl;
static uint8_t       s_qMensajes_buf[LONG_Q_MENSAJES * sizeof(uint8_t *)];
static StaticQueue_t s_qLibres_ctrl;
static uint8_t       s_qLibres_buf[POOL_N * sizeof(uint8_t *)];
static QueueHandle_t s_qMensajes;   /* productor -> consumidor (punteros)         */
static QueueHandle_t s_qLibres;     /* lista de bloques libres del pool (punteros) */

static StaticEventGroup_t s_eg_ctrl;
static EventGroupHandle_t s_eg;

/* [D8] Pilas y TCB de las tareas del escenario B, en .bss. En A las pilas
 * salen del heap (xTaskCreatePinnedToCore). Ocupan 4 x 3072 B más los TCB,
 * que también se restan de la región principal desde el arranque. */
static StaticTask_t s_tcb[N_TAREAS];
static StackType_t  s_pila[N_TAREAS][PILA_TAREA];

static TaskHandle_t s_h[N_TAREAS];
static volatile escenario_t s_esc;

/* Estadísticas del escenario en curso. Cada campo tiene UN solo escritor
 * (indicado al lado); los demás solo lo leen. En el ESP32 la lectura de un
 * entero de 32 bits alineado es atómica, así que no hace falta mutex. */
typedef struct {
    volatile uint32_t fallos;         /* tReservaGrande: malloc(X) == NULL        */
    volatile uint32_t perdidos;       /* tProductor: sin memoria o cola llena     */
    volatile uint32_t desbordes_ret;  /* tConsumidor: arreglo de retenidos lleno  */
    volatile size_t   mayor_min_res;  /* tReservaGrande: mínimo de 'mayor'        */
    volatile size_t   mayor_min_mon;  /* tMonitor: mínimo de 'mayor'              */
    volatile float    f_max;          /* tMonitor: máximo de F                    */
    volatile uint32_t hwm_min_mon;    /* tMonitor: mínimo margen de pila visto    */
    volatile uint32_t hwm_fin[N_TAREAS]; /* cada tarea: su margen al terminar     */
} stats_t;

static stats_t s_stats;

/* Lo que se imprime en las líneas RESUMEN al final. */
typedef struct {
    bool     ejecutado;
    size_t   mayor_min;
    float    f_max;
    uint32_t fallos;
    uint32_t perdidos;
    uint32_t hwm_min;
    uint32_t desbordes_ret;
} resumen_t;

static resumen_t s_resumen[2];

/* ========================================================================
 * Utilidades
 * ===================================================================== */

static inline char letra(escenario_t e) { return (e == ESC_A) ? 'A' : 'B'; }

/* [D3] LCG propio de 32 bits (no rand(): sin semilla fija las corridas no se
 * podrían repetir). Se devuelven los 16 bits altos porque los bajos de un
 * LCG módulo 2^32 tienen periodos muy cortos. */
static inline uint32_t lcg_siguiente(uint32_t *estado)
{
    *estado = 1664525u * (*estado) + 1013904223u;
    return *estado >> 16;
}

static inline size_t tam_mensaje(uint32_t valor)
{
    return (size_t) TAM_MIN + valor % (TAM_MAX - TAM_MIN + 1);
}

static inline bool es_del_pool(const uint8_t *p)
{
    const uint8_t *ini = &s_pool[0][0];
    return p >= ini && p < ini + sizeof(s_pool);
}

/* Devuelve un mensaje a su origen. La decisión se toma por la DIRECCIÓN del
 * puntero, no por el escenario: un bloque del pool jamás puede llegar a
 * free(), que corrompería el heap. */
static void liberar_mensaje(uint8_t *p)
{
    if (es_del_pool(p)) {
        /* [D5] Bloque del pool: vuelve a la lista de libres. qLibres tiene
         * capacidad POOL_N y nunca hay más de POOL_N bloques, así que no se
         * llena; espera 0 para no bloquear nunca al consumidor. */
        BaseType_t ok = xQueueSend(s_qLibres, &p, 0);
        configASSERT(ok == pdTRUE);
        (void) ok;
    } else {
        free(p);   /* escenario A: memoria dinámica */
    }
}

/* [D1] F = 1 - mayor/libre. Métrica SECUNDARIA: mezcla regiones no contiguas
 * (F0 = 0.434 sin fragmentar en la Fase 1), por eso se reporta como ΔF = F - F0. */
static inline float indice_f(size_t libre, size_t mayor)
{
    return (libre > 0) ? 1.0f - (float) mayor / (float) libre : 0.0f;
}

/* Espera hasta el siguiente periodo o hasta que se pida parar.
 * Mantiene un periodo fijo (como xTaskDelayUntil, sin deriva), pero se
 * despierta de inmediato con BIT_PARAR para no retrasar la limpieza.
 * Devuelve true si hay que parar. */
static bool esperar_periodo(TickType_t *proximo, TickType_t periodo)
{
    TickType_t ahora = xTaskGetTickCount();
    TickType_t espera = ((int32_t) (*proximo - ahora) > 0) ? (*proximo - ahora) : 0;
    EventBits_t bits = xEventGroupWaitBits(s_eg, BIT_PARAR, pdFALSE, pdFALSE, espera);
    *proximo += periodo;
    return (bits & BIT_PARAR) != 0;
}

/* Al terminar, cada tarea anota su margen de pila, avisa y se suspende.
 * No se borra a sí misma: la borra app_main cuando TODAS confirmaron, así
 * tMonitor nunca consulta el margen de pila de una tarea ya borrada. */
static void terminar_tarea(int idx, EventBits_t bit_fin)
{
    s_stats.hwm_fin[idx] = (uint32_t) uxTaskGetStackHighWaterMark(NULL);
    xEventGroupSetBits(s_eg, bit_fin);
    vTaskSuspend(NULL);
}

/* ========================================================================
 * tProductor: simula las lecturas del sensor del nodo del curso.
 * ===================================================================== */
static void tProductor(void *arg)
{
    (void) arg;
    uint32_t lcg = SEMILLA;   /* [D3] estado propio: la secuencia no depende de la planificación */
    uint8_t secuencia = 0;

    xEventGroupWaitBits(s_eg, BIT_INICIO, pdFALSE, pdTRUE, portMAX_DELAY);
    TickType_t ultimo = xTaskGetTickCount();

    while ((xEventGroupGetBits(s_eg) & BIT_PARAR) == 0) {
        size_t tam = tam_mensaje(lcg_siguiente(&lcg));
        uint8_t *msg = NULL;

        if (s_esc == ESC_A) {
            /* Escenario A: reserva del tamaño exacto -> bloques de tamaños
             * distintos que, al liberarse en otro orden, dejan huecos. */
            msg = malloc(tam);
            if (msg == NULL) {
                s_stats.perdidos++;   /* [D6] sin memoria: se descarta y se sigue */
            }
        } else {
            /* Escenario B: [D6] se toma un bloque fijo del pool con espera 0.
             * Si el pool está vacío se descarta: el productor no pierde su plazo. */
            if (xQueueReceive(s_qLibres, &msg, 0) != pdTRUE) {
                msg = NULL;
                s_stats.perdidos++;
            }
        }

        if (msg != NULL) {
            memset(msg, secuencia, tam);   /* "escribe la lectura" en todo el mensaje */
            if (xQueueSend(s_qMensajes, &msg, 0) != pdTRUE) {
                /* Cola llena: no debería ocurrir (el consumidor tiene prioridad 4
                 * y 32 huecos). Si ocurre, se libera para no perder memoria y se
                 * cuenta como mensaje perdido. */
                liberar_mensaje(msg);
                s_stats.perdidos++;
            }
        }
        secuencia++;
        xTaskDelayUntil(&ultimo, pdMS_TO_TICKS(PERIODO_PRODUCTOR_MS));
    }

    terminar_tarea(T_PROD, BIT_FIN_PROD);
}

/* ========================================================================
 * tConsumidor: simula el log; retiene cada mensaje un número variable de
 * ciclos para que las liberaciones NO sigan el orden de las reservas.
 * ===================================================================== */
typedef struct {
    uint8_t *p;
    uint16_t restantes;   /* ciclos (mensajes recibidos) que faltan para liberarlo */
} retenido_t;

static void tConsumidor(void *arg)
{
    (void) arg;
    uint32_t lcg = SEMILLA;               /* [D4] estado propio con la misma semilla */
    retenido_t ret[RETENIDOS_CAP];        /* en la pila: 48 x 8 B = 384 B */
    int n = 0;
#if VIDA_LARGA_CADA > 0
    uint32_t recibidos = 0;
#endif

    xEventGroupWaitBits(s_eg, BIT_INICIO, pdFALSE, pdTRUE, portMAX_DELAY);

    for (;;) {
        uint8_t *msg;
        if (xQueueReceive(s_qMensajes, &msg, pdMS_TO_TICKS(100)) == pdTRUE) {
            /* Un ciclo = un mensaje recibido: se descuenta a todos los
             * retenidos y se liberan los que llegan a cero. */
            for (int i = 0; i < n;) {
                if (--ret[i].restantes == 0) {
                    liberar_mensaje(ret[i].p);
                    ret[i] = ret[--n];   /* se rellena el hueco con el último */
                } else {
                    i++;
                }
            }

            /* [D4] Retención de 1 a R ciclos. */
            uint16_t ciclos = (uint16_t) (1 + lcg_siguiente(&lcg) % RETENCION_MAX);
#if VIDA_LARGA_CADA > 0
            /* [D12] Palanca 2: 1 de cada VIDA_LARGA_CADA mensajes vive mucho
             * más. Un bloque de vida larga en una dirección alta deja como
             * huecos todo lo que se libera debajo de él. */
            recibidos++;
            if (recibidos % VIDA_LARGA_CADA == 0) {
                ciclos = VIDA_LARGA_CICLOS;
            }
#endif
            if (n < RETENIDOS_CAP) {
                ret[n].p = msg;
                ret[n].restantes = ciclos;
                n++;
            } else {
                liberar_mensaje(msg);     /* arreglo lleno: se libera ya y se cuenta */
                s_stats.desbordes_ret++;
            }
        } else {
            /* Sin mensajes en 100 ms: si se pidió parar y el productor ya
             * terminó, la cola está vacía y se puede cerrar. */
            EventBits_t bits = xEventGroupGetBits(s_eg);
            if ((bits & BIT_PARAR) && (bits & BIT_FIN_PROD) &&
                uxQueueMessagesWaiting(s_qMensajes) == 0) {
                break;
            }
        }
    }

    /* Limpieza: se libera todo lo retenido para no dejar memoria perdida. */
    for (int i = 0; i < n; i++) {
        liberar_mensaje(ret[i].p);
    }

    terminar_tarea(T_CONS, BIT_FIN_CONS);
}

/* ========================================================================
 * tReservaGrande: sonda. Simula un búfer grande (p. ej., un envío por red)
 * y registra el estado del heap justo antes de pedirlo. [D9]
 * ===================================================================== */
typedef struct {
    intptr_t inicio;
    intptr_t fin;
    size_t   libre;   /* suma de bloques libres de la región      */
    size_t   mayor;   /* bloque libre más grande de la región     */
} region_t;

typedef struct {
    region_t r[MAX_REGIONES];
    int      n;
} recorrido_t;

/* Callback de heap_caps_walk. Se ejecuta con el heap BLOQUEADO, así que solo
 * acumula en la estructura: nada de printf ni malloc aquí dentro. */
static bool acumular_bloque(walker_heap_into_t heap, walker_block_info_t bloque, void *usuario)
{
    recorrido_t *rec = (recorrido_t *) usuario;
    region_t *reg = NULL;

    /* Los bloques llegan agrupados por región: basta mirar la última anotada. */
    if (rec->n > 0 && rec->r[rec->n - 1].inicio == heap.start) {
        reg = &rec->r[rec->n - 1];
    } else if (rec->n < MAX_REGIONES) {
        reg = &rec->r[rec->n++];
        reg->inicio = heap.start;
        reg->fin = heap.end;
        reg->libre = 0;
        reg->mayor = 0;
    } else {
        return false;   /* no hay espacio para más regiones: se salta esta */
    }

    if (!bloque.used) {
        reg->libre += bloque.size;
        if (bloque.size > reg->mayor) {
            reg->mayor = bloque.size;
        }
    }
    return true;
}

static void tReservaGrande(void *arg)
{
    (void) arg;

    xEventGroupWaitBits(s_eg, BIT_INICIO, pdFALSE, pdTRUE, portMAX_DELAY);
    TickType_t proximo = xTaskGetTickCount() + pdMS_TO_TICKS(PERIODO_RESERVA_MS);

    while (!esperar_periodo(&proximo, pdMS_TO_TICKS(PERIODO_RESERVA_MS))) {
        /* [D9] Medición justo ANTES de malloc(X). */
        uint32_t tick = (uint32_t) xTaskGetTickCount();
        size_t libre = heap_caps_get_free_size(MALLOC_CAP_8BIT);
        size_t mayor = heap_caps_get_largest_free_block(MALLOC_CAP_8BIT);

        /* Región principal = la de mayor tamaño (end - start). Se mide por
         * separado porque 'libre' suma regiones no contiguas que nunca
         * pueden unirse (diseno.md, sección 2). */
        recorrido_t rec = { .n = 0 };
        heap_caps_walk(MALLOC_CAP_8BIT, acumular_bloque, &rec);
        size_t libre_reg = 0;
        size_t mayor_reg = 0;
        intptr_t tam_max = -1;
        for (int i = 0; i < rec.n; i++) {
            intptr_t tam = rec.r[i].fin - rec.r[i].inicio;
            if (tam > tam_max) {
                tam_max = tam;
                libre_reg = rec.r[i].libre;
                mayor_reg = rec.r[i].mayor;
            }
        }
        /* [D1] Métrica PRINCIPAL: mayor frente a X y libre_reg; huecos_reg es la
         * memoria libre de la región que no está en su bloque mayor. */
        size_t huecos_reg = libre_reg - mayor_reg;   /* libre de la región fuera de su bloque mayor */

        uint8_t *buf = malloc(X_RESERVA);
        bool ok = (buf != NULL);
        if (ok) {
            /* Se usa y se libera de inmediato: así la sonda retiene X el menor
             * tiempo posible y casi nunca coincide con una muestra de tMonitor. */
            memset(buf, 0xA5, X_RESERVA);
            free(buf);
        } else {
            s_stats.fallos++;   /* el fallo que se quiere medir: se cuenta y se sigue */
        }
        if (mayor < s_stats.mayor_min_res) {
            s_stats.mayor_min_res = mayor;
        }

        printf("RESERVA,%" PRIu32 ",%c,%u,%zu,%zu,%zu,%zu,%s\n",
               tick, letra(s_esc), (unsigned) X_RESERVA, libre, mayor,
               libre_reg, huecos_reg, ok ? "OK" : "FALLO");
    }

    terminar_tarea(T_RES, BIT_FIN_RES);
}

/* ========================================================================
 * tMonitor: una línea CSV por segundo (núcleo 0). [D10]
 * ===================================================================== */
static void tMonitor(void *arg)
{
    (void) arg;

    xEventGroupWaitBits(s_eg, BIT_INICIO, pdFALSE, pdTRUE, portMAX_DELAY);
    TickType_t proximo = xTaskGetTickCount() + pdMS_TO_TICKS(PERIODO_MONITOR_MS);

    while (!esperar_periodo(&proximo, pdMS_TO_TICKS(PERIODO_MONITOR_MS))) {
        size_t libre  = heap_caps_get_free_size(MALLOC_CAP_8BIT);
        size_t mayor  = heap_caps_get_largest_free_block(MALLOC_CAP_8BIT);
        size_t minimo = heap_caps_get_minimum_free_size(MALLOC_CAP_8BIT);
        float  f      = indice_f(libre, mayor);

        /* [D10] Menor margen de pila de las cuatro tareas, en BYTES (en
         * ESP-IDF uxTaskGetStackHighWaterMark devuelve bytes, no palabras). */
        uint32_t hwm = UINT32_MAX;
        for (int i = 0; i < N_TAREAS; i++) {
            uint32_t h = (uint32_t) uxTaskGetStackHighWaterMark(s_h[i]);
            if (h < hwm) {
                hwm = h;
            }
        }

        if (mayor < s_stats.mayor_min_mon) s_stats.mayor_min_mon = mayor;
        if (f > s_stats.f_max)             s_stats.f_max = f;
        if (hwm < s_stats.hwm_min_mon)     s_stats.hwm_min_mon = hwm;

        printf("%" PRIu32 ",%c,%zu,%zu,%zu,%.3f,%" PRIu32 ",%" PRIu32 ",%" PRIu32 "\n",
               (uint32_t) xTaskGetTickCount(), letra(s_esc), libre, mayor, minimo,
               (double) f, s_stats.fallos, s_stats.perdidos, hwm);
    }

    terminar_tarea(T_MON, BIT_FIN_MON);
}

/* ========================================================================
 * Orquestación (diseno.md, sección 6)
 * ===================================================================== */

typedef struct {
    TaskFunction_t fn;
    const char    *nombre;
    UBaseType_t    prioridad;
    BaseType_t     nucleo;
} def_tarea_t;

static const def_tarea_t k_tareas[N_TAREAS] = {
    [T_PROD] = { tProductor,     "tProductor",     PRIO_PRODUCTOR,  NUCLEO_FLUJO   },
    [T_CONS] = { tConsumidor,    "tConsumidor",    PRIO_CONSUMIDOR, NUCLEO_FLUJO   },
    [T_RES]  = { tReservaGrande, "tReservaGrande", PRIO_RESERVA,    NUCLEO_FLUJO   },
    [T_MON]  = { tMonitor,       "tMonitor",       PRIO_MONITOR,    NUCLEO_MONITOR },
};

static bool crear_tareas(escenario_t esc)
{
    for (int i = 0; i < N_TAREAS; i++) {
        const def_tarea_t *t = &k_tareas[i];
        if (esc == ESC_A) {
            /* [D8] Escenario A: TCB y pila salen del heap. */
            if (xTaskCreatePinnedToCore(t->fn, t->nombre, PILA_TAREA, NULL,
                                        t->prioridad, &s_h[i], t->nucleo) != pdPASS) {
                printf("ERROR: no se pudo crear %s\n", t->nombre);
                return false;
            }
        } else {
            /* [D8] Escenario B: TCB y pila estáticos (.bss), mismo núcleo. */
            s_h[i] = xTaskCreateStaticPinnedToCore(t->fn, t->nombre, PILA_TAREA, NULL,
                                                   t->prioridad, s_pila[i], &s_tcb[i],
                                                   t->nucleo);
            if (s_h[i] == NULL) {
                printf("ERROR: no se pudo crear %s\n", t->nombre);
                return false;
            }
        }
    }
    return true;
}

static void borrar_tareas(void)
{
    for (int i = 0; i < N_TAREAS; i++) {
        if (s_h[i] != NULL) {
            vTaskDelete(s_h[i]);
            s_h[i] = NULL;
        }
    }
    /* Las pilas y TCB dinámicos de A los libera la tarea idle: se le da tiempo. */
    vTaskDelay(pdMS_TO_TICKS(200));
}

static void correr_escenario(escenario_t esc)
{
    char e = letra(esc);

    /* Estado limpio para el escenario. */
    s_stats = (stats_t) {
        .mayor_min_res = SIZE_MAX,
        .mayor_min_mon = SIZE_MAX,
        .hwm_min_mon   = UINT32_MAX,
    };
    s_esc = esc;
    xQueueReset(s_qMensajes);
    xQueueReset(s_qLibres);
    xEventGroupClearBits(s_eg, BITS_TODOS);

    if (esc == ESC_B) {
        /* [D5] Se cargan los POOL_N bloques en la lista de libres. */
        for (int i = 0; i < POOL_N; i++) {
            uint8_t *p = s_pool[i];
            xQueueSend(s_qLibres, &p, 0);
        }
    }

    /* Reproducibilidad (C5): suma de los 100 primeros tamaños con un LCG
     * aparte, de modo que no depende de la ejecución. */
    uint32_t lcg = SEMILLA;
    uint32_t suma100 = 0;
    for (int i = 0; i < 100; i++) {
        suma100 += (uint32_t) tam_mensaje(lcg_siguiente(&lcg));
    }
    printf("SEMILLA,%u,suma100,%" PRIu32 "\n", (unsigned) SEMILLA, suma100);

    if (!crear_tareas(esc)) {
        printf("ERROR: escenario %c abortado\n", e);
        xEventGroupSetBits(s_eg, BIT_PARAR);
        borrar_tareas();
        return;
    }

    /* Estado de partida: después de crear tareas y colas, antes del flujo. */
    size_t libre0 = heap_caps_get_free_size(MALLOC_CAP_8BIT);
    size_t mayor0 = heap_caps_get_largest_free_block(MALLOC_CAP_8BIT);
    printf("ESCENARIO,%c,inicio,%zu,%zu,%.3f\n", e, libre0, mayor0,
           (double) indice_f(libre0, mayor0));
    printf("tick,escenario,libre,mayor,minimo,F,fallos,perdidos,hwm\n");

    xEventGroupSetBits(s_eg, BIT_INICIO);
    vTaskDelay(pdMS_TO_TICKS(DURACION_ESCENARIO_S * 1000));

    /* Parada ordenada: el productor deja de producir, el consumidor vacía la
     * cola y libera lo retenido, la sonda no retiene X y el monitor termina. */
    xEventGroupSetBits(s_eg, BIT_PARAR);
    EventBits_t bits = xEventGroupWaitBits(s_eg, BITS_FIN, pdFALSE, pdTRUE,
                                           pdMS_TO_TICKS(ESPERA_FIN_MS));
    if ((bits & BITS_FIN) != BITS_FIN) {
        printf("AVISO: no todas las tareas confirmaron la parada (bits=0x%02x)\n",
               (unsigned) (bits & BITS_FIN));
    }

    /* Resumen del escenario. */
    resumen_t *r = &s_resumen[esc];
    r->ejecutado = true;
    r->mayor_min = (s_stats.mayor_min_res < s_stats.mayor_min_mon)
                   ? s_stats.mayor_min_res : s_stats.mayor_min_mon;
    r->f_max = s_stats.f_max;
    r->fallos = s_stats.fallos;
    r->perdidos = s_stats.perdidos;
    r->desbordes_ret = s_stats.desbordes_ret;
    r->hwm_min = s_stats.hwm_min_mon;
    for (int i = 0; i < N_TAREAS; i++) {
        if (s_stats.hwm_fin[i] < r->hwm_min) {
            r->hwm_min = s_stats.hwm_fin[i];
        }
    }

    borrar_tareas();

    if (esc == ESC_A) {
        /* Tras liberar todo, TLSF fusiona los bloques libres vecinos: el heap
         * debe volver al estado previo a A (sin memoria perdida). */
        printf("LIMPIEZA,A,%zu,%zu\n",
               heap_caps_get_free_size(MALLOC_CAP_8BIT),
               heap_caps_get_largest_free_block(MALLOC_CAP_8BIT));
    }
}

void app_main(void)
{
    printf("\n== Proyecto final RTOS, tema 3: fragmentacion del heap ==\n");
    printf("ESP-IDF %s | X_RESERVA=%u R=%d VIDA_LARGA_CADA=%d VIDA_LARGA_CICLOS=%d "
           "POOL=%dx%d PERIODO=%d ms DURACION=%d s\n",
           esp_get_idf_version(), (unsigned) X_RESERVA, RETENCION_MAX, VIDA_LARGA_CADA,
           VIDA_LARGA_CICLOS, POOL_N, POOL_TAM_BLOQUE, PERIODO_PRODUCTOR_MS,
           DURACION_ESCENARIO_S);

    /* Regiones del heap con memoria accesible por bytes (la que usa malloc). */
    heap_caps_print_heap_info(MALLOC_CAP_8BIT);

    /* [D7] Colas y event group estáticos, creados una sola vez para los dos
     * escenarios. */
    s_qMensajes = xQueueCreateStatic(LONG_Q_MENSAJES, sizeof(uint8_t *),
                                     s_qMensajes_buf, &s_qMensajes_ctrl);
    s_qLibres = xQueueCreateStatic(POOL_N, sizeof(uint8_t *),
                                   s_qLibres_buf, &s_qLibres_ctrl);
    s_eg = xEventGroupCreateStatic(&s_eg_ctrl);

#if (DEMO_ESCENARIO & DEMO_A)
    correr_escenario(ESC_A);
#endif
#if (DEMO_ESCENARIO & DEMO_B)
    correr_escenario(ESC_B);
#endif

    for (int i = 0; i < 2; i++) {
        resumen_t *r = &s_resumen[i];
        if (r->ejecutado) {
            printf("RESUMEN,%c,%zu,%.3f,%" PRIu32 ",%" PRIu32 ",%" PRIu32 ",%" PRIu32 "\n",
                   letra((escenario_t) i), r->mayor_min, (double) r->f_max, r->fallos,
                   r->perdidos, r->hwm_min, r->desbordes_ret);
        }
    }
    printf("FIN DE LA DEMO\n");
}
