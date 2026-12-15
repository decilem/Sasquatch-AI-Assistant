import asyncio
import json
import os
import subprocess
import tempfile
import time
from pathlib import Path

import edge_tts
import numpy as np
import sherpa_onnx
from fastapi import FastAPI, WebSocket, WebSocketDisconnect
from pydantic import BaseModel

app = FastAPI(title="HomeLab Generic Voice Hub", version="1.0.0")

MODEL_DIR = Path(os.getenv("SENSEVOICE_MODEL_DIR", "/models/sherpa-onnx-sense-voice-zh-en-ja-ko-yue-2024-07-17"))
BRAIN_SCRIPT = os.getenv("BRAIN_SCRIPT", "/app/voice-hub/brain.mjs")
TTS_VOICE_ZH = os.getenv("TTS_VOICE_ZH", "zh-CN-XiaoyiNeural")
TTS_VOICE_EN = os.getenv("TTS_VOICE_EN", "en-US-AnaNeural")

recognizer = None


def load_asr():
    global recognizer
    if recognizer is not None:
        return recognizer
    model_file = MODEL_DIR / "model.int8.onnx"
    if not model_file.exists():
        model_file = MODEL_DIR / "model.onnx"
    tokens_file = MODEL_DIR / "tokens.txt"
    if not model_file.exists() or not tokens_file.exists():
        raise RuntimeError(f"SenseVoice model not found in {MODEL_DIR}")
    recognizer = sherpa_onnx.OfflineRecognizer.from_sense_voice(
        model=str(model_file),
        tokens=str(tokens_file),
        num_threads=int(os.getenv("ASR_THREADS", "4")),
        use_itn=True,
        debug=False,
    )
    return recognizer


@app.on_event("startup")
async def startup_event():
    loop = asyncio.get_running_loop()
    await loop.run_in_executor(None, load_asr)


def transcribe_pcm16(pcm_bytes: bytes, sample_rate: int = 16000) -> str:
    if not pcm_bytes or len(pcm_bytes) < 3200:
        return ""
    rec = load_asr()
    samples = np.frombuffer(pcm_bytes, dtype=np.int16).astype(np.float32) / 32768.0
    stream = rec.create_stream()
    stream.accept_waveform(sample_rate, samples)
    rec.decode_stream(stream)
    return (stream.result.text or "").strip()


async def ask_brain(app_id: str, query: str) -> dict:
    proc = await asyncio.create_subprocess_exec(
        "node",
        BRAIN_SCRIPT,
        app_id,
        query,
        stdout=asyncio.subprocess.PIPE,
        stderr=asyncio.subprocess.PIPE,
    )
    stdout, stderr = await proc.communicate()
    if proc.returncode != 0:
        raise RuntimeError(f"brain.mjs failed: {stderr.decode('utf-8', 'ignore')}")
    return json.loads(stdout.decode("utf-8"))


async def synthesize_pcm16(text: str, language: str = "zh", sample_rate: int = 16000) -> bytes:
    voice = TTS_VOICE_ZH if language == "zh" else TTS_VOICE_EN
    communicate = edge_tts.Communicate(text, voice, rate="+5%")
    mp3_chunks = bytearray()
    async for chunk in communicate.stream():
        if chunk["type"] == "audio":
            mp3_chunks.extend(chunk["data"])
    if not mp3_chunks:
        return b""

    proc = await asyncio.create_subprocess_exec(
        "ffmpeg",
        "-hide_banner",
        "-loglevel",
        "error",
        "-f",
        "mp3",
        "-i",
        "pipe:0",
        "-ar",
        str(sample_rate),
        "-ac",
        "1",
        "-f",
        "s16le",
        "pipe:1",
        stdin=asyncio.subprocess.PIPE,
        stdout=asyncio.subprocess.PIPE,
        stderr=asyncio.subprocess.PIPE,
    )
    pcm_out, err = await proc.communicate(bytes(mp3_chunks))
    if proc.returncode != 0:
        raise RuntimeError(f"ffmpeg failed: {err.decode('utf-8', 'ignore')}")
    return pcm_out


class AskRequest(BaseModel):
    app_id: str = "sasquatch"
    query: str


@app.get("/health")
async def health():
    return {
        "status": "ok",
        "asr_ready": recognizer is not None,
        "apps": ["sasquatch", "general"],
    }


@app.post("/api/ask")
async def api_ask(req: AskRequest):
    t0 = time.monotonic()
    res = await ask_brain(req.app_id, req.query)
    res["latency_ms"] = int((time.monotonic() - t0) * 1000)
    return res


@app.websocket("/ws")
async def ws_voice(ws: WebSocket):
    await ws.accept()
    app_id = "sasquatch"
    sample_rate = 16000
    tts_rate = 16000
    audio_buf = bytearray()

    try:
        while True:
            msg = await ws.receive()
            if msg["type"] == "websocket.disconnect":
                break
            if msg.get("bytes") is not None:
                # Cap single utterance at ~15 seconds of 16kHz 16-bit PCM (480KB)
                if len(audio_buf) < 480000:
                    audio_buf.extend(msg["bytes"])
            elif msg.get("text") is not None:
                data = json.loads(msg["text"])
                mtype = data.get("type")
                if mtype == "start":
                    app_id = data.get("app_id", "sasquatch")
                    sample_rate = int(data.get("sample_rate", 16000))
                    tts_rate = int(data.get("tts_rate", 16000))
                    audio_buf.clear()
                    await ws.send_json({"type": "ready"})
                elif mtype == "end":
                    t0 = time.monotonic()
                    loop = asyncio.get_running_loop()
                    pcm_copy = bytes(audio_buf)
                    audio_buf.clear()
                    text = await loop.run_in_executor(None, transcribe_pcm16, pcm_copy, sample_rate)
                    asr_ms = int((time.monotonic() - t0) * 1000)
                    await ws.send_json({"type": "asr", "text": text, "asr_ms": asr_ms})

                    if not text:
                        await ws.send_json(
                            {
                                "type": "answer",
                                "text": "我没听清，你可以再说一遍吗？",
                                "source": "asr_empty",
                            }
                        )
                        await ws.send_json({"type": "tts_end"})
                        continue

                    t1 = time.monotonic()
                    ans = await ask_brain(app_id, text)
                    llm_ms = int((time.monotonic() - t1) * 1000)
                    await ws.send_json(
                        {
                            "type": "answer",
                            "text": ans["text"],
                            "source": ans.get("source", ""),
                            "llm_ms": llm_ms,
                        }
                    )

                    try:
                        pcm_audio = await synthesize_pcm16(ans["text"], ans.get("language", "zh"), tts_rate)
                        # Stream in 4096-byte chunks (~128ms at 16kHz 16-bit mono)
                        await ws.send_json({"type": "tts_start", "sample_rate": tts_rate, "bytes": len(pcm_audio)})
                        chunk_size = 4096
                        for i in range(0, len(pcm_audio), chunk_size):
                            await ws.send_bytes(pcm_audio[i : i + chunk_size])
                    except Exception as e:
                        await ws.send_json({"type": "tts_error", "error": str(e)})
                    finally:
                        await ws.send_json({"type": "tts_end"})
                elif mtype == "text_ask":
                    # Direct text query (useful for testing or text-only apps)
                    q = data.get("text", "")
                    ans = await ask_brain(data.get("app_id", app_id), q)
                    await ws.send_json({"type": "answer", "text": ans["text"], "source": ans.get("source", "")})
                    await ws.send_json({"type": "tts_end"})
    except WebSocketDisconnect:
        pass
