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
echo "Teste MC7: uns 1 a 2 minutos. Deixe a tela ligada e o jogo fechado."
./bench . 20 > saida.txt 2>&1 & p=$!
while kill -0 $p 2>/dev/null; do printf '\r%s linhas prontas ' "$(wc -l < saida.txt)"; sleep 2; done; wait $p; r=$?
{ echo; echo "codigo $r"; echo "$(getprop ro.product.model) Android $(getprop ro.build.version.release)"
  for c in /sys/devices/system/cpu/cpufreq/policy*; do echo "$(basename "$c") max $(cat "$c/scaling_max_freq" 2>/dev/null) de $(cat "$c/cpuinfo_max_freq" 2>/dev/null)"; done
  grep -E 'MemTotal|MemAvailable|SwapTotal|SwapFree' /proc/meminfo; } >> saida.txt 2>/dev/null
echo; grep -E '^GPU|^ERRO|^medidos|^carga|^ +[0-9]+ s:|^codigo' saida.txt
d="$(dirname "$a")"; if cp saida.txt "$d/mc7-resultado.txt" 2>/dev/null; then echo; echo "PRONTO. Me mande o arquivo mc7-resultado.txt, que ficou em Downloads."
else echo; echo "PRONTO, mas nao consegui gravar em Downloads. O resultado esta em $HOME/mc7teste/saida.txt"; fi
exit 0
__DADOS__
