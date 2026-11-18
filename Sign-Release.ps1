[CmdletBinding()]
param(
    [Parameter(Mandatory)]
    [string] $Path,

    [Parameter(Mandatory)]
    [ValidatePattern('^[0-9A-Fa-f]{40}$')]
    [string] $Thumbprint,

    [Parameter(Mandatory)]
    [uri] $TimestampUrl,

    [switch] $LocalMachineStore
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

if (-not $TimestampUrl.IsAbsoluteUri -or $TimestampUrl.Scheme -ne 'https') {
    throw 'Use the HTTPS RFC 3161 timestamp URL supplied by your signing provider.'
}

$file = Get-Item -LiteralPath $Path
if ($file.PSIsContainer -or $file.Extension -notin '.exe', '.dll', '.msi') {
    throw 'Select a compiled EXE, DLL, or MSI file.'
}

$signTool = (Get-Command signtool.exe -CommandType Application).Source
$signArguments = @('sign', '/sha1', $Thumbprint, '/fd', 'SHA256',
                   '/tr', $TimestampUrl.AbsoluteUri, '/td', 'SHA256')
if ($LocalMachineStore) { $signArguments += '/sm' }
$signArguments += $file.FullName
& $signTool @signArguments
if ($LASTEXITCODE -ne 0) {
    throw "SignTool signing failed with exit code $LASTEXITCODE."
}

& $signTool verify /pa /v /tw $file.FullName
if ($LASTEXITCODE -ne 0) {
    throw "SignTool verification failed or warned with exit code $LASTEXITCODE. Review the output before distributing."
}
Get-FileHash -Algorithm SHA256 -LiteralPath $file.FullName
