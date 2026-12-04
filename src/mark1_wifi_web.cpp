#if defined(FIRMWARE_MODE_MARK1_VOICE) && FIRMWARE_MODE_MARK1_VOICE

#include "mark1_modules.h"
#include "firmware_config.h"
#include <WiFi.h>
#include <ESPmDNS.h>
#include <WebServer.h>
#include <Preferences.h>

// ============================================================================
// 1. ConfigurationManager (NVS Persistence — NEVER hardcodes real passwords!)
// ============================================================================
Mark1Config gM1Cfg;
static bool gUsingCustomWifi = false;

static void m1ApplyDefaultWifi() {
    snprintf(gM1Cfg.wifiSsid, sizeof(gM1Cfg.wifiSsid), "Casa");
    gM1Cfg.wifiPass[0] = '\0';
    gUsingCustomWifi = false;
}

void m1ConfigLoad() {
    // Safe public defaults (password intentionally empty until configured locally)
    m1ApplyDefaultWifi();
    snprintf(gM1Cfg.ttsUrl,    sizeof(gM1Cfg.ttsUrl),    "http://192.168.0.100:5050/tts");
    snprintf(gM1Cfg.voice,     sizeof(gM1Cfg.voice),     "pt-br-friendly");
    snprintf(gM1Cfg.greetText, sizeof(gM1Cfg.greetText), "Oieeee! Que bom que voce chegou!");
    gM1Cfg.apiToken[0]    = '\0';
    gM1Cfg.volume         = 75;
    gM1Cfg.speed          = 1.0f;
    gM1Cfg.presenceCm     = 60.0f;
    gM1Cfg.aloneReturnSec = 2;
    gM1Cfg.autoGreet      = true;
    gM1Cfg.animMouth      = true;
    gM1Cfg.animEyes       = true;

    Preferences p;
    if (p.begin("mark1", true)) {
        String s;
        gUsingCustomWifi = p.getBool("wcustom", false);
        s = p.getString("ssid", gM1Cfg.wifiSsid);   snprintf(gM1Cfg.wifiSsid,  sizeof(gM1Cfg.wifiSsid),  "%s", s.c_str());
        s = p.getString("pass", "");                snprintf(gM1Cfg.wifiPass,  sizeof(gM1Cfg.wifiPass),  "%s", s.c_str());
        if (strlen(gM1Cfg.wifiPass) > 0 && strcmp(gM1Cfg.wifiSsid, "Casa") != 0) {
            gUsingCustomWifi = true;
        }
        s = p.getString("tts",  gM1Cfg.ttsUrl);     s.trim(); snprintf(gM1Cfg.ttsUrl, sizeof(gM1Cfg.ttsUrl), "%s", s.c_str());
        s = p.getString("voice",gM1Cfg.voice);      snprintf(gM1Cfg.voice,     sizeof(gM1Cfg.voice),     "%s", s.c_str());
        s = p.getString("greet",gM1Cfg.greetText);  snprintf(gM1Cfg.greetText, sizeof(gM1Cfg.greetText), "%s", s.c_str());
        s = p.getString("token","");                snprintf(gM1Cfg.apiToken,  sizeof(gM1Cfg.apiToken),  "%s", s.c_str());
        gM1Cfg.volume         = p.getUChar("vol", 75);
        gM1Cfg.speed          = p.getFloat("spd", 1.0f);
        gM1Cfg.presenceCm     = p.getFloat("pres", 60.0f);
        gM1Cfg.aloneReturnSec = p.getUChar("ret", 2);
        gM1Cfg.autoGreet      = p.getBool("agrt", true);
        gM1Cfg.animMouth      = p.getBool("amth", true);
        gM1Cfg.animEyes       = p.getBool("aeye", true);
        p.end();
    }
}

void m1ConfigSave() {
    Preferences p;
    if (p.begin("mark1", false)) {
        p.putBool("wcustom", gUsingCustomWifi);
        p.putString("ssid",  gM1Cfg.wifiSsid);
        p.putString("pass",  gM1Cfg.wifiPass);
        p.putString("tts",   gM1Cfg.ttsUrl);
        p.putString("voice", gM1Cfg.voice);
        p.putString("greet", gM1Cfg.greetText);
        p.putString("token", gM1Cfg.apiToken);
        p.putUChar("vol",    gM1Cfg.volume);
        p.putFloat("spd",    gM1Cfg.speed);
        p.putFloat("pres",   gM1Cfg.presenceCm);
        p.putUChar("ret",    gM1Cfg.aloneReturnSec);
        p.putBool("agrt",    gM1Cfg.autoGreet);
        p.putBool("amth",    gM1Cfg.animMouth);
        p.putBool("aeye",    gM1Cfg.animEyes);
        p.end();
    }
}

void m1ConfigSaveWifi(const char* ssid, const char* pass) {
    snprintf(gM1Cfg.wifiSsid, sizeof(gM1Cfg.wifiSsid), "%s", ssid ? ssid : "");
    snprintf(gM1Cfg.wifiPass, sizeof(gM1Cfg.wifiPass), "%s", pass ? pass : "");
    gUsingCustomWifi = true;
    m1ConfigSave();
}

static void m1ConfigResetWifiDefaults() {
    m1ApplyDefaultWifi();
    Preferences p;
    if (p.begin("mark1", false)) {
        p.putBool("wcustom", false);
        p.putString("ssid", gM1Cfg.wifiSsid);
        p.putString("pass", gM1Cfg.wifiPass);
        p.end();
    }
}

// ============================================================================
// 2. WiFiManager (STA DHCP + mDNS mark-i.local + Async Scan + Web Serial API)
// ============================================================================
static bool     gWifiStarted      = false;
static bool     gMdnsStarted      = false;
static bool     gApFallback       = false;
static bool     gWebServerRunning = false;
static bool     gManualDisconnect = false;
static bool     gWifiConnecting   = false;
static uint32_t gConnectStartMs   = 0;
static String   gConnectReqId     = "";
static bool     gScanPending      = false;
static String   gScanReqId        = "";
static uint32_t gLastWifiTickMs   = 0;
static uint32_t gLastReconnectMs  = 0;

static int m1RssiToQuality(int rssi) {
    if (rssi == 0) return 0;
    if (rssi <= -100) return 0;
    if (rssi >= -50) return 100;
    return 2 * (rssi + 100);
}

static String m1EscJson(const char* s) {
    String out;
    if (!s) return out;
    while (*s) {
        char c = *s++;
        if (c == '"' || c == '\\') { out += '\\'; out += c; }
        else if (c == '\n') out += "\\n";
        else if (c == '\r') out += "\\r";
        else if ((uint8_t)c >= 0x20) out += c;
    }
    return out;
}

static void m1SerialPrintlnSafe(const String& s) {
    // ESP32-S3 native USB CDC has a 256-byte TX buffer; chunk to 64 bytes so JSON never truncates
    const char* p = s.c_str();
    size_t len = s.length();
    size_t off = 0;
    while (off < len) {
        size_t chunk = (len - off > 64) ? 64 : (len - off);
        Serial.write((const uint8_t*)(p + off), chunk);
        Serial.flush();
        delay(3);
        off += chunk;
    }
    Serial.write('\n');
    Serial.flush();
    delay(2);
}

static void m1EmitSysInfoJson(const String& reqId) {
    String j = "{\"event\":\"sys.info\"";
    if (reqId.length() > 0) j += ",\"request_id\":\"" + m1EscJson(reqId.c_str()) + "\"";
    j += ",\"firmware\":\"11. ILI9341 Standard + Sensor VL53L0X/VL53L1X + Smiley + Voz\"";
    j += ",\"profile\":\"ili9341-mark1-voice\"";
    j += ",\"version\":\"" FIRMWARE_VERSION "\"";
    j += ",\"board\":\"ESP32-S3 N16R8\"";
    j += ",\"wifi\":true,\"wifi_config\":true,\"audio\":true,\"tof\":true}";
    m1SerialPrintlnSafe(j);
}

static void m1EmitWifiStatusJson(const String& reqId, const char* msg = nullptr) {
    bool staConn = (WiFi.status() == WL_CONNECTED);
    const char* st = "disconnected";
    if (staConn) st = "connected";
    else if (gWifiConnecting) st = "connecting";
    else if (gApFallback) st = "ap_setup";

    int rssi = staConn ? WiFi.RSSI() : 0;
    int qual = staConn ? m1RssiToQuality(rssi) : 0;
    int chan = staConn ? (int)WiFi.channel() : 0;
    String ssid = staConn ? WiFi.SSID() : String(gM1Cfg.wifiSsid);
    String ip   = staConn ? WiFi.localIP().toString() : (gApFallback ? WiFi.softAPIP().toString() : String("0.0.0.0"));
    String gw   = staConn ? WiFi.gatewayIP().toString() : String("0.0.0.0");
    String mask = staConn ? WiFi.subnetMask().toString() : String("0.0.0.0");
    String mac  = WiFi.macAddress();

    String j = "{\"event\":\"wifi.status\"";
    if (reqId.length() > 0) j += ",\"request_id\":\"" + m1EscJson(reqId.c_str()) + "\"";
    j += ",\"state\":\"" + String(st) + "\"";
    j += ",\"connected\":" + String(staConn ? "true" : "false");
    j += ",\"ssid\":\"" + m1EscJson(ssid.c_str()) + "\"";
    j += ",\"ip\":\"" + ip + "\"";
    j += ",\"mac\":\"" + mac + "\"";
    j += ",\"gateway\":\"" + gw + "\"";
    j += ",\"subnet\":\"" + mask + "\"";
    j += ",\"rssi\":" + String(rssi);
    j += ",\"quality\":" + String(qual);
    j += ",\"hostname\":\"" M1_HOSTNAME "\"";
    j += ",\"mdns\":\"" M1_HOSTNAME ".local\"";
    j += ",\"channel\":" + String(chan);
    j += ",\"webserver\":" + String(gWebServerRunning ? "true" : "false");
    j += ",\"using_custom\":" + String(gUsingCustomWifi ? "true" : "false");
    if (msg && msg[0]) j += ",\"message\":\"" + m1EscJson(msg) + "\"";
    j += "}";
    m1SerialPrintlnSafe(j);
}

static void m1StartStaConnect(const char* ssid, const char* pass, const String& reqId) {
    gManualDisconnect = false;
    gApFallback = false;
    gMdnsStarted = false;
    gWifiStarted = true;
    gWifiConnecting = true;
    gConnectStartMs = millis();
    gConnectReqId = reqId;
    MDNS.end();
    WiFi.disconnect(false, false);
    WiFi.mode(WIFI_STA);
    WiFi.setHostname(M1_HOSTNAME);
    if (pass && pass[0]) {
        WiFi.begin(ssid, pass);
    } else {
        WiFi.begin(ssid);
    }
    Serial.printf("[WIFI] Connecting to '%s' (DHCP, hostname=%s)...\n", ssid, M1_HOSTNAME);
}

void m1WifiInit() {
    WiFi.setHostname(M1_HOSTNAME);
    if (strlen(gM1Cfg.wifiSsid) > 0 && strlen(gM1Cfg.wifiPass) > 0) {
        m1StartStaConnect(gM1Cfg.wifiSsid, gM1Cfg.wifiPass, "");
    } else {
        // Safe local configuration portal when Wi-Fi password has not been set locally yet
        Serial.println("[WIFI] Wi-Fi password not yet configured in NVS.");
        Serial.println("[WIFI] Configure via WebFlash Wi-Fi Manager or Serial: wifi Casa <sua_senha>");
        Serial.printf("[WIFI] Or connect to setup AP '%s' and open http://192.168.4.1/\n", M1_SETUP_AP_SSID);
        WiFi.mode(WIFI_AP_STA);
        WiFi.softAP(M1_SETUP_AP_SSID);
        gApFallback = true;
    }
}

void m1WifiTick() {
    uint32_t now = millis();
    if (now - gLastWifiTickMs < 350UL) return;
    gLastWifiTickMs = now;

    // 1. Check non-blocking async Wi-Fi scan completion
    if (gScanPending) {
        int n = WiFi.scanComplete();
        if (n >= 0) {
            String j = "{\"event\":\"wifi.scan\"";
            if (gScanReqId.length() > 0) j += ",\"request_id\":\"" + m1EscJson(gScanReqId.c_str()) + "\"";
            j += ",\"networks\":[";
            int limit = (n > 20) ? 20 : n;
            for (int i = 0; i < limit; i++) {
                if (i > 0) j += ",";
                int rssi = WiFi.RSSI(i);
                bool sec = (WiFi.encryptionType(i) != WIFI_AUTH_OPEN);
                j += "{\"ssid\":\"" + m1EscJson(WiFi.SSID(i).c_str()) + "\"";
                j += ",\"rssi\":" + String(rssi);
                j += ",\"quality\":" + String(m1RssiToQuality(rssi));
                j += ",\"channel\":" + String(WiFi.channel(i));
                j += ",\"secure\":" + String(sec ? "true" : "false") + "}";
            }
            j += "]}";
            m1SerialPrintlnSafe(j);
            WiFi.scanDelete();
            gScanPending = false;
            gScanReqId = "";
        } else if (n == WIFI_SCAN_FAILED) {
            String j = "{\"event\":\"wifi.scan\",\"error\":\"scan_failed\",\"networks\":[]";
            if (gScanReqId.length() > 0) j += ",\"request_id\":\"" + m1EscJson(gScanReqId.c_str()) + "\"";
            j += "}";
            Serial.println(j);
            gScanPending = false;
            gScanReqId = "";
        }
    }

    if (gApFallback || gManualDisconnect) return;

    wl_status_t st = WiFi.status();
    if (st == WL_CONNECTED) {
        if (!gMdnsStarted || gWifiConnecting) {
            gWifiConnecting = false;
            Serial.printf("[WIFI] Connected to %s\n", WiFi.SSID().c_str());
            Serial.printf("[IP] %s (RSSI %d dBm)\n", WiFi.localIP().toString().c_str(), WiFi.RSSI());
            MDNS.end();
            if (MDNS.begin(M1_HOSTNAME)) {
                MDNS.addService("http", "tcp", 80);
                Serial.printf("[WIFI] mDNS active: http://%s.local/\n", M1_HOSTNAME);
            }
            gMdnsStarted = true;
            m1EmitWifiStatusJson(gConnectReqId, "Conectado com sucesso");
            gConnectReqId = "";
        }
    } else if (gWifiConnecting) {
        if (st == WL_NO_SSID_AVAIL || st == WL_CONNECT_FAILED || (now - gConnectStartMs > 15000UL)) {
            gWifiConnecting = false;
            const char* reason = "Tempo esgotado ao conectar";
            if (st == WL_NO_SSID_AVAIL) reason = "Rede SSID nao encontrada";
            else if (st == WL_CONNECT_FAILED) reason = "Falha de autenticacao (verifique a senha)";
            Serial.printf("[ERROR] Wi-Fi connection failed: %s\n", reason);
            m1EmitWifiStatusJson(gConnectReqId, reason);
            gConnectReqId = "";
            gLastReconnectMs = now;
        }
    } else if (gWifiStarted && (now - gLastReconnectMs >= 8000UL)) {
        gLastReconnectMs = now;
        gMdnsStarted = false;
        Serial.printf("[WARN] Wi-Fi lost. Reconnecting to %s...\n", gM1Cfg.wifiSsid);
        WiFi.reconnect();
    }
}

bool m1WifiIsConnected() { return (WiFi.status() == WL_CONNECTED) || gApFallback; }
String m1WifiGetIp() {
    if (WiFi.status() == WL_CONNECTED) return WiFi.localIP().toString();
    if (gApFallback) return WiFi.softAPIP().toString();
    return "0.0.0.0";
}
int m1WifiGetRssi() { return (WiFi.status() == WL_CONNECTED) ? WiFi.RSSI() : 0; }

// ============================================================================
// 3. WebServerManager ("MARK I — AI Robot Control" + Full Local REST API)
// ============================================================================
static WebServer gServer(80);
static uint32_t  gLastSpeakReqMs = 0;

static const char MARK1_WEB_HTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="pt-BR">
<head>
<meta charset="utf-8"/>
<meta name="viewport" content="width=device-width,initial-scale=1"/>
<title>MARK I — AI Robot Control</title>
<style>
  :root{--bg:#070b14;--card:#111a2e;--el:#0e1526;--brd:#1e2d4a;--txt:#e2e8f0;--mut:#94a3b8;--acc:#38bdf8;--ok:#4ade80;--warn:#fbbf24;--err:#ef4444}
  *{box-sizing:border-box}body{margin:0;background:var(--bg);color:var(--txt);font-family:system-ui,-apple-system,sans-serif;padding:16px}
  .wrap{max-width:1040px;margin:0 auto}.hdr{display:flex;justify-content:space-between;align-items:center;flex-wrap:wrap;gap:10px;margin-bottom:16px}
  h1{margin:0;font-size:1.35rem;color:var(--acc)}.badge{padding:4px 10px;border-radius:99px;font-size:.78rem;font-family:monospace;background:rgba(56,189,248,.12);border:1px solid rgba(56,189,248,.4);color:var(--acc)}
  .grid{display:grid;grid-template-columns:1.2fr 1fr;gap:16px}@media(max-width:860px){.grid{grid-template-columns:1fr}}
  .card{background:var(--card);border:1px solid var(--brd);border-radius:14px;padding:16px;margin-bottom:16px}
  h2{margin:0 0 12px;font-size:1.05rem;color:#fff}.stats{display:grid;grid-template-columns:repeat(2,1fr);gap:8px}
  .st{background:var(--el);border:1px solid var(--brd);border-radius:10px;padding:8px 10px}.st small{display:block;color:var(--mut);font-size:.7rem;text-transform:uppercase}.st b{font-family:monospace;font-size:.88rem}
  textarea,input,select{width:100%;background:#060a12;border:1px solid var(--brd);border-radius:8px;padding:9px;color:#fff;font-family:inherit;font-size:.9rem}
  textarea{min-height:90px;resize:vertical}.row{display:flex;gap:8px;flex-wrap:wrap;margin-top:10px}
  button{padding:9px 14px;border-radius:9px;border:1px solid var(--brd);background:var(--el);color:#fff;font-weight:600;cursor:pointer}
  button:hover{border-color:var(--acc)}.btn-p{background:linear-gradient(135deg,#0284c7,#2563eb);border-color:var(--acc);flex:1}.btn-d{border-color:var(--err);color:#fca5a5}
  .quick{display:grid;grid-template-columns:repeat(auto-fit,minmax(180px,1fr));gap:8px}.quick button{text-align:left;font-size:.82rem;font-weight:500}
  .hist{list-style:none;padding:0;margin:0;display:flex;flex-direction:column;gap:6px}.hist li{display:flex;justify-content:space-between;align-items:center;gap:8px;background:var(--el);padding:7px 10px;border-radius:8px;font-size:.83rem}
  .cfg-grid{display:grid;grid-template-columns:repeat(2,1fr);gap:10px}label{display:block;font-size:.78rem;color:var(--mut);margin-bottom:4px}
  .note{font-size:.8rem;color:var(--warn);margin-top:8px}
</style>
</head>
<body>
<div class="wrap">
  <div class="hdr">
    <h1>&#129302; MARK I — AI Robot Control</h1>
    <span class="badge" id="onlineBadge">ONLINE</span>
  </div>
  <div class="grid">
    <div>
      <div class="card">
        <h2>Comunicação por Voz (pt-BR)</h2>
        <textarea id="msgBox" maxlength="500" placeholder="Digite o que o Mark I deve falar..."></textarea>
        <div style="display:flex;justify-content:space-between;font-size:.78rem;color:var(--mut);margin-top:4px">
          <span id="ttsProgress">Pronto</span>
          <span id="charCount">0 / 500</span>
        </div>
        <div class="cfg-grid" style="margin-top:10px">
          <div><label>Voz TTS</label>
            <select id="voiceSel">
              <option value="pt_BR-faber-medium">Piper pt-BR (Faber)</option>
              <option value="pt_BR-edresson-low">Piper pt-BR (Edresson)</option>
              <option value="pt-BR-FranciscaNeural">Edge/Neural Feminina (Francisca)</option>
              <option value="pt-BR-ThalitaNeural">Edge/Neural Jovem (Thalita)</option>
            </select>
          </div>
          <div><label>Volume: <span id="volLbl">75</span>%</label><input id="volRange" type="range" min="0" max="100" value="75"/></div>
          <div><label>Velocidade: <span id="spdLbl">1.0</span>x</label><input id="spdRange" type="range" min="0.7" max="1.4" step="0.1" value="1.0"/></div>
          <div><label>Teste de Hardware</label><button onclick="testAudio()" style="width:100%">Testar MAX98357A</button></div>
        </div>
        <div class="row">
          <button class="btn-p" onclick="speakNow()">&#128266; FALAR</button>
          <button class="btn-d" onclick="stopNow()">PARAR</button>
          <button onclick="clearMsg()">LIMPAR</button>
        </div>
      </div>

      <div class="card">
        <h2>Mensagens Rápidas</h2>
        <div class="quick">
          <button onclick="quickSpeak(this.textContent)">Olá! Tudo bem?</button>
          <button onclick="quickSpeak(this.textContent)">Oieeee! Que bom que você chegou!</button>
          <button onclick="quickSpeak(this.textContent)">Bom dia!</button>
          <button onclick="quickSpeak(this.textContent)">Boa tarde!</button>
          <button onclick="quickSpeak(this.textContent)">Boa noite!</button>
          <button onclick="quickSpeak(this.textContent)">Estou muito feliz em te ver!</button>
          <button onclick="quickSpeak(this.textContent)">Estou esperando alguém conversar comigo.</button>
        </div>
      </div>

      <div class="card">
        <h2>Histórico da Sessão (últimas 10)</h2>
        <ul class="hist" id="histList"><li style="color:var(--mut)">Nenhuma mensagem enviada nesta sessão.</li></ul>
      </div>
    </div>

    <div>
      <div class="card">
        <h2>Painel de Status em Tempo Real</h2>
        <div class="stats">
          <div class="st"><small>Estado Robô</small><b id="stRobot">--</b></div>
          <div class="st"><small>Wi-Fi / RSSI</small><b id="stWifi">--</b></div>
          <div class="st"><small>Endereço IP</small><b id="stIp">--</b></div>
          <div class="st"><small>Sensor ToF</small><b id="stModel">--</b></div>
          <div class="st"><small>Distância</small><b id="stDist">--</b></div>
          <div class="st"><small>Presença</small><b id="stPres">--</b></div>
          <div class="st"><small>Áudio / TTS</small><b id="stAudio">--</b></div>
          <div class="st"><small>Heap / Uptime</small><b id="stMem">--</b></div>
        </div>
      </div>

      <div class="card">
        <h2>Configurações (Salvas na NVS)</h2>
        <div class="cfg-grid">
          <div style="grid-column:1/-1"><label>Endereço Backend TTS (HTTP WAV)</label><input id="cfgTts" placeholder="http://192.168.0.100:8080/tts"/></div>
          <div><label>Limite Presença (cm)</label><input id="cfgPres" type="number" min="10" max="350" value="60"/></div>
          <div><label>Retorno Sozinho (s)</label><input id="cfgRet" type="number" min="1" max="30" value="2"/></div>
          <div><label>Saudação Automática</label><select id="cfgAg"><option value="1">Ativada</option><option value="0">Desativada</option></select></div>
          <div><label>Animação Boca / Olhos</label><select id="cfgAnim"><option value="1,1">Boca + Olhos</option><option value="1,0">Só Boca</option><option value="0,1">Só Olhos</option><option value="0,0">Estático</option></select></div>
          <div style="grid-column:1/-1"><label>Texto Saudação Automática</label><input id="cfgGreet"/></div>
          <div><label>Wi-Fi SSID</label><input id="cfgSsid" placeholder="Casa"/></div>
          <div><label>Nova Senha Wi-Fi (opcional)</label><input id="cfgPass" type="password" placeholder="Deixe vazio p/ manter"/></div>
        </div>
        <div class="row"><button class="btn-p" onclick="saveCfg()">Salvar Configurações</button></div>
        <div class="note" id="cfgNote"></div>
      </div>
    </div>
  </div>
</div>
<script>
const msgBox=document.getElementById('msgBox');
msgBox.addEventListener('input',()=>document.getElementById('charCount').textContent=`${msgBox.value.length} / 500`);
document.getElementById('volRange').addEventListener('input',e=>{document.getElementById('volLbl').textContent=e.target.value;fetch('/api/volume',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({volume:+e.target.value})});});
document.getElementById('spdRange').addEventListener('input',e=>document.getElementById('spdLbl').textContent=e.target.value);

async function speakNow(t){
  const text=(t??msgBox.value).trim(); if(!text) return;
  document.getElementById('ttsProgress').textContent='Enviando para o Mark I...';
  const r=await fetch('/api/speak',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({text,language:'pt-BR',voice:document.getElementById('voiceSel').value,volume:+document.getElementById('volRange').value})});
  document.getElementById('ttsProgress').textContent=r.ok?'Na fila / Reproduzindo...':'Erro ao enviar';
  setTimeout(pollStatus,400);
}
function quickSpeak(t){msgBox.value=t;document.getElementById('charCount').textContent=`${t.length} / 500`;speakNow(t);}
async function stopNow(){await fetch('/api/stop',{method:'POST'});document.getElementById('ttsProgress').textContent='Interrompido';}
function clearMsg(){msgBox.value='';document.getElementById('charCount').textContent='0 / 500';}
async function testAudio(){await fetch('/api/test-audio',{method:'POST'});document.getElementById('ttsProgress').textContent='Tom de teste enviado ao MAX98357A';}

async function loadCfg(){
  const c=await (await fetch('/api/config')).json();
  document.getElementById('cfgTts').value=c.tts_url||'';
  document.getElementById('cfgPres').value=c.presence_cm||60;
  document.getElementById('cfgRet').value=c.alone_return_sec||2;
  document.getElementById('cfgAg').value=c.auto_greet?'1':'0';
  document.getElementById('cfgGreet').value=c.greet_text||'';
  document.getElementById('cfgSsid').value=c.wifi_ssid||'Casa';
  document.getElementById('volRange').value=c.volume??75; document.getElementById('volLbl').textContent=c.volume??75;
  document.getElementById('spdRange').value=c.speed??1.0; document.getElementById('spdLbl').textContent=c.speed??1.0;
  document.getElementById('voiceSel').value=c.voice||'pt_BR-faber-medium';
  document.getElementById('cfgAnim').value=`${c.anim_mouth?1:0},${c.anim_eyes?1:0}`;
}
async function saveCfg(){
  const [am,ae]=document.getElementById('cfgAnim').value.split(',');
  const payload={tts_url:document.getElementById('cfgTts').value,presence_cm:+document.getElementById('cfgPres').value,alone_return_sec:+document.getElementById('cfgRet').value,auto_greet:document.getElementById('cfgAg').value==='1',greet_text:document.getElementById('cfgGreet').value,voice:document.getElementById('voiceSel').value,volume:+document.getElementById('volRange').value,speed:+document.getElementById('spdRange').value,anim_mouth:am==='1',anim_eyes:ae==='1',wifi_ssid:document.getElementById('cfgSsid').value};
  const pass=document.getElementById('cfgPass').value; if(pass) payload.wifi_pass=pass;
  const r=await fetch('/api/config',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify(payload)});
  document.getElementById('cfgNote').textContent=r.ok?'Configurações salvas na NVS! (Se alterou Wi-Fi, reinicie o ESP32-S3)':'Falha ao salvar.';
}
async function pollStatus(){
  try{
    const s=await (await fetch('/api/status')).json();
    document.getElementById('onlineBadge').textContent='ONLINE';
    document.getElementById('stRobot').textContent=s.state;
    document.getElementById('stWifi').textContent=`${s.wifi_connected?'OK':'AP/OFF'} (${s.rssi} dBm)`;
    document.getElementById('stIp').textContent=s.ip;
    document.getElementById('stModel').textContent=s.sensor_model;
    document.getElementById('stDist').textContent=s.distance_valid?`${s.distance_cm.toFixed(1)} cm`:'--.- cm';
    document.getElementById('stPres').textContent=s.presence?'DETECTADA':'AUSENTE';
    document.getElementById('stAudio').textContent=s.tts_status;
    document.getElementById('stMem').textContent=`${s.free_heap_kb} KB | ${s.uptime_s}s`;
    if(s.history && s.history.length){
      document.getElementById('histList').innerHTML=s.history.slice().reverse().map(m=>`<li><span>${m.replace(/</g,'&lt;')}</span><button onclick="speakNow(${JSON.stringify(m)})">&#9654;</button></li>`).join('');
    }
  }catch{document.getElementById('onlineBadge').textContent='OFFLINE';}
}
loadCfg(); pollStatus(); setInterval(pollStatus,2000);
</script>
</body>
</html>
)rawliteral";

// Minimal safe JSON string/number extractors (zero external JSON dependency)
static bool jsonGetString(const String& body, const char* key, String& out) {
    String pat = String("\"") + key + "\"";
    int k = body.indexOf(pat);
    if (k < 0) return false;
    int col = body.indexOf(':', k + pat.length());
    if (col < 0) return false;
    int q1 = body.indexOf('"', col + 1);
    if (q1 < 0) return false;
    String res;
    for (int i = q1 + 1; i < (int)body.length(); ++i) {
        char c = body[i];
        if (c == '\\' && i + 1 < (int)body.length()) { res += body[++i]; continue; }
        if (c == '"') { out = res; return true; }
        res += c;
    }
    return false;
}

static bool jsonGetNumber(const String& body, const char* key, float& out) {
    String pat = String("\"") + key + "\"";
    int k = body.indexOf(pat);
    if (k < 0) return false;
    int col = body.indexOf(':', k + pat.length());
    if (col < 0) return false;
    int i = col + 1;
    while (i < (int)body.length() && (body[i] == ' ' || body[i] == '\t')) i++;
    out = body.substring(i).toFloat();
    return true;
}

static bool jsonGetBool(const String& body, const char* key, bool& out) {
    String pat = String("\"") + key + "\"";
    int k = body.indexOf(pat);
    if (k < 0) return false;
    int col = body.indexOf(':', k + pat.length());
    if (col < 0) return false;
    String tail = body.substring(col + 1);
    tail.trim();
    if (tail.startsWith("true"))  { out = true;  return true; }
    if (tail.startsWith("false")) { out = false; return true; }
    return false;
}

static String escJson(const char* s) {
    String o;
    for (size_t i = 0; s[i]; ++i) {
        if (s[i] == '"' || s[i] == '\\') { o += '\\'; o += s[i]; }
        else if (s[i] == '\n') o += "\\n";
        else if ((uint8_t)s[i] >= 0x20) o += s[i];
    }
    return o;
}

static bool checkApiAuth() {
    if (strlen(gM1Cfg.apiToken) == 0) return true;
    String tok = gServer.header("X-MarkI-Token");
    if (tok == gM1Cfg.apiToken) return true;
    String auth = gServer.header("Authorization");
    if (auth == String("Bearer ") + gM1Cfg.apiToken) return true;
    gServer.send(401, "application/json", "{\"error\":\"unauthorized\"}");
    return false;
}

void m1WebInit() {
    const char* hdrKeys[] = { "X-MarkI-Token", "Authorization" };
    gServer.collectHeaders(hdrKeys, 2);

    gServer.on("/", HTTP_GET, []() {
        gServer.send_P(200, "text/html; charset=utf-8", MARK1_WEB_HTML);
    });

    gServer.on("/api/status", HTTP_GET, []() {
        String hist = "[";
        size_t hc = m1TtsGetHistoryCount();
        for (size_t i = 0; i < hc; ++i) {
            if (i > 0) hist += ",";
            hist += "\"" + escJson(m1TtsGetHistoryItem(i)) + "\"";
        }
        hist += "]";

        String j = "{";
        j += "\"online\":true,";
        j += "\"state\":\"" + String(m1StateToStr(m1GetRobotState())) + "\",";
        j += "\"wifi_connected\":" + String(WiFi.status() == WL_CONNECTED ? "true" : "false") + ",";
        j += "\"ip\":\"" + m1WifiGetIp() + "\",";
        j += "\"rssi\":" + String(m1WifiGetRssi()) + ",";
        j += "\"sensor_model\":\"" + escJson(gM1Sensor.modelName) + "\",";
        j += "\"distance_valid\":" + String(gM1Sensor.valid ? "true" : "false") + ",";
        j += "\"distance_cm\":" + String(gM1Sensor.distanceCm, 1) + ",";
        j += "\"presence\":" + String(gM1Sensor.presence ? "true" : "false") + ",";
        j += "\"audio_playing\":" + String(m1AudioIsPlaying() ? "true" : "false") + ",";
        j += "\"tts_status\":\"" + escJson(m1TtsGetStatus()) + "\",";
        j += "\"free_heap_kb\":" + String(ESP.getFreeHeap() / 1024UL) + ",";
        j += "\"free_psram_kb\":" + String(ESP.getFreePsram() / 1024UL) + ",";
        j += "\"uptime_s\":" + String(millis() / 1000UL) + ",";
        j += "\"history\":" + hist + "}";
        gServer.send(200, "application/json", j);
    });

    gServer.on("/api/sensor", HTTP_GET, []() {
        String j = "{\"ready\":" + String(gM1Sensor.ready ? "true" : "false") +
                   ",\"model\":\"" + escJson(gM1Sensor.modelName) +
                   "\",\"raw_mm\":" + String(gM1Sensor.rawMm) +
                   ",\"distance_cm\":" + String(gM1Sensor.distanceCm, 1) +
                   ",\"valid\":" + String(gM1Sensor.valid ? "true" : "false") +
                   ",\"presence\":" + String(gM1Sensor.presence ? "true" : "false") + "}";
        gServer.send(200, "application/json", j);
    });

    gServer.on("/api/speak", HTTP_POST, []() {
        if (!checkApiAuth()) return;
        if (millis() - gLastSpeakReqMs < 300) {
            gServer.send(429, "application/json", "{\"error\":\"rate_limited\"}");
            return;
        }
        gLastSpeakReqMs = millis();

        String body = gServer.arg("plain");
        String text, voice;
        float volF = -1;
        if (!jsonGetString(body, "text", text) || text.length() == 0) {
            gServer.send(400, "application/json", "{\"error\":\"missing_text\"}");
            return;
        }
        if (text.length() > M1_MAX_TEXT_LEN) {
            gServer.send(413, "application/json", "{\"error\":\"text_too_long_max_500\"}");
            return;
        }
        jsonGetString(body, "voice", voice);
        int vol = jsonGetNumber(body, "volume", volF) ? (int)volF : -1;
        m1TtsEnqueue(text.c_str(), voice.c_str(), vol);
        gServer.send(200, "application/json", "{\"ok\":true,\"status\":\"queued\"}");
    });

    gServer.on("/api/stop", HTTP_POST, []() {
        if (!checkApiAuth()) return;
        m1TtsStopAll();
        gServer.send(200, "application/json", "{\"ok\":true}");
    });

    gServer.on("/api/volume", HTTP_POST, []() {
        if (!checkApiAuth()) return;
        float v = 75;
        if (!jsonGetNumber(gServer.arg("plain"), "volume", v)) {
            gServer.send(400, "application/json", "{\"error\":\"missing_volume\"}");
            return;
        }
        if (v < 0) v = 0;
        if (v > 100) v = 100;
        m1AudioSetVolume((uint8_t)v);
        m1ConfigSave();
        gServer.send(200, "application/json", "{\"ok\":true,\"volume\":" + String((int)v) + "}");
    });

    gServer.on("/api/config", HTTP_GET, []() {
        // NEVER returns wifi_pass or api_token!
        String j = "{";
        j += "\"wifi_ssid\":\"" + escJson(gM1Cfg.wifiSsid) + "\",";
        j += "\"wifi_pass_set\":" + String(strlen(gM1Cfg.wifiPass) > 0 ? "true" : "false") + ",";
        j += "\"tts_url\":\"" + escJson(gM1Cfg.ttsUrl) + "\",";
        j += "\"voice\":\"" + escJson(gM1Cfg.voice) + "\",";
        j += "\"greet_text\":\"" + escJson(gM1Cfg.greetText) + "\",";
        j += "\"volume\":" + String(gM1Cfg.volume) + ",";
        j += "\"speed\":" + String(gM1Cfg.speed, 2) + ",";
        j += "\"presence_cm\":" + String(gM1Cfg.presenceCm, 1) + ",";
        j += "\"alone_return_sec\":" + String(gM1Cfg.aloneReturnSec) + ",";
        j += "\"auto_greet\":" + String(gM1Cfg.autoGreet ? "true" : "false") + ",";
        j += "\"anim_mouth\":" + String(gM1Cfg.animMouth ? "true" : "false") + ",";
        j += "\"anim_eyes\":" + String(gM1Cfg.animEyes ? "true" : "false") + "}";
        gServer.send(200, "application/json", j);
    });

    gServer.on("/api/config", HTTP_POST, []() {
        if (!checkApiAuth()) return;
        String b = gServer.arg("plain");
        String s; float f; bool fl;
        if (jsonGetString(b, "tts_url", s)) {
            s.trim();
            if (s.length() < sizeof(gM1Cfg.ttsUrl))
                snprintf(gM1Cfg.ttsUrl, sizeof(gM1Cfg.ttsUrl), "%s", s.c_str());
        }
        if (jsonGetString(b, "voice", s) && s.length() < sizeof(gM1Cfg.voice))
            snprintf(gM1Cfg.voice, sizeof(gM1Cfg.voice), "%s", s.c_str());
        if (jsonGetString(b, "greet_text", s) && s.length() < sizeof(gM1Cfg.greetText))
            snprintf(gM1Cfg.greetText, sizeof(gM1Cfg.greetText), "%s", s.c_str());
        if (jsonGetString(b, "wifi_ssid", s) && s.length() > 0 && s.length() < sizeof(gM1Cfg.wifiSsid))
            snprintf(gM1Cfg.wifiSsid, sizeof(gM1Cfg.wifiSsid), "%s", s.c_str());
        if (jsonGetString(b, "wifi_pass", s) && s.length() > 0 && s.length() < sizeof(gM1Cfg.wifiPass))
            snprintf(gM1Cfg.wifiPass, sizeof(gM1Cfg.wifiPass), "%s", s.c_str());
        if (jsonGetNumber(b, "volume", f))           gM1Cfg.volume = (uint8_t)constrain((int)f, 0, 100);
        if (jsonGetNumber(b, "speed", f))            gM1Cfg.speed = constrain(f, 0.7f, 1.4f);
        if (jsonGetNumber(b, "presence_cm", f))      gM1Cfg.presenceCm = constrain(f, 10.0f, 350.0f);
        if (jsonGetNumber(b, "alone_return_sec", f)) gM1Cfg.aloneReturnSec = (uint8_t)constrain((int)f, 1, 30);
        if (jsonGetBool(b, "auto_greet", fl))        gM1Cfg.autoGreet = fl;
        if (jsonGetBool(b, "anim_mouth", fl))        gM1Cfg.animMouth = fl;
        if (jsonGetBool(b, "anim_eyes", fl))         gM1Cfg.animEyes = fl;
        m1ConfigSave();
        gServer.send(200, "application/json", "{\"ok\":true}");
    });

    gServer.on("/api/test-audio", HTTP_POST, []() {
        if (!checkApiAuth()) return;
        bool ok = m1AudioPlayTestChime();
        gServer.send(ok ? 200 : 500, "application/json", ok ? "{\"ok\":true}" : "{\"error\":\"i2s_fail\"}");
    });

    gServer.begin();
    gWebServerRunning = true;
    Serial.println("[WIFI] HTTP server started on port 80");
}

void m1WebHandleClient() { gServer.handleClient(); }

// ============================================================================
// 4. Serial CLI + Structured JSON Protocol & Entry Points
// ============================================================================
static String gM1SerialBuf;

static void m1TriggerWifiScan(const String& reqId) {
    if (gScanPending) {
        Serial.println("{\"event\":\"wifi.scan\",\"error\":\"scan_in_progress\",\"networks\":[]}");
        return;
    }
    if (WiFi.getMode() == WIFI_AP) {
        WiFi.mode(WIFI_AP_STA);
    } else if (WiFi.getMode() == WIFI_OFF) {
        WiFi.mode(WIFI_STA);
    }
    int r = WiFi.scanNetworks(true, false);
    if (r == WIFI_SCAN_RUNNING || r >= 0) {
        gScanPending = true;
        gScanReqId = reqId;
        Serial.println("[WIFI] Async network scan started...");
    } else {
        String j = "{\"event\":\"wifi.scan\",\"error\":\"scan_start_failed\",\"networks\":[]";
        if (reqId.length() > 0) j += ",\"request_id\":\"" + m1EscJson(reqId.c_str()) + "\"";
        j += "}";
        Serial.println(j);
    }
}

static void handleM1JsonCommand(const String& line) {
    String cmd, reqId;
    if (!jsonGetString(line, "cmd", cmd)) return;
    jsonGetString(line, "request_id", reqId);
    cmd.toLowerCase();

    if (cmd == "sys.info") {
        m1EmitSysInfoJson(reqId);
    } else if (cmd == "wifi.status" || cmd == "wifi.info" || cmd == "wifi.ip") {
        m1EmitWifiStatusJson(reqId);
    } else if (cmd == "wifi.scan") {
        m1TriggerWifiScan(reqId);
    } else if (cmd == "wifi.connect") {
        String ssid, pass;
        bool save = true;
        if (!jsonGetString(line, "ssid", ssid) || ssid.length() == 0 || ssid.length() > 32) {
            String j = "{\"event\":\"wifi.error\",\"error\":\"invalid_ssid\"";
            if (reqId.length() > 0) j += ",\"request_id\":\"" + m1EscJson(reqId.c_str()) + "\"";
            j += "}";
            Serial.println(j);
            return;
        }
        jsonGetString(line, "password", pass);
        if (pass.length() > 63) {
            String j = "{\"event\":\"wifi.error\",\"error\":\"password_too_long\"";
            if (reqId.length() > 0) j += ",\"request_id\":\"" + m1EscJson(reqId.c_str()) + "\"";
            j += "}";
            Serial.println(j);
            return;
        }
        jsonGetBool(line, "save", save);
        snprintf(gM1Cfg.wifiSsid, sizeof(gM1Cfg.wifiSsid), "%s", ssid.c_str());
        snprintf(gM1Cfg.wifiPass, sizeof(gM1Cfg.wifiPass), "%s", pass.c_str());
        if (save) {
            gUsingCustomWifi = true;
            m1ConfigSave();
        }
        m1StartStaConnect(gM1Cfg.wifiSsid, gM1Cfg.wifiPass, reqId);
        m1EmitWifiStatusJson(reqId, "Conectando...");
    } else if (cmd == "wifi.disconnect") {
        gManualDisconnect = true;
        gWifiConnecting = false;
        gMdnsStarted = false;
        MDNS.end();
        WiFi.disconnect(false, false);
        Serial.println("[WIFI] Disconnected by user");
        m1EmitWifiStatusJson(reqId, "Desconectado");
    } else if (cmd == "wifi.reconnect") {
        if (strlen(gM1Cfg.wifiSsid) == 0) {
            m1EmitWifiStatusJson(reqId, "SSID nao configurado");
            return;
        }
        m1StartStaConnect(gM1Cfg.wifiSsid, gM1Cfg.wifiPass, reqId);
        m1EmitWifiStatusJson(reqId, "Reconectando...");
    } else if (cmd == "wifi.save") {
        String ssid, pass;
        if (jsonGetString(line, "ssid", ssid) && ssid.length() > 0 && ssid.length() <= 32) {
            snprintf(gM1Cfg.wifiSsid, sizeof(gM1Cfg.wifiSsid), "%s", ssid.c_str());
        }
        if (jsonGetString(line, "password", pass) && pass.length() <= 63) {
            snprintf(gM1Cfg.wifiPass, sizeof(gM1Cfg.wifiPass), "%s", pass.c_str());
        }
        gUsingCustomWifi = true;
        m1ConfigSave();
        Serial.printf("[SUCCESS] Wi-Fi credentials saved in NVS (SSID: %s)\n", gM1Cfg.wifiSsid);
        m1EmitWifiStatusJson(reqId, "Configuracao salva na NVS");
    } else if (cmd == "wifi.reset") {
        m1ConfigResetWifiDefaults();
        Serial.println("[WIFI] Restored default Wi-Fi credentials (SSID: Casa)");
        m1WifiInit();
        m1EmitWifiStatusJson(reqId, "Credenciais padrao restauradas");
    } else {
        String j = "{\"event\":\"error\",\"error\":\"unknown_cmd\"";
        if (reqId.length() > 0) j += ",\"request_id\":\"" + m1EscJson(reqId.c_str()) + "\"";
        j += "}";
        Serial.println(j);
    }
}

static void handleM1Serial(String cmd) {
    cmd.trim();
    if (cmd.length() == 0) return;
    if (cmd.charAt(0) == '{') {
        handleM1JsonCommand(cmd);
        return;
    }

    String low = cmd; low.toLowerCase();

    if (low == "help" || low == "?") {
        Serial.println("Mark I Commands: help | info | sys info | wifi status | wifi scan | wifi connect | wifi disconnect | wifi reconnect | wifi save | wifi reset | wifi ip | wifi info | wifi <ssid> <pass> | tts <url> | speak <text> | test-audio | rot 0|1|2|3 | bgr | invert | reboot");
    } else if (low == "sys info") {
        m1EmitSysInfoJson("");
    } else if (low == "info") {
        Serial.printf("[INFO] State=%s | IP=%s | RSSI=%d | ToF=%s (%.1f cm) | Heap=%lu KB | TTS=%s\n",
                      m1StateToStr(m1GetRobotState()), m1WifiGetIp().c_str(), m1WifiGetRssi(),
                      gM1Sensor.modelName, gM1Sensor.distanceCm,
                      (unsigned long)(ESP.getFreeHeap() / 1024UL), gM1Cfg.ttsUrl);
    } else if (low == "wifi status" || low == "wifi info" || low == "wifi ip") {
        m1EmitWifiStatusJson("");
    } else if (low == "wifi scan") {
        m1TriggerWifiScan("");
    } else if (low == "wifi disconnect") {
        gManualDisconnect = true;
        gWifiConnecting = false;
        gMdnsStarted = false;
        MDNS.end();
        WiFi.disconnect(false, false);
        Serial.println("[WIFI] Disconnected");
        m1EmitWifiStatusJson("", "Desconectado");
    } else if (low == "wifi reconnect") {
        m1StartStaConnect(gM1Cfg.wifiSsid, gM1Cfg.wifiPass, "");
        m1EmitWifiStatusJson("", "Reconectando...");
    } else if (low == "wifi save") {
        m1ConfigSave();
        Serial.println("[SUCCESS] Wi-Fi configuration saved in NVS");
        m1EmitWifiStatusJson("", "Salvo na NVS");
    } else if (low == "wifi reset") {
        m1ConfigResetWifiDefaults();
        Serial.println("[WIFI] Default Wi-Fi restored (SSID: Casa)");
        m1WifiInit();
        m1EmitWifiStatusJson("", "Credenciais padrao restauradas");
    } else if (low.startsWith("wifi ")) {
        String rest = cmd.substring(5);
        int sp = rest.indexOf(' ');
        if (sp > 0) {
            String ssid = rest.substring(0, sp);
            String pass = rest.substring(sp + 1);
            if (ssid.length() <= 32 && pass.length() <= 63) {
                m1ConfigSaveWifi(ssid.c_str(), pass.c_str());
                Serial.printf("[WIFI] Saved SSID '%s' to NVS. Connecting...\n", ssid.c_str());
                m1StartStaConnect(gM1Cfg.wifiSsid, gM1Cfg.wifiPass, "");
                m1EmitWifiStatusJson("", "Conectando...");
            } else {
                Serial.println("[ERROR] SSID (max 32) or password (max 63) out of bounds");
            }
        } else {
            Serial.println("[WARN] Usage: wifi <ssid> <password> | wifi status | wifi scan | wifi reset");
        }
    } else if (low.startsWith("tts ")) {
        String url = cmd.substring(4); url.trim();
        snprintf(gM1Cfg.ttsUrl, sizeof(gM1Cfg.ttsUrl), "%s", url.c_str());
        m1ConfigSave();
        Serial.printf("[AUDIO] TTS Backend URL saved: %s\n", gM1Cfg.ttsUrl);
    } else if (low.startsWith("speak ")) {
        m1TtsEnqueue(cmd.substring(6).c_str());
    } else if (low == "test-audio") {
        m1AudioPlayTestChime();
    } else if (low == "rot 0" || low == "rot 1" || low == "rot 2" || low == "rot 3") {
        m1DisplaySetRotation((uint8_t)(low.charAt(4) - '0'));
    } else if (low == "bgr") {
        m1DisplayToggleBgr();
    } else if (low == "invert") {
        m1DisplayToggleInvert();
    } else if (low == "reboot") {
        ESP.restart();
    }
}

static void serviceDuringPlayback() {
    m1WebHandleClient();
    m1SmileyTick(m1WifiIsConnected(), gM1Sensor.ready);
}

void mark1Setup() {
    Serial.begin(115200);
    uint32_t t0 = millis();
    while (!Serial && (millis() - t0 < 1200)) delay(10);

    Serial.println();
    Serial.println("============================================================");
    Serial.printf("[BOOT] Mark I - Firmware 11 (v%s)\n", FIRMWARE_VERSION);
    Serial.println("============================================================");

    m1ConfigLoad();

    // Stage 1: Display MUST render character BEFORE I2C / Wi-Fi / I2S
    m1DisplayInit();
    m1SmileySetState(MARK1_ALONE);
    m1SmileyTick(false, false);

    // Stage 2: ToF sensor, I2S MAX98357A, Wi-Fi & Web Server
    m1TofInit();
    m1AudioInit();
    m1WifiInit();
    m1WebInit();
}

void mark1Loop() {
    while (Serial.available() > 0) {
        char c = (char)Serial.read();
        if (c == '\r') continue;
        if (c == '\n') {
            handleM1Serial(gM1SerialBuf);
            gM1SerialBuf = "";
        } else if (gM1SerialBuf.length() < 384) {
            gM1SerialBuf += c;
        }
    }

    m1WifiTick();
    m1WebHandleClient();
    m1TofTick();

    // Auto-greeting on arrival (only if idle)
    if (m1TofConsumeAutoGreetTrigger() && !m1AudioIsPlaying()) {
        m1TtsEnqueue(gM1Cfg.greetText);
    }

    // Update idle expression when not processing/speaking
    Mark1State cur = m1GetRobotState();
    if (cur == MARK1_ALONE || cur == MARK1_HAPPY) {
        Mark1State desired = gM1Sensor.presence ? MARK1_HAPPY : MARK1_ALONE;
        if (desired != cur) {
            m1SmileySetState(desired);
        }
    }

    m1TtsTick(serviceDuringPlayback);
    m1SmileyTick(m1WifiIsConnected(), gM1Sensor.ready);
    delay(5);
}

#endif // FIRMWARE_MODE_MARK1_VOICE
