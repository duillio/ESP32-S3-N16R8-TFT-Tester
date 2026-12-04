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

  // ---- Integrated Web Serial Monitor ----
  let serialPort = null;
  let serialReader = null;
  let serialWriter = null;
  let readingLoopActive = false;

  const connectBtn = document.getElementById("serialConnectBtn");
  const disconnectBtn = document.getElementById("serialDisconnectBtn");
  const clearBtn = document.getElementById("serialClearBtn");
  const statusBadge = document.getElementById("serialStatusBadge");
  const outputEl = document.getElementById("serialOutput");
  const inputEl = document.getElementById("serialInput");
  const sendBtn = document.getElementById("serialSendBtn");

  function appendLog(text) {
    outputEl.textContent += text;
    if (outputEl.textContent.length > 40000) {
      outputEl.textContent = outputEl.textContent.slice(-30000);
    }
    outputEl.scrollTop = outputEl.scrollHeight;
  }

  function setSerialConnectedUI(connected) {
    connectBtn.disabled = connected;
    disconnectBtn.disabled = !connected;
    inputEl.disabled = !connected;
    sendBtn.disabled = !connected;
    statusBadge.textContent = connected ? "Conectado (115200)" : "Desconectado";
    statusBadge.className = connected ? "badge badge-green" : "badge";
  }

  async function connectSerial() {
    if (!("serial" in navigator)) {
      appendLog("\n[ERR] Web Serial API não suportada neste navegador. Use Chrome ou Edge.\n");
      return;
    }
    try {
      serialPort = await navigator.serial.requestPort();
      await serialPort.open({ baudRate: 115200 });
      setSerialConnectedUI(true);
      appendLog("\n[WEB] Porta serial conectada @ 115200 bps.\n");

      const encoder = new TextEncoderStream();
      encoder.readable.pipeTo(serialPort.writable);
      serialWriter = encoder.writable.getWriter();

      const decoder = new TextDecoderStream();
      serialPort.readable.pipeTo(decoder.writable);
      serialReader = decoder.readable.getReader();
      readingLoopActive = true;

      while (readingLoopActive) {
        const { value, done } = await serialReader.read();
        if (done) break;
        if (value) appendLog(value);
      }
    } catch (err) {
      appendLog(`\n[ERR] ${err.message}\n`);
      await disconnectSerial();
    }
  }

  async function disconnectSerial() {
    readingLoopActive = false;
    try { if (serialReader) { await serialReader.cancel(); serialReader.releaseLock(); } } catch {}
    try { if (serialWriter) { await serialWriter.close(); } } catch {}
    try { if (serialPort) { await serialPort.close(); } } catch {}
    serialReader = null;
    serialWriter = null;
    serialPort = null;
    setSerialConnectedUI(false);
    appendLog("\n[WEB] Desconectado.\n");
  }

  async function sendSerialCommand(cmd) {
    if (!serialWriter) {
      appendLog("\n[WARN] Conecte a porta COM antes de enviar comandos.\n");
      return;
    }
    await serialWriter.write(cmd.trim() + "\n");
  }

  connectBtn.addEventListener("click", connectSerial);
  disconnectBtn.addEventListener("click", disconnectSerial);
  clearBtn.addEventListener("click", () => { outputEl.textContent = ""; });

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

  drawPreview("camera");
  loadVersionMetadata();
})();
