// Where PengVIn puts the minimap: its "HUD placement" setting, screen edges unless it is set to centered.
// Read from its config file; a profile's own value wins.
#pragma once
#include <windows.h>

namespace speedo {

class MapPlacement {
public:
    bool at_edge()
    {
        struct stat now;
        if (path_.empty() || stat(path_.c_str(), &now)) return true;
        if (now.st_mtim.tv_sec == read_.tv_sec && now.st_mtim.tv_nsec == read_.tv_nsec) return edge_;
        read_ = now.st_mtim;
        return edge_ = !centered();
    }

private:
    std::string path_ = folder() + "/config.toml";
    timespec read_{};
    bool edge_ = true;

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
    bool centered() const
    {
        const std::string chosen = profile(), own = "[profile." + chosen + ".display]", quoted = "[profile.\"" + chosen + "\".display]";
        std::ifstream file(path_);
        int general = -1, special = -1;
        std::string section;
        for (std::string line; std::getline(file, line);) {
            line = port::trimmed(line);
            if (!line.empty() && line[0] == '[') section = line.substr(0, line.find(']') + 1);
            const size_t is = line.find('=');
            if (is == std::string::npos || port::trimmed(line.substr(0, is)) != "hud_placement") continue;
            const int value = line.find("entered", is) != std::string::npos;
            if (section == "[display]") general = value;
            if (!chosen.empty() && (section == own || section == quoted)) special = value;
        }
        return (special >= 0 ? special : general) == 1;
    }
};

} // namespace speedo
