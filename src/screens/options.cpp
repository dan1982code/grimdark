#include "screens/options.h"
#include <cmath>
#include <format>
#include "core/graph_builder.h"
#include "core/message_builder.h"
#include "core/strings.h"
#include "exe_ui.h"
#include "hooks.h"
#include "screens/controls.h"
#include "screens/widget_items.h"
#include "speech.h"
#include "textcap.h"

namespace gd::screens {
using namespace gd::core;
using exe_ui::OptionsScreen;
using exe_ui::WidgetA;

static const ControlType kRowType{"text", {"value"}, [] { return std::vector<NodeAnnouncement>{}; }};
constexpr float kSliderStep = 0.05f, kSliderLargeStep = 0.2f;

// Options (measured 2026-08-22; docs/exe-ui-layout.md "Options"): seven icon tabs named by their rollover
// tags, a page whose children come in declaration order -- check boxes carry their caption, a slider or
// drop-down is preceded by the TEXT that labels it, the Keybinding page holds a table -- and Apply / Default /
// Close. Values are the widgets' own; changes go through the same field writes + listener calls a mouse does.
class OptionsMenuScreen : public Screen {
 public:
  std::string_view key() const override { return "options"; }
  bool is_active() override { return exe_ui::available() && (bool)exe_ui::options_screen() && !exe_ui::popup(); }
  std::string screen_name() const override { return std::string(strings::kOptionsScreen); }
  // Above the in-game screen (0): from the pause menu the options live over the world, not in a menu state.
  int layer() const override { return 20; }
  std::vector<ScreenAction> actions() override {
    return {{std::string(action_ids::Back), [] { OptionsScreen o = exe_ui::options_screen(); WidgetA c = close_button(o); if (c) c.activate(); }}};
  }

  void build(GraphBuilder& b) override {
    OptionsScreen o = exe_ui::options_screen();
    if (!o) return;
    b.begin_stop("tabs");
    b.start_row("tabs");
    for (size_t i = 0; i < o.tabs.size(); ++i) {
      WidgetA t = o.tabs[i];
      std::string label = hooks::localize(t.tooltip_tag().c_str());
      bool selected = t.pressed();
      auto v = std::make_shared<NodeVtable>();
      v->control_type = &kTabType;
      v->announcements = {NodeAnnouncement([label] { return label; }, false, announcement_kinds::kLabel),
                          NodeAnnouncement([selected] { return selected ? std::string(strings::kSelected) : std::string(); }, true, announcement_kinds::kSelected)};
      v->on_activate = [t, selected] { if (!selected) t.activate(); };
      b.add_item(ControlId::structural(std::format("options.tab{}", i)), v);
    }
    b.end_row();
    b.begin_stop("page");
    std::vector<WidgetA> kids = o.page.children();
    std::string pending_label;  // the TEXT that labels the next value control
    int n = 0;
    for (WidgetA c : kids) {
      if (!c.active()) continue;
      if (c.is_text()) { pending_label = textcap::speakable(c.text()); continue; }
      std::string id = std::format("options.page{}.{}", o.tab_index(), n++);
      if (c.is_button() && c.is_toggle()) b.add_item(ControlId::structural(id), checkbox_item(c));
      else if (c.is_slider()) add_slider(b, id, pending_label, c);
      else if (c.is_combo()) b.add_item(ControlId::structural(id), combo_item(pending_label, c));
      else if (c.is_list()) add_list(b, id, c);
      else continue;
      pending_label.clear();
    }
    b.begin_stop("buttons");
    b.start_row("buttons");
    int k = 0;
    for (WidgetA btn : ordered_buttons(o)) b.add_item(ControlId::structural(std::format("options.button{}", k++)), widget_button(btn));
    b.end_row();
  }

 private:
  // Tree order is Apply, Close (panel) then Default (page); present Apply, Default, Close.
  static std::vector<WidgetA> ordered_buttons(const OptionsScreen& o) {
    if (o.buttons.size() == 3) return {o.buttons[0], o.buttons[2], o.buttons[1]};
    return o.buttons;
  }
  static WidgetA close_button(const OptionsScreen& o) { return o.buttons.size() >= 2 ? o.buttons[1] : WidgetA{}; }

  static std::string percent(float v01) { return std::format("{} {}", (int)std::lround(v01 * 100), strings::kPercent); }
  static void add_slider(GraphBuilder& b, const std::string& id, std::string label, WidgetA c) {
    float value = c.slider_value();
    auto v = std::make_shared<NodeVtable>();
    v->control_type = &kSliderType;
    v->announcements = {NodeAnnouncement([label] { return label; }, false, announcement_kinds::kLabel),
                        NodeAnnouncement([value] { return percent(value); }, true, announcement_kinds::kValue)};
    v->on_adjust = [c](int sign, bool large) { c.set_slider(c.slider_value() + sign * (large ? kSliderLargeStep : kSliderStep)); };
    v->state_text = [c] { return percent(c.slider_value()); };
    b.add_item(ControlId::structural(id), v);
  }
  // The key-binding table, read-only for now: one row per action, "action, key, key".
  static void add_list(GraphBuilder& b, const std::string& id, WidgetA c) {
    std::vector<std::vector<std::string>> rows = c.list_rows();
    b.push_context(strings::kKeyBindings, strings::kList);
    for (size_t i = 0; i < rows.size(); ++i) {
      MessageBuilder m;
      for (const std::string& cell : rows[i]) { std::string s = textcap::speakable(cell); if (!s.empty()) m.list_item().fragment(s); }
      std::string text = m.empty() ? std::string(strings::kEmpty) : m.build();
      auto v = std::make_shared<NodeVtable>();
      v->control_type = &kRowType;
      v->announcements = {NodeAnnouncement([text] { return text; }, false, announcement_kinds::kValue)};
      b.add_item(ControlId::structural(std::format("{}.row{}", id, i)), v);
    }
    b.pop_context();
  }
};

std::unique_ptr<Screen> make_options() { return std::make_unique<OptionsMenuScreen>(); }
}  // namespace gd::screens
