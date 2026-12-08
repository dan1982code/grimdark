#pragma once
// Check boxes and drop-downs of the exe's menu tree as graph items, shared by the Options and Multiplayer screens.
// Values are the widgets' own; a change goes through the same field write + listener call a mouse makes.
#include "core/message_builder.h"
#include "screens/controls.h"

namespace gd::screens {

inline core::NodeVtablePtr checkbox_item(exe_ui::WidgetA c) {
  using namespace core;
  std::string label = c.caption(), tag = c.tooltip_tag();
  bool on = c.pressed();
  auto v = std::make_shared<NodeVtable>();
  v->control_type = &kToggleType;
  v->announcements = {NodeAnnouncement([label] { return label; }, false, announcement_kinds::kLabel),
                      NodeAnnouncement([on] { return std::string(on ? strings::kOn : strings::kOff); }, true, announcement_kinds::kValue)};
  v->on_activate = [c] { c.activate(); };
  v->state_text = [c] { return std::string(c.pressed() ? strings::kOn : strings::kOff); };
  v->on_tooltip = [tag] { std::string t = textcap::speakable(hooks::localize(tag.c_str())); speech::speak(t.empty() ? std::string(strings::kNoTooltip) : t, true); };
  return v;
}

inline core::NodeVtablePtr combo_item(std::string label, exe_ui::WidgetA c) {
  using namespace core;
  std::vector<std::string> items = c.combo_items();
  int idx = c.combo_index();
  std::string value = idx >= 0 && idx < (int)items.size() ? textcap::speakable(items[(size_t)idx]) : std::string();
  auto v = std::make_shared<NodeVtable>();
  v->control_type = &kComboType;
  v->announcements = {NodeAnnouncement([label] { return label; }, false, announcement_kinds::kLabel),
                      NodeAnnouncement([value] { return value; }, true, announcement_kinds::kValue)};
  v->on_adjust = [c](int sign, bool) {
    int n = (int)c.combo_items().size(), i = c.combo_index() + sign;
    if (n == 0) return;
    if (i < 0) i = 0;
    if (i >= n) i = n - 1;
    if (i != c.combo_index()) c.set_combo(i);
  };
  v->state_text = [c] {
    std::vector<std::string> items = c.combo_items();
    int i = c.combo_index();
    MessageBuilder m;
    m.fragment(i >= 0 && i < (int)items.size() ? textcap::speakable(items[(size_t)i]) : std::string(strings::kEmpty));
    strings::push_position(m, i + 1, (int)items.size());
    return m.build();
  };
  return v;
}

}  // namespace gd::screens
