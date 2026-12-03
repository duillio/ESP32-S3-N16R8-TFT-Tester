#include "serial_commands.h"
#include "hardware_config.h"
#include "firmware_config.h"
#include "hardware_diagnostics.h"
#include "display_tests.h"
#include "touch_tests.h"
#include "sd_tests.h"

static String gSerialBuffer;

void initSerialMonitor() {
    Serial.begin(SERIAL_BAUD_RATE);
    uint32_t waitStart = millis();
    while (!Serial && (millis() - waitStart < 1500)) {
        delay(10);
    }
    Serial.println();
    Serial.println("============================================================");
    Serial.printf("[BOOT] %s v%s\n", FIRMWARE_PROJECT_NAME, FIRMWARE_VERSION);
    Serial.println("[INFO] Type 'help' for interactive diagnostic commands.");
    Serial.println("============================================================");
}

void printSerialHelp() {
    Serial.println("================ INTERACTIVE SERIAL COMMANDS ===============");
    Serial.println("  help        - Show this command list");
    Serial.println("  info        - Show ESP32-S3 hardware, Flash, PSRAM & status");
    Serial.println("  pins        - Show mandatory GPIO mapping");
    Serial.println("  test        - Run full automatic diagnostic loop");
    Serial.println("  loop        - Toggle auto-loop ON/OFF");
    Serial.println("  rgb         - Show R/G/B split verification screen");
    Serial.println("  red|green|blue|white|black - Show solid color screen");
    Serial.println("  bars        - Show SMPTE-style color bars");
    Serial.println("  gradient    - Show RGB & grayscale gradients");
    Serial.println("  text        - Show typography & hardware info screen");
    Serial.println("  shapes      - Show geometric shapes & pixel grid");
    Serial.println("  rotation    - Cycle 0/90/180/270 deg rotation test");
    Serial.println("  deadpixel   - Visual dead/stuck pixel inspection screens");
    Serial.println("  benchmark   - Run animation & fill-speed benchmark");
    Serial.println("  dashboard   - Show diagnostic dashboard");
    Serial.println("  invert      - Toggle display color inversion");
    Serial.println("  bgr         - Toggle BGR / RGB color order (MADCTL)");
    Serial.println("  driver      - Show driver profile & probe MISO registers");
    Serial.println("  spi 1|4|10|20|40 - Set SPI clock frequency in MHz");
    Serial.println("  altinit     - Send alternative white-screen recovery init");
    Serial.println("  touch       - Launch optional XPT2046 touch test");
    Serial.println("  sd          - Run optional non-destructive microSD test");
    Serial.println("  reset       - Hardware reset & re-init display");
    Serial.println("============================================================");
}

static bool executeCommand(const String& rawCmd) {
    String cmd = rawCmd;
    cmd.trim();
    cmd.toLowerCase();
    if (cmd.length() == 0) return false;

    Serial.printf("[CMD] > %s\n", cmd.c_str());

    if (cmd == "help" || cmd == "?") {
        printSerialHelp();
        return false;
    }
    if (cmd == "info") {
        printSystemInfo();
        return false;
    }
    if (cmd == "pins") {
        printPinMapping();
        return false;
    }
    if (cmd == "test") {
        gDiagState.autoLoopEnabled = true;
        Serial.println("[TEST] Full diagnostic auto-loop ENABLED");
        return true;
    }
    if (cmd == "loop") {
        gDiagState.autoLoopEnabled = !gDiagState.autoLoopEnabled;
        Serial.printf("[TEST] Auto-loop: %s\n", gDiagState.autoLoopEnabled ? "ENABLED" : "PAUSED");
        return true;
    }

    // Manual visual commands pause auto-loop so user can inspect the screen
    if (cmd == "rgb") {
        gDiagState.autoLoopEnabled = false;
        showRgbQuickTest();
        return true;
    }
    if (cmd == "red") {
        gDiagState.autoLoopEnabled = false;
        showSolidColorScreen(0xF800, "VERMELHO / RED", 0xFFFF);
        return true;
    }
    if (cmd == "green") {
        gDiagState.autoLoopEnabled = false;
        showSolidColorScreen(0x07E0, "VERDE / GREEN", 0x0000);
        return true;
    }
    if (cmd == "blue") {
        gDiagState.autoLoopEnabled = false;
        showSolidColorScreen(0x001F, "AZUL / BLUE", 0xFFFF);
        return true;
    }
    if (cmd == "white") {
        gDiagState.autoLoopEnabled = false;
        showSolidColorScreen(0xFFFF, "BRANCO / WHITE", 0x0000);
        return true;
    }
    if (cmd == "black") {
        gDiagState.autoLoopEnabled = false;
        showSolidColorScreen(0x0000, "PRETO / BLACK", 0xFFFF);
        return true;
    }
    if (cmd == "bars") {
        gDiagState.autoLoopEnabled = false;
        runTest03ColorBars();
        return true;
    }
    if (cmd == "gradient") {
        gDiagState.autoLoopEnabled = false;
        showGradientScreen();
        return true;
    }
    if (cmd == "text") {
        gDiagState.autoLoopEnabled = false;
        runTest04TextInfo();
        return true;
    }
    if (cmd == "shapes") {
        gDiagState.autoLoopEnabled = false;
        runTest05GeometricShapes();
        return true;
    }
    if (cmd == "rotation") {
        gDiagState.autoLoopEnabled = false;
        runTest06Rotation();
        return true;
    }
    if (cmd == "rot 0" || cmd == "rot 1" || cmd == "rot 2" || cmd == "rot 3") {
        gDiagState.autoLoopEnabled = false;
        uint8_t r = (uint8_t)(cmd.charAt(4) - '0');
        setDisplayRotation(r);
        runTest03ColorBars();
        return true;
    }
    if (cmd == "deadpixel") {
        gDiagState.autoLoopEnabled = false;
        runTest07DeadPixels();
        return true;
    }
    if (cmd == "benchmark") {
        gDiagState.autoLoopEnabled = false;
        runTest08AnimationBenchmark();
        return true;
    }
    if (cmd == "dashboard") {
        gDiagState.autoLoopEnabled = false;
        runTest09Dashboard();
        return true;
    }
    if (cmd == "invert") {
        setDisplayInvert(!gDiagState.invertColors);
        return false;
    }
    if (cmd == "bgr") {
        setDisplayBgrMode(!gDiagState.bgrMode);
        return false;
    }
    if (cmd == "driver") {
        gDiagState.autoLoopEnabled = false;
        probeControllerRegisters();
        showDriverInfoScreen();
        return true;
    }
    if (cmd == "spi 1") {
        setDisplaySpiFrequency(1000000);
        return false;
    }
    if (cmd == "spi 4") {
        setDisplaySpiFrequency(4000000);
        return false;
    }
    if (cmd == "spi 10") {
        setDisplaySpiFrequency(10000000);
        return false;
    }
    if (cmd == "spi 20") {
        setDisplaySpiFrequency(20000000);
        return false;
    }
    if (cmd == "spi 40") {
        setDisplaySpiFrequency(40000000);
        return false;
    }
    if (cmd == "altinit") {
        gDiagState.autoLoopEnabled = false;
        initDisplayController(true);
        showRgbQuickTest();
        return true;
    }
    if (cmd == "touch") {
        gDiagState.autoLoopEnabled = false;
        runInteractiveTouchTest(20000);
        return true;
    }
    if (cmd == "sd") {
        gDiagState.autoLoopEnabled = false;
        runMicroSdDiagnostic(true);
        return true;
    }
    if (cmd == "reset") {
        Serial.println("[TFT] Executing hardware reset & controller re-init...");
        initDisplayController(false);
        runTest01Initialization();
        return true;
    }

    Serial.printf("[ERR] Unknown command '%s'. Type 'help' for available commands.\n", cmd.c_str());
    return false;
}

bool processSerialCommands() {
    bool interrupted = false;
    while (Serial.available() > 0) {
        char c = (char)Serial.read();
        if (c == '\r') continue;
        if (c == '\n') {
            if (gSerialBuffer.length() > 0) {
                if (executeCommand(gSerialBuffer)) {
                    interrupted = true;
                }
                gSerialBuffer = "";
            }
        } else if (gSerialBuffer.length() < 64) {
            gSerialBuffer += c;
        }
    }
    return interrupted;
}
