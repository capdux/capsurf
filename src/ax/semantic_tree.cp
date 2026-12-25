// src/ax/semantic_tree.cp
// CapSurf Native AI Semantic Tree Engine
// Projects Arena DOM into a compact, AI-friendly accessibility/semantic tree
// with role derivation, AccName calculation, hidden/generic collapsing,
// cross-frame attachment, iterative text rendering, and compact JSON output.

import { Document, NodeData, NodeType, NodeId, NULL_NODE, containsDisplayNone } from "../dom/dom.cp";
import { ManagedVec, OwnedBytes, ManagedAutoMap } from "cap:col";

fn axAllocEmpty(allocator: std.mem.Allocator): ([]u8)! {
    // Public API returns owned []u8 slices released by caller or SemanticTree.deinit.
    return unsafe { axAllocEmpty(allocator) };
}

fn axDupeBytes(allocator: std.mem.Allocator, s: []const u8): ([]u8)! {
    return unsafe { axDupeBytes(allocator, s) };
}

fn axFreeBytes(allocator: std.mem.Allocator, s: []u8) {
    if (s.len > 0) {
        unsafe { allocator.free(s); }
    }
}

pub struct SemanticNode {
    node_id: u32 = 0;
    backend_node_id: u32 = 0;
    role: []const u8 = "";
    name: []const u8 = "";
    value: []const u8 = "";
    url: []const u8 = "";
    checked: bool? = null;
    disabled: bool = false;
    expanded: bool? = null;
    selected: bool? = null;
    level: u8 = 0;
    required: bool = false;
    invalid: []const u8 = "";
    readonly: bool = false;
    multiselectable: bool = false;
    orientation: []const u8 = "";
    valuenow: []const u8 = "";
    valuemin: []const u8 = "";
    valuemax: []const u8 = "";
    valuetext: []const u8 = "";
    live: []const u8 = "";
    busy: bool = false;
    modal: bool = false;
    description: []const u8 = "";
    pressed: []const u8 = "";
    haspopup: []const u8 = "";
    autocomplete: []const u8 = "";
    placeholder: []const u8 = "";
    owns: ManagedVec<u32>;
    parent_id: u32 = 0;
    child_ids: ManagedVec<u32>;
}

struct RenderStackItem {
    node_id: u32 = 0;
    depth: usize = 0;
}

struct RoleResult {
    role: []const u8 = "generic";
    explicit_role: bool = false;
    is_presentational: bool = false;
    is_named_landmark: bool = false;
}

struct NameResult {
    text: []u8;
    from_title: bool = false;
}

// --- Static helpers (prefixed with ax to avoid module flattening collisions) ---

pub fn axIsLinkRole(role: []const u8): bool {
    return std.mem.eql(u8, role, "link") ||
        std.mem.eql(u8, role, "doc-backlink") ||
        std.mem.eql(u8, role, "doc-biblioref") ||
        std.mem.eql(u8, role, "doc-glossref") ||
        std.mem.eql(u8, role, "doc-noteref");
}

fn axIsAsciiSpace(c: u8): bool {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\x0c';
}

fn axTrimAscii(s: []const u8): []const u8 {
    let start: usize = 0;
    while (start < s.len && axIsAsciiSpace(s[start])) : (start += 1) {}
    let end: usize = s.len;
    while (end > start && axIsAsciiSpace(s[end - 1])) : (end -= 1) {}
    return s[start..end];
}

fn axHasNonWhitespace(s: []const u8): bool {
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        if (!axIsAsciiSpace(s[i])) {
            return true;
        }
    }
    return false;
}

fn axNormalizeWhitespace(allocator: std.mem.Allocator, s: []const u8): ([]u8)! {
    let out = OwnedBytes.init(allocator);
    errdefer out.deinit();
    let in_space: bool = true;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        const c = s[i];
        if (axIsAsciiSpace(c)) {
            if (!in_space) {
                out.appendByte(' ')?;
                in_space = true;
            }
        } else {
            out.appendByte(c)?;
            in_space = false;
        }
    }
    if (out.items.len > 0 && out.items[out.items.len - 1] == ' ') {
        out.truncate(out.len - 1);
    }
    return out.toOwnedSlice();
}

fn axContainsVisibilityHidden(style: []const u8): bool {
    if (style.len < 16) return false;
    let i: usize = 0;
    while (i + 10 <= style.len) : (i += 1) {
        if (std.ascii.eqlIgnoreCase(style[i .. i + 10], "visibility")) {
            let j = i + 10;
            while (j < style.len && axIsAsciiSpace(style[j])) : (j += 1) {}
            if (j < style.len && style[j] == ':') {
                j += 1;
                while (j < style.len && axIsAsciiSpace(style[j])) : (j += 1) {}
                if (j + 6 <= style.len && std.ascii.eqlIgnoreCase(style[j .. j + 6], "hidden")) {
                    const after = j + 6;
                    if (after == style.len || style[after] == ';' || style[after] == '!' || axIsAsciiSpace(style[after])) {
                        return true;
                    }
                }
                if (j + 8 <= style.len && std.ascii.eqlIgnoreCase(style[j .. j + 8], "collapse")) {
                    const after = j + 8;
                    if (after == style.len || style[after] == ';' || style[after] == '!' || axIsAsciiSpace(style[after])) {
                        return true;
                    }
                }
            }
        }
    }
    return false;
}

fn axIsExcludedTag(tag: []const u8): bool {
    return std.ascii.eqlIgnoreCase(tag, "script") ||
        std.ascii.eqlIgnoreCase(tag, "style") ||
        std.ascii.eqlIgnoreCase(tag, "noscript") ||
        std.ascii.eqlIgnoreCase(tag, "template") ||
        std.ascii.eqlIgnoreCase(tag, "head") ||
        std.ascii.eqlIgnoreCase(tag, "meta") ||
        std.ascii.eqlIgnoreCase(tag, "link") ||
        std.ascii.eqlIgnoreCase(tag, "base") ||
        std.ascii.eqlIgnoreCase(tag, "title") ||
        std.ascii.eqlIgnoreCase(tag, "param") ||
        std.ascii.eqlIgnoreCase(tag, "source") ||
        std.ascii.eqlIgnoreCase(tag, "track");
}

fn axIsAriaHidden(node: *const NodeData): bool {
    if (std.ascii.eqlIgnoreCase(node.tag_name, "html") ||
        std.ascii.eqlIgnoreCase(node.tag_name, "body") ||
        std.ascii.eqlIgnoreCase(node.tag_name, "option"))
    {
        return false;
    }
    if (val := node.getAttribute("aria-hidden")) {
        return std.ascii.eqlIgnoreCase(axTrimAscii(val), "true");
    }
    return false;
}

fn axIsHiddenElement(node: *const NodeData): bool {
    if (axIsExcludedTag(node.tag_name)) {
        return true;
    }
    if (std.ascii.eqlIgnoreCase(node.tag_name, "input")) {
        if (t := node.getAttribute("type")) {
            if (std.ascii.eqlIgnoreCase(axTrimAscii(t), "hidden")) {
                return true;
            }
        }
    }
    if (node.hasAttribute("hidden")) {
        return true;
    }
    if (node.hasAttribute("inert")) {
        return true;
    }
    if (axIsAriaHidden(node)) {
        return true;
    }
    if (node.is_display_none) {
        return true;
    }
    if (node.inline_style.len > 0) {
        if (containsDisplayNone(node.inline_style) || axContainsVisibilityHidden(node.inline_style)) {
            return true;
        }
    }
    return false;
}

fn axHasGlobalAriaProperty(node: *const NodeData): bool {
    return node.hasAttribute("aria-atomic") ||
        node.hasAttribute("aria-braillelabel") ||
        node.hasAttribute("aria-brailleroledescription") ||
        node.hasAttribute("aria-busy") ||
        node.hasAttribute("aria-controls") ||
        node.hasAttribute("aria-current") ||
        node.hasAttribute("aria-describedby") ||
        node.hasAttribute("aria-description") ||
        node.hasAttribute("aria-details") ||
        node.hasAttribute("aria-disabled") ||
        node.hasAttribute("aria-dropeffect") ||
        node.hasAttribute("aria-errormessage") ||
        node.hasAttribute("aria-flowto") ||
        node.hasAttribute("aria-grabbed") ||
        node.hasAttribute("aria-haspopup") ||
        node.hasAttribute("aria-hidden") ||
        node.hasAttribute("aria-invalid") ||
        node.hasAttribute("aria-keyshortcuts") ||
        node.hasAttribute("aria-label") ||
        node.hasAttribute("aria-labelledby") ||
        node.hasAttribute("aria-live") ||
        node.hasAttribute("aria-owns") ||
        node.hasAttribute("aria-relevant") ||
        node.hasAttribute("aria-roledescription");
}

fn axIsValidTabIndex(s: []const u8): bool {
    let i: usize = 0;
    while (i < s.len && axIsAsciiSpace(s[i])) : (i += 1) {}
    if (i >= s.len) return false;
    if (s[i] == '+' || s[i] == '-') i += 1;
    if (i >= s.len) return false;
    return s[i] >= '0' && s[i] <= '9';
}

fn axIsFocusable(node: *const NodeData): bool {
    if (node.hasAttribute("disabled")) return false;
    if (std.ascii.eqlIgnoreCase(node.tag_name, "input")) {
        if (t := node.getAttribute("type")) {
            if (std.ascii.eqlIgnoreCase(axTrimAscii(t), "hidden")) return false;
        }
    }
    if (ti := node.getAttribute("tabindex")) {
        if (axIsValidTabIndex(ti)) return true;
    }
    if (ce := node.getAttribute("contenteditable")) {
        const trimmed = axTrimAscii(ce);
        if (trimmed.len == 0 ||
            std.ascii.eqlIgnoreCase(trimmed, "true") ||
            std.ascii.eqlIgnoreCase(trimmed, "plaintext-only"))
        {
            return true;
        }
    }
    if ((std.ascii.eqlIgnoreCase(node.tag_name, "a") || std.ascii.eqlIgnoreCase(node.tag_name, "area")) && node.hasAttribute("href")) {
        return true;
    }
    if (std.ascii.eqlIgnoreCase(node.tag_name, "button") ||
        std.ascii.eqlIgnoreCase(node.tag_name, "input") ||
        std.ascii.eqlIgnoreCase(node.tag_name, "select") ||
        std.ascii.eqlIgnoreCase(node.tag_name, "textarea") ||
        std.ascii.eqlIgnoreCase(node.tag_name, "summary"))
    {
        return true;
    }
    return false;
}

fn axMapAriaRoleToken(tok: []const u8): ([]const u8)? {
    if (std.ascii.eqlIgnoreCase(tok, "alert")) return "alert";
    if (std.ascii.eqlIgnoreCase(tok, "alertdialog")) return "alertdialog";
    if (std.ascii.eqlIgnoreCase(tok, "application")) return "application";
    if (std.ascii.eqlIgnoreCase(tok, "article")) return "article";
    if (std.ascii.eqlIgnoreCase(tok, "banner")) return "banner";
    if (std.ascii.eqlIgnoreCase(tok, "blockquote")) return "blockquote";
    if (std.ascii.eqlIgnoreCase(tok, "button")) return "button";
    if (std.ascii.eqlIgnoreCase(tok, "caption")) return "caption";
    if (std.ascii.eqlIgnoreCase(tok, "cell")) return "cell";
    if (std.ascii.eqlIgnoreCase(tok, "checkbox")) return "checkbox";
    if (std.ascii.eqlIgnoreCase(tok, "code")) return "code";
    if (std.ascii.eqlIgnoreCase(tok, "columnheader")) return "columnheader";
    if (std.ascii.eqlIgnoreCase(tok, "combobox")) return "combobox";
    if (std.ascii.eqlIgnoreCase(tok, "comment")) return "comment";
    if (std.ascii.eqlIgnoreCase(tok, "complementary")) return "complementary";
    if (std.ascii.eqlIgnoreCase(tok, "contentinfo")) return "contentinfo";
    if (std.ascii.eqlIgnoreCase(tok, "definition")) return "definition";
    if (std.ascii.eqlIgnoreCase(tok, "deletion")) return "deletion";
    if (std.ascii.eqlIgnoreCase(tok, "dialog")) return "dialog";
    if (std.ascii.eqlIgnoreCase(tok, "doc-abstract")) return "doc-abstract";
    if (std.ascii.eqlIgnoreCase(tok, "doc-acknowledgments")) return "doc-acknowledgments";
    if (std.ascii.eqlIgnoreCase(tok, "doc-afterword")) return "doc-afterword";
    if (std.ascii.eqlIgnoreCase(tok, "doc-appendix")) return "doc-appendix";
    if (std.ascii.eqlIgnoreCase(tok, "doc-backlink")) return "doc-backlink";
    if (std.ascii.eqlIgnoreCase(tok, "doc-biblioentry")) return "doc-biblioentry";
    if (std.ascii.eqlIgnoreCase(tok, "doc-bibliography")) return "doc-bibliography";
    if (std.ascii.eqlIgnoreCase(tok, "doc-biblioref")) return "doc-biblioref";
    if (std.ascii.eqlIgnoreCase(tok, "doc-chapter")) return "doc-chapter";
    if (std.ascii.eqlIgnoreCase(tok, "doc-colophon")) return "doc-colophon";
    if (std.ascii.eqlIgnoreCase(tok, "doc-conclusion")) return "doc-conclusion";
    if (std.ascii.eqlIgnoreCase(tok, "doc-cover")) return "doc-cover";
    if (std.ascii.eqlIgnoreCase(tok, "doc-credit")) return "doc-credit";
    if (std.ascii.eqlIgnoreCase(tok, "doc-credits")) return "doc-credits";
    if (std.ascii.eqlIgnoreCase(tok, "doc-dedication")) return "doc-dedication";
    if (std.ascii.eqlIgnoreCase(tok, "doc-endnote")) return "doc-endnote";
    if (std.ascii.eqlIgnoreCase(tok, "doc-endnotes")) return "doc-endnotes";
    if (std.ascii.eqlIgnoreCase(tok, "doc-epigraph")) return "doc-epigraph";
    if (std.ascii.eqlIgnoreCase(tok, "doc-epilogue")) return "doc-epilogue";
    if (std.ascii.eqlIgnoreCase(tok, "doc-errata")) return "doc-errata";
    if (std.ascii.eqlIgnoreCase(tok, "doc-example")) return "doc-example";
    if (std.ascii.eqlIgnoreCase(tok, "doc-footnote")) return "doc-footnote";
    if (std.ascii.eqlIgnoreCase(tok, "doc-foreword")) return "doc-foreword";
    if (std.ascii.eqlIgnoreCase(tok, "doc-glossary")) return "doc-glossary";
    if (std.ascii.eqlIgnoreCase(tok, "doc-glossref")) return "doc-glossref";
    if (std.ascii.eqlIgnoreCase(tok, "doc-index")) return "doc-index";
    if (std.ascii.eqlIgnoreCase(tok, "doc-introduction")) return "doc-introduction";
    if (std.ascii.eqlIgnoreCase(tok, "doc-noteref")) return "doc-noteref";
    if (std.ascii.eqlIgnoreCase(tok, "doc-notice")) return "doc-notice";
    if (std.ascii.eqlIgnoreCase(tok, "doc-pagebreak")) return "doc-pagebreak";
    if (std.ascii.eqlIgnoreCase(tok, "doc-pagefooter")) return "doc-pagefooter";
    if (std.ascii.eqlIgnoreCase(tok, "doc-pageheader")) return "doc-pageheader";
    if (std.ascii.eqlIgnoreCase(tok, "doc-pagelist")) return "doc-pagelist";
    if (std.ascii.eqlIgnoreCase(tok, "doc-part")) return "doc-part";
    if (std.ascii.eqlIgnoreCase(tok, "doc-preface")) return "doc-preface";
    if (std.ascii.eqlIgnoreCase(tok, "doc-prologue")) return "doc-prologue";
    if (std.ascii.eqlIgnoreCase(tok, "doc-pullquote")) return "doc-pullquote";
    if (std.ascii.eqlIgnoreCase(tok, "doc-qna")) return "doc-qna";
    if (std.ascii.eqlIgnoreCase(tok, "doc-subtitle")) return "doc-subtitle";
    if (std.ascii.eqlIgnoreCase(tok, "doc-tip")) return "doc-tip";
    if (std.ascii.eqlIgnoreCase(tok, "doc-toc")) return "doc-toc";
    if (std.ascii.eqlIgnoreCase(tok, "document")) return "document";
    if (std.ascii.eqlIgnoreCase(tok, "emphasis")) return "emphasis";
    if (std.ascii.eqlIgnoreCase(tok, "feed")) return "feed";
    if (std.ascii.eqlIgnoreCase(tok, "figure")) return "figure";
    if (std.ascii.eqlIgnoreCase(tok, "form")) return "form";
    if (std.ascii.eqlIgnoreCase(tok, "generic")) return "generic";
    if (std.ascii.eqlIgnoreCase(tok, "graphics-document")) return "graphics-document";
    if (std.ascii.eqlIgnoreCase(tok, "graphics-object")) return "graphics-object";
    if (std.ascii.eqlIgnoreCase(tok, "graphics-symbol")) return "graphics-symbol";
    if (std.ascii.eqlIgnoreCase(tok, "grid")) return "grid";
    if (std.ascii.eqlIgnoreCase(tok, "gridcell")) return "gridcell";
    if (std.ascii.eqlIgnoreCase(tok, "group")) return "group";
    if (std.ascii.eqlIgnoreCase(tok, "heading")) return "heading";
    if (std.ascii.eqlIgnoreCase(tok, "img") || std.ascii.eqlIgnoreCase(tok, "image")) return "img";
    if (std.ascii.eqlIgnoreCase(tok, "insertion")) return "insertion";
    if (std.ascii.eqlIgnoreCase(tok, "link")) return "link";
    if (std.ascii.eqlIgnoreCase(tok, "list") || std.ascii.eqlIgnoreCase(tok, "directory")) return "list";
    if (std.ascii.eqlIgnoreCase(tok, "listbox")) return "listbox";
    if (std.ascii.eqlIgnoreCase(tok, "listitem")) return "listitem";
    if (std.ascii.eqlIgnoreCase(tok, "log")) return "log";
    if (std.ascii.eqlIgnoreCase(tok, "main")) return "main";
    if (std.ascii.eqlIgnoreCase(tok, "mark")) return "mark";
    if (std.ascii.eqlIgnoreCase(tok, "marquee")) return "marquee";
    if (std.ascii.eqlIgnoreCase(tok, "math")) return "math";
    if (std.ascii.eqlIgnoreCase(tok, "menu")) return "menu";
    if (std.ascii.eqlIgnoreCase(tok, "menubar")) return "menubar";
    if (std.ascii.eqlIgnoreCase(tok, "menuitem")) return "menuitem";
    if (std.ascii.eqlIgnoreCase(tok, "menuitemcheckbox")) return "menuitemcheckbox";
    if (std.ascii.eqlIgnoreCase(tok, "menuitemradio")) return "menuitemradio";
    if (std.ascii.eqlIgnoreCase(tok, "meter")) return "meter";
    if (std.ascii.eqlIgnoreCase(tok, "navigation")) return "navigation";
    if (std.ascii.eqlIgnoreCase(tok, "none") || std.ascii.eqlIgnoreCase(tok, "presentation")) return "none";
    if (std.ascii.eqlIgnoreCase(tok, "note")) return "note";
    if (std.ascii.eqlIgnoreCase(tok, "option")) return "option";
    if (std.ascii.eqlIgnoreCase(tok, "paragraph")) return "paragraph";
    if (std.ascii.eqlIgnoreCase(tok, "progressbar")) return "progressbar";
    if (std.ascii.eqlIgnoreCase(tok, "radio")) return "radio";
    if (std.ascii.eqlIgnoreCase(tok, "radiogroup")) return "radiogroup";
    if (std.ascii.eqlIgnoreCase(tok, "region")) return "region";
    if (std.ascii.eqlIgnoreCase(tok, "row")) return "row";
    if (std.ascii.eqlIgnoreCase(tok, "rowgroup")) return "rowgroup";
    if (std.ascii.eqlIgnoreCase(tok, "rowheader")) return "rowheader";
    if (std.ascii.eqlIgnoreCase(tok, "scrollbar")) return "scrollbar";
    if (std.ascii.eqlIgnoreCase(tok, "search")) return "search";
    if (std.ascii.eqlIgnoreCase(tok, "searchbox")) return "searchbox";
    if (std.ascii.eqlIgnoreCase(tok, "sectionfooter")) return "sectionfooter";
    if (std.ascii.eqlIgnoreCase(tok, "sectionheader")) return "sectionheader";
    if (std.ascii.eqlIgnoreCase(tok, "separator")) return "separator";
    if (std.ascii.eqlIgnoreCase(tok, "slider")) return "slider";
    if (std.ascii.eqlIgnoreCase(tok, "spinbutton")) return "spinbutton";
    if (std.ascii.eqlIgnoreCase(tok, "status")) return "status";
    if (std.ascii.eqlIgnoreCase(tok, "strong")) return "strong";
    if (std.ascii.eqlIgnoreCase(tok, "subscript")) return "subscript";
    if (std.ascii.eqlIgnoreCase(tok, "suggestion")) return "suggestion";
    if (std.ascii.eqlIgnoreCase(tok, "superscript")) return "superscript";
    if (std.ascii.eqlIgnoreCase(tok, "switch")) return "switch";
    if (std.ascii.eqlIgnoreCase(tok, "tab")) return "tab";
    if (std.ascii.eqlIgnoreCase(tok, "table")) return "table";
    if (std.ascii.eqlIgnoreCase(tok, "tablist")) return "tablist";
    if (std.ascii.eqlIgnoreCase(tok, "tabpanel")) return "tabpanel";
    if (std.ascii.eqlIgnoreCase(tok, "term")) return "term";
    if (std.ascii.eqlIgnoreCase(tok, "textbox")) return "textbox";
    if (std.ascii.eqlIgnoreCase(tok, "time")) return "time";
    if (std.ascii.eqlIgnoreCase(tok, "timer")) return "timer";
    if (std.ascii.eqlIgnoreCase(tok, "toolbar")) return "toolbar";
    if (std.ascii.eqlIgnoreCase(tok, "tooltip")) return "tooltip";
    if (std.ascii.eqlIgnoreCase(tok, "tree")) return "tree";
    if (std.ascii.eqlIgnoreCase(tok, "treegrid")) return "treegrid";
    if (std.ascii.eqlIgnoreCase(tok, "treeitem")) return "treeitem";
    return null;
}

fn axExplicitRole(node: *const NodeData): ([]const u8)? {
    const raw = node.getAttribute("role") ?? return null;
    let i: usize = 0;
    while (i < raw.len) {
        while (i < raw.len && axIsAsciiSpace(raw[i])) : (i += 1) {}
        const start = i;
        while (i < raw.len && !axIsAsciiSpace(raw[i])) : (i += 1) {}
        if (i > start) {
            const tok = raw[start..i];
            if (mapped := axMapAriaRoleToken(tok)) {
                if (std.mem.eql(u8, mapped, "none") &&
                    !std.ascii.eqlIgnoreCase(node.tag_name, "iframe") &&
                    !std.ascii.eqlIgnoreCase(node.tag_name, "frame") &&
                    (axHasGlobalAriaProperty(node) || axIsFocusable(node)))
                {
                    return null;
                }
                return mapped;
            }
        }
    }
    return null;
}

fn axParseU32(s: []const u8): u32? {
    const trimmed = axTrimAscii(s);
    if (trimmed.len == 0) return null;
    let val: u32 = 0;
    let i: usize = 0;
    while (i < trimmed.len) : (i += 1) {
        const c = trimmed[i];
        if (c < '0' || c > '9') return null;
        val = val *% 10 +% @as(u32, c - '0');
    }
    return val;
}

fn axInputRole(node: *const NodeData): []const u8 {
    const raw_attr = node.getAttribute("type") ?? "text";
    const raw_type = axTrimAscii(raw_attr);
    if (std.ascii.eqlIgnoreCase(raw_type, "checkbox")) return "checkbox";
    if (std.ascii.eqlIgnoreCase(raw_type, "radio")) return "radio";
    if (std.ascii.eqlIgnoreCase(raw_type, "button") ||
        std.ascii.eqlIgnoreCase(raw_type, "submit") ||
        std.ascii.eqlIgnoreCase(raw_type, "reset") ||
        std.ascii.eqlIgnoreCase(raw_type, "image"))
    {
        return "button";
    }
    if (std.ascii.eqlIgnoreCase(raw_type, "number")) return "spinbutton";
    if (std.ascii.eqlIgnoreCase(raw_type, "range")) return "slider";
    if (std.ascii.eqlIgnoreCase(raw_type, "search")) return "searchbox";
    if (std.ascii.eqlIgnoreCase(raw_type, "date") ||
        std.ascii.eqlIgnoreCase(raw_type, "time") ||
        std.ascii.eqlIgnoreCase(raw_type, "datetime-local") ||
        std.ascii.eqlIgnoreCase(raw_type, "week") ||
        std.ascii.eqlIgnoreCase(raw_type, "month"))
    {
        return "combobox";
    }
    if (std.ascii.eqlIgnoreCase(raw_type, "hidden")) return "none";
    if (node.hasAttribute("list")) return "combobox";
    return "textbox";
}

fn axHasSectioningOrLandmarkAncestor(doc: *const Document, node: *const NodeData): bool {
    let curr = node.parent;
    while (curr != NULL_NODE && @as(usize, curr) < doc.nodes.items.len) {
        const anc = &doc.nodes.items[@as(usize, curr)];
        if (anc.node_type == NodeType.Element) {
            const tag = anc.tag_name;
            if (std.ascii.eqlIgnoreCase(tag, "article") ||
                std.ascii.eqlIgnoreCase(tag, "aside") ||
                std.ascii.eqlIgnoreCase(tag, "main") ||
                std.ascii.eqlIgnoreCase(tag, "nav") ||
                std.ascii.eqlIgnoreCase(tag, "section"))
            {
                return true;
            }
        }
        curr = anc.parent;
    }
    return false;
}

fn axIsInGridTable(doc: *const Document, node: *const NodeData): bool {
    let curr = node.parent;
    while (curr != NULL_NODE && @as(usize, curr) < doc.nodes.items.len) {
        const anc = &doc.nodes.items[@as(usize, curr)];
        if (anc.node_type == NodeType.Element) {
            if (std.ascii.eqlIgnoreCase(anc.tag_name, "table")) {
                if (role_attr := anc.getAttribute("role")) {
                    let i: usize = 0;
                    while (i < role_attr.len) {
                        while (i < role_attr.len && axIsAsciiSpace(role_attr[i])) : (i += 1) {}
                        const start = i;
                        while (i < role_attr.len && !axIsAsciiSpace(role_attr[i])) : (i += 1) {}
                        if (i > start) {
                            const tok = role_attr[start..i];
                            if (std.ascii.eqlIgnoreCase(tok, "grid") || std.ascii.eqlIgnoreCase(tok, "treegrid")) {
                                return true;
                            }
                        }
                    }
                }
                return false;
            }
        }
        curr = anc.parent;
    }
    return false;
}

fn axNativeRole(doc: *const Document, node: *const NodeData): []const u8 {
    const tag = node.tag_name;
    if ((std.ascii.eqlIgnoreCase(tag, "a") || std.ascii.eqlIgnoreCase(tag, "area")) && node.hasAttribute("href")) {
        return "link";
    }
    if (std.ascii.eqlIgnoreCase(tag, "html") ||
        std.ascii.eqlIgnoreCase(tag, "body") ||
        std.ascii.eqlIgnoreCase(tag, "div") ||
        std.ascii.eqlIgnoreCase(tag, "span"))
    {
        return "generic";
    }
    if (std.ascii.eqlIgnoreCase(tag, "button") || std.ascii.eqlIgnoreCase(tag, "summary")) return "button";
    if (std.ascii.eqlIgnoreCase(tag, "h1") ||
        std.ascii.eqlIgnoreCase(tag, "h2") ||
        std.ascii.eqlIgnoreCase(tag, "h3") ||
        std.ascii.eqlIgnoreCase(tag, "h4") ||
        std.ascii.eqlIgnoreCase(tag, "h5") ||
        std.ascii.eqlIgnoreCase(tag, "h6"))
    {
        return "heading";
    }
    if (std.ascii.eqlIgnoreCase(tag, "input")) return axInputRole(node);
    if (std.ascii.eqlIgnoreCase(tag, "textarea")) return "textbox";
    if (std.ascii.eqlIgnoreCase(tag, "select")) {
        if (node.hasAttribute("multiple")) return "listbox";
        if (sz_str := node.getAttribute("size")) {
            if (sz := axParseU32(sz_str)) {
                if (sz > 1) return "listbox";
            }
        }
        return "combobox";
    }
    if (std.ascii.eqlIgnoreCase(tag, "option")) return "option";
    if (std.ascii.eqlIgnoreCase(tag, "datalist")) return "listbox";
    if (std.ascii.eqlIgnoreCase(tag, "nav")) return "navigation";
    if (std.ascii.eqlIgnoreCase(tag, "main")) return "main";
    if (std.ascii.eqlIgnoreCase(tag, "search")) return "search";
    if (std.ascii.eqlIgnoreCase(tag, "header")) {
        if (axHasSectioningOrLandmarkAncestor(doc, node)) return "generic";
        return "banner";
    }
    if (std.ascii.eqlIgnoreCase(tag, "footer")) {
        if (axHasSectioningOrLandmarkAncestor(doc, node)) return "generic";
        return "contentinfo";
    }
    if (std.ascii.eqlIgnoreCase(tag, "aside")) return "complementary";
    if (std.ascii.eqlIgnoreCase(tag, "article") || std.ascii.eqlIgnoreCase(tag, "hgroup")) return "article";
    if (std.ascii.eqlIgnoreCase(tag, "section")) return "region";
    if (std.ascii.eqlIgnoreCase(tag, "ul") || std.ascii.eqlIgnoreCase(tag, "ol") || std.ascii.eqlIgnoreCase(tag, "dl")) return "list";
    if (std.ascii.eqlIgnoreCase(tag, "menu")) return "menu";
    if (std.ascii.eqlIgnoreCase(tag, "menuitem")) return "menuitem";
    if (std.ascii.eqlIgnoreCase(tag, "li")) return "listitem";
    if (std.ascii.eqlIgnoreCase(tag, "table")) return "table";
    if (std.ascii.eqlIgnoreCase(tag, "caption") || std.ascii.eqlIgnoreCase(tag, "figcaption")) return "caption";
    if (std.ascii.eqlIgnoreCase(tag, "thead") || std.ascii.eqlIgnoreCase(tag, "tbody") || std.ascii.eqlIgnoreCase(tag, "tfoot")) return "rowgroup";
    if (std.ascii.eqlIgnoreCase(tag, "tr")) return "row";
    if (std.ascii.eqlIgnoreCase(tag, "th")) {
        if (scope := node.getAttribute("scope")) {
            const trimmed_scope = axTrimAscii(scope);
            if (std.ascii.eqlIgnoreCase(trimmed_scope, "row") || std.ascii.eqlIgnoreCase(trimmed_scope, "rowgroup")) {
                return "rowheader";
            }
        }
        return "columnheader";
    }
    if (std.ascii.eqlIgnoreCase(tag, "td")) {
        if (axIsInGridTable(doc, node)) return "gridcell";
        return "cell";
    }
    if (std.ascii.eqlIgnoreCase(tag, "img")) return "img";
    if (std.ascii.eqlIgnoreCase(tag, "svg")) return "graphics-document";
    if (std.ascii.eqlIgnoreCase(tag, "math")) return "math";
    if (std.ascii.eqlIgnoreCase(tag, "form")) return "form";
    if (std.ascii.eqlIgnoreCase(tag, "dialog")) return "dialog";
    if (std.ascii.eqlIgnoreCase(tag, "iframe") || std.ascii.eqlIgnoreCase(tag, "frame")) return "Iframe";
    if (std.ascii.eqlIgnoreCase(tag, "p")) return "paragraph";
    if (std.ascii.eqlIgnoreCase(tag, "blockquote")) return "blockquote";
    if (std.ascii.eqlIgnoreCase(tag, "figure")) return "figure";
    if (std.ascii.eqlIgnoreCase(tag, "fieldset") ||
        std.ascii.eqlIgnoreCase(tag, "details") ||
        std.ascii.eqlIgnoreCase(tag, "optgroup") ||
        std.ascii.eqlIgnoreCase(tag, "address"))
    {
        return "group";
    }
    if (std.ascii.eqlIgnoreCase(tag, "hr")) return "separator";
    if (std.ascii.eqlIgnoreCase(tag, "progress")) return "progressbar";
    if (std.ascii.eqlIgnoreCase(tag, "meter")) return "meter";
    if (std.ascii.eqlIgnoreCase(tag, "output")) return "status";
    if (std.ascii.eqlIgnoreCase(tag, "dt")) return "term";
    if (std.ascii.eqlIgnoreCase(tag, "dd")) return "definition";
    if (std.ascii.eqlIgnoreCase(tag, "code")) return "code";
    if (std.ascii.eqlIgnoreCase(tag, "em")) return "emphasis";
    if (std.ascii.eqlIgnoreCase(tag, "strong")) return "strong";
    if (std.ascii.eqlIgnoreCase(tag, "del") || std.ascii.eqlIgnoreCase(tag, "s")) return "deletion";
    if (std.ascii.eqlIgnoreCase(tag, "ins")) return "insertion";
    if (std.ascii.eqlIgnoreCase(tag, "sub")) return "subscript";
    if (std.ascii.eqlIgnoreCase(tag, "sup")) return "superscript";
    if (std.ascii.eqlIgnoreCase(tag, "time")) return "time";
    if (std.ascii.eqlIgnoreCase(tag, "mark")) return "mark";
    if (std.ascii.eqlIgnoreCase(tag, "marquee")) return "marquee";
    return "generic";
}

fn axResolveRole(doc: *const Document, node: *const NodeData): RoleResult {
    if (explicit := axExplicitRole(node)) {
        if (std.mem.eql(u8, explicit, "none")) {
            return RoleResult{
                role: "none",
                explicit_role: true,
                is_presentational: true,
                is_named_landmark: false,
            };
        }
        const is_explicit_sec = std.mem.eql(u8, explicit, "region") && std.ascii.eqlIgnoreCase(node.tag_name, "section");
        return RoleResult{
            role: explicit,
            explicit_role: true,
            is_presentational: false,
            is_named_landmark: is_explicit_sec,
        };
    }
    const native = axNativeRole(doc, node);
    const is_named = (std.mem.eql(u8, native, "region") && std.ascii.eqlIgnoreCase(node.tag_name, "section")) ||
        (std.mem.eql(u8, native, "form") && std.ascii.eqlIgnoreCase(node.tag_name, "form"));
    return RoleResult{
        role: native,
        explicit_role: false,
        is_presentational: std.mem.eql(u8, native, "none"),
        is_named_landmark: is_named,
    };
}

fn axHeadingLevel(node: *const NodeData, role: []const u8): u8 {
    if (!std.mem.eql(u8, role, "heading")) return 0;
    if (aria_lvl := node.getAttribute("aria-level")) {
        if (v := axParseU32(aria_lvl)) {
            if (v >= 1 && v <= 9) return @intCast(v);
        }
    }
    if (std.ascii.eqlIgnoreCase(node.tag_name, "h1")) return 1;
    if (std.ascii.eqlIgnoreCase(node.tag_name, "h2")) return 2;
    if (std.ascii.eqlIgnoreCase(node.tag_name, "h3")) return 3;
    if (std.ascii.eqlIgnoreCase(node.tag_name, "h4")) return 4;
    if (std.ascii.eqlIgnoreCase(node.tag_name, "h5")) return 5;
    if (std.ascii.eqlIgnoreCase(node.tag_name, "h6")) return 6;
    return 2;
}

fn axNameFromContents(role: []const u8, tag: []const u8): bool {
    if (axIsLinkRole(role)) return true;
    if (std.mem.eql(u8, role, "button") ||
        std.mem.eql(u8, role, "cell") ||
        std.mem.eql(u8, role, "checkbox") ||
        std.mem.eql(u8, role, "columnheader") ||
        std.mem.eql(u8, role, "gridcell") ||
        std.mem.eql(u8, role, "heading") ||
        std.mem.eql(u8, role, "menuitem") ||
        std.mem.eql(u8, role, "menuitemcheckbox") ||
        std.mem.eql(u8, role, "menuitemradio") ||
        std.mem.eql(u8, role, "option") ||
        std.mem.eql(u8, role, "radio") ||
        std.mem.eql(u8, role, "rowheader") ||
        std.mem.eql(u8, role, "switch") ||
        std.mem.eql(u8, role, "tab") ||
        std.mem.eql(u8, role, "tooltip") ||
        std.mem.eql(u8, role, "treeitem") ||
        std.mem.eql(u8, role, "caption"))
    {
        return true;
    }
    return std.ascii.eqlIgnoreCase(tag, "caption") ||
        std.ascii.eqlIgnoreCase(tag, "figcaption") ||
        std.ascii.eqlIgnoreCase(tag, "legend");
}

fn axIsLabelableTag(tag: []const u8): bool {
    return std.ascii.eqlIgnoreCase(tag, "input") ||
        std.ascii.eqlIgnoreCase(tag, "textarea") ||
        std.ascii.eqlIgnoreCase(tag, "select") ||
        std.ascii.eqlIgnoreCase(tag, "button") ||
        std.ascii.eqlIgnoreCase(tag, "meter") ||
        std.ascii.eqlIgnoreCase(tag, "output") ||
        std.ascii.eqlIgnoreCase(tag, "progress");
}

fn axIsButtonInput(node: *const NodeData): bool {
    if (!std.ascii.eqlIgnoreCase(node.tag_name, "input")) return false;
    if (t := node.getAttribute("type")) {
        const trimmed = axTrimAscii(t);
        return std.ascii.eqlIgnoreCase(trimmed, "button") ||
            std.ascii.eqlIgnoreCase(trimmed, "submit") ||
            std.ascii.eqlIgnoreCase(trimmed, "reset") ||
            std.ascii.eqlIgnoreCase(trimmed, "image");
    }
    return false;
}

fn axCollectVisibleText(
    allocator: std.mem.Allocator,
    doc: *const Document,
    root_id: NodeId,
    skip_nid: NodeId,
    include_hidden_root: bool,
    out: *OwnedBytes,
    depth: u32,
)! {
    if (depth > 64 || root_id == NULL_NODE || @as(usize, root_id) >= doc.nodes.items.len) return;
    if (root_id == skip_nid) return;
    const node = &doc.nodes.items[@as(usize, root_id)];
    if (node.node_type == NodeType.Text) {
        if (node.text_content.len > 0) {
            if (out.items.len > 0 && !axIsAsciiSpace(out.items[out.items.len - 1]) && !axIsAsciiSpace(node.text_content[0])) {
                out.appendByte(' ')?;
            }
            out.appendSlice(node.text_content)?;
        }
        return;
    }
    if (node.node_type == NodeType.Element) {
        if (!include_hidden_root && axIsHiddenElement(node)) return;
        if (std.ascii.eqlIgnoreCase(node.tag_name, "img")) {
            if (alt := node.getAttribute("alt")) {
                const t = axTrimAscii(alt);
                if (t.len > 0) {
                    if (out.items.len > 0 && !axIsAsciiSpace(out.items[out.items.len - 1])) {
                        out.appendByte(' ')?;
                    }
                    out.appendSlice(t)?;
                }
            }
            return;
        }
        let child = node.first_child;
        while (child != NULL_NODE && @as(usize, child) < doc.nodes.items.len) {
            axCollectVisibleText(allocator, doc, child, skip_nid, false, out, depth + 1)?;
            child = doc.nodes.items[@as(usize, child)].next_sibling;
        }
    }
}

fn axFindDocumentTitle(allocator: std.mem.Allocator, doc: *const Document): ([]u8)! {
    let i: usize = 1;
    while (i < doc.nodes.items.len) : (i += 1) {
        const node = &doc.nodes.items[i];
        if (node.node_type == NodeType.Element && std.ascii.eqlIgnoreCase(node.tag_name, "title")) {
            let buf = OwnedBytes.init(allocator);
            defer buf.deinit();
            let child = node.first_child;
            while (child != NULL_NODE && @as(usize, child) < doc.nodes.items.len) {
                const cn = &doc.nodes.items[@as(usize, child)];
                if (cn.node_type == NodeType.Text && cn.text_content.len > 0) {
                    buf.appendSlice(cn.text_content)?;
                }
                child = cn.next_sibling;
            }
            return axNormalizeWhitespace(allocator, buf.items);
        }
    }
    return axAllocEmpty(allocator);
}

fn axComputeLabelText(allocator: std.mem.Allocator, doc: *const Document, nid: NodeId, node: *const NodeData): ([]u8)! {
    let buf = OwnedBytes.init(allocator);
    defer buf.deinit();

    // 1. <label for="id">
    if (node.id_attr.len > 0) {
        let i: usize = 1;
        while (i < doc.nodes.items.len) : (i += 1) {
            const cand = &doc.nodes.items[i];
            if (cand.node_type == NodeType.Element && std.ascii.eqlIgnoreCase(cand.tag_name, "label")) {
                if (axIsHiddenElement(cand)) continue;
                if (for_val := cand.getAttribute("for")) {
                    if (std.mem.eql(u8, for_val, node.id_attr)) {
                        axCollectVisibleText(allocator, doc, @intCast(i), nid, false, &buf, 0)?;
                    }
                }
            }
        }
        if (axHasNonWhitespace(buf.items)) {
            return axNormalizeWhitespace(allocator, buf.items);
        }
    }

    // 2. Ancestor <label>
    let curr = node.parent;
    while (curr != NULL_NODE && @as(usize, curr) < doc.nodes.items.len) {
        const anc = &doc.nodes.items[@as(usize, curr)];
        if (anc.node_type == NodeType.Element && std.ascii.eqlIgnoreCase(anc.tag_name, "label")) {
            let matches_for = true;
            if (for_val := anc.getAttribute("for")) {
                if (for_val.len > 0 && !std.mem.eql(u8, for_val, node.id_attr)) {
                    matches_for = false;
                }
            }
            if (matches_for) {
                axCollectVisibleText(allocator, doc, curr, nid, false, &buf, 0)?;
                if (axHasNonWhitespace(buf.items)) {
                    return axNormalizeWhitespace(allocator, buf.items);
                }
            }
            break;
        }
        curr = anc.parent;
    }

    return axAllocEmpty(allocator);
}

fn axResolveIdRefListText(allocator: std.mem.Allocator, doc: *const Document, id_list: []const u8): ([]u8)! {
    let buf = OwnedBytes.init(allocator);
    defer buf.deinit();
    let i: usize = 0;
    while (i < id_list.len) {
        while (i < id_list.len && axIsAsciiSpace(id_list[i])) : (i += 1) {}
        const start = i;
        while (i < id_list.len && !axIsAsciiSpace(id_list[i])) : (i += 1) {}
        if (i > start) {
            const ref_id = id_list[start..i];
            const target = doc.getElementById(ref_id);
            if (target != NULL_NODE && @as(usize, target) < doc.nodes.items.len) {
                const tnode = &doc.nodes.items[@as(usize, target)];
                if (buf.items.len > 0) {
                    buf.appendByte(' ')?;
                }
                if (tal := tnode.getAttribute("aria-label")) {
                    const trimmed_tal = axTrimAscii(tal);
                    if (trimmed_tal.len > 0) {
                        buf.appendSlice(trimmed_tal)?;
                        continue;
                    }
                }
                axCollectVisibleText(allocator, doc, target, NULL_NODE, true, &buf, 0)?;
            }
        }
    }
    return axNormalizeWhitespace(allocator, buf.items);
}

fn axDirectChildTagText(allocator: std.mem.Allocator, doc: *const Document, node: *const NodeData, child_tag: []const u8): ([]u8)! {
    let child = node.first_child;
    while (child != NULL_NODE && @as(usize, child) < doc.nodes.items.len) {
        const cn = &doc.nodes.items[@as(usize, child)];
        if (cn.node_type == NodeType.Element && std.ascii.eqlIgnoreCase(cn.tag_name, child_tag)) {
            if (!axIsHiddenElement(cn)) {
                let buf = OwnedBytes.init(allocator);
                defer buf.deinit();
                axCollectVisibleText(allocator, doc, child, NULL_NODE, false, &buf, 0)?;
                return axNormalizeWhitespace(allocator, buf.items);
            }
        }
        child = cn.next_sibling;
    }
    return axAllocEmpty(allocator);
}

fn axComputeName(
    allocator: std.mem.Allocator,
    doc: *const Document,
    nid: NodeId,
    node: *const NodeData,
    role: []const u8,
): NameResult! {
    // 1. aria-label
    if (al := node.getAttribute("aria-label")) {
        const norm = axNormalizeWhitespace(allocator, al)?;
        if (norm.len > 0) return NameResult{ text: norm, from_title: false };
        axFreeBytes(allocator, norm);
    }

    // 2. aria-labelledby (multi-ID space-separated lookup by id)
    if (alb := node.getAttribute("aria-labelledby")) {
        const norm = axResolveIdRefListText(allocator, doc, alb)?;
        if (norm.len > 0) return NameResult{ text: norm, from_title: false };
        axFreeBytes(allocator, norm);
    }

    // 3. <label for=...> / ancestor <label>
    if (axIsLabelableTag(node.tag_name)) {
        const lbl = axComputeLabelText(allocator, doc, nid, node)?;
        if (lbl.len > 0) return NameResult{ text: lbl, from_title: false };
        axFreeBytes(allocator, lbl);
    }

    // 3b. Native container naming: <fieldset>/<legend>, <figure>/<figcaption>, <table>/<caption>
    if (std.ascii.eqlIgnoreCase(node.tag_name, "fieldset")) {
        const leg = axDirectChildTagText(allocator, doc, node, "legend")?;
        if (leg.len > 0) return NameResult{ text: leg, from_title: false };
        axFreeBytes(allocator, leg);
    }
    if (std.ascii.eqlIgnoreCase(node.tag_name, "figure")) {
        const fc = axDirectChildTagText(allocator, doc, node, "figcaption")?;
        if (fc.len > 0) return NameResult{ text: fc, from_title: false };
        axFreeBytes(allocator, fc);
    }
    if (std.ascii.eqlIgnoreCase(node.tag_name, "table")) {
        const cap = axDirectChildTagText(allocator, doc, node, "caption")?;
        if (cap.len > 0) return NameResult{ text: cap, from_title: false };
        axFreeBytes(allocator, cap);
    }

    // 4. alt (img / area / input[type=image])
    if (std.ascii.eqlIgnoreCase(node.tag_name, "img") ||
        std.ascii.eqlIgnoreCase(node.tag_name, "area") ||
        std.ascii.eqlIgnoreCase(node.tag_name, "input"))
    {
        if (alt := node.getAttribute("alt")) {
            const norm = axNormalizeWhitespace(allocator, alt)?;
            if (norm.len > 0) return NameResult{ text: norm, from_title: false };
            axFreeBytes(allocator, norm);
        }
    }

    // 4b. input[type=button|submit|reset] value / default label
    if (axIsButtonInput(node)) {
        if (val := node.getAttribute("value")) {
            const norm = axNormalizeWhitespace(allocator, val)?;
            if (norm.len > 0) return NameResult{ text: norm, from_title: false };
            axFreeBytes(allocator, norm);
        }
        if (t := node.getAttribute("type")) {
            const trimmed = axTrimAscii(t);
            if (std.ascii.eqlIgnoreCase(trimmed, "submit")) {
                const dup = axDupeBytes(allocator, "Submit")?;
                return NameResult{ text: dup, from_title: false };
            }
            if (std.ascii.eqlIgnoreCase(trimmed, "reset")) {
                const dup = axDupeBytes(allocator, "Reset")?;
                return NameResult{ text: dup, from_title: false };
            }
        }
    }

    // 5. placeholder / title
    if (ph := node.getAttribute("placeholder")) {
        const norm = axNormalizeWhitespace(allocator, ph)?;
        if (norm.len > 0) return NameResult{ text: norm, from_title: false };
        axFreeBytes(allocator, norm);
    }
    if (ttl := node.getAttribute("title")) {
        const norm = axNormalizeWhitespace(allocator, ttl)?;
        if (norm.len > 0) return NameResult{ text: norm, from_title: true };
        axFreeBytes(allocator, norm);
    }

    // 6. descendant visible text (for nameFrom: contents roles)
    if (axNameFromContents(role, node.tag_name)) {
        let buf = OwnedBytes.init(allocator);
        defer buf.deinit();
        let child = node.first_child;
        while (child != NULL_NODE && @as(usize, child) < doc.nodes.items.len) {
            axCollectVisibleText(allocator, doc, child, NULL_NODE, false, &buf, 0)?;
            child = doc.nodes.items[@as(usize, child)].next_sibling;
        }
        const norm = axNormalizeWhitespace(allocator, buf.items)?;
        if (norm.len > 0) return NameResult{ text: norm, from_title: false };
        axFreeBytes(allocator, norm);
    }

    const empty_buf = axAllocEmpty(allocator)?;
    return NameResult{ text: empty_buf, from_title: false };
}

fn axComputeDescription(
    allocator: std.mem.Allocator,
    doc: *const Document,
    node: *const NodeData,
    name_from_title: bool,
): ([]u8)! {
    // 1. aria-describedby (multi-ID space-separated)
    if (adb := node.getAttribute("aria-describedby")) {
        const norm = axResolveIdRefListText(allocator, doc, adb)?;
        if (norm.len > 0) return norm;
        axFreeBytes(allocator, norm);
    }

    // 2. aria-description
    if (adesc := node.getAttribute("aria-description")) {
        const norm = axNormalizeWhitespace(allocator, adesc)?;
        if (norm.len > 0) return norm;
        axFreeBytes(allocator, norm);
    }

    // 3. title fallback (only if title was not already consumed as accessible name)
    if (!name_from_title) {
        if (ttl := node.getAttribute("title")) {
            const norm = axNormalizeWhitespace(allocator, ttl)?;
            if (norm.len > 0) return norm;
            axFreeBytes(allocator, norm);
        }
    }

    return axAllocEmpty(allocator);
}

fn axComputeValue(allocator: std.mem.Allocator, doc: *const Document, node: *const NodeData): ([]u8)! {
    if (std.ascii.eqlIgnoreCase(node.tag_name, "input")) {
        if (axIsButtonInput(node)) {
            return axAllocEmpty(allocator);
        }
        if (t := node.getAttribute("type")) {
            const trimmed = axTrimAscii(t);
            if (std.ascii.eqlIgnoreCase(trimmed, "checkbox") || std.ascii.eqlIgnoreCase(trimmed, "radio")) {
                return axAllocEmpty(allocator);
            }
        }
        if (val := node.getAttribute("value")) {
            return axDupeBytes(allocator, val);
        }
        return axAllocEmpty(allocator);
    }
    if (std.ascii.eqlIgnoreCase(node.tag_name, "textarea")) {
        if (val := node.getAttribute("value")) {
            if (val.len > 0) return axDupeBytes(allocator, val);
        }
        let buf = OwnedBytes.init(allocator);
        defer buf.deinit();
        let child = node.first_child;
        while (child != NULL_NODE && @as(usize, child) < doc.nodes.items.len) {
            const cn = &doc.nodes.items[@as(usize, child)];
            if (cn.node_type == NodeType.Text && cn.text_content.len > 0) {
                buf.appendSlice(cn.text_content)?;
            }
            child = cn.next_sibling;
        }
        return buf.toOwnedSlice();
    }
    if (std.ascii.eqlIgnoreCase(node.tag_name, "select")) {
        let first_text: ([]u8)? = null;
        defer if (ft := first_text) axFreeBytes(allocator, ft);
        let child = node.first_child;
        while (child != NULL_NODE && @as(usize, child) < doc.nodes.items.len) {
            const cn = &doc.nodes.items[@as(usize, child)];
            if (cn.node_type == NodeType.Element && std.ascii.eqlIgnoreCase(cn.tag_name, "option")) {
                let obuf = OwnedBytes.init(allocator);
                defer obuf.deinit();
                axCollectVisibleText(allocator, doc, child, NULL_NODE, false, &obuf, 0)?;
                const opt_text = axNormalizeWhitespace(allocator, obuf.items)?;
                if (cn.hasAttribute("selected")) {
                    return opt_text;
                }
                if (first_text == null) {
                    first_text = opt_text;
                } else {
                    axFreeBytes(allocator, opt_text);
                }
            }
            child = cn.next_sibling;
        }
        if (ft := first_text) {
            const copy = axDupeBytes(allocator, ft)?;
            return copy;
        }
    }
    if (av := node.getAttribute("aria-valuetext")) {
        if (av.len > 0) return axDupeBytes(allocator, av);
    }
    if (an := node.getAttribute("aria-valuenow")) {
        if (an.len > 0) return axDupeBytes(allocator, an);
    }
    return axAllocEmpty(allocator);
}

fn axComputeChecked(node: *const NodeData, role: []const u8): bool? {
    if (ac := node.getAttribute("aria-checked")) {
        const t = axTrimAscii(ac);
        if (std.ascii.eqlIgnoreCase(t, "true")) return true;
        if (std.ascii.eqlIgnoreCase(t, "false")) return false;
    }
    if (std.ascii.eqlIgnoreCase(node.tag_name, "input")) {
        if (t := node.getAttribute("type")) {
            const trimmed = axTrimAscii(t);
            if (std.ascii.eqlIgnoreCase(trimmed, "checkbox") || std.ascii.eqlIgnoreCase(trimmed, "radio")) {
                return node.hasAttribute("checked");
            }
        }
    }
    if (std.mem.eql(u8, role, "checkbox") ||
        std.mem.eql(u8, role, "radio") ||
        std.mem.eql(u8, role, "switch"))
    {
        return node.hasAttribute("checked");
    }
    return null;
}

fn axComputeDisabled(node: *const NodeData): bool {
    if (node.hasAttribute("disabled")) return true;
    if (ad := node.getAttribute("aria-disabled")) {
        if (std.ascii.eqlIgnoreCase(axTrimAscii(ad), "true")) return true;
    }
    return false;
}

fn axComputeExpanded(doc: *const Document, node: *const NodeData): bool? {
    if (ae := node.getAttribute("aria-expanded")) {
        const t = axTrimAscii(ae);
        if (std.ascii.eqlIgnoreCase(t, "true")) return true;
        if (std.ascii.eqlIgnoreCase(t, "false")) return false;
    }
    if (std.ascii.eqlIgnoreCase(node.tag_name, "details")) {
        return node.hasAttribute("open");
    }
    if (std.ascii.eqlIgnoreCase(node.tag_name, "summary")) {
        if (node.parent != NULL_NODE && @as(usize, node.parent) < doc.nodes.items.len) {
            const pnode = &doc.nodes.items[@as(usize, node.parent)];
            if (pnode.node_type == NodeType.Element && std.ascii.eqlIgnoreCase(pnode.tag_name, "details")) {
                return pnode.hasAttribute("open");
            }
        }
    }
    return null;
}

fn axComputeSelected(node: *const NodeData): bool? {
    if (as_val := node.getAttribute("aria-selected")) {
        const t = axTrimAscii(as_val);
        if (std.ascii.eqlIgnoreCase(t, "true")) return true;
        if (std.ascii.eqlIgnoreCase(t, "false")) return false;
    }
    if (std.ascii.eqlIgnoreCase(node.tag_name, "option")) {
        return node.hasAttribute("selected");
    }
    return null;
}

fn axComputeRequired(node: *const NodeData): bool {
    if (ar := node.getAttribute("aria-required")) {
        const t = axTrimAscii(ar);
        if (std.ascii.eqlIgnoreCase(t, "true")) return true;
        if (std.ascii.eqlIgnoreCase(t, "false")) return false;
    }
    return node.hasAttribute("required");
}

fn axComputeInvalid(node: *const NodeData): []const u8 {
    if (ai := node.getAttribute("aria-invalid")) {
        const t = axTrimAscii(ai);
        if (std.ascii.eqlIgnoreCase(t, "true")) return "true";
        if (std.ascii.eqlIgnoreCase(t, "grammar")) return "grammar";
        if (std.ascii.eqlIgnoreCase(t, "spelling")) return "spelling";
    }
    return "";
}

fn axComputeReadonly(node: *const NodeData): bool {
    if (ar := node.getAttribute("aria-readonly")) {
        const t = axTrimAscii(ar);
        if (std.ascii.eqlIgnoreCase(t, "true")) return true;
        if (std.ascii.eqlIgnoreCase(t, "false")) return false;
    }
    return node.hasAttribute("readonly");
}

fn axComputeMultiselectable(node: *const NodeData): bool {
    if (am := node.getAttribute("aria-multiselectable")) {
        const t = axTrimAscii(am);
        if (std.ascii.eqlIgnoreCase(t, "true")) return true;
        if (std.ascii.eqlIgnoreCase(t, "false")) return false;
    }
    if (std.ascii.eqlIgnoreCase(node.tag_name, "select")) {
        return node.hasAttribute("multiple");
    }
    return false;
}

fn axComputeOrientation(node: *const NodeData): []const u8 {
    if (ao := node.getAttribute("aria-orientation")) {
        const t = axTrimAscii(ao);
        if (std.ascii.eqlIgnoreCase(t, "horizontal")) return "horizontal";
        if (std.ascii.eqlIgnoreCase(t, "vertical")) return "vertical";
    }
    if (std.ascii.eqlIgnoreCase(node.tag_name, "hr")) return "horizontal";
    if (std.ascii.eqlIgnoreCase(node.tag_name, "input")) {
        if (tp := node.getAttribute("type")) {
            if (std.ascii.eqlIgnoreCase(axTrimAscii(tp), "range")) return "horizontal";
        }
    }
    return "";
}

fn axIsRangeValueElement(node: *const NodeData): bool {
    if (std.ascii.eqlIgnoreCase(node.tag_name, "progress") ||
        std.ascii.eqlIgnoreCase(node.tag_name, "meter"))
    {
        return true;
    }
    if (std.ascii.eqlIgnoreCase(node.tag_name, "input")) {
        if (tp := node.getAttribute("type")) {
            const trimmed = axTrimAscii(tp);
            if (std.ascii.eqlIgnoreCase(trimmed, "range") || std.ascii.eqlIgnoreCase(trimmed, "number")) {
                return true;
            }
        }
    }
    return false;
}

fn axComputeValueNow(allocator: std.mem.Allocator, node: *const NodeData): ([]u8)! {
    if (v := node.getAttribute("aria-valuenow")) {
        const t = axTrimAscii(v);
        if (t.len > 0) return axDupeBytes(allocator, t);
    }
    if (axIsRangeValueElement(node)) {
        if (v := node.getAttribute("value")) {
            const t = axTrimAscii(v);
            if (t.len > 0) return axDupeBytes(allocator, t);
        }
    }
    return axAllocEmpty(allocator);
}

fn axComputeValueMin(allocator: std.mem.Allocator, node: *const NodeData): ([]u8)! {
    if (v := node.getAttribute("aria-valuemin")) {
        const t = axTrimAscii(v);
        if (t.len > 0) return axDupeBytes(allocator, t);
    }
    if (std.ascii.eqlIgnoreCase(node.tag_name, "progress")) {
        if (node.hasAttribute("value") || node.hasAttribute("max")) return axDupeBytes(allocator, "0");
    }
    if (axIsRangeValueElement(node)) {
        if (v := node.getAttribute("min")) {
            const t = axTrimAscii(v);
            if (t.len > 0) return axDupeBytes(allocator, t);
        }
    }
    return axAllocEmpty(allocator);
}

fn axComputeValueMax(allocator: std.mem.Allocator, node: *const NodeData): ([]u8)! {
    if (v := node.getAttribute("aria-valuemax")) {
        const t = axTrimAscii(v);
        if (t.len > 0) return axDupeBytes(allocator, t);
    }
    if (axIsRangeValueElement(node)) {
        if (v := node.getAttribute("max")) {
            const t = axTrimAscii(v);
            if (t.len > 0) return axDupeBytes(allocator, t);
        }
    }
    if (std.ascii.eqlIgnoreCase(node.tag_name, "progress") && node.hasAttribute("value")) {
        return axDupeBytes(allocator, "1");
    }
    return axAllocEmpty(allocator);
}

fn axComputeValueText(allocator: std.mem.Allocator, node: *const NodeData): ([]u8)! {
    if (v := node.getAttribute("aria-valuetext")) {
        const t = axTrimAscii(v);
        if (t.len > 0) return axDupeBytes(allocator, t);
    }
    return axAllocEmpty(allocator);
}

fn axComputeLive(node: *const NodeData, role: []const u8): []const u8 {
    if (al := node.getAttribute("aria-live")) {
        const t = axTrimAscii(al);
        if (std.ascii.eqlIgnoreCase(t, "off")) return "off";
        if (std.ascii.eqlIgnoreCase(t, "polite")) return "polite";
        if (std.ascii.eqlIgnoreCase(t, "assertive")) return "assertive";
    }
    if (std.mem.eql(u8, role, "alert")) return "assertive";
    if (std.mem.eql(u8, role, "status") || std.mem.eql(u8, role, "log")) return "polite";
    return "";
}

fn axComputeBusy(node: *const NodeData): bool {
    if (ab := node.getAttribute("aria-busy")) {
        return std.ascii.eqlIgnoreCase(axTrimAscii(ab), "true");
    }
    return false;
}

fn axComputeModal(node: *const NodeData): bool {
    if (am := node.getAttribute("aria-modal")) {
        return std.ascii.eqlIgnoreCase(axTrimAscii(am), "true");
    }
    return false;
}

fn axComputePressed(node: *const NodeData): []const u8 {
    if (ap := node.getAttribute("aria-pressed")) {
        const t = axTrimAscii(ap);
        if (std.ascii.eqlIgnoreCase(t, "true")) return "true";
        if (std.ascii.eqlIgnoreCase(t, "false")) return "false";
        if (std.ascii.eqlIgnoreCase(t, "mixed")) return "mixed";
    }
    return "";
}

fn axComputeHasPopup(node: *const NodeData): []const u8 {
    if (ah := node.getAttribute("aria-haspopup")) {
        const t = axTrimAscii(ah);
        if (std.ascii.eqlIgnoreCase(t, "true")) return "true";
        if (std.ascii.eqlIgnoreCase(t, "menu")) return "menu";
        if (std.ascii.eqlIgnoreCase(t, "listbox")) return "listbox";
        if (std.ascii.eqlIgnoreCase(t, "tree")) return "tree";
        if (std.ascii.eqlIgnoreCase(t, "grid")) return "grid";
        if (std.ascii.eqlIgnoreCase(t, "dialog")) return "dialog";
    }
    if (std.ascii.eqlIgnoreCase(node.tag_name, "select")) {
        return "menu";
    }
    return "";
}

fn axComputeAutocomplete(allocator: std.mem.Allocator, node: *const NodeData): ([]u8)! {
    if (aa := node.getAttribute("aria-autocomplete")) {
        const t = axTrimAscii(aa);
        if (std.ascii.eqlIgnoreCase(t, "inline")) return axDupeBytes(allocator, "inline");
        if (std.ascii.eqlIgnoreCase(t, "list")) return axDupeBytes(allocator, "list");
        if (std.ascii.eqlIgnoreCase(t, "both")) return axDupeBytes(allocator, "both");
    }
    if (ac := node.getAttribute("autocomplete")) {
        const t = axTrimAscii(ac);
        if (t.len > 0 && !std.ascii.eqlIgnoreCase(t, "off")) return axDupeBytes(allocator, t);
    }
    return axAllocEmpty(allocator);
}

fn axComputePlaceholder(allocator: std.mem.Allocator, node: *const NodeData): ([]u8)! {
    if (ap := node.getAttribute("aria-placeholder")) {
        const t = axTrimAscii(ap);
        if (t.len > 0) return axDupeBytes(allocator, t);
    }
    if (ph := node.getAttribute("placeholder")) {
        const t = axTrimAscii(ph);
        if (t.len > 0) return axDupeBytes(allocator, t);
    }
    return axAllocEmpty(allocator);
}

fn axAppendJsonEscaped(allocator: std.mem.Allocator, out: *OwnedBytes, s: []const u8)! {
    out.appendByte('"')?;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        const c = s[i];
        if (c == '"') {
            out.appendSlice("\\\"")?;
        } else if (c == '\\') {
            out.appendSlice("\\\\")?;
        } else if (c == '\n') {
            out.appendSlice("\\n")?;
        } else if (c == '\r') {
            out.appendSlice("\\r")?;
        } else if (c == '\t') {
            out.appendSlice("\\t")?;
        } else if (c < 0x20) {
            const hex = "0123456789abcdef";
            let esc: [6]u8 = [ '\\', 'u', '0', '0', hex[@as(usize, c >> 4)], hex[@as(usize, c & 0x0f)] ];
            out.appendSlice(esc[0..6])?;
        } else {
            out.appendByte(c)?;
        }
    }
    out.appendByte('"')?;
}

fn axAppendU32(allocator: std.mem.Allocator, out: *OwnedBytes, val: u32)! {
    let buf: [16]u8 = [0; 16];
    const s = std.fmt.bufPrint(&buf, "{d}", .{val}) catch unreachable;
    out.appendSlice(s)?;
}

// --- SemanticTree ---

pub struct SemanticTree {
    allocator: std.mem.Allocator;
    nodes: ManagedVec<SemanticNode>;
    owned_strs: ManagedVec<[]u8>;

    static fn initEmpty(allocator: std.mem.Allocator): SemanticTree {
        return SemanticTree{
            allocator: allocator,
            nodes: ManagedVec<SemanticNode>.init(allocator),
            owned_strs: ManagedVec<[]u8>.init(allocator),
        };
    }

    fn deinit(*_) {
        for (*n of _.nodes.items) {
            n.child_ids.deinit();
            n.owns.deinit();
        }
        _.nodes.deinit();
        for (s of _.owned_strs.items) {
            axFreeBytes(_.allocator, s);
        }
        _.owned_strs.deinit();
    }

    fn keepStr(*_, buf: []u8): ([]const u8)! {
        if (buf.len == 0) {
            axFreeBytes(_.allocator, buf);
            return "";
        }
        _.owned_strs.push(buf)?;
        return buf;
    }

    fn dupeStr(*_, s: []const u8): ([]const u8)! {
        if (s.len == 0) return "";
        const copy = axDupeBytes(_.allocator, s)?;
        errdefer axFreeBytes(_.allocator, copy);
        _.owned_strs.push(copy)?;
        return copy;
    }

    fn addNode(*_, node: SemanticNode): u32! {
        const idx = _.nodes.items.len;
        const new_id: u32 = @intCast(idx + 1);
        _.nodes.push(node)?;
        _.nodes.items[idx].node_id = new_id;
        const parent_id = _.nodes.items[idx].parent_id;
        if (parent_id > 0) {
            const p_idx: usize = @as(usize, parent_id) - 1;
            if (p_idx < _.nodes.items.len) {
                _.nodes.items[p_idx].child_ids.push(new_id)?;
            }
        }
        return new_id;
    }

    fn projectSubtree(
        *_,
        doc: *const Document,
        dom_nid: NodeId,
        parent_ax_id: u32,
        suppress_text: bool,
        depth: u32,
        dom_to_ax: *ManagedAutoMap<NodeId, u32>,
        owned_dom_ids: *const ManagedAutoMap<NodeId, bool>,
    )! {
        if (depth > 256 || dom_nid == NULL_NODE || @as(usize, dom_nid) >= doc.nodes.items.len) return;
        const dnode = &doc.nodes.items[@as(usize, dom_nid)];

        if (dnode.node_type == NodeType.Comment) {
            return;
        }

        if (dnode.node_type == NodeType.Text) {
            if (suppress_text) return;
            if (!axHasNonWhitespace(dnode.text_content)) return;
            const norm = axNormalizeWhitespace(_.allocator, dnode.text_content)?;
            const kept = _.keepStr(norm)?;
            if (kept.len == 0) return;
            * = _.addNode(SemanticNode{
                backend_node_id: dom_nid,
                role: "StaticText",
                name: kept,
                parent_id: parent_ax_id,
                owns: ManagedVec<u32>.init(_.allocator),
                child_ids: ManagedVec<u32>.init(_.allocator),
            })?;
            return;
        }

        if (dnode.node_type != NodeType.Element) {
            let child = dnode.first_child;
            while (child != NULL_NODE && @as(usize, child) < doc.nodes.items.len) {
                _.projectSubtree(doc, child, parent_ax_id, suppress_text, depth + 1, dom_to_ax, owned_dom_ids)?;
                child = doc.nodes.items[@as(usize, child)].next_sibling;
            }
            return;
        }

        // Skip excluded, hidden, or inert elements and their entire subtrees
        if (axIsHiddenElement(dnode)) {
            return;
        }

        const role_res = axResolveRole(doc, dnode);

        // Compute name before deciding whether named-landmark or generic collapses
        const name_res = axComputeName(_.allocator, doc, dom_nid, dnode, role_res.role)?;
        const name_slice = _.keepStr(name_res.text)?;

        let final_role = role_res.role;
        if (role_res.is_named_landmark && name_slice.len == 0) {
            final_role = "generic";
        }

        // Presentational role ("none") or meaningless generic wrapper (no name, no explicit role, not aria-owns target/owner):
        // collapse wrapper while preserving children!
        const keep_for_owns = owned_dom_ids.contains(dom_nid) || dnode.hasAttribute("aria-owns");
        const is_meaningless_generic = std.mem.eql(u8, final_role, "generic") &&
            !role_res.explicit_role &&
            name_slice.len == 0 &&
            !keep_for_owns;

        if (role_res.is_presentational || is_meaningless_generic) {
            let child = dnode.first_child;
            while (child != NULL_NODE && @as(usize, child) < doc.nodes.items.len) {
                _.projectSubtree(doc, child, parent_ax_id, suppress_text, depth + 1, dom_to_ax, owned_dom_ids)?;
                child = doc.nodes.items[@as(usize, child)].next_sibling;
            }
            return;
        }

        // Compute value, url, description, states, heading level
        const raw_val = axComputeValue(_.allocator, doc, dnode)?;
        const val_slice = _.keepStr(raw_val)?;

        const raw_desc = axComputeDescription(_.allocator, doc, dnode, name_res.from_title)?;
        const desc_slice = _.keepStr(raw_desc)?;

        let url_slice: []const u8 = "";
        if (axIsLinkRole(final_role)) {
            if (href := dnode.getAttribute("href")) {
                const trimmed_href = axTrimAscii(href);
                if (trimmed_href.len > 0) {
                    url_slice = _.dupeStr(trimmed_href)?;
                }
            }
        }

        const checked = axComputeChecked(dnode, final_role);
        const disabled = axComputeDisabled(dnode);
        const expanded = axComputeExpanded(doc, dnode);
        const selected = axComputeSelected(dnode);
        const lvl = axHeadingLevel(dnode, final_role);
        const required = axComputeRequired(dnode);
        const invalid = axComputeInvalid(dnode);
        const readonly = axComputeReadonly(dnode);
        const multiselectable = axComputeMultiselectable(dnode);
        const orientation = axComputeOrientation(dnode);
        const valuenow = _.keepStr(axComputeValueNow(_.allocator, dnode)?)?;
        const valuemin = _.keepStr(axComputeValueMin(_.allocator, dnode)?)?;
        const valuemax = _.keepStr(axComputeValueMax(_.allocator, dnode)?)?;
        const valuetext = _.keepStr(axComputeValueText(_.allocator, dnode)?)?;
        const live = axComputeLive(dnode, final_role);
        const busy = axComputeBusy(dnode);
        const modal = axComputeModal(dnode);
        const pressed = axComputePressed(dnode);
        const haspopup = axComputeHasPopup(dnode);
        const autocomplete = _.keepStr(axComputeAutocomplete(_.allocator, dnode)?)?;
        const placeholder = _.keepStr(axComputePlaceholder(_.allocator, dnode)?)?;

        const this_ax_id = _.addNode(SemanticNode{
            backend_node_id: dom_nid,
            owns: ManagedVec<u32>.init(_.allocator),
            child_ids: ManagedVec<u32>.init(_.allocator),
            role: final_role,
            name: name_slice,
            value: val_slice,
            url: url_slice,
            checked: checked,
            disabled: disabled,
            expanded: expanded,
            selected: selected,
            level: lvl,
            required: required,
            invalid: invalid,
            readonly: readonly,
            multiselectable: multiselectable,
            orientation: orientation,
            valuenow: valuenow,
            valuemin: valuemin,
            valuemax: valuemax,
            valuetext: valuetext,
            live: live,
            busy: busy,
            modal: modal,
            description: desc_slice,
            pressed: pressed,
            haspopup: haspopup,
            autocomplete: autocomplete,
            placeholder: placeholder,
            parent_id: parent_ax_id,
        })?;
        dom_to_ax.put(dom_nid, this_ax_id)?;

        // For form inputs/textarea/img, do not emit internal text noise
        if (std.ascii.eqlIgnoreCase(dnode.tag_name, "textarea") ||
            std.ascii.eqlIgnoreCase(dnode.tag_name, "img") ||
            std.ascii.eqlIgnoreCase(dnode.tag_name, "input"))
        {
            return;
        }

        // If this node derived its name from contents, suppress redundant raw StaticText children
        const child_suppress_text = suppress_text || (axNameFromContents(final_role, dnode.tag_name) && name_slice.len > 0);

        let child = dnode.first_child;
        while (child != NULL_NODE && @as(usize, child) < doc.nodes.items.len) {
            _.projectSubtree(doc, child, this_ax_id, child_suppress_text, depth + 1, dom_to_ax, owned_dom_ids)?;
            child = doc.nodes.items[@as(usize, child)].next_sibling;
        }
    }

    fn isAncestorOf(potential_ancestor_id: u32, node_id: u32): bool {
        let curr = node_id;
        let steps: usize = 0;
        while (curr > 0 && steps <= _.nodes.items.len) : (steps += 1) {
            if (curr == potential_ancestor_id) return true;
            const idx = _.findNodeIndexById(curr) ?? break;
            curr = _.nodes.items[idx].parent_id;
        }
        return false;
    }

    fn applyAriaOwns(*_, doc: *const Document, dom_to_ax: *const ManagedAutoMap<NodeId, u32>)! {
        let owner_idx: usize = 0;
        while (owner_idx < _.nodes.items.len) : (owner_idx += 1) {
            const owner_dom = _.nodes.items[owner_idx].backend_node_id;
            if (owner_dom == NULL_NODE || @as(usize, owner_dom) >= doc.nodes.items.len) continue;
            const dnode = &doc.nodes.items[@as(usize, owner_dom)];
            const owns_attr = dnode.getAttribute("aria-owns") ?? continue;

            const owner_ax_id = _.nodes.items[owner_idx].node_id;
            let i: usize = 0;
            while (i < owns_attr.len) {
                while (i < owns_attr.len && axIsAsciiSpace(owns_attr[i])) : (i += 1) {}
                const start = i;
                while (i < owns_attr.len && !axIsAsciiSpace(owns_attr[i])) : (i += 1) {}
                if (i > start) {
                    const ref_id = owns_attr[start..i];
                    const target_dom = doc.getElementById(ref_id);
                    if (target_dom == NULL_NODE) continue;
                    const target_ax_id = dom_to_ax.get(target_dom) ?? continue;
                    if (target_ax_id == owner_ax_id) continue;
                    if (_.isAncestorOf(target_ax_id, owner_ax_id)) continue;

                    // Skip if already owned by this node
                    let already_owned = false;
                    for (oid of _.nodes.items[owner_idx].owns.items) {
                        if (oid == target_ax_id) {
                            already_owned = true;
                            break;
                        }
                    }
                    if (already_owned) continue;

                    const target_idx = _.findNodeIndexById(target_ax_id) ?? continue;
                    const old_parent_id = _.nodes.items[target_idx].parent_id;
                    if (old_parent_id > 0 && old_parent_id != owner_ax_id) {
                        if (old_p_idx := _.findNodeIndexById(old_parent_id)) {
                            let ci: usize = 0;
                            while (ci < _.nodes.items[old_p_idx].child_ids.items.len) {
                                if (_.nodes.items[old_p_idx].child_ids.items[ci] == target_ax_id) {
                                    * = _.nodes.items[old_p_idx].child_ids.orderedRemove(ci);
                                    break;
                                }
                                ci += 1;
                            }
                        }
                    }

                    _.nodes.items[target_idx].parent_id = owner_ax_id;

                    let already_child = false;
                    for (cid of _.nodes.items[owner_idx].child_ids.items) {
                        if (cid == target_ax_id) {
                            already_child = true;
                            break;
                        }
                    }
                    if (!already_child) {
                        _.nodes.items[owner_idx].child_ids.push(target_ax_id)?;
                    }
                    _.nodes.items[owner_idx].owns.push(target_ax_id)?;
                }
            }
        }
    }

    static fn buildFromDocument(allocator: std.mem.Allocator, doc: *const Document): SemanticTree! {
        let tree = SemanticTree.initEmpty(allocator);
        errdefer tree.deinit();

        const title_buf = axFindDocumentTitle(allocator, doc)?;
        const title_slice = tree.keepStr(title_buf)?;

        const root_ax_id = tree.addNode(SemanticNode{
            backend_node_id: 0,
            role: "RootWebArea",
            name: title_slice,
            parent_id: 0,
            owns: ManagedVec<u32>.init(allocator),
            child_ids: ManagedVec<u32>.init(allocator),
        })?;

        let owned_dom_ids = ManagedAutoMap<NodeId, bool>.init(allocator);
        defer owned_dom_ids.deinit();
        let ni: usize = 1;
        while (ni < doc.nodes.items.len) : (ni += 1) {
            const dn = &doc.nodes.items[ni];
            if (dn.node_type == NodeType.Element) {
                if (owns_attr := dn.getAttribute("aria-owns")) {
                    let i: usize = 0;
                    while (i < owns_attr.len) {
                        while (i < owns_attr.len && axIsAsciiSpace(owns_attr[i])) : (i += 1) {}
                        const start = i;
                        while (i < owns_attr.len && !axIsAsciiSpace(owns_attr[i])) : (i += 1) {}
                        if (i > start) {
                            const target_dom = doc.getElementById(owns_attr[start..i]);
                            if (target_dom != NULL_NODE) {
                                owned_dom_ids.put(target_dom, true)?;
                            }
                        }
                    }
                }
            }
        }

        let dom_to_ax = ManagedAutoMap<NodeId, u32>.init(allocator);
        defer dom_to_ax.deinit();

        if (doc.root_element != NULL_NODE && @as(usize, doc.root_element) < doc.nodes.items.len) {
            tree.projectSubtree(doc, doc.root_element, root_ax_id, false, 0, &dom_to_ax, &owned_dom_ids)?;
        }

        tree.applyAriaOwns(doc, &dom_to_ax)?;

        return tree;
    }

    fn findNodeIndexById(target_id: u32): usize? {
        let i: usize = 0;
        while (i < _.nodes.items.len) : (i += 1) {
            if (_.nodes.items[i].node_id == target_id) return i;
        }
        return null;
    }

    fn findNodeByBackendId(backend_id: u32): usize? {
        let i: usize = 0;
        while (i < _.nodes.items.len) : (i += 1) {
            if (_.nodes.items[i].backend_node_id == backend_id) return i;
        }
        return null;
    }

    fn attachChildFrame(*_, owner_backend_id: u32, child_nodes: []const SemanticNode)! {
        if (child_nodes.len == 0) return;

        const owner_idx = _.findNodeByBackendId(owner_backend_id) ?? return;
        const owner_node_id = _.nodes.items[owner_idx].node_id;

        // Check for node_id collision and compute safe offset if needed
        let max_id: u32 = 0;
        for (n of _.nodes.items) {
            if (n.node_id > max_id) max_id = n.node_id;
        }
        let has_collision = false;
        for (cn of child_nodes) {
            if (_.findNodeIndexById(cn.node_id) != null) {
                has_collision = true;
                break;
            }
        }
        const offset: u32 = if (has_collision) max_id else 0;

        const child_root_new_id = child_nodes[0].node_id + offset;

        // Append child_root_new_id to owner.child_ids if not already present
        let already_linked = false;
        for (cid of _.nodes.items[owner_idx].child_ids.items) {
            if (cid == child_root_new_id) {
                already_linked = true;
                break;
            }
        }
        if (!already_linked) {
            _.nodes.items[owner_idx].child_ids.push(child_root_new_id)?;
        }

        // Deep-copy child nodes into this tree with remapped node_ids
        let ci: usize = 0;
        while (ci < child_nodes.len) : (ci += 1) {
            const src = &child_nodes[ci];
            let new_children = ManagedVec<u32>.init(_.allocator);
            for (scid of src.child_ids.items) {
                new_children.push(scid + offset)?;
            }

            let new_owns = ManagedVec<u32>.init(_.allocator);
            for (soid of src.owns.items) {
                new_owns.push(soid + offset)?;
            }

            const new_parent: u32 = if (ci == 0) owner_node_id else (if (src.parent_id > 0) src.parent_id + offset else owner_node_id);

            const copy_node = SemanticNode{
                node_id: src.node_id + offset,
                backend_node_id: src.backend_node_id,
                role: _.dupeStr(src.role)?,
                name: _.dupeStr(src.name)?,
                value: _.dupeStr(src.value)?,
                url: _.dupeStr(src.url)?,
                checked: src.checked,
                disabled: src.disabled,
                expanded: src.expanded,
                selected: src.selected,
                level: src.level,
                required: src.required,
                invalid: _.dupeStr(src.invalid)?,
                readonly: src.readonly,
                multiselectable: src.multiselectable,
                orientation: _.dupeStr(src.orientation)?,
                valuenow: _.dupeStr(src.valuenow)?,
                valuemin: _.dupeStr(src.valuemin)?,
                valuemax: _.dupeStr(src.valuemax)?,
                valuetext: _.dupeStr(src.valuetext)?,
                live: _.dupeStr(src.live)?,
                busy: src.busy,
                modal: src.modal,
                description: _.dupeStr(src.description)?,
                pressed: _.dupeStr(src.pressed)?,
                haspopup: _.dupeStr(src.haspopup)?,
                autocomplete: _.dupeStr(src.autocomplete)?,
                placeholder: _.dupeStr(src.placeholder)?,
                owns: new_owns,
                parent_id: new_parent,
                child_ids: new_children,
            };
            _.nodes.push(copy_node)?;
        }
    }

    // Non-recursive iterative stack formatter matching Moli's semantic.rs format:
    //   - <role>: <name> = <value> → <url> [backendNodeId=<id>]
    fn renderText(allocator: std.mem.Allocator): ([]u8)! {
        if (_.nodes.items.len == 0) {
            return axAllocEmpty(allocator);
        }

        let by_id = ManagedAutoMap<u32, usize>.init(allocator);
        defer by_id.deinit();
        let idx: usize = 0;
        while (idx < _.nodes.items.len) : (idx += 1) {
            by_id.put(_.nodes.items[idx].node_id, idx)?;
        }

        let out = OwnedBytes.init(allocator);

        let pending = ManagedVec<RenderStackItem>.init(allocator);
        defer pending.deinit();

        pending.push(RenderStackItem{
            node_id: _.nodes.items[0].node_id,
            depth: 0,
        })?;

        while (pending.items.len > 0) {
            const item = pending.pop() ?? break;
            const node_idx = by_id.get(item.node_id) ?? continue;
            const node = &_.nodes.items[node_idx];

            let d: usize = 0;
            while (d < item.depth) : (d += 1) {
                out.appendSlice("  ")?;
            }
            out.appendSlice("- ")?;
            out.appendSlice(node.role)?;

            if (node.name.len > 0) {
                out.appendSlice(": ")?;
                out.appendSlice(node.name)?;
            }
            if (node.value.len > 0) {
                out.appendSlice(" = ")?;
                out.appendSlice(node.value)?;
            }
            if (axIsLinkRole(node.role) && node.url.len > 0) {
                out.appendSlice(" → ")?;
                out.appendSlice(node.url)?;
            }
            if (node.level > 0) {
                out.appendSlice(" [level=")?;
                axAppendU32(allocator, &out, @as(u32, node.level))?;
                out.appendByte(']')?;
            }
            if (node.disabled) {
                out.appendSlice(" [disabled]")?;
            }
            if (c := node.checked) {
                if (c) {
                    out.appendSlice(" [checked]")?;
                }
            }
            if (node.required) {
                out.appendSlice(" [required]")?;
            }
            if (node.readonly) {
                out.appendSlice(" [readonly]")?;
            }
            if (ex := node.expanded) {
                out.appendSlice(if (ex) " [expanded=true]" else " [expanded=false]")?;
            }
            if (sel := node.selected) {
                if (sel) {
                    out.appendSlice(" [selected]")?;
                }
            }
            if (node.pressed.len > 0) {
                out.appendSlice(" [pressed=")?;
                out.appendSlice(node.pressed)?;
                out.appendByte(']')?;
            }
            if (node.invalid.len > 0) {
                out.appendSlice(" [invalid=")?;
                out.appendSlice(node.invalid)?;
                out.appendByte(']')?;
            }
            if (node.description.len > 0) {
                out.appendSlice(" [description=")?;
                out.appendSlice(node.description)?;
                out.appendByte(']')?;
            }
            if (node.backend_node_id > 0) {
                out.appendSlice(" [backendNodeId=")?;
                axAppendU32(allocator, &out, node.backend_node_id)?;
                out.appendByte(']')?;
            }
            out.appendByte('\n')?;

            // Push children in reverse order so first child is popped first
            let ci: usize = node.child_ids.items.len;
            while (ci > 0) {
                ci -= 1;
                pending.push(RenderStackItem{
                    node_id: node.child_ids.items[ci],
                    depth: item.depth + 1,
                })?;
            }
        }

        // Trim trailing whitespace/newlines
        while (out.items.len > 0 && axIsAsciiSpace(out.items[out.items.len - 1])) {
            out.truncate(out.len - 1);
        }
        return out.toOwnedSlice();
    }

    // Compact JSON array of SemanticNode objects
    fn renderJson(allocator: std.mem.Allocator): ([]u8)! {
        let out = OwnedBytes.init(allocator);

        out.appendByte('[')?;
        let i: usize = 0;
        while (i < _.nodes.items.len) : (i += 1) {
            if (i > 0) {
                out.appendByte(',')?;
            }
            const n = &_.nodes.items[i];
            out.appendSlice("{\"nodeId\":")?;
            axAppendU32(allocator, &out, n.node_id)?;

            if (n.backend_node_id > 0) {
                out.appendSlice(",\"backendNodeId\":")?;
                axAppendU32(allocator, &out, n.backend_node_id)?;
            }
            out.appendSlice(",\"role\":")?;
            axAppendJsonEscaped(allocator, &out, n.role)?;

            if (n.name.len > 0) {
                out.appendSlice(",\"name\":")?;
                axAppendJsonEscaped(allocator, &out, n.name)?;
            }
            if (n.value.len > 0) {
                out.appendSlice(",\"value\":")?;
                axAppendJsonEscaped(allocator, &out, n.value)?;
            }
            if (n.url.len > 0) {
                out.appendSlice(",\"url\":")?;
                axAppendJsonEscaped(allocator, &out, n.url)?;
            }
            if (c := n.checked) {
                out.appendSlice(if (c) ",\"checked\":true" else ",\"checked\":false")?;
            }
            if (n.disabled) {
                out.appendSlice(",\"disabled\":true")?;
            }
            if (ex := n.expanded) {
                out.appendSlice(if (ex) ",\"expanded\":true" else ",\"expanded\":false")?;
            }
            if (sel := n.selected) {
                out.appendSlice(if (sel) ",\"selected\":true" else ",\"selected\":false")?;
            }
            if (n.level > 0) {
                out.appendSlice(",\"level\":")?;
                axAppendU32(allocator, &out, @as(u32, n.level))?;
            }
            if (n.required) {
                out.appendSlice(",\"required\":true")?;
            }
            if (n.invalid.len > 0) {
                out.appendSlice(",\"invalid\":")?;
                axAppendJsonEscaped(allocator, &out, n.invalid)?;
            }
            if (n.readonly) {
                out.appendSlice(",\"readonly\":true")?;
            }
            if (n.multiselectable) {
                out.appendSlice(",\"multiselectable\":true")?;
            }
            if (n.orientation.len > 0) {
                out.appendSlice(",\"orientation\":")?;
                axAppendJsonEscaped(allocator, &out, n.orientation)?;
            }
            if (n.valuenow.len > 0) {
                out.appendSlice(",\"valuenow\":")?;
                axAppendJsonEscaped(allocator, &out, n.valuenow)?;
            }
            if (n.valuemin.len > 0) {
                out.appendSlice(",\"valuemin\":")?;
                axAppendJsonEscaped(allocator, &out, n.valuemin)?;
            }
            if (n.valuemax.len > 0) {
                out.appendSlice(",\"valuemax\":")?;
                axAppendJsonEscaped(allocator, &out, n.valuemax)?;
            }
            if (n.valuetext.len > 0) {
                out.appendSlice(",\"valuetext\":")?;
                axAppendJsonEscaped(allocator, &out, n.valuetext)?;
            }
            if (n.live.len > 0) {
                out.appendSlice(",\"live\":")?;
                axAppendJsonEscaped(allocator, &out, n.live)?;
            }
            if (n.busy) {
                out.appendSlice(",\"busy\":true")?;
            }
            if (n.modal) {
                out.appendSlice(",\"modal\":true")?;
            }
            if (n.description.len > 0) {
                out.appendSlice(",\"description\":")?;
                axAppendJsonEscaped(allocator, &out, n.description)?;
            }
            if (n.pressed.len > 0) {
                out.appendSlice(",\"pressed\":")?;
                axAppendJsonEscaped(allocator, &out, n.pressed)?;
            }
            if (n.haspopup.len > 0) {
                out.appendSlice(",\"haspopup\":")?;
                axAppendJsonEscaped(allocator, &out, n.haspopup)?;
            }
            if (n.autocomplete.len > 0) {
                out.appendSlice(",\"autocomplete\":")?;
                axAppendJsonEscaped(allocator, &out, n.autocomplete)?;
            }
            if (n.placeholder.len > 0) {
                out.appendSlice(",\"placeholder\":")?;
                axAppendJsonEscaped(allocator, &out, n.placeholder)?;
            }
            if (n.owns.items.len > 0) {
                out.appendSlice(",\"owns\":[")?;
                let oi: usize = 0;
                while (oi < n.owns.items.len) : (oi += 1) {
                    if (oi > 0) out.appendByte(',')?;
                    axAppendU32(allocator, &out, n.owns.items[oi])?;
                }
                out.appendByte(']')?;
            }
            if (n.parent_id > 0) {
                out.appendSlice(",\"parentId\":")?;
                axAppendU32(allocator, &out, n.parent_id)?;
            }
            out.appendSlice(",\"childIds\":[")?;
            let ci: usize = 0;
            while (ci < n.child_ids.items.len) : (ci += 1) {
                if (ci > 0) out.appendByte(',')?;
                axAppendU32(allocator, &out, n.child_ids.items[ci])?;
            }
            out.appendSlice("]}")?;
        }
        out.appendByte(']')?;
        return out.toOwnedSlice();
    }
}
