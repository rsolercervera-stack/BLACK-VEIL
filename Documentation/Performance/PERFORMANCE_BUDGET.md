# PERFORMANCE_BUDGET — BLACK VEIL

Objetivos de ingeniería para el PC objetivo (i5-14400F · RTX 5060 · 16 GB RAM · Windows 11): **1080p, calidad Alta, 60 FPS estables = 16,67 ms por frame**. Son objetivos a verificar con mediciones reales (Unreal Insights / comandos `stat`), nunca resultados afirmados.

> Estado (2026-12-20): **sin mediciones todavía** (no hay compilación UE en el entorno de escritura). Rellena la tabla de mediciones tras la primera sesión en el PC del propietario.

## Presupuesto por frame (a repartir midiendo)

| Área | Presupuesto orientativo | Cómo se mide | Estado |
|---|---|---|---|
| Game Thread total | ≤ 6 ms | Insights / `stat Game` | N/D |
| Render Thread | ≤ 6 ms | Insights / `stat Render` | N/D |
| GPU | ≤ 12 ms | Insights / `stat GPU` | N/D |
| Física (Chaos) | ≤ 2 ms en laboratorio típico | Insights (Physics) | N/D |
| Animación | ≤ 1,5 ms | Insights (Animation) | N/D |
| IA | ≤ 1 ms (sensores throttled 0,2 s, interacción 0,1 s → ya implementado) | Insights (AI) | Diseño aplicado, medir |
| Audio | ≤ 0,5 ms | Insights (Audio) | N/D |
| Memoria RAM de trabajo | Objetivo < 10 GB en laboratorio (SO+editor aparte) | Administrador de tareas / Insights Memory | N/D |
| VRAM | Texturas ≤2K por defecto en interiores; pool streaming ≈1800 MB en Ultra (`DefaultScalability.ini`) | `stat StreamingPool` / GPU-Z | Diseño aplicado, medir |

## Técnicas ya aplicadas en código/configuración

- Sensores de IA cada 0,2 s; traza de interacción cada 0,1 s (`TraceIntervalSeconds`); stamina sin tick por frame.
- `PrimaryComponentTick` desactivado en daño/condición/inventario/moral/escuadra; reacción física solo ticka en ragdoll.
- `VisibilityBasedAnimTickOption::OnlyWhenShown` en la malla del personaje base.
- Presupuesto global de ragdolls simultáneos (8 por defecto, configurable) y clamps de velocidad/impulso.
- Lumen (`r.DynamicGlobalIlluminationMethod=1`), reflejos Lumen, Virtual Shadow Maps y luz indirecta dinámica desactivada estática (`r.AllowStaticLighting=False`) en `DefaultEngine.ini`, con ray tracing HW desactivado por defecto.
- Grupos de escalabilidad definidos (view distance, AA/TSR, sombras, GI, reflejos, texturas, efectos, follaje, shading) y preset por ajustes (Bajo/Medio/Alto/Ultra/Personalizado).
- Menú dev muestra FPS/frame reales y el resto como **N/D**; usar Unreal Insights para desglose por hilo.

## Técnicas a aplicar al llegar assets/mundo abierto

Nanite solo en mallas compatibles medidas, HLOD para la mansión, instancing/ISM para mobiliario repetido, LODs y streaming por distancia, pool de casquillos/fragmentos/decal, límite de luces móviles y partículas, carga asíncrona de misiones (nunca las 8 a la vez), texturas 1K/2K según distancia (nada de 8K por defecto).

## Registro de mediciones (rellenar con datos reales)

| Fecha | Entorno (UE/build) | Escena | Resolución/calidad | FPS media / 1% low | Game ms | Render ms | GPU ms | RAM/VRAM | Notas |
|---|---|---|---|---|---|---|---|---|---|
| — | — | — | — | N/D | N/D | N/D | N/D | N/D | Pendiente primera compilación en Windows |

Escenarios de prueba obligatorios (documento maestro §36): vacío, 1 personaje, varios personajes, cuerpos físicos, IA activa, interior nocturno, tormenta, sesión prolongada.
