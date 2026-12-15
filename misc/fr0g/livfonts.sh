#!/bin/sh
# fr0gOS 6.0 Livery fonts (4-2): the squared racing italic from Tom's mock-up, 720p (_s) and 1080p (_l).
cd "$(dirname "$0")/../.."
G=misc/fr0g/livfont.py
F=src/fonts
EXO="${EXO:-/home/claude/google/fonts/ofl/exo2/Exo2-Italic[wght].ttf}"
mk() {   # name cap_720 chars [args...]
    n=$1 c=$2 ch=$3; shift 3
    python3 $G $c fr0g_lv_${n}_s $F/fr0g_lv_${n}_s.c --chars "$ch" "$@"
    python3 $G $(python3 -c "print($c*1.5)") fr0g_lv_${n}_l $F/fr0g_lv_${n}_l.c --chars "$ch" $(echo "$@" | python3 -c "
import sys; a=sys.stdin.read().split(); o=[]
i=0
while i<len(a):
    if a[i]=='--track': o+=[a[i],str(float(a[i+1])*1.5)]; i+=2
    else: o.append(a[i]); i+=1
print(' '.join(o))")
}
# 6.2 Telemetry layout
mk xl 48 "0123456789" --wide 0.78
mk tm 42 "0123456789:" --wide 0.78
mk pc 29 "%" --wide 0.7 --wt 1.1
mk hero 38 "0123456789.V-" --wide 1.2 --wt 1.08   # 6.4 power cluster: the quad cell
mk pv 15 "0123456789.-" --wide 1.2 --wt 1.08      # 6.4: radio / goggle volts
mk lg 24 "0123456789. G-" --wide 1.25 --wt 1.08
mk md 20 "0123456789/°C-+.A" --wide 1.2 --wt 1.08
mk sm 12 "0123456789.:/-+KVA " --wide 1.2 --wt 1.08
mk lab 10.5 "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789/ " --wide 1.35 --wt 1.05 --track 2.6
mk labl 12 "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 -.:/%+" --wide 1.3 --wt 1.05 --track 1.6
mk hdl 9.5 "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789Ø /" --wide 1.35 --wt 1.05 --track 1.3
mk tiny 7.5 "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789Ø°-./:% " --wide 1.35 --wt 1.1 --track 1.3
mk brand 19 "FRØGZEO" --wide 1.3 --wt 1.1
mk fpv 14 "FPV" --wide 1.3 --wt 1.1
mk mode 24 "ABCDEFGHIJKLMNOPRSTUVWXYZ<>/=+*%\$&@| 0123456789" --wide 1.2 --wt 1.05
