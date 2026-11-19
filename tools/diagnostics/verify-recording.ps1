[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [string]$Path,

    [string]$FfprobePath = ''
)

$ErrorActionPreference = 'Stop'

if (-not (Test-Path -LiteralPath $Path -PathType Leaf)) {
    throw "No existe el archivo: $Path"
}

if ([string]::IsNullOrWhiteSpace($FfprobePath)) {
    $candidates = @(
        (Join-Path $PSScriptRoot '..\..\tools\ffprobe.exe'),
        (Join-Path $PSScriptRoot '..\..\tools\ffmpeg.exe'),
        'C:\Users\victo\Desktop\proyectos qt\convert\out\bin\tools\ffprobe.exe'
    )
    foreach ($candidate in $candidates) {
        $full = [IO.Path]::GetFullPath($candidate)
        if ([IO.Path]::GetFileName($full) -eq 'ffmpeg.exe') {
            continue
        }
        if (Test-Path -LiteralPath $full -PathType Leaf) {
            $FfprobePath = $full
            break
        }
    }
}

if ([string]::IsNullOrWhiteSpace($FfprobePath)) {
    $command = Get-Command ffprobe.exe -ErrorAction SilentlyContinue
    if ($command) {
        $FfprobePath = $command.Source
    }
}

if ([string]::IsNullOrWhiteSpace($FfprobePath) -or
    -not (Test-Path -LiteralPath $FfprobePath -PathType Leaf)) {
    throw 'No se encontro ffprobe.exe. Indica -FfprobePath.'
}

$json = & $FfprobePath -v error -show_entries `
    'format=duration,size,bit_rate:stream=index,codec_type,codec_name,duration,nb_frames,width,height,avg_frame_rate,sample_rate,channels' `
    -of json -- $Path 2>&1
$probeExit = $LASTEXITCODE
if ($probeExit -ne 0) {
    throw "FFprobe fallo ($probeExit): $($json -join [Environment]::NewLine)"
}

$probe = ($json -join [Environment]::NewLine) | ConvertFrom-Json
$video = @($probe.streams | Where-Object { $_.codec_type -eq 'video' } | Select-Object -First 1)
$audio = @($probe.streams | Where-Object { $_.codec_type -eq 'audio' } | Select-Object -First 1)

$videoDuration = if ($video.Count -gt 0) { [double]$video[0].duration } else { 0 }
$audioDuration = if ($audio.Count -gt 0) { [double]$audio[0].duration } else { 0 }
$containerDuration = [double]$probe.format.duration
$differenceMs = [math]::Round(($videoDuration - $audioDuration) * 1000, 1)

$result = [pscustomobject]@{
    File = $Path
    ContainerDurationSeconds = [math]::Round($containerDuration, 3)
    VideoDurationSeconds = [math]::Round($videoDuration, 3)
    AudioDurationSeconds = [math]::Round($audioDuration, 3)
    VideoAudioDifferenceMs = $differenceMs
    SizeBytes = [int64]$probe.format.size
    BitRate = $probe.format.bit_rate
    VideoCodec = if ($video.Count -gt 0) { $video[0].codec_name } else { '' }
    Width = if ($video.Count -gt 0) { $video[0].width } else { 0 }
    Height = if ($video.Count -gt 0) { $video[0].height } else { 0 }
    FrameRate = if ($video.Count -gt 0) { $video[0].avg_frame_rate } else { '' }
    Frames = if ($video.Count -gt 0) { $video[0].nb_frames } else { '' }
    AudioCodec = if ($audio.Count -gt 0) { $audio[0].codec_name } else { '' }
    SampleRate = if ($audio.Count -gt 0) { $audio[0].sample_rate } else { 0 }
    Channels = if ($audio.Count -gt 0) { $audio[0].channels } else { 0 }
}

$result | Format-List

if ([math]::Abs($differenceMs) -gt 500) {
    Write-Warning "Diferencia video/audio superior a 500 ms: $differenceMs ms"
}
if ($containerDuration -le 0) {
    Write-Warning 'Duracion de contenedor no valida.'
}
if ($video.Count -eq 0 -or $audio.Count -eq 0) {
    Write-Warning 'Falta una pista de video o de audio.'
}
