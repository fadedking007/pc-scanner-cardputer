-- PC Scanner dashboard for BeamNG.drive
--
-- Sends short text messages to PC Scanner on this same PC (127.0.0.1, port 4444): speed, revs and
-- the rest of the dashboard about 40 times a second, and warning lights, broken parts, the car's
-- name, resets and jumps about 10 times a second. It also sends the roads around the car, the speed limit, brake
-- temperatures, the shape of the land, and the route that's set on the game's map. No game settings are needed.
-- It only reads values. It never changes anything about the car or the game.

local M = {}

local udp
local timer, driveTimer = 0, 0
local resets = 0
local jump, bestJump = 0, 0
local hit, calm, lastDamage, hurt = 0, 1.5, 0, 9 -- crashes, see feelCrash
local parts = {} -- broken things that don't have a fixed name
local failed = false

-- Each code is on if any of its parts are damaged. The order must match the Flipper app.
local codes = {
  {"engineDisabled", "engineLockedUp", "engineHydrolocked", "catastrophicOverrevDamage", "catastrophicOverTorqueDamage", "blockMelted", "cylinderWallsMelted"},
  {"coolantOverheating"},
  {"oilOverheating"},
  {"radiatorLeak"},
  {"oilpanLeak", "oilRadiatorLeak"},
  {"oilLevelCritical", "starvedOfOil"},
  {"headGasketDamaged"},
  {"pistonRingsDamaged"},
  {"rodBearingsDamaged"},
  {"mildOverrevDamage", "mildOverTorqueDamage", "impactDamage", "engineReducedTorque"},
  {"inductionSystemDamaged", "turbochargerDamaged"},
  {"exhaustBroken"},
  {"engineIsHydrolocking"}
}
local partCodes = {"powertrain", "fuel", "tire", "wheel", "brake"} -- the codes after those

-- Newer versions of the game keep names in a language file, so the cars it comes with are listed here
local cars = {
  atv = "FPU Wydra", autobello = "Autobello Piccolina", barstow = "Gavril Barstow", bastion = "Bruckell Bastion",
  bluebuck = "Gavril Bluebuck", bolide = "Civetta Bolide", burnside = "Burnside Special", bx = "Ibishu BX-Series",
  citybus = "Wentward DT40L", covet = "Ibishu Covet", etk800 = "ETK 800-Series", etkc = "ETK K-Series",
  etki = "ETK I-Series", fullsize = "Gavril Grand Marshal", hopper = "Ibishu Hopper", lansdale = "Soliad Lansdale",
  legran = "Bruckell LeGran", md_series = "Gavril MD-Series", midsize = "Ibishu Pessima", midtruck = "Autobello Stambecco",
  miramar = "Ibishu Miramar", moonhawk = "Bruckell Moonhawk", nine = "Bruckell Nine", pessima = "Ibishu Pessima",
  pickup = "Gavril D-Series", pigeon = "Ibishu Pigeon", racetruck = "SP Dunekicker", roamer = "Gavril Roamer",
  rockbouncer = "SP Rockbasher", sbr = "Hirochi SBR4", scintilla = "Civetta Scintilla", sunburst2 = "Hirochi Sunburst",
  us_semi = "Gavril T-Series", utv = "Hirochi Aurata", van = "Gavril H-Series", vivace = "Cherrier Vivace",
  wendover = "Soliad Wendover", wigeon = "Ibishu Wigeon", wl40 = "Hirochi WL-40"
}

-- The first real name in there. Things like "vehiclesData.covet.Name" are places in the language file.
local function findText(x, depth)
  if type(x) == "string" then
    if x ~= "" and not (x:find("^[%w_]+%.[%w_%.]+$")) then return x end
  elseif type(x) == "table" and depth < 3 then
    for _, inside in pairs(x) do
      local text = findText(inside, depth + 1)
      if text then return text end
    end
  end
end

local carName
local function getName()
  if carName then return carName end
  local folder = tostring(v.vehicleDirectory or vehiclePath or ""):match("vehicles/([^/]+)")
  local name = folder and cars[folder] or findText(v.data.information and v.data.information.name, 0)
  if not name and folder then
    name = folder:gsub("_", " "):gsub("(%a)([%w]*)", function(first, rest) return first:upper() .. rest end)
  end
  carName = (name or "Car"):gsub("[^%w%.%-%(%)' ]", " ")
  return carName
end

local function on(x)
  return x ~= nil and x ~= false and x ~= 0
end

local function onDamage(data)
  parts = {}
  for _, broken in pairs(data.powertrain or {}) do
    if broken == true then parts.powertrain = true end
  end
  for _, broken in pairs(data.energyStorage or {}) do
    if broken == true then parts.fuel = true end
  end
  for name, broken in pairs(data.wheels or {}) do
    if broken == true then
      if name:find("^tire") then parts.tire = true
      elseif name:find("^brakeOverHeat") then -- hot, not broken
      elseif name:find("^brake") then parts.brake = true
      else parts.wheel = true end
    end
  end
end

local function updateJump(dt)
  local count = wheels.wheelCount or 0
  local flying = count > 0 and obj:getGroundSpeed() > 6
  for i = 0, count - 1 do
    if not flying then break end
    local w = wheels.wheels[i]
    flying = w ~= nil and w.contactMaterialID1 == -1 and w.contactMaterialID2 == -1
  end
  if flying then
    jump = jump + dt
  else
    if jump > bestJump then bestJump = jump end
    jump = 0
  end
end

-- A crash is a sudden spike in the g-forces. Corners and braking build up slowly, so the smoothed
-- numbers keep up with them and there's no difference to see. New damage makes it more certain.
local bump, lastUp = 0, 0
local function feelBump()
  -- Above zero when the car gets light, like in the air. Far below zero when it lands. The biggest one since
  -- the last message counts, over two frames so that a single odd reading doesn't.
  local up = (sensors.gz - obj:getGravity()) / 9.81
  local both = (up + lastUp) / 2
  lastUp = up
  if calm <= 0 and both == both and math.abs(both) > math.abs(bump) then bump = math.max(-50, math.min(50, both)) end
end

local function feelCrash(dt)
  local damage = beamstate.damage or 0
  hurt = damage > lastDamage + 50 and 0 or hurt + dt
  lastDamage = damage
  calm = math.max(0, calm - dt)
  if calm > 0 then return end -- being placed on the road isn't a crash
  local x, y, z = sensors.gx - sensors.gx2, sensors.gy - sensors.gy2, sensors.gz - sensors.gz2
  local spike = math.sqrt(x * x + y * y + z * z) / 9.81
  if spike ~= spike then return end
  if spike > (hurt < 0.25 and 2 or 5) then hit = math.max(hit, math.min(spike, 99)) end
end

-- ---------- the mini map ----------
-- The game's own road map (the one traffic uses) is turned into short straight lines once. After that
-- the ones around the car are sent every time it has gone 100 meters.

local town -- the junctions, for the navigation: links, places, sizes, and which one is at a spot
local roads -- all lines in the level: x1, y1, x2, y2, width
local grid = {} -- which lines are in each square of 100 by 100 meters
local builder -- does the work a bit at a time, so the game doesn't stutter
local mapTimer, mapWait, mapSet, mapAnchor, mapAge, mapFailed = 0, 2, 0, nil, 0, false
local CELL, REACH, MOST, EACH = 100, 500, 192, 16

local function addRoad(a, b, width)
  local n = #roads + 1
  roads[n] = {a.x, a.y, b.x, b.y, width}
  local x1, x2 = math.floor(math.min(a.x, b.x) / CELL), math.floor(math.max(a.x, b.x) / CELL)
  local y1, y2 = math.floor(math.min(a.y, b.y) / CELL), math.floor(math.max(a.y, b.y) / CELL)
  if (x2 - x1 + 1) * (y2 - y1 + 1) > 400 then return end
  for x = x1, x2 do
    for y = y1, y2 do
      local key = x * 65536 + y
      local list = grid[key]
      if not list then list = {} grid[key] = list end
      list[#list + 1] = n
    end
  end
end

-- Leaves out points that make less than 2 meters of difference
local function straighten(points, from, to, width)
  local a, b = points[from], points[to]
  local dx, dy = b.x - a.x, b.y - a.y
  local len = math.sqrt(dx * dx + dy * dy)
  local worst, at = 2, nil
  for i = from + 1, to - 1 do
    local px, py = points[i].x - a.x, points[i].y - a.y
    local off = len > 0.1 and math.abs(px * dy - py * dx) / len or math.sqrt(px * px + py * py)
    if off > worst then worst, at = off, i end
  end
  if at then
    straighten(points, from, at, width)
    straighten(points, at, to, width)
  elseif len > 0.5 then
    addRoad(a, b, width)
  end
end

local function buildRoads(data)
  local graph, places, sizes = data.graph, data.positions, data.radius
  local links, done, count, near = {}, {}, 0, {}
  local function rest()
    count = count + 1
    if count % 400 == 0 then coroutine.yield() end
  end
  -- Some links are only listed on one side
  for a, others in pairs(graph) do
    for b in pairs(others) do
      if places[a] and places[b] and a ~= b then
        links[a] = links[a] or {}
        links[b] = links[b] or {}
        links[a][b] = true
        links[b][a] = true
      end
    end
    if places[a] then near[math.floor(places[a].x) * 65536 + math.floor(places[a].y)] = a end
    rest()
  end
  local function key(a, b)
    a, b = tostring(a), tostring(b)
    return a < b and a .. "/" .. b or b .. "/" .. a
  end
  -- Where a road goes on after a point: the only other way, or straight across a junction
  local function onward(last, here)
    local n, other = 0, nil
    for c in pairs(links[here]) do
      n = n + 1
      if c ~= last then other = c end
    end
    if n == 2 then return other end
    local a, b = places[last], places[here]
    local dx, dy = b.x - a.x, b.y - a.y
    local best, go = 0.99, nil
    for c in pairs(links[here]) do
      local ex, ey = places[c].x - b.x, places[c].y - b.y
      local size = math.sqrt((dx * dx + dy * dy) * (ex * ex + ey * ey))
      if c ~= last and size > 0 and (dx * ex + dy * ey) / size > best then
        best, go = (dx * ex + dy * ey) / size, c
      end
    end
    return go
  end
  local function follow(a, b)
    if done[key(a, b)] then return end
    local points, width = {places[a]}, 0
    local last, here = a, b
    while true do
      done[key(last, here)] = true
      points[#points + 1] = places[here]
      width = math.max(width, (sizes[here] or 2) * 2)
      rest()
      if #points > 60 then break end
      local after = onward(last, here)
      if not after or done[key(here, after)] then break end
      last, here = here, after
    end
    straighten(points, 1, #points, width)
  end
  for a, others in pairs(links) do
    for b in pairs(others) do
      -- Only from the ends of a road
      if not onward(b, a) then follow(a, b) end
    end
    rest()
  end
  -- What's left goes around in circles, or was too long for one go
  for a, others in pairs(links) do
    for b in pairs(others) do follow(a, b) end
  end
  town = {links = links, places = places, sizes = sizes, near = near}
end

-- 0 to 4095 in two letters. Uses none of the characters that mean something in a message.
local function pair(n)
  n = math.max(0, math.min(4095, math.floor(n + 0.5)))
  return string.char(48 + math.floor(n / 64), 48 + n % 64)
end

local function sendRoads(px, py)
  local ax, ay = math.floor(px + 0.5), math.floor(py + 0.5)
  local near, seen = {}, {}
  for x = math.floor((ax - REACH) / CELL), math.floor((ax + REACH) / CELL) do
    for y = math.floor((ay - REACH) / CELL), math.floor((ay + REACH) / CELL) do
      for _, n in ipairs(grid[x * 65536 + y] or {}) do
        if not seen[n] then
          seen[n] = true
          local r = roads[n]
          -- Cut off what's outside of the square that fits in a message
          local x1, y1, x2, y2 = r[1] - ax, r[2] - ay, r[3] - ax, r[4] - ay
          local from, to = 0, 1
          for _, e in ipairs({{x1, x2 - x1}, {y1, y2 - y1}}) do
            if math.abs(e[2]) < 1e-6 then
              if math.abs(e[1]) > 511 then from = 2 end
            else
              local p, q = (-511 - e[1]) / e[2], (511 - e[1]) / e[2]
              from, to = math.max(from, math.min(p, q)), math.min(to, math.max(p, q))
            end
          end
          if from < to then
            local dx, dy = x2 - x1, y2 - y1
            local part = math.max(from, math.min(to, -(x1 * dx + y1 * dy) / (dx * dx + dy * dy)))
            local nx, ny = x1 + part * dx, y1 + part * dy
            near[#near + 1] = {nx * nx + ny * ny, pair((x1 + from * dx + 512) * 4) .. pair((y1 + from * dy + 512) * 4)
              .. pair((x1 + to * dx + 512) * 4) .. pair((y1 + to * dy + 512) * 4) .. string.char(48 + math.max(1, math.min(63, math.floor(r[5] + 0.5))))}
          end
        end
      end
    end
  end
  -- In a big city the farthest ones don't fit
  table.sort(near, function(a, b) return a[1] < b[1] end)
  local total = math.min(#near, MOST)
  local parts = math.max(1, math.ceil(total / EACH))
  for part = 1, parts do
    local text = {}
    for i = (part - 1) * EACH + 1, math.min(part * EACH, total) do text[#text + 1] = near[i][2] end
    udp:sendto(string.format("PCSCANROAD|%d|%d|%d|%d|%d|%s", mapSet, part, parts, ax, ay, table.concat(text)), "127.0.0.1", 4444)
  end
end

-- ---------- the land ----------
-- For the color map on a Cardputer: how high the ground is around the car, and where there's water or trees.
-- The game itself looks that up, a few rows at a time. If a level or a version of the game can't say, the map
-- just does without.

local surveyor = [==[
rawset(_G, "pcScannerLand", (function()
  local level, sea, ponds, forest
  local function visit()
    local now = getMissionFilename and tostring(getMissionFilename()) or ""
    if level == now then return end
    level, sea, ponds, forest = now, -1e9, {}, nil
    pcall(function()
      for _, name in ipairs(scenetree.findClassObjects("WaterPlane") or {}) do
        local water = scenetree.findObject(name)
        if water then sea = math.max(sea, water:getPosition().z) end
      end
    end)
    pcall(function()
      for _, name in ipairs(scenetree.findClassObjects("WaterBlock") or {}) do
        local water = scenetree.findObject(name)
        if water and #ponds < 60 then
          local p, size = water:getPosition(), water:getScale()
          ponds[#ponds + 1] = {p.x - size.x / 2, p.y - size.y / 2, p.x + size.x / 2, p.y + size.y / 2, p.z + size.z / 2}
        end
      end
    end)
    pcall(function()
      local data = core_forest.getForestObject():getData()
      if type(data:getItemsCircle(vec3(0, 0, 0), 1)) == "table" then forest = data end
    end)
  end
  local function good(h) return type(h) == "number" and h == h and h > -5000 and h < 9000 end
  local function height(x, y, z)
    local ok, h = pcall(function() return core_terrain.getTerrainHeight(vec3(x, y, 0)) end)
    if ok and good(h) then return h end
    ok, h = pcall(function() return be:getSurfaceHeightBelow(vec3(x, y, z + 150)) end)
    if ok and good(h) then return h end
  end
  return function(id, set, gx, gy, row, z, size, step)
    local car = getObjectByID and getObjectByID(id) or be:getObjectByID(id)
    if not car then return end
    visit()
    local y, tall, cover = (gy + row - 1) * step, {}, {}
    for i = 1, size do
      local x = (gx + i - 1) * step
      local h, top, what = height(x, y, z), sea, 0
      for _, p in ipairs(ponds) do
        if x > p[1] and y > p[2] and x < p[3] and y < p[4] then top = math.max(top, p[5]) end
      end
      if h and h < top - 0.3 then
        h, what = top, 3
      elseif h and forest then
        local ok, items = pcall(function() return forest:getItemsCircle(vec3(x, y, h), step * 0.55) end)
        local n = ok and type(items) == "table" and #items or 0
        what = n > 3 and 2 or n > 0 and 1 or 0
      end
      tall[i] = h and string.format("%.1f", h) or "x"
      cover[i] = what
    end
    car:queueLuaCommand(string.format("if pcScannerGround then pcScannerGround(%d, %d, %q, %q, %q) end", set, row,
      table.concat(tall, " "), table.concat(cover), level))
  end
end)())
]==]

local LAND, LAND_STEP = 43, 24 -- points on a side, and meters in between
local landSet, landAt, landRows, landGot, landText = 0, nil, nil, 0, nil
local landOut, landPart = nil, 1
local landTimer, landAge, landQuiet, landTries, landFailed, landNext = 0, 0, 0, 0, false, 1
-- What the ground is like: 1 desert, 2 tropical, 3 dry and warm, 4 concrete, 5 snow
local climates = {{"utah", 1}, {"johnson", 1}, {"desert", 1}, {"jungle", 2}, {"island", 2}, {"italy", 3}, {"cliff", 3},
  {"industrial", 4}, {"grid", 4}, {"derby", 4}, {"port", 4}, {"snow", 5}, {"winter", 5}, {"ice_", 5}}
local climate = 0


local function onGround(set, row, tall, cover, level)
  if set ~= landSet or not landRows or landRows[row] then return end
  local list, i = {}, 0
  for word in tall:gmatch("%S+") do
    i = i + 1
    list[i] = {tonumber(word), tonumber(cover:sub(i, i)) or 0}
  end
  if i ~= LAND then return end
  landRows[row], landGot, landQuiet = list, landGot + 1, 0
  climate = 0
  for _, c in ipairs(climates) do
    if climate == 0 and tostring(level):lower():find(c[1], 1, true) then climate = c[2] end
  end
  if landGot < LAND then return end
  -- All there: from the lowest to the highest in 64 steps
  local low, high = 1e9, -1e9
  for _, r in ipairs(landRows) do
    for _, p in ipairs(r) do
      if p[1] then low, high = math.min(low, p[1]), math.max(high, p[1]) end
    end
  end
  landText = {}
  if low > high then return end
  local size = math.max(0.25, math.ceil((high - low) / 63 * 100) / 100)
  local parts = math.ceil(LAND / 2)
  for part = 1, parts do
    local text = {}
    for row = part * 2 - 1, math.min(part * 2, LAND) do
      local r = landRows[row]
      for i = 1, LAND do text[#text + 1] = string.char(48 + math.floor(((r[i][1] or low) - low) / size + 0.5)) end
      for i = 1, LAND, 2 do text[#text + 1] = string.char(48 + r[i][2] * 8 + (r[i + 1] and r[i + 1][2] or 0)) end
    end
    landText[part] = string.format("PCSCANLAND|%d|%d|%d|%d|%d|%d|%d|%d|%s", landSet, part, parts, landAt[1], landAt[2],
      math.floor(low * 10 + 0.5), math.floor(size * 100 + 0.5), climate, table.concat(text))
  end
end

local function updateLand(dt)
  landTimer, landAge, landQuiet = landTimer + dt, landAge + dt, landQuiet + dt
  if landTimer < 0.03 then return end
  landTimer = 0
  local p = obj:getPosition()
  local gx, gy = math.floor(p.x / LAND_STEP + 0.5) - 21, math.floor(p.y / LAND_STEP + 0.5) - 21
  if not landAt or not landRows or (landGot == LAND and (math.abs(gx - landAt[1]) > 3 or math.abs(gy - landAt[2]) > 3)) then
    landSet, landAt, landRows, landGot, landNext, landQuiet = landSet % 99 + 1, {gx, gy}, {}, 0, 1, 0
  end
  if landGot < LAND then
    local text = {}
    -- The ones that are missing, two at a time
    for _ = 1, LAND do
      if #text == 2 then break end
      if not landRows[landNext] then
        text[#text + 1] = string.format("if rawget(_G, 'pcScannerLand') then pcScannerLand(%d, %d, %d, %d, %d, %.1f, %d, %d) end",
          obj:getId(), landSet, landAt[1], landAt[2], landNext, p.z, LAND, LAND_STEP)
      end
      landNext = landNext % LAND + 1
    end
    if landQuiet > 0.5 then -- no answers: the game doesn't know the question yet
      landQuiet, landTries = 0, landTries + 1
      if landTries > 12 then landFailed = true end
      table.insert(text, 1, surveyor)
    end
    obj:queueGameEngineLua(table.concat(text, " "))
  end
  -- The newest one that's complete, bit by bit. It's repeated now and then, like the roads.
  if landText and #landText > 0 then
    if landText ~= landOut then landOut, landPart, landAge = landText, 1, 0 end
    if landOut[landPart] then
      udp:sendto(landOut[landPart], "127.0.0.1", 4444)
      landPart = landPart + 1
    elseif landAge > 8 then
      landPart, landAge = 1, 0
    end
  end
end

-- ---------- navigation ----------
-- The route is the one on the game's own map. The game picks the way and finds a new one after a wrong
-- turn. This only asks for a copy of it, and works out the turns, distances and time from that.

-- Runs in the game itself, where the route is. Answers with the route when it's not the one we have.
local asker = [==[
rawset(_G, "pcScannerNav", (function()
  local kept = {n = 0, len = 0}
  local function spot(w)
    if type(w) == "string" then
      local node = map.getMap().nodes[w]
      return node and node.pos
    end
    if type(w) == "table" and type(w[1]) == "number" then return {x = w[1], y = w[2]} end
    return w
  end
  local function stops(g)
    local list, all = {}, g.endWP
    if type(all) ~= "table" or type(all[1]) == "number" or all.x then return "" end
    for i = 1, #all - 1 do
      local p = spot(all[i])
      if p then list[#list + 1] = string.format("%.1f,%.1f", p.x, p.y) end
    end
    return table.concat(list, ";")
  end
  local function look(have)
    local g = core_groundMarkers
    local path = g and g.routePlanner and g.routePlanner.path
    local count = path and #path or 0
    if g and g.currentlyHasTarget and not g.currentlyHasTarget() and not g.endWP then count = 0 end
    if count < 2 then count = 0 end
    -- Driving along only takes points off the start. The first one is the car, so it always moves.
    local same, gone = have == kept.n and (count == 0) == (kept.len == 0), kept.len - count
    if same and count > 0 then
      same = gone >= 0
      for i = count, 2, -1 do
        if not same then break end
        local p, q = path[i].pos, kept[i + gone]
        same = math.abs(p.x - q[1]) < 0.1 and math.abs(p.y - q[2]) < 0.1
      end
      -- Off the route, the way back can be the same roads again. Then only the first piece is new.
      if same then
        local p, near = path[1].pos, 1e18
        for i = 1 + gone, kept.len - 1 do
          local a, b = kept[i], kept[i + 1]
          local dx, dy = b[1] - a[1], b[2] - a[2]
          local t = math.max(0, math.min(1, ((p.x - a[1]) * dx + (p.y - a[2]) * dy) / math.max(0.01, dx * dx + dy * dy)))
          near = math.min(near, (p.x - a[1] - t * dx) ^ 2 + (p.y - a[2] - t * dy) ^ 2)
        end
        if near < 625 then kept.off = nil else kept.off = kept.off or os.clock() end
        same = not kept.off or os.clock() - kept.off < 1.2
      end
    end
    if same or (have == kept.n and kept.at and os.clock() - kept.at < 0.8 and count > 0 and kept.len > 0) then return kept.n end
    local text, n = {}, kept.n % 9999 + 1
    kept = {n = n, len = count, at = os.clock()}
    for i = 1, count do
      local p = path[i].pos
      kept[i] = {p.x, p.y}
      text[i] = string.format("%.1f,%.1f", p.x, p.y)
    end
    local fine, extra = pcall(stops, g)
    return n, table.concat(text, ";"), fine and extra or ""
  end
  return function(id, have)
    local car = getObjectByID and getObjectByID(id) or be:getObjectByID(id)
    if not car then return end
    local ok, n, text, extra = pcall(look, have)
    if not ok then
      car:queueLuaCommand(string.format("if pcScannerRoute then pcScannerRoute(-1, %q) end", tostring(n)))
    elseif text then
      car:queueLuaCommand(string.format("if pcScannerRoute then pcScannerRoute(%d, %q, %q) end", n, text, extra))
    else
      car:queueLuaCommand(string.format("if pcScannerRoute then pcScannerRoute(%d) end", n))
    end
  end
end)())
]==]

-- What to do at a turn. The numbers must match the Flipper app.
-- 1 to 3 are a slight, normal and sharp left, 4 to 6 the same to the right, 7 turn around, 8 a stop, 9 the end,
-- 10 keep left and 13 keep right
local LEFT, RIGHT, SLIGHT, SHARP, KEEP, AROUND, STOP, GOAL = 2, 5, -1, 1, 8, 7, 8, 9
local route -- see readRoute
local navHave, navHeard, navTries, navAsk, navTimer = 0, false, 0, 0, 0
local navRest, navLogged = 0, false -- after a problem it tries again a bit later, and only says so once
local navId, navSent, navAnchor, navAge = 0, 0, nil, 99
local passed = {} -- stops on this trip that are behind us
local travelled, arrived, renewed, lost = 0, 0, 0, 0

local function readPoints(text)
  local list = {}
  for x, y in text:gmatch("(%-?[%d%.]+),(%-?[%d%.]+)") do
    x, y = tonumber(x), tonumber(y)
    local last = list[#list]
    if not last or math.abs(last.x - x) + math.abs(last.y - y) > 0.3 then list[#list + 1] = {x = x, y = y} end
  end
  return list
end

-- The nearest place on the route: how far off it, how far along, and after which point. Going by the
-- distance alone could jump ahead where a route crosses itself, so a place far from "at" has to be better.
local function onRoute(r, px, py, at, last)
  local best, off, along, after = 1e18, 1e9, 0, 1
  for i = 1, math.min(last or #r.p, #r.p) - 1 do
    local a, b = r.p[i], r.p[i + 1]
    local dx, dy, len = b.x - a.x, b.y - a.y, r.s[i + 1] - r.s[i]
    local t = math.max(0, math.min(1, ((px - a.x) * dx + (py - a.y) * dy) / (len * len)))
    local ex, ey = px - a.x - t * dx, py - a.y - t * dy
    local d, s = math.sqrt(ex * ex + ey * ey), r.s[i] + t * len
    local cost = d + (at and math.abs(s - at) * 0.02 or 0)
    if cost < best then best, off, along, after = cost, d, s, i end
  end
  return off, along, after
end

local function pointAt(r, s)
  local lo, hi = 1, #r.p - 1
  while lo < hi do
    local m = math.floor((lo + hi) / 2)
    if r.s[m + 1] < s then lo = m + 1 else hi = m end
  end
  local a, b = r.p[lo], r.p[lo + 1]
  local t = math.max(0, math.min(1, (s - r.s[lo]) / (r.s[lo + 1] - r.s[lo])))
  return a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t
end

-- How far a direction is turned from another one in degrees. Left is above zero.
local function between(ax, ay, bx, by)
  return math.deg(math.atan2(ax * by - ay * bx, ax * bx + ay * by))
end

local function bend(r, from, to)
  local ax, ay = pointAt(r, from - 18)
  local bx, by = pointAt(r, from)
  local cx, cy = pointAt(r, to)
  local dx, dy = pointAt(r, to + 18)
  return between(bx - ax, by - ay, dx - cx, dy - cy), bx - ax, by - ay
end

-- The road map's junctions, to tell a turn from a bend in the road
local function nodeAt(p)
  local x, y = math.floor(p.x), math.floor(p.y)
  for i = x - 1, x + 1 do
    for j = y - 1, y + 1 do
      local n = town.near[i * 65536 + j]
      if n and math.abs(town.places[n].x - p.x) < 0.6 and math.abs(town.places[n].y - p.y) < 0.6 then return n end
    end
  end
end

-- Which way to go at this junction, or nothing if you'd go that way by yourself
local function advice(r, from, to, node)
  local turn, ix, iy = bend(r, from, to)
  local size, side = math.abs(turn), turn > 0 and LEFT or RIGHT
  if size > 165 then return AROUND, turn end
  if size >= 45 then return side + (size < 60 and SLIGHT or size > 125 and SHARP or 0), turn end
  if not node then return nil, turn end
  local other, off
  local here = town.places[node]
  for c in pairs(town.links[node]) do
    local p = town.places[c]
    local o = between(ix, iy, p.x - here.x, p.y - here.y)
    local ex, ey = p.x - here.x, p.y - here.y
    local part = math.min(0.9, 12 / math.max(1, math.sqrt(ex * ex + ey * ey)))
    local aside = onRoute(r, here.x + ex * part, here.y + ey * part, from)
    if aside > 1.2 and (town.sizes[c] or 2) * 2 >= (town.sizes[node] or 2) and (not off or math.abs(o) < math.abs(off)) then off, other = o, c end
  end
  if not other or math.abs(off) > 50 or math.abs(off) > size + 25 then return nil, turn end
  if size >= 25 then return side + SLIGHT, turn end
  return (off < turn and LEFT or RIGHT) + KEEP, turn
end

local function findTurns(r)
  local spots = {}
  for i = 2, #r.p - 1 do
    local node = town and nodeAt(r.p[i])
    if node then
      local n = 0
      for _ in pairs(town.links[node]) do n = n + 1 end
      if n > 2 then spots[#spots + 1] = {r.s[i], node} end
    elseif not town and math.abs(bend(r, r.s[i], r.s[i])) >= 45 then
      spots[#spots + 1] = {r.s[i]}
    end
  end
  local turns, i, total = {}, 1, r.s[#r.p]
  while i <= #spots do
    local from, node = spots[i][1], spots[i][2]
    local kind, turn = advice(r, from, from, node)
    -- A wide crossing is several junctions in a row, but it's one turn
    while i < #spots and spots[i + 1][1] - from < 30 do
      local kind2, turn2 = advice(r, spots[i + 1][1], spots[i + 1][1], spots[i + 1][2])
      if kind and kind2 and turn * turn2 < 0 and math.abs(turn) > 45 and math.abs(turn2) > 45 then break end
      i = i + 1
      local both, all = advice(r, from, spots[i][1], nil)
      if math.abs(all) >= 45 then kind, turn = both, all elseif not kind then kind, turn = kind2, turn2 end
    end
    if kind and total - from > 20 then turns[#turns + 1] = {from, kind} end
    i = i + 1
  end
  for _, stop in ipairs(r.stops) do
    local off, along = onRoute(r, stop.x, stop.y)
    if off < 40 and total - along > 8 then turns[#turns + 1] = {along, STOP, stop} end
  end
  turns[#turns + 1] = {total, GOAL}
  -- At the same spot, the stop comes first
  for _, t in ipairs(turns) do t.at = t[1] - (t[3] and 15 or 0) end
  table.sort(turns, function(a, b) return a.at < b.at end)
  return turns
end

-- Measures a new route: distances from the start, and seconds left from each point
local function measure(r)
  r.s, r.t = {0}, {}
  for i = 2, #r.p do
    r.s[i] = r.s[i - 1] + math.sqrt((r.p[i].x - r.p[i - 1].x) ^ 2 + (r.p[i].y - r.p[i - 1].y) ^ 2)
  end
  r.t[#r.p] = 0
  local after = town and nodeAt(r.p[#r.p])
  for i = #r.p - 1, 1, -1 do
    local here = town and nodeAt(r.p[i])
    local link = here and after and mapmgr.mapData and (mapmgr.mapData.graph[here] or {})[after] or nil
    if here and after and not link and mapmgr.mapData then link = (mapmgr.mapData.graph[after] or {})[here] end
    local limit = type(link) == "table" and tonumber(link.speedLimit) or 0
    if limit ~= limit or limit < 3 or limit > 60 then limit = 14 end
    r.t[i] = r.t[i + 1] + (r.s[i + 1] - r.s[i]) / (limit * 0.85)
    after = here
  end
  r.turns = findTurns(r)
  r.town = town
end

local function navProblem(text)
  route, navHave, navRest = nil, 0, 10
  if not navLogged then log("W", "pcScannerDash", "no navigation: " .. tostring(text)) end
  navLogged = true
end

-- The game's answer
local function onAnswer(n, text, stops)
  navHeard, navTries = true, 0
  if n < 0 then
    navProblem(text)
    return
  end
  if not text then return end
  navHave = n
  local r = {p = readPoints(text), stops = {}, at = 0}
  if #r.p < 2 then
    -- The game takes the route away when you get there
    if route and route.left < 80 and arrived <= 0 then arrived = 6 end
    route, navAge = nil, 99
    return
  end
  local goal, was = r.p[#r.p], route
  local new = not was or math.abs(goal.x - was.goal.x) + math.abs(goal.y - was.goal.y) > 5
  if new then travelled, passed, renewed, arrived = 0, {}, 0, 0 end
  r.goal = goal
  for _, stop in ipairs(readPoints(stops or "")) do
    if not passed[math.floor(stop.x) .. " " .. math.floor(stop.y)] then r.stops[#r.stops + 1] = stop end
  end
  measure(r)
  r.left = r.s[#r.p]
  if not new then
    -- Only a new way if it goes somewhere the old one didn't
    for i = 2, math.min(#r.p, 40) do
      if onRoute(was, r.p[i].x, r.p[i].y) > 25 then renewed = 3 break end
    end
  end
  lost, navAge = 0, 99
  if new or renewed > 0 then navId = navId % 99 + 1 end
  route = r
end

-- The part of the route near the car, for the map
local function sendRoute(px, py)
  local ax, ay = math.floor(px + 0.5), math.floor(py + 0.5)
  local r, pieces = route, {}
  local from = math.max(0, r.at - 150)
  local list = {{pointAt(r, from)}}
  for i = 1, #r.p do
    if r.s[i] > from + 0.5 then list[#list + 1] = {r.p[i].x, r.p[i].y} end
  end
  local keep = {}
  local function thin(a, b)
    local dx, dy = list[b][1] - list[a][1], list[b][2] - list[a][2]
    local len, worst, at = math.sqrt(dx * dx + dy * dy), 2, nil
    for i = a + 1, b - 1 do
      local ex, ey = list[i][1] - list[a][1], list[i][2] - list[a][2]
      local off = len > 0.1 and math.abs(ex * dy - ey * dx) / len or math.sqrt(ex * ex + ey * ey)
      if off > worst then worst, at = off, i end
    end
    if at then thin(a, at) thin(at, b) else keep[#keep + 1] = b end
  end
  -- Up to where it leaves the square that fits in a message
  local last = #list
  for i = 2, #list do
    local x1, y1, x2, y2 = list[i - 1][1] - ax, list[i - 1][2] - ay, list[i][1] - ax, list[i][2] - ay
    if math.max(math.abs(x2), math.abs(y2)) > 511 then
      local t = 1
      for _, e in ipairs({{x1, x2}, {y1, y2}}) do
        local edge = e[2] > 511 and 511 or e[2] < -511 and -511
        if edge then t = math.min(t, (edge - e[1]) / (e[2] - e[1])) end
      end
      list[i] = {ax + x1 + (x2 - x1) * t, ay + y1 + (y2 - y1) * t}
      last = i
      break
    end
  end
  keep[1] = 1
  -- In steps, since a very long list could go too deep
  for a = 1, last - 1, 100 do thin(a, math.min(last, a + 100)) end
  for _, i in ipairs(keep) do
    if #pieces == 108 then break end
    pieces[#pieces + 1] = pair((list[i][1] - ax + 512) * 4) .. pair((list[i][2] - ay + 512) * 4)
  end
  local parts = math.ceil(#pieces / 36)
  for part = 1, parts do
    udp:sendto(string.format("PCSCANROUTE|%d|%d|%d|%d|%d|%s", navId, part, parts, ax, ay,
      table.concat(pieces, "", (part - 1) * 36 + 1, math.min(part * 36, #pieces))), "127.0.0.1", 4444)
  end
end

-- "PCSCANNAV|route|state|turn|meters|turn after it|meters in between|meters left|% done|seconds left|stops left"
-- States: 0 no route, 1 on it, 2 off it, 3 the game just found a new way, 4 arrived
local function sendNav(state, kind, near, kind2, gap, left, done, secs, stops)
  udp:sendto(string.format("PCSCANNAV|%d|%d|%d|%d|%d|%d|%d|%d|%d|%d", navId, state, kind or 0, near or 0, kind2 or 0,
    gap or 0, left or 0, done or 0, secs or 0, stops or 0), "127.0.0.1", 4444)
end

local function guide(dt)
  local r, p, way = route, obj:getPosition(), obj:getDirectionVector()
  if town and not r.town then measure(r) end -- the road map was ready later than the route
  local off, along, after = onRoute(r, p.x, p.y, r.at)
  local total, speed = r.s[#r.p], obj:getGroundSpeed()
  travelled = travelled + speed * dt
  lost = off > 25 and lost + dt or 0
  renewed = math.max(0, renewed - dt)
  if off <= 25 then r.at = along end
  r.left = total - r.at + (off > 25 and off or 0)
  for _, t in ipairs(r.turns) do
    if t[3] and off <= 25 and t[1] <= r.at + 12 then passed[math.floor(t[3].x) .. " " .. math.floor(t[3].y)] = true end
  end
  local first, second, stops = nil, nil, 0
  for _, t in ipairs(r.turns) do
    if t[1] > r.at + (t[2] == GOAL and -1e9 or t[3] and 12 or 4) then
      if not first then first = t elseif not second then second = t end
      if t[3] then stops = stops + 1 end
    end
  end
  local kind, near = first[2], math.max(0, first[1] - r.at)
  local kind2, gap = second and second[2], second and second[1] - first[1]
  -- Facing the wrong way
  local x1, y1 = pointAt(r, r.at)
  local x2, y2 = pointAt(r, r.at + 15)
  if off <= 25 and r.left > 40 and speed > 1.5 and (electrics.values.gearIndex or 1) >= 0
    and math.abs(between(way.x, way.y, x2 - x1, y2 - y1)) > 140 then
    kind, near, kind2, gap = AROUND, 0, nil, nil
  end
  local here = r.s[after]
  local secs = r.t[after + 1] + (r.t[after] - r.t[after + 1]) * (1 - (r.at - here) / (r.s[after + 1] - here))
  if off > 25 then secs = r.t[1] * r.left / total end
  sendNav(lost > 0.5 and 2 or renewed > 0 and 3 or 1, kind, math.floor(near + 0.5), kind2, gap and math.floor(math.max(0, gap) + 0.5),
    math.floor(r.left + 0.5), math.floor(100 * travelled / math.max(1, travelled + r.left)), math.floor(math.max(0, secs) + 0.5), stops)
  navAge = navAge + dt
  if not navAnchor or navAge > 5 or (p.x - navAnchor[1]) ^ 2 + (p.y - navAnchor[2]) ^ 2 > 10000 then
    navAnchor, navAge = {p.x, p.y}, 0
    sendRoute(p.x, p.y)
  end
end

local function updateNav(dt)
  navAsk, navTimer = navAsk + dt, navTimer + dt
  if navAsk >= 0.2 then
    -- Without an answer, the game doesn't know the question yet (or was reloaded)
    navAsk = 0
    if not navHeard then navTries = navTries + 1 end
    local text = string.format("if rawget(_G, 'pcScannerNav') then pcScannerNav(%d, %d) end", obj:getId(), navHave)
    if navTries == 3 or navTries > 3 and navTries % 40 == 0 then text = asker .. text end
    navHeard = false
    obj:queueGameEngineLua(text)
  end
  if navTimer < 0.1 then return end
  local gone = navTimer
  navTimer = 0
  if route then
    guide(gone)
  elseif arrived > 0 then
    arrived = arrived - gone
    sendNav(4, GOAL, 0, 0, 0, 0, 100)
  else
    navSent = navSent + gone
    if navSent > 1 then navSent = 0 sendNav(0) end
  end
end

-- ---------- brakes ----------
-- The game works out how hot each brake is, for every wheel that has "enableBrakeThermals". Those numbers
-- are sent as they are. For other wheels with brakes it's an estimate: the same formula as the game's own
-- (lua/vehicle/wheels.lua), with a typical brake for that wheel's size and braking force.

local corners -- front left, front right, rear left, rear right: the wheels in each one
local brakeTimer, brakeRest, brakeLogged = 0, 0, false

-- Which corner a wheel belongs to. Trucks have names like "R1LL", and a trike's front wheel is just "F".
local function cornersOf(wd, middle)
  local name = tostring(wd.name or ""):upper():gsub("%d", "")
  local first, last = name:sub(1, 1), name:sub(-1)
  local front, left
  if name:match("^[FMR]+[LR]*$") then
    front = first == "F"
    if #name > 1 and (last == "L" or last == "R") then left = last == "L" end
    if #name == 1 then return front and {1, 2} or {3, 4} end
  end
  if front == nil or left == nil then -- another kind of name, so go by where it is
    local p, way, up = obj:getNodePosition(wd.node1), obj:getDirectionVector(), obj:getDirectionVectorUp()
    local x, y, z = p.x - middle.x, p.y - middle.y, p.z - middle.z
    front = x * way.x + y * way.y + z * way.z > 0
    left = x * (up.y * way.z - up.z * way.y) + y * (up.z * way.x - up.x * way.z) + z * (up.x * way.y - up.y * way.x) > 0
  end
  return {(front and 1 or 3) + (left and 0 or 1)}
end

local function findBrakes()
  corners = {{}, {}, {}, {}}
  local middle, count = {x = 0, y = 0, z = 0}, 0
  for i = 0, (wheels.wheelCount or 0) - 1 do
    local wd = wheels.wheels[i]
    if wd and wd.node1 then
      local p = obj:getNodePosition(wd.node1)
      middle.x, middle.y, middle.z, count = middle.x + p.x, middle.y + p.y, middle.z + p.z, count + 1
    end
  end
  if count > 0 then middle.x, middle.y, middle.z = middle.x / count, middle.y / count, middle.z / count end
  for i = 0, (wheels.wheelCount or 0) - 1 do
    local wd = wheels.wheels[i]
    local force = wd and math.max(tonumber(wd.brakeTorque) or 0, tonumber(wd.parkingTorque) or 0) or 0
    if wd and (wd.brakeSurfaceTemperature or force > 0) then
      local b = {wd = wd}
      if not wd.brakeSurfaceTemperature then
        local size = tonumber(wd.brakeDiameter) or math.max(0.15, math.min(0.42, (tonumber(wd.radius) or 0.3) * 0.9))
        b.mass = math.max(1, tonumber(wd.brakeMass) or math.max(2, math.min(40, force / 250)))
        b.area = math.pi * size * size / 2 * 0.7
      end
      for _, k in ipairs(cornersOf(wd, middle)) do corners[k][#corners[k] + 1] = b end
    end
  end
end

local function heatBrake(b, dt, air, speed)
  local wd = b.wd
  b.top, b.core = b.top or air, b.core or air
  local spin = math.abs(tonumber(wd.angularVelocityBrakeCouple) or tonumber(wd.angularVelocity) or 0)
  local wind = math.max(speed, spin * (tonumber(wd.radius) or 0.3))
  local heat = wd.isBroken and 0 or math.max(0, tonumber(wd.brakingTorque) or 0) * spin
  local out = (b.top - air) * b.area * (40 + wind * 5) + (b.top + 273.15) ^ 4 * 0.0000000567 * 0.75 * b.area
  local inside = (b.top - b.core) * 5500 * b.area
  local away = (b.core - air) * (40 + math.max(speed * 0.5, wind) * 3.6) * b.area
  b.top = math.max(air, math.min(2000, b.top + (heat - out - inside) * dt / (b.mass * 0.15 * 450)))
  b.core = math.max(air, math.min(2000, b.core + (inside - away) * dt / (b.mass * 0.85 * 450)))
end

-- "PCSCANBRAKE|front left|front right|rear left|rear right|estimated" in C. -300 is no brake there and -301 a
-- wheel that came off. The last number has one bit for each corner. With more wheels in a corner, the hottest counts.
local function updateBrakes(dt)
  if not corners then findBrakes() end
  local air = obj:getEnvTemperature() - 273.15
  local speed, step = obj:getGroundSpeed(), math.min(dt, 0.05)
  for k = 1, 4 do
    for _, b in ipairs(corners[k]) do
      -- A trike's front wheel is in two corners, but only heats up once
      if b.mass and b.done ~= brakeTimer then b.done = brakeTimer heatBrake(b, step, air, speed) end
    end
  end
  brakeTimer = brakeTimer + dt
  if brakeTimer < 0.2 then return end
  brakeTimer = 0
  local say, guess = {}, 0
  for k = 1, 4 do
    local best, off, est = nil, false, false
    for _, b in ipairs(corners[k]) do
      local t = b.mass and b.top or b.wd.brakeSurfaceTemperature
      if b.wd.isBroken then off = true
      elseif t and t == t and (not best or t > best) then best, est = t, b.mass ~= nil end
    end
    say[k] = best and math.floor(math.max(-99, math.min(2000, best)) + 0.5) or off and -301 or -300
    if best and est then guess = guess + 2 ^ (k - 1) end
  end
  udp:sendto(string.format("PCSCANBRAKE|%d|%d|%d|%d|%d", say[1], say[2], say[3], say[4], guess), "127.0.0.1", 4444)
end

-- ---------- the engine ----------
-- The game knows the power, torque, load and boost, and those are sent as they are. It has no oil pressure, so that's
-- worked out like a real pump would do it: more with the revs until a valve opens, more while the oil is cold and
-- thick, less when it's hot and thin, and nothing without oil.

local engineTimer, engineRest, engineLogged = 0, 0, false
local oilLeft, oilPressure, powerShown, torqueShown = 1, 0, 0, 0

local function broken(name) return damageTracker.getDamage("engine", name) == true end

-- "PCSCANENGINE|1 has oil, 2 boost|oil pressure in kPa|exhaust in C|power in 1/10 kW|torque in Nm|load in %|boost in kPa"
local function updateEngine(dt)
  engineTimer = engineTimer + dt
  if engineTimer < 0.1 then return end
  local gone = math.min(engineTimer, 0.5)
  engineTimer = 0
  local e = electrics.values
  local power, torque, load, hot, oily, rpm, most = 0, 0, 0, 0, false, 0, 6000
  for _, d in ipairs(powertrain.getDevicesByCategory("engine") or {}) do
    local spin = tonumber(d.outputAV1) or 0
    local burns = d.type == "combustionEngine"
    local push = tonumber(burns and d.combustionTorque or d.outputTorque1) or 0
    if push == push and spin == spin then power, torque = power + push * spin, torque + push end
    load = math.max(load, tonumber(d.instantEngineLoad or d.engineLoad) or 0)
    if burns then
      oily = true
      if math.abs(spin) * 9.5493 >= rpm then rpm, most = math.abs(spin) * 9.5493, math.max(2000, tonumber(d.maxRPM) or 6000) end
      hot = math.max(hot, d.thermals and tonumber(d.thermals.exhaustTemperature) or 0)
    end
  end
  local want = 0
  if oily then
    if broken("oilpanLeak") then oilLeft = math.max(0, oilLeft - gone * 0.04) end
    if broken("oilRadiatorLeak") then oilLeft = math.max(0, oilLeft - gone * 0.015) end
    if broken("oilLevelCritical") then oilLeft = math.min(oilLeft, 0.15) end
    if rpm > 150 then
      local thick = math.max(0.55, math.min(1.5, 1 + (90 - (tonumber(e.oiltemp) or 90)) * 0.007))
      want = (60 + 400 * math.min(1, rpm / (most * 0.55)) ^ 0.8) * thick
      if want > 500 then want = 500 + (want - 500) * 0.25 end -- the valve
      if broken("rodBearingsDamaged") then want = want * 0.6 end
      if oilLeft < 0.5 then want = want * oilLeft * 2 end
      if broken("starvedOfOil") then want = want * 0.15 end
    end
  end
  oilPressure = oilPressure + (want - oilPressure) * math.min(1, gone * 5)
  powerShown = powerShown + (power - powerShown) * math.min(1, gone * 8)
  torqueShown = torqueShown + (torque - torqueShown) * math.min(1, gone * 8)
  -- Exactly what the game's own gauges show. A turbo that isn't spinning yet is a bit below zero.
  local boost = tonumber(e.boost) or (tonumber(e.turboBoost) or 0) + (tonumber(e.superchargerBoost) or 0)
  local forced = (tonumber(e.boostMax) or tonumber(e.turboBoostMax) or tonumber(e.superchargerBoostMax) or 0) > 0.5 or boost > 0.5
  local function say(x, low, high)
    if x ~= x then x = 0 end
    return math.floor(math.max(low, math.min(high, x)) + 0.5)
  end
  udp:sendto(string.format("PCSCANENGINE|%d|%d|%d|%d|%d|%d|%d", (oily and 1 or 0) + (forced and 2 or 0), say(oilPressure, 0, 999), say(hot, 0, 1999),
    say(powerShown / 100, -99999, 99999), say(torqueShown, -99999, 99999), say(load * 100, 0, 100), say(boost * 6.894757, -100, 999)), "127.0.0.1", 4444)
end

-- The speed limit of the road the car is on, the same one that traffic goes by
local limitTimer, limitFailed = 0, false
local function sendLimit()
  local data, limit = mapmgr.mapData, 0
  if not data then return end
  local a, b, off = mapmgr.findBestRoad(obj:getPosition(), obj:getDirectionVector())
  if a and b and off <= math.max(data.radius[a] or 0, data.radius[b] or 0) + 2 then
    local link = data.graph[a] and data.graph[a][b] or data.graph[b] and data.graph[b][a]
    limit = tonumber(link and link.speedLimit) or 0
    if limit ~= limit or limit < 1 or limit > 150 then limit = 0 end
  end
  udp:sendto(string.format("PCSCANLIMIT|%d", math.floor(limit * 100 + 0.5)), "127.0.0.1", 4444)
end

local function updateMap(dt)
  mapTimer = mapTimer + dt
  if builder then
    local ok, problem = coroutine.resume(builder)
    if not ok then error(problem) end
    if coroutine.status(builder) == "dead" then builder = nil end
    return
  end
  if not roads then
    if mapmgr.mapData then
      roads = {}
      builder = coroutine.create(buildRoads)
      coroutine.resume(builder, mapmgr.mapData)
    elseif mapTimer > mapWait then
      mapTimer, mapWait = 0, 15
      mapmgr.requestMap()
    end
    return
  end
  mapAge = mapAge + dt
  local p = obj:getPosition()
  local far = not mapAnchor or (p.x - mapAnchor[1]) ^ 2 + (p.y - mapAnchor[2]) ^ 2 > 10000
  -- Now and then it's repeated, in case PC Scanner was started later
  if far or mapAge > 5 then
    if far then mapSet, mapAnchor = mapSet % 99 + 1, {p.x, p.y} end
    mapAge = 0
    sendRoads(mapAnchor[1], mapAnchor[2])
  end
end

local function whole(x, scale)
  x = tonumber(x) or 0
  if x ~= x or x > 1e6 or x < -1e6 then x = 0 end
  return math.floor(x * scale + 0.5)
end

-- ---------- fire and water ----------
-- How much of the car burns, smokes or is under water, what leaks out of it, and how often it blew up or its engine broke.

local fireTimer, fireRest, fireLogged, fireSaid, fireAge = 0, 0, false, "", 9
local booms, pops, sinceBoom, wasDead = 0, 0, 9, nil
local deadFor = 99 -- a broken engine smokes for a while
local soaked -- some points all over the car

local function findSoaked()
  local all = {}
  for _, n in pairs(v.data.nodes or {}) do
    if type(n) == "table" and n.cid then all[#all + 1] = n.cid end
  end
  table.sort(all)
  soaked = {}
  local step = math.max(1, #all / 32)
  for i = 1, #all, step do soaked[#soaked + 1] = all[math.floor(i)] end
end

-- What leaks right now: 1 is coolant, 2 is oil and 4 is gas. It stops when there's nothing left. 8 is for steam instead
-- of smoke. The other number is how much smoke, 0 to 100.
local function findLeaks()
  local coolant, oil, gas, thick, steam = false, false, false, 0, 0
  for _, d in ipairs(powertrain.getDevicesByCategory("engine") or {}) do
    local t = d.type == "combustionEngine" and d.thermals
    if t then
      local known = type(t.debugData) == "table" and t.debugData.engineThermalData or nil
      if known and known.coolantLeakRateOverall then
        coolant = coolant or known.coolantLeakRateOverall > 0
      else
        coolant = coolant or broken("radiatorLeak")
      end
      local left = known and tonumber(known.oilMass)
      oil = oil or ((broken("oilpanLeak") or broken("oilRadiatorLeak")) and (not left or left > 0.23))
      local hot = tonumber(t.coolantTemperature) or 0
      if hot == hot and hot > 108 then steam = math.max(steam, math.min(80, (hot - 100) * 3)) end
      local runs = math.abs(tonumber(d.outputAV1) or 0) > 30
      if runs and broken("pistonRingsDamaged") then thick = math.max(thick, 35) end
      if runs and broken("headGasketDamaged") then steam = math.max(steam, 40) end
    end
  end
  if broken("coolantOverheating") then steam = math.max(steam, 60) end
  if broken("oilOverheating") then thick = math.max(thick, 30) end
  if energyStorage and energyStorage.getStorages then
    for _, s in pairs(energyStorage.getStorages() or {}) do
      if s.type == "fuelTank" and (tonumber(s.currentLeakRate) or 0) > 0 and (tonumber(s.remainingVolume) or 1) > 0.05 then gas = true end
    end
  end
  return (coolant and 1 or 0) + (oil and 2 or 0) + (gas and 4 or 0), thick, steam
end

-- "PCSCANFIRE|car|fire 0-100|water 0-100|explosions|broken engines|smoke 0-100|leaks"
local function updateFire(dt)
  local sum, huge, fumes = 0, false, 0
  local blaze = rawget(_G, "fire")
  for _, n in pairs(blaze and blaze.hotNodes or {}) do
    local power, heat = tonumber(n.intensity) or 0, tonumber(n.temperature) or 0
    if power > 10 then huge = true end -- that's when the game shows its big fireball
    -- Hot parts that only smoke don't count
    if power > 0.02 and heat >= (tonumber(n.flashPoint) or 0) * (1 - 0.5 * (tonumber(n.isVapor) or 0)) then
      sum = sum + math.sqrt(math.min(power, 2))
    elseif heat >= (tonumber(n.smokePoint) or 1e9) then
      fumes = fumes + 1
    end
  end
  if huge and sinceBoom > 1.5 then booms = booms + 1 end
  sinceBoom = huge and 0 or sinceBoom + dt
  fireTimer, fireAge = fireTimer + dt, fireAge + dt
  deadFor = deadFor + dt
  if fireTimer < 0.1 and not huge then return end
  fireTimer = 0
  local dead = false
  for _, name in ipairs(codes[1]) do
    if damageTracker.getDamage("engine", name) == true then dead = true end
  end
  if dead and wasDead == false then pops, deadFor = pops + 1, 0 end
  wasDead = dead
  if not soaked then findSoaked() end
  local wet = 0
  for _, cid in ipairs(soaked) do
    if obj:inWater(cid) then wet = wet + 1 end
  end
  local level = sum > 0 and math.max(6, math.floor(100 * (1 - math.exp(-sum / 4)) + 0.5)) or 0
  local leaks, thick, steam = findLeaks()
  if dead then thick = math.max(thick, 65 * (1 - deadFor / 30)) end
  -- Whole steps, so that it isn't sent all the time
  if fumes > 0 then thick = math.max(thick, 20 + math.min(60, fumes * 8)) end
  local smoke = math.floor(math.max(thick, steam) / 5 + 0.5) * 5
  if steam > thick then leaks = leaks + 8 end
  local said = string.format("PCSCANFIRE|%s|%d|%d|%d|%d|%d|%d", tostring(objectId), level,
    #soaked > 0 and math.floor(wet * 100 / #soaked + 0.5) or 0, booms, pops, smoke, leaks)
  if said == fireSaid and fireAge < 1 then return end
  fireSaid, fireAge = said, 0
  udp:sendto(said, "127.0.0.1", 4444)
end

local function send()
  local e = electrics.values
  local faults, engine = 0, on(e.checkengine)
  for i, names in ipairs(codes) do
    for _, name in ipairs(names) do
      if damageTracker.getDamage("engine", name) == true then
        faults = faults + 2 ^ (i - 1)
        engine = true
        break
      end
    end
  end
  for i, name in ipairs(partCodes) do
    if parts[name] then faults = faults + 2 ^ (#codes + i - 1) end
  end
  if parts.powertrain or parts.fuel then engine = true end
  local lights = (engine and 1 or 0) + (on(e.lowfuel) and 2 or 0) + ((on(e.lowpressure) or parts.tire) and 4 or 0)
  local metric = (settings.getValue("uiUnitLength") or "metric") == "metric"
  udp:sendto(string.format("PCSCANNER|2|%s|%s|%d|%d|%d|%d|%d|%d|%d", tostring(objectId), getName(), lights, faults,
    math.floor(beamstate.damage or 0), resets, metric and 1 or 0, math.floor(bestJump * 1000), math.max(0, whole(e.maxrpm, 1))), "127.0.0.1", 4444)
end

local function sendDrive()
  local e = electrics.values
  -- The same light numbers as OutGauge
  local lights = (on(e.shouldShift) and 1 or 0) + (on(e.highbeam) and 2 or 0) + (on(e.parkingbrake) and 4 or 0)
    + ((on(e.hasESC) and (on(e.esc) or on(e.tcs))) and 16 or 0)
    + (on(e.signal_L) and 32 or 0) + (on(e.signal_R) and 64 or 0) + (on(e.oil) and 256 or 0)
    + (e.engineRunning == 0 and 512 or 0) + ((on(e.hasABS) and on(e.absActive)) and 1024 or 0)
  local place, way = obj:getPosition(), obj:getDirectionVector()
  udp:sendto(string.format("PCSCANDRIVE|%d|%d|%d|%d|%d|%d|%d|%d|%d|%d|%d|%d|%d|%d|%d|%d|%d|%d",
    math.max(0, whole(e.gearIndex, 1) + 1), math.abs(whole(e.wheelspeed or e.airspeed, 100)), math.max(0, whole(e.rpm, 1)),
    whole(e.turboBoost, 100 / 14.504), whole(e.watertemp, 1), whole(e.fuel, 100), whole(e.oiltemp, 1), lights,
    whole(e.throttle, 100), whole(e.brake, 100), whole(e.clutch, 100),
    -- g-forces in 1/100 g: to the left, forward, the biggest bump and the crash since the last message
    whole(sensors.gx2, 100 / 9.81), whole(-sensors.gy2, 100 / 9.81), whole(bump, 100), whole(hit, 100),
    -- where the car is in 1/4 meters, and which way it points in 1/10 degrees from north
    whole(place.x, 4), whole(place.y, 4), whole(math.deg(math.atan2(way.x, way.y)) % 360, 10) % 3600), "127.0.0.1", 4444)
  hit, bump = 0, 0
end

local function step(dt)
  updateJump(dt)
  feelCrash(dt)
  feelBump()
  local real = obj:getRealdt()
  driveTimer = driveTimer + real
  if not mapFailed then
    -- Without a map the rest still works
    local ok, problem = pcall(updateMap, real)
    if not ok then
      mapFailed = true
      log("W", "pcScannerDash", "no mini map: " .. tostring(problem))
    end
  end
  if not landFailed then
    local ok, problem = pcall(updateLand, real)
    if not ok then
      landFailed = true
      log("W", "pcScannerDash", "no hills on the map: " .. tostring(problem))
    end
  end
  navRest = navRest - real
  if navRest <= 0 then
    local ok, problem = pcall(updateNav, real)
    if not ok then navProblem(problem) end
  end
  brakeRest = brakeRest - dt
  if brakeRest <= 0 then
    local ok, problem = pcall(updateBrakes, dt)
    if not ok then
      brakeRest, corners = 10, nil
      if not brakeLogged then log("W", "pcScannerDash", "no brake temperatures: " .. tostring(problem)) end
      brakeLogged = true
    end
  end
  fireRest = fireRest - dt
  if fireRest <= 0 then
    local ok, problem = pcall(updateFire, dt)
    if not ok then
      fireRest = 10
      if not fireLogged then log("W", "pcScannerDash", "no fire or water: " .. tostring(problem)) end
      fireLogged = true
    end
  end
  engineRest = engineRest - dt
  if engineRest <= 0 then
    local ok, problem = pcall(updateEngine, dt)
    if not ok then
      engineRest = 10
      if not engineLogged then log("W", "pcScannerDash", "no engine readings: " .. tostring(problem)) end
      engineLogged = true
    end
  end
  limitTimer = limitTimer + real
  if limitTimer > 0.4 and not limitFailed then
    limitTimer = 0
    local ok, problem = pcall(sendLimit)
    if not ok then
      limitFailed = true
      log("W", "pcScannerDash", "no speed limits: " .. tostring(problem))
    end
  end
  if driveTimer >= 0.024 then
    driveTimer = 0
    sendDrive()
  end
  timer = timer + real
  if timer < 0.1 then return end
  timer = 0
  send()
end

local function updateGFX(dt)
  if failed or not udp or not playerInfo.firstPlayerSeated then return end
  -- If anything goes wrong, stop quietly instead of bothering the game
  local ok, problem = pcall(step, dt)
  if not ok then
    failed = true
    log("W", "pcScannerDash", "stopped: " .. tostring(problem))
  end
end

local function onReset()
  resets = resets + 1
  corners, brakeRest = nil, 0
  oilLeft, engineRest = 1, 0
  fireRest, fireAge, sinceBoom, wasDead, deadFor = 0, 9, 9, nil, 99
  parts = {}
  jump = 0
  hit, calm, lastDamage, hurt, bump = 0, 1.5, 0, 9, 0
end

local function onExtensionLoaded()
  udp = socket.udp()
  damageTracker.registerDamageUpdateCallback(onDamage)
  rawset(_G, "pcScannerGround", function(...)
    local ok, problem = pcall(onGround, ...)
    if not ok then
      landFailed = true
      log("W", "pcScannerDash", "no hills on the map: " .. tostring(problem))
    end
  end)
  rawset(_G, "pcScannerRoute", function(...)
    local ok, problem = pcall(onAnswer, ...)
    if not ok then onAnswer(-1, problem) end
  end)
end

local function onExtensionUnloaded()
  if udp then udp:close() end
  udp = nil
end

M.updateGFX = updateGFX
M.onReset = onReset
M.onExtensionLoaded = onExtensionLoaded
M.onExtensionUnloaded = onExtensionUnloaded

return M
