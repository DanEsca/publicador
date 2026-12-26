#!/usr/bin/env bash
# Sube el video del borrador y deja anotado el resultado, para no subirlo dos veces.
# Uso: publicar.sh <número del borrador> <carpeta> <privado|oculto|publico>
set -euo pipefail
id=$1 folder=$2 privacy=$3
subir=${SUBIR:-build/subir}

note() { gh api -X PATCH "repos/$GITHUB_REPOSITORY/releases/$id" -f body="$1" >/dev/null; }

# La nota va antes de empezar: si la máquina se apaga a mitad de camino, el borrador queda bloqueado.
note "Subida sin confirmar: mirar en YouTube Studio si el video está antes de repetir."
code=0
"$subir" publicar "$folder/video.mp4" "$folder/texto.txt" --visibilidad "$privacy" --resultado "$folder/resultado.json" || code=$?

case $code in
  0) note "Subido a YouTube: $(jq -r .url "$folder/resultado.json")" ;;
  2 | 3 | 4 | 5) note "" ;;  # se sabe que no se subió: se puede repetir
esac
exit "$code"
