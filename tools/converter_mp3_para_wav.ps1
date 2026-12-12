param(
    [string[]]$InputFiles
)

$ErrorActionPreference = "Stop"
[Console]::OutputEncoding = [System.Text.Encoding]::UTF8

$rootDir = Split-Path -Parent $PSScriptRoot
$inDir   = Join-Path $rootDir "audios_mp3"
$outDir  = Join-Path $rootDir "audios_wav_prontos"
New-Item -ItemType Directory -Force -Path $inDir  | Out-Null
New-Item -ItemType Directory -Force -Path $outDir | Out-Null

# Collect files from drag-and-drop args OR from audios_mp3\ folder
$files = @()
if ($InputFiles -and $InputFiles.Count -gt 0) {
    foreach ($p in $InputFiles) {
        if (Test-Path $p -PathType Container) {
            $files += Get-ChildItem -Path $p -File | Where-Object { $_.Extension -match '^\.(mp3|m4a|wav|wma|aac|flac|ogg)$' }
        } elseif (Test-Path $p -PathType Leaf) {
            $files += Get-Item $p
        }
    }
} else {
    $files = Get-ChildItem -Path $inDir -File | Where-Object { $_.Extension -match '^\.(mp3|m4a|wav|wma|aac|flac|ogg)$' }
}

Write-Host "==========================================================" -ForegroundColor Yellow
Write-Host "  ESP32 BENDER BOT - CONVERSOR MP3 -> WAV (22050Hz 16-bit)" -ForegroundColor Yellow
Write-Host "==========================================================" -ForegroundColor Yellow

if (-not $files -or $files.Count -eq 0) {
    Write-Host ""
    Write-Host "Nenhum arquivo de audio encontrado!" -ForegroundColor Red
    Write-Host "Como usar:" -ForegroundColor Cyan
    Write-Host "  1. Coloque seus arquivos .mp3 dentro da pasta: $inDir"
    Write-Host "     (ou arraste os .mp3 direto em cima do Converter_MP3_para_WAV.bat)"
    Write-Host "  2. Execute novamente este conversor."
    Write-Host ""
    exit 0
}

# Load Windows built-in WinRT MediaTranscoder (ZERO external downloads / ffmpeg not needed!)
Add-Type -AssemblyName System.Runtime.WindowsRuntime
[Windows.Storage.StorageFile, Windows.Storage, ContentType=WindowsRuntime] | Out-Null
[Windows.Storage.StorageFolder, Windows.Storage, ContentType=WindowsRuntime] | Out-Null
[Windows.Storage.CreationCollisionOption, Windows.Storage, ContentType=WindowsRuntime] | Out-Null
[Windows.Media.Transcoding.MediaTranscoder, Windows.Media.Transcoding, ContentType=WindowsRuntime] | Out-Null
[Windows.Media.MediaProperties.MediaEncodingProfile, Windows.Media.MediaProperties, ContentType=WindowsRuntime] | Out-Null

$asTaskGeneric = ([System.WindowsRuntimeSystemExtensions].GetMethods() | Where-Object {
    $_.Name -eq 'AsTask' -and $_.GetParameters().Count -eq 1 -and $_.GetParameters()[0].ParameterType.Name -eq 'IAsyncOperation`1'
})[0]
$asTaskProgress = ([System.WindowsRuntimeSystemExtensions].GetMethods() | Where-Object {
    $_.Name -eq 'AsTask' -and $_.GetParameters().Count -eq 1 -and $_.GetParameters()[0].ParameterType.Name -eq 'IAsyncActionWithProgress`1'
})[0]

function AwaitOp($op, $resType) {
    $t = $asTaskGeneric.MakeGenericMethod($resType).Invoke($null, @($op))
    $t.Wait(-1) | Out-Null
    return $t.Result
}
function AwaitActProg($act, $progType) {
    $t = $asTaskProgress.MakeGenericMethod($progType).Invoke($null, @($act))
    $t.Wait(-1) | Out-Null
}

function Normalize-WavFile([string]$wavPath) {
    # Normalize peak to -1 dB (29000/32767) directly on 16-bit PCM WAV data chunk!
    $bytes = [System.IO.File]::ReadAllBytes($wavPath)
    if ($bytes.Length -lt 44) { return }
    # Find 'data' chunk
    $pos = 12
    while ($pos + 8 -le $bytes.Length) {
        $id = [System.Text.Encoding]::ASCII.GetString($bytes, $pos, 4)
        $sz = [BitConverter]::ToInt32($bytes, $pos + 4)
        if ($id -eq "data") {
            $dataStart = $pos + 8
            $dataLen = [Math]::Min($sz, $bytes.Length - $dataStart)
            $nSamples = [int]($dataLen / 2)
            $maxAbs = 0
            for ($i = 0; $i -lt $nSamples; $i++) {
                $v = [Math]::Abs([int][BitConverter]::ToInt16($bytes, $dataStart + $i * 2))
                if ($v -gt $maxAbs) { $maxAbs = $v }
            }
            if ($maxAbs -gt 200 -and $maxAbs -lt 28500) {
                $scale = 29000.0 / [double]$maxAbs
                if ($scale -gt 4.0) { $scale = 4.0 }
                for ($i = 0; $i -lt $nSamples; $i++) {
                    $s = [double][BitConverter]::ToInt16($bytes, $dataStart + $i * 2) * $scale
                    if ($s -gt 32000) { $s = 32000 } elseif ($s -lt -32000) { $s = -32000 }
                    $sb = [BitConverter]::GetBytes([int16][Math]::Round($s))
                    $bytes[$dataStart + $i * 2]     = $sb[0]
                    $bytes[$dataStart + $i * 2 + 1] = $sb[1]
                }
                [System.IO.File]::WriteAllBytes($wavPath, $bytes)
            }
            break
        }
        $pos += 8 + $sz + ($sz % 2)
    }
}

$destFolder = AwaitOp ([Windows.Storage.StorageFolder]::GetFolderFromPathAsync($outDir)) ([Windows.Storage.StorageFolder])
$transcoder = New-Object Windows.Media.Transcoding.MediaTranscoder
$profile = [Windows.Media.MediaProperties.MediaEncodingProfile]::CreateWav([Windows.Media.MediaProperties.AudioEncodingQuality]::Medium)
$profile.Audio = [Windows.Media.MediaProperties.AudioEncodingProperties]::CreatePcm(22050, 1, 16)

$converted = @()
foreach ($f in $files) {
    $safeName = ([System.IO.Path]::GetFileNameWithoutExtension($f.Name) -replace '[^a-zA-Z0-9_\-]', '_').ToLower()
    $outName  = "$safeName.wav"
    $outFull  = Join-Path $outDir $outName
    Write-Host "  Convertendo: $($f.Name) -> $outName ..." -NoNewline
    try {
        $srcFile = AwaitOp ([Windows.Storage.StorageFile]::GetFileFromPathAsync($f.FullName)) ([Windows.Storage.StorageFile])
        $dstFile = AwaitOp ($destFolder.CreateFileAsync($outName, [Windows.Storage.CreationCollisionOption]::ReplaceExisting)) ([Windows.Storage.StorageFile])
        $prep = AwaitOp ($transcoder.PrepareFileTranscodeAsync($srcFile, $dstFile, $profile)) ([Windows.Media.Transcoding.PrepareTranscodeResult])
        if ($prep.CanTranscode) {
            AwaitActProg ($prep.TranscodeAsync()) ([double])
            Normalize-WavFile $outFull
            $kb = [math]::Round((Get-Item $outFull).Length / 1KB, 1)
            Write-Host " OK ($kb KB)" -ForegroundColor Green
            $converted += $outFull
        } else {
            Write-Host " ERRO ($($prep.FailureReason))" -ForegroundColor Red
        }
    } catch {
        Write-Host " ERRO: $($_.Exception.Message)" -ForegroundColor Red
    }
}

# Auto-detect removable FAT32 MicroSD card (<= 64 GB) and offer/copy automatically!
$sdDrive = Get-CimInstance Win32_LogicalDisk | Where-Object {
    $_.DriveType -eq 2 -and $_.FileSystem -eq "FAT32" -and ($_.Size / 1GB) -le 64
} | Select-Object -First 1

Write-Host ""
Write-Host "Convertidos: $($converted.Count) arquivo(s) em $outDir" -ForegroundColor Cyan

if ($sdDrive -and $converted.Count -gt 0) {
    $sdTarget = Join-Path "$($sdDrive.DeviceID)\" "bender"
    New-Item -ItemType Directory -Force -Path $sdTarget | Out-Null
    foreach ($wav in $converted) {
        Copy-Item -Path $wav -Destination $sdTarget -Force
    }
    Write-Host "[SD] Cartao MicroSD detectado em $($sdDrive.DeviceID) -> $($converted.Count) WAV(s) copiados para $sdTarget !" -ForegroundColor Green
    Write-Host "     Lembre de ejetar $($sdDrive.DeviceID) com seguranca antes de retirar do PC." -ForegroundColor Yellow
} elseif ($converted.Count -gt 0) {
    Write-Host "[INFO] Nenhum cartao MicroSD FAT32 conectado agora. Copie os .wav de '$outDir' para a pasta '/bender/' do SD." -ForegroundColor Yellow
}
