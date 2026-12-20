#!/usr/bin/env python3
"""BLACK VEIL static project validator.

Runs anywhere Python 3 is available (owner PC, CI, this remote environment).
It validates STRUCTURE and TEXT artifacts only: it does NOT compile Unreal
Engine C++ and must never be reported as an Unreal build. For the Windows
build use Tools/Build/BuildEditor.ps1.

Exit code 0 = all checks passed, 1 = at least one check failed.
"""

import json
import pathlib
import py_compile
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]

FAILURES = []
WARNINGS = []
CHECKS = 0


def check(condition, message):
    global CHECKS
    CHECKS += 1
    if condition:
        print("  OK   %s" % message)
    else:
        FAILURES.append(message)
        print("  FAIL %s" % message)


def warn(message):
    WARNINGS.append(message)
    print("  WARN %s" % message)


def read_text(path):
    return path.read_text(encoding="utf-8", errors="replace")


REQUIRED_FILES = [
    "BlackVeil.uproject",
    ".gitignore",
    ".gitattributes",
    "AGENTS.md",
    "README.md",
    "ROADMAP.md",
    "PROJECT_STATUS.md",
    "CHANGELOG.md",
    "KNOWN_ISSUES.md",
    "ASSET_REQUIREMENTS.md",
    "ASSET_LICENSES.md",
    "Config/DefaultEngine.ini",
    "Config/DefaultGame.ini",
    "Config/DefaultInput.ini",
    "Config/DefaultGameplayTags.ini",
    "Config/DefaultScalability.ini",
    "Source/BlackVeil.Target.cs",
    "Source/BlackVeilEditor.Target.cs",
    "Source/BlackVeil/BlackVeil.Build.cs",
    "Source/BlackVeilEditor/BlackVeilEditor.Build.cs",
    "Documentation/Design/MASTER_GAME_DESIGN.md",
    "Documentation/ENVIRONMENT_REPORT.md",
    "Documentation/ENGINE_VERSION.md",
    "Documentation/Performance/PERFORMANCE_BUDGET.md",
    "Documentation/Tutorials/GETTING_STARTED.md",
    "Tools/Setup/CheckEnvironment.ps1",
    "Tools/Setup/SetupProject.ps1",
    "Tools/Build/GenerateProjectFiles.ps1",
    "Tools/Build/BuildEditor.ps1",
    "Tools/Build/BuildGame.ps1",
    "Tools/Editor/GeneratePrototypeContent.ps1",
    "Tools/Editor/generate_prototype_content.py",
    "Tools/Testing/RunTests.ps1",
    "Tools/Packaging/PackageWindows.ps1",
    "BlackVeilTools.ps1",
    ".github/workflows/validate.yml",
]


def check_uproject():
    print("[uproject]")
    path = ROOT / "BlackVeil.uproject"
    if not path.exists():
        check(False, "BlackVeil.uproject existe")
        return
    try:
        data = json.loads(read_text(path))
        check(True, "BlackVeil.uproject es JSON valido")
    except Exception as exc:
        check(False, "BlackVeil.uproject es JSON valido (%s)" % exc)
        return
    check(str(data.get("EngineAssociation", "")).startswith("5."),
          "EngineAssociation presente (valor: %s)" % data.get("EngineAssociation"))
    modules = [m.get("Name") for m in data.get("Modules", [])]
    check("BlackVeil" in modules, "Modulo runtime BlackVeil registrado")
    check("BlackVeilEditor" in modules, "Modulo editor BlackVeilEditor registrado")
    plugins = [p.get("Name") for p in data.get("Plugins", []) if p.get("Enabled")]
    check("EnhancedInput" in plugins, "Plugin EnhancedInput activado")
    check("PythonScriptPlugin" in plugins, "Plugin PythonScriptPlugin activado (generador de contenido)")


def check_required_files():
    print("[archivos requeridos]")
    for rel in REQUIRED_FILES:
        check((ROOT / rel).exists(), "Existe %s" % rel)


def check_no_fake_binaries():
    print("[sin binarios falsos]")
    found = []
    for ext in ("*.uasset", "*.umap"):
        for path in ROOT.rglob(ext):
            if ".git" in path.parts:
                continue
            found.append(path)
    check(not found, "No hay .uasset/.umap en el repo (se generan en el editor): %s" % [str(p) for p in found])
    empty = []
    for path in ROOT.rglob("*"):
        if path.is_file() and path.name != ".gitkeep" and ".git" not in path.parts:
            if path.suffix.lower() in (".h", ".cpp", ".cs", ".ps1", ".ini", ".md", ".py") and path.stat().st_size == 0:
                empty.append(str(path.relative_to(ROOT)))
    check(not empty, "Sin archivos de codigo/config vacios: %s" % empty)


def check_cpp_headers():
    print("[cabeceras C++ / generated.h]")
    public_headers = list((ROOT / "Source").rglob("Public/**/*.h")) + list((ROOT / "Source").rglob("Public/*.h"))
    # de-duplicate
    seen = set()
    unique = []
    for header in public_headers:
        if header not in seen:
            seen.add(header)
            unique.append(header)
    with_macros = 0
    missing_generated = []
    for header in unique:
        text = read_text(header)
        if "UCLASS" in text or "USTRUCT" in text or "UENUM" in text or "UINTERFACE" in text:
            with_macros += 1
            expected = header.stem + ".generated.h"
            if expected not in text:
                missing_generated.append("%s (falta %s)" % (header.relative_to(ROOT), expected))
    check(with_macros > 0, "Hay cabeceras con macros U* (%d)" % with_macros)
    check(not missing_generated, "Toda cabecera U* incluye su .generated.h: %s" % missing_generated)


def check_no_placeholders():
    print("[sin placeholders en codigo]")
    bad = []
    markers = ("TODO", "NotImplemented", "not implemented", "FIXME")
    for path in list(ROOT.rglob("*.cpp")) + list(ROOT.rglob("*.h")):
        if ".git" in path.parts:
            continue
        text = read_text(path)
        for marker in markers:
            if marker in text:
                bad.append("%s contiene '%s'" % (path.relative_to(ROOT), marker))
    check(not bad, "El C++ no contiene marcadores placeholder: %s" % bad)


def check_build_files():
    print("[Build.cs / Target.cs]")
    build = read_text(ROOT / "Source/BlackVeil/BlackVeil.Build.cs") if (ROOT / "Source/BlackVeil/BlackVeil.Build.cs").exists() else ""
    for dep in ("EnhancedInput", "AIModule", "NavigationSystem", "UMG", "PhysicsCore"):
        check(dep in build, "BlackVeil.Build.cs depende de %s" % dep)
    check("UnrealEd" not in build, "El modulo runtime NO depende de UnrealEd (Shipping seguro)")
    editor_build_path = ROOT / "Source/BlackVeilEditor/BlackVeilEditor.Build.cs"
    editor_build = read_text(editor_build_path) if editor_build_path.exists() else ""
    check("UnrealEd" in editor_build, "BlackVeilEditor.Build.cs si depende de UnrealEd (solo editor)")


def check_config():
    print("[Config]")
    engine_ini = read_text(ROOT / "Config/DefaultEngine.ini") if (ROOT / "Config/DefaultEngine.ini").exists() else ""
    check("GlobalDefaultGameMode=/Script/BlackVeil.BVGameMode" in engine_ini, "GameMode por defecto = BVGameMode (C++)")
    check("GameInstanceClass=/Script/BlackVeil.BVGameInstance" in engine_ini, "GameInstance por defecto = BVGameInstance")
    check("L_PhysicsLab" in engine_ini, "Mapa por defecto = laboratorio (generado en el editor local)")
    input_ini = read_text(ROOT / "Config/DefaultInput.ini") if (ROOT / "Config/DefaultInput.ini").exists() else ""
    check('AxisName="MoveForward"' in input_ini, "Fallback legacy MoveForward definido")
    check('ActionName="PauseGame"' in input_ini, "Accion legacy PauseGame definida")


def check_python_scripts():
    print("[scripts Python]")
    editor_script = ROOT / "Tools/Editor/generate_prototype_content.py"
    try:
        py_compile.compile(str(editor_script), doraise=True)
        check(True, "generate_prototype_content.py compila (sintaxis)")
    except Exception as exc:
        check(False, "generate_prototype_content.py compila (sintaxis): %s" % exc)


def check_docs_nonempty():
    print("[documentacion]")
    for rel in ("README.md", "AGENTS.md", "ROADMAP.md", "PROJECT_STATUS.md", "KNOWN_ISSUES.md"):
        path = ROOT / rel
        size = path.stat().st_size if path.exists() else 0
        check(size > 500, "%s tiene contenido real (%d bytes)" % (rel, size))


def check_gitignore():
    print("[gitignore]")
    text = read_text(ROOT / ".gitignore") if (ROOT / ".gitignore").exists() else ""
    for entry in ("Binaries/", "DerivedDataCache/", "Intermediate/", "Saved/"):
        check(entry in text, ".gitignore excluye %s" % entry)


def main():
    print("=" * 70)
    print("BLACK VEIL - validador estatico del proyecto")
    print("NOTA: esto NO compila Unreal Engine. Solo valida estructura/texto.")
    print("=" * 70)
    check_required_files()
    check_uproject()
    check_no_fake_binaries()
    check_cpp_headers()
    check_no_placeholders()
    check_build_files()
    check_config()
    check_python_scripts()
    check_docs_nonempty()
    check_gitignore()

    print("")
    print("Resumen: %d comprobaciones, %d fallos, %d avisos." % (CHECKS, len(FAILURES), len(WARNINGS)))
    if FAILURES:
        print("RESULTADO: FALLO")
        for failure in FAILURES:
            print("  - %s" % failure)
        return 1
    print("RESULTADO: OK (estructural; la compilacion UE sigue pendiente en Windows)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
