#pragma once
#include <memory>
#include "core/screen.h"

namespace gd::screens {
// The main menu's Multiplayer screen (app state 6): Join (server list, filters, friends) and Host (game settings),
// plus its two own dialogs. Its messages are the message_box screen's, its difficulty dialog difficulty_select's.
std::unique_ptr<gd::core::Screen> make_multiplayer();
std::unique_ptr<gd::core::Screen> make_multiplayer_password();   // "A password is required to join this game."
std::unique_ptr<gd::core::Screen> make_multiplayer_mode();       // the Host tab's game mode / map dialog
}  // namespace gd::screens
