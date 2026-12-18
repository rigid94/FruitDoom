# Every Phase 1 level, 30 seconds (1050 tics) of made-up input each, in parallel, under ASan + UBSan. Then the demos twice.
out=build/levels-out; rm -rf $out; mkdir -p $out
fail=0
for e in 1 2 3 4; do for m in 1 2 3 4 5 6 7 8 9; do
  echo "$e $m"
done; done | xargs -P 12 -n 2 sh -c 'mkdir -p '$out'/E$0M$1 && build/levels freedoom/freedoom1.wad '$out'/E$0M$1 $0 $1 1050 7 > '$out'/E$0M$1.txt 2>&1; tail -1 '$out'/E$0M$1.txt'
n=$(cat $out/E*.txt | grep -c " ok level")
echo "levels ok: $n of 36"
for d in demo1 demo2 demo3 demo4; do
  mkdir -p $out/$d
  a=$(build/levels freedoom/freedoom1.wad $out/$d d $d 4000 | tail -1); b=$(build/levels freedoom/freedoom1.wad $out/$d d $d 4000 | tail -1)
  # the same sound and final picture both times (demo4: one frame of the screen wipe at its end may differ)
  echo "$a"; [ "${a##* state }" = "${b##* state }" ] && echo "$d same both times" || { echo "$d DIFFERS: $b"; fail=1; }
done
[ "$n" = 36 ] && [ $fail = 0 ]
