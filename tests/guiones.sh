#!/usr/bin/env bash
# Prueba scripts/ con un `gh` y un `subir` de mentira. Uso: guiones.sh <carpeta scripts>
# shellcheck disable=SC2015  # `fail` termina el programa, así que A && B || fail es seguro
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
  *"/environments/youtube") [[ -s $WORK/entorno.json ]] && cat "$WORK/entorno.json" ;;
  "api repos/alguien/canal/git/ref/heads/"*) git -C "$WORK/remoto" rev-parse "refs/heads/$(basename "$2")" ;;
  "api -X DELETE "*) git -C "$WORK/remoto" update-ref -d "refs/heads/$(basename "$4")" ;;
  "api -X POST repos/alguien/canal/git/refs "*) git -C "$WORK/remoto" update-ref "${6#ref=}" "${8#sha=}" ;;
  *dispatches*) cat >"$WORK/pedido.json" ;;
  *) echo "llamada inesperada: $*" >&2; exit 1 ;;
esac
GH
cat >bin/subir <<'SUBIR'
#!/usr/bin/env bash
printf '<%s>' "${@:4}" >"$WORK/opciones"  # entre < > se ve si un espacio partió un valor en dos
[[ $1 == publicar ]] && git -C "$WORK/remoto" branch --list 'borrador-*' >"$WORK/ramas-durante"
exit "$CODE"
SUBIR
chmod +x bin/*
git init -q --bare remoto

fail() { echo "falló: $*" >&2; exit 1; }
branches() { git -C remoto branch --list 'borrador-*'; }

echo 'el video' >v.mp4
echo 'el texto' >t.txt
export REMOTO="$work/remoto" CODE=2
! bash "$scripts/enviar.sh" alguien/canal v.mp4 t.txt || fail "envió un video con datos malos"
[[ ! -e llamadas && -z $(branches) ]] || fail "llamó a GitHub antes de revisar"

CODE=0 bash "$scripts/enviar.sh" alguien/canal v.mp4 t.txt publico >salida
branch=$(jq -r .inputs.borrador pedido.json)
key=$(jq -r .inputs.clave pedido.json)
[[ $(jq -r '.ref + " " + .inputs.visibilidad' pedido.json) == "main publico" ]] || fail "pidió mal la subida"
[[ $(jq -r .inputs.publicar_a pedido.json) == "" && $(<opciones) == "<--visibilidad><publico>" ]] || fail "programó sin que se lo pidieran"
[[ ${#key} == 64 ]] && ! grep -rqF "$key" salida llamadas || fail "mostró la clave"
[[ $(git -C remoto ls-tree --name-only "$branch") == paquete.enc ]] || fail "subió algo más que el paquete"
! git -C remoto show "$branch:paquete.enc" | grep -aqE 'el video|el texto|v\.mp4|video\.mp4' || fail "el paquete no está cifrado"

git clone -q remoto copia 2>/dev/null
cd copia
export GITHUB_EVENT_PATH="$work/pedido.json"
[[ $(bash "$scripts/abrir_borrador.sh" "$branch" entrada) == "::add-mask::$key" ]] || fail "abrir"
cmp entrada/video.mp4 ../v.mp4 && cmp entrada/texto.txt ../t.txt || fail "el paquete cambió"
jq '.inputs.clave = "otra"' ../pedido.json >../malo.json
! GITHUB_EVENT_PATH="$work/malo.json" bash "$scripts/abrir_borrador.sh" "$branch" otra >/dev/null 2>&1 || fail "abrió con otra clave"
! bash "$scripts/abrir_borrador.sh" main otra >/dev/null 2>&1 || fail "aceptó una rama rara"

for code in 2 3 4 5 6; do
  got=0
  CODE=$code bash "$scripts/publicar.sh" "$branch" entrada privado || got=$?
  [[ $got == "$code" ]] || fail "código $code"
  [[ ! -s $work/ramas-durante ]] || fail "no quitó el borrador antes de subir"
  cd "$work"
  if [[ $code == 6 ]]; then [[ -z $(branches) ]] || fail "dejó repetir una subida en duda"
  else [[ -n $(branches) ]] || fail "perdió el borrador con $code"; fi
  cd copia
done
! bash "$scripts/abrir_borrador.sh" "$branch" otra >/dev/null 2>&1 || fail "abrió un borrador ya usado"
! CODE=0 bash "$scripts/publicar.sh" "$branch" entrada privado 2>/dev/null || fail "subió sin borrador"
cd "$work"
[[ $(<opciones) == "<--visibilidad><privado>" ]] || fail "programó sin que se lo pidieran"

rm pedido.json
sleep 1  # el nombre de la rama lleva los segundos
CODE=0 bash "$scripts/enviar.sh" alguien/canal v.mp4 t.txt privado "2026-12-30 08:00" >salida
with_time="<--visibilidad><privado><--publicar-a><2026-12-30 08:00>"
[[ $(jq -r '.inputs.visibilidad + " " + .inputs.publicar_a' pedido.json) == "privado 2026-12-30 08:00" ]] || fail "perdió la hora"
[[ $(<opciones) == "$with_time" ]] || fail "revisó sin la hora"
branch=$(jq -r .inputs.borrador pedido.json)
rm opciones
CODE=0 bash "$scripts/publicar.sh" "$branch" entrada privado "2026-12-30 08:00"
[[ $(<opciones) == "$with_time" ]] || fail "subió sin la hora"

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

echo ok
