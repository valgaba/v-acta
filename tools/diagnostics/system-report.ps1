[CmdletBinding()]
param(
    [string]$Output = (Join-Path (Get-Location).Path 'system-report.json')
)

$ErrorActionPreference = 'Continue'
$report = [ordered]@{
    generatedAt = (Get-Date).ToString('o')
    computerName = $env:COMPUTERNAME
    windows = $null
    cpu = $null
    memory = $null
    gpu = $null
    cameras = @()
    ffmpeg = $null
    errors = @()
}

function Add-Error([string]$message) {
    $report.errors += $message
}

# --- Windows ---------------------------------------------------------------
try {
    $os = Get-CimInstance -ClassName Win32_OperatingSystem -ErrorAction Stop
    $report.windows = [ordered]@{
        caption = $os.Caption
        version = $os.Version
        build = $os.BuildNumber
        architecture = $os.OSArchitecture
    }
} catch {
    try {
        $key = Get-ItemProperty 'HKLM:\SOFTWARE\Microsoft\Windows NT\CurrentVersion'
        $report.windows = [ordered]@{
            caption = $key.ProductName
            version = $key.CurrentVersion
            build = "$($key.CurrentBuild).$($key.UBR)"
            architecture = $env:PROCESSOR_ARCHITECTURE
        }
    } catch {
        Add-Error "Windows: $($_.Exception.Message)"
    }
}

# --- CPU --------------------------------------------------------------------
try {
    $cpu = Get-CimInstance -ClassName Win32_Processor -ErrorAction Stop | Select-Object -First 1
    $report.cpu = [ordered]@{
        name = $cpu.Name
        cores = $cpu.NumberOfCores
        logicalProcessors = $cpu.NumberOfLogicalProcessors
        maxClockMHz = $cpu.MaxClockSpeed
    }
} catch {
    try {
        $key = Get-ItemProperty 'HKLM:\HARDWARE\DESCRIPTION\System\CentralProcessor\0'
        $report.cpu = [ordered]@{ name = $key.ProcessorNameString }
    } catch {
        Add-Error "CPU: $($_.Exception.Message)"
    }
}

# --- Memoria ----------------------------------------------------------------
try {
    $system = Get-CimInstance -ClassName Win32_ComputerSystem -ErrorAction Stop
    $report.memory = [ordered]@{
        totalGB = [math]::Round($system.TotalPhysicalMemory / 1GB, 2)
    }
} catch {
    Add-Error "Memoria: $($_.Exception.Message)"
}

# --- GPU --------------------------------------------------------------------
try {
    $gpus = Get-CimInstance -ClassName Win32_VideoController -ErrorAction Stop
    $report.gpu = @($gpus | ForEach-Object {
        [ordered]@{
            name = $_.Name
            driverVersion = $_.DriverVersion
            driverDate = if ($_.DriverDate) { $_.DriverDate.ToString('yyyy-MM-dd') } else { $null }
            adapterRAMMB = if ($_.AdapterRAM) { [math]::Round($_.AdapterRAM / 1MB, 0) } else { $null }
            videoMode = $_.VideoModeDescription
        }
    })
} catch {
    Add-Error "GPU: $($_.Exception.Message)"
}

# --- Cámaras / capturadoras -------------------------------------------------
try {
    if (Get-Command Get-PnpDevice -ErrorAction SilentlyContinue) {
        $devices = Get-PnpDevice -Class @('Camera', 'Image') -ErrorAction Stop
        $report.cameras = @($devices | ForEach-Object {
            [ordered]@{
                friendlyName = $_.FriendlyName
                instanceId = $_.InstanceId
                status = $_.Status
                class = $_.Class
            }
        })
    }
} catch {
    Add-Error "Camaras (Get-PnpDevice): $($_.Exception.Message)"
}

try {
    if (-not $report.cameras -or $report.cameras.Count -eq 0) {
        $entities = Get-CimInstance -ClassName Win32_PnPEntity -ErrorAction Stop |
            Where-Object { $_.PNPClass -in @('Camera', 'Image') }
        $report.cameras = @($entities | ForEach-Object {
            [ordered]@{
                friendlyName = $_.Name
                instanceId = $_.DeviceID
                status = $_.Status
                class = $_.PNPClass
            }
        })
    }
} catch {
    Add-Error "Camaras (Win32_PnPEntity): $($_.Exception.Message)"
}

# --- FFmpeg / códecs --------------------------------------------------------
try {
    $projectRoot = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
    $candidates = @(
        (Join-Path $projectRoot 'tools\ffmpeg.exe'),
        (Join-Path $projectRoot 'out\bin\tools\ffmpeg.exe')
    )
    $ffmpeg = $candidates | Where-Object { Test-Path -LiteralPath $_ } | Select-Object -First 1

    if (-not $ffmpeg) {
        Add-Error 'FFmpeg no encontrado en tools/.'
    } else {
        $version = (& $ffmpeg -hide_banner -version 2>&1 | Select-Object -First 3) -join "`n"
        $hwaccels = (& $ffmpeg -hide_banner -hwaccels 2>&1) -join "`n"
        $encoders = (& $ffmpeg -hide_banner -encoders 2>&1) |
            Where-Object { $_ -match 'libx264|libx265|h264_qsv|hevc_qsv|h264_nvenc|hevc_nvenc|h264_amf|hevc_amf|aac|libmp3lame' }

        $report.ffmpeg = [ordered]@{
            path = $ffmpeg
            version = $version
            hwaccels = $hwaccels
            encoders = @($encoders)
        }
    }
} catch {
    Add-Error "FFmpeg: $($_.Exception.Message)"
}

$json = $report | ConvertTo-Json -Depth 8
[IO.File]::WriteAllText($Output, $json, (New-Object System.Text.UTF8Encoding($false)))

Write-Host 'V-ACTA: informe del equipo generado.'
Write-Host "JSON: $Output"
if ($report.errors.Count -gt 0) {
    Write-Host "Avisos: $($report.errors.Count) (ver errors en el JSON)"
}
