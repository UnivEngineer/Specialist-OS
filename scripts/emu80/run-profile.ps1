[CmdletBinding()]
param(
    [Parameter(Mandatory, Position = 0)]
    [ValidateSet('MMX Flash + floppy + SD', 'MX ROM + floppy', 'RAMFOS')]
    [string] $Profile,
    [ValidateSet(2, 32, 48)]
    [int] $RomKiB = 48,
    [string] $EmulatorDirectory,
    [switch] $Build,
    [switch] $PrepareOnly,
    [switch] $ExternalFlash,
    [switch] $Mute
)

$ErrorActionPreference = 'Stop'
$launch = @{ PrepareOnly = $PrepareOnly }
if ($EmulatorDirectory) { $launch.EmulatorDirectory = $EmulatorDirectory }
if ($Build) {
    . (Join-Path $PSScriptRoot 'runtime.ps1')
    $flash = $Profile -eq 'MMX Flash + floppy + SD' -or ($Profile -eq 'MX ROM + floppy' -and $ExternalFlash)
    $runtime = Resolve-Emu80Runtime -Directory $EmulatorDirectory -Flash:$flash
    if (Test-Emu80RuntimeInUse $runtime) {
        Write-Host 'Please close Em80 and try again.' -ForegroundColor Red
        exit 1
    }
    $launch.EmulatorDirectory = $runtime
    if ($Profile -eq 'MX ROM + floppy' -and $ExternalFlash) {
        & (Join-Path $PSScriptRoot '../build/build-project.ps1') MX
    } else {
        & (Join-Path $PSScriptRoot '../build/build-profile.ps1') $Profile
    }
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
}

switch ($Profile) {
    'MMX Flash + floppy + SD' {
        . (Join-Path $PSScriptRoot 'runtime.ps1')
        $runtime = Resolve-Emu80Runtime -Directory $EmulatorDirectory -Flash
        $sd = (Test-Path -LiteralPath (Join-Path $runtime 'specialist-os/sd-pvv.img') -PathType Leaf) -or
              (Test-Path -LiteralPath (Join-Path $runtime 'spec/sd_spec.img') -PathType Leaf)
        & (Join-Path $PSScriptRoot 'run.ps1') -Flash -SyncProfileImages -SdPvv:$sd -Mute:$Mute @launch
        if (-not $?) { exit $LASTEXITCODE }
    }
    'MX ROM + floppy'  { & (Join-Path $PSScriptRoot 'run-mx.ps1') -RomKiB $RomKiB -Flash:$ExternalFlash -Mute:$Mute @launch }
    'RAMFOS'     { & (Join-Path $PSScriptRoot 'run-mx.ps1') -Ramfos -Mute:$Mute @launch }
}
if ($Build) { Write-Host 'Done.' }
