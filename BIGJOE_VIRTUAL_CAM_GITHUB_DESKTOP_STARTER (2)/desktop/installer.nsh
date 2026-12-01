!macro customUnInstall
  IfFileExists "$INSTDIR\resources\native\BigjoeVirtualCameraSetup.exe" bigjoeCameraUninstall bigjoeCameraUninstallDone
  bigjoeCameraUninstall:
    nsExec::ExecToLog '"$INSTDIR\resources\native\BigjoeVirtualCameraSetup.exe" --uninstall'
    Pop $0
    StrCmp $0 "0" bigjoeCameraUninstallDone
    MessageBox MB_ICONSTOP|MB_OK "Camera removal failed. The installed files were kept so you can retry safely."
    Abort
  bigjoeCameraUninstallDone:
!macroend
