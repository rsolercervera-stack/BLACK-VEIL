// BLACK VEIL — experimental Electron launcher (V3 Phase A scaffold).
// Purpose: run the built game (npm run build -> dist/) in a desktop shell
// with GPU-friendly Chromium switches, on machines where the browser
// picks an integrated/software adapter for WebGL2.
//
// HONEST STATUS: scaffold only — not yet validated on the target machine
// (the sandbox has no GPU/Electron display). Validation = launch it and
// read the game's P panel: the GPU line must show the discrete/high-
// performance adapter. On dual-GPU Windows laptops the reliable lever is
// Windows Settings > System > Display > Graphics > "Black Veil" =
// High performance, set this app (or chrome.exe) as an explicit entry.

const { app, BrowserWindow } = require('electron');
const path = require('node:path');
const fs = require('node:fs');

// GPU switches (must be appended before app is ready / first window).
app.commandLine.appendSwitch('ignore-gpu-blocklist');
app.commandLine.appendSwitch('enable-gpu-rasterization');
app.commandLine.appendSwitch('force_high_performance_gpu');
app.commandLine.appendSwitch('disable-gpu-sandbox');

function distIndex() {
  return path.join(__dirname, '..', 'dist', 'index.html');
}

function createWindow() {
  const win = new BrowserWindow({
    width: 1600,
    height: 900,
    backgroundColor: '#0c100c',
    autoHideMenuBar: true,
    webPreferences: {
      contextIsolation: true,
      nodeIntegration: false,
      spellcheck: false,
    },
  });
  win.webContents.on('console-message', (_ev, level, message) => {
    // Forward the game's [BVForest] GPU line to the terminal.
    if (message.startsWith('[BVForest]')) console.log(message);
    void level;
  });
  const index = distIndex();
  if (fs.existsSync(index)) {
    win.loadFile(index);
  } else {
    win.loadURL('data:text/html,' + encodeURIComponent(
      '<body style="background:#111;color:#ddd;font-family:monospace;padding:2rem">' +
      'Falta dist/index.html — ejecuta primero: cd forest-map &amp;&amp; npm run build</body>'));
  }
}

app.whenReady().then(createWindow);
app.on('window-all-closed', () => app.quit());
