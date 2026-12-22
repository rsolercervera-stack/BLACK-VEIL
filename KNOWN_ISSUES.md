# KNOWN_ISSUES — BLACK VEIL

Limitaciones y problemas conocidos, con severidad y workaround. Actualizar al resolver (mover a "Resueltos").

## Abiertos

### [MEDIO] MEGA UPDATE 023 sin verificar en editor del dueño (pendiente de compilacion/jugado)

- **Estado:** ABIERTO hasta recompilar y rejugar en el PC del dueño.
- **Detalle:** 023A-D es codigo nuevo sin compilar en este entorno: ensamblajes procedurales de arma (mas piezas), muelle de corredera en `Tick`, colapso de pierna, sonido/HUD nuevos, niebla/exposicion del rango y puerta disparable. Riesgos concretos: includes IWYU, nombres de propiedades del `ExponentialHeightFogComponent`, y aspecto visual en FP (brazos/upgrades) que solo se juzga jugando.
- **Workaround/procedimiento:** `git pull`, recompilar (`BuildEditor.ps1`), regenerar el rango (`bv_generate_training_range.py` modo CREATE: la auditoria exige las etiquetas 023 y reconstruye el mapa via temp), y rejugar `L_TrainingRange -game`. Las texturas reales PolyHaven se importan con `bv_import_textures.py` desde la cache local (no estan en el repo).
- **Relacionado:** el fallback de capsula sin huesos sigue aplicando a 023B hasta importar un humanoide esqueletico (ver issue ALTO de ragdoll).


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


### [MEDIA] Primera beta Session 004: verificacion en PC pendiente (front-end y empaquetado)

- **Estado:** IMPLEMENTADO EN CODIGO, PENDIENTE DE PRIMERA BUILD REAL EN EL PC
  DEL PROPIETARIO. El sandbox de desarrollo no tiene Unreal ni PowerShell:
  el menu/pausa/configuracion C++, el smoke test `-BVSmokeTest` y el
  pipeline `BuildBlackVeilBeta.ps1` solo pueden probarse de verdad en el PC
  Windows (UE 5.4.4 + VS2022). GitHub Actions valida sintaxis PS 5.1 real y
  la logica de empaquetado sin Unreal; no compila el juego.
- **Correcciones de empaquetado ya aplicadas:** eliminado `AnimGraph`
  (modulo solo-editor) del runtime `BlackVeil.Build.cs` — impedia enlazar el
  objetivo Game; `ProjectVersion=0.1.0-beta`; `DirectoriesToAlwaysCook`
  para `/Game/BlackVeil` (assets cargados dinamicamente por C++ y ambos mapas).
- **Notas honestas:** LabPreview restringe el menu/BUILD_INFO al laboratorio
  pero el `.umap` del campo puede viajar fisicamente por la politica de
  coccion completa (nunca se anuncia como Full). Los niveles individuales de
  calidad usan cvars `sg.*` (con guardas de nulidad) y se persisten en el
  slot de ajustes. El temporizador de confirmacion de resolucion usa tiempo
  de mundo: en pausa se reanuda al despausar. Icono del acceso directo: el
  del ejecutable hasta tener icono propio. El objetivo Editor no se compila
  en el comando beta (solo el de juego).
- **Siguiente paso en el PC:** ejecutar el comando unico documentado en
  `Documentation/Build/BETA_WINDOWS.md` (primero LabPreview + `-SmokeTest`
  si se quiere la ruta mas corta) y confirmar menu/pausa/ajustes a mano.

### [RESUELTO EN HOTFIX 014] Test 13 del ejecutor: falso negativo por desempaquetado JSON en PS 5.1

- **Sintoma (PC del propietario):** `TestProcessRunner.ps1` completo: 19/20,
  solo fallaba el test 13 con `recibidos=System.Object[]`; `RunBlackVeil.ps1
  -SelfTest` terminaba con codigo 22 sin mostrar la prueba fallida.
- **Causa raiz exacta:** la prueba hacia
  `@(Get-Content -Raw | ConvertFrom-Json)`. En Windows PowerShell 5.1,
  `ConvertFrom-Json` emite un array JSON raiz como un unico objeto (no
  enumerado), asi que `@()` producia un array anidado de 1 elemento:
  `Count=1 != 10` (fallo) y `-join` imprimia el tipo `System.Object[]`. El
  ejecutor entregaba bien los argumentos; la comparacion nunca corria.
- **Defecto latente adicional:** `Format-BVProcessArgument` no doblaba
  barras invertidas antes de comillas internas (verificado por simulacion
  CRT: corrompia 7/34 casos combinados). Corregido al algoritmo estandar.
- **Prevencion:** test 13 reescrito con round-trip estricto por fichero JSON
  UTF-8 (34 casos + fase .bat sintetica), CI ejecuta la suite completa en
  Windows con Python 3.14, y la consola muestra `[NN/20] ... PASS/FAIL`.

### [RESUELTO EN HOTFIX 015] Build.bat recibia -Project con los flags pegados (quoting cmd.exe /c)

- **Sintoma (primera build real, PC del propietario):** fase 06 del builder
  beta, exit 6 en 0.6 s: UnrealBuildTool `Unable to find project
  'C:\GameDev\BlackVeil\BlackVeil.uproject -WaitMutex -NoHotReload
  -MaxParallelActions=3'`. El .uproject existe; el fallo es de delimitacion.
- **Causa raiz:** sin `/s`, `cmd.exe /c` borra la primera y la **ultima**
  comillas de la orden si esta empieza con comillas. Nuestra cadena manual
  no cerraba comillas exteriores, y la ultima comilla disponible era la que
  cierra `-Project=<ruta>`: cmd la eliminaba y el valor de `-Project`
  absorbía el resto de flags. El mismo defecto latente afectaba a
  BuildEditor/BuildGame/PackageWindows/Setup (forma identica).
- **Por que no lo vio el HOTFIX 014:** su fase .bat terminaba en un argumento
  entrecomillado; quedarse sin su comilla de cierre al final de la cola no
  altera el valor recibido. Faltaba un flag *despues* de un argumento
  entrecomillado para hacerlo visible.
- **Correccion:** generador compartido `/d /s /c ""<bat>" <args>"` en el
  modulo comun + regresion A-D en el SelfTest del empaquetador ejecutando
  las cadenas reales contra cmd.exe real (incluido un control negativo con
  la forma antigua). Verificado ademas por simulacion del strip de cmd y del
  parseo CRT (viejo: 4/7 y 9/11 args fusionados; nuevo: 7/7 y 11/11).
- **Nota de auditoria (sin cambio de codigo):** dependencias de
  `BlackVeil.Build.cs` correctas para lo que usa el codigo nuevo (UMG,
  Slate, SlateCore, Json, EnhancedInput...); el target de juego
  `BlackVeil Win64 Development` es el adecuado; `BuildCookRun` con
  `-cook -stage -pak -archive` cocina con los binarios existentes, por lo
  que el builder ahora garantiza antes el target Editor actualizado.

- **HOTFIX 016 (resuelto en codigo, pendiente de confirmacion por compilacion
  real):** la primera build standalone UE 5.4.4 fallo en C++ con cinco grupos
  (include `InputCore/Types.h` inexistente x3, `GEngine->GameViewportClient`
  inexistente, `EQuitPrivilege::Silent` inexistente x2, local `Pawn` que oculta
  `AController::Pawn` y declaracion `EWindowMode` sin `::Type`). Corregido con
  las APIs reales de 5.4.4 (`InputCoreTypes.h`, `UWorld::GetGameViewport()`,
  `EQuitPreference::Quit` / `FPlatformMisc::RequestExit`, `ControlledPawn`,
  `EWindowMode::Type`) mas includes directos IWYU; validador estatico con 4
  checks de regresion nuevos (79 -> 83). Persiste el riesgo abierto de arriba:
  pueden aparecer errores de compilacion/enlace adicionales (primer enlace,
  cook) que solo la siguiente build del propietario puede confirmar.

- **HOTFIX 018 (crash de runtime corregido en codigo, pendiente de confirmacion
  recompilando):** `FObjectFinder` usado en runtime por los builders de
  presentacion procedural del arma (`FindBasicMesh`) provocaba el assert
  `FObjectFinders can't be used outside of constructors ... Cylinder` al
  equipar en `-game`. Las mallas basicas se resuelven ahora en el constructor
  y se cachean (`ResolveBasicMesh` + fallback `LoadObject`); todos los Finder
  del modulo viven en constructores (sin statics locales) y el validador
  estatico lo vigila (85 checks). Los materiales MI ausentes ya no fallan en
  silencio: Warning con ruta y fallback al material por defecto. Persiste el
  riesgo general de la primera compilacion/enlace/cook completos en el PC.

- **HOTFIX 019 (corregidos en codigo los errores UMG de compilacion):** los
  tres widgets del front-end no compilaban en UE 5.4.4 por (A) `SetIsFocusable`
  inexistente en componentes (-&gt; propiedad `IsFocusable`), (B) colisiones de
  namespaces anonimos en unity build (-&gt; namespaces con nombre por widget +
  renombres en Loading/DeveloperMenu), (C) `AddUObject` en delegados dinamicos
  UMG (-&gt; `AddDynamic` + `UFUNCTION` en los 17 handlers de Settings), (D)
  comillas sin escapar en dos TEXT, (E) local `Slot` que ocultaba
  `UWidget::Slot`, (F) firma `BuildInfoPanel` con punteros crudos por referencia
  (-&gt; `TObjectPtr&`) y (G) `TSharedRef` en Deserialize JSON (-&gt; `TSharedPtr`).
  Validador estatico con 3 checks nuevos (85 -&gt; 88). Pendiente de confirmacion
  recompilando en el PC; pueden quedar errores de enlace/cook de la primera
  build completa.

- **HOTFIX 020 (ultimos errores UMG corregidos en codigo):** tras 019 quedaban
  (A) handlers de CheckBox con `ECheckBoxState` frente al delegado real de
  5.4.4 `(void, bool)` -&gt; firmas `bool bIsChecked`; (B) `ScalabilityNames`
  sin cualificar tras el namespace con nombre -&gt;
  `BVSettingsWidgetPrivate::ScalabilityNames[i]`; (C) asignacion
  `Combo-&gt;IsFocusable = true` invalida en 5.4.4 -&gt; eliminada. Validador
  88 -&gt; 89 checks. Falta la confirmacion recompilando en el PC (posibles
  errores de enlace/cook en la primera build completa).

- **HOTFIX 021 (resuelto):** un comentario `//` insertado a mitad de la llamada
  a `MakeLabel` en BVSettingsWidget.cpp comentaba el resto de la linea
  (argumentos y `);`), provocando C2660/C2146. Comentario movido al final de
  la sentencia; validador con guardia anti-resto-comentado (90 checks).
  Pendiente solo la confirmacion recompilando en el PC y la primera build
  completa (enlace/cook).

- **HOTFIX 022 (input/viewmodel/materiales):** al entrar a partida desde el
  menu el input quedaba en UIOnly con ignore-input (viaje sin restaurar modo
  y BeginPlay sin EnterGameplayMode); corregido en BeginPlay, viaje y
  OnPossess. Viewmodel FP recolocado (hipfire abajo-derecha, ADS alineado a
  la mira; regenerar DAs para aplicar el nuevo offset). Master de superficie
  reparado en origen (default de normal neutra TC_NORMALMAP) y con script
  in-place `bv_repair_material_samplers.py` para los .uasset existentes.
  Validador 90 -> 91 checks. Pendiente de confirmacion jugando en el PC.
