local STEPS = require("./steps")
local top, top_at, memory = 0, 0, 0
local seq, blocks = 0, 0
local cfg = require("./cfg")
local missing = {}
local clock, kvs = 0, cfg.storage
local hud, menu, tick
local draws, record = {}, false
local canvases, uploads, unload = {}, 0, nil
local logs = {}
local pressed = {}
local function out(...) if record then table.insert(draws, table.concat({...}, " ")) end end
local function fromhex(h)
    local b = buffer.create(#h // 2)
    for i = 0, #h // 2 - 1 do buffer.writeu8(b, i, tonumber(string.sub(h, i*2+1, i*2+2), 16)) end
    return b
end
local ui = {
    on_hud = function(f) hud = f end, on_menu = function(f) menu = f end,
    viewport_size = function() return cfg.w, cfg.h end,
    push_clip_rect = function(x,y,w,h) out("CLIP",x,y,w,h) end, pop_clip_rect = function() out("UNCLIP") end,
    draw_image = function(p,x,y,w,h,r,g,b,a) out("IMAGE",p,x,y,w,h,a,r,g,b) return true end,
    canvas_create = function(w,h) table.insert(canvases,{w=w,h=h}) return #canvases end,
    canvas_destroy = function(i) canvases[i] = false return true end,
    canvas_update = function(i,b) uploads += 1 canvases[i].p = b return true end,
    canvas_draw = function(i,x,y,w,h,r,g,b,a) assert(canvases[i], "dead canvas") out("CANVAS",x,y,w,h,r,g,b,a,i) return true end,
    draw_rect = function(...) out("R",...) end, draw_text = function(x,y,t) out("TEXT",t) end, measure_text = function(t) return #t*8, 16 end,
    draw_line = function(...) out("LINE",...) end,
    window = function(t,f) f() end, text = function() end, same_line = function() end,
    button = function(l) return l == cfg.click end, checkbox = function(l,v) return v,false end,
}
local vise = require("./visemock")
local defs = {
    storage = { get = function(k) return kvs[k] end, set = function(k,v) kvs[k]=v return true end },
    memory = { read = function(a,n)
        if cfg.noplugin or a ~= 0x520000000000 then return nil end
        local b = buffer.create(72); if cfg.left and clock>=1.5 and clock<6 then buffer.writef32(b,68,cfg.left) end; if cfg.white then buffer.writef32(b,64,cfg.white) end; if cfg.prompts and clock>=2 and clock<4 then buffer.writef32(b,60,cfg.prompts) end; buffer.writestring(b,0,"YASSDATA"); if cfg.cards then buffer.writef32(b,56,if clock>=2.05 and clock<5 then cfg.cards elseif cfg.race and clock>=1.5 and clock<6 then cfg.race else .026) end; seq += 1
        buffer.writeu32(b,8,seq); local S = cfg.settings or (2 + 1023*65536); if cfg.switch and clock > 1 then S = cfg.switch end if cfg.sizes then S = S - S % 256 + math.floor(clock * 2) % 6 end buffer.writeu32(b,36,S); buffer.writef32(b,40,cfg.fuel or .58); buffer.writef32(b,44,if cfg.nosramp then 1-(clock/cfg.seconds) else cfg.nos or -1); buffer.writei32(b,48,cfg.gear or 3); buffer.writeu32(b,52, if cfg.torn and seq%3==0 then seq-1 else seq); buffer.writeu32(b,12,1)
        local out = (cfg.enter and clock < cfg.enter) or (cfg.leave and clock >= cfg.leave); buffer.writeu32(b,16, (if out then 0 else 1)+(if cfg.norevs then 0 else 2)+8+(if cfg.pause and clock>cfg.pause then 4 else 0) + (if cfg.hide and clock>=cfg.hide and clock<(cfg.unhide or 1e9) then 16384 else 0) + (if cfg.call and clock>=2 and clock<5 then 32768 else 0) + (if cfg.call and clock>=1 and clock<2.5 then 65536 else 0) + (if cfg.panel and clock>=2 and clock<4 then 131072 else 0) + (if cfg.race and clock>=1.5 and clock<6 then 262144 else 0) + (cfg.flags or 0)); buffer.writeu32(b,20,0x40001)
        buffer.writef32(b,24,cfg.speed or 31.2928); buffer.writef32(b,28, if cfg.ramp then .3+.65*((clock/2)%1) else cfg.revs or .56)
        if cfg.pop and clock>=2 and clock<5 then buffer.writeu32(b,32,16384) end
        return b end },
    joaat = function(x) return #x end,
    native = { call = function(n) if n == "PAD::DISABLE_CONTROL_ACTION" then blocks += 1 return end return if n == "PLAYER::PLAYER_PED_ID" or n == "PED::GET_VEHICLE_PED_IS_USING" then 5 elseif n == "ENTITY::DOES_ENTITY_EXIST" then true elseif n == "ENTITY::GET_ENTITY_SPEED" then 31.2928 else false end },
    input = { just_pressed = function(k) return cfg.keys ~= nil and cfg.keys[math.round(clock*60)] == k end },
    perf = { now_ms = function() return clock*1000 end },
    log = function(m) table.insert(logs, string.format("%.2f %s", clock, m)) end,
    on_tick = function(f) tick = f end, ui = ui,
    gameui = { phone = { is_open = function() return clock >= (cfg.phone or 1e9) and clock < (cfg.phoneend or 1e9) end, call_state = function() return false, "unavailable" end } },
}
for k, v in defs do vise[k] = v end
require("./script")
local total = 0
local trace, worst, worst_first = {}, 0, 0
local frames = math.floor(cfg.seconds * 60)
for i = 1, frames do
    clock = i / 60
    record = i == frames
    local t0 = os.clock()
    local ok, err = true, nil; if not (cfg.pause and clock > cfg.pause) then ok, err = pcall(tick) end
    if not ok then if next(missing) then break end error(err) end
    local t = os.clock()
    STEPS.n = 0
    hud()
    memory = math.max(memory, gcinfo())
    if STEPS.n > top then top, top_at = STEPS.n, i end
    t = (os.clock() - t) * 1000
    total += os.clock() - t0
    if i > 90 then worst = math.max(worst, t) else worst_first = math.max(worst_first, t) end
    if cfg.trace and i % (cfg.every or 15) == 0 then
        record = true; draws = {}; hud(); 
        local y = "hidden"
        
        for _, d in draws do if string.find(d, "^CANVAS") then local s = string.split(d, " ") y = s[3] .. " x=" .. s[2] .. " a=" .. string.sub(s[9],1,4) break end end
        table.insert(trace, string.format("TRACE %.2f y=%s", clock, y)); draws = {}
    end
end
if cfg.click then menu() end
for k in missing do print("MISS " .. k) end
for _, l in logs do print("LOG " .. l) end
for _, t in trace do print(t) end
for _, d in draws do print(d) end
print("BLOCKS", blocks)
print(string.format("STATS uploads=%d avg_ms=%.3f worst_ms=%.2f first_ms=%.2f kph=%s", uploads, total*1000/frames, worst, worst_first, tostring(kvs.kph)))
local live = 0
for _, c in canvases do if c then live += 1 end end
print("LIVE", live, "STEPS", top, "at frame", top_at, "MEMORY", math.round(memory / 1024) .. " MB")
if cfg.dump then for i, c in canvases do if c and c.p then
    local parts = {}
    for k = 0, buffer.len(c.p) - 1, 4 do parts[#parts+1] = string.format("%08x", buffer.readu32(c.p, k)) end
    print("PIXELS " .. i .. " " .. c.w .. " " .. table.concat(parts))
end end end
