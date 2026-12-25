# Writes showcase.zwd, a test world for the 3D looks: every object glyph the
# photoreal look shapes and a few it leaves as glyphs, every creature held
# still (cycle 0), and every item and terrain.
#   python3 worlds/showcase.py worlds/showcase.zwd
# then compile it with zztmmo's zzt-build into SHOWCASE.ZZT for the server.
import sys
out=[]
def W(s=''): out.append(s)

class Board:
    def __init__(s,name,start):
        s.name=name; s.start=start
        s.g=[['.']*60 for _ in range(25)]
        for x in range(60): s.g[0][x]=s.g[24][x]='#'
        for y in range(25): s.g[y][0]=s.g[y][59]='#'
        s.legend={'.':'Empty color 0x00','#':'Solid color 0x07','@':'Player color 0x1F under Empty color 0x00'}
        s.stats=[]; s.extra=[]
        x,y=start; s.g[y-1][x-1]='@'
    def put(s,x,y,ch,legend=None):
        s.g[y-1][x-1]=ch
        if legend: s.legend[ch]=legend
    def text(s,x,y,txt,el='Text-White'):
        for i,c in enumerate(txt):
            found=[a for a,b in s.legend.items() if b=='%s color 0x%02X'%(el,ord(c))]
            if found: key=found[0]
            else:
                key=s.freekey(); s.legend[key]='%s color 0x%02X'%(el,ord(c))
            s.g[y-1][x-1+i]=key
    def freekey(s):
        for c in 'ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789!$%&*+,-/:;<=>?[]^_{|}~':
            if c not in s.legend: return c
        raise SystemExit('out of legend keys')
    def key(s,legend):
        for a,b in s.legend.items():
            if b==legend: return a
        k=s.freekey(); s.legend[k]=legend; return k
    def tile(s,x,y,legend): s.g[y-1][x-1]=s.key(legend)
    def stat(s,x,y,legend,stat,oop=None):
        s.tile(x,y,legend); s.stats.append(('stat at %d,%d '%(x,y))+stat); s.extra.append(oop)
    def emit(s):
        W('board "%s"'%s.name)
        W('  start player at %d,%d'%s.start)
        W('  max-shots 255'); W('  dark false'); W('  reenter false'); W('  time-limit 0')
        W('  exits north none south none west none east none')
        W('  grid')
        for r in s.g: W('  '+''.join(r))
        W('  end'); W('  legend')
        for a,b in s.legend.items(): W('    %s = %s'%(a,b))
        W('  end'); W('  stats')
        for st,oop in zip(s.stats,s.extra):
            W('    '+st)
            if oop is not None:
                W('    oop')
                for l in oop: W(l)
                W('    end')
        W('  end'); W('end'); W()

def obj(b,x,y,glyph,color,name):
    b.stat(x,y,'Object color 0x%02X'%color,'element Object cycle 0 p1 cp437:0x%02X under Empty color 0x00'%glyph,
           ['@'+name,'#end',':touch','"'+name+'"','#end'])

W('zwd 1'); W('# Written by worlds/showcase.py; edit that, not this.'); W('world "SHOWCASE"'); W()

t=Board('Showcase',(30,14))
t.text(26,8,'SHOWCASE')
t.text(15,10,'Boards: objects, creatures, items',el='Text-Yellow')

o=Board('Objects',(30,23))
glyphs=[0x01,0x02,0x0B,0x0C,0xEA,0x05,0x06,0x03,0x04,0x07,0xF9,0xFA,0x09,0x08,0x7F,0xE3,0x0F,
        0x10,0x11,0x1E,0x1F,0x18,0x19,0x1A,0x1B,0xDC,0xDF,0xDD,0xDE,0xDB,0xB0,0xB1,0xB2,0xFE,
        0xB3,0xC4,0xC5,0xDA,0xBF,0xC0,0xD9,0xC3,0xB4,0xC2,0xC1,0xBA,0xCD,0xCE,
        0x41,0x9D,0xEC,0xF7,0x6F,0x0D,0x0E,0xE8,0x16,0xF0,0x2A,0x24,0x21,0x3F]
cols=[0x0E,0x0B,0x0C,0x0A,0x0D,0x0F,0x09,0x06]
for i,g in enumerate(glyphs):
    x=3+(i%18)*3; y=3+(i//18)*4
    obj(o,x,y,g,cols[i%len(cols)],'glyph %02X'%g)
o.stat(54,23,'Passage color 0x0B','element Passage cycle 0 p3 board "Creatures" under Empty color 0x00')
o.stat(57,23,'Passage color 0x0E','element Passage cycle 0 p3 board "Items" under Empty color 0x00')
o.stat(3,23,'Object color 0x0F','element Object cycle 0 p1 cp437:0x02 under Empty color 0x00',['@guide','#end',':touch','"That is the whole show."','#endgame'])
# a fence drawn with object line glyphs
fx,fy=40,19
ring=[(0,0,0xDA)]+[(i,0,0xC4) for i in range(1,6)]+[(6,0,0xBF)]+[(0,1,0xB3),(6,1,0xB3),(0,2,0xC0)]+[(i,2,0xC4) for i in range(1,6)]+[(6,2,0xD9)]
for dx,dy,g in ring: obj(o,fx+dx,fy+dy,g,0x06,'fence')
# a wall built of object half blocks
for i,g in enumerate([0xDB,0xDB,0xDC,0xDC,0xDF,0xDF,0xDB]): obj(o,6+i,20,g,0x0C,'brick')

c=Board('Creatures',(30,23))
def pen(b,x,y):
    # a pad of blue floor under each, low enough to see the creature from any side
    for dx in range(-1,2):
        for dy in range(-1,2): b.tile(x+dx,y+dy,'Text-Blue color 0x20')
row=[('Lion','Lion color 0x0C','p1 4'),('Tiger','Tiger color 0x0B','p1 4'),('Bear','Bear color 0x06','p1 8'),
     ('Ruffian','Ruffian color 0x0D','p1 4'),('Slime','Slime color 0x0A','p2 4'),('Spinning gun','Spinning gun color 0x0E','p1 4'),
     ('Pusher','Pusher color 0x0F','step south'),('Bomb','Bomb color 0x0E','p1 0'),('Duplicator','Duplicator color 0x0F','step north p2 3'),
     ('Blink wall','Blink wall color 0x0E','p1 0 p2 4 step east')]
for i,(n,leg,extra) in enumerate(row):
    x=5+(i%5)*11; y=5+(i//5)*7
    pen(c,x,y)
    c.stat(x,y,leg,'element %s cycle 0 %s under Empty color 0x00'%(n,extra))
# a shark in a pool
for dx in range(-3,4):
    for dy in range(-1,2): c.tile(8+dx,19+dy,'Water color 0xF9')
c.stat(8,19,'Shark color 0x07','element Shark cycle 0 p1 4 under Water color 0xF9')
# a centipede, head then segments, linked
base=len(c.stats)+1
for i in range(5):
    x=20+i
    if i==0: c.stat(x,19,'Head color 0x09','element Head cycle 0 p1 4 follower %d under Empty color 0x00'%(base+1))
    else: c.stat(x,19,'Segment color 0x09','element Segment cycle 0 leader %d follower %d under Empty color 0x00'%(base+i-1,base+i+1 if i<4 else -1))
c.stat(57,23,'Passage color 0x0B','element Passage cycle 0 p3 board "Objects" under Empty color 0x00')
# transporters, one per direction; a transporter draws by its cycle, so it needs one
for i,d in enumerate(['north','south','west','east']):
    c.stat(34+i*3,19,'Transporter color 0x0B','element Transporter cycle 2 step %s under Empty color 0x00'%d)

it=Board('Items',(30,23))
items=['Ammo color 0x03','Torch color 0x06','Energizer color 0x05']
for i,l in enumerate(items): it.tile(4+i*3,3,l)
for i in range(7): it.tile(14+i*2,3,'Gem color 0x%02X'%(9+i))
for i in range(7): it.tile(30+i*2,3,'Key color 0x%02X'%(9+i))
for i,k in enumerate(['blue','green','cyan','red','purple','yellow','white']): it.tile(30+i*2,5,'Door color %s'%k)
it.stat(46,3,'Scroll color 0x0F','element Scroll cycle 1 under Empty color 0x00',['"A scroll."'])
it.stat(50,3,'Passage color 0x0E','element Passage cycle 0 p3 board "Objects" under Empty color 0x00')
patches=['Forest color 0x20','Water color 0xF9','Solid color 0x0E','Normal color 0x0A','Breakable color 0x0B','Boulder color 0x06',
         'Slider (NS) color 0x0F','Slider (EW) color 0x0F','Fake color 0x0D','Invisible color 0x0C','Ricochet color 0x0A','Clockwise color 0x0F','Counter color 0x0F','Empty color 0x00']
for i,l in enumerate(patches):
    x0=3+(i%7)*8; y0=8+(i//7)*5
    for dx in range(4):
        for dy in range(3): it.tile(x0+dx,y0+dy,l)
# a little building outlined with Line walls
for x in range(20,31):
    it.tile(x,18,'Line color 0x07'); it.tile(x,22,'Line color 0x07')
for y in range(18,23):
    it.tile(20,y,'Line color 0x07'); it.tile(30,y,'Line color 0x07')
it.tile(25,22,'Empty color 0x00')
it.text(40,20,'ARMORY',el='Text-Blue')

for b in (t,o,c,it): b.emit()
open(sys.argv[1],'w').write('\n'.join(out))
