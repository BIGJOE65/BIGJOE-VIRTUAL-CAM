# BIGJOE VIRTUAL CAM — WINDOWS DESKTOP BRIDGE

Status: **desktop integration starter / not production certified**.

## What this is

This repository contains a minimal, security-restricted Electron Windows desktop wrapper around the **existing AppDeploy BIGJOE Virtual Cam Studio website**:

https://bigjoe-virtual-cam-studio-9u2r7j.v2.appdeploy.ai/

It does **not** include the original AppDeploy React/backend source code. It does **not** install a virtual camera driver. It displays the live, existing BIGJOE camera studio in a desktop window; you can capture its clean, processed camera preview in OBS Studio and expose it through OBS Virtual Camera if the video-call application recognizes OBS.

This wrapper requires an internet connection for the AppDeploy studio. Your existing AppDeploy customer data and storage are not migrated or deleted.

## Publish from GitHub Desktop (Windows)

1. Extract this ZIP on your own Windows laptop.
2. Download GitHub Desktop from https://desktop.github.com/ and sign in to your GitHub user BIGJOE65.
3. In GitHub Desktop, **File > Add local repository**, choose the extracted folder. If prompted that no repository exists, select **Create a repository here**.
4. Name the repository `bigjoe-virtual-cam-desktop` and choose **Publish repository**.
5. **Keep this repository private**, particularly before reviewing the build and source dependencies.
6. On GitHub, open **Actions > BIGJOE Windows desktop build > Run workflow**. The workflow also runs on a push to main.
7. If the build succeeds, open the workflow run and download the `bigjoe-windows-unsigned-test-installer` artifact. Extract the artifact ZIP on Windows. Inspect the unsigned installer before installing; do not bypass unexpected OS security warnings.
8. Windows must validate the downloaded test installer, and any later public release requires authorized Authenticode signing. The GitHub workflow itself has not been executed or verified here.

## Develop on Windows

Install the latest supported Node.js LTS. From PowerShell in the extracted folder:

```powershell
npm install
npm run check
npm start
```

To build a local unsigned **test installer**:

```powershell
npm run dist:win
```

The produced file should appear in `release/`. Installation and camera behavior require physical device tests.

## OBS → Telegram or WhatsApp, when supported

1. Install OBS Studio only from https://obsproject.com/download.
2. Launch the BIGJOE desktop wrapper (or directly open the AppDeploy website in Chrome/Edge).
3. Click **Start camera** and grant webcam access. Set your approved filter and background. In **BIGJOE Video Call Companion**, choose **Windows laptop**, then **Open clean BIGJOE output**. This should fullscreen the processed canvas.
4. In OBS, create a new **Scene**. Click **Sources > + > Window Capture**; select the BIGJOE app's window (if it cannot capture fullscreen, restore to windowed mode or use Display Capture with privacy awareness). Crop to show only the camera preview, not private notifications.
5. Click **Start Virtual Camera** in OBS. Confirm the video is moving.
6. Open **Telegram Desktop** and check its available camera selector; choose **OBS Virtual Camera** if listed. Make a test call with a consenting participant.
7. Repeat separately in **WhatsApp Desktop**. **WhatsApp may not recognize or permit OBS Virtual Camera** in some Windows builds. This cannot be fixed simply by editing the BIGJOE website or GitHub repository.
8. Choose the laptop microphone in Telegram or WhatsApp separately. OBS Virtual Camera transports video, not call microphone audio.

If a video-call app does not list OBS Virtual Camera, use its normal hardware camera for now. Avoid third-party driver downloads or bypassing Windows security protections.

## Quality and security limitations

- AppDeploy currently hosts the studio. Only this desktop bridge is part of this repository; do **not** mistake it for an export of the full app source or backend.
- This Electron wrapper restricts in-app navigation to the BIGJOE AppDeploy HTTPS origin, blocks Node access from webpage code, and asks before camera/mic access.
- Some AppDeploy authentication popups and desktop screen-recording capabilities may not work inside this wrapper and need real device tests. In that case, use the live site in Chrome/Edge.
- The build artifact is **unsigned**, **unverified on physical Windows devices**, and **not approved for public distribution**.
- Before production, review Electron dependencies, integrate a code-signing certificate through approved GitHub Secrets, test installer/uninstall and update behavior, verify privacy and microphone/camera access, and complete an independent security review.
- For an actual proprietary **BIGJOE virtual camera device**, separate native driver/virtual-camera implementation and Windows registration and signing are needed. OBS is an interim dependency, not a branded BIGJOE camera driver.

## Helpful links

- Live BIGJOE studio: https://bigjoe-virtual-cam-studio-9u2r7j.v2.appdeploy.ai/
- AppDeploy dashboard: https://dashboard.appdeploy.ai/
- OBS Virtual Camera guide: https://obsproject.com/kb/virtual-camera-guide
- GitHub Desktop: https://desktop.github.com/
