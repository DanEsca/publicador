#!/usr/bin/env bash
# Se detiene si el entorno `youtube` no exige que una persona apruebe. GitHub crea los entornos
# que faltan sin ninguna protección, así que un nombre mal escrito dejaría pasar todo.
set -euo pipefail
json=$(gh api "repos/$GITHUB_REPOSITORY/environments/youtube") || {
  echo "Error: no existe el entorno youtube (CONECTAR-CUENTA.md, parte 1)" >&2
  exit 1
}
jq -r '"Reglas: \([.protection_rules[]?.type] | join(", ")). Los administradores pueden saltárselas: \(.can_admins_bypass)"' <<<"$json"
reviewers=$(jq '[.protection_rules[]? | select(.type == "required_reviewers") | .reviewers[]?] | length' <<<"$json")
if [[ $reviewers == 0 ]]; then
  echo "Error: el entorno youtube no pide aprobación: falta marcar Required reviewers" >&2
  exit 1
fi
if [[ $(jq -r .can_admins_bypass <<<"$json") != false ]]; then
  echo "Error: el entorno youtube deja saltarse la aprobación: falta desmarcar Allow administrators to bypass" >&2
  exit 1
fi
names=$(jq -r '[.protection_rules[]? | select(.type == "required_reviewers") | .reviewers[]?.reviewer | .login // .slug] | join(", ")' <<<"$json")
echo "El entorno youtube exige aprobación de: $names"
