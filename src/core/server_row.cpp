#include "core/server_row.h"
#include <string_view>
#include "core/message_builder.h"

namespace gd::core {
namespace {
enum Column { kLock, kName, kType, kPlayers, kLevels, kDifficulty, kHardcore, kAutoParty, kLoot, kPvp, kVersion, kPing };

std::string trim(std::string_view s) {
  size_t a = s.find_first_not_of(" \t\r\n");
  if (a == std::string_view::npos) return {};
  return std::string(s.substr(a, s.find_last_not_of(" \t\r\n") - a + 1));
}
bool icon(std::string_view cell, std::string_view name) { return cell.starts_with("[texture]") && cell.ends_with(name); }
// "2 / 4 " with " / " -> "2 of 4"; anything unexpected passes through.
std::string pair(std::string_view cell, char sep, std::string_view word) {
  size_t i = cell.find(sep);
  if (i == std::string_view::npos) return trim(cell);
  return trim(cell.substr(0, i)) + " " + std::string(word) + " " + trim(cell.substr(i + 1));
}
// exe+0xe9cf0: the challenge icons win over the difficulty number; the Crucible has its own three names.
std::string difficulty(std::string_view cell) {
  if (icon(cell, "_IconUltimateChallengeMode.tex")) return "Ascendant";
  if (icon(cell, "_IconChallengeMode.tex")) return "Veteran";
  if (icon(cell, "Survival_IconDifficulty01.tex")) return "Aspirant";
  if (icon(cell, "Survival_IconDifficulty02.tex")) return "Challenger";
  if (icon(cell, "Survival_IconDifficulty03.tex")) return "Gladiator";
  if (icon(cell, "_IconDifficulty01.tex")) return "Normal";
  if (icon(cell, "_IconDifficulty02.tex")) return "Elite";
  if (icon(cell, "_IconDifficulty03.tex")) return "Ultimate";
  return {};
}
}  // namespace

ServerRow parse_server_row(const std::vector<std::string>& cells) {
  auto at = [&](Column c) -> std::string_view { return (size_t)c < cells.size() ? std::string_view(cells[(size_t)c]) : std::string_view(); };
  ServerRow r;
  r.locked = icon(at(kLock), "_IconLocked.tex");
  r.name = trim(at(kName));
  r.type = trim(at(kType));
  r.players = pair(at(kPlayers), '/', "of");
  r.levels = pair(at(kLevels), '-', "to");
  r.any_level = r.levels == "1 to 200";
  r.difficulty = difficulty(at(kDifficulty));
  r.hardcore = icon(at(kHardcore), "_IconHardcore.tex");
  r.auto_party = icon(at(kAutoParty), "_IconParty.tex");
  r.instanced_loot = icon(at(kLoot), "_IconLoot.tex");
  r.pvp = icon(at(kPvp), "_IconPvP.tex");
  r.version = trim(at(kVersion));
  r.ping = trim(at(kPing));
  if (r.ping.find_first_not_of('-') == std::string::npos) r.ping.clear();
  return r;
}

std::string server_summary(const ServerRow& r, bool unavailable) {
  MessageBuilder m;
  if (unavailable) m.list_item().fragment("unavailable");
  if (r.locked) m.list_item().fragment("password");
  if (!r.players.empty()) m.list_item().fragment(r.players).fragment("players");
  if (!r.difficulty.empty()) m.list_item().fragment(r.difficulty);
  if (r.hardcore) m.list_item().fragment("hardcore");
  if (r.pvp) m.list_item().fragment("PvP");
  if (!r.any_level && !r.levels.empty()) m.list_item().fragment("levels").fragment(r.levels);
  if (!r.type.empty()) m.list_item().fragment(r.type);
  return m.build();
}

std::string server_details(const ServerRow& r) {
  MessageBuilder m;
  if (!r.levels.empty()) m.list_item().fragment("levels").fragment(r.levels);
  m.list_item().fragment(r.instanced_loot ? "instanced loot" : "free loot");
  m.list_item().fragment("auto party").fragment(r.auto_party ? "on" : "off");
  if (!r.version.empty()) m.list_item().fragment("version").fragment(r.version);
  m.list_item().fragment("ping").fragment(r.ping.empty() ? "unknown" : r.ping);
  return m.build();
}

}  // namespace gd::core
