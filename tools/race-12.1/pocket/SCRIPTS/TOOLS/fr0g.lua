-- fr0gOS 12.0 | EdgeTX, monochrome 128x64 | bench monitor only
-- No model writes, mixer outputs, serial access, or telemetry pushes.
local labels = {"CHAINSAW","SHOTGUN","SUPER","MINIGUN","ROCKET","PLASMA","PLASMA","BFG","BFG"}
local function field(k)
    local info=getFieldInfo(k)
    if not info then return nil end
    local v=getValue(info.id)
    if type(v)=="number" and v==v then return v end
end
local function run(event)
    if event==EVT_VIRTUAL_EXIT or (EVT_EXIT_BREAK and event==EVT_EXIT_BREAK) then return 1 end
    lcd.clear()
    local m=model.getInfo()
    lcd.drawText(0,0,"fr0g  "..string.sub(m.name or "?",1,11),INVERS)
    local ch=field("ch10")
    if ch then
        local pos=math.max(0,math.min(8.999,(ch+1024)*9/2048))
        local n=math.floor(pos)+1
        local label=labels[n]
        lcd.drawText(0,12,"S1  "..n.."/9  "..label)
        for i=1,9 do
            local x=(i-1)*14
            if i==n then lcd.drawFilledRectangle(x,23,12,6)
            else lcd.drawRectangle(x,23,12,6) end
        end
        local d=math.abs(pos-math.floor(pos+0.5))
        local hint="CHECK LED"
        if n==1 and ch < -878 then hint="LEFT STOP"
        elseif n>1 and n<9 and d<0.06 then hint="NEAR EDGE"
        elseif n==6 or n==8 then hint="CHECK 4.9" end
        lcd.drawText(0,33,string.format("%+4d  %s",ch,hint))
    else lcd.drawText(0,16,"CH10 UNAVAILABLE") end
    local lq,rf=field("RQly"),field("RFMD")
    local link=lq and lq>0
    lcd.drawText(0,45,link and ("LQ "..lq.."  RFMD "..(rf or "--")) or "LQ UNAVAILABLE")
    lcd.drawText(0,56,"LOCAL TX   BENCH",SMLSIZE)
    return 0
end
return {run=run}

