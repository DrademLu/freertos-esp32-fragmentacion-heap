# Diagramas de la arquitectura del proyecto

Instrucciones para generar los diagramas de bloques y de flujo de la demostración: para las diapositivas, el README o, si hay espacio, el informe. Cada diagrama viene listo en **Mermaid**, un lenguaje de texto que dibuja el diagrama solo, y se puede exportar a PNG o SVG o pasar a draw.io para retocarlo a mano.

Todos los datos (prioridades, núcleos, tamaños, nombres) salen de `main/main.c` y `docs/diseno.md`. Si se cambia el código, hay que actualizar los diagramas.

---

## 1. Cómo dibujarlos

| Herramienta | Pasos | Para qué |
| --- | --- | --- |
| **GitHub** | Pegar el bloque ` ```mermaid ` en cualquier `.md` del repositorio | Se ve solo, sin hacer nada; útil en el README |
| **VS Code** | Instalar la extensión *Markdown Preview Mermaid Support* y abrir la vista previa del `.md` (`Ctrl+Shift+V`) | Revisar mientras se edita |
| **mermaid.live** | Pegar **solo el contenido** del bloque (sin las líneas ` ``` `) en https://mermaid.live → *Actions* → *PNG* o *SVG* | Exportar una imagen para las diapositivas o el informe |
| **draw.io** (diagrams.net) | *Arrange → Insert → Advanced → Mermaid…* y pegar el contenido | Convertirlo en figuras editables y ajustar a mano posiciones, colores y fuentes |

Recomendaciones:
- Para la **presentación**, exportar en **SVG** o en PNG a 2× con el estilo oscuro (sección 2). El archivo va a `Presentacion/assets/`.
- Para el **informe** (IEEE, blanco y negro), usar el estilo claro, exportar en PNG a 300 dpi o en PDF y guardarlo en `Proyecto_F_DE/Figuras/` con un nombre sin espacios (por ejemplo, `arquitectura.png`). **Ojo:** el informe ya ocupa las 6 páginas permitidas; una figura nueva obliga a recortar texto o a sustituir otra figura o tabla.

---

## 2. Estilo (colores de la plantilla)

Para que coincidan con `presentacion.html`, se pega esta línea **como primera línea** de cada diagrama:

**Oscuro (diapositivas):**
```text
%%{init: {'theme':'base','themeVariables':{'background':'#08091F','primaryColor':'#0B0D29','primaryTextColor':'#BDF4FA','primaryBorderColor':'#62E7F5','lineColor':'#62E7F5','secondaryColor':'#0B0D29','tertiaryColor':'#08091F','clusterBkg':'#08091F','clusterBorder':'#62E7F5','edgeLabelBackground':'#08091F','fontFamily':'Arial, Helvetica, sans-serif','fontSize':'16px'}}}%%
```

**Claro (informe):**
```text
%%{init: {'theme':'neutral','themeVariables':{'fontFamily':'Times New Roman, serif','fontSize':'14px'}}}%%
```

**Fuente:** se usa Arial porque está instalada en cualquier equipo. Mermaid mide el texto con la fuente indicada; si esa fuente no existe (por ejemplo Inter, la de las diapositivas, que no viene con Windows), dibuja con otra y **recorta las etiquetas**. Si se quiere Inter, primero hay que instalarla. (Comprobado el 29/11/2026: los cuatro diagramas se validaron con Mermaid 10.9.1 y se dibujaron completos con una fuente instalada.)

Convenciones que usan todos los diagramas:
- **Línea continua:** el flujo de mensajes, común a A y B.
- **Línea punteada:** lo que depende del escenario. Se rotula `A:` (memoria dinámica) o `B:` (pool).
- **Naranja** (`#FF7A59`): el escenario A y los fallos. **Cian** (`#62E7F5`): el escenario B y los éxitos. Son los mismos colores que en las diapositivas.
- **Cilindros:** memoria (heap y pool). **Rectángulos de doble borde:** colas de FreeRTOS.

---

## 3. Diagrama de bloques: arquitectura del firmware

**Qué muestra:** las 4 tareas, sus prioridades y núcleos, las 2 colas estáticas, el pool, el heap y la salida serie, y qué cambia entre el escenario A y el B. Va en la diapositiva 7 (diseño) o en el README.

```mermaid
flowchart LR
    subgraph N1["Núcleo 1 · flujo de mensajes"]
        P["tProductor<br/>prio 5 · cada 50 ms<br/>mensajes de 32–1024 B"]
        C["tConsumidor<br/>prio 4 · por evento<br/>retiene 1–16 ciclos<br/>1 de cada 16: 100 ciclos"]
        R["tReservaGrande<br/>prio 3 · cada 5 s<br/>sonda: pide X = 112 640 B"]
    end
    subgraph N0["Núcleo 0"]
        M["tMonitor<br/>prio 2 · cada 1 s"]
    end

    QM[["qMensajes<br/>cola estática · 32 punteros"]]
    QL[["qLibres<br/>cola estática · 24 punteros"]]
    POOL[("Pool en .bss<br/>24 × 1024 B")]
    HEAP[("Heap DRAM · heap_caps<br/>4 regiones · TLSF")]
    SER["Monitor serie<br/>CSV · RESERVA · RESUMEN"]

    P -->|"puntero al mensaje"| QM
    QM --> C
    P -.->|"A: malloc(n)"| HEAP
    C -.->|"A: free(p)"| HEAP
    QL -.->|"B: toma un bloque"| P
    C -.->|"B: devuelve el bloque"| QL
    POOL --- QL
    R -->|"heap_caps_walk + malloc(X) + free"| HEAP
    M -->|"heap_caps_get_free_size<br/>get_largest_free_block"| HEAP
    R --> SER
    M --> SER

    classDef escA stroke:#FF7A59,stroke-width:2px
    classDef escB stroke:#62E7F5,stroke-width:2px
    class HEAP escA
    class POOL,QL escB
```

**Qué señalar al presentarlo:**
- En **A**, los mensajes salen del heap y vuelven a él en otro orden, lo que deja huecos.
- En **B**, salen del pool por medio de `qLibres` y el heap no se toca.
- La sonda y el monitor solo **miden** el heap; la sonda además lo **prueba** con X.

---

## 4. Diagrama de flujo: secuencia de `app_main`

**Qué muestra:** el orden de ejecución completo de la demo y dónde aparece cada línea del log. Sirve como guion de la demo en vivo y para la sección de metodología.

```mermaid
flowchart TD
    I(["Arranque"]) --> H["heap_caps_print_heap_info<br/>4 regiones del heap"]
    H --> Q["Crear colas y event group estáticos"]
    Q --> A1

    subgraph ESC_A["Escenario A · 60 s · malloc/free"]
        A1["Crear tareas dinámicas<br/>xTaskCreatePinnedToCore"] --> A2["Imprimir SEMILLA y<br/>ESCENARIO,A,inicio"]
        A2 --> A3["BIT_INICIO: arranca el flujo"]
        A3 --> A4["60 s de mensajes<br/>CSV cada 1 s · RESERVA cada 5 s"]
        A4 --> A5["BIT_PARAR: parada ordenada<br/>el consumidor vacía la cola y libera todo"]
        A5 --> A6["Esperar las 4 confirmaciones<br/>y borrar las tareas"]
        A6 --> A7["LIMPIEZA,A<br/>el heap vuelve al arranque"]
    end

    A7 --> B0

    subgraph ESC_B["Escenario B · 60 s · pool estático"]
        B0["Cargar los 24 bloques en qLibres"] --> B1["Crear tareas estáticas<br/>xTaskCreateStaticPinnedToCore"]
        B1 --> B2["Imprimir SEMILLA y<br/>ESCENARIO,B,inicio"]
        B2 --> B3["60 s de mensajes<br/>el heap no cambia"]
        B3 --> B4["Parada ordenada y borrado de tareas"]
    end

    B4 --> F["RESUMEN,A · RESUMEN,B"]
    F --> FIN(["FIN DE LA DEMO"])
```

---

## 5. Diagrama de flujo: la sonda y el criterio C1

**Qué muestra:** cómo `tReservaGrande` mide antes de pedir X y cómo `guardar_log.py` decide si un fallo se debe a la fragmentación o a la falta de capacidad. Es el diagrama que mejor respalda la diapositiva 9 y la pregunta "¿por qué falla si hay memoria?".

```mermaid
flowchart TD
    S(["Cada 5 s o hasta BIT_PARAR"]) --> M1["Medir libre y mayor<br/>heap_caps_get_free_size<br/>heap_caps_get_largest_free_block"]
    M1 --> M2["heap_caps_walk<br/>el callback solo acumula:<br/>sin printf ni malloc"]
    M2 --> M3["Región principal = la de mayor end − start<br/>libre_reg y huecos_reg"]
    M3 --> MX{"malloc(X)<br/>¿NULL?"}
    MX -->|"no"| OK["memset + free inmediato<br/>resultado OK"]
    MX -->|"sí"| FA["fallos++<br/>resultado FALLO"]
    OK --> LOG["Imprimir línea RESERVA"]
    FA --> LOG
    LOG --> S

    LOG -.->|"análisis en guardar_log.py"| D{"¿FALLO y<br/>mayor &lt; X ≤ fit(libre_reg)?"}
    D -->|"sí"| FR["Fallo por FRAGMENTACIÓN<br/>con la memoria unida, X habría cabido"]
    D -->|"no, X &gt; fit(libre_reg)"| CA["Fallo por CAPACIDAD<br/>no cuenta para C1"]

    classDef malo stroke:#FF7A59,stroke-width:2px
    classDef bueno stroke:#62E7F5,stroke-width:2px
    class FA,FR malo
    class OK bueno
```

**Nota para la defensa:** `fit()` reproduce `tlsf_fit_size()` de ESP-IDF, que redondea hacia abajo a la subclase de TLSF (4 096 B entre 64 y 128 KiB). Ejemplo real, tick 10091:
- `libre_reg` = 118 596 B, así que `fit` = 114 688 B ≥ X = 112 640 B;
- `mayor` = 110 592 B < X;
- por tanto, el fallo es por fragmentación.

---

## 6. Diagrama de flujo: cadena de herramientas y evidencia

**Qué muestra:** cómo un cambio en el código termina en una cifra del informe, y que el diseño fue anterior a la IA. Va en la diapositiva 8 (cómo se mide) o en el README.

```mermaid
flowchart LR
    subgraph DIS["Diseño (antes de la IA)"]
        D1["docs/diseno.md<br/>commit 4ae7b33"] --> D2["Especificación<br/>PASOS_FASE4.md"]
    end
    D2 --> IA["Claude Code<br/>genera main.c y scripts"]
    IA --> V["Verificación<br/>0 advertencias · palabras clave<br/>revisión manual"]
    V --> B["idf.py build"]
    B --> W["Wokwi<br/>ESP32 simulado"]
    W -->|"RFC2217 · puerto 4000"| G["guardar_log.py"]
    G --> L[("logs/*.txt<br/>_monitor.csv · _reserva.csv")]
    G --> CR{"C1 … C5"}
    L --> GR["graficas.py"]
    GR --> FIG["heap_mayor · heap_huecos · heap_deltaf"]
    FIG --> INF["Informe IEEE<br/>main.pdf"]
    FIG --> PRE["Presentación<br/>presentacion.html"]
    CR --> BIT["Bitácora de prompts<br/>13 errores de la IA"]
    V --> BIT
```

---

## 7. Mapa de memoria (mejor dibujarlo a mano en draw.io)

Mermaid no dibuja bien barras proporcionales, así que este conviene hacerlo como una fila de rectángulos con anchos **proporcionales al tamaño** (escala sugerida: 1 px ≈ 200 B):

| Bloque | Tamaño | Estilo |
| --- | --- | --- |
| Región `0x3FFAE6E0` | 6 432 B | Contorno cian |
| `.bss`: pool 24 576 B + pilas estáticas 12 288 B + TCB y colas | 37 824 B | Relleno gris oscuro; flecha "se descuenta de la región principal" |
| **Región principal** `0x3FFBC760` | 145 568 B | Relleno cian claro, borde grueso |
| Región `0x3FFE0440` | 15 072 B | Contorno cian |
| Región `0x3FFE4350` | 113 840 B | Contorno cian |

Entre cada región hay que dejar un **hueco visible**: no son contiguas. Debajo va el pie: "libre total 266 020 B · bloque mayor 131 072 B · F₀ = 0.507 sin fragmentar". La diapositiva 5 ya tiene una versión animada de este diagrama.

---

## 8. Si se usa otra herramienta (o una IA que genere diagramas)

Inventario completo para describir la arquitectura sin depender de Mermaid:

**Componentes**
- **Tareas (FreeRTOS, ESP32 de dos núcleos):**

  | Tarea | Prioridad | Núcleo | Periodo |
  | --- | --- | --- | --- |
  | `tProductor` | 5 | 1 | 50 ms |
  | `tConsumidor` | 4 | 1 | por evento |
  | `tReservaGrande` | 3 | 1 | 5 s |
  | `tMonitor` | 2 | 0 | 1 s |

  Pilas de 3 072 B: dinámicas en A, estáticas en B.
- **Colas estáticas:** `qMensajes` (32 punteros) y `qLibres` (24 punteros, la lista de bloques libres del pool).
- **Memoria:**
  - pool de 24 × 1024 B en `.bss`;
  - heap DRAM administrado por `heap_caps` y `multi_heap`, con TLSF en 4 regiones no contiguas.
- **Coordinación:** un *event group* estático con los bits `INICIO`, `PARAR` y `FIN_*` de cada tarea.
- **Salida:** monitor serie con las líneas `ESCENARIO`, `SEMILLA`, CSV cada 1 s, `RESERVA` cada 5 s, `LIMPIEZA`, `RESUMEN` y `FIN DE LA DEMO`.
- **Herramientas en el PC:** `guardar_log.py` (captura y criterios C1 a C5) y `graficas.py` (figuras).

**Relaciones**
- El productor envía punteros por `qMensajes` al consumidor.
- **A:** el productor hace `malloc(n)` y el consumidor, `free(p)` sobre el heap.
- **B:** el productor toma un bloque de `qLibres` (con espera 0; si no hay, cuenta el mensaje como perdido) y el consumidor lo devuelve. `liberar_mensaje()` decide **por la dirección del puntero**, así que un bloque del pool nunca llega a `free()`.
- La sonda mide el heap con `heap_caps_walk` antes de `malloc(X)` y libera X de inmediato.
- El monitor lee las métricas del heap y el margen de pila de las 4 tareas.
- `app_main` ejecuta A, después la limpieza y después B, y coordina el arranque y la parada con el *event group*.

**Texto sugerido para pedírselo a una IA de diagramas:**

> "Dibuja un diagrama de bloques de un firmware FreeRTOS en ESP32 con dos núcleos. Núcleo 1: tProductor (prioridad 5, 50 ms), tConsumidor (prioridad 4, por evento) y tReservaGrande (prioridad 3, 5 s). Núcleo 0: tMonitor (prioridad 2, 1 s). El productor envía punteros por la cola qMensajes (32) al consumidor. Hay dos variantes, marcadas con líneas punteadas de distinto color: A (naranja), donde el productor hace malloc y el consumidor free sobre un heap TLSF de 4 regiones; y B (cian), donde usan un pool estático de 24 × 1024 B a través de la cola qLibres (24). tReservaGrande mide el heap y pide un búfer de 112 640 B; tMonitor lee métricas del heap. Las dos escriben en el monitor serie. Estilo: fondo #08091F, líneas y texto #62E7F5, tipografía Inter."
