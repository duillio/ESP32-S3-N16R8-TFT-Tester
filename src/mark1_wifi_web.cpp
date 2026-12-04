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

void m1ConfigLoad() {
    // Safe public defaults (password intentionally empty until configured locally)
    snprintf(gM1Cfg.wifiSsid,  sizeof(gM1Cfg.wifiSsid),  "Casa");
    gM1Cfg.wifiPass[0] = '\0';
    snprintf(gM1Cfg.ttsUrl,    sizeof(gM1Cfg.ttsUrl),    "http://192.168.0.100:8080/tts");
    snprintf(gM1Cfg.voice,     sizeof(gM1Cfg.voice),     "pt_BR-faber-medium");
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
        s = p.getString("ssid", gM1Cfg.wifiSsid);   snprintf(gM1Cfg.wifiSsid,  sizeof(gM1Cfg.wifiSsid),  "%s", s.c_str());
        s = p.getString("pass", "");                snprintf(gM1Cfg.wifiPass,  sizeof(gM1Cfg.wifiPass),  "%s", s.c_str());
        s = p.getString("tts",  gM1Cfg.ttsUrl);     snprintf(gM1Cfg.ttsUrl,    sizeof(gM1Cfg.ttsUrl),    "%s", s.c_str());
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
    m1ConfigSave();
}

// ============================================================================
// 2. WiFiManager (STA DHCP + mDNS mark-i.local + Fallback Setup AP)
// ============================================================================
static bool     gWifiStarted    = false;
static bool     gMdnsStarted    = false;
static bool     gApFallback     = false;
static uint32_t gLastWifiCheck  = 0;

void m1WifiInit() {
    WiFi.setHostname(M1_HOSTNAME);
    if (strlen(gM1Cfg.wifiSsid) > 0 && strlen(gM1Cfg.wifiPass) > 0) {
        Serial.printf("[WIFI] Connecting to '%s' (DHCP, hostname=%s)...\n", gM1Cfg.wifiSsid, M1_HOSTNAME);
        WiFi.mode(WIFI_STA);
        WiFi.begin(gM1Cfg.wifiSsid, gM1Cfg.wifiPass);
        gWifiStarted = true;
        gApFallback  = false;
    } else {
        // Safe local configuration portal when Wi-Fi password has not been set locally yet
        Serial.println("[WIFI] Wi-Fi password not yet configured in NVS.");
        Serial.println("[WIFI] Configure via Serial: wifi Casa <sua_senha>");
        Serial.printf("[WIFI] Or connect to setup AP '%s' and open http://192.168.4.1/\n", M1_SETUP_AP_SSID);
        WiFi.mode(WIFI_AP);
        WiFi.softAP(M1_SETUP_AP_SSID);
        gApFallback = true;
    }
}

void m1WifiTick() {
    uint32_t now = millis();
    if (now - gLastWifiCheck < 2500UL) return;
    gLastWifiCheck = now;

    if (gApFallback) return;

    if (WiFi.status() == WL_CONNECTED) {
        if (!gMdnsStarted) {
            Serial.printf("[WIFI] Connected to %s\n", gM1Cfg.wifiSsid);
            Serial.printf("[WIFI] IP: %s (RSSI %d dBm)\n", WiFi.localIP().toString().c_str(), WiFi.RSSI());
            if (MDNS.begin(M1_HOSTNAME)) {
                MDNS.addService("http", "tcp", 80);
                Serial.printf("[WIFI] mDNS active: http://%s.local/\n", M1_HOSTNAME);
            }
            gMdnsStarted = true;
        }
    } else if (gWifiStarted) {
        gMdnsStarted = false;
        Serial.printf("[WIFI] Reconnecting to %s...\n", gM1Cfg.wifiSsid);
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
        if (jsonGetString(b, "tts_url", s) && s.length() < sizeof(gM1Cfg.ttsUrl))
            snprintf(gM1Cfg.ttsUrl, sizeof(gM1Cfg.ttsUrl), "%s", s.c_str());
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
    Serial.println("[WEB] HTTP server started on port 80");
}

void m1WebHandleClient() { gServer.handleClient(); }

// ============================================================================
// 4. Serial CLI & Entry Points (mark1Setup / mark1Loop)
// ============================================================================
static String gM1SerialBuf;

static void handleM1Serial(String cmd) {
    cmd.trim();
    if (cmd.length() == 0) return;
    String low = cmd; low.toLowerCase();

    if (low == "help" || low == "?") {
        Serial.println("Mark I Commands: help | info | wifi <ssid> <pass> | tts <url> | speak <text> | test-audio | rot 0|1|2|3 | bgr | invert | reboot");
    } else if (low == "info") {
        Serial.printf("[INFO] State=%s | IP=%s | RSSI=%d | ToF=%s (%.1f cm) | Heap=%lu KB | TTS=%s\n",
                      m1StateToStr(m1GetRobotState()), m1WifiGetIp().c_str(), m1WifiGetRssi(),
                      gM1Sensor.modelName, gM1Sensor.distanceCm,
                      (unsigned long)(ESP.getFreeHeap() / 1024UL), gM1Cfg.ttsUrl);
    } else if (low.startsWith("wifi ")) {
        String rest = cmd.substring(5);
        int sp = rest.indexOf(' ');
        if (sp > 0) {
            String ssid = rest.substring(0, sp);
            String pass = rest.substring(sp + 1);
            m1ConfigSaveWifi(ssid.c_str(), pass.c_str());
            Serial.printf("[WIFI] Saved SSID '%s' to NVS. Rebooting...\n", ssid.c_str());
            delay(300);
            ESP.restart();
        } else {
            Serial.println("[ERR] Usage: wifi <ssid> <password>");
        }
    } else if (low.startsWith("tts ")) {
        String url = cmd.substring(4); url.trim();
        snprintf(gM1Cfg.ttsUrl, sizeof(gM1Cfg.ttsUrl), "%s", url.c_str());
        m1ConfigSave();
        Serial.printf("[TTS] Backend URL saved: %s\n", gM1Cfg.ttsUrl);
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
        } else if (gM1SerialBuf.length() < 160) {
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
