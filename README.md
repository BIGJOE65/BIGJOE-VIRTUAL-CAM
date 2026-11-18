# BIGJOE Native Camera Check

This Windows 11 prototype checks whether a Media Foundation camera created without OBS is visible to calling apps. It publishes Microsoft's synthetic test pattern. It does not capture the webcam, send BIGJOE effects, or start calls.

## Build

1. Use a Windows 11 x64 test machine with the Visual Studio C++ desktop workload, CMake and Windows 11 SDK 10.0.22000.0 or newer.
2. Build and install Microsoft's Virtual Camera MSI using its sample instructions. The sample Media Source must be registered. The reference revision is 626f8b19c5f367602f2e89c6b314573d3776c9df.
   https://github.com/microsoft/Windows-Camera/tree/626f8b19c5f367602f2e89c6b314573d3776c9df/Samples/VirtualCamera
3. In a terminal from this directory, run:

   ```powershell
   cmake -S . -B build -A x64
   cmake --build build --config Release
   .\build\Release\BigjoeNativeCameraCheck.exe
   ```

## Build with GitHub Actions

Place the contents of this folder at the root of your GitHub repository, including the hidden `.github` folder. The workflow runs when the source is pushed, or manually from **Actions → Build BIGJOE Windows camera test utility → Run workflow** after it is on the default branch.

A successful run provides an unsigned x64 executable, its SHA-256 hash, this guide, and the signing script under **Artifacts**. After extracting that artifact, use `-Path .\BigjoeNativeCameraCheck.exe` when signing. Signing changes the hash. Use the new hash printed by the signing script for the signed file. The build does not install Microsoft's sample or test camera enumeration.

## Sign a Windows build

From Developer PowerShell for Visual Studio, run the included script against the compiled test utility. It uses a code-signing certificate available in the Windows certificate store and your provider's HTTPS timestamp URL. Add `-LocalMachineStore` if the certificate is in the machine store. For a cloud signer, follow your provider's signing workflow.

```powershell
.\Sign-Release.ps1 -Path .\build\Release\BigjoeNativeCameraCheck.exe -Thumbprint '<40 hex characters>' -TimestampUrl '<provider HTTPS timestamp URL>'
```

The script verifies the Authenticode signature and timestamp, then prints the SHA-256 hash of the signed file. Confirm the publisher shown by SignTool matches your signing identity. For a future BIGJOE release, sign the BIGJOE-owned EXE and DLL before packaging, then sign and verify the finished installer.

## Verify

- With the terminal running, select BIGJOE Virtual Camera Test Pattern in Windows Camera, WhatsApp Desktop and Telegram Desktop if listed. Restart a client after registration if it caches camera devices.
- In each compatible calling app, start a test call separately with a consenting participant. Verify the synthetic image remotely and check the microphone selected in the call app.
- Press Enter in the camera terminal. Verify the feed ends and the camera disappears after refreshing the client list. Record the Windows build and each client version with the result.
- Uninstall the Microsoft sample MSI after testing if it is no longer needed.

The next integration step is a BIGJOE-owned media source DLL that feeds processed studio frames to Windows. This prototype is source only and has no signed installer or confirmed client compatibility.
