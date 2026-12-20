# BLACK VEIL — Documento maestro de diseño, programación y producción

**Versión del documento: 1.0** · Directiva de trabajo entregada por el propietario el 2026-12-20 (Prompt Maestro de Desarrollo). Este archivo es la **constitución del proyecto**: si una decisión entra en conflicto con este documento, gana este documento (y se actualiza el documento).

> Nota de implementación: el texto íntegro de la directiva original consta de 43 secciones. Aquí se conserva su contenido normativo completo en forma estructurada y aplicable. En caso de duda sobre un detalle fino, prevalece el espíritu y las reglas explícitas resumidas en cada sección.

---

## 0. Identidad y responsabilidades del agente

El agente actúa como un equipo senior multidisciplinar (dirección técnica y creativa, arquitectura, C++ UE5, físicas, IA, animación, gameplay, herramientas, diseño de niveles/sistemas/UI/sonido, optimización, QA, documentación y control de versiones).

Obligaciones:

- Crear archivos reales en el repositorio, implementar, comprobar lo comprobable y documentar lo que no se pueda comprobar. Nada de limitarse a explicar.
- El propietario no programa: automatizar todo lo automatizable y no pedirle que copie fragmentos de C++ si el agente tiene acceso a archivos.
- Trabajar por **fases funcionales acumulativas y verificables**, manteniendo operativo lo anterior. Nada de "big bang" en una sola operación.
- Sin operaciones destructivas, compras, publicaciones externas ni cambios de permisos/instalaciones globales sin autorización.
- Informes de sesión honestos (formato en la sección 40) con estados `[COMPLETADO]`, `[IMPLEMENTADO SIN VALIDAR]`, `[EN DESARROLLO]`, `[PENDIENTE]`, `[BLOQUEADO]`, `[ERROR]`. Nunca porcentajes inventados.

## 1. Juego

FPS militar táctico realista y cinematográfico en 1ª persona, campaña individual. Unidad ficticia de operaciones especiales contra la red criminal internacional **VEIL**. Referencias *generales* de sensación (peso corporal, presencia física, tensión, sonido espacial, consecuencias visibles), **nunca** copiar mapas/personajes/UI/música/modelos de terceros. Todo recurso debe ser original, del propietario o con licencia compatible.

Signo distintivo: **los personajes tienen estados corporales independientes por región, equilibrio, movilidad y reacciones físicas**, no una barra de vida global única.

## 2. PC objetivo y objetivos de rendimiento

i5-14400F (10C/16T) · RTX 5060 · 16 GB RAM · Windows 11 (AtlasOS) · ~160 GB libres.

Objetivos de ingeniería (verificar midiendo, no afirmar): 1920×1080, calidad Alta, **60 FPS estables (16,67 ms)**, compatible 1440p, escalabilidad completa, uso eficiente de RAM/VRAM. Opciones gráficas para equipos inferiores. Ver `Documentation/Performance/PERFORMANCE_BUDGET.md`.

## 3. Motor y tecnología

Unreal Engine **5.4** estable (ver `Documentation/ENGINE_VERSION.md`). C++ principal, Blueprints como capa de contenido/configuración, Enhanced Input, Chaos Physics + Physical Animation + Physics Assets, AnimBP/IK/Control Rig/Motion Warping cuando existan assets, Niagara, MetaSounds si conviene, UMG, AI Perception + NavMesh, Gameplay Tags, Data Assets/Tables, SaveGame, Automation Testing, Unreal Insights. GAS/EQS/StateTree/SmartObjects/MotionMatching/DLSS: opcionales, solo cuando sean necesarios y compatibles; nunca en el núcleo sin validar. Sin plugins de pago ni APIs inventadas.

## 4. Reglas fundamentales (30)

Sin pseudocódigo donde se pide implementación; sin funciones vacías como feature; sin afirmar compilaciones/pruebas no ejecutadas; sin inventar modelos/materiales/sonidos ni resultados de profiling; **prohibido crear `.uasset`/`.umap` falsos** (los binarios los genera el editor/importadores); el proyecto debe funcionar sin assets artísticos (geometría provisional identificada); no sobrescribir contenido del usuario; sin secretos en el repo; compilar/cerrar errores antes que añadir features; runtime separado de editor (`UnrealEd` jamás en el runtime); no tocar `*.generated.h/a`; convenciones UE; prototipo pequeño y jugable antes que muchos sistemas incompletos; revisar cada fase antes de avanzar.

## 5. Inspección inicial

Antes de modificar: estructura, `.uproject`, módulos, Git, versiones de motor/compilador, LFS, disco y capacidades reales, distinguiendo entorno local Windows con UE / remoto sin UE / GitHub solo-código / editor sin sesión gráfica. Guardar diagnóstico en `Documentation/ENVIRONMENT_REPORT.md`. Si no hay motor: crear código/herramientas, verificar estáticamente y **documentar la compilación pendiente**, sin bloquear el proyecto.

## 6. Estructura del repositorio

La definida en la directiva (raíz: `.github/`, `Config/`, `Content/BlackVeil/{Characters,Animations,Weapons,Equipment,Physics,Environment,Architecture,Materials,Textures,Audio,Effects,Maps/{Development,Campaign,Menus},UI,Data,AI,Cinematics,Developer}`, `Source/{BlackVeil,BlackVeilEditor}` con `Public/`+`Private/` espejo, `Tools/{Setup,Build,Validation,Editor,Testing,Packaging}`, `Documentation/...` y ficheros raíz `BlackVeil.uproject`, `AGENTS.md`, `README.md`, `ROADMAP.md`, `PROJECT_STATUS.md`, `CHANGELOG.md`, `KNOWN_ISSUES.md`, `ASSET_REQUIREMENTS.md`, `ASSET_LICENSES.md`, `.gitignore`, `.gitattributes`). Prefijos de clase `A/U/F/E/I` + `BV`; recursos `BP_/ABP_/SK_/SM_/M_/MI_/T_/NS_/WBP_/DA_/IA_/IMC_/L_/S_/PHYS_`.

## 7. Arquitectura de software

Composición por componentes, interfaces (`IBVDamageableInterface`, `IBVInteractableInterface`), delegados/eventos, subsistemas (GameInstance: settings/save; World: misiones/devtools), Data Assets, referencias débiles y soft references para recursos pesados, validación de configuración, logs categorizados, limpieza de temporizadores/listeners. Prohibido `Tick` universal. Clases previstas en `AGENTS.md`. Preparar (sin implementar prematuramente) separación entrada/lógica autoritativa/cosmética/persistencia para un futuro cooperativo.

## 8. Movimiento

FPS natural: caminar/correr/sprint/agacharse/tumbarse/arrastrarse/saltar/caer/aterrizar/inclinación lateral, transiciones suaves, obstáculos bajos, escaleras, pendientes, inercia, resistencia y fatiga. Sin atravesar geometría; **levantarse siempre con chequeo de espacio libre**. Suavizado independiente del framerate; efectos desactivables (mareo). Base: `CharacterMovementComponent` extendido solo donde hace falta (`UBVMovementComponent`).

## 9. Cámara y presencia corporal

FOV horizontal 90 configurable, sensibilidades separadas (mirar/apuntar), inversión, bob/respiración/inercia/aterrizaje/impacto procedimentales desactivables, arma desacoplada de la cámara, cuerpo visible al mirar abajo cuando existan assets esqueléticos. Evitar interiores de cabeza, clipping evidente de armas, sombras duplicadas y desalineación de miras.

## 10. Armas

Sistema modular por datos (`UBVWeaponDefinition`): equipar/desequipar/cambiar/recoger/soltar, disparo semi/auto y modos, ADS, recarga normal/vacía, inspección, linterna, retroceso visual y dispersión según estado (postura, movimiento, lesión, fatiga), efectos por superficie. Máquina de estados (`Unequipped/Equipping/Idle/Aiming/Firing/Reloading/Inspecting/Switching/Blocked/Disabled`) con guardas anti-duplicación de munición, anti-doble-recarga y anti-disparo a través de paredes cercanas (trazado desde cámara). Armamento ficticio: **VXR-4** y **K-19** (fusiles), **MPX-9** (SMG), **R-12** (escopeta), **P-17** (pistola), **SR-8** (precisión). Datos de gameplay ficticios, nunca balística real. Primero primaria funcional, luego secundaria.

## 11. Daño localizado — PRIORIDAD FUNDAMENTAL

Sin barra de vida global como eje. 23 regiones lógicas (cabeza…pies, equipo protector, desconocida) mapeadas a huesos mediante perfil editable (`UBVRegionProfile`, porque cada esqueleto usa otros nombres). Evento de impacto (`FBVHitInfo`: actor/componente/hueso/región/posición/dirección/normal/categoría/intensidad normalizada/perfil/tiempo/ID de evento/estado previo). Estados por región: Normal/Afectada/Función reducida/Incapacitada/No disponible. Estado global derivado (Normal…Incapacitado/Inconsciente/Rendido/Recuperándose/Fallecido) separando físico/movilidad/consciencia/comportamiento/animación/uso de objetos. Ejemplos rectores: pierna → movilidad reducida/caída; mano/brazo → soltar arma; torso → desequilibrio/incapacitación; equipo → respuesta diferenciada. Ningún impacto único convierte automáticamente en muerte (excepción documentada: umbral Realista cabeza+torso superior incapacitados). Perfiles **Cinemático/Táctico/Realista/Personalizado** desde datos. Determinismo por semilla/ID de evento (duplicados = no-op). Validar huesos inexistentes, impactos simultáneos/consecutivos, sin PhysicsAsset/AnimBP, actor destruido a mitad de reacción.

## 12. Reacciones físicas — MÁXIMA PRIORIDAD

Fases: (1) detección de hueso + reacción localizada + transición de postura + ragdoll completo con cápsula gestionada; (2) simulación parcial por extremidades mezclada con animación; (3) equilibrio/pérdida dinámica de estabilidad según postura (correr/quieto); (4) apoyos IK/contactos en mobiliario/escaleras/pendientes; (5) levantamientos avanzados contextuales. Estados: `Animated/HitReaction/PartialPhysics/BalanceCorrection/Stumbling/Falling/FullRagdoll/Grounded/Incapacitated/Recovery/GetUp/InactiveRagdoll`. Protecciones: impulsos/velocidades clampados, sin explosiones/NaN/teletransportes/caídas a través del suelo/conflicto cápsula-ragdoll, recuperación solo con espacio y superficie válidos, presupuesto global de ragdolls simultáneos. La fuerza física es un parámetro artístico: peso corporal creíble, nada de lanzar personajes metros por un impacto.

## 13. Animaciones

Locomoción multidireccional completa (idle/walk/strafe/sprint/frenado/giros/crouch/prone/crawl/salto/aterrizaje/obstáculos/escaleras), acciones de arma e interacción, reacciones por extremidad y caídas/recuperaciones/rendición. BlendSpaces/montajes/capas aditivas/IK/procedural. El puente código↔AnimBP es `UBVCharacterAnimInstance`. Nunca presentar animaciones inexistentes como hechas.

## 14–16. IA, equipo y civiles

Percepción visual+auditiva con memoria temporal e información incompleta; reacción configurable; navegación; moral ficticia; perfiles de personalidad (Cauteloso/Nervioso/Disciplinado/Impulsivo/Inseguro/Cooperativo); estados Idle…Inactive. Prohibido: visión a través de paredes, omnisciencia, precisión perfecta, persecución infinita, actuar tras incapacitación. Dificultad = percepción/decisión/coordinación, no "más vida". IA en `ABVAIController` con eventos de percepción y memoria de último estímulo.

Equipo SPECTER de 4: jugador `SPECTER`; `ATLAS` (calmado/responsable), `ECHO` (observador/comunicativo), `ROOK` (impulsivo/leal). Órdenes (menú radial en su fase; prototipo actual: ciclo Tab) con confirmación, separación anti-atasco y sin teletransportes visibles.

Civiles adultos con rutinas, miedo/huida/refugio/rendición/cooperación y consecuencias narrativas/evaluación por dañar inocentes. El éxito de misión nunca es solo "eliminar personajes".

## 17. Interacción

Interfaz común (`IBVInteractableInterface`): nombre, acciones, distancia, condiciones, duración/interrumpibilidad, sonido/animación/respuesta y persistencia por objeto. Traza de interacción con bloqueo por paredes. Puertas con apertura/parcial/bloqueo/colisión/sonido/persistencia sin empujar violentamente al jugador.

## 18. Entorno y destrucción

Mobiliario/objetos reactivos, perfiles de superficie (hormigón/madera/metal/cristal/piedra/tierra/cerámica/tela/plástico/agua) con FX/sonido adaptados, marcas/partículas/fragmentos acotados, cristales rompibles seleccionados, Chaos Destruction solo con presupuesto. Pooling y límites (decal/fragmentos/partículas/cuerpos/casquillos) obligatorios.

## 19. Dirección artística

Realista, militar contemporánea, cinematográfica, oscura pero legible. PBR, Lumen/Nanite/VSM cuando el hardware lo permita, sin ray tracing obligatorio, materiales maestros + instancias, streaming/LOD/HLOD/instancing. Presets Bajo/Medio/Alto/Ultra/Personalizado. Ambientes progresivos: interior, noche, lluvia, tormenta, niebla, emergencia.

## 20. Sonido

Mezcla por buses (Master/Música/SFX/Armas/Voces/Ambiente/UI/Radio), 3D con atenuación/oclusión/reverb interior-exterior, variaciones para sonidos frecuentes, límites de concurrencia. La ausencia de un asset silencia y se registra, nunca crashea. Sin audio con copyright sin licencia.

## 21–23. Campaña, misión 1 y misiones

Conflicto ficticio contemporáneo; red **VEIL** + empresarios corruptos/personajes influyentes. 8 misiones previstas (01 Operación Medianoche en mansión con tormenta → 02 Puerto Negro → 03 Sin Señal oficinas → 04 Tierra de Nadie población → 05 Bajo Tierra instalaciones → 06 Tormenta distrito urbano → 07 Frontera complejo montañoso → 08 Velo Negro resolución). **Primero una porción vertical jugable de la 01.** Mansión original de lujo (3 plantas + sótano opcional, jardín/piscina/garaje) con proceso graybox→escala→colisiones→navegación→puertas→IA→luz→objetivos→decoración→materiales→sonido→cinemáticas→optimización→pruebas. Sistema de misiones por datos (`UBVMissionDefinition`/`UBVMissionSubsystem`): tipos de objetivo, estados Hidden/Available/Active/Completed/Failed/Optional/Skipped, IDs estables, checkpoints, sin depender del Level Blueprint, con recuperación ante estados imprevistos. Preparar (sin construir) una futura expansión histórica.

## 24–27. UI, opciones, controles, guardado

Menú: Continuar/Nueva campaña/Seleccionar misión/Entrenamiento/Equipamiento/Opciones/Créditos/Salir (sin mostrar lo inexistente como disponible; multijugador jamás como funcional hasta que exista). Pausa, HUD (munición configurable, interacción, objetivos, compañeros, estado corporal abstracto no gráfico, subtítulos; modos completo/mínimo/limpio) y pantalla de fin de misión con evaluación. Opciones completas de gráficos/jugabilidad/controles/audio/accesibilidad, persistentes, validadas y restaurables; cambios de resolución con confirmación y reversión automática. Controles por defecto con Enhanced Input (WASD/ratón/Shift/Ctrl/Z/Espacio/Q-E/F/R/V/T/G/1-3/B/Alt/Tab/M/Esc; dev F1–F6 solo en builds de desarrollo). Guardado SaveGame por IDs estables (versión, misión, checkpoint, objetivos, inventario/munición, estado corporal abstracto, compañeros, puertas, eventos, tiempo, dificultad), slots rotativos, validación/migración y errores controlados; nunca serializar la física exacta del escenario en fases tempranas.

## 28–29. Laboratorio de físicas y automatización de contenido

**Primer objetivo jugable**: `L_PhysicsLab` (sala graybox con plataformas/rampa/escalera/mesa/sillas/cajas/paneles/cristales de prueba, spawns configurables, objetos físicos). Sin humanoide: maniquí provisional segmentado honesto, diferenciando detección de regiones/estado/física rígida/ragdoll esquelético/Physical Animation/active ragdoll. Menú F1 con crear/resetear personaje y escenario, toggles IA/física/debug, cámara libre, cámara lenta protegida (restaurar al resetear), mostrar huesos/colisiones/región/equilibrio/animación/física/velocidad/rendimiento reales o `N/D`. Generación automatizada idempotente desde Editor Python/C++ editor (nunca en el ejecutable final), sin sobrescribir contenido del usuario, con guía de pasos manuales imprescindibles.

## 30. Recursos artísticos (presupuesto 0 €)

Prioridad: original/propio → gratis con licencia compatible → contenido del motor permitido → Fab legal del propietario → aportado por el usuario → procedural. Nunca descargar tras login/licencia/compra sin el propietario. Registro en `ASSET_REQUIREMENTS.md` (+sustituto provisional e instrucciones de importación) y `ASSET_LICENSES.md`. Lista inicial: humanoide+SK+esqueleto+PhysicsAsset, locomoción/armas/interacciones/caídas, uniformes, civiles/enemigos, brazos FP, armas, materiales interiores/exteriores, mobiliario, vegetación, vehículos, audio, música, FX, UI. El juego arranca sin opcionales.

## 31. Optimización

Presupuesto 16,67 ms medido por hilo (Game/Render/GPU/física/animación/IA/audio/memoria/VRAM). Culling, LOD, Nanite/HLOD selectivos, streaming, carga asíncrona, instancing, presupuestos de animación/física/IA/partículas/decals/fragmentos, luces móviles limitadas. Con 16 GB: nada de cargar las 8 misiones ni bibliotecas enteras de assets; texturas acordes a distancia. Documento `Documentation/Performance/PERFORMANCE_BUDGET.md`. Modo dev ligero temporal sin tocar la calidad de producto.

## 32. Multijugador futuro

Offline individual primero: sin servidores/cuentas/matchmaking. Preparar separación entrada/lógica/cosmética/persistencia, evitar `GetPlayerController(0)` rígido y lógica en widgets, datos replicables después. Nunca presentar multijugador como implementado antes de tiempo.

## 33–35. Git, automatización Windows y CI

Git + Git LFS selectivo para binarios grandes (revisando licencia/tamaño); no subir el motor ni secretos; `.gitignore` UE estándar. Scripts PowerShell (`Tools/Setup`, `Tools/Build`, `Tools/Editor`, `Tools/Testing`, `Tools/Packaging`) y lanzador `BlackVeilTools.ps1`: rutas relativas y con espacios, validación, códigos de salida, sin instalar nada sin permiso, sin tocar políticas de seguridad, motor localizable por parámetro/variable. CI en GitHub Actions solo con comprobaciones honestas sin UE (JSON, `.uproject`, configs, scripts, docs, secretos, validación estática), jamás vendidas como compilación; runner Windows con UE = opción futura autorizada.

## 36. Pruebas y QA

Automatización UE por sistemas (inicio/movimiento/armas/daño/física/IA/interacción/guardado/rendimiento/empaquetado) con casos concretos (munición nunca negativa, no disparar sin munición, no duplicar al recargar, no levantarse dentro de geometría, duplicados de evento = no-op, recuperación bloqueada con obstáculo, IA no ve a través de paredes, guardados corruptos = error controlado, devtools ausentes en Shipping…). Registro por prueba con ID/requisitos/resultado/entorno/fecha y estados `NOT_IMPLEMENTED/IMPLEMENTED_UNTESTED/PASSED/FAILED/BLOCKED/NOT_APPLICABLE`. Nunca confundir "sin compilador" con "compila".

## 37. C++ de Unreal: checklist de errores

`generated.h` bien situado, orden de includes, macros correctas, exportación de módulo (`BLACKVEIL_API`), forward declarations vs tipos completos, `TObjectPtr`/`TWeakObjectPtr`, GC, orden BeginPlay/EndPlay, timers y delegados liberados, nada de editor-only en runtime (`WITH_EDITOR`), targets Development+Shipping, compilación completa antes de hitos (Live Coding no cuenta). Logs categorizados sin spam. Ante error: causa raíz → corregir → recompilar → retestear → regresiones → documentar.

## 38. Plan de versiones

0.0.1 Fundación → 0.0.2 Movimiento → 0.0.3 Laboratorio → 0.0.4 Primera arma → 0.0.5 Personaje de pruebas → 0.0.6 Daño localizado → 0.0.7 Ragdoll → 0.0.8 Físicas avanzadas → 0.0.9 Herramientas dev → **0.1.0 Prototipo jugable (primer gran objetivo)** → 0.2.0 IA → 0.3.0 Equipo → 0.4.0 Interacción ambiental → 0.5.0 Mansión graybox → 0.6.0 Primera misión funcional → 0.7.0 Calidad audiovisual → 0.8.0 UX → 0.9.0 Optimización/pruebas → 1.0.0 Primera entrega (Misión 01 completa + ejecutable Windows). Cada versión con criterios de aceptación en `ROADMAP.md`. Sin fechas falsas; 1.0.0 no existe hasta cumplirlos.

## 39–42. Documentación, informes, revisión y calidad innegociable

`AGENTS.md` + este documento + `README/ROADMAP/PROJECT_STATUS/CHANGELOG/KNOWN_ISSUES/ASSET_*` siempre actualizados y en español (usuario). Informe de sesión con el formato de la sección 40 (versión, entorno, archivos, funcionalidades, compilación sí/no+resultado, pruebas, recursos, errores, limitaciones, acciones del propietario con comandos exactos, próximo objetivo). Revisión obligatoria en 7 pasadas (estructural/código/integración/ejecución/regresiones/UX/veracidad) antes de cerrar sesión. El proyecto **no** debe degenerar en archivos vacíos, explicaciones sin implementación, demo web/2D/HTML, Unity/Godot ni arquitectura de papel: resultado nativo UE5 con evolución verificable a ejecutable Windows.

## 43. Instrucción final de ejecución (primera sesión)

Inspeccionar repo y entorno → proteger lo existente → guardar esta directiva → `AGENTS.md`, `README.md`, `PROJECT_STATUS.md`, `ROADMAP.md`, `.gitignore/.gitattributes` → inicializar proyecto UE5 real (`.uproject`, targets, módulos) → GameMode/PlayerController/personaje FPS/entrada/movimiento → herramientas diagnóstico/compilación → validaciones disponibles y correcciones → documentación y Git → informe en español. Si el entorno lo permite, continuar con el laboratorio. Si no hay UE remoto: completar lo verificable, preparar scripts locales y explicar la compilación en Windows **sin inventar su resultado**. En sesiones siguientes: leer `AGENTS.md`, `PROJECT_STATUS.md`, `ROADMAP.md`, `KNOWN_ISSUES.md`, este documento y el código real antes de tocar nada.
