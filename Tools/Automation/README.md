# Automatización — vertical slice de BLACK VEIL (Phases 012–020)

Estos scripts son la **vía oficial** de actualización local. Todo lo pesado
(generación de `.uasset`, materiales, mapa, audio) ocurre en tu PC con el
editor headless; desde el entorno remoto solo se entrega código y scripts.

## Comando único (recomendado)

```powershell
cd C:\GameDev\BlackVeil
powershell -ExecutionPolicy Bypass -File .\Tools\Automation\SetupVerticalSlice.ps1
```

Ese comando, en orden seguro:

1. **Detección** — proyecto, UE 5.4.x (objetivo 5.4.4), Python, espacio
   libre (≥30 GB recomendado). Si el editor está abierto, se detiene con
   código 3 (nunca mata procesos).
2. **Copia de seguridad** de `Content\BlackVeil` + `Config` en
   `%LOCALAPPDATA%\BlackVeilBackups\<yyyyMMdd-HHmmss>` con manifiesto SHA256.
3. **Validación estática** (`Tools\Validation\validate_project.py`).
4. **Assets CC0** (PolyHaven): resuelve IDs reales contra la API oficial,
   descarga a caché local (`%LOCALAPPDATA%\BlackVeilAssetCache`), verifica
   tamaño/md5/SHA256 y licencia CC0 (ver `Tools\Assets\LICENSES.md`).
   Presupuesto por defecto 5 GB (`-MaxDownloadGB`). Sin red o con
   `-Offline`/`-SkipDownloads` no falla: se usan las texturas procedurales.
5. **Procedurales originales** — texturas (concreto, metal, madera, grava…)
   y WAV sintetizados (disparos, recarga, clic, impacto, paso). Nunca
   silencio: las armas suenan siempre.
6. **Compilación C++** — `BlackVeilEditor Win64 Development` con
   `-WaitMutex -NoHotReload -MaxParallelActions=3`. El log queda en
   `Tools\Logs\vertical-slice\build-editor.log`.
7. **Materiales + audio + rango + configuración** en editor headless:
   `bv_generate_materials.py` (masters + 16 instancias `MI_BV_*`),
   `bv_import_audio.py` (asigna sonidos a las DA de arma),
   `bv_generate_training_range.py` (`L_TrainingRange`),
   `bv_configure_vertical_slice.py` (loadout real DA_VXR4/DA_P17 en el BP
   del jugador; quedó atrás el arma transitoria invisible).
8. **Verificación en instancia independiente** — segundo proceso headless
   que comprueba que todo persiste en disco (`bv_configure VERIFY` +
   `bv_verify_visual_assets VERIFY` → `Saved\BVVisualReport.json`).
9. **Pruebas Unreal** (`Tools\Testing\RunTests.ps1`, suite `BLACK VEIL`).
10. **Informe** JSON + TXT + resumen corto en
    `Tools\Logs\vertical-slice\vertical-slice-<fecha>.*` y, si se pasa
    `-Launch`, abre el editor en el campo.

## Otros scripts

| Script | Qué hace |
|---|---|
| `LaunchVerticalSlice.ps1` | Abre el editor gráfico (DX12) en `L_TrainingRange`. No genera nada. |
| `VerifyVerticalSlice.ps1` | Validación + persistencia + pruebas, sin modificar contenido. |
| `SetupVerticalSlice.ps1 -VerifyOnly` | Igual que Verify, desde el orquestador. |
| `RestoreVerticalSlice.ps1` | Restaura la última copia de seguridad (SHA256). Se niega con el editor abierto. |

## Switches de SetupVerticalSlice.ps1

`-DryRun` (no escribe nada), `-Offline`, `-SkipDownloads`, `-SkipBuild`,
`-SkipTests`, `-VerifyOnly`, `-Resume` (reutiliza la copia de hoy),
`-Launch`, `-EngineRoot <ruta>`, `-MaxDownloadGB <n>`.

## Códigos de salida

0 ok · 3 editor abierto · 10 detección · 11 copia · 12 estático ·
13 procedurales · 20 compilación/tests · 21 paso de editor ·
22 persistencia · 30 informe con fallos · 12/13/14 en Launch/Restore.

## Qué NO hace nunca

- No mata el editor, no cambia ExecutionPolicy global, no usa
  `git reset --hard` ni `git clean -fd`, no borra Binaries/Intermediate/
  Saved/DDC de forma genérica, no confirma automáticamente archivos
  generados en git, no toca `main`, no requiere comandos de PowerShell 7.

## Si algo falla

1. Busca el primer error en `Tools\Logs\vertical-slice\*.log` (en
   compilación: `build-editor.log`, patrones `error C|error :|fatal error`).
2. Pega al agente **solo el resumen corto** (`*.short.txt`) y las líneas
   `BV_*` de error relevantes, no el log completo.
3. Para volver a un estado anterior: `RestoreVerticalSlice.ps1`.
