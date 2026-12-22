# Versión del motor — BLACK VEIL

| Campo | Valor |
|---|---|
| Motor seleccionado | Unreal Engine **5.4** (rama estable, no Preview) |
| `EngineAssociation` en `BlackVeil.uproject` | `"5.4"` |
| Plataforma | Win64 / DirectX 12 |
| Compilador esperado | Visual Studio 2022 + MSVC v143 + Windows 10/11 SDK |
| Estado de validación | **Pendiente**: el código se ha escrito contra APIs de UE 5.4, pero la primera compilación real debe hacerse en el PC del propietario (el entorno remoto de desarrollo es Linux sin UE). |

## Si tu instalación es otra versión (5.5 / 5.6)

El proyecto busca automáticamente instalaciones 5.3–5.6 en los scripts, pero `EngineAssociation` manda: abre el proyecto una vez con tu versión desde el Epic Games Launcher (te preguntará por la versión del motor) y confirma el cambio de `.uproject` en Git. Después compila y corrige errores de API con el registro completo (prompt de depuración en `MASTER_GAME_DESIGN.md`, sección 41).

No cambies de versión de motor en mitad de una fase sin actualizar este archivo y `PROJECT_STATUS.md`.

## Plugins activados (sin dependencias de pago)

- `EnhancedInput` — entrada (acciones/mapas generados por el script prototipo; hay fallback legacy).
- `PythonScriptPlugin` — solo para ejecutar `Tools/Editor/generate_prototype_content.py` en el editor. El juego final **no** depende de Python.
- `ControlRig` — activado para fases posteriores de animación; el núcleo actual no depende de él.

El proyecto debe compilar y funcionar **sin ningún plugin comercial**.
