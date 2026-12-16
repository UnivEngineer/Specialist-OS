$ErrorActionPreference = 'Stop'
$root = (Resolve-Path "$PSScriptRoot/../..").Path
. "$root/scripts/images/executable.ps1"
Push-Location $PSScriptRoot
try {
    & "$root/scripts/build/build-if-needed.ps1" BLACKHOLE cpu 0000 BLKHOLE -RunBuild
    if ($LASTEXITCODE) { exit $LASTEXITCODE }
    $data = Convert-ExecutableFile -Path "$root/bin/BLKHOLE.cpu" -Format exe
    [IO.File]::WriteAllBytes("$root/bin/BLKHOLE.EXE", $data)
} finally {
    Pop-Location
}
