#!/usr/bin/env python3
"""BLACK VEIL static project validator.

Runs anywhere Python 3 is available (owner PC, CI, this remote environment).
It validates structure, text and preliminary package signatures: it does NOT compile Unreal
Engine C++ and must never be reported as an Unreal build. For the Windows
build use Tools/Build/BuildEditor.ps1.

Exit code 0 = all checks passed, 1 = at least one check failed.
"""

import json
import os
import re
import pathlib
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
    "Tools/Editor/bv_generate_data_assets.py",
    "Tools/Editor/bv_generate_player.py",
    "Tools/Editor/bv_generate_lab.py",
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


def required_prototype_packages():
    actions = (
        "Aim", "Crouch", "DevMenu", "Fire", "FireMode",
        "Flashlight", "FreeLook", "Inspect", "Interact", "Jump",
        "Lean", "Look", "Missions", "Move", "Prone", "Reload",
        "Sprint", "Squad", "WeaponSlot1", "WeaponSlot2", "WeaponSlot3",
    )
    weapons = ("K19", "MPX9", "P17", "R12", "SR8", "VXR4")
    required = {
        "Content/BlackVeil/Data/Input/IA_%s.uasset" % name
        for name in actions
    }
    required.update(
        "Content/BlackVeil/Weapons/Definitions/DA_%s.uasset" % name
        for name in weapons
    )
    required.update({
        "Content/BlackVeil/Data/Input/IMC_BVDefault.uasset",
        "Content/BlackVeil/Physics/DA_BVRegionProfile_Mannequin.uasset",
        "Content/BlackVeil/Characters/Player/BP_BVPlayerCharacter.uasset",
        "Content/BlackVeil/Developer/BP_BVLabGameMode.uasset",
        "Content/BlackVeil/Maps/Development/L_PhysicsLab.umap",
    })
    return required


def package_kind(path):
    """Inspect package signature only; Unreal verifies actual loadability."""
    try:
        if path.is_symlink() or not path.is_file():
            return "invalid"
        size = path.stat().st_size
        with path.open("rb") as stream:
            header = stream.read(1024)
    except OSError:
        return "unreadable"

    if header.startswith(b"version https://git-lfs.github.com/spec/v1"):
        if size > 1024:
            return "invalid"
        pointer = re.fullmatch(
            rb"version https://git-lfs.github.com/spec/v1\r?\n"
            rb"oid sha256:[0-9a-f]{64}\r?\n"
            rb"size ([1-9][0-9]*)\r?\n?",
            header,
        )
        if pointer and int(pointer.group(1)) >= 128:
            return "lfs"
        return "invalid"

    if size < 128:
        return "too-small"

    if header[:4] != b"\xc1\x83\x2a\x9e":
        return "invalid-signature"

    return "package"


def check_unreal_packages():
    print("[recursos Unreal Engine]")
    required = required_prototype_packages()
    present = set()
    invalid = []
    misplaced = []
    pointers = []
    packages = 0
    ci = os.environ.get("GITHUB_ACTIONS", "").lower() == "true"
    ignored = {
        ".git", ".vs", ".vscode", "Binaries", "Intermediate",
        "Saved", "DerivedDataCache", "__pycache__",
    }
    scan_errors = []

    def on_scan_error(error):
        scan_errors.append(str(error))

    for directory, dirs, files in os.walk(ROOT, onerror=on_scan_error):
        base = pathlib.Path(directory)
        relbase = base.relative_to(ROOT)
        if relbase.parts[:1] != ("Content",):
            dirs[:] = [d for d in dirs if d not in ignored]
        if relbase.parts == ("Tools",):
            dirs[:] = [d for d in dirs if d != "Logs"]

        for name in files:
            path = base / name
            if path.suffix.lower() not in (".uasset", ".umap"):
                continue

            rel = path.relative_to(ROOT)
            key = rel.as_posix()
            parts = rel.parts
            in_project = parts[0] == "Content"
            in_plugin = (
                parts[0] == "Plugins" and "Content" in parts[2:-1]
            )
            if not (in_project or in_plugin):
                misplaced.append(key)
                continue

            present.add(key)
            kind = package_kind(path)
            if kind == "package":
                packages += 1
            elif kind == "lfs":
                pointers.append(key)
            else:
                invalid.append("%s (%s)" % (key, kind))

    missing = sorted(required - present)
    check(not scan_errors, "Lectura de carpetas: %s" % scan_errors[:10])
    check(not misplaced, "Ubicacion de paquetes: %s" % misplaced[:10])
    check(not missing, "Recursos esenciales presentes (%d/%d): %s" %
          (len(required) - len(missing), len(required), missing[:10]))
    check(not invalid, "Tamano y firma de paquetes: %s" % invalid[:10])
    check(ci or not pointers,
          "Punteros LFS sin descargar: %d (CI=%s)" % (len(pointers), ci))

    print("  INFO Paquetes binarios con firma UE: %d" % packages)
    print("  INFO Punteros LFS estructuralmente validos: %d" % len(pointers))
    if pointers and ci:
        warn("CI: se han validado punteros LFS, no sus binarios ni su carga en Unreal")
    elif pointers:
        print("  INFO Descarga los recursos con git lfs pull antes de usar Unreal.")


def check_empty_source_files():
    print("[archivos de codigo y configuracion]")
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


def _strip_cpp_comments(text):
    """Blank out // and /* */ comments while preserving string literals and
    line numbers, so banned-pattern scans only see compilable code."""
    out = []
    i = 0
    n = len(text)
    in_str = False
    while i < n:
        c = text[i]
        if in_str:
            out.append(c)
            if c == '\\' and i + 1 < n:
                out.append(text[i + 1])
                i += 2
                continue
            if c == '"':
                in_str = False
            i += 1
            continue
        if c == '"':
            in_str = True
            out.append(c)
            i += 1
        elif c == '/' and i + 1 < n and text[i + 1] == '/':
            while i < n and text[i] != '\n':
                out.append(' ')
                i += 1
        elif c == '/' and i + 1 < n and text[i + 1] == '*':
            end = text.find('*/', i + 2)
            end = n if end < 0 else end + 2
            while i < end:
                out.append('\n' if text[i] == '\n' else ' ')
                i += 1
        else:
            out.append(c)
            i += 1
    return ''.join(out)


def check_cpp_ue544_api():
    """HOTFIX 016 regression guards for the UE 5.4.4 compile errors found by
    the first standalone build: nonexistent public headers, nonexistent
    UEngine members, nonexistent quit enums and the EWindowMode namespace
    misuse. Comments are stripped so explanatory notes never false-positive."""
    print("[C++ UE 5.4.4 API (HOTFIX 016)]")
    cpp_files = [f for f in (list(ROOT.rglob("*.cpp")) + list(ROOT.rglob("*.h")))
                 if ".git" not in f.parts and "Intermediate" not in f.parts and "Binaries" not in f.parts]
    bad_includes = []
    bad_viewport = []
    bad_quit = []
    bad_windowmode = []
    for path in cpp_files:
        rel = str(path.relative_to(ROOT))
        code = _strip_cpp_comments(read_text(path))
        if re.search(r'#include\s*"InputCore/Types\.h"', code):
            bad_includes.append(rel)
        if re.search(r'GEngine\s*->\s*GameViewportClient\b', code) or re.search(r'GEngine\s*\.\s*GameViewportClient\b', code):
            bad_viewport.append(rel)
        if re.search(r'\bEQuitPrivilege\b', code):
            bad_quit.append(rel)
        # EWindowMode is a namespace in UE 5.4; using it as a bare type
        # (e.g. "EWindowMode Var") is invalid. EWindowMode::Type and
        # EWindowMode::<enumerator> remain valid.
        if re.search(r'\bEWindowMode(?!\s*::)\s+(\w+)', code):
            bad_windowmode.append(rel)
    check(not bad_includes, "Sin #include \"InputCore/Types.h\" (no existe en UE 5.4.4): %s" % bad_includes)
    check(not bad_viewport, "Sin GEngine->GameViewportClient (miembro inexistente en UE 5.4.4): %s" % bad_viewport)
    check(not bad_quit, "Sin EQuitPrivilege (inexistente en UE 5.4.4; usar EQuitPreference): %s" % bad_quit)
    check(not bad_windowmode, "EWindowMode solo como EWindowMode::Type/enumeradores: %s" % bad_windowmode)


def _function_ranges(code):
    """Approximate Class::Func(...) { ... } definition ranges via brace
    matching (comments already stripped). Used only to tell constructors
    (Class::Class) from ordinary functions."""
    ranges = []
    pattern = re.compile(r'(\w+)::(\w+)\s*\((?:[^()]|\([^()]*\))*\)[^{;]*\{')
    for m in pattern.finditer(code):
        depth = 0
        i = m.end() - 1
        while i < len(code):
            ch = code[i]
            if ch == '{':
                depth += 1
            elif ch == '}':
                depth -= 1
                if depth == 0:
                    break
            i += 1
        ranges.append((m.start(), i, m.group(1), m.group(2)))
    return ranges


def check_no_runtime_objectfinders():
    """HOTFIX 018 regression guard: ConstructorHelpers::FObjectFinder /
    FClassFinder assert outside constructors (crash while equipping a
    weapon: runtime presentation builders called FObjectFinder). They are
    only allowed inside a real C++ constructor body, and never as
    function-local statics. Runtime asset access must use LoadObject."""
    print("[sin FObjectFinder fuera de constructores (HOTFIX 018)]")
    cpp_files = [f for f in (list(ROOT.rglob("*.cpp")) + list(ROOT.rglob("*.h")))
                 if ".git" not in f.parts and "Intermediate" not in f.parts and "Binaries" not in f.parts]
    bad_static = []
    bad_context = []
    allowed = 0
    finder_re = re.compile(r'ConstructorHelpers::F(?:Object|Class)Finder\b')
    for path in cpp_files:
        rel = str(path.relative_to(ROOT))
        code = _strip_cpp_comments(read_text(path))
        if re.search(r'\bstatic\s+ConstructorHelpers::F\w+Finder', code):
            bad_static.append(rel)
        ranges = _function_ranges(code)
        for m in finder_re.finditer(code):
            inside_ctor = any(start <= m.start() <= end and cls == fn
                              for start, end, cls, fn in ranges)
            if inside_ctor:
                allowed += 1
            else:
                line = code.count('\n', 0, m.start()) + 1
                bad_context.append("%s:%d" % (rel, line))
    check(not bad_static, "Sin FObjectFinder/FClassFinder static locales: %s" % bad_static)
    check(not bad_context, "FObjectFinder/FClassFinder solo dentro de constructores (fuera: %s)" % bad_context)


def _anonymous_namespace_symbols(code):
    """Top-level symbol names defined inside anonymous namespaces.

    UBT unity builds merge several .cpp files into one translation unit,
    so an anonymous-namespace symbol defined in two files becomes a
    redefinition (HOTFIX 019 group B)."""
    symbols = []
    for m in re.finditer(r'namespace\s*\{', code):
        brace = m.end() - 1
        depth = 0
        i = brace
        while i < len(code):
            ch = code[i]
            if ch == '{':
                depth += 1
            elif ch == '}':
                depth -= 1
                if depth == 0:
                    break
            i += 1
        block = code[brace:i + 1]
        depth = 0
        for line in block.split('\n'):
            stripped = line.strip()
            if depth == 1 and stripped and not stripped.startswith('//'):
                mm = re.match(r'(?:const\s+|static\s+)?[\w:<>]+[\s&\*]+(\w+)\s*(?:\(|=|;)', stripped)
                if mm and not re.match(r'(if|for|while|switch|return|else)\b', stripped):
                    symbols.append(mm.group(1))
            depth += line.count('{') - line.count('}')
    return symbols


def check_cpp_umg_unity():
    """HOTFIX 019 regression guards for the UMG compile errors: no
    SetIsFocusable() on components (UE 5.4.4 has no such method there),
    no AddUObject on UMG dynamic multicast delegates (they require
    AddDynamic + UFUNCTION), and no duplicate anonymous-namespace
    symbols across module files (unity-build redefinitions)."""
    print("[UMG / unity build (HOTFIX 019)]")
    cpp_files = [f for f in (list(ROOT.rglob("*.cpp")) + list(ROOT.rglob("*.h")))
                 if ".git" not in f.parts and "Intermediate" not in f.parts and "Binaries" not in f.parts]
    bad_focus = []
    bad_add = []
    owners = {}
    for path in cpp_files:
        rel = str(path.relative_to(ROOT))
        code = _strip_cpp_comments(read_text(path))
        if re.search(r'->\s*SetIsFocusable\s*\(', code):
            bad_focus.append(rel)
        if re.search(r'\b(OnClicked|OnHovered|OnUnhovered|OnSelectionChanged|OnCheckStateChanged|OnValueChanged|OnTextChanged|OnTextCommitted)\s*\.\s*AddUObject\b', code):
            bad_add.append(rel)
        if path.suffix == '.cpp':
            for name in _anonymous_namespace_symbols(code):
                owners.setdefault(name, set()).add(rel)
    duplicates = sorted("%s (%s)" % (name, ", ".join(sorted(files)))
                        for name, files in owners.items() if len(files) > 1)
    check(not bad_focus, "Sin ->SetIsFocusable() en componentes UMG (usar la propiedad IsFocusable): %s" % bad_focus)
    check(not bad_add, "Sin AddUObject en delegados dinamicos UMG (usar AddDynamic + UFUNCTION): %s" % bad_add)
    check(not duplicates, "Sin simbolos duplicados en namespaces anonimos (colision unity): %s" % duplicates)
    # HOTFIX 020: in UE 5.4.4 UCheckBox::OnCheckStateChanged passes bool,
    # so BVSettingsWidget handlers must take bool (ECheckBoxState fails C2664).
    settings_header = ROOT / "Source" / "BlackVeil" / "Public" / "UI" / "BVSettingsWidget.h"
    bad_checkbox_sig = []
    if settings_header.exists():
        header_code = _strip_cpp_comments(read_text(settings_header))
        if re.search(r'\bECheckBoxState\b', header_code):
            bad_checkbox_sig.append(str(settings_header.relative_to(ROOT)))
    check(not bad_checkbox_sig, "Handlers de CheckBox de Settings con bool (sin ECheckBoxState): %s" % bad_checkbox_sig)
    # HOTFIX 021: a // comment inserted mid-statement comments out the rest
    # of the line (arguments and the closing ');'), breaking the call.
    # Flag lines where parens are still open before // and the commented
    # tail contains a statement terminator.
    bad_midcomment = []
    string_re = re.compile(r'"(?:\\.|[^"\\])*"')
    for path in cpp_files:
        rel = str(path.relative_to(ROOT))
        for lineno, raw_line in enumerate(read_text(path).split('\n'), 1):
            line = string_re.sub('""', raw_line)
            idx = line.find('//')
            if idx < 0:
                continue
            before, after = line[:idx], line[idx + 2:]
            if before.count('(') - before.count(')') > 0 and ');' in after:
                bad_midcomment.append("%s:%d" % (rel, lineno))
    check(not bad_midcomment, "Sin comentarios // a mitad de sentencia: %s" % bad_midcomment)
    # HOTFIX 022C: normal-sampler defaults must exist (flat normal texture)
    # in the generator, and the in-place repair script must be present.
    gen_code = read_text(ROOT / "Tools" / "Editor" / "bv_generate_materials.py") \
        if (ROOT / "Tools" / "Editor" / "bv_generate_materials.py").exists() else ""
    repair_ok = (ROOT / "Tools" / "Editor" / "bv_repair_material_samplers.py").exists()
    check("ensure_flat_normal_texture" in gen_code and repair_ok,
          "Materiales: default de normal neutra en el generador y script de reparacion presente")


def check_build_files():
    print("[Build.cs / Target.cs]")
    build = read_text(ROOT / "Source/BlackVeil/BlackVeil.Build.cs") if (ROOT / "Source/BlackVeil/BlackVeil.Build.cs").exists() else ""
    for dep in ("EnhancedInput", "AIModule", "NavigationSystem", "UMG", "PhysicsCore"):
        check(dep in build, "BlackVeil.Build.cs depende de %s" % dep)
    check("UnrealEd" not in build, "El modulo runtime no contiene una dependencia directa de UnrealEd")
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
    scripts = (
        "generate_prototype_content.py",
        "bv_generate_data_assets.py",
        "bv_generate_player.py",
        "bv_generate_lab.py",
    )
    for name in scripts:
        path = ROOT / "Tools/Editor" / name
        try:
            compile(path.read_bytes(), str(path), "exec")
            check(True, "%s compila (sintaxis)" % name)
        except (OSError, SyntaxError, ValueError) as exc:
            check(False, "%s compila (sintaxis): %s" % (name, exc))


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


def check_hotfix023():
    """HOTFIX 023 regression guards: the vertical-slice blocks must stay
    wired (leg collapse, slide reciprocation, tactical HUD, 50 m target
    + night fog audit labels, shootable door)."""
    print("[MEGA UPDATE 023: vertical slice táctica]")
    base = ROOT / "Source" / "BlackVeil"
    phys = read_text(base / "Private" / "Physics" / "BVPhysicalReactionComponent.cpp")
    check("leg collapse" in phys, "023B: colapso de pierna con física parcial presente")
    weapon = read_text(base / "Private" / "Weapons" / "BVWeaponBase.cpp")
    check("RegisterReciprocatingPart" in weapon and "SlideVelocityCm" in weapon,
          "023A: corredera/bolt recíproco presente")
    hud = read_text(base / "Private" / "UI" / "BVHUDWidget.cpp")
    check("RefreshMagazineSegments" in hud and "HandleHitConfirmedSound" in hud,
          "023D: barra de cargador segmentada + sonido de hit presente")
    rng = read_text(ROOT / "Tools" / "Editor" / "bv_generate_training_range.py")
    check("BV_Target_50m" in rng and "BV_Range_NightFog" in rng,
          "023C: blanco 50 m y niebla nocturna exigidos por la auditoría del rango")
    door = read_text(base / "Public" / "Interaction" / "BVInteractableActor.h")
    check("public IBVDamageableInterface" in door,
          "023C: puerta disparable (IBVDamageableInterface) presente")


def main():
    print("=" * 70)
    print("BLACK VEIL - validador estatico del proyecto")
    print("NOTA: esto NO compila Unreal Engine. Valida estructura, texto y firmas preliminares de paquetes.")
    print("=" * 70)
    check_required_files()
    check_uproject()
    check_unreal_packages()
    check_empty_source_files()
    check_cpp_headers()
    check_no_placeholders()
    check_cpp_ue544_api()
    check_no_runtime_objectfinders()
    check_cpp_umg_unity()
    check_hotfix023()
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
    print("RESULTADO: OK (estatico; no sustituye la compilacion ni las pruebas de Unreal)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
