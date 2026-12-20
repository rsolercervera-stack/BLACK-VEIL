# CHANGELOG — BLACK VEIL

Formato: cambios reales por versión (sin fechas de finalización falsas). Las entradas describen código presente en el repositorio; la compilación UE se anota aparte cuando exista.

## [Sin publicar] — Sesión 1 (2026-12-20): Fundación + sistemas centrales en código

Entorno: Linux remoto sin Unreal Engine. **Compilación UE: no ejecutada (pendiente en Windows).** Validación estática: `Tools/Validation/validate_project.py` (ver `PROJECT_STATUS.md` para el resultado de esta sesión).

### Añadido

- Proyecto UE 5.4 real desde cero: `BlackVeil.uproject`, targets `BlackVeil`/`BlackVeilEditor`, módulos runtime/editor, `Config/` completa (Engine/Game/Input legacy+Enhanced/GameplayTags/Scalability).
- Core: `ABVGameInstance`, `ABVGameMode` (single-player sobre `AGameModeBase`), `ABVGameState`, `ABVPlayerController` (HUD, pausa Esc, menú dev F1, execs dev desactivadas en Shipping), `ABVPlayerState`.
- Personaje base componible (`ABVCharacterBase`) con daño localizado, reacciones físicas, condición e inventario; interfaz `IBVDamageableInterface`; equipo genérico para percepción IA; jugador FPS (`ABVPlayerCharacter`) con Enhanced Input y fallback legacy por acción, lean con chequeo de espacio, vault ligero, sprint/crouch/prone con chequeo de espacio al levantarse.
- Movimiento y cámara: `UBVMovementComponent` (gaits, stamina, factor de movilidad por lesión), `UBVCameraComponent` (FOV 90/ADS, bob, respiración, aterrizaje, lean, shake; desactivables).
- Armas modulares por datos: `UBVWeaponDefinition` (6 armas ficticias especificadas), `UBVWeaponComponent` (máquina de estados, munición sin duplicar vía inventario, recarga con temporizador, modos Safe/Semi/Auto, trazado con bloqueo por pared cercana, sway/recoil visual, linterna, soltar al perder agarre o incapacitarse el brazo), `ABVWeaponBase` visual con muzzle y spotlight. Fallback transitorio VXR-4/P-17 creado por código si no hay DA asignados (logueado).
- **Daño localizado** (`UBVLocalizedDamageComponent`): 23 regiones, estados independientes, derivados de movilidad/brazos/global, perfiles Cinemático/Táctico/Realista/Personalizado, deduplicación por ID de evento, exportación/importación para guardado. Perfil de esqueleto editable (`UBVRegionProfile`).
- **Reacciones físicas por fases** (`UBVPhysicalReactionComponent`): flinch, stumble clampado, ragdoll completo con gestión de cápsula y presupuesto global, parcial por extremidad (brazos) con temporizador, detección de NaN/velocidad, asentamiento (`Grounded`) y recuperación con chequeos de suelo/espacio. Fallback cápsula honesto sin esqueleto.
- Animación: `UBVCharacterAnimInstance` (contrato AnimBP: velocidades, severidades por extremidad, triggers de flinch, estados).
- IA base: `ABVAIController` (percepción vista/oído, memoria de estímulo, investigar/buscar/engaged/seguir/huir/rendirse, ataque con LOS), `UBVPerceptionComponent`, `UBVMoraleComponent` (personalidades), `UBVSquadComponent` (registro y órdenes), personajes enemigo/aliado/civil y de prueba de laboratorio.
- Interacción: interfaz + componente con traza throttled y hold-cancel, actor interactuable y puerta con bisagra.
- Campaña/GUARDADO/ajustes: `UBVMissionDefinition`/`UBVMissionSubsystem` (grafo de objetivos, checkpoints, snapshot), `UBVSaveGame`/`UBVSaveSubsystem` (slots rotativos validados), `UBVSettingsSubsystem` (aplicación a GameUserSettings, resolución con confirmación/reversión de 10 s, slot dedicado).
- UI sin assets BP: `UBVHUDWidget` (munición, prompt/progreso, objetivos, estado corporal abstracto, mensajes; modos completo/mínimo/limpio) y `UBVDeveloperMenuWidget` F1 (spawn/reset laboratorio, slow-mo protegida, cámara libre, resumen corporal, FPS/frame con resto `N/D`).
- Laboratorio: actores `ABVResettableProp`/`ABVTestCharacterSpawner`, `UBVDeveloperToolsSubsystem`, generador Python idempotente (`Tools/Editor/generate_prototype_content.py`) para crear carpetas, inputs, DA de armas, perfil de regiones, nivel `L_PhysicsLab` graybox y BP de jugador (con pasos manuales registrados si algo no se puede automatizar).
- Herramientas Windows completas en PowerShell: comprobación de entorno, setup, generación de `.sln`, build editor/juego con log y códigos de salida, generación de contenido, pruebas (validador + automatización UE si hay editor), empaquetado BuildCookRun, y lanzador `BlackVeilTools.ps1`.
- Pruebas de automatización UE escritas (`BLACK VEIL.Damage.*`, `BLACK VEIL.Inventory.*`, `BLACK VEIL.AI.*`) para lógica pura sin mundo. **No ejecutadas aún** (sin motor en el entorno de escritura).
- CI de GitHub Actions solo-estática (validador + conflictos), plantillas de PR/issue, y documentación completa: `AGENTS.md`, este changelog, `ROADMAP.md`, `PROJECT_STATUS.md`, `KNOWN_ISSUES.md`, `ASSET_REQUIREMENTS.md`, `ASSET_LICENSES.md`, documento maestro y tutorial de puesta en marcha.

### Pendiente al cerrar la sesión

- Primera compilación real en Windows (UE 5.4 + VS2022) y corrección de errores de API que aparezcan.
- Generación local del `L_PhysicsLab` y validación en PIE (movimiento/armas/F1).
- Importación de humanoide esquelético para validar ragdoll real y AnimBPs.

## [0.0.0] — Antes de la sesión 1

- Repositorio casi vacío (solo `README.md` inicial). Nada jugable.
