# Signs the three programs in dist\ so Windows (SmartScreen) and antivirus trust them more.
# You need a code-signing certificate. Either:
#   .\sign.ps1 -Pfx C:\path\cert.pfx -Password "pfx password"   (a certificate file)
#   .\sign.ps1 -Thumbprint ABCDEF...                             (one installed in Windows)
#   .\sign.ps1 -SelfSigned                                       (makes a free test certificate:
#                                                                 only THIS PC can be made to trust it)
# A certificate from a public authority (or Azure Trusted Signing) is what removes the SmartScreen
# warning for other people; a self-signed one does not.
param([string]$Pfx, [string]$Password, [string]$Thumbprint, [switch]$SelfSigned)
$tool = Get-ChildItem "${env:ProgramFiles(x86)}\Windows Kits\10\bin\*\x64\signtool.exe" -ErrorAction SilentlyContinue |
        Sort-Object FullName | Select-Object -Last 1
if (-not $tool) { throw "signtool.exe not found (install the Windows SDK)." }
if ($SelfSigned) {
    $cert = New-SelfSignedCertificate -Type CodeSigningCert -Subject "CN=Noted (self-signed)" -CertStoreLocation Cert:\CurrentUser\My
    $Thumbprint = $cert.Thumbprint
    "Made a test certificate: $Thumbprint"
}
$sign = @('sign', '/fd', 'SHA256', '/tr', 'http://timestamp.digicert.com', '/td', 'SHA256')
if ($Pfx) { $sign += @('/f', $Pfx, '/p', $Password) }
elseif ($Thumbprint) { $sign += @('/sha1', $Thumbprint) }
else { throw "Give -Pfx, -Thumbprint or -SelfSigned." }
foreach ($name in 'Noted.exe', 'Noted-Portable.exe', 'Noted-Setup.exe') {
    & $tool.FullName @sign "$(Split-Path -Parent $PSScriptRoot)\dist\$name"
}
& $tool.FullName verify /pa "$(Split-Path -Parent $PSScriptRoot)\dist\Noted.exe"

