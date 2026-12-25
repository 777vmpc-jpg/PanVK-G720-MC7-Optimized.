#!/data/data/com.termux/files/usr/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Teste da GPU do celular, no Termux. Nao mexe em nada do jogo nem do sistema: usa so a pasta ~/mc7teste.
export PATH="$PATH:/system/bin"; unset LD_PRELOAD
a="$(cd "$(dirname "$0")" && pwd)/$(basename "$0")"
cd "$HOME" || exit 1
if [ "$(uname -m)" != aarch64 ]; then echo "Este teste e so para celular de 64 bits."; exit 1; fi
rm -rf "$HOME/mc7teste"; mkdir -p "$HOME/mc7teste" || exit 1
n=$(grep -an '^__DADOS__$' "$a" | head -1 | cut -d: -f1)
tail -n +$((n+1)) "$a" | tar xzf - -C "$HOME" || { echo "Arquivo incompleto: baixe de novo."; exit 1; }
cd "$HOME/mc7teste" && chmod +x bench || exit 1
: > saida.txt
echo "Teste MC7 numero 2: uns 2 minutos. Deixe a tela ligada e o jogo fechado."
(n=0; v=0
 while [ "$v" -lt 25 ]; do ./bench . "$n" > parte.txt 2>&1; r=$?; cat parte.txt >> saida.txt
  [ $r = 0 ] && break; f=$(grep -a '^FALHOU ' parte.txt | tail -1 | cut -d' ' -f2)
  [ -n "$f" ] || f=$(grep -aE '^[0-9]+ ' parte.txt | tail -1 | cut -d' ' -f1)
  [ -n "$f" ] || { echo "parou sem dizer onde, codigo $r" >> saida.txt; break; }
  n=$((f+1)); v=$((v+1)); sleep 2; done; exit $r) & p=$!
while kill -0 $p 2>/dev/null; do printf '\r%s linhas prontas ' "$(cat saida.txt parte.txt 2>/dev/null | wc -l)"; sleep 1; done; wait $p; r=$?
{ echo; echo "codigo $r"; echo "$(getprop ro.product.model) Android $(getprop ro.build.version.release)"
  for c in /sys/devices/system/cpu/cpufreq/policy*; do echo "$(basename "$c") max $(cat "$c/scaling_max_freq" 2>/dev/null) de $(cat "$c/cpuinfo_max_freq" 2>/dev/null)"; done
  grep -E 'MemTotal|MemAvailable|SwapTotal|SwapFree' /proc/meminfo; } >> saida.txt 2>/dev/null
echo; grep -aE '^GPU|^ERRO|^FALHOU|^parte|^parou|^codigo' saida.txt
d="$(dirname "$a")"; if cp saida.txt "$d/mc7-resultado2.txt" 2>/dev/null; then echo; echo "PRONTO. Me mande o arquivo mc7-resultado2.txt, que ficou em Downloads."
else echo; echo "PRONTO, mas nao consegui gravar em Downloads. O resultado esta em $HOME/mc7teste/saida.txt"; fi
exit 0
__DADOS__
