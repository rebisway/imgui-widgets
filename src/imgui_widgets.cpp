// imgui-widgets - Copyright (C) 2026 Thomas Gourgnier - SPDX-License-Identifier: MIT

#include "imgui_widgets.h"
#include <cfloat>
#include <cstdio>

namespace imgui_widgets
{
	// The label column has a fixed width, the field column takes the rest; the borders keep the rows readable in long forms
	bool begin_form(const char* id, float label_width)
	{
		if (!ImGui::BeginTable(id, 2, ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_PadOuterX))
			return false;
		ImGui::TableSetupColumn("label", ImGuiTableColumnFlags_WidthFixed, label_width);
		ImGui::TableSetupColumn("field", ImGuiTableColumnFlags_WidthStretch);
		return true;
	}

	void end_form()
	{
		ImGui::EndTable();
	}

	void row(const char* label)
	{
		ImGui::TableNextRow();
		ImGui::TableSetColumnIndex(0);
		ImGui::AlignTextToFramePadding();			// the label sits on the baseline of the field, which is taller
		ImGui::TextUnformatted(label);
		ImGui::TableSetColumnIndex(1);
		ImGui::SetNextItemWidth(-FLT_MIN);			// the field fills the column
	}

	// ImGui edits a char buffer: the callback grows the std::string when the text outgrows it (same approach as misc/cpp/imgui_stdlib)
	static int resize_callback(ImGuiInputTextCallbackData* data)
	{
		if (data->EventFlag == ImGuiInputTextFlags_CallbackResize)
		{
			std::string* text = static_cast<std::string*>(data->UserData);
			text->resize((size_t)data->BufTextLen);
			data->Buf = text->data();
		}
		return 0;
	}

	bool input(const char* id, std::string& text, const char* hint)
	{
		return ImGui::InputTextWithHint(id, hint, text.data(), text.capacity() + 1, ImGuiInputTextFlags_CallbackResize, resize_callback, &text);
	}

	bool number(const char* id, double& value, float speed, double lo, double hi, const char* format, const char* unit)
	{
		// The unit is part of the display format ("%.1f mm"), which DragScalar applies to the double
		char shown[64];
		std::snprintf(shown, sizeof(shown), "%s%s%s", format, unit ? " " : "", unit ? unit : "");
		return ImGui::DragScalar(id, ImGuiDataType_Double, &value, speed, &lo, &hi, shown);
	}

	// Shared by the optional_* widgets: the box. Returns true when it changed; `set` holds the new state.
	static bool defined_box(bool& set)
	{
		return ImGui::Checkbox("##set", &set);
	}

	// What is shown when the property is not set: the inherited value, greyed, so the user sees what the box would override
	static void show_inherited(const char* inherited)
	{
		if (inherited)
			ImGui::TextDisabled("%s", inherited);
	}

	bool optional_number(const char* id, std::optional<double>& value, double fallback, float speed, double lo, double hi,
		const char* format, const char* unit, const char* inherited)
	{
		bool changed = false;
		bool set = value.has_value();
		ImGui::PushID(id);
		if (defined_box(set))
		{
			value = set ? std::optional<double>(fallback) : std::nullopt;
			changed = true;
		}
		ImGui::SameLine();
		if (value)
		{
			ImGui::SetNextItemWidth(-FLT_MIN);
			changed |= number("##v", *value, speed, lo, hi, format, unit);
		}
		else
			show_inherited(inherited);
		ImGui::PopID();
		return changed;
	}

	bool optional_text(const char* id, std::optional<std::string>& value, const char* fallback, const char* inherited)
	{
		bool changed = false;
		bool set = value.has_value();
		ImGui::PushID(id);
		if (defined_box(set))
		{
			value = set ? std::optional<std::string>(fallback) : std::nullopt;
			changed = true;
		}
		ImGui::SameLine();
		if (value)
		{
			ImGui::SetNextItemWidth(-FLT_MIN);
			changed |= input("##v", *value);
		}
		else
			show_inherited(inherited);
		ImGui::PopID();
		return changed;
	}

	// Three states do not fit a checkbox: a combo lists "inherit", "yes", "no"
	bool optional_flag(const char* id, std::optional<bool>& value, const char* inherit, const char* yes, const char* no)
	{
		const char* const names[] = { inherit, yes, no };
		const int state = value ? (*value ? 1 : 2) : 0;
		bool changed = false;
		ImGui::PushID(id);
		ImGui::SetNextItemWidth(-FLT_MIN);
		if (ImGui::BeginCombo("##flag", names[state]))
		{
			for (int k = 0; k < 3; k++)
				if (ImGui::Selectable(names[k], k == state))
				{
					value = k == 0 ? std::optional<bool>() : std::optional<bool>(k == 1);
					changed = true;
				}
			ImGui::EndCombo();
		}
		ImGui::PopID();
		return changed;
	}

	bool combo(const char* id, int count, const std::function<const char*(int)>& name_of, int& index, const char* none_label)
	{
		bool changed = false;
		const char* shown = index >= 0 && index < count ? name_of(index) : (none_label ? none_label : "");
		if (ImGui::BeginCombo(id, shown))
		{
			if (none_label && ImGui::Selectable(none_label, index < 0))
			{
				index = -1;
				changed = true;
			}
			for (int k = 0; k < count; k++)
			{
				ImGui::PushID(k);					// two entries may share a name
				if (ImGui::Selectable(name_of(k), k == index))
				{
					index = k;
					changed = true;
				}
				ImGui::PopID();
			}
			ImGui::EndCombo();
		}
		return changed;
	}

	bool combo(const char* id, const std::vector<std::string>& items, int& index, const char* none_label)
	{
		return combo(id, (int)items.size(), [&items](int k) { return items[k].c_str(); }, index, none_label);
	}

	bool combo(const char* id, const std::vector<std::string>& items, std::string& value, const char* none_label)
	{
		int index = -1;
		for (size_t k = 0; k < items.size(); k++)
			if (items[k] == value)
				index = (int)k;
		// A value outside the list is shown as is until the user picks an entry
		bool changed = false;
		const char* shown = index >= 0 ? items[index].c_str() : value.empty() && none_label ? none_label : value.c_str();
		if (ImGui::BeginCombo(id, shown))
		{
			if (none_label && ImGui::Selectable(none_label, value.empty()))
			{
				value.clear();
				changed = true;
			}
			for (size_t k = 0; k < items.size(); k++)
			{
				ImGui::PushID((int)k);
				if (ImGui::Selectable(items[k].c_str(), (int)k == index))
				{
					value = items[k];
					changed = true;
				}
				ImGui::PopID();
			}
			ImGui::EndCombo();
		}
		return changed;
	}

	RowAction row_actions(int index, int count)
	{
		RowAction action = RowAction::None;
		ImGui::BeginDisabled(index <= 0);
		if (ImGui::SmallButton("^"))
			action = RowAction::Up;
		ImGui::EndDisabled();
		ImGui::SameLine();
		ImGui::BeginDisabled(index + 1 >= count);
		if (ImGui::SmallButton("v"))
			action = RowAction::Down;
		ImGui::EndDisabled();
		ImGui::SameLine();
		if (ImGui::SmallButton("x"))
			action = RowAction::Remove;
		return action;
	}
}
