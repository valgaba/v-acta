[CmdletBinding()]
param(
    [Parameter(ValueFromRemainingArguments = $true)]
    [string[]]$Logs
)

$ErrorActionPreference = 'Stop'

if (-not $Logs -or $Logs.Count -eq 0) {
    throw 'Indica uno o varios archivos .log de V-ACTA.'
}

$rows = @()

foreach ($log in $Logs) {
    if (-not (Test-Path -LiteralPath $log)) {
        Write-Warning "No existe: $log"
        continue
    }

    $text = Get-Content -LiteralPath $log -Raw -Encoding UTF8

    $close = [regex]::Match(
        $text,
        'Cierre:\s*video=(\d+)\s*ms,\s*audio=(\d+)\s*ms,\s*audio_wall=(\d+)\s*ms,\s*offset=(-?\d+)\s*ms,\s*tempo=([0-9.]+),\s*frames=(\d+),\s*dup=(\d+),\s*drop=(\d+)')

    if (-not $close.Success) {
        Write-Warning "Sin linea Cierre en: $log"
        continue
    }

    $render = [regex]::Matches($text, 'render_avg=([0-9.]+)\s*ms') | Select-Object -Last 1
    $cpu = [regex]::Matches($text, 'cpu=([0-9.]+)\s*%') | Select-Object -Last 1
    $ram = [regex]::Matches($text, 'ram=(\d+)\s*MB') | Select-Object -Last 1
    $corrections = ([regex]::Matches($text, 'Correccion de reloj de audio')).Count

    $videoMs = [int64]$close.Groups[1].Value
    $audioMs = [int64]$close.Groups[2].Value
    $wallMs = [int64]$close.Groups[3].Value

    $renderAvg = $null
    if ($render.Success) { $renderAvg = [double]$render.Groups[1].Value }

    $cpuValue = $null
    if ($cpu.Success) { $cpuValue = [double]$cpu.Groups[1].Value }

    $ramValue = $null
    if ($ram.Success) { $ramValue = [int64]$ram.Groups[1].Value }

    $rows += [pscustomobject]@{
        Log = [IO.Path]::GetFileName($log)
        VideoMs = $videoMs
        AudioMs = $audioMs
        AudioWallMs = $wallMs
        AudioMinusVideoMs = $audioMs - $videoMs
        OffsetMs = [int64]$close.Groups[4].Value
        Tempo = [double]$close.Groups[5].Value
        Frames = [int64]$close.Groups[6].Value
        Dup = [int64]$close.Groups[7].Value
        Drop = [int64]$close.Groups[8].Value
        RenderAvgMs = $renderAvg
        CpuPercent = $cpuValue
        RamMB = $ramValue
        ClockCorrections = $corrections
    }
}

$rows | Format-Table -AutoSize
