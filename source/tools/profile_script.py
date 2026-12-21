"""Makes a copy of the script that writes to vise.log what each kind of drawing call costs, 12 times, once per 600 frames.

    python profile_script.py        writes build\\yass_timed.luau

Copy that over scripts\\yass.luau in the running title while driving, read the lines "[yass] profile:" in vise.log, then copy
compiled\\scripts\\yass.luau back. Normal: about 0.1 ms in all. Whatever stands out is the problem (see "How drawing works").
"""
import os
root = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
s = open(root + '/source/script/yass.luau', encoding='utf-8').read()

def insert_before(mark, text):
    global s
    if s.count(mark) != 1: raise SystemExit('The script has changed, not found once: ' + mark)
    s = s.replace(mark, text + mark)

insert_before('local SHIFT_AT = ', '''local PROFILE: any, PROFILE_FRAMES, PROFILE_TOTAL, PROFILE_ROUNDS = {}, 0, 0, 0
local real_vise = vise
local vise: any = setmetatable({}, { __index = real_vise })
do
    local now = real_vise.perf.now_ms
    local function timed(space: any, name: string)
        local f = space[name]
        return function(...)
            local t = now()
            local a, b, c = f(...)
            local p = PROFILE[name] or { 0, 0 }
            PROFILE[name] = p
            p[1] += now() - t
            p[2] += 1
            return a, b, c
        end
    end
    local ui: any = {}
    for _, name in { "push_clip_rect", "pop_clip_rect", "canvas_draw", "canvas_update", "draw_line", "draw_rect", "viewport_size" } do
        ui[name] = timed(real_vise.ui, name)
    end
    vise.ui = setmetatable(ui, { __index = real_vise.ui })
    vise.memory = setmetatable({ read = timed(real_vise.memory, "read") }, { __index = real_vise.memory })
end
''')
insert_before('    if not cost_logged and drawn then', '''    if drawn and PROFILE_ROUNDS < 12 then
        PROFILE_FRAMES += 1
        PROFILE_TOTAL += vise.perf.now_ms() - started
        if PROFILE_FRAMES == 600 then
            local line = string.format("[yass] profile: total %.3f", PROFILE_TOTAL / 600)
            for name, p in PROFILE do
                line ..= string.format(" | %s %.3f ms %.1fx", name, p[1] / 600, p[2] / 600)
            end
            vise.log(line)
            PROFILE, PROFILE_FRAMES, PROFILE_TOTAL = {}, 0, 0
            PROFILE_ROUNDS += 1
        end
    end
''')
os.makedirs(root + '/build', exist_ok=True)
open(root + '/build/yass_timed.luau', 'w', encoding='utf-8', newline='').write(s)
print('build\\yass_timed.luau')
