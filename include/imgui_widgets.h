// imgui-widgets - Copyright (C) 2026 Thomas Gourgnier - SPDX-License-Identifier: MIT

// imgui-widgets - input widgets for forms built with Dear ImGui: label/field rows, strings of any length, numbers with a unit,
// properties that may be left to an inherited value, lists whose rows can be moved or removed.
// Every widget takes an ImGui id, returns true when the user changed the value, and never allocates state of its own.

#pragma once
#ifndef _IMGUI_WIDGETS_H
#define _IMGUI_WIDGETS_H

#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>
#include <imgui.h>

namespace imgui_widgets
{
	// ---- Form: two columns, the label on the left and the field on the right ----

	// Starts a form (an ImGui table). Returns false when the table is not visible: then skip the rows and do not call end_form().
	bool begin_form(const char* id, float label_width = 190.0f);
	void end_form();
	// Starts a row: draws the label, then makes the next item fill the field column. An empty label leaves the left cell blank.
	void row(const char* label);

	// ---- Values ----

	// Text input on a std::string of any length
	bool input(const char* id, std::string& text, const char* hint = "");

	// Number field: drag, or click and type. `format` is a printf format of a double, `unit` is appended to it ("mm", "pt"), may be null.
	bool number(const char* id, double& value, float speed, double lo, double hi, const char* format = "%.1f", const char* unit = nullptr);

	// ---- Inherited or defined: a box says if the property is set, then the field. Unchecking resets to std::nullopt. ----
	// `fallback` is the value given when the box is checked. `inherited` (may be null) is shown greyed while the property is not set,
	// typically the value it inherits ("10.5 pt").

	bool optional_number(const char* id, std::optional<double>& value, double fallback, float speed, double lo, double hi,
		const char* format = "%.2f", const char* unit = nullptr, const char* inherited = nullptr);
	bool optional_text(const char* id, std::optional<std::string>& value, const char* fallback, const char* inherited = nullptr);
	// A yes/no property with three states, chosen from a list: `inherit`, `yes`, `no` are the labels of the entries.
	bool optional_flag(const char* id, std::optional<bool>& value, const char* inherit, const char* yes, const char* no);

	// ---- Choice ----

	// Combo box over `count` entries named by name_of(i). `index` is -1 for no choice; the entry "none_label" is offered for it
	// when none_label is not null.
	bool combo(const char* id, int count, const std::function<const char*(int)>& name_of, int& index, const char* none_label = nullptr);
	// Same on a list of strings
	bool combo(const char* id, const std::vector<std::string>& items, int& index, const char* none_label = nullptr);
	// Combo on a list of strings that edits the selected string itself (the value may be absent from the list: it is shown as is)
	bool combo(const char* id, const std::vector<std::string>& items, std::string& value, const char* none_label = nullptr);

	// ---- Lists whose rows move ----

	enum class RowAction { None, Up, Down, Remove };

	// Three small buttons for the row `index` of `count` (move up, move down, remove). Up is disabled on the first row, Down on the last.
	// Call it inside the row, after ImGui::PushID(index).
	RowAction row_actions(int index, int count);

	// Applies the action to the vector. Returns true if the vector changed. After Remove the row indexes shift: stop the loop
	// (ImGui::PopID first) and let the next frame draw the list again.
	template <class T>
	bool apply(std::vector<T>& list, int index, RowAction action)
	{
		if (action == RowAction::Up && index > 0)
			std::swap(list[index], list[index - 1]);
		else if (action == RowAction::Down && index + 1 < (int)list.size())
			std::swap(list[index], list[index + 1]);
		else if (action == RowAction::Remove && index < (int)list.size())
			list.erase(list.begin() + index);
		else
			return false;
		return true;
	}
}

#endif
