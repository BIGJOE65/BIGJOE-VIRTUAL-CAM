# Windows release and code-signing procedure

This project is **not ready for production release** until the hosted-studio sender, audio scope, and device-acceptance gates in `DEVICE-ACCEPTANCE.md` are complete. CI produces one unsigned unified standalone installer and it must not be presented as a production release.

## Signing prerequisites

- Use an organization-approved Authenticode code-signing certificate and trusted signing provider. Prefer a hardware-backed or cloud signing key; never commit a private key, PFX, password, or signing token to this repository or a build artifact.
- Restrict signing credentials to a protected release workflow/environment and authorized maintainers. Require review of the exact source revision and build artifacts before signing.
- Use a trusted RFC 3161 timestamp service over HTTPS. Record the signer identity, certificate chain, timestamp, source commit, toolchain versions, dependency inventory, and final SHA-256 hashes in the release record.
- Pin and review third-party GitHub Actions by full commit SHA before enabling a public signing workflow. The current CI workflows are validation/build workflows, not a credentialed signing pipeline.

## Required artifact order

1. Build the native x64 targets, run all CTest, frame-reader and wrapper checks, then build and test the unified standalone installer on Windows.
2. Review dependencies and generate a software bill of materials. Investigate advisories and provenance for Electron, electron-builder, npm transitive packages, and the Windows toolchain. Do not treat pinned direct npm versions as a locked transitive dependency graph; the desktop package currently has no committed npm lockfile.
3. Sign the native activation DLL and native setup executable. Verify each signature and timestamp with `signtool verify /pa /all /v <file>` (or the approved equivalent).
4. Package the signed native files with the receiver and hosted-studio wrapper in the unified NSIS installer. Sign the finished installer after packaging.
5. Verify the unified installer's publisher and timestamp as well.
6. Recompute SHA-256 hashes **after signing** and publish the exact hashes alongside the signed files. Hashes of unsigned CI artifacts do not apply to signed outputs.
7. Test the signed installers on a clean Windows 11 x64 machine, including upgrade/reinstall and uninstall. Record OS build, client versions, test results, signer identity, commit, and artifact hashes.

Example verification commands from an approved Developer PowerShell (replace paths and timestamp URL with organization-approved values):

```powershell
signtool sign /fd SHA256 /tr $TimestampUrl /td SHA256 /sha1 $CertificateThumbprint .\BigjoeCameraActivation.dll
signtool sign /fd SHA256 /tr $TimestampUrl /td SHA256 /sha1 $CertificateThumbprint .\BigjoeVirtualCameraSetup.exe
signtool verify /pa /all /v .\BigjoeCameraActivation.dll
signtool verify /pa /all /v .\BigjoeVirtualCameraSetup.exe
```

Sign the final installer only after the setup executable and DLL have been signed and packaged. Keep signing credentials outside the repository and out of logs. Do not run these example commands with an untrusted or unspecified certificate/provider.

## Release decision

Do not promote a build to production until all required gates in `DEVICE-ACCEPTANCE.md` are evidenced and reviewed. In particular, this repository does not include the hosted-studio source or a frame sender, and it does not implement a virtual microphone or audio routing/synchronization. Signing cannot close those functional gaps. Keep PR #2 in draft until actual device acceptance testing passes.
