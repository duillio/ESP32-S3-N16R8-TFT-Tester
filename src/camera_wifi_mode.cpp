#if defined(FIRMWARE_MODE_CAMERA_WIFI) && FIRMWARE_MODE_CAMERA_WIFI

#include <Arduino.h>
#include <WiFi.h>
#include <Preferences.h>
#include <esp_http_server.h>
#include "hardware_config.h"
#include "firmware_config.h"
#include "camera_config.h"
#include "camera_manager.h"

static constexpr const char* DEFAULT_AP_SSID = "ESP32-S3-OV5640-CAM";
static constexpr const char* DEFAULT_AP_PASS = "12345678";

static httpd_handle_t gWebServer    = nullptr;
static httpd_handle_t gStreamServer = nullptr;
static String gWifiCmdBuf;

static const char INDEX_HTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="pt-BR">
<head>
<meta charset="utf-8"/>
<meta name="viewport" content="width=device-width,initial-scale=1"/>
<title>ESP32-S3 OV5640 Wi-Fi Camera</title>
<style>
  body{margin:0;background:#070b14;color:#e2e8f0;font-family:system-ui,sans-serif;padding:16px}
  .wrap{max-width:920px;margin:0 auto}
  h1{margin:0 0 12px;font-size:1.3rem;color:#38bdf8}
  .card{background:#111a2e;border:1px solid #1e2d4a;border-radius:12px;padding:16px;margin-bottom:14px}
  .stream-box{text-align:center;background:#000;border-radius:10px;overflow:hidden;border:1px solid #1e2d4a}
  #streamImg{max-width:100%;height:auto;display:block;margin:0 auto}
  .controls{display:grid;grid-template-columns:repeat(auto-fit,minmax(190px,1fr));gap:10px;margin-top:12px}
  label{display:block;font-size:.82rem;color:#94a3b8;margin-bottom:4px}
  select,input[type=range],button{width:100%;padding:8px;border-radius:8px;border:1px solid #334155;background:#0e1526;color:#fff}
  button{background:#0284c7;border-color:#38bdf8;font-weight:600;cursor:pointer}
  button:hover{filter:brightness(1.1)}
  .row{display:flex;gap:8px;flex-wrap:wrap;margin-top:12px}
  .row button,.row a{flex:1;min-width:140px;text-align:center;text-decoration:none;padding:9px 12px;border-radius:8px;background:#1e293b;color:#fff;border:1px solid #334155;font-weight:600}
  .meta{font-family:monospace;font-size:.82rem;color:#94a3b8}
</style>
</head>
<body>
<div class="wrap">
  <h1>ESP32-S3 N16R8 — OV5640 Wi-Fi Camera</h1>
  <div class="card">
    <div class="stream-box"><img id="streamImg" alt="OV5640 Live Stream"/></div>
    <div class="row">
      <button onclick="startStream()">Iniciar Stream MJPEG</button>
      <a href="/capture" download="ov5640-photo.jpg">Capturar Fotografia (.JPG)</a>
      <button onclick="refreshStatus()">Atualizar Status</button>
    </div>
    <p class="meta" id="statusLine">Carregando status do sensor...</p>
  </div>
  <div class="card">
    <div class="controls">
      <div><label>Resolução</label>
        <select onchange="setCtrl('framesize',this.value)">
          <option value="5" selected>QVGA (320×240)</option>
          <option value="8">VGA (640×480)</option>
          <option value="9">SVGA (800×600)</option>
          <option value="10">XGA (1024×768)</option>
          <option value="11">HD (1280×720)</option>
        </select>
      </div>
      <div><label>Qualidade JPEG (10=alta, 40=rápida)</label>
        <input type="range" min="10" max="40" value="12" onchange="setCtrl('quality',this.value)"/>
      </div>
      <div><label>Brilho (-2 a 2)</label>
        <input type="range" min="-2" max="2" value="0" onchange="setCtrl('brightness',this.value)"/>
      </div>
      <div><label>Contraste (-2 a 2)</label>
        <input type="range" min="-2" max="2" value="0" onchange="setCtrl('contrast',this.value)"/>
      </div>
      <div><label>Saturação (-2 a 2)</label>
        <input type="range" min="-2" max="2" value="0" onchange="setCtrl('saturation',this.value)"/>
      </div>
      <div><label>Orientação</label>
        <select onchange="applyOrient(this.value)">
          <option value="0,0">Normal</option>
          <option value="1,0">Espelho Horizontal</option>
          <option value="0,1">Inverter Vertical</option>
          <option value="1,1">Rotacionar 180°</option>
        </select>
      </div>
    </div>
  </div>
</div>
<script>
const streamUrl = `${location.protocol}//${location.hostname}:81/stream`;
function startStream(){ document.getElementById('streamImg').src = streamUrl; }
async function setCtrl(v,val){ await fetch(`/control?var=${v}&val=${val}`); }
async function applyOrient(v){ const [h,f]=v.split(','); await setCtrl('hmirror',h); await setCtrl('vflip',f); }
async function refreshStatus(){
  const r = await fetch('/status'); const j = await r.json();
  document.getElementById('statusLine').textContent =
    `Sensor: ${j.model} (PID 0x${j.pid}) | PSRAM livre: ${j.free_psram_kb} KB | Heap: ${j.free_heap_kb} KB | IP: ${j.ip}`;
}
startStream(); refreshStatus();
</script>
</body>
</html>
)rawliteral";

static esp_err_t indexHandler(httpd_req_t* req) {
    httpd_resp_set_type(req, "text/html");
    return httpd_resp_send(req, INDEX_HTML, strlen(INDEX_HTML));
}

static esp_err_t statusHandler(httpd_req_t* req) {
    char json[256];
    String ip = (WiFi.getMode() & WIFI_MODE_STA) && WiFi.status() == WL_CONNECTED
                    ? WiFi.localIP().toString()
                    : WiFi.softAPIP().toString();
    snprintf(json, sizeof(json),
             "{\"initialized\":%s,\"model\":\"%s\",\"pid\":\"%04X\",\"free_psram_kb\":%lu,\"free_heap_kb\":%lu,\"ip\":\"%s\"}",
             gCamInfo.initialized ? "true" : "false",
             gCamInfo.modelName,
             (unsigned)gCamInfo.pid,
             (unsigned long)(ESP.getFreePsram() / 1024UL),
             (unsigned long)(ESP.getFreeHeap() / 1024UL),
             ip.c_str());
    httpd_resp_set_type(req, "application/json");
    return httpd_resp_send(req, json, strlen(json));
}

static esp_err_t captureHandler(httpd_req_t* req) {
    camera_fb_t* fb = esp_camera_fb_get();
    if (!fb) {
        httpd_resp_send_500(req);
        return ESP_FAIL;
    }
    httpd_resp_set_type(req, "image/jpeg");
    httpd_resp_set_hdr(req, "Content-Disposition", "inline; filename=ov5640-capture.jpg");
    esp_err_t res = httpd_resp_send(req, reinterpret_cast<const char*>(fb->buf), fb->len);
    esp_camera_fb_return(fb);
    return res;
}

static esp_err_t controlHandler(httpd_req_t* req) {
    char query[128] = {};
    char varName[32] = {};
    char valStr[16] = {};
    if (httpd_req_get_url_query_str(req, query, sizeof(query)) == ESP_OK) {
        httpd_query_key_value(query, "var", varName, sizeof(varName));
        httpd_query_key_value(query, "val", valStr, sizeof(valStr));
    }
    int val = atoi(valStr);
    sensor_t* s = esp_camera_sensor_get();
    int res = -1;
    if (s) {
        if (strcmp(varName, "framesize") == 0)       res = s->set_framesize(s, (framesize_t)val);
        else if (strcmp(varName, "quality") == 0)    res = s->set_quality(s, val);
        else if (strcmp(varName, "brightness") == 0) res = s->set_brightness(s, val);
        else if (strcmp(varName, "contrast") == 0)   res = s->set_contrast(s, val);
        else if (strcmp(varName, "saturation") == 0) res = s->set_saturation(s, val);
        else if (strcmp(varName, "hmirror") == 0)    res = s->set_hmirror(s, val);
        else if (strcmp(varName, "vflip") == 0)      res = s->set_vflip(s, val);
    }
    if (res != 0) {
        httpd_resp_send_500(req);
        return ESP_FAIL;
    }
    return httpd_resp_send(req, "OK", 2);
}

static esp_err_t streamHandler(httpd_req_t* req) {
    static constexpr const char* BOUNDARY = "123456789000000000000987654321";
    char partHeader[96];
    httpd_resp_set_type(req, "multipart/x-mixed-replace;boundary=123456789000000000000987654321");

    while (true) {
        camera_fb_t* fb = esp_camera_fb_get();
        if (!fb) {
            Serial.println("[ERR] MJPEG stream frame capture failed");
            return ESP_FAIL;
        }
        int hlen = snprintf(partHeader, sizeof(partHeader),
                            "\r\n--%s\r\nContent-Type: image/jpeg\r\nContent-Length: %u\r\n\r\n",
                            BOUNDARY, (unsigned)fb->len);
        esp_err_t res = httpd_resp_send_chunk(req, partHeader, hlen);
        if (res == ESP_OK) {
            res = httpd_resp_send_chunk(req, reinterpret_cast<const char*>(fb->buf), fb->len);
        }
        esp_camera_fb_return(fb);
        if (res != ESP_OK) break;
    }
    return ESP_OK;
}

static void startCameraHttpServers() {
    httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
    cfg.server_port = 80;
    cfg.ctrl_port   = 32768;

    if (httpd_start(&gWebServer, &cfg) == ESP_OK) {
        httpd_uri_t idx = { "/",        HTTP_GET, indexHandler,   nullptr };
        httpd_uri_t st  = { "/status",  HTTP_GET, statusHandler,  nullptr };
        httpd_uri_t cap = { "/capture", HTTP_GET, captureHandler, nullptr };
        httpd_uri_t ctl = { "/control", HTTP_GET, controlHandler, nullptr };
        httpd_register_uri_handler(gWebServer, &idx);
        httpd_register_uri_handler(gWebServer, &st);
        httpd_register_uri_handler(gWebServer, &cap);
        httpd_register_uri_handler(gWebServer, &ctl);
        Serial.println("[HTTP] Control & UI server started on port 80");
    }

    httpd_config_t streamCfg = HTTPD_DEFAULT_CONFIG();
    streamCfg.server_port = 81;
    streamCfg.ctrl_port   = 32769;
    if (httpd_start(&gStreamServer, &streamCfg) == ESP_OK) {
        httpd_uri_t stm = { "/stream", HTTP_GET, streamHandler, nullptr };
        httpd_register_uri_handler(gStreamServer, &stm);
        Serial.println("[HTTP] MJPEG stream server started on port 81 (/stream)");
    }
}

static void startWifiNetwork() {
    Preferences prefs;
    String savedSsid, savedPass;
    if (prefs.begin("cam_wifi", true)) {
        savedSsid = prefs.getString("ssid", "");
        savedPass = prefs.getString("pass", "");
        prefs.end();
    }

    if (savedSsid.length() > 0) {
        Serial.printf("[WIFI] Connecting to saved Wi-Fi SSID '%s'...\n", savedSsid.c_str());
        WiFi.mode(WIFI_STA);
        WiFi.begin(savedSsid.c_str(), savedPass.c_str());
        uint32_t t0 = millis();
        while (WiFi.status() != WL_CONNECTED && (millis() - t0 < 10000)) {
            delay(250);
            Serial.print(".");
        }
        Serial.println();
        if (WiFi.status() == WL_CONNECTED) {
            Serial.printf("[WIFI] Connected! Open: http://%s/\n", WiFi.localIP().toString().c_str());
            return;
        }
        Serial.println("[WARN] STA connection failed; falling back to SoftAP.");
    }

    WiFi.mode(WIFI_AP);
    WiFi.softAP(DEFAULT_AP_SSID, DEFAULT_AP_PASS);
    Serial.printf("[WIFI] SoftAP active: SSID='%s' PASS='%s'\n", DEFAULT_AP_SSID, DEFAULT_AP_PASS);
    Serial.printf("[WIFI] Connect your PC/phone and open: http://%s/\n",
                  WiFi.softAPIP().toString().c_str());
}

static void printWifiHelp() {
    Serial.println("============= OV5640 WI-FI CAMERA COMMANDS =================");
    Serial.println("  help                - Show this help");
    Serial.println("  info                - Show camera, Wi-Fi IP & memory status");
    Serial.println("  pins                - Show internal FPC camera pin mapping");
    Serial.println("  wifi <ssid> <pass>  - Save Wi-Fi credentials & reboot to STA");
    Serial.println("  wifi clear          - Clear saved Wi-Fi and use SoftAP");
    Serial.println("  reset               - Re-initialize camera sensor");
    Serial.println("============================================================");
}

static void handleWifiCommand(String cmd) {
    cmd.trim();
    if (cmd.length() == 0) return;

    String lower = cmd;
    lower.toLowerCase();
    Serial.printf("[CMD] > %s\n", cmd.c_str());

    if (lower == "help" || lower == "?") {
        printWifiHelp();
    } else if (lower == "info") {
        printCameraStatus();
        if (WiFi.status() == WL_CONNECTED) {
            Serial.printf("[WIFI] STA IP: http://%s/\n", WiFi.localIP().toString().c_str());
        } else {
            Serial.printf("[WIFI] SoftAP SSID='%s' IP: http://%s/\n",
                          DEFAULT_AP_SSID, WiFi.softAPIP().toString().c_str());
        }
    } else if (lower == "pins") {
        printCameraPinMapping();
    } else if (lower == "wifi clear") {
        Preferences prefs;
        if (prefs.begin("cam_wifi", false)) {
            prefs.clear();
            prefs.end();
        }
        Serial.println("[WIFI] Saved credentials cleared. Rebooting into SoftAP...");
        delay(400);
        ESP.restart();
    } else if (lower.startsWith("wifi ")) {
        String rest = cmd.substring(5);
        int sp = rest.indexOf(' ');
        if (sp > 0) {
            String ssid = rest.substring(0, sp);
            String pass = rest.substring(sp + 1);
            Preferences prefs;
            if (prefs.begin("cam_wifi", false)) {
                prefs.putString("ssid", ssid);
                prefs.putString("pass", pass);
                prefs.end();
            }
            Serial.printf("[WIFI] Saved SSID '%s'. Rebooting...\n", ssid.c_str());
            delay(400);
            ESP.restart();
        } else {
            Serial.println("[ERR] Usage: wifi <ssid> <password>");
        }
    } else if (lower == "reset") {
        initOv5640Camera(PIXFORMAT_JPEG, FRAMESIZE_QVGA, 2, CAM_XCLK_FREQ_HZ);
    } else {
        Serial.printf("[ERR] Unknown command '%s'. Type 'help'.\n", cmd.c_str());
    }
}

void cameraWifiSetup() {
    Serial.begin(SERIAL_BAUD_RATE);
    uint32_t t0 = millis();
    while (!Serial && (millis() - t0 < 2000)) delay(10);

    Serial.println();
    Serial.println("============================================================");
    Serial.printf("[BOOT] %s v%s — %s\n", FIRMWARE_PROJECT_NAME, FIRMWARE_VERSION, PROFILE_NAME);
    Serial.println("[MODE] OV5640 Wi-Fi MJPEG Camera Server (TFT NOT required)");
    Serial.println("[WARN] Disconnect TFT jumpers from GPIO9..GPIO13 to avoid FPC conflict!");
    Serial.println("============================================================");

    printCameraPinMapping();
    initOv5640Camera(PIXFORMAT_JPEG, FRAMESIZE_QVGA, 2, CAM_XCLK_FREQ_HZ);
    printCameraStatus();

    startWifiNetwork();
    if (gCamInfo.initialized) {
        startCameraHttpServers();
    } else {
        Serial.println("[ERR] HTTP stream server not started because camera failed to initialize.");
    }
    printWifiHelp();
}

void cameraWifiLoop() {
    while (Serial.available() > 0) {
        char c = (char)Serial.read();
        if (c == '\r') continue;
        if (c == '\n') {
            handleWifiCommand(gWifiCmdBuf);
            gWifiCmdBuf = "";
        } else if (gWifiCmdBuf.length() < 96) {
            gWifiCmdBuf += c;
        }
    }
    delay(20);
}

#endif // FIRMWARE_MODE_CAMERA_WIFI
