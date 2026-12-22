# BLACK VEIL — lanzador de escritorio (experimental, Fase A)

Scaffold Electron para ejecutar el build de producción en una ventana
de escritorio con switches de GPU favorables. **Sin validar aún en la
máquina objetivo** (ver `docs/PERF_V3_A.md`, sección «Lanzador»).

```bash
cd forest-map
npm run build          # genera dist/
cd desktop
npm install            # instala electron (descarga de ~100 MB)
npm start
```

Validación: en el juego pulsa `P` y comprueba que la línea GPU muestra
el adaptador discreto/de alto rendimiento y compara FPS/ms con el
navegador en la misma escena (centro, quieto). Si no cambia nada, el
cuello no es la elección de GPU: en Windows, asigna esta app (o tu
navegador) como «Alto rendimiento» en
Configuración → Sistema → Pantalla → Gráficos.
