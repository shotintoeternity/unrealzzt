# Writes showcase.zwd, a test world for the 3D looks. A passage from the
# title leads to a gallery, one room with every character, creature, item, machine, terrain and object
# glyph the photoreal look shapes; a passage leads to a dark room. The boards
# after it hold the same things with more space round them.
#   python3 worlds/showcase.py worlds/showcase.zwd
# then compile it with zztmmo's zzt-build into SHOWCASE.ZZT for the server.
import sys
out=[]
def W(s=''): out.append(s)

class Board:
    def __init__(s,name,start):
        s.name=name; s.start=start; s.dark=False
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
        W('  max-shots 255'); W('  dark %s'%('true' if s.dark else 'false')); W('  reenter false'); W('  time-limit 0')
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
    b.stat(x,y,'Object color 0x%02X'%color,'element Object cycle 3 p1 cp437:0x%02X under Empty color 0x00'%glyph,
           ['@'+name,'#end',':touch','"'+name+'"','#end'])

W('zwd 1'); W('# Written by worlds/showcase.py; edit that, not this.'); W('world "SHOWCASE"'); W()

# The gallery: one room with everything in it, in rows, a guide at the west
# end of each row naming it from left to right. Creatures are held
# still (cycle 0); objects run, since a script only answers a touch when
# its object ticks.
title=Board('Showcase',(30,13))
title.text(26,8,'SHOWCASE')
title.stat(30,11,'Passage color 0x1F','element Passage cycle 0 p3 board "Gallery" under Empty color 0x00')
t=Board('Gallery',(30,24))
def named(b,x,y,glyph,color,name):
    b.stat(x,y,'Object color 0x%02X'%color,'element Object cycle 3 p1 cp437:0x%02X under Empty color 0x00'%glyph,
           ['@'+name,'#end',':touch',name,'#end'])
def guide(b,y,title,lines):
    b.stat(2,y,'Object color 0x0F','element Object cycle 3 p1 cp437:0x3F under Empty color 0x00',
           ['@'+title,'#end',':touch','$'+title,'West to east:']+lines+['#end'])
SLOTS=[4+3*i for i in range(19)]
for i,n in enumerate(['Blue','Green','Cyan','Red','Purple','Yellow','White']): t.text(40+i,2,'SIGNING'[i],el='Text-'+n)

people=[(2,0x1F,'Smiley, white on blue'),(1,0x1F,'Hollow smiley, white on blue')]
people+=[(2,c,'Smiley, '+n) for c,n in ((0x0F,'white'),(0x0E,'yellow'),(0x0D,'purple'),(0x0C,'red'),(0x0B,'cyan'),(0x0A,'green'),(0x09,'blue'),(0x06,'brown'))]
people+=[(1,c,'Hollow smiley, '+n) for c,n in ((0x0E,'yellow'),(0x0C,'red'),(0x0A,'green'))]
people+=[(2,0x4F,'Smiley, white on red'),(2,0x2F,'Smiley, white on green'),(2,0x5E,'Smiley, yellow on purple')]
people+=[(0x0B,0x0B,'Male sign'),(0x0C,0x0D,'Female sign'),(0xEA,0x0E,'Omega figure')]
for x,(g,c,n) in zip(SLOTS,people): named(t,x,4,g,c,n)
guide(t,4,'Characters',['Smileys of char 1 and char 2,','then male, female and omega figures.','Touch one for its name.'])

still='cycle 0 %s under Empty color 0x00'
for x,leg,extra in ((4,'Lion color 0x0C','p1 4'),(7,'Tiger color 0x0B','p1 4'),(10,'Bear color 0x06','p1 8'),(13,'Ruffian color 0x0D','p1 4'),
                    (16,'Slime color 0x0A','p2 4'),(24,'Spinning gun color 0x0E','p1 4'),(28,'Pusher color 0x0F','step south'),
                    (32,'Star color 0x0F','p2 100'),(36,'Bullet color 0x0F','step north')):
    t.stat(x,7,leg,'element %s '%leg.split(' color')[0]+still%extra)
for dx in range(-1,2):
    for dy in range(-1,2): t.tile(20+dx,7+dy,'Water color 0xF9')
t.stat(20,7,'Shark color 0x07','element Shark cycle 0 p1 4 under Water color 0xF9')
first=len(t.stats)+1
for i in range(6):
    if i==0: t.stat(40,7,'Head color 0x09','element Head cycle 0 p1 4 follower %d under Empty color 0x00'%(first+1))
    else: t.stat(40+i,7,'Segment color 0x09','element Segment cycle 0 leader %d follower %d under Empty color 0x00'%(first+i-1,first+i+1 if i<5 else -1))
guide(t,7,'Creatures',['Lion, tiger, bear, ruffian, slime,','shark in water, spinning gun, pusher,','star, bullet, centipede.','They are held still, but touching one','still counts as an attack.'])

row=['Ammo color 0x03','Torch color 0x06']+['Gem color 0x%02X'%c for c in (9,10,11,12,13)]+['Key color 0x%02X'%c for c in range(9,16)]+['Energizer color 0x05']
for x,l in zip(SLOTS,row): t.tile(x,10,l)
t.stat(SLOTS[15],10,'Scroll color 0x0F','element Scroll cycle 1 under Empty color 0x00',['A scroll.'])
# The first bomb runs, so a touch lights it; the second is held as it looks lit.
t.stat(SLOTS[16],10,'Bomb color 0x0E','element Bomb cycle 6 p1 0 under Empty color 0x00')
t.stat(SLOTS[17],10,'Bomb color 0x0E','element Bomb cycle 0 p1 5 under Empty color 0x00')
guide(t,10,'Items',['Ammo, torch, five gems, seven keys,','energizer, scroll, bomb, lit bomb.','Touch the first bomb to light it, then','stand back. The lit one is held still.'])
# Ammunition beside the start, to try shooting with.
for x in range(24,29): t.tile(x,24,'Ammo color 0x03')

for x,k in zip(SLOTS,['blue','green','cyan','red','purple','yellow','white']): t.tile(x,13,'Door color '+k)
t.stat(25,13,'Passage color 0x5F','element Passage cycle 0 p3 board "Dark room" under Empty color 0x00')
t.stat(28,13,'Duplicator color 0x0F','element Duplicator cycle 0 step north p2 3 under Empty color 0x00')
for i,d in enumerate(['north','south','west','east']):
    t.stat(31+3*i,13,'Transporter color 0x0B','element Transporter cycle 2 step %s under Empty color 0x00'%d)
t.tile(43,13,'Clockwise color 0x0F'); t.tile(46,13,'Counter color 0x0F'); t.tile(49,13,'Ricochet color 0x0A')
# Two live blink walls, since rays exist only while one fires: one east into
# a stop, one north into a stop.
t.stat(51,13,'Blink wall color 0x0E','element Blink wall cycle 1 p1 0 p2 2 step east under Empty color 0x00')
t.tile(54,13,'Solid color 0x07')
t.stat(57,14,'Blink wall color 0x0E','element Blink wall cycle 1 p1 0 p2 2 step north under Empty color 0x00')
t.tile(57,11,'Solid color 0x07')
guide(t,13,'Machines and doors',['Seven doors, passage to the dark room,','duplicator, transporters north, south,','west and east, conveyors clockwise and','counter-clockwise, ricochet, and two','blink walls firing east and north.','Their rays hurt.'])

patches=['Forest color 0x20','Water color 0xF9','Solid color 0x0E','Normal color 0x0A','Breakable color 0x0B','Boulder color 0x06',
         'Slider (NS) color 0x0F','Slider (EW) color 0x0F','Fake color 0x0D','Invisible color 0x0C','Line color 0x07','Text-Blue color 0x20',
         'Text-Red color 0x20','Solid color 0x07']
for i,l in enumerate(patches):
    for dx in range(3):
        for dy in range(2): t.tile(4+4*i+dx,16+dy,l)
guide(t,16,'Terrain',['Forest, water, solid, normal, breakable,','boulder, slider north-south, slider','east-west, fake, invisible, line, blue','block, red block, gray solid.'])

rest=[0x05,0x06,0x03,0x04,0x07,0xF9,0xFA,0x09,0x08,0x7F,0xE3,0x0F,0x10,0x11,0x1E,0x1F,0x18,0x19,0x1A,
      0x1B,0xDC,0xDF,0xDD,0xDE,0xDB,0xB0,0xB1,0xB2,0xFE,0xB3,0xC4,0xC5,0xDA,0xBF,0xC0,0xD9,0xC3,0xB4,
      0xC2,0xC1,0xBA,0xCD,0xCE,0x41,0x9D,0xEC,0xF7,0x6F,0x0D,0x0E,0xE8,0x16,0xF0,0x2A,0x24,0x21,0x3F]
tints=[0x0E,0x0B,0x0C,0x0A,0x0D,0x0F,0x09,0x06]
for i,g in enumerate(rest): named(t,SLOTS[i%19],19+2*(i//19),g,tints[i%8],'Object, char %d'%g)
for y,n in ((19,'one'),(21,'two'),(23,'three')): guide(t,y,'Objects, row '+n,['Touch one for its character number.'])

dark=Board('Dark room',(30,12))
dark.dark=True
dark.stat(30,20,'Passage color 0x5F','element Passage cycle 0 p3 board "Gallery" under Empty color 0x00')
for x in (27,33): dark.tile(x,12,'Torch color 0x06')
named(dark,30,9,2,0x0E,'Smiley in the dark')
dark.stat(26,16,'Lion color 0x0C','element Lion cycle 0 p1 4 under Empty color 0x00')
dark.stat(34,16,'Object color 0x0F','element Object cycle 3 p1 cp437:0x21 under Empty color 0x00',['@Way out','#end',':touch','Is the tour over?','!done;Yes, end the game','!stay;No, keep looking','#end',':stay','#end',':done','#endgame'])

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
o.stat(3,23,'Object color 0x0F','element Object cycle 3 p1 cp437:0x02 under Empty color 0x00',['@guide','#end',':touch','"That is the whole show."','#endgame'])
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

for b in (title,t,dark,o,c,it): b.emit()
open(sys.argv[1],'w').write('\n'.join(out))
