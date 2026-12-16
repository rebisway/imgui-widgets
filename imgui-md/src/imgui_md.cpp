// imgui_md - www.rebisway.com - contact@rebisway.com
// Copyright (c) 2026 Thomas Gourgnier
// SPDX-License-Identifier: MIT
//
// Licensed under the MIT license: see the LICENSE file in the folder of this component.

// imgui_md : Markdown rendering for Dear ImGui (MIT license)

// Index of this file:
// [SECTION] Document structures
// [SECTION] Parsing (md4c callbacks)
// [SECTION] Layout and drawing of inline runs
// [SECTION] Layout and drawing of blocks
// [SECTION] Public API

#include "imgui_md.h"
#include <cstdio>
#include <cfloat>
#include "imgui_internal.h"
#include "md4c.h"
#include <string.h>
#include <stdlib.h>
#include <math.h>

//-----------------------------------------------------------------------------
// [SECTION] Document structures
//-----------------------------------------------------------------------------

enum ImGuiMdRunFlags_
{
    ImGuiMdRunFlags_Bold        = 1 << 0,
    ImGuiMdRunFlags_Italic      = 1 << 1,
    ImGuiMdRunFlags_Code        = 1 << 2,
    ImGuiMdRunFlags_Strike      = 1 << 3,
    ImGuiMdRunFlags_Link        = 1 << 4,
    ImGuiMdRunFlags_Image       = 1 << 5,
    ImGuiMdRunFlags_HardBreak   = 1 << 6,
    ImGuiMdRunFlags_SoftBreak   = 1 << 7,
};

enum ImGuiMdLeafType_
{
    ImGuiMdLeafType_Paragraph,
    ImGuiMdLeafType_Heading,
    ImGuiMdLeafType_Code,
    ImGuiMdLeafType_HRule,
    ImGuiMdLeafType_Table,
};

enum ImGuiMdMarkerKind_
{
    ImGuiMdMarkerKind_None,
    ImGuiMdMarkerKind_Bullet,
    ImGuiMdMarkerKind_Text,         // "1." or "[x]"
};

struct ImGuiMdRun
{
    int     TextOffset;             // In ImGuiMdDocument::Pool
    int     TextLength;
    int     Flags;
    int     Link;                   // Index in ImGuiMdDocument::Links, or -1
};

struct ImGuiMdLink
{
    int     UrlOffset;              // In ImGuiMdDocument::Pool, zero terminated
    int     TitleOffset;            // Same, -1 if the link has no title
    float   Width;                  // Requested width of an HTML <img width="...">: pixels (layout units), or a percentage of the column; 0 if none
    bool    WidthPercent;
    int     Align;                  // HTML <img align="left|right">: 1 left, 2 right (floating image), 0 none
};

// An image floating on the left or the right of the text, which flows around it. Placed by the layout, in document coordinates.
struct ImGuiMdFloat
{
    int     Run;                    // The image run: the rows of the runs before it ignore the image
    int     Link;
    bool    Right;
    float   X, Y, W, H;
    float   Indent;                 // Indentation of the block which placed it: deeper blocks keep their extra indentation beside it
};

struct ImGuiMdCell
{
    int     RunStart;
    int     RunCount;
    int     Row;
    int     Col;
    bool    Header;
    int     Align;                  // MD_ALIGN_*
};

// A leaf is a block holding inline content (or nothing), already flattened: quotes and lists only add indentation and decorations.
struct ImGuiMdLeaf
{
    int     Type;
    int     Level;                  // Heading level
    int     Depth;                  // Number of indentations (lists + quotes)
    int     QuoteDepth;
    int     RunStart, RunCount;
    int     CellStart, CellCount, ColCount;
    int     MarkerKind;
    int     MarkerOffset, MarkerLength;
    int     StartLine, EndLine;     // 1-based source lines, 0 if unknown
    int     LangOffset, LangLength; // Code block: info string language, in Pool
    int     CodeOffset, CodeLength; // Code block: the whole text in one piece, in Pool
    bool    Tight;                  // Item of a tight list: smaller spacing
    float   Y;                      // Layout, relative to the top of the document
    float   Height;
    int     RowStart, RowCount;     // Shifts of its rows in ImGuiMdDocument::RowShifts (aligned text)
    ImVec2  FirstRow;               // Layout: where its first row of text starts, relative to its position (beside a floating image); the list marker follows it
};

struct ImGuiMdCacheKey
{
    float       Width, FontSize, IndentSpacing, ParagraphSpacing, LineSpacing;
    int         SoftBreakAsNewLine;
    int         Align;
    ImFont*     Fonts[11];
};

struct ImGuiMdDocument
{
    ImVector<char>          Source;
    ImVector<char>          Pool;
    ImVector<int>           LineStarts;
    ImVector<ImGuiMdRun>    Runs;
    ImVector<ImGuiMdLink>   Links;
    ImVector<ImGuiMdCell>   Cells;
    ImVector<ImGuiMdLeaf>   Leaves;
    ImGuiMdCacheKey         CacheKey;
    bool                    CacheValid;
    float                   TotalHeight;
    ImVector<int>           NoteLeaves;         // First leaf of each footnote, by number
    ImVector<int>           NoteTexts;          // Its text in Pool, for the tooltip of the calls
    ImVector<ImGuiMdFloat>  Floats;             // Layout: the floating images
    ImVector<float>         RowShifts;          // Layout: horizontal shift of each row of the paragraphs and headings (aligned text)

    ImGuiMdDocument()       { CacheValid = false; TotalHeight = 0.0f; memset(&CacheKey, 0, sizeof(CacheKey)); }
    int                     PoolAdd(const char* text, int length);
    int                     LineOf(int offset) const;
};

int ImGuiMdDocument::PoolAdd(const char* text, int length)
{
    int offset = Pool.Size;
    Pool.resize(Pool.Size + length + 1);
    if (length > 0)
        memcpy(Pool.Data + offset, text, length);
    Pool[offset + length] = 0;
    return offset;
}

// 1-based line of a byte offset of the source
int ImGuiMdDocument::LineOf(int offset) const
{
    int lo = 0, hi = LineStarts.Size - 1;
    while (lo < hi)
    {
        int mid = (lo + hi + 1) / 2;
        if (LineStarts[mid] <= offset)
            lo = mid;
        else
            hi = mid - 1;
    }
    return lo + 1;
}

//-----------------------------------------------------------------------------
// [SECTION] Parsing (md4c callbacks)
//-----------------------------------------------------------------------------

struct ImGuiMdListInfo
{
    bool    Ordered;
    bool    Tight;
    int     Number;
};

struct ImGuiMdParser
{
    ImGuiMdDocument*        Doc;
    ImVector<ImGuiMdListInfo> Lists;
    int                     QuoteDepth;
    int                     Cur;                // Leaf being filled, -1 if none
    bool                    CurImplicit;        // Paragraph created for the text of a tight list item (md4c emits no paragraph block)
    int                     CurCell;
    int                     CellRow, CellCol;
    int                     MarkerKind, MarkerOffset, MarkerLength;
    int                     Bold, Italic, Strike;
    int                     LinkIdx;
    bool                    InImage, InHtml;
    int                     ImageLink;
    ImVector<char>          Alt;
    int                     LastLine;
    int                     NoteRunStart;       // First run of the footnote being read

    ImGuiMdParser()
    {
        Doc = NULL; QuoteDepth = 0; Cur = -1; CurImplicit = false; CurCell = -1; CellRow = CellCol = 0;
        MarkerKind = ImGuiMdMarkerKind_None; MarkerOffset = MarkerLength = 0;
        Bold = Italic = Strike = 0; LinkIdx = -1; InImage = InHtml = false; ImageLink = -1; LastLine = 0; NoteRunStart = 0;
    }

    void BeginLeaf(int type, int level);
    void EndLeaf();
    void FlushImplicit()    { if (Cur >= 0 && CurImplicit) EndLeaf(); }
    void TouchLines(const char* text, int size);
    void AddRun(const char* text, int size, int flags);
    void AddHtml(const char* text, int size);
};

// Value of an attribute of an HTML tag (name="value" or name='value'), empty if absent
static bool ImGuiMd_HtmlAttr(const char* tag, const char* tag_end, const char* name, const char** out, int* out_len)
{
    const int name_len = (int)strlen(name);
    for (const char* s = tag; s + name_len + 2 < tag_end; s++)
    {
        const bool boundary = (s == tag) || s[-1] == ' ' || s[-1] == '\t' || s[-1] == '\n' || s[-1] == '\r';
        if (!boundary || ImStrnicmp(s, name, name_len) != 0)
            continue;
        const char* q = s + name_len;
        while (q < tag_end && *q == ' ')
            q++;
        if (q >= tag_end || *q != '=')
            continue;
        q++;
        while (q < tag_end && *q == ' ')
            q++;
        if (q >= tag_end)
            return false;
        const char quote = (*q == '"' || *q == '\'') ? *q++ : 0;
        const char* v = q;
        while (q < tag_end && (quote ? *q != quote : (*q != ' ' && *q != '>' && *q != '/')))
            q++;
        *out = v;
        *out_len = (int)(q - v);
        return true;
    }
    return false;
}

// Raw HTML: only <img src alt width title align> is understood (rows of screenshots, floating images), the other tags are dropped
void ImGuiMdParser::AddHtml(const char* text, int size)
{
    const char* end = text + size;
    for (const char* s = text; s < end; s++)
    {
        if (*s != '<' || end - s < 5 || ImStrnicmp(s, "<img", 4) != 0 || !(s[4] == ' ' || s[4] == '\t' || s[4] == '\n' || s[4] == '\r'))
            continue;
        const char* tag_end = (const char*)memchr(s, '>', end - s);
        if (!tag_end)
            break;
        const char* src = NULL; int src_len = 0;
        if (ImGuiMd_HtmlAttr(s, tag_end, "src", &src, &src_len) && src_len > 0)
        {
            const char* alt = ""; int alt_len = 0;
            const char* title = NULL; int title_len = 0;
            const char* width = NULL; int width_len = 0;
            const char* align = NULL; int align_len = 0;
            ImGuiMd_HtmlAttr(s, tag_end, "alt", &alt, &alt_len);
            ImGuiMd_HtmlAttr(s, tag_end, "align", &align, &align_len);
            ImGuiMd_HtmlAttr(s, tag_end, "title", &title, &title_len);
            ImGuiMd_HtmlAttr(s, tag_end, "width", &width, &width_len);
            ImGuiMdLink link;
            link.Width = 0.0f;
            link.WidthPercent = false;
            link.Align = 0;
        link.WidthPercent = false;
        link.Align = 0;
            if (width_len > 0 && width_len < 12)
            {
                char tmp[16];
                memcpy(tmp, width, width_len);
                tmp[width_len] = 0;
                link.Width = (float)atof(tmp);
                link.WidthPercent = tmp[width_len - 1] == '%';
            }
            if (align_len == 4 && ImStrnicmp(align, "left", 4) == 0)
                link.Align = 1;
            else if (align_len == 5 && ImStrnicmp(align, "right", 5) == 0)
                link.Align = 2;
            link.UrlOffset = Doc->PoolAdd(src, src_len);
            link.TitleOffset = title_len > 0 ? Doc->PoolAdd(title, title_len) : -1;
            Doc->Links.push_back(link);
            if (Cur < 0)
            {
                BeginLeaf(ImGuiMdLeafType_Paragraph, 0);
                CurImplicit = true;
            }
            TouchLines(s, (int)(tag_end - s));
            const int saved = LinkIdx;
            LinkIdx = Doc->Links.Size - 1;
            AddRun(alt, alt_len, ImGuiMdRunFlags_Image);
            LinkIdx = saved;
        }
        s = tag_end;
    }
}

void ImGuiMdParser::BeginLeaf(int type, int level)
{
    FlushImplicit();
    ImGuiMdLeaf leaf;
    memset(&leaf, 0, sizeof(leaf));
    leaf.Type = type;
    leaf.Level = level;
    leaf.Depth = Lists.Size + QuoteDepth;
    leaf.QuoteDepth = QuoteDepth;
    leaf.RunStart = Doc->Runs.Size;
    leaf.CellStart = Doc->Cells.Size;
    leaf.MarkerKind = MarkerKind;
    leaf.MarkerOffset = MarkerOffset;
    leaf.MarkerLength = MarkerLength;
    leaf.Tight = Lists.Size > 0 && Lists.back().Tight;
    MarkerKind = ImGuiMdMarkerKind_None;
    Doc->Leaves.push_back(leaf);
    Cur = Doc->Leaves.Size - 1;
    CurImplicit = false;
}

void ImGuiMdParser::EndLeaf()
{
    if (Cur < 0)
        return;
    ImGuiMdLeaf& leaf = Doc->Leaves[Cur];
    leaf.RunCount = Doc->Runs.Size - leaf.RunStart;
    leaf.CellCount = Doc->Cells.Size - leaf.CellStart;
    if (leaf.StartLine == 0)
        leaf.StartLine = LastLine + 1;
    if (leaf.EndLine < leaf.StartLine)
        leaf.EndLine = leaf.StartLine;

    // Drop the final line break of a code block
    if (leaf.Type == ImGuiMdLeafType_Code && leaf.RunCount > 0)
    {
        ImGuiMdRun& run = Doc->Runs[leaf.RunStart + leaf.RunCount - 1];
        if (run.TextLength > 0 && Doc->Pool[run.TextOffset + run.TextLength - 1] == '\n')
            run.TextLength--;
    }

    // The text of a code block in one piece, for the code block callback
    if (leaf.Type == ImGuiMdLeafType_Code)
    {
        int total = 0;
        for (int n = 0; n < leaf.RunCount; n++)
            total += Doc->Runs[leaf.RunStart + n].TextLength;
        const int offset = Doc->Pool.Size;
        Doc->Pool.resize(offset + total + 1);
        int out = offset;
        for (int n = 0; n < leaf.RunCount; n++)
        {
            const ImGuiMdRun& r = Doc->Runs[leaf.RunStart + n];
            memcpy(Doc->Pool.Data + out, Doc->Pool.Data + r.TextOffset, r.TextLength);
            out += r.TextLength;
        }
        Doc->Pool[out] = 0;
        leaf.CodeOffset = offset;
        leaf.CodeLength = total;
    }
    Cur = -1;
    CurImplicit = false;
}

// Source lines covered by a piece of text which points into the source buffer
void ImGuiMdParser::TouchLines(const char* text, int size)
{
    const char* base = Doc->Source.Data;
    if (Cur < 0 || text < base || text > base + Doc->Source.Size)
        return;
    int offset = (int)(text - base);
    int line_first = Doc->LineOf(offset);
    int line_last = Doc->LineOf(offset + (size > 0 ? size - 1 : 0));
    ImGuiMdLeaf& leaf = Doc->Leaves[Cur];
    if (leaf.StartLine == 0)
        leaf.StartLine = line_first;
    if (line_last > leaf.EndLine)
        leaf.EndLine = line_last;
    LastLine = line_last;
}

void ImGuiMdParser::AddRun(const char* text, int size, int flags)
{
    ImGuiMdRun run;
    run.TextOffset = Doc->Pool.Size;
    run.TextLength = size;
    run.Flags = flags;
    run.Link = LinkIdx;
    if (LinkIdx >= 0)
        run.Flags |= ImGuiMdRunFlags_Link;
    // Tabs would have no width in the font
    for (int n = 0; n < size; n++)
    {
        if (text[n] == '\t')
            for (int k = 0; k < 4; k++)
                Doc->Pool.push_back(' ');
        else
            Doc->Pool.push_back(text[n]);
    }
    run.TextLength = Doc->Pool.Size - run.TextOffset;
    Doc->Pool.push_back(0);
    Doc->Runs.push_back(run);
}

static int ImGuiMd_StyleFlags(const ImGuiMdParser* p)
{
    int flags = 0;
    if (p->Bold > 0)    flags |= ImGuiMdRunFlags_Bold;
    if (p->Italic > 0)  flags |= ImGuiMdRunFlags_Italic;
    if (p->Strike > 0)  flags |= ImGuiMdRunFlags_Strike;
    return flags;
}

static int ImGuiMd_EnterBlock(MD_BLOCKTYPE type, void* detail, void* userdata)
{
    ImGuiMdParser* p = (ImGuiMdParser*)userdata;
    ImGuiMdDocument* doc = p->Doc;
    switch (type)
    {
    case MD_BLOCK_QUOTE:
        p->FlushImplicit();
        p->QuoteDepth++;
        break;
    case MD_BLOCK_UL:
    {
        p->FlushImplicit();
        ImGuiMdListInfo info = { false, ((MD_BLOCK_UL_DETAIL*)detail)->is_tight != 0, 0 };
        p->Lists.push_back(info);
        break;
    }
    case MD_BLOCK_OL:
    {
        p->FlushImplicit();
        MD_BLOCK_OL_DETAIL* d = (MD_BLOCK_OL_DETAIL*)detail;
        ImGuiMdListInfo info = { true, d->is_tight != 0, (int)d->start };
        p->Lists.push_back(info);
        break;
    }
    case MD_BLOCK_LI:
    {
        p->FlushImplicit();
        MD_BLOCK_LI_DETAIL* d = (MD_BLOCK_LI_DETAIL*)detail;
        char buf[32];
        if (d->is_task)
        {
            int n = snprintf(buf, sizeof(buf), "%s", (d->task_mark == 'x' || d->task_mark == 'X') ? "[x]" : "[ ]");
            p->MarkerKind = ImGuiMdMarkerKind_Text;
            p->MarkerOffset = doc->PoolAdd(buf, n);
            p->MarkerLength = n;
        }
        else if (!p->Lists.empty() && p->Lists.back().Ordered)
        {
            int n = snprintf(buf, sizeof(buf), "%d.", p->Lists.back().Number++);
            p->MarkerKind = ImGuiMdMarkerKind_Text;
            p->MarkerOffset = doc->PoolAdd(buf, n);
            p->MarkerLength = n;
        }
        else
        {
            p->MarkerKind = ImGuiMdMarkerKind_Bullet;
        }
        break;
    }
    case MD_BLOCK_FOOTNOTE_DEF_SECTION:       // The notes of the document, after a rule
        p->FlushImplicit();
        p->BeginLeaf(ImGuiMdLeafType_HRule, 0);
        p->EndLeaf();
        break;
    case MD_BLOCK_FOOTNOTE_DEF:               // One note: an item of a numbered list
    {
        p->FlushImplicit();
        ImGuiMdListInfo info = { true, true, 0 };
        p->Lists.push_back(info);
        char buf[16];
        const int n = snprintf(buf, sizeof(buf), "%u.", ((MD_BLOCK_FOOTNOTE_DEF_DETAIL*)detail)->id);
        p->MarkerKind = ImGuiMdMarkerKind_Text;
        p->MarkerOffset = doc->PoolAdd(buf, n);
        p->MarkerLength = n;
        p->NoteRunStart = doc->Runs.Size;
        doc->NoteLeaves.push_back(doc->Leaves.Size);
        break;
    }
    case MD_BLOCK_HR:
        p->BeginLeaf(ImGuiMdLeafType_HRule, 0);
        p->EndLeaf();
        break;
    case MD_BLOCK_H:
        p->BeginLeaf(ImGuiMdLeafType_Heading, ((MD_BLOCK_H_DETAIL*)detail)->level);
        break;
    case MD_BLOCK_CODE:
    {
        p->BeginLeaf(ImGuiMdLeafType_Code, 0);
        MD_BLOCK_CODE_DETAIL* d = (MD_BLOCK_CODE_DETAIL*)detail;
        if (d->lang.size > 0)
        {
            doc->Leaves[p->Cur].LangOffset = doc->PoolAdd(d->lang.text, (int)d->lang.size);
            doc->Leaves[p->Cur].LangLength = (int)d->lang.size;
        }
        break;
    }
    case MD_BLOCK_HTML:
        p->InHtml = true;
        break;
    case MD_BLOCK_P:
        p->BeginLeaf(ImGuiMdLeafType_Paragraph, 0);
        break;
    case MD_BLOCK_TABLE:
        p->BeginLeaf(ImGuiMdLeafType_Table, 0);
        doc->Leaves[p->Cur].ColCount = (int)((MD_BLOCK_TABLE_DETAIL*)detail)->col_count;
        p->CellRow = -1;
        break;
    case MD_BLOCK_TR:
        p->CellRow++;
        p->CellCol = 0;
        break;
    case MD_BLOCK_TH:
    case MD_BLOCK_TD:
    {
        ImGuiMdCell cell;
        cell.RunStart = doc->Runs.Size;
        cell.RunCount = 0;
        cell.Row = p->CellRow;
        cell.Col = p->CellCol++;
        cell.Header = (type == MD_BLOCK_TH);
        cell.Align = (int)((MD_BLOCK_TD_DETAIL*)detail)->align;
        doc->Cells.push_back(cell);
        p->CurCell = doc->Cells.Size - 1;
        break;
    }
    default:
        break;
    }
    return 0;
}

static int ImGuiMd_LeaveBlock(MD_BLOCKTYPE type, void* detail, void* userdata)
{
    IM_UNUSED(detail);
    ImGuiMdParser* p = (ImGuiMdParser*)userdata;
    ImGuiMdDocument* doc = p->Doc;
    switch (type)
    {
    case MD_BLOCK_QUOTE:
        p->FlushImplicit();
        p->QuoteDepth--;
        break;
    case MD_BLOCK_UL:
    case MD_BLOCK_OL:
        p->FlushImplicit();
        p->Lists.pop_back();
        break;
    case MD_BLOCK_LI:
        p->FlushImplicit();
        p->MarkerKind = ImGuiMdMarkerKind_None;
        break;
    case MD_BLOCK_H:
    case MD_BLOCK_CODE:
    case MD_BLOCK_P:
    case MD_BLOCK_TABLE:
        p->EndLeaf();
        break;
    case MD_BLOCK_FOOTNOTE_DEF:
    {
        p->FlushImplicit();
        ImVector<char> text;                        // Not in Pool yet: adding to Pool moves what is read
        for (int n = p->NoteRunStart; n < doc->Runs.Size; n++)
        {
            const ImGuiMdRun& run = doc->Runs[n];
            for (int k = 0; k < run.TextLength; k++)
                text.push_back(doc->Pool[run.TextOffset + k]);
            if (run.Flags & (ImGuiMdRunFlags_SoftBreak | ImGuiMdRunFlags_HardBreak))
                text.push_back(' ');
        }
        doc->NoteTexts.push_back(doc->PoolAdd(text.Data, text.Size));
        p->Lists.pop_back();
        p->MarkerKind = ImGuiMdMarkerKind_None;
        break;
    }
    case MD_BLOCK_HTML:
        p->FlushImplicit();
        p->InHtml = false;
        break;
    case MD_BLOCK_TH:
    case MD_BLOCK_TD:
        if (p->CurCell >= 0)
            doc->Cells[p->CurCell].RunCount = doc->Runs.Size - doc->Cells[p->CurCell].RunStart;
        p->CurCell = -1;
        break;
    default:
        break;
    }
    return 0;
}

static int ImGuiMd_EnterSpan(MD_SPANTYPE type, void* detail, void* userdata)
{
    ImGuiMdParser* p = (ImGuiMdParser*)userdata;
    switch (type)
    {
    case MD_SPAN_EM:        p->Italic++; break;
    case MD_SPAN_STRONG:    p->Bold++; break;
    case MD_SPAN_DEL:       p->Strike++; break;
    case MD_SPAN_FOOTNOTE_REF:                // The number of the note, in superscript digits
    {
        if (p->InImage || p->InHtml)
            break;
        static const char* const digits[10] = { "\xE2\x81\xB0", "\xC2\xB9", "\xC2\xB2", "\xC2\xB3", "\xE2\x81\xB4", "\xE2\x81\xB5", "\xE2\x81\xB6", "\xE2\x81\xB7", "\xE2\x81\xB8", "\xE2\x81\xB9" };
        char number[16], out[48];
        snprintf(number, sizeof(number), "%u", ((MD_SPAN_FOOTNOTE_REF_DETAIL*)detail)->id);
        out[0] = 0;
        for (const char* c = number; *c; c++)
            strcat(out, digits[*c - '0']);
        if (p->Cur < 0)
        {
            p->BeginLeaf(ImGuiMdLeafType_Paragraph, 0);
            p->CurImplicit = true;
        }
        // A link to the note: "#fn:3". Its tooltip is set once the notes are read
        char url[24];
        const int url_length = snprintf(url, sizeof(url), "#fn:%s", number);
        ImGuiMdLink link;
        link.Width = 0.0f;
        link.WidthPercent = false;
        link.Align = 0;
        link.UrlOffset = p->Doc->PoolAdd(url, url_length);
        link.TitleOffset = -1;
        p->Doc->Links.push_back(link);
        const int saved = p->LinkIdx;
        p->LinkIdx = p->Doc->Links.Size - 1;
        p->AddRun(out, (int)strlen(out), ImGuiMd_StyleFlags(p));
        p->LinkIdx = saved;
        break;
    }
    case MD_SPAN_A:
    {
        MD_SPAN_A_DETAIL* d = (MD_SPAN_A_DETAIL*)detail;
        ImGuiMdLink link;
        link.Width = 0.0f;
        link.WidthPercent = false;
        link.Align = 0;
        link.UrlOffset = p->Doc->PoolAdd(d->href.text, (int)d->href.size);
        link.TitleOffset = d->title.size > 0 ? p->Doc->PoolAdd(d->title.text, (int)d->title.size) : -1;
        p->Doc->Links.push_back(link);
        p->LinkIdx = p->Doc->Links.Size - 1;
        break;
    }
    case MD_SPAN_IMG:
    {
        MD_SPAN_IMG_DETAIL* d = (MD_SPAN_IMG_DETAIL*)detail;
        ImGuiMdLink link;
        link.Width = 0.0f;
        link.WidthPercent = false;
        link.Align = 0;
        link.UrlOffset = p->Doc->PoolAdd(d->src.text, (int)d->src.size);
        link.TitleOffset = d->title.size > 0 ? p->Doc->PoolAdd(d->title.text, (int)d->title.size) : -1;
        p->Doc->Links.push_back(link);
        p->ImageLink = p->Doc->Links.Size - 1;
        p->InImage = true;
        p->Alt.resize(0);
        break;
    }
    default:
        break;
    }
    return 0;
}

static int ImGuiMd_LeaveSpan(MD_SPANTYPE type, void* detail, void* userdata)
{
    IM_UNUSED(detail);
    ImGuiMdParser* p = (ImGuiMdParser*)userdata;
    switch (type)
    {
    case MD_SPAN_EM:        p->Italic--; break;
    case MD_SPAN_STRONG:    p->Bold--; break;
    case MD_SPAN_DEL:       p->Strike--; break;
    case MD_SPAN_A:         p->LinkIdx = -1; break;
    case MD_SPAN_IMG:
    {
        if (p->Cur < 0)
        {
            p->BeginLeaf(ImGuiMdLeafType_Paragraph, 0);
            p->CurImplicit = true;
        }
        int saved = p->LinkIdx;
        p->LinkIdx = p->ImageLink;
        p->AddRun(p->Alt.Data, p->Alt.Size, ImGuiMd_StyleFlags(p) | ImGuiMdRunFlags_Image);
        p->LinkIdx = saved;
        p->InImage = false;
        break;
    }
    default:
        break;
    }
    return 0;
}

// Decode the entities worth it (&nbsp; &amp; &#233; ...). Returns the length written in out (at most 8 bytes), 0 if unknown.
static int ImGuiMd_DecodeEntity(const char* text, int size, char* out)
{
    unsigned int c = 0;
    if (size >= 4 && text[1] == '#')
    {
        const bool hex = (text[2] == 'x' || text[2] == 'X');
        char tmp[16];
        int n = size - (hex ? 4 : 3);
        if (n <= 0 || n >= 12)
            return 0;
        memcpy(tmp, text + (hex ? 3 : 2), n);
        tmp[n] = 0;
        c = (unsigned int)strtoul(tmp, NULL, hex ? 16 : 10);
    }
    else if (size == 6 && strncmp(text, "&nbsp;", 6) == 0)  c = 0x00A0;
    else if (size == 5 && strncmp(text, "&amp;", 5) == 0)   c = '&';
    else if (size == 4 && strncmp(text, "&lt;", 4) == 0)    c = '<';
    else if (size == 4 && strncmp(text, "&gt;", 4) == 0)    c = '>';
    else if (size == 6 && strncmp(text, "&quot;", 6) == 0)  c = '"';
    else if (size == 6 && strncmp(text, "&apos;", 6) == 0)  c = '\'';
    else if (size == 7 && strncmp(text, "&laquo;", 7) == 0) c = 0x00AB;
    else if (size == 7 && strncmp(text, "&raquo;", 7) == 0) c = 0x00BB;
    else
        return 0;
    if (c == 0)
        return 0;
    char buf[5];
    ImTextCharToUtf8(buf, c);                       // Zero terminated
    int n = (int)strlen(buf);
    memcpy(out, buf, n);
    return n;
}

static int ImGuiMd_Text(MD_TEXTTYPE type, const MD_CHAR* text, MD_SIZE size, void* userdata)
{
    ImGuiMdParser* p = (ImGuiMdParser*)userdata;
    if (type == MD_TEXT_HTML)
    {
        if (!p->InImage)
            p->AddHtml(text, (int)size);
        return 0;
    }
    if (p->InHtml)
        return 0;

    if (p->InImage)
    {
        if (type == MD_TEXT_NORMAL || type == MD_TEXT_CODE)
            for (MD_SIZE n = 0; n < size; n++)
                p->Alt.push_back(text[n]);
        return 0;
    }

    if (p->Cur < 0)
    {
        p->BeginLeaf(ImGuiMdLeafType_Paragraph, 0);
        p->CurImplicit = true;
    }

    const int flags = ImGuiMd_StyleFlags(p);
    switch (type)
    {
    case MD_TEXT_NORMAL:
        p->TouchLines(text, (int)size);
        p->AddRun(text, (int)size, flags);
        break;
    case MD_TEXT_CODE:
        p->TouchLines(text, (int)size);
        p->AddRun(text, (int)size, flags | ImGuiMdRunFlags_Code);
        break;
    case MD_TEXT_ENTITY:
    {
        char out[8];
        int n = ImGuiMd_DecodeEntity(text, (int)size, out);
        if (n > 0)
            p->AddRun(out, n, flags);
        else
            p->AddRun(text, (int)size, flags);
        break;
    }
    case MD_TEXT_BR:
        p->AddRun("", 0, ImGuiMdRunFlags_HardBreak);
        break;
    case MD_TEXT_SOFTBR:
        p->AddRun("", 0, ImGuiMdRunFlags_SoftBreak);
        break;
    default:
        break;
    }
    return 0;
}

//-----------------------------------------------------------------------------
// [SECTION] Layout and drawing of inline runs
//-----------------------------------------------------------------------------

// From layout coordinates to the screen: identity for Render, a zoom for RenderCanvas
struct ImGuiMdXform
{
    ImVec2  Base;
    float   Zoom;
    ImVec2  P(const ImVec2& p) const    { return ImVec2(Base.x + p.x * Zoom, Base.y + p.y * Zoom); }
};

static void ImGuiMd_Rect(ImDrawList* dl, const ImGuiMdXform& t, const ImVec2& a, const ImVec2& b, ImU32 col, float rounding = 0.0f)
{
    dl->AddRectFilled(t.P(a), t.P(b), col, rounding * t.Zoom);
}

static void ImGuiMd_Line(ImDrawList* dl, const ImGuiMdXform& t, const ImVec2& a, const ImVec2& b, ImU32 col, float thickness)
{
    dl->AddLine(t.P(a), t.P(b), col, thickness * t.Zoom);
}

// Size the glyphs are rasterized at for a text shown at 'px' pixels: whole pixels for small text, else steps of an eighth
// of an octave, at most 512. A zoom animation then reuses a few baked sizes instead of baking one per frame.
static float ImGuiMd_RasterSize(float px)
{
    if (px < 24.0f)
        return ImMax(1.0f, ImFloor(px + 0.5f));
    return ImMin(512.0f, exp2f(ImFloor(log2f(px) * 8.0f + 0.5f) / 8.0f));
}

// Text at 'pos' (layout). Zoomed text is rasterized at ImGuiMd_RasterSize and its vertices scaled to the exact size;
// text too small to read becomes a faint bar.
static void ImGuiMd_DrawText(ImDrawList* dl, const ImGuiMdXform& t, ImFont* font, float size, const ImVec2& pos, ImU32 col, const char* s, const char* e)
{
    const ImVec2 sp = t.P(pos);
    if (t.Zoom == 1.0f)
    {
        dl->AddText(font, size, sp, col, s, e);
        return;
    }
    const float px = size * t.Zoom;
    if (px < 3.0f)
    {
        const float w = font->CalcTextSizeA(size, FLT_MAX, 0.0f, s, e).x * t.Zoom;
        const ImU32 bar = (col & ~IM_COL32_A_MASK) | ((ImU32)(((col >> IM_COL32_A_SHIFT) & 0xFF) * 0.3f) << IM_COL32_A_SHIFT);
        dl->AddRectFilled(ImVec2(sp.x, sp.y + px * 0.35f), ImVec2(sp.x + w, sp.y + px * 0.75f), bar);
        return;
    }
    const float raster = ImGuiMd_RasterSize(px);
    const float k = px / raster;
    // laid out from a whole pixel (as RenderText does), scaled around it and moved to the exact position; the clip of the
    // draw list is brought into the unscaled space
    const ImVec2 o(ImFloor(sp.x), ImFloor(sp.y));
    const ImVec4 clip = dl->_CmdHeader.ClipRect;
    const ImVec4 local(o.x + (clip.x - sp.x) / k, o.y + (clip.y - sp.y) / k, o.x + (clip.z - sp.x) / k, o.y + (clip.w - sp.y) / k);
    const int start = dl->VtxBuffer.Size;
    font->RenderText(dl, raster, o, col, local, s, e, 0.0f, true);
    for (int n = start; n < dl->VtxBuffer.Size; n++)
    {
        ImVec2& v = dl->VtxBuffer[n].pos;
        v = ImVec2(sp.x + (v.x - o.x) * k, sp.y + (v.y - o.y) * k);
    }
}

// State shared by the layout and the drawing of a flow of inline runs.
// The same code measures (Draw = false) and draws, so both always agree.
struct ImGuiMdFlow
{
    ImGuiMdDocument*        Doc;
    const ImGuiMdConfig*    Config;
    ImDrawList*             DrawList;
    ImGuiMdXform            Xform;
    ImVec2                  Origin;             // Layout position of the top-left corner of the flow
    float                   WrapWidth;
    float                   Scale;              // Size of the text relative to the size its font was added with
    float                   Px;                 // Layout units of a pixel of the original design (lines, paddings)
    bool                    Draw;
    bool                    KeepSpaces;         // Code: leading spaces are kept
    bool                    ForceBold;
    ImFont*                 ForceFont;          // Heading font
    ImU32                   TextColor;
    ImVec2                  Mouse;
    bool                    MouseValid;
    // Floating images and alignment: paragraphs and headings only
    bool                    Floats;             // The rows go around the floating images of the document; the layout places them
    float                   DocX, DocY;         // Position of the flow in the document
    float                   FloatGap;           // Between a floating image and the text
    int                     Align;              // 0 left, 1 centre, 2 right
    bool                    RecordShifts;       // [Layout] adds the shift of each row to Doc->RowShifts
    const float*            RowShifts;          // [Draw] shifts of the rows
    int                     RowShiftCount;
    int                     HoverLink;          // [Out]
    const char*             HoverTip;           // [Out] Tooltip of the hovered link or image
    float                   UsedWidth;          // [Out] Widest line
    ImVec2                  FirstRow;           // [Out] Start of the first row with content
};

// Choose the font of a run. When a style has no dedicated font it is faked: bold is drawn twice, italic is sheared.
static ImFont* ImGuiMd_PickFont(const ImGuiMdConfig& config, int flags, bool force_bold, ImFont* force_font, bool* faux_bold, bool* faux_italic)
{
    ImFont* regular = config.Fonts.Regular ? config.Fonts.Regular : ImGui::GetFont();
    *faux_bold = *faux_italic = false;
    if (flags & ImGuiMdRunFlags_Code)
        return config.Fonts.Code ? config.Fonts.Code : regular;
    if (force_font)
        return force_font;
    const bool bold = force_bold || (flags & ImGuiMdRunFlags_Bold);
    const bool italic = (flags & ImGuiMdRunFlags_Italic) != 0;
    if (bold && italic)
    {
        if (config.Fonts.BoldItalic)
            return config.Fonts.BoldItalic;
        if (config.Fonts.Bold)
        {
            *faux_italic = true;
            return config.Fonts.Bold;
        }
        if (config.Fonts.Italic)
        {
            *faux_bold = true;
            return config.Fonts.Italic;
        }
        *faux_bold = *faux_italic = true;
        return regular;
    }
    if (bold)
    {
        if (config.Fonts.Bold)
            return config.Fonts.Bold;
        *faux_bold = true;
        return regular;
    }
    if (italic)
    {
        if (config.Fonts.Italic)
            return config.Fonts.Italic;
        *faux_italic = true;
        return regular;
    }
    return regular;
}

// Shear the glyphs added to the draw list since 'vtx_begin' (fake italic); baseline_y in screen space
static void ImGuiMd_Shear(ImDrawList* draw_list, int vtx_begin, float baseline_y, float amount)
{
    for (int n = vtx_begin; n < draw_list->VtxBuffer.Size; n++)
        draw_list->VtxBuffer[n].pos.x += (baseline_y - draw_list->VtxBuffer[n].pos.y) * amount;
}

// Line breaking rules of East Asian text (kinsoku): some signs never start a line (closing brackets, stops, small kana, the prolonged sound mark),
// others never end it (opening brackets). Only signs of the CJK blocks are listed: the Latin ones are left to the word wrap.
static bool ImGuiMd_NoLineStart(unsigned int c)
{
    static const unsigned int list[] = { 0x2019, 0x201D, 0x2025, 0x2026, 0x3001, 0x3002, 0x3005, 0x3009, 0x300B, 0x300D, 0x300F, 0x3011, 0x3015, 0x3017, 0x3019, 0x301C, 0x301F, 0x3041, 0x3043, 0x3045, 0x3047, 0x3049,
        0x3063, 0x3083, 0x3085, 0x3087, 0x308E, 0x309D, 0x309E, 0x30A1, 0x30A3, 0x30A5, 0x30A7, 0x30A9, 0x30C3, 0x30E3, 0x30E5, 0x30E7, 0x30EE, 0x30F5, 0x30F6, 0x30FB, 0x30FC, 0x30FD, 0x30FE,
        0xFF01, 0xFF05, 0xFF09, 0xFF0C, 0xFF0E, 0xFF1A, 0xFF1B, 0xFF1F, 0xFF3D, 0xFF5D, 0xFF61, 0xFF63, 0xFF64, 0xFF65 };
    for (unsigned int u : list)
        if (u == c)
            return true;
    return false;
}

static bool ImGuiMd_NoLineEnd(unsigned int c)
{
    static const unsigned int list[] = { 0x2018, 0x201C, 0x3008, 0x300A, 0x300C, 0x300E, 0x3010, 0x3014, 0x3016, 0x3018, 0x301D, 0xFF08, 0xFF3B, 0xFF5B, 0xFF62 };
    for (unsigned int u : list)
        if (u == c)
            return true;
    return false;
}

// Chinese characters, kana and full-width signs: a line can break between two of them. Korean separates its words with spaces.
static bool ImGuiMd_IsEastAsian(unsigned int c)
{
    return (c >= 0x2E80 && c <= 0x9FFF) || (c >= 0xF900 && c <= 0xFAFF) || (c >= 0xFF00 && c <= 0xFFEF) || (c >= 0x20000 && c <= 0x3FFFF);
}

// End of what has to stay on one row: up to a space, or to a place where East Asian text can break
static const char* ImGuiMd_TokenEnd(const char* p, const char* end)
{
    unsigned int prev = 0;
    while (p < end && *p != ' ' && *p != '\n')
    {
        unsigned int c = (unsigned char)*p;
        const int len = (c < 0x80) ? 1 : ImMax(ImTextCharFromUtf8(&c, p, end), 1);
        if (prev != 0 && (ImGuiMd_IsEastAsian(prev) || ImGuiMd_IsEastAsian(c)) && !ImGuiMd_NoLineEnd(prev) && !ImGuiMd_NoLineStart(c))
            break;
        prev = c;
        p += len;
    }
    return p;
}

static int ImGuiMd_Utf8Len(const char* s, const char* end)
{
    unsigned int c;
    int n = ImTextCharFromUtf8(&c, s, end);
    return n > 0 ? n : 1;
}

// Fonts are baked per size since ImGui 1.92: metrics come from the size the font was added with
static float ImGuiMd_Advance(ImFont* font, ImWchar c)  { return font->GetFontBaked(font->LegacySize)->GetCharAdvance(c); }
static float ImGuiMd_Ascent(ImFont* font)              { return font->GetFontBaked(font->LegacySize)->Ascent; }

// Left and right limits of a row of height h at y (flow coordinates), beside the floating images placed by the runs up to 'run'.
// A row too narrow beside an image goes below it: returns the y of the row.
static float ImGuiMd_Row(const ImGuiMdFlow& f, float y, float h, int run, float* left, float* right)
{
    *left = 0.0f;
    *right = f.WrapWidth;
    if (!f.Floats)
        return y;
    for (int pass = 0; pass < 32; pass++)
    {
        float below = FLT_MAX;
        *left = 0.0f;
        *right = f.WrapWidth;
        for (const ImGuiMdFloat& fl : f.Doc->Floats)
        {
            if (fl.Run > run)
                continue;
            const float top = fl.Y - f.DocY, bottom = top + fl.H;
            if (y + h <= top || y >= bottom)
                continue;
            if (fl.Right)
                *right = ImMin(*right, fl.X - f.FloatGap - f.DocX);
            else
                *left = ImMax(*left, fl.X + fl.W + f.FloatGap - f.DocX + ImMax(0.0f, f.DocX - fl.Indent));
            below = ImMin(below, bottom);
        }
        if (*right - *left >= f.WrapWidth * 0.25f || below == FLT_MAX)
            return y;
        y = below;
    }
    return y;
}

// Size of an image as the host gives it, 0 when it has none
static ImTextureID ImGuiMd_Image(const ImGuiMdFlow& f, int link, ImVec2* size)
{
    *size = ImVec2(0.0f, 0.0f);
    if (!f.Config->ImageCallback || link < 0)
        return 0;
    const ImTextureID tex = f.Config->ImageCallback(f.Doc->Pool.Data + f.Doc->Links[link].UrlOffset, size, f.Config->UserData);
    return (size->x > 0.0f && size->y > 0.0f) ? tex : 0;
}

// Place the floating image of a run with its top at y (flow coordinates), below the images of the same side it would overlap
static void ImGuiMd_PlaceFloat(ImGuiMdFlow& f, int run_n, float y, ImVec2 size)
{
    const ImGuiMdRun& run = f.Doc->Runs[run_n];
    const ImGuiMdLink& link = f.Doc->Links[run.Link];
    float w = (link.Width > 0.0f) ? (link.WidthPercent ? f.WrapWidth * link.Width / 100.0f : link.Width) : ImMin(size.x, f.WrapWidth * 0.5f);
    w = ImMin(w, f.WrapWidth * 0.8f);
    ImGuiMdFloat fl;
    fl.Run = run_n;
    fl.Link = run.Link;
    fl.Right = link.Align == 2;
    fl.W = w;
    fl.H = size.y * w / size.x;
    fl.X = f.DocX + (fl.Right ? f.WrapWidth - w : 0.0f);
    fl.Y = f.DocY + y;
    fl.Indent = f.DocX;
    for (bool moved = true; moved; )
    {
        moved = false;
        for (const ImGuiMdFloat& o : f.Doc->Floats)
            if (o.Right == fl.Right && fl.Y < o.Y + o.H && o.Y < fl.Y + fl.H)
            {
                fl.Y = o.Y + o.H + f.FloatGap * 0.5f;
                moved = true;
            }
    }
    f.Doc->Floats.push_back(fl);
}

// Flow inline runs [run_start, run_start + run_count) in a column. Returns the height used (0 when nothing but floating images).
static float ImGuiMd_Flow(ImGuiMdFlow& f, int run_start, int run_count)
{
    const ImGuiMdConfig& config = *f.Config;
    const ImGuiMdXform& t = f.Xform;
    ImFont* base_font = config.Fonts.Regular ? config.Fonts.Regular : ImGui::GetFont();
    const float default_h = base_font->LegacySize * f.Scale * config.LineSpacing;
    const float align_k = (f.Align == 1) ? 0.5f : (f.Align == 2) ? 1.0f : 0.0f;
    float x = 0.0f, y = 0.0f, line_h = 0.0f;
    float left = 0.0f, right = f.WrapWidth;
    float used = 0.0f;                  // End of the last piece of the row
    float sx = 0.0f;                    // Shift of the row (alignment)
    int row = 0;
    bool content = false;
    ImVector<int> pending;              // Floating images met inside a row: placed at the start of the next one
    ImVector<ImVec2> pending_size;

    auto row_shift = [&](int r) { return (f.Draw && f.RowShifts && r < f.RowShiftCount) ? f.RowShifts[r] : 0.0f; };
    auto end_row = [&]() {
        if (f.RecordShifts)
            f.Doc->RowShifts.push_back(ImMax(0.0f, (right - used) * align_k));
    };
    // Start of a row 'advance' below the current one; 'run' is the run being read
    auto new_row = [&](float advance, int run) {
        end_row();
        row++;
        y += advance;
        line_h = 0.0f;
        for (int n = 0; n < pending.Size; n++)
            ImGuiMd_PlaceFloat(f, pending[n], y, pending_size[n]);
        pending.resize(0);
        pending_size.resize(0);
        y = ImGuiMd_Row(f, y, default_h, run, &left, &right);
        x = used = left;
        sx = row_shift(row);
    };

    y = ImGuiMd_Row(f, 0.0f, default_h, run_start - 1, &left, &right);
    x = used = left;
    sx = row_shift(0);

    for (int run_n = run_start; run_n < run_start + run_count; run_n++)
    {
        const ImGuiMdRun& run = f.Doc->Runs[run_n];
        const int flags = run.Flags;

        if ((flags & ImGuiMdRunFlags_HardBreak) || ((flags & ImGuiMdRunFlags_SoftBreak) && config.SoftBreakAsNewLine))
        {
            new_row((line_h > 0.0f) ? line_h : default_h, run_n);
            continue;
        }
        if (flags & ImGuiMdRunFlags_SoftBreak)
        {
            if (x > left)
                x += ImGuiMd_Advance(base_font, ' ') * f.Scale;
            continue;
        }

        bool faux_bold, faux_italic;
        ImFont* font = ImGuiMd_PickFont(config, flags, f.ForceBold, f.ForceFont, &faux_bold, &faux_italic);
        const float size = font->LegacySize * f.Scale;
        const float baseline_dy = ImGuiMd_Ascent(f.ForceFont ? f.ForceFont : base_font) * f.Scale - ImGuiMd_Ascent(font) * f.Scale;    // Align baselines of mixed fonts
        const float space_advance = ImGuiMd_Advance(font, ' ') * f.Scale;
        const bool is_link = (flags & ImGuiMdRunFlags_Link) != 0;
        const ImU32 col = is_link ? config.Colors.Link : f.TextColor;
        const char* p = f.Doc->Pool.Data + run.TextOffset;
        const char* end = p + run.TextLength;

        if (flags & ImGuiMdRunFlags_Image)
        {
            ImVec2 img_size;
            const ImTextureID tex = ImGuiMd_Image(f, run.Link, &img_size);
            const ImGuiMdLink* link = (run.Link >= 0) ? &f.Doc->Links[run.Link] : NULL;
            if (tex != 0 && link && link->Align != 0 && f.Floats)
            {
                // Floating image: drawn with the document, the rows of text go around it
                if (x <= left)
                {
                    if (!f.Draw)
                        ImGuiMd_PlaceFloat(f, run_n, y, img_size);
                    y = ImGuiMd_Row(f, y, default_h, run_n, &left, &right);
                    x = used = left;
                }
                else if (!f.Draw)
                {
                    pending.push_back(run_n);
                    pending_size.push_back(img_size);
                }
                continue;
            }
            const ImGuiMdLink* html_link = (link && link->Width > 0.0f) ? link : NULL;
            if (tex != 0 && html_link)
            {
                // HTML image with a width: placed in the line, next ones follow on the same row while they fit
                const float w = ImMin(html_link->WidthPercent ? (right - left) * html_link->Width / 100.0f : html_link->Width, right - left);
                const float h = img_size.y * w / img_size.x;
                if (x > left && x + w > right)
                    new_row(line_h, run_n);
                if (f.Draw)
                {
                    const ImVec2 img_min(f.Origin.x + sx + x, f.Origin.y + y), img_max(img_min.x + w, img_min.y + h);
                    f.DrawList->AddImage(tex, t.P(img_min), t.P(img_max));
                    if (f.MouseValid && f.Mouse.x >= img_min.x && f.Mouse.x < img_max.x && f.Mouse.y >= img_min.y && f.Mouse.y < img_max.y)
                        f.HoverTip = (html_link->TitleOffset >= 0) ? f.Doc->Pool.Data + html_link->TitleOffset : (run.TextLength > 0 ? p : NULL);
                }
                used = x + w;
                x += w + ImGuiMd_Advance(base_font, ' ') * f.Scale * 1.5f;
                line_h = ImMax(line_h, h);
                f.UsedWidth = ImMax(f.UsedWidth, x);
                content = true;
                continue;
            }
            if (tex != 0)
            {
                const float avail = right - left;
                if (img_size.x > avail)
                {
                    img_size.y *= avail / img_size.x;
                    img_size.x = avail;
                }
                if (x > left)
                    new_row(line_h, run_n);
                if (f.Draw)
                {
                    const ImVec2 img_min(f.Origin.x + left + (avail - img_size.x) * align_k, f.Origin.y + y), img_max(img_min.x + img_size.x, img_min.y + img_size.y);
                    f.DrawList->AddImage(tex, t.P(img_min), t.P(img_max));
                    if (f.MouseValid && f.Mouse.x >= img_min.x && f.Mouse.x < img_max.x && f.Mouse.y >= img_min.y && f.Mouse.y < img_max.y)
                        f.HoverTip = (link->TitleOffset >= 0) ? f.Doc->Pool.Data + link->TitleOffset : (run.TextLength > 0 ? p : NULL);
                }
                f.UsedWidth = ImMax(f.UsedWidth, left + img_size.x);
                used = right;           // The image row is not shifted again
                line_h = img_size.y;
                content = true;
                new_row(line_h, run_n);
                continue;
            }
            // No texture: the alternative text is drawn instead
        }

        while (p < end)
        {
            if (*p == '\n')
            {
                new_row((line_h > 0.0f) ? line_h : size * config.LineSpacing, run_n);
                p++;
                continue;
            }

            // A token is a word followed by its spaces. Only ASCII spaces are break opportunities, so no-break spaces glue words together;
            // East Asian text also breaks between its characters.
            const char* q = ImGuiMd_TokenEnd(p, end);
            const char* r = q;
            while (r < end && *r == ' ')
                r++;
            float word_w = (q > p) ? font->CalcTextSizeA(size, FLT_MAX, 0.0f, p, q).x : 0.0f;
            float space_w = (float)(r - q) * space_advance;

            bool at_start = (x <= left);
            if (at_start && q == p && !f.KeepSpaces)
            {
                p = r;
                continue;
            }
            // A sign that cannot start a row stays after the previous run (bold, link...), even if it goes slightly past the edge
            unsigned int first = 0;
            if (q > p)
                ImTextCharFromUtf8(&first, p, q);
            if (!at_start && x + word_w > right && !ImGuiMd_NoLineStart(first))
            {
                new_row(line_h, run_n);
                at_start = true;
            }
            // The next tokens without a space between them are drawn together as long as they fit, for an even spacing
            while (q > p && q == r && q < end && *q != '\n')
            {
                const char* next = ImGuiMd_TokenEnd(q, end);
                const float next_w = font->CalcTextSizeA(size, FLT_MAX, 0.0f, q, next).x;
                if (x + word_w + next_w > right)
                    break;
                word_w += next_w;
                q = r = next;
                while (r < end && *r == ' ')
                    r++;
                space_w = (float)(r - q) * space_advance;
            }

            // Pieces: normally the whole word, several if it is wider than the row
            const char* s = p;
            while (s < q || s == p)
            {
                const char* e = q;
                float piece_w = word_w;
                if (word_w > right - left && at_start && q > p)
                {
                    e = font->CalcWordWrapPosition(size, s, q, ImMax(right - x, size));	// size = LegacySize * Scale (Dear ImGui 1.92 takes the size, not the scale)
                    if (e <= s)
                        e = s + ImGuiMd_Utf8Len(s, q);
                    piece_w = font->CalcTextSizeA(size, FLT_MAX, 0.0f, s, e).x;
                }
                const float adv = piece_w + (e == q ? space_w : 0.0f);
                line_h = ImMax(line_h, size * config.LineSpacing);

                if (f.Draw && e > s)
                {
                    const ImVec2 pos(f.Origin.x + sx + x, f.Origin.y + y + baseline_dy + size * (config.LineSpacing - 1.0f) * 0.5f);    // Text centered in its row
                    if (flags & ImGuiMdRunFlags_Code)
                        ImGuiMd_Rect(f.DrawList, t, ImVec2(pos.x - f.Px, pos.y), ImVec2(pos.x + adv, pos.y + size), config.Colors.CodeBg, 2.0f * f.Px);
                    const int vtx_begin = f.DrawList->VtxBuffer.Size;
                    ImGuiMd_DrawText(f.DrawList, t, font, size, pos, col, s, e);
                    if (config.TextCallback)
                        config.TextCallback(s, (e == q) ? r : e, font, size * t.Zoom, t.P(pos), f.DrawList->_CmdHeader.ClipRect, config.UserData);
                    if (faux_bold)
                        ImGuiMd_DrawText(f.DrawList, t, font, size, ImVec2(pos.x + size * 0.0375f, pos.y), col, s, e);
                    if (faux_italic)
                        ImGuiMd_Shear(f.DrawList, vtx_begin, t.P(ImVec2(0.0f, pos.y + size * 0.8f)).y, 0.2f);
                    if (flags & ImGuiMdRunFlags_Strike)
                        ImGuiMd_Line(f.DrawList, t, ImVec2(pos.x, pos.y + size * 0.55f), ImVec2(pos.x + piece_w, pos.y + size * 0.55f), col, f.Px);
                    if (is_link)
                    {
                        const bool hover = f.MouseValid && f.Mouse.x >= pos.x && f.Mouse.x < pos.x + piece_w && f.Mouse.y >= pos.y && f.Mouse.y < pos.y + size;
                        if (hover)
                        {
                            f.HoverLink = run.Link;
                            const ImGuiMdLink& link = f.Doc->Links[run.Link];
                            f.HoverTip = f.Doc->Pool.Data + (link.TitleOffset >= 0 ? link.TitleOffset : link.UrlOffset);
                        }
                        // The underline goes on through the space of a link which continues in the same run
                        const float under_w = piece_w + ((e == q && r < end) ? space_w : 0.0f);
                        ImGuiMd_Line(f.DrawList, t, ImVec2(pos.x, pos.y + size * 0.95f), ImVec2(pos.x + under_w, pos.y + size * 0.95f), col, (hover ? 2.0f : 1.0f) * f.Px);
                    }
                }
                if (e > s)
                {
                    if (!content)
                        f.FirstRow = ImVec2(left, y);
                    content = true;
                    used = x + piece_w;
                }
                f.UsedWidth = ImMax(f.UsedWidth, x + piece_w);
                x += adv;
                s = e;
                if (e < q)
                {
                    new_row(line_h, run_n);
                    at_start = true;
                }
                else
                    break;
            }
            p = r;
        }
    }
    end_row();
    // Floating images of the last row: below it, for the next blocks
    for (int n = 0; n < pending.Size; n++)
        ImGuiMd_PlaceFloat(f, pending[n], y + ((line_h > 0.0f) ? line_h : default_h), pending_size[n]);
    if (!content)
        return 0.0f;
    return y + ((line_h > 0.0f) ? line_h : default_h);
}

//-----------------------------------------------------------------------------
// [SECTION] Layout and drawing of blocks
//-----------------------------------------------------------------------------

static const float IMGUI_MD_HEADING_SCALE[6] = { 1.7f, 1.45f, 1.25f, 1.1f, 1.0f, 0.95f };

struct ImGuiMdFrame
{
    ImGuiMdDocument*        Doc;
    const ImGuiMdConfig*    Config;
    ImDrawList*             DrawList;
    ImGuiMdXform            Xform;
    ImVec2                  Origin;             // Layout position of the top-left corner of the document
    float                   Width;
    float                   Base;               // Base font size
    float                   Scale;              // Size of the text relative to the size of the regular font
    float                   Px;                 // Layout units of a pixel of the original design
    ImU32                   TextColor;
    ImVec2                  Mouse;
    bool                    MouseValid;
    int                     HoverLink;
    const char*             HoverTip;
};

static void ImGuiMd_InitFlow(ImGuiMdFlow& flow, const ImGuiMdFrame& fr, bool draw, ImVec2 origin, float wrap_width)
{
    memset(&flow, 0, sizeof(flow));
    flow.Doc = fr.Doc;
    flow.Config = fr.Config;
    flow.DrawList = fr.DrawList;
    flow.Xform = fr.Xform;
    flow.Origin = origin;
    flow.WrapWidth = wrap_width;
    flow.Scale = fr.Scale;
    flow.Px = fr.Px;
    flow.Draw = draw;
    flow.TextColor = fr.TextColor;
    flow.Mouse = fr.Mouse;
    flow.MouseValid = fr.MouseValid;
    flow.HoverLink = -1;
}

// Paragraphs and headings go around the floating images and are aligned
static void ImGuiMd_InitProse(ImGuiMdFlow& flow, const ImGuiMdFrame& fr, const ImGuiMdLeaf& leaf, float indent)
{
    flow.Floats = true;
    flow.DocX = indent;
    flow.DocY = leaf.Y;
    flow.FloatGap = fr.Base * 0.6f;
    flow.Align = fr.Config->Align;
    if (flow.Align != 0)
    {
        flow.RecordShifts = !flow.Draw;
        flow.RowShifts = fr.Doc->RowShifts.Data + leaf.RowStart;
        flow.RowShiftCount = leaf.RowCount;
    }
}

static float ImGuiMd_IndentOf(const ImGuiMdFrame& fr, const ImGuiMdLeaf& leaf)
{
    return leaf.Depth * fr.Config->IndentSpacing;
}

// Lay out (draw = false) or draw (draw = true) the content of a leaf at 'origin'. Returns its height.
static float ImGuiMd_Leaf(ImGuiMdFrame& fr, ImGuiMdLeaf& leaf, bool draw, ImVec2 origin)
{
    const ImGuiMdConfig& config = *fr.Config;
    const ImGuiMdXform& t = fr.Xform;
    const float indent = ImGuiMd_IndentOf(fr, leaf);
    const float wrap = ImMax(fr.Width - indent, 20.0f * fr.Px);
    const ImVec2 pos(origin.x + indent, origin.y);
    ImGuiMdFlow flow;
    if (!draw)
        leaf.RowStart = fr.Doc->RowShifts.Size;

    switch (leaf.Type)
    {
    case ImGuiMdLeafType_Paragraph:
    {
        ImGuiMd_InitFlow(flow, fr, draw, pos, wrap);
        ImGuiMd_InitProse(flow, fr, leaf, indent);
        const float h = ImGuiMd_Flow(flow, leaf.RunStart, leaf.RunCount);
        if (!draw)
        {
            leaf.RowCount = fr.Doc->RowShifts.Size - leaf.RowStart;
            leaf.FirstRow = flow.FirstRow;
        }
        if (flow.HoverLink >= 0)
            fr.HoverLink = flow.HoverLink;
        if (flow.HoverTip)
            fr.HoverTip = flow.HoverTip;
        return h;
    }
    case ImGuiMdLeafType_Heading:
    {
        ImFont* heading_font = config.Fonts.Heading[ImClamp(leaf.Level, 1, 6) - 1];
        ImGuiMd_InitFlow(flow, fr, draw, pos, wrap);
        ImGuiMd_InitProse(flow, fr, leaf, indent);
        flow.ForceFont = heading_font;
        flow.ForceBold = (heading_font == NULL);
        flow.Scale = fr.Scale * (heading_font ? 1.0f : IMGUI_MD_HEADING_SCALE[ImClamp(leaf.Level, 1, 6) - 1]);
        float h = ImGuiMd_Flow(flow, leaf.RunStart, leaf.RunCount);
        if (!draw)
        {
            leaf.RowCount = fr.Doc->RowShifts.Size - leaf.RowStart;
            leaf.FirstRow = flow.FirstRow;
        }
        if (flow.HoverLink >= 0)
            fr.HoverLink = flow.HoverLink;
        if (flow.HoverTip)
            fr.HoverTip = flow.HoverTip;
        if (leaf.Level <= 2)
        {
            if (draw)
                ImGuiMd_Line(fr.DrawList, t, ImVec2(pos.x, pos.y + h + 2.0f * fr.Px), ImVec2(pos.x + wrap, pos.y + h + 2.0f * fr.Px), config.Colors.Rule, fr.Px);
            h += 5.0f * fr.Px;
        }
        return h;
    }
    case ImGuiMdLeafType_Code:
    {
        if (config.CodeBlockCallback && leaf.LangLength > 0 && t.Zoom == 1.0f)
        {
            const float h = config.CodeBlockCallback(fr.Doc->Pool.Data + leaf.LangOffset, fr.Doc->Pool.Data + leaf.CodeOffset, leaf.CodeLength, wrap, draw, pos, config.UserData);
            if (h >= 0.0f)
                return h;
        }
        const float pad = 6.0f * fr.Px;
        ImGuiMd_InitFlow(flow, fr, false, ImVec2(pos.x + pad, pos.y + pad), wrap - 2.0f * pad);
        flow.KeepSpaces = true;
        const float total = ImGuiMd_Flow(flow, leaf.RunStart, leaf.RunCount) + 2.0f * pad;
        if (draw)
        {
            ImGuiMd_Rect(fr.DrawList, t, pos, ImVec2(pos.x + wrap, pos.y + total), config.Colors.CodeBg, 4.0f * fr.Px);
            ImGuiMd_InitFlow(flow, fr, true, ImVec2(pos.x + pad, pos.y + pad), wrap - 2.0f * pad);
            flow.KeepSpaces = true;
            ImGuiMd_Flow(flow, leaf.RunStart, leaf.RunCount);
        }
        return total;
    }
    case ImGuiMdLeafType_HRule:
    {
        const float h = fr.Base * 0.9f;
        if (draw)
            ImGuiMd_Line(fr.DrawList, t, ImVec2(pos.x, pos.y + h * 0.5f), ImVec2(pos.x + wrap, pos.y + h * 0.5f), config.Colors.Rule, 1.5f * fr.Px);
        return h;
    }
    case ImGuiMdLeafType_Table:
    {
        const float pad = 4.0f * fr.Px;
        const int cols = ImMax(leaf.ColCount, 1);
        const float col_w = wrap / (float)cols;
        int rows = 0;
        for (int n = 0; n < leaf.CellCount; n++)
            rows = ImMax(rows, fr.Doc->Cells[leaf.CellStart + n].Row + 1);
        ImVector<float> row_h, row_y;
        row_h.resize(rows);
        row_y.resize(rows + 1);
        for (int n = 0; n < rows; n++)
            row_h[n] = fr.Base + 2.0f * pad;
        for (int n = 0; n < leaf.CellCount; n++)
        {
            const ImGuiMdCell& cell = fr.Doc->Cells[leaf.CellStart + n];
            ImGuiMd_InitFlow(flow, fr, false, ImVec2(0, 0), col_w - 2.0f * pad);
            flow.ForceBold = cell.Header;
            row_h[cell.Row] = ImMax(row_h[cell.Row], ImGuiMd_Flow(flow, cell.RunStart, cell.RunCount) + 2.0f * pad);
        }
        row_y[0] = 0.0f;
        for (int n = 0; n < rows; n++)
            row_y[n + 1] = row_y[n] + row_h[n];
        if (draw)
        {
            for (int n = 0; n < leaf.CellCount; n++)
            {
                const ImGuiMdCell& cell = fr.Doc->Cells[leaf.CellStart + n];
                const ImVec2 cell_pos(pos.x + cell.Col * col_w, pos.y + row_y[cell.Row]);
                if (cell.Header)
                    ImGuiMd_Rect(fr.DrawList, t, cell_pos, ImVec2(cell_pos.x + col_w, cell_pos.y + row_h[cell.Row]), config.Colors.CodeBg);
                // Alignment of the column: measure the widest line, then shift the cell content
                ImGuiMd_InitFlow(flow, fr, false, ImVec2(0, 0), col_w - 2.0f * pad);
                flow.ForceBold = cell.Header;
                ImGuiMd_Flow(flow, cell.RunStart, cell.RunCount);
                float dx = (col_w - 2.0f * pad) - flow.UsedWidth;
                dx = (cell.Align == MD_ALIGN_CENTER) ? dx * 0.5f : (cell.Align == MD_ALIGN_RIGHT) ? dx : 0.0f;
                ImGuiMd_InitFlow(flow, fr, true, ImVec2(cell_pos.x + pad + ImMax(dx, 0.0f), cell_pos.y + pad), col_w - 2.0f * pad);
                flow.ForceBold = cell.Header;
                ImGuiMd_Flow(flow, cell.RunStart, cell.RunCount);
                if (flow.HoverLink >= 0)
                    fr.HoverLink = flow.HoverLink;
                if (flow.HoverTip)
                    fr.HoverTip = flow.HoverTip;
            }
            for (int n = 0; n <= rows; n++)
                ImGuiMd_Line(fr.DrawList, t, ImVec2(pos.x, pos.y + row_y[n]), ImVec2(pos.x + wrap, pos.y + row_y[n]), config.Colors.Rule, fr.Px);
            for (int n = 0; n <= cols; n++)
                ImGuiMd_Line(fr.DrawList, t, ImVec2(pos.x + n * col_w, pos.y), ImVec2(pos.x + n * col_w, pos.y + row_y[rows]), config.Colors.Rule, fr.Px);
        }
        return row_y[rows];
    }
    }
    return 0.0f;
}

static float ImGuiMd_SpaceBefore(const ImGuiMdFrame& fr, const ImGuiMdDocument* doc, int n)
{
    const ImGuiMdLeaf& leaf = doc->Leaves[n];
    if (n == 0 || leaf.Type != ImGuiMdLeafType_Heading)
        return 0.0f;
    return fr.Base * (leaf.Level <= 2 ? 0.8f : 0.5f);
}

static float ImGuiMd_SpaceAfter(const ImGuiMdFrame& fr, const ImGuiMdDocument* doc, int n)
{
    const ImGuiMdLeaf& leaf = doc->Leaves[n];
    if (leaf.Type == ImGuiMdLeafType_Heading)
        return fr.Base * 0.3f;
    if (leaf.Tight && n + 1 < doc->Leaves.Size && doc->Leaves[n + 1].Tight && doc->Leaves[n + 1].Depth >= leaf.Depth)
        return fr.Base * 0.15f;
    return fr.Base * fr.Config->ParagraphSpacing;
}

// Lay out all the leaves for the current width. Heights are cached until the width, the fonts or the settings change.
static void ImGuiMd_UpdateLayout(ImGuiMdFrame& fr)
{
    ImGuiMdDocument* doc = fr.Doc;
    ImGuiMdCacheKey key;
    memset(&key, 0, sizeof(key));
    key.Width = fr.Width;
    key.FontSize = fr.Base;
    key.IndentSpacing = fr.Config->IndentSpacing;
    key.ParagraphSpacing = fr.Config->ParagraphSpacing;
    key.LineSpacing = fr.Config->LineSpacing;
    key.SoftBreakAsNewLine = fr.Config->SoftBreakAsNewLine ? 1 : 0;
    key.Align = fr.Config->Align;
    key.Fonts[0] = fr.Config->Fonts.Regular;
    key.Fonts[1] = fr.Config->Fonts.Bold;
    key.Fonts[2] = fr.Config->Fonts.Italic;
    key.Fonts[3] = fr.Config->Fonts.BoldItalic;
    key.Fonts[4] = fr.Config->Fonts.Code;
    for (int n = 0; n < 6; n++)
        key.Fonts[5 + n] = fr.Config->Fonts.Heading[n];
    if (doc->CacheValid && memcmp(&key, &doc->CacheKey, sizeof(key)) == 0)
        return;

    doc->Floats.resize(0);
    doc->RowShifts.resize(0);
    float y = 0.0f;
    for (int n = 0; n < doc->Leaves.Size; n++)
    {
        ImGuiMdLeaf& leaf = doc->Leaves[n];
        y += ImGuiMd_SpaceBefore(fr, doc, n);
        leaf.Y = y;
        leaf.FirstRow = ImVec2(0.0f, 0.0f);
        leaf.Height = ImGuiMd_Leaf(fr, leaf, false, ImVec2(0.0f, 0.0f));
        // Code blocks, tables and rules do not go around the floating images: they start below those they would cross
        if (leaf.Type == ImGuiMdLeafType_Code || leaf.Type == ImGuiMdLeafType_Table || leaf.Type == ImGuiMdLeafType_HRule)
            for (bool moved = true; moved; )
            {
                moved = false;
                for (const ImGuiMdFloat& fl : doc->Floats)
                    if (leaf.Y < fl.Y + fl.H && fl.Y < leaf.Y + leaf.Height)
                    {
                        leaf.Y = fl.Y + fl.H + fr.Base * 0.3f;
                        moved = true;
                    }
            }
        y = leaf.Y;
        y += leaf.Height + (leaf.Height > 0.0f ? ImGuiMd_SpaceAfter(fr, doc, n) : 0.0f);
    }
    for (const ImGuiMdFloat& fl : doc->Floats)
        y = ImMax(y, fl.Y + fl.H);
    doc->TotalHeight = y;
    doc->CacheKey = key;
    doc->CacheValid = true;
}

// Decorations (highlight, quote bars, list markers) and content of a leaf. Positions in layout coordinates.
static void ImGuiMd_DrawLeaf(ImGuiMdFrame& fr, int n, const ImGuiMdState* state)
{
    ImGuiMdDocument* doc = fr.Doc;
    const ImGuiMdConfig& config = *fr.Config;
    const ImGuiMdXform& t = fr.Xform;
    ImGuiMdLeaf& leaf = doc->Leaves[n];
    const float top = fr.Origin.y + leaf.Y;
    const float indent = ImGuiMd_IndentOf(fr, leaf);
    const float bottom = top + leaf.Height;
    const float px = fr.Px;
    const ImVec2 marker(fr.Origin.x + indent + leaf.FirstRow.x, top + leaf.FirstRow.y);     // Start of the first row of text

    if (state && state->HighlightLine > 0 && leaf.StartLine > 0 && state->HighlightLine >= leaf.StartLine && state->HighlightLine <= leaf.EndLine)
        ImGuiMd_Rect(fr.DrawList, t, ImVec2(fr.Origin.x + indent - 4.0f * px, top - 2.0f * px), ImVec2(fr.Origin.x + fr.Width, bottom + 2.0f * px), config.Colors.HighlightBg, 3.0f * px);

    for (int q = 0; q < leaf.QuoteDepth; q++)
    {
        const float x = fr.Origin.x + q * config.IndentSpacing + config.IndentSpacing * 0.35f;
        // The bar goes on across the spacing when the next block is in the same quote
        float bar_bottom = bottom + 2.0f * px;
        if (n + 1 < doc->Leaves.Size && doc->Leaves[n + 1].QuoteDepth > q)
            bar_bottom = fr.Origin.y + doc->Leaves[n + 1].Y - 2.0f * px;
        ImGuiMd_Rect(fr.DrawList, t, ImVec2(x, top - 2.0f * px), ImVec2(x + 3.0f * px, bar_bottom), config.Colors.QuoteBar);
    }

    if (leaf.MarkerKind == ImGuiMdMarkerKind_Bullet)
    {
        fr.DrawList->AddCircleFilled(t.P(ImVec2(marker.x - fr.Base * 0.6f, marker.y + fr.Base * 0.55f)), fr.Base * 0.14f * t.Zoom, fr.TextColor, 8);
    }
    else if (leaf.MarkerKind == ImGuiMdMarkerKind_Text)
    {
        ImFont* font = config.Fonts.Regular ? config.Fonts.Regular : ImGui::GetFont();
        const float size = font->LegacySize * fr.Scale;
        const char* text = doc->Pool.Data + leaf.MarkerOffset;
        const ImVec2 sz = font->CalcTextSizeA(size, FLT_MAX, 0.0f, text);
        ImGuiMd_DrawText(fr.DrawList, t, font, size, ImVec2(marker.x - sz.x - fr.Base * 0.35f, marker.y), fr.TextColor, text, NULL);
        if (fr.Config->TextCallback)
            fr.Config->TextCallback(text, text + strlen(text), font, size * t.Zoom, t.P(ImVec2(marker.x - sz.x - fr.Base * 0.35f, marker.y)), fr.DrawList->_CmdHeader.ClipRect, fr.Config->UserData);
    }
    ImGuiMd_Leaf(fr, leaf, true, ImVec2(fr.Origin.x, top));
}

// The floating images crossing [y_min, y_max] (layout)
static void ImGuiMd_DrawFloats(ImGuiMdFrame& fr, float y_min, float y_max)
{
    const ImGuiMdConfig& config = *fr.Config;
    if (!config.ImageCallback)
        return;
    for (const ImGuiMdFloat& fl : fr.Doc->Floats)
    {
        const ImVec2 a(fr.Origin.x + fl.X, fr.Origin.y + fl.Y), b(a.x + fl.W, a.y + fl.H);
        if (b.y < y_min || a.y > y_max)
            continue;
        ImVec2 size;
        const ImTextureID tex = config.ImageCallback(fr.Doc->Pool.Data + fr.Doc->Links[fl.Link].UrlOffset, &size, config.UserData);
        if (tex == 0)
            continue;
        fr.DrawList->AddImage(tex, fr.Xform.P(a), fr.Xform.P(b));
        if (fr.MouseValid && fr.Mouse.x >= a.x && fr.Mouse.x < b.x && fr.Mouse.y >= a.y && fr.Mouse.y < b.y)
        {
            const ImGuiMdLink& link = fr.Doc->Links[fl.Link];
            const ImGuiMdRun& run = fr.Doc->Runs[fl.Run];
            fr.HoverTip = (link.TitleOffset >= 0) ? fr.Doc->Pool.Data + link.TitleOffset : (run.TextLength > 0 ? fr.Doc->Pool.Data + run.TextOffset : NULL);
        }
    }
}

// First leaf whose bottom is below y (leaves are sorted by Y)
static int ImGuiMd_FirstLeafBelow(const ImGuiMdFrame& fr, float y)
{
    int lo = 0, hi = fr.Doc->Leaves.Size;
    while (lo < hi)
    {
        const int mid = (lo + hi) / 2;
        if (fr.Origin.y + fr.Doc->Leaves[mid].Y + fr.Doc->Leaves[mid].Height < y)
            lo = mid + 1;
        else
            hi = mid;
    }
    return lo;
}

//-----------------------------------------------------------------------------
// [SECTION] Public API
//-----------------------------------------------------------------------------

ImGuiMdDocument* ImGuiMd::CreateDocument()
{
    return IM_NEW(ImGuiMdDocument)();
}

void ImGuiMd::DestroyDocument(ImGuiMdDocument* doc)
{
    IM_DELETE(doc);
}

void ImGuiMd::SetText(ImGuiMdDocument* doc, const char* text, const char* text_end)
{
    if (text_end == NULL)
        text_end = text + strlen(text);
    if (text_end - text >= 3 && (unsigned char)text[0] == 0xEF && (unsigned char)text[1] == 0xBB && (unsigned char)text[2] == 0xBF)
        text += 3;                                  // Skip the UTF-8 byte order mark
    const int length = (int)(text_end - text);

    doc->Source.resize(0);
    doc->Pool.resize(0);
    doc->Runs.resize(0);
    doc->Links.resize(0);
    doc->Cells.resize(0);
    doc->Leaves.resize(0);
    doc->LineStarts.resize(0);
    doc->NoteLeaves.resize(0);
    doc->NoteTexts.resize(0);
    doc->Floats.resize(0);
    doc->RowShifts.resize(0);
    doc->CacheValid = false;
    doc->TotalHeight = 0.0f;
    if (length <= 0)
        return;

    doc->Source.resize(length);
    memcpy(doc->Source.Data, text, length);
    doc->LineStarts.push_back(0);
    for (int n = 0; n < length; n++)
        if (text[n] == '\n')
            doc->LineStarts.push_back(n + 1);

    ImGuiMdParser parser;
    parser.Doc = doc;
    MD_PARSER md;
    memset(&md, 0, sizeof(md));
    md.abi_version = 0;
    md.flags = MD_DIALECT_GITHUB;
    md.enter_block = ImGuiMd_EnterBlock;
    md.leave_block = ImGuiMd_LeaveBlock;
    md.enter_span = ImGuiMd_EnterSpan;
    md.leave_span = ImGuiMd_LeaveSpan;
    md.text = ImGuiMd_Text;
    md_parse(doc->Source.Data, (MD_SIZE)length, &md, &parser);
    parser.FlushImplicit();
    for (ImGuiMdLink& link : doc->Links)
        if (strncmp(doc->Pool.Data + link.UrlOffset, "#fn:", 4) == 0)
        {
            const int n = atoi(doc->Pool.Data + link.UrlOffset + 4) - 1;
            if (n >= 0 && n < doc->NoteTexts.Size)
                link.TitleOffset = doc->NoteTexts[n];
        }
}

static const ImWchar IMGUI_MD_SYMBOL_RANGES[] = { 0x2190, 0x21FF, 0x2500, 0x257F, 0x2580, 0x259F, 0x25A0, 0x25FF, 0x2600, 0x26FF, 0x2700, 0x27BF, 0 };
static const ImWchar IMGUI_MD_RANGES[] = { 0x0020, 0x00FF, 0x0100, 0x017F, 0x2000, 0x206F, 0x20AC, 0x20AC, 0x2190, 0x21FF, 0x2500, 0x257F, 0x2580, 0x259F, 0x25A0, 0x25FF, 0x2600, 0x26FF, 0x2700, 0x27BF, 0 };

const ImWchar* ImGuiMd::GetGlyphRanges()          { return IMGUI_MD_RANGES; }
const ImWchar* ImGuiMd::GetSymbolGlyphRanges()    { return IMGUI_MD_SYMBOL_RANGES; }

void ImGuiMd::Render(ImGuiMdDocument* doc, const ImGuiMdConfig& config, ImGuiMdState* state)
{
    ImGuiWindow* window = ImGui::GetCurrentWindow();
    if (window->SkipItems)
        return;
    if (state)
        state->ClickedLine = 0;

    ImGuiMdFrame fr;
    fr.Doc = doc;
    fr.Config = &config;
    fr.DrawList = window->DrawList;
    fr.Xform.Base = ImVec2(0.0f, 0.0f);
    fr.Xform.Zoom = 1.0f;
    fr.Origin = ImGui::GetCursorScreenPos();
    fr.Width = ImMax(ImGui::GetContentRegionAvail().x, 50.0f);
    fr.Base = ImGui::GetFontSize();
    fr.Scale = 1.0f;
    fr.Px = 1.0f;
    fr.TextColor = config.Colors.Text ? config.Colors.Text : ImGui::GetColorU32(ImGuiCol_Text);
    fr.Mouse = ImGui::GetIO().MousePos;
    fr.MouseValid = ImGui::IsWindowHovered();
    fr.HoverLink = -1;
    fr.HoverTip = NULL;
    ImGuiMd_UpdateLayout(fr);

    const ImVec2 clip_min = fr.DrawList->GetClipRectMin();
    const ImVec2 clip_max = fr.DrawList->GetClipRectMax();

    // Scroll request
    if (state && state->ScrollToLine > 0)
    {
        int target = -1;
        for (int n = 0; n < doc->Leaves.Size; n++)
            if (doc->Leaves[n].StartLine > 0 && doc->Leaves[n].StartLine <= state->ScrollToLine)
                target = n;
        if (target >= 0)
        {
            const ImGuiMdLeaf& leaf = doc->Leaves[target];
            const float top = fr.Origin.y + leaf.Y;
            if (top < clip_min.y || top + leaf.Height > clip_max.y)
                ImGui::SetScrollFromPosY(top - window->Pos.y + window->Scroll.y, 0.3f);
        }
        state->ScrollToLine = 0;
    }

    const bool clicked = fr.MouseValid && ImGui::IsMouseClicked(0);
    bool link_clicked = false;
    for (int n = ImGuiMd_FirstLeafBelow(fr, clip_min.y); n < doc->Leaves.Size; n++)
    {
        const ImGuiMdLeaf& leaf = doc->Leaves[n];
        const float top = fr.Origin.y + leaf.Y;
        if (top > clip_max.y)
            break;
        const float bottom = top + leaf.Height;
        fr.HoverLink = -1;
        ImGuiMd_DrawLeaf(fr, n, state);
        if (fr.HoverLink >= 0)
        {
            ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            if (clicked && !link_clicked)
            {
                link_clicked = true;
                const char* url = doc->Pool.Data + doc->Links[fr.HoverLink].UrlOffset;
                const int note = strncmp(url, "#fn:", 4) == 0 ? atoi(url + 4) - 1 : -1;
                if (note >= 0 && note < doc->NoteLeaves.Size && doc->NoteLeaves[note] < doc->Leaves.Size)
                    ImGui::SetScrollFromPosY(fr.Origin.y + doc->Leaves[doc->NoteLeaves[note]].Y - window->Pos.y, 0.3f);
                else if (config.LinkCallback)
                    config.LinkCallback(url, config.UserData);
            }
        }
        else if (clicked && state && !link_clicked && fr.Mouse.x >= fr.Origin.x && fr.Mouse.x < fr.Origin.x + fr.Width && fr.Mouse.y >= top - fr.Base * 0.3f && fr.Mouse.y < bottom + fr.Base * 0.3f)
        {
            state->ClickedLine = leaf.StartLine;
        }
    }
    ImGuiMd_DrawFloats(fr, clip_min.y, clip_max.y);
    if (link_clicked && state)
        state->ClickedLine = 0;
    if (config.ShowTooltips && fr.HoverTip && fr.HoverTip[0] && fr.MouseValid)
    {
        ImGui::BeginTooltip();
        ImGui::PushTextWrapPos(ImGui::GetFontSize() * 30.0f);
        ImGui::TextUnformatted(fr.HoverTip);
        ImGui::PopTextWrapPos();
        ImGui::EndTooltip();
    }

    ImGui::Dummy(ImVec2(fr.Width, doc->TotalHeight));
}

float ImGuiMd::RenderCanvas(ImGuiMdDocument* doc, const ImGuiMdConfig& config, const ImGuiMdCanvas& canvas)
{
    ImFont* regular = config.Fonts.Regular ? config.Fonts.Regular : ImGui::GetFont();
    ImGuiMdFrame fr;
    fr.Doc = doc;
    fr.Config = &config;
    fr.DrawList = canvas.DrawList;
    fr.Xform.Base = canvas.Origin;
    fr.Xform.Zoom = canvas.Zoom;
    fr.Origin = ImVec2(0.0f, 0.0f);
    fr.Width = ImMax(canvas.Width, 1.0f);
    fr.Base = canvas.FontSize;
    fr.Scale = canvas.FontSize / regular->LegacySize;
    fr.Px = canvas.FontSize / 16.0f;
    fr.TextColor = canvas.TextColor ? canvas.TextColor : (config.Colors.Text ? config.Colors.Text : IM_COL32_WHITE);
    fr.Mouse = ImVec2(0.0f, 0.0f);
    fr.MouseValid = false;
    fr.HoverLink = -1;
    fr.HoverTip = NULL;
    ImGuiMd_UpdateLayout(fr);
    if (!canvas.DrawList || canvas.Zoom <= 0.0f)
        return doc->TotalHeight;

    // the clip rectangle of the draw list, in layout coordinates
    const ImVec4 clip = canvas.DrawList->_CmdHeader.ClipRect;
    const float y_min = (clip.y - canvas.Origin.y) / canvas.Zoom, y_max = (clip.w - canvas.Origin.y) / canvas.Zoom;
    for (int n = ImGuiMd_FirstLeafBelow(fr, y_min); n < doc->Leaves.Size; n++)
    {
        if (doc->Leaves[n].Y > y_max)
            break;
        ImGuiMd_DrawLeaf(fr, n, NULL);
    }
    ImGuiMd_DrawFloats(fr, y_min, y_max);
    return doc->TotalHeight;
}
