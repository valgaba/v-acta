[CmdletBinding()]
param(
    [string]$RuntimeDirectory = (Join-Path $PSScriptRoot 'out\bin'),
    [string]$ProjectDirectory = $PSScriptRoot
)
$ErrorActionPreference = 'Stop'

# V-ACTA copia a out/bin los recursos que no pasan por qmake:
#   - v-acta.qss        hoja de estilos de ejecucion
#   - tools/ffmpeg.exe  motor de codificacion (build estatico)
#   - tools/LICENSE.txt aviso GPL de FFmpeg

$runtimePath = [IO.Path]::GetFullPath($RuntimeDirectory).TrimEnd('\')
$projectPath = [IO.Path]::GetFullPath($ProjectDirectory).TrimEnd('\')
$applicationPath = Join-Path $runtimePath 'v-acta.exe'

if (-not (Test-Path -LiteralPath $applicationPath -PathType Leaf)) {
    throw "No existe $applicationPath. Compila V-ACTA primero."
}

# --- Hoja de estilos ---------------------------------------------------------
$styleSource = Join-Path $projectPath 'v-acta.qss'
if (Test-Path -LiteralPath $styleSource -PathType Leaf) {
    Copy-Item -LiteralPath $styleSource -Destination (Join-Path $runtimePath 'v-acta.qss') -Force
} else {
    Write-Warning "No se encontro $styleSource"
}

# --- Herramientas ------------------------------------------------------------
$toolsSource = Join-Path $projectPath 'tools'
$toolsTarget = Join-Path $runtimePath 'tools'
New-Item -ItemType Directory -Path $toolsTarget -Force | Out-Null

$ffmpegSource = Join-Path $toolsSource 'ffmpeg.exe'
$ffmpegTarget = Join-Path $toolsTarget 'ffmpeg.exe'
if (Test-Path -LiteralPath $ffmpegSource -PathType Leaf) {
    $copy = $true
    if (Test-Path -LiteralPath $ffmpegTarget -PathType Leaf) {
        $sourceItem = Get-Item -LiteralPath $ffmpegSource
        $targetItem = Get-Item -LiteralPath $ffmpegTarget
        if ($targetItem.Length -eq $sourceItem.Length -and
            $targetItem.LastWriteTime -ge $sourceItem.LastWriteTime) {
            $copy = $false
        }
    }
    if ($copy) {
        Copy-Item -LiteralPath $ffmpegSource -Destination $ffmpegTarget -Force
    }
} else {
    Write-Warning "No se encontro $ffmpegSource. La grabacion no estara disponible."
}

$licenseSource = Join-Path $toolsSource 'LICENSE.txt'
if (Test-Path -LiteralPath $licenseSource -PathType Leaf) {
    Copy-Item -LiteralPath $licenseSource -Destination (Join-Path $toolsTarget 'LICENSE.txt') -Force
}

# --- Nivel de integridad -----------------------------------------------------
# Qt Creator puede heredar un nivel bajo en la carpeta de ejecucion y en las
# herramientas. Se restaura el nivel medio, sin tocar permisos personales.
try {
    $folders = @($runtimePath, $toolsTarget)
    $executables = @($applicationPath)
    if (Test-Path -LiteralPath $ffmpegTarget -PathType Leaf) {
        $executables += $ffmpegTarget
    }
    foreach ($folder in $folders) {
        if (-not (Test-Path -LiteralPath $folder -PathType Container)) { continue }
        if ((Get-Item -LiteralPath $folder).Attributes -band [IO.FileAttributes]::ReparsePoint) { continue }
        & icacls.exe $folder /setintegritylevel '(OI)(CI)M' 2>&1 | Out-Null
    }
    foreach ($executable in $executables) {
        if (-not (Test-Path -LiteralPath $executable -PathType Leaf)) { continue }
        & icacls.exe $executable /setintegritylevel M 2>&1 | Out-Null
    }
} catch {
    Write-Warning "No se pudo ajustar el nivel de integridad: $($_.Exception.Message)"
}

Write-Host 'V-ACTA: recursos de ejecucion preparados en out\bin.'
