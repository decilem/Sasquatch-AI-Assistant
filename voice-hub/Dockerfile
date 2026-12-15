FROM python:3.11-slim-bookworm

ENV PYTHONDONTWRITEBYTECODE=1 \
    PYTHONUNBUFFERED=1 \
    SENSEVOICE_MODEL_DIR=/models/sherpa-onnx-sense-voice-zh-en-ja-ko-yue-2024-07-17

RUN apt-get update && apt-get install -y --no-install-recommends \
      curl ca-certificates ffmpeg bzip2 nodejs \
    && rm -rf /var/lib/apt/lists/*

RUN pip install --no-cache-dir \
      fastapi==0.115.6 \
      uvicorn[standard]==0.34.0 \
      sherpa-onnx==1.12.40 \
      numpy==1.26.4 \
      edge-tts==7.0.0

RUN mkdir -p /models && \
    curl -fsSL https://github.com/k2-fsa/sherpa-onnx/releases/download/asr-models/sherpa-onnx-sense-voice-zh-en-ja-ko-yue-2024-07-17.tar.bz2 \
    | tar -xjf - -C /models && \
    rm -f /models/sherpa-onnx-sense-voice-zh-en-ja-ko-yue-2024-07-17/model.onnx

WORKDIR /app
EXPOSE 8790
CMD ["uvicorn", "server:app", "--app-dir", "/app/voice-hub", "--host", "0.0.0.0", "--port", "8790"]
