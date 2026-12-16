-- Phase 2.1 manual OTA smoke test. Copy to animations/remote_sync_probe.lua
-- only when you are ready to publish an extra animation. No firmware change.
local t=0
function init() t=0 end
function update(dt)
    t=t+dt
    local x=math.floor(39+24*math.sin(t*1.5))
    engine.rect(5,12,70,36,100,'.',20,45,60)
    engine.rect(x,26,3,8,200,'#',40,230,150)
    engine.glyph(52,65,12,16,'S',230,255,230,false,0)
    engine.glyph(66,65,12,16,'Y',230,255,230,false,0)
    engine.glyph(80,65,12,16,'N',230,255,230,false,0)
    engine.glyph(94,65,12,16,'C',230,255,230,false,0)
end
