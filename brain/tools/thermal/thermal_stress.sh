#!/bin/bash
# Thermal stress test of the brain, the same each time so that cooling can be compared.
#   thermal_stress.sh LABEL [user@host]      writes LABEL.csv and LABEL.txt beside this script
# 60 s as it is, 600 s with every core loaded (nice 19, the app keeps running), 120 s cooling.
# The readings are streamed here, so a power loss on the brain does not lose them.
# throttled bits: 0x1 undervoltage, 0x2 frequency capped, 0x4 throttled, 0x8 soft temperature limit;
# the same shifted by 16: has happened since boot.
set -e
label=${1:?label}; host=${2:-atom@192.168.41.184}; out="$(dirname "$0")/$label"
timeout 900 ssh -o ServerAliveInterval=5 -o ServerAliveCountMax=4 "$host" 'bash -s' > "$out.csv" 2> "$out.txt" <<'R'
sync
fan=$(grep -l pwmfan /sys/class/hwmon/*/name | head -1 | xargs -r dirname)
P=$(systemctl show -p MainPID --value twonk)
echo "seconds,phase,temp_c,arm_mhz,volts,throttled,fan_pwm,fan_rpm,app_restarts"
up(){ cut -d. -f1 /proc/uptime; }   # not the clock: it jumps when the network sets it
t0=$(up)
row(){ s=$(( $(up) - t0 ))
  echo "$s,$1,$(awk '{printf "%.1f",$1/1000}' /sys/class/thermal/thermal_zone0/temp),$(( $(vcgencmd measure_clock arm | cut -d= -f2) / 1000000 )),$(vcgencmd measure_volts | tr -dc 0-9.),$(vcgencmd get_throttled | cut -d= -f2),$(cat $fan/pwm1 2>/dev/null),$(cat $fan/fan1_input 2>/dev/null),$(systemctl show -p NRestarts --value twonk)"; }
phase(){ end=$(( $(up) + $2 )); while [ $(up) -lt $end ]; do row $1; sleep 4.8; done; }
phase before 60
nice -n 19 stress-ng --cpu 4 --cpu-method matrixprod --timeout 600s --metrics-brief >&2 &
phase load 600; wait
phase cooling 120
vcgencmd get_throttled >&2
echo "app pid before $P, after $(systemctl show -p MainPID --value twonk)" >&2
journalctl -u twonk --since "-13min" --no-pager | grep -iE "xrun|underrun|stall|reopen|killed|died|timed out" | tail -8 >&2
true
R
