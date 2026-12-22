# ROADMAP — BLACK VEIL

Versión actual de trabajo: ver `PROJECT_STATUS.md` (tras la sesión 1: código 0.0.1→0.0.9 *implementado sin validar*; el hito formal vigente pasa a ser **compilar en Windows** antes de dar por cerrada cualquier versión).

## Versiones y criterios de aceptación

| Versión | Contenido | Criterio de aceptación | Estado |
|---|---|---|---|
| 0.0.1 Fundación | Inspección, docs, Git, `.uproject`, targets, módulos, config, GameMode/PlayerController/personaje base, scripts | Estructura UE real y coherente; compila en el entorno adecuado **o** queda marcado pendiente de compilación local | Código terminado; compilación **pendiente en Windows** |
| 0.0.2 Movimiento | Cámara FPS, Enhanced Input (+fallback), sprint/crouch/prone/salto/colisiones, lean, resistencia | Jugador controlable en escenario de prueba | Código terminado; pendiente de validar en PIE |
| 0.0.3 Laboratorio | `L_PhysicsLab` graybox, luz, props físicos, plataformas/escaleras, PlayerStart, generador Python | Escenario abrible y recorrible | Generador terminado; mapa **se crea en el editor local** |
| 0.0.4 Primera arma | Primaria modular: disparo/ADS/munición/recarga/impactos/retroceso/HUD mínima | Uso repetido sin duplicar munición ni romper estados | Código terminado (VXR-4/P-17 por datos o fallback transitorio); pendiente de validar |
| 0.0.5 Personaje de pruebas | Objetivo de laboratorio, estado corporal, detección e identificación de regiones, reset | Personaje reiniciable con estados por región | Código terminado; cápsula sin esqueleto hasta importar humanoide |
| 0.0.6 Daño localizado | Estados por extremidad, movilidad reducida, pérdida de objetos, incapacitación, perfiles | Consecuencias diferenciadas y deterministas sin barra de vida | Código + pruebas unitarias UE escritas; ejecución pendiente |
| 0.0.7 Ragdoll | Integración con SkeletalMesh válido + PhysicsAsset, cápsula, colisiones, estabilización, reset | Caídas sin atravesar suelo ni explotar físicamente | Código fase 1 terminado; necesita humanoide importado para validar |
| 0.0.8 Físicas avanzadas | Parcial por extremidades, Physical Animation, equilibrio básico, control de fuerzas | Transiciones físicas acotadas y recuperables | Parcial (brazos) implementada; equilibrio/active-ragdoll pendientes de esqueleto |
| 0.0.9 Herramientas dev | Menú F1, crear/resetear, diagnóstico, cámara lenta/libre, estados | Laboratorio operable sin tocar código | Código terminado; pendiente de validar en editor |
| **0.1.0 Prototipo jugable** | Integración + correcciones + pruebas + config gráfica básica + ejecutable dev | Sala 3D: moverse, arma funcional, interactuar, reacciones por región | **Primer gran objetivo. Bloqueado hasta compilar en Windows.** |
| 0.2.0 IA | Percepción, navegación, estados, personalidad, reacciones | Enemigos creíbles sin omnisciencia | Base (controller/moral/percepción) escrita; faltan BT/patrullas completas y validación |
| 0.3.0 Equipo | ATLAS/ECHO/ROOK, radial de órdenes, ayudas, estados | Escuadra ordenable y reactiva | Base (registro/órdenes/seguimiento) escrita; radial pendiente |
| 0.4.0 Interacción ambiental | Puertas/objetos/cristales/materiales/interruptores | Mundo interactivo con persistencia | Base (interfaz/componente/puerta) escrita |
| 0.5.0 Mansión graybox | Arquitectura 3 plantas, interior/exterior, navegación, objetivos preliminares | Recorrido completo jugable | Pendiente |
| 0.6.0 Primera misión funcional | Operación Medianoche: inicio/objetivos/personajes/checkpoints/final | Misión completable de principio a fin | Pendiente (subsistema de misiones listo) |
| 0.7.0 Calidad audiovisual | Assets, animaciones, materiales, sonido, FX, lluvia/tormenta, cinemáticas | Identidad visual/sonora propia | Pendiente (depende de assets) |
| 0.8.0 UX | Menú principal completo, opciones, guardado UI, accesibilidad, equipamiento, evaluación | Flujo completo sin callejones | Parcial (HUD/devmenu/ajustes/guardado C++ listos; menú principal pendiente) |
| 0.9.0 Optimización y pruebas | Profiling, escalabilidad, automatización ampliada, empaquetado | 1080p/60 en PC objetivo con datos de Insights | Pendiente (presupuesto documentado) |
| 1.0.0 Primera entrega | Misión 01 completa, campaña ampliable, exe Windows, créditos/licencias | Criterios 0.9.0 + campaña 01 cerrada | Pendiente |

**Post-1.0 (sin fechas falsas):** misiones 02–08, equipo/polish, expansión histórica (I/II GM) exploratoria, cooperativo/multijugador solo cuando la base individual sea estable.

## Dependencias críticas entre fases

1. **Compilación Windows (0.0.1)** bloquea dar por bueno todo lo demás.
2. **Humanoide esquelético válido** bloquea validar ragdoll/animaciones reales (0.0.7–0.0.8, 0.7.0).
3. **Assets de entrada generados/asignados** mejoran el control, pero el fallback legacy mantiene jugabilidad.
4. **Mansión (0.5.0)** no empieza en serio hasta movimiento/armas/físicas/IA estables (0.1.0).

## Próximo trabajo recomendado (en orden)

1. Compilar en el PC del propietario (`BuildEditor.ps1`) y corregir errores reales por orden de gravedad.
2. Generar contenido prototipo y abrir el laboratorio; asignar inputs al BP de jugador si el generador lo deja como paso manual.
3. Ejecutar pruebas de automatización `BLACK VEIL.*` y el validador; actualizar `PROJECT_STATUS.md` con resultados reales.
4. Importar un humanoide con licencia compatible y validar ragdoll/get-up (fase 1) en el laboratorio.
5. Cerrar **0.1.0** con el checklist de aceptación.
