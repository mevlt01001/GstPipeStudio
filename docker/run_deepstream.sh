#!/usr/bin/env bash
# ==============================================================================
# NVIDIA DeepStream + Triton + PipelineStudioGUI (v0.3.0) Başlatıcı
# GPU: GTX 1650 Ti | X11 Ekran Aktarımı | Otomatik GstPipeStudio v0.3.0 Kurulumu
# ==============================================================================
set -e

DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
WORKSPACE="$(cd "${DIR}/../.." && pwd)"

# X11 Display yetkisi
xhost +local:docker >/dev/null 2>&1 || true

DEEPSTREAM_IMAGE="${DEEPSTREAM_IMAGE:-nvcr.io/nvidia/deepstream:6.4-gc-triton-devel}"
DEB_PACKAGE="/workspace/PipelineStudioGUI/packages/GstPipeStudio-22.04-x86_64.deb"

echo "=================================================================="
echo " NVIDIA DeepStream + Triton Ortamı Başlatılıyor..."
echo " GstPipeStudio v0.3.0 yükleniyor ve ekranınızda açılıyor."
echo "=================================================================="

CMD="
# Mevcut sürümü kontrol et veya v0.3.0 paketini kur
CURRENT_VER=\$(dpkg-query -W -f='\${Version}' gstpipestudio 2>/dev/null || echo 'none')
if [ \"\$CURRENT_VER\" != '0.3.0' ]; then
    echo \"GstPipeStudio v0.3.0 kuruluyor (Mevcut: \$CURRENT_VER)...\"
    apt-get update -qq && apt-get install -y -qq $DEB_PACKAGE >/dev/null 2>&1
fi

echo 'GstPipeStudio v0.3.0 başlatılıyor...'
export QT_QPA_PLATFORM=xcb
exec gstpipestudio \"\$@\"
"

docker run --gpus all -it --rm \
  --net=host \
  --ipc=host \
  -e DISPLAY="${DISPLAY:-:0}" \
  -v /tmp/.X11-unix:/tmp/.X11-unix \
  -v "${WORKSPACE}":/workspace \
  -w /workspace/PipelineStudioGUI \
  --entrypoint /bin/bash \
  "$DEEPSTREAM_IMAGE" \
  -c "$CMD"
