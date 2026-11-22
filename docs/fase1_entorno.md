# Fase 1: preparación del entorno

Fecha: 21 de noviembre de 2026

## Entorno

| Elemento | Valor |
| --- | --- |
| Framework | ESP-IDF **v6.0** (EIM, `C:\esp\v6.0\esp-idf`), el mismo de la Práctica 5 |
| Destino | `esp32` (`idf.py set-target esp32`) |
| Simulador | Wokwi para VS Code 4.1.0, `wokwi.toml` con `rfc2217ServerPort = 4000` |
| Circuito | `diagram.json` del curso (`hardware/diagram.json`), confirmado igual al de `Practicas/Practica_5/03_clase3`. Sin componentes nuevos; la demo solo usa el monitor serie |
| Compilación | Sin errores y con **0 advertencias**. `demo_heap.bin` = 0x21e70 B (87 % libre en la partición) |

**Desviación a declarar en el informe:** la guía pide ESP-IDF v5.x y se usa v6.0, igual que en la Práctica 5. Las funciones de heap que usa la demo (`heap_caps_*`, `uxTaskGetStackHighWaterMark`, `xTaskCreateStatic`) tienen la misma interfaz en v5.x.

## Hechos verificados

1. **El asignador de ESP-IDF es TLSF.** `components/heap/multi_heap.c` incluye `tlsf.h` y existe el directorio `components/heap/tlsf`. Con `CONFIG_HEAP_TLSF_USE_ROM_IMPL` se usa la implementación de TLSF que ya viene en la ROM del chip. Esto cierra el "punto a confirmar" del plan para la versión instalada.
2. **PSRAM en Wokwi** ([docs.wokwi.com/guides/esp32](https://docs.wokwi.com/guides/esp32), consultada el 21/11/2026):
   - `psramSize` es un atributo de la placa en `diagram.json`, en MB, con valores "2", "4" u "8". Por defecto es "4". `psramType` puede ser "quad" (por defecto) u "octal".
   - Aunque el simulador ofrezca PSRAM, ESP-IDF solo la añade al heap si `CONFIG_SPIRAM=y`. El `sdkconfig` del proyecto no lo activa, así que el heap queda solo en la RAM interna. La prueba lo comprueba al imprimir `total PSRAM` (se espera 0 B).
   - **Decisión:** no se usa PSRAM. La fragmentación se mide en la DRAM interna, que es donde el nodo del curso reserva sus mensajes.
3. **Limitaciones de Wokwi para la sección de Discusión:** la CPU se limita por defecto a unos 8 MHz (`cpuFrequency = "auto"`), pero los periféricos y los temporizadores conservan su temporización. Los tiempos de ejecución medidos con `esp_timer_get_time()` no representan al chip real, así que solo se comparan entre A y B. La documentación no dice nada sobre la exactitud del heap. Como el heap lo maneja el firmware (TLSF) y no el simulador, su comportamiento debería ser igual al del chip real.

## Prueba de métricas (`main/main.c`, solo para esta fase)

Imprime `heap_caps_print_heap_info(MALLOC_CAP_8BIT)` y una línea CSV `tick,etapa,libre,mayor,minimo,F,hwm` en cuatro momentos:

| Etapa | Qué se hace | Qué se espera |
| --- | --- | --- |
| `inicio` | Nada | F cercano a 0 |
| `reservados` | 16 × `malloc(4096)` | `libre` baja unos 64 KB |
| `huecos` | `free` de los bloques pares | `libre` sube unos 32 KB, pero `mayor` casi no cambia: **F sube** |
| `liberado` | `free` del resto | Los huecos se fusionan y F vuelve al valor inicial |

### Resultado en Wokwi

Total interno=405988 B, total PSRAM=0 B
tick,etapa,libre,mayor,minimo,F,hwm
82,inicio,303844,172032,303844,0.434,2976
86,reservados,238244,110592,238244,0.536,2976
90,huecos,271044,110592,238244,0.592,2976
93,liberado,303844,172032,238244,0.434,2976
