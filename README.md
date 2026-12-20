# BLACK VEIL

**FPS militar táctico cinematográfico en primera persona** (Unreal Engine 5.4, C++), campaña individual.
Su seña de identidad: **daño localizado por regiones corporales y reacciones físicas progresivas**. Los personajes pierden movilidad, equilibrio y control de objetos por extremidades, no son barras de vida ambulantes.

> **Estado real (2026-12-20):** fundación del proyecto UE5 + movimiento/cámara + sistema de armas + daño localizado + reacciones físicas (fases 1–2) + IA básica + misiones/guardado/ajustes + laboratorio de físicas generable, todo en código C++. **Pendiente de la primera compilación en el PC Windows del propietario** (el entorno donde se escribió no tiene Unreal Engine). Detalle honesto en [`PROJECT_STATUS.md`](PROJECT_STATUS.md) y [`KNOWN_ISSUES.md`](KNOWN_ISSUES.md).

## Qué vas a poder hacer (cuando compile en tu PC)

1. Preparar todo con un menú: `.\BlackVeilTools.ps1`
2. Compilar el editor y generar el laboratorio `L_PhysicsLab` (una sala 3D graybox) con un comando.
3. Moverte en primera persona, disparar un fusil/pistola funcional (recarga, modos, retroceso visual), abrir puertas e interactuar.
4. Abrir el menú de desarrollo **F1**, crear personajes de prueba y comprobar cómo un impacto en pierna/brazo/torso produce consecuencias corporales y físicas diferenciadas (incluida caída ragdoll si hay esqueleto válido, parcial por extremidad en brazos y cámara lenta).

## Requisitos

| Necesitas | Para qué |
|---|---|
| Windows 11 x64 | Plataforma destino |
| Epic Games Launcher + **Unreal Engine 5.4** | Motor/gráficos (también se detecta 5.3/5.5/5.6; ver nota más abajo) |
| Visual Studio 2022 Community (carga "Desarrollo de escritorio con C++", MSVC + Windows SDK) | Compilar el C++ |
| Git + Git LFS | Código y binarios grandes |

Guía completa paso a paso: [`Documentation/Tutorials/GETTING_STARTED.md`](Documentation/Tutorials/GETTING_STARTED.md).

## Compilación (resumen)

```powershell
.\Tools\Setup\SetupProject.ps1        # comprueba tu PC y genera la .sln de VS
.\Tools\Build\BuildEditor.ps1         # compila BlackVeilEditor (Win64 Development)
.\Tools\Editor\GeneratePrototypeContent.ps1   # crea L_PhysicsLab, inputs y definiciones de arma
# Abre BlackVeil.uproject (o .\BlackVeilTools.ps1 -> 6) y pulsa Play
.\Tools\Testing\RunTests.ps1          # validador + pruebas de automatización UE (si hay editor)
.\Tools\Packaging\PackageWindows.ps1  # ejecutable Windows (cuando el mapa exista)
```

Si tu motor es 5.5/5.6: abre el proyecto una vez desde el Launcher para que actualice `EngineAssociation`, compila y, si sale algún error de API, pega el **log completo** al agente con el prompt de depuración de `Documentation/Design/MASTER_GAME_DESIGN.md` (sección 37/43). No cambies el motor a la ligera.

## Controles por defecto

| Tecla | Acción | Tecla | Acción |
|---|---|---|---|
| W A S D | Moverse | F | Interactuar (mantener si la acción lo pide) |
| Ratón | Mirar · Izq disparar · Der apuntar | R | Recargar |
| Rueda / 1 / 2 | Cambiar arma | B | Modo de disparo |
| Shift | Sprint | V | Inspeccionar · T linterna |
| Ctrl | Agacharse | Q / E | Inclinarse |
| Z | Tumbarse | Alt | Mirada libre (bloquea ADS) |
| Espacio | Saltar / superar obstáculo bajo | Tab | Orden de escuadra (ciclo prototipo) |
| M | Objetivos | F1 | Menú de desarrollo (laboratorio) |
| Esc | Pausa | F2–F6 | Reservado dev (ver ROADMAP) |

Hay fallback legacy en `Config/DefaultInput.ini`: el jugador se mueve aunque aún no hayas generado los assets Enhanced Input.

## Estructura

- `Source/BlackVeil/` — juego (C++): Core, Characters, Movement, Camera, Weapons, Damage, Physics, Animation, Interaction, AI, Squad, Campaign, Inventory, Save, Settings, UI, Debug.
- `Source/BlackVeilEditor/` — herramientas solo-editor (nunca en el ejecutable).
- `Content/BlackVeil/` — assets generados en tu editor local (laboratorio, inputs, DA…). En Git solo viajan los `.gitkeep` hasta que existan binarios reales y licencias verificadas.
- `Tools/` — scripts PowerShell de setup/compilación/generación/pruebas/empaquetado + validador Python.
- `Documentation/` — diseño maestro, arquitectura, rendimiento, tutoriales y estado.

## Limitaciones actuales (importantes)

- Sin compilación UE verificada todavía (ver arriba): la primera compilación en Windows puede requerir correcciones menores de API según tu versión exacta de motor/compilador.
- Personajes cápsula hasta que importes un humanoide esquelético válido (`SK_` + esqueleto + PhysicsAsset + AnimBP + `DA_BVRegionProfile`): el ragdoll esquelético completo necesita ese asset; la lógica de regiones/estados funciona ya con cápsula (fallback documentado).
- Sin animaciones/sonidos/modelos finales: todo es procedural/graybox del motor o código. Lista de necesidades en [`ASSET_REQUIREMENTS.md`](ASSET_REQUIREMENTS.md).
- Menú principal completo, radial de órdenes, mansión y campaña jugable son fases posteriores del [`ROADMAP.md`](ROADMAP.md).

## Documentación

`AGENTS.md` (contrato para agentes) · `PROJECT_STATUS.md` · `ROADMAP.md` · `KNOWN_ISSUES.md` · `CHANGELOG.md` · `Documentation/Design/MASTER_GAME_DESIGN.md` (directiva maestra) · `Documentation/Tutorials/GETTING_STARTED.md`.

BLACK VEIL es un proyecto original: sin logotipos, mapas ni assets de terceros sin licencia. El multijugador es una ampliación futura y **no** está implementado.
