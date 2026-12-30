local values={}
local texts={}
EVT_VIRTUAL_EXIT=7; INVERS=1; SMLSIZE=0
model={getInfo=function() return {name="MK5-1"} end}
function getFieldInfo(name) if values[name] then return {id=name} end end
function getValue(k) return values[k] end
lcd={clear=function() texts={} end, drawText=function(x,y,s) assert(y>=0 and y<64); texts[y]=s end,
 drawRectangle=function(x,y,w,h) assert(x+w<=128 and y+h<=64) end}
lcd.drawFilledRectangle=lcd.drawRectangle
local app=dofile("SCRIPTS/TOOLS/fr0g.lua")
assert(app.run(0)==0 and texts[16]=="CH10 UNAVAILABLE")
local names={"CHAINSAW","SHOTGUN","SUPER","MINIGUN","ROCKET","PLASMA","PLASMA","BFG","BFG"}
for i=1,9 do
 values.ch10=math.floor((i-0.5)*2048/9-1024)
 app.run(0); assert(texts[12]=="S1  "..i.."/9  "..names[i])
end
values.ch10=-1024; app.run(0); assert(texts[33]:match("LEFT STOP"))
values.ch10=1024; values.RQly=0; app.run(0)
assert(texts[12]:match("BFG") and texts[45]=="LQ UNAVAILABLE")
values.RQly=96; values.RFMD=7; app.run(0); assert(texts[45]=="LQ 96  RFMD 7")
assert(app.run(7)==1)
print("PASS 9 wheel positions, absent CH10, endpoints, LQ unavailable, valid link and exit")

