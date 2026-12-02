# Production device acceptance and release gates

This checklist separates what automated builds can verify from what requires an actual Windows device and an authorized hosted-studio integration. Do not mark a gate passed without retaining the evidence described below.

## Current verified scope

- The repository contains a Windows Media Foundation video source, an authenticated loopback JPEG receiver/reader, Windows secure-storage and DPAPI-protected session tokens, user-scoped camera registration, visible `BIGJOE AI OUTPUT` pixels, regression tests, an Electron wrapper with explicit camera/microphone consent prompts and output controls, and unsigned installer definitions.
- The frame reader requires an authenticated `GET http://127.0.0.1:47981/frame` response, expects bounded `image/jpeg` data at 640x360, rejects redirects, and blanks expired or invalid frames.
- The hosted-studio source/backend and the client-side sender/pairing UI that transmits hosted AI frames to this receiver are **not included**. The receiver implementation and mock contract tests are not evidence that the hosted service supports this protocol.
- There is no virtual microphone, audio router, or audio/video synchronization implementation. The wrapper's microphone permission prompt only grants access to the selected physical microphone; it does not route microphone audio through the camera.
- GitHub-hosted Windows runners can compile and test native components but cannot establish physical-device enumeration, client compatibility, real camera lifecycle behavior, or microphone routing.

## Blockers before production

- [ ] Obtain and review the authorized hosted-studio sender/API source and document its consent, session lifecycle, and data-flow behavior.
- [x] Implement the local loopback receiver with authenticated frame delivery, payload/media validation, bounded requests, token protection, explicit output enable/disable, and receiver status.
- [ ] Implement and test the AppDeploy-side frame sender/pairing UI that obtains frames only after explicit user action, handles session expiry/revocation, and stops cleanly. The hosted app must actually connect to the receiver; a local receiver/mock is insufficient.
- [ ] Define whether audio is in scope. If AI/audio must be exposed as a virtual microphone, specify the authorized audio source, consent UX, format, latency, clock/drift policy, and supported call clients before implementing a separately reviewed and signed audio device component. If audio is not in scope, state that explicitly in product UX and release notes; do not imply that the camera routes audio.
- [ ] Add lifecycle and recovery acceptance for camera activation/deactivation, receiver unavailable, rejected/revoked token, receiver restart, rapid client start/stop, and application exit. Confirm stale content becomes black and disclosure remains visible whenever output is presented.
- [ ] Complete installer acceptance on a clean Windows 11 x64 device: per-user install, registration, repair/reinstall, token replacement, uninstall while idle, uninstall while a client is using the camera, retry after removal failure, and confirmation no unrelated registry entries/files are removed.
- [ ] Validate the signed package and dependencies using `RELEASE.md`; include an SBOM, advisory review, signer/timestamp verification, and post-signing hashes.

## Device acceptance record

For each test, record the tester/date, exact source commit and artifact SHA-256, Windows edition/build/architecture, device model, camera/microphone endpoints, application versions, expected result, observed result, and logs/screenshots that do not reveal tokens or personal data.

- [ ] Primary client: WhatsApp Desktop on Windows 11 x64. Verify camera enumeration, AI frame delivery, start/stop, and a live call.
- [ ] Additional clients, in order: Telegram Desktop, Chrome, Microsoft Teams, and Zoom. Record each client version and test result separately; compatibility in one client does not imply compatibility in another.
- [ ] Camera appears in Windows and each explicitly supported call client after install/restart as needed.
- [ ] The actual hosted AI output is delivered, is fresh, and visibly shows `BIGJOE AI OUTPUT` to the remote participant.
- [ ] Output switches to black on invalid/expired/revoked session and recovers only after an authorized session is restored.
- [ ] Start, stop, repeated start/stop, client exit, wrapper exit, receiver restart, sleep/resume, and removal behave safely without stuck capture or stale frames.
- [ ] Camera and microphone permissions name the device types requested; deny, cancel, and window-close paths do not grant access. Capture starts only on deliberate user action and has a clear stop path.
- [ ] If audio routing is approved and implemented, test physical/virtual selection, A/V sync, drift over a representative call, mute/unmute, device changes, and recovery. Otherwise mark audio routing **out of scope / not implemented**.
- [ ] Installer, upgrade/repair, rollback after failure, and uninstaller pass on a clean device and do not require elevated privileges unless the approved design explicitly changes that.
- [ ] Authenticode signatures and timestamps validate, the publisher is correct, and published hashes match the final signed files.

## Release decision

The current state is **not production accepted**. In particular, end-to-end AI frame delivery, virtual microphone/audio synchronization, physical camera acceptance, and signed release verification remain open. Keep the pull request in draft until the required device acceptance evidence is complete. No OBS dependency is required or permitted by this project scope.
