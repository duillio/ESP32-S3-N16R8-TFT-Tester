<#
.SYNOPSIS
    Ferramenta de diagnóstico e gravação para ESP32-S3 N16R8 (Windows 11).

.DESCRIPTION
    Identifica portas COM e dispositivos USB seriais, verifica Python e esptool,
    consulta informações do chip e da memória Flash do ESP32-S3, orienta sobre
    drivers USB (sem instalar drivers automaticamente) e grava o perfil escolhido
    após seleção explícita da porta.

.EXAMPLE
    .\scripts\flash_firmware.ps1
    .\scripts\flash_firmware.ps1 -Profile standard -Port COM5 -Action flash
#>

[CmdletBinding()]
param(
    [ValidateSet("menu", "diagnose", "chip-info", "flash")]
    [string]$Action = "menu",

    [ValidateSet("standard", "safe-mode", "inverted", "st7789", "full-diagnostic", "ov5640-diagnostic", "ov5640-tft-live", "ov5640-wifi", "ili9341-tof", "ili9341-tof-smiley", "ili9341-mark1-voice")]
    [string]$Profile = "",

    [string]$Port = "",

    [int]$Baud = 460800
)

$ErrorActionPreference = "Stop"
$RepoRoot = Split-Path -Parent $PSScriptRoot
$FirmwareRoot = Join-Path $RepoRoot "docs\firmware"

function Write-Header($Title) {
    Write-Host ""
    Write-Host "============================================================" -ForegroundColor Cyan
    Write-Host "  $Title" -ForegroundColor White
    Write-Host "============================================================" -ForegroundColor Cyan
}

function Write-Ok($Msg)   { Write-Host "[OK]   $Msg" -ForegroundColor Green }
function Write-Warn($Msg) { Write-Host "[WARN] $Msg" -ForegroundColor Yellow }
function Write-Err($Msg)  { Write-Host "[ERR]  $Msg" -ForegroundColor Red }
function Write-Info($Msg) { Write-Host "[INFO] $Msg" -ForegroundColor Gray }

function Find-PythonExe {
    $candidates = @(
        (Get-Command python -ErrorAction SilentlyContinue | Select-Object -ExpandProperty Source -ErrorAction SilentlyContinue),
        (Get-Command py -ErrorAction SilentlyContinue | Select-Object -ExpandProperty Source -ErrorAction SilentlyContinue),
        "$env:USERPROFILE\.platformio\penv\Scripts\python.exe"
    )
    foreach ($c in $candidates) {
        if ($c -and (Test-Path $c)) {
            try {
                $ver = & $c --version 2>&1
                if ($LASTEXITCODE -eq 0 -and $ver -match "Python 3") {
                    return @{ Path = $c; Version = ($ver | Out-String).Trim() }
                }
            } catch {}
        }
    }
    return $null
}

function Find-EsptoolCommand($PythonInfo) {
    # 1. Direct esptool on PATH
    $espCmd = Get-Command esptool -ErrorAction SilentlyContinue
    if ($espCmd) {
        return @{ Type = "exe"; Cmd = $espCmd.Source; Args = @() }
    }
    # 2. PlatformIO bundled tool-esptool (esptool.exe or esptool.py)
    $pioEsptoolDir = "$env:USERPROFILE\.platformio\packages\tool-esptool"
    $pioEsptoolExe = Join-Path $pioEsptoolDir "esptool.exe"
    if (Test-Path $pioEsptoolExe) {
        return @{ Type = "exe"; Cmd = $pioEsptoolExe; Args = @() }
    }
    $pioEsptoolPy  = Join-Path $pioEsptoolDir "esptool.py"
    $pioPython     = "$env:USERPROFILE\.platformio\penv\Scripts\python.exe"
    $pyForPio      = if (Test-Path $pioPython) { $pioPython } elseif ($PythonInfo) { $PythonInfo.Path } else { $null }

    if ($pyForPio -and (Test-Path $pioEsptoolPy)) {
        return @{ Type = "script"; Cmd = $pyForPio; Args = @($pioEsptoolPy) }
    }
    if ($pyForPio -and (Test-Path (Join-Path $pioEsptoolDir "esptool\__main__.py"))) {
        return @{ Type = "script"; Cmd = $pyForPio; Args = @("-m", "esptool") }
    }
    # 3. Python module esptool (check safely without tripping Stop on stderr)
    if ($PythonInfo) {
        $prevPref = $ErrorActionPreference
        $ErrorActionPreference = "Continue"
        try {
            $null = & $PythonInfo.Path -m esptool version 2>&1
            if ($LASTEXITCODE -eq 0) {
                return @{ Type = "module"; Cmd = $PythonInfo.Path; Args = @("-m", "esptool") }
            }
        } catch {} finally {
            $ErrorActionPreference = $prevPref
        }
    }
    return $null
}

function Get-ComPorts {
    $ports = @()
    try {
        $pnp = Get-CimInstance -ClassName Win32_PnPEntity -Filter "Name LIKE '%(COM%)'" -ErrorAction SilentlyContinue
        foreach ($dev in $pnp) {
            if ($dev.Name -match '\((COM\d+)\)') {
                $ports += [PSCustomObject]@{
                    Port        = $Matches[1]
                    Name        = $dev.Name
                    Manufacturer= $dev.Manufacturer
                    DeviceID    = $dev.PNPDeviceID
                    Status      = $dev.Status
                }
            }
        }
    } catch {
        $raw = [System.IO.Ports.SerialPort]::GetPortNames()
        foreach ($p in $raw) {
            $ports += [PSCustomObject]@{
                Port = $p; Name = $p; Manufacturer = "Desconhecido"; DeviceID = ""; Status = "OK"
            }
        }
    }
    return $ports | Sort-Object Port
}

function Show-DriverGuidance {
    Write-Header "Orientação sobre Drivers USB (Windows 11)"
    Write-Host "Este script NÃO instala drivers automaticamente por segurança." -ForegroundColor Yellow
    Write-Host ""
    Write-Host "Se nenhuma porta COM aparecer ao conectar o ESP32-S3:"
    Write-Host "  1. Verifique se o cabo USB-C transmite DADOS (cabos só de carga não funcionam)."
    Write-Host "  2. Teste as DUAS portas USB-C da placa ESP32-S3-CAM:"
    Write-Host "     - Porta USB-UART (CH340 / CP2102): recomendada para gravação e monitor serial."
    Write-Host "     - Porta USB-OTG (USB nativo ESP32-S3): aparece como 'USB JTAG/serial debug unit'."
    Write-Host "  3. Drivers oficiais (baixe apenas dos fabricantes):"
    Write-Host "     - CH340/CH341 (WCH):   https://www.wch-ic.com/downloads/CH341SER_EXE.html"
    Write-Host "     - CP210x (Silicon Labs): https://www.silabs.com/developers/usb-to-uart-bridge-vcp-drivers"
    Write-Host "  4. Modo Download manual: segure BOOT, aperte e solte EN/RST, depois solte BOOT."
}

function Invoke-EnvironmentDiagnosis {
    Write-Header "Diagnóstico do Ambiente Windows 11"

    $py = Find-PythonExe
    if ($py) {
        Write-Ok "Python encontrado: $($py.Version) ($($py.Path))"
    } else {
        Write-Warn "Python 3 não encontrado no PATH ou PlatformIO."
        Write-Info "Instale Python 3 em https://www.python.org/downloads/ (ou use a WebFlash no Chrome/Edge)."
    }

    $esp = Find-EsptoolCommand $py
    if ($esp) {
        $verOut = & $esp.Cmd @($esp.Args + @("version")) 2>&1 | Select-Object -First 2
        Write-Ok "esptool disponível: $($verOut -join ' ')"
    } else {
        Write-Warn "esptool não encontrado. Instale com: pip install esptool"
    }

    Write-Header "Portas COM e Dispositivos USB Seriais Detectados"
    $ports = Get-ComPorts
    if ($ports.Count -eq 0) {
        Write-Warn "Nenhuma porta COM detectada no momento."
        Show-DriverGuidance
    } else {
        $ports | Format-Table Port, Name, Manufacturer, Status -AutoSize
        foreach ($p in $ports) {
            if ($p.DeviceID -match "VID_303A") {
                Write-Ok "$($p.Port): Dispositivo oficial Espressif ESP32-S3 (VID 303A)."
            } elseif ($p.DeviceID -match "VID_1A86") {
                Write-Ok "$($p.Port): Ponte USB-UART WCH CH340/CH341 (VID 1A86)."
            } elseif ($p.DeviceID -match "VID_10C4") {
                Write-Ok "$($p.Port): Ponte USB-UART Silicon Labs CP210x (VID 10C4)."
            }
        }
    }

    return @{ Python = $py; Esptool = $esp; Ports = $ports }
}

function Select-ComPort($Ports, $RequestedPort) {
    if ($RequestedPort) { return $RequestedPort }
    if ($Ports.Count -eq 0) {
        Write-Err "Nenhuma porta COM disponível. Conecte o ESP32-S3 e tente novamente."
        return $null
    }
    Write-Host ""
    Write-Host "Selecione a porta COM do ESP32-S3:" -ForegroundColor Cyan
    for ($i = 0; $i -lt $Ports.Count; $i++) {
        Write-Host "  [$($i + 1)] $($Ports[$i].Port) - $($Ports[$i].Name)"
    }
    $choice = Read-Host "Digite o número da porta (ou nome, ex: COM5)"
    if ($choice -match "^COM\d+$") { return $choice.ToUpper() }
    $idx = 0
    if ([int]::TryParse($choice, [ref]$idx) -and $idx -ge 1 -and $idx -le $Ports.Count) {
        return $Ports[$idx - 1].Port
    }
    Write-Err "Seleção inválida."
    return $null
}

function Invoke-ChipAndFlashInfo($Esp, $SelectedPort) {
    Write-Header "Consultando ESP32-S3 e Memória Flash em $SelectedPort"
    Write-Info "Executando flash_id via esptool..."
    & $Esp.Cmd @($Esp.Args + @("--chip", "esp32s3", "--port", $SelectedPort, "flash-id"))
    if ($LASTEXITCODE -ne 0) {
        Write-Warn "Falha ao consultar chip. Tente colocar em modo download (segure BOOT, aperte EN/RST, solte BOOT)."
    }
}

function Invoke-FlashProfile($Esp, $SelectedPort, $SelectedProfile) {
    $profiles = @(
        @{ Id = "standard";          Label = "ILI9341 Standard (10 MHz — TFT somente)" },
        @{ Id = "safe-mode";         Label = "ILI9341 Safe Mode (1 MHz — Recuperação tela branca)" },
        @{ Id = "inverted";          Label = "ILI9341 Inverted Colors (Inversão de cores ativada)" },
        @{ Id = "st7789";            Label = "ST7789 Experimental (Controlador alternativo)" },
        @{ Id = "full-diagnostic";   Label = "Full Diagnostic (Display + Touch + microSD)" },
        @{ Id = "ov5640-diagnostic"; Label = "OV5640 Camera Diagnostic (FPC somente, sem TFT)" },
        @{ Id = "ov5640-tft-live";   Label = "OV5640 TFT Live View (Câmera + TFT nos GPIOs livres 21/47/41/42)" },
        @{ Id = "ov5640-wifi";       Label = "OV5640 Wi-Fi Camera (Servidor MJPEG 192.168.4.1, sem TFT)" },
        @{ Id = "ili9341-tof";        Label = "ILI9341 Standard + Sensor VL53L0X/VL53L1X (Auto-Detect I2C GPIO1/2)" },
        @{ Id = "ili9341-tof-smiley";  Label = "ILI9341 Standard + Sensor VL53L0X/VL53L1X + Smiley (Rosto de robô animado)" },
        @{ Id = "ili9341-mark1-voice"; Label = "ILI9341 Standard + Sensor VL53L0X/VL53L1X + Smiley + Voz (Mark I Wi-Fi + MAX98357A)" }
    )

    if (-not $SelectedProfile) {
        Write-Host ""
        Write-Host "Selecione o perfil de firmware para gravar:" -ForegroundColor Cyan
        for ($i = 0; $i -lt $profiles.Count; $i++) {
            Write-Host "  [$($i + 1)] $($profiles[$i].Id) — $($profiles[$i].Label)"
        }
        $sel = Read-Host "Número do perfil [1-11]"
        $idx = 0
        if ([int]::TryParse($sel, [ref]$idx) -and $idx -ge 1 -and $idx -le $profiles.Count) {
            $SelectedProfile = $profiles[$idx - 1].Id
        } else {
            Write-Err "Perfil inválido."
            return
        }
    }

    $profileDir = Join-Path $FirmwareRoot $SelectedProfile
    $mergedBin  = Join-Path $profileDir "firmware-merged.bin"
    if (-not (Test-Path $mergedBin)) {
        Write-Err "Binário não encontrado: $mergedBin"
        Write-Info "Execute 'python scripts/build_firmware.py' primeiro para compilar os artefatos."
        return
    }

    Write-Header "Confirmação de Gravação (SEM apagar Flash inteira)"
    Write-Host "  Porta COM : $SelectedPort"
    Write-Host "  Perfil    : $SelectedProfile"
    Write-Host "  Arquivo   : $mergedBin"
    Write-Host "  Endereço  : 0x0 (imagem mesclada validada para ESP32-S3)"
    Write-Host "  Baud Rate : $Baud"
    Write-Host ""
    Write-Warn "A gravação sobrescreverá o firmware atual do ESP32-S3 (não executa erase-flash total)."
    $confirm = Read-Host "Deseja continuar? Digite 'S' para confirmar"
    if ($confirm.ToUpper() -ne "S") {
        Write-Info "Operação cancelada pelo usuário."
        return
    }

    Write-Info "Gravando firmware no ESP32-S3..."
    & $Esp.Cmd @($Esp.Args + @(
        "--chip", "esp32s3",
        "--port", $SelectedPort,
        "--baud", "$Baud",
        "write-flash",
        "-z",
        "--flash-mode", "dio",
        "--flash-freq", "80m",
        "--flash-size", "16MB",
        "0x0", $mergedBin
    ))

    if ($LASTEXITCODE -eq 0) {
        Write-Ok "Firmware '$SelectedProfile' gravado com sucesso em $SelectedPort!"
        Write-Info "Pressione EN/RST na placa e verifique o display TFT e o monitor serial (115200 bps)."
    } else {
        Write-Err "Falha na gravação. Verifique o modo BOOT e a porta COM selecionada."
    }
}

# ---- Entry Point ----
$envInfo = Invoke-EnvironmentDiagnosis

if ($Action -eq "diagnose") {
    exit 0
}

if (-not $envInfo.Esptool) {
    Write-Err "esptool é obrigatório para consultar o chip ou gravar firmware via PowerShell."
    Write-Info "Alternativa sem instalação: abra a WebFlash no Google Chrome ou Microsoft Edge."
    exit 1
}

if ($Action -eq "chip-info") {
    $p = Select-ComPort $envInfo.Ports $Port
    if ($p) { Invoke-ChipAndFlashInfo $envInfo.Esptool $p }
    exit 0
}

if ($Action -eq "flash") {
    $p = Select-ComPort $envInfo.Ports $Port
    if ($p) { Invoke-FlashProfile $envInfo.Esptool $p $Profile }
    exit 0
}

# Interactive menu
Write-Host ""
Write-Host "Escolha uma opção:" -ForegroundColor Cyan
Write-Host "  [1] Consultar chip ESP32-S3 e memória Flash (flash-id)"
Write-Host "  [2] Gravar firmware no ESP32-S3"
Write-Host "  [3] Exibir orientação sobre drivers USB"
Write-Host "  [0] Sair"
$opt = Read-Host "Opção"

switch ($opt) {
    "1" {
        $p = Select-ComPort $envInfo.Ports $Port
        if ($p) { Invoke-ChipAndFlashInfo $envInfo.Esptool $p }
    }
    "2" {
        $p = Select-ComPort $envInfo.Ports $Port
        if ($p) { Invoke-FlashProfile $envInfo.Esptool $p $Profile }
    }
    "3" {
        Show-DriverGuidance
    }
    default {
        Write-Info "Encerrado."
    }
}
