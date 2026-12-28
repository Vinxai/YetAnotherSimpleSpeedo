// Where PengVIn puts the minimap: its "HUD placement" setting, screen edges unless it is set to centered.
// Read from its config file; a profile's own value wins. If it cannot be read or understood, note() says so for the log.
#pragma once
#include <windows.h>

namespace speedo {

class MapPlacement {
public:
    bool at_edge()
    {
        struct stat now;
        if (stat(path_.c_str(), &now)) {
            read_ = {};
            assume("PengVIn's config.toml cannot be found");
        } else if (now.st_mtim.tv_sec != read_.tv_sec || now.st_mtim.tv_nsec != read_.tv_nsec) {
            read_ = now.st_mtim;
            look();
        }
        return edge_;
    }
    const std::string& note() const { return note_; } // where at_edge() got its answer from
    bool assumed() const { return assumed_; }         // it is only a guess, because something was not as expected

private:
    std::string path_ = folder() + "/config.toml";
    timespec read_{};
    bool edge_ = true, assumed_ = false;
    std::string note_;

    void assume(const std::string& why) // PengVIn's own default, or what it was before
    {
        assumed_ = true;
        note_ = std::string(edge_ ? "screen edges" : "centered") + ", only assumed: " + why;
    }

    static std::string folder()
    {
        const char *config = getenv("XDG_CONFIG_HOME"), *home = getenv("HOME");
        return (config && *config ? std::string(config) : std::string(home ? home : "") + "/.config") + "/PengVIn";
    }
    static std::string profile() // the one chosen in PengVIn, empty for none
    {
        std::ifstream file(folder() + "/gui.json");
        for (std::string line; std::getline(file, line);) {
            const size_t key = line.find("\"profile\""), colon = key == std::string::npos ? key : line.find(':', key + 9);
            if (colon == std::string::npos) continue;
            const size_t from = line.find('"', colon), to = from == std::string::npos ? from : line.find('"', from + 1);
            return to == std::string::npos ? std::string() : line.substr(from + 1, to - from - 1);
        }
        return {};
    }
    void look()
    {
        const std::string chosen = profile(), own = "[profile." + chosen + ".display]", quoted = "[profile.\"" + chosen + "\".display]";
        std::ifstream file(path_);
        if (!file) return assume("PengVIn's config.toml cannot be read");
        std::string general, special, section;
        for (std::string line; std::getline(file, line);) {
            line = port::trimmed(line);
            if (!line.empty() && line[0] == '[') section = line.substr(0, line.find(']') + 1);
            const size_t is = line.find('=');
            if (is == std::string::npos || port::trimmed(line.substr(0, is)) != "hud_placement") continue;
            const std::string value = port::trimmed(line.substr(is + 1));
            if (section == "[display]") general = value;
            if (!chosen.empty() && (section == own || section == quoted)) special = value;
        }
        const std::string& value = special.empty() ? general : special;
        const bool centered = value.find("entered") != std::string::npos;
        edge_ = !centered;
        if (!value.empty() && !centered && value.find("dges") == std::string::npos)
            return assume("PengVIn's config.toml has the unknown value " + value.substr(0, 40));
        assumed_ = false;
        note_ = std::string(edge_ ? "screen edges" : "centered") +
                (value.empty() ? " (not set in PengVIn's config.toml)" : special.empty() ? " (PengVIn's general setting)" : " (the profile's setting)") +
                (chosen.empty() ? ", no chosen profile found" : "");
    }
};

} // namespace speedo
