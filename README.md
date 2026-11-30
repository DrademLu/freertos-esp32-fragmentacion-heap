# Fragmentación del heap en FreeRTOS sobre ESP-IDF: `malloc` frente a un pool estático

Proyecto final del módulo de sistemas embebidos con RTOS (Universidad de Cuenca), **Tema 3: gestión de memoria en FreeRTOS y ESP-IDF**. La demostración corre en el simulador Wokwi, sobre un ESP32 con ESP-IDF y FreeRTOS, y usa el circuito del curso (`diagram.json`) sin componentes nuevos: solo necesita el monitor serie.

**Entregables de la guía en este repositorio:** `diagram.json` y `wokwi.toml` (circuito y simulación) · **tabla de diseño** en [`docs/diseno.md`](docs/diseno.md) (sección 3, tareas; sección 4, recursos; sección 0, decisiones D1 a D13, registrada antes de usar la IA) · código comentado en [`main/main.c`](main/main.c) · este README, con [lo que se debe observar](#qué-se-debe-observar-en-el-monitor-serie) · diagramas de arquitectura en [`docs/arquitectura_diagramas.md`](docs/arquitectura_diagramas.md).

## Qué demuestra

El mismo flujo de mensajes del nodo de monitoreo del curso (lecturas del sensor y registros que circulan por colas) se ejecuta dos veces:

| Escenario | Cómo se obtiene la memoria de cada mensaje | Qué pasa |
| --- | --- | --- |
| **A** | `malloc` del tamaño exacto (32 a 1024 B) y `free` al consumirlo | El heap se fragmenta: una reserva grande falla aunque, con la memoria libre unida, sí habría cabido |
| **B** | Un bloque de 1024 B de un **pool estático** de 24 bloques en `.bss` | El heap no cambia; la reserva grande siempre tiene éxito |

Cada 5 s, la tarea `tReservaGrande` intenta reservar X bytes, como haría un búfer de envío por red. Justo antes, mide el heap con `heap_caps_walk` y deja en el log una línea `RESERVA` con el estado que precedió al intento.

**Resultado (corridas finales):** en A, **9 de 12** reservas de 112 640 B fallan **por fragmentación**, con a lo sumo 4.9 KB en huecos. En B, el bloque libre mayor se mantiene constante en 131 072 B y las 12 reservas tienen éxito.

## Requisitos

- ESP-IDF **v6.0** (la guía pide v5.x; se usó v6.0, que tiene la misma interfaz `heap_caps_*` y es la versión de las prácticas del curso).
- VS Code con la extensión **Wokwi**. El archivo `wokwi.toml` ya apunta al binario y abre el puerto serie RFC2217 en `localhost:4000`.
- Python con `pyserial`, el que trae ESP-IDF, para capturar y verificar el log. Para las gráficas hace falta además `matplotlib`.
- La ruta del proyecto no debe tener caracteres que no sean ASCII.

## Cómo ejecutarlo

En PowerShell, dentro de esta carpeta:

```powershell
. C:\Espressif\tools\Microsoft.v6.0.PowerShell_profile.ps1     # o el script de activación de su instalación
idf.py set-target esp32                                        # solo la primera vez
idf.py build                                                   # debe terminar con 0 advertencias
python guardar_log.py --etiqueta prueba                        # espera a que arranque la simulación
```

Después, en VS Code: **F1 → Wokwi: Start Simulator**. La demo dura unos 2.5 minutos (60 s por escenario más la limpieza). `guardar_log.py` se detiene solo al leer `FIN DE LA DEMO` y escribe, al final del log, la verificación de los criterios C1 a C5.

Para analizar logs ya guardados sin conectarse:

```powershell
python guardar_log.py --analizar logs\log_20261127_114439_f5_final1.txt logs\log_20261127_114838_f5_final2.txt
python graficas.py logs\log_20261127_114439_f5_final1.txt          # figuras en logs\graficas\
```

## Qué se debe observar en el monitor serie

| Momento | Línea | Qué mirar |
| --- | --- | --- |
| Arranque | `ESP-IDF v6.0 \| X_RESERVA=112640 R=16 VIDA_LARGA_CADA=16 ...` | Los parámetros con que se compiló el firmware |
| Arranque | `Heap summary for capabilities 0x00000004` | **Cuatro regiones no contiguas.** La principal empieza en `0x3FFBC760`, justo donde termina `.bss`: el pool y las pilas estáticas se descuentan de ella |
| Inicio de A | `ESCENARIO,A,inicio,253284,122880,0.515` | El índice F = 1 − mayor/libre ya vale 0.5 **sin fragmentación**, porque mezcla regiones que no pueden unirse |
| Cada 1 s | `tick,escenario,libre,mayor,minimo,F,fallos,perdidos,hwm` | En A, `mayor` oscila entre 110 592 y 118 784 B |
| Cada 5 s | `RESERVA,10091,A,112640,246520,110592,118596,4892,FALLO` | **La evidencia.** La región tenía 118 596 B libres, 4 892 B de ellos en huecos. Unida, esa memoria permitía reservar 114 688 B, más que X, pero dividida solo garantizaba 110 592 B y la reserva falló |
| Fin de A | `LIMPIEZA,A,266020,131072` | Igual al arranque: 0 B perdidos. Al liberar todo, TLSF fusiona los bloques y la fragmentación desaparece |
| Escenario B | CSV con `266020,131072` en todas las líneas | El heap **no cambia**; todas las `RESERVA` de B dan `OK` |
| Cierre | `RESUMEN,A,...` y `RESUMEN,B,...`, luego `FIN DE LA DEMO` | Fallos, mensajes perdidos y margen de pila de cada escenario |

Formato de `RESERVA`: `RESERVA,tick,escenario,X,libre,mayor,libre_reg,huecos_reg,OK|FALLO`. `libre_reg` es la memoria libre de la región principal y `huecos_reg`, la parte de ella que no está en su bloque mayor.

## Criterios de verificación (se comprueban en el log)

| # | Criterio | Resultado final |
| --- | --- | --- |
| C1 | En A, alguna reserva falla con `mayor < X ≤ fit(libre_reg)`: con la memoria libre unida, TLSF sí podría servir X | Cumple: 9 de 9 fallos son por fragmentación |
| C2 | En B, `libre` y `mayor` no bajan durante 60 s | Cumple |
| C3 | En B no hay reservas fallidas ni mensajes perdidos | Cumple |
| C4 | Margen de pila ≥ 512 B en todas las tareas | Cumple (mínimo 1 964 B) |
| C5 | Dos corridas idénticas: semilla, líneas `RESERVA` y monitor | Cumple (24/24 y 120/120 líneas) |
| C6 | Compila sin advertencias, sin APIs de Arduino y con `malloc` siempre comprobado | Cumple |

`fit()` replica `tlsf_fit_size()` de ESP-IDF (`components/heap/tlsf/tlsf.c`). Esa función redondea el bloque libre hacia abajo a su subclase de TLSF, de 4 096 B entre 64 y 128 KiB. La historia de los criterios, incluido un falso positivo detectado y corregido, está en `docs/diseno.md` (sección 12).

## Parámetros (`#define` al inicio de `main/main.c`)

| Parámetro | Valor | Significado |
| --- | --- | --- |
| `TAM_MIN`, `TAM_MAX` | 32, 1024 B | Tamaño de los mensajes (generador congruencial con semilla 12345) |
| `PERIODO_PRODUCTOR_MS` | 50 ms | Un mensaje cada 50 ms |
| `RETENCION_MAX` | 16 | El consumidor retiene cada mensaje de 1 a 16 mensajes recibidos |
| `VIDA_LARGA_CADA`, `VIDA_LARGA_CICLOS` | 16, 100 | 1 de cada 16 mensajes vive 100 ciclos (un registro histórico) |
| `POOL_N`, `POOL_TAM_BLOQUE` | 24, 1024 B | Pool del escenario B |
| `X_RESERVA` | 112 640 B | Reserva grande de la sonda (calibrada en la Fase 5) |
| `DURACION_ESCENARIO_S` | 60 s | Duración de cada escenario |
| `DEMO_ESCENARIO` | `DEMO_AB` | `DEMO_A`, `DEMO_B` o ambos en secuencia |

## Tareas

| Tarea | Prioridad | Núcleo | Periodo | Función |
| --- | --- | --- | --- | --- |
| `tProductor` | 5 | 1 | 50 ms | Genera los mensajes (A: `malloc`; B: toma un bloque de `qLibres`) |
| `tConsumidor` | 4 | 1 | por evento | Retiene y libera (A: `free`; B: devuelve el bloque a `qLibres`) |
| `tReservaGrande` | 3 | 1 | 5 s | Mide el heap y pide X bytes |
| `tMonitor` | 2 | 0 | 1 s | Imprime la línea CSV |

Las colas son estáticas en los dos escenarios. En B, las tareas también se crean con memoria estática (`xTaskCreateStaticPinnedToCore`). En el código, cada decisión de diseño está marcada con su etiqueta `[D1]`…`[D12]`.

## Contenido del repositorio

| Ruta | Qué es |
| --- | --- |
| `main/main.c` | Firmware de la demostración, comentado |
| `guardar_log.py` | Captura el monitor serie, separa los CSV y verifica C1 a C5. `--analizar`, `--sugerir-x` |
| `graficas.py` | Figuras de bloque mayor, huecos y ΔF a partir de un log |
| `diagram.json`, `wokwi.toml` | Circuito del curso y configuración de Wokwi |
| `docs/plan.md` | Plan de trabajo del 17/11 |
| `docs/diseno.md` | **Diseño registrado antes de usar la IA** (commit `4ae7b33`): decisiones D1 a D13, criterios y revisiones con fecha |
| `docs/bitacora_prompts.md` | Bitácora de prompts: qué se pidió a la IA, qué entregó, cómo se verificó y qué errores se detectaron |
| `docs/fase1_entorno.md`, `docs/fase5_resultados.md` | Hechos verificados del entorno y resultados finales |
| `docs/defensa_codigo.md` | Explicación de los fragmentos clave del código |
| `PASOS_FASE*.md` | Guías paso a paso de cada fase |
| `logs/` | Logs de todas las corridas. Las corridas inválidas están en `logs/descartados/` |

## Limitaciones

- Wokwi limita la CPU a unos 8 MHz y es determinista: los tiempos no representan al chip real y la igualdad exacta entre corridas es propia del simulador. En hardware real solo se repetiría la tendencia.
- Cada escenario dura 60 s, frente a equipos que funcionan durante meses. No se usa PSRAM.
- La fragmentación demostrada es moderada (huecos ≤ 4.9 KB). Basta para impedir la reserva porque la región trabaja con poco margen.
- El criterio C1 final se adoptó después de agotar las palancas de calibración registradas. Se deduce del código del asignador y lo declaran el diseño y el informe.

## Uso de inteligencia artificial

El firmware y los scripts los generó Claude Code a partir de la especificación de `PASOS_FASE4.md`, sobre el diseño registrado previamente. Todo se verificó en Wokwi y con el checklist del curso. Los errores detectados y sus correcciones están en `docs/bitacora_prompts.md`.
