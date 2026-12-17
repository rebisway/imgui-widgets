# imgui-prose

Multiline text editor for prose, for Dear ImGui. MIT ([LICENSE](LICENSE)). Depends only on Dear ImGui.

## Status

Working: word wrap (optional, horizontal scroll otherwise), line numbers, paragraph numbers (a paragraph is a non-empty line),
current paragraph highlight (background and/or text color), UTF-8, caret, selection (keys, mouse drag, double click = word,
triple click = paragraph), clipboard, undo / redo with grouping, read-only mode, markers of the no-break spaces (U+00A0, U+202F) and, with `ShowInvisible`, of every invisible typographic character (thin, wide and zero-width spaces, soft hyphen, direction marks), one colour per kind,
decorations given by the host (`ImGuiProseSpan`: backgrounds, wavy underlines, underlines, text colors),
`TypedCallback` after typed characters (typography), marks in the margin (`SetGutterMarks`, `GetGutterClick`), `GetPositionFromScreen` (context menu, tooltips), scroll synchronisation between two editors by paragraph, and facing paragraphs: `SetParagraphSpacers` and `GetParagraphGeometry` let the host add empty space above paragraphs so that matching paragraphs of two editors start at the same height.
A 600 KB text (6000 lines) loads and scrolls without trouble.

East Asian text: line breaking with the *kinsoku* rules (some signs never start or end a line) and the position of the caret given to the input method of the system (`ImGuiPlatformImeData`); the host chooses a font which has the glyphs. The measuring, breaking and drawing of a row go through a replaceable `ImGuiProseShaper` (`ImGuiProse::GetDefaultShaper` is the built-in one).

Not done yet: composition (preedit) text drawn inside the editor, bidirectional text (a host can bring it through its own `ImGuiProseShaper`), rectangular selection, find / replace (the host does it with
`Replace` and `SetSpans`), drag and drop of text, spans following the edits (the host sets them again when `GetVersion` changes).

## Use

```cpp
ImGuiProseEditor* editor = ImGuiProse::CreateEditor();
ImGuiProse::SetText(editor, text);
ImGuiProseConfig config;                    // colors, wrap, numbers, highlight, callbacks
bool changed = ImGuiProse::Render(editor, "##text", config, ImVec2(0, 0));   // every frame
```

Scroll synchronisation of a source editor and a destination editor:

```cpp
if (ScrolledByUser(a) && !ScrolledByUser(b))
    SetScrollAnchor(b, GetScrollAnchor(a));  // same paragraph at the top of both, even if the texts differ in length
```

Fonts: load a range covering your text (Latin-1, U+2000..U+206F, and the symbols you use). Put the font to use in
`ImGuiProseConfig::Font` (a proportional font for prose, a monospaced one for plain text).

## Demo and tests

![The demo on demo/sample.txt](../docs/images/imgui-prose.png)


From the imgui-widgets folder: `cmake -S . -B build -DIMGUI_WIDGETS_EXAMPLE=ON && cmake --build build`, then `imgui_prose_demo file.md`.
`--script file` drives the demo like a user (click, drag, type, key, wheel, shot, dump, log, set); see the header of `demo/main.cpp`.
