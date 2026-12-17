# imgui-widgets

Widgets for [Dear ImGui](https://github.com/ocornut/imgui), in three static libraries:

- **imgui_widgets**: input widgets for forms: label/field rows, strings of any length, numbers with a unit, properties that may be left to an inherited value, lists whose rows can be moved or removed.
- **imgui_md** ([imgui-md](imgui-md/README.md)): Markdown renderer built on md4c: headings, lists, tables, code, images floating left or right, diagrams, and a zoomable canvas whose lines wrap at the same words at any scale.
- **imgui_prose** ([imgui-prose](imgui-prose/README.md)): editor for prose: word wrapping, coloured spans (spelling, grammar, syntax), invisible characters shown, East Asian line breaking, margin marks, scroll synchronisation of two editors facing paragraph by paragraph.

Français : [README.fr.md](README.fr.md) · API: [docs/api.md](docs/api.md)

- Windows, Linux, macOS (plain C++17 over ImGui, no platform code).
- Immediate mode: each widget takes an id, returns true when the user changed the value, keeps no state.
- Companion of [imgui-app](https://github.com/rebisway/imgui-app), usable with any ImGui setup.

| Forms (`imgui_widgets`) | Markdown (`imgui_md`) |
| --- | --- |
| ![Forms](docs/images/forms.png) | ![imgui-md](docs/images/imgui-md.png) |

![imgui-prose: two editors scrolled together, misspelled words underlined, the edited paragraph highlighted](docs/images/imgui-prose.png)

*imgui-prose: two editors scrolled together, misspelled words underlined, the paragraph edited on the right highlighted in both.*

## Build

```cmake
add_subdirectory(third/imgui-widgets imgui-widgets)   # after imgui-app, or set IMGUI_WIDGETS_IMGUI_DIR to the ImGui folder
target_link_libraries(app PRIVATE imgui_widgets imgui_md imgui_prose)
```

The example and the demos use [imgui-app](https://github.com/rebisway/imgui-app), taken from `../imgui-app` (`IMGUI_WIDGETS_APP_DIR`):
`cmake -S . -B build -DIMGUI_WIDGETS_EXAMPLE=ON`, then `imgui_widgets_example --script example/demo.txt`, `imgui_md_demo imgui-md/demo/sample.md` or
`imgui_prose_demo imgui-prose/demo/sample.txt`. The demos use the DejaVu fonts of `fonts/`.

## Use

```cpp
#include "imgui_widgets.h"
namespace w = imgui_widgets;

if (w::begin_form("##style"))
{
    w::row("Name");        w::input("##name", style.name);
    w::row("Size");        w::optional_number("##size", style.size, 10.5, 0.1f, 6, 30, "%.2f", "pt", "10.50 pt (inherited)");
    w::row("Based on");    w::combo("##base", names, style.based_on, "(none)");
    w::end_form();
}
for (int i = 0; i < (int)rules.size(); i++)
{
    ImGui::PushID(i);
    const w::RowAction action = w::row_actions(i, (int)rules.size());
    ImGui::PopID();
    if (w::apply(rules, i, action))
        break;                                           // the rows moved: draw again next frame
}
```

## Limits

- Widgets keep ImGui's look; restyling is done through the ImGui style.
- Texts of the interface (labels, hints) are given by the caller; the library has none.

## License

MIT (see [LICENSE](LICENSE)). md4c is MIT (`imgui-md/third/md4c`), the DejaVu fonts have their own free license (`fonts/LICENSE-DejaVu.txt`).
