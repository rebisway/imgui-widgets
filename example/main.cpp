// imgui-widgets - Copyright (C) 2026 Thomas Gourgnier - SPDX-License-Identifier: MIT

// imgui-widgets example: a form with every widget. Script: imgui_widgets_example --script example/demo.txt

#include "imgui_app.h"
#include "imgui_widgets.h"
#include <memory>

namespace w = imgui_widgets;

class Demo : public imgui_app::Application
{
public:
	void frame() override
	{
		ImGui::SetNextWindowPos(ImVec2(20, 20), ImGuiCond_FirstUseEver);
		ImGui::SetNextWindowSize(ImVec2(520, 520), ImGuiCond_FirstUseEver);
		ImGui::Begin("imgui-widgets");
		if (w::begin_form("##form"))
		{
			w::row("Title");
			w::input("##title", _title, "title of the book");
			w::row("Width");
			w::number("##width", _width, 0.5f, 50.0, 400.0, "%.1f", "mm");
			w::row("Font size");
			w::optional_number("##size", _size, 10.5, 0.1f, 6.0, 30.0, "%.2f", "pt", "10.50 pt (body)");
			w::row("Font");
			w::optional_text("##font", _font, "Libertinus Serif", "inherited");
			w::row("Italic");
			w::optional_flag("##italic", _italic, "(inherited)", "yes", "no");
			w::row("Language");
			w::combo("##language", _languages, _language, "(none)");
			w::row("Template");
			w::combo("##template", _templates, _template, "(none)");
			w::end_form();
		}
		ImGui::Separator();
		for (int i = 0; i < (int)_rows.size(); i++)
		{
			ImGui::PushID(i);
			const w::RowAction action = w::row_actions(i, (int)_rows.size());
			ImGui::SameLine();
			ImGui::TextUnformatted(_rows[i].c_str());
			ImGui::PopID();
			if (w::apply(_rows, i, action))
				break;							// the rows moved: draw the list again next frame
		}
		ImGui::End();
	}

private:
	std::string _title;
	double _width = 135.0;
	std::optional<double> _size;
	std::optional<std::string> _font;
	std::optional<bool> _italic;
	std::vector<std::string> _languages = { "fr", "en", "de" };
	std::string _language = "fr";
	std::vector<std::string> _templates = { "chapter", "blank", "part" };
	int _template = -1;
	std::vector<std::string> _rows = { "first rule", "second rule", "third rule" };
};

int main(int argc, char** argv)
{
	imgui_app::Config config;
	config.title = "imgui-widgets example";
	std::vector<std::string> rest;
	imgui_app::parse_args(argc, argv, config, rest);
	return imgui_app::run(config, [](imgui_app::Window&) { return std::make_unique<Demo>(); });
}
