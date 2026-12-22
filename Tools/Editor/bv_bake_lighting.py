# BLACK VEIL — horneado de iluminacion sin editor grafico (lo invoca Scripts\Bake.ps1).
#
# Ejecutar con: UnrealEditor-Cmd.exe BlackVeil.uproject <Mapa> -run=pythonscript -script=<este fichero>
# El mapa llega por la variable de entorno BV_BAKE_MAP y como argumento de nivel del editor-cmd.
#
# API UE 5.4 (Python): se intenta primero unreal.LevelEditorSubsystem.build_lighting()
# y, si no existe en esta instalacion, el legado unreal.EditorLevelLibrary.build_lighting().
# Si ambas fallan, el log BV-BAKE lo dice con el error exacto: en ese caso abre el editor,
# ejecuta `help(unreal.LevelEditorSubsystem)` en la consola Python y ajusta la ruta A.
# Sin resultados fingidos: el script solo afirma exito si una llamada retorno sin excepcion.
#
# Nota de diseno (5.4): el bosque exterior usa Lumen + VSM en tiempo real (sin hornear).
# Lightmass/GPU Lightmass se reserva para interiores (Fase U7) y niveles pequenos.

import os

import unreal


def _try_level_editor_subsystem():
    subsystem = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    if subsystem is None:
        raise RuntimeError("LevelEditorSubsystem no disponible")
    if not hasattr(subsystem, "build_lighting"):
        raise RuntimeError("LevelEditorSubsystem sin metodo build_lighting en esta version")
    subsystem.build_lighting()
    return True


def _try_editor_level_library():
    if not hasattr(unreal, "EditorLevelLibrary"):
        raise RuntimeError("unreal.EditorLevelLibrary no existe en esta instalacion")
    unreal.EditorLevelLibrary.build_lighting()
    return True


def main():
    map_path = os.environ.get("BV_BAKE_MAP", "(sin BV_BAKE_MAP)")
    unreal.log("[BV-BAKE] inicio. Mapa objetivo: %s" % map_path)

    errors = []
    for name, fn in (("LevelEditorSubsystem.build_lighting", _try_level_editor_subsystem),
                     ("EditorLevelLibrary.build_lighting", _try_editor_level_library)):
        try:
            fn()
            unreal.log("[BV-BAKE] OK via %s para %s" % (name, map_path))
            return
        except Exception as exc:  # noqa: BLE001 - se registra y se prueba la siguiente ruta
            errors.append("%s -> %s" % (name, exc))
            unreal.log_warning("[BV-BAKE] ruta %s fallo: %s" % (name, exc))

    unreal.log_error(
        "[BV-BAKE] FALLO el horneado. Errores: %s | Accion: abre el editor 5.4.4, "
        "consola Python: help(unreal.LevelEditorSubsystem) y ajusta _try_level_editor_subsystem()."
        % " | ".join(errors)
    )


main()
