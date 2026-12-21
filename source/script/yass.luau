--!nonstrict
-- YASS, Yet Another Simple Speedo, for VISE. This script only draws. The telemetry, the settings and their menu (End key) are in
-- plugins/yass.asi. Do not read title memory from here: vise.memory.read asks Windows about
-- the whole memory region first, which takes 7-10 ms per read inside the title's 1 GB heap.

local SHIFT_AT = 0.94 -- the white mark on the rev bar; from here on the bar and the gear are red
local FLASH_HZ = 3 -- how often the red bar flashes
local SWEEP_SECONDS = 0.160
-- The dial rises to just above the title's cards: the plugin reads how high they really reach. These two
-- are for when it cannot (or for the menu preview): a fixed share of the screen height, and how long to wait.
local POPUP_STRIP = 0.18
local CARD_WAIT = 0.3
local COLUMN = 2912 / 3840 -- the left edge of the cards' column, share of the HUD width
local CARD_GONE = 0.03 -- the plugin's value while there is no card (0.026)
local POPUP_HOLD = 0.6 -- seconds to wait after a popup ends before moving back
local CARD_HOLD = 0.15 -- the same once the plugin has seen the card itself disappear
-- The title's HUD message types that count as a popup in the dial's corner.
-- 14 = a phone card, which the plugin finds in the title's scripts. Left out: 11 = short notices such
-- as "Crime reported" and 12 = picture cards, which stay clear of the dial. Each popup's type goes to vise.log.
local POPUP_TYPES = { [14] = true }
local PROMPT_GAP = 70 -- units from the middle of the dial to the button prompts it moves left for (the dial reaches 65)
local RACE_GAP = 0.85 -- the same beside the display of a race, but from the side bars, in margins of the HUD: its digits start a little later
local HALF = 65 -- units from the middle to the outside of the side bars
local BOTTOM = 65 -- units from the middle down to just below the lowest symbols: what must stay clear of the cards
local SIZES = { 1.8, 2.4, 3.0, 3.6, 4.2, 4.8 } -- pixels per unit: 0.75x, 1.0x, 1.25x, 1.5x, 1.75x and 2.0x in the menu
local INDICATOR_HZ = 1.5 -- the title only says "signalling", so the flashing is done here

------------------------------------------------------------------------------------------------
-- Plugin data: one small page of its own, so reading it is cheap. Layout: struct Shared in speedo.cpp.

local PLUGIN_ADDRESSES = { 0x510000000000, 0x520000000000, 0x530000000000, 0x540000000000 }
local BLOCK_SIZE = 72
local VEHICLE, REVS, PAUSED, POPUPS_KNOWN, SLIP_LIT, ENGINE_WARN = 1, 2, 4, 8, 16, 32
local LEFT, RIGHT, POPUP_PREVIEW, LOW_BEAM, HIGH_BEAM = 64, 128, 256, 512, 1024
local ENGINE_BAD, NITROUS_ON, ELECTRIC, HUD_HIDDEN = 2048, 4096, 8192, 16384
local CARD_SHOWN, PHONE_IN_VIEW, PANEL_SHOWN, ACTIVITY_SHOWN = 32768, 65536, 131072, 262144
local BOAT, AIRCRAFT, ANCHORED, HAS_LANDING_GEAR = 524288, 1048576, 2097152, 4194304
local LANDING_GEAR_DOWN, LANDING_GEAR_MOVING, LANDING_GEAR_BROKEN, HAS_UNDERGLOW, UNDERGLOW = 8388608, 16777216, 33554432, 67108864, 134217728
local POPUP_FLAGS = bit32.bor(POPUPS_KNOWN, POPUP_PREVIEW, CARD_SHOWN, PHONE_IN_VIEW, PANEL_SHOWN, ACTIVITY_SHOWN)
local plugin_address: number? = nil
local plugin_checks = 0
local last_good: buffer? = nil
local last_good_at = -10

-- Settings, as last sent by the plugin
local scale = SIZES[2]
local kph, hdr, enabled = true, true, true
local knots = false -- in aircraft and boats
local USUAL_WHITE = 203 -- nits
local hud_white = USUAL_WHITE -- how bright the title's HUD is in HDR
local slip_lamp, engine_lamp, indicator_lamps, headlight_lamp = true, true, true, true
local special_lamps = true -- anchor and landing gear
local fuel_gauge, nitrous_gauge, show_gear = true, true, true
local at_edge = false -- the minimap is at the edge of the screen, so the dial goes to the other edge
local square = false -- the Square style: straight bar ends and dark outlines. Otherwise Rounded, like the title's map
local race_left = false -- in a race: to the left of its display instead of above it
local popup_mode = "move"
local POPUP_MODES = { "move", "hide", "off" }
local settings_word = -1

local function use_settings(word: number)
    if word == settings_word then
        return
    end
    settings_word = word
    scale = SIZES[bit32.band(word, 0xFF) + 1] or SIZES[2]
    popup_mode = POPUP_MODES[bit32.band(bit32.rshift(word, 8), 0xFF) + 1] or "move"
    local bits = bit32.rshift(word, 16)
    enabled, kph, hdr = bit32.btest(bits, 1), bit32.btest(bits, 2), bit32.btest(bits, 4)
    slip_lamp, engine_lamp = bit32.btest(bits, 8), bit32.btest(bits, 16)
    indicator_lamps, headlight_lamp = bit32.btest(bits, 32), bit32.btest(bits, 64)
    fuel_gauge, nitrous_gauge, show_gear = bit32.btest(bits, 128), bit32.btest(bits, 256), bit32.btest(bits, 512)
    at_edge, square, race_left = bit32.btest(bits, 1024), bit32.btest(bits, 2048), bit32.btest(bits, 4096)
    knots, special_lamps = bit32.btest(bits, 8192), bit32.btest(bits, 16384)
end

-- Called once per drawn frame: drawing goes on while the title is paused, the script tick does not.
local function plugin_block(now: number): buffer?
    if plugin_address then
        local b = vise.memory.read(plugin_address, BLOCK_SIZE)
        if b and buffer.readu32(b, 12) == 1 and buffer.readu32(b, 8) == buffer.readu32(b, 52) then
            last_good, last_good_at = b, now
            use_settings(buffer.readu32(b, 36))
            local white = buffer.readf32(b, 64)
            hud_white = if white > 0 then white else USUAL_WHITE
            return b
        end
        -- Caught the plugin in the middle of an update
        return if now - last_good_at < 0.25 then last_good else nil
    end
    -- Not found yet: look about once a second for the first minutes
    plugin_checks += 1
    if plugin_checks % 60 == 1 and plugin_checks < 20000 then
        for _, address in PLUGIN_ADDRESSES do
            local b = vise.memory.read(address, BLOCK_SIZE)
            if b and buffer.readstring(b, 0, 8) == "YASSDATA" then
                plugin_address = address
                vise.log("[yass] connected to the plugin")
                return nil
            end
        end
        if plugin_checks == 1 then
            vise.log("[yass] waiting for yass.asi (the title loads plugins when it starts)")
        end
    end
    return nil
end

------------------------------------------------------------------------------------------------
-- Popups

local popup_showing = 0

local function message_popup(mask: number): boolean
    local active = false
    if mask ~= 0 or popup_showing ~= 0 then
        for kind = 0, 14 do
            local bit = bit32.lshift(1, kind)
            if bit32.btest(mask, bit) then
                active = active or POPUP_TYPES[kind] == true
                if not bit32.btest(popup_showing, bit) then
                    vise.log(`[yass] title popup, type {kind}{if POPUP_TYPES[kind] then "" else " (ignored)"}`)
                end
            end
        end
    end
    popup_showing = mask
    return active
end

-- Whether the phone is out. It also is during a call, held to the ear.
local function phone_out(): boolean
    local phone = vise.gameui and vise.gameui.phone
    return phone ~= nil and phone.is_open ~= nil and phone.is_open() == true
end

------------------------------------------------------------------------------------------------
-- Tick: the few things that must be asked on the script thread, ten times a second

local busy_screen, phone_open = false, false
local cost_ms, cost_frames, cost_logged = 0, 0, false
local slow_ticks = 0
local call = vise.native.call

vise.on_tick(function()
    slow_ticks += 1
    if slow_ticks % 6 ~= 1 then
        return
    end
    local started = vise.perf.now_ms()
    busy_screen = call("CAMERA::IS_SCREEN_FADED_OUT", "->b") == true
        or call("ANIMSCENE::_IS_CUTSCENE_PLAYING", "->b") == true
        or call("DLC::GET_IS_LOADING_SCREEN_ACTIVE", "->b") == true
    phone_open = phone_out()
    cost_ms += vise.perf.now_ms() - started
end)

------------------------------------------------------------------------------------------------
-- Colour. VISE writes into the title's final frame as-is. With HDR on, that frame holds HDR10
-- code values, so sRGB colours are converted to HDR10, as bright as the title's own HUD.

local function linear(s: number): number
    return if s <= 0.04045 then s / 12.92 else ((s + 0.055) / 1.055) ^ 2.4
end

local function pq(value: number): number
    local y = (math.max(0, value) * hud_white / 10000) ^ 0.1593017578125
    return ((0.8359375 + 18.8515625 * y) / (1 + 18.6875 * y)) ^ 78.84375
end

local function frame_colour(r: number, g: number, b: number): (number, number, number)
    r, g, b = r / 255, g / 255, b / 255
    if not hdr then
        return r, g, b
    end
    r, g, b = linear(r), linear(g), linear(b)
    return pq(0.627404 * r + 0.329282 * g + 0.0433136 * b),
        pq(0.069097 * r + 0.91954 * g + 0.0113612 * b),
        pq(0.0163916 * r + 0.0880132 * g + 0.895595 * b)
end

------------------------------------------------------------------------------------------------
-- Bars: pieces of a ring with round or straight ends, one for the revs and one on each side. The coloured part is a white texture
-- that is tinted when drawn, and only the pixels where its end moved are computed again.

local fade = 0 -- opacity of everything

type Shape = { radius: number, width: number, start: number, span: number } -- units, and degrees clockwise from the right
local REV: Shape = { radius = 51, width = 5.4, start = 135, span = 270 }
local SIDE: Shape = { radius = 62, width = 3.9, start = 145, span = 70 } -- the left one; the right one is its mirror image
-- Square: like the title's compass, a thin see-through dark outline around every bar, and a see-through light ground in it.
local OUTLINE = 0.85
-- Rounded: like around the title's map, a thin, half see-through light line, with a little of the dark ground
-- between it and the bar. In units; at 1.0x on a 1440p screen the line is as wide as the map's.
local GAP, LINE = 0.55, 0.8
local LINE_ALPHA = 0.5
local DIAL_SIZE = 124 -- texture of the dial and the rev bar
local SIDE_LEFT, SIDE_WIDTH, SIDE_HEIGHT = 66, 24, 76 -- texture: from 66 units left of the middle

-- VISE stops a callback after 120000 steps (loop turns and calls). So textures are built a few rows
-- per frame, and a frame that already moved one bar a long way leaves the next bar for the next frame.
local PIXELS_PER_FRAME = 2500
local DISC_PIXELS_PER_FRAME = 3000 -- most of these are simpler
local BAR_PIXELS_PER_FRAME = 20000
local bar_pixels = 0

type Bar = {
    shape: Shape, canvas: number, pixels: buffer, width: number, height: number,
    density: number, -- pixels per degree
    buckets: { { number } }, -- [degree + 11] = offset, angle, distance, coverage, ...
    level: number, -- degrees filled
}

-- White, fully transparent. Filled by doubling: VISE limits the loop steps of one callback.
local function clear_pixels(width: number, height: number): buffer
    local pixels = buffer.create(width * height * 4)
    local length, filled = buffer.len(pixels), 4
    buffer.writeu32(pixels, 0, 0x00FFFFFF)
    while filled < length do
        local count = math.min(filled, length - filled)
        buffer.copy(pixels, filled, pixels, 0, count)
        filled += count
    end
    return pixels
end

-- Calls visit(offset of the pixel, dx, dy) for the pixels of a ring around (ox, oy), a few rows at a
-- time: each call of the returned function does one part and returns true once the ring is complete.
local function each_ring_pixel(width: number, height: number, ox: number, oy: number, from: number, to: number, mirror: boolean, visit: (number, number, number) -> (), at_once: number?): () -> boolean
    local inner, outer = from ^ 2, to ^ 2
    local next_row = 0
    local function row(y: number): number
        local visited = 0
        local dy = y + 0.5 - oy
        local edge = math.sqrt(math.max(0, outer - dy * dy))
        local hole = math.floor(math.sqrt(math.max(0, inner - dy * dy))) - 1
        local x = math.max(0, math.floor(ox - edge)) - 1
        local x_end = math.min(width - 1, math.ceil(ox + edge))
        while x < x_end do
            x += 1
            local dx = x + 0.5 - ox
            if hole > 0 and math.abs(dx) < hole then
                x = math.floor(ox + hole) -- jump over the empty middle
                if x > x_end then
                    break
                end
                dx = x + 0.5 - ox
            end
            local square = dx * dx + dy * dy
            if square >= inner and square <= outer then
                visit((y * width + (if mirror then width - 1 - x else x)) * 4, dx, dy)
                visited += 1
            end
        end
        return visited
    end
    return function()
        local visited = 0
        while next_row < height and visited < (at_once or PIXELS_PER_FRAME) do
            visited += row(next_row)
            next_row += 1
        end
        return next_row >= height
    end
end

-- How far the middle of a round end is from the end itself, in degrees
local function cap(shape: Shape): number
    return if square then 0 else math.deg(shape.width / 2 / shape.radius)
end

-- How far a pixel is outside a bar of `span` degrees, in pixels; negative inside
local function outside(shape: Shape, angle: number, distance: number): number
    local radius, half = shape.radius * scale, shape.width * scale / 2
    local side = math.abs(distance - radius) - half
    if square then
        return math.max(side,
            if angle <= 90 then -distance * math.sin(math.rad(angle)) else side,
            if angle >= shape.span - 90 then -distance * math.sin(math.rad(shape.span - angle)) else side)
    end
    local first = math.deg(half / radius)
    local past = math.max(first - angle, angle - (shape.span - first))
    return if past <= 0 then side else math.sqrt(distance * distance + radius * radius - 2 * distance * radius * math.cos(math.rad(past))) - half
end

-- Degrees from the start of the bar, -45 to 315
local function angle_in(shape: Shape, dx: number, dy: number): number
    local angle = (math.deg(math.atan2(dy, dx)) - shape.start) % 360
    return if angle >= 315 then angle - 360 else angle
end

-- (ox, oy) is the middle of the dial inside the texture. `mirror` flips the picture left to right.
-- Returns the bar and the function that fills it in: see each_ring_pixel.
local function new_bar(shape: Shape, width: number, height: number, ox: number, oy: number, mirror: boolean): (Bar?, () -> boolean)
    local canvas = vise.ui.canvas_create(width, height)
    if not canvas then
        return nil, function() return true end
    end
    local buckets: { { number } } = {}
    for i = 1, shape.span + 21 do
        buckets[i] = {}
    end
    local radius, reach = shape.radius * scale, shape.width * scale / 2 + 1
    local fill = each_ring_pixel(width, height, ox, oy, radius - reach, radius + reach, mirror, function(offset, dx, dy)
        local angle = angle_in(shape, dx, dy)
        local bucket = buckets[math.floor(angle) + 11]
        if not bucket then
            return
        end
        local distance = math.sqrt(dx * dx + dy * dy)
        local cover = math.clamp(0.5 - outside(shape, angle, distance), 0, 1)
        if cover > 0 then
            local n = #bucket
            bucket[n + 1], bucket[n + 2], bucket[n + 3], bucket[n + 4] = offset + 3, angle, distance, cover
        end
    end)
    return {
        shape = shape, canvas = canvas, pixels = clear_pixels(width, height), width = width, height = height,
        density = 2 * reach * math.rad(radius), buckets = buckets, level = -1,
    }, fill
end

-- Fills the bar up to `level` degrees. Returns false while it has never been drawn.
local function update_bar(bar: Bar, level: number): boolean
    -- A tenth of a degree is about a tenth of a pixel here: skip uploads nobody can see.
    if bar.level >= 0 and math.abs(level - bar.level) < 0.1 then
        return true
    end
    local round = cap(bar.shape)
    local first, last = -10, math.ceil(level) + 2
    if bar.level >= 0 then
        first = math.floor(math.min(bar.level, level) - round) - 2
        last = math.ceil(math.max(bar.level, level)) + 2
    end
    local work = (last - first) * bar.density
    if bar_pixels > 0 and bar_pixels + work > BAR_PIXELS_PER_FRAME then
        return bar.level >= 0 -- next frame
    end
    bar_pixels += work
    local pixels, buckets = bar.pixels, bar.buckets
    local radius, half = bar.shape.radius * scale, bar.shape.width * scale / 2
    for degree = math.max(first, -10), math.min(last, #buckets - 11) do
        local bucket = buckets[degree + 11]
        for n = 1, #bucket, 4 do
            local past = bucket[n + 1] - level + round -- degrees beyond the end, or the middle of a round end
            local cover = bucket[n + 3]
            if past > round + 3 then
                cover = 0
            elseif square then
                if past > -3 then
                    cover = math.min(cover, math.clamp(0.5 - bucket[n + 2] * math.rad(past), 0, 1))
                end
            elseif past > 0 then
                local distance = bucket[n + 2]
                local out = math.sqrt(distance * distance + radius * radius - 2 * distance * radius * math.cos(math.rad(past))) - half
                cover = math.min(cover, math.clamp(0.5 - out, 0, 1))
            end
            buffer.writeu8(pixels, bucket[n], math.floor(cover * 255 + 0.5))
        end
    end
    bar.level = level
    vise.ui.canvas_update(bar.canvas, pixels)
    return true
end

type Colour = { number } -- r, g, b
local WHITE: Colour = { 251, 251, 255 }
local UNIT_GREY: Colour = { 180, 180, 192 }
local GREY: Colour = { 128, 128, 139 } -- a lamp that is off
local TRACK: Colour = { 56, 56, 79 } -- Rounded: the empty part of a bar, the ground of the title's signs
local TRACK_ALPHA = 0.85
local SQUARE_TRACK: Colour = { 204, 204, 210 } -- Square: the empty part of a bar
-- How strong Square's outline and ground are. See-through things blend differently in HDR; these two look the same.
local SQUARE_SDR, SQUARE_HDR = { line = 0.3, ground = 0.3 }, { line = 0.2, ground = 0.35 }
local DARK: Colour = { 26, 26, 38 } -- the disc, the plates and the outline of Square
local BAR_BLUE: Colour = { 115, 207, 232 }
local YELLOW: Colour = { 255, 201, 77 }
local RED: Colour = { 255, 91, 91 }
local GREEN: Colour = { 95, 220, 138 }
local BLUE: Colour = { 127, 180, 255 }

local function mixed(from: Colour, to: Colour, share: number): Colour
    return { from[1] + (to[1] - from[1]) * share, from[2] + (to[2] - from[2]) * share, from[3] + (to[3] - from[3]) * share }
end

local function draw_bar(bar: Bar, x: number, y: number, level: number, colour: Colour, alpha: number)
    if level > 0.2 and update_bar(bar, level) then
        local r, g, b = frame_colour(colour[1], colour[2], colour[3])
        vise.ui.canvas_draw(bar.canvas, x, y, bar.width, bar.height, r, g, b, alpha)
    end
end

-- The empty bar with its outline. With `disc` (a radius in units) also the see-through
-- dark disc inside it, a little lighter towards its edge.
local function new_track(shape: Shape, width: number, height: number, ox: number, oy: number, mirror: boolean, disc: number?): (number?, () -> boolean)
    local canvas = vise.ui.canvas_create(width, height)
    if not canvas then
        return nil, function() return true end
    end
    local pixels = clear_pixels(width, height)
    local border = if square then OUTLINE else GAP + LINE
    local radius, reach = shape.radius * scale, (shape.width / 2 + border) * scale + 1
    local disc_radius = (disc or 0) * scale
    local dark_r, dark_g, dark_b = frame_colour(DARK[1], DARK[2], DARK[3])
    local fill = each_ring_pixel(width, height, ox, oy, if disc then 0 else radius - reach, radius + reach, mirror, function(offset, dx, dy)
        local distance = math.sqrt(dx * dx + dy * dy)
        local r, g, b, a = dark_r, dark_g, dark_b, 0
        if distance < disc_radius + 1 then
            local edge = 1 - distance / disc_radius
            a = (if edge < 0.3 then 0.6 + 0.6 * math.max(0, edge) else 0.78 + (edge - 0.3) * 0.03) * math.clamp(disc_radius - distance + 0.5, 0, 1)
        end
        if distance > radius - reach then
            local out = outside(shape, angle_in(shape, dx, dy), distance)
            local cover = math.clamp(0.5 - out + border * scale, 0, 1)
            if square then
                if cover > 0 then
                    local inner = math.clamp(0.5 - out, 0, 1)
                    local strength = if hdr then SQUARE_HDR else SQUARE_SDR
                    local ground, line = inner * strength.ground, (cover - inner) * strength.line
                    local under = a * (1 - ground - line)
                    a = under + ground + line
                    local colour = mixed(DARK, SQUARE_TRACK, ground / a)
                    r, g, b = frame_colour(colour[1], colour[2], colour[3])
                end
            elseif cover > 0 then -- the ground over the disc, then the line over both
                local ground = cover * TRACK_ALPHA
                local line = cover * (1 - math.clamp(0.5 - out + GAP * scale, 0, 1)) * LINE_ALPHA
                local under, middle = a * (1 - ground) * (1 - line), ground * (1 - line)
                a = under + middle + line
                r, g, b = frame_colour(
                    (DARK[1] * under + TRACK[1] * middle + WHITE[1] * line) / a,
                    (DARK[2] * under + TRACK[2] * middle + WHITE[2] * line) / a,
                    (DARK[3] * under + TRACK[3] * middle + WHITE[3] * line) / a)
            end
        end
        if a > 0 then
            buffer.writeu8(pixels, offset, math.floor(r * 255 + 0.5))
            buffer.writeu8(pixels, offset + 1, math.floor(g * 255 + 0.5))
            buffer.writeu8(pixels, offset + 2, math.floor(b * 255 + 0.5))
            buffer.writeu8(pixels, offset + 3, math.floor(a * 255 + 0.5))
        end
    end, if disc then DISC_PIXELS_PER_FRAME else nil)
    return canvas, function()
        local complete = fill()
        if complete then
            vise.ui.canvas_update(canvas, pixels)
        end
        return complete
    end
end

------------------------------------------------------------------------------------------------
-- Symbols and digits: two sheets in memory. Their cells are listed in source/artwork/MakeAssets.cs.

type Sheet = { w: number, h: number, columns: number, rows: number, data: string }
local ART_FILES: { [number]: () -> any } = { -- one file for each size, loaded when it is needed
    [1.8] = function() return require("yass_art_18") end,
    [2.4] = function() return require("yass_art_24") end,
    [3.0] = function() return require("yass_art_30") end,
    [3.6] = function() return require("yass_art_36") end,
    [4.2] = function() return require("yass_art_42") end,
    [4.8] = function() return require("yass_art_48") end,
}
local ART: any, art_scale = nil, 0
local symbols_canvas: number?, digits_canvas: number? = nil, nil

local function art(name: string): Sheet
    if art_scale ~= scale then
        ART, art_scale = ART_FILES[scale](), scale
    end
    return ART[name]
end

local function load_sheet(sheet: Sheet): (number?, () -> boolean)
    local canvas = vise.ui.canvas_create(sheet.w, sheet.h)
    if not canvas then
        return nil, function() return true end
    end
    local pixels = clear_pixels(sheet.w, sheet.h)
    local data = sheet.data
    local at, i = 0, 1
    local function value(position: number): number
        local code = string.byte(data, position)
        return if code == 99 then 57 else code - 35
    end
    return canvas, function()
        local stop = i + PIXELS_PER_FRAME * 2
        while i < #data and i < stop do
            if string.byte(data, i) == 33 then
                at += value(i + 1)
            else
                local light = math.floor(value(i + 1) * 255 / 63 + 0.5)
                buffer.writeu32(pixels, at * 4, light * 0x010101 + math.floor(value(i) * 255 / 63 + 0.5) * 0x1000000)
                at += 1
            end
            i += 2
        end
        if i < #data then
            return false
        end
        vise.ui.canvas_update(canvas, pixels)
        return true
    end
end

local LAMP_LEFT, LAMP_RIGHT, LAMP_SLIP, LAMP_ENGINE, LAMP_LOW, LAMP_HIGH, GEARS = 0, 1, 2, 3, 4, 5, 6
local FUEL_PUMP, NITROUS, BATTERY, PLATE, PLATE_OFF, PLATE_LINE, MPH, KPH = 17, 18, 19, 20, 21, 22, 23, 24
local SQUARE_OFF, SQUARE_INSIDE = 25, 26
local LAMP_ANCHOR, LAMP_LANDING_GEAR, LAMP_UNDERGLOW, KTS = 27, 28, 29, 30

-- Draws one cell of a sheet with its middle at (cx, cy)
local function draw_cell(canvas: number?, sheet: Sheet, cell: number, cx: number, cy: number, colour: Colour)
    if not canvas then
        return
    end
    local w, h = sheet.w // sheet.columns, sheet.h // sheet.rows
    local x, y = math.round(cx - w / 2), math.round(cy - h / 2)
    local r, g, b = frame_colour(colour[1], colour[2], colour[3])
    vise.ui.push_clip_rect(x, y, w, h)
    vise.ui.canvas_draw(canvas, x - cell % sheet.columns * w, y - cell // sheet.columns * h, sheet.w, sheet.h, r, g, b, fade)
    vise.ui.pop_clip_rect()
end

local function draw_symbol(symbol: number, cx: number, cy: number, colour: Colour)
    draw_cell(symbols_canvas, art("symbols"), symbol, cx, cy, colour)
end

-- A whole number with the middle of its ink at (cx, cy)
local function draw_number(number: number, cx: number, cy: number)
    local text = string.format("%d", number)
    local sheet, spacing = art("digits"), ART.spacing
    local function digit(i: number): (number, { number })
        local value = string.byte(text, i) - 48
        return value, spacing[value + 1]
    end
    local pen, first, last = 0, 0, 0
    for i = 1, #text do
        local _, space = digit(i)
        first = if i == 1 then space[1] else first
        last = pen + space[2]
        pen += space[3]
    end
    pen = -(first + last) / 2
    for i = 1, #text do
        local value, space = digit(i)
        draw_cell(digits_canvas, sheet, value, cx + (pen + (space[1] + space[2]) / 2) * scale, cy, WHITE)
        pen += space[3]
    end
end

-- A symbol on its round plate, `reach` units from the middle of the dial at `angle` degrees clockwise from the right.
-- "off" = grey on a see-through plate, "on" = coloured, "full" = the plate itself is coloured.
local function draw_plate(symbol: number, mx: number, my: number, reach: number, angle: number, state: "off" | "on" | "full", colour: Colour)
    local cx = math.round(mx + reach * scale * math.cos(math.rad(angle)))
    local cy = math.round(my + reach * scale * math.sin(math.rad(angle)))
    if square then
        draw_symbol(if state == "off" then SQUARE_OFF else PLATE, cx, cy, DARK)
        if state == "full" then
            draw_symbol(SQUARE_INSIDE, cx, cy, colour)
        end
    else
        draw_symbol(if state == "off" then PLATE_OFF else PLATE, cx, cy, if state == "full" then colour else DARK)
        draw_symbol(PLATE_LINE, cx, cy, WHITE)
    end
    draw_symbol(symbol, cx, cy, if state == "off" then GREY elseif state == "full" then DARK else colour)
end

------------------------------------------------------------------------------------------------
-- Textures are made again when the size or the HDR setting changes (or the HUD's brightness), spread over about half a second

local rev_bar: Bar?, fuel_bar: Bar?, nitrous_bar: Bar? = nil, nil, nil
local dial_canvas: number?, fuel_track: number?, nitrous_track: number? = nil, nil, nil
local built_for = ""
local build_stage = 0
local build_part: (() -> boolean)? = nil
local ready: { boolean } = {} -- by build stage
local DIAL, SYMBOLS, DIGITS, REV_BAR, FUEL_TRACK, FUEL_BAR, NITROUS_TRACK, NITROUS_BAR = 1, 2, 3, 4, 5, 6, 7, 8
local STAGES = 8

local function build_textures()
    local wanted = `{scale} {square} {hdr} {hud_white}`
    if built_for ~= wanted then
        for _, bar in { rev_bar or false, fuel_bar or false, nitrous_bar or false } do
            if bar then
                vise.ui.canvas_destroy((bar :: Bar).canvas)
            end
        end
        for _, canvas in { dial_canvas or false, fuel_track or false, nitrous_track or false, symbols_canvas or false, digits_canvas or false } do
            if canvas then
                vise.ui.canvas_destroy(canvas :: number)
            end
        end
        rev_bar, fuel_bar, nitrous_bar, dial_canvas, fuel_track, nitrous_track, symbols_canvas, digits_canvas = nil, nil, nil, nil, nil, nil, nil, nil
        built_for, build_stage, build_part, ready = wanted, 0, nil, {}
    end
    if build_part then
        if build_part() then
            ready[build_stage] = true
            build_part = nil
        end
        return
    end
    if build_stage >= STAGES then
        return
    end
    build_stage += 1
    local width, height, ox = math.ceil(SIDE_WIDTH * scale), math.ceil(SIDE_HEIGHT * scale), SIDE_LEFT * scale
    local size = math.ceil(DIAL_SIZE * scale)
    if build_stage == DIAL then
        dial_canvas, build_part = new_track(REV, size, size, size / 2, size / 2, false,
            if square then REV.radius - REV.width / 2 else 47.7) -- up to the bar, or under its line
    elseif build_stage == SYMBOLS then
        symbols_canvas, build_part = load_sheet(art("symbols"))
    elseif build_stage == DIGITS then
        digits_canvas, build_part = load_sheet(art("digits"))
    elseif build_stage == REV_BAR then
        rev_bar, build_part = new_bar(REV, size, size, size / 2, size / 2, false)
    elseif build_stage == FUEL_TRACK then
        fuel_track, build_part = new_track(SIDE, width, height, ox, height / 2, true)
    elseif build_stage == FUEL_BAR then
        fuel_bar, build_part = new_bar(SIDE, width, height, ox, height / 2, true)
    elseif build_stage == NITROUS_TRACK then
        nitrous_track, build_part = new_track(SIDE, width, height, ox, height / 2, false)
    else
        nitrous_bar, build_part = new_bar(SIDE, width, height, ox, height / 2, false)
    end
end

------------------------------------------------------------------------------------------------
-- Motion

-- `value` follows `lead`, which follows the target. Both close the same share of their gap per second, so the value
-- starts softly, never overshoots, and moves the same at any frame rate. After `response` seconds 90% is done.
type Motion = { value: number, lead: number }

local function step_motion(motion: Motion, target: number, elapsed: number, response: number): number
    local passed = 3.89 * math.max(elapsed, 0) / response
    local left = math.exp(-passed)
    local lead_gap = motion.lead - target
    motion.value = target + (motion.value - target + lead_gap * passed) * left
    motion.lead = target + lead_gap * left
    return motion.value
end

------------------------------------------------------------------------------------------------
-- Drawing

local speed_motion: Motion = { value = 0, lead = 0 }
local revs_motion: Motion = { value = 0, lead = 0 }
local lift_motion: Motion = { value = 0, lead = 0 }
local fuel_motion: Motion = { value = 0, lead = 0 }
local nitrous_motion: Motion = { value = 0, lead = 0 }
local FADE = 0.08 -- getting in or out, and hiding for the phone: about 0.25 s in all
local last_ride: buffer? = nil -- what the dial shows while it fades out after getting out
local warning_level = 0
local warning_started = 0
local was_warning = false
local drawn_vehicle: any = nil
local last_frame = 0
local phone_until = 0
local popup_until = 0
local popup_started = 0
local aside_motion: Motion = { value = 0, lead = 0 }
local prompts_until = 0
local activity_left = COLUMN
local side = 1 -- the furthest left that something beside the dial reached lately, share of the HUD width
local side_at, side_until = 0, 0
local card_strip = 0 -- the highest the cards reached lately
local card_strip_at = 0
local activity_until = 0
local panel_until = 0
local last_revs: number? = nil
local last_revs_at = 0

-- Lamps in an arc above the dial: left arrow, headlights, slip, engine, right arrow. Lamps switched off in the menu leave no gap.
local LAMP_REACH, LAMP_STEP = 67, 15.5 -- units from the middle, degrees apart

local function draw_lamps(now: number, flags: number, mx: number, my: number)
    local function lamp(symbol: number, place: number, colour: Colour?)
        draw_plate(symbol, mx, my, LAMP_REACH, 270 + place * LAMP_STEP, if colour then "on" else "off", colour or GREY)
    end
    local on_boat, in_aircraft = bit32.btest(flags, BOAT), bit32.btest(flags, AIRCRAFT)
    local on_road = not on_boat and not in_aircraft
    if indicator_lamps and on_road then
        local flash = now * INDICATOR_HZ % 1 < 0.5
        lamp(LAMP_LEFT, -2, if flash and bit32.btest(flags, LEFT) then GREEN else nil)
        lamp(LAMP_RIGHT, 2, if flash and bit32.btest(flags, RIGHT) then GREEN else nil)
    end
    -- The others are centred at the top. The second one is what the kind of vehicle needs: wheel slip, anchor or landing gear.
    local first = headlight_lamp and (not on_boat or bit32.btest(flags, HAS_UNDERGLOW))
    local second = if on_road then slip_lamp else special_lamps and (on_boat or bit32.btest(flags, HAS_LANDING_GEAR))
    local place = (1 - (if first then 1 else 0) - (if second then 1 else 0) - (if engine_lamp then 1 else 0)) / 2
    if first then
        if on_boat then
            lamp(LAMP_UNDERGLOW, place, if bit32.btest(flags, UNDERGLOW) then GREEN else nil)
        else
            local high = bit32.btest(flags, HIGH_BEAM)
            lamp(if high then LAMP_HIGH else LAMP_LOW, place, if high then BLUE elseif bit32.btest(flags, LOW_BEAM) then GREEN else nil)
        end
        place += 1
    end
    if second then
        if on_road then
            lamp(LAMP_SLIP, place, if bit32.btest(flags, SLIP_LIT) then YELLOW else nil)
        elseif on_boat then
            lamp(LAMP_ANCHOR, place, if bit32.btest(flags, ANCHORED) then YELLOW else nil)
        else
            lamp(LAMP_LANDING_GEAR, place, if bit32.btest(flags, LANDING_GEAR_BROKEN) then RED elseif bit32.btest(flags, LANDING_GEAR_MOVING) then YELLOW
                elseif bit32.btest(flags, LANDING_GEAR_DOWN) then GREEN else nil)
        end
        place += 1
    end
    if engine_lamp then
        lamp(LAMP_ENGINE, place, if bit32.btest(flags, ENGINE_BAD) then RED elseif bit32.btest(flags, ENGINE_WARN) then YELLOW else nil)
    end
end

-- The bars at the sides, with their symbol below. `side` is -1 for the left one, 1 for the right one.
local FUEL_LOW = 0.25 -- yellow; the title's own light comes on at about this level
local FUEL_EMPTY = 0.15 -- red
local SYMBOL_REACH, SYMBOL_ANGLE = 67.5, 47

local function draw_side(side: number, track: number?, bar: Bar?, level: number, symbol: number, colour: Colour, active: boolean, mx: number, my: number)
    if not track or not bar then
        return
    end
    local left = SIDE_LEFT * scale
    local x = math.round(if side < 0 then mx - left else mx + left - bar.width)
    local y = math.round(my - bar.height / 2)
    vise.ui.canvas_draw(track, x, y, bar.width, bar.height, 1, 1, 1, fade)
    draw_bar(bar, x, y, SIDE.span * math.min(level, 1), colour, fade)
    draw_plate(symbol, mx, my, SYMBOL_REACH, if side < 0 then 180 - SYMBOL_ANGLE else SYMBOL_ANGLE, if active then "full" else "on", colour)
end

-- Returns whether the dial is on screen
local function draw(now: number): boolean
    local elapsed = math.clamp(now - last_frame, 0, 0.1)
    last_frame = now
    local block = plugin_block(now)
    local flags = if block then buffer.readu32(block, 16) else 0
    local popups = if block then buffer.readu32(block, 32) else 0
    local cards = if block then buffer.readf32(block, 56) else 0
    local prompts = if block then buffer.readf32(block, 60) else 0
    if not block or not enabled or busy_screen then
        drawn_vehicle, last_ride, fade = nil, nil, 0
        return false
    end
    if bit32.btest(flags, PAUSED) then
        return false
    end
    bar_pixels = 0
    build_textures() -- on foot too, so everything is ready when the player gets in
    if bit32.btest(flags, HUD_HIDDEN) then
        -- Car menu, weapon wheel or cinematic camera. Gone at once, then fades back in.
        drawn_vehicle, last_ride, fade = nil, nil, 0
        return false
    end
    local riding = bit32.btest(flags, VEHICLE)
    if riding then
        last_ride = block
    elseif last_ride and fade >= 0.01 then
        -- Just got out: fade out with the last values. Only the popups stay live.
        block = last_ride
        flags = bit32.bor(bit32.band(buffer.readu32(last_ride, 16), bit32.bnot(POPUP_FLAGS)), bit32.band(flags, POPUP_FLAGS))
    else
        drawn_vehicle, last_ride, fade = nil, nil, 0
        return false
    end
    local vehicle = buffer.readu32(block, 20)
    local width, height = vise.ui.viewport_size()
    if width < 320 or height < 240 then
        return false
    end
    -- Boats and aircraft have no gears to change, so there is no shift mark and full power is not red
    local on_road = not bit32.btest(flags, BOAT + AIRCRAFT)
    local in_knots = knots and not on_road
    local factor = if in_knots then 1.9438444924 elseif kph then 3.6 else 2.2369362921
    local speed = buffer.readf32(block, 24)
    if speed < 0.08 then
        speed = 0
    end
    local fuel, nitrous, gear = buffer.readf32(block, 40), buffer.readf32(block, 44), buffer.readi32(block, 48)
    local revs: number? = nil
    if bit32.btest(flags, REVS) then
        revs = math.min(1, buffer.readf32(block, 28))
        last_revs, last_revs_at = revs, now
    elseif drawn_vehicle == vehicle and now - last_revs_at < 0.25 then
        revs = last_revs -- the engine record can move between two reads
    end
    local warning = on_road and revs ~= nil and revs >= SHIFT_AT
    if warning and not was_warning then
        warning_started = now
    end
    was_warning = warning
    if drawn_vehicle ~= vehicle then
        drawn_vehicle = vehicle
        speed_motion = { value = speed, lead = speed }
        revs_motion = { value = revs or 0, lead = revs or 0 }
        fuel_motion = { value = math.max(0, fuel), lead = math.max(0, fuel) }
        nitrous_motion = { value = math.max(0, nitrous), lead = math.max(0, nitrous) }
        warning_level = if warning then 1 else 0
    else
        warning_level += ((if warning then 1 else 0) - warning_level)
            * (1 - math.exp(-elapsed / (if warning then 0.045 else 0.09)))
    end
    local shown_speed = step_motion(speed_motion, speed, elapsed, 0.13)
    local shown_revs = math.clamp(step_motion(revs_motion, revs or 0, elapsed, SWEEP_SECONDS), 0, 1)

    -- Popups: a message or a call lifts the dial above the card strip. The phone fills the whole corner while the
    -- player looks at it, so there the dial fades out instead. In a call it is at the ear, and only the card is left.
    local message = message_popup(if bit32.btest(flags, POPUPS_KNOWN) then popups else 0)
    local card = bit32.btest(flags, CARD_SHOWN)
    if message or card or bit32.btest(flags, POPUP_PREVIEW) then
        if now >= popup_until and now >= activity_until then
            popup_started, card_strip = now, 0
        end
        popup_until = math.max(popup_until, now + (if message or not card then POPUP_HOLD else CARD_HOLD))
    end
    if phone_open and (bit32.btest(flags, PHONE_IN_VIEW) or not card) then
        phone_until = now + POPUP_HOLD
    end
    if prompts > 0 then
        prompts_until = now + POPUP_HOLD
    end
    -- The display of a race is in the cards' column too, and stays for the whole race
    if bit32.btest(flags, ACTIVITY_SHOWN) then
        if now >= popup_until and now >= activity_until then
            popup_started, card_strip = now, 0
        end
        activity_until = now + CARD_HOLD
        local left = buffer.readf32(block, 68)
        activity_left = if left > 0 then left else COLUMN
    end
    if bit32.btest(flags, PANEL_SHOWN) then
        panel_until = now + POPUP_HOLD
    end
    local racing, panel = now < activity_until, now < panel_until
    local busy, phone, prompted = now < popup_until, now < phone_until, now < prompts_until
    local entering = fade == 0

    -- Opposite the minimap: as far from the side of the title's centred 16:9 area as the map, 1/60 of its width, or from the
    -- edge of the screen. Cards, prompts and the display of a race end on the same line.
    -- Cards, prompts and the phone always stay in the 16:9 area, up to 1/60 from its side: a dial beside them stays as it is.
    local hud_width = math.min(width, height * 16 / 9)
    local hud_right = (width + hud_width) / 2
    local margin = hud_width / 60
    local centre_x = (if at_edge then width else hud_right) - margin - HALF * scale
    local centre_y = math.min(height - hud_width * 0.0582, height - 62 * scale)
    if centre_x - HALF * scale >= hud_right - margin then
        busy, prompted, phone, racing = false, false, false, false
    end

    local hidden = popup_mode ~= "off" and (phone or ((busy or prompted) and popup_mode == "hide"))
    if riding and fade == 0 and (build_stage < STAGES or build_part) then
        return false -- still making the textures
    end
    fade += ((if hidden or not riding then 0 else 1) - fade) * (1 - math.exp(-elapsed / FADE))

    local lift = 0
    -- In a race the dial can also stay beside its display. A card then comes above that display and is as wide as the column.
    local beside = racing and race_left and popup_mode ~= "off"
    -- Up above a card or the display of a race, which would otherwise be hidden for the whole race. Not for a panel: that is
    -- too high, and whatever is above it is in the same column, which the dial leaves to the left.
    if not panel and not beside and (racing and popup_mode ~= "off" or busy and popup_mode == "move") then
        -- Down again only after a while: the dial must not bob while cards come and go
        if cards > CARD_GONE and (cards >= card_strip or now - card_strip_at > POPUP_HOLD) then
            card_strip = cards
        end
        if cards >= card_strip then
            card_strip_at = now
        end
        local strip = card_strip
        if strip == 0 and (cards == 0 or now - popup_started > CARD_WAIT or bit32.btest(flags, POPUP_PREVIEW)) then
            strip = POPUP_STRIP
        end
        lift = math.clamp(centre_y + BOTTOM * scale - height * (1 - strip), 0, math.max(0, centre_y - 90 * scale))
    end
    -- Button prompts (what you can say to someone) and panels: make room by moving left. Cards are above the prompts, so a dial
    -- above the cards has nothing to avoid.
    local reach = if prompted and prompts > 0 and popup_mode == "move" then prompts else 1
    if beside then
        local more = math.max(0, margin * RACE_GAP - (PROMPT_GAP - HALF) * scale) / hud_width
        reach = math.min(reach, if busy and popup_mode == "move" then COLUMN else activity_left - more)
    end
    if reach < 1 then
        if now >= side_until or reach <= side or now - side_at > POPUP_HOLD then -- back to the right only after a while
            side = reach
        end
        if reach <= side then
            side_at = now
        end
        side_until = now + POPUP_HOLD
    end
    local aside = 0
    if now < side_until and lift == 0 then
        aside = math.max(0, centre_x + PROMPT_GAP * scale - (hud_right - hud_width) - hud_width * side)
    end
    if entering then -- appear in the right place instead of moving there
        lift_motion, aside_motion = { value = lift, lead = lift }, { value = aside, lead = aside }
    end
    centre_y -= step_motion(lift_motion, lift, elapsed, 0.28)
    centre_x -= step_motion(aside_motion, aside, elapsed, 0.28)
    if fade < 0.01 then
        return false
    end

    local size = math.ceil(DIAL_SIZE * scale)
    local x, y = math.round(centre_x - size / 2), math.round(centre_y - size / 2)
    local mx, my = x + size / 2, y + size / 2
    if dial_canvas and ready[DIAL] then
        vise.ui.canvas_draw(dial_canvas, x, y, size, size, 1, 1, 1, fade)
    end
    draw_symbol(if in_knots then KTS elseif kph then KPH else MPH, mx, my + 16.8 * scale, UNIT_GREY)

    -- At the shift point the bar turns red and flashes: down to 55% in Square, 70% in Rounded, where the ground is darker
    local flash = math.abs((now - warning_started) * FLASH_HZ % 1 * 2 - 1)
    if revs and rev_bar and ready[REV_BAR] then
        draw_bar(rev_bar, x, y, REV.span * shown_revs, mixed(WHITE, RED, warning_level), fade * (1 - (if square then 0.45 else 0.3) * warning_level * (1 - flash)))
    end
    -- The shift mark, across the bar
    if on_road then
        local angle = math.rad(REV.start + REV.span * SHIFT_AT)
        local cx, cy = math.cos(angle) * scale, math.sin(angle) * scale
        local r, g, b = frame_colour(WHITE[1], WHITE[2], WHITE[3])
        if square then
            local dark_r, dark_g, dark_b = frame_colour(DARK[1], DARK[2], DARK[3])
            vise.ui.draw_line(mx + 46.45 * cx, my + 46.45 * cy, mx + 55.55 * cx, my + 55.55 * cy, dark_r, dark_g, dark_b, fade, 3.8 * scale)
            vise.ui.draw_line(mx + 47.3 * cx, my + 47.3 * cy, mx + 54.7 * cx, my + 54.7 * cy, r, g, b, fade, 2.1 * scale)
        else
            local thick = 2.2 * scale
            vise.ui.draw_line(mx + 47.9 * cx, my + 47.9 * cy, mx + 54.1 * cx, my + 54.1 * cy, r, g, b, fade, thick)
            for _, reach in { 47.9, 54.1 } do -- its round ends
                vise.ui.draw_rect(mx + reach * cx - thick / 2, my + reach * cy - thick / 2, thick, thick, r, g, b, fade, thick / 2)
            end
        end
    end

    draw_number(math.clamp(math.round(shown_speed * factor), 0, 999), mx, my - 4.7 * scale)
    if show_gear and gear >= 0 and gear <= 10 and (on_road or gear == 0 and bit32.btest(flags, BOAT)) then
        draw_symbol(GEARS + gear, mx, my + 32.2 * scale, mixed(WHITE, RED, warning_level))
    end
    if fuel_gauge and fuel >= 0 and ready[FUEL_BAR] then
        draw_side(1, fuel_track, fuel_bar, step_motion(fuel_motion, fuel, elapsed, 0.3), if bit32.btest(flags, ELECTRIC) then BATTERY else FUEL_PUMP,
            if fuel <= FUEL_EMPTY then RED elseif fuel <= FUEL_LOW then YELLOW else BAR_BLUE, false, mx, my)
    end
    if nitrous_gauge and nitrous >= 0 and ready[NITROUS_BAR] then
        draw_side(-1, nitrous_track, nitrous_bar, step_motion(nitrous_motion, nitrous, elapsed, 0.16), NITROUS, BAR_BLUE,
            bit32.btest(flags, NITROUS_ON), mx, my)
    end
    draw_lamps(now, flags, mx, my)
    return true
end

vise.ui.on_hud(function()
    local started = vise.perf.now_ms()
    local drawn = draw(started / 1000)
    -- Once per session, after some driving, write what the speedo really costs to vise.log
    if not cost_logged and drawn then
        cost_ms += vise.perf.now_ms() - started
        cost_frames += 1
        if cost_frames == 1200 then
            cost_logged = true
            vise.log(string.format("[yass] average cost %.3f ms per frame", cost_ms / cost_frames))
        elseif cost_frames == 60 then
            cost_ms, cost_frames = 0, 61 -- leave the loading frames out
        end
    end
end)
