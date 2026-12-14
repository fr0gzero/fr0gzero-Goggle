from common import frame
import arcade
for k in 'ABC':
    L, R = getattr(arcade, 'arcade_' + k)()
    frame(L, R).save('arc_%s.png' % k)
