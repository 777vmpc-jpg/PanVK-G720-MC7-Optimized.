#!/system/bin/sh
# Read-only MediaTek Mali telemetry. Run explicitly in a root terminal.
# Usage: sh mc7-root-clocks.sh [seconds, default 180]
[ "$(id -u)" = 0 ] || { echo "Execute com su em um terminal."; exit 1; }
duration=${1:-180}
case "$duration" in ''|*[!0-9]*) exit 2;; esac
[ "$duration" -ge 1 ] && [ "$duration" -le 1800 ] || exit 2
umask 077
out="/sdcard/Download/MC7-clocks-$(date +%Y%m%d-%H%M%S)-$$.txt"
set -C
exec 3>"$out" || exit 1
set +C
echo "Log: $out"
read_node() {
    [ -f "$1" ] || return
    printf '%s: ' "$1" >&3
    cat "$1" >&3 2>/dev/null || echo 'unavailable' >&3
}
{
    echo 'MC7 root clock telemetry; read only; devfreq Hz, cpufreq kHz, vendor fields raw'
    date
    for d in /sys/class/devfreq/*mali* /sys/class/misc/mali0/device/devfreq/*mali*; do
        [ -d "$d" ] || continue
        for f in available_frequencies governor available_governors; do read_node "$d/$f"; done
    done
    for f in /proc/gpufreqv2/gpufreq_status /proc/gpufreqv2/gpufreq_opp_table /proc/gpufreq/gpufreq_opp_dump; do read_node "$f"; done
} >&3
i=0
while [ "$i" -lt "$duration" ]; do
    echo "sample=$i timestamp=$(date +%s)" >&3
    for d in /sys/class/devfreq/*mali* /sys/class/misc/mali0/device/devfreq/*mali*; do
        [ -d "$d" ] || continue
        for f in cur_freq min_freq max_freq; do read_node "$d/$f"; done
    done
    for f in /sys/kernel/ged/hal/current_freqency /sys/kernel/ged/hal/gpu_utilization /proc/gpufreqv2/gpufreq_status /sys/class/power_supply/battery/temp; do read_node "$f"; done
    for d in /sys/devices/system/cpu/cpufreq/policy*; do
        [ -d "$d" ] || continue
        for f in scaling_cur_freq scaling_max_freq; do read_node "$d/$f"; done
    done
    sleep 1
    i=$((i+1))
done
echo 'complete' >&3
echo "Concluido: $out"
