# BLACK VEIL — Windows Beta Build (Development Beta 0.1.0)

Guía práctica para generar y probar la primera beta ejecutable de BLACK VEIL
en tu PC (Windows 11 x64, Unreal Engine 5.4.4, Visual Studio 2022,
Windows PowerShell 5.1). Todo el sistema está en
`Tools\Automation\BuildBlackVeilBeta.ps1`; este documento describe cómo
usarlo sin tocar nada a mano.

## El comando único

Desde la raíz del proyecto (`C:\GameDev\BlackVeil` por defecto):

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\Tools\Automation\BuildBlackVeilBeta.ps1 -Launch
```

Eso hace, en orden: comprueba entorno y espacio, compila el juego
(`BlackVeil Win64 Development`), cocina y empaqueta con RunUAT en una
carpeta de staging independiente, genera `BUILD_INFO.json` y
`CHANGELOG_BETA.txt`, verifica el paquete (incluido el listado real del
`.pak`), y solo si todo pasa lo promueve a `Current` conservando la beta
anterior en `Previous`. Con `-Launch` abre el juego al terminar.

**Importante:** el editor gráfico **no** debe estar abierto (el script se
detiene y te lo dice; nunca mata procesos ajenos). La compilación y la
cocción son sin ventana de editor.

## Actualizacion rapida a una build nueva (HOTFIX 014+)

Si el constructor o las pruebas fallan, **detente**: no fuerces la beta.
El orden seguro es siempre: actualizar -> pruebas -> beta.

```powershell
# 1) Actualizar el repo (fast-forward limpio; nunca mezcles Git con la build)
git pull --ff-only
# 2) Pruebas completas del ejecutor (20/20 deben pasar; veredicto por prueba en consola)
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\Tools\Automation\RunBlackVeil.ps1 -SelfTest
# 3) Pruebas de logica del empaquetador (sin Unreal)
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\Tools\Automation\TestBlackVeilBeta.ps1 -SelfTest
# 4)+5)+6) Beta LabPreview verificada, acceso directo y lanzamiento (un solo comando)
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\Tools\Automation\BuildBlackVeilBeta.ps1 -Profile LabPreview -SmokeTest -CreateDesktopShortcut -Launch
```

El constructor nunca ejecuta Git y nunca abre el editor grafico. Si el
paso 2 o el 3 fallan, corrige primero (el diagnostico de la beta queda en
`Tools\Logs\BV_LastBetaDiagnostic.txt` con `-DiagnoseOnly`).

## Perfiles de contenido

- **Automático (sin `-Profile`)**: usa el **Full** si el campo de
  entrenamiento existe *y* está verificado por el pipeline del vertical
  slice (fases `GenerateTrainingRange`, `VerifyAssets` y `VerifyMap` en
  `ok` y posteriores a los mapas). Si no, construye **LabPreview** con un
  aviso visible DEGRADADO y la build queda marcada incompleta.
- **`-Profile Full`**: exige el contenido completo. Si el campo no está
  verificado, **falla** (nunca degrada en silencio a LabPreview).
- **`-Profile LabPreview`**: build centrada en el laboratorio
  (`L_PhysicsLab`). El menú principal abre el laboratorio, muestra
  "BUILD INCOMPLETA — SOLO LABORATORIO" y no ofrece el campo.

Nota honesta sobre LabPreview: por la política de cocción del proyecto
(`/Game/BlackVeil` siempre se cocina, para garantizar los assets cargados
dinámicamente desde C++), los bytes del mapa de entrenamiento pueden
viajar físicamente en el paquete también en LabPreview. Lo que LabPreview
restringe de verdad es lo que el menú ofrece y lo que `BUILD_INFO.json`
declara (`IncludedMaps` + `Incomplete=true`): nunca se anuncia como
completo.

Si falta contenido, prepáralo antes (sin abrir el editor gráfico):

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\Tools\Automation\BuildBlackVeilBeta.ps1 -Profile Full -PrepareContent -Launch
```

`-PrepareContent` ejecuta el pipeline existente `SetupVerticalSlice.ps1`
(reanudable) antes de empaquetar.

## Parámetros útiles

| Parámetro | Efecto |
|---|---|
| `-Configuration Development\|Shipping` | Configuración de juego/UAT (por defecto Development). |
| `-Profile Full\|LabPreview` | Perfil de contenido (ver arriba). |
| `-ProjectRoot` / `-EngineRoot` / `-OutputRoot` | Rutas configurables. Por defecto: raíz del repo, motor 5.4 detectado, y `BlackVeilBuilds` junto al proyecto (en tu PC: `C:\GameDev\BlackVeilBuilds`). |
| `-AssetCacheDir` | Caché local de assets (por defecto `%LOCALAPPDATA%\BlackVeilAssetCache`). |
| `-MinFreeSpaceGB 40` | Reserva mínima de disco libre exigida antes de cada fase pesada. |
| `-PrepareContent` | Genera/verifica el contenido del slice antes de construir. |
| `-Resume` | Continúa la última corrida (reutiliza compilación/paquete de staging si siguen válidos). |
| `-BuildOnly` | Solo compila el juego; no cocina ni empaqueta. |
| `-PackageOnly` | Salta la compilación (usa el binario ya compilado). Si el target Editor está desactualizado respecto a tus fuentes C++, la fase de cocción se detiene con instrucciones (nunca cocina con módulos viejos). Sin `-PackageOnly`, el Editor se compila antes de cocinar solo cuando está desactualizado. |
| `-VerifyOnly` | Solo verifica la build ya promovida en `Current`. |
| `-SmokeTest` | Arranca el **ejecutable empaquetado** (nunca el editor), ejecuta checkpoints reales y sale limpio. `-SmokeNullRHI` lo hace sin ventana (no verifica gráficos). |
| `-Launch` | Abre el juego al terminar. |
| `-CreateDesktopShortcut` | Crea `BLACK VEIL - Development Beta.lnk` en tu Escritorio real (solo tras build verificada; nunca sobrescribe accesos ajenos). |
| `-NoKeepPrevious` | No conserva la anterior en `Previous` (por defecto se conserva una, rotando). |
| `-CreateZip` | ZIP único junto a `Current` (no se crea por defecto). |
| `-DryRun` | Valida rutas/espacio/perfil sin compilar ni empaquetar. |
| `-DiagnoseOnly` | Genera el diagnóstico de la última corrida (`Tools\Logs\BV_LastBetaDiagnostic.*`). |
| `-SelfTest` | Tests de lógica de empaquetado sin Unreal (también corren en CI). |

## Estructura de salida

Bajo `-OutputRoot` (por defecto `C:\GameDev\BlackVeilBuilds`):

```
Current\        <- la beta jugable: BlackVeil.exe, BlackVeil\, Engine\,
                   BUILD_INFO.json, CHANGELOG_BETA.txt
Previous\       <- beta anterior funcional (una sola, rotación acotada)
Staging\<RunId>\Archive\  <- build candidata verificada antes de promover
Reports\        <- logs, estado (.state.json) y diagnosticación por corrida
BlackVeil-0.1.0-beta-development.zip   <- solo con -CreateZip
```

El ejecutable que debes abrir es **`Current\BlackVeil.exe`**. El sistema
nunca escribe en la raíz del proyecto, `Content/`, `Config/`, `Source/`,
la carpeta del motor, Windows ni Program Files; las carpetas de salida
llevan una marca de propiedad (`.bvbeta-owned`) y cualquier carpeta con
contenido ajeno se rechaza sin tocarse.

Actualizar = volver a ejecutar el comando: la nueva build verificada
reemplaza a `Current` y la anterior pasa a `Previous`. Para volver a la
anterior: cierra el juego, renombra `Current` a `Current-mal` (o bórrala)
y renombra `Previous` a `Current`.

## Qué verás al abrir la beta

- **Menú principal** sobre la escena del mapa: `JUGAR`, `CAMPO DE
  ENTRENAMIENTO`, `LABORATORIO DE FÍSICAS`, `CAMPAÑA` (pantalla
  "OPERACIÓN MEDIANOCHE — PRÓXIMAMENTE", sin contenido jugable),
  `CONFIGURACIÓN`, `NOVEDADES`, `CRÉDITOS` y `SALIR` (con confirmación).
  Pie con versión, número de build y perfil. Ratón y teclado
  (flechas/WASD, Enter, Esc) funcionan; en el menú no se puede disparar
  ni moverse.
- **Pausa (Esc en partida)**: continuar, reiniciar prueba, configuración,
  volver al menú principal y salir al escritorio, con confirmaciones
  donde hace falta.
- **Configuración**: resolución y modo de ventana (con confirmación de
  10 s y reversión automática), VSync, límite de FPS, escala de
  resolución, preajustes Bajo/Medio/Alto/Épico y calidad individual por
  grupo (Texturas, Sombras, Efectos, Postproceso, Distancia de vista,
  Antialiasing, Reflejos, Iluminación global, Follaje), sensibilidad,
  inversión de Y, FOV, balanceo/sacudida de cámara, modo de HUD,
  contador FPS, volumen general y de efectos. Nada se aplica hasta
  pulsar **APLICAR**; **VOLVER** descarta los cambios. La música aparece
  como pendiente porque esta beta no incluye música.
- **Carga**: pantalla con el destino real ("CARGANDO LABORATORIO DE
  FÍSICAS..."), sin porcentajes inventados.

El menú es C++ (sin assets de editor), pensado para 1920×1080, 1600×900,
1280×720 y 2560×1440 con escalado DPI. El objetivo de rendimiento
(1080p alto ~60 FPS en tu equipo) **no está medido**: actívalo y usa el
contador FPS de ajustes; no se afirma ningún número sin medirlo.

## Smoke test (opcional recomendado la primera vez)

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\Tools\Automation\BuildBlackVeilBeta.ps1 -Profile LabPreview -SmokeTest
```

Lanza `BlackVeil.exe` con `-BVSmokeTest`: el juego escribe checkpoints
reales (GameInstance, ajustes, mapa inicial, spawn, Enhanced Input,
armas) en `BlackVeil\Saved\Logs\BV_SmokeTestReport.json` dentro del
paquete y sale por sí solo. "Estuvo abierto 10 segundos" **no** cuenta
como éxito: se exige el informe con todos los checkpoints en PASS y el
log de sesión sin errores fatales.

Si el editor está abierto, ciérralo tú: el script nunca mata procesos.

## Dónde están los logs

- `Reports\<RunId>-build.log`, `-cookpackage.log`, `-verify.log`,
  `-smoke.log`, `-diagnose-legacy.log` (+ `.stderr.log`): salida completa
  de cada fase de la corrida.
- `Tools\Logs\BV_LastBetaDiagnostic.txt/.json`: primera causa probable
  (categoría, línea exacta, log y comando de recuperación) tras un fallo.
  Puedes regenerarlo con `-DiagnoseOnly`.
- `Current\BlackVeil\Saved\Logs\`: logs del juego empaquetado e informe
  del smoke test.

Códigos de salida: `0` PASS · `1` FAIL (o el código nativo de
compilación/UAT cuando existe) · `2` uso/configuración ·
`3` PASS_WITH_WARNINGS (build válida; falló un paso posterior, p. ej. el
acceso directo).

## Problemas frecuentes

- **"Unreal Editor esta abierto"**: ciérralo y reintenta con `-Resume`.
- **Espacio insuficiente**: libera disco o pasa otro `-OutputRoot`; el
  mensaje dice cuánto falta. La reserva por defecto es 40 GB.
- **`-Profile Full` inválido**: falta verificar el campo. Usa
  `-PrepareContent` (o el pipeline habitual `RunBlackVeil.ps1`) y reintenta.
- **Acceso directo no creado**: si ya existe un `.lnk` con ese nombre
  apuntando a otro sitio, no se sobrescribe (es nuestro, pero tu
  Escritorio manda). Bórralo tú y reintenta, o créalo a mano apuntando a
  `Current\BlackVeil.exe` con "Iniciar en" = carpeta del ejecutable.
- **Primera compilación de editor**: el objetivo `BlackVeilEditor` no se
  compila en este comando (solo el de juego). Si el editor te pide
  compilar al abrir el proyecto, hazlo con el flujo habitual
  (`Tools\Build\BuildEditor.ps1` o el propio editor).

## Verificación independiente en cualquier momento

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\Tools\Automation\TestBlackVeilBeta.ps1 -PackageRoot C:\GameDev\BlackVeilBuilds\Current -RequireBuildInfo -EngineRoot "C:\Program Files\Epic Games\UE_5.4"
```

Comprueba ejecutable raíz, `Binaries\Win64`, `Engine`, contenido cocinado
en `Content\Paks`, `BUILD_INFO.json`, `CHANGELOG_BETA.txt` y que los
mapas declarados están realmente dentro del `.pak` (listado con
UnrealPak). Genera su informe en `Reports\` junto al paquete.
