#!/usr/bin/env bash
set -euo pipefail

# Carrega câmera virtual /dev/video10 se ainda não existir
if [[ ! -e /dev/video10 ]]; then
    echo "[InfinixCam] Carregando v4l2loopback em /dev/video10..."
    sudo modprobe v4l2loopback exclusive_caps=1 video_nr=10 card_label="InfinixCam"
    sudo chmod 666 /dev/video10
fi

echo "[InfinixCam] Iniciando stream 1080p + flash (torch) da câmera traseira do Infinix Note 30 5G -> /dev/video10"
exec scrcpy \
    --video-source=camera \
    --camera-size=1920x1080 \
    --video-bit-rate=20M \
    --camera-facing=back \
    --camera-torch \
    --no-audio \
    --v4l2-sink=/dev/video10 \
    --no-window
