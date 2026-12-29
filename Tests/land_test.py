# Drives over made up hills with a lake, using the real BeamNG mod, and checks what it says about the land.
import os,sys,math,re
from lupa import luajit21 as lj
MOD=os.path.join(os.path.dirname(os.path.abspath(__file__)),'../Source/BeamNG mod/lua/vehicle/extensions/auto/pcScannerDash.lua')
bad=0
def check(n,ok,i=''):
    global bad
    print(('ok   ' if ok else 'FAIL ')+n,i); bad+=not ok
def run(game,secs=4,speed=0,start=(1000,-500)):
    G=lj.LuaRuntime(); V=lj.LuaRuntime()
    G.execute('''replies={}; vec3=function(x,y,z) return {x=x,y=y,z=z} end
be={getObjectByID=function(s,id) if id==7 then return {queueLuaCommand=function(s,t) replies[#replies+1]=t end} end end,getSurfaceHeightBelow=function(s,p) return -1e20 end}
getMissionFilename=function() return "/levels/jungle_rock_island/info.json" end
function hill(x,y) return 40+30*math.sin(x/190)*math.cos(y/230)+6*math.sin(x/61+y/47) end '''+game)
    V.execute('''sent={}; toGame={}; dt=1/60; logs={}
socket={udp=function() return {sendto=function(s,d) sent[#sent+1]=d end,close=function() end} end}
damageTracker={getDamage=function() return false end,registerDamageUpdateCallback=function() end}; electrics={values={gearIndex=3,wheelspeed=20,rpm=3000,fuel=1}}; beamstate={damage=0}
sensors={gx=0,gy=0,gz=-9.81,gx2=0,gy2=0,gz2=-9.81}; settings={getValue=function() return "metric" end}; objectId=7; v={data={information={name="Car"}}}; wheels={wheelCount=0,wheels={}}
obj={getEnvTemperature=function() return 293 end,getId=function() return 7 end,queueGameEngineLua=function(s,t) toGame[#toGame+1]=t end,getRealdt=function() return dt end,getGroundSpeed=function() return 20 end,getGravity=function() return -9.81 end,getPosition=function() return pos end,getDirectionVector=function() return {x=0,y=1,z=0} end}
powertrain={getDevicesByCategory=function(c) return motors or {} end}; mapmgr={findBestRoad=function() end,requestMap=function() end}; playerInfo={firstPlayerSeated=true}; log=function(a,b,c) logs[#logs+1]=c end''')
    V.execute('pos={x=%f,y=%f,z=50}'%start); V.globals().M=V.execute(open(MOD).read()); V.execute('M.onExtensionLoaded()')
    for i in range(int(secs*60)):
        V.execute('pos.x=pos.x+%f; M.updateGFX(1/60)'%(speed/60))
        for t in list(V.globals().toGame.values()): G.execute(t)
        V.execute('toGame={}')
        for t in list(G.globals().replies.values()): V.execute(t)
        G.execute('replies={}')
    return [x for x in V.globals().sent.values()],list(V.globals().logs.values()),G
full='''core_terrain={getTerrainHeight=function(p) return hill(p.x,p.y) end}
plane={getPosition=function() return {x=0,y=0,z=22} end}; pond={getPosition=function() return {x=1100,y=-400,z=70} end,getScale=function() return {x=120,y=90,z=20} end}
scenetree={findClassObjects=function(k) return k=="WaterPlane" and {"sea"} or k=="WaterBlock" and {"pond"} or {} end,findObject=function(n) return n=="sea" and plane or pond end}
trees={getItemsCircle=function(s,p,r) local t={} if math.sin(p.x/90)+math.cos(p.y/70)>0.6 then for i=1,(math.sin(p.x/90)>0.7 and 6 or 2) do t[i]=1 end end return t end}
core_forest={getForestObject=function() return {getData=function() return trees end} end}'''
def read(sent):
    sets={}
    for x in sent:
        m=re.fullmatch(r'PCSCANLAND\|(\d+)\|(\d+)\|(\d+)\|(-?\d+)\|(-?\d+)\|(-?\d+)\|(\d+)\|(\d)\|([0-o]+)',x)
        if m: sets.setdefault(tuple(int(m[i]) for i in(1,3,4,5,6,7,8)),{})[int(m[2])]=m[9]
    return sets
sent,logs,G=run(full); sets=read(sent)
check('one set, all 22 pieces',len(sets)==1 and all(len(v)==22 for v in sets.values()),[(k,len(v)) for k,v in sets.items()])
check('short enough for a message',max(len(x) for x in sent if 'LAND' in x)<200,max(len(x) for x in sent if 'LAND' in x))
k,v=next(iter(sets.items())); _,_,gx,gy,base,step,clim=k; hill=G.globals().hill; worst=0; wet=wood=0
for part,t in v.items():
    for q in range(len(t)//65):
        row=(part-1)*2+q; h=t[q*65:q*65+43]; c=t[q*65+43:q*65+65]
        for i in range(43):
            x,y=(gx+i)*24,(gy+row)*24; got=base/10+(ord(h[i])-48)*step/100; n=ord(c[i//2])-48; cov=(n>>3) if i%2==0 else n&7
            true=hill(x,y); inpond=1040<x<1160 and -445<y<-355
            top=80 if inpond else 22
            if true<top-0.3: wet+=1; bad+=cov!=3; true=top
            else: bad+=cov==3
            wood+=cov in(1,2); worst=max(worst,abs(got-true))
check('the heights are right',worst<=step/200+0.11,'off by at most %.2f m, step %.2f m'%(worst,step/100)); check('there is water and forest',wet>20 and wood>100,(wet,wood)); check('it knows the climate',clim==2)
sent,_,_=run(full,8,45); s2=read(sent); check('a new set every 100 m or so while driving',3<=len(s2)<=5 and sum(len(v)==22 for v in s2.values())>=len(s2)-1,len(s2))
sent,logs,_=run('core_terrain=nil scenetree=nil core_forest=nil'); check('a level that says nothing: quiet, and no messages',not read(sent) and not logs)
sent,logs,_=run('core_terrain={getTerrainHeight=function() error("x") end} scenetree=nil be.getSurfaceHeightBelow=function(s,p) return hill(p.x,p.y) end'); check('without the terrain it asks another way',len(read(sent))==1 and not logs)
sent,logs,_=run('be.getObjectByID=function() end'); check('no answers: gives up, the rest goes on',not read(sent) and any('DRIVE' in x for x in sent[-5:]))
if len(sys.argv)>1: open(sys.argv[1],'w').write('\n'.join('l,%s'%x[11:].replace('|',',') for x in run(full)[0] if 'PCSCANLAND' in x)[:22*200])
sys.exit(bool(bad))
