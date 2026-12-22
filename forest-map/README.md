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
| Esc | Volver al menú (calidad, clima, semilla) |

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
  audio.ts          ambiente WebAudio (viento, pájaros, río, pasos)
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
- No hay NavMesh de bots ni modo multijugador: el mapa está preparado (spawns, banderas,
  bombas, rutas) para añadirlos; el alcance de esta entrega es el entorno + jugador de prueba.
- Capturas: esta entrega se valida con `npm run build` limpio; las capturas dependen de tu GPU
  (haz una en el claro de la cabaña al amanecer con calidad Ultra para el README si quieres).
