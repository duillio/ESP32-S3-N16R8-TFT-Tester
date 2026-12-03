#include "hardware_diagnostics.h"
#include "hardware_config.h"
#include "firmware_config.h"
#include <esp_chip_info.h>
#include <esp_flash.h>

SPIClass& gTftSpi = SPI;

DiagnosticState gDiagState = {
    false,                   // initSent
    false,                   // misoReadConfirmed
    DEFAULT_INVERT_COLORS != 0,
    DEFAULT_BGR_MODE != 0,
    true,                    // autoLoopEnabled
    false,                   // touchDetected
    false,                   // sdDetected
    DEFAULT_ROTATION,        // currentRotation (0=Portrait 240x320 for standard, 1=Landscape)
    TFT_SPI_FREQUENCY,       // spiFrequencyHz
    0,                       // lastFillTimeMs
    0.0f,                    // lastFps
    0,                       // cycleCount
    {0, 0, 0, 0},            // regRddid
    {0, 0, 0, 0},            // regId4
    0,                       // regPowerMode
    0,                       // regMadctl
    0,                       // regPixFmt
    0,                       // regSelfDiag
    "Unconfirmed"            // detectedController
};

const char* getDriverName() {
#if defined(DRIVER_ST7789) && DRIVER_ST7789
    return "ST7789";
#else
    return "ILI9341";
#endif
}

uint32_t getDetectedFlashMB() {
    uint32_t flashSize = ESP.getFlashChipSize();
    return flashSize / (1024UL * 1024UL);
}

uint32_t getDetectedPsramMB() {
    uint32_t psramSize = ESP.getPsramSize();
    return psramSize / (1024UL * 1024UL);
}

void deselectAllSpiChipSelects() {
    pinMode(TFT_CS, OUTPUT);
    digitalWrite(TFT_CS, HIGH);

    pinMode(TOUCH_CS, OUTPUT);
    digitalWrite(TOUCH_CS, HIGH);

    pinMode(SD_CS, OUTPUT);
    digitalWrite(SD_CS, HIGH);

    pinMode(TFT_DC, OUTPUT);
    digitalWrite(TFT_DC, HIGH);

    pinMode(TFT_RST, OUTPUT);
    digitalWrite(TFT_RST, HIGH);
}

void initSharedSpiBus() {
    deselectAllSpiChipSelects();
    gTftSpi.end();
    delay(10);
    // Explicitly bind FSPI to mandatory GPIOs; pass ss=-1 so CS pins (10/16/18) stay pure GPIO
    gTftSpi.begin(TFT_SCLK, TFT_MISO, TFT_MOSI, -1);
    Serial.printf("[SPI] Explicit FSPI init: SCLK=%d MOSI=%d MISO=%d (manual CS=%d)\n",
                  TFT_SCLK, TFT_MOSI, TFT_MISO, TFT_CS);
}

void performDisplayHardwareReset() {
    Serial.printf("[TFT] Hardware reset on GPIO%d (LOW %dms, HIGH %dms)\n",
                  TFT_RST, TFT_RESET_LOW_MS, TFT_RESET_HIGH_MS);
    pinMode(TFT_RST, OUTPUT);
    digitalWrite(TFT_RST, HIGH);
    delay(20);
    digitalWrite(TFT_RST, LOW);
    delay(TFT_RESET_LOW_MS);
    digitalWrite(TFT_RST, HIGH);
    delay(TFT_RESET_HIGH_MS);
}

static bool isInconclusiveByte(uint8_t v) {
    return (v == 0x00 || v == 0xFF);
}

static void spiReadRegisterBytes(uint8_t cmd, uint8_t* outBuf, size_t count, bool dummyByte) {
    deselectAllSpiChipSelects();
    gTftSpi.beginTransaction(SPISettings(1000000, MSBFIRST, SPI_MODE0));
    digitalWrite(TFT_DC, LOW);
    digitalWrite(TFT_CS, LOW);
    gTftSpi.transfer(cmd);
    digitalWrite(TFT_DC, HIGH);
    if (dummyByte) {
        gTftSpi.transfer(0x00);
    }
    for (size_t i = 0; i < count; ++i) {
        outBuf[i] = gTftSpi.transfer(0x00);
    }
    digitalWrite(TFT_CS, HIGH);
    gTftSpi.endTransaction();
}

static void spiWriteRawCommand(uint8_t cmd, const uint8_t* data, size_t len) {
    deselectAllSpiChipSelects();
    gTftSpi.beginTransaction(SPISettings(1000000, MSBFIRST, SPI_MODE0));
    digitalWrite(TFT_DC, LOW);
    digitalWrite(TFT_CS, LOW);
    gTftSpi.transfer(cmd);
    if (len > 0 && data != nullptr) {
        digitalWrite(TFT_DC, HIGH);
        for (size_t i = 0; i < len; ++i) {
            gTftSpi.transfer(data[i]);
        }
    }
    digitalWrite(TFT_CS, HIGH);
    gTftSpi.endTransaction();
}

void probeControllerRegisters() {
    Serial.println("[TFT] Probing controller registers via MISO (1 MHz)...");

    spiReadRegisterBytes(0x04, gDiagState.regRddid, 4, false);
    spiReadRegisterBytes(0xD3, gDiagState.regId4, 4, false);
    spiReadRegisterBytes(0x0A, &gDiagState.regPowerMode, 1, false);
    spiReadRegisterBytes(0x0B, &gDiagState.regMadctl, 1, false);
    spiReadRegisterBytes(0x0C, &gDiagState.regPixFmt, 1, false);
    spiReadRegisterBytes(0x0F, &gDiagState.regSelfDiag, 1, false);

    Serial.printf("[REG] 0x04 (RDDID)   : %02X %02X %02X %02X\n",
                  gDiagState.regRddid[0], gDiagState.regRddid[1],
                  gDiagState.regRddid[2], gDiagState.regRddid[3]);
    Serial.printf("[REG] 0xD3 (ID4)     : %02X %02X %02X %02X\n",
                  gDiagState.regId4[0], gDiagState.regId4[1],
                  gDiagState.regId4[2], gDiagState.regId4[3]);
    Serial.printf("[REG] 0x0A (PWRMODE) : 0x%02X\n", gDiagState.regPowerMode);
    Serial.printf("[REG] 0x0B (MADCTL)  : 0x%02X\n", gDiagState.regMadctl);
    Serial.printf("[REG] 0x0C (PIXFMT)  : 0x%02X\n", gDiagState.regPixFmt);
    Serial.printf("[REG] 0x0F (SELFDIAG): 0x%02X\n", gDiagState.regSelfDiag);

    // Check ILI9341 signature in ID4 (typically dummy, 0x00, 0x93, 0x41)
    bool ili9341Match =
        (gDiagState.regId4[2] == 0x93 && gDiagState.regId4[3] == 0x41) ||
        (gDiagState.regId4[1] == 0x93 && gDiagState.regId4[2] == 0x41);

    // Check ST7789 signature in RDDID (typically 0x85 0x85 0x52)
    bool st7789Match =
        (gDiagState.regRddid[1] == 0x85 && gDiagState.regRddid[2] == 0x85) ||
        (gDiagState.regRddid[0] == 0x85 && gDiagState.regRddid[1] == 0x85);

    bool anyMeaningfulByte =
        !isInconclusiveByte(gDiagState.regPowerMode) ||
        !isInconclusiveByte(gDiagState.regMadctl) ||
        !isInconclusiveByte(gDiagState.regPixFmt) ||
        !isInconclusiveByte(gDiagState.regSelfDiag) ||
        ili9341Match || st7789Match;

    if (ili9341Match) {
        gDiagState.misoReadConfirmed = true;
        snprintf(gDiagState.detectedController, sizeof(gDiagState.detectedController), "ILI9341 (0x9341)");
        Serial.println("[TFT] MISO Read CONFIRMED: ILI9341 signature (0x9341) detected.");
    } else if (st7789Match) {
        gDiagState.misoReadConfirmed = true;
        snprintf(gDiagState.detectedController, sizeof(gDiagState.detectedController), "ST7789 (0x8585)");
        Serial.println("[TFT] MISO Read CONFIRMED: ST7789 signature (0x8585) detected.");
    } else if (anyMeaningfulByte) {
        gDiagState.misoReadConfirmed = true;
        snprintf(gDiagState.detectedController, sizeof(gDiagState.detectedController), "SPI Resp (Custom)");
        Serial.println("[TFT] MISO Read received non-trivial register values (controller active).");
    } else {
        gDiagState.misoReadConfirmed = false;
        snprintf(gDiagState.detectedController, sizeof(gDiagState.detectedController), "Inconclusive");
        Serial.println("[WARN] MISO Read INCONCLUSIVE (all 0x00/0xFF). Normal if SDO(MISO) is disconnected.");
    }
}

void sendAlternativeInitSequence() {
    Serial.println("[TFT] Sending alternative low-level recovery init sequence (1 MHz)...");
    performDisplayHardwareReset();

    // Software reset
    spiWriteRawCommand(0x01, nullptr, 0);
    delay(150);

    // Sleep Out
    spiWriteRawCommand(0x11, nullptr, 0);
    delay(150);

    // Pixel Format: 16-bit RGB565
    const uint8_t pixFmt = 0x55;
    spiWriteRawCommand(0x3A, &pixFmt, 1);
    delay(20);

    // MADCTL: portrait + BGR if enabled
    const uint8_t madctl = gDiagState.bgrMode ? 0x48 : 0x40;
    spiWriteRawCommand(0x36, &madctl, 1);
    delay(20);

    // Inversion setting
    spiWriteRawCommand(gDiagState.invertColors ? 0x21 : 0x20, nullptr, 0);
    delay(20);

    // Normal Display Mode On
    spiWriteRawCommand(0x13, nullptr, 0);
    delay(20);

    // Display On
    spiWriteRawCommand(0x29, nullptr, 0);
    delay(120);

    Serial.println("[TFT] Alternative init sequence sent.");
}

void printSystemInfo() {
    esp_chip_info_t chipInfo;
    esp_chip_info(&chipInfo);

    uint32_t flashBytes = ESP.getFlashChipSize();
    uint32_t psramBytes = ESP.getPsramSize();
    uint32_t freePsram  = ESP.getFreePsram();
    uint32_t freeHeap   = ESP.getFreeHeap();
    uint32_t totalHeap  = ESP.getHeapSize();

    Serial.println("============================================================");
    Serial.printf("[BOOT] %s v%s\n", FIRMWARE_PROJECT_NAME, FIRMWARE_VERSION);
    Serial.printf("[PROFILE] %s (%s)\n", PROFILE_NAME, PROFILE_ID);
    Serial.printf("[CHIP] %s (Rev %d.%d, %d cores)\n",
                  ESP.getChipModel(),
                  chipInfo.revision / 100,
                  chipInfo.revision % 100,
                  chipInfo.cores);
    Serial.printf("[CPU] %u MHz\n", ESP.getCpuFreqMHz());
    Serial.printf("[FLASH] %u MB (%u bytes) @ %u MHz\n",
                  flashBytes / (1024UL * 1024UL),
                  flashBytes,
                  ESP.getFlashChipSpeed() / 1000000UL);

    if (psramBytes > 0) {
        Serial.printf("[PSRAM] %u MB (%u bytes total, %u bytes free)\n",
                      psramBytes / (1024UL * 1024UL), psramBytes, freePsram);
    } else {
        Serial.println("[PSRAM] Not detected / unavailable (continuing display tests)");
    }

    Serial.printf("[HEAP] %u / %u bytes free\n", freeHeap, totalHeap);
    Serial.printf("[TFT] Driver profile: %s | Invert: %s | Color order: %s\n",
                  getDriverName(),
                  gDiagState.invertColors ? "ON" : "OFF",
                  gDiagState.bgrMode ? "BGR" : "RGB");
    Serial.printf("[SPI] Frequency: %.1f MHz (%lu Hz)\n",
                  gDiagState.spiFrequencyHz / 1000000.0f,
                  (unsigned long)gDiagState.spiFrequencyHz);
    Serial.printf("[STATUS] InitSent=%s | MisoConfirmed=%s (%s) | Visual=Awaiting user\n",
                  gDiagState.initSent ? "YES" : "NO",
                  gDiagState.misoReadConfirmed ? "YES" : "INCONCLUSIVE",
                  gDiagState.detectedController);
    Serial.println("============================================================");
}

void printPinMapping() {
    Serial.println("---------------- GPIO PIN MAPPING (MANDATORY) --------------");
    Serial.printf("[SPI]   MOSI(SDI)=GPIO%d | MISO(SDO)=GPIO%d | SCLK=GPIO%d\n",
                  TFT_MOSI, TFT_MISO, TFT_SCLK);
    Serial.printf("[TFT]   CS=GPIO%d | DC=GPIO%d | RST=GPIO%d | LED=3V3 | VCC=3V3\n",
                  TFT_CS, TFT_DC, TFT_RST);
    Serial.printf("[TOUCH] T_CS=GPIO%d | T_IRQ=GPIO%d (shared SPI, optional)\n",
                  TOUCH_CS, TOUCH_IRQ);
    Serial.printf("[SD]    SD_CS=GPIO%d (shared SPI, optional)\n", SD_CS);
    Serial.println("[SAFE]  Reserved avoided: PSRAM(35-37), Boot(0,3,45,46), USB(19-20), UART(43-44)");
    Serial.println("------------------------------------------------------------");
}
