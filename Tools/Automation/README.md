# Automatización — vertical slice de BLACK VEIL (session 002)

## Comando único recomendado

```powershell
cd C:\GameDev\BlackVeil
powershell -NoProfile -ExecutionPolicy Bypass -File .\Tools\Automation\RunBlackVeil.ps1
```

`RunBlackVeil.ps1` ejecuta el pipeline por fases con `-Resume` y `-Launch`
por defecto. Si algo falla, genera automáticamente el diagnóstico en
`Tools\Logs\BV_LastDiagnostic.txt` (resumen ≤160 líneas, copiado al
portapapeles) y el JSON completo `BV_LastDiagnostic.json`.

## Fases (18)

01 Environment · 02 Backup · 03 StaticValidation · 04 ResolveAssets ·
05 DownloadAssets · 06 ProceduralTextures · 07 ProceduralAudio · 08 Build ·
09 ImportTextures · 10 GenerateMaterials · 11 ImportAudio ·
12 GenerateTrainingRange · 13 ConfigurePlayer · 14 ConfigureCharacters ·
15 VerifyAssets · 16 VerifyMap · 17 AutomationTests · 18 Launch

El estado de fases se guarda en `Tools\Logs\vertical-slice\stage-state.json`
con huellas SHA256 de scripts/entradas. Con `-Resume`, una fase solo se
omite si su huella coincide **y** su salida se comprueba (informes en
`Saved\BV*.json`, conteo de paquetes, DLL más reciente que las fuentes…).
Sin `-Resume` todo es igualmente idempotente, pero se repiten pasos.

## Continuar tras un error (sin repetir todo)

```powershell
# Seguir desde una fase (acepta numero, id o "12-GenerateTrainingRange"):
.\Tools\Automation\RunBlackVeil.ps1 -FromStage GenerateTrainingRange -Repair

# Ejecutar solo una fase:
.\Tools\Automation\RunBlackVeil.ps1 -OnlyStage VerifyMap

# Solo diagnostico (no modifica el proyecto salvo sus propios logs):
.\Tools\Automation\DiagnoseBlackVeil.ps1
# o: .\Tools\Automation\RunBlackVeil.ps1 -DiagnoseOnly
```

`-Repair` fuerza ImportTextures, GenerateMaterials, GenerateTrainingRange
y ConfigureCharacters (reimporta texturas reales desde caché, regenera
materiales y repara el campo vía mapa temporal verificado si el actual no
supera la auditoría; si es válido, lo reutiliza intacto).

## Texturas reales (PolyHaven CC0)

- `-SkipDownloads`/`-Offline` significan **no descargar**, nunca ignorar la
  caché: la fase 05 copia lo ya descargado a `Tools\Assets\Downloads` y la
  fase 09 importa los archivos como `T_BV_PH_<Set>_D/N/R`
  (diffuse sRGB, normal DX sin sRGB, roughness sin sRGB).
- Resolución de caché: `BV_ASSET_CACHE` → `%LOCALAPPDATA%\BlackVeilAssetCache`
  → carpeta local del repo.
- Prueba de que se usan de verdad: `Saved\BVTextureReport.json` (hashes por
  archivo), `Saved\BVMaterialReport.json` (textura por instancia) y la
  verificación de la fase 15.

## Campo de entrenamiento seguro

`bv_generate_training_range.py` ahora:

- comprueba existencia con `does_asset_exist` antes de cualquier carga
  opcional (sin spam `LogUObjectGlobals`),
- registra checkpoints `BV_RANGE CHECKPOINT=...` por fase,
- **audita** el mapa (actores por categoría, PlayerStart único, GameMode,
  dianas, barreras, props, puertas, luces, materiales, duplicados) en
  `Saved\BVTrainingRangeReport.json`,
- reutiliza el mapa existente si la auditoría pasa; si no, copia íntegra a
  `Saved\BVMapBackups\<fecha>`, construye un mapa temporal, lo audita,
  guarda y solo entonces sustituye. `L_PhysicsLab` no se toca.

## Personajes de prueba

`DiscoverCharacterAssets.ps1` lista qué hay realmente montado y qué existe
solo como Templates/FeaturePacks (sin montar). Si no hay skeletal montado,
el campo incluye **figuras geométricas proxy visibles** (amarillo, no
esqueléticas) en vez de cápsulas invisibles. `bv_configure_characters.py`
asigna skeletal/physics/AnimBP solo si existen y retira los proxies.

## Lanzamiento con fallback

`LaunchVerticalSlice.ps1` abre `L_TrainingRange` solo si su auditoría está
en verde; en caso contrario abre `L_PhysicsLab` avisando del fallback.
`-PreferLab` fuerza el laboratorio.

## Otros scripts

| Script | Qué hace |
|---|---|
| `VerifyVerticalSlice.ps1` | `-VerifyOnly`: estático + VerifyAssets + VerifyMap + tests. |
| `RestoreVerticalSlice.ps1` | Restaura la última copia (SHA256). Se niega con el editor abierto. |
| `DiscoverCharacterAssets.ps1` | Descubre maniquíes montados vs plantillas sin montar. |
| `DiagnoseBlackVeil.ps1` | Diagnóstico integral en un comando. |

## Switches principales (SetupVerticalSlice.ps1 / RunBlackVeil.ps1)

`-Resume -FromStage -OnlyStage -VerifyOnly -Repair -Offline -SkipDownloads -SkipBuild -SkipTests -Launch -DiagnoseOnly -EngineRoot -MaxDownloadGB`. RunBlackVeil añade `-NoResume -NoLaunch`.

## Logs

Por ejecución y por fase, con streams separados (nunca dos escritores en un
mismo archivo): `<fase>-<stamp>.log` (stdout), `.stderr.log` y `.abs.log`
(abslog interno de Unreal) en `Tools\Logs\vertical-slice\`. Heartbeat cada
15 s en procesos largos con fase, tiempo y rutas de log.

## Códigos de salida

0 ok · 2 selector inválido · 3 editor abierto · 10 entorno · 11 backup ·
12 estático · 14 resolve · 15 descarga · 16 procedurales · 20 build ·
21 fase de editor · 22 verificación · 23 tests · 24 launch.

## Qué NO hace nunca

No mata el editor, no cambia ExecutionPolicy global, no usa
`git reset --hard` ni `git clean -fd`, no borra Binaries/Intermediate/
Saved/DDC de forma genérica, no confirma automáticamente archivos
generados en git, no toca `main`, no requiere PowerShell 7.
