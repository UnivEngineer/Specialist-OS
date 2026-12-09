[CmdletBinding()]
param(
    [ValidateSet('All','Reference','MX','MXOS2','Ramfos','StdBW','Std8')]
    [string] $Mode = 'All',
    [switch] $SoftwareSound,
    [switch] $Publish,
    [switch] $Force,
    [Parameter(DontShow)][switch] $Describe,
    [Parameter(DontShow)][switch] $RunBuild
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$family = Join-Path $root 'assets/games/families/exolon'
$src = Join-Path $root 'source-apps/exolon'
$assembler = Join-Path $root 'tasm/sjasmplus.exe'
$bin = Join-Path $root 'bin'
$variants = @(
    @{Mode='Reference'; Stem='Exolon-mx-reference'; Format='exe'; Pit=0},
    @{Mode='MX';        Stem='Exolon-mx-optimized';       Format='exe'; Pit=1; SoftStem='Exolon-mx-optimized-soft'},
    @{Mode='MXOS2';     Stem='Exolon-mxos2-optimized'; Format='exe'; Pit=1; SoftStem='Exolon-mxos2-optimized-soft'},
    @{Mode='Ramfos';    Stem='Exolon-ramfos-optimized';   Format='rks'; Pit=1; SoftStem='Exolon-ramfos-optimized-soft'},
    @{Mode='StdBW';     Stem='Exolon-std-bw';       Format='rks'; Pit=0; Original='exolonbw.rks.bin'; Hash='9d4c9d203204fba4040499ca7749ae2f7f3ff3817943e71b93b565dadddc23ba'},
    @{Mode='Std8';      Stem='Exolon-std-8color';   Format='rks'; Pit=0; Original='exolon8c.rks.bin'; Hash='bca604bb169a16d23bc8fd29500a5289988018634e1eb6753aeadcc9bfaf8b27'}
) | Where-Object { $Mode -eq 'All' -or $_.Mode -eq $Mode }
foreach ($v in $variants) {
    if ($SoftwareSound -and $v.SoftStem) { $v.Stem = $v.SoftStem; $v.Pit = 0 }
}
if (!$RunBuild) {
    $opts = @("Exolon ($Mode)", '--content', '--asm', "$src/Exolon.asm", '--asm', "$src/Std.asm",
        '--input', $assembler, '--input', "$root/scripts/images/executable.ps1", '--input', "$root/scripts/images/cpu.ps1")
    if ($Mode -in @('All','MXOS2')) { $opts += @('--input', "$root/scripts/games/exolon-maps.py", '--output', "$bin/exolon-hero.bin", '--output', "$bin/exolon-planes.rle") }
    foreach ($v in $variants) {
        foreach ($ext in 'i80','cpu','sym','lst',$v.Format) { $opts += @('--output', "$bin/$($v.Stem).$ext") }
        if ($Publish) { $opts += @('--output', "$family/builds/$($v.Stem).$($v.Format)") }
    }
    if ($Force) { $opts += '--force' }
    $opts += @('--', $PSCommandPath, '-Mode', $Mode, '-RunBuild')
    if ($SoftwareSound) { $opts += '-SoftwareSound' }
    if ($Publish) { $opts += '-Publish' }
    if ($Describe) { return @{ cwd = (Get-Location).ProviderPath; args = [string[]]$opts } }
    & python "$PSScriptRoot/build_cache.py" @opts
    exit $LASTEXITCODE
}
. "$root/scripts/images/executable.ps1"
$mxHash = '87b12e88a026de1c37ddc0386c29975e6728524dc87f80b2c11b51a5d4066ff3'
if ((Get-FileHash "$family/originals/exolonmx.i80.bin").Hash -ne $mxHash) { throw 'Unknown Exolon-MX payload' }
New-Item -Force -ItemType Directory $bin | Out-Null
if ($Publish) { New-Item -Force -ItemType Directory "$family/builds" | Out-Null }
foreach ($v in $variants) {
    $prefix = "$bin/$($v.Stem)"
    $asm = "$src/Exolon.asm"
    $defs = @("-DEXOLON_PIT=$($v.Pit)")
    if ($v.Mode -in @('MX','Ramfos')) { $defs += '-DEXOLON_LOW_QUEUE=1' }
    if ($v.Mode -eq 'MXOS2') {
        & python "$root/scripts/games/exolon-maps.py" --hero-planes "$bin/exolon-hero.bin" --packed "$bin/exolon-planes.rle"
        if ($LASTEXITCODE) { throw 'Hero phase table generation failed' }
        $defs += '-DEXOLON_NATIVE'
    }
    if ($v.Original) {
        if ((Get-FileHash "$family/originals/$($v.Original)").Hash -ne $v.Hash) { throw 'Unknown STD container' }
        $asm = "$src/Std.asm"
        if ($v.Mode -eq 'Std8') { $defs += '-DEXOLON_STD8' }
    }
    & $assembler --i8080 "--inc=$root/bin" -Wno-rdlow @defs "--raw=$prefix.i80" "--sym=$prefix.sym" "--lst=$prefix.lst" ($asm.Replace('\','/'))
    if ($LASTEXITCODE) { throw "Assembly failed for $($v.Mode)" }
    if ($v.Mode -eq 'Reference' -and (Get-FileHash "$prefix.i80").Hash -ne $mxHash) { throw 'Reference differs' }
    $descriptor = switch ($v.Mode) {
        'MXOS2' { New-CpuDescriptor -Load 0 -Flags 4 -Fields ([ordered]@{POLICY='EXCLUSIVE';MEM_END='8C00'}) }
        'Ramfos' { New-CpuDescriptor -Load 0 -Monitor 'ramfos.mon' -Fields @{MODE='RF'} }
        { $v.Original } { New-CpuDescriptor -Load 0 }
        default { New-CpuDescriptor -Load 0 -Fields @{MODE='MX'} }
    }
    [IO.File]::WriteAllText("$prefix.cpu", $descriptor, [Text.Encoding]::ASCII)
    $file = "$prefix.$($v.Format)"
    [IO.File]::WriteAllBytes($file, (Convert-ExecutableFile "$prefix.cpu" $v.Format))
    if ($v.Original -and (Get-FileHash $file).Hash -ne $v.Hash) { throw 'STD container differs' }
    if ($Publish) { Copy-Item -LiteralPath $file -Destination "$family/builds/" -Force }
}
