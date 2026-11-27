# Fase 5: calibración y mediciones (versión 2, 27/11/2026)

> **Avance (27/11, tarde):** pasos 0 a 4 hechos. Se eligió la opción B; corridas finales `f5_final1` y `f5_final2` con X = 112 640: C1 a C5 CUMPLEN. Del paso 5, la IA ya regeneró las figuras, escribió `docs/fase5_resultados.md` y rellenó el informe y la presentación. **Queda:** la captura de Wokwi (paso 5) y el commit (paso 6).

Objetivo: que A muestre fragmentación **real** (C1), que B siga intacto (C2 y C3) y que todo se repita entre corridas (C5). Las palancas se aplican **en el orden registrado** en `docs/diseno.md` (sección 9). Cada cambio va a la bitácora junto con el log que lo motivó.

**Regla:** solo se cambian los `#define` de la sección 9 (`X_RESERVA`, `VIDA_LARGA_CADA`, `RETENCION_MAX`). Cualquier otro cambio, en el código o en los criterios, es un cambio de diseño: va con fecha a `diseno.md` y a la bitácora, **antes** de las corridas finales.

---

## Estado al 27/11 (lo que ya se hizo y qué mostró)

La primera línea de cada log registra los parámetros con que se **compiló** el firmware. Desde esta versión, `guardar_log.py` la muestra como `Parámetros compilados:` en el resumen y en `--sugerir-x`.

| Log | Etiqueta | Parámetros reales | ¿Válido? | Resultado |
| --- | --- | --- | --- | --- |
| `20261122_150943` | f4_prueba1 | X=120000, R=8, VL=0 | Sí (línea base) | huecos ≤ 2 560 B; 10 de 12 fallos, todos sin margen |
| `20261127_110540` | f5_vl16_obs | **R=8, VL=0** | **No**: no se recompiló; es idéntico a f4 | — |
| `20261127_111057` | f5_vl16_r16_obs | **R=8, VL=0** | **No**: no se recompiló | — |
| `20261127_111558` | f5_vl16_r16_obs | R=16, VL=16 | **No**: incompleto (84 líneas) | — |
| `20261127_111609` | f5_vl16_r16_obs | X=120000, **R=16, VL=16** | Sí (palancas 2 y 3 juntas) | huecos ≤ 4 892 B; 12 de 12 fallos, todos con `libre_reg` < X (por **capacidad**) |

**Conclusiones de estas corridas:**

1. **La palanca 2 sola (VL=16, R=8) nunca se midió:** las dos corridas que debían hacerlo usaron el binario anterior. Hay que repetirla (paso 1) para respetar el orden registrado.
2. **Con las tres palancas, C1 con margen M = 8 KiB es inalcanzable:** los huecos llegan como máximo a 4.9 KB, menos que M. Ningún X lo cumple (`--sugerir-x` lo confirma).
3. **Pero la fragmentación sí aumentó, y el criterio exacto lo detecta.** El análisis contrafactual (paso 3) muestra que con vida larga 9 de 12 reservas fallarían por fragmentación, frente a 1 de 12 sin palancas.

Ya no queda ninguna palanca registrada, así que hay una **decisión de diseño** pendiente (paso 3).

---

## Antes de cada corrida (nuevo: evita repetir el error de las corridas sin recompilar)

```powershell
. C:\Espressif\tools\Microsoft.v6.0.PowerShell_profile.ps1
$py = "C:\Espressif\tools\python\v6.0\venv\Scripts\python.exe"
```

1. Cambiar el `#define` en `main/main.c` y **guardar el archivo**.
2. `idf.py build`: debe terminar en `Project build complete` con 0 advertencias.
3. `& $py guardar_log.py --etiqueta <nombre>` y luego **Wokwi: Start Simulator**. Si el simulador ya estaba abierto, **detenerlo y volver a iniciarlo**, para que cargue el binario nuevo.
4. **Comprobación obligatoria al terminar:** en el resumen, la línea `Parámetros compilados:` debe coincidir con lo que se quería probar. Si no coincide, el log no vale: se borra y se repite.
5. Borrar los logs incompletos o inválidos, o moverlos a `logs/descartados/`.

---

## Paso 0. Commit pendiente de la Fase 4 (sigue sin hacerse)

En `demo_heap` el último commit sigue siendo `4ae7b33`. Antes de seguir:

```powershell
mkdir logs\descartados -Force
move logs\log_20261127_110540_* logs\descartados\
move logs\log_20261127_111057_* logs\descartados\
move logs\log_20261127_111558_* logs\descartados\
git add .gitignore main/main.c guardar_log.py graficas.py PASOS_FASE4.md PASOS_FASE5.md docs/ logs/
git commit -m "Fase 4: firmware verificado; C1 (margen M) y C5 revisados; primeras corridas de calibración"
git push
```

Los descartados se conservan en el repositorio porque documentan el error de procedimiento (bitácora, Entrada 5).

## Paso 1. Palanca 2 sola, bien medida (VL=16, R=8)

1. En `main/main.c`: `RETENCION_MAX 8` y `VIDA_LARGA_CADA 16`.
2. Corrida con `--etiqueta f5_vl16_r8`, siguiendo los pasos de "Antes de cada corrida".
3. `& $py guardar_log.py --sugerir-x logs\log_<fecha>_f5_vl16_r8.txt` y anotar:
   - `huecos_reg` máximo;
   - la línea `[Informativo] Contrafactual`: cuántas de 12 reservas y en qué rango de X.

Se espera que M siga sin alcanzarse; por eso se pasó a la palanca 3. El objetivo de esta corrida es completar el registro: así la tabla de la bitácora muestra el efecto de cada palanca por separado (0 → VL → VL+R).

## Paso 2. Palancas 2 y 3 (VL=16, R=16): ya hecho

Log válido: `log_20261127_111609_f5_vl16_r16_obs.txt`. No hace falta repetirlo.

## Paso 3. Decisión del estudiante: cómo seguir sin palancas registradas

| Opción | Qué es | Cambio | A favor | En contra |
| --- | --- | --- | --- | --- |
| **A. Resultado negativo** | Mantener C1 con M = 8 KiB e informar que no se cumplió | Ninguno | Lo más fiel al diseño registrado | La guía pide **provocar** fragmentación: una demo que no la muestra arriesga el 10 % de "demostración funcional" y deja débil la conclusión |
| **B. C1 contrafactual exacto** *(recomendada)* | C1 = existe una reserva de A **fallida** con `mayor < X ≤ fit(libre_reg)`, donde `fit()` es la función de redondeo de TLSF (`tlsf_fit_size`, `tlsf.c:246`; 16 subclases según `tlsf.c:45-50`). En palabras: si toda la memoria libre de la región estuviera junta, TLSF **sí** podría servir X, así que falló **solo** porque está dividida | `diseno.md` (fila C1 y sección 12.3), `guardar_log.py`; el firmware no cambia | El margen sale del código fuente del asignador, no de los datos. Rechaza el falso positivo de la Fase 4 (tick 35091). Muestra el efecto de las palancas: 1/12 → 9/12 | Se decide **después** de ver datos; hay que declararlo así. La fragmentación demostrada es pequeña (huecos ≤ 4.9 KB), pero basta para impedir la reserva |
| **C. Nueva palanca de carga** | Por ejemplo, una ráfaga: el consumidor se detiene ~1 s cada 5 s, como un volcado del log a la memoria flash, para acumular mensajes y dejar más huecos | Firmware (nuevo `#define` y lógica en el consumidor), `diseno.md`, nuevo prompt a la IA | Probablemente huecos ≥ 8 KiB, una demostración más vistosa | Es un cambio de diseño grande. El pool de B tendría que crecer (unos 40 bloques, 16 KB más de `.bss`). El resultado es incierto y queda menos tiempo |

**Recomendación: B.**
- Es el criterio correcto desde la teoría: es justo lo que significa "fallar por fragmentación" en TLSF.
- No toca el firmware.
- El contraste entre 1 de 12 y 9 de 12 es buena evidencia para la discusión.

La transparencia es obligatoria: en la metodología y en la bitácora se declara que C1 se redefinió el 27/11 después de agotar las palancas registradas. También se explica por qué el nuevo criterio no se ajustó a los datos: se deduce de `tlsf_fit_size` y rechaza el falso positivo anterior.

→ **Comunicar la decisión.** Con ella, la IA actualiza `diseno.md` (sección 12.3), la fila C1, `guardar_log.py` (C1 y `--sugerir-x`) y la bitácora, y el estudiante revisa los cambios antes del paso 4.

## Paso 4. Fijar X y hacer las corridas definitivas (opción B)

1. Con el log de las palancas finales, `--sugerir-x` dará el rango de X. Con los datos de `111609` sería **111 104 a 114 688 B**. Elegir un valor del centro, múltiplo de 512, por ejemplo **`X_RESERVA 112640`**, y anotar por qué.
2. Comprobar el límite de B: X debe ser menor que `fit(131072)` = 131 072. Se cumple.
3. Corrida `f5_final1` y, en seguida y sin tocar nada, `f5_final2`. En las dos, verificar `Parámetros compilados`.
4. Verificación completa:
   ```powershell
   & $py guardar_log.py --analizar logs\log_<fecha>_f5_final1.txt logs\log_<fecha>_f5_final2.txt
   ```

| Criterio | Debe salir |
| --- | --- |
| C1 | CUMPLE, con al menos una línea de evidencia. Cambiar X altera un poco el heap: si no cumple, se ajusta X **una vez** dentro del rango y se registra |
| C2 | CUMPLE: 0 violaciones en B |
| C3 | CUMPLE: B con `fallos` = 0, `perdidos` = 0 y `desbordes_ret` = 0 (con R=16 y VL=16 el pool de 24 alcanzó en `111609`) |
| C4 | CUMPLE: `hwm_min` ≥ 512 B (en `111609`: 1 820 B) |
| C5 | CUMPLE: `RESERVA` y monitor idénticos entre `f5_final1` y `f5_final2` |

**Control del plan:** sin C1 a C6 cumplidos no se escriben los resultados del informe.

## Paso 5. Gráficas y valores para el informe

```powershell
python graficas.py logs\log_<fecha>_f5_final1.txt --salida ..\Proyecto_F_DE\Figuras
```

- [ ] Revisar las tres figuras; no debe haber textos encimados.
- [ ] La diapositiva 10 de `Presentacion/presentacion.html` usa la misma figura y se actualiza sola.
- [ ] Captura de Wokwi con una línea `RESERVA,...,A,...,FALLO` que cumpla C1 → `docs/capturas/f5_reserva_fallo.png`.
- [ ] Copiar en `docs/fase5_resultados.md` el `--analizar` final y la tabla de las corridas. Son los valores que reemplazan los `\pend{}` del informe y los [F5] de las diapositivas. Comparar también el contrafactual sin palancas (1/12) con el final, porque es un dato para la discusión.

## Paso 6. Registrar

**Bitácora, Entrada 5:** ya tiene la tabla de corridas. Completar las filas `f5_vl16_r8` y `f5_final1/2` y la decisión del paso 3.

**Commit:** `Fase 5: calibración (X=..., VL=16, R=16), C1 contrafactual y corridas finales`.

---

## Si algo sale raro

| Síntoma | Qué significa | Qué hacer |
| --- | --- | --- |
| `Parámetros compilados` no coincide con lo esperado | Wokwi cargó el binario anterior | Recompilar, **reiniciar** el simulador y repetir |
| El log tiene menos de unas 240 líneas o no dice `FIN DE LA DEMO` | Captura incompleta | Descartar y repetir |
| `desbordes_ret` > 0 | El arreglo de 48 retenidos se llenó | Anotar el valor; subir `RETENIDOS_CAP` es un cambio de diseño |
| `perdidos` > 0 en B | El pool se agota | Con R=16 y VL=16 no ocurrió; si ocurre, subir `POOL_N` y reportar el costo |
| C1 no cumple en la corrida final con X del rango | Cambiar X alteró el heap | Volver a ejecutar `--sugerir-x` sobre ese log y ajustar X una sola vez |
