# Runs the Project Zomboid mod in a pretend game, without Project Zomboid. Needs "pip install lupa".
import os,sys
from lupa import luajit21 as lj
here=os.path.dirname(os.path.abspath(__file__)); MOD=os.path.join(here,'../Source/Project Zomboid mod/PCScanner/42/media/lua/client/PCScanner.lua')
L=lj.LuaRuntime(); r=L.execute; bad=0
r(r'''
clock=1000; files={}; logs={}; print=function(...) logs[#logs+1]=table.concat({...}," ") end
local function hook() return {Add=function(f) hooks=hooks or {} hooks[#hooks+1]=f end} end
Events={OnGameStart={Add=function(f) onstart=f end},OnTickEvenPaused={Add=function(f) ontick=f end}}
function getTimestampMs() return clock end
function getModStorage(id) assert(id=="PCScanner") return {writer=function(s,name) local text="" return {write=function(f,t) text=text..t end,close=function() files[name]=text writes=(writes or 0)+1 end} end} end
function getCore() return {getVersionNumber=function() return "42.23.0" end} end
function isClient() return false end function isGamePaused() return paused or false end
local function stat(most) return {getMaximumValue=function() return most end} end
CharacterStat={HUNGER=stat(1),THIRST=stat(1),FATIGUE=stat(1),ENDURANCE=stat(1),PAIN=stat(100),STRESS=stat(1),PANIC=stat(100),BOREDOM=stat(100),UNHAPPINESS=stat(100),SICKNESS=stat(1),WETNESS=stat(100),TEMPERATURE=stat(40)}
V={[CharacterStat.HUNGER]=0.42,[CharacterStat.THIRST]=0.1,[CharacterStat.FATIGUE]=0.333,[CharacterStat.ENDURANCE]=0.95,[CharacterStat.PAIN]=12,[CharacterStat.PANIC]=0,[CharacterStat.TEMPERATURE]=36.97}
MoodleType=setmetatable({},{__index=function(t,k) return k end}); moods={HUNGRY=2,WET=1}
Perks={None={}}
function perk(name,level,xp) return {getParent=function() return "x" end,getXpForLevel=function(_,l) return l*100 end,getTotalXpForLevel=function(_,l) return l*(l+1)*50 end,getName=function() return name end,level=level,xp=xp} end
list={perk("Fitness",5,1500+300),perk("Long Blunt",0,25),perk("Carpentry",10,99999),{getParent=function() return Perks.None end}}
PerkFactory={PerkList={size=function() return #list end,get=function(_,i) return list[i+1] end}}
part={} for i=1,17 do part[i]={hp=100} end
local function yes(k) return function(s) return s[k] or false end end local function num(k) return function(s) return s[k] or 0 end end
for i=1,17 do local p=part[i] p.getHealth=num("hp") p.getPain=num("pain") p.getBurnTime=num("burn") p.getFractureTime=num("frac")
 for f,k in pairs({bleeding="bl",scratched="sc",isCut="cu",bitten="bi",deepWounded="dw",isInfectedWound="iw",bandaged="ba",isBandageDirty="bd",isSplint="sp",haveGlass="gl",haveBullet="bu",stitched="st"}) do p[f]=yes(k) end end
time={getHour=function() return 14 end,getMinutes=function() return 5 end,getDay=function() return 8 end,getMonth=function() return 6 end,getCalender=function() return {getTimeInMillis=function() return cal or 0 end} end}
function getGameTime() return time end
known=function(x1,y1,x2,y2) return x1>=10880 end
WorldMapVisited={getInstance=function() return {isKnown=function(_,a,b,c,d) return known(a,b,c,d) end} end}
pos={x=10900.6,y=9800.2,z=1,a=-90}
P={getStats=function() return {get=function(_,k) return V[k] or 0 end} end,getBodyDamage=function() return {getOverallBodyHealth=function() return 87.6 end,getBodyParts=function() return {size=function() return 17 end,get=function(_,i) return part[i+1] end} end} end,
 getInventoryWeight=function() return 9.66 end,getMaxWeight=function() return 14 end,getHoursSurvived=function() return 200.4 end,getZombieKills=function() return 37 end,getMoodles=function() return {getMoodleLevel=function(_,k) return moods[k] or 0 end} end,
 getX=function() return pos.x end,getY=function() return pos.y end,getZ=function() return pos.z end,getDirectionAngle=function() return pos.a end,isPlayerMoving=function() return false end,isAsleep=function() return asleep or false end,getVehicle=function() return ride end,
 isSprinting=function() return false end,isRunning=function() return false end,isSneaking=function() return true end,isSitting=function() return false end,isDead=function() return dead or false end,getPerkLevel=function(_,p) return p.level end,getXp=function() return {getXP=function(_,p) return p.xp end} end}
function getSpecificPlayer(n) if noplayer then return nil end return P end
ISTimedActionQueue={queues={}}
function run(ms) for i=1,ms/50 do clock=clock+50 ontick() end return files["live.txt"] end
''')
r(open(MOD).read()); g=L.globals(); r('onstart()')
r(r"""
local function v(a,b,c) return {getTotalMean=function() return a end,getTotalMin=function() return b end,getTotalMax=function() return c end} end
function day(o) local d={} for k,x in pairs({isWeatherStarts="starts",isHasFog="fog",isChanceOnSnow="cold",isHasStorm="storm",isHasHeavyRain="heavy",isHasTropicalStorm="trop",isHasBlizzard="bliz"}) do d[k]=function() return o[x] or false end end
 d.getWeatherOverlap=function() return o.over end d.getCloudiness=function() return v(o.clouds or 0) end d.getTemperature=function() return v((o.low+o.high)/2,o.low,o.high) end d.getWeatherStartTime=function() return 14.2 end d.getWeatherEndTime=function() return 22 end d.getDawn=function() return 5.9 end d.getDusk=function() return 20.5 end return d end
function front(at,list) local st={} for k,x in ipairs(list) do local from=at at=at+x[2] local to=at st[k]={getStageID=function() return x[1] end,getStageStart=function() return from end,getStageEnd=function() return to end} end
 return {isRunning=function() return true end,isBlizzard=function() return false end,isTropicalStorm=function() return false end,getWeatherStages=function() return {size=function() return #st end,get=function(_,n) return st[n+1] end} end} end
age=1000 time.getWorldAgeHours=function() return age end time.getTimeOfDay=function() return 14 end
function start(d,at,list) d.isWeatherStarts=function() return true end d.getWeatherStartTime=function() return at end local f=front(5000,list) d.getWeatherPeriod=function() return f end return d end
D={[-1]=start(day({low=1,high=2}),3,{{0,2},{1,90}}),[0]=day({clouds=0.5,low=16.4,high=27.2}),[1]=start(day({clouds=0.2,low=15,high=24}),14,{{0,2},{1,3},{4,1},{9,3},{3,6},{4,2}}),[2]=day({clouds=0.1,low=14,high=20}),[3]=start(day({low=10,high=18}),6,{{0,1},{1,2},{4,2}}),[4]=start(day({cold=true,low=-8,high=-1}),1,{{0,2},{2,9},{4,2}})}
sky={rain=false}; function getClimateManager() return {getClimateForecaster=function() return {getForecast=function(_,n) return D[n] end} end,getCloudIntensity=function() return 0.1 end,getFogIntensity=function() return 0 end,getWeatherPeriod=function() return here end,isSnowing=function() return false end,isRaining=function() return sky.rain end,getIsThunderStorming=function() return false end,getRainIntensity=function() return 0.8 end,getTemperature=function() return 24.32 end,getWindspeedKph=function() return 11.7 end,getHumidity=function() return 0.55 end,getSeasonName=function() return "Summer" end} end
""")
def look(code='',ms=300):
    r(code); return {x.split('|')[0]:x for x in (g.run(ms) or '').splitlines()}
def check(name,ok,got=''):
    global bad; bad+=not ok; print('ok  ' if ok else 'FAIL',name,'->',got)
n=g.writes or 0; d=look('',12000); w=(g.writes or 0)-n
check('about four times a second',40<=w<=49,w)
check('the start and the end match',d['PCSCANPZ'].split('|')[2]==d['END'].split('|')[1] and d['PCSCANPZ'].endswith('|42.23.0|0|0|0'),d['PCSCANPZ'])
check('stats',d['STAT']=='STAT|88|42|10|33|95|12|0|0|0|0|0|0|370|97|140',d['STAT'])
check('life',d['LIFE']=='LIFE|200|37|14|5|9|7',d['LIFE'])
check('moods',d['MOOD']=='MOOD|002000001000000000000000',d['MOOD'])
check('skills',[x for x in g.files['live.txt'].splitlines() if x.startswith('SKILL')]==['SKILL|5|50|Fitness','SKILL|0|25|Long Blunt','SKILL|10|100|Carpentry'],d['SKILL'])
w=[x for x in g.files['live.txt'].splitlines() if x[:3] in ('SKY','DAY','NEX')]
check('the weather',w==['DAY|0|1|16|27|-1|-1','DAY|1|6|15|24|-1|-1','DAY|2|6|14|20|-1|-1','DAY|3|2|10|18|-1|-1','DAY|4|7|-8|-1|-1|-1','NEXT|24|30|4','SKY|0|243|12|55|354|1230|Summer'],w)
k=d['KNOWN'].split('|'); check('only the found part of the map',k[1:3]==['10368','9280'] and len(k[3])==256 and k[3][:8]=='0000ffff',k[1:3]+[k[3][:8]])
check('where you are, facing north',d['POS']=='POS|10900|9800|1|0|0',d['POS']); check('nothing going on',d['DO']=='DO|0|-1|-1|0|0|Sneaking',d['DO'])
d=look('part[1].hp=60 part[1].bl=true part[1].bi=true part[1].pain=30 part[17].ba=true part[17].bd=true part[17].frac=5 part[17].sp=true',1500)
b=d['BODY'].split('|'); check('injuries',b[1]=='60,9,30' and b[17]=='100,1824,0' and len(b)==18,b[1]+' '+b[17])
check('says nothing about a zombie infection','nfect' not in g.files['live.txt'])
r('''book={getName=function() return "Carpentry Vol. 1, new|" end,getNumberOfPages=function() return 220 end,getAlreadyReadPages=function() return math.floor(220*prog) end} prog=0.2
act={Type="ISReadABook",item=book,maxTime=1000,action={getJobDelta=function() return prog end}} ISTimedActionQueue.queues[P]={queue={act}}''')
r('for i=1,40 do prog=prog+0.001 run(100) end'); d=look(); f=d['DO'].split('|')
check('reading, with the pages and the time left',f[1]=='2' and f[4]=='52' and f[5]=='220' and 70<=int(f[3])<=82 and f[6].startswith('Carpentry Vol. 1 new'),d['DO'])
d=look('ISTimedActionQueue.queues[P]={queue={{Type="ISFixGenerator",maxTime=100,action={getJobDelta=function() return 0.5 end}}}}'); check('something else by its own name',d['DO'].split('|')[1]=='1' and d['DO'].endswith('|Fix Generator'),d['DO'])
r("""tod,mpd,mult=14.0,60,1
time.getCalender=function() return {getTimeInMillis=function() return math.floor(tod*60)*60000+37123 end} end time.getTimeOfDay=function() return tod end time.getMinutesPerDay=function() return mpd end time.getTrueMultiplier=function() return mult end
fit={Type="ISFitnessAction",exercise="squats",startMS=840*60000+37123,endMS=860*60000+37123,maxTime=-1,action={getJobDelta=function() return 0 end}} ISTimedActionQueue.queues[P]={queue={fit}}""")
lefts=[]
for i in range(100): # 20 game minutes are 50 real seconds, half a second at a time
    d=look('tod=14+%d*0.5*24/3600'%i,500); lefts.append(int(d['DO'].split('|')[3]))
check('exercise counts down evenly',lefts[0]==50 and lefts[-1]<=1 and all(0<=a-b<=1 for a,b in zip(lefts,lefts[1:])),lefts)
d=look('tod=14+10/60'); check('exercise',d['DO'].startswith('DO|6|500|25|') and d['DO'].endswith('squats'),d['DO'])
d=look('mult=5'); check('exercise, fast forward',d['DO'].startswith('DO|6|500|5|'),d['DO'])
d=look('ISTimedActionQueue.queues={} asleep=true'); check('sleeping',d['DO'].startswith('DO|7|'),d['DO'])
d=look('asleep=false ride={getX=function() return 11000 end,getY=function() return 9000 end,isDriver=function() return true end}'); check('driving',d['DO'].endswith('Driving') and d['CAR']=='CAR|11000|9000',d['CAR'])
def wx(code): look(code,4000); return [x for x in g.files['live.txt'].splitlines() if x[:3] in ('DAY','NEX')]
w=wx('here=front(990,{{0,2},{5,12},{9,3},{2,4},{4,2}})'); check('a front that is here now',w[5]=='NEXT|0|4|4' and w[0].startswith('DAY|0|5|') and w[1].startswith('DAY|1|6|'),w)
w=wx('here=front(998,{{0,2},{5,40},{4,2}})'); check('the next one only comes when this one is over',w[5]=='NEXT|0|42|4' and [x.split('|')[2] for x in w[:5]]==['4','4','4','2','7'],w)
w=wx('here=nil CL=isClient isClient=function() return true end'); check('on a server the forecast has to do',w[5].startswith('NEXT|0|'),w)
w=wx('isClient=CL OLD=D D={} for n=0,4 do D[n]=day({clouds=0.1,low=10,high=20}) end'); check('no rain',w[5]=='NEXT|-1|-1|0' and all(x.split('|')[2]=='0' for x in w[:5]),w); wx('D=OLD')
d=look('sky.rain=true',4000); check('heavy rain now',d['SKY'].startswith('SKY|5|'),d['SKY'])
d=look('ride=nil'); check('it remembers where the car is',d['CAR']=='CAR|11000|9000',d['CAR'])
r('''notes={{10950,9810,"loot | here",true,true},{10910,9800,"",true,false},{1,1,"far",true,true},{10900,9800,"the game's own",false,true}}
ISWorldMap_instance={mapAPI={getSymbolsAPIv2=function() return {getSymbolCount=function() return #notes end,getSymbolByIndex=function(_,i) local n=notes[i+1] return {isUserDefined=function() return n[4] end,getWorldX=function() return n[1] end,getWorldY=function() return n[2] end,isText=function() return n[5] end,getTranslatedText=function() return n[3] end} end} end}}''')
look('',12000); t=[x for x in g.files['live.txt'].splitlines() if x.startswith('NOTE')]; check('your own notes, the nearest first',t==['NOTE|10910|9800|','NOTE|10950|9810|loot here'],t)
d=look('paused=true'); check('paused',d['PCSCANPZ'].endswith('|1|0'),d['PCSCANPZ']); d=look('paused=false dead=true'); check('dead',d['PCSCANPZ'].endswith('|0|1'),d['PCSCANPZ'])
r('dead=false CharacterStat.STRESS=nil CharacterStat.TEMPERATURE=nil'); d=look(); check('something that is missing says so',d['STAT'].split('|')[7]=='-1' and d['STAT'].split('|')[13]=='-1',d['STAT'])
n=g.writes; look('noplayer=true',2000); check('nothing in the menu',g.writes==n)
r('noplayer=false P.getStats=function() error("changed") end'); look('',1000); n=g.writes; look('',2000); check('a changed game only stops this mod',g.writes==n and L.eval('#logs')==1,L.eval('logs[1]'))
r('P.getStats=function() return {get=function(_,k) return V[k] or 0 end} end onstart()'); look('',600); check('and the next save tries again',g.writes>n)
if bad: sys.exit(1)
