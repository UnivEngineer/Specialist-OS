. (Join-Path $PSScriptRoot "cpu.ps1")
# Контейнеры COM/EXE/DLL/FNT MXOS2, RKS и CPU/I80. Без внешних процессов.

function Set-Word {
    param([byte[]] $Data, [int] $Offset, [int] $Value)
    $Data[$Offset] = $Value -band 0xFF
    $Data[$Offset + 1] = ($Value -shr 8) -band 0xFF
}

function Get-ExecutableChecksum {
    param([byte[]] $Data, [int] $Count = -1)
    if ($Count -lt 0) { $Count = $Data.Length }
    if ($Count -eq 0) { return 0 }
    # Штатная сумма bios_calcCS через сумму байтов: без цикла PowerShell.
    # Срез нужен только для заголовка (14 байт v1 или 30 байт v2); нагрузка передаётся целиком.
    if ($Count -eq $Data.Length) {
        $sum = [Linq.Enumerable]::Sum([int[]]$Data)
    } else {
        $sum = [Linq.Enumerable]::Sum([int[]]$Data[0..($Count - 1)])
    }
    $prefix = $sum - $Data[$Count - 1]
    return ((($prefix + ($prefix -shr 8)) -band 0xFF) -shl 8) -bor ($sum -band 0xFF)
}

function Test-RelocatableTarget($Format, $Flags) {
    if ($Format -ne 'dll' -and -not ($Format -in @('com','exe') -and $Flags -eq 1)) {
        throw 'Relocatable image requires DLL or DRIVER COM/EXE'
    }
}

function Get-MonitorBytes([string]$Name) {
    if ($Name.Length -gt 63 -or $Name -cnotmatch '\A(?:[a-zA-Z]:)?[a-zA-Z0-9_.~\\/-]+\z') {
        throw 'Invalid DOS monitor name'
    }
    return ,[Text.Encoding]::ASCII.GetBytes($Name)
}

function Convert-ExecutableFile {
    param(
        [string]$Path,
        [ValidateSet('com','exe','dll','fnt','rks')][string]$Format,
        [int]$LoadAddress=0,
        [ValidatePattern('^(AUTO|MXOS|MX|STD|MON(:.+)?|RF|MXRF|NATIVE)$')][string]$GameMode,
        [ValidateSet('MX','STD')][string]$Hardware
    )
    try {
        $data=[IO.File]::ReadAllBytes($Path);$kind=[IO.Path]::GetExtension($Path).ToLowerInvariant()
        $load=$LoadAddress;$entry=$load;$flags=0;$offset=0;$size=$data.Length;$expected=$null
        $fields=@{};$relocKind=$null;$alignment=0;[byte[]]$table=@()
        $monitor='';$cpuMonitor=''
        if($kind -in @('.com','.exe','.dll','.fnt') -and $data.Length -ge 4 -and $data[2] -eq 0x4D -and $data[3] -eq 0x58) {
            if($data.Length -lt 16 -or $data[0] -ne 0xCD -or $data[1] -ne 0x20 -or $data[4] -notin @(1,2,3)){throw 'Expected MXOS2 container header'}
            $offset=@(16,32,40)[$data[4]-1]
            if($data.Length -lt $offset){throw 'Short image header'}
            $flags=$data[5];$load=[BitConverter]::ToUInt16($data,6);$entry=[BitConverter]::ToUInt16($data,8);$size=[BitConverter]::ToUInt16($data,10)
            $expected=[BitConverter]::ToUInt16($data,12)
            if ($offset -eq 40) {
                Test-RelocatableTarget $kind.Substring(1) $flags
                $relocKind=$data[32];$alignment=$data[33];$count=[BitConverter]::ToUInt16($data,34)
                if ($data.Length -ne 40+$size+2*$count -or [BitConverter]::ToUInt16($data,38)) {throw 'Invalid v3 size/reserve'}
                $table=New-Object byte[] (2*$count)
                [Array]::Copy($data,40+$size,$table,0,$table.Length)
                if ((Get-ExecutableChecksum $table) -ne [BitConverter]::ToUInt16($data,36)) {throw 'Invalid relocation table checksum'}
                $sum=[BitConverter]::ToUInt16($data,30)
                Set-Word $data 30 0
                if ((Get-ExecutableChecksum $data 40) -ne $sum) {throw 'Invalid v3 header checksum'}
            } else {
                $count = if ($offset -eq 32) { [int]$data[29] } else { 0 }
                $end = $offset + $size
                if ($count) {
                    if ($kind -notin @('.com','.exe') -or $data.Length -ne $end+$count+2) { throw 'Invalid named monitor trailer' }
                    $monitor = [Text.Encoding]::ASCII.GetString($data,$end,$count)
                    $name = Get-MonitorBytes $monitor
                    if ((Get-ExecutableChecksum $name) -ne [BitConverter]::ToUInt16($data,$end+$count)) { throw 'Invalid named monitor checksum' }
                    $end += $count+2
                }
                if ($data.Length -ne $end -or (Get-ExecutableChecksum $data ($offset-2)) -ne [BitConverter]::ToUInt16($data,$offset-2)) {
                    throw 'Invalid image size or checksum'
                }
            }
            if($offset -ge 32) {
                if($data[27] -ne $offset -or ($offset -eq 40 -and $data[29])){throw 'Invalid image header size/reserve'}
                if (($data[28] -band 0x30) -and ($offset -ne 32 -or $kind -notin @('.com','.exe') -or
                    $data[28] -notin @(0x10,0x20) -or $data[26] -notin @(3,4) -or $flags -notin @(0,4))) {
                    throw 'HW requires a fixed compatible COM/EXE with MODE=MON or RF'
                }
                foreach($pair in @(@('BSS',14),@('MEM_BEGIN',16),@('MEM_END',18),@('MIN_HEAP',20),@('STACK',24))){$fields[$pair[0]]='{0:X}' -f [BitConverter]::ToUInt16($data,$pair[1])}
                $fields.POLICY='{0:X}' -f $data[22];$fields.API='{0:X}' -f $data[23];$fields.MODE='{0:X}' -f $data[26];$fields.CACHEABLE='{0:X}' -f $data[28]
            }
        } elseif($kind -eq '.rks') {
            if($size -lt 6){throw 'Short RKS'}
            $load=[BitConverter]::ToUInt16($data,0);$end=[BitConverter]::ToUInt16($data,2);$entry=$load;$size=$end-$load+1;$offset=4
            if($end -lt $load -or $data.Length -ne $size+6){throw 'Invalid RKS size'}
            $expected=[BitConverter]::ToUInt16($data,$data.Length-2)
        } elseif($kind -eq '.cpu') {
            $i80=[IO.Path]::ChangeExtension($Path,'.i80')
            if([IO.File]::Exists($i80)) {
                $descriptor=Read-CpuDescriptor $data;$load=$descriptor.Load;$entry=$descriptor.Entry;$flags=$descriptor.Flags;$fields=$descriptor.Fields
                $cpuMonitor=$descriptor.Monitor
                $data=[IO.File]::ReadAllBytes($i80);$size=$data.Length
                if ($fields.ContainsKey('RELOC_KIND')) {
                    if (-not $fields.ContainsKey('BODY_SIZE') -or -not $fields.ContainsKey('ALIGN_LOG2')) {throw 'Relocatable CPU requires BODY_SIZE and ALIGN_LOG2'}
                    $size=[Convert]::ToInt32($fields.BODY_SIZE,16)
                    $relocKind=[Convert]::ToInt32($fields.RELOC_KIND,16)
                    $alignment=[Convert]::ToInt32($fields.ALIGN_LOG2,16)
                    if ($size -le 0 -or $size -gt $data.Length -or ($data.Length-$size)%2) {throw 'Invalid CPU body/table length'}
                    $table=New-Object byte[] ($data.Length-$size)
                    [Array]::Copy($data,$size,$table,0,$table.Length)
                } elseif ($fields.ContainsKey('BODY_SIZE') -or $fields.ContainsKey('ALIGN_LOG2')) {throw 'Missing CPU RELOC_KIND'}
            } else {$load=0;$entry=0}
        }
        if($flags -notin @(0,1,2,4)){throw 'Unknown COM/EXE flags'}
        if(-not $size -or $load -lt 0 -or $load -ge 65536 -or $load+$size -gt 65536){throw 'Invalid image address or size'}
        if($entry -lt $load -or $entry -ge $load+$size){throw 'Entry is outside the image'}
        $payload=New-Object byte[] $size;[Array]::Copy($data,$offset,$payload,0,$size)
        $checksum=Get-ExecutableChecksum $payload
        if($null -ne $expected -and $checksum -ne $expected){throw 'Invalid image checksum'}
        function Read-ImageNumber($Key,$Default) {
            if($fields.ContainsKey($Key)){return [Convert]::ToInt32($fields[$Key],16)}
            return $Default
        }
        $nativeDefaults=$flags -or $Format -in @('dll','fnt') -or $null -ne $relocKind
        $bss=Read-ImageNumber 'BSS' $(if($nativeDefaults){0}else{65535})
        $begin=Read-ImageNumber 'MEM_BEGIN' $(if ($null -ne $relocKind) {0} else {$load})
        $end=Read-ImageNumber 'MEM_END' ($load+$size+$(if($bss -eq 65535){0}else{$bss}))
        $heap=Read-ImageNumber 'MIN_HEAP' 0;$stack=Read-ImageNumber 'STACK' 0
        $policy=if($fields.ContainsKey('POLICY') -and $fields.POLICY -in @('EXCLUSIVE','PRESERVE','MANAGED','TRANSIENT')){@{EXCLUSIVE=0;PRESERVE=1;MANAGED=2;TRANSIENT=3}[$fields.POLICY]}else{Read-ImageNumber 'POLICY' $(if($nativeDefaults){2}else{0})}
        $api=Read-ImageNumber 'API' $(if($nativeDefaults){2}else{0})
        $modes = @{AUTO=0;MXOS=1;MX=1;STD=2;MON=3;RF=4;MXRF=5}
        $mode=if($fields.ContainsKey('MODE') -and $modes.ContainsKey($fields.MODE)){$modes[$fields.MODE]}else{Read-ImageNumber 'MODE' 0}
        if ($monitor -and ($mode -ne 3 -or $flags -notin @(0,4))) { throw 'Named monitor requires a fixed MAIN COM/EXE' }
        if ($cpuMonitor -and $flags -in @(0,4) -and $null -eq $relocKind) {
            if ($cpuMonitor -iin @('mon2.mon','monitor2.mon')) { $monitor = 'MONITOR2.MON' }
            elseif ($mode -eq 3 -and $cpuMonitor -ine 'mxos2.mon') { $monitor = $cpuMonitor }
        }
        if ($GameMode) {
            if ($Format -notin @('com','exe')) { throw 'GameMode requires COM/EXE output' }
            if ($GameMode -eq 'NATIVE') {
                if ($flags -ne 4) { throw 'NATIVE requires a source with IMAGE_FLAG_MAIN' }
                $mode = 0
                $monitor = ''
            } else {
                if ($GameMode -match '^MON:(.+)$') {
                    $monitor = $Matches[1]
                    $GameMode = 'MON'
                }
                if ($flags -and -not ($flags -eq 4 -and $GameMode -in @('STD','MON','RF','MXRF'))) { throw 'Incompatible RUN mode for image flags' }
                $mode = $modes[$GameMode]
                if ($GameMode -ne 'MON') { $monitor = '' }
            }
        }
        [byte[]]$monitorBytes=@()
        if ($monitor) {
            if ($Format -in @('dll','fnt')) { throw 'Named monitor requires COM or EXE' }
            $monitorBytes=Get-MonitorBytes $monitor
            $mode=3
        }
        $options=(Read-ImageNumber 'CACHEABLE' 0) -bor (Read-ImageNumber 'FONT_OPTION' 0)
        if ($fields.ContainsKey('REUSABLE')) {
            $reusable=Read-ImageNumber 'REUSABLE' 0
            if ($reusable -notin @(0,1) -or (-not $reusable -and ($options -band 2))) {
                throw 'Conflicting or invalid CPU REUSABLE'
            }
            $options=$options -bor ($reusable -shl 1)
        }
        if ($Hardware -or $fields.ContainsKey('HW')) {
            $hardwareValue=if($Hardware){$Hardware}else{$fields.HW}
            if ($hardwareValue -notin @('MX','STD')) {throw 'HW must be MX or STD'}
            $options=($options -band (-bnot 0x30)) -bor @{MX=0x10;STD=0x20}[$hardwareValue]
        }
        if (($options -band 0x30) -and ($Format -notin @('com','exe') -or $null -ne $relocKind -or
            $options -notin @(0x10,0x20) -or $mode -notin @(3,4) -or $flags -notin @(0,4))) {
            throw 'HW requires a fixed compatible COM/EXE with MODE=MON or RF'
        }
        if ($null -ne $relocKind) {
            Test-RelocatableTarget $Format $flags
            if ($options -eq 3 -and $flags -notin @(0,4)) {throw 'REUSABLE requires MAIN-compatible placement'}
            if ($relocKind -notin @(0,1) -or $alignment -lt 0 -or $alignment -gt 15 -or ($relocKind -eq 1 -and $alignment -lt 8)) {throw 'Invalid relocation kind/alignment'}
            if ($begin -ne 0 -or $bss -eq 65535 -or $end+$heap -gt 65535 -or 40+$size+$table.Length -gt 65535) {throw 'Invalid relocatable interval or file size'}
            $width=2-$relocKind
            $nextOffset=0
            for ($i=0; $i -lt $table.Length; $i+=2) {
                $position=[BitConverter]::ToUInt16($table,$i)
                if ($position -lt $nextOffset -or $position+$width -gt $size) {throw 'Unordered, overlapping or out-of-bounds relocation'}
                $nextOffset=$position+$width
            }
        }
        if($Format -ne 'rks') {
            if($bss -lt 0 -or $bss -gt 65535 -or $begin -lt 0 -or $begin -gt $load -or $end -lt $load+$size -or $end -gt 65535 -or ($bss -ne 65535 -and $load+$size+$bss -gt $end)){throw 'Invalid image memory interval'}
            if($policy -notin @(0,1,2,3) -or ($bss -eq 65535 -and $policy -ne 0)){throw 'Invalid image memory policy'}
            if($policy -eq 3 -and ($Format -notin @('com','exe') -or $flags -ne 4 -or $null -ne $relocKind -or $heap -or $options)){throw 'TRANSIENT requires a fixed MAIN executable without minimum heap or cache flags'}
            if($heap -lt 0 -or $heap -gt 65535 -or $stack -lt 0 -or $stack -gt 65535 -or $api -notin @(0,2) -or $mode -notin @(0,1,2,3,4,5) -or $options -notin @(0,1,3,4,8,0x10,0x20)){throw 'Invalid image requirements'}
        }
        if($Format -eq 'rks') {
            if($flags){throw 'RKS cannot represent executable flags'}
            if($entry -ne $load){throw 'RKS cannot represent a separate entry address'}
            $result=New-Object byte[] ($size+6);Set-Word $result 0 $load;Set-Word $result 2 ($load+$size-1)
            [Array]::Copy($payload,0,$result,4,$size);Set-Word $result ($size+4) $checksum
        } else {
            if($size -gt 65535){throw 'Image payload exceeds 65535 bytes'}
            $header=32;$version=2
            if ($null -ne $relocKind) {$header=40;$version=3}
            $resultBytes=$size+$header+$table.Length
            if ($monitorBytes.Length) {
                $resultBytes += $monitorBytes.Length+2
                if ($resultBytes -gt 65535) { throw 'Named executable exceeds 65535 bytes' }
            }
            $result=New-Object byte[] $resultBytes
            $result[0]=0xCD;$result[1]=0x20;$result[2]=0x4D;$result[3]=0x58;$result[4]=$version;$result[5]=$flags
            Set-Word $result 6 $load;Set-Word $result 8 $entry;Set-Word $result 10 $size;Set-Word $result 12 $checksum
            Set-Word $result 14 $bss;Set-Word $result 16 $begin;Set-Word $result 18 $end;Set-Word $result 20 $heap
            $result[22]=$policy;$result[23]=$api;Set-Word $result 24 $stack;$result[26]=$mode;$result[27]=$header;$result[28]=$options
            if ($header -eq 40) {
                $result[32]=$relocKind;$result[33]=$alignment
                Set-Word $result 34 ($table.Length/2)
                Set-Word $result 36 (Get-ExecutableChecksum $table)
                Set-Word $result 30 (Get-ExecutableChecksum $result 40)
                [Array]::Copy($table,0,$result,$header+$size,$table.Length)
            } else {
                $result[29]=$monitorBytes.Length
                if ($monitorBytes.Length) {
                    [Array]::Copy($monitorBytes,0,$result,$header+$size,$monitorBytes.Length)
                    Set-Word $result ($header+$size+$monitorBytes.Length) (Get-ExecutableChecksum $monitorBytes)
                }
                Set-Word $result 30 (Get-ExecutableChecksum $result 30)
            }
            [Array]::Copy($payload,0,$result,$header,$size)
        }
        return ,$result
    } catch {throw "Executable conversion failed for '${Path}': $_"}
}
