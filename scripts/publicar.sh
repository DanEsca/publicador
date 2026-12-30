#!/usr/bin/env bash
# Sube el video y borra el borrador, para no subirlo dos veces.
# Uso: publicar.sh <rama del borrador> <carpeta> <privado|oculto|publico> ["AAAA-MM-DD HH:MM", hora de Bogotá]
set -euo pipefail
branch=$1 folder=$2 privacy=$3 at=${4:-}
subir=${SUBIR:-build/subir}
refs="repos/$GITHUB_REPOSITORY/git/refs"

# El borrador se borra antes de empezar: si la máquina se apaga a mitad de camino, nadie lo repite a ciegas.
commit=$(gh api "repos/$GITHUB_REPOSITORY/git/ref/heads/$branch" --jq .object.sha)
gh api -X DELETE "$refs/heads/$branch" --silent

code=0
"$subir" publicar "$folder/video.mp4" "$folder/texto.txt" --visibilidad "$privacy" ${at:+--publicar-a "$at"} || code=$?

case $code in
  2 | 3 | 4 | 5)  # se sabe que no se subió: el borrador vuelve y se puede repetir
    gh api -X POST "$refs" -f ref="refs/heads/$branch" -f sha="$commit" --silent ;;
esac
exit "$code"
