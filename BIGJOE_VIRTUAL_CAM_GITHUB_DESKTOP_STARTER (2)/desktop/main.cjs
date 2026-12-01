'use strict';

const { spawn } = require('node:child_process');
const fs = require('node:fs');
const path = require('node:path');
const { app, BrowserWindow, clipboard, dialog, Menu, safeStorage, session, shell } = require('electron');
const { APP_URL, isAppUrl, isAllowedExternalUrl } = require('./urls.cjs');
const { describeRequestedMedia } = require('./media-permissions.cjs');
const { createReceiverService } = require('./receiver.cjs');
const { loadOrCreateReceiverToken } = require('./receiver-token.cjs');

let mainWindow = null;
let receiver = null;
let receiverToken = null;
let shuttingDown = false;
let lastRecoveryAttempt = 0;
const hasSingleInstanceLock = app.requestSingleInstanceLock();

if (!hasSingleInstanceLock) app.quit();

app.on('second-instance', () => {
  if (mainWindow && !mainWindow.isDestroyed()) {
    if (mainWindow.isMinimized()) mainWindow.restore();
    mainWindow.focus();
  }
});

function openExternalSafely(url) {
  if (isAllowedExternalUrl(url)) {
    void shell.openExternal(url).catch(() => {});
  }
}

function configurePermissions() {
  // A website cannot receive camera/microphone permission automatically.
  // Permission is limited to the existing BIGJOE HTTPS origin and requires a user decision.
  session.defaultSession.setPermissionRequestHandler((webContents, permission, callback, details) => {
    if (!isAppUrl(webContents.getURL()) || permission !== 'media') {
      callback(false);
      return;
    }
    const devices = describeRequestedMedia(details && details.mediaTypes);
    if (!devices) {
      callback(false);
      return;
    }
    const win = BrowserWindow.fromWebContents(webContents) || mainWindow;
    if (!win || win.isDestroyed()) {
      callback(false);
      return;
    }
    void dialog.showMessageBox(win, {
      type: 'question',
      title: 'BIGJOE Virtual Cam — device access',
      message: `Allow BIGJOE Virtual Cam Studio to use your ${devices}?`,
      detail: 'This permission applies only to the BIGJOE HTTPS studio. Only allow it when you deliberately start a camera or microphone feature. You can stop capture in the studio or close this application.',
      buttons: ['Deny', 'Allow'],
      defaultId: 0,
      cancelId: 0,
      noLink: true
    }).then(({ response }) => callback(response === 1))
      .catch(() => callback(false));
  });
}

function updateReceiverStatus() {
  if (!mainWindow || mainWindow.isDestroyed() || !receiver) return;
  const status = receiver.getStatus();
  const output = status.active ? 'Output on' : 'Output stopped';
  const connection = !receiver.isListening() ? 'Receiver offline/recovering' :
    status.connected ? 'Connected' : 'Waiting for studio';
  mainWindow.setTitle(`BIGJOE Virtual Cam — ${output} — ${connection}`);
}

function runNativeSetup(operation) {
  const setupPath = path.join(process.resourcesPath, 'native', 'BigjoeVirtualCameraSetup.exe');
  if (!fs.existsSync(setupPath)) {
    return Promise.reject(new Error('Native camera setup is missing from this installation.'));
  }
  return new Promise((resolve, reject) => {
    const child = spawn(setupPath, [operation], {
      stdio: ['pipe', 'ignore', 'pipe'],
      windowsHide: true
    });
    let errorOutput = '';
    child.stderr.setEncoding('utf8');
    child.stderr.on('data', chunk => {
      errorOutput = (errorOutput + chunk).slice(-4096);
    });
    child.once('error', reject);
    child.once('close', (code, signal) => {
      if (code === 0) resolve();
      else reject(new Error(errorOutput.trim() || `Camera setup exited with ${signal || code}.`));
    });
    child.stdin.end(operation === '--install' ? `${receiverToken}\r\n` : undefined);
  });
}

function installApplicationMenu() {
  Menu.setApplicationMenu(Menu.buildFromTemplate([
    {
      label: 'Camera',
      submenu: [
        {
          label: 'START CAMERA',
          click: () => {
            void dialog.showMessageBox(mainWindow, {
              type: 'question',
              title: 'Start BIGJOE camera output?',
              message: 'Enable the authenticated local AI video receiver?',
              detail: 'This enables frame delivery to the native camera; it does not activate a physical camera by itself. The hosted studio must support this receiver, and its camera and microphone requests still require your separate approval.',
              buttons: ['Cancel', 'Start camera output'],
              defaultId: 0,
              cancelId: 0,
              noLink: true
            }).then(({ response }) => {
              if (response === 1) {
                receiver.setActive(true);
                updateReceiverStatus();
              }
            });
          }
        },
        {
          label: 'STOP CAMERA',
          click: () => {
            receiver.setActive(false);
            updateReceiverStatus();
          }
        },
        { type: 'separator' },
        {
          label: 'Copy receiver pairing token',
          click: () => {
            void dialog.showMessageBox(mainWindow, {
              type: 'warning',
              title: 'Pair this studio session',
              message: 'Copy the local receiver token?',
              detail: 'The token authorizes frame delivery to this Windows user. Share it only with the authorized BIGJOE studio pairing flow. The hosted studio in this repository has no sender/pairing implementation yet.',
              buttons: ['Cancel', 'Copy token'],
              defaultId: 0,
              cancelId: 0,
              noLink: true
            }).then(({ response }) => {
              if (response === 1) clipboard.writeText(receiverToken);
            });
          }
        },
        {
          label: 'Register native camera for this Windows user',
          click: () => {
            void dialog.showMessageBox(mainWindow, {
              type: 'question',
              title: 'Register BIGJOE Virtual Camera',
              message: 'Register the per-user Windows virtual camera?',
              detail: 'This stores the receiver token using Windows DPAPI and adds the BIGJOE camera for this Windows user. No administrator access is required.',
              buttons: ['Cancel', 'Register camera'],
              defaultId: 0,
              cancelId: 0,
              noLink: true
            }).then(async ({ response }) => {
              if (response !== 1) return;
              try {
                await runNativeSetup('--install');
                await dialog.showMessageBox(mainWindow, {
                  type: 'info',
                  title: 'Camera registered',
                  message: 'BIGJOE Virtual Camera is registered for this Windows user.',
                  detail: 'Select it in a compatible camera client. The hosted studio must still send authenticated JPEG frames to the local receiver.'
                });
              } catch (error) {
                console.error('Native camera registration failed:', error);
                await dialog.showMessageBox(mainWindow, {
                  type: 'error',
                  title: 'Camera registration failed',
                  message: 'BIGJOE Virtual Camera could not be registered.',
                  detail: error.message
                });
              }
            });
          }
        },
        {
          label: 'Unregister native camera',
          click: () => {
            void runNativeSetup('--uninstall').then(
              () => dialog.showMessageBox(mainWindow, {
                type: 'info',
                title: 'Camera removed',
                message: 'BIGJOE Virtual Camera registration and its saved token were removed.'
              }),
              error => {
                console.error('Native camera removal failed:', error);
                return dialog.showMessageBox(mainWindow, {
                  type: 'error',
                  title: 'Camera removal failed',
                  message: 'BIGJOE Virtual Camera could not be removed.',
                  detail: error.message
                });
              }
            );
          }
        },
        {
          label: 'Receiver status',
          click: () => {
            const status = receiver.getStatus();
            void dialog.showMessageBox(mainWindow, {
              type: 'info',
              title: 'BIGJOE receiver status',
              message: !receiver.isListening() ? 'Receiver service is offline; automatic recovery will retry.' :
                status.connected ? 'Connected — fresh AI frames received.' :
                  status.active ? 'Waiting for an authenticated studio frame.' : 'Camera output is stopped.',
              detail: 'The receiver is bound to 127.0.0.1:47981. A missing or expired frame produces black camera output.'
            });
          }
        },
        {
          label: 'Restart local receiver',
          click: () => {
            void receiver.close().then(() => receiver.start()).then(
              updateReceiverStatus,
              error => {
                console.error('Local receiver restart failed:', error);
                return dialog.showMessageBox(mainWindow, {
                  type: 'error',
                  title: 'Receiver restart failed',
                  message: 'The local receiver could not be restarted.',
                  detail: error.message
                });
              }
            );
          }
        }
      ]
    }
  ]));
}

function createWindow() {
  const win = new BrowserWindow({
    title: 'BIGJOE Virtual Cam',
    width: 1320,
    height: 840,
    minWidth: 900,
    minHeight: 600,
    backgroundColor: '#0B1F3A',
    autoHideMenuBar: false,
    webPreferences: {
      nodeIntegration: false,
      contextIsolation: true,
      sandbox: true,
      webSecurity: true,
      webviewTag: false
    }
  });
  mainWindow = win;
  installApplicationMenu();
  updateReceiverStatus();

  win.webContents.setWindowOpenHandler(({ url }) => {
    openExternalSafely(url);
    return { action: 'deny' };
  });

  win.webContents.on('will-navigate', (event, url) => {
    if (!isAppUrl(url)) {
      event.preventDefault();
      openExternalSafely(url);
    }
  });

  win.webContents.on('did-fail-load', (_event, errorCode, errorDescription, validatedURL, isMainFrame) => {
    if (isMainFrame && errorCode !== -3 && isAppUrl(validatedURL) && !win.isDestroyed()) {
      void dialog.showMessageBox(win, {
        type: 'warning',
        title: 'Studio is not available',
        message: 'The BIGJOE website could not be loaded.',
        detail: `${errorDescription}. Check your internet connection, then press Ctrl+R to retry.`,
        buttons: ['OK']
      });
    }
  });

  win.on('closed', () => { if (mainWindow === win) mainWindow = null; });
  void win.loadURL(APP_URL);
}

async function startApplication() {
  if (!hasSingleInstanceLock) return;
  receiverToken = await loadOrCreateReceiverToken({
    directory: path.join(app.getPath('userData'), 'receiver'),
    safeStorage
  });
  receiver = createReceiverService({ token: receiverToken });
  await receiver.start();
  app.on('before-quit', () => {
    shuttingDown = true;
    receiver.setActive(false);
    void receiver.close();
  });
  configurePermissions();
  createWindow();
  const statusMonitor = setInterval(updateReceiverStatus, 500);
  statusMonitor.unref();
  const recoveryMonitor = setInterval(() => {
    if (shuttingDown || receiver.isListening() || Date.now() - lastRecoveryAttempt < 5000) return;
    lastRecoveryAttempt = Date.now();
    void receiver.start().then(updateReceiverStatus, error => {
      console.error('Automatic local receiver recovery failed:', error);
    });
  }, 1000);
  recoveryMonitor.unref();
  app.on('activate', () => { if (BrowserWindow.getAllWindows().length === 0) createWindow(); });
}

void app.whenReady().then(startApplication).catch(error => {
  console.error('BIGJOE startup failed:', error);
  void dialog.showMessageBox({
    type: 'error',
    title: 'BIGJOE Virtual Cam could not start',
    message: 'The secure local receiver could not be initialized.',
    detail: error.message
  }).then(() => app.quit(), dialogError => {
    console.error('Could not display the startup error:', dialogError);
    app.quit();
  });
});

app.on('window-all-closed', () => {
  if (process.platform !== 'darwin') app.quit();
});
