#!/usr/bin/env bash
# Guarda el video y su texto, cifrados, en una rama del repositorio y pide la subida.
# No publica nada: la subida espera la aprobación en GitHub.
# Uso: enviar.sh <dueño/repositorio> <video.mp4> <texto.txt> [privado|oculto|publico] ["AAAA-MM-DD HH:MM"]
# Con la hora, que es de Bogotá, sube en privado y YouTube lo pasa solo a público.
set -euo pipefail
repo=$1 video=$2 text=$3 privacy=${4:-privado} at=${5:-}
subir=${SUBIR:-build/subir}
remote=${REMOTO:-https://github.com/$repo}

"$subir" revisar "$video" "$text" --visibilidad "$privacy" ${at:+--publicar-a "$at"}  # si algo está mal, se detiene aquí

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
cp "$video" "$work/video.mp4"
cp "$text" "$work/texto.txt"

# El repositorio es público: sin la clave, que solo viaja en el pedido, el video no se puede ver.
CLAVE=$(openssl rand -hex 32)
export CLAVE
git init -q "$work/rama"
tar -c -C "$work" video.mp4 texto.txt |
  openssl enc -aes-256-ctr -pbkdf2 -pass env:CLAVE -out "$work/rama/paquete.enc"

branch=borrador-$(date -u +%Y%m%d-%H%M%S)
git -C "$work/rama" add paquete.enc
git -C "$work/rama" -c user.name=subidor -c user.email=subidor@example.invalid commit -q -m "Borrador cifrado"
git -C "$work/rama" push -q "$remote" "HEAD:refs/heads/$branch"

jq -n --arg borrador "$branch" --arg visibilidad "$privacy" --arg publicar_a "$at" \
  '{ref: "main", inputs: {borrador: $borrador, visibilidad: $visibilidad, publicar_a: $publicar_a, clave: env.CLAVE}}' |
  gh api -X POST "repos/$repo/actions/workflows/publicar.yml/dispatches" --input - --silent
echo "$branch enviado. Falta la aprobación: https://github.com/$repo/actions"
