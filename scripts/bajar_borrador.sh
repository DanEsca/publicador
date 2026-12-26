#!/usr/bin/env bash
# Baja video.mp4 y texto.txt de un borrador (draft release) del repositorio.
# Uso: bajar_borrador.sh <número del borrador> <carpeta>
set -euo pipefail
id=$1 folder=$2
[[ $id =~ ^[0-9]+$ ]] || { echo "Error: el borrador se indica con su número" >&2; exit 2; }
release="repos/$GITHUB_REPOSITORY/releases/$id"
json=$(gh api "$release")

[[ $(jq -r .draft <<<"$json") == true ]] || { echo "Error: ese release ya es público; se esperaba un borrador" >&2; exit 2; }
# publicar.sh deja una nota en el borrador. Si hay nota, ese video ya se subió o quedó en duda.
note=$(jq -r '.body // ""' <<<"$json")
[[ -z $note ]] || { echo "Error: este borrador ya se usó: $note" >&2; exit 2; }

mkdir -p "$folder"
for name in video.mp4 texto.txt; do
  asset=$(jq -r --arg name "$name" '[.assets[] | select(.name == $name) | .id] | if length == 1 then .[0] else empty end' <<<"$json")
  [[ -n $asset ]] || { echo "Error: el borrador no tiene $name" >&2; exit 2; }
  gh api -H 'Accept: application/octet-stream' "repos/$GITHUB_REPOSITORY/releases/assets/$asset" >"$folder/$name"
done
