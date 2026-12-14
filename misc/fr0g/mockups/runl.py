import sys
from common import frame
import livery
ks = sys.argv[1:] or ['A']
for k in ks:
    L, R = getattr(livery, 'livery_' + k)()
    frame(L, R).save('liv_%s.png' % k)
