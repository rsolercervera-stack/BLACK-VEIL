// Headless DOM stub for the perf bench: materials.ts builds CanvasTextures
// at import/construction time, which needs document.createElement('canvas')
// outside a browser. A Proxy context absorbs every 2D call.

type Ctx = Record<string, unknown>;

function makeCtx(): Ctx {
  const gradient = { addColorStop(): void { /* stub */ } };
  return new Proxy({}, {
    get(_t, prop) {
      if (prop === 'createLinearGradient' || prop === 'createRadialGradient') return () => gradient;
      if (prop === 'createImageData') return (w: number, h: number) => ({ width: w, height: h, data: new Uint8ClampedArray(w * h * 4) });
      if (prop === 'canvas') return undefined;
      return () => undefined;
    },
    set() { return true; },
  }) as Ctx;
}

export function installStub(): void {
  const g = globalThis as unknown as Record<string, unknown>;
  g.document = {
    createElement: (tag: string) => {
      if (tag === 'canvas') {
        return { width: 0, height: 0, style: {}, getContext: () => makeCtx() };
      }
      return { style: {}, getContext: () => makeCtx() };
    },
  };
  if (!g.window) g.window = g;
  g.innerWidth = 1920;
  g.innerHeight = 1080;
}
