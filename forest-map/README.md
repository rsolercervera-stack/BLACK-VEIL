# BLACK VEIL — Bosque denso (mapa táctico FPS)

Mapa de bosque boreal de **~1 km² jugable** (1000 × 1000 m, 1 unidad = 1 m) con anillo decorativo
de montañas hasta ~1700 m, pensado como escenario de shooter táctico en primera persona con
referencia visual a *Call of Duty: Modern Warfare (2019/2022)*: luz de amanecer cinematográfica,
niebla entre troncos, cobertura constante y progresión por tres zonas diferenciadas.

**Todo el contenido es procedural** (terreno, vegetación, estructuras, texturas por canvas y
audio por WebAudio), generado desde una única semilla. No se descarga ningún asset externo.

## Instalación y ejecución

Requisitos: Node.js 18+.

```bash
cd forest-map
npm install
npm run dev      # desarrollo (Vite) en http://localhost:5173
npm run build    # build de producción -> dist/
npm run preview  # sirve el build en http://localhost:4173
```

Con un solo comando (`npm run dev`) el mapa se genera y queda jugable en el navegador.

## Controles

| Tecla | Acción |
|---|---|
| WASD / ratón | Moverse y mirar (click en *ENTRAR AL BOSQUE* captura el ratón) |
| Shift | Correr |
| Ctrl o C | Agacharse |
| Espacio | Saltar (en vuelo debug: subir) |
| L | Linterna |
| F | Modo vuelo debug (C = bajar) |
| 1 · 2 · 3 | Teletransporte: despliegue sur / claro central / campamento norte |
| H | Tercera persona (cuerpo visible: piernas al mirar abajo también en FP) |
| F2 | Modo foto (oculta el HUD) |
| , / . | Órdenes a la escuadra aliada: seguir / mantener posiciones |
| P | Panel de rendimiento (FPS, draws, triángulos, GPU ms) |
| Esc | Volver al menú (calidad, clima, semilla, guardados) |

### Campaña (V3)
Desde el menú: **Misión 1 «Bosque»** (amanecer: infiltración sigilosa, intel en la cabaña,
despeje del campamento norte, defensa de la zona de tala y exfiltración) y **Misión 2
«Casa Segura»** (noche: asalto a la casa segura con civiles identificables —matar a un civil
falla la misión—, intel en la caseta trasera y aguante de la alarma). Objetivos con
puntos de control, diálogos por radio con subtítulos y nota final S/A/B/C según
detecciones, muertes y bajas civiles. Los ajustes (calidad, clima, toggles de
sangre/gore/ragdoll/bots, sensibilidad) persisten en `localStorage`, y hay
guardado/carga de partida en el menú de pausa.

En el menú puedes cambiar **calidad** (Bajo/Medio/Alto/Ultra), **clima** (Amanecer, Atardecer,
Nublado, Lluvia), densidad de árboles, niebla, viento, volumen y la **semilla del mundo**
(recarga con un terreno/vegetación distintos y reproducibles). También por URL:
`?seed=12345&quality=ultra&weather=rain`.

En consola del navegador queda expuesto `window.BVFOREST` (config, terreno, jugador y funciones
`setWeather`/`setQuality`) para ajustar en caliente.

## El mapa por zonas

- **Norte — Campamento militar abandonado** (`x -30, z -385`): tres tiendas de campaña, dos
  camiones oxidados (uno con lona), torre de vigilancia de madera de 6 m, línea de sacos de
  arena, generador, cajas de munición, bidones y hoguera con humo. Bandera A de Dominio.
- **Centro — Claro con cabaña de caza** (`0, 0`): cabaña de madera de dos plantas con balcón,
  ventanas iluminadas y chimenea con humo; leñera con troncos apilados, coche viejo oxidado con
  la puerta abierta, pozo, valla rota en dos tramos y cobertura. Bandera B + sitio de bomba.
- **Sur — Zona de tala** (`35, 395`): pilas de troncos, aserradero con sierra circular y carro
  de troncos, cargadora forestal, depósito de combustible, pilas de tablones. Bandera C + bomba.
- **Puente de madera** sobre el arroyo en el camino principal (`0, 302`), practicable.
- **Extras**: búnker de hormigón semienterrado con antena parabólica (este), helicóptero
  estrellado cubierto de musgo con una pala arrancada (oeste), ruinas de granero con fardos de
  heno (este-centro), línea eléctrica antigua con cables entre polos (uno partido), dos tramos
  de muro de piedra seca con brechas, lago y arroyo serpenteante oeste-este.
- **Rutas**: camino principal sur→norte (con roderas y paso por el puente), flancos este y oeste
  (con vados), y 16 posiciones de cobertura (troncos/cajas/bidones) sobre las rutas.
- **Despliegues**: sur (azul) y norte (rojo) para 6v6; la escala del mapa admite modos mayores.

## Vegetación y terreno

- **Terreno**: heightfield fbm con colinas, barranco del arroyo excavado, cuenca del lago,
  vaguadas y cresta de montañas decorativa con desniveles de decenas de metros. Color por
  vértice mezclando 8 capas lógicas —hojarasca de pino, humus, musgo, barro húmedo, tierra de
  camino con roderas, arena/grava de orilla, roca con liquen y hierba— por altura, pendiente,
  humedad (proximidad a agua) y ruido, multiplicado por un detalle neutral para romper el tiling.
- **Árboles instanciados** (miles de instancias, `InstancedMesh`, viento en shader por altura
  con ráfagas que recorren el bosque): pino silvestre (corteza rojiza procedural), abeto/pícea
  cónica oscura, abedul de corteza blanca con bandas negras, robles-apariencia en claros
  (abedules grandes), árboles muertos y troncos caídos. Variación de escala 0,8–1,45, rotación,
  inclinación y tinte por instancia. Anillo lejano de impostores cónicos sobre la cresta.
  La densidad se rige por ruido de bosque + humedad + pendiente, respetando caminos y claros.
- **Sotobosque**: penachos de hierba (decenas de miles), helechos con cartas alpha junto al
  agua, rocas con musgo (`instanceColor`), tocones, troncos en descomposición y setas.
- **Agua**: lago y cinta de arroyo con material físico (rugosidad animada, reflejo del cielo),
  orillas de arena/barro y chapoteo sonoro al vadear.

## Iluminación, atmósfera y post

- Sol direccional cálido bajo (15–25°) con sombras suaves (PCFSoft) siguiendo al jugador;
  hemisferio frío/cálido para rebote; cielo degradado por shader según preset.
- Niebla exponencial baja entre troncos + bruma a distancia; motas de polen a la deriva en los
  rayos, hojas cayendo cerca del jugador, humo de hoguera/chimenea, lluvia con suelo mojado
  en el preset de lluvia.
- Tone mapping ACES, exposición por preset, bloom sutil en Alto/Ultra (EffectComposer
  HalfFloat sin MSAA: el target multisampled puede salir negro sin error en algunas
  GPU/navegadores; hay fallback automático a render directo), viñeta CSS ligera.
- **Audio ambiental** procedural (WebAudio): viento entre copas con ráfagas, pájaros por zonas,
  murmullo del arroyo que crece al acercarse y pasos distintos por superficie
  (hojarasca/barro/tierra/agua/madera del puente).

## Rendimiento

Arquitectura (HOTFIX-perf, medida con harness de escena en Node: mismo scatter):

- **Vegetación por chunks de 60 m** con `InstancedMesh` por chunk/especie y bounding
  sphere explícita → frustum culling real por chunk (antes: 14 mallas globales con
  culling desactivado que enviaban ~6,2 M tris cada frame, también en el pase de sombras).
  Un pase cada 0,25 s (o al moverte >8 m) apaga chunks lejanos, cambia el anillo
  cercano→LOD barato por distancia (`lodDistance`) y corta hierba/helechos
  (`grassDistance`); solo los chunks cercanos proyectan sombras (`shadowDistance`).
  Instancias visibles desde el centro en Alto: ~55k (antes 164k siempre enviadas).
- **Terreno en tiles 8×8** desde una única rejilla compartida (normales/colores
  idénticos en los bordes: sin costuras, con culling por tile).
- **Props fusionados por material** (~512 meshes → 22 draw calls; totales props 33).
- **Sombras bajo demanda**: el shadow map solo se repinta al cambiar la celda de
  seguimiento del sol, al togglear casters LOD o al cambiar calidad/clima.
- **Resolución dinámica**: si el frame time medio supera ~19 ms, la escala de render
  baja en pasos del 12 % (mínimo 55 % del cap del preset) y sube cuando hay margen.
- **Árboles ramificados procedurales** (Fase 2): generador propio de tronco con raíces,
  ramas primarias/secundarias y copas de tarjetas cruzadas de follaje (texturas canvas
  de agujas/hojas con alpha-test + alpha-to-coverage), viento por altura en shader.
  5 especies —pino, pícea, abedul, roble, muerto— con 2–3 variantes de geometría cada
  una (13 kits), más arbustos de sotobosque. El LOD lejano sigue siendo una pieza
  barata por especie. Clima **noche** añadido; bump de detalle en el terreno, espuma
  animada en la orilla del lago y niebla baja por sprites sobre agua.
- **Transiciones LOD con dithering** (screen-door en shader): en una banda de ±25 m
  alrededor de `lodDistance` se dibujan ambos LOD y el fragmento hace cross-fade por
  profundidad; sin popping visible. La hierba se desvanece igual en su límite.
- `camera.far` y anisotropía del terreno por preset (950–2300 m; la niebla oculta el
  corte), caps de píxel ratio por spec (Bajo/Medio 1, Alto 1,5, Ultra 2), matrices
  estáticas congeladas (`matrixAutoUpdate=false`), HUD a 20 Hz y `renderer.compile`
  al cambiar de calidad para evitar tirones de shader la primera vez.
- **Profiler con `P`** (panel de Fase 0): FPS, ms CPU y ms GPU
  (`EXT_disjoint_timer_query_webgl2` si existe), draw calls, triángulos, instancias
  visibles, escala dinámica, resolución interna/DPR, geometrías/texturas/programas en
  memoria (`renderer.info`) y string del renderer WebGL — con aviso visible si se
  detecta renderizado por software (SwiftShader/llvmpipe), caso en el que ningún preset
  compensará: hay que activar la aceleración por hardware del navegador.
- Presets de calidad: píxel ratio 1–2, sombras 1024/2048/off, densidad de vegetación
  0,4×–1,45×, distancias de dibujo/LOD/sombra por preset, bloom on/off, partículas.
  Objetivo de diseño: 60 FPS a 1080p en GPU media-alta (RTX 3060) con el preset Alto;
  verifícalo en tu equipo con el profiler (`P`) — los números de arriba son del harness
  de CPU/escena de este sandbox, no de una GPU real.
- Generación del mundo al arrancar: ~1–3 s (terreno + scatter deterministas).

## Armas (Fase 4 — fusión mapa + disparos)

Sistema data-driven en `src/weapons.ts` + `src/config/weapons/*.json`
(añadir un arma = añadir un JSON y una entrada en el inventario; daño con
caída por distancia, cadencia auto/semi, cargadores/recargas táctica/vacía,
retroceso con recuperación, dispersión por movimiento/postura/ADS, zoom
ADS, penetración de madera opcional). Disparo hitscan con raycast analítico
contra el heightfield (marcha + bisección) y los colliders del mapa;
impactos por superficie (tierra/barro/roca/madera/agua) con partículas,
decals y trazadoras de pools reutilizables, casquillos con balística ligera
y audio sintetizado (disparo/impactos/recarga). Controles FPS completos:
lean `Q/E`, prone `X`, slide (Ctrl/C corriendo), stamina, ADS con botón
derecho, `1/2`/rueda para cambiar, `R` recargar. Aproximaciones honestas:
los colliders de props aún no tienen altura/material por objeto (banda
genérica), los props son indestructibles, y el daño calculado queda
expuesto en `WeaponSystem.lastImpact` para los dummies de la Fase 6.

## Armas (Fase 5 — sistema completo data-driven)

Arquitectura: `src/weapons.ts` (WeaponSystem/WeaponManager, máquina de
estados IDLE/FIRING/RELOADING_TACTICAL/EMPTY/SHELL/CHAMBERING/SWITCHING_IN/OUT/
SPRINTING/INSPECTING/MELEE/THROWING) + `src/weapons/types.ts` (esquema,
validación al cargar con error "archivo/campo/valor" y arma inválida
desactivada sin crashear, bus `HitEvent`/`NoiseEvent` para Fases 6/7/9) +
`src/weapons/ballistics.ts` (math pura sin three.js: perfiles de daño,
penetración por material, patrón de recoil, spread+bloom, LOS radial,
calculadora TTK) + `src/weapons/grenades.ts` (física propia, explosión
con LOS, humo oclusor). **Añadir un arma = un JSON en
`src/config/weapons/`** (ver `_schema.json`); el `.glb` opcional iría en
`assets/models/weapons/<id>.glb` (hoy no hay binarios en el repo: se usa
el fallback procedural detallado con la misma ruta reservada).

Set jugable (10): AK-47 (600 rpm, 3 disparos pecho cerca), M4A1 (800 rpm,
4 disparos, la equilibrada), MP5 (800 rpm, domina <30 m y cae mucho),
M249 (750 rpm, cargador 100, recarga 5.5 s), Kar98k de cerrojo (proyectil
real 850 m/s con caída >200 m, mira 6×/8×/12× con rueda, respiración
Lissajous con Shift para contener ~4.5 s + jadeo, cerrojo 1.3 s), Remington
870 (8 perdigones independientes, bomba 0.85 s, recarga cartucho a
cartucho interrumpible), Glock 17 (17+1), Desert Eagle (7+1, daño 55),
cuchillo (ligero 55 / pesado con lunge 100; el backstab instantáneo se
activa con los dummies de Fase 6) y granadas de frag (mecha 3.5 s
cocinable, daño radial con LOS) y humo (nube ~5 m/15 s que bloquea la
visión de bots y tiñe la pantalla del jugador dentro de la nube).

Accesorios (5, en `src/config/attachments/`, cambian stats + modelo +
sonido): punto rojo, ACOG 4×, supresor (sin crack, −45 % volumen, flash
casi nulo), empuñadura vertical y cargador extendido. Se equipan por arma
con **`U`** (panel con presets Asalto/Rastreador/Francotirador/Cuerpo a
cuerpo) y persisten en `localStorage`. Controles: `1/2` ciclan
primarias/secundarias, `3`/`V` cuchillo, rueda cambiar (o zoom si estás
en la mira), `Tab` arma anterior, `B` modo de fuego, `F` inspeccionar,
`G`/`T` granadas (mantener G cocina), `R` recargar, `Shift` corriendo
(frenado al soltar: sprint-to-fire) o conteniendo respiración en la mira;
`Q/E` siguen siendo lean y el vuelo debug pasa a `` ` `` (tecla ~).
Progreso en `F1`: panel con estado, spread/bloom, patrón de recoil y TTK
del arma actual. Cajas de munición en las 6 zonas reponen reserva y
granadas al tocarlas (reaparecen a los 20 s).

### Tabla TTK calculada (Fase 5H)

Generada con `node scripts/ttk.mjs` (misma math que el juego y que los
tests); salud 100 PV. Formato: tiempo hasta matar · disparos × daño.

| Arma | 10 m pecho | 10 m cabeza | 30 m pecho | 60 m pecho | 100 m pecho |
|---|---:|---:|---:|---:|---:|
| AK-47 | 0.20s · 3×36 | 0.10s · 2×90 | 0.20s · 3×35 | 0.30s · 4×26 | 0.40s · 5×23 |
| M4A1 | 0.22s · 4×28 | 0.07s · 2×70 | 0.22s · 4×28 | 0.22s · 4×26 | 0.30s · 5×23 |
| MP5 | 0.30s · 5×24 | 0.07s · 2×60 | 0.38s · 6×18 | 0.53s · 8×14 | 0.60s · 9×11 |
| M249 SAW | 0.24s · 4×26 | 0.08s · 2×65 | 0.24s · 4×26 | 0.32s · 5×25 | 0.32s · 5×22 |
| Kar98k | 0.00s · 1×110 | 0.00s · 1×274 | 0.00s · 1×109 | 0.00s · 1×107 | 0.00s · 1×105 |
| Remington 870 | 0.00s · 1×104 | 0.00s · 1×260 | 1.70s · 3×40 | 5.10s · 7×16 | 5.10s · 7×16 |
| Glock 17 | 0.67s · 5×22 | 0.17s · 2×55 | 0.83s · 6×17 | 1.00s · 7×15 | 1.00s · 7×15 |
| Desert Eagle | 0.25s · 2×55 | 0.00s · 1×138 | 0.25s · 2×51 | 0.50s · 3×44 | 0.50s · 3×40 |

Tests: `npm test` (17 tests vitest: validación de todos los JSON, curva
de daño, cadencia exacta con frames largos, determinismo de recoil con
semilla, penetración, daño radial + LOS, nichos TTK). Audio 100 %
sintetizado por capas (crack+cuerpo+thump por clase, supresor apagado,
eco en sniper/escopeta, explosión con sordera temporal y tinnitus);
sin samples descargados. Rendimiento de armas: efectos con pools
(cero allocs por disparo salvo el array de impactos del raycast), el
viewmodel añade <60 draw calls diminutas solo del arma visible.

**Huecos honestos de Fase 5:** sin assets `.glb`/de audio en el repo (todo
procedural, rutas reservadas); la mira del sniper es overlay CSS (sin
segunda cámara: más barato y nítido) y el glint queda para los bots
(Fase 7, no hay oponente aún); el hot-reload en dev es el de Vite
(recarga la página al editar un JSON, no hay swap en caliente);
la salud del jugador llega en Fase 9 (hoy la explosión aplica shake de
cámara vía `HitEvent` + hook `onPlayerDamaged`); el daño a enemigos usa
el hook `victimRaycast` listo para los dummies de Fase 6; props
indestructibles y colliders con bandas genéricas (§ Fase 4).

## Estructura

```
index.html          UI, HUD y menú (DOM + canvas: brújula, minimapa)
src/
  main.ts           arranque por fases, presets, bucle, post-procesado
  config.ts         semilla, zonas, presets de calidad y clima (tunable)
  noise.ts          RNG con semilla + simplex noise + fbm
  terrain.ts        heightfield, splat por vértice, agua (lago/arroyo)
  materials.ts      texturas procedurales (canvas) + viento en shader
  vegetation.ts     árboles ramificados (5 especies × variantes) por chunks + LOD
  props.ts          estructuras (fusionadas por material), colisiones, marcadores
  player.ts         controlador FPS (colisiones, pisadas, linterna, vuelo)
  hud.ts            brújula, minimapa con relieve, FPS, mensajes
  audio.ts          ambiente WebAudio (viento, pájaros, río, pasos) + disparos sintetizados por capas (5F)
  weapons.ts        sistema de armas completo (5A-5G): estados, fuego, viewmodels, accesorios
  weapons/          types.ts (esquema/HitEvent), ballistics.ts (math pura), grenades.ts (frag/humo)
  config/weapons/   un JSON por arma (11) + _schema.json; config/attachments/ 5 accesorios
  effects.ts        motas, hojas, lluvia y humo
vite.config.js      servidor dev/preview (host abierto para preview)
```

## Notas de producción / huecos honestos

- Las **texturas PBR fotorealistas no se han descargado**: todo se genera por código (canvas
  256² con detalle de corteza/tablas/óxido/hormigón + color por vértice). Cuando quieras dar el
  salto fotorrealista, los slots naturales son `src/materials.ts` (`barkTexture`,
  `woodPlanksTexture`, `rustedMetalTexture`, `concreteTexture`, `groundDetailTexture`):
  sustituye cada función por la carga de un pack CC0 de Poly Haven/ambientCG (albedo 2K +
  normal OpenGL + roughness) manteniendo la misma API, y el resto del mapa no cambia.
- Bots con IA (percepción, patrullas, combate) y dos misiones de campaña están activos
  desde V3 (ver arriba); no hay NavMesh (dirección sobre el heightfield) ni multijugador.
  El ragdoll es procedural (colapso animado), no rigid-body: la ruta de mejora Rapier está
  documentada en `docs/TECH_EVAL_V3.md` junto al resto de decisiones tecnológicas.
- Capturas: esta entrega se valida con `npm run build` limpio; las capturas dependen de tu GPU
  (haz una en el claro de la cabaña al amanecer con calidad Ultra para el README si quieres).
