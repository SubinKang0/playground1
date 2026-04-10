#!/bin/bash
# Read ambient light sensor (CurrentLux) from IORegistry as lid angle proxy
# The lux value changes as you tilt the MacBook lid

PREV_LUX=0
BASE_LUX=""

while true; do
  LUX=$(ioreg -r -c AppleSPUVD6286 -d1 2>/dev/null | grep '"CurrentLux"' | head -1 | sed 's/.*= //')

  if [ -n "$LUX" ]; then
    # Set baseline on first reading
    if [ -z "$BASE_LUX" ]; then
      BASE_LUX=$LUX
      echo "base:$BASE_LUX" >&2
    fi

    # Output: current lux, delta from baseline
    DELTA=$((LUX - BASE_LUX))
    echo "$LUX,$DELTA"
  fi

  sleep 0.05
done
