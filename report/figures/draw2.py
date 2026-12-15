"""Draws Figure 2.2 (functional decomposition) and Figure 3.2 (wiring) into ../Images/."""
import os
import matplotlib; matplotlib.use('Agg')
import matplotlib.pyplot as plt
from matplotlib.patches import FancyBboxPatch
plt.rcParams['font.family']='DejaVu Sans'
OUT=os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','Images')

def save(name):
    from PIL import Image, ImageChops, ImageOps
    path=os.path.join(OUT,name); plt.savefig(path); plt.close()
    im=Image.open(path).convert('RGB')
    bb=ImageChops.difference(im,Image.new('RGB',im.size,'white')).getbbox()
    ImageOps.expand(im.crop(bb),30,'white').save(path)

TEAL='#1f6f7a'; LT='#e8f3f4'; BD='#2b5d66'

def box(ax,x,y,w,h,fc,ec,lw=1.2,r=0.06):
    ax.add_patch(FancyBboxPatch((x,y),w,h,boxstyle=f"round,pad=0,rounding_size={r}",fc=fc,ec=ec,lw=lw))

# ---------------- functional decomposition (3 x 2 grid) ----------------
cats=[('Acquisition','#2f6fd6',['F01  Air temp. / humidity — DHT20, 5 s','F02  Light — ADC, 5 s','F03  Soil moisture — ADC, 10 s']),
      ('Transmission','#7b5cd6',['F03  BLE advertising (Soil → Sink)','F06  ESP-NOW telemetry + CMD/ACK','F06  Serial JSON (Sink ⇄ Gateway)','F06  MQTT Gateway API (⇄ CoreIOT)']),
      ('Processing & AI','#d9822b',['F04  TinyML 10-min temperature trend','F05  Logging, training, int8 export','F06  Validation, de-dup, offline detect','F08  RuleChain decision']),
      ('Storage','#1f8a5b',['F07  CoreIOT time-series','F10  Gateway SQLite history']),
      ('Display','#038192',['F07  CoreIOT dashboard','F10  Local web UI (offline)','F11  Virtual assistant answers']),
      ('Control & alerts','#c0392b',['F07  Manual switches (RPC)','F08  Auto mode via RuleChain','F09  Alarm + notification > 35 °C','F11  Natural-language control'])]
W,H=12.6,7.6
fig=plt.figure(figsize=(W,H),dpi=200); ax=fig.add_axes([0,0,1,1]); ax.set_xlim(0,W); ax.set_ylim(0,H); ax.axis('off')
cw=3.9; gap=(W-3*cw)/4; hh=0.46; lh=0.36; ch=hh+4*lh+0.2
xs=[gap+i*(cw+gap) for i in range(3)]
rw,rh=4.2,0.62; rx,ry=(W-rw)/2,(H-rh)/2
box(ax,rx,ry,rw,rh,TEAL,TEAL,r=0.12)
ax.text(W/2,ry+rh/2,'Smart Greenhouse system',ha='center',va='center',color='white',fontsize=14,weight='bold')
top1=H-0.15; top2=ry-0.55
bus1=top1-ch-0.28; bus2=top2+0.28
ax.plot([W/2,W/2],[ry+rh,bus1],color=BD,lw=1.5); ax.plot([W/2,W/2],[ry,bus2],color=BD,lw=1.5)
ax.plot([xs[0]+cw/2,xs[2]+cw/2],[bus1,bus1],color=BD,lw=1.5); ax.plot([xs[0]+cw/2,xs[2]+cw/2],[bus2,bus2],color=BD,lw=1.5)
for i,(name,col,items) in enumerate(cats):
    r,c=divmod(i,3); x=xs[c]; cx=x+cw/2
    top = top1 if r==0 else top2
    if r==0: ax.plot([cx,cx],[bus1,top-ch],color=BD,lw=1.5)
    else: ax.plot([cx,cx],[bus2,top],color=BD,lw=1.5)
    box(ax,x,top-ch,cw,ch,'white',col,lw=1.6,r=0.08)
    box(ax,x,top-hh,cw,hh,col,col,lw=1.6,r=0.08)
    ax.text(cx,top-hh/2,name,ha='center',va='center',color='white',fontsize=12,weight='bold')
    for j,t in enumerate(items):
        code,txt=t.split('  ',1)
        yy=top-hh-0.1-lh*(j+0.5)
        ax.text(x+0.14,yy,code,ha='left',va='center',fontsize=9.6,weight='bold',color=col)
        ax.text(x+0.62,yy,txt,ha='left',va='center',fontsize=9.4,color='#1d2330')
save('fig2_2_decomp.png')

# ---------------- wiring ----------------
fig,ax=plt.subplots(figsize=(12.4,9.3),dpi=200); W,H=12.4,9.3; ax.set_xlim(0,W); ax.set_ylim(0,H); ax.axis('off')
bx,bw,rhh=0.2,4.7,0.78
mx,mw=7.9,4.3
def board(top,title,ports):
    n=len(ports); h=rhh*(n+1)
    box(ax,bx,top-h,bw,h,'white',BD,lw=1.8,r=0.05)
    box(ax,bx,top-rhh,bw,rhh,TEAL,TEAL,lw=1.8,r=0.05)
    ax.text(bx+bw/2,top-rhh/2,title,ha='center',va='center',color='white',fontsize=12.5,weight='bold')
    ys=[]
    for i,(lab,fc) in enumerate(ports):
        y0=top-rhh*(i+2)
        ax.add_patch(plt.Rectangle((bx+0.04,y0+0.03),bw-0.08,rhh-0.06,fc=fc,ec='none'))
        ax.text(bx+0.18,y0+rhh/2,lab,ha='left',va='center',fontsize=11)
        ys.append(y0+rhh/2)
    return ys
def module(y,title,sub,ec):
    h=0.66
    box(ax,mx,y-h/2,mw,h,'white',ec,lw=1.6,r=0.06)
    ax.text(mx+mw/2,y+0.13,title,ha='center',va='center',fontsize=11.5,weight='bold')
    ax.text(mx+mw/2,y-0.16,sub,ha='center',va='center',fontsize=10,color='#444')
def arrow(y,label,direction='out',ytarget=None):
    yt=ytarget if ytarget is not None else y
    st=(bx+bw,y); en=(mx,yt)
    if direction=='in': st,en=en,st
    ax.annotate('',xy=en,xytext=st,arrowprops=dict(arrowstyle='-|>',color='#333',lw=1.4,shrinkA=2,shrinkB=2))
    ax.text((bx+bw+mx)/2,(y+yt)/2+0.07,label,ha='center',va='bottom',fontsize=10,color='#333',
            bbox=dict(fc='white',ec='none',pad=0.5))
RED='#f6d4d4'; YEL='#fbf1c7'; GRY='#f0f0f0'; BLU='#e9f0fc'
ys=board(9.2,'YoloUNO #1 — Greenhouse Node',[('Red I2C port  ·  SDA 11 / SCL 12',RED),('Yellow port A1-A0  ·  SIG A0 = GPIO1',YEL),
     ('White port D6-D5  ·  SIG D5 = GPIO8',GRY),('White port D10-D9  ·  GPIO21 / GPIO18',GRY),('Onboard LED  ·  D13 = GPIO48',GRY),('USB-C  ·  5 V + Serial console',BLU)])
mods=[('DHT20','temperature / humidity, I2C 0x38','#c0392b','Grove I2C (SDA, SCL)'),
      ('Light Sensor (OhStem)','photoresistor, analog SIG','#b8860b','SIG → GPIO1 (A0)'),
      ('Mini Fan module (OhStem)','DC motor + transistor, HIGH = on','#2b5d66','GPIO8 (D5) → SIG'),
      ('USB switching module + pump','pump on USB_OUTPUT2; OUTPUT1 unused','#2b5d66','GPIO21 (D10) → OUT2'),
      ('Onboard LED (grow light)','single-colour LED, built into the board','#2b5d66','GPIO48 (on board)'),
      ('PC (IoT Gateway)','USB power and Serial monitor','#2f5fa8','USB cable')]
for y,(t,s_,c,l) in zip(ys,mods):
    module(y,t,s_,c); arrow(y,l)
ys2=board(2.95,'YoloUNO #2 — Soil Node',[('Yellow port A1-A0  ·  SIG A0 = GPIO1',YEL),('USB-C  ·  5 V power',BLU)])
module(ys2[0],'Moisture Sensor (OhStem)','resistive probe, analog SIG','#b8860b'); arrow(ys2[0],'SIG → GPIO1 (A0)')
module(ys2[1],'USB power bank / PC','5 V supply','#2f5fa8'); arrow(ys2[1],'USB cable')
ax.plot([0.2,W-0.1],[3.38,3.38],color='#bbbbbb',lw=1,ls=(0,(4,3)))
save('fig3_1_wiring.png')
