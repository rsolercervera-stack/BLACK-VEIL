# BLACK VEIL V3 — Fase A: diagnóstico real de rendimiento

Fecha: 2026-12-22 · HEAD medido: `ea0219a` (post-Fase 5) · Semilla: 20261220
Método: harness Node (`tools/perf-bench/bench.ts`, reutilizable en cada fase)
sobre los builders reales del juego + inspección del bucle de render.
**Limitación honesta:** este sandbox no tiene la GPU del usuario; los
números de abajo son coste de CPU de generación y volumen de envío
(draw calls/triángulos/instancias *visibles en JS, pre-frustum*). El
split CPU/GPU en ms y el nombre de la GPU solo los puede dar tu máquina
con el panel `P` (instrucciones al final). Nada de gameplay se ha tocado
en esta fase: solo instrumentación (una línea de consola con la GPU) y
este informe.

## Resumen ejecutivo

Los «~20 FPS fijos» **no son un misterio**: el juego envía a la GPU un
volumen pensado para GPU dedicada de escritorio. En Alto desde el centro
del mapa hay **2.432 draw calls y 5,89 M triángulos visibles en JS**
(tras el frustum culling real quedará aproximadamente la mitad, pero el
resto del coste sigue ahí). Súmale bloom a resolución completa con DPR
hasta 1,5 (en una pantalla 1080p con escalado de Windows al 125–150 % el
canvas puede ser 2400–2880 px de ancho), follaje alpha-to-coverage de
doble cara (overdraw) y re-renders frecuentes del shadow map al moverte,
y una integrada modesta o un render por software se quedan en ~20 FPS
sí o sí, por mucho que baje la resolución dinámica (su suelo es 0,55 y
tarda ~2–3 s en converger).

**El cuello principal es GPU (fill-rate + triángulos) con un segundo
cuello de CPU (draw calls)**. La simulación NO es el problema:
`height()` cuesta 1,61 µs, el pase de chunks 0,09 ms, y no hay física
ni IA todavía. El GC por frame es bajo desde la Fase 1.

## Datos medidos (sandbox, HEAD `ea0219a`)

### Coste de generación (esto es lo que tarda la pantalla de carga)

| Paso | ms |
|---|---:|
| `terrain.build()` | 476 |
| Vegetación: constructor (kits de árboles) | 44 |
| Vegetación: rebuild Alto (densidad 1,0) | 618 |
| Props | 138 |
| **Total generación en frío** | **~1.280** (+ compilar shaders en GPU) |

### Volumen por preset (visible en JS desde cada spawn, pre-frustum)

| Preset | Spawn | Draws visibles | Triángulos | Instancias | Casters de sombra |
|---|---|---:|---:|---:|---:|
| Bajo | sur | 968 | 1,11 M | 19.970 | 3 |
| Bajo | centro | 1.217 | 1,46 M | 23.325 | 3 |
| Bajo | norte | 1.023 | 1,23 M | 20.878 | 3 |
| Medio | sur | 1.335 | 2,02 M | 30.160 | 476 |
| Medio | centro | 1.666 | 2,91 M | 39.315 | 647 |
| Medio | norte | 1.337 | 2,37 M | 31.711 | 514 |
| Alto | sur | 1.681 | 3,32 M | 45.109 | 634 |
| Alto | centro | **2.432** | **5,89 M** | 74.768 | 865 |
| Alto | norte | 1.727 | 4,09 M | 51.301 | 617 |
| Ultra | sur | 2.190 | 5,28 M | 71.804 | 786 |
| Ultra | centro | **3.165** | **8,69 M** | 110.066 | 1.121 |
| Ultra | norte | 2.089 | 5,45 M | 72.626 | 819 |

Todo el mundo en memoria (Alto): **7.598 meshes instanciados** en 695
chunks (207.731 instancias, 18,9 M tris si se dibujara todo). El motor
recorre esas ~7.600 entidades cada frame aunque el frustum descarte la
mitad. Terreno: 77 draws / 461 k tris / 12,6 MB de buffers. Props:
35 draws / 39 k tris (fusionados, perfectos). Colliders: 150 círculos +
4 cajas. Buffers de vegetación: geometrías únicas 0,3 MB; las matrices
de instancia ocupan ~13 MB en GPU (207.731 × 64 B). Texturas: ~25
canvas procedurales de 256² (≈10 MB con mipmaps). Memoria de geometría/
textura **no** es el problema.

### CPU de simulación (descartada como causa)

| Qué | Coste |
|---|---|
| `terrain.height(x,z)` | 1,61 µs/llamada |
| `vegetation.updateChunks()` (695 chunks) | 0,09 ms por pasada |
| Física / IA / GC por frame | no existen aún (sin Rapier, sin bots); asignaciones por frame mínimas desde Fase 1 |

## Análisis por subsistema

1. **Draw calls de vegetación (cuello CPU nº1).** Cada chunk de 60 m
   crea ~11 `InstancedMesh` (troncos y copas por especie en near/far,
   impostores, hierba, helechos, arbustos, rocas…). Con
   `treeDistance=450` en Alto entran ~180 chunks → miles de draws
   visibles. Three.js paga ~1–3 µs de JS por draw (state changes,
   uniforms, frustum test de las 7.598 entidades): 2.400 draws ≈
   3–7 ms solo de envío, y en drivers de integradas peor.
2. **Triángulos + fill-rate de follaje (cuello GPU nº1).** 3–6 M tris
   tras frustum, con tarjetas alpha-to-coverage de doble cara:
   el overdraw del dosel es enorme en un bosque denso. Es el coste
   dominante en cuanto hay GPU real; en integradas manda.
3. **Bloom + composer a resolución completa.** `UnrealBloomPass`
   recibe el tamaño de ventana × DPR (hasta 1,5 en Alto, 2,0 en
   Ultra) y renderiza la escena a un RT HalfFloat + 5 niveles de
   blur + output: varias pasadas de pantalla completa. En Bajo/Medio
   está apagado (render directo con MSAA): si en Bajo también tienes
   ~20 FPS, el peso está en 1+2, no aquí.
4. **Re-renders del shadow map al moverte.** Sombras bajo demanda
   (`autoUpdate=false`, bien), pero el sol se ancla a una celda de
   6 m y los casters conmutan al cruzar el anillo de 185 m: caminando
   hay re-render de 600–1.100 instanced draws a 2048² varias veces
   por segundo. Son tirones, no el suelo de 20 FPS, pero cuentan.
5. **Resolución dinámica tardía.** Objetivo >19 ms → baja ×0,88 cada
   0,5 s hasta suelo 0,55; la EMA (α=0,05) tarda ~2–3 s en reaccionar.
   Con suelo 0,55 y cap 1,5, el mínimo efectivo es DPR 0,83: si aun
   así vas a 20 FPS, el límite no es el fillrate «resoluble» sino
   los puntos 1–2 (o software rendering).
6. **Terreno 461 k tris / 77 draws**: correcto para 1000×1000 m.
   Props fusionados: irrelevantes (35 draws).
7. **Dev vs preview:** el coste WebGL es el mismo; `dev` añade una
   cascada de ~47 módulos sin minificar + HMR (peor carga, FPS
   ≈igual). **Mide siempre con `npm run build && npm run preview`.**

## Por qué «20 FPS fijos» — hipótesis ordenadas (a confirmar con tu panel)

| # | Hipótesis | Cómo confirmarla en tu panel `P` |
|---|---|---|
| H1 | **Render por software** (SwiftShader/llvmpipe) o integrada muy débil a DPR alto | La línea GPU contiene `SwiftShader`/`llvmpipe`/`software`, o el aviso «⚠ RENDER POR SOFTWARE». Si es esto, ningún preset lo arregla: activa aceleración por hardware / usa el lanzador de `desktop/` / Ajustes de gráficos de Windows. |
| H2 | **GPU-bound por fill+tris** (integrada, Alto, DPR 1,5 + bloom) | `ms GPU` ≈ 40–50 ms ≫ `ms CPU`. Arreglo: puntos 1–3 de la Fase B/C. |
| H3 | **CPU-bound por draw calls** | `ms CPU` alto con `ms GPU` bajo; draws >1.500. Arreglo: reestructurar chunks (Fase C-perf). |
| H4 | Tirones al caminar (no suelo de FPS) | Caídas coincidiendo con cruzar el bosque: re-renders de sombra (punto 4). Arreglo: bake de sombras (Fase B). |

## Ranking de cuellos y arreglo planificado

| # | Cuello | Impacto | Coste | Arreglo (fase) |
|---|---|---|---|---|
| 1 | Draw calls vegetación (7.598 meshes; ~2.400 visibles) | Muy alto | CPU | Super-chunks de 120 m + fusión por especie/material en far; near solo <120 m; objetivo **<600 draws visibles** (C) |
| 2 | Fill-rate follaje A2C doble cara + 3–6 M tris | Muy alto | GPU | Impostor/cross más cerca; LOD far desde ~110 m; hierba con distancia por preset; cap DPR 1,25 por defecto en Alto en integradas (B/C) |
| 3 | Bloom full-res × DPR | Alto | GPU | Bloom a mitad de resolución interna; toggle y calidad en menú (B/F) |
| 4 | Shadow re-renders al moverse | Medio (tirones) | GPU+CPU | Bake de sombras estáticas del terreno/dosel elimina el pase de vegetación; snap 25 m + histéresis mientras tanto (B) |
| 5 | Dynamic res lenta con suelo 0,55 | Medio | GPU | Reacción ×0,85/0,25 s, suelo 0,4 en integradas detectadas por el nombre de GPU (B) |
| 6 | Terreno 461 k tris | Bajo | — | Aceptable; heightmap 2049² por chunks solo si C lo exige |
| 7 | CPU sim/GC | Descartado | — | `height()` 1,6 µs; `updateChunks` 0,09 ms |

## Lanzador de escritorio (condicionado a tu línea GPU)

Hay scaffold experimental en `desktop/` (Electron: `--ignore-gpu-blocklist`,
`--enable-gpu-rasterization`, `force_high_performance_gpu`; carga
`dist/`). **No está validado en tu máquina** (aquí no hay GPU ni
pantalla): úsalo solo si el panel muestra integrada/software en el
navegador habiendo GPU dedicada. El juego ya pide
`powerPreference:'high-performance'`; en portátiles duales el ajuste
fiable suele ser el de Windows (preferencia de gráficos por app = Alto
rendimiento). Comparación válida: misma escena, panel `P`, navegador
vs lanzador; la línea GPU y los ms deben mejorar.

## Qué necesito de tu máquina (2 minutos)

1. `cd forest-map && npm install && npm run build && npm run preview`,
   abre la URL, entra en partida.
2. Pulsa **`P`** y anota/copia: línea **GPU**, FPS, ms CPU, ms GPU,
   draw calls, tris, canvas, DPR y % de resolución dinámica — en
   **Bajo** y en **Alto**, en el centro (teletransporte `8`) y quieto
   vs caminando 20 s.
3. Si la GPU dice SwiftShader/llvmpipe/software: dilo tal cual; el plan
   cambia a «arreglar el pipeline de GPU primero».
Con esos datos, la Fase B (bake + precarga) se dimensiona contra tu
hardware real en vez de contra hipótesis.

## Reproducir la medición

```bash
cd forest-map
npx esbuild tools/perf-bench/bench.ts --bundle --platform=node \
  --format=esm --outfile=.bench-out.mjs && node .bench-out.mjs
```
