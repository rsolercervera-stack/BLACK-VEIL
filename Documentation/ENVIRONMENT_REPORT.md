# Informe de entorno — primera inspección (sesión 1)

Fecha: 2026-12-20. Este informe describe el entorno **desde el que se escribió el código inicial**. El PC de desarrollo del propietario puede (y debe) diferir: por eso todo el trabajo de aquí está marcado como pendiente de compilación local.

## Entorno detectado en esta sesión

| Aspecto | Detectado |
|---|---|
| Sistema | Linux (Debian 12) x86_64, sandbox remoto |
| Unreal Engine | **No presente** (sin `UnrealEditor`, sin rutas UE) |
| PowerShell (`pwsh`) | **No presente** (los `.ps1` se han escrito para Windows y no se han ejecutado aquí) |
| Git | Presente (`git`), repositorio `BLACK-VEIL`, rama `arena/5e97e2ef-black-veil` |
| Git LFS | **No presente** en este entorno (en el PC del propietario: `git lfs version` tras instalar Git LFS) |
| Python | Presente (validador estático ejecutable aquí) |
| Espacio | ~20 GB libres en el sandbox |
| Repositorio al inicio | Prácticamente vacío: solo `README.md` (título) y la rama base `b07f9db` |

## Clasificación según el documento maestro (sección 5)

**Escenario B/C**: entorno remoto sin Unreal Engine, con acceso al código fuente. Por tanto:

- Se crea el proyecto completo (descriptor, módulos, C++ verificado estáticamente, configuración, herramientas Windows, documentación).
- La compilación UE y las pruebas de automatización quedan **pendientes de ejecución en Windows** (`Tools/Build/BuildEditor.ps1`, `Tools/Testing/RunTests.ps1`).
- El validador `Tools/Validation/validate_project.py` sí se ejecuta aquí y en CI, pero **no es una compilación de Unreal**.
- No se ha generado ningún `.uasset`/`.umap`: el nivel `L_PhysicsLab` y los assets de entrada/definiciones los genera el script Python dentro del editor local.

## PC objetivo del propietario (según la directiva)

i5-14400F · RTX 5060 · 16 GB RAM · Windows 11 con AtlasOS · ~160 GB libres.
Software necesario: Epic Games Launcher + UE 5.4, Visual Studio 2022 Community (carga C++ de escritorio), Git, Git LFS. Guía paso a paso en `Documentation/Tutorials/GETTING_STARTED.md`.

> Nota AtlasOS: si algún componente está deshabilitado (servicios, políticas), los scripts lo reportan pero **no** modifican el sistema. Si una comprobación falla por un servicio desactivado, actívalo manualmente o avisa con el mensaje exacto.

## Qué NO se ha hecho en esta sesión (honestidad obligatoria)

- No se ha compilado nada con UnrealBuildTool/UnrealHeaderTool.
- No se han ejecutado las pruebas de automatización de UE (`BLACK VEIL.*`).
- No existen todavía el mapa, los assets de entrada, las animaciones, el esqueleto humanoide ni los DA de armas como ficheros: los crea el generador en el editor local.
- No hay métricas de rendimiento reales (FPS/capturas de Unreal Insights): pendientes del PC objetivo.
