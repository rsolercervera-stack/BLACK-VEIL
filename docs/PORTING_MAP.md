# PORTING_MAP — BLACK VEIL: del prototipo web (Three.js) a Unreal Engine 5.4.4

> **Fase U0 (auditoría, entorno y esqueleto).** Este documento es la fuente de verdad
> del portado: qué módulo web pasa a qué sistema UE, qué JSON se reutiliza tal cual,
> qué se extiende sobre el C++ ya existente y qué se rediseña. Escrito contra el repo
> real en esta sesión. **Nada de lo de aquí está compilado con UnrealBuildTool todavía**
> (ver §2); cada sistema se marca como verificado o pendiente de compilación en Windows.

---

## 1. Resumen ejecutivo

- El repo ya contiene **dos proyectos vivos**:
  1. `BlackVeil.uproject` (raíz) — el juego UE5 C++ original, UE **5.4**, módulos
     `BlackVeil` (Runtime) + `BlackVeilEditor`, 49 cabeceras / 40 `.cpp`, herramientas
     Python de editor, validador estático y scripts de build en `Tools/Build`.
  2. `legacy-web/` — el prototipo web Three.js (V3 completa: mundo 1 km², armas
     data-driven, bots, campañas Bosque/Casa Segura), que actuó como referencia de diseño.
- **Decisión U0: el portado se hace evolucionando `BlackVeil.uproject`** (no se crea un
  proyecto paralelo `BlackVeilUE`): duplicar proyecto tiraría ~90 ficheros C++ ya
  escritos contra 5.4 (daño localizado, reacciones, IA base, misiones, settings, HUD).
  El nombre de proyecto `[NOMBRE_PROYECTO]` = **`BlackVeil`**.
- La web **no se mueve todavía**: queda en `legacy-web/` como referencia hasta que el
  proyecto UE compile en el PC del propietario. Moverla a `/legacy-web` es la decisión
  nº1 pendiente de OK (§11).
- En U0 ya se ha portado la **capa de datos completa** (19 JSON: 11 armas, 5 attachments,
  enemigos, 2 misiones) a `Content/BlackVeil/Data/`, se han activado los plugins base
  (Niagara, MetaSound, CommonUI), Virtual Textures en `DefaultEngine.ini`, LFS completo
  y los scripts pedidos en `Scripts/` (Build, Cook, Test, Bake, Benchmark, CheckEnvironment).

## 2. Entorno: qué se puede y qué no se puede ejecutar aquí

| Capacidad | Este entorno (sandbox Linux) | PC del propietario (Windows 11 + UE 5.4.4) |
|---|---|---|
| Leer/editar C++, JSON, INI, Python, PS | Sí | Sí |
| Auditoría y generación de código/scripts/datos | Sí (esta fase U0) | — |
| Compilar con UnrealBuildTool / abrir Editor / PIE | **NO** (sin UE, sin Windows) | Sí — `Scripts\Build.ps1` |
| Ejecutar Python del editor (`-run=pythonscript`) | **NO** | Sí — `Scripts\Bake.ps1`, `Tools\Editor\*.py` |
| Automation Tests de UE | **NO** (solo el validador estático Python) | Sí — `Scripts\Test.ps1` |
| Medir FPS/GPU reales | **NO** (sin GPU; prohibido inventar métricas) | Sí — `stat unit`, Insights, `Benchmark.ps1` |

Comprobaciones del sandbox en esta sesión: Linux x86_64, 2 cores, 4 GB RAM;
`git` presente; **Git LFS ausente**, **PowerShell ausente**, **sin rutas UE**.
El informe del PC objetivo (i5-14400F · RTX 5060 · 16 GB · Win11 AtlasOS) está en
`Documentation/ENVIRONMENT_REPORT.md`. La comprobación real la hace
`Scripts\CheckEnvironment.ps1` (§9).

## 3. Auditoría del prototipo web (`legacy-web/`)

| Módulo web | Responsabilidad | Datos/diseño que se conserva |
|---|---|---|
| `src/main.ts` | Bucle, menús (calidad/clima/densidad), profiler `P`, guardado, modo campaña, audio espacial | Flujos de menú y toggles (sangre/gore/ragdoll/bots) → opciones U9 |
| `src/player.ts` | FPS: walk/sprint/crouch/prone/slide/lean, stamina, superficies, trauma | Curvas de velocidad/stance, lean, slide → U2 |
| `src/body.ts` + `src/characters.ts` | Cuerpo procedural, hitboxes por zona, reacciones, ragdoll, sangre/gore | Layout de zonas y multiplicadores → U2/U3 |
| `src/weapons.ts` + `src/weapons/{types,ballistics,grenades}.ts` | Sistema data-driven: daño por distancia, spread/bloom, recoil por patrón, penetración, pooling FX, eventos `HitEvent` | **Lógica de balance completa** (funciones puras) → U2 |
| `src/config/weapons/*.json` (11) | AK-47, M4A1, MP5, M249, Kar98, Rem870, Glock 17, Deagle, cuchillo, frag, smoke | **Se portan tal cual** (U0 hecho) |
| `src/config/attachments/*.json` (5) | Red dot, ACOG, supresor, empuñadura, cargador ext. | Tal cual → U2 |
| `src/config/enemies.json` | 4 perfiles IA (accuracy, reacción, ráfagas, aggro…) | Tal cual → U4 |
| `src/config/missions/*.json` (2) | Bosque y Casa Segura: objetivos, spawns, checkpoints, waves | Tal cual → U6/U7 |
| `src/bots.ts` + `src/controller.ts` | Percepción, estados, disparos al jugador, salud jugador | Máquina de estados → BT/EQS U4 |
| `src/campaign/engine.ts` | Motor de misiones: objetivos reach/intel/eliminate/defend/extract, notas S/A/B/C | Tipos de objetivo y grading → U6 |
| `src/terrain.ts` + `src/noise.ts` | Heightfield procedural (±1700 m), caminos, lago/arroyo | Receta de ruido → generador de heightmap U5 |
| `src/vegetation.ts` | Instancing por chunks, especies, LOD, impostores, reglas de reparto | Reglas (pendiente/humedad/camino) → PCG U5 |
| `src/props.ts` | Estructuras de las 3 zonas + colisionadores | Layout de zonas → U5 |
| `src/materials.ts` / `src/effects.ts` | Texturas procedurales, viento, partículas | Recetas → materiales/niagara U5 |
| `src/audio.ts` | Audio sintetizado + bus espacial (pan, retardo, reverb) | Diseño de mezcla → MetaSounds U8 |
| `src/hud.ts` + `index.html` | HUD, minimapa, subtítulos, menús | Diseño de pantallas → U9 |

## 4. Auditoría del proyecto UE existente (`Source/BlackVeil`)

Estado según `PROJECT_STATUS.md` (todo `[IMPLEMENTADO SIN VALIDAR]` hasta la primera
compilación en Windows — se mantiene esa marca, no se afirma nada compilado):

| Sistema UE (clase) | Ya existe | Relación con la web |
|---|---|---|
| `ABVGameMode`, `ABVGameInstance`, `ABVPlayerController`, `ABVGameState/PlayerState` | Sí (bucle, HUD, pausa, subsistemas) | — (base U1) |
| `ABVPlayerCharacter` + `UBVMovementComponent` + `UBVCameraComponent` | Sí: gaits, lean, vault ligero, cámara procedural | Sustituye a `player.ts` (U2 lo completa) |
| `UBVWeaponDefinition` (DataAsset), `ABVWeaponBase`, `UBVWeaponComponent` | Sí (hitscan desde cámara, modular) | Destino de los 11 JSON web (U2) |
| `FBVHitInfo`, `UBVLocalizedDamageComponent`, `UBVRegionProfile`, `UBVCharacterConditionComponent` | Sí: daño por regiones + tests escritos | Equivale a `HitEvent` + hitboxes web (U3) |
| `UBVPhysicalReactionComponent` | Sí fase 1 (ragdoll); fases 2–5 parciales | Ragdoll/gore web → U3 |
| `ABVCharacterBase`, `BVTestCharacter`, `BVNonPlayerCharacters` | Sí (composición daño/física/inventario) | `characters.ts` → U3/U4 |
| `ABVAIController`, `UBVPerceptionComponent`, `BVMoraleComponent`, `BVSquadComponent` | Sí base (percepción/moral/órdenes prototipo) | `bots.ts` → BT/EQS U4 |
| `UBVMissionDefinition`, `UBVMissionSubsystem` | Sí (datos; sin contenido jugable) | `campaign/engine.ts` + 2 misiones → U6/U7 |
| `UBVSettingsSubsystem`/`BVGameSettings`, `UBVSaveSubsystem`/`BVSaveGame` | Sí (struct + aplicación; pantallas 0.8) | Menús web (Fase F) → U9 |
| `BVHUDWidget`, `BVMainMenuWidget`, `BVPauseMenuWidget`, `BVSettingsWidget`, `BVLoadingWidget` | Sí (C++ sin BP) | `hud.ts` → CommonUI U9 |
| `UBVCharacterAnimInstance` | Contrato C++; assets **pendientes** | Animaciones web procedurales no aplican: clips reales U2 |
| `BVDeveloperToolsSubsystem`, `BVDevActors` | Sí (menú dev F1) | Profiler `P` web → panel U1 |

**Huecos que esta migración debe cerrar** (no existen en UE hoy): cargador JSON con
validación (U1), pool genérico + SignificanceManager (U1), benchmark CSV (U1),
Proving Grounds jugable (U4), bosque denso PCG/Landscape (U5), contenido de las dos
misiones (U6/U7), MetaSounds (U8), PSO precache + pantalla de carga real (U10),
cuerpo completo visible + brazos FP sin clipping (U2), desmembramiento (U3).

## 5. Mapa de portado (web → UE)

| Sistema | Origen web | Destino UE (módulo/clase) | Estrategia | Fase |
|---|---|---|---|---|
| Armas data-driven | `weapons.ts`, `weapons/*.json` | `UBVWeaponDefinition` + `UBVWeaponDataSubsystem` (nuevo, U1) + `UBVWeaponComponent` | **Portar datos tal cual**; lógica de balance reimplementada en C++ fiel a `ballistics.ts` | U1–U2 |
| Balística/recoil/spread | `ballistics.ts` (puro) | Funciones C++ en `Weapons/` (`FBVBallistics`) + curva de daño en JSON | Reescribir 1:1 (determinista, testeable) | U2 |
| Evento de impacto | `HitEvent`/`victimRaycast` | `FBVHitInfo` (ya existe) + GameplayTags de zona/superficie | Extender con penetración/backstab | U1–U3 |
| Jugador FP + cuerpo | `player.ts`, `body.ts` | `ABVPlayerCharacter`, `UBVCharacterAnimInstance` | Extender: cuerpo completo OwnerNoSee, brazos FP separados, IK pies/manos | U2 |
| Hitboxes/react./ragdoll | `characters.ts` | `BVRegionProfile` + PhysicsAsset + `UBVPhysicalReactionComponent` | Rediseño: cápsulas por hueso UE5, Physical Animation parcial | U3 |
| Bots/IA | `bots.ts`, `controller.ts` | `ABVAIController` + BT/EQS (assets por Python) | Rediseño sobre StateTree/BT tras verificar estabilidad 5.4 | U4 |
| Misiones | `campaign/engine.ts`, 2 JSON | `UBVMissionSubsystem` + `UBVMissionDefinition` | Extender definición con tipos de objetivo web | U6–U7 |
| Escuadra aliada | bot aliado + órdenes `,`/`.` | `BVSquadComponent` | Extender (órdenes seguir/mantener/atacar/curar) | U6 |
| Mundo/terreno | `terrain.ts`, `vegetation.ts`, `props.ts` | Landscape + PCG + Foliage (U5); props como actores | Rediseño: misma receta de ruido y layout | U5 |
| Audio | `audio.ts` (sintetizado) | MetaSound + subsistemas de mezcla | Rediseño: clips CC0 + MetaSounds de fallback | U8 |
| UI/menús | `index.html`, `hud.ts` | Widgets existentes + CommonUI | Extender sobre C++ actual | U9 |
| Rendimiento | bench web, profiler `P` | Panel dev existente + `Benchmark.Run` | Nuevo marco U1 (mismo espíritu, métricas UE) | U1/U10 |

## 6. Datos JSON: qué se reutiliza tal cual

Copiados en U0 a `Content/BlackVeil/Data/` (fuente de verdad editable sin editor):

```
Weapons/   ak47 m4a1 mp5 m249 kar98 rem870 glock17 deagle knife frag smoke   (11)
Attachments/  red_dot acog suppressor foregrip ext_mag                       (5)
Enemies.json                                                                (1)
Missions/  mission1.json (Bosque) · mission2.json (Casa Segura)              (2)
```

- El esquema web (`legacy-web/src/config/weapons/_schema.json` + validador TS) **no** se
  copia: en UE la validación la hace el cargador C++ (U1) campo a campo.
- Mapeo previsto (U1/U2): cada JSON → struct intermedia `FBVWeaponJson` (FJsonObjectConverter)
  → validación (campos obligatorios, rangos) → `UBVWeaponDefinition` (DataAsset generado
  por script Python del editor para tenerlos en el Content Browser, o consumo directo
  desde el subsistema; decisión en U1 según coste de memoria/carga medido).
- Si un JSON es inválido: se desactiva **ese** elemento, se registra el error con
  archivo/campo/valor y el juego continúa (nunca crash por dato).
- Recarga en caliente: comando de consola `Data.Reload` (U1).

## 7. Proyecto UE: configuración fijada en U0

- `EngineAssociation: "5.4"` (la línea 5.4; el parche exacto 5.4.4 lo fija la instalación
  del propietario — `CheckEnvironment.ps1` lee `Build.version` y lo imprime).
- `Config/DefaultEngine.ini` (ya existía y se ha completado): **DX12**
  (`DefaultGraphicsRHI_DX12`; en 5.4 eso implica **SM6** en hardware capaz),
  **TSR** (`r.AntiAliasingMethod=4`), **Lumen** GI+reflejos (método 1),
  **Virtual Shadow Maps** (`r.Shadow.Virtual.Enable=1`), **Virtual Textures**
  (`r.VirtualTextures=True`, añadido en U0), Chaos activado, sin iluminación estática
  global (Lumen/VSM en tiempo real; el horneado Lightmass queda para interiores U7 —
  compatibilidad WP/Lightmass a verificar en U5/U7 con mediciones).
  Nanite no lleva clave global en 5.4: se activa **por malla** donde mida a favor (U5).
- Plugins: ya activos EnhancedInput, PythonScriptPlugin, EditorScriptingUtilities,
  ControlRig. **Activados en U0:** Niagara, MetaSound, CommonUI. **Decididos por fase**
  (no se activan a ciegas): PCG y Water (U5, tras verificar estabilidad en 5.4),
  IK Rig (U2), Animation Budget Allocator (U4), Impostor Baker (U5). StateTree/Pose
  Search: solo si U4 demuestra valor medido en 5.4 (verificar contra
  `Engine/Plugins` de la instalación 5.4.4 antes de usar — nunca inventar APIs).
- `.gitignore` UE ya correcto (Binaries/Intermediate/Saved/DDC/.vs). `.gitattributes`:
  LFS completado en U0 con `*.uexp`, `*.hdr`, `*.ubulk` (faltaban).

## 8. Scripts (`Scripts/`, delegan en la tooling existente)

| Script | Qué hace | Requiere |
|---|---|---|
| `Build.ps1 [-Target Editor\|Game] [-Configuration Development\|Shipping]` | Wrapper 5.4 de `Tools\Build\BuildEditor/BuildGame.ps1` | UE 5.4.4 + VS2022 |
| `Cook.ps1 [-Configuration Shipping]` | `RunUAT BuildCookRun` Win64 (cook/stage/pak/archive) | Build Game previo |
| `Test.ps1 [-StaticOnly]` | Delega en `Tools\Testing\RunTests.ps1` (validador + Automation UE) | Editor compilado (salvo StaticOnly) |
| `Bake.ps1 -Map <mapa>` | `UnrealEditor-Cmd -run=pythonscript` con `Tools\Editor\bv_bake_lighting.py` | Editor 5.4.4 |
| `Benchmark.ps1 [-Map <mapa>] [-Editor]` | Lanza juego/editor con `Benchmark.Run` y guarda log | Comando `Benchmark.Run` (U1); Build Game previo |
| `CheckEnvironment.ps1` | Solo lectura: UE/VS/SDK/Git/LFS/GPU/RAM/disco con OK/AVISO/FALLO | PowerShell 5.1+ |

Resultado esperado en el PC del propietario tras U0 (en orden): `CheckEnvironment.ps1`
sin FALLO → `Build.ps1` compila `BlackVeilEditor` Win64 Development con exit 0 (log en
`Tools\Logs\build-editor.log`) → abrir el proyecto no pide plugins ausentes nuevos →
`Test.ps1 -StaticOnly` verde (validador estático, ejecutable también aquí en CI).

## 9. Plan por fases (requiere OK antes de U1)

| Fase | Entrega principal | Criterio de salida | Riesgo nº1 |
|---|---|---|---|
| U1 Arquitectura + marco perf | Subsistemas (datos/pool/misiones/audio), loader JSON validado + `Data.Reload`, `Benchmark.Run` CSV, panel perf, scalability groups + `RunHardwareBenchmark` | Proyecto compila; benchmark CSV reproduce; JSON corrupto no crashea | Deuda de las fases 0.x sin compilar: la 1ª compilación puede traer errores en cadena |
| U2 Jugador + armas | FP completo + cuerpo/brazos, las 11 armas por JSON con animaciones, accesorios, Niagara FX, tabla TTK + tests | Disparar/recargar/ADS con las 11 armas en el lab; tests de cadencia/penetración verdes | Sin clips de animación reales: montajes procedurales (Control Rig) como puente |
| U3 Combate | Hitboxes por zona afinadas, reacciones, ragdoll Chaos, desmembramiento opcional, sangre con presupuesto | Dummy recibe daño por zona con reacción visible; gore on/off | PhysicsAsset/malla: depende del humanoide importado (U2) |
| U4 Proving Grounds + bots | Campo de tiro + sala de desmembramiento, bots BT/EQS, modos vs bots | Vertical slice: disparar a bots con reacciones/ragdoll/gore | StateTree en 5.4 (inestable): fallback BT clásico |
| U5 Mundo bosque | Landscape 2 km (WP+OFPA+HLOD), material 8 capas, PCG >100k instancias, 3 zonas, atmósfera/Lumen/VSM | Bosque denso ≥60 FPS en Alto (5060) con `stat unit` | PCG beta en 5.4: plan B Procedural Foliage Tool |
| U6 Misión 1 Bosque | Motor completo + misión jugable de principio a fin | Sin soft-locks en recorrido completo (testeo hecho en U11) | Alcance: oleadas + helicóptero (Chaos) puede recortarse a VFX |
| U7 Misión 2 Casa Segura | Nivel casa, luz horneada medida, NVG, civiles BG, alarma | Misión completable; coste de horneado documentado | Lightmass+WP: si no es viable, Lumen interior (documentado) |
| U8 Audio | MetaSounds, buses/volúmenes, barks CC0/TTS + subtítulos | Ningún arma muda (MetaSound de fallback) | Licencias de clips: registrar cada sonido en CREDITS |
| U9 Menús/opciones | CommonUI completo, opciones vivas, rebind Enhanced Input, HUD final | Todo persiste y aplica sin reiniciar | Superficie enorme: recorte por subfases con OK |
| U10 Optimización final | PSO precache empaquetado, carga sin tirones, streaming/HLOD, IoStore/Oodle | Cero hitches de shader/streaming en partida; tabla antes/después | PSO cache exige jugar todo el contenido (automatizable con Benchmark) |
| U11 QA + docs | Automation/Functional tests, soak 10 min, README/CREDITS/TECH finales | Tests verdes; tabla de rendimiento real del PC objetivo | Tiempo de soak en el PC del propietario |

Presupuesto (del encargo, a medir — nunca afirmar sin datos): **Alto** (RTX 3060,
1080p TSR) 60 FPS / 1% low ≥45 · **Medio** ≥45–60 · **Bajo** ≥30 sin Lumen ·
Game/Render thread <12 ms en Alto. El PC objetivo real (RTX 5060) debería superar el
perfil Alto; si algún perfil no llega, se documenta la causa medida y qué se recorta.
Herramientas: `stat unit`, ProfileGPU, GPU Visualizer, CsvProfiler, Unreal Insights,
y el CSV de `Benchmark.Run`.

## 10. [ACCIÓN MANUAL] — pasos del propietario (en orden)

1. **[ACCIÓN MANUAL]** Instala **UE 5.4.4 exacto** (Epic Games Launcher; nada de 5.5+).
2. **[ACCIÓN MANUAL]** Instala Visual Studio 2022 con «Desarrollo de escritorio con C++»
   (MSVC v143) y el Windows 11 SDK.
3. **[ACCIÓN MANUAL]** Instala Git LFS y ejecuta `git lfs install` en el repo.
4. **[ACCIÓN MANUAL]** Ejecuta `.\Scripts\CheckEnvironment.ps1` — esperado: sin FALLO.
5. **[ACCIÓN MANUAL]** Ejecuta `.\Scripts\Build.ps1` — esperado: `BlackVeilEditor`
   compila (exit 0, log en `Tools\Logs\build-editor.log`). Si hay errores, pega el log:
   es la primera compilación real y se corrige en caliente (U1 arranca de ahí).
6. **[ACCIÓN MANUAL]** Abre `BlackVeil.uproject` y confirma que no pide plugins ausentes
   (Niagara/MetaSound/CommonUI vienen con el motor 5.4.4).
7. **[ACCIÓN MANUAL]** (Solo si importas assets de Fab/Mixamo/Quixel) regístralos en
   `CREDITS.md` + `ASSET_LICENSES.md` **antes** de añadirlos al repo.
8. **[ACCIÓN MANUAL]** Descarta/acepta la instalación 5.4.4 frente a cualquier otra
   versión presente (5.3/5.5/5.6): el proyecto queda fijado a 5.4.x.

Lo que **no** requiere acción manual porque ya es automático: generación de niveles y
assets con los Python de `Tools\Editor` vía `UnrealEditor-Cmd` (una vez compile).

## 11. Decisiones que necesitan tu OK antes de U1

1. **Mover la web a `/legacy-web`**: recomendado al cerrar la primera compilación UE
   verde (paso 5 de §10), no antes — hasta entonces `legacy-web/` sigue siendo la
   referencia viva. Si lo quieres ya, se hace con `git mv` en un commit dedicado.
2. **Proyecto único `BlackVeil`** (este U0) frente a proyecto nuevo paralelo: recomendado
   único (justificado en §1). El andamiaje web no se toca salvo esa mudanza.
3. **Fijar 5.4 en los scripts antiguos** (`Tools\Build\BuildEditor.ps1` busca 5.6→5.3;
   los nuevos `Scripts\` ya prefieren 5.4.4 y avisan): ¿los alíneo en U1 o se dejan?
4. **Orden de plugins por fase** (§7): PCG/Water en U5, IK Rig en U2, etc. ¿OK o se
   activan todos ya?

## 12. Riesgos transversales

- **Primera compilación desconocida**: 49 headers escritos sin compilar; U1 debe
  reservar tiempo a corregir en cadena (UHT/5.4 API drift). Mitigación: `Build.ps1`
  desde el día 1 y commits por corrección.
- **Assets humanos/animación**: sin humanoide con licencia no hay ragdoll/gore real;
  en U2 se decide la fuente (maniquí UE5 + retarget, o CC0) — ver `ASSET_REQUIREMENTS.md`.
- **PCG beta (5.4)**: si falla, Procedural Foliage Tool como plan B (decisión medida en U5).
- **StateTree (5.4)**: experimental; plan B Behavior Trees clásicos (U4).
- **Lightmass + World Partition**: compatibilidad estrecha en 5.4; U5/U7 lo verifican
  con mediciones antes de comprometer el pipeline de iluminación.
- **Alcance**: U2+U5+U6+U7 es mucho contenido; se entrega por vertical slices con tu OK
  por fase, sin recortes silenciosos.

## 13. Decisiones cerradas (OK del propietario, tras U0)

1. **`/legacy-web`**: mover `legacy-web/` **después** de la primera compilación verde
   en el PC del propietario (`Scripts\Build.ps1` exit 0). Hasta entonces sigue en su sitio.
2. **Proyecto único**: se evoluciona `BlackVeil.uproject` (confirmado). Nada de proyecto paralelo.
3. **Scripts 5.4**: `Tools/Build/BuildEditor.ps1` y `BuildGame.ps1` ahora buscan **UE 5.4 primero** (hecho en U1).
4. **Plugins por fase**: IK Rig en U2 · PCG/Water/Impostor Baker en U5 · Animation Budget
   Allocator en U4 · StateTree solo con valor medido en 5.4.4.

## 14. Registro U1 (arquitectura + marco de rendimiento) — IMPLEMENTADO Y VALIDADO

- `UBVWeaponDataSubsystem` (GameInstance): carga y valida `Content/BlackVeil/Data/**.json`
  (armas/attachments/enemigos) con errores por archivo/campo; elemento inválido se omite y
  el juego continúa. Comando `Data.Reload` para recarga en caliente.
- `UBVPoolSubsystem` (World): pooling genérico de actores con reuse, `CullFarFrom` por
  distancia (significance ligera; `USignificanceManager` tras verificar su API en 5.4.4).
- `UBVBenchmarkSubsystem` + `ABVBenchmarkCamera`: comando `Benchmark.Run [seg] [mapa]`,
  recorrido orbital, CSV `Saved/Benchmarks/BVBenchmark_*.csv` (avg/p50/p95/p99/min/max +
  serie por frame) y `stat unit` al inicio/fin para draws/triángulos en log.
- `Config/DefaultScalability.ini`: grupos @0–@4 (Bajo sin Lumen → Épico) con los
  presupuestos del encargo. La detección HW inicial (`RunHardwareBenchmark`) queda para
  enlazarla al primer arranque tras verificar su firma en la instalación 5.4.4 del PC.
- **Validación del propietario**: compilación VERDE en UE 5.4.4 (0 errores) sobre U0+U1.
  El registro queda como histórico; la web se movió a `legacy-web/` tras esa
  compilación (commit `06640cb`, renombrado puro).

## 15. Registro U2 (jugador + armas tácticas + retroceso + accesorios) — IMPLEMENTADO, PRIMERA COMPILACIÓN DEL PROPIETARIO CON ERRORES CORREGIDOS (ver abajo)

El sandbox sigue sin UE/VS/Windows: nada de U2 está compilado aquí. Validación
pendiente en el PC del propietario (`Scripts\Build.ps1`); si hay errores de API
5.4, pegar `Tools\Logs\build-editor.log` para corregir en caliente.

- **Roster de 11 JSON = “10 armas tácticas”**: 8 de fuego (ak47, m4a1, mp5, m249,
  kar98, rem870, glock17, deagle) + knife + frag + smoke. No se descarta ninguno:
  el slot inicial es ak47 y las 11 entran en el loadout JSON-first. Las DA
  `DA_VXR4`/`DA_P17` quedan como fallback si el JSON no carga (o si el Blueprint
  asigna `WeaponDefinitions` a mano, que sigue teniendo prioridad) y sus rutas
  legacy no se tocan.
- **Capa JSON sobre `UBVWeaponComponent`** (sin duplicar el sistema que ya
  compilaba): definiciones transitorias construidas desde JSON; daño explícito
  por perfil dist×zona (`FBVBallistics`, espejo de `legacy-web` `ballistics.ts`)
  mapeado a la intensidad 0..1 existente con `bUseExplicitDamage`; spread web
  (hip/ADS, movimiento, sprint, salto, bloom en grados); retroceso por patrón
  aplicado a la rotación de control con recuperación (solo jugador local);
  pellets (rem870, 8 por tiro, 1 cartucho), cadencia `max(60/RPM, chamberTime)`
  para sniper/escopeta, burst encolado en Tick, recarga por cartucho cancelable
  de la escopeta, sprint-to-fire tras salir de sprint, breath-hold del kar98.
- **Accesorios** (`AttachAttachment`/`DetachAttachment`): un montaje por slot
  (`optic/grip/muzzle/mag`), validado contra `attachmentsAllowed` del arma;
  mods multiplicativos (magSize, reloadTime, recoil, spreadAds, fov, adsTime,
  moveSpeed, range, volume, flash…). Cámara: el FOV ADS y la velocidad de
  transición salen de `ads.fovMultiplier`/`ads.time` del JSON. Movimiento:
  multiplicador de velocidad de `handling`/`ads` aplicado en `GetMaxSpeed`.
  Presentación procedural: óptica/punto rojo, mira ACOG, empuñadura y supresor
  aparecen/desaparecen según lo montado (sin accesorio, miras de hierro).
- **Especiales**: `ABVThrowableActor` (esfera BasicShapes, física real,
  fusible; frag con daño radial + LOS por `throwable.damageProfile`, cocinable
  manteniendo el gatillo; humo aparcado 15 s como placeholder blando) y melee
  con arco/rango/backstab/lunge del JSON (pesado = ADS). Siluetas procedurales
  nuevas para cuchillo, granada en mano y caja de cargador de la M249.
- **Jugador/cámara**: cuerpo visible solo al mirar hacia abajo (sin clipping
  en juego normal); canal de colisión `Weapon` (`ECC_GameTraceChannel1`, con
  fallback a `ECC_Visibility`); plugin **IK Rig** habilitado (decisión por
  fase); tests nuevos `BLACK VEIL.Weapons.BallisticsMath` y
  `BLACK VEIL.Weapons.AttachmentStateSafe`; comando `Data.TTK`.
- **Hotfix de firmas API 5.4.4** (errores reales del primer intento de compilación
  U2 en el PC del propietario; el sandbox no tiene compilador UE y se colaron
  firmas inexistentes): `UnregisterConsoleCommand` → `UnregisterConsoleObject(ptr, false)`;
  iteración JSON con el mapa público `Values` en lugar de `GetFieldNames()`
  (inexistente en 5.4.4) y secciones opcionales con `TryGetObjectField`;
  cámara de benchmark como view target (`SetViewTargetWithBlend`) en lugar de
  `Possess()` sobre un `AActor`; `MakeDirectory(path, true)` de 2 parámetros;
  `Delta` no-const en el pool. Pendiente: recompilación del propietario.
- **Huecos honestos (no escondidos)**: el kar98 (tipo `projectile`) resuelve
  hitscan con caída por perfil — proyectil con tiempo de vuelo queda para U4;
  la penetración de materiales no se simula en el trace (solo existe el campo
  en el JSON/TTK mental); `flashMult` no escala aún el flash procedural;
  el humo es placeholder sin oclusión de visión IA (U4); sin mallas `.glb`
  (procedural de motor, mismo patrón que U1).
