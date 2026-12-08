#include "screens/multiplayer.h"
#include <windows.h>
#include <format>
#include "core/graph_builder.h"
#include "core/message_builder.h"
#include "core/server_row.h"
#include "core/strings.h"
#include "exe_ui.h"
#include "gameapi.h"
#include "screens/controls.h"
#include "screens/edit_field.h"
#include "screens/widget_items.h"
#include "speech.h"
#include "textcap.h"

namespace gd::screens {
using namespace gd::core;
using exe_ui::MainMenu;
using exe_ui::WidgetA;
using MP = exe_ui::MultiplayerScreen;

namespace {
const ControlType kMpRowType{"mp_row", {"label", "value", "selected", "position"}, [] { return std::vector<NodeAnnouncement>{}; }};
const ControlType kMpTextType{"text", {"value"}, [] { return std::vector<NodeAnnouncement>{}; }};

NodeVtablePtr text_item(std::string text) {
  auto v = std::make_shared<NodeVtable>();
  v->control_type = &kMpTextType;
  v->announcements = {NodeAnnouncement([text] { return text; }, true, announcement_kinds::kValue)};
  return v;
}
// A list row: Enter chooses it, "selected" follows.
NodeVtablePtr row_item(std::string label, std::string value, bool selected, std::function<void()> choose) {
  auto v = std::make_shared<NodeVtable>();
  v->control_type = &kMpRowType;
  v->announcements = {NodeAnnouncement([label] { return label; }, false, announcement_kinds::kLabel),
                      NodeAnnouncement([value] { return value; }, false, announcement_kinds::kValue),
                      NodeAnnouncement([selected] { return selected ? std::string(strings::kSelected) : std::string(); }, true, announcement_kinds::kSelected)};
  v->on_activate = std::move(choose);
  return v;
}
// One of a pair of exclusive toggles (Join / Host, Internet / LAN): pressing the pressed one would be a no-op.
NodeVtablePtr choice_item(WidgetA w, const ControlType* type) {
  std::string label = w.caption();
  bool selected = w.pressed(), enabled = w.enabled();
  auto v = std::make_shared<NodeVtable>();
  v->control_type = type;
  v->announcements = {NodeAnnouncement([label] { return label; }, false, announcement_kinds::kLabel),
                      NodeAnnouncement([selected] { return selected ? std::string(strings::kSelected) : std::string(); }, true, announcement_kinds::kSelected),
                      NodeAnnouncement([enabled] { return enabled ? std::string() : std::string(strings::kDisabled); }, true, announcement_kinds::kEnabled)};
  v->on_activate = [w, selected, enabled] {
    if (!enabled) { speech::speak(strings::kDisabled, true); return; }
    if (!selected) w.activate();
  };
  return v;
}
bool shown(WidgetA w) { return w && w.active(); }
// A friend's cell is "name\nstatus".
struct Friend { std::string name, status; };
std::vector<Friend> friends(const MP& mp) {
  std::vector<Friend> out;
  for (const std::vector<std::string>& cells : mp.widget(MP::kFriendList).list_rows()) {
    std::string c = cells.size() > 1 ? cells[1] : std::string();
    size_t nl = c.find('\n');
    out.push_back({textcap::speakable(c.substr(0, nl)), nl == std::string::npos ? std::string() : textcap::speakable(c.substr(nl + 1))});
  }
  return out;
}
}  // namespace

// Join: tabs, games, Start / Refresh / Back, characters, connection + filters, friends.
// Host: tabs, game settings, Start / difficulty / game mode / Back, characters, connection, friends.
//
// The game's server selection is a row index, it starts on the first row, and every refresh reorders the rows. So the
// choice is OURS, by server id: nothing is chosen until the player presses Enter on a game, the game's index is put
// back on that server every frame, and Start refuses when the chosen game is not in the list.
class MultiplayerMenuScreen : public Screen {
 public:
  std::string_view key() const override { return "multiplayer"; }
  bool is_active() override {
    if (!exe_ui::available()) return false;
    MP mp = exe_ui::multiplayer_screen();
    if (!mp) return false;
    // Under its own dialogs it stays on the stack, covered, so closing one returns to the same control. A dialog
    // nobody models is the unsupported screen's.
    void* sub = mp.current_sub_window();
    return !sub || exe_ui::popup() || sub == mp.widget(MP::kWinPassword).p || sub == mp.widget(MP::kWinDifficulty).p || sub == mp.widget(MP::kWinGameMode).p;
  }
  std::string screen_name() const override { return std::string(strings::kMultiplayer); }
  bool captures_raw_input() const override { return edit_.active(); }
  bool allows_typeahead() const override { return !edit_.active(); }
  bool passes_key(int code, bool, bool, bool) const override { return edit_.passes_key(code); }
  std::vector<ScreenAction> actions() override {
    return {{std::string(action_ids::Back), [] { exe_ui::multiplayer_screen().widget(MP::kBtnBack).activate(); }}};
  }
  bool switch_tab(int) override {
    MP mp = exe_ui::multiplayer_screen();
    if (!mp || edit_.active()) return false;
    WidgetA t = mp.widget(mp.hosting() ? MP::kTabJoin : MP::kTabHost);
    std::string label = t.caption();
    if (!t.activate()) return false;
    speech::speak(label, true);
    return true;
  }
  void on_push() override { edit_.stop(); }
  void on_unfocus() override { edit_.stop(); }
  void on_update() override {
    MP mp = exe_ui::multiplayer_screen();
    if (!mp) return;
    if (mp.p != instance_) { instance_ = mp.p; chosen_ = 0; chosen_name_.clear(); friend_.clear(); watch_count(); }   // a new visit: the game rebuilt the screen
    edit_.tick(edit_box(mp));
    if (chosen_) mp.select_server(chosen_);
    tick_count(mp);
  }

  void build(GraphBuilder& b) override {
    MP mp = exe_ui::multiplayer_screen();
    if (!mp) return;
    bool host = mp.hosting();
    b.begin_stop("tabs");
    b.start_row("tabs");
    b.add_item(ControlId::structural("mp.tab.join"), choice_item(mp.widget(MP::kTabJoin), &kTabType));
    b.add_item(ControlId::structural("mp.tab.host"), choice_item(mp.widget(MP::kTabHost), &kTabType));
    b.end_row();
    if (host) build_settings(b, mp); else build_games(b, mp);
    b.begin_stop("play");
    b.start_row("play");
    if (host) {
      b.add_item(ControlId::structural("mp.start.host"), widget_button(mp.widget(MP::kBtnStart)));
      b.add_item(ControlId::structural("mp.difficulty"), widget_button(mp.widget(MP::kBtnDifficulty)));
      b.add_item(ControlId::structural("mp.mode"), widget_button(mp.widget(MP::kBtnGameMode)));
    } else {
      b.add_item(ControlId::structural("mp.start.join"), join_button(mp));
      if (WidgetA r = mp.refresh_button()) {
        NodeVtablePtr v = widget_button(r, std::string(strings::kRefresh));
        v->on_activate = [this, r] { if (r.activate()) { speech::speak(strings::kRefreshing, true); watch_count(); } };
        b.add_item(ControlId::structural("mp.refresh"), v);
      }
    }
    b.add_item(ControlId::structural("mp.back"), widget_button(mp.widget(MP::kBtnBack)));
    b.end_row();
    build_characters(b, mp);
    build_connection(b, mp, host);
    build_friends(b, mp);
  }

 private:
  void build_games(GraphBuilder& b, const MP& mp) {
    b.begin_stop("games");
    std::vector<MP::Server> servers = mp.servers();
    if (servers.empty()) { b.add_item(ControlId::structural("mp.games.none"), text_item(std::string(strings::kNoGames))); return; }
    b.push_context(strings::kGames, strings::kList);
    for (const MP::Server& s : servers) {
      ServerRow r = parse_server_row(s.cells);
      std::string name = textcap::speakable(r.name);
      if (name.empty()) name = strings::kEmpty;
      NodeVtablePtr v = row_item(name, server_summary(r, s.greyed), s.id == chosen_, [this, id = s.id, name] {
        if (!exe_ui::multiplayer_screen().select_server(id)) { speech::speak(strings::kGameGone, true); return; }
        chosen_ = id;
        chosen_name_ = name;
      });
      v->on_tooltip = [details = server_details(r)] { speech::speak(details, true); };
      v->land_group = "mp.games";
      b.add_item(ControlId::structural(std::format("mp.game.{:x}", s.id)), v);
    }
    b.pop_context();
  }
  NodeVtablePtr join_button(const MP& mp) {
    WidgetA start = mp.widget(MP::kBtnStart);
    NodeVtablePtr v = widget_button(start);
    std::string what;
    { MessageBuilder m; if (chosen_) m.fragment(strings::kJoins).fragment(chosen_name_); else m.fragment(strings::kNoGameChosen); what = m.build(); }
    v->announcements.push_back(NodeAnnouncement([what] { return what; }, false, announcement_kinds::kValue));
    v->on_activate = [this] {
      MP now = exe_ui::multiplayer_screen();
      if (!now || now.hosting()) return;
      if (!chosen_) { speech::speak(strings::kChooseGameFirst, true); return; }
      if (!now.select_server(chosen_)) { speech::speak(strings::kGameGone, true); return; }
      WidgetA s = now.widget(MP::kBtnStart);
      if (!s.enabled()) { speech::speak(strings::kDisabled, true); return; }
      s.activate();   // same frame as the selection: the game reads the index inside this call
    };
    return v;
  }
  void build_settings(GraphBuilder& b, const MP& mp) {
    b.begin_stop("settings");
    b.push_context(strings::kGameSettings, {}, false);
    add_edit(b, mp, "mp.host.name", label_of(mp, MP::kTextHostName), Box::HostName);
    add_edit(b, mp, "mp.host.password", label_of(mp, MP::kTextHostPassword), Box::HostPassword, true);
    b.add_item(ControlId::structural("mp.host.players"), combo_item(label_of(mp, MP::kTextMaxPlayers), mp.widget(MP::kComboMaxPlayers)));
    add_edit(b, mp, "mp.host.levels", label_of(mp, MP::kTextLevelRange), Box::LevelRange);
    for (unsigned off : {MP::kChkAutoParty, MP::kChkInstancedLoot, MP::kChkPvp})
      if (WidgetA c = mp.widget(off); shown(c)) b.add_item(ControlId::structural(std::format("mp.host.check{:x}", off)), checkbox_item(c));
    b.pop_context();
  }
  void build_characters(GraphBuilder& b, const MP& mp) {
    std::vector<MainMenu::Character> chars = mp.characters();
    if (chars.empty()) return;
    int selected = mp.selected_character();
    b.begin_stop("characters");
    b.push_context(strings::kCharacters, strings::kList);
    for (size_t i = 0; i < chars.size(); ++i) {
      const MainMenu::Character& c = chars[i];
      MessageBuilder m;
      strings::push_character_summary(m, c.level, c.class_tag.empty() ? std::string() : gameapi::localize(c.class_tag), c.hardcore);
      ControlId id = ControlId::structural("mp.character." + c.name);
      b.add_item(id, row_item(c.name, m.build(), (int)i == selected, [i] { exe_ui::multiplayer_screen().select_character((int)i); }));
    }
    b.pop_context();
  }
  void build_connection(GraphBuilder& b, const MP& mp, bool host) {
    b.begin_stop("connection");
    b.start_row("connection");
    b.add_item(ControlId::structural("mp.internet"), choice_item(mp.widget(MP::kBtnInternet), &kRadioType));
    b.add_item(ControlId::structural("mp.lan"), choice_item(mp.widget(MP::kBtnLan), &kRadioType));
    b.end_row();
    if (host) return;
    // The Internet filter panel: an edit box and the Type drop-down, each after its TEXT, six drop-downs whose only
    // label is their first item, then the Hide check boxes. The LAN panel has none of them.
    b.push_context(strings::kFilters, {}, false);
    size_t combo = 0;
    int check = 0;
    std::string pending;
    for (WidgetA c : mp.widget(MP::kFilterPanel).children()) {
      if (c.is_text()) { pending = textcap::speakable(c.text()); continue; }
      if (c.is_edit()) add_edit(b, mp, "mp.filter.name", pending, Box::FilterName);
      else if (c.is_combo()) {
        std::string label = combo == 0 ? pending : combo <= std::size(strings::kServerFilterLabels) ? std::string(strings::kServerFilterLabels[combo - 1]) : std::string();
        if (c.active()) {
          NodeVtablePtr v = combo_item(label, c);
          v->on_tooltip = [] { speech::speak(strings::kFilterHint, true); };   // the drop-downs' listener is an empty slot (exe+0x5820)
          b.add_item(ControlId::structural(std::format("mp.filter.combo{}", combo)), v);
        }
        ++combo;
      } else if (c.is_button() && c.is_toggle()) {
        if (c.active()) b.add_item(ControlId::structural(std::format("mp.filter.check{}", check)), checkbox_item(c));
        ++check;
      }
    }
    b.pop_context();
  }
  void build_friends(GraphBuilder& b, const MP& mp) {
    b.begin_stop("friends");
    std::vector<Friend> fs = friends(mp);
    b.push_context(strings::kFriends, strings::kList);
    for (size_t i = 0; i < fs.size(); ++i) {
      // Two friends can share a display name: the index breaks the tie for identity only.
      size_t dup = 0;
      for (size_t j = 0; j < i; ++j) if (fs[j].name == fs[i].name) ++dup;
      std::string id = std::format("{}#{}", fs[i].name, dup);
      b.add_item(ControlId::structural("mp.friend." + id), row_item(fs[i].name, fs[i].status, id == friend_, [this, id] { if (select_friend(id)) friend_ = id; }));
    }
    b.pop_context();
    b.start_row("friend_buttons");
    if (WidgetA j = mp.widget(MP::kBtnJoinFriend); shown(j)) {
      NodeVtablePtr v = widget_button(j);
      v->on_activate = [this] {
        if (friend_.empty() || !select_friend(friend_)) { speech::speak(strings::kChooseFriendFirst, true); return; }
        WidgetA now = exe_ui::multiplayer_screen().widget(MP::kBtnJoinFriend);
        if (!now.enabled()) { speech::speak(strings::kDisabled, true); return; }
        now.activate();
      };
      b.add_item(ControlId::structural("mp.friend_join"), v);
    }
    if (WidgetA a = mp.widget(MP::kBtnAddFriend); shown(a)) b.add_item(ControlId::structural("mp.friend_add"), widget_button(a));
    b.end_row();
  }
  static bool select_friend(const std::string& id) {
    MP mp = exe_ui::multiplayer_screen();
    std::vector<Friend> fs = friends(mp);
    for (size_t i = 0; i < fs.size(); ++i) {
      size_t dup = 0;
      for (size_t j = 0; j < i; ++j) if (fs[j].name == fs[i].name) ++dup;
      if (std::format("{}#{}", fs[i].name, dup) == id) return mp.widget(MP::kFriendList).set_table_index((int)i);
    }
    return false;
  }

  // ---- the edit boxes: one session, and which box it is in ----
  enum class Box { None, FilterName, HostName, HostPassword, LevelRange };
  static WidgetA box_widget(const MP& mp, Box w) {
    switch (w) {
      case Box::FilterName: { std::vector<WidgetA> e = mp.widget(MP::kFilterPanel).edits(); return e.empty() ? WidgetA{} : e[0]; }
      case Box::HostName: return mp.widget(MP::kEditHostName);
      case Box::HostPassword: return mp.widget(MP::kEditHostPassword);
      case Box::LevelRange: return mp.widget(MP::kEditLevelRange);
      default: return {};
    }
  }
  WidgetA edit_box(const MP& mp) const { return box_widget(mp, editing_); }
  static std::string label_of(const MP& mp, unsigned text_off) { return textcap::speakable(mp.widget(text_off).text()); }
  void add_edit(GraphBuilder& b, const MP& mp, const char* id, std::string label, Box which, bool masked = false) {
    WidgetA w = box_widget(mp, which);
    if (!shown(w)) return;
    NodeVtablePtr v = edit_item(std::move(label), w, edit_, masked);
    v->on_activate = [this, which, inner = v->on_activate] { editing_ = which; inner(); };
    b.add_item(ControlId::structural(id), v);
  }

  // ---- "62 Games / 119 Players": spoken once the list has settled after opening the screen or a refresh ----
  static constexpr ULONGLONG kSettleMs = 1000, kGiveUpMs = 15000;
  void watch_count() { count_since_ = count_changed_ = GetTickCount64(); count_text_.clear(); }
  void tick_count(const MP& mp) {
    if (!count_since_ || mp.hosting()) return;
    ULONGLONG now = GetTickCount64();
    std::string t = textcap::speakable(mp.widget(MP::kTextCount).text());
    if (t != count_text_) { count_text_ = t; count_changed_ = now; }
    bool any = !mp.servers().empty();
    if (now - count_since_ < kGiveUpMs && !(any && now - count_changed_ >= kSettleMs)) return;
    count_since_ = 0;
    speech::speak(any ? t : std::string(strings::kNoGames), false);
  }

  EditSession edit_;
  Box editing_ = Box::None;
  void* instance_ = nullptr;      // compared only, never read through
  uint64_t chosen_ = 0;           // the server the player pressed Enter on
  std::string chosen_name_, friend_;
  ULONGLONG count_since_ = 0, count_changed_ = 0;   // 0 = not waiting for the list
  std::string count_text_;
};

// The password prompt: a layer holding one window with TEXT the request, TEXT 'Password', the EDIT, Ok and Cancel.
class MultiplayerPasswordScreen : public Screen {
 public:
  std::string_view key() const override { return "multiplayer_password"; }
  bool is_active() override { return exe_ui::available() && (bool)form(); }
  std::string screen_name() const override { return std::string(strings::kPasswordRequired); }
  int layer() const override { return 20; }
  bool exclusive() const override { return true; }
  bool captures_raw_input() const override { return edit_.active(); }
  bool allows_typeahead() const override { return false; }
  bool passes_key(int code, bool, bool, bool) const override { return edit_.passes_key(code); }
  std::vector<ScreenAction> actions() override {
    return {{std::string(action_ids::Back), [] { Form f = form(); if (f) f.buttons[1].activate(); }}};
  }
  void on_push() override { edit_.stop(); }
  void on_unfocus() override { edit_.stop(); }
  void on_update() override { edit_.tick(form().box); }
  void build(GraphBuilder& b) override {
    Form f = form();
    if (!f) return;
    b.begin_stop("form");
    b.add_item(ControlId::structural("mp.password"), edit_item(f.label, f.box, edit_, true));
    b.begin_stop("buttons");
    b.start_row("buttons");
    b.add_item(ControlId::structural("mp.password.ok"), widget_button(f.buttons[0]));
    b.add_item(ControlId::structural("mp.password.cancel"), widget_button(f.buttons[1]));
    b.end_row();
  }

 private:
  struct Form {
    WidgetA box;
    std::string label;
    std::vector<WidgetA> buttons;
    explicit operator bool() const { return box && buttons.size() == 2; }
  };
  static Form form() {
    Form f;
    MP mp = exe_ui::multiplayer_screen();
    WidgetA layer = mp.widget(MP::kWinPassword);
    if (!layer || mp.current_sub_window() != layer.p) return f;
    for (WidgetA w : layer.children()) {
      std::vector<WidgetA> edits = w.edits(), texts = w.texts();
      if (edits.empty()) continue;
      f.box = edits[0];
      f.buttons = w.buttons();
      if (!texts.empty()) f.label = textcap::speakable(texts.back().text());
      break;
    }
    return f;
  }
  EditSession edit_;
};

// The game mode dialog: toggles (Main Campaign, Custom Game, the Crucible when owned), what the pressed one shows (a
// table of custom maps, the Crucible's map drop-down), Accept and Cancel. Inactive children belong to other modes.
class MultiplayerModeScreen : public Screen {
 public:
  std::string_view key() const override { return "multiplayer_mode"; }
  bool is_active() override { return exe_ui::available() && (bool)window() && !exe_ui::popup(); }
  std::string screen_name() const override { return std::string(strings::kGameMode); }
  int layer() const override { return 20; }
  bool exclusive() const override { return true; }
  std::vector<ScreenAction> actions() override {
    return {{std::string(action_ids::Back), [] { std::vector<WidgetA> b = plain_buttons(window()); if (b.size() == 2) b[1].activate(); }}};
  }
  void build(GraphBuilder& b) override {
    WidgetA w = window();
    if (!w) return;
    b.begin_stop("modes");
    int toggles = 0, tables = 0;
    for (WidgetA c : w.buttons()) if (c.is_toggle() && c.active()) b.add_item(ControlId::structural(std::format("mp.mode.{}", toggles++)), choice_item(c, &kRadioType));
    b.begin_stop("maps");
    std::string pending;
    for (WidgetA c : w.children()) {
      if (!c.active()) continue;
      if (c.is_text()) pending = textcap::speakable(c.text());
      else if (c.is_combo()) b.add_item(ControlId::structural("mp.mode.map"), combo_item(pending, c));
      else if (c.is_table()) {
        std::vector<std::vector<std::string>> rows = c.list_rows();
        int selected = c.table_index(), t = tables++;
        for (size_t i = 0; i < rows.size(); ++i) {
          MessageBuilder m;
          for (const std::string& cell : rows[i]) if (std::string s = textcap::speakable(cell); !s.empty()) m.list_item().fragment(s);
          std::string text = m.empty() ? std::string(strings::kEmpty) : m.build();
          b.add_item(ControlId::structural(std::format("mp.mode.table{}.{}", t, i)), row_item(text, {}, (int)i == selected, [c, i] { c.set_table_index((int)i); }));
        }
      }
    }
    b.begin_stop("buttons");
    b.start_row("buttons");
    for (WidgetA c : plain_buttons(w)) b.add_item(ControlId::structural("mp.mode.button." + c.caption()), widget_button(c));
    b.end_row();
  }

 private:
  static WidgetA window() {
    MP mp = exe_ui::multiplayer_screen();
    WidgetA w = mp.widget(MP::kWinGameMode);
    return w && mp.current_sub_window() == w.p ? w : WidgetA{};
  }
  static std::vector<WidgetA> plain_buttons(WidgetA w) {   // Accept, Cancel
    std::vector<WidgetA> out;
    for (WidgetA c : w.buttons()) if (!c.is_toggle() && c.active()) out.push_back(c);
    return out;
  }
};

std::unique_ptr<Screen> make_multiplayer() { return std::make_unique<MultiplayerMenuScreen>(); }
std::unique_ptr<Screen> make_multiplayer_password() { return std::make_unique<MultiplayerPasswordScreen>(); }
std::unique_ptr<Screen> make_multiplayer_mode() { return std::make_unique<MultiplayerModeScreen>(); }
}  // namespace gd::screens
