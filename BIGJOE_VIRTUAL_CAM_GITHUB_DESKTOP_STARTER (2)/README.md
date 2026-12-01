# BIGJOE Virtual Cam — hosted studio desktop wrapper

This Electron application opens the existing BIGJOE Virtual Cam Studio hosted at:

https://bigjoe-virtual-cam-studio-9u2r7j.v2.appdeploy.ai/

The hosted studio source and backend are not included. The wrapper includes a loopback-only receiver, but the hosted studio still needs a sender/pairing implementation to forward AI frames. See the repository-root README for the local receiver contract and verification limits.

## Run and package on Windows

Install a supported Node.js LTS release, then run in this directory:

```powershell
npm install
npm run check
npm start
npm run dist:win
```

`npm run dist:win` produces an unsigned x64 NSIS installer in `release/`. Build the native targets first; the installer packages the receiver-enabled desktop app, native camera setup utility, and Media Foundation activation DLL. Its uninstaller removes the per-user camera registration before deleting those native files. The Windows GitHub Actions workflow builds and tests both native and Node components before creating the one unified installer. Neither build signs the package or validates camera behavior on a physical device.

## Device permissions and privacy

The application starts its receiver on `127.0.0.1:47981` automatically, stores its random 256-bit token using Windows secure storage, and starts with camera output disabled. Use the Camera menu to explicitly start/stop output, check receiver status, pair the studio, register the native camera, or remove it. The standalone app uninstaller also removes the per-user native camera registration and aborts safely if removal fails. Start/stop controls the local receiver; it does not itself activate a physical camera. Frame sending still requires an authorized hosted-studio implementation.

The application disables renderer Node integration, enables context isolation and sandboxing, restricts navigation to the exact BIGJOE HTTPS origin, and denies unexpected media types. A native confirmation dialog names the physical camera and/or microphone requested by the hosted page before granting access. Deny requests you did not initiate.

The call application should use the physical microphone you select. The native virtual camera is video-only; no virtual microphone or audio routing driver is included. This project has no OBS dependency.

## Acceptance limitations

The hosted studio may need internet access and may change independently of this repository. Confirm sign-in, camera and microphone permission prompts, in-studio start/stop controls, frame pairing/delivery, and call behavior on a real Windows device. CI tests the local receiver contract but cannot establish that the hosted app sends frames to it or that a specific call client enumerates the camera.
