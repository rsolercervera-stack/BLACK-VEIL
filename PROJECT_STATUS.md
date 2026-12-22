# PROJECT_STATUS — BLACK VEIL

> Fuente de verdad del estado. Actualizar en cada sesión. Nunca marcar como hecho lo no verificado.

## Estado general

| Campo | Valor |
|---|---|
| Versión del documento de diseño | Directiva maestra v1.0 guardada en `Documentation/Design/MASTER_GAME_DESIGN.md` |
| Versión de desarrollo | Código correspondiente a 0.0.1–0.0.9 + bases de 0.2/0.3/0.4/0.8 escritas; **hito formal vigente: compilar en Windows para cerrar 0.0.1 y avanzar a 0.1.0** |
| Motor objetivo | Unreal Engine 5.4 (ver `Documentation/ENGINE_VERSION.md`) |
| Última tarea realizada | Sesión 1 (2026-12-20): fundación UE5 completa + sistemas centrales en C++ + herramientas Windows + documentación, desde un repo casi vacío |
| Última compilación UE comprobada | **Ninguna todavía** — este entorno es Linux sin Unreal Engine. Pendiente: `Tools/Build/BuildEditor.ps1` en el PC del propietario |
| Última prueba ejecutada | Validador estático Python: OK estructural (69 comprobaciones, 0 fallos). Pruebas de automatización UE escritas pero **no ejecutadas** |
| Bloqueos | (1) Sin motor/compilador UE en el entorno de escritura → compilación/PIE pendientes en Windows. (2) Sin humanoide esquelético importado → ragdoll/animación real pendientes de asset con licencia |

## Funcionalidades por sistema (estado honesto)

| Sistema | Estado | Notas |
|---|---|---|
| Fundación del proyecto (uproject/targets/módulos/config) | [IMPLEMENTADO SIN VALIDAR] | Falta primera compilación UBT/UHT |
| GameMode/PlayerController/GameInstance/GameState/PlayerState | [IMPLEMENTADO SIN VALIDAR] | HUD y pausa en código; menú principal completo es fase 0.8 |
| Movimiento FPS (walk/sprint/crouch/prone/salto/lean/vault ligero) | [IMPLEMENTADO SIN VALIDAR] | Prone sobre crouch nativo con chequeo de espacio; validar en PIE |
| Cámara FPS procedimental | [IMPLEMENTADO SIN VALIDAR] | FOV/bob/aterrizaje/lean/shake/ADS por código |
| Enhanced Input | [IMPLEMENTADO SIN VALIDAR] | Assets los genera el script Python en el editor local; fallback legacy funcional por diseño |
| Armas (VXR-4/P-17 y sistema modular) | [IMPLEMENTADO SIN VALIDAR] | Hitscan desde cámara; sin meshes/sonidos finales todavía |
| Daño localizado por regiones | [IMPLEMENTADO SIN VALIDAR] | Lógica pura + tests escritos; ejecución UE pendiente |
| Reacciones físicas fase 1 (ragdoll) | [IMPLEMENTADO SIN VALIDAR] | Requiere SkeletalMesh+PhysicsAsset para validar de verdad |
| Físicas parciales (fase 2, brazos) | [IMPLEMENTADO SIN VALIDAR] | Equilibrio/active-ragdoll: fases 3–5 pendientes |
| Laboratorio L_PhysicsLab | [EN DESARROLLO] | Generador Python escrito; el mapa se crea al ejecutar el generador en el editor local |
| Menú dev F1 | [IMPLEMENTADO SIN VALIDAR] | UI construida en C++; métricas GPU/render = N/D hasta Insights |
| IA (percepción/moral/estados) | [IMPLEMENTADO SIN VALIDAR] | Base funcional; Behavior Trees/patrullas/smarts pendientes de fase 0.2 |
| Escuadra (órdenes básicas) | [IMPLEMENTADO SIN VALIDAR] | Ciclo Tab de prototipo; menú radial es fase 0.3 |
| Interacción (puertas/objetos) | [IMPLEMENTADO SIN VALIDAR] | Interfaz + puerta con bisagra; más props en 0.4 |
| Misiones (subsistema por datos) | [IMPLEMENTADO SIN VALIDAR] | Sin contenido de misión jugable todavía (0.6) |
| Guardado/checkpoints | [IMPLEMENTADO SIN VALIDAR] | Slots rotativos + snapshot de misión; UI de slots es 0.8 |
| Ajustes (gráficos/controles/audio/accesibilidad) | [IMPLEMENTADO SIN VALIDAR] | Struct + aplicación + resolución confirmable; pantalla completa de opciones es 0.8 |
| HUD | [IMPLEMENTADO SIN VALIDAR] | Construido en C++ sin BP; sin barra de vida central (por diseño) |
| Animaciones (assets/ABP) | [PENDIENTE] | Contrato C++ listo (`UBVCharacterAnimInstance`); assets pendientes de humanoide |
| Sonido/música | [PENDIENTE] | Hooks (fire/reload/impact/surface) listos; assets en `ASSET_REQUIREMENTS.md` |
| Mansión, campaña jugable y acabado audiovisual | [PENDIENTE] | Fases 0.5/0.6/0.7 |

## Compilacion y pruebas de esta sesión

- Compilación UE ejecutada: **No** (sin Unreal Engine en este entorno Linux). Configuración/plataforma objetivo: Win64 Development (editor y juego), pendiente en Windows 11 + UE 5.4 + VS2022.
- Validador estático `python3 Tools/Validation/validate_project.py`: ejecutado en esta sesión; resultado en el informe de sesión (debe ser OK estructural; no equivale a compilar).
- Pruebas de automatización UE (`BLACK VEIL.Damage.*`, `BLACK VEIL.Inventory.*`, `BLACK VEIL.AI.*`): escritas, **no ejecutadas**.
- CI: workflow de validación estática añadido (`.github/workflows/validate.yml`); ejecución en GitHub pendiente del primer push.

## Recursos artísticos

- Utilizados: solo primitivas del motor (`/Engine/BasicShapes/Cube`) en código/generador y layout C++ de UI. Nada descargado.
- Ausentes: ver `ASSET_REQUIREMENTS.md` (humanoide, animaciones, armas, materiales, sonido…).

## Errores conocidos y limitaciones

Ver `KNOWN_ISSUES.md` (incluye riesgos de API a confirmar en la primera compilación, p. ej. firmas exactas de percepción/animación en UE 5.4, limitaciones del generador Python y del fallback cápsula).

## Acciones para el propietario (siguiente paso, en orden)

```powershell
# 1) En tu PC Windows (UE 5.4 + VS2022 instalados):
.\Tools\Setup\SetupProject.ps1
.\Tools\Build\BuildEditor.ps1
#    Si falla: guarda el log completo (Tools\Logs\build-editor.log) y tráelo al agente.

# 2) Si compila:
.\Tools\Editor\GeneratePrototypeContent.ps1
.\Tools\Testing\RunTests.ps1
#    Abre BlackVeil.uproject -> Play en L_PhysicsLab -> F1 para el laboratorio.
```

## Próximo objetivo recomendado

Cerrar **0.0.1** con la primera compilación real en Windows (corrigiendo errores por orden de aparición) y validar 0.0.2–0.0.4 en PIE en el laboratorio, antes de importar el humanoide y validar ragdoll (0.0.7).

## Migración UE 5.4.4 (U0–U1, desde el prototipo web)

- **U0 (hecho)**: auditoría completa en `docs/PORTING_MAP.md`; 19 JSON de datos portados a `Content/BlackVeil/Data/`; plugins Niagara/MetaSound/CommonUI; Virtual Textures; scripts `Scripts/*.ps1`.
- **U1 (hecho, compilación VERDE del propietario en UE 5.4.4)**: `UBVWeaponDataSubsystem` (loader JSON + `Data.Reload`), `UBVPoolSubsystem`, benchmark CSV (`Benchmark.Run`), scalability @0–@4, scripts de build fijados a 5.4. La web pasó a `legacy-web/` tras esa compilación.
- **U2 (escrito; primera compilación del propietario con errores de firmas API 5.4.4 en 4 archivos, corregidos en hotfix — recompilar)**: capa JSON completa sobre el sistema de armas existente — roster de 11 (8 de fuego + cuchillo + frag + smoke) data-driven, daño por perfil/zona, spread/bloom web, retroceso por patrón con recuperación, pellets, burst, recarga por cartucho, accesorios montables con mods, granadas con física/fusible y melee con arco/backstab, cuerpo visible al mirar abajo, canal `Weapon`, IK Rig, tests `BLACK VEIL.Weapons.*` y `Data.TTK`. Detalle y huecos honestos en `docs/PORTING_MAP.md` §15.
- **Pendiente en el PC del propietario**: descartar las rehacturas locales de los 4 archivos del hotfix si existen en su clon (el arreglo ya está en la rama), `git pull`, `Scripts\Build.ps1` (esperado: exit 0; si falla, pegar `Tools\Logs\build-editor.log`), después `Scripts\Test.ps1` / Automation `BLACK VEIL.Weapons.*`, probar en PIE (slot 1 ak47 → rueda de armas hasta frag/smoke/knife; `Data.TTK` en consola) y dar el OK para U3.
