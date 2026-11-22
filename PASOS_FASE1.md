# Fase 1: comprobación manual de la prueba de entorno

Objetivo: confirmar en Wokwi que el firmware arranca y que las métricas de heap que usará `tMonitor` devuelven valores coherentes. Tiempo estimado: 10 minutos.

## 1. Abrir el proyecto

1. En VS Code: *File → Open Folder…* → `Final\demo_heap` (la carpeta que contiene `wokwi.toml`).
2. Comprobar que existen `build\demo_heap.elf` y `build\flasher_args.json`. Si faltan, compilar (paso 2).

## 2. Compilar (solo si se cambió el código o falta `build\`)

En una terminal PowerShell dentro de `Final\demo_heap`:

```powershell
. C:\Espressif\tools\Microsoft.v6.0.PowerShell_profile.ps1
idf.py build
```

- [ ] Termina con `Project build complete`.
- [ ] La salida no tiene ninguna línea con `warning:` (criterio C6).

## 3. Ejecutar la simulación

1. `F1` → **Wokwi: Start Simulator**.
2. Abrir el monitor serie de Wokwi (pestaña inferior del simulador).
3. Dejarlo correr unos 10 s y pausar.

## 4. Qué se debe observar

### 4.1 Encabezado

```
== Fase 1: prueba de metricas de heap ==
ESP-IDF v6.0..., nucleos=2, revision=..., tick=1000 Hz
```

- [ ] `nucleos=2` y `tick=1000 Hz`.

### 4.2 Regiones del heap (`heap_caps_print_heap_info`)

Aparece un bloque `Heap summary for capabilities 0x00000004:` con varias líneas `At 0x3ff... len ... free ... largest_free_block ...` y una línea final `Totals:`.

- [ ] Hay **varias regiones** con direcciones `0x3FF...` (DRAM) y quizá `0x400...` (D/IRAM). Anotar cuántas son y su `len`: sirven de figura para explicar `heap_caps` en el marco teórico.
- [ ] `Total PSRAM=0 B`. Confirma que, aunque Wokwi simula 4 MB de PSRAM por defecto, ESP-IDF no la usa porque `CONFIG_SPIRAM` está desactivado.

### 4.3 Líneas CSV

Encabezado: `tick,etapa,libre,mayor,minimo,F,hwm`

| Etapa | Comprobación |
| --- | --- |
| `inicio` | Anotar `libre`, `mayor` y `F`. **F no será 0**: el heap está repartido en varias regiones no contiguas, así que el bloque mayor nunca puede ser igual al libre total. Ver la nota del paso 6 |
| `reservados` | `libre` baja unos 65 KB respecto a `inicio` (16 × 4096 B más la cabecera de cada bloque) |
| `huecos` | `libre` sube unos 32 KB respecto a `reservados`, pero `mayor` sube mucho menos o nada. Los huecos de 4 KB quedan separados por bloques ocupados: **esto es fragmentación externa** |
| `liberado` | `libre` y `mayor` vuelven aproximadamente a los valores de `inicio`. TLSF fusiona los huecos contiguos |
| `reposo` | Una línea por segundo con valores constantes |

- [ ] `minimo` es menor o igual que el `libre` más bajo visto (corresponde a la etapa `reservados`).
- [ ] `hwm` (margen de pila de `app_main`, en bytes) es ≥ 512 B. Si es menor, hay que subir `CONFIG_ESP_MAIN_TASK_STACK_SIZE`.
- [ ] No aparece `malloc(4096) fallo`.
- [ ] No hay reinicios: ni `rst:` repetido ni `Guru Meditation`.

## 5. Guardar la evidencia

1. Copiar toda la salida del monitor serie (desde `== Fase 1` hasta algunas líneas `reposo`).
2. Guardarla en `logs\fase1_prueba.txt`.
3. Tomar una captura del bloque `Heap summary` y guardarla en `docs\capturas\fase1_heap_info.png`.
4. Pegar los valores de las cuatro etapas en la sección "Resultado en Wokwi" de `docs\fase1_entorno.md`.

## 6. Nota para el diseño (revisar con los datos de `inicio`)

Si F en `inicio` ya es alto (por ejemplo, mayor que 0.5), hay que ajustar la Fase 3. El índice `F = 1 − mayor/libre` mezcla dos efectos: la división en regiones, que es fija y existe desde el arranque, y la fragmentación causada por el programa. Hay dos opciones:

- **(a)** Reportar ΔF respecto al valor de arranque.
- **(b)** Dar más peso a `mayor` en las conclusiones: la hipótesis y el criterio C1 ya se basan en `mayor < X < libre`, no en F.

La decisión se toma con los números medidos y se registra en `docs/diseno.md` antes de pedir código a la IA.

## 7. Cierre de la fase

- [ ] Todas las casillas de los pasos 2 a 4 marcadas.
- [ ] `logs\fase1_prueba.txt` y la captura guardados.
- [ ] Commit sugerido: `Fase 1: entorno y prueba de metricas de heap`. `build\` y `sdkconfig` ya están en `.gitignore`.
