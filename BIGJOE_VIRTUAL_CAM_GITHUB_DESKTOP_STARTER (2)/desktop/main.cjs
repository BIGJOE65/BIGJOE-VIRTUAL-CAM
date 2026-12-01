'use strict';

const { app, BrowserWindow, dialog, session, shell } = require('electron');
const { APP_URL, isAppUrl, isAllowedExternalUrl } = require('./urls.cjs');
const { describeRequestedMedia } = require('./media-permissions.cjs');

let mainWindow = null;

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

function createWindow() {
  const win = new BrowserWindow({
    title: 'BIGJOE Virtual Cam',
    width: 1320,
    height: 840,
    minWidth: 900,
    minHeight: 600,
    backgroundColor: '#0B1F3A',
    autoHideMenuBar: true,
    webPreferences: {
      nodeIntegration: false,
      contextIsolation: true,
      sandbox: true,
      webSecurity: true,
      webviewTag: false
    }
  });
  mainWindow = win;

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

app.whenReady().then(() => {
  configurePermissions();
  createWindow();
  app.on('activate', () => { if (BrowserWindow.getAllWindows().length === 0) createWindow(); });
});

app.on('window-all-closed', () => {
  if (process.platform !== 'darwin') app.quit();
});
