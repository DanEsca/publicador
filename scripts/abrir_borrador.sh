#!/usr/bin/env bash
# Trae un borrador, que es una rama con un solo archivo cifrado, y saca video.mp4 y texto.txt.
# Uso: abrir_borrador.sh <rama> <carpeta>     La clave se lee del pedido de GitHub.
set -euo pipefail
branch=$1 folder=$2
[[ $branch =~ ^borrador-[0-9]{8}-[0-9]{6}$ ]] || { echo "Error: ese nombre de borrador no es válido" >&2; exit 2; }

CLAVE=$(jq -r '.inputs.clave // ""' "$GITHUB_EVENT_PATH")
[[ -n $CLAVE ]] || { echo "Error: falta la clave del borrador" >&2; exit 2; }
echo "::add-mask::$CLAVE"  # GitHub la tapa si apareciera en el registro, que es público
export CLAVE

git fetch -q --depth 1 origin "refs/heads/$branch" 2>/dev/null || {
  echo "Error: no existe $branch: ya se subió, o quedó en duda (mirar en YouTube Studio)" >&2
  exit 2
}
mkdir -p "$folder"
git show FETCH_HEAD:paquete.enc |
  openssl enc -d -aes-256-ctr -pbkdf2 -pass env:CLAVE |
  tar -x -C "$folder" video.mp4 texto.txt || { echo "Error: la clave no abre el borrador" >&2; exit 2; }
