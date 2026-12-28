// What the player's vehicle is doing. It goes the way the title's own script functions go (named below, with their
// place in build 1.0.2.1): player, a flag for "in a vehicle", the vehicle, and that vehicle's records.
//
// The title keeps things in tables: one record per vehicle for its engines, one for its wheels, and so on. A record's
// address is looked up once per ride. Every record names its owner, which is checked on each read, so a record that
// was moved or given to another vehicle is noticed and looked up again.
#pragma once
#include "memory.hpp"
#include <algorithm>
#include <cmath>
#include <string>

namespace speedo {

enum class Kind { Car, Boat, Aircraft }; // Car = everything on the ground
enum class LandingGear { None, Down, Moving, Up, Broken }; // None = it has none, or it is fixed

struct Ride {
    uint32_t handle = 0;     // 0 = not in a vehicle
    float speed = 0;         // metres per second
    bool revs_valid = false;
    float revs = 0;          // share of the highest engine speed
    int32_t gear = -1;       // -1 unknown, 0 reverse, then 1, 2, 3...
    float fuel = -1;         // share of the tanks, -1 unknown
    float nitrous = -1;      // share of the bottle, -1 = the vehicle has none
    bool nitrous_active = false;
    bool wheelspin = false;  // measured at the tyres: the title has no traction control state
    float engine_damage = 0; // 0 fine .. 1 destroyed
    bool left = false, right = false; // indicators: steady while signalling, they do not blink here
    bool low_beam = false, high_beam = false;
    Kind kind = Kind::Car;
    LandingGear landing_gear = LandingGear::None;
    bool anchored = false;
    bool has_underglow = false, underglow = false;
};

// Where the title says "Engine damaged" (yellow) and "Critical engine damage" (red), asked as the title asks it: with the
// health, and below the limit. A gas station repairs to a health of exactly .7, which is fine.
inline bool engine_warns(float damage) { const float health = 1 - damage; return health < .7f; }
inline bool engine_critical(float damage) { const float health = 1 - damage; return health < .2f; }

class VehicleReader {
public:
    explicit VehicleReader(const Memory& memory) : m_(memory) {}

    bool bind()
    {
        missing_.clear();
        player_ = m_.code(0x517294B, "\x48\x8b\x0d") ? m_.target(0x517294B, 3, 7) : 0;  // PLAYER_PED_ID
        const bool seat = m_.code(0x4E589B0, "\x8b\x41\x10\xa8\x20") &&                    // GET_VEHICLE_PED_IS_USING
                          m_.code(0x4E589B7, "\xa9\x00\x08\x00\x00") &&
                          m_.code(0x4E589C1, "\x48\x8b\x81\x98\x08\x00\x00") && m_.code(0x4E589C9, "\x48\x8b\x81\xe8\x08\x00\x00");
        const bool engines = m_.code(0x506CD03, "\x8b\x81\xec\x00\x00\x00") &&             // GET_VEHICLE_ENVEFF_SCALE: really engine speed
                             m_.code(0x506CD56, "\xc5\xfa\x10\x43\x34\xc5\xfa\x10\x4b\x70") && m_.code(0x506CD69, "\x48\x81\xc3\x20\x01\x00\x00");
        const bool gears = m_.code(0x4AAEC44, "\x8b\x80\xe4\x00\x00\x00");                 // _GET_NUM_AVAILABLE_VEHICLE_GEARS
        wheels_ok_ = m_.code(0x2B89B50, "\x4c\x63\xa0\x94\x00\x00\x00") &&                 // _GET_VEHICLE_WHEEL_TRACTION
                     m_.code(0x2B89BC8, "\x48\x8b\x87\x98\x00\x00\x00") && m_.code(0x2B89BDB, "\x49\x8b\xaf\x98\x11\x00\x00\x40\xf6\xc5\x10");
        damage_ok_ = m_.code(0x4DB7BA4, "\x44\x0f\xb6\x42\x4d") && m_.code(0x2B7B4B3, "\xc5\xfa\x10\x70\x70"); // _GET_VEHICLE_ENGINE_DAMAGE_LEVEL
        lights_ok_ = m_.code(0x4EC39F0, "\x89\xd0\xc1\xe8\x06\x48\x8b\x44\xc1\x20\x48\x0f\xa3\xd0\x0f\x92\xc0\xc3") && // reads one light's bit
                     m_.code(0x4E9DC02, "\x83\xc1\x1c") && m_.code(0x6BEE1, "\x44\x8b\x0d") && m_.code(0x6BEF9, "\x48\x8b\x15");
        light_groups_ = m_.target(0x6BEE1, 3, 7);
        light_names_ = m_.target(0x6BEF9, 3, 7);
        tags_ok_ = m_.code(0x127B35E, "\x48\x05\x80\x06\x00\x00\xba\x43\x27\x03\xfa") &&   // the title's own "is it electric": tag 0xFA032743
                   m_.code(0x4DB6362, "\x83\xc1\x0d") && m_.code(0x1A2A95, "\x48\x8b\x05") &&
                   m_.code(0x1A2AA2, "\x48\x8b\x50\x10\x44\x8b\x40\x3c\x8b\x4a\x14\x48\x8b\x52\x18");
        tag_list_ = m_.target(0x1A2A95, 3, 7);
        kinds_ = m_.code(0x50BB785, "\x48\x8d\x15") ? m_.target(0x50BB785, 3, 7) : 0;
        models_ok_ = m_.code(0x213BD04, "\x83\xb8\xdc\x01\x00\x00\x01") && m_.code(0x213BE1C, "\x8b\x80\xdc\x01\x00\x00\x83\xc0\xf7\x83\xf8\x03") && // IS_THIS_MODEL_A_PLANE, _BOAT
                     m_.code(0xC51659, "\x48\x8b\x40\x20") && m_.code(0xC51662, "\x8b\x48\x5c") &&                                              // GET_ENTITY_MODEL
                     m_.code(0x4E929F6, "\x48\x8b\x05") && m_.code(0x4E92A0D, "\x0f\xaf\x0d");
        bicycles_ok_ = m_.code(0x213BEBC, "\x83\xb8\xdc\x01\x00\x00\x08\x40\x0f\x94\xc6"); // IS_THIS_MODEL_A_BICYCLE
        models_ = m_.target(0x4E929F6, 3, 7);
        model_size_ = m_.target(0x4E92A0D, 3, 7);
        anchor_ok_ = m_.code(0x4AA8BA3, "\x8a\x80\x18\x01\x00\x00") && m_.code(0x4AA8BB7, "\x8a\x80\xe8\x07\x00\x00"); // IS_BOAT_ANCHORED
        landing_ok_ = m_.code(0x4AB16B9, "\x8b\x48\x14\x8b\x50\x40") && m_.code(0x1841496, "\x83\xc2\xfb\x83\xfa\x08");  // GET_LANDING_GEAR_STATE
        need(player_, "player", 0x517294B);
        need(kinds_, "kinds", 0x50BB785);
        need(seat, "seat", 0x4E589B0);
        need(engines, "engines", 0x506CD03);
        need(gears, "gears", 0x4AAEC44);
        need(table(0x4DD7554, people_), "people", 0x4DD7554);
        need(table(0x515D924, vehicles_), "vehicles", 0x515D924);
        return missing_.empty();
    }
    // For the log: what the last bind() did not find, and whether it is unreadable or only different. Empty if it found everything
    const std::string& missing() const { return missing_; }

    Ride read()
    {
        Ride ride;
        uint64_t car = 0;
        if (!vehicle(car)) return ride;
        if (car != car_) forget(car);
        if (!car || (!handle_ && !identify())) return ride;
        ride.handle = handle_;
        ride.speed = speed();
        gearbox(ride);
        engines(ride);
        wheels(ride);
        damage(ride);
        if (!type_known_) type_known_ = find_type();
        ride.kind = kind_;
        if (bicycle_) ride.gear = -1; // after engines(), which would leave out the revs without a gear
        lights(ride);
        if (kind_ == Kind::Boat) ride.anchored = anchored();
        if (kind_ == Kind::Aircraft) ride.landing_gear = landing_gear();
        return ride;
    }

    // Whether the title tags the vehicle being driven "electric". It cannot change, so ask once per ride.
    // Returns false when it could not be read.
    bool electric(bool& out)
    {
        uint8_t head[16];
        uint32_t word;
        if (!car_ || !tags_ok_ || (electric_tag_ == UINT32_MAX && !find_electric_tag()) || !record(tags_, 0x0D, head)) return false;
        if (!m_.get(tags_ + 0x680 + electric_tag_ / 32 * 4, word)) return false;
        out = (word >> (electric_tag_ % 32)) & 1;
        return true;
    }

    // The gear to show, from the start of a gearbox record: -1 unknown, 0 reverse, then 1, 2, 3...
    // The title counts through its list of ratios. Most vehicles have reverse first in it, but motorcycles and bicycles
    // have none, so their first gear is number 0. The record says where the forward gears start.
    static int32_t shown_gear(const uint8_t (&record)[0xFC])
    {
        const uint32_t gear = at<uint32_t>(record, 0xD4), gears = at<uint32_t>(record, 0xE4), first = at<uint32_t>(record, 0xF8);
        if (gears > 16 || gear >= gears || first >= gears) return -1;
        return gear < first ? 0 : static_cast<int32_t>(gear - first + 1);
    }

    // Whether a model type is a bicycle, as in the title's IS_THIS_MODEL_A_BICYCLE. Its single gear is not shown.
    static bool is_bicycle(uint32_t type) { return type == 8; }

private:
    // A table of records for one kind of thing: rows by its number, columns by record type
    struct Table { uint64_t width = 0, rows = 0, columns = 0; };

    const Memory& m_;
    uint64_t player_ = 0, kinds_ = 0;
    Table people_, vehicles_;
    bool wheels_ok_ = false, damage_ok_ = false, lights_ok_ = false, tags_ok_ = false;
    bool models_ok_ = false, bicycles_ok_ = false, anchor_ok_ = false, landing_ok_ = false;
    uint64_t models_ = 0, model_size_ = 0;

    uint64_t person_ = 0, seat_ = 0; // the player, and the player's record that knows the vehicle
    uint64_t car_ = 0;
    uint32_t handle_ = 0;
    uint64_t body_ = 0, powertrain_ = 0, gearbox_ = 0, axles_ = 0, lamps_ = 0, damage_ = 0, tags_ = 0;
    uint64_t hull_ = 0, hull2_ = 0, undercarriage_ = 0;
    Kind kind_ = Kind::Car;
    bool bicycle_ = false, type_known_ = false, underglow_known_ = false, has_underglow_ = false;
    float throttle_ = 0;

    struct Wheel { uint64_t address; float radius; bool driven; };
    Wheel wheel_[16];
    uint32_t wheel_count_ = 0;

    uint64_t light_groups_ = 0, light_names_ = 0, tag_list_ = 0;
    uint32_t light_bits_[5] = {64, 64, 64, 64, 64}; // 64 = not known yet
    uint32_t electric_tag_ = UINT32_MAX;        // its number, UINT32_MAX = not known yet

    std::string missing_;
    void need(bool found, const char* part, uint32_t rva)
    {
        if (found) return;
        char byte;
        if (!missing_.empty()) missing_ += ", ";
        missing_ += part;
        missing_ += m_.get(m_.base() + rva, byte) ? " (different)" : " (unreadable)";
    }

    // The title's lookups all look alike: imul with the width, mov of the rows, then, 8 bytes past the column number
    // and a comparison, mov of the columns
    bool table(uint32_t rva, Table& out) const
    {
        if (!m_.code(rva, "\x0f\xaf\x0d") || !m_.code(rva + 7, "\x48\x8b\x05") || !m_.code(rva + 29, "\x48\x8b\x0d")) return false;
        out = {m_.target(rva, 3, 7), m_.target(rva + 7, 3, 7), m_.target(rva + 29, 3, 7)};
        return out.width && out.rows && out.columns;
    }

    uint64_t lookup(uint64_t rows, uint64_t columns, uint32_t width, uint32_t handle, uint32_t column) const
    {
        struct { uint64_t start, size; } records;
        uint16_t place;
        if (column >= width || !m_.get(rows + (uint64_t(handle & 0x1FFFF) * width + column) * 2, place) || place == 0xFFFF ||
            !m_.get(columns + column * 16ull, records) || !records.start)
            return 0;
        return records.start + place * records.size;
    }
    uint64_t lookup(const Table& table, uint32_t handle, uint32_t column) const
    {
        uint32_t width;
        uint64_t rows, columns;
        return m_.get(table.width, width) && m_.get(table.rows, rows) && m_.get(table.columns, columns)
                   ? lookup(rows, columns, width, handle, column) : 0;
    }
    // Records every kind of thing has. Which column they are in is written in the description of the kind.
    uint64_t common(uint32_t handle, uint32_t field) const
    {
        uint8_t kind[0x78];
        if (!m_.get(kinds_ + ((handle >> 17) & 31) * 0x238ull, kind) || kind[field] == 0xFF) return 0;
        return lookup(at<uint64_t>(kind, 0x20), at<uint64_t>(kind, 0x30), at<uint32_t>(kind, 0x14), handle, kind[field]);
    }

    static uint64_t owner(const uint8_t* record) { return at<uint64_t>(record, 8) & ~15ull; }

    // Reads the start of one of the vehicle's records, looking the record up when it is new or has moved
    template <size_t N> bool record(uint64_t& address, uint32_t column, uint8_t (&out)[N]) const
    {
        if (address && m_.get(address, out) && owner(out) == car_) return true;
        address = lookup(vehicles_, handle_, column);
        if (address && m_.get(address, out) && owner(out) == car_) return true;
        address = 0;
        return false;
    }

    void forget(uint64_t car)
    {
        car_ = car;
        handle_ = 0;
        body_ = powertrain_ = gearbox_ = axles_ = lamps_ = damage_ = tags_ = hull_ = hull2_ = undercarriage_ = 0;
        kind_ = Kind::Car;
        bicycle_ = type_known_ = underglow_known_ = has_underglow_ = false;
        wheel_count_ = 0;
        throttle_ = 0;
    }

    // Finds the vehicle the player is seated in, 0 = none or getting out. False when it could not be read.
    bool vehicle(uint64_t& car)
    {
        uint64_t person;
        if (!m_.get(player_, person)) return false;
        if (!person) return true;
        uint8_t seat[0x14];
        if (person != person_ || !seat_ || !m_.get(seat_, seat) || owner(seat) != person) {
            uint32_t handle;
            person_ = person;
            seat_ = m_.get(person + 0x9C, handle) ? lookup(people_, handle, 0x47) : 0;
            if (!seat_ || !m_.get(seat_, seat) || owner(seat) != person) {
                seat_ = 0;
                return false;
            }
        }
        const uint32_t state = at<uint32_t>(seat, 0x10);
        if (state & 0x200000) return true; // getting out: set 1.4 s before the seat is free. The dial goes now, like it comes when seated
        if (state & 0x20) return m_.get(seat_ + 0x898, car);
        if (state & 0x800) return m_.get(seat_ + 0x8E8, car); // the title asks for this one too, wherever it asks for the first
        return true;
    }

    bool identify()
    {
        uint8_t kind;
        return m_.get(car_ + 0x30, kind) && kind == 2 && m_.get(car_ + 0x9C, handle_) && handle_;
    }

    float speed()
    {
        uint8_t head[0x8C];
        if (!body_ || !m_.get(body_, head) || owner(head) != car_) {
            body_ = common(handle_, 0x66);
            if (!body_ || !m_.get(body_, head) || owner(head) != car_) {
                body_ = 0;
                return 0;
            }
        }
        const float x = at<float>(head, 0x80), y = at<float>(head, 0x84), z = at<float>(head, 0x88);
        const float speed = std::sqrt(x * x + y * y + z * z);
        return speed < 1000 ? speed : 0; // also 0 for NaN
    }

    // Engine speed, fuel and nitrous. The engines follow each other in the same record; the revs are their average.
    void engines(Ride& ride)
    {
        uint8_t p[0x12C];
        if (!record(powertrain_, 0x12, p)) return;
        throttle_ = at<float>(p, 0x128);
        const float bottle = at<float>(p, 0xA8), gas = at<float>(p, 0xA4);
        if (bottle > 0) {
            ride.nitrous = std::clamp(gas / bottle, 0.f, 1.f);
            ride.nitrous_active = p[0xAC] != 0;
        }
        const uint32_t tanks = at<uint32_t>(p, 0xC4);
        uint8_t tank[8][0x14];
        if (tanks >= 1 && tanks <= 8 && m_.copy(at<uint64_t>(p, 0xC8), tank, tanks * sizeof(tank[0]))) {
            float size = 0, level = 0;
            for (uint32_t i = 0; i < tanks; ++i) size += at<float>(tank[i], 0), level += at<float>(tank[i], 4);
            if (size > 0) ride.fuel = std::clamp(level / size, 0.f, 1.f);
        }
        if (ride.gear < 0) return; // aircraft: the one speed they run at says nothing
        const uint32_t count = at<uint32_t>(p, 0xEC);
        const uint64_t first = at<uint64_t>(p, 0xF0);
        float share = 0;
        for (uint32_t i = 0; i < count && i < 8; ++i) {
            uint8_t e[0x40]; // from +0x34, the engine's speed, to +0x70, its highest
            if (!m_.get(first + i * 0x120ull + 0x34, e)) return;
            share += at<float>(e, 0) / at<float>(e, 0x3C);
        }
        if (!count || count > 8 || !(share >= 0 && share < 2 * count)) return; // also for NaN
        ride.revs = share / count;
        ride.revs_valid = true;
    }

    void gearbox(Ride& ride)
    {
        uint8_t g[0xFC];
        if (!record(gearbox_, 0x10, g)) return;
        ride.gear = shown_gear(g);
    }

    // Wheelspin: the tread of a driven wheel on the ground moves clearly faster than the road, while accelerating.
    // In recorded drives normal acceleration stayed below 15%.
    // Tyre size and which wheels are driven do not change, so they are read once.
    void wheels(Ride& ride)
    {
        if (!wheels_ok_ || !(throttle_ > .05f)) return;
        uint8_t a[0xA0];
        if (!record(axles_, 0x32, a)) return;
        if (!wheel_count_) {
            const uint32_t count = at<uint32_t>(a, 0x94);
            uint64_t list[16];
            if (count < 1 || count > 16 || !m_.copy(at<uint64_t>(a, 0x98), list, count * 8ull)) return;
            for (uint32_t i = 0; i < count; ++i) {
                uint32_t flags;
                wheel_[i].address = list[i];
                if (!m_.get(list[i] + 0x1198, flags) || !m_.get(list[i] + 0x1290, wheel_[i].radius)) return;
                wheel_[i].driven = (flags & 0x10) != 0;
            }
            wheel_count_ = count;
        }
        for (uint32_t i = 0; i < wheel_count_ && !ride.wheelspin; ++i) {
            if (!wheel_[i].driven) continue;
            float turning, road;
            uint32_t touching;
            if (!m_.get(wheel_[i].address + 0xA0, touching) || !touching || !m_.get(wheel_[i].address + 0x14, turning) ||
                !m_.get(wheel_[i].address + 0xB94, road))
                continue;
            const float tread = std::fabs(turning * wheel_[i].radius);
            road = std::fabs(road);
            ride.wheelspin = tread - road > std::max(1.f, road * .18f) && tread < 1000;
        }
    }

    void damage(Ride& ride)
    {
        uint8_t d[0x74];
        if (!damage_ok_) return;
        if (!damage_ || !m_.get(damage_, d) || owner(d) != car_) {
            damage_ = common(handle_, 0x4D);
            if (!damage_ || !m_.get(damage_, d) || owner(d) != car_) {
                damage_ = 0;
                return;
            }
        }
        const float level = at<float>(d, 0x70);
        if (level >= 0 && level <= 1) ride.engine_damage = level;
    }

    void lights(Ride& ride)
    {
        uint8_t l[0x28];
        if (!lights_ok_ || (light_bits_[0] > 63 && !find_lights()) || !record(lamps_, 0x1C, l)) return;
        const uint64_t on = at<uint64_t>(l, 0x20);
        const auto lit = [&](int light) { return light_bits_[light] < 64 && ((on >> light_bits_[light]) & 1); };
        // The "low beam" of a boat is always on, and boats have no indicators. What the player switches there is the underglow.
        if (kind_ == Kind::Boat) {
            if (!underglow_known_) underglow_known_ = find_underglow();
            ride.has_underglow = has_underglow_;
            ride.underglow = has_underglow_ && lit(4);
            return;
        }
        ride.left = lit(0), ride.right = lit(1), ride.low_beam = lit(2), ride.high_beam = lit(3);
    }

    // Whether the vehicle has the underglow among its groups of lights. It does not change during a ride.
    bool find_underglow()
    {
        uint32_t count, name;
        uint64_t list, group;
        if (!m_.get(lamps_ + 0x6C, count) || !m_.get(lamps_ + 0x70, list) || count > 64) return false;
        for (uint32_t i = 0; i < count; ++i) {
            if (!m_.get(list + i * 0x28ull + 8, group) || !m_.get(group + 0x10, name)) return false;
            if (name == kLights[4]) has_underglow_ = true;
        }
        return true;
    }

    // The type of the vehicle's model, as the title's IS_THIS_MODEL_A_... functions read it: 1 plane, 5 helicopter, 8 bicycle, 9 to 11 boat
    bool find_type()
    {
        uint64_t entry, list, model;
        uint32_t number, size, type;
        if (!models_ok_ || !m_.get(car_ + 0x20, entry) || !m_.get(entry + 0x5C, number) || !m_.get(models_, list) || !m_.get(model_size_, size) ||
            !m_.get(list + uint64_t(number & 0x3FFFFF) * size, model) || !m_.get(model + 0x1DC, type))
            return false;
        kind_ = type == 1 || type == 5 ? Kind::Aircraft : type >= 9 && type <= 11 ? Kind::Boat : Kind::Car;
        bicycle_ = bicycles_ok_ && is_bicycle(type);
        return true;
    }

    bool anchored()
    {
        uint8_t head[16], state;
        if (!anchor_ok_) return false;
        if (record(hull_, 0x2A, head)) return m_.get(hull_ + 0x118, state) && (state & 1); // the title asks this one first
        return record(hull2_, 0x30, head) && m_.get(hull2_ + 0x7E8, state) && (state & 1);
    }

    LandingGear landing_gear()
    {
        uint8_t g[0x44];
        if (!landing_ok_ || !record(undercarriage_, 0x1A, g) || !at<uint32_t>(g, 0x14)) return LandingGear::None;
        const uint32_t state = at<uint32_t>(g, 0x40); // the title's own table: 5 to 8 moving, 9 to 12 up, 13 broken, all others down
        return state >= 5 && state <= 8 ? LandingGear::Moving : state >= 9 && state <= 12 ? LandingGear::Up : state == 13 ? LandingGear::Broken : LandingGear::Down;
    }

    // The title numbers its vehicle tags by their place in a list of name hashes
    bool find_electric_tag()
    {
        uint64_t owner, list, names;
        uint32_t count, limit, hashes[1024];
        if (!m_.get(tag_list_, owner) || !m_.get(owner + 0x10, list) || !m_.get(owner + 0x3C, limit) || !m_.get(list + 0x14, count) ||
            !m_.get(list + 0x18, names) || !count || count > 1024 || !m_.copy(names, hashes, count * 4ull))
            return false;
        for (uint32_t i = 0; i < count && i < limit; ++i)
            if (hashes[i] == 0xFA032743) {
                electric_tag_ = i;
                return true;
            }
        return false;
    }

    // Light groups by name hash: left and right indicator, headlights, high beam, underglow
    static constexpr uint32_t kLights[5] = {0xE91D4563, 0xF9C8D7FC, 0xC6A2C4F2, 0xE3A0BAC9, 0x7A890C87};

    // The title numbers its light groups when it loads: look them up by name hash once.
    bool find_lights()
    {
        uint32_t blocks;
        uint64_t table;
        uint8_t block[144];
        if (!m_.get(light_groups_, blocks) || !m_.get(light_names_, table) || blocks > 64) return false;
        for (uint32_t i = 0; i < blocks && m_.get(table + i * sizeof(block), block); ++i)
            for (uint32_t k = 0; k < 16; ++k) {
                if (block[k] & 0x80) continue; // empty
                const uint32_t name = at<uint32_t>(block, 16 + k * 8), bit = at<uint32_t>(block, 20 + k * 8);
                for (uint32_t light = 0; light < 5; ++light)
                    if (name == kLights[light] && bit < 64) light_bits_[light] = bit;
            }
        return light_bits_[0] < 64 && light_bits_[1] < 64 && light_bits_[2] < 64 && light_bits_[3] < 64;
    }
};

} // namespace speedo
