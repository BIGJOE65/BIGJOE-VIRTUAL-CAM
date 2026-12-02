# Read-only hardware checks. Run in PowerShell on the Windows laptop.
Write-Host 'Windows operating system:'
Get-CimInstance Win32_OperatingSystem | Select-Object Caption, Version, OSArchitecture
Write-Host 'Available webcams:'
Get-PnpDevice -Class Camera -PresentOnly -ErrorAction SilentlyContinue | Select-Object FriendlyName, Status
Write-Host 'Microphone input endpoints:'
Get-PnpDevice -Class AudioEndpoint -PresentOnly -ErrorAction SilentlyContinue | Where-Object { $_.FriendlyName -match 'Microphone|Mic|Input' } | Select-Object FriendlyName, Status
Write-Host 'OBS Studio installation:'
$obs = Join-Path $env:ProgramFiles 'obs-studio\bin\64bit\obs64.exe'
if (Test-Path -LiteralPath $obs -PathType Leaf) {
  Get-Item -LiteralPath $obs | Select-Object FullName, Length, LastWriteTime
  Get-AuthenticodeSignature -LiteralPath $obs | Select-Object Status, StatusMessage
} else { Write-Host 'Not at default location; OBS may be installed elsewhere.' }
Write-Host 'A BIGJOE Windows test installer must be signed before public distribution.'
