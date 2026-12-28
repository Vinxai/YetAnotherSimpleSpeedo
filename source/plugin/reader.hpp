// Everything the plugin reads from the title besides the vehicle itself (vehicle.hpp): messages and cards, button prompts,
// whether the HUD is hidden, the cinematic camera and the pause state. Offsets are for build 1.0.2.1.
#pragma once
#include "vehicle.hpp"
#include <iterator>
#include <unordered_map>
#include <vector>

namespace speedo {

struct Sample : Ride {
    bool paused = false, popups_valid = false;
    uint32_t popups = 0; // one bit per HUD message type on screen, kCard = a phone card
};

class Reader {
public:
    static constexpr uint32_t kCard = 14; // the title's own HUD message types are 0 to 13

    Reader(HANDLE process, uint64_t base) : m_(process, base), base_(base), vehicle_(m_) {}

    // Checks the title code these offsets came from. False until the title is the expected build and has started.
    bool bind()
    {
        if (!vehicle_.bind()) return false;
        // _GET_PAUSE_STATE_FLAGS asks this for its first bit
        pause_flag_ = m_.code(0x4F7B6A0, "\x80\x3d") && m_.code(0x4F7B6A6, "\x00\x0f\x95\xc0\xc3") ? m_.target(0x4F7B6A0, 2, 7) : 0;
        // The HUD's message manager
        message_global_ = m_.code(0x1390610, "\x48\x8b\x05\x99\x43\xa9\x08\xc3") && m_.code(0x1390620, "\x48\x63\xd2\x44\x39\x84\x91\x50\x02")
                              ? m_.target(0x1390610, 3, 7) : 0;
        texts_ = m_.code(0x3DFDA60, "\x89\xc8\x48\x83\xe1\xf8\x4c\x8d\x05") && m_.code(0x3DFDABA, "\x48\x8d\x4c\x24\x28\x48\x2b\x0d");
        array_class_ = m_.target(0x3DFDA66, 3, 7); // class of the script arrays
        script_heap_ = m_.target(0x3DFDABF, 3, 7); // start of the script heap
        // The cinematic camera's state object, and IS_CINEMATIC_CAM_RENDERING: bit 0 of +0x3F6
        cinematic_ = m_.code(0x4E761D0, "\x48\x8b\x05") && m_.code(0x500FE49, "\x8a\x80\xf6\x03\x00\x00\x24\x01") ? m_.target(0x4E761D0, 3, 7) : 0;
        return true;
    }

    const std::string& missing() const { return vehicle_.missing(); } // after a bind() that failed: why

    Sample sample()
    {
        Sample s;
        uint8_t pause = 0;
        static_cast<Ride&>(s) = vehicle_.read();
        s.paused = m_.get(pause_flag_, pause) && pause != 0;
        s.popups_valid = popups(s.popups);
        if (card_showing(GetTickCount64())) s.popups |= 1u << kCard, s.popups_valid = true;
        return s;
    }

    // The size the title lays its interface out for, as its icons in the world know it. 3840 x 2160 on 16:9; it can be wider, and then
    // what belongs to the right side is further right. Elements here are measured from the right side, as if it were 3840 x 2160.
    bool read_layout()
    {
        uint64_t table;
        float size[2];
        if (!m_.get(base_ + 0x74E1860, table) || table != base_ + 0x62EBA80 || !m_.get(base_ + 0x74E1860 + 0xD0, size)) return false;
        if (!(size[0] >= 640 && size[0] <= 16384 && size[1] >= 480 && size[1] <= 8640 && size[0] / size[1] > 1.2f)) return false;
        layout_width_ = size[0];
        layout_height_ = size[1];
        return true;
    }
    float layout_width() const { return layout_width_; }
    float layout_height() const { return layout_height_; }
    // How large everything is drawn: 1 = 3840 units across the 16:9 area of the screen. A larger HUD has fewer units
    float hud_scale() const { return 3840 / std::min(layout_width_, layout_height_ * 16 / 9); }

    // Whether the vehicle being driven is electric: see VehicleReader. Call sample() first.
    bool electric(bool& out) { return vehicle_.electric(out); }

    // Whether the title has hidden its HUD, as it does while the car menu or the weapon wheel is open. Both the map
    // and the HUD layer that goes with it must be off: a player can also turn the map off alone. False = not known.
    bool hud_hidden(ULONGLONG now)
    {
        if (now >= next_map_search_) {
            map_ = find_element(0x74E40B0, kMap, std::size(kMap));
            layer_ = find_element(0x74EC7E0, kLayer, std::size(kLayer));
            next_map_search_ = now + 1000;
        }
        return off(map_, kMap[5]) && off(layer_, kLayer[1]);
    }

    // Whether the full-screen HUD layer is off. With the phone out it means the player is looking at it: the layer goes
    // when the phone comes up and returns once the character holds it to the ear. Call hud_hidden() first.
    bool layer_hidden() const { return off(layer_, kLayer[1]); }

    // Height of the card stack at the bottom right: texts, a running call, "call ended". 8 when empty, 191 for a call,
    // 0 while the title hides it, -1 = not readable. Button prompts are in another part of the column. Call card_height() first.
    float stack_height() const { return shown_height(stack_, kStack); }
    // Lasts until the card has faded out completely
    bool card_stacked() const
    {
        const float height = stack_height();
        return height > 20 && height < 2160;
    }

    // The display of a race (lap, place, time) in the same column
    bool activity_shown() const { return shown_height(activity_, kActivity) > 20; }
    // Its left edge as a share of the 16:9 HUD width, 0 = not known. The display itself is as wide as the column, its rows are not.
    float activity_left() const
    {
        uint32_t count;
        uint64_t list, rows[32];
        const uint64_t body = activity_shown() ? child(activity_, kActivityBody) : 0;
        if (!body || !m_.get(body + 0x16C, count) || !count || count > 32 || !m_.get(body + 0x170, list) || !m_.copy(list, rows, count * 8ull)) return 0;
        float left = 3840;
        for (uint32_t i = 0; i < count; ++i) {
            uint8_t e[0x158];
            if (!m_.get(rows[i], e) || !e[0x154] || !e[0x155] || !(at<float>(e, 0x118) > 8)) continue;
            float x = at<float>(e, 0x120);
            // The row of your place is wider than its box; the box starts 45 units before the text
            if (at<uint32_t>(e, 0x134) == kPlaceRow)
                if (const uint64_t text = child(rows[i], kPlaceText); text && m_.get(text + 0x120, x)) x -= 45;
            x = from_right(x);
            if (x >= column_left() - 1 && x < left) left = x;
        }
        return left < 3840 ? left / 3840 : 0;
    }
    // A wide panel in the same column, such as the races to choose from
    bool panel_shown() const { return shown_height(panels_[0], kPanels[0]) > 20 || shown_height(panels_[1], kPanels[1]) > 20; }

    // Whether the title's cinematic camera is on, chosen by the player or started because nobody is playing.
    // The same bit the title's own IS_CINEMATIC_CAM_RENDERING returns. False = not known.
    bool cinematic() const
    {
        uint64_t state;
        uint8_t bits;
        return cinematic_ && m_.get(cinematic_, state) && m_.get(state + 0x3F6, bits) && (bits & 1);
    }

    // How much of the screen height the cards at the bottom right take, measured from the bottom edge.
    // 0 = not known. The title stacks them, with the button prompts and the reply strip, in one column whose
    // bottom stays at 2104 of 2160, so an empty column gives 0.026.
    // `prompts` is the left edge of the button prompts drawn over that column (the name of who you face, and the
    // choices once opened) or of a panel, as a share of the 16:9 HUD width, 0 = none on screen.
    float card_height(ULONGLONG now, float& prompts)
    {
        prompts = 0;
        if (now >= next_column_search_) { // the title may build its interface again
            column_ = find_element(0x74E40B0, kColumn, std::size(kColumn));
            stack_ = column_ ? child(column_, kStack) : 0;
            activity_ = column_ ? child(column_, kActivity) : 0;
            for (int i = 0; i < 2; ++i) panels_[i] = column_ ? child(column_, kPanels[i]) : 0;
            prompts_ = find_element(0x74F2870, kPrompts, std::size(kPrompts));
            next_column_search_ = now + 1000;
        }
        uint8_t e[0x138], p[0x158];
        if (prompts_ && m_.get(prompts_, p) && at<uint64_t>(p, 0) == base_ + 0x631AD00 && at<uint32_t>(p, 0x134) == kPrompts[5] && p[0x154] && p[0x155]) {
            const float width = at<float>(p, 0x118), left = from_right(at<float>(p, 0x120));
            if (width > 8 && left > 1920 && left < 3840) prompts = left / 3840;
        }
        if (panel_shown()) prompts = column_left() / 3840; // wider than any prompt
        if (!column_ || !m_.get(column_, e) || at<uint64_t>(e, 0) != base_ + 0x631AD00 || at<uint32_t>(e, 0x134) != kColumn[4]) {
            column_ = 0;
            return 0;
        }
        const float top = at<float>(e, 0x124);
        return top > 0 && top <= layout_height_ ? 1 - top / layout_height_ : 0; // also 0 for NaN
    }

private:
    Memory m_;
    uint64_t base_;
    VehicleReader vehicle_;
    uint64_t pause_flag_ = 0, message_global_ = 0, cinematic_ = 0;
    uint64_t array_class_ = 0, script_heap_ = 0;
    bool texts_ = false;
    float layout_width_ = 3840, layout_height_ = 2160;
    float from_right(float x) const { return 3840 - (layout_width_ - x) * hud_scale(); }
    float column_left() const { return 3840 - (3840 - kColumnLeft) * hud_scale(); }

    // The ways from two roots of the title's interface to the column of cards and to the prompts, as name hashes.
    // Element: name at +0x134, shown +0x154 and +0x155, size +0x118, place +0x120 (3840x2160 units), children: count +0x16C, list +0x170.
    static constexpr uint32_t kColumn[5] = {0x5D7D553F, 0x8A596BB3, 0x521BF930, 0x5E5AF3EA, 0xBF1F310E};
    static constexpr uint32_t kPrompts[6] = {0x8C7C61E8, 0x8A596BB3, 0x07D0E461, 0x817F94DE, 0xF26B8A3A, 0x35E68B68};
    static constexpr uint32_t kMap[6] = {0x5D7D553F, 0x8A596BB3, 0xFE95B939, 0xA9066DF6, 0x26269827, 0xAA6D871E};
    static constexpr uint32_t kLayer[2] = {0x24F61680, 0x92A2F722};
    static constexpr uint32_t kStack = 0xC600E536, kActivity = 0xC779FD23, kPanels[2] = {0x0E1AAF4F, 0x3758F040}; // in kColumn
    static constexpr uint32_t kActivityBody = 0xA2336F11, kPlaceRow = 0x59440A75, kPlaceText = 0x324826A4; // in kActivity
    static constexpr float kColumnLeft = 2912;
    uint64_t column_ = 0, stack_ = 0, activity_ = 0, panels_[2] = {}, prompts_ = 0, map_ = 0, layer_ = 0;
    ULONGLONG next_map_search_ = 0;
    ULONGLONG next_column_search_ = 0;

    uint64_t child(uint64_t element, uint32_t name) const
    {
        uint32_t count, id;
        uint64_t list, children[64];
        if (!m_.get(element + 0x16C, count) || !count || count > 64 || !m_.get(element + 0x170, list) || !m_.copy(list, children, count * 8ull)) return 0;
        for (uint32_t i = 0; i < count; ++i)
            if (m_.get(children[i] + 0x134, id) && id == name) return children[i];
        return 0;
    }

    // 0 while the title hides it, -1 = not readable
    float shown_height(uint64_t element, uint32_t name) const
    {
        uint8_t e[0x158];
        if (!element || !m_.get(element, e) || at<uint64_t>(e, 0xE0) != element || at<uint32_t>(e, 0x134) != name) return -1;
        return e[0x154] && e[0x155] ? at<float>(e, 0x11C) : 0; // in the layout's units, like the limits it is compared with
    }

    // An element holds its own address at +0xE0, so a freed one is not taken for a hidden one
    bool off(uint64_t element, uint32_t name) const
    {
        uint8_t e[0x158];
        return element && m_.get(element, e) && at<uint64_t>(e, 0xE0) == element && at<uint32_t>(e, 0x134) == name && !(e[0x154] && e[0x155]);
    }

    uint64_t find_element(uint32_t root, const uint32_t* names, size_t count) const
    {
        uint64_t element = base_ + root, table;
        if (!m_.get(element, table) || table != base_ + 0x6310BD0) return 0;
        for (size_t i = 0; i < count; ++i)
            if (!(element = child(element, names[i]))) return 0;
        return element;
    }

    // For each of 14 HUD message types the title keeps the next id to finish and the last id started.
    bool popups(uint32_t& mask) const
    {
        uint64_t manager;
        uint32_t ids[28];
        if (!m_.get(message_global_, manager) || !m_.get(manager + 0x250, ids)) return false;
        mask = 0;
        for (uint32_t kind = 0; kind < 14; ++kind)
            if (ids[14 + kind] && ids[14 + kind] >= ids[kind]) mask |= 1u << kind;
        return true;
    }

    // Phone cards: the script object that shows them (its type has the name hash kCardType) keeps the id of
    // the card on screen at +0xB4, or -1. It was seen switching on and off with a text's card.
    static constexpr uint32_t kCardType = 0x7E30DB0A;
    static constexpr uint32_t kCardSlot = 0xB4;
    uint64_t card_object_ = 0, card_type_ = 0;
    std::unordered_map<uint64_t, bool> types_; // type address -> is it kCardType
    ULONGLONG card_seen_ = 0;

    // Phone texts do not go through those messages. They are added to the saved list of texts, an array
    // of 5280 slots (message hash, state) in the script heap, so a new unread entry is a text
    // that just came in. The second byte of the state is 0x10 for unread and 0x20 for read; the
    // player's own replies are added as read.
    static constexpr uint32_t kTextSlots = 5280;
    static constexpr ULONGLONG kTextShown = 7000; // ms, only used when the card object did not react
    struct TextList {
        uint64_t address = 0; // of its header
        std::vector<uint64_t> slots;
    };
    std::vector<TextList> lists_;
    std::vector<uint8_t> chunk_;
    std::vector<uint64_t> now_slots_;
    ULONGLONG next_text_check_ = 0, next_list_search_ = 0, text_until_ = 0;

    bool card_showing(ULONGLONG now)
    {
        if (!texts_) return false;
        if (search_ || now >= next_list_search_) {
            search_step();
            if (!search_) next_list_search_ = now + 10000; // a loaded save gets new ones
        }
        uint64_t type = 0;
        uint32_t card = 0;
        if (card_object_ && (!m_.get(card_object_, type) || type != card_type_ || !m_.get(card_object_ + kCardSlot, card))) card_object_ = 0;
        const bool showing = card_object_ && card != 0 && card != UINT32_MAX;
        bool arrived = false;
        if (now >= next_text_check_) {
            next_text_check_ = now + 200;
            for (size_t i = 0; i < lists_.size();) {
                if (!read_slots(lists_[i].address, now_slots_)) {
                    lists_.erase(lists_.begin() + i);
                    continue;
                }
                arrived = new_texts(lists_[i].slots, now_slots_) || arrived;
                lists_[i++].slots.swap(now_slots_);
            }
        }
        return update_card(showing, arrived, now);
    }

    bool update_card(bool showing, bool arrived, ULONGLONG now)
    {
        if (showing) {
            card_seen_ = now;
            text_until_ = 0;
        } else if (arrived && (!card_seen_ || now - card_seen_ > 1500)) {
            text_until_ = now + kTextShown;
        }
        return showing || now < text_until_;
    }

    // Many slots changing at once is a save being loaded, not a text
    static bool new_texts(const std::vector<uint64_t>& before, const std::vector<uint64_t>& after)
    {
        const auto unread = [](uint64_t slot) { return static_cast<uint32_t>(slot) && slot >> 56 == 0 && (slot >> 40 & 0xFF) == 0x10; };
        const auto same_text = [](uint64_t a, uint64_t b) { return static_cast<uint32_t>(a) == static_cast<uint32_t>(b) && a >> 32; };
        uint32_t added = 0, changed = 0;
        for (size_t i = 0; i < before.size() && i < after.size(); ++i) {
            if (before[i] == after[i]) continue;
            ++changed;
            if (unread(after[i]) && !same_text(before[i], after[i])) ++added;
        }
        return added && changed <= 16;
    }

    bool is_text_list(const uint8_t* header) const
    {
        return at<uint64_t>(header, 0) == array_class_ && at<uint32_t>(header, 8) == kTextSlots &&
               at<uint32_t>(header, 12) == kTextSlots && at<uint32_t>(header, 16) == 8;
    }

    bool read_slots(uint64_t address, std::vector<uint64_t>& slots) const
    {
        uint8_t header[20];
        slots.resize(kTextSlots - 2);
        return m_.get(address, header) && is_text_list(header) && m_.copy(address + 0x28, slots.data(), slots.size() * 8);
    }

    bool is_card_type(uint64_t type)
    {
        const auto known = types_.find(type);
        if (known != types_.end()) return known->second;
        uint32_t hash = 0;
        return types_[type] = m_.get(type + 0x18, hash) && hash == kCardType;
    }

    // Looks through the script heap (13 MB) for the lists of texts and the card object. One megabyte per call, so
    // that the dial does not wait for it. `search_` is where to go on, 0 = done.
    uint64_t search_ = 0, search_heap_ = 0;
    void search_step()
    {
        constexpr size_t kChunk = 1 << 20, kHeader = 0xC0;
        MEMORY_BASIC_INFORMATION region;
        if (!search_) {
            if (!m_.get(script_heap_, search_heap_) || search_heap_ < 0x10000) return;
            search_ = search_heap_;
        }
        if (search_ - search_heap_ >= (64u << 20) || !VirtualQueryEx(m_.process(), reinterpret_cast<void*>(search_), &region, sizeof(region)) ||
            reinterpret_cast<uint64_t>(region.AllocationBase) > search_heap_ || region.State != MEM_COMMIT || region.Protect != PAGE_READWRITE) {
            search_ = 0;
            return;
        }
        const uint64_t address = search_, end = reinterpret_cast<uint64_t>(region.BaseAddress) + region.RegionSize;
        const size_t size = static_cast<size_t>(std::min<uint64_t>(kChunk + kHeader, end - address));
        search_ = std::min(address + kChunk, end);
        chunk_.resize(size);
        if (!m_.copy(address, chunk_.data(), size)) return;
        for (size_t i = 0; i + 24 <= size; i += 8)
            if (is_text_list(chunk_.data() + i)) add_text_list(address + i);
        if (!card_object_ && !lists_.empty()) find_card_object(address, chunk_.data(), size);
    }

    void find_card_object(uint64_t address, const uint8_t* bytes, size_t size)
    {
        // Object types lie close together; the header of a text list points at one
        uint64_t some_type = 0;
        if (!m_.get(lists_[0].address + 0x20, some_type)) return;
        for (size_t i = 0; i + kCardSlot + 4 <= size; i += 8) {
            const uint64_t type = at<uint64_t>(bytes, i);
            if (type + (1ull << 29) - some_type < (1ull << 30) && is_card_type(type)) {
                card_object_ = address + i;
                card_type_ = type;
                return;
            }
        }
    }

    void add_text_list(uint64_t address)
    {
        for (const TextList& list : lists_)
            if (list.address == address) return;
        TextList list;
        list.address = address;
        if (lists_.size() < 8 && read_slots(address, list.slots)) lists_.push_back(std::move(list));
    }
};

} // namespace speedo
