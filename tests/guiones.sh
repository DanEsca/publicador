#!/usr/bin/env bash
# Prueba scripts/ con un `gh` y un `subir` de mentira. Uso: guiones.sh <carpeta scripts>
set -euo pipefail
scripts=$(realpath "$1")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
cd "$work"
mkdir bin
export PATH="$work/bin:$PATH" GITHUB_REPOSITORY=alguien/canal WORK="$work" SUBIR="$work/bin/subir"

cat >bin/gh <<'GH'
#!/usr/bin/env bash
printf '%s\n' "$*" >>"$WORK/llamadas"
case "$*" in
  *"releases/assets/11") printf 'el video' ;;
  *"releases/assets/12") printf 'el texto' ;;
  *PATCH*) for arg; do [[ $arg == body=* ]] && printf '%s' "${arg#body=}" >"$WORK/nota"; done; true ;;
  *"--jq .id") echo 77 ;;
  *"/environments/youtube") [[ -s $WORK/entorno.json ]] && cat "$WORK/entorno.json" ;;
  "api repos/alguien/canal/releases/77") cat "$WORK/release.json" ;;
esac
GH
cat >bin/subir <<'SUBIR'
#!/usr/bin/env bash
cp "$WORK/nota" "$WORK/nota-durante" 2>/dev/null
[[ $CODE == 0 ]] && echo '{"url":"https://www.youtube.com/watch?v=abc"}' >"${*: -1}"
exit "$CODE"
SUBIR
chmod +x bin/*

fail() { echo "falló: $*" >&2; exit 1; }
release() { jq -n --argjson draft "$1" --arg body "$2" --argjson assets "$3" '{draft: $draft, body: $body, assets: $assets}' >release.json; }
both='[{"id":11,"name":"video.mp4"},{"id":12,"name":"texto.txt"}]'

release true "" "$both"
bash "$scripts/bajar_borrador.sh" 77 entrada
[[ $(<entrada/video.mp4) == "el video" && $(<entrada/texto.txt) == "el texto" ]] || fail "bajar"

release true "Subido a YouTube: x" "$both"
! bash "$scripts/bajar_borrador.sh" 77 otra 2>/dev/null || fail "aceptó un borrador ya usado"
release false "" "$both"
! bash "$scripts/bajar_borrador.sh" 77 otra 2>/dev/null || fail "aceptó un release público"
release true "" '[{"id":11,"name":"video.mp4"}]'
! bash "$scripts/bajar_borrador.sh" 77 otra 2>/dev/null || fail "aceptó un borrador sin texto"
! bash "$scripts/bajar_borrador.sh" '77/../1' otra 2>/dev/null || fail "aceptó un número raro"

for code in 0 2 3 4 5 6; do
  got=0
  CODE=$code bash "$scripts/publicar.sh" 77 entrada privado || got=$?
  [[ $got == "$code" ]] || fail "código $code"
  grep -q "sin confirmar" nota-durante || fail "no bloqueó antes de subir"
  case $code in
    0) grep -q "watch?v=abc" nota || fail "no anotó el enlace" ;;
    6) grep -q "sin confirmar" nota || fail "no dejó el bloqueo" ;;
    *) [[ ! -s nota ]] || fail "no quitó el bloqueo con $code" ;;
  esac
done

bad_environment() {
  printf '%s' "$1" >entorno.json
  ! bash "$scripts/comprobar_entorno.sh" 2>/dev/null || fail "aceptó un entorno sin aprobación: $1"
}
rule='{"type":"required_reviewers","reviewers":[{"type":"User"}]}'
bad_environment ''
bad_environment '{"can_admins_bypass":false,"protection_rules":[]}'
bad_environment '{"can_admins_bypass":false,"protection_rules":[{"type":"branch_policy"}]}'
bad_environment "{\"can_admins_bypass\":true,\"protection_rules\":[$rule]}"
echo "{\"can_admins_bypass\":false,\"protection_rules\":[$rule]}" >entorno.json
bash "$scripts/comprobar_entorno.sh" >/dev/null || fail "rechazó un entorno con aprobación"

echo x >v.mp4; echo x >t.txt; : >llamadas
CODE=2
export CODE
! bash "$scripts/enviar.sh" alguien/canal v.mp4 t.txt || fail "envió un video con datos malos"
[[ ! -s llamadas ]] || fail "llamó a GitHub antes de revisar"
CODE=0 bash "$scripts/enviar.sh" alguien/canal v.mp4 t.txt publico >/dev/null
grep -q 'inputs\[borrador\]=77 -f inputs\[visibilidad\]=publico' llamadas || fail "no pidió la subida"
echo ok
