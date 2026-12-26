#!/usr/bin/env bash
# Guarda el video y su texto en un borrador del repositorio y pide la subida.
# No publica nada: la subida espera la aprobación en GitHub.
# Uso: enviar.sh <dueño/repositorio> <video.mp4> <texto.txt> [privado|oculto|publico]
set -euo pipefail
repo=$1 video=$2 text=$3 privacy=${4:-privado}
subir=${SUBIR:-build/subir}

"$subir" revisar "$video" "$text" --visibilidad "$privacy"  # si algo está mal, se detiene aquí

id=$(gh api -X POST "repos/$repo/releases" -f tag_name="video-$(date -u +%Y%m%d-%H%M%S)" \
  -f name="$(basename "$video")" -F draft=true --jq .id)
upload="https://uploads.github.com/repos/$repo/releases/$id/assets"
gh api -X POST "$upload?name=video.mp4" -H 'Content-Type: video/mp4' --input "$video" --silent
gh api -X POST "$upload?name=texto.txt" -H 'Content-Type: text/plain; charset=utf-8' --input "$text" --silent
gh api -X POST "repos/$repo/actions/workflows/publicar.yml/dispatches" \
  -f ref=main -f "inputs[borrador]=$id" -f "inputs[visibilidad]=$privacy"
echo "Borrador $id enviado. Falta la aprobación: https://github.com/$repo/actions"
