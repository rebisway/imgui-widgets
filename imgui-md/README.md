# imgui-md

Markdown renderer for Dear ImGui. MIT ([LICENSE](LICENSE)). Depends only on Dear ImGui and md4c (vendored in `third/md4c`).

## Status

Working: headings, bold, italic, strikethrough, inline and block code, bullet / numbered / task lists (nested),
quotes, links (callback), rules, tables, images (callback), `&nbsp;` and numeric entities, UTF-8 BOM.
Layout is cached per width and only visible blocks are drawn (an 18-chapter novel, ~50 KB per chapter, scrolls fine).

Editor hooks (source lines, 1-based): `ImGuiMdState::HighlightLine`, `ScrollToLine`, `ClickedLine`.

Also working: table column alignment, baseline alignment of mixed fonts, faked bold / italic when a font is missing,
tooltips (link title or URL, image title or alt text; `ImGuiMdConfig::ShowTooltips`), images loaded through
`ImageCallback` (the demo loads PNG/JPEG next to the Markdown file with stb_image), links underlined across spaces,
line breaks between Chinese and Japanese characters (no closing sign at the start of a row, no opening bracket at its end).

Diagrams: `ImGuiMdConfig::CodeBlockCallback` lets the host render fenced code blocks that have a language.
`ImGuiMdConfig::TextCallback` gives each piece of text as it is drawn, with its font, size and position (text layer of a PDF, search...).
`imgui_md_diagram.h` is a small separate module, written from scratch, that draws a subset of Mermaid
(flowcharts `graph` / `flowchart` TD, LR, BT, RL; sequence diagrams) with the ImGui draw list. Hook it with
`ImGuiMdDiagrams::CodeBlock(cache, language, text, ...)` as the demo does. A block it cannot parse falls back to the normal code block.
Limits: no subgraphs or styling, two opposite edges between the same nodes overlap.

Floating images: `<img src="..." align="left|right" width="40%">` (width in pixels or a percentage of the column): the rows of
the paragraphs, headings and list items go around the image; code blocks, tables and rules start below it.
`ImGuiMdConfig::Align` centres or right-aligns the rows of the paragraphs and headings.

Zoomable canvas: `ImGuiMd::RenderCanvas` lays the document out in its own units (a width and a text size which do not depend
on the zoom, so the lines break at the same words at any zoom) and draws it into a draw list at `Origin + position * Zoom`.
Glyphs are rasterized at a few quantized sizes and scaled, text too small to read becomes faint bars. No interaction.

Not done yet: text selection / copy, footnotes, HTML blocks (ignored), per-line alignment inside a table cell.

## Use

```cpp
ImGuiMdDocument* doc = ImGuiMd::CreateDocument();
ImGuiMd::SetText(doc, text);            // parse once per text change
ImGuiMdConfig config;                   // fonts, colors, callbacks
ImGuiMdState state;                     // optional editor interaction
ImGuiMd::Render(doc, config, &state);   // every frame, inside a window or child
```

Fonts: load a range covering your text (Latin-1 + U+2000..U+206F for `’ … – —` and U+202F). The demo shows how.

## Demo

![The demo on demo/sample.md](../docs/images/imgui-md.png)


From the imgui-widgets folder: `cmake -S . -B build -DIMGUI_WIDGETS_EXAMPLE=ON && cmake --build build`, then
`imgui_md_demo file.md [--line N] [--shot out.png --frames 8]`.
