-- PC Scanner for Project Zomboid (Build 42)
--
-- Writes what your own character is up to in a small text file, a few times a second. The PC Scanner program on this
-- PC reads it and shows it on your PC Scanner. The file is in this mod's own storage folder:
-- Zomboid/mod_storage/pcscanner/live.txt
--
-- It only reads, and only things about you: no zombies, no other players, no places you haven't found yet. The weather is the only
-- thing that's a bit of a cheat, and the radio in the game tells you that too. If you're
-- infected by a zombie it doesn't say so either, because the game keeps that a secret too.
--
-- What's in the file, one thing on each line, with -1 for anything the game didn't say:
--   PCSCANPZ|1|number|game version|multiplayer 0/1|paused 0/1|dead 0/1
--   STAT|health|hunger|thirst|fatigue|endurance|pain|stress|panic|boredom|unhappiness|sickness|wetness (0-100)
--       |temperature x10|load x10|most you can carry x10
--   LIFE|hours survived|zombies killed|hour|minute|day|month
--   MOOD|a level from 0 to 4 for each of MOODS
--   BODY|health,injuries,pain for each of the 17 body parts, see INJURIES
--   DO|kind|done in 1/1000|seconds left|page|pages|what
--   POS|x|y|floor|direction in degrees, 0 is north|moving 0/1
--   CAR|x|y (the last one you were in)
--   KNOWN|x|y|which of 32 by 32 blocks of 32 squares you've found, in hex, from that corner
--   NOTE|x|y|text (what you put on the game's own map yourself)
--   SKILL|level|progress 0-100|name
--   SKY|kind|temperature x10|wind in km/h|humidity 0-100|sunrise|sunset (minutes)|season
--   DAY|0 is today|kind|coldest|warmest|-1|-1, see WEATHER
--   NEXT|in how many hours it starts to rain (0 if it's here, -1 if it stays dry)|in how many hours it's over|kind
--   END|number

local FILE = "live.txt"
local EVERY = 250 -- milliseconds

local MOODS = {"ENDURANCE", "TIRED", "HUNGRY", "PANIC", "SICK", "BORED", "UNHAPPY", "BLEEDING", "WET", "HAS_A_COLD", "ANGRY", "STRESS",
  "THIRST", "INJURED", "PAIN", "HEAVY_LOAD", "DRUNK", "HYPERTHERMIA", "HYPOTHERMIA", "WINDCHILL", "CANT_SPRINT", "UNCOMFORTABLE",
  "NOXIOUS_SMELL", "FOOD_EATEN"}

-- What each kind of action counts as. Everything else is 1, with its own name.
local READ, EAT, CRAFT, HEAL, TRAIN, SLEEP, REST = 2, 3, 4, 5, 6, 7, 8
local kinds = {
  ISReadABook = READ, ISReadMapItem = READ, ISReadWorldMap = READ, ISResearchRecipe = READ,
  ISEatFoodAction = EAT, ISDrinkFluidAction = EAT, ISDrinkFromBottle = EAT, ISTakePillAction = EAT, ISTakeWaterAction = EAT,
  ISCraftAction = CRAFT, ISHandcraftAction = CRAFT, ISBuildAction = CRAFT, ISMultiStageBuild = CRAFT, ISRepairClothing = CRAFT, ISFixAction = CRAFT,
  ISApplyBandage = HEAL, ISStitch = HEAL, ISSplint = HEAL, ISDisinfect = HEAL, ISRemoveGlass = HEAL, ISRemoveBullet = HEAL, ISCleanBurn = HEAL,
  ISComfreyCataplasm = HEAL, ISGarlicCataplasm = HEAL, ISPlantainCataplasm = HEAL, ISMedicalCheckAction = HEAL,
  ISFitnessAction = TRAIN, ISRestAction = REST, ISGetOnBedAction = REST, ISSitOnGround = REST
}

local storage, failed, count = nil, false, 0
local last, tick = 0, 0
local car -- where the last vehicle was
local parts = {body = "", mood = "", notes = "", skills = "", known = "", sky = ""}

local function whole(x)
  x = tonumber(x)
  if not x or x ~= x or x > 1e9 or x < -1e9 then return -1 end
  return math.floor(x + 0.5)
end

local function clean(text, most)
  text = tostring(text or ""):gsub("[|\r\n\t*,]", " "):gsub("%s+", " ")
  if #text > most then text = text:sub(1, most) end
  return text
end

-- A stat as 0 to 100, whatever its own scale is
local function percent(stats, name)
  local kind = CharacterStat and CharacterStat[name]
  if not kind then return -1 end
  return whole(stats:get(kind) * 100 / kind:getMaximumValue())
end

local function statLine(player, body)
  local s = player:getStats()
  local warm = CharacterStat and CharacterStat.TEMPERATURE and s:get(CharacterStat.TEMPERATURE) or nil
  return string.format("STAT|%d|%d|%d|%d|%d|%d|%d|%d|%d|%d|%d|%d|%d|%d|%d", whole(body:getOverallBodyHealth()),
    percent(s, "HUNGER"), percent(s, "THIRST"), percent(s, "FATIGUE"), percent(s, "ENDURANCE"), percent(s, "PAIN"), percent(s, "STRESS"),
    percent(s, "PANIC"), percent(s, "BOREDOM"), percent(s, "UNHAPPINESS"), percent(s, "SICKNESS"), percent(s, "WETNESS"),
    warm and warm > 10 and whole(warm * 10) or -1, whole(player:getInventoryWeight() * 10), whole(player:getMaxWeight() * 10))
end

local function lifeLine(player)
  local t = getGameTime()
  return string.format("LIFE|%d|%d|%d|%d|%d|%d", math.floor(player:getHoursSurvived()), whole(player:getZombieKills()), t:getHour(), t:getMinutes(),
    t:getDay() + 1, t:getMonth() + 1)
end

local function moodLine(player)
  local all, list = player:getMoodles(), {}
  for i, name in ipairs(MOODS) do
    local kind = MoodleType and MoodleType[name]
    list[i] = kind and tostring(math.max(0, math.min(4, all:getMoodleLevel(kind)))) or "0"
  end
  return "MOOD|" .. table.concat(list)
end

-- INJURIES: 1 bleeding, 2 scratch, 4 cut, 8 bite, 16 burn, 32 fracture, 64 deep wound, 128 infected wound, 256 bandaged, 512 the
-- bandage is dirty, 1024 splint, 2048 glass in it, 4096 a bullet in it, 8192 stitched
local function bodyLine(body)
  local list, all = {}, body:getBodyParts()
  for i = 0, math.min(17, all:size()) - 1 do
    local b = all:get(i)
    local hurt = (b:bleeding() and 1 or 0) + (b:scratched() and 2 or 0) + (b:isCut() and 4 or 0) + (b:bitten() and 8 or 0) + (b:getBurnTime() > 0 and 16 or 0)
      + (b:getFractureTime() > 0 and 32 or 0) + (b:deepWounded() and 64 or 0) + (b:isInfectedWound() and 128 or 0) + (b:bandaged() and 256 or 0)
      + (b:bandaged() and b:isBandageDirty() and 512 or 0) + (b:isSplint() and 1024 or 0) + (b:haveGlass() and 2048 or 0) + (b:haveBullet() and 4096 or 0)
      + (b:stitched() and 8192 or 0)
    list[#list + 1] = string.format("%d,%d,%d", whole(b:getHealth()), hurt, whole(b:getPain()))
  end
  return "BODY|" .. table.concat(list, "|")
end

-- How long it still takes, from how fast it went in the last few seconds. That also works while time runs faster.
local pace = {}
local function timeLeft(action, done, now)
  if pace.action ~= action or done < (pace.done or 0) then pace = {action = action, done = done, at = now, from = done, since = now, left = -1} end
  if now - pace.since >= 1500 then
    local speed = (done - pace.from) / (now - pace.since)
    if speed > 0 then pace.left = math.floor((1 - done) / speed / 1000 + 0.5) end
    pace.from, pace.since = done, now
  end
  pace.done = done
  return pace.left
end

-- Exercise ends at a time on the game's calendar. That only moves in whole minutes, a few seconds apart, and its seconds
-- mean nothing. The time of day is smooth, so that says how far into the minute it is.
local function exercise(from, to)
  local t = getGameTime()
  local minute = (t:getTimeOfDay() * 60) % 1
  local clock = (math.floor(t:getCalender():getTimeInMillis() / 60000) + minute) * 60000
  from, to = math.floor(from / 60000) * 60000, math.floor(to / 60000) * 60000
  if to <= from then return -1, -1 end
  local speed = t:getTrueMultiplier() -- more than 1 when you fast-forward
  if not speed or speed < 1 then speed = 1 end
  local left = math.max(0, to - clock) / 1000 * t:getMinutesPerDay() / 1440 / speed
  return math.max(0, math.min(1, (clock - from) / (to - from))), math.floor(left + 0.5)
end

local function doLine(player, now)
  if player:isAsleep() then return "DO|" .. SLEEP .. "|-1|-1|0|0|" end
  local queue = ISTimedActionQueue and ISTimedActionQueue.queues and ISTimedActionQueue.queues[player]
  local a = queue and queue.queue and queue.queue[1]
  if a and a.action then
    local kind, name = kinds[a.Type] or 1, nil
    local done, page, pages, left = -1, 0, 0, nil
    if a.maxTime and a.maxTime > 0 then done = math.max(0, math.min(1, a.action:getJobDelta())) end
    if kind == TRAIN then
      name = a.exeData and a.exeData.name or a.exercise
      if a.startMS and a.endMS then done, left = exercise(a.startMS, a.endMS) end
    elseif a.item and type(a.item) ~= "string" and a.item.getName then
      name = a.item:getName()
      if a.Type == "ISReadABook" and a.item:getNumberOfPages() > 0 then
        pages = a.item:getNumberOfPages()
        page = math.max(0, a.item:getAlreadyReadPages())
      end
    end
    if kind == CRAFT and a.craftRecipe and a.craftRecipe.getTranslationName then name = a.craftRecipe:getTranslationName() end
    -- "ISFixGenerator" says enough by itself
    if not name then name = a.jobType or tostring(a.Type or ""):gsub("^IS", ""):gsub("Action$", ""):gsub("(%l)(%u)", "%1 %2") end
    return string.format("DO|%d|%d|%d|%d|%d|%s", kind, done < 0 and -1 or math.floor(done * 1000), left or (done > 0 and timeLeft(a, done, now) or -1), page, pages, clean(name, 40))
  end
  pace = {}
  local ride = player:getVehicle()
  local way = ride and (ride:isDriver(player) and "Driving" or "In a vehicle") or player:isSprinting() and "Sprinting" or player:isRunning() and "Running"
    or player:isSneaking() and "Sneaking" or player:isPlayerMoving() and "Walking" or player:isSitting() and "Sitting" or "Standing around"
  return "DO|0|-1|-1|0|0|" .. way
end

local function placeLines(player)
  local ride = player:getVehicle()
  if ride then car = {whole(ride:getX()), whole(ride:getY())} end
  -- In the game 0 degrees is east and it goes on clockwise, with north at the top of the map
  local text = string.format("POS|%d|%d|%d|%d|%d", math.floor(player:getX()), math.floor(player:getY()), math.floor(player:getZ()),
    (whole(player:getDirectionAngle()) + 90) % 360, (player:isPlayerMoving() or ride) and 1 or 0)
  if car then text = text .. "\n" .. string.format("CAR|%d|%d", car[1], car[2]) end
  return text
end

-- Which blocks around you are on your map already. A few at a time, so that the game never has to wait for it.
local scan = {row = 32}
local function scanMap(player)
  if not WorldMapVisited then return end
  if scan.row >= 32 then
    if scan.bits then parts.known = string.format("KNOWN|%d|%d|%s", scan.x, scan.y, table.concat(scan.bits)) end
    scan = {x = (math.floor(player:getX() / 32) - 16) * 32, y = (math.floor(player:getY() / 32) - 16) * 32, row = 0, bits = {}}
  end
  local map = WorldMapVisited.getInstance()
  for _ = 1, 2 do
    if scan.row < 32 then
      for four = 0, 7 do
        local n = 0
        for i = 0, 3 do
          local x, y = scan.x + (four * 4 + i) * 32, scan.y + scan.row * 32
          n = n * 2 + (x >= 0 and y >= 0 and map:isKnown(x + 2, y + 2, x + 29, y + 29) and 1 or 0)
        end
        scan.bits[#scan.bits + 1] = string.format("%x", n)
      end
      scan.row = scan.row + 1
    end
  end
end

-- What you wrote or stuck on the game's map yourself. It's known once the map was opened.
local function noteLines(player)
  local ui = ISWorldMap_instance
  local api = ui and ui.mapAPI and ui.mapAPI:getSymbolsAPIv2()
  if not api then return "" end
  local list, x, y = {}, player:getX(), player:getY()
  for i = 0, math.min(400, api:getSymbolCount()) - 1 do
    local s = api:getSymbolByIndex(i)
    if s and s:isUserDefined() then
      local far = (s:getWorldX() - x) ^ 2 + (s:getWorldY() - y) ^ 2
      if far < 1000000 then list[#list + 1] = {far, string.format("NOTE|%d|%d|%s", whole(s:getWorldX()), whole(s:getWorldY()), s:isText() and clean(s:getTranslatedText(), 20) or "")} end
    end
  end
  table.sort(list, function(a, b) return a[1] < b[1] end)
  local text = {}
  for i = 1, math.min(10, #list) do text[i] = list[i][2] end
  return table.concat(text, "\n")
end

local function skillLines(player)
  local text, xp = {}, player:getXp()
  for i = 0, PerkFactory.PerkList:size() - 1 do
    local perk = PerkFactory.PerkList:get(i)
    if perk:getParent() ~= Perks.None and #text < 40 then
      local level, done = player:getPerkLevel(perk), 100
      if level < 10 then
        local need = perk:getXpForLevel(level + 1)
        done = need > 0 and math.max(0, math.min(100, whole((xp:getXP(perk) - perk:getTotalXpForLevel(level)) * 100 / need))) or 0
      end
      text[#text + 1] = string.format("SKILL|%d|%d|%s", level, done, clean(perk:getName(), 15))
    end
  end
  return table.concat(text, "\n")
end

-- WEATHER: 0 sunny, 1 some clouds, 2 cloudy, 3 fog, 4 rain, 5 heavy rain, 6 thunderstorm, 7 snow, 8 blizzard, 9 tropical storm
local function cover(clouds, fog)
  return fog and 3 or clouds > 0.7 and 2 or clouds > 0.35 and 1 or 0
end

-- Bad weather comes in fronts that can take days, but they have parts, and it's dry in some of them. This is what each part
-- brings. 0 and 4 are the light rain at the start and the end. 9 isn't here because that's a dry break.
local PARTS = {[0] = 4, [1] = 4, [2] = 5, [3] = 6, [4] = 4, [5] = 4, [6] = 4, [7] = 8, [8] = 9, [11] = 6}

-- Every wet part from now on, in hours from now. The front that's here now says when its parts begin. The forecast has the ones
-- after it, and the game never starts one before the last one is over.
local function wetParts(sky, days)
  local time = getGameTime()
  local age, hour, list, free = time:getWorldAgeHours(), time:getTimeOfDay(), {}, -1000
  local function add(front, move)
    local all = front:getWeatherStages()
    for i = 0, all:size() - 1 do
      local s = all:get(i)
      local from, to, id = s:getStageStart() + move, s:getStageEnd() + move, s:getStageID()
      if PARTS[id] and to > 0 then list[#list + 1] = {from = math.max(0, from), to = to, kind = PARTS[id], light = id == 0 or id == 4} end
      free = math.max(free, to)
    end
  end
  local here = sky:getWeatherPeriod()
  if here and here:isRunning() and here:getWeatherStages():size() > 0 then add(here, -age) end
  for n = -4, 4 do
    local d = days:getForecast(n)
    local front = d and d:isWeatherStarts() and d:getWeatherPeriod()
    if front and front:getWeatherStages():size() > 0 then
      local from = n * 24 + d:getWeatherStartTime() - hour
      -- On a server your game doesn't know about the front that's here, so there the forecast has to do
      if from >= free and (from > 0 or isClient()) then add(front, from - front:getWeatherStages():get(0):getStageStart()) end
    end
  end
  return list, hour
end

-- The same plan that the weather channel on the radio reads from
local function skyLines()
  local sky = getClimateManager and getClimateManager()
  if not sky then return "" end
  local days, today = sky:getClimateForecaster(), nil
  local text = {}
  local wet, hour = {}, 0
  if days then wet, hour = wetParts(sky, days) end
  local cold = {}
  for n = 0, 4 do
    local d = days and days:getForecast(n)
    if d then
      if n == 0 then today = d end
      cold[n] = d:isChanceOnSnow() and d:getTemperature():getTotalMean() < 0
      local kind, worst, hours = cover(d:getCloudiness():getTotalMean(), d:isHasFog()), 0, 0
      for _, w in ipairs(wet) do
        local long = math.min(w.to, n * 24 + 24 - hour) - math.max(w.from, n * 24 - hour)
        if long > 0 and not w.light then
          hours = hours + long
          if long >= 1 then worst = math.max(worst, w.kind) end
        end
      end
      -- A short shower doesn't make it a rainy day, but a storm does
      if worst >= 6 or (worst > 0 and hours >= 3) then kind = worst < 6 and cold[n] and 7 or worst
      elseif hours > 0 and kind < 2 then kind = 2 end
      text[#text + 1] = string.format("DAY|%d|%d|%d|%d|-1|-1", n, kind, whole(d:getTemperature():getTotalMin()), whole(d:getTemperature():getTotalMax()))
    end
  end
  -- When it starts, or when it stops if it's here already. Breaks of less than 2 hours don't count.
  local from, to, worst = -1, -1, 0
  for _, w in ipairs(wet) do
    if from >= 0 and w.from > to + 2 then break end
    if from < 0 then from = w.from end
    to, worst = math.max(to, w.to), math.max(worst, w.kind)
  end
  if worst > 0 and worst < 6 and cold[math.floor((from + hour) / 24)] then worst = 7 end
  if days then text[#text + 1] = string.format("NEXT|%d|%d|%d", math.ceil(from), math.ceil(to), worst) end
  local kind = cover(sky:getCloudIntensity(), sky:getFogIntensity() > 0.3)
  local now = sky:getWeatherPeriod()
  if sky:isSnowing() then kind = now and now:isBlizzard() and 8 or 7
  elseif sky:isRaining() then kind = now and now:isTropicalStorm() and 9 or sky:getIsThunderStorming() and 6 or sky:getRainIntensity() > 0.6 and 5 or 4 end
  text[#text + 1] = string.format("SKY|%d|%d|%d|%d|%d|%d|%s", kind, whole(sky:getTemperature() * 10), whole(sky:getWindspeedKph()), whole(sky:getHumidity() * 100),
    today and whole(today:getDawn() * 60) or -1, today and whole(today:getDusk() * 60) or -1, clean(sky:getSeasonName(), 14))
  return table.concat(text, "\n")
end

local function write(player, now)
  local body = player:getBodyDamage()
  tick = tick + 1
  scanMap(player)
  -- Things that don't change quickly take turns
  if tick % 4 == 1 then parts.body = bodyLine(body) end
  if tick % 4 == 2 then parts.mood = moodLine(player) end
  if tick % 40 == 3 then parts.skills = skillLines(player) end
  if tick % 40 == 23 then parts.notes = noteLines(player) end
  if tick % 12 == 4 then parts.sky = skyLines() end
  count = count % 99999 + 1
  local text = {string.format("PCSCANPZ|1|%d|%s|%d|%d|%d", count, clean(getCore():getVersionNumber(), 20), isClient() and 1 or 0, isGamePaused() and 1 or 0, player:isDead() and 1 or 0),
    statLine(player, body), lifeLine(player), parts.mood, parts.body, doLine(player, now), placeLines(player), parts.known, parts.notes, parts.skills, parts.sky}
  storage = storage or getModStorage("PCScanner")
  local file = storage:writer(FILE)
  if not file then return end
  for i = 1, #text do
    if text[i] ~= "" then file:write(text[i] .. "\n") end
  end
  file:write("END|" .. count .. "\n")
  file:close()
end

local function update()
  if failed then return end
  local now = getTimestampMs()
  if now - last < EVERY then return end
  last = now
  local player = getSpecificPlayer(0)
  if not player then return end
  -- If a new version of the game changed something, stop instead of bothering you
  local ok, problem = pcall(write, player, now)
  if not ok then
    failed = true
    print("PC Scanner stopped: " .. tostring(problem))
  end
end

local function start()
  failed, tick, scan, car, pace = false, 0, {row = 32}, nil, {}
  parts = {body = "", mood = "", notes = "", skills = "", known = "", sky = ""}
end

Events.OnGameStart.Add(start)
Events.OnTickEvenPaused.Add(update)
