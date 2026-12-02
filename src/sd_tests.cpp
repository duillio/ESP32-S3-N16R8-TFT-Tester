#include "sd_tests.h"
#include "hardware_config.h"
#include "firmware_config.h"
#include "hardware_diagnostics.h"
#include "display_tests.h"
#include <SD.h>

static constexpr uint16_t S_BG     = 0x0841;
static constexpr uint16_t S_CARD   = 0x10A3;
static constexpr uint16_t S_ACCENT = 0x05FF;
static constexpr uint16_t S_WHITE  = 0xFFFF;
static constexpr uint16_t S_GREEN  = 0x2E8B;
static constexpr uint16_t S_WARN   = 0xFD60;
static constexpr uint16_t S_MUTED  = 0x8410;

static const char* sdCardTypeStr(uint8_t cardType) {
    switch (cardType) {
        case CARD_MMC:  return "MMC";
        case CARD_SD:   return "SDSC";
        case CARD_SDHC: return "SDHC/SDXC";
        default:        return "UNKNOWN";
    }
}

bool runMicroSdDiagnostic(bool drawToDisplay) {
    Serial.printf("[SD] Probing microSD on SD_CS=GPIO%d (shared SPI @ 4 MHz)...\n", SD_CS);
    deselectAllSpiChipSelects();

    Adafruit_GFX* gfx = getDisplayGfx();
    if (drawToDisplay) {
        setDisplayRotation(1);
        gfx->fillScreen(S_BG);
        gfx->fillRect(0, 0, 320, 26, S_CARD);
        gfx->drawFastHLine(0, 26, 320, S_ACCENT);
        gfx->setTextSize(1);
        gfx->setTextColor(S_ACCENT, S_CARD);
        gfx->setCursor(10, 9);
        gfx->print("MICROSD DIAGNOSTIC (NON-DESTRUCTIVE)");
    }

    if (!SD.begin(SD_CS, gTftSpi, SD_SPI_FREQUENCY)) {
        gDiagState.sdDetected = false;
        Serial.println("[SD] Card not detected or SD pins not connected (display continues normally).");
        if (drawToDisplay) {
            gfx->setTextColor(S_WARN, S_BG);
            gfx->setCursor(16, 56);
            gfx->print("microSD: NOT DETECTED");
            gfx->setTextColor(S_MUTED, S_BG);
            gfx->setCursor(16, 76);
            gfx->print("Normal if SD_CS/SD_MOSI/SD_MISO/SD_SCK");
            gfx->setCursor(16, 90);
            gfx->print("are not wired or no card is inserted.");
        }
        deselectAllSpiChipSelects();
        return false;
    }

    uint8_t cardType = SD.cardType();
    if (cardType == CARD_NONE) {
        gDiagState.sdDetected = false;
        Serial.println("[SD] No microSD card attached.");
        SD.end();
        deselectAllSpiChipSelects();
        return false;
    }

    gDiagState.sdDetected = true;
    uint64_t totalMB = SD.totalBytes() / (1024ULL * 1024ULL);
    uint64_t usedMB  = SD.usedBytes() / (1024ULL * 1024ULL);
    uint64_t freeMB  = (totalMB >= usedMB) ? (totalMB - usedMB) : 0;

    Serial.printf("[SD] Type: %s | Total: %llu MB | Used: %llu MB | Free: %llu MB\n",
                  sdCardTypeStr(cardType), totalMB, usedMB, freeMB);

    // List up to 8 root entries (read-only)
    int fileCount = 0;
    File root = SD.open("/");
    if (root && root.isDirectory()) {
        Serial.println("[SD] Root directory listing (first 8 entries):");
        File entry = root.openNextFile();
        while (entry && fileCount < 8) {
            Serial.printf("  - %s (%s, %lu bytes)\n",
                          entry.name(),
                          entry.isDirectory() ? "DIR" : "FILE",
                          (unsigned long)entry.size());
            entry.close();
            fileCount++;
            entry = root.openNextFile();
        }
        root.close();
    }

    // Non-destructive write/read test using an exclusive temporary file
    const char* tempPath = "/_esp32s3_tft_diag_tmp.txt";
    bool writeOk = false;
    bool readOk  = false;
    const char* testPayload = "ESP32-S3-N16R8-TFT-DIAG-OK";

    if (!SD.exists(tempPath)) {
        File wf = SD.open(tempPath, FILE_WRITE);
        if (wf) {
            size_t written = wf.print(testPayload);
            wf.close();
            writeOk = (written == strlen(testPayload));
        }
        if (writeOk) {
            File rf = SD.open(tempPath, FILE_READ);
            if (rf) {
                String content = rf.readString();
                rf.close();
                readOk = (content == testPayload);
            }
            // Clean up only our exclusive temporary file
            SD.remove(tempPath);
        }
    } else {
        Serial.println("[WARN] Exclusive temp file already exists; skipping write test to avoid overwrite.");
    }

    Serial.printf("[SD] Temp Write Test: %s | Read Verify: %s\n",
                  writeOk ? "PASS" : "SKIP/FAIL",
                  readOk  ? "PASS" : "SKIP/FAIL");

    SD.end();
    deselectAllSpiChipSelects();

    if (drawToDisplay) {
        gfx->setTextSize(1);
        gfx->setTextColor(S_GREEN, S_BG);
        gfx->setCursor(16, 44);
        gfx->printf("Card Detected : %s", sdCardTypeStr(cardType));

        gfx->setTextColor(S_WHITE, S_BG);
        gfx->setCursor(16, 62);
        gfx->printf("Total Capacity: %llu MB", totalMB);
        gfx->setCursor(16, 78);
        gfx->printf("Free Space    : %llu MB", freeMB);
        gfx->setCursor(16, 94);
        gfx->printf("Root Entries  : %d listed", fileCount);

        gfx->setTextColor(writeOk ? S_GREEN : S_WARN, S_BG);
        gfx->setCursor(16, 118);
        gfx->printf("Write Test    : %s", writeOk ? "PASS (temp file)" : "SKIPPED/FAIL");
        gfx->setTextColor(readOk ? S_GREEN : S_WARN, S_BG);
        gfx->setCursor(16, 134);
        gfx->printf("Read Verify   : %s", readOk ? "PASS" : "SKIPPED/FAIL");
        gfx->setTextColor(S_MUTED, S_BG);
        gfx->setCursor(16, 162);
        gfx->print("Existing user files were NOT modified.");
    }

    return true;
}
