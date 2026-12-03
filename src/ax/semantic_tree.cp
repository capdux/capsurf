// src/ax/semantic_tree.cp
// CapSurf Native AI Semantic Tree Engine
// Projects Arena DOM into a compact, AI-friendly accessibility/semantic tree
// with role derivation, AccName calculation, hidden/generic collapsing,
// cross-frame attachment, iterative text rendering, and compact JSON output.

import { Document, NodeData, NodeType, NodeId, NULL_NODE, containsDisplayNone } from "../dom/dom.cp";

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
    parent_id: u32 = 0;
    child_ids: std.ArrayListUnmanaged(u32) = std.ArrayListUnmanaged(u32).empty;
}

struct RenderStackItem {
    node_id: u32 = 0;
    depth: usize = 0;
}

struct RoleResult {
    role: []const u8 = "generic";
    explicit_role: bool = false;
    is_presentational: bool = false;
    is_named_region: bool = false;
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
    let out = std.ArrayListUnmanaged(u8).empty;
    errdefer out.deinit(allocator);
    let in_space: bool = true;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        const c = s[i];
        if (axIsAsciiSpace(c)) {
            if (!in_space) {
                out.append(allocator, ' ')?;
                in_space = true;
            }
        } else {
            out.append(allocator, c)?;
            in_space = false;
        }
    }
    if (out.items.len > 0 && out.items[out.items.len - 1] == ' ') {
        * = out.pop();
    }
    return out.toOwnedSlice(allocator);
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
    return node.hasAttribute("aria-label") ||
        node.hasAttribute("aria-labelledby") ||
        node.hasAttribute("aria-describedby") ||
        node.hasAttribute("aria-description") ||
        node.hasAttribute("aria-details") ||
        node.hasAttribute("aria-disabled") ||
        node.hasAttribute("aria-controls") ||
        node.hasAttribute("aria-current") ||
        node.hasAttribute("aria-haspopup") ||
        node.hasAttribute("aria-invalid") ||
        node.hasAttribute("aria-live") ||
        node.hasAttribute("aria-owns") ||
        node.hasAttribute("aria-roledescription") ||
        node.hasAttribute("aria-atomic") ||
        node.hasAttribute("aria-busy");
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
    if (std.ascii.eqlIgnoreCase(tok, "complementary")) return "complementary";
    if (std.ascii.eqlIgnoreCase(tok, "contentinfo")) return "contentinfo";
    if (std.ascii.eqlIgnoreCase(tok, "definition")) return "definition";
    if (std.ascii.eqlIgnoreCase(tok, "dialog")) return "dialog";
    if (std.ascii.eqlIgnoreCase(tok, "doc-backlink")) return "doc-backlink";
    if (std.ascii.eqlIgnoreCase(tok, "doc-biblioref")) return "doc-biblioref";
    if (std.ascii.eqlIgnoreCase(tok, "doc-glossref")) return "doc-glossref";
    if (std.ascii.eqlIgnoreCase(tok, "doc-noteref")) return "doc-noteref";
    if (std.ascii.eqlIgnoreCase(tok, "document")) return "document";
    if (std.ascii.eqlIgnoreCase(tok, "feed")) return "feed";
    if (std.ascii.eqlIgnoreCase(tok, "figure")) return "figure";
    if (std.ascii.eqlIgnoreCase(tok, "form")) return "form";
    if (std.ascii.eqlIgnoreCase(tok, "generic")) return "generic";
    if (std.ascii.eqlIgnoreCase(tok, "grid")) return "grid";
    if (std.ascii.eqlIgnoreCase(tok, "gridcell")) return "gridcell";
    if (std.ascii.eqlIgnoreCase(tok, "group")) return "group";
    if (std.ascii.eqlIgnoreCase(tok, "heading")) return "heading";
    if (std.ascii.eqlIgnoreCase(tok, "img") || std.ascii.eqlIgnoreCase(tok, "image")) return "img";
    if (std.ascii.eqlIgnoreCase(tok, "link")) return "link";
    if (std.ascii.eqlIgnoreCase(tok, "list") || std.ascii.eqlIgnoreCase(tok, "directory")) return "list";
    if (std.ascii.eqlIgnoreCase(tok, "listbox")) return "listbox";
    if (std.ascii.eqlIgnoreCase(tok, "listitem")) return "listitem";
    if (std.ascii.eqlIgnoreCase(tok, "log")) return "log";
    if (std.ascii.eqlIgnoreCase(tok, "main")) return "main";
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
    if (std.ascii.eqlIgnoreCase(tok, "separator")) return "separator";
    if (std.ascii.eqlIgnoreCase(tok, "slider")) return "slider";
    if (std.ascii.eqlIgnoreCase(tok, "spinbutton")) return "spinbutton";
    if (std.ascii.eqlIgnoreCase(tok, "status")) return "status";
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
                    axHasGlobalAriaProperty(node))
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

fn axNativeRole(node: *const NodeData): []const u8 {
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
    if (std.ascii.eqlIgnoreCase(tag, "header")) return "banner";
    if (std.ascii.eqlIgnoreCase(tag, "footer")) return "contentinfo";
    if (std.ascii.eqlIgnoreCase(tag, "aside")) return "complementary";
    if (std.ascii.eqlIgnoreCase(tag, "article") || std.ascii.eqlIgnoreCase(tag, "hgroup")) return "article";
    if (std.ascii.eqlIgnoreCase(tag, "section")) return "region";
    if (std.ascii.eqlIgnoreCase(tag, "ul") || std.ascii.eqlIgnoreCase(tag, "ol") || std.ascii.eqlIgnoreCase(tag, "menu")) return "list";
    if (std.ascii.eqlIgnoreCase(tag, "li")) return "listitem";
    if (std.ascii.eqlIgnoreCase(tag, "table")) return "table";
    if (std.ascii.eqlIgnoreCase(tag, "caption")) return "caption";
    if (std.ascii.eqlIgnoreCase(tag, "thead") || std.ascii.eqlIgnoreCase(tag, "tbody") || std.ascii.eqlIgnoreCase(tag, "tfoot")) return "rowgroup";
    if (std.ascii.eqlIgnoreCase(tag, "tr")) return "row";
    if (std.ascii.eqlIgnoreCase(tag, "th")) {
        if (scope := node.getAttribute("scope")) {
            if (std.ascii.eqlIgnoreCase(axTrimAscii(scope), "row")) return "rowheader";
        }
        return "columnheader";
    }
    if (std.ascii.eqlIgnoreCase(tag, "td")) return "cell";
    if (std.ascii.eqlIgnoreCase(tag, "img")) return "img";
    if (std.ascii.eqlIgnoreCase(tag, "form")) return "form";
    if (std.ascii.eqlIgnoreCase(tag, "dialog")) return "dialog";
    if (std.ascii.eqlIgnoreCase(tag, "iframe") || std.ascii.eqlIgnoreCase(tag, "frame")) return "Iframe";
    if (std.ascii.eqlIgnoreCase(tag, "p")) return "paragraph";
    if (std.ascii.eqlIgnoreCase(tag, "blockquote")) return "blockquote";
    if (std.ascii.eqlIgnoreCase(tag, "figure")) return "figure";
    if (std.ascii.eqlIgnoreCase(tag, "fieldset") || std.ascii.eqlIgnoreCase(tag, "details") || std.ascii.eqlIgnoreCase(tag, "optgroup")) return "group";
    if (std.ascii.eqlIgnoreCase(tag, "hr")) return "separator";
    if (std.ascii.eqlIgnoreCase(tag, "progress")) return "progressbar";
    if (std.ascii.eqlIgnoreCase(tag, "meter")) return "meter";
    if (std.ascii.eqlIgnoreCase(tag, "output")) return "status";
    if (std.ascii.eqlIgnoreCase(tag, "dt")) return "term";
    if (std.ascii.eqlIgnoreCase(tag, "dd")) return "definition";
    return "generic";
}

fn axResolveRole(node: *const NodeData): RoleResult {
    if (explicit := axExplicitRole(node)) {
        if (std.mem.eql(u8, explicit, "none")) {
            return RoleResult{
                role: "none",
                explicit_role: true,
                is_presentational: true,
                is_named_region: false,
            };
        }
        return RoleResult{
            role: explicit,
            explicit_role: true,
            is_presentational: false,
            is_named_region: false,
        };
    }
    const native = axNativeRole(node);
    const is_sec = std.mem.eql(u8, native, "region") && std.ascii.eqlIgnoreCase(node.tag_name, "section");
    return RoleResult{
        role: native,
        explicit_role: false,
        is_presentational: std.mem.eql(u8, native, "none"),
        is_named_region: is_sec,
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
    out: *std.ArrayListUnmanaged(u8),
    depth: u32,
)! {
    if (depth > 64 || root_id == NULL_NODE || @as(usize, root_id) >= doc.nodes.items.len) return;
    if (root_id == skip_nid) return;
    const node = &doc.nodes.items[@as(usize, root_id)];
    if (node.node_type == NodeType.Text) {
        if (node.text_content.len > 0) {
            if (out.items.len > 0 && !axIsAsciiSpace(out.items[out.items.len - 1]) && !axIsAsciiSpace(node.text_content[0])) {
                out.append(allocator, ' ')?;
            }
            out.appendSlice(allocator, node.text_content)?;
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
                        out.append(allocator, ' ')?;
                    }
                    out.appendSlice(allocator, t)?;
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
            let buf = std.ArrayListUnmanaged(u8).empty;
            defer buf.deinit(allocator);
            let child = node.first_child;
            while (child != NULL_NODE && @as(usize, child) < doc.nodes.items.len) {
                const cn = &doc.nodes.items[@as(usize, child)];
                if (cn.node_type == NodeType.Text && cn.text_content.len > 0) {
                    buf.appendSlice(allocator, cn.text_content)?;
                }
                child = cn.next_sibling;
            }
            return axNormalizeWhitespace(allocator, buf.items);
        }
    }
    return allocator.alloc(u8, 0);
}

fn axComputeLabelText(allocator: std.mem.Allocator, doc: *const Document, nid: NodeId, node: *const NodeData): ([]u8)! {
    let buf = std.ArrayListUnmanaged(u8).empty;
    defer buf.deinit(allocator);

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

    return allocator.alloc(u8, 0);
}

fn axComputeName(
    allocator: std.mem.Allocator,
    doc: *const Document,
    nid: NodeId,
    node: *const NodeData,
    role: []const u8,
): ([]u8)! {
    // 1. aria-label
    if (al := node.getAttribute("aria-label")) {
        const norm = axNormalizeWhitespace(allocator, al)?;
        if (norm.len > 0) return norm;
        allocator.free(norm);
    }

    // 2. aria-labelledby (lookup by id)
    if (alb := node.getAttribute("aria-labelledby")) {
        let buf = std.ArrayListUnmanaged(u8).empty;
        defer buf.deinit(allocator);
        let i: usize = 0;
        while (i < alb.len) {
            while (i < alb.len && axIsAsciiSpace(alb[i])) : (i += 1) {}
            const start = i;
            while (i < alb.len && !axIsAsciiSpace(alb[i])) : (i += 1) {}
            if (i > start) {
                const ref_id = alb[start..i];
                const target = doc.getElementById(ref_id);
                if (target != NULL_NODE && @as(usize, target) < doc.nodes.items.len) {
                    const tnode = &doc.nodes.items[@as(usize, target)];
                    if (buf.items.len > 0) {
                        buf.append(allocator, ' ')?;
                    }
                    if (tal := tnode.getAttribute("aria-label")) {
                        buf.appendSlice(allocator, tal)?;
                    } else {
                        axCollectVisibleText(allocator, doc, target, NULL_NODE, true, &buf, 0)?;
                    }
                }
            }
        }
        const norm = axNormalizeWhitespace(allocator, buf.items)?;
        if (norm.len > 0) return norm;
        allocator.free(norm);
    }

    // 3. <label for=...> / ancestor <label>
    if (axIsLabelableTag(node.tag_name)) {
        const lbl = axComputeLabelText(allocator, doc, nid, node)?;
        if (lbl.len > 0) return lbl;
        allocator.free(lbl);
    }

    // 4. alt (img / area / input[type=image])
    if (std.ascii.eqlIgnoreCase(node.tag_name, "img") ||
        std.ascii.eqlIgnoreCase(node.tag_name, "area") ||
        std.ascii.eqlIgnoreCase(node.tag_name, "input"))
    {
        if (alt := node.getAttribute("alt")) {
            const norm = axNormalizeWhitespace(allocator, alt)?;
            if (norm.len > 0) return norm;
            allocator.free(norm);
        }
    }

    // 4b. input[type=button|submit|reset] value / default label
    if (axIsButtonInput(node)) {
        if (val := node.getAttribute("value")) {
            const norm = axNormalizeWhitespace(allocator, val)?;
            if (norm.len > 0) return norm;
            allocator.free(norm);
        }
        if (t := node.getAttribute("type")) {
            const trimmed = axTrimAscii(t);
            if (std.ascii.eqlIgnoreCase(trimmed, "submit")) {
                return allocator.dupe(u8, "Submit");
            }
            if (std.ascii.eqlIgnoreCase(trimmed, "reset")) {
                return allocator.dupe(u8, "Reset");
            }
        }
    }

    // 5. placeholder / title
    if (ph := node.getAttribute("placeholder")) {
        const norm = axNormalizeWhitespace(allocator, ph)?;
        if (norm.len > 0) return norm;
        allocator.free(norm);
    }
    if (ttl := node.getAttribute("title")) {
        const norm = axNormalizeWhitespace(allocator, ttl)?;
        if (norm.len > 0) return norm;
        allocator.free(norm);
    }

    // 6. descendant visible text (for nameFrom: contents roles)
    if (axNameFromContents(role, node.tag_name)) {
        let buf = std.ArrayListUnmanaged(u8).empty;
        defer buf.deinit(allocator);
        let child = node.first_child;
        while (child != NULL_NODE && @as(usize, child) < doc.nodes.items.len) {
            axCollectVisibleText(allocator, doc, child, NULL_NODE, false, &buf, 0)?;
            child = doc.nodes.items[@as(usize, child)].next_sibling;
        }
        const norm = axNormalizeWhitespace(allocator, buf.items)?;
        if (norm.len > 0) return norm;
        allocator.free(norm);
    }

    return allocator.alloc(u8, 0);
}

fn axComputeValue(allocator: std.mem.Allocator, doc: *const Document, node: *const NodeData): ([]u8)! {
    if (std.ascii.eqlIgnoreCase(node.tag_name, "input")) {
        if (axIsButtonInput(node)) {
            return allocator.alloc(u8, 0);
        }
        if (t := node.getAttribute("type")) {
            const trimmed = axTrimAscii(t);
            if (std.ascii.eqlIgnoreCase(trimmed, "checkbox") || std.ascii.eqlIgnoreCase(trimmed, "radio")) {
                return allocator.alloc(u8, 0);
            }
        }
        if (val := node.getAttribute("value")) {
            return allocator.dupe(u8, val);
        }
        return allocator.alloc(u8, 0);
    }
    if (std.ascii.eqlIgnoreCase(node.tag_name, "textarea")) {
        if (val := node.getAttribute("value")) {
            if (val.len > 0) return allocator.dupe(u8, val);
        }
        let buf = std.ArrayListUnmanaged(u8).empty;
        defer buf.deinit(allocator);
        let child = node.first_child;
        while (child != NULL_NODE && @as(usize, child) < doc.nodes.items.len) {
            const cn = &doc.nodes.items[@as(usize, child)];
            if (cn.node_type == NodeType.Text && cn.text_content.len > 0) {
                buf.appendSlice(allocator, cn.text_content)?;
            }
            child = cn.next_sibling;
        }
        return buf.toOwnedSlice(allocator);
    }
    if (std.ascii.eqlIgnoreCase(node.tag_name, "select")) {
        let first_text: ([]u8)? = null;
        defer if (ft := first_text) allocator.free(ft);
        let child = node.first_child;
        while (child != NULL_NODE && @as(usize, child) < doc.nodes.items.len) {
            const cn = &doc.nodes.items[@as(usize, child)];
            if (cn.node_type == NodeType.Element && std.ascii.eqlIgnoreCase(cn.tag_name, "option")) {
                let obuf = std.ArrayListUnmanaged(u8).empty;
                defer obuf.deinit(allocator);
                axCollectVisibleText(allocator, doc, child, NULL_NODE, false, &obuf, 0)?;
                const opt_text = axNormalizeWhitespace(allocator, obuf.items)?;
                if (cn.hasAttribute("selected")) {
                    return opt_text;
                }
                if (first_text == null) {
                    first_text = opt_text;
                } else {
                    allocator.free(opt_text);
                }
            }
            child = cn.next_sibling;
        }
        if (ft := first_text) {
            const copy = allocator.dupe(u8, ft)?;
            return copy;
        }
    }
    if (av := node.getAttribute("aria-valuetext")) {
        if (av.len > 0) return allocator.dupe(u8, av);
    }
    if (an := node.getAttribute("aria-valuenow")) {
        if (an.len > 0) return allocator.dupe(u8, an);
    }
    return allocator.alloc(u8, 0);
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

fn axComputeExpanded(node: *const NodeData): bool? {
    if (ae := node.getAttribute("aria-expanded")) {
        const t = axTrimAscii(ae);
        if (std.ascii.eqlIgnoreCase(t, "true")) return true;
        if (std.ascii.eqlIgnoreCase(t, "false")) return false;
    }
    if (std.ascii.eqlIgnoreCase(node.tag_name, "details")) {
        return node.hasAttribute("open");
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

fn axAppendJsonEscaped(allocator: std.mem.Allocator, out: *std.ArrayListUnmanaged(u8), s: []const u8)! {
    out.append(allocator, '"')?;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        const c = s[i];
        if (c == '"') {
            out.appendSlice(allocator, "\\\"")?;
        } else if (c == '\\') {
            out.appendSlice(allocator, "\\\\")?;
        } else if (c == '\n') {
            out.appendSlice(allocator, "\\n")?;
        } else if (c == '\r') {
            out.appendSlice(allocator, "\\r")?;
        } else if (c == '\t') {
            out.appendSlice(allocator, "\\t")?;
        } else if (c < 0x20) {
            const hex = "0123456789abcdef";
            let esc: [6]u8 = [ '\\', 'u', '0', '0', hex[@as(usize, c >> 4)], hex[@as(usize, c & 0x0f)] ];
            out.appendSlice(allocator, esc[0..6])?;
        } else {
            out.append(allocator, c)?;
        }
    }
    out.append(allocator, '"')?;
}

fn axAppendU32(allocator: std.mem.Allocator, out: *std.ArrayListUnmanaged(u8), val: u32)! {
    let buf: [16]u8 = [0; 16];
    const s = std.fmt.bufPrint(&buf, "{d}", .{val}) catch unreachable;
    out.appendSlice(allocator, s)?;
}

// --- SemanticTree ---

pub struct SemanticTree {
    allocator: std.mem.Allocator;
    nodes: std.ArrayListUnmanaged(SemanticNode) = std.ArrayListUnmanaged(SemanticNode).empty;
    owned_strs: std.ArrayListUnmanaged([]u8) = std.ArrayListUnmanaged([]u8).empty;

    static fn initEmpty(allocator: std.mem.Allocator): SemanticTree {
        return SemanticTree{
            allocator: allocator,
            nodes: std.ArrayListUnmanaged(SemanticNode).empty,
            owned_strs: std.ArrayListUnmanaged([]u8).empty,
        };
    }

    fn deinit(*_) {
        for (*n of _.nodes.items) {
            n.child_ids.deinit(_.allocator);
        }
        _.nodes.deinit(_.allocator);
        for (s of _.owned_strs.items) {
            _.allocator.free(s);
        }
        _.owned_strs.deinit(_.allocator);
    }

    fn keepStr(*_, buf: []u8): ([]const u8)! {
        if (buf.len == 0) {
            _.allocator.free(buf);
            return "";
        }
        _.owned_strs.append(_.allocator, buf)?;
        return buf;
    }

    fn dupeStr(*_, s: []const u8): ([]const u8)! {
        if (s.len == 0) return "";
        const copy = _.allocator.dupe(u8, s)?;
        errdefer _.allocator.free(copy);
        _.owned_strs.append(_.allocator, copy)?;
        return copy;
    }

    fn addNode(*_, node: SemanticNode): u32! {
        const idx = _.nodes.items.len;
        const new_id: u32 = @intCast(idx + 1);
        _.nodes.append(_.allocator, node)?;
        _.nodes.items[idx].node_id = new_id;
        const parent_id = _.nodes.items[idx].parent_id;
        if (parent_id > 0) {
            const p_idx: usize = @as(usize, parent_id) - 1;
            if (p_idx < _.nodes.items.len) {
                _.nodes.items[p_idx].child_ids.append(_.allocator, new_id)?;
            }
        }
        return new_id;
    }

    fn projectSubtree(*_, doc: *const Document, dom_nid: NodeId, parent_ax_id: u32, suppress_text: bool, depth: u32)! {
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
            })?;
            return;
        }

        if (dnode.node_type != NodeType.Element) {
            let child = dnode.first_child;
            while (child != NULL_NODE && @as(usize, child) < doc.nodes.items.len) {
                _.projectSubtree(doc, child, parent_ax_id, suppress_text, depth + 1)?;
                child = doc.nodes.items[@as(usize, child)].next_sibling;
            }
            return;
        }

        // Skip excluded or hidden elements and their entire subtrees
        if (axIsHiddenElement(dnode)) {
            return;
        }

        // Skip <label> wrapper only? No, labels with text are collapsed as generic so their text remains visible unless hidden.
        const role_res = axResolveRole(dnode);

        // Compute name before deciding whether named-region or generic collapses
        const raw_name = axComputeName(_.allocator, doc, dom_nid, dnode, role_res.role)?;
        const name_slice = _.keepStr(raw_name)?;

        let final_role = role_res.role;
        if (role_res.is_named_region && name_slice.len == 0) {
            final_role = "generic";
        }

        // Presentational role ("none") or meaningless generic wrapper (no name, no explicit role):
        // collapse wrapper while preserving children!
        const is_meaningless_generic = std.mem.eql(u8, final_role, "generic") &&
            !role_res.explicit_role &&
            name_slice.len == 0;

        if (role_res.is_presentational || is_meaningless_generic) {
            let child = dnode.first_child;
            while (child != NULL_NODE && @as(usize, child) < doc.nodes.items.len) {
                _.projectSubtree(doc, child, parent_ax_id, suppress_text, depth + 1)?;
                child = doc.nodes.items[@as(usize, child)].next_sibling;
            }
            return;
        }

        // Compute value, url, states, heading level
        const raw_val = axComputeValue(_.allocator, doc, dnode)?;
        const val_slice = _.keepStr(raw_val)?;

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
        const expanded = axComputeExpanded(dnode);
        const selected = axComputeSelected(dnode);
        const lvl = axHeadingLevel(dnode, final_role);

        const this_ax_id = _.addNode(SemanticNode{
            backend_node_id: dom_nid,
            role: final_role,
            name: name_slice,
            value: val_slice,
            url: url_slice,
            checked: checked,
            disabled: disabled,
            expanded: expanded,
            selected: selected,
            level: lvl,
            parent_id: parent_ax_id,
        })?;

        // For form inputs/textarea/select/img/iframe, do not emit internal option/text noise except select options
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
            _.projectSubtree(doc, child, this_ax_id, child_suppress_text, depth + 1)?;
            child = doc.nodes.items[@as(usize, child)].next_sibling;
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
        })?;

        if (doc.root_element != NULL_NODE && @as(usize, doc.root_element) < doc.nodes.items.len) {
            tree.projectSubtree(doc, doc.root_element, root_ax_id, false, 0)?;
        }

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
            _.nodes.items[owner_idx].child_ids.append(_.allocator, child_root_new_id)?;
        }

        // Deep-copy child nodes into this tree with remapped node_ids
        let ci: usize = 0;
        while (ci < child_nodes.len) : (ci += 1) {
            const src = &child_nodes[ci];
            let new_children = std.ArrayListUnmanaged(u32).empty;
            errdefer new_children.deinit(_.allocator);
            for (scid of src.child_ids.items) {
                new_children.append(_.allocator, scid + offset)?;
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
                parent_id: new_parent,
                child_ids: new_children,
            };
            _.nodes.append(_.allocator, copy_node)?;
        }
    }

    // Non-recursive iterative stack formatter matching Moli's semantic.rs format:
    //   - <role>: <name> = <value> → <url> [backendNodeId=<id>]
    fn renderText(allocator: std.mem.Allocator): ([]u8)! {
        if (_.nodes.items.len == 0) {
            return allocator.alloc(u8, 0);
        }

        let by_id = std.AutoHashMapUnmanaged(u32, usize).empty;
        defer by_id.deinit(allocator);
        let idx: usize = 0;
        while (idx < _.nodes.items.len) : (idx += 1) {
            by_id.put(allocator, _.nodes.items[idx].node_id, idx)?;
        }

        let out = std.ArrayListUnmanaged(u8).empty;
        errdefer out.deinit(allocator);

        let pending = std.ArrayListUnmanaged(RenderStackItem).empty;
        defer pending.deinit(allocator);

        pending.append(allocator, RenderStackItem{
            node_id: _.nodes.items[0].node_id,
            depth: 0,
        })?;

        while (pending.items.len > 0) {
            const item = pending.pop() ?? break;
            const node_idx = by_id.get(item.node_id) ?? continue;
            const node = &_.nodes.items[node_idx];

            let d: usize = 0;
            while (d < item.depth) : (d += 1) {
                out.appendSlice(allocator, "  ")?;
            }
            out.appendSlice(allocator, "- ")?;
            out.appendSlice(allocator, node.role)?;

            if (node.name.len > 0) {
                out.appendSlice(allocator, ": ")?;
                out.appendSlice(allocator, node.name)?;
            }
            if (node.value.len > 0) {
                out.appendSlice(allocator, " = ")?;
                out.appendSlice(allocator, node.value)?;
            }
            if (axIsLinkRole(node.role) && node.url.len > 0) {
                out.appendSlice(allocator, " → ")?;
                out.appendSlice(allocator, node.url)?;
            }
            if (node.backend_node_id > 0) {
                out.appendSlice(allocator, " [backendNodeId=")?;
                axAppendU32(allocator, &out, node.backend_node_id)?;
                out.append(allocator, ']')?;
            }
            out.append(allocator, '\n')?;

            // Push children in reverse order so first child is popped first
            let ci: usize = node.child_ids.items.len;
            while (ci > 0) {
                ci -= 1;
                pending.append(allocator, RenderStackItem{
                    node_id: node.child_ids.items[ci],
                    depth: item.depth + 1,
                })?;
            }
        }

        // Trim trailing whitespace/newlines
        while (out.items.len > 0 && axIsAsciiSpace(out.items[out.items.len - 1])) {
            * = out.pop();
        }
        return out.toOwnedSlice(allocator);
    }

    // Compact JSON array of SemanticNode objects
    fn renderJson(allocator: std.mem.Allocator): ([]u8)! {
        let out = std.ArrayListUnmanaged(u8).empty;
        errdefer out.deinit(allocator);

        out.append(allocator, '[')?;
        let i: usize = 0;
        while (i < _.nodes.items.len) : (i += 1) {
            if (i > 0) {
                out.append(allocator, ',')?;
            }
            const n = &_.nodes.items[i];
            out.appendSlice(allocator, "{\"nodeId\":")?;
            axAppendU32(allocator, &out, n.node_id)?;

            if (n.backend_node_id > 0) {
                out.appendSlice(allocator, ",\"backendNodeId\":")?;
                axAppendU32(allocator, &out, n.backend_node_id)?;
            }
            out.appendSlice(allocator, ",\"role\":")?;
            axAppendJsonEscaped(allocator, &out, n.role)?;

            if (n.name.len > 0) {
                out.appendSlice(allocator, ",\"name\":")?;
                axAppendJsonEscaped(allocator, &out, n.name)?;
            }
            if (n.value.len > 0) {
                out.appendSlice(allocator, ",\"value\":")?;
                axAppendJsonEscaped(allocator, &out, n.value)?;
            }
            if (n.url.len > 0) {
                out.appendSlice(allocator, ",\"url\":")?;
                axAppendJsonEscaped(allocator, &out, n.url)?;
            }
            if (c := n.checked) {
                out.appendSlice(allocator, if (c) ",\"checked\":true" else ",\"checked\":false")?;
            }
            if (n.disabled) {
                out.appendSlice(allocator, ",\"disabled\":true")?;
            }
            if (ex := n.expanded) {
                out.appendSlice(allocator, if (ex) ",\"expanded\":true" else ",\"expanded\":false")?;
            }
            if (sel := n.selected) {
                out.appendSlice(allocator, if (sel) ",\"selected\":true" else ",\"selected\":false")?;
            }
            if (n.level > 0) {
                out.appendSlice(allocator, ",\"level\":")?;
                axAppendU32(allocator, &out, @as(u32, n.level))?;
            }
            if (n.parent_id > 0) {
                out.appendSlice(allocator, ",\"parentId\":")?;
                axAppendU32(allocator, &out, n.parent_id)?;
            }
            out.appendSlice(allocator, ",\"childIds\":[")?;
            let ci: usize = 0;
            while (ci < n.child_ids.items.len) : (ci += 1) {
                if (ci > 0) out.append(allocator, ',')?;
                axAppendU32(allocator, &out, n.child_ids.items[ci])?;
            }
            out.appendSlice(allocator, "]}")?;
        }
        out.append(allocator, ']')?;
        return out.toOwnedSlice(allocator);
    }
}
