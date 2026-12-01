# BIGJOE Virtual Camera for Windows

This repository builds a user-scoped Windows Media Foundation virtual camera and a separate Electron wrapper for the existing BIGJOE hosted studio. The native camera is a software Media Foundation source; it does not depend on OBS or install a kernel camera driver.

## What is included

- `windows-reader/`: native Media Foundation source, authenticated JPEG frame reader, camera registration utility, and Windows regression tests.
- `BIGJOE_VIRTUAL_CAM_GITHUB_DESKTOP_STARTER (2)/`: security-restricted Electron wrapper for the hosted BIGJOE studio, a loopback-only authenticated frame receiver, consent-gated local output controls, and Node regression tests. Its media permission prompt covers camera and microphone requests separately from the native camera.
- `.github/workflows/windows-production.yml`: Windows x64 build, tests, and one unified unsigned standalone installer containing the desktop wrapper, local receiver, native setup utility, and Media Foundation camera DLL.
- `RELEASE.md` and `DEVICE-ACCEPTANCE.md`: release-signing guidance and the production/device acceptance gates.

The studio website/backend source is not in this repository. The desktop wrapper now supplies the secure local receiver and generates a random 256-bit session token protected by Windows secure storage; the same token is stored by the native setup utility with DPAPI. The hosted studio does not yet include a sender/pairing flow in this checkout, so no AI frames are delivered until that authorized AppDeploy-side integration is made. Without a fresh valid frame, the native source emits a black frame with the disclosure watermark. Do not treat a successful build or registration as proof of live AI delivery.

## Build and regression tests (Windows)

Use Windows 11 (build 22000 or newer), Visual Studio 2022 C++ tools, CMake 3.21+, and a Windows 11 SDK. From the repository root in a Visual Studio Developer PowerShell:

```powershell
cmake -S windows-reader/media-foundation -B build -A x64
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

The tests cover Media Foundation source/stream behavior, sample timestamps and request tokens, output disclosure pixels, and the DLL activation factory. They do not enumerate a physical camera or make a video call.

The GitHub Actions workflow runs the native x64 build and tests on Windows runners, checks and packages the Electron wrapper, and creates unsigned installers. CI does not exercise camera enumeration, consent dialogs, microphone routing, installer UI, or physical hardware.

## Install, register, and remove

Download and run `BIGJOE-Virtual-Cam-Setup-<version>.exe` from the `bigjoe-unified-windows-x64-unsigned` workflow artifact on a Windows 11 x64 test device. The per-user installer needs no administrator privileges and contains the Electron studio wrapper, receiver, native setup utility, and Media Foundation camera DLL. Launch BIGJOE Virtual Cam, then use its Camera menu to register or remove the native camera; registration passes the token through a private process pipe and stores it with Windows DPAPI.

The setup tool:

1. Protects the token with Windows DPAPI for the current Windows user.
2. Registers the native source COM class under that user's `HKCU\Software\Classes`.
3. Registers the software camera through `MFCreateVirtualCamera` for that user.

The encrypted token is stored under `%LOCALAPPDATA%\BIGJOE\VirtualCam`. The source requests only `http://127.0.0.1:47981/frame`, disables redirects, cookies and authentication negotiation, requires a bearer token, accepts bounded JPEG responses only, and expires stale frames to black. The frame carries a visible **BIGJOE AI OUTPUT** label. Uninstall removes the virtual camera registration, matching BIGJOE COM registration, and saved token.

The Electron app starts its receiver automatically but leaves camera output disabled until the user chooses **START CAMERA**. It binds only to `127.0.0.1:47981`. The hosted sender must POST a 640x360 `image/jpeg` frame to `/frame` with `Authorization: Bearer <64-character-token>`; the native camera reads fresh frames through authenticated `GET /frame`. Requests are bounded, rate-limited, checked for the exact studio origin when browser CORS is used, and limited to the expected JPEG dimensions and media type. A `401`, inactive receiver, invalid image, or stale frame produces black output. Use the Camera menu's pairing action to copy the token only into an authorized studio flow; never include it in URLs or logs. The hosted sender/pairing flow is not included in this repository yet.

## Camera and microphone use

After registration, select **BIGJOE Virtual Camera Windows Virtual Camera** (Windows may append the words “Windows Virtual Camera”) in a compatible Windows camera selector. The calling app controls when it starts and stops the video stream. Stop capture in the calling app or remove the camera with the uninstaller.

The native source currently advertises one fixed 640x360, 10-fps format. Start/stop is controlled by the calling app; image effects, device format selection, and other hosted-studio camera controls are not exposed by the native source.

The Electron wrapper asks before granting the hosted studio access to the requested physical camera and/or microphone. Select the intended physical microphone in the studio or calling application. This project does **not** create a virtual microphone or reroute call audio: a virtual microphone requires a separately designed, signed, and tested audio device component. The native Media Foundation source transports video only.

The hosted studio source is unavailable here, so there is no verified bridge that forwards its processed frames or exposes its camera controls to the native source. The token prompt and receiver interface are integration points, not proof that the hosted app supports them.

## Release and device acceptance

CI artifacts are unsigned test builds. Before public distribution, review dependencies, sign the native DLL, setup utility, and installer using an authorized Authenticode certificate, then verify the signed outputs and their hashes. Do not distribute unsigned artifacts as production releases.

See [`RELEASE.md`](RELEASE.md) for signing controls and artifact order, and [`DEVICE-ACCEPTANCE.md`](DEVICE-ACCEPTANCE.md) for the open production gates and test record. End-to-end AI frame delivery, audio routing/synchronization, hardware/client behavior, and installer device acceptance have not been established by CI. Keep this pull request in draft until actual device acceptance testing passes.

No OBS dependency is required or introduced.
