-- fr0gOS 6.4: send the radio's own battery to the goggle HUD (power cluster, the RAD row).
-- Needs the fr0g ELRS build on the internal module (6.4 or later): it passes this to the backpack and keeps it off the
-- air link. Run it from a Global Function (or a Special Function in each model): switch ON, action "Lua Script",
-- script "fr0gbt", repeat on.
local last = 0

local function run()
  local now = getTime()             -- 10 ms ticks
  if now - last < 100 then return end
  last = now
  local v = getValue("tx-voltage")  -- volts
  if v == nil or v <= 0 then return end
  local cv = math.floor(v * 100 + 0.5)
  if crossfireTelemetryPush ~= nil then
    crossfireTelemetryPush(0x0C, { 0xF4, bit32.rshift(cv, 8), bit32.band(cv, 0xFF) })
  end
end

return { run = run }
