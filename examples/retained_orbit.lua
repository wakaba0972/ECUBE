-- API 4 example independent of the five built-ins.
-- Paste into a Web override or publish as a new animation ID after USB validation.
local parent, satellites, t = 0, {}, 0
function init()
    local asset = engine.group_record(3, function()
        engine.box(0,0,0,.36,.36,.36,'#',70,180,245)
        engine.line(-.5,0,0,.5,0,0,'+',170,225,255)
        engine.sphere(0,.28,0,.12,.12,.12,'@',255,180,60,8,4)
    end)
    parent = engine.node(0,0,0,0,0,' ',0,0,0,3)
    for i=1,12 do
        local a = i*math.pi/6
        local id = engine.node_group(parent,asset)
        engine.transform(id,2*math.cos(a),0,2*math.sin(a),0,a,0,1)
        satellites[i] = id
    end
end
function update(dt)
    t = (t + dt) % (20*math.pi)
    engine.camera(.35,.22,9,340,0)
    engine.light(1,2,-1,.65)
    engine.transform(parent,0,0,0,t*.2,t*.5,0,1)
    engine.draw_scene()
end
