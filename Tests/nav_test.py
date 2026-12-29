# Drives through a pretend town with a route set on the game's map, using the real BeamNG mod.
import os,sys,math,re
from lupa import luajit21 as lj
MOD=os.path.join(os.path.dirname(os.path.abspath(__file__)),'../Source/BeamNG mod/lua/vehicle/extensions/auto/pcScannerDash.lua')
def lua():
    L=lj.LuaRuntime(); return L,L.execute
# the game itself: a road map, and a route planner that behaves like the one in BeamNG
G,g=lua(); V,v=lua()
g(r'''
now=0; os.clock=function() return now end; places={}; links={}; replies={}
function node(id,x,y) places[id]={x=x,y=y,z=0}; links[id]=links[id] or {} end
function link(a,b) links[a][b]=1; links[b][a]=1 end
map={getMap=function() local n={} for k,p in pairs(places) do n[k]={pos=p} end return {nodes=n} end}
be={getObjectByID=function(s,id) if id==7 then return {queueLuaCommand=function(s,t) replies[#replies+1]=t end} end end}
core_groundMarkers={routePlanner={path={}}}; car={x=0,y=0}
core_groundMarkers.currentlyHasTarget=function() return core_groundMarkers.endWP~=nil end
function near(p) local b,n=1e18 for k,q in pairs(places) do local d=(p.x-q.x)^2+(p.y-q.y)^2 if d<b then b,n=d,k end end return n end
function way(a,b)
  local dist,prev,todo={[a]=0},{},{[a]=true}
  while next(todo) do
    local n,d=nil,1e18 for k in pairs(todo) do if dist[k]<d or dist[k]==d and (k<n)==flip then n,d=k,dist[k] end end
    todo[n]=nil if n==b then break end
    for m in pairs(links[n]) do local e=d+math.sqrt((places[n].x-places[m].x)^2+(places[n].y-places[m].y)^2) if e<(dist[m] or 1e18)-0.001 or math.abs(e-(dist[m] or 1e18))<0.001 and (n<prev[m])==flip then dist[m]=e prev[m]=n todo[m]=true end end
  end
  local out={} local n=b while n do table.insert(out,1,n) n=prev[n] end return out
end
function plan(goals)
  local at,path=car,{{pos={x=car.x,y=car.y}}}
  for _,goal in ipairs(goals) do
    local list=way(near(at),near(goal))
    for i,n in ipairs(list) do local q=path[#path].pos if q.x~=places[n].x or q.y~=places[n].y then path[#path+1]={pos=places[n],wp=n} end end
    path[#path+1]={pos=goal}; at=goal
  end
  -- not back to a point behind the car
  if #path>2 then local a,b,c=path[1].pos,path[2].pos,path[3].pos if (b.x-a.x)*(c.x-b.x)+(b.y-a.y)*(c.y-b.y)<-1 then table.remove(path,2) end end
  core_groundMarkers.routePlanner.path=path
end
function go(...) goals={...}; core_groundMarkers.endWP=#goals>1 and goals or goals[1]; plan(goals) end
function stop() goals=nil; core_groundMarkers.endWP=nil; core_groundMarkers.routePlanner.path={} end
function track(x,y)
  car={x=x,y=y} if not goals then return end
  local path=core_groundMarkers.routePlanner.path; path[1]={pos={x=x,y=y}}
  local e=path[#path].pos if #path<4 and (e.x-x)^2+(e.y-y)^2<100 then stop() return end
  if #goals>1 and (goals[1].x-x)^2+(goals[1].y-y)^2<225 then table.remove(goals,1) core_groundMarkers.endWP=#goals>1 and goals or goals[1] end
  while #path>2 do local a,b=path[2].pos,path[3].pos local dx,dy=b.x-a.x,b.y-a.y if dx==0 and dy==0 or (x-a.x)*dx+(y-a.y)*dy>0 and math.abs((x-a.x)*dy-(y-a.y)*dx)/math.sqrt(dx*dx+dy*dy)<15 then table.remove(path,2) else break end end
  local a,b=path[1].pos,path[2].pos lostfor=(lostfor or 0)
  local q=prevpath or a local dx,dy=b.x-q.x,b.y-q.y local l=math.sqrt(dx*dx+dy*dy)
  if l>1 and math.abs((x-q.x)*dy-(y-q.y)*dx)/l>30 then lostfor=lostfor+1 else lostfor=0 end
  if lostfor==0 then prevpath=a end
  if lostfor>60 then plan(goals) lostfor=0 prevpath={x=x,y=y} end
end''')
g('flip=%s'%('true' if os.environ.get('FLIP') else 'false')) # which of two equally short ways to take
# streets every 100 m, side streets, a curved highway with an exit, and a dead end that bends
g(r'''
for i=0,8 do for j=0,8 do node("s"..i.."_"..j,i*100,j*100) end end
for i=0,8 do for j=0,8 do if i<8 then link("s"..i.."_"..j,"s"..(i+1).."_"..j) end if j<8 then link("s"..i.."_"..j,"s"..i.."_"..(j+1)) end end end
for i=1,80 do node("h"..i,800+i*20,800+120*(1-math.cos(i/12))) link(i==1 and "s8_8" or "h"..(i-1),"h"..i) end
for i=1,20 do node("e"..i,places.h40.x+i*18,places.h40.y-i*(4+i*0.9)) link(i==1 and "h40" or "e"..(i-1),"e"..i) end
node("b0",-60,0) node("b1",-60,-70) node("b2",-120,-70) link("s0_0","b0") link("b0","b1") link("b1","b2")''')
v(r'''sent={}; toGame={}; dt=1/60; pos={x=0,y=0,z=0}; dir={x=0,y=1,z=0}; speed=20
socket={udp=function() return {sendto=function(s,d) sent[#sent+1]=d end,close=function() end} end}
damageTracker={getDamage=function() return false end,registerDamageUpdateCallback=function() end}
electrics={values={gearIndex=3}}; beamstate={damage=0}; sensors={gx=0,gy=0,gz=-9.81,gx2=0,gy2=0,gz2=-9.81}
settings={getValue=function() return "imperial" end}; objectId=7; vehiclePath="/vehicles/covet/"; v={data={}}
wheels={wheelCount=0,wheels={}}; playerInfo={firstPlayerSeated=true}; logs={}; log=function(a,b,c) logs[#logs+1]=c end
obj={getEnvTemperature=function() return 293.15 end,getId=function() return 7 end,queueGameEngineLua=function(s,t) toGame[#toGame+1]=t end,getRealdt=function() return dt end,getGroundSpeed=function() return speed end,getGravity=function() return -9.81 end,getPosition=function() return pos end,getDirectionVector=function() return dir end}
graph,places,radius={},{},{}''')
for k in G.eval('places').keys():
    p=G.eval('places')[k]; V.globals().places[k]=V.table(x=p.x,y=p.y,z=0); V.globals().radius[k]=4
    V.globals().graph[k]=V.table(**{str(n):V.table(speedLimit=20) for n in G.eval('links')[k].keys()})
v('powertrain={getDevicesByCategory=function(c) return motors or {} end} mapmgr={mapData={graph=graph,positions=places,radius=radius},requestMap=function() end,findBestRoad=function() end}')
M=v(open(MOD).read()); V.globals().M=M; v('M.onExtensionLoaded()')
bad=0; asked=0; slowest=0; log=[]
def ck(name,ok,info=''):
    global bad; bad+=not ok; print('ok  ' if ok else 'FAIL',name,info)
def step(track=True):
    global asked
    p=V.eval('pos')
    if track: g('track(%f,%f)'%(p.x,p.y))
    for t in list(V.eval('toGame').values()): asked+=1; g(t)
    v('toGame={}')
    for t in list(G.eval('replies').values()): v(t)
    g('replies={} now=now+1/60'); v('M.updateGFX(1/60)')
    for x in V.eval('sent').values():
        if x.startswith(('PCSCANNAV','PCSCANRO')): log.append(x)
        assert len(x)<230
    v('sent={}')
last=lambda:[int(n) for n in [x for x in log if x.startswith('PCSCANNAV')][-1].split('|')[1:]]
def drive(points,speed=20,until=None):
    # goes along these points, and returns every message on the way
    out=[]; p=V.eval('pos'); x,y=p.x,p.y; v('speed=%f'%speed)
    for tx,ty in points:
        while math.hypot(tx-x,ty-y)>speed/60:
            d=math.hypot(tx-x,ty-y); dx,dy=(tx-x)/d,(ty-y)/d; x+=dx*speed/60; y+=dy*speed/60
            v('pos.x,pos.y=%f,%f dir.x,dir.y=%f,%f'%(x,y,dx,dy)); step(); out.append((x,y,last() if log else None))
            if until and until(out[-1][2]): return out
    return out
for i in range(90): step()
ck('no route, no turns',last()[1]==0); ck('knows how to ask the game',not list(V.eval('logs').values()),list(V.eval('logs').values()))
def names(out):
    seen=[]
    for x,y,n in out:
        if n[1] in (1,3) and (not seen or seen[-1][0]!=n[2] or abs(seen[-1][1]-(n[6]-n[3]))>30): seen.append((n[2],n[6]-n[3]))
    return [k for k,_ in seen]
# straight, right, left, there
g('go({x=300,y=390,z=0})'); path=[(q.pos.x,q.pos.y) for q in G.eval('core_groundMarkers.routePlanner.path').values()]
for i in range(20): step()
n=last(); ck('a route shows up by itself',n[1]==1,n); ck('how far is right',abs(n[6]-710)<3,n[6]); ck('time left',25<n[8]<60,n[8])
turns=0
for a,b,c in zip(path,path[1:],path[2:]):
    k=(b[0]-a[0])*(c[1]-b[1])-(b[1]-a[1])*(c[0]-b[0]); turns+=abs(k)>10 and c!=path[-1]
out=drive(path[1:]); got=names(out); ck('every turn and nothing else',len(got)==turns+1 and got[-1]==9 and set(got[:-1])<={2,5},(got,turns))
wrong=0
for x,y,n in out:
    if n[1]==1 and n[2] in (2,5):
        # the distance has to be right within what the car does in 0.1 s
        true=[math.hypot(x-b[0],y-b[1]) for a,b,c in zip(path,path[1:],path[2:]) if abs((b[0]-a[0])*(c[1]-b[1])-(b[1]-a[1])*(c[0]-b[0]))>10]
        wrong+=min(abs(t-n[3]) for t in true)>5 and n[3]<90
ck('distances to the turns',wrong==0,wrong)
dones=[n[7] for _,_,n in out if n[1]==1]; ck('progress only goes up',all(b>=a-1 for a,b in zip(dones,dones[1:])) and dones[-1]>90,(dones[0],dones[-1]))
step(); 
for i in range(30): step()
ck('says when you are there',last()[1]==4,last())
for i in range(400): step()
ck('and stops saying it',last()[1]==0)
# off the route: the game plans again after a while
v('pos.x,pos.y=0,0'); g('car={x=0,y=0} prevpath=nil go({x=0,y=800,z=0})')
drive([(0,195)]); ids=last()[0]; out=drive([(100,200),(200,200),(300,200)],25); states=[n[1] for _,_,n in out]
ck('notices leaving the route',2 in states,sorted(set(states))); i=states.index(2) if 2 in states else 0
wait=[step() for i in range(150)]; states.append(last()[1]); ck('soon enough',math.hypot(out[i][0]-0,out[i][1]-200)<60,round(math.hypot(out[i][0],out[i][1]-200))); ck('takes over the new way',states[-1]==1 and last()[6]>600,last())
# the wrong way
v('pos.x,pos.y=400,100'); g('car={x=400,y=100} prevpath=nil go({x=400,y=700,z=0})')
for i in range(20): step()
out=drive([(400,85)],5); ck('turn around',7 in [n[2] for _,_,n in out],last())
# a side street isn't a turn, a fork in the highway is
v('dir.x,dir.y=0,1 pos.x,pos.y=800,700'); g('car={x=800,y=700} prevpath=nil go({x=places.h70.x,y=places.h70.y,z=0})')
for i in range(20): step()
hw=[(q.pos.x,q.pos.y) for q in G.eval('core_groundMarkers.routePlanner.path').values()]; got=names(drive(hw[1:],40)); ck('along the highway: right, then keep left',got[-1]==9 and len(got)<=3 and got[0]==5,got)
v('pos.x,pos.y=1500,%f'%G.eval('places.h35.y')); g('car={x=1500,y=places.h35.y} stop() prevpath=nil go({x=places.e20.x,y=places.e20.y,z=0})')
for i in range(20): step()
hw=[(q.pos.x,q.pos.y) for q in G.eval('core_groundMarkers.routePlanner.path').values()]; got=names(drive(hw[1:],40)); ck('takes the exit',len(got)==2 and got[0] in (4,5,13),got)
# bends without a junction are quiet
v('pos.x,pos.y=-120,-70'); g('car={x=-120,y=-70} stop() prevpath=nil go({x=0,y=200,z=0})')
for i in range(20): step()
hw=[(q.pos.x,q.pos.y) for q in G.eval('core_groundMarkers.routePlanner.path').values()]; got=names(drive(hw[1:],15)); ck('bends in a road are not turns',got==[2,9],got)
# a stop on the way
v('dir.x,dir.y=0,1 pos.x,pos.y=0,0'); g('car={x=0,y=0} stop() prevpath=nil go({x=0,y=400,z=0},{x=300,y=600,z=0})')
for i in range(20): step()
ck('counts the stops',last()[9]==1 ,last()); hw=[(q.pos.x,q.pos.y) for q in G.eval('core_groundMarkers.routePlanner.path').values()]
out=drive(hw[1:]); got=names(out); ck('stops on the way',got.count(8)<=1 and 8 in [k for _,_,n in out for k in (n[2],n[4])] and got[-1]==9,got)
# the line for the map
pr=lambda a:((ord(a[0])-48)*64+ord(a[1])-48)/4-512
v('dir.x,dir.y=0,1 pos.x,pos.y=0,0'); g('car={x=0,y=0} stop() prevpath=nil go({x=790,y=800,z=0})'); log.clear()
for i in range(30): step()
def shape():
    sets={}
    for x in log:
        if x.startswith('PCSCANROUTE'): f=x.split('|',6); sets[(f[1],f[3],f[4],f[5])]=sets.get((f[1],f[3],f[4],f[5]),{}); sets[(f[1],f[3],f[4],f[5])][int(f[2])]=f[6]
    k=list(sets)[-1]; s=''.join(sets[k][i+1] for i in range(int(k[1]))); return k,[(pr(s[i:])+int(k[2]),pr(s[i+2:])+int(k[3])) for i in range(0,len(s),4)]
k,pts=shape(); want=[(q.pos.x,q.pos.y) for q in G.eval('core_groundMarkers.routePlanner.path').values()]
def off(x,y): return min(math.hypot(x-a[0]-t*(b[0]-a[0]),y-a[1]-t*(b[1]-a[1])) for a,b in zip(want,want[1:]) for t in [max(0,min(1,((x-a[0])*(b[0]-a[0])+(y-a[1])*(b[1]-a[1]))/(((b[0]-a[0])**2+(b[1]-a[1])**2) or 1)))])
ck('the line follows the route',max(off(*q) for q in pts)<1 and len(pts)>=2,len(pts)); ck('and has the same number',int(k[0])==last()[0])
before=len(log); 
if len(sys.argv)>1: # everything the Flipper would get on this drive, for the pictures
    f=open(sys.argv[1],'w'); log[:]=['PCSCANNAV|1|0|0|0|0|0|0|0|0|0']; f.writelines(m+'\n' for m in log); seen=1
    def note(n):
        global seen
        p,d=V.eval('pos'),V.eval('dir')
        f.write('@ %d %d %d\n'%(round(p.x*4),round(p.y*4),round(math.degrees(math.atan2(d.x,d.y))*10)%3600)); f.writelines(m+'\n' for m in log[seen:]); seen=len(log)
    v('M=nil'); V.globals().M=v(open(MOD).read()); v('M.onExtensionLoaded()')
    v('dir.x,dir.y=0,1 pos.x,pos.y=100,100'); g('car={x=100,y=100} stop() prevpath=nil go({x=200,y=300,z=0},{x=300,y=600,z=0},{x=600,y=700,z=0})')
    drive([(q.pos.x,q.pos.y) for q in G.eval('core_groundMarkers.routePlanner.path').values()][1:],18,note)
    for i in range(180): step(); note(0)
    f.close()
# the game's own code was reloaded, or is different from what we know
g('pcScannerNav=nil go({x=100,y=700,z=0})'); before=last()[0]
for i in range(300): step()
ck('starts over after a reload of the game code',last()[0]!=before and last()[1]>0,last())
g('stop()')
for i in range(500): step()
ck('a cancelled route goes away',last()[1]==0)
import time
# a very long route
g('for i=0,3000 do node("z"..i,-5000+i*12,-3000+80*math.sin(i/9)) if i>0 then link("z"..(i-1),"z"..i) end end car={x=-5000,y=-3000} go({x=places.z3000.x,y=places.z3000.y})')
v('pos.x,pos.y=-5000,-3000'); worst=0
for i in range(120):
    a=time.perf_counter(); step(False); worst=max(worst,time.perf_counter()-a)
ck('3000 points',last()[6]>36000 and worst<0.06,'%d m, slowest frame %.1f ms with the pretend game'%(last()[6],worst*1000))
a=time.perf_counter(); v('for i=1,600 do M.updateGFX(1/60) end'); ck('hardly any work for each frame',(time.perf_counter()-a)/600<0.0006,'%.3f ms'%((time.perf_counter()-a)/600*1000))
v('toGame={}'); g('core_groundMarkers.routePlanner.path={{pos=5},{pos=6},{pos=7}}')
for i in range(40): step(False)
ck('something unknown only stops the navigation',any('no navigation' in x for x in V.eval('logs').values()) and len(list(V.eval('logs').values()))==1,list(V.eval('logs').values()))
g('go({x=300,y=400,z=0})')
for i in range(700): step(False)
ck('and it tries again later',last()[1]>0)
sys.exit(1 if bad else 0)
