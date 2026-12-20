# Licencias de recursos — BLACK VEIL (vertical slice)

## PolyHaven (texturas CC0 descargables)

- **Fuente:** https://polyhaven.com/textures — API oficial: `https://api.polyhaven.com/files/{id}` y `https://api.polyhaven.com/assets?t=textures`.
- **Licencia:** CC0 1.0 (dominio público). Verificado en la página oficial
  https://polyhaven.com/license el 2026-12-20: «All assets … are licensed as
  CC0», sin obligación de atribución y con redistribución permitida,
  incluso dentro de un producto vendido.
- **Autores:** contribuidores de Poly Haven (registrados por-asset en el
  manifiesto de resolución en tiempo de descarga).
- **Uso en este proyecto:** `resolve_assets.py` verifica cada ID contra la
  API en vivo (solo descarga si la API confirma existencia, tamaño y md5);
  `download_assets.py` verifica md5 tras descargar y registra SHA256.
  Los archivos descargados viven en caché local (fuera de Git):
  `%LOCALAPPDATA%\BlackVeilAssetCache` o la ruta de `BV_ASSET_CACHE`.
- **Estado verificado remotamente:** el endpoint de archivos de
  `concrete_floor` y la página de licencia se consultaron el 2026-12-20.
  El resto de entradas del manifiesto son *candidatas* resueltas en vivo;
  si la API no confirma un ID, la entrada se marca como fallida y se usa
  la textura procedural equivalente. Nada se descarga "a ciegas".

## Texturas procedurales (originales del proyecto)

`Tools/Assets/generate_procedural_textures.py` genera PNG originales
(ruido tileable, metal cepillado, madera, grava, señal de peligro y cara
de blanco) con Python estándar. Son obra del proyecto; sin restricciones.

## Audio procedural provisional (original del proyecto)

`Tools/Audio/generate_provisional_audio.py` sintetiza WAV originales
(disparos, recarga, clic en vacío, impacto, paso). Son efecto-sonido
conceptual provisional, claramente distinguido del audio final, que se
seleccionará de fuentes con licencia verificada (p. ej. Freesound/Pixabay)
registrándolo aquí antes de su uso.

## Fab y otras fuentes con acceso controlado (manual)

Ningún recurso de Fab u otra tienda con login es necesario para este
slice. Si en el futuro se selecciona uno, debe registrarse aquí ANTES de
importarlo: URL exacta de la tienda, autor, nombre y URL de la licencia,
confirmación escrita de uso en videojuegos + redistribución integrada en
el ejecutable, tamaño y pasos manuales. "Gratuito" no implica libre de
restricciones; sin esa verificación no se importa.

## Mannequin de Unreal Engine

Los scripts de editor pueden REFERENCIAR (no copiar ni redistribuir) el
maniquí del motor instalado (`/Engine/Characters/Mannequins/...`) en el
PC del propietario. Esos recursos pertenecen a Epic Games y no se suben
a este repositorio.
