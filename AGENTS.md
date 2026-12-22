# AGENTS.md — BLACK VEIL

> Lee este archivo primero en cada sesión. Te da el contexto completo sin depender de conversaciones anteriores.

## Identidad del proyecto

| Campo | Valor |
|---|---|
| Nombre del juego | **BLACK VEIL** |
| Nombre interno (módulo/proyecto) | `BlackVeil` |
| Género | FPS militar táctico cinematográfico, realista, 1 jugador (campaña) |
| Motor | Unreal Engine **5.4** (estable; ver `Documentation/ENGINE_VERSION.md`) |
| Lenguaje principal | C++ (módulo runtime `BlackVeil` + módulo editor `BlackVeilEditor`) |
| Plataforma inicial | Windows 11 (DX12) |
| Idioma de documentación/UI de usuario | **Español** (código e identificadores en inglés, convención UE) |
| Signo distintivo | **Daño localizado por regiones corporales + reacciones físicas progresivas.** Los personajes NO son barras de vida ambulantes. |

## Antes de tocar nada (orden obligatorio)

1. Lee `PROJECT_STATUS.md` (qué está hecho/pendiente/bloqueado).
2. Lee `ROADMAP.md` (versión actual y siguiente objetivo).
3. Lee `KNOWN_ISSUES.md` (limitaciones conocidas: no reintroduzcas errores ya documentados).
4. Lee la sección relevante de `Documentation/Design/MASTER_GAME_DESIGN.md`.
5. Examina el código real (`Source/BlackVeil`) y el estado de Git.
6. **Corrige errores de compilación/integración antes de añadir features.**

## Hardware objetivo (PC del propietario)

Intel Core i5-14400F (10C/16T) · NVIDIA RTX 5060 · 16 GB RAM · Windows 11 (AtlasOS) · ~160 GB libres.
Objetivos de ingeniería (a verificar con mediciones reales, nunca inventar): 1080p, 60 FPS, 16,67 ms/frame, calidad Alta por defecto, todo escalable. Sin ray tracing por hardware obligatorio.

## Entornos reales (léelo dos veces)

- **Este entorno remoto es Linux sin Unreal Engine.** No puede compilar el proyecto UE. Todo el C++ se escribe, revisa estáticamente (`Tools/Validation/validate_project.py`) y se marca como **IMPLEMENTADO SIN VALIDAR** hasta que el propietario compile en su Windows.
- La compilación real ocurre en el PC del propietario con los scripts de `Tools/Build/`.
- **Prohibido** afirmar que algo compila/pasa pruebas si no se ejecutó. Prohibido inventar métricas de rendimiento. Prohibido crear `.uasset`/`.umap` falsos (texto con extensión binaria). Los binarios solo los genera Unreal Editor o importadores reales.

## Arquitectura (resumen)

Componentes sobre herencia: cada personaje compone movimiento, cámara (solo jugador), daño localizado, reacciones físicas, condición (stamina), inventario, armas e interacción. Subsistemas: ajustes y guardado (`UGameInstanceSubsystem`), misiones y herramientas dev (`UWorldSubsystem`). Datos en `UDataAsset` (armas, misiones, perfiles de regiones). Prefijos: `A`Actor, `U`componente/objeto, `F`struct, `E`enum, `I`interfaz, todo con `BV`. Recursos: `BP_`, `ABP_`, `SK_`, `SM_`, `M_`, `MI_`, `T_`, `NS_`, `WBP_`, `DA_`, `IA_`, `IMC_`, `L_`, `S_`, `PHYS_`.

Clases clave:

| Clase | Responsabilidad |
|---|---|
| `ABVGameMode` / `ABVGameState` / `ABVPlayerController` / `ABVPlayerState` / `ABVGameInstance` | Bucle de juego individual, HUD, pausa, subsistemas globales |
| `ABVCharacterBase` | Base común: compone daño + físicas + condición + inventario; implementa `IBVDamageableInterface` y equipo genérico |
| `ABVPlayerCharacter` | 1ª persona: cámara, Enhanced Input (+fallback legacy), lean, vault ligero |
| `UBVMovementComponent` | Gaits walk/sprint/crouch/prone/ADS, stamina, movilidad por lesión, prone sobre crouch nativo con chequeo de espacio |
| `UBVCameraComponent` | FOV 90, bob/respiración/aterrizaje/lean/shake procedimentales desactivables |
| `UBVWeaponComponent` + `ABVWeaponBase` + `UBVWeaponDefinition` | Arma modular por datos: máquina de estados, munición sin duplicar, trazado hitscan |
| `UBVLocalizedDamageComponent` | **Sistema insignia**: estados independientes por región corporal; movilidad/brazos/globales derivados; perfiles Cinemático/Táctico/Realista/Personalizado |
| `UBVPhysicalReactionComponent` | Reacciones por fases: flinch/stumble/ragdoll completo/**parcial por extremidad**, presupuesto global, límites anti-explosión/NaN, recuperación con chequeo de espacio |
| `UBVCharacterConditionComponent` | Stamina/fatiga (latch de agotamiento) |
| `ABVAIController` + `UBVPerceptionComponent` + `UBVMoraleComponent` + `UBVSquadComponent` | Percepción vista/oído con memoria, moral por personalidad, órdenes de escuadra, sin omnisciencia |
| `ABVEnemyCharacter` / `ABVAllyCharacter` / `ABVCivilianCharacter` / `ABVTestCharacter` | Tipos de personaje |
| `UBVInteractionComponent` + `IBVInteractableInterface` + `ABVInteractableActor`/`ABVDoorActor` | Interacción por traza de pantalla (sin atravesar paredes) |
| `UBVMissionSubsystem` + `UBVMissionDefinition` | Objetivos por grafo de datos e IDs estables |
| `UBVSaveSubsystem` + `UBVSaveGame` / `UBVSettingsSubsystem` | Guardado rotativo (2 slots) y ajustes persistentes con confirmación de resolución |
| `UBVDeveloperToolsSubsystem` + actores de laboratorio | Menú F1: spawnear/resetear personajes, props, cámara lenta/libre |
| `UBVCharacterAnimInstance` | Contrato AnimBP↔gameplay (las ABP se crean en el editor) |

## Reglas de código (no negociables)

- Unreal C++ correcto: `generated.h` en cada cabecera con macros, `UPROPERTY`/`UFUNCTION` válidos, includes ordenados, sin APIs inventadas ni de otras versiones.
- El módulo **runtime nunca** depende de `UnrealEd` (Shipping debe compilar). Lo exclusivo de editor va en `BlackVeilEditor` o bajo `#if WITH_EDITOR`.
- Nada de `Tick` universal: sensores/interacción usan temporizadores o intervalos; stamina se actualiza desde el movimiento.
- Temporizadores limpiados al destruir/cambiar de arma; delegados desregistrados en `EndPlay`.
- Logs por categoría (`LogBlackVeil`, `LogBVWeapons`, `LogBVPhysics`, `LogBVDamage`, `LogBVAI`, `LogBVMissions`, `LogBVSave`, `LogBVInteraction`), sin spam por frame.
- Nada de pseudocódigo, funciones vacías disfrazadas de feature, ni marcadores de pendiente como sustituto de código. Si un sistema depende de un asset que no existe, implementa el fallback honesto y documéntalo en `KNOWN_ISSUES.md`/`ASSET_REQUIREMENTS.md`.
- Sin secretos en el repo. Sin `force push`, sin reescribir historial, sin borrar cambios ajenos.
- Commits pequeños y descriptivos (`feat:`, `fix:`, `docs:`, `test:`).

## Cómo trabajar

```powershell
# En el PC del propietario (Windows 11 + UE 5.4 + VS2022):
.\BlackVeilTools.ps1                      # menú interactivo, o scripts sueltos:
.\Tools\Setup\SetupProject.ps1            # comprobar + generar .sln
.\Tools\Build\BuildEditor.ps1             # compilar editor
.\Tools\Editor\GeneratePrototypeContent.ps1   # crear L_PhysicsLab + inputs + DA
.\Tools\Testing\RunTests.ps1              # validador + automatización UE si hay editor
```

Prioridades (orden del documento maestro): 1 estabilidad · 2 compilación · 3 jugabilidad · 4 movimiento · 5 armas · 6 daño localizado · 7 físicas · 8 animación · 9 IA · 10 interacción · 11 campaña · 12 gráficos · 13 sonido · 14 optimización · 15 expansiones.

## Estado actual

Ver `PROJECT_STATUS.md`. Resumen: fundación v0.0.1 + movimiento/cámara (0.0.2) + laboratorio por generador (0.0.3) + primera arma (0.0.4) + personaje de pruebas (0.0.5) + daño localizado (0.0.6) + ragdoll fase 1 (0.0.7) + físicas parciales básicas (0.0.8 parcial) + menú dev (0.0.9) están **implementados en código, pendientes de compilación local en Windows**. Siguiente paso: compilar en el PC del propietario y corregir errores reales con el prompt de depuración del documento maestro.
