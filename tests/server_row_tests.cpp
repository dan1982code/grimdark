#include <doctest/doctest.h>
#include "core/server_row.h"
using namespace gd::core;

static std::string tex(const std::string& name) { return "[texture]UI/MainMenu/Multiplayer/" + name + ".tex"; }

TEST_CASE("a locked Veteran game with the default level range") {
  ServerRow r = parse_server_row({tex("Multiplayer_IconLocked"), "my game", "Grim Dawn", "2 / 4 ", "1 - 200", tex("Multiplayer_IconChallengeMode"), " ",
                                  tex("Multiplayer_IconParty"), tex("Multiplayer_IconLoot"), " ", "v1.3.1.2 (x64)", "---"});
  CHECK(r.name == "my game");
  CHECK(server_summary(r, false) == "password, 2 of 4 players, Veteran, Grim Dawn");
  CHECK(server_summary(r, true) == "unavailable, password, 2 of 4 players, Veteran, Grim Dawn");
  CHECK(server_details(r) == "levels 1 to 200, instanced loot, auto party on, version v1.3.1.2 (x64), ping unknown");
}

TEST_CASE("an open hardcore PvP game with a level range and a known ping") {
  ServerRow r = parse_server_row({" ", "x", "Forgotten Gods", "1 / 3 ", "9 - 69", tex("Multiplayer_IconDifficulty03"), tex("Multiplayer_IconHardcore"), " ", " ",
                                  tex("Multiplayer_IconPvP"), "v1.3.1.2 (x64)", "81"});
  CHECK(server_summary(r, false) == "1 of 3 players, Ultimate, hardcore, PvP, levels 9 to 69, Forgotten Gods");
  CHECK(server_details(r) == "levels 9 to 69, free loot, auto party off, version v1.3.1.2 (x64), ping 81");
}

TEST_CASE("the difficulty icons") {
  auto d = [](const std::string& n) { return parse_server_row({"", "", "", "", "", tex(n)}).difficulty; };
  CHECK(d("Multiplayer_IconDifficulty01") == "Normal");
  CHECK(d("Multiplayer_IconDifficulty02") == "Elite");
  CHECK(d("Multiplayer_IconUltimateChallengeMode") == "Ascendant");
  CHECK(d("Survival_IconDifficulty01") == "Aspirant");
  CHECK(d("SomethingNew") == "");
}

TEST_CASE("a short or empty row does not throw, and a player's name is never read as an icon") {
  CHECK(server_summary(parse_server_row({}), false) == "");
  CHECK(parse_server_row({"x_IconLocked.tex", "n"}).locked == false);
}
