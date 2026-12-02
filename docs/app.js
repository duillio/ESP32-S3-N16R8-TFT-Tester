(() => {
  const PROFILES = {
    standard: { label: "ILI9341 Standard (10 MHz)" },
    "safe-mode": { label: "ILI9341 Safe Mode (1 MHz)" },
    inverted: { label: "ILI9341 Inverted Colors" },
    st7789: { label: "ST7789 Experimental" },
    "full-diagnostic": { label: "Full Diagnostic (TFT + Touch + microSD)" }
  };

  let versionMeta = null;
  let currentProfile = "standard";

  const installBtn = document.getElementById("installBtn");
  const downloadMergedBtn = document.getElementById("downloadMergedBtn");
  const viewManifestBtn = document.getElementById("viewManifestBtn");
  const checksumBox = document.getElementById("checksumBox");
  const versionBadge = document.getElementById("versionBadge");

  function updateProfileUI(profileId) {
    currentProfile = profileId;
    document.querySelectorAll(".profile-option").forEach((el) => {
      el.classList.toggle("active", el.dataset.profile === profileId);
    });

    const manifestPath = `firmware/${profileId}/manifest.json`;
    const mergedPath = `firmware/${profileId}/firmware-merged.bin`;

    if (installBtn) installBtn.setAttribute("manifest", manifestPath);
    if (downloadMergedBtn) downloadMergedBtn.setAttribute("href", mergedPath);
    if (viewManifestBtn) viewManifestBtn.setAttribute("href", manifestPath);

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

    if (screen === "dashboard") {
      ctx.fillStyle = "#080c14";
      ctx.fillRect(0, 0, 320, 240);
      ctx.fillStyle = "#111b2e";
      ctx.fillRect(0, 0, 320, 28);
      ctx.fillStyle = "#38bdf8";
      ctx.fillRect(0, 27, 320, 1);
      ctx.font = "bold 10px monospace";
      ctx.fillText("ESP32-S3 TFT DIAGNOSTIC v1.0.0", 12, 17);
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

      ctx.fillStyle = "#111b2e";
      ctx.fillRect(8, 191, 304, 24);
      ctx.fillStyle = "#22c55e";
      ctx.font = "9px monospace";
      ctx.fillText("SPI:SENT", 14, 206);
      ctx.fillStyle = "#f59e0b";
      ctx.fillText("MISO:N/C", 82, 206);
      ctx.fillStyle = "#38bdf8";
      ctx.fillText("VISUAL:USER CHECK", 158, 206);

      ctx.strokeStyle = "#293954";
      ctx.strokeRect(8, 221, 304, 12);
      ctx.fillStyle = "#38bdf8";
      ctx.fillRect(10, 223, 210, 8);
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
    } else if (screen === "deadpixel") {
      const cell = 16;
      for (let y = 0; y < 240; y += cell) {
        for (let x = 0; x < 320; x += cell) {
          ctx.fillStyle = ((x / cell + y / cell) % 2 === 0) ? "#ffffff" : "#000000";
          ctx.fillRect(x, y, cell, cell);
        }
      }
      ctx.fillStyle = "#080c14";
      ctx.fillRect(28, 104, 264, 30);
      ctx.strokeStyle = "#38bdf8";
      ctx.strokeRect(28, 104, 264, 30);
      ctx.fillStyle = "#ffffff";
      ctx.font = "bold 11px monospace";
      ctx.fillText("CHECKERBOARD: Visual Inspection Only", 40, 123);
      caption.textContent = "Teste 07: Padrões de inspeção visual para dead pixels, stuck pixels e linhas";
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

  drawPreview("dashboard");
  loadVersionMetadata();
})();
