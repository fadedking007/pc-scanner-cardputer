import os,sys
MOD=os.path.join(os.path.dirname(os.path.abspath(__file__)),'../Source/BeamNG mod/lua/vehicle/extensions/auto/pcScannerDash.lua')
import lupa
from lupa import luajit21 as lj
L=lj.LuaRuntime(); print(L.lua_implementation)
L.execute(r'''
sent={}; nowdt=0.05
socket={udp=function() return {sendto=function(s,d,ip,p) sent[#sent+1]=d.." -> "..ip..":"..p end,close=function() end} end}
dmg={engine={}}; cb=nil
damageTracker={getDamage=function(g,n) return dmg[g] and (dmg[g][n] or false) or false end,registerDamageUpdateCallback=function(f) cb=f end}
electrics={values={maxrpm=7200,gearIndex=3,wheelspeed=26.82,rpm=6512.4,turboBoost=9,watertemp=91.4,fuel=0.5,oiltemp=99,throttle=1,brake=0.25,clutch=0,signal_L=1,engineRunning=1,parkingbrake=0,highbeam=0,oil=0,checkengine=0,lowfuel=0,lowpressure=0}}; beamstate={damage=12.7}
sensors={gx=0,gy=0,gz=-9.81,gx2=0,gy2=0,gz2=-9.81}
settings={getValue=function() return "imperial" end}
powertrain={getDevicesByCategory=function(c) return motors or {} end}; objectId=1234; v={data={information={name="Ibishu Covet|X"}}}
wheels={wheelCount=4,wheels={}}; for i=0,3 do wheels.wheels[i]={contactMaterialID1=4,contactMaterialID2=-1} end
obj={getEnvTemperature=function() return 293.15 end,getId=function() return 7 end,queueGameEngineLua=function() end,getRealdt=function() return nowdt end,getGroundSpeed=function() return 20 end,getGravity=function() return -9.81 end,getPosition=function() return pos end,getDirectionVector=function() return dir end}
pos={x=0,y=0,z=0}; dir={x=0,y=1,z=0}; mapmgr={findBestRoad=function(p,d) return ra,rb,rd end,requestMap=function() asked=(asked or 0)+1 end}
playerInfo={firstPlayerSeated=true}; logs={}; log=function(a,b,c) logs[#logs+1]=c end
''')
M=L.execute(open(MOD).read())
L.globals().M=M
r=lambda s:L.execute(s)
r('M.onExtensionLoaded(); for i=1,2 do M.updateGFX(0.05) end')
r('for i=0,3 do wheels.wheels[i].contactMaterialID1=-1 end for i=1,30 do M.updateGFX(0.05) end for i=0,3 do wheels.wheels[i].contactMaterialID1=2 end M.updateGFX(0.05) M.updateGFX(0.05)')
r('dmg.engine.radiatorLeak=true dmg.engine.headGasketDamaged=true cb({wheels={tireFL=true,brakeOverHeatFL=1,FR=true},powertrain={driveshaft=false}}) electrics.values.lowfuel=true M.updateGFX(0.05) M.updateGFX(0.05)')
r('dmg={engine={}} M.onReset() M.onReset() M.updateGFX(0.05) M.updateGFX(0.05)')
S=list(L.globals().sent.values()); D=[x for x in S if 'DRIVE' in x]; S=[x for x in S if 'DRIVE' not in x]; print(len(D),D[-1]); print(len(S)); [print(x) for x in (S[0],S[-3],S[-2],S[-1])]
r('playerInfo.firstPlayerSeated=false'); n=len(list(L.globals().sent.values())); r('for i=1,20 do M.updateGFX(0.05) end'); print('other cars quiet:',len(list(L.globals().sent.values()))==n)
r('playerInfo.firstPlayerSeated=true v=nil for i=1,9 do M.updateGFX(0.05) end'); print('fails quietly:',list(L.globals().logs.values()))

for setup in ('vehiclePath="/vehicles/covet/" v={data={information={name={"vehiclesData.covet.Name"}}}}','vehiclePath="/vehicles/bmw_m3/" v={data={information={name={a={b="BMW M3 GTR"}}}}}','vehiclePath="/vehicles/star_lander2/" v={data={information={name="vehiclesData.x.Name"}}}','v={vehicleDirectory="vehicles/zz/",data={}}','vehiclePath=nil v={data={information={name="Old Car"}}}'):
    r('sent={}; '+setup); M=L.execute(open(MOD).read()); L.globals().M=M
    r('M.onExtensionLoaded() for i=1,3 do M.updateGFX(0.05) end'); print([x.split('|')[3] for x in L.globals().sent.values() if 'NNER' in x][0])

r('sent={}; vehiclePath=nil v={data={information={name="Old Car"}}}; dmg={engine={}}'); M=L.execute(open(MOD).read()); L.globals().M=M; r('M.onExtensionLoaded()')
# Crashes have to be told apart from hard driving. The game smooths its numbers like this too.
r(r"""
function drive(secs,f)
  sent={}; nowdt=1/60; beamstate.damage=0; M.onReset(); local s={x=0,y=0,z=-9.81}
  local function go(t,x,y,z,dmg)
    sensors.gx,sensors.gy,sensors.gz=x*9.81,y*9.81,(z-1)*9.81; beamstate.damage=beamstate.damage+(dmg or 0)
    for k,v in pairs({x="gx",y="gy",z="gz"}) do s[k]=s[k]+(sensors[v]-s[k])*math.min(7/60,1); sensors[v.."2"]=s[k] end
    M.updateGFX(1/60)
  end
  for i=1,150 do go(0,0,0,0) end; sent={}
  for i=1,secs*60 do go(i/60,f(i/60)) end
  local hit,side,count=0,0,0
  for _,m in ipairs(sent) do local a,b,c,h=m:match("PCSCANDRIVE.*|(%-?%d+)|(%-?%d+)|(%-?%d+)|(%d+)|%-?%d+|%-?%d+|%d+ %->"); if h then count=count+1; hit=math.max(hit,tonumber(h)); side=math.max(side,math.abs(tonumber(a))) end end
  return hit,side,count
end
math.randomseed(3) N=function(k) return (math.random()-0.5)*2*k end""")
D=L.globals().drive; bad=0
for name,want,f in (('hard corner, 1.6 g',False,'function(t) return math.min(t/0.25,1)*1.6,0,0 end'),
 ('race car corner, 4 g',False,'function(t) return math.min(t/0.5,1)*4,N(0.3),N(0.5) end'),
 ('slalom',False,'function(t) return 1.5*math.sin(t*5),0.3,0 end'),
 ('full brakes',False,'function(t) return 0,t>0.5 and 1.3 or 0,0 end'),
 ('launch',False,'function(t) return 0,-1.5*math.min(t/0.1,1),0 end'),
 ('bumpy road',False,'function(t) return N(0.6),N(0.6),N(2) end'),
 ('head-on crash',True,'function(t) if t>1 and t<1.12 then return 0,18,0,800 end return 0,0,0 end'),
 ('light bump into a wall',True,'function(t) if t>1 and t<1.08 then return 3.5,0,0,60 end return 0,0,0 end'),
 ('hard landing',True,'function(t) if t>1 and t<1.1 then return 0,0,8 end return 0,0,0 end')):
    hit,side,count=L.eval('drive(3,%s)'%f); ok=(hit>0)==want; bad+=not ok
    print('ok  ' if ok else 'FAIL',name,'-> crash %.1f g, side %.1f g, %d messages'%(hit/100,side/100,count))
print('still running:',not L.eval('#logs>1'))

# Bumps: the biggest one since the last message, even if it only lasts two frames
r('sent={}; nowdt=1/60 M.onReset() sensors.gz=-9.81 for i=1,120 do M.updateGFX(1/60) end')
up=lambda s:(r('sent={}; '+s),[int(x.split('|')[14]) for x in L.globals().sent.values() if 'DRIVE' in x])[1]
u=up('for i=1,30 do M.updateGFX(1/60) end'); bad+=set(u)!={0}; print('ok  ' if set(u)=={0} else 'FAIL','flat road, no bumps')
u=up('for i=1,30 do sensors.gz=(i==9 or i==10) and -58.86 or -9.81 M.updateGFX(1/60) end'); ok=min(u)==-500 and u.count(-500)==1 and u[-1]==0; bad+=not ok; print('ok  ' if ok else 'FAIL','a landing is in one message',u)
u=up('sensors.gz=0 for i=1,30 do M.updateGFX(1/60) end'); ok=u[-1]==100; bad+=not ok; print('ok  ' if ok else 'FAIL','light in the air',u[-1]); r('sensors.gz=-9.81')

# The mini map: a pretend town with a grid of streets, a curved highway, a roundabout and a dead end
r(r"""
P,G,R={},{},{}
function node(id,x,y,w) P[id]={x=x,y=y,z=0}; R[id]=w; G[id]=G[id] or {} end
function link(a,b) G[a][b]={drivability=1}; if (a..b):len()%2==0 then G[b][a]=G[a][b] end end -- some are only listed once
for i=0,8 do for j=0,8 do node("s"..i.."_"..j,i*90-360,j*90-360,4) end end
for i=0,8 do for j=0,8 do if i<8 then link("s"..i.."_"..j,"s"..(i+1).."_"..j) end if j<8 then link("s"..i.."_"..j,"s"..i.."_"..(j+1)) end end end
for i=0,300 do node("h"..i,-1500+i*10,420+60*math.sin(i/14),9) if i>0 then link("h"..(i-1),"h"..i) end end
for i=0,23 do node("r"..i,500+25*math.cos(i*math.pi/12),25*math.sin(i*math.pi/12),5) end for i=0,23 do link("r"..i,"r"..((i+1)%24)) end
link("s8_4","r12") node("d",560,300,2) node("d2",700,380,2) link("d","d2") link("r3","d")
mapmgr.mapData={graph=G,positions=P,radius=R}; sent={}; pos={x=10,y=-20,z=0}; nowdt=1/60
for i=1,200 do M.updateGFX(1/60) end""")
import re
def roads():
    out={}
    for x in L.globals().sent.values():
        q=re.match(r'PCSCANROAD\|(\d+)\|(\d+)\|(\d+)\|(-?\d+)\|(-?\d+)\|(.*) -> 127',x)
        if q: out.setdefault((q[1],q[3],q[4],q[5]),{})[int(q[2])]=q[6]
    return out
def lines(k,parts):
    s=''.join(parts[i+1] for i in range(int(k[1]))); n=lambda a:((ord(a[0])-48)*64+ord(a[1])-48)/4-512
    return [(n(s[i:])+int(k[2]),n(s[i+2:])+int(k[3]),n(s[i+4:])+int(k[2]),n(s[i+6:])+int(k[3]),ord(s[i+8])-48) for i in range(0,len(s),9)]
def check(name,ok,info=''):
    global bad; bad+=not ok; print('ok  ' if ok else 'FAIL',name,info)
S=roads(); k=list(S)[0]; G=lines(k,S[k]); print(k,len(G),'roads')
check('all parts are there',len(S[k])==int(k[1]))
check('straight streets become one line',sum(1 for g in G if abs(g[0]-g[2])<1 or abs(g[1]-g[3])<1)>=16 and len(G)<80,len(G))
def dist(px,py):
    import math; b=1e9
    for x1,y1,x2,y2,w in G:
        dx,dy=x2-x1,y2-y1; t=max(0,min(1,((px-x1)*dx+(py-y1)*dy)/((dx*dx+dy*dy) or 1))); b=min(b,math.hypot(px-x1-t*dx,py-y1-t*dy))
    return b
import math
far=max(dist(-1500+i*10,420+60*math.sin(i/14)) for i in range(301) if abs(-1500+i*10-10)<480 and abs(440+60*math.sin(i/14))<505)
check('the curve is right to within 3 m',far<3,round(far,2)); check('widths',{8,18,10}<={g[4] for g in G},sorted({g[4] for g in G}))
check('messages fit',max(len(x) for x in L.globals().sent.values() if 'ROAD' in x)<230)
r('sent={}; pos.x=60; for i=1,60 do M.updateGFX(1/60) end'); check('nothing new after 50 m',not roads())
r('pos.x=130; for i=1,10 do M.updateGFX(1/60) end'); check('new roads after 120 m',len(roads())==1 and list(roads())[0][2]=='130')
lim=lambda s:(r('sent={}; '+s+'; for i=1,40 do M.updateGFX(1/60) end'),[x.split('|')[1].split(' ')[0] for x in L.globals().sent.values() if 'LIMIT' in x][-1])[1]
check('speed limit',lim('ra,rb,rd="h0","h1",3 G.h0.h1.speedLimit=24.6')=='2460'); check('from the other side too',lim('ra,rb,rd="h1","h0",3 G.h1.h0=nil')=='2460')
check('no limit next to the road',lim('rd=30')=='0'); check('no limit if the road has none',lim('rd=1 G.h0.h1.speedLimit=nil')=='0'); check('or no road',lim('ra,rb,rd=nil,nil,99')=='0')
r('sent={}; dir={x=1,y=0,z=0}; for i=1,10 do M.updateGFX(1/60) end'); check('faces east',any(re.search(r'\|520\|-80\|900 ->',x) for x in L.globals().sent.values()))
r('mapmgr.mapData={}; for i=1,30 do M.updateGFX(1/60) end'); 
r('sent={}'); M=L.execute(open(MOD).read()); L.globals().M=M; r('M.onExtensionLoaded(); mapmgr.mapData={graph=5}; for i=1,30 do M.updateGFX(1/60) end')
check('a broken map stops only the map',any('PCSCANDRIVE' in x for x in L.globals().sent.values()) and any('no mini map' in str(x) for x in L.globals().logs.values()))
r('sent={}; asked=0'); M=L.execute(open(MOD).read()); L.globals().M=M; r('mapmgr.mapData=nil; M.onExtensionLoaded(); for i=1,300 do M.updateGFX(1/60) end'); check('asks the game for the map once',L.globals().asked==1)
# Brakes: a car where the game says how hot they are, a truck, a car where it has to be worked out, and a boat
r(r"""function brake(list) wheels={wheelCount=#list,wheels={}} for i,w in ipairs(list) do w.node1=i w.radius=w.radius or 0.3 wheels.wheels[i-1]=w end M.onReset() end
obj.getEnvTemperature=function() return 293.15 end obj.getDirectionVectorUp=function() return {x=0,y=0,z=1} end dir={x=0,y=1,z=0}
spots={{x=-1,y=2,z=0},{x=1,y=2,z=0},{x=-1,y=-2,z=0},{x=1,y=-2,z=0},{x=0,y=2,z=0}} obj.getNodePosition=function(s,n) return spots[n] end""")
def hot(secs=0.5,each=''):
    r('sent={}; for i=1,%d do %s M.updateGFX(1/60) end'%(secs*60,each)); q=[x for x in L.globals().sent.values() if 'BRAKE' in x]; return [int(n) for n in q[-1].split(' ->')[0].split('|')[1:]],len(q)
r('brake({{name="FL",brakeTorque=2000,brakeSurfaceTemperature=411.6},{name="FR",brakeTorque=2000,brakeSurfaceTemperature=402},{name="RL",brakeTorque=900,brakeSurfaceTemperature=180},{name="RR",brakeTorque=900,brakeSurfaceTemperature=179.4}})')
g,n=hot(2); check('real brake temperatures',g==[412,402,180,179,0],g); check('five times a second',9<=n<=11,n)
r('wheels.wheels[0].isBroken=true wheels.wheels[1].brakeSurfaceTemperature=0/0'); check('a lost wheel, and nonsense',hot()[0]==[-301,-300,180,179,0],hot()[0])
r('brake({{name="FL",brakeSurfaceTemperature=100},{name="FR",brakeSurfaceTemperature=110},{name="R0LL",brakeSurfaceTemperature=120},{name="R1L",brakeSurfaceTemperature=333},{name="2FR",brakeSurfaceTemperature=222}}) spots[5]=spots[2]'); check('trucks show the hottest wheel of a corner',hot()[0]==[100,222,333,-300,0],hot()[0])
r('brake({{name="wheel_a",brakeSurfaceTemperature=1},{name="wheel_b",brakeSurfaceTemperature=2},{name="wheel_c",brakeSurfaceTemperature=3},{name="wheel_d",brakeSurfaceTemperature=4}})'); check('unknown names go by where the wheel is',hot()[0]==[1,2,3,4,0],hot()[0])
r('brake({{name="F",brakeTorque=0},{name="RL",brakeTorque=500},{name="RR",brakeTorque=500}})'); g=hot(1)[0]; check('no temperatures in the game: estimated, starting cold',g==[-300,-300,20,20,12],g)
stop='for _,w in pairs(wheels.wheels) do w.angularVelocity=80 w.brakingTorque=500 end'; g=hot(5,stop)[0]; check('braking heats them up',150<g[2]<700,g); h=hot(60,'for _,w in pairs(wheels.wheels) do w.brakingTorque=0 end')[0]; check('and driving cools them down',20<h[2]<g[2]*0.8,h)
r('for _,w in pairs(wheels.wheels) do w.brakingTorque=90000 end'); check('never runs away',hot(30)[0][2]<=2000,hot()[0])
r('brake({})'); check('a boat has none',hot()[0]==[-300]*4+[0]); r('obj.getEnvTemperature=nil for i=1,20 do M.updateGFX(1/60) end'); check('a problem only stops the brakes',any('no brake' in str(x) for x in L.globals().logs.values()))
# The engine: power and so on as the game has them, and an oil pressure that acts like a real one
r("""obj.getEnvTemperature=function() return 293.15 end brake({}) dmg={engine={}} electrics.values.oiltemp=90 electrics.values.boost=nil electrics.values.turboBoost=10 electrics.values.turboBoostMax=15
function petrol(rpm,torque) return {type="combustionEngine",outputAV1=rpm/9.5493,combustionTorque=torque,outputTorque1=1,instantEngineLoad=0.8,maxRPM=7000,thermals={exhaustTemperature=640.4}} end""")
def motor(setup='',secs=3):
    r(setup+' sent={} for i=1,%d do M.updateGFX(1/60) end'%(secs*60)); q=[x for x in L.globals().sent.values() if 'ENGINE' in x]; return [int(n) for n in q[-1].split(' ->')[0].split('|')[1:]],len(q)
g,n=motor('motors={petrol(5000,400)}'); check('the engine: power, torque, load, boost and exhaust',g[0]==3 and g[2:]==[640,2094,400,80,69],g); check('ten times a second',25<=n<=31,n); check('oil pressure at speed: about 65 psi',400<g[1]<520,g[1])
def psi(x,load=1): return motor('motors={petrol(5000,400)} motors[1].instantEngineLoad=%s electrics.values.turboBoost=%s'%(load,x))[0][6]
check('boost is exactly what the game says, whatever the gas pedal does',[psi(x,l) for x,l in ((-3.5,0),(-0.5,0.2),(0,1),(9,0.4),(15,1),(20,0.1),(93,1))]==[-24,-3,0,62,103,138,641],[psi(x) for x in (-3.5,15,20)]); r('electrics.values.boost=12.5'); check('turbo and supercharger together, like the game adds them',psi(3)==86); r('electrics.values.boost=nil electrics.values.turboBoost=10')
idle=motor('motors={petrol(800,20)}')[0][1]; check('at idle: about 25 psi',130<idle<220,idle); cold=motor('electrics.values.oiltemp=10')[0][1]; hot2=motor('electrics.values.oiltemp=145')[0][1]; check('cold oil is thick, hot oil is thin',hot2<idle<cold,(hot2,idle,cold)); r('electrics.values.oiltemp=90')
check('never more than the valve lets through',motor('motors={petrol(9000,400)} electrics.values.oiltemp=-20')[0][1]<600); r('electrics.values.oiltemp=90')
check('off: no pressure',motor('motors={petrol(0,0)}')[0][1]==0); a=motor('motors={petrol(5000,400)} dmg.engine.oilpanLeak=true',10)[0][1]; b=motor('',20)[0][1]; check('a hole in the oil pan: it goes down',b<100<a,(a,b)); check('and comes back after a repair',motor('dmg={engine={}} M.onReset()')[0][1]>400)
g=motor('electrics.values.turboBoost=0 electrics.values.turboBoostMax=0 motors={{type="electricMotor",outputAV1=500,outputTorque1=300}}')[0]; check('an electric car has power but no oil',g[0]==0 and g[1]<=1 and g[3]==1500 and g[4]==300,g)
g=motor('motors={petrol(0/0,0/0)}')[0]; check('nonsense stays out',g[3]==0 or abs(g[3])<99999,g); check('a trailer has no engine',motor('motors={}')[0][:3]==[0,0,0])
r('powertrain=nil sent={} for i=1,60 do M.updateGFX(1/60) end'); check('a problem only stops the engine readings',any('no engine' in str(x) for x in L.globals().logs.values()) and any('DRIVE' in x for x in L.globals().sent.values())); r('powertrain={getDevicesByCategory=function() return {} end}')
if len(sys.argv)>1:
    r('mapmgr.mapData={graph=G,positions=P,radius=R}; pos={x=-80,y=-60,z=0}; sent={}'); M=L.execute(open(MOD).read()); L.globals().M=M; r('M.onExtensionLoaded(); for i=1,100 do M.updateGFX(1/60) end')
    open(sys.argv[1],'w').write('\n'.join(x.rsplit(' ->',1)[0] for x in L.globals().sent.values() if 'ROAD' in x))

# Fire, water, explosions and broken engines. The nodes look like the ones in the game's own fire.lua.
L.execute(open(MOD).read()); M=L.execute(open(MOD).read()); L.globals().M=M
r("""sent={}; nowdt=1/60; dmg={engine={}}; objectId=7; v={data={information={name="Old Car"},nodes={}}} for i=0,99 do v.data.nodes[i]={cid=i} end
wet=0; obj.inWater=function(s,cid) return cid<wet end
fire={hotNodes={}}; M.onExtensionLoaded() M.onReset()
function burn(n,power,temp) fire.hotNodes={} for i=1,n do fire.hotNodes[i]={intensity=power,temperature=temp or 900,flashPoint=300,isVapor=0} end end
function look(secs) sent={} for i=1,secs*60 do M.updateGFX(1/60) end local last,n=nil,0 for _,m in ipairs(sent) do local a=m:match("^PCSCANFIRE(.*) %->") if a then last,n=a,n+1 end end return last,n end""")
def see(name,code,want):
    global bad
    r(code); got,n=L.eval('{look(2)}').values(); ok=bool(re.match(want,got)); bad+=not ok; print('ok  ' if ok else 'FAIL',name,'->',got,'in',n,'messages')
see('nothing going on','',r'\|7\|0\|0\|0\|0\|')
see('hot, but no flames','burn(3,0.4,200)',r'\|7\|0\|')
see('a small fire','burn(1,0.2)',r'\|7\|(6|7|8|9|1\d)\|0\|0\|0\|')
see('a big one','burn(9,0.8)',r'\|7\|(8|9)\d\|0\|0\|0\|')
see('it explodes once, however long that lasts','burn(9,14)',r'\|7\|\d+\|0\|1\|0\|')
see('and a second time','burn(2,0.5) look(2) burn(9,14)',r'\|7\|\d+\|0\|2\|0\|')
see('fire is out','burn(0,0)',r'\|7\|0\|0\|2\|0\|')
see('the engine breaks','dmg.engine.engineLockedUp=true',r'\|7\|0\|0\|2\|1\|')
see('once','dmg.engine.catastrophicOverrevDamage=true',r'\|7\|0\|0\|2\|1\|')
see('a reset does not count as anything','dmg={engine={}} M.onReset()',r'\|7\|0\|0\|2\|1\|')
see('a broken engine from the start does not either','dmg.engine.engineDisabled=true M.onReset()',r'\|7\|0\|0\|2\|1\|')
see('half under water','dmg={engine={}} wet=50',r'\|7\|0\|(4\d|5\d)\|2\|1\|')
see('all of it','wet=100',r'\|7\|0\|100\|2\|1\|')
see('a game without the fire part','wet=0 fire=nil',r'\|7\|0\|0\|2\|1\|')
see('coolant leaks','broken_=0 powertrain={getDevicesByCategory=function() return {{type="combustionEngine",outputAV1=300,thermals=th}} end} th={coolantTemperature=90,debugData={engineThermalData={coolantLeakRateOverall=0.1,oilMass=4}}}',r'.*\|0\|1$')
see('until it is empty','th.debugData.engineThermalData.coolantLeakRateOverall=0 dmg={engine={radiatorLeak=true}}',r'.*\|0\|0$')
see('oil and gas too','dmg.engine.oilpanLeak=true energyStorage={getStorages=function() return {tank={type="fuelTank",currentLeakRate=0.1,remainingVolume=20},bottle={type="n2oTank",currentLeakRate=1}} end}',r'.*\|0\|6$')
see('and both run out','th.debugData.engineThermalData.oilMass=0.2175 energyStorage.getStorages=function() return {{type="fuelTank",currentLeakRate=0.1,remainingVolume=0}} end',r'.*\|0\|0$')
see('steam when it is too hot','th.coolantTemperature=122',r'.*\|65\|8$')
see('smoke from hot parts','th.coolantTemperature=90 fire={hotNodes={{intensity=0.1,temperature=250,flashPoint=300,smokePoint=200},{intensity=0.1,temperature=250,flashPoint=300,smokePoint=200}}}',r'\|7\|0\|0\|2\|1\|35\|0$')
see('a broken engine smokes','fire=nil dmg.engine.engineLockedUp=true',r'.*\|2\|2\|(60|65)\|0$')
see('but not forever','look(30)',r'.*\|2\|2\|0\|0$')
r('obj.inWater=function() error("changed") end look(3)'); ok=L.eval('(select(2,look(1)))')==0 and L.eval('#sent')>10; bad+=not ok; print('ok  ' if ok else 'FAIL','if the game changes, only this part stops')
if bad: sys.exit(1)
