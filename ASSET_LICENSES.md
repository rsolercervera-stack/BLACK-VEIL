# ASSET_LICENSES — BLACK VEIL

Registro de licencias verificadas por recurso incorporado. **Nada entra al repositorio sin estar registrado aquí con su licencia exacta y ruta.**

## Recursos del motor utilizados por el código/generador

| Recurso | Uso en el proyecto | Licencia / base |
|---|---|---|
| Primitivas `/Engine/BasicShapes/Cube.Cube` (y formas básicas) | Graybox del laboratorio y `ABVResettableProp` por defecto | Contenido incluido con Unreal Engine, usable en proyectos UE según los términos oficiales de Epic. No redistribuir el motor. |
| Mapa plantilla `/Engine/Maps/Templates/TestMap` | Mapa de transición por defecto en `DefaultEngine.ini` | Contenido del motor (mismo caso anterior) |
| Maniquí estándar de UE (si el propietario decide usarlo) | Referencia de nomenclatura de huesos para `DA_BVRegionProfile_Mannequin` | Contenido de Epic incluido con UE. Verificar los términos vigentes del EULA antes de distribuir/binarios comerciales. |

## Recursos propios del proyecto

Código C++, scripts, documentación y cualquier asset futuro creado por el proyecto: propiedad del proyecto/propietario, salvo que un fichero concreto indique otra cosa.

## Recursos de terceros

**Ninguno incorporado todavía.** Cuando se añada el primero:

1. Añadir fila en `ASSET_REQUIREMENTS.md` (ID, fuente, ruta destino).
2. Añadir fila aquí con: nombre, autor/fuente, URL, licencia exacta (texto/enlace), fecha de verificación, versión y notas de redistribución.
3. Si la licencia exige atribución en créditos, reflejarla en la futura pantalla de créditos y en el ejecutable.

> Verificado el 2026-12-20: el repositorio no contiene assets binarios de terceros (`.uasset/.umap/.fbx/.wav`): solo código, configuración, scripts y documentación.
