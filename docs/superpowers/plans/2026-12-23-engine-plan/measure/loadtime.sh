#!/bin/bash
# usage: loadtime.sh LABEL [N] [OUT]: N interleaved runs (default 3) of the NTUT and StartLab load
# loops (20 warps each); prints the milliseconds an NTUT round trip takes. Run from the repo root,
# on an otherwise idle machine.
HERE=$(cd "$(dirname "$0")" && pwd)
label=$1; n=${2:-3}; out=${3:-loadtime}
for i in $(seq 1 $n); do
  t0=$(date +%s.%N); ./build/RPGEngine --script $HERE/load_ntut.play --hidden --out $out/${label}_ntut_$i > /dev/null 2>&1; c1=$?; t1=$(date +%s.%N)
  ./build/RPGEngine --script $HERE/load_startlab.play --hidden --out $out/${label}_sl_$i > /dev/null 2>&1; c2=$?; t2=$(date +%s.%N)
  python -c "a=$t1-$t0; b=$t2-$t1; print('$label run $i: ntut %.2f s, startlab %.2f s, round trip %.0f ms (exit $c1 $c2)' % (a, b, (a-b)/20*1000))"
done
