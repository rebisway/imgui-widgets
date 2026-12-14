# API

Header: `include/imgui_widgets.h`, namespace `imgui_widgets`. Every widget returns true when the user changed the value this frame.

## Form
- `bool begin_form(const char* id, float label_width = 190)`: starts a two-column ImGui table. If it returns false, skip the rows and do not call `end_form`.
- `void end_form()`
- `void row(const char* label)`: starts a row, draws the label (empty = blank), and makes the next item fill the field column.

## Values
- `bool input(id, std::string& text, const char* hint = "")`: text of any length.
- `bool number(id, double& value, float speed, double lo, double hi, const char* format = "%.1f", const char* unit = nullptr)`: drag or type; `unit` is appended to the displayed value.

## Inherited or defined
A check box says whether the property is set; unchecking resets it to `std::nullopt`. `fallback` is the value given when the box is checked. `inherited` (optional) is shown greyed while the property is unset.
- `bool optional_number(id, std::optional<double>&, double fallback, float speed, double lo, double hi, const char* format = "%.2f", const char* unit = nullptr, const char* inherited = nullptr)`
- `bool optional_text(id, std::optional<std::string>&, const char* fallback, const char* inherited = nullptr)`
- `bool optional_flag(id, std::optional<bool>&, const char* inherit, const char* yes, const char* no)`: three states in a combo; the three arguments are the labels.

## Choice
- `bool combo(id, int count, const std::function<const char*(int)>& name_of, int& index, const char* none_label = nullptr)`: `index` is -1 for no choice; `none_label` adds that entry.
- `bool combo(id, const std::vector<std::string>& items, int& index, const char* none_label = nullptr)`
- `bool combo(id, const std::vector<std::string>& items, std::string& value, const char* none_label = nullptr)`: edits the string itself; a value outside the list is shown as is; the none entry sets it to empty.

## Lists whose rows move
- `enum class RowAction { None, Up, Down, Remove }`
- `RowAction row_actions(int index, int count)`: three small buttons (`^`, `v`, `x`); Up is disabled on the first row, Down on the last. Call it between `PushID(index)` and `PopID()`.
- `template<class T> bool apply(std::vector<T>& list, int index, RowAction action)`: moves or removes the row; true if the vector changed. After a change the indexes shifted: leave the loop and draw again next frame.
