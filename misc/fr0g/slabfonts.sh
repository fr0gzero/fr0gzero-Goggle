#!/bin/sh
# fr0gOS 5.4 Slab theme fonts (4-1), 1080p (_l) and 720p (_s). Anton (OFL) for numbers and words, Roboto (OFL)
# thin and squeezed for the tall units, Poppins Bold for the fr0gOS mark.
cd "$(dirname "$0")/../.."
ANTON=/usr/share/fonts/truetype/google-fonts/ofl/anton/Anton-Regular.ttf
ROBOTO="/usr/share/fonts/truetype/google-fonts/ofl/roboto/Roboto[wdth,wght].ttf"
POP=/usr/share/fonts/truetype/google-fonts/Poppins-Bold.ttf
G=misc/fr0g/slabgen.py
F=src/fonts
mk() {   # name ttf px_1080 chars sx track axes
    python3 $G "$2" "$3" fr0g_slab_$1_l $F/fr0g_slab_$1_l.c --chars "$4" --sx $5 --track $6 ${7:+--axes $7}
    python3 $G "$2" $(( ($3 * 2 + 1) / 3 )) fr0g_slab_$1_s $F/fr0g_slab_$1_s.c --chars "$4" --sx $5 --track $(python3 -c "print(round($6/1.5,2))") ${7:+--axes $7}
}
mk xl "$ANTON" 280 "0123456789" 0.55 4
mk lg "$ANTON" 205 "0123456789:./" 0.50 4
mk md "$ANTON" 182 "0123456789./-" 0.50 3
mk uxl "$ROBOTO" 338 "%" 0.19 0 400,75
mk ulg "$ROBOTO" 247 "G" 0.30 0 400,75
mk umd "$ROBOTO" 219 "LQV" 0.30 2 400,75
mk tx "$ANTON" 46 " %+-./0123456789:ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz°" 0.82 1
mk mode "$ANTON" 62 " -ACDEFGHILMNORSTUVZ" 0.78 1
mk ft "$POP" 36 "fr0gOS" 1.0 0
