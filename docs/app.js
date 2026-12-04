(() => {
  const PROFILE_DETAILS = {
    standard: {
      title: "1. ILI9341 Standard (10 MHz)",
      category: "PERFIL TFT-ONLY (PINAGEM ORIGINAL)",
      desc: "Suíte completa de 9 testes automáticos para validar o display 2.4\" TFT SPI sem alterar os jumpers originais.",
      pins: "CS=10 • DC=9 • RST=14 • MOSI=11 • SCK=12 • MISO=13 (opc.)",
      reqs: "ESP32-S3 N16R8 + Display 2.4\" TFT SPI 240×320 (apenas 8 jumpers básicos).",
      install: "Selecione a porta COM, instale e pressione EN/RST.",
      warning: "Não inicializa a câmera FPC (os GPIOs 9–13 são usados pelo display neste perfil)."
    },
    "safe-mode": {
      title: "2. ILI9341 Safe Mode (1 MHz)",
      category: "PERFIL TFT-ONLY • RECUPERAÇÃO",
      desc: "Clock SPI reduzido para 1 MHz com reset estendido para diagnosticar tela branca ou ruído em protoboard.",
      pins: "CS=10 • DC=9 • RST=14 • MOSI=11 • SCK=12 • MISO=13 (opc.)",
      reqs: "ESP32-S3 N16R8 + Display 2.4\" TFT SPI.",
      install: "Ideal se a tela ficar branca ou com chuvisco a 10 MHz.",
      warning: "Modo somente TFT — não inicializa a câmera FPC."
    },
    inverted: {
      title: "3. ILI9341 Inverted Colors",
      category: "PERFIL TFT-ONLY • CORES INVERTIDAS",
      desc: "Mesma suíte do perfil Standard com inversão de cores ativada por padrão.",
      pins: "CS=10 • DC=9 • RST=14 • MOSI=11 • SCK=12 • MISO=13 (opc.)",
      reqs: "ESP32-S3 N16R8 + Display 2.4\" TFT SPI com painel invertido.",
      install: "Use se o branco aparecer preto no perfil Standard.",
      warning: "Modo somente TFT — não inicializa a câmera FPC."
    },
    st7789: {
      title: "4. ST7789 Experimental",
      category: "PERFIL TFT-ONLY • DRIVER ALTERNATIVO",
      desc: "Driver alternativo ST7789 (240×320) mantendo exatamente a mesma pinagem original.",
      pins: "CS=10 • DC=9 • RST=14 • MOSI=11 • SCK=12 • MISO=13 (opc.)",
      reqs: "ESP32-S3 N16R8 + Display 2.4\" TFT SPI com chip ST7789.",
      install: "Teste se o controlador não responder ao driver ILI9341.",
      warning: "Modo somente TFT — não inicializa a câmera FPC."
    },
    "full-diagnostic": {
      title: "5. Full Diagnostic (TFT + Touch + microSD)",
      category: "PERFIL TFT-ONLY • COMPLETO",
      desc: "Testa display ILI9341 + sondagem automática opcional de touchscreen XPT2046 e leitor microSD.",
      pins: "TFT: 9–14 • Touch: T_CS=16, T_IRQ=17 • SD: SD_CS=18",
      reqs: "ESP32-S3 N16R8 + Display 2.4\" + Touch/microSD opcionais.",
      install: "Use comandos 'touch' e 'sd' no Monitor Serial.",
      warning: "Os pinos 16–18 também são compartilhados com a câmera FPC; não usar simultaneamente com OV5640."
    },
    "ov5640-diagnostic": {
      title: "6. OV5640 Camera Diagnostic (FPC Only)",
      category: "NOVO • DIAGNÓSTICO DE CÂMERA",
      desc: "Detecta a câmera OV5640 via SCCB (GPIO4/5), confirma o PID 0x5640, captura frames QVGA na PSRAM e valida integridade no Monitor Serial.",
      pins: "FPC Interno: XCLK=15, PCLK=13, VSYNC=6, HREF=7, SDA=4, SCL=5, D0–D7=11,9,8,10,12,18,17,16 (TFT NÃO inicializado).",
      reqs: "ESP32-S3-CAM N16R8 (8 MB OPI PSRAM) + Câmera OV5640 no cabo flat FPC.",
      install: "Instale, pressione EN/RST e abra o Monitor Serial (115200 bps) para ver o PID e os frames capturados.",
      warning: "CONFLITO DE GPIO: desconecte quaisquer jumpers do display TFT ligados nos pinos GPIO9–13 antes de rodar este teste!"
    },
    "ov5640-tft-live": {
      title: "7. OV5640 TFT Live View (Câmera Digital ao Vivo)",
      category: "NOVO • CÂMERA + TFT SEM CONFLITOS",
      desc: "Captura imagens reais da OV5640 (320×240 RGB565 na PSRAM) e exibe em tempo real no display TFT 2.4\" a 40 MHz SPI, com tela de boot, HUD LIVE/FPS ocultável e controles via Serial.",
      pins: "FPC Interno (câmera) + TFT livre de conflitos: CS=GPIO21 • DC=GPIO47 • RST=GPIO14 (mantido!) • MOSI=GPIO41 • SCK=GPIO42 • MISO=desconectado ou GPIO1.",
      reqs: "ESP32-S3-CAM N16R8 + OV5640 no FPC + Display TFT 2.4\" ILI9341 nos 4 pinos realocados.",
      install: "Mova apenas os 4 jumpers (CS→21, DC→47, MOSI→41, SCK→42), instale e reinicie. Inicia automaticamente sem Wi-Fi!",
      warning: "OBRIGATÓRIO: mova CS, DC, MOSI e SCK para GPIO21/47/41/42 e desconecte MISO do GPIO13 para evitar conflito com o barramento DVP da câmera."
    },
    "ov5640-wifi": {
      title: "8. OV5640 Wi-Fi Camera (MJPEG + Fotos)",
      category: "SERVIDOR WEB LOCAL",
      desc: "Cria a rede Wi-Fi 'ESP32-S3-OV5640-CAM' (senha 12345678) com servidor web em http://192.168.4.1/ para streaming MJPEG ao vivo, captura de fotos .JPG e ajustes de resolução/qualidade.",
      pins: "FPC Interno da câmera (Display TFT NÃO é necessário).",
      reqs: "ESP32-S3-CAM N16R8 (8 MB PSRAM) + OV5640 no cabo flat FPC.",
      install: "Instale, conecte seu PC/celular no Wi-Fi 'ESP32-S3-OV5640-CAM' e abra http://192.168.4.1/ (ou use 'wifi SSID SENHA' no Serial).",
      warning: "CONFLITO DE GPIO: desconecte os jumpers do TFT nos pinos GPIO9–13 para garantir sinal limpo na OV5640."
    },
    "ili9341-tof": {
      title: "9. ILI9341 Standard + Sensor VL53L0X/VL53L1X",
      category: "INSTRUMENTO ToF COM AUTODETECÇÃO",
      desc: "Firmware com dashboard de distância em tempo real (240×320 retrato), velocímetro semicircular animado, detecção de presença com histerese (60/65 cm) e identificação automática via registradores ST (VL53L0X 0xEE / VL53L1X 0xEACC).",
      pins: "TFT original (CS=10, DC=9, RST=14, MOSI=11, SCK=12, MISO=13) + ToF I²C: VIN=3V3, GND=GND, SDA=GPIO1, SCL=GPIO2 (0x29, 100 kHz). Manter GPIO1/XSHUT do módulo ToF desconectados.",
      reqs: "ESP32-S3 N16R8 + Display TFT ILI9341 + Sensor ToF ST VL53L0X (até 200 cm) ou VL53L1X (até 400 cm) em 3,3 V.",
      install: "Conecte o sensor ToF em 3V3, GND, SDA=GPIO1 e SCL=GPIO2 (sem alterar os jumpers do TFT), instale e reinicie.",
      warning: "Sem conflito com a pinagem original do TFT! Caso o sensor esteja desconectado, o firmware exibe erro e tenta reconectar automaticamente a cada 3 segundos sem travar."
    },
    "ili9341-tof-smiley": {
      title: "10. ILI9341 Standard + Sensor VL53L0X/VL53L1X + Smiley",
      category: "PERSONAGEM ROBÔ INTERATIVO",
      desc: "Rosto de robô amarelo fofo e animado sobre fundo preto: exibe 'Estou sozinho' (piscando suavemente) quando não há ninguém por perto e muda para um sorriso alegre com mãozinha acenando e 'OIeeee' quando alguém se aproxima (<= 60 cm).",
      pins: "TFT original (CS=10, DC=9, RST=14, MOSI=11, SCK=12, MISO=13) + ToF I²C: VIN=3V3, GND=GND, SDA=GPIO1, SCL=GPIO2 (0x29, 100 kHz).",
      reqs: "ESP32-S3 N16R8 + Display TFT ILI9341 + Sensor VL53L0X ou VL53L1X (detecção automática).",
      install: "Mantenha a pinagem do TFT e do sensor ToF, selecione a opção 10, clique em Instalar e depois em Restart.",
      warning: "Usa filtro de mediana + histerese (60/65 cm) para evitar alternância rápida; inicia o personagem imediatamente antes do I²C (sem tela branca)."
    },
    "ili9341-mark1-voice": {
      title: "11. ILI9341 Standard + Sensor VL53L0X/VL53L1X + Smiley + Voz",
      category: "NOVO • PROJETO MARK I (WI-FI + TTS + MAX98357A)",
      desc: "Evolução completa do Smiley: adiciona voz em português brasileiro via MAX98357A (I²S), conectividade Wi-Fi (SSID padrão 'Casa', mDNS http://mark-i.local), interface web embarcada 'MARK I — AI Robot Control', API REST local e animação de boca sincronizada com o áudio.",
      pins: "TFT original (GPIO9–14) + ToF I²C (SDA=GPIO1, SCL=GPIO2, 3V3) + MAX98357A I²S (BCLK=GPIO4, LRC=GPIO5, DIN=GPIO6, VIN=5V separado, GND comum, GAIN/SD=N/C).",
      reqs: "ESP32-S3 N16R8 + ILI9341 + VL53L0X/VL53L1X + MAX98357A + Alto-falante 4Ω/8Ω + Backend TTS local (pasta tts-backend/).",
      install: "Instale, reinicie e configure a senha do Wi-Fi via Serial ('wifi Casa SUA_SENHA') ou AP 'Mark-I-Setup'. Depois acesse http://mark-i.local.",
      warning: "SEGURANÇA: Nenhuma senha Wi-Fi é gravada no código. Alimente o MAX98357A em barramento 5V separado do 3V3 do display/ToF e nunca ligue SPK-/SPK+ ao GND."
    }
  };

  let versionMeta = null;
  let currentProfile = "standard";

  const installBtn = document.getElementById("installBtn");
  const downloadMergedBtn = document.getElementById("downloadMergedBtn");
  const viewManifestBtn = document.getElementById("viewManifestBtn");
  const checksumBox = document.getElementById("checksumBox");
  const versionBadge = document.getElementById("versionBadge");

  const detailCategory = document.getElementById("detailCategory");
  const detailTitle = document.getElementById("detailTitle");
  const detailDesc = document.getElementById("detailDesc");
  const detailMeta = document.getElementById("detailMeta");
  const detailWarning = document.getElementById("detailWarning");

  function updateProfileUI(profileId) {
    currentProfile = profileId;
    document.querySelectorAll(".profile-option").forEach((el) => {
      el.classList.toggle("active", el.dataset.profile === profileId);
    });

    const cacheBust = versionMeta && versionMeta.generated_at_utc
      ? `?v=${encodeURIComponent(versionMeta.generated_at_utc)}`
      : "";
    const manifestPath = `firmware/${profileId}/manifest.json${cacheBust}`;
    const mergedPath = `firmware/${profileId}/firmware-merged.bin${cacheBust}`;

    if (installBtn) installBtn.setAttribute("manifest", manifestPath);
    if (downloadMergedBtn) downloadMergedBtn.setAttribute("href", mergedPath);
    if (viewManifestBtn) viewManifestBtn.setAttribute("href", manifestPath);

    const info = PROFILE_DETAILS[profileId];
    if (info) {
      detailCategory.textContent = info.category;
      detailTitle.textContent = info.title;
      detailDesc.textContent = info.desc;
      detailMeta.innerHTML =
        `<div><strong>Pinagem:</strong> <code>${info.pins}</code></div>` +
        `<div><strong>Requisitos:</strong> ${info.reqs}</div>` +
        `<div><strong>Instalação:</strong> ${info.install}</div>`;
      detailWarning.innerHTML = `<strong>Aviso de Hardware:</strong> ${info.warning}`;
    }

    if (versionMeta && versionMeta.profiles && versionMeta.profiles[profileId]) {
      const p = versionMeta.profiles[profileId];
      const sizeKb = (p.merged_size_bytes / 1024).toFixed(1);
      checksumBox.textContent =
        `Perfil: ${p.name} | Versão: v${versionMeta.version} | Merged: ${sizeKb} KB | SHA-256: ${p.merged_sha256}`;
    } else {
      checksumBox.textContent = `Manifest ativo: ${manifestPath}`;
    }
  }

  document.querySelectorAll('input[name="profile"]').forEach((radio) => {
    radio.addEventListener("change", (e) => updateProfileUI(e.target.value));
  });

  async function loadVersionMetadata() {
    try {
      const res = await fetch("firmware/version.json", { cache: "no-store" });
      if (!res.ok) throw new Error("version.json unavailable");
      versionMeta = await res.json();
      if (versionMeta.version && versionBadge) {
        versionBadge.textContent = `v${versionMeta.version}`;
      }
      updateProfileUI(currentProfile);
    } catch {
      updateProfileUI(currentProfile);
    }
  }

  // ---- Interactive 320x240 TFT Screen Preview ----
  const canvas = document.getElementById("tftPreviewCanvas");
  const ctx = canvas ? canvas.getContext("2d") : null;
  const caption = document.getElementById("previewCaption");

  function drawPreview(screen) {
    if (!ctx) return;
    ctx.clearRect(0, 0, 320, 240);

    if (screen === "camera") {
      // Simulated viewfinder scene
      const grad = ctx.createLinearGradient(0, 18, 0, 240);
      grad.addColorStop(0, "#1e3a5f");
      grad.addColorStop(0.55, "#334155");
      grad.addColorStop(1, "#0f172a");
      ctx.fillStyle = grad;
      ctx.fillRect(0, 0, 320, 240);

      // Stylized camera subject silhouette
      ctx.fillStyle = "#475569";
      ctx.beginPath(); ctx.arc(160, 130, 56, 0, Math.PI * 2); ctx.fill();
      ctx.fillStyle = "#1e293b";
      ctx.beginPath(); ctx.arc(160, 130, 36, 0, Math.PI * 2); ctx.fill();
      ctx.fillStyle = "#38bdf8";
      ctx.beginPath(); ctx.arc(148, 118, 8, 0, Math.PI * 2); ctx.fill();

      // Top LIVE HUD strip
      ctx.fillStyle = "#000000";
      ctx.fillRect(0, 0, 320, 18);
      ctx.fillStyle = "#ef4444";
      ctx.beginPath(); ctx.arc(9, 9, 4, 0, Math.PI * 2); ctx.fill();
      ctx.fillStyle = "#ffffff";
      ctx.font = "bold 9px monospace";
      ctx.fillText("LIVE", 18, 12);
      ctx.fillStyle = "#38bdf8";
      ctx.fillText("OV5640 (5MP)", 54, 12);
      ctx.fillStyle = "#22c55e";
      ctx.fillText("320x240 15.2 FPS", 182, 12);
      ctx.fillStyle = "#22c55e";
      ctx.fillRect(306, 5, 8, 8);

      // Optional center crosshair
      ctx.strokeStyle = "#38bdf8";
      ctx.beginPath(); ctx.moveTo(146, 120); ctx.lineTo(174, 120); ctx.stroke();
      ctx.beginPath(); ctx.moveTo(160, 106); ctx.lineTo(160, 134); ctx.stroke();
      ctx.strokeStyle = "#facc15";
      ctx.beginPath(); ctx.arc(160, 120, 10, 0, Math.PI * 2); ctx.stroke();

      caption.textContent = "Perfil 7: Visualização ao vivo da câmera OV5640 em tela cheia com HUD discreto (ocultável via 'hud')";
    } else if (screen === "dashboard") {
      ctx.fillStyle = "#080c14";
      ctx.fillRect(0, 0, 320, 240);
      ctx.fillStyle = "#111b2e";
      ctx.fillRect(0, 0, 320, 28);
      ctx.fillStyle = "#38bdf8";
      ctx.fillRect(0, 27, 320, 1);
      ctx.font = "bold 10px monospace";
      ctx.fillText("ESP32-S3 TFT DIAGNOSTIC v2.0.0", 12, 17);
      ctx.fillStyle = "#22d3ee";
      ctx.fillText("ILI9341", 262, 17);

      const cards = [
        ["MCU MODEL", "ESP32-S3", "#38bdf8"],
        ["CPU CLOCK", "240 MHz Dual", "#22d3ee"],
        ["FLASH", "16 MB QIO", "#22c55e"],
        ["PSRAM", "8 MB OPI", "#22c55e"],
        ["FREE HEAP", "290 KB free", "#facc15"],
        ["SPI BUS", "10.0 MHz", "#e879f9"],
        ["UPTIME", "00:02:14", "#38bdf8"],
        ["PERF / FILL", "42.5 FPS/38ms", "#f97316"]
      ];
      cards.forEach(([k, v, col], idx) => {
        const colIdx = idx % 2;
        const rowIdx = Math.floor(idx / 2);
        const x = colIdx === 0 ? 8 : 164;
        const y = 34 + rowIdx * 39;
        ctx.fillStyle = "#111b2e";
        ctx.fillRect(x, y, 148, 34);
        ctx.strokeStyle = "#293954";
        ctx.strokeRect(x, y, 148, 34);
        ctx.fillStyle = col;
        ctx.fillRect(x + 2, y + 6, 3, 22);
        ctx.fillStyle = "#94a3b8";
        ctx.font = "9px monospace";
        ctx.fillText(k, x + 10, y + 13);
        ctx.fillStyle = "#ffffff";
        ctx.font = "bold 10px monospace";
        ctx.fillText(v, x + 10, y + 27);
      });
      caption.textContent = "Teste 09: Dashboard tecnológico com telemetria real em tempo de execução";
    } else if (screen === "bars") {
      const bars = ["#ffffff", "#facc15", "#22d3ee", "#22c55e", "#e879f9", "#ef4444", "#2563eb", "#000000"];
      const labels = ["W", "Y", "C", "G", "M", "R", "B", "K"];
      bars.forEach((c, i) => {
        ctx.fillStyle = c;
        ctx.fillRect(i * 40, 0, 40, 162);
        ctx.fillStyle = i < 4 ? "#000" : "#fff";
        ctx.font = "bold 14px monospace";
        ctx.fillText(labels[i], i * 40 + 15, 24);
      });
      ctx.fillStyle = "#ef4444"; ctx.fillRect(0, 162, 106, 30);
      ctx.fillStyle = "#22c55e"; ctx.fillRect(106, 162, 107, 30);
      ctx.fillStyle = "#2563eb"; ctx.fillRect(213, 162, 107, 30);
      for (let i = 0; i < 16; i++) {
        const v = Math.round((i * 255) / 15);
        ctx.fillStyle = `rgb(${v},${v},${v})`;
        ctx.fillRect(i * 20, 192, 20, 48);
      }
      caption.textContent = "Teste 03: Barras de cores SMPTE para validar RGB/BGR e inversão de cores";
    } else if (screen === "solid") {
      ctx.fillStyle = "#dc2626";
      ctx.fillRect(0, 0, 320, 240);
      ctx.fillStyle = "#ffffff";
      ctx.font = "bold 22px monospace";
      ctx.textAlign = "center";
      ctx.fillText("VERMELHO / RED", 160, 118);
      ctx.font = "11px monospace";
      ctx.fillText("Fill: 38 ms | 10.0 MHz", 160, 144);
      ctx.textAlign = "left";
      caption.textContent = "Teste 02: Sequência de 8 cores sólidas (2 segundos cada) com texto contrastante";
    } else if (screen === "shapes") {
      ctx.fillStyle = "#080c14";
      ctx.fillRect(0, 0, 320, 240);
      ctx.strokeStyle = "#1e293b";
      for (let x = 0; x < 320; x += 20) { ctx.beginPath(); ctx.moveTo(x, 0); ctx.lineTo(x, 240); ctx.stroke(); }
      for (let y = 0; y < 240; y += 20) { ctx.beginPath(); ctx.moveTo(0, y); ctx.lineTo(320, y); ctx.stroke(); }
      ctx.strokeStyle = "#22d3ee"; ctx.strokeRect(14, 30, 68, 48);
      ctx.fillStyle = "#2563eb"; ctx.fillRect(24, 40, 48, 28);
      ctx.strokeStyle = "#22c55e"; ctx.beginPath(); ctx.arc(170, 54, 24, 0, Math.PI * 2); ctx.stroke();
      ctx.fillStyle = "#22c55e"; ctx.beginPath(); ctx.arc(170, 54, 14, 0, Math.PI * 2); ctx.fill();
      ctx.fillStyle = "#ef4444"; ctx.beginPath(); ctx.moveTo(260, 30); ctx.lineTo(232, 78); ctx.lineTo(288, 78); ctx.closePath(); ctx.fill();
      for (let i = 0; i < 296; i++) {
        const v = Math.round((i * 255) / 295);
        ctx.fillStyle = `rgb(${v},0,0)`; ctx.fillRect(12 + i, 166, 1, 16);
        ctx.fillStyle = `rgb(0,${v},0)`; ctx.fillRect(12 + i, 186, 1, 16);
        ctx.fillStyle = `rgb(0,0,${v})`; ctx.fillRect(12 + i, 206, 1, 16);
      }
      caption.textContent = "Teste 05: Formas geométricas, grade de pixels e gradientes RGB";
    }
  }

  document.querySelectorAll(".tab-btn").forEach((btn) => {
    btn.addEventListener("click", () => {
      document.querySelectorAll(".tab-btn").forEach((b) => b.classList.remove("active"));
      btn.classList.add("active");
      drawPreview(btn.dataset.screen);
    });
  });

  // ---- Integrated Web Serial Monitor (ESP32 Control Center) & Wi-Fi Manager ----
  const MAX_LOG_ENTRIES = 1200;
  let serialPort = null;
  let serialReader = null;
  let serialWriter = null;
  let readableClosed = null;
  let writableClosed = null;
  let readingLoopActive = false;
  let serialLineBuffer = "";
  let logsPaused = false;
  let logEntries = [];
  let logCounters = { total: 0, info: 0, warn: 0, err: 0 };

  let reqCounter = 1;
  const pendingRequests = new Map();
  let wifiCapable = false;
  let currentEspIp = "";
  let currentEspMdns = "";

  // Serial UI Elements
  const controlCenterEl = document.getElementById("control-center");
  const connectBtn = document.getElementById("serialConnectBtn");
  const disconnectBtn = document.getElementById("serialDisconnectBtn");
  const clearBtn = document.getElementById("serialClearBtn");
  const copyLogsBtn = document.getElementById("copyLogsBtn");
  const downloadLogsBtn = document.getElementById("downloadLogsBtn");
  const pauseLogsBtn = document.getElementById("pauseLogsBtn");
  const expandSerialBtn = document.getElementById("expandSerialBtn");
  const autoScrollToggle = document.getElementById("autoScrollToggle");
  const timestampToggle = document.getElementById("timestampToggle");
  const logCategoryFilter = document.getElementById("logCategoryFilter");
  const logCountBadge = document.getElementById("logCountBadge");
  const infoCountBadge = document.getElementById("infoCountBadge");
  const warnCountBadge = document.getElementById("warnCountBadge");
  const errCountBadge = document.getElementById("errCountBadge");
  const statusBadge = document.getElementById("serialStatusBadge");
  const outputEl = document.getElementById("serialOutput");
  const inputEl = document.getElementById("serialInput");
  const sendBtn = document.getElementById("serialSendBtn");
  const postFlashReconnectBox = document.getElementById("postFlashReconnectBox");
  const postFlashReconnectBtn = document.getElementById("postFlashReconnectBtn");

  // Wi-Fi Manager UI Elements
  const wifiStatusPill = document.getElementById("wifiStatusPill");
  const wifiStatusLabel = document.getElementById("wifiStatusLabel");
  const wifiFirmwareTag = document.getElementById("wifiFirmwareTag");
  const wifiRefreshBtn = document.getElementById("wifiRefreshBtn");
  const wifiCompatNotice = document.getElementById("wifiCompatNotice");
  const wfState = document.getElementById("wfState");
  const wfSsid = document.getElementById("wfSsid");
  const wfIp = document.getElementById("wfIp");
  const wfMac = document.getElementById("wfMac");
  const wfGateway = document.getElementById("wfGateway");
  const wfSubnet = document.getElementById("wfSubnet");
  const wfRssi = document.getElementById("wfRssi");
  const wfSignalBars = document.getElementById("wfSignalBars");
  const wfChannel = document.getElementById("wfChannel");
  const wfHostname = document.getElementById("wfHostname");
  const wfMdns = document.getElementById("wfMdns");
  const wfWebserver = document.getElementById("wfWebserver");
  const wfSource = document.getElementById("wfSource");
  const openEspIpBtn = document.getElementById("openEspIpBtn");
  const openEspMdnsBtn = document.getElementById("openEspMdnsBtn");
  const copyEspIpBtn = document.getElementById("copyEspIpBtn");
  const wifiSsidInput = document.getElementById("wifiSsidInput");
  const wifiPassInput = document.getElementById("wifiPassInput");
  const togglePassBtn = document.getElementById("togglePassBtn");
  const wifiScanBtn = document.getElementById("wifiScanBtn");
  const wifiScanList = document.getElementById("wifiScanList");
  const wifiConnectBtn = document.getElementById("wifiConnectBtn");
  const wifiDisconnectBtn = document.getElementById("wifiDisconnectBtn");
  const wifiReconnectBtn = document.getElementById("wifiReconnectBtn");
  const wifiSaveBtn = document.getElementById("wifiSaveBtn");
  const wifiResetBtn = document.getElementById("wifiResetBtn");
  const wifiFeedbackBox = document.getElementById("wifiFeedbackBox");

  function classifyLogCategory(line) {
    const u = line.toUpperCase();
    if (u.includes("[ERROR]") || u.includes("[ERR]") || u.includes("ERROR:") || u.includes("FALHA")) return "ERROR";
    if (u.includes("[WARN]") || u.includes("WARNING")) return "WARN";
    if (u.includes("[SUCCESS]") || u.includes("[OK]") || u.includes("CONECTADO COM SUCESSO")) return "SUCCESS";
    if (u.includes("[BOOT]") || u.includes("ESP-ROM:") || u.includes("RST:")) return "BOOT";
    if (u.includes("[IP]") || /\bIP:\s*\d+\.\d+\.\d+\.\d+/i.test(line)) return "IP";
    if (u.includes("[WIFI]") || u.includes("MDNS")) return "WIFI";
    if (u.includes("[TFT]") || u.includes("ILI9341") || u.includes("ST7789")) return "TFT";
    if (u.includes("[TOF]") || u.includes("VL53L")) return "TOF";
    if (u.includes("[AUDIO]") || u.includes("[TTS]") || u.includes("MAX98357") || u.includes("I2S")) return "AUDIO";
    return "INFO";
  }

  function formatTimeNow() {
    const d = new Date();
    return d.toTimeString().slice(0, 8);
  }

  function sanitizeLogLine(line) {
    // Extra safety guard: never let password JSON fields appear in logs
    return line.replace(/"password"\s*:\s*"[^"]*"/gi, '"password":"***"');
  }

  function updateLogCountersUI() {
    logCountBadge.textContent = `${logCounters.total} msgs`;
    infoCountBadge.textContent = `Info: ${logCounters.info}`;
    warnCountBadge.textContent = `Avisos: ${logCounters.warn}`;
    errCountBadge.textContent = `Erros: ${logCounters.err}`;
  }

  function createLogElement(entry) {
    const span = document.createElement("span");
    span.className = `log-line log-${entry.cat}`;
    if (timestampToggle.checked) {
      const ts = document.createElement("span");
      ts.className = "log-ts";
      ts.textContent = `[${entry.time}]`;
      span.appendChild(ts);
    }
    span.appendChild(document.createTextNode(entry.text));
    return span;
  }

  function renderAllLogs() {
    const filter = logCategoryFilter.value;
    outputEl.innerHTML = "";
    const frag = document.createDocumentFragment();
    for (const entry of logEntries) {
      if (filter === "ALL" || entry.cat === filter) {
        frag.appendChild(createLogElement(entry));
      }
    }
    outputEl.appendChild(frag);
    if (autoScrollToggle.checked && !logsPaused) {
      outputEl.scrollTop = outputEl.scrollHeight;
    }
  }

  function appendLogLine(rawLine, forcedCat = null) {
    const clean = sanitizeLogLine(rawLine);
    const cat = forcedCat || classifyLogCategory(clean);
    const entry = { time: formatTimeNow(), cat, text: clean };

    logEntries.push(entry);
    if (logEntries.length > MAX_LOG_ENTRIES) {
      logEntries.shift();
    }

    logCounters.total++;
    if (cat === "ERROR") logCounters.err++;
    else if (cat === "WARN") logCounters.warn++;
    else logCounters.info++;
    updateLogCountersUI();

    if (logsPaused) return;
    const filter = logCategoryFilter.value;
    if (filter === "ALL" || filter === cat) {
      outputEl.appendChild(createLogElement(entry));
      while (outputEl.childNodes.length > MAX_LOG_ENTRIES) {
        outputEl.removeChild(outputEl.firstChild);
      }
      if (autoScrollToggle.checked) {
        outputEl.scrollTop = outputEl.scrollHeight;
      }
    }
  }

  function setWifiFeedback(msg, tone = "") {
    wifiFeedbackBox.textContent = msg;
    wifiFeedbackBox.className = tone ? `wifi-feedback ${tone}` : "wifi-feedback";
  }

  function renderSignalBars(barsEl, quality) {
    if (!barsEl) return;
    const bars = barsEl.querySelectorAll("i");
    let lit = 0;
    if (quality >= 75) lit = 4;
    else if (quality >= 50) lit = 3;
    else if (quality >= 25) lit = 2;
    else if (quality > 0) lit = 1;
    barsEl.className = "signal-bars" + (lit === 2 ? " weak" : lit === 1 ? " poor" : "");
    bars.forEach((b, idx) => b.classList.toggle("on", idx < lit));
  }

  function setWifiControlsEnabled(enabled) {
    const controls = [
      wifiRefreshBtn, wifiSsidInput, wifiPassInput, togglePassBtn,
      wifiScanBtn, wifiConnectBtn, wifiDisconnectBtn,
      wifiReconnectBtn, wifiSaveBtn, wifiResetBtn
    ];
    controls.forEach((el) => { if (el) el.disabled = !enabled; });
  }

  function resetWifiDisplayUnavailable(reasonText) {
    wifiCapable = false;
    currentEspIp = "";
    currentEspMdns = "";
    wifiStatusPill.className = "wifi-status-pill st-unavailable";
    wifiStatusLabel.textContent = "Indisponível";
    wifiFirmwareTag.textContent = reasonText || "Conecte a Porta COM ao lado para consultar o ESP32-S3.";
    [wfState, wfSsid, wfIp, wfMac, wfGateway, wfSubnet, wfRssi, wfChannel, wfHostname, wfMdns, wfWebserver, wfSource]
      .forEach((el) => { if (el) el.textContent = "—"; });
    renderSignalBars(wfSignalBars, 0);
    openEspIpBtn.setAttribute("aria-disabled", "true");
    openEspIpBtn.setAttribute("href", "#");
    openEspMdnsBtn.setAttribute("aria-disabled", "true");
    openEspMdnsBtn.setAttribute("href", "#");
    copyEspIpBtn.disabled = true;
    wifiScanList.style.display = "none";
    wifiScanList.innerHTML = "";
    setWifiControlsEnabled(false);
  }

  function updateWifiStatusUI(data) {
    const st = data.state || (data.connected ? "connected" : "disconnected");
    if (st === "connected") {
      wifiStatusPill.className = "wifi-status-pill st-connected";
      wifiStatusLabel.textContent = "Conectado";
      wfState.textContent = "Conectado";
    } else if (st === "connecting") {
      wifiStatusPill.className = "wifi-status-pill st-connecting";
      wifiStatusLabel.textContent = "Conectando...";
      wfState.textContent = "Conectando...";
    } else if (st === "ap_setup") {
      wifiStatusPill.className = "wifi-status-pill st-connecting";
      wifiStatusLabel.textContent = "Modo AP Setup";
      wfState.textContent = "Portal AP (Mark-I-Setup)";
    } else {
      wifiStatusPill.className = "wifi-status-pill st-disconnected";
      wifiStatusLabel.textContent = "Desconectado";
      wfState.textContent = "Desconectado";
    }

    wfSsid.textContent = data.ssid || "—";
    wfIp.textContent = (data.ip && data.ip !== "0.0.0.0") ? data.ip : "—";
    wfMac.textContent = data.mac || "—";
    wfGateway.textContent = (data.gateway && data.gateway !== "0.0.0.0") ? data.gateway : "—";
    wfSubnet.textContent = (data.subnet && data.subnet !== "0.0.0.0") ? data.subnet : "—";

    const rssi = typeof data.rssi === "number" ? data.rssi : 0;
    const quality = typeof data.quality === "number" ? data.quality : 0;
    wfRssi.textContent = (data.connected && rssi !== 0) ? `${rssi} dBm (${quality}%)` : "—";
    renderSignalBars(wfSignalBars, data.connected ? quality : 0);

    wfChannel.textContent = (data.channel && data.channel > 0) ? `Canal ${data.channel}` : "—";
    wfHostname.textContent = data.hostname || "—";
    wfMdns.textContent = data.mdns || "—";
    wfWebserver.textContent = data.webserver === true ? "Ativo (porta 80)" : (data.webserver === false ? "Inativo" : "—");
    wfSource.textContent = data.using_custom ? "Personalizada (NVS)" : "Padrão do firmware";

    if (data.connected && data.ip && data.ip !== "0.0.0.0") {
      currentEspIp = data.ip;
      currentEspMdns = data.mdns || "";
      openEspIpBtn.setAttribute("href", `http://${currentEspIp}`);
      openEspIpBtn.setAttribute("aria-disabled", "false");
      copyEspIpBtn.disabled = false;
      if (currentEspMdns) {
        openEspMdnsBtn.setAttribute("href", `http://${currentEspMdns}`);
        openEspMdnsBtn.setAttribute("aria-disabled", "false");
      } else {
        openEspMdnsBtn.setAttribute("href", "#");
        openEspMdnsBtn.setAttribute("aria-disabled", "true");
      }
    } else {
      currentEspIp = "";
      currentEspMdns = "";
      openEspIpBtn.setAttribute("href", "#");
      openEspIpBtn.setAttribute("aria-disabled", "true");
      openEspMdnsBtn.setAttribute("href", "#");
      openEspMdnsBtn.setAttribute("aria-disabled", "true");
      copyEspIpBtn.disabled = true;
    }

    if (data.message) {
      const tone = data.connected ? "ok" : (st === "connecting" ? "warn" : "err");
      setWifiFeedback(data.message, tone);
    }
  }

  function renderScannedNetworks(networks) {
    wifiScanList.innerHTML = "";
    if (!networks || networks.length === 0) {
      wifiScanList.style.display = "none";
      setWifiFeedback("Nenhuma rede Wi-Fi encontrada no alcance.", "warn");
      return;
    }
    networks.sort((a, b) => (b.rssi || -100) - (a.rssi || -100));
    const seen = new Set();
    for (const net of networks) {
      if (!net.ssid || seen.has(net.ssid)) continue;
      seen.add(net.ssid);
      const item = document.createElement("div");
      item.className = "wifi-net-item";
      item.title = "Clique para preencher o campo SSID";

      const left = document.createElement("strong");
      left.textContent = (net.secure ? "🔒 " : "🔓 ") + net.ssid;

      const right = document.createElement("span");
      right.className = "wifi-net-meta";
      right.textContent = `${net.rssi} dBm (${net.quality}%) • Ch ${net.channel}`;

      item.appendChild(left);
      item.appendChild(right);
      item.addEventListener("click", () => {
        wifiSsidInput.value = net.ssid;
        wifiPassInput.focus();
        setWifiFeedback(`Rede "${net.ssid}" selecionada. Informe a senha e clique em Conectar.`, "ok");
      });
      wifiScanList.appendChild(item);
    }
    wifiScanList.style.display = "flex";
    setWifiFeedback(`${seen.size} rede(s) Wi-Fi encontrada(s). Clique em uma para preencher o SSID.`, "ok");
  }

  function handleProtocolEvent(msg) {
    if (msg.request_id && pendingRequests.has(msg.request_id)) {
      const pending = pendingRequests.get(msg.request_id);
      if (msg.event !== "wifi.status" || !pending.waitForFinal || msg.state !== "connecting") {
        clearTimeout(pending.timer);
        pendingRequests.delete(msg.request_id);
        pending.resolve(msg);
      }
    }

    if (msg.event === "sys.info") {
      wifiCapable = Boolean(msg.wifi_config);
      if (wifiCapable) {
        wifiCompatNotice.style.display = "none";
        wifiFirmwareTag.textContent = `${msg.firmware || "ESP32-S3"} • v${msg.version || "?"} (${msg.board || "ESP32-S3"})`;
        setWifiControlsEnabled(true);
        appendLogLine(`[SUCCESS] Firmware compatível detectado: ${msg.profile || msg.firmware} v${msg.version}`, "SUCCESS");
      } else {
        wifiCompatNotice.style.display = "block";
        resetWifiDisplayUnavailable("Firmware sem gerenciamento Wi-Fi via Serial.");
      }
    } else if (msg.event === "wifi.status") {
      updateWifiStatusUI(msg);
    } else if (msg.event === "wifi.scan") {
      if (msg.error) {
        setWifiFeedback(`Falha ao buscar redes: ${msg.error}`, "err");
      } else {
        renderScannedNetworks(msg.networks || []);
      }
    } else if (msg.event === "wifi.error" || msg.event === "error") {
      setWifiFeedback(`Erro no comando: ${msg.error || "desconhecido"}`, "err");
      appendLogLine(`[ERROR] Comando serial retornou erro: ${msg.error || "desconhecido"}`, "ERROR");
    }
  }

  function processSerialChunk(chunk) {
    serialLineBuffer += chunk;
    const lines = serialLineBuffer.split(/\r?\n/);
    serialLineBuffer = lines.pop() || "";

    for (const raw of lines) {
      const trimmed = raw.trim();
      if (!trimmed) continue;
      if (trimmed.startsWith("{") && trimmed.endsWith("}")) {
        try {
          const parsed = JSON.parse(trimmed);
          if (parsed && typeof parsed.event === "string") {
            handleProtocolEvent(parsed);
            continue;
          }
        } catch {
          // Not valid protocol JSON — display as normal log line
        }
      }
      appendLogLine(raw);
    }
  }

  async function sendJsonRequest(payload, timeoutMs = 6000, waitForFinal = false) {
    if (!serialWriter) {
      throw new Error("Porta COM não conectada.");
    }
    const reqId = `r${reqCounter++}`;
    const body = Object.assign({}, payload, { request_id: reqId });
    return new Promise(async (resolve, reject) => {
      const timer = setTimeout(() => {
        pendingRequests.delete(reqId);
        reject(new Error("Tempo esgotado aguardando resposta do ESP32."));
      }, timeoutMs);
      pendingRequests.set(reqId, { resolve, reject, timer, waitForFinal });
      try {
        await serialWriter.write(JSON.stringify(body) + "\n");
      } catch (err) {
        clearTimeout(timer);
        pendingRequests.delete(reqId);
        reject(err);
      }
    });
  }

  async function probeFirmwareCapabilities() {
    wifiCompatNotice.style.display = "none";
    wifiFirmwareTag.textContent = "Identificando firmware via Web Serial...";
    try {
      const info = await sendJsonRequest({ cmd: "sys.info" }, 2500);
      if (info && info.wifi_config) {
        setWifiFeedback("Consultando status real do Wi-Fi...", "warn");
        await sendJsonRequest({ cmd: "wifi.status" }, 4000);
      }
    } catch {
      wifiCompatNotice.style.display = "block";
      resetWifiDisplayUnavailable("Firmware conectado sem suporte ao Wi-Fi Manager.");
      setWifiFeedback("Monitor Serial ativo. Instale o Firmware 11 (v2.5.0+) para gerenciar Wi-Fi por aqui.", "warn");
    }
  }

  function setSerialConnectedUI(connected) {
    connectBtn.disabled = connected;
    disconnectBtn.disabled = !connected;
    inputEl.disabled = !connected;
    sendBtn.disabled = !connected;
    statusBadge.textContent = connected ? "Conectado (115200)" : "Desconectado";
    statusBadge.className = connected ? "badge badge-green" : "badge";
    if (!connected) {
      wifiCompatNotice.style.display = "none";
      resetWifiDisplayUnavailable("Conecte a Porta COM ao lado para consultar o ESP32-S3.");
      setWifiFeedback("Aguardando conexão Web Serial (115200 bps). Nenhuma senha é salva no navegador.");
    }
  }

  async function connectSerial() {
    if (!("serial" in navigator)) {
      appendLogLine("[ERROR] Web Serial API não suportada neste navegador. Use Google Chrome ou Microsoft Edge.", "ERROR");
      return;
    }
    if (postFlashReconnectBox) postFlashReconnectBox.style.display = "none";
    try {
      serialPort = await navigator.serial.requestPort();
      await serialPort.open({ baudRate: 115200 });
      serialLineBuffer = "";
      setSerialConnectedUI(true);
      appendLogLine("[SUCCESS] Porta serial conectada @ 115200 bps.", "SUCCESS");

      const encoder = new TextEncoderStream();
      writableClosed = encoder.readable.pipeTo(serialPort.writable);
      serialWriter = encoder.writable.getWriter();

      const decoder = new TextDecoderStream();
      readableClosed = serialPort.readable.pipeTo(decoder.writable);
      serialReader = decoder.readable.getReader();
      readingLoopActive = true;

      // Probe firmware capabilities automatically without blocking read loop
      setTimeout(() => {
        if (readingLoopActive) probeFirmwareCapabilities();
      }, 400);

      while (readingLoopActive) {
        const { value, done } = await serialReader.read();
        if (done) break;
        if (value) processSerialChunk(value);
      }
    } catch (err) {
      if (err && err.name !== "NotFoundError") {
        appendLogLine(`[ERROR] ${err.message}`, "ERROR");
      }
      await disconnectSerial(true);
    }
  }

  async function disconnectSerial(silent = false) {
    readingLoopActive = false;
    for (const [, p] of pendingRequests.entries()) {
      clearTimeout(p.timer);
      p.reject(new Error("Porta serial desconectada."));
    }
    pendingRequests.clear();

    try { if (serialReader) { await serialReader.cancel(); } } catch {}
    try { if (readableClosed) { await readableClosed.catch(() => {}); } } catch {}
    try { if (serialWriter) { await serialWriter.close(); } } catch {}
    try { if (writableClosed) { await writableClosed.catch(() => {}); } } catch {}
    try { if (serialPort) { await serialPort.close(); } } catch {}

    serialReader = null;
    serialWriter = null;
    readableClosed = null;
    writableClosed = null;
    serialPort = null;
    setSerialConnectedUI(false);
    if (!silent) appendLogLine("[INFO] Porta serial desconectada.", "INFO");
  }

  async function sendSerialCommand(cmd) {
    const clean = cmd.trim();
    if (!clean) return;
    if (!serialWriter) {
      appendLogLine("[WARN] Conecte a porta COM antes de enviar comandos.", "WARN");
      return;
    }
    // Redact passwords if user manually typed `wifi <ssid> <pass>`
    if (/^wifi\s+\S+\s+\S+/i.test(clean)) {
      const parts = clean.split(/\s+/);
      appendLogLine(`> wifi ${parts[1]} ***`, "WIFI");
    } else {
      appendLogLine(`> ${clean}`, "INFO");
    }
    await serialWriter.write(clean + "\n");
  }

  // ---- Serial Control Center Events ----
  connectBtn.addEventListener("click", connectSerial);
  disconnectBtn.addEventListener("click", () => disconnectSerial(false));
  clearBtn.addEventListener("click", () => {
    logEntries = [];
    logCounters = { total: 0, info: 0, warn: 0, err: 0 };
    outputEl.innerHTML = "";
    updateLogCountersUI();
  });

  copyLogsBtn.addEventListener("click", async () => {
    const text = logEntries.map((e) => `[${e.time}] ${e.text}`).join("\n");
    try {
      await navigator.clipboard.writeText(text);
      appendLogLine("[SUCCESS] Logs copiados para a área de transferência.", "SUCCESS");
    } catch {
      appendLogLine("[WARN] Não foi possível copiar automaticamente.", "WARN");
    }
  });

  downloadLogsBtn.addEventListener("click", () => {
    const text = logEntries.map((e) => `[${e.time}] [${e.cat}] ${e.text}`).join("\n");
    const blob = new Blob([text + "\n"], { type: "text/plain;charset=utf-8" });
    const a = document.createElement("a");
    a.href = URL.createObjectURL(blob);
    a.download = `esp32s3-serial-logs-${new Date().toISOString().slice(0, 19).replace(/[:T]/g, "-")}.txt`;
    a.click();
    URL.revokeObjectURL(a.href);
  });

  pauseLogsBtn.addEventListener("click", () => {
    logsPaused = !logsPaused;
    pauseLogsBtn.textContent = logsPaused ? "Retomar" : "Pausar";
    pauseLogsBtn.classList.toggle("active", logsPaused);
    if (!logsPaused) renderAllLogs();
  });

  expandSerialBtn.addEventListener("click", () => {
    const exp = controlCenterEl.classList.toggle("serial-expanded");
    expandSerialBtn.textContent = exp ? "Reduzir" : "Expandir";
  });

  logCategoryFilter.addEventListener("change", renderAllLogs);
  timestampToggle.addEventListener("change", renderAllLogs);

  sendBtn.addEventListener("click", () => {
    if (inputEl.value.trim()) {
      sendSerialCommand(inputEl.value);
      inputEl.value = "";
    }
  });
  inputEl.addEventListener("keydown", (e) => {
    if (e.key === "Enter" && inputEl.value.trim()) {
      sendSerialCommand(inputEl.value);
      inputEl.value = "";
    }
  });

  document.querySelectorAll(".quick-cmd").forEach((btn) => {
    btn.addEventListener("click", () => sendSerialCommand(btn.dataset.cmd));
  });

  // ---- Wi-Fi Manager Events ----
  togglePassBtn.addEventListener("click", () => {
    const isPwd = wifiPassInput.type === "password";
    wifiPassInput.type = isPwd ? "text" : "password";
    togglePassBtn.textContent = isPwd ? "Ocultar" : "Mostrar";
  });

  copyEspIpBtn.addEventListener("click", async () => {
    if (!currentEspIp) return;
    try {
      await navigator.clipboard.writeText(currentEspIp);
      setWifiFeedback(`Endereço IP ${currentEspIp} copiado!`, "ok");
    } catch {
      setWifiFeedback(`IP do ESP32: ${currentEspIp}`, "ok");
    }
  });

  wifiRefreshBtn.addEventListener("click", async () => {
    setWifiFeedback("Atualizando informações reais do Wi-Fi...", "warn");
    try {
      await sendJsonRequest({ cmd: "wifi.status" }, 4000);
      setWifiFeedback("Informações atualizadas.", "ok");
    } catch (err) {
      setWifiFeedback(err.message, "err");
    }
  });

  wifiScanBtn.addEventListener("click", async () => {
    wifiScanBtn.disabled = true;
    setWifiFeedback("Buscando redes Wi-Fi disponíveis no ESP32-S3...", "warn");
    try {
      await sendJsonRequest({ cmd: "wifi.scan" }, 12000);
    } catch (err) {
      setWifiFeedback(err.message, "err");
    } finally {
      wifiScanBtn.disabled = !wifiCapable;
    }
  });

  wifiConnectBtn.addEventListener("click", async () => {
    const ssid = wifiSsidInput.value.trim();
    const password = wifiPassInput.value;
    if (!ssid || ssid.length > 32) {
      setWifiFeedback("Informe um SSID válido (1 a 32 caracteres).", "err");
      return;
    }
    if (password.length > 63) {
      setWifiFeedback("A senha excede o limite máximo de 63 caracteres.", "err");
      return;
    }
    setWifiFeedback(`Conectando à rede "${ssid}" (aguarde até 15s)...`, "warn");
    appendLogLine(`[WIFI] Enviando solicitação de conexão para "${ssid}" (senha protegida)...`, "WIFI");
    try {
      await sendJsonRequest({ cmd: "wifi.connect", ssid, password, save: true }, 18000, true);
    } catch (err) {
      setWifiFeedback(err.message, "err");
    }
  });

  wifiDisconnectBtn.addEventListener("click", async () => {
    setWifiFeedback("Desconectando Wi-Fi...", "warn");
    try {
      await sendJsonRequest({ cmd: "wifi.disconnect" }, 4000);
    } catch (err) {
      setWifiFeedback(err.message, "err");
    }
  });

  wifiReconnectBtn.addEventListener("click", async () => {
    setWifiFeedback("Reconectando ao Wi-Fi salvo...", "warn");
    try {
      await sendJsonRequest({ cmd: "wifi.reconnect" }, 18000, true);
    } catch (err) {
      setWifiFeedback(err.message, "err");
    }
  });

  wifiSaveBtn.addEventListener("click", async () => {
    const ssid = wifiSsidInput.value.trim();
    const password = wifiPassInput.value;
    if (!ssid || ssid.length > 32) {
      setWifiFeedback("Informe o SSID (1 a 32 caracteres) para salvar na NVS.", "err");
      return;
    }
    if (password.length > 63) {
      setWifiFeedback("A senha excede 63 caracteres.", "err");
      return;
    }
    setWifiFeedback(`Salvando credenciais da rede "${ssid}" na NVS...`, "warn");
    try {
      await sendJsonRequest({ cmd: "wifi.save", ssid, password }, 4000);
    } catch (err) {
      setWifiFeedback(err.message, "err");
    }
  });

  wifiResetBtn.addEventListener("click", async () => {
    setWifiFeedback("Restaurando credenciais Wi-Fi padrão (Casa)...", "warn");
    try {
      await sendJsonRequest({ cmd: "wifi.reset" }, 5000);
      wifiSsidInput.value = "";
      wifiPassInput.value = "";
    } catch (err) {
      setWifiFeedback(err.message, "err");
    }
  });

  // ---- WebFlash Serial Port Auto-Release Integration ----
  if (installBtn) {
    installBtn.addEventListener("click", async () => {
      if (serialPort || readingLoopActive) {
        appendLogLine("[WARN] Liberando porta COM do Monitor Serial para o WebFlash...", "WARN");
        await disconnectSerial(true);
        if (postFlashReconnectBox) postFlashReconnectBox.style.display = "block";
      }
    }, true);
  }

  if (postFlashReconnectBtn) {
    postFlashReconnectBtn.addEventListener("click", connectSerial);
  }

  appendLogLine('[INFO] Conecte o ESP32-S3 via USB-C e clique em "Conectar Porta COM" para logs em tempo real e gerenciamento Wi-Fi.', "INFO");
  drawPreview("camera");
  loadVersionMetadata();
})();
