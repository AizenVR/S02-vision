#!/system/bin/sh
# Optional one-time copy of the previous encrypted profiles. Never overwrites.
set -eu
old=/sdcard/Aizen.wqz
new=/sdcard/AL-Configs
[ -d "$old" ] || { printf '%s\n' 'Nenhuma pasta antiga encontrada.'; exit 0; }
mkdir -p "$new"
for src in "$old"/*.json; do
    [ -f "$src" ] || continue
    [ ! -L "$src" ] || continue
    name=${src##*/}
    dest="$new/$name"
    if [ -e "$dest" ]; then
        printf 'Ignorado (ja existe): %s\n' "$name"
    elif cp "$src" "$dest"; then
        printf 'Copiado: %s\n' "$name"
    else
        printf 'Falha ao copiar: %s\n' "$name" >&2
    fi
done
printf '%s\n' 'Perfis antigos preservados; as copias usam a mesma chave deste aparelho.'
