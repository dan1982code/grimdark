#pragma once
// One row of the game's multiplayer server list as words. The game fills twelve cells; the yes/no and difficulty
// columns hold a "[texture]...Icon<Name>.tex" path or a blank, so the icon's file name is the value.
#include <string>
#include <vector>

namespace gd::core {

struct ServerRow {
  std::string name, type, players, levels, difficulty, version, ping;   // players "2 of 4"; levels "9 to 69"; ping "" while unknown
  bool locked = false, hardcore = false, auto_party = false, instanced_loot = false, pvp = false;
  bool any_level = false;   // the default 1 - 200 range
};

ServerRow parse_server_row(const std::vector<std::string>& cells);
// What focus reads after the name: what decides whether you would join. `unavailable` = the game greyed the row.
std::string server_summary(const ServerRow& r, bool unavailable);
// Everything else (Space).
std::string server_details(const ServerRow& r);

}  // namespace gd::core
