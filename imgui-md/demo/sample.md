# imgui-md

<img src="chart.png" align="right" width="38%">

A **Markdown** renderer for *Dear ImGui*, built on md4c. The rows of the paragraphs, the headings and the list items flow around floating images; code blocks, tables and rules start below them.

- Bold, *italic*, ~~strikethrough~~ and `inline code`
- [Links](https://github.com/ocornut/imgui) with tooltips
- [x] Task lists, nested lists
  1. numbered
  2. items

> Quotes, with **emphasis** inside.

| Feature | Status |
| :--- | :---: |
| Tables | ✓ |
| Diagrams | ✓ |
| Zoomable canvas | ✓ |

```mermaid
graph LR
  Text --> Parse --> Layout --> Draw
```

```cpp
ImGuiMd::SetText(doc, text);            // parse once per text change
ImGuiMd::Render(doc, config, &state);   // every frame
```
