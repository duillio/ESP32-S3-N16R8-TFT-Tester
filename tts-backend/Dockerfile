FROM python:3.12-slim

RUN apt-get update && apt-get install -y --no-install-recommends \
    ffmpeg \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /app
COPY requirements.txt .
RUN pip install --no-cache-dir -r requirements.txt

COPY server.py .

ENV TTS_HOST=0.0.0.0
ENV TTS_PORT=5050
ENV TTS_SAMPLE_RATE=24000
ENV TTS_ENGINE=auto

EXPOSE 5050

CMD ["python", "server.py"]
