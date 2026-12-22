# CHANGELOG — BLACK VEIL

Formato: cambios reales por versión (sin fechas de finalización falsas). Las entradas describen código presente en el repositorio; la compilación UE se anota aparte cuando exista.

## [Sin publicar] — MEGA UPDATE 023 (2026-12-21): slice vertical tactico

Transformacion del prototipo a vertical slice tactica (presentacion MW / Ready or Not) dentro de lo que permite la generacion procedural C++/Python. Bloques: A) armas tacticas + brazos FP + gunplay; B) reacciones de impacto; C) killhouse nocturno; D) HUD militar.

### A) Armas tacticas, brazos FP y gunplay

- Fusiles: receiver dividido upper/lower (upper metal oscuro mate), carrier/bolt y charging handle **reciprocos**, handguard segmentado con huecos de refrigeracion, dientes de rail Picatinny, anillas de flash-hider ranurado, cargador STANAG curvo de 3 segmentos, mira holo con poste y **punto rojo emisivo** (`MI_BV_RedDot`). Pistola: corredera reciproca con estrías, nervaduras de grip y miras de 3 puntos emisivos (`MI_BV_SightDot`).
- Brazos FP: antebrazos con funda tactica de dos segmentos, manos con guante y dedos agarrando grip/handguard/apoyo. `OnlyOwnerSee=true`; al soltar el arma desaparecen (no simulan ni quedan flotando).
- Retroceso dinamico: muelle visual corredera/bolt al disparar (viaja atras y recupera elastico), kick de camara sutil solo para el tirador local (`AddHitReaction(0.10)`, respeta el toggle de shake), flash con luz dinamica existente (4500, ~0.055 s). ADS: FOV 90 -> **75** (antes 55) con la interpolacion existente.

### B) Fisicas de impacto y reacciones

- **Piernas**: impactos en muslo/rodilla/pantorrilla/pie con ReducedFunction o peor entran en **fisica parcial bajo el hueso impactado** (colapso de rodilla); si la region queda incapacitada, el cuerpo cae (launch corto) al estado Incapacitated. El ragdoll completo sigue llegando si el estado global es mayor. Brazos: la perdida de grip ya soltaba el arma (cableado 017, verificado, sin cambios).
- Impacto por superficie: flash diferenciado (chispas tensas en metal, polvo lento en hormigon/piedra, virutas calidas en madera, frio en cristal: escala, color de luz, intensidad y duracion distinta) y sonido por material (assets `S_BV_ImpactMetal/Concrete/Wood/Glass` si existen; si no, impacto general con pitch por superficie 1.5/0.75/1.05/1.8).

### C) Entorno PBR / killhouse

- `bv_generate_training_range.py`: blanco de acero reactivo + franja a **50 m**, 3 bidones metalicos de fisica (VOLABLES como cobertura), apron de asfalto en el puesto y margenes de grava. Iluminacion nocturna tactica: SkyLight 0.55 -> 0.18, puntos rebalanceados, **ExponentialHeightFog** (0.01, frio) y **PostProcessVolume** (exposicion -0.35, viñeta 0.4, grano 0.12; cada propiedad con safe-write).
- La auditoria del rango exige `BV_Target_50m` y `BV_Range_NightFog`: los mapas anteriores a 023 fallan la verificacion y se regeneran solos (via temp auditado).
- Puerta: `ABVDoorActor` implementa `IBVDamageableInterface` — **disparar la puerta la abre** (F sigue funcionando).
- Texturas: el pipeline de 36 mapas (12 sets PolyHaven CC0 x D/N/R) ya cubre todos los sets del encargo (`bv_import_textures.py` + preferencia PH en `bv_generate_materials.py`) y se ejecuta en el PC del dueño desde su cache local; en este sandbox no existen los ficheros (segun la regla de no descargas no autorizadas). Tiling UV por superficie (1-24 segun tamaño, densidad de texel) documentado en el generador.

### D) HUD militar tactico

- **Barra de cargador segmentada** (una celda por bala, verde tactico, ambar al <=25%, vacias tenues) sobre el contador `30 / 120`; nuevo `UBVWeaponComponent::GetMagazineSize()`.
- **Pictograma de postura** abajo-izquierda (muñeco que se inclina/agacha/tiende segun gait) junto al texto en español existente.
- Hitmarker angular **blanco apagado 0.15 s** + **tick de confirmacion 2D** (pitch 1.9) via `OnHitConfirmedNative`.
- Crosshair dinamico: **bloom por disparo** (`HeatBloom` decae en `TickComponent`) que abre el spread ~0.6 s, y **apretado en ADS** (factor 0.18 via nuevo `UBVCameraComponent::IsAiming()`).

### Validacion

- **Validador: 91 -> 96** (+5 guards 023). En sandbox: solo falla el conocido de 32 punteros LFS sin descargar. Sin compilacion UE en este entorno: la evidencia de compilacion/juego sigue siendo del PC del dueño (pasos en el informe de entrega).

## [Sin publicar] — HOTFIX 022 (2026-12-21): input al entrar a partida, viewmodel FP y sampler de normales

El juego ya compilaba y arrancaba L_TrainingRange con el menu de teclado funcionando, pero al entrar el PlayerController mantenia el input en modo UI y las armas se veian como bloques.

### A) Foco de entrada (critico)

`RequestTravelToMap` retiraba los widgets del menu pero nunca restauraba el modo de entrada ni limpiaba `SetIgnoreMove/LookInput(true)` de `ShowMainMenu`, y el `BeginPlay` del mundo destino (partida tras viaje, menu omitido) tampoco llamaba a `EnterGameplayMode`. Resultado: WASD/raton/disparo bloqueados.

- `BeginPlay`: si no se muestra el menu principal (inicio directo, PIE, post-viaje), `EnterGameplayMode()` inmediato (GameOnly, cursor oculto, ignore-input limpio, HUD visible).
- `RequestTravelToMap`: al pulsar Jugar/Lab/Training, `FInputModeGameOnly` + cursor oculto + ignore-input limpio al instante (la pantalla de carga es HitTestInvisible); eliminados los `SetIgnore(true)` de la cuenta atras del viaje.
- Nuevo `ABVPlayerController::OnPossess`: poseer fuera de menus = input de gameplay (cubre el orden BeginPlay/possess en PIE). El registro del MappingContext ya existia en `SetupPlayerInputComponent` del personaje con prioridad 0 y poseer lo dispara.

### B) Viewmodel FP

- Default `ViewmodelLocation` (24,-16,-18) -> **(38,+16,-17)**: lado derecho inferior y silueta completa delante de la camara (antes el stock quedaba a -9 cm, detras del near plane, y el arma a la izquierda tapando el centro).
- `UpdateViewmodelTransform`: nuevo blend ADS (`AimBlendAmount`) que recentra el arma en la linea de mira (Y->0, Z=-8 fusiles / -5 pistolas) y amortigua el sway al apuntar. Receiver mas fino (0.058x0.078) y stock mas corto.
- `bv_generate_data_assets.py` escribe `viewmodel_location` explicitamente: los DA existentes conservan el valor horneado hasta regenerarlos.

### C) Material maestro (sampler de normales)

`M_BV_MasterSurface` fallaba con "Sampler type is Normal, should be Color for DefaultTexture": el parametro NormalMap tenia sampler Normal **sin textura por defecto**.

- `bv_generate_materials.py`: `ensure_flat_normal_texture()` crea/importa una textura normal neutra (128,128,255, TC_NORMALMAP, sRGB off) y `texture_param` la asigna como default de todo parametro de normales sin textura.
- Nuevo `Tools/Editor/bv_repair_material_samplers.py`: repara los masters ya generados **in situ** (asigna la textura plana + SAMPLERTYPE_NORMAL al parametro NormalMap, recompila y guarda) sin tocar las instancias MI.
- **Validador:** +1 check (default de normal neutra + script presente). Total 90 -> 91.

## [Sin publicar] — HOTFIX 021 (2026-12-21): comentario a mitad de sentencia en BVSettingsWidget (C2660/C2146)

Ultimo error de compilacion del propietario: `MakeLabel` "no acepta 3 argumentos" y cascada de sintaxis en la linea siguiente. Causa: el propio HOTFIX 020 inserto el comentario `// HOTFIX 020: ...` **entre** `ScalabilityNames[i]` y el resto de argumentos; todo lo demas de la linea (incluidos `, 14, ...` y el `);` de cierre) quedo comentado. Corregido moviendo el comentario al final de la sentencia, tras el `);`. La llamada vuelve a tener sus 8 argumentos (`Page, Name, Text, FontSize, Color, X, Y, Width`) segun la firma real de `MakeLabel`. Auditoria del modulo: ningun otro comentario HOTFIX estaba a mitad de sentencia.

**Validador:** +1 check (ningun `//` con parentesis abiertos y `);` en el texto comentado). Total 89 -> 90.

## [Sin publicar] — HOTFIX 020 (2026-12-21): ultimos 3 errores de compilacion en BVSettingsWidget

La recompilacion del propietario tras HOTFIX 019 dejo solo tres errores, todos en Settings:

- **A (C2664) delegados de UCheckBox:** en UE 5.4.4 `OnCheckStateChanged` es `TBaseDynamicMulticastDelegate<..., void, bool>`; los 6 handlers (`OnVSyncChanged`, `OnInvertYChanged`, `OnHeadBobChanged`, `OnShakeChanged`, `OnReduceShakeChanged`, `OnFpsCounterChanged`) pasan de `ECheckBoxState State` a `bool bIsChecked` en header y .cpp, con los cuerpos usando el bool directamente (`WorkingCopy.bVSync = bIsChecked;`...). `SetIsChecked(bool)` ya era correcto.
- **B (C2065/C2660) `ScalabilityNames`:** el array de 9 nombres de grupo SI existia (namespace, linea 125) pero el HOTFIX 019 lo dejo sin cualificar tras renombrar el namespace anonimo; el uso en el bucle de etiquetas va ahora como `BVSettingsWidgetPrivate::ScalabilityNames[i]`. La llamada a `MakeLabel` ya coincidia con la firma real (con parametro Name); no se toca. Auditoria: ningun otro simbolo del namespace quedo sin cualificar en los tres widgets.
- **C (C2659) asignacion en linea 290:** eliminada la asignacion `Combo->IsFocusable = true;` de `MakeRowCombo` (en 5.4.4 eso es asignar a una funcion en UComboBoxString); el foco de los controles hijos queda en los defaults de UMG y el foco del panel se gestiona a nivel UserWidget. Las asignaciones de Button/CheckBox/Slider compilaban y se conservan.
- **Validador:** +1 check (BVSettingsWidget.h sin ECheckBoxState en codigo). Total 88 -> 89. Pendiente de confirmacion recompilando en el PC.

## [Sin publicar] — HOTFIX 019 (2026-12-21): errores de compilacion UMG en UE 5.4.4 (A-G)

La compilacion del editor (`BlackVeilEditor Win64 Development`) fallo en los tres widgets del front-end con siete grupos de errores. Sin cambios de gameplay, armas, fisicas, assets ni mapas.

### Correcciones por grupo

- **A (C2039) `SetIsFocusable` en componentes:** UButton/UCheckBox/UComboBoxString/USlider no tienen ese metodo en 5.4.4. Las 7 llamadas (MainMenu x2, PauseMenu x1, Settings x4) pasan a la propiedad `IsFocusable = true`.
- **B (C2374) redefiniciones en unity build:** las constantes `Bv*` y helpers (`ConfigureSlot`, `StyleButton`...) vivian en namespaces anonimos identicos en Main/Pause/Settings y colisionaban al fusionar UBT las unidades. Ahora cada widget tiene su namespace con nombre (`BVMainMenuWidgetPrivate`, `BVPauseMenuWidgetPrivate`, `BVSettingsWidgetPrivate`) y los usos externos van cualificados. Extras de la misma clase: helpers de Loading renombrados (`ConfigureLoadingFullSlot/CenteredSlot`, colisionaban con Settings) y `GetDevTools` de BVDeveloperMenuWidget renombrado a `GetDevToolsForWidget` (mismo nombre que el de BVPlayerController).
- **C (C2039) `AddUObject` en delegados dinamicos UMG:** los 17 bindings de combo/checkbox/slider de Settings pasan a `AddDynamic` y sus 17 handlers llevan ahora `UFUNCTION()` en el header. Firmas reales de 5.4.4 conservadas (`FString+ESelectInfo::Type`, `ECheckBoxState`, `float`); el `AddUObject` del subsistema de ajustes (delegado no dinamico) se mantiene.
- **D (C3688/C2660) comillas sin escapar:** `"AUTO"` en BVSettingsWidget y `"Operacion Medianoche"` en BVMainMenuWidget escapadas como `\"`.
- **E (C4458) sombra `Slot`:** la local de BVMainMenuWidget pasa a `CanvasSlot`.
- **F (C2664) `BuildInfoPanel`:** la firma pasa a `TObjectPtr<UCanvasPanel>&` / `TObjectPtr<UButton>&` (los llamantes pasan miembros TObjectPtr); header y .cpp.
- **G (C2672/C2248) JSON:** `TSharedRef<FJsonObject> Root` -> `TSharedPtr<FJsonObject> Root` (Deserialize toma `TSharedPtr&` y solo TSharedPtr tiene `IsValid()`).

### Validador estatico

Nuevo grupo `[UMG / unity build (HOTFIX 019)]` (3 checks): sin `->SetIsFocusable()`, sin `AddUObject` en delegados dinamicos UMG, sin simbolos duplicados en namespaces anonimos entre ficheros. Total 85 -> 88. Esto no sustituye la compilacion real en el PC: la prueba es recompilar `BlackVeilEditor`/`BlackVeil` tras actualizar.

## [Sin publicar] — HOTFIX 018 (2026-12-21): crash en runtime por FObjectFinder fuera de constructores

El propietario ejecuto el editor en modo `-game` con una DLL anterior a los menus nuevos y el juego crasheo al equipar: assert `FObjectFinders can't be used outside of constructors to find /Engine/BasicShapes/Cylinder.Cylinder` (`UObjectGlobals.cpp:4576`), justo despues de cargar los DA de armas. Sin HOTFIX 017 en la rama (HEAD era HOTFIX 016); nada de 017 se revierte porque no hay commits suyos aqui.

### Causa raiz (reconstruida desde el codigo)

`ABVWeaponBase::BuildProceduralPresentation()` y las siluetas corren en **runtime** (al equipar via `SetWeaponDefinition`/`BeginPlay`) y llamaban al helper `FindBasicMesh()`, que construia un `ConstructorHelpers::FObjectFinder`. FObjectFinder solo es legal dentro de un constructor; la primera busqueda en runtime era Cylinder tras los logs `using real DA assets`. La llamada del constructor (Cone) era legal y por eso el crash apuntaba a Cylinder. Ademas habia `static FObjectFinder` locales en constructores de `BVDevActors` (x3, uno duplicaba el include), `BVInteractableActor` y `BVImpactFlashActor`: legales pero fragiles (inicializacion statica en el primer uso).

### Corregido

- `BVWeaponBase`: el constructor resuelve Cube/Cylinder/Sphere/Cone con FObjectFinder **una sola vez** y los cachea en `UPROPERTY(Transient)` (CachedCubeMesh/CachedCylinderMesh/CachedSphereMesh/CachedConeMesh); esto ademas registra las mallas como dependencias de cook. Los builders en runtime usan `ResolveBasicMesh(cached, path)`: cache primero, `LoadObject` como fallback legal en runtime. Helper `FindBasicMesh` eliminado. Warning en log si alguna malla basica no existe.
- `BVDevActors`, `BVInteractableActor`, `BVImpactFlashActor`: FObjectFinder como locales de constructor (sin `static`); include duplicado de `ConstructorHelpers.h` eliminado en `BVDevActors.cpp`.
- Materiales: `ApplyPresentationMaterials()` y la placa del training target ya eran null-checkeados con fallback al material por defecto (nunca crashean); ahora registran un Warning claro con la ruta cuando falta una instancia MI (regenerar con `Tools/Editor/bv_generate_materials.py`; el fallo de materiales master de la DLL del 12/20 era anterior al fix del generador `85023b4`).
- **Validador estatico**: nuevo grupo `[sin FObjectFinder fuera de constructores (HOTFIX 018)]` — prohibe FObjectFinder/FClassFinder static locales y exige que todo Finder viva dentro del cuerpo de un constructor real (con controles: constructor OK, runtime detectado, static detectado, comentario ignorado). Total 83 -> 85 comprobaciones. Sigue sin ser una compilacion: la prueba es recompilar el DLL de editor y repetir el comando `-game`.

## [Sin publicar] — HOTFIX 016 (2026-12-21): compatibilidad C++ con UE 5.4.4 (primera build standalone)

El propietario instalo el HOTFIX 015 y la primera compilacion real `BlackVeil Win64 Development` avanzo hasta compilar C++ (18 acciones UBT). MSVC fallo con cinco grupos de errores, todos de compatibilidad de API/cabeceras con UE 5.4.4 escritos en la Session 004. HOTFIX 013/013B/014/015 intactos.

### Errores y correcciones

- **`InputCore/Types.h` no existe (C1083 fatal x3)** en `BVMainMenuWidget.cpp`, `BVPauseMenuWidget.cpp` y `BVSettingsWidget.cpp`. Sustituido por la cabecera publica real de 5.4.4: `"InputCoreTypes.h"`. Al ser fatal, ocultaba cualquier error posterior de esas unidades.
- **`GEngine->GameViewportClient` no es miembro de `UEngine` en 5.4.4 (C2039)** en `ABVPlayerController::ShouldSkipFrontEnd`. Sustituido por `GetWorld()->GetGameViewport()` con chequeo nulo del mundo: seguro en PIE, standalone, viajes de mapa y contextos NullRHI (el viewport puede no existir; nunca se asume exito).
- **`EQuitPrivilege::Silent` no existe en 5.4.4 (C2653/C2065 x2)**. Salida pedida por el jugador (menu/pausa): firma real `UKismetSystemLibrary::QuitGame(this, this, EQuitPreference::Quit, false)`. Salida automatica del smoke test: `FPlatformMisc::RequestExit(false)` tras escribir y registrar el informe JSON (el runner lee el veredicto real del informe; sin taskkill, sin abort).
- **Local `Pawn` oculta `AController::Pawn` (C4458)** en `SmokePoll`. Renombrado a `ControlledPawn` en su ambito exacto; sin pragmas ni cambios de nivel de warnings.
- **`EWindowMode RequestedMode` invalido (C2882/C2146/C2065)**: en 5.4 `EWindowMode` es un namespace y el enum es `EWindowMode::Type`. Declaracion corregida; los enumeradores (`Windowed`/`WindowedFullscreen`/`Fullscreen`) y la llamada a `SetFullscreenMode(EWindowMode::Type)` quedan intactos.

### Auditoria preventiva (widgets enmascarados por el C1083)

- Includes directos (IWYU) anadidos donde el codigo nuevo los necesitaba: `Engine/World.h` + `HAL/PlatformMisc.h` (controlador), `Misc/Parse.h` (`FParse::Param` en el GameInstance) y `Components/CheckBox.h` + `Components/ComboBoxString.h` en `BVSettingsWidget.h` (tipos `ECheckBoxState`/`ESelectInfo::Type` en declaraciones de handlers; los handlers de combo/slider/checkbox se enlazan con `AddUObject`, sin necesidad de `UFUNCTION`).
- Verificado contra la API 5.4.4 sin cambios: `WidgetTree->ConstructWidget<T>(StaticClass, FName)`, slots de canvas (`SetAnchors/SetAlignment/SetPosition/SetSize/SetAutoSize`), `FSlateBrush` con `ESlateBrushDrawType::Box` en `UButton::WidgetStyle`, `FSlateFontInfo` via `GetFont/SetFont`, `SetColorAndOpacity(FSlateColor)`, `SetVisibility`, `SetJustification`, `ScrollBox`/`SizeBox`, foco con `SetKeyboardFocus(TakeWidget())`, delegados `OnClicked` con `AddDynamic`+`UFUNCTION`, overrides `NativeOnInitialized/NativeConstruct/NativeTick/NativeOnKeyDown`, JSON con `Dom/JsonObject.h` + `Serialization/JsonSerializer.h`, `LoadPackage` y `GetTimeSeconds` del mundo. `BVLoadingWidget` limpio; `BVHUDWidget` ya compilaba en el PC.
- `BlackVeil.Build.cs` revisado: Core/CoreUObject/Engine/InputCore/EnhancedInput/UMG/Slate/SlateCore (publicos), Json (privado); sin dependencias solo-editor en runtime. Sin cambios.
- **Validador estatico**: nuevo grupo `[C++ UE 5.4.4 API (HOTFIX 016)]` con 4 checks (include inexistente, miembro de viewport inexistente, `EQuitPrivilege`, declaracion `EWindowMode` sin `::Type`), ignorando comentarios para evitar falsos positivos. Total: 83 comprobaciones (79 anteriores intactas). La validacion estatica NO es una compilacion: la prueba real es la siguiente build en el PC del propietario.

## [Sin publicar] — HOTFIX 015 (2026-12-21): quoting de cmd.exe en la construccion de la beta

Primera build real en el PC del propietario (tras 20/20 del ejecutor y 19/19 del empaquetador): fase 06 fallaba con `Unable to find project 'C:\GameDev\BlackVeil\BlackVeil.uproject -WaitMutex -NoHotReload -MaxParallelActions=3'`. El proyecto existia; lo roto era la delimitacion de la linea `cmd.exe /c`.

### Causa raiz

Sin `/s`, `cmd.exe /c` elimina la **primera y la ultima** comillas de una orden que empieza con comillas. La forma manual `'/c ""<bat>" ... "-Project=<ruta>" -WaitMutex ...'` no llevaba comilla exterior de cierre, asi que la ultima comilla de la cadena era la que cierra `-Project=...`: cmd se la comia y `-Project` absorbia todos los flags siguientes. El test sintetico del HOTFIX 014 no lo detectaba porque su ultimo argumento entrecomillado era el ultimo de la cola (perder su comilla de cierre no cambia el valor).

### Corregido

- Generador compartido `Get-BVCmdBatchRawArguments` en el modulo comun: emite `/d /s /c ""<bat>" <args>"` (sin stripping; comillas exteriores cerradas). Builders de produccion `Get-BVBuildBatRawArguments` y `Get-BVRunUatCookRawArguments`.
- Migrados todos los sitios: `BuildBlackVeilBeta.ps1` (build + cook), `SetupVerticalSlice.ps1`, `Tools/Build/BuildEditor.ps1`, `Tools/Build/BuildGame.ps1`, `Tools/Packaging/PackageWindows.ps1` (conserva su `-build`) y `Tools/Build/GenerateProjectFiles.ps1` (de `&` + `$LASTEXITCODE` al ejecutor compartido).
- Regresion permanente en `TestBlackVeilBeta.ps1 -SelfTest` (checks A-D): los builders reales se ejecutan a traves de cmd.exe real contra .bat sinteticos en rutas con espacios que reenvian `%*` a un eco Python; se comparan numero/orden/valor exactos. El check D usa la forma antigua defectuosa como control negativo (debe ser detectada como fusion).
- Puerta de frescura del target Editor antes de cocinar (`Test-BVEditorTargetFresh`): si los binarios del Editor van por detras de las fuentes (p. ej. tras los cambios C++ de la Session 004), se compila `BlackVeilEditor` antes del cook; con `-PackageOnly` se falla con instrucciones en vez de cocinar con modulos stale.
- Diagnostico beta: categoria `PROJECT_ARGUMENT_MALFORMED` (con `Stage/Cause/ProjectPath`) cuando un `-Project` llega con flags pegados; nuevas categorias UBT/UAT (`PROYECTO_NO_ENCONTRADO`, `COMPILACION_UBT`, `ARGUMENTO_INVALIDO`, `UAT_SALIDA_DISTINTA_DE_CERO`).

## [Sin publicar] — HOTFIX 014 (2026-12-21): correccion final del ejecutor de procesos (test 13)

Motivo: en el PC del propietario, `TestProcessRunner.ps1` completo daba 19/20 (fallaba el test 13 de round-trip de argumentos) y `RunBlackVeil.ps1 -SelfTest` salia con 22 sin mostrar que prueba fallaba.

### Causa raiz (verificada en codigo)

- **La prueba, no el ejecutor**: en PowerShell 5.1, `ConvertFrom-Json` emite un array JSON de nivel superior como un solo objeto de pipeline; `@(ConvertFrom-Json)` lo envolvia en un array anidado (`Count=1`) y al hacer `-join` se imprimia `System.Object[]`. El ejecutor habia entregado los 10 argumentos correctamente; la comparacion nunca se ejecutaba.
- **Ademas, un defecto latente del ejecutor**: `Format-BVProcessArgument` no doblaba las barras invertidas previas a una comilla interna, corrupto para combinaciones barra+comilla (demostrado con simulacion de la CRT: 7/34 casos mal). Corregido con el algoritmo estandar de Windows (el mismo de `subprocess.list2cmdline`).

### Corregido

- Test 13 reescrito: hijo Python escribe `sys.argv` a JSON UTF-8 en fichero; lectura explicita UTF-8 con desempaquetado determinista y comparacion ordinal estricta (numero, orden, tipos, longitudes, primer caracter diferente, argumento vacio) sobre 34 casos; segunda fase con un `.bat` sintetico en ruta con espacios que reproduce la construccion `cmd.exe /c` real de BuildGame/Setup/beta (sin Unreal).
- Test 11 sin flooding de consola (`-NoTail`): volumen completo conservado en ficheros (~2 MB/stream) y resumen `stdoutBytes/stderrBytes/Duration/Deadlock`.
- Consola numerada `[NN/20] ... PASS/FAIL` con detalle; `RunBlackVeil.ps1 -SelfTest` vuelca el veredicto por prueba en la consola principal. Informes TXT/JSON sin cambios de formato.
- CI (windows-latest, PS 5.1, Python 3.14): suite **completa** del runner (antes solo `-Fast`, que ocultaba el test 13) + resumen del informe en el job summary.

## [Sin publicar] — Sesión 004 (2026-12-20): primera beta ejecutable de Windows

Entorno de escritura sin Unreal: compilacion/empaquetado UE **pendientes de ejecutar en el PC del propietario** con el comando unico nuevo. Validacion aqui: estatica del repo + sintaxis PowerShell 5.1 real en GitHub Actions (windows-latest) + tests de logica de empaquetado sin Unreal en CI.

### Anadido

- `Tools/Automation/BuildBlackVeilBeta.ps1`: build de la beta en un comando (Build.bat objetivo Game + RunUAT BuildCookRun -cook -stage -pak -archive en staging, verificacion, promocion a Current conservando Previous, BUILD_INFO/CHANGELOG generados, acceso directo opcional, perfiles Full/LabPreview explicitos, -Resume/-VerifyOnly/-DiagnoseOnly/-DryRun/-SelfTest).
- `Tools/Automation/TestBlackVeilBeta.ps1`: verificacion del paquete (exe, Binaries, Engine, Paks, BUILD_INFO, mapas dentro del .pak via UnrealPak), smoke test del ejecutable empaquetado con checkpoints reales (`-BVSmokeTest`) y `-SelfTest` de logica sin Unreal.
- Front-end C++ completo: menu principal (JUGAR segun mapa incluido, CAMPAÑA/OPERACIÓN MEDIANOCHE como proximamente), pausa con confirmaciones, panel de configuracion funcional compartido (resolucion con confirmacion/reversion, modos de ventana, preajustes + calidad individual sg.*, FOV, sensibilidades, volumenes reales, contador FPS), pantalla de carga sin porcentajes falsos.
- `Documentation/Build/BETA_WINDOWS.md`: guia de generacion, perfiles, logs y recuperacion.

### Corregido

- `AnimGraph` (solo editor) fuera del modulo runtime: el objetivo Game no puede enlazarlo. `ProjectVersion=0.1.0-beta`. `DirectoriesToAlwaysCook=/Game/BlackVeil` para assets dinamicos y mapas.
- Ajustes: `WindowMode` explicito, `FieldOfView` aplicado a camara, volumen de efectos aplicado en cada sonido de arma, volumen general via `au.MasterVolume`, contador FPS real en el HUD.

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
