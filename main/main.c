/*
 * Proyecto final RTOS, tema 3: gestión de memoria en FreeRTOS y ESP-IDF.
 *
 * FASE 1: prueba del entorno (no es la demostración).
 * Comprueba que las funciones de métricas del heap que usará tMonitor
 * compilan y devuelven valores coherentes en Wokwi:
 *   - heap_caps_print_heap_info(): regiones del heap (DRAM, D/IRAM, PSRAM).
 *   - heap_caps_get_free_size(), heap_caps_get_largest_free_block() y
 *     heap_caps_get_minimum_free_size() con MALLOC_CAP_8BIT.
 *   - uxTaskGetStackHighWaterMark(): en ESP-IDF devuelve BYTES, no palabras.
 * Además provoca a propósito un hueco en el heap para ver que "mayor"
 * puede ser menor que "libre": la idea de la demo en miniatura.
 */
#include <stdio.h>
#include <stdlib.h>
#include <inttypes.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_heap_caps.h"
#include "esp_idf_version.h"
#include "esp_chip_info.h"

/* Imprime una línea CSV con las métricas del heap de 8 bits (DRAM accesible
 * por bytes, la que usa malloc). F = 1 - mayor/libre es el índice de
 * fragmentación. */
static void imprimir_metricas(const char *etiqueta)
{
    size_t libre  = heap_caps_get_free_size(MALLOC_CAP_8BIT);
    size_t mayor  = heap_caps_get_largest_free_block(MALLOC_CAP_8BIT);
    size_t minimo = heap_caps_get_minimum_free_size(MALLOC_CAP_8BIT);
    float  f      = (libre > 0) ? 1.0f - (float) mayor / (float) libre : 0.0f;
    UBaseType_t hwm = uxTaskGetStackHighWaterMark(NULL);   /* bytes en ESP-IDF */

    printf("%" PRIu32 ",%s,%zu,%zu,%zu,%.3f,%u\n",
           (uint32_t) xTaskGetTickCount(), etiqueta, libre, mayor, minimo,
           (double) f, (unsigned) hwm);
}

void app_main(void)
{
    esp_chip_info_t chip;
    esp_chip_info(&chip);
    printf("\n== Fase 1: prueba de metricas de heap ==\n");
    printf("ESP-IDF %s, nucleos=%d, revision=%d, tick=%d Hz\n",
           esp_get_idf_version(), chip.cores, chip.revision, configTICK_RATE_HZ);

    /* Regiones del heap: sirve como figura para explicar heap_caps. */
    heap_caps_print_heap_info(MALLOC_CAP_8BIT);

    /* PSRAM: 0 B si el diagrama no declara psramSize (caso esperado). */
    printf("Total interno=%zu B, total PSRAM=%zu B\n",
           heap_caps_get_total_size(MALLOC_CAP_INTERNAL),
           heap_caps_get_total_size(MALLOC_CAP_SPIRAM));

    printf("tick,etapa,libre,mayor,minimo,F,hwm\n");
    imprimir_metricas("inicio");

    /* Mini prueba de fragmentación: se reservan bloques de 4 KB y se libera
     * uno de cada dos. Queda memoria libre, pero en huecos de 4 KB separados
     * por bloques ocupados, así que el bloque mayor no crece en la misma
     * proporción que el libre total. */
    enum { N = 16, TAM = 4096 };
    void *bloques[N] = { 0 };
    int reservados = 0;
    for (int i = 0; i < N; i++) {
        bloques[i] = malloc(TAM);
        if (bloques[i] == NULL) {          /* nunca usar un puntero sin comprobar */
            printf("malloc(%d) fallo en i=%d\n", TAM, i);
            break;
        }
        reservados++;
    }
    imprimir_metricas("reservados");

    for (int i = 0; i < reservados; i += 2) {
        free(bloques[i]);
        bloques[i] = NULL;
    }
    imprimir_metricas("huecos");

    for (int i = 1; i < reservados; i += 2) {
        free(bloques[i]);
        bloques[i] = NULL;
    }
    imprimir_metricas("liberado");

    printf("== Fin de la prueba ==\n");
    while (1) {
        vTaskDelay(pdMS_TO_TICKS(1000));
        imprimir_metricas("reposo");
    }
}
