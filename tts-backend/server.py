#!/usr/bin/env python3
"""
Mark I Local TTS Backend — Portuguese (pt-BR) Speech Synthesis for ESP32-S3.

Returns uncompressed 24 kHz, 16-bit, mono WAV (PCM) audio ready for direct
I2S streaming to MAX98357A on the ESP32-S3 without on-device MP3 decoding
overhead or API keys exposed to the microcontroller.

Supported Engines (auto-selected via TTS_ENGINE env var):
  1. auto (default): tries Piper (offline local neural TTS) if PIPER_MODEL is set,
     otherwise uses edge-tts (Microsoft Neural pt-BR voices, zero-cost, natural).
  2. edge:  Microsoft Neural pt-BR via edge-tts + ffmpeg -> 24 kHz 16-bit mono WAV.
  3. piper: 100% offline neural pt-BR via Piper binary + .onnx voice model.

Endpoints:
  GET  /health  -> service status and active engine
  GET  /voices  -> available pt-BR voice presets
  POST /tts     -> JSON { "text": "...", "voice": "pt-br-friendly", "speed": 1.0 }
                   Returns: audio/wav (24000 Hz, 16-bit signed LE, 1 channel)
"""

from __future__ import annotations

import asyncio
import hashlib
import io
import os
import shutil
import subprocess
import tempfile
import time
import wave
from pathlib import Path
from typing import Dict, Optional

from fastapi import FastAPI, HTTPException, Request
from fastapi.responses import JSONResponse, Response
from pydantic import BaseModel, Field

APP_VERSION = "1.0.0"
TARGET_SAMPLE_RATE = int(os.getenv("TTS_SAMPLE_RATE", "24000"))
TTS_ENGINE = os.getenv("TTS_ENGINE", "auto").strip().lower()
PIPER_BIN = os.getenv("PIPER_BIN", "piper")
PIPER_MODEL = os.getenv("PIPER_MODEL", "").strip()
CACHE_DIR = Path(os.getenv("TTS_CACHE_DIR", tempfile.gettempdir())) / "mark1_tts_cache"
CACHE_DIR.mkdir(parents=True, exist_ok=True)
API_TOKEN = os.getenv("TTS_API_TOKEN", "").strip()

VOICE_MAP: Dict[str, Dict[str, str]] = {
    "pt-br-friendly": {
        "label": "Portugues BR - Amigavel (Antonio Neural)",
        "edge": "pt-BR-AntonioNeural",
        "piper_hint": "pt_BR-faber-medium.onnx",
    },
    "pt-br-female": {
        "label": "Portugues BR - Feminina (Francisca Neural)",
        "edge": "pt-BR-FranciscaNeural",
        "piper_hint": "pt_BR-cadu-medium.onnx",
    },
    "pt-br-child": {
        "label": "Portugues BR - Jovem/Robo (Thalita Neural)",
        "edge": "pt-BR-ThalitaMultilingualNeural",
        "piper_hint": "pt_BR-edresson-low.onnx",
    },
    "pt-br-calm": {
        "label": "Portugues BR - Calma (Humberto Neural)",
        "edge": "pt-BR-HumbertoNeural",
        "piper_hint": "pt_BR-faber-medium.onnx",
    },
}


class TTSRequest(BaseModel):
    text: str = Field(..., min_length=1, max_length=500)
    voice: str = Field(default="pt-br-friendly")
    speed: float = Field(default=1.0, ge=0.7, le=1.4)
    sample_rate: int = Field(default=TARGET_SAMPLE_RATE, ge=8000, le=48000)


app = FastAPI(
    title="Mark I Local TTS Backend",
    version=APP_VERSION,
    description="Zero-cost Brazilian Portuguese TTS server outputting 24 kHz 16-bit mono WAV for ESP32-S3 MAX98357A.",
)


def _check_auth(request: Request) -> None:
    if not API_TOKEN:
        return
    tok = request.headers.get("X-MarkI-Token", "").strip()
    if not tok:
        auth = request.headers.get("Authorization", "")
        if auth.lower().startswith("bearer "):
            tok = auth[7:].strip()
    if tok != API_TOKEN:
        raise HTTPException(status_code=401, detail="Unauthorized")


def _active_engine() -> str:
    if TTS_ENGINE in ("piper", "edge", "gtts"):
        return TTS_ENGINE
    if PIPER_MODEL and Path(PIPER_MODEL).exists() and shutil.which(PIPER_BIN):
        return "piper"
    return "edge"


def _normalize_wav_with_ffmpeg(
    input_bytes: bytes, input_fmt: str, sample_rate: int, tempo: float = 1.0
) -> bytes:
    ffmpeg = shutil.which("ffmpeg")
    if not ffmpeg:
        raise RuntimeError(
            "ffmpeg nao encontrado no PATH. Instale ffmpeg para converter audio em WAV 24 kHz 16-bit mono."
        )
    cmd = [
        ffmpeg,
        "-hide_banner",
        "-loglevel",
        "error",
        "-f",
        input_fmt,
        "-i",
        "pipe:0",
    ]
    if abs(tempo - 1.0) > 0.03:
        clamped = max(0.5, min(2.0, tempo))
        cmd.extend(["-filter:a", f"atempo={clamped:.2f}"])
    cmd.extend([
        "-ac",
        "1",
        "-ar",
        str(sample_rate),
        "-sample_fmt",
        "s16",
        "-f",
        "wav",
        "pipe:1",
    ])
    proc = subprocess.run(cmd, input=input_bytes, capture_output=True, timeout=25)
    if proc.returncode != 0 or len(proc.stdout) < 44:
        err = proc.stderr.decode("utf-8", errors="ignore").strip()
        raise RuntimeError(f"ffmpeg falhou: {err}")
    return proc.stdout


def _synthesize_gtts(text: str, speed: float, sample_rate: int) -> bytes:
    try:
        from gtts import gTTS
    except ImportError as exc:
        raise RuntimeError("Biblioteca gTTS nao instalada. Execute: pip install gTTS") from exc

    buf = io.BytesIO()
    tts = gTTS(text=text, lang="pt", tld="com.br", slow=False)
    tts.write_to_fp(buf)
    mp3_bytes = buf.getvalue()
    if len(mp3_bytes) < 128:
        raise RuntimeError("gTTS retornou audio vazio.")
    return _normalize_wav_with_ffmpeg(mp3_bytes, "mp3", sample_rate, tempo=speed)


def _synthesize_piper(text: str, speed: float, sample_rate: int) -> bytes:
    if not PIPER_MODEL or not Path(PIPER_MODEL).exists():
        raise RuntimeError("PIPER_MODEL nao configurado ou arquivo .onnx nao encontrado.")
    length_scale = max(0.5, min(2.0, 1.0 / max(0.5, speed)))
    with tempfile.NamedTemporaryFile(suffix=".wav", delete=False) as tmp:
        out_path = Path(tmp.name)
    try:
        cmd = [
            PIPER_BIN,
            "--model",
            PIPER_MODEL,
            "--length_scale",
            f"{length_scale:.2f}",
            "--output_file",
            str(out_path),
        ]
        proc = subprocess.run(
            cmd,
            input=text.encode("utf-8"),
            capture_output=True,
            timeout=25,
        )
        if proc.returncode != 0 or not out_path.exists():
            err = proc.stderr.decode("utf-8", errors="ignore").strip()
            raise RuntimeError(f"Piper falhou: {err}")
        raw_wav = out_path.read_bytes()
    finally:
        if out_path.exists():
            out_path.unlink(missing_ok=True)

    # Resample to target sample_rate if needed
    with wave.open(io.BytesIO(raw_wav), "rb") as wf:
        if wf.getnchannels() == 1 and wf.getsampwidth() == 2 and wf.getframerate() == sample_rate:
            return raw_wav
    return _normalize_wav_with_ffmpeg(raw_wav, "wav", sample_rate)


async def _synthesize_edge(text: str, voice_id: str, speed: float, sample_rate: int) -> bytes:
    try:
        import edge_tts
    except ImportError as exc:
        raise RuntimeError("Biblioteca edge-tts nao instalada. Execute: pip install edge-tts") from exc

    preset = VOICE_MAP.get(voice_id, VOICE_MAP["pt-br-friendly"])
    edge_voice = preset["edge"]
    rate_pct = int(round((speed - 1.0) * 100))
    rate_str = f"{rate_pct:+d}%"

    communicate = edge_tts.Communicate(text=text, voice=edge_voice, rate=rate_str)
    mp3_buf = bytearray()
    async for chunk in communicate.stream():
        if chunk["type"] == "audio":
            mp3_buf.extend(chunk["data"])

    if len(mp3_buf) < 128:
        raise RuntimeError("edge-tts retornou audio vazio.")

    loop = asyncio.get_running_loop()
    return await loop.run_in_executor(
        None, _normalize_wav_with_ffmpeg, bytes(mp3_buf), "mp3", sample_rate
    )


@app.get("/health")
async def health() -> JSONResponse:
    engine = _active_engine()
    return JSONResponse(
        {
            "status": "ok",
            "service": "mark1-tts-backend",
            "version": APP_VERSION,
            "engine": engine,
            "sample_rate": TARGET_SAMPLE_RATE,
            "ffmpeg_available": bool(shutil.which("ffmpeg")),
            "piper_available": bool(PIPER_MODEL and Path(PIPER_MODEL).exists() and shutil.which(PIPER_BIN)),
        }
    )


@app.get("/voices")
async def list_voices() -> JSONResponse:
    return JSONResponse(
        {
            "default": "pt-br-friendly",
            "voices": [
                {"id": k, "label": v["label"], "edge_voice": v["edge"]}
                for k, v in VOICE_MAP.items()
            ],
        }
    )


@app.post("/tts")
async def synthesize_tts(payload: TTSRequest, request: Request) -> Response:
    _check_auth(request)

    clean_text = " ".join(payload.text.strip().split())
    if not clean_text:
        raise HTTPException(status_code=400, detail="Texto vazio")

    engine = _active_engine()
    sr = payload.sample_rate if payload.sample_rate in (16000, 22050, 24000, 32000, 44100) else TARGET_SAMPLE_RATE

    cache_key = hashlib.sha256(
        f"{engine}|{payload.voice}|{payload.speed:.2f}|{sr}|{clean_text}".encode("utf-8")
    ).hexdigest()
    cache_file = CACHE_DIR / f"{cache_key}.wav"

    t0 = time.perf_counter()
    used_engine = engine
    if cache_file.exists():
        wav_bytes = cache_file.read_bytes()
        cache_hit = True
    else:
        cache_hit = False
        loop = asyncio.get_running_loop()
        try:
            if engine == "piper":
                wav_bytes = await loop.run_in_executor(
                    None, _synthesize_piper, clean_text, payload.speed, sr
                )
            elif engine == "gtts":
                wav_bytes = await loop.run_in_executor(
                    None, _synthesize_gtts, clean_text, payload.speed, sr
                )
            else:
                try:
                    wav_bytes = await _synthesize_edge(clean_text, payload.voice, payload.speed, sr)
                except Exception:
                    # Cloud/GCP IPs may be rejected by Bing WS (403); fallback cleanly to gTTS pt-BR
                    used_engine = "gtts"
                    wav_bytes = await loop.run_in_executor(
                        None, _synthesize_gtts, clean_text, payload.speed, sr
                    )
        except Exception as exc:
            raise HTTPException(status_code=502, detail=f"Erro na sintese TTS ({used_engine}): {exc}") from exc

        try:
            cache_file.write_bytes(wav_bytes)
        except OSError:
            pass

    elapsed_ms = int((time.perf_counter() - t0) * 1000)
    return Response(
        content=wav_bytes,
        media_type="audio/wav",
        headers={
            "X-TTS-Engine": used_engine,
            "X-TTS-Cache": "HIT" if cache_hit else "MISS",
            "X-TTS-Latency-Ms": str(elapsed_ms),
            "X-Audio-Sample-Rate": str(sr),
        },
    )


if __name__ == "__main__":
    import uvicorn

    host = os.getenv("TTS_HOST", "0.0.0.0")
    port = int(os.getenv("TTS_PORT", "5050"))
    uvicorn.run("server:app", host=host, port=port, log_level="info")
