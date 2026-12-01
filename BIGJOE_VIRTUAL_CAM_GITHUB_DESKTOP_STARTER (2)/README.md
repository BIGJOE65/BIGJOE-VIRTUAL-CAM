# BIGJOE Virtual Cam — hosted studio desktop wrapper

This Electron application opens the existing BIGJOE Virtual Cam Studio hosted at:

https://bigjoe-virtual-cam-studio-9u2r7j.v2.appdeploy.ai/

The hosted studio source and backend are not included. The wrapper does not implement AI processing or a receiver that forwards hosted output to the native Windows Media Foundation camera. See the repository-root README for the native camera, local receiver contract, and verification limits.

## Run and package on Windows

Install a supported Node.js LTS release, then run in this directory:

```powershell
npm install
npm run check
npm start
npm run dist:win
```

`npm run dist:win` produces an unsigned x64 NSIS installer in `release/`. The Windows GitHub Actions workflow runs the Node regression tests and creates an unsigned test installer. Neither build signs the package or validates camera behavior on a physical device.

## Device permissions and privacy

The application disables renderer Node integration, enables context isolation and sandboxing, restricts navigation to the exact BIGJOE HTTPS origin, and denies unexpected media types. A native confirmation dialog names the physical camera and/or microphone requested by the hosted page before granting access. Deny requests you did not initiate.

The call application should use the physical microphone you select. The native virtual camera is video-only; no virtual microphone or audio routing driver is included. This project has no OBS dependency.

## Acceptance limitations

The hosted studio may need internet access and may change independently of this repository. Confirm sign-in, camera and microphone permission prompts, in-studio start/stop controls, and call behavior on a real Windows device. CI only compiles and tests the wrapper and native code; it cannot establish that the hosted app sends frames to the local receiver or that a specific call client enumerates the camera.
