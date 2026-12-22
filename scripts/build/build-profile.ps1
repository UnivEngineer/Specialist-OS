[CmdletBinding()]
param(
    [Parameter(Mandatory, Position = 0)]
    [ValidateSet('MMX Flash + floppy + SD', 'MX ROM + floppy', 'RAMFOS')]
    [string] $Profile,
    [switch] $Force,
    [switch] $ComponentsReady
)

Write-Host "[build] Profile '$Profile' started"
$timer = [Diagnostics.Stopwatch]::StartNew()
try {
    $ErrorActionPreference = 'Stop'
    $buildImage = Join-Path $PSScriptRoot '../images/build-image.ps1'

    switch ($Profile) {
        'MMX Flash + floppy + SD' {
            if (-not $ComponentsReady) {
                & (Join-Path $PSScriptRoot 'build-project.ps1') OS -Force:$Force
                if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
            }
            & $buildImage Games2M -Force:$Force
            if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
        }
        'MX ROM + floppy' {
            if (-not $ComponentsReady) {
                & (Join-Path $PSScriptRoot 'build-project.ps1') MX -Force:$Force
                if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
            }
            & $buildImage Games64k -Force:$Force
            if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
        }
        'RAMFOS' {
            & python -X utf8 (Join-Path $PSScriptRoot '../images/build-ramfos.py') @($(if ($Force) { '--force' }))
            if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
            if (-not $ComponentsReady) {
                & $buildImage MxRamfos32 -Force:$Force
                if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
            }
        }
    }
    exit 0
} finally {
    Write-Host ('[time] Profile {0}: {1:F3} s' -f $Profile, $timer.Elapsed.TotalSeconds)
}
