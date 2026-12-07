# Явный параметр имеет приоритет. Для flash пропускаем обычную сборку из
# устаревшего окружения IDE и проверяем актуальное окружение пользователя.
function Resolve-Emu80Runtime {
    param([string] $Directory, [switch] $Flash)
    $candidates = if (-not [string]::IsNullOrWhiteSpace($Directory)) {
        @($Directory)
    } else {
        @($env:SPECIALIST_EMU80_DIR, [Environment]::GetEnvironmentVariable('SPECIALIST_EMU80_DIR', 'User'))
    }
    foreach ($candidate in $candidates) {
        if ([string]::IsNullOrWhiteSpace($candidate)) { continue }
        $path = [IO.Path]::GetFullPath((Join-Path $candidate '.'))
        if ($Flash) {
            $marker = Join-Path $path 'specialist-build.json'
            if (-not (Test-Path -LiteralPath $marker -PathType Leaf)) { continue }
            $info = Get-Content -LiteralPath $marker -Raw | ConvertFrom-Json
            if ($info.model -ne 'SpecialistFlashDisk') { continue }
        }
        return $path
    }
    if ($Flash) {
        throw 'Flash requires a custom SpecialistFlashDisk build. Set SPECIALIST_EMU80_DIR to that runtime or pass -EmulatorDirectory explicitly; the selected installation has no matching specialist-build.json.'
    }
    throw 'Set SPECIALIST_EMU80_DIR or pass -EmulatorDirectory (Emu80 4.0.571 or newer).'
}

function Test-Emu80RuntimeInUse {
    param([string] $Runtime)
    $running = Get-Process -Name Emu80qt,Emu80qt-mcp -ErrorAction SilentlyContinue | Where-Object {
        $processPath = $_.Path
        $processPath -and (Split-Path -Parent $processPath) -eq $Runtime
    } | Select-Object -First 1
    return ($null -ne $running)
}

# Qt применяет сохранённый маппинг платформы после launch.conf.
function Set-SpecialistKeyboardLayout {
    param([string] $Runtime)
    $portable = Join-Path $Runtime '_settings'
    $folder = if (Test-Path -LiteralPath $portable -PathType Container) { $portable } else { Join-Path $env:APPDATA 'Emu80' }
    $ini = Join-Path $folder 'emu80.ini'
    if (-not (Test-Path -LiteralPath $ini -PathType Leaf)) { return }
    # Преобразование 1:1 сохраняет кодировку значений Qt, BOM и окончания строк.
    $encoding = [Text.Encoding]::GetEncoding(28591)
    $text = $encoding.GetString([IO.File]::ReadAllBytes($ini))
    $sections = '(?ms)^\[specialist-(?:os|mx|ramfos|mx-ramfos|cpm)\]\r?\n.*?(?=^\[|\z)'
    $updated = [regex]::Replace($text, $sections, {
        param($section)
        [regex]::Replace($section.Value, '(?m)^kbdLayout\.layout[ \t]*=[ \t]*[^\r\n]+', 'kbdLayout.layout=jcuken')
    })
    if ($updated -cne $text) { [IO.File]::WriteAllBytes($ini, $encoding.GetBytes($updated)) }
}
