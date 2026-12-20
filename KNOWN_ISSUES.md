# KNOWN_ISSUES — BLACK VEIL

Limitaciones y problemas conocidos, con severidad y workaround. Actualizar al resolver (mover a "Resueltos").

## Abiertos

### [ALTO] Primera compilación UE pendiente: posibles ajustes de API por versión exacta

- **Estado:** ABIERTO (sin compilar todavía en ningún entorno).
- **Detalle:** El C++ está escrito contra APIs habituales de UE 5.4, pero el entorno de escritura no tiene Unreal Engine. En la primera compilación en Windows pueden aparecer diferencias de firma o de semántica en zonas sensibles que solo el compilador confirma: eventos de `UAIPerceptionComponent` (`OnTargetPerceptionUpdated` / `FTargetPerceptionUpdateData`), configuración de sentidos (`ConfigureSense`), `FInputActionValue::GetType()` para el eje Lean, construcción de widgets en C++ (`WidgetTree->ConstructWidget` + slots de `CanvasPanel`), y detalles de `USkeletalMeshComponent` (simulación parcial/ragdoll). Todo ello está implementado de la forma más conservadora posible, pero **ningún punto está verificado por compilador**.
- **Workaround/procedimiento:** compilar con `Tools/Build/BuildEditor.ps1`, guardar el log completo y corregir el primer error raíz (ignorando la cascada) con el prompt de depuración del documento maestro. No desactivar sistemas para "que compile".

### [ALTO] Sin humanoide esquelético importado: ragdoll y animaciones reales no validados

- **Estado:** ABIERTO (asset pendiente, ver `ASSET_REQUIREMENTS.md`).
- **Detalle:** El laboratorio funciona con cápsula (personaje de pruebas sin mesh). El daño localizado y los estados funcionan, pero el **ragdoll esquelético completo**, la simulación parcial real y cualquier AnimBP necesitan: Skeletal Mesh + Skeleton + PhysicsAsset + AnimBP + `UBVRegionProfile` asignado. El fallback cápsula (stumble/inapacitación lógica sin ragdoll) está implementado y logueado; no se presenta como ragdoll.
- **Workaround:** importar un humanoide con licencia compatible (el perfil por defecto del generador cubre la nomenclatura del maniquí estándar de UE) y asignar mesh/PhysicsAsset/AnimBP/perfil en el editor.

### [MEDIO] El generador de contenido Python es defensivo: algunas APIs de editor varían por versión

- **Estado:** ABIERTO hasta ejecutarlo en el editor local.
- **Detalle:** `Tools/Editor/generate_prototype_content.py` crea inputs, DA de armas, perfil de regiones y `L_PhysicsLab`, pero pasos como `value_type` de `InputAction`, mapeos de `InputMappingContext` (asignar modificadores Negate/Swizzle a WASD/Q/E negativos) y la asignación persistente de inputs al BP de jugador pueden requerir ajuste manual según la versión exacta. El script lo registra todo con prefijo `BV_GENERATOR` y deja lista de pasos manuales; además el pawn tiene fallback legacy válido sin esos assets.
- **Pasos manuales probables:** (1) revisar `IMC_BVDefault` (WASD/Q/E), (2) asignar acciones/`IMC` en `BP_BVPlayerCharacter` (Class Defaults) si quieres usar el BP en vez de la clase C++, (3) asignar `DA_BVRegionProfile_Mannequin` a los personajes de laboratorio cuando haya esqueleto.

### [MEDIO] Mirada libre (Alt) parcial

- **Estado:** ABIERTO (mejora planificada).
- **Detalle:** La acción `IA_FreeLook` existe y bloquea ADS mientras se mantiene, pero el desacople total cámara-cuerpo (yaw libre sin girar el pawn) no está implementado todavía. No se anuncia como completo.

### [MEDIO] HUD de estado corporal y objetivos se refrescan por polling (0,25 s)

- **Estado:** ABIERTO (aceptable en prototipo).
- **Detalle:** `UBVHUDWidget` sondea el pawn y el subsistema de misiones 4 veces/segundo para textos de estado/objetivo. Es barato y robusto sin BP, pero la versión final debería usar delegados de eventos. Sin impacto jugable apreciable.

### [BAJO] Consume de stamina dependiente de velocidad real

- **Estado:** ABIERTO (observación de diseño).
- **Detalle:** La stamina drena solo si el sprint es efectivo y hay velocidad; al chocar contra una pared sprintando sin avanzar, el consumo se detiene. Es deliberado para este prototipo; revisable en 0.0.2 al validar en PIE.

### [BAJO] Puertas: escala del mesh fijada en el constructor

- **Estado:** ABIERTO.
- **Detalle:** `ABVDoorActor` fija tamaño del mesh según `DoorWidth/HeightCentimeters` en el constructor; cambiar esas propiedades en un actor ya colocado no reescala automáticamente en el editor. Ajustar escala manualmente si se editan en nivel.

## Resueltos

### [ALTO] Pipeline registraba codigo de salida -1 falso en PowerShell 5.1 (session 003)

- **Estado:** RESUELTO EN CODIGO (session 003); pendiente de confirmacion ejecutando
  `RunBlackVeil.ps1 -SelfTest` en el PC del propietario (Windows PowerShell 5.1).
- **Causa raiz:** `Invoke-BVExternalProcess` usaba `Start-Process -PassThru`, que en
  PS 5.1 devuelve un objeto `Process` sin handle utilizable cuando el hijo ya
  termino: `ExitCode` quedaba inaccesible y el codigo convertia ese vacio en `-1`
  (fases sanas como StaticValidation "fallaban" con -1 pese a stdout OK y exit
  directo 0). El wrapper propagaba ademas ese -1 como si fuera el codigo real.
- **Correccion:** ejecutor unico basado en `System.Diagnostics.Process` (handle
  retenido, lectura de ExitCode antes de Dispose, streams copiados en paralelo a
  ficheros separados, timeouts/heartbeat/cola en vivo) que devuelve un solo objeto
  estructurado; `ExitCode` desconocido = `null`/`UNAVAILABLE`, nunca 0 ni -1.
  Cadena RunBlackVeil->Setup->Diagnose con Native/Pipeline/Diagnostic separados,
  diagnostico aislado por RunId/fase sin falsos positivos de arranque, backups
  reutilizados solo si SHA256+cobertura verifican, y autorregresion real en
  `Tools/Automation/TestProcessRunner.ps1` (20 tests).

### [ALTO] Error de sintaxis PS 5.1: interpolacion "$What:" en strings (HOTFIX 013B)

- **Estado:** RESUELTO EN CODIGO (hotfix 013B). Detectado por el parser real de
  Windows PowerShell 5.1 en el PC del propietario (`SetupVerticalSlice.ps1`
  lineas 344 y 349): en un string expandible, `$What:` se interpreta como
  variable con scope y el parser exige un nombre valido tras `:`. Corregido a
  `${What}:`. Auditoria completa del resto de scripts sin mas casos (sin
  operadores PS7, sin `ArgumentList`, unico fichero no-ASCII con BOM UTF-8).
  Prevencion: `Tools/Validation/ValidatePowerShell.ps1` como puerta previa a
  importar modulos y job `powershell-syntax` (windows-latest, shell:
  powershell) en GitHub Actions.
