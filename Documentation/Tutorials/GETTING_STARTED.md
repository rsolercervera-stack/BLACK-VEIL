# Tutorial — Puesta en marcha de BLACK VEIL en tu PC

Tiempo estimado: 30–90 min según si UE/VS ya están instalados. No necesitas saber programar: sigue los pasos en orden y guarda cualquier mensaje de error completo (log) para dárselo al agente.

## 0. Lo que necesitas instalar (una sola vez)

| Programa | De dónde | Notas |
|---|---|---|
| Epic Games Launcher → **Unreal Engine 5.4** | store.epicgames.com | **5.4 recomendado** (es la versión configurada). Si instalas otra (5.5/5.6), el proyecto lo detecta pero puede pedir ajustes de API al compilar: avisa de qué versión es. |
| Visual Studio 2022 Community | visualstudio.microsoft.com | Instalador: marca **"Desarrollo de escritorio con C++"** (incluye MSVC y Windows SDK). Sin esto no compila el C++. |
| Git + Git LFS | git-scm.com / git-lfs.com | Git LFS solo hará falta para binarios grandes; instálalo ahora y ejecuta `git lfs install` una vez. |
| (Opcional) Blender | blender.org | Solo cuando importemos modelos propios. No urge. |
| (Opcional) Python 3 | python.org | Solo para el validador estático; PowerShell puede funcionar sin él. |

Con ~160 GB libres te sobra para UE (~30 GB) + VS + proyecto e intermedios. En AtlasOS, si algún servicio necesario está desactivado, los scripts lo indicarán: no fuerces cambios del sistema sin saber cuál es; anota el mensaje.

## 1. Preparar y compilar (PowerShell)

Abre PowerShell en la carpeta del proyecto (clic derecho → "Abrir en Terminal" o `cd` hasta ella) y ejecuta:

```powershell
.\Tools\Setup\CheckEnvironment.ps1     # diagnóstico de tu PC (no instala nada)
.\Tools\Setup\SetupProject.ps1         # lo mismo + genera la solución de Visual Studio (.sln)
.\Tools\Build\BuildEditor.ps1          # compila el editor (primera vez: varios minutos)
```

- Si todo va bien verás `Compilacion del editor correcta` y el log en `Tools\Logs\build-editor.log`.
- **Si falla:** abre ese log, localiza el primer `error ...`, copia desde unas líneas antes hasta unas después (el error completo) y dáselo al agente con este texto: *"Actúa como ingeniero senior de depuración UE5. Proyecto BLACK VEIL. Aquí está el primer error y el log: […]"* (plantilla completa en el documento maestro). El agente corregirá el código; no intentes arreglarlo a mano salvo que te lo indique.
- Alternativa con menú: `.\BlackVeilTools.ps1` (opciones 1–4 hacen lo mismo).

> Si tu UE no está en `C:\Program Files\Epic Games\UE_5.x`, define la ruta una vez por sesión: `$env:UE_ROOT = "D:\Ruta\UE_5.4"` y repite el comando, o pasa `-EngineRoot "D:\Ruta\UE_5.4"` al script.

## 2. Generar el laboratorio de físicas

```powershell
.\Tools\Editor\GeneratePrototypeContent.ps1
```

Esto crea dentro del editor (sin sobrescribir nada tuyo): carpeta de contenido, acciones y mapa Enhanced Input, definiciones de las 6 armas ficticias, perfil de regiones para el maniquí estándar y el nivel **`L_PhysicsLab`** (sala graybox con plataforma, rampa, escaleras, props físicos y spawner de personajes de prueba). El log queda en `Tools\Logs\generate-prototype-content.log` y puede incluir líneas `BV_GENERATOR` con **pasos manuales** si tu versión de motor necesita un ajuste concreto (típico: revisar los mapeos WASD/Q/E en `IMC_BVDefault`).

## 3. Abrir y jugar (laboratorio)

1. Abre `BlackVeil.uproject` (doble clic o `.\BlackVeilTools.ps1` → 6).
2. Si UE pregunta por la versión del motor, elige tu instalación 5.4.
3. Pulsa **Play** (el mapa por defecto ya es `L_PhysicsLab`).
4. Muévete con **WASD**, mira con el ratón, dispara con clic izquierdo, apunta con el derecho.
5. Pulsa **F1**: se abre el menú de desarrollo. Prueba:
   - **Crear personaje de prueba** (aparece delante de ti),
   - dispara a sus piernas/brazos/torso y observa el panel **Estado corporal** (sin esqueleto importado aún es un personaje cápsula: verás estados y pérdida de movilidad, no ragdoll esquelético),
   - **Cámara lenta** para ver impactos paso a paso, **Reiniciar laboratorio** para dejar todo como al principio.

Controles completos en `README.md`. Si el ratón no se captura o alguna tecla no responde, dímelo junto con si generaste los assets de entrada o estás con el fallback legacy.

## 4. Probar que todo está bien

```powershell
.\Tools\Testing\RunTests.ps1
```

Ejecuta el validador estructural (siempre) y las pruebas automáticas de Unreal (`BLACK VEIL.*`: daño localizado, inventario sin negativos, moral) si el editor compilado existe. Lee el resumen: "NO DISPONIBLE" (sin Python o sin editor) no es un fallo del juego, es información.

## 5. Empaquetar un .exe (cuando el laboratorio funcione)

```powershell
.\Tools\Packaging\PackageWindows.ps1            # Development
.\Tools\Packaging\PackageWindows.ps1 -Configuration Shipping
```

El ejecutable queda en `Saved\Packages\Windows\`. En Shipping el menú F1 y los comandos dev quedan desactivados (por diseño).

## Problemas frecuentes

| Síntoma | Qué hacer |
|---|---|
| "No se encontró Unreal Engine" | UE no está en `Program Files\Epic Games` o es otra ruta: usa `-EngineRoot` o `$env:UE_ROOT` (paso 1). |
| Errores `error C2061/C2039` al compilar | Es normal en la primera compilación si tu motor no es exactamente 5.4: guarda el log completo y tráelo al agente (no es culpa de tu PC). |
| El editor abre pero Play no se mueve | Probablemente los assets de entrada no quedaron asignados: confirma que ejecutaste el paso 2 y revisa `IMC_BVDefault`/acciones según el log `BV_GENERATOR`. El fallback legacy debería mover WASD de todas formas: si ni eso va, anota qué teclas sí responden. |
| F1 no abre nada | Estás en build Shipping (F1 deshabilitado) o el mapa no es el laboratorio. En editor/Development debería funcionar. |
| Personaje de prueba sin cuerpo visible | Esperado hasta importar un humanoide (AS-001 en `ASSET_REQUIREMENTS.md`): la cápsula es el sustituto provisional honesto. |
| Poco FPS en el editor | Normal con efectos completos en editor; el objetivo 1080p/60 es para el juego compilado. Prueba escalado de resolución en ajustes y avisa con tu hardware. |
| Git quiere bajar binarios enormes | Para antes de hacer commit/push de `.uasset` grandes: primero `git lfs install` y revisión de licencia/tamaño con el agente. |

## Siguiente paso tras jugar el laboratorio

Di al agente qué tal ha ido con este formato breve: versión exacta de UE, ¿compiló a la primera?, ¿qué errores salieron (log), ¿se mueve/dispara/F1 funciona?, ¿qué paso manual hizo falta? Con eso se cierra la versión 0.0.1 y se valida en serio el prototipo 0.1.0.
