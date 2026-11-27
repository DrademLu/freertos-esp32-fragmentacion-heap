# Fase 4: código con IA y verificación

Objetivo: obtener de la IA el firmware de la demostración a partir de la especificación, comprobar en Wokwi que **funciona** (aún sin calibrar) y revisar el código con el checklist del curso. La calibración de X y los criterios definitivos C1 y C2 se resuelven en la Fase 5.

Tiempo estimado: 2 a 3 horas.

Regla de la guía: **no se pide código antes del commit del diseño (paso 0)**.

---

## 0. Cerrar la Fase 3: registrar el diseño

1. Revisar en `docs/diseno.md` los cambios aceptados hoy:
   - [ ] La sección 0 tiene las 13 filas marcadas, y D4, D9 y D12 están en su versión revisada.
   - [ ] La sección 2 define la **región principal** y la métrica `libre_reg`.
   - [ ] La sección 8 tiene el C1 nuevo: `libre_reg > X > mayor`.
   - [ ] La sección 9 tiene todos los parámetros como `#define` y las palancas en el orden X → vida larga → R = 16.
2. Revisar la Entrada 2 de `docs/bitacora_prompts.md`.
3. Hacer el commit **solo** de la documentación y subirlo (este es el repositorio propio del proyecto, `freertos-esp32-fragmentacion-heap`):
   ```powershell
   git add docs/plan.md docs/diseno.md docs/bitacora_prompts.md docs/fase1_entorno.md PASOS_FASE4.md logs/build_settarget.txt
   git commit -m "Fase 3: diseño de la demostración registrado antes de usar la IA"
   git push
   ```
   `logs/build_settarget.txt` aparece en la lista porque se borró: así el borrado entra en el commit.
4. Anotar el hash del commit (`git log --oneline -1`): __________

   Sirve de prueba de que el diseño es anterior al código. El tutor puede comprobarlo con `git log`.

---

## 1. Entregar la especificación a la IA

1. Abrir una conversación nueva con la IA (Claude Code en esta carpeta). Así la especificación es lo único que guía el código y la bitácora queda limpia.
2. Copiar **tal cual** el bloque de abajo como prompt. Si se le cambia algo, anotar el cambio en la bitácora.
3. Pegar el mismo texto en la Entrada 3 de `docs/bitacora_prompts.md`.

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

---

## 2. Recibir el código

- [ ] La IA leyó `docs/diseno.md` (lo dice o lo cita).
- [ ] Anotar en la bitácora cualquier pregunta de la IA y la respuesta. Si propone cambiar el diseño, **no aceptarlo sin más**: si el cambio es necesario, se actualiza `diseno.md` y se registra el cambio con fecha.
- [ ] Guardar en la bitácora un resumen de lo que entregó (archivos y número de líneas).

---

## 3. Compilar

```powershell
. C:\Espressif\tools\Microsoft.v6.0.PowerShell_profile.ps1
idf.py build 2>&1 | Tee-Object logs\build_fase4.txt
Select-String -Path logs\build_fase4.txt -Pattern "warning:" | Measure-Object
```

- [ ] `Project build complete`.
- [ ] **0 advertencias** (criterio C6). Si hay alguna, se le pide a la IA que la corrija y se anota en la bitácora.

---

## 4. Primera corrida en Wokwi (funcional, sin calibrar)

1. En una terminal, dentro de `demo_heap`:
   ```powershell
   C:\Espressif\tools\python\v6.0\venv\Scripts\python.exe guardar_log.py --etiqueta f4_prueba1
   ```
2. `F1` → **Wokwi: Start Simulator**. La demo dura unos 2.5 minutos y el script se detiene solo con `FIN DE LA DEMO`.

### Qué se debe observar, en orden

| # | Salida | Comprobación |
| --- | --- | --- |
| 1 | Encabezado y `Heap summary` | [ ] Cuatro regiones. La región `0x3FFB...` (principal) es unos 24 KB **más chica** que en la Fase 1 (183 392 B) porque ahora el pool está en `.bss` |
| 2 | `ESCENARIO,A,inicio,...` | [ ] Anotar `mayor` y F₀ de A |
| 3 | `SEMILLA,12345,suma100,...` | [ ] Debe ser **52374** (valor calculado de antemano) |
| 4 | CSV cada segundo | [ ] 60 líneas de A aprox. `perdidos` = 0 y `hwm` ≥ 512 |
| 5 | `RESERVA,...,A,...` cada 5 s | [ ] 12 líneas aprox. Con X provisional = 120 000 lo normal es `OK`. **Que aún no falle no es un error**: se calibra en la Fase 5. Anotar el `mayor` mínimo y el `huecos_reg` máximo |
| 6 | `LIMPIEZA,A,...` | [ ] `libre` y `mayor` vuelven a valores parecidos a los de `ESCENARIO,A,inicio`, o mayores porque las pilas de A ya se liberaron. Si quedan muy por debajo, hay una fuga |
| 7 | `ESCENARIO,B,inicio,...` y CSV de B | [ ] `libre` y `mayor` **no cambian** durante los 60 s (C2), salvo en la muestra en que la sonda retiene X |
| 8 | `RESERVA,...,B,...` | [ ] Todas `OK` (C3) |
| 9 | `RESUMEN,A,...` y `RESUMEN,B,...` | [ ] En B: `fallos` = 0 y `perdidos` = 0 |
| 10 | `FIN DE LA DEMO` | [ ] Un solo `rst:` (el arranque) y ningún `Guru Meditation` |

3. Repetir la corrida con `--etiqueta f4_prueba2`.
   - [ ] La línea `SEMILLA` es **idéntica** en las dos corridas (C5).

### Si algo falla

| Síntoma | Causa probable | Qué hacer |
| --- | --- | --- |
| `Guru Meditation` / `LoadProhibited` | `free` de un bloque del pool, puntero sin comprobar `NULL` o desborde de pila | Ver la dirección en el *backtrace*, buscar la causa en el código y anotarla como error de la IA |
| `Stack canary watchpoint triggered` | Pila de 3072 B insuficiente (probablemente `tMonitor` por `printf` con `float`) | Subir **solo** esa pila, medir el `hwm` y registrarlo como desviación del diseño (D8) |
| `perdidos` > 0 en B | Pool agotado: retención mayor de lo calculado | Comprobar el arreglo de retenidos del consumidor |
| `LIMPIEZA` muy por debajo del inicio | Mensajes sin liberar o tareas sin borrar | Revisar la secuencia de parada |
| El script no conecta | Falta `rfc2217ServerPort = 4000` o la simulación no está corriendo | Revisar `wokwi.toml` |

---

## 5. Revisión del código por palabras clave (C6)

En PowerShell, dentro de `demo_heap`:

```powershell
$p = "main\main.c"
Select-String -Path $p -Pattern "delay\(|Serial\.|setup\(|loop\(|rand\(|srand\("
Select-String -Path $p -Pattern "taskENTER_CRITICAL\(\)"
Select-String -Path $p -Pattern "esp_get_free_heap_size|heap_[1-5]|configTOTAL_HEAP_SIZE"
Select-String -Path $p -Pattern "\* *4\b|sizeof\(StackType_t\)"
Select-String -Path $p -Pattern "malloc\(" -Context 0,3
Select-String -Path $p -Pattern "free\(" -Context 2,0
Select-String -Path $p -Pattern "printf" | Select-String -Pattern "%d|%ld|%u" 
```

| Búsqueda | Qué debe salir |
| --- | --- |
| APIs de Arduino y `rand` | [ ] Nada |
| `taskENTER_CRITICAL()` sin argumento | [ ] Nada (en ESP-IDF lleva un *spinlock*) |
| `esp_get_free_heap_size`, `heap_1` a `heap_5` | [ ] Nada |
| Pila en palabras (`* 4`) | [ ] Nada |
| `malloc(` | [ ] **Cada** `malloc` va seguido de una comprobación de `NULL` |
| `free(` | [ ] Ningún `free` recibe un puntero del pool. Solo se libera en A, o la sonda libera X |
| `printf` | [ ] `size_t` con `%zu` y `uint32_t` con `PRIu32` (los `%d` con `int` están bien) |

Revisión manual, que no se resuelve con palabras clave:

- [ ] El *callback* de `heap_caps_walk` no llama a `printf` ni a `malloc`.
- [ ] La región principal se elige por `end − start`, no por una dirección fija en el código.
- [ ] Prioridades, núcleos y periodos iguales a la sección 3 (comparar línea por línea).
- [ ] En B, la tarea se crea con `xTaskCreateStaticPinnedToCore` (o equivalente) en el núcleo del diseño.
- [ ] Las etiquetas `[D1]` a `[D13]` aparecen donde corresponde.
- [ ] Los periodos usan `vTaskDelayUntil` / `xTaskDelayUntil` (periodo fijo) y no `vTaskDelay`, que acumula deriva.

Cada hallazgo se registra en la bitácora con el formato **error → por qué está mal → corrección**. Si se pide la corrección a la IA, se anota el prompt.

---

## 6. Preparar la defensa (mientras el código está fresco)

Elegir 5 líneas al azar de `main.c` y explicar en voz alta qué hacen y por qué. Mínimo:

- [ ] Por qué `xQueueReceive(qLibres, &p, 0)` lleva espera 0 (D6).
- [ ] Qué protege a `qLibres` sin un mutex (las colas de FreeRTOS son seguras entre tareas).
- [ ] Qué hace el *callback* de `heap_caps_walk` y por qué no puede imprimir.
- [ ] Por qué en B no hay `free()` y qué pasaría si lo hubiera.
- [ ] Qué significa `hwm` en bytes y por qué en ESP-IDF no son palabras.

---

## 7. Registrar en la bitácora (Entrada 3)

Plantilla para `docs/bitacora_prompts.md`:

```markdown
## Entrada 3 — Fase 4: código de la demostración (fecha)

**Prompt:** (pegar la especificación tal cual; anotar si se cambió algo)

**Qué entregó la IA:** (archivos, líneas, preguntas que hizo)

**Verificación:** compilación (advertencias: n), corridas f4_prueba1 y f4_prueba2, checklist del paso 5.

**Errores de la IA detectados:**

| # | Error | Cómo se detectó | Por qué está mal | Corrección |
| --- | --- | --- | --- | --- |
```

---

## 8. Cierre de la fase

- [ ] Compila con 0 advertencias.
- [ ] Las dos corridas llegan a `FIN DE LA DEMO` sin reinicios.
- [ ] B cumple C2 y C3, C4 se cumple en A y B, y C5 se cumple.
- [ ] C1 **todavía no se exige**: queda para la Fase 5 (calibración de X y palancas).
- [ ] Checklist de palabras clave completo.
- [ ] Bitácora, Entrada 3, completa.
- [ ] Commit sugerido: `Fase 4: firmware de la demo generado con IA y verificado (sin calibrar)`. Incluye `main/main.c`, `guardar_log.py`, `logs/` y `docs/bitacora_prompts.md`.

Siguiente: **Fase 5, calibración**. Con las líneas `RESERVA` de A se fija X dentro de la ventana `mayor < X < libre_reg`, se aplican las palancas en el orden registrado si hace falta y se generan las gráficas.
