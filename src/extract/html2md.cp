// src/extract/html2md.cp
// CapSurf HTML-to-Markdown Extractor (ported from Moli moli-html2md)
// Converts an Arena DOM Document/NodeId subtree into clean GitHub Flavored Markdown.

import { Document, NodeData, NodeType, NodeId, NULL_NODE } from "../dom/dom.cp";

pub struct Html2MdOptions {
    max_depth: usize = 1000;
    default_code_language: ([]const u8)? = null;
    preformatted_code: bool = false;
    include_links: bool = true;
    include_images: bool = true;
}

pub struct MdWriter {
    allocator: std.mem.Allocator;
    buf: std.ArrayListUnmanaged(u8) = std.ArrayListUnmanaged(u8).empty;
    pending_newlines: u8 = 0;
    pending_space: bool = false;
    has_content: bool = false;

    static fn init(allocator: std.mem.Allocator): MdWriter {
        return MdWriter{
            allocator: allocator,
            buf: std.ArrayListUnmanaged(u8).empty,
            pending_newlines: 0,
            pending_space: false,
            has_content: false,
        };
    }

    fn deinit(*_) {
        _.buf.deinit(_.allocator);
    }

    fn requestNewlines(*_, count: u8) {
        if (!_.has_content) {
            return;
        }
        let capped = count;
        if (capped > 2) {
            capped = 2;
        }
        if (capped > _.pending_newlines) {
            _.pending_newlines = capped;
        }
        _.pending_space = false;
    }

    fn trimTrailingLineSpaces(*_) {
        while (_.buf.items.len > 0 && (_.buf.items[_.buf.items.len - 1] == ' ' || _.buf.items[_.buf.items.len - 1] == '\t')) {
            _.buf.items.len -= 1;
        }
    }

    fn flushBreaks(*_)! {
        if (_.pending_newlines > 0 && _.has_content) {
            _.trimTrailingLineSpaces();
            let i: u8 = 0;
            while (i < _.pending_newlines) : (i += 1) {
                _.buf.append(_.allocator, '\n')?;
            }
            _.pending_newlines = 0;
            _.pending_space = false;
        }
    }

    fn flushPending(*_)! {
        _.flushBreaks()?;
        if (_.pending_space && _.has_content) {
            const len = _.buf.items.len;
            if (len > 0 && _.buf.items[len - 1] != '\n' && _.buf.items[len - 1] != ' ') {
                _.buf.append(_.allocator, ' ')?;
            }
        }
        _.pending_space = false;
    }

    fn writeInlineText(*_, text: []const u8)! {
        let i: usize = 0;
        while (i < text.len) : (i += 1) {
            const ch = text[i];
            if (h2m_isAsciiSpace(ch)) {
                if (_.has_content && _.pending_newlines == 0) {
                    _.pending_space = true;
                }
            } else {
                _.flushPending()?;
                _.buf.append(_.allocator, ch)?;
                _.has_content = true;
            }
        }
    }

    fn writeInlineRaw(*_, text: []const u8)! {
        if (text.len == 0) {
            return;
        }
        _.flushPending()?;
        _.buf.appendSlice(_.allocator, text)?;
        _.has_content = true;
    }

    fn writeHardBreak(*_)! {
        if (!_.has_content) {
            return;
        }
        if (_.pending_newlines < 1) {
            _.pending_newlines = 1;
        }
        _.pending_space = false;
    }

    fn writeBlock(*_, block: []const u8, before: u8, after: u8)! {
        if (block.len == 0) {
            return;
        }
        _.requestNewlines(before);
        _.flushBreaks()?;
        _.buf.appendSlice(_.allocator, block)?;
        _.has_content = true;
        _.pending_space = false;
        _.pending_newlines = 0;
        _.requestNewlines(after);
    }

    fn toOwnedTrimmed(*_): []u8! {
        _.trimTrailingLineSpaces();
        // Trim trailing newlines
        while (_.buf.items.len > 0 && _.buf.items[_.buf.items.len - 1] == '\n') {
            _.buf.items.len -= 1;
        }
        // Trim leading whitespace
        let start: usize = 0;
        while (start < _.buf.items.len && h2m_isAsciiSpace(_.buf.items[start])) : (start += 1) {}
        if (start > 0) {
            const remaining = _.buf.items.len - start;
            let k: usize = 0;
            while (k < remaining) : (k += 1) {
                _.buf.items[k] = _.buf.items[start + k];
            }
            _.buf.items.len = remaining;
        }
        return _.buf.toOwnedSlice(_.allocator);
    }
}

pub struct TableRowInfo {
    node_id: NodeId = NULL_NODE;
    in_thead: bool = false;
    in_tfoot: bool = false;
}

pub struct TableCellInfo {
    node_id: NodeId = NULL_NODE;
    is_th: bool = false;
}

fn h2m_isAsciiSpace(ch: u8): bool {
    return ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r' || ch == 0x0c;
}

fn h2m_trimAscii(s: []const u8): []const u8 {
    let start: usize = 0;
    while (start < s.len && h2m_isAsciiSpace(s[start])) : (start += 1) {}
    let end: usize = s.len;
    while (end > start && h2m_isAsciiSpace(s[end - 1])) : (end -= 1) {}
    return s[start..end];
}

fn h2m_hasNonSpace(s: []const u8): bool {
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        if (!h2m_isAsciiSpace(s[i])) {
            return true;
        }
    }
    return false;
}

fn h2m_styleIsHidden(style: []const u8): bool {
    if (style.len == 0) {
        return false;
    }
    let display_none = false;
    let display_important = false;
    let visibility_hidden = false;
    let visibility_important = false;

    let pos: usize = 0;
    while (pos < style.len) {
        let semi = pos;
        while (semi < style.len && style[semi] != ';') : (semi += 1) {}
        const decl = style[pos..semi];
        pos = if (semi < style.len) semi + 1 else style.len;

        if (colon := std.mem.indexOfScalar(u8, decl, ':')) {
            const prop = h2m_trimAscii(decl[0..colon]);
            let val = h2m_trimAscii(decl[colon + 1 ..]);
            let important = false;
            if (val.len >= 10) {
                const tail = val[val.len - 10 ..];
                if (std.ascii.eqlIgnoreCase(tail, "!important")) {
                    important = true;
                    val = h2m_trimAscii(val[0 .. val.len - 10]);
                }
            }
            if (std.ascii.eqlIgnoreCase(prop, "display")) {
                if (!display_important || important) {
                    display_none = std.ascii.eqlIgnoreCase(val, "none");
                    display_important = important;
                }
            } else if (std.ascii.eqlIgnoreCase(prop, "visibility")) {
                if (!visibility_important || important) {
                    visibility_hidden = std.ascii.eqlIgnoreCase(val, "hidden") || std.ascii.eqlIgnoreCase(val, "collapse");
                    visibility_important = important;
                }
            }
        }
    }
    return display_none || visibility_hidden;
}

fn h2m_isSkippedTag(tag: []const u8): bool {
    return std.ascii.eqlIgnoreCase(tag, "script") ||
        std.ascii.eqlIgnoreCase(tag, "style") ||
        std.ascii.eqlIgnoreCase(tag, "noscript") ||
        std.ascii.eqlIgnoreCase(tag, "template") ||
        std.ascii.eqlIgnoreCase(tag, "head");
}

fn h2m_isHiddenNode(node: *const NodeData): bool {
    if (node.node_type != NodeType.Element) {
        return false;
    }
    if (h2m_isSkippedTag(node.tag_name)) {
        return true;
    }
    if (node.hasAttribute("hidden")) {
        return true;
    }
    if (aria_hidden := node.getAttribute("aria-hidden")) {
        if (std.ascii.eqlIgnoreCase(h2m_trimAscii(aria_hidden), "true")) {
            return true;
        }
    }
    if (node.is_display_none) {
        return true;
    }
    if (style := node.getAttribute("style")) {
        if (h2m_styleIsHidden(style)) {
            return true;
        }
    }
    return false;
}

fn h2m_isCodeControl(node: *const NodeData): bool {
    if (node.node_type != NodeType.Element) {
        return false;
    }
    if (std.ascii.eqlIgnoreCase(node.tag_name, "button") ||
        std.ascii.eqlIgnoreCase(node.tag_name, "input") ||
        std.ascii.eqlIgnoreCase(node.tag_name, "select") ||
        std.ascii.eqlIgnoreCase(node.tag_name, "textarea"))
    {
        return true;
    }
    if (role := node.getAttribute("role")) {
        if (std.ascii.eqlIgnoreCase(h2m_trimAscii(role), "button")) {
            return true;
        }
    }
    return false;
}

fn h2m_isBlockTag(tag: []const u8): bool {
    return std.ascii.eqlIgnoreCase(tag, "p") ||
        std.ascii.eqlIgnoreCase(tag, "div") ||
        std.ascii.eqlIgnoreCase(tag, "section") ||
        std.ascii.eqlIgnoreCase(tag, "article") ||
        std.ascii.eqlIgnoreCase(tag, "main") ||
        std.ascii.eqlIgnoreCase(tag, "header") ||
        std.ascii.eqlIgnoreCase(tag, "footer") ||
        std.ascii.eqlIgnoreCase(tag, "nav") ||
        std.ascii.eqlIgnoreCase(tag, "aside") ||
        std.ascii.eqlIgnoreCase(tag, "figure") ||
        std.ascii.eqlIgnoreCase(tag, "figcaption") ||
        std.ascii.eqlIgnoreCase(tag, "address") ||
        std.ascii.eqlIgnoreCase(tag, "details") ||
        std.ascii.eqlIgnoreCase(tag, "summary") ||
        std.ascii.eqlIgnoreCase(tag, "dl") ||
        std.ascii.eqlIgnoreCase(tag, "dt") ||
        std.ascii.eqlIgnoreCase(tag, "dd") ||
        std.ascii.eqlIgnoreCase(tag, "form") ||
        std.ascii.eqlIgnoreCase(tag, "fieldset");
}

fn h2m_headingLevel(tag: []const u8): u8 {
    if (tag.len != 2) {
        return 0;
    }
    if (tag[0] != 'h' && tag[0] != 'H') {
        return 0;
    }
    if (tag[1] >= '1' && tag[1] <= '6') {
        return tag[1] - '0';
    }
    return 0;
}

fn h2m_extractLanguageFromClass(class_attr: ([]const u8)?): ([]const u8)? {
    if (class_attr == null) {
        return null;
    }
    const cls = class_attr.?;
    let pos: usize = 0;
    while (pos < cls.len) {
        while (pos < cls.len && h2m_isAsciiSpace(cls[pos])) : (pos += 1) {}
        const start = pos;
        while (pos < cls.len && !h2m_isAsciiSpace(cls[pos])) : (pos += 1) {}
        const token = cls[start..pos];
        if (token.len > 9 && std.mem.startsWith(u8, token, "language-")) {
            return token[9..];
        }
        if (token.len > 5 && std.mem.startsWith(u8, token, "lang-")) {
            return token[5..];
        }
    }
    return null;
}

fn h2m_findCodeLanguage(doc: *const Document, pre_id: NodeId, opts: Html2MdOptions): ([]const u8)? {
    if (pre_id == NULL_NODE || @as(usize, pre_id) >= doc.nodes.items.len) {
        return opts.default_code_language;
    }
    const pre_node = &doc.nodes.items[@as(usize, pre_id)];
    let child = pre_node.first_child;
    while (child != NULL_NODE && @as(usize, child) < doc.nodes.items.len) {
        const cnode = &doc.nodes.items[@as(usize, child)];
        if (cnode.node_type == NodeType.Element && std.ascii.eqlIgnoreCase(cnode.tag_name, "code")) {
            const opt_lang = h2m_extractLanguageFromClass(cnode.getAttribute("class"));
            if (opt_lang != null) {
                return opt_lang;
            }
        }
        child = cnode.next_sibling;
    }
    const pre_lang = h2m_extractLanguageFromClass(pre_node.getAttribute("class"));
    if (pre_lang != null) {
        return pre_lang;
    }
    return opts.default_code_language;
}

fn h2m_longestRun(text: []const u8, marker: u8): usize {
    let longest: usize = 0;
    let current: usize = 0;
    let i: usize = 0;
    while (i < text.len) : (i += 1) {
        if (text[i] == marker) {
            current += 1;
            if (current > longest) {
                longest = current;
            }
        } else {
            current = 0;
        }
    }
    return longest;
}

fn h2m_collectRawText(
    allocator: std.mem.Allocator,
    doc: *const Document,
    node_id: NodeId,
    depth: usize,
    max_depth: usize,
    out: *std.ArrayListUnmanaged(u8),
)! {
    if (node_id == NULL_NODE || @as(usize, node_id) >= doc.nodes.items.len || depth >= max_depth) {
        return;
    }
    const node = &doc.nodes.items[@as(usize, node_id)];
    if (node.node_type == NodeType.Text) {
        out.appendSlice(allocator, node.text_content)?;
        return;
    }
    if (node.node_type != NodeType.Element) {
        return;
    }
    if (h2m_isSkippedTag(node.tag_name) || h2m_isCodeControl(node)) {
        return;
    }
    if (std.ascii.eqlIgnoreCase(node.tag_name, "br")) {
        out.append(allocator, '\n')?;
        return;
    }
    let child = node.first_child;
    while (child != NULL_NODE && @as(usize, child) < doc.nodes.items.len) {
        h2m_collectRawText(allocator, doc, child, depth + 1, max_depth, out)?;
        child = doc.nodes.items[@as(usize, child)].next_sibling;
    }
}

fn h2m_appendEscapedUrl(allocator: std.mem.Allocator, out: *std.ArrayListUnmanaged(u8), url: []const u8)! {
    let i: usize = 0;
    while (i < url.len) : (i += 1) {
        const ch = url[i];
        if (ch == '(' || ch == ')' || ch == '\\') {
            out.append(allocator, '\\')?;
            out.append(allocator, ch)?;
        } else if (ch == ' ') {
            out.appendSlice(allocator, "%20")?;
        } else if (ch == '\t') {
            out.appendSlice(allocator, "%09")?;
        } else if (ch == '\r') {
            out.appendSlice(allocator, "%0D")?;
        } else if (ch == '\n') {
            out.appendSlice(allocator, "%0A")?;
        } else {
            out.append(allocator, ch)?;
        }
    }
}

fn h2m_appendEscapedAlt(allocator: std.mem.Allocator, out: *std.ArrayListUnmanaged(u8), alt: []const u8)! {
    let i: usize = 0;
    while (i < alt.len) : (i += 1) {
        const ch = alt[i];
        if (ch == '[' || ch == ']') {
            out.append(allocator, '\\')?;
            out.append(allocator, ch)?;
        } else if (ch == '\r' || ch == '\n') {
            out.append(allocator, ' ')?;
        } else {
            out.append(allocator, ch)?;
        }
    }
}

fn h2m_parsePositiveInt(s: []const u8): usize? {
    const trimmed = h2m_trimAscii(s);
    if (trimmed.len == 0) {
        return null;
    }
    let idx: usize = 0;
    if (trimmed[0] == '+') {
        idx = 1;
    }
    if (idx >= trimmed.len) {
        return null;
    }
    let val: usize = 0;
    let has_digit = false;
    while (idx < trimmed.len) : (idx += 1) {
        const ch = trimmed[idx];
        if (ch < '0' || ch > '9') {
            break;
        }
        has_digit = true;
        val = val * 10 + @as(usize, ch - '0');
    }
    if (!has_digit) {
        return null;
    }
    return val;
}

fn h2m_getImageSrc(node: *const NodeData): ([]const u8)? {
    const attr_names: [4][]const u8 = [ "src", "data-src", "data-lazy-src", "data-original" ];
    let i: usize = 0;
    while (i < attr_names.len) : (i += 1) {
        const opt = node.getAttribute(attr_names[i]);
        if (opt != null) {
            const t = h2m_trimAscii(opt.?);
            if (t.len > 0 && (i > 0 || !std.ascii.eqlIgnoreCase(t, "about:blank"))) {
                return t;
            }
        }
    }
    return null;
}

fn h2m_getImageAlt(node: *const NodeData): []const u8 {
    const opt_alt = node.getAttribute("alt");
    if (opt_alt != null) {
        return h2m_trimAscii(opt_alt.?);
    }
    const opt_aria = node.getAttribute("aria-label");
    if (opt_aria != null) {
        const t = h2m_trimAscii(opt_aria.?);
        if (t.len > 0) {
            return t;
        }
    }
    const opt_title = node.getAttribute("title");
    if (opt_title != null) {
        const t = h2m_trimAscii(opt_title.?);
        if (t.len > 0) {
            return t;
        }
    }
    return "";
}

fn h2m_isSafeHref(href: []const u8): bool {
    if (href.len == 0) {
        return false;
    }
    if (href.len >= 11 && std.ascii.eqlIgnoreCase(href[0..11], "javascript:")) {
        return false;
    }
    return true;
}

fn h2m_renderChildrenToOwned(
    allocator: std.mem.Allocator,
    doc: *const Document,
    node_id: NodeId,
    depth: usize,
    opts: Html2MdOptions,
    list_depth: usize,
): []u8! {
    let sub = MdWriter.init(allocator);
    defer sub.deinit();
    if (node_id != NULL_NODE && @as(usize, node_id) < doc.nodes.items.len) {
        const node = &doc.nodes.items[@as(usize, node_id)];
        let child = node.first_child;
        while (child != NULL_NODE && @as(usize, child) < doc.nodes.items.len) {
            h2m_convertNode(allocator, doc, child, depth + 1, opts, &sub, list_depth)?;
            child = doc.nodes.items[@as(usize, child)].next_sibling;
        }
    }
    return sub.toOwnedTrimmed();
}

fn h2m_renderWrappedInline(
    allocator: std.mem.Allocator,
    doc: *const Document,
    node_id: NodeId,
    depth: usize,
    opts: Html2MdOptions,
    writer: *MdWriter,
    list_depth: usize,
    marker: []const u8,
)! {
    const inner = h2m_renderChildrenToOwned(allocator, doc, node_id, depth, opts, list_depth)?;
    defer allocator.free(inner);
    if (inner.len == 0) {
        return;
    }
    let wrapped = std.ArrayListUnmanaged(u8).empty;
    defer wrapped.deinit(allocator);
    wrapped.appendSlice(allocator, marker)?;
    wrapped.appendSlice(allocator, inner)?;
    wrapped.appendSlice(allocator, marker)?;
    writer.writeInlineRaw(wrapped.items)?;
}

fn h2m_renderSvgFallback(
    allocator: std.mem.Allocator,
    doc: *const Document,
    node_id: NodeId,
    depth: usize,
    opts: Html2MdOptions,
    writer: *MdWriter,
)! {
    const node = &doc.nodes.items[@as(usize, node_id)];
    if (alt := node.getAttribute("alt")) {
        const t = h2m_trimAscii(alt);
        if (t.len > 0) {
            writer.writeInlineText(t)?;
            return;
        }
    }
    if (aria := node.getAttribute("aria-label")) {
        const t = h2m_trimAscii(aria);
        if (t.len > 0) {
            writer.writeInlineText(t)?;
            return;
        }
    }
    if (title := node.getAttribute("title")) {
        const t = h2m_trimAscii(title);
        if (t.len > 0) {
            writer.writeInlineText(t)?;
            return;
        }
    }
    if (depth + 2 < opts.max_depth) {
        let child = node.first_child;
        while (child != NULL_NODE && @as(usize, child) < doc.nodes.items.len) {
            const cnode = &doc.nodes.items[@as(usize, child)];
            if (cnode.node_type == NodeType.Element && std.ascii.eqlIgnoreCase(cnode.tag_name, "title")) {
                let raw = std.ArrayListUnmanaged(u8).empty;
                defer raw.deinit(allocator);
                h2m_collectRawText(allocator, doc, child, depth + 1, opts.max_depth, &raw)?;
                const trimmed = h2m_trimAscii(raw.items);
                if (trimmed.len > 0) {
                    writer.writeInlineText(trimmed)?;
                    return;
                }
            }
            child = cnode.next_sibling;
        }
    }
}

fn h2m_renderPre(
    allocator: std.mem.Allocator,
    doc: *const Document,
    node_id: NodeId,
    depth: usize,
    opts: Html2MdOptions,
    writer: *MdWriter,
)! {
    let raw = std.ArrayListUnmanaged(u8).empty;
    defer raw.deinit(allocator);
    const node = &doc.nodes.items[@as(usize, node_id)];
    let child = node.first_child;
    while (child != NULL_NODE && @as(usize, child) < doc.nodes.items.len) {
        h2m_collectRawText(allocator, doc, child, depth + 1, opts.max_depth, &raw)?;
        child = doc.nodes.items[@as(usize, child)].next_sibling;
    }
    if (!h2m_hasNonSpace(raw.items)) {
        writer.requestNewlines(2);
        return;
    }

    // Normalize CRLF/CR to LF
    let norm = std.ArrayListUnmanaged(u8).empty;
    defer norm.deinit(allocator);
    let i: usize = 0;
    while (i < raw.items.len) : (i += 1) {
        if (raw.items[i] == '\r') {
            norm.append(allocator, '\n')?;
            if (i + 1 < raw.items.len && raw.items[i + 1] == '\n') {
                i += 1;
            }
        } else {
            norm.append(allocator, raw.items[i])?;
        }
    }

    // Trim single leading newline if present (common in <pre>\n...\n</pre>)
    let code_slice: []const u8 = norm.items;
    if (code_slice.len > 0 && code_slice[0] == '\n') {
        code_slice = code_slice[1..];
    }

    const opt_found_lang = h2m_findCodeLanguage(doc, node_id, opts);
    let lang: []const u8 = "";
    if (opt_found_lang != null) {
        const found_lang = opt_found_lang.?;
        // Truncate language at first newline
        let end_idx: usize = 0;
        while (end_idx < found_lang.len && found_lang[end_idx] != '\n' && found_lang[end_idx] != '\r') : (end_idx += 1) {}
        lang = found_lang[0..end_idx];
    }

    let marker: u8 = '`';
    if (std.mem.indexOfScalar(u8, lang, '`') != null) {
        marker = '~';
    }
    const longest = h2m_longestRun(code_slice, marker);
    let fence_len: usize = 3;
    if (longest + 1 > fence_len) {
        fence_len = longest + 1;
    }

    let block = std.ArrayListUnmanaged(u8).empty;
    defer block.deinit(allocator);

    let f: usize = 0;
    while (f < fence_len) : (f += 1) {
        block.append(allocator, marker)?;
    }
    block.appendSlice(allocator, lang)?;
    block.append(allocator, '\n')?;
    block.appendSlice(allocator, code_slice)?;
    if (code_slice.len > 0 && code_slice[code_slice.len - 1] != '\n') {
        block.append(allocator, '\n')?;
    }
    f = 0;
    while (f < fence_len) : (f += 1) {
        block.append(allocator, marker)?;
    }

    writer.writeBlock(block.items, 2, 2)?;
}

fn h2m_renderInlineCode(
    allocator: std.mem.Allocator,
    doc: *const Document,
    node_id: NodeId,
    depth: usize,
    opts: Html2MdOptions,
    writer: *MdWriter,
)! {
    let raw = std.ArrayListUnmanaged(u8).empty;
    defer raw.deinit(allocator);
    const node = &doc.nodes.items[@as(usize, node_id)];
    let child = node.first_child;
    while (child != NULL_NODE && @as(usize, child) < doc.nodes.items.len) {
        h2m_collectRawText(allocator, doc, child, depth + 1, opts.max_depth, &raw)?;
        child = doc.nodes.items[@as(usize, child)].next_sibling;
    }
    if (raw.items.len == 0) {
        return;
    }

    // Preserve spaces inside inline code; normalize line endings to single space
    let norm = std.ArrayListUnmanaged(u8).empty;
    defer norm.deinit(allocator);
    let i: usize = 0;
    while (i < raw.items.len) : (i += 1) {
        const ch = raw.items[i];
        if (ch == '\r') {
            norm.append(allocator, ' ')?;
            if (i + 1 < raw.items.len && raw.items[i + 1] == '\n') {
                i += 1;
            }
        } else if (ch == '\n') {
            norm.append(allocator, ' ')?;
        } else {
            norm.append(allocator, ch)?;
        }
    }

    const code = norm.items;
    const fence_len = h2m_longestRun(code, '`') + 1;
    let needs_pad = false;
    if (code.len > 0) {
        if (code[0] == '`' || code[code.len - 1] == '`') {
            needs_pad = true;
        } else if (code[0] == ' ' && code[code.len - 1] == ' ' && h2m_hasNonSpace(code)) {
            needs_pad = true;
        }
    }

    let out = std.ArrayListUnmanaged(u8).empty;
    defer out.deinit(allocator);
    let f: usize = 0;
    while (f < fence_len) : (f += 1) {
        out.append(allocator, '`')?;
    }
    if (needs_pad) {
        out.append(allocator, ' ')?;
    }
    out.appendSlice(allocator, code)?;
    if (needs_pad) {
        out.append(allocator, ' ')?;
    }
    f = 0;
    while (f < fence_len) : (f += 1) {
        out.append(allocator, '`')?;
    }

    writer.writeInlineRaw(out.items)?;
}

fn h2m_renderBlockquote(
    allocator: std.mem.Allocator,
    doc: *const Document,
    node_id: NodeId,
    depth: usize,
    opts: Html2MdOptions,
    writer: *MdWriter,
    list_depth: usize,
)! {
    const inner = h2m_renderChildrenToOwned(allocator, doc, node_id, depth, opts, list_depth)?;
    defer allocator.free(inner);
    if (inner.len == 0) {
        return;
    }

    let quoted = std.ArrayListUnmanaged(u8).empty;
    defer quoted.deinit(allocator);

    let pos: usize = 0;
    while (pos <= inner.len) {
        let nl = pos;
        while (nl < inner.len && inner[nl] != '\n') : (nl += 1) {}
        const line = inner[pos..nl];
        if (pos > 0) {
            quoted.append(allocator, '\n')?;
        }
        if (line.len == 0) {
            quoted.append(allocator, '>')?;
        } else {
            quoted.appendSlice(allocator, "> ")?;
            quoted.appendSlice(allocator, line)?;
        }
        if (nl >= inner.len) {
            break;
        }
        pos = nl + 1;
    }

    writer.writeBlock(quoted.items, 2, 2)?;
}

fn h2m_renderList(
    allocator: std.mem.Allocator,
    doc: *const Document,
    node_id: NodeId,
    depth: usize,
    opts: Html2MdOptions,
    writer: *MdWriter,
    list_depth: usize,
    ordered: bool,
)! {
    const node = &doc.nodes.items[@as(usize, node_id)];
    let counter: usize = 1;
    if (ordered) {
        if (start_attr := node.getAttribute("start")) {
            if (parsed := h2m_parsePositiveInt(start_attr)) {
                counter = parsed;
            }
        }
    }

    let list_buf = std.ArrayListUnmanaged(u8).empty;
    defer list_buf.deinit(allocator);
    let item_count: usize = 0;

    let child = node.first_child;
    while (child != NULL_NODE && @as(usize, child) < doc.nodes.items.len) {
        const cnode = &doc.nodes.items[@as(usize, child)];
        if (cnode.node_type == NodeType.Element && !h2m_isHiddenNode(cnode)) {
            if (std.ascii.eqlIgnoreCase(cnode.tag_name, "li")) {
                const item_body = h2m_renderChildrenToOwned(allocator, doc, child, depth + 1, opts, list_depth + 1)?;
                defer allocator.free(item_body);

                let marker_buf: [32]u8 = [0; 32];
                let marker: []const u8 = "- ";
                if (ordered) {
                    marker = std.fmt.bufPrint(&marker_buf, "{d}. ", .{ counter }) catch "1. ";
                    counter += 1;
                }

                if (item_count > 0) {
                    list_buf.append(allocator, '\n')?;
                }
                item_count += 1;

                if (item_body.len == 0) {
                    list_buf.appendSlice(allocator, h2m_trimAscii(marker))?;
                } else {
                    let pos: usize = 0;
                    let first_line = true;
                    while (pos <= item_body.len) {
                        let nl = pos;
                        while (nl < item_body.len && item_body[nl] != '\n') : (nl += 1) {}
                        const line = item_body[pos..nl];
                        if (!first_line) {
                            list_buf.append(allocator, '\n')?;
                        }
                        if (first_line) {
                            list_buf.appendSlice(allocator, marker)?;
                            list_buf.appendSlice(allocator, line)?;
                            first_line = false;
                        } else if (line.len > 0) {
                            let sp: usize = 0;
                            while (sp < marker.len) : (sp += 1) {
                                list_buf.append(allocator, ' ')?;
                            }
                            list_buf.appendSlice(allocator, line)?;
                        }
                        if (nl >= item_body.len) {
                            break;
                        }
                        pos = nl + 1;
                    }
                }
            }
        }
        child = cnode.next_sibling;
    }

    if (list_buf.items.len > 0) {
        const before: u8 = if (list_depth > 0) 1 else 2;
        const after: u8 = if (list_depth > 0) 1 else 2;
        writer.writeBlock(list_buf.items, before, after)?;
    }
}

fn h2m_tableCellSeparator(node: *const NodeData): []const u8 {
    if (align_attr := node.getAttribute("align")) {
        const t = h2m_trimAscii(align_attr);
        if (std.ascii.eqlIgnoreCase(t, "left")) {
            return ":---";
        }
        if (std.ascii.eqlIgnoreCase(t, "right")) {
            return "---:";
        }
        if (std.ascii.eqlIgnoreCase(t, "center")) {
            return ":---:";
        }
    }
    return "---";
}

fn h2m_collectTableRows(
    allocator: std.mem.Allocator,
    doc: *const Document,
    table_id: NodeId,
    rows: *std.ArrayListUnmanaged(TableRowInfo),
)! {
    const tnode = &doc.nodes.items[@as(usize, table_id)];
    let child = tnode.first_child;
    while (child != NULL_NODE && @as(usize, child) < doc.nodes.items.len) {
        const cnode = &doc.nodes.items[@as(usize, child)];
        if (cnode.node_type == NodeType.Element && !h2m_isHiddenNode(cnode)) {
            if (std.ascii.eqlIgnoreCase(cnode.tag_name, "tr")) {
                rows.append(allocator, TableRowInfo{
                    node_id: child,
                    in_thead: false,
                    in_tfoot: false,
                })?;
            } else if (std.ascii.eqlIgnoreCase(cnode.tag_name, "thead") ||
                std.ascii.eqlIgnoreCase(cnode.tag_name, "tbody") ||
                std.ascii.eqlIgnoreCase(cnode.tag_name, "tfoot"))
            {
                const is_thead = std.ascii.eqlIgnoreCase(cnode.tag_name, "thead");
                const is_tfoot = std.ascii.eqlIgnoreCase(cnode.tag_name, "tfoot");
                let rchild = cnode.first_child;
                while (rchild != NULL_NODE && @as(usize, rchild) < doc.nodes.items.len) {
                    const rnode = &doc.nodes.items[@as(usize, rchild)];
                    if (rnode.node_type == NodeType.Element && !h2m_isHiddenNode(rnode) && std.ascii.eqlIgnoreCase(rnode.tag_name, "tr")) {
                        rows.append(allocator, TableRowInfo{
                            node_id: rchild,
                            in_thead: is_thead,
                            in_tfoot: is_tfoot,
                        })?;
                    }
                    rchild = rnode.next_sibling;
                }
            }
        }
        child = cnode.next_sibling;
    }
}

fn h2m_appendTableCellText(allocator: std.mem.Allocator, out: *std.ArrayListUnmanaged(u8), cell_text: []const u8)! {
    let pos: usize = 0;
    let line_idx: usize = 0;
    while (pos <= cell_text.len) {
        let nl = pos;
        while (nl < cell_text.len && cell_text[nl] != '\n') : (nl += 1) {}
        if (line_idx > 0) {
            out.appendSlice(allocator, "<br>")?;
        }
        const line = h2m_trimAscii(cell_text[pos..nl]);
        let i: usize = 0;
        while (i < line.len) : (i += 1) {
            if (line[i] == '|') {
                out.appendSlice(allocator, "\\|")?;
            } else {
                out.append(allocator, line[i])?;
            }
        }
        line_idx += 1;
        if (nl >= cell_text.len) {
            break;
        }
        pos = nl + 1;
    }
}

fn h2m_renderTable(
    allocator: std.mem.Allocator,
    doc: *const Document,
    table_id: NodeId,
    depth: usize,
    opts: Html2MdOptions,
    writer: *MdWriter,
    list_depth: usize,
)! {
    const tnode = &doc.nodes.items[@as(usize, table_id)];
    if (role := tnode.getAttribute("role")) {
        const rt = h2m_trimAscii(role);
        if (std.ascii.eqlIgnoreCase(rt, "presentation") || std.ascii.eqlIgnoreCase(rt, "none")) {
            let c = tnode.first_child;
            while (c != NULL_NODE && @as(usize, c) < doc.nodes.items.len) {
                h2m_convertNode(allocator, doc, c, depth + 1, opts, writer, list_depth)?;
                c = doc.nodes.items[@as(usize, c)].next_sibling;
            }
            return;
        }
    }

    // Render caption if present
    let cap_child = tnode.first_child;
    while (cap_child != NULL_NODE && @as(usize, cap_child) < doc.nodes.items.len) {
        const cnode = &doc.nodes.items[@as(usize, cap_child)];
        if (cnode.node_type == NodeType.Element && !h2m_isHiddenNode(cnode) && std.ascii.eqlIgnoreCase(cnode.tag_name, "caption")) {
            const cap_text = h2m_renderChildrenToOwned(allocator, doc, cap_child, depth + 1, opts, list_depth)?;
            defer allocator.free(cap_text);
            if (cap_text.len > 0) {
                writer.writeBlock(cap_text, 2, 2)?;
            }
            break;
        }
        cap_child = cnode.next_sibling;
    }

    let rows = std.ArrayListUnmanaged(TableRowInfo).empty;
    defer rows.deinit(allocator);
    h2m_collectTableRows(allocator, doc, table_id, &rows)?;
    if (rows.items.len == 0) {
        return;
    }

    // Determine column count, separators, and whether first row is a header
    let max_cols: usize = 0;
    let separators = std.ArrayListUnmanaged([]const u8).empty;
    defer separators.deinit(allocator);
    let has_header = false;

    let r_idx: usize = 0;
    while (r_idx < rows.items.len) : (r_idx += 1) {
        const rinfo = rows.items[r_idx];
        const rnode = &doc.nodes.items[@as(usize, rinfo.node_id)];
        let col_count: usize = 0;
        let all_th = true;
        let cell = rnode.first_child;
        while (cell != NULL_NODE && @as(usize, cell) < doc.nodes.items.len) {
            const cnode = &doc.nodes.items[@as(usize, cell)];
            if (cnode.node_type == NodeType.Element && !h2m_isHiddenNode(cnode)) {
                const is_th = std.ascii.eqlIgnoreCase(cnode.tag_name, "th");
                const is_td = std.ascii.eqlIgnoreCase(cnode.tag_name, "td");
                if (is_th || is_td) {
                    if (!is_th) {
                        all_th = false;
                    }
                    if (col_count >= separators.items.len) {
                        separators.append(allocator, h2m_tableCellSeparator(cnode))?;
                    }
                    col_count += 1;
                }
            }
            cell = cnode.next_sibling;
        }
        if (col_count > max_cols) {
            max_cols = col_count;
        }
        if (r_idx == 0 && col_count > 0) {
            has_header = rinfo.in_thead || (!rinfo.in_tfoot && all_th);
        }
    }

    if (max_cols == 0) {
        return;
    }

    let table_buf = std.ArrayListUnmanaged(u8).empty;
    defer table_buf.deinit(allocator);

    if (!has_header) {
        // Synthesize empty header row + separator
        table_buf.append(allocator, '|')?;
        let c: usize = 0;
        while (c < max_cols) : (c += 1) {
            table_buf.appendSlice(allocator, "  |")?;
        }
        table_buf.appendSlice(allocator, "\n|")?;
        c = 0;
        while (c < max_cols) : (c += 1) {
            table_buf.append(allocator, ' ')?;
            const sep = if (c < separators.items.len) separators.items[c] else "---";
            table_buf.appendSlice(allocator, sep)?;
            table_buf.appendSlice(allocator, " |")?;
        }
    }

    r_idx = 0;
    let emitted_rows: usize = 0;
    while (r_idx < rows.items.len) : (r_idx += 1) {
        const rinfo = rows.items[r_idx];
        const rnode = &doc.nodes.items[@as(usize, rinfo.node_id)];
        let cells = std.ArrayListUnmanaged(TableCellInfo).empty;
        defer cells.deinit(allocator);

        let cell = rnode.first_child;
        while (cell != NULL_NODE && @as(usize, cell) < doc.nodes.items.len) {
            const cnode = &doc.nodes.items[@as(usize, cell)];
            if (cnode.node_type == NodeType.Element && !h2m_isHiddenNode(cnode)) {
                const is_th = std.ascii.eqlIgnoreCase(cnode.tag_name, "th");
                const is_td = std.ascii.eqlIgnoreCase(cnode.tag_name, "td");
                if (is_th || is_td) {
                    cells.append(allocator, TableCellInfo{
                        node_id: cell,
                        is_th: is_th,
                    })?;
                }
            }
            cell = cnode.next_sibling;
        }
        if (cells.items.len == 0) {
            continue;
        }

        if (table_buf.items.len > 0) {
            table_buf.append(allocator, '\n')?;
        }
        table_buf.append(allocator, '|')?;
        let c: usize = 0;
        while (c < max_cols) : (c += 1) {
            table_buf.append(allocator, ' ')?;
            if (c < cells.items.len) {
                const cell_md = h2m_renderChildrenToOwned(allocator, doc, cells.items[c].node_id, depth + 2, opts, 0)?;
                defer allocator.free(cell_md);
                h2m_appendTableCellText(allocator, &table_buf, cell_md)?;
            }
            table_buf.appendSlice(allocator, " |")?;
        }

        if (emitted_rows == 0 && has_header) {
            table_buf.appendSlice(allocator, "\n|")?;
            c = 0;
            while (c < max_cols) : (c += 1) {
                table_buf.append(allocator, ' ')?;
                const sep = if (c < separators.items.len) separators.items[c] else "---";
                table_buf.appendSlice(allocator, sep)?;
                table_buf.appendSlice(allocator, " |")?;
            }
        }
        emitted_rows += 1;
    }

    if (table_buf.items.len > 0) {
        writer.writeBlock(table_buf.items, 2, 2)?;
    }
}

fn h2m_convertNode(
    allocator: std.mem.Allocator,
    doc: *const Document,
    node_id: NodeId,
    depth: usize,
    opts: Html2MdOptions,
    writer: *MdWriter,
    list_depth: usize,
)! {
    if (node_id == NULL_NODE || @as(usize, node_id) >= doc.nodes.items.len || depth >= opts.max_depth) {
        return;
    }
    const node = &doc.nodes.items[@as(usize, node_id)];

    if (node.node_type == NodeType.Comment) {
        return;
    }
    if (node.node_type == NodeType.Text) {
        writer.writeInlineText(node.text_content)?;
        return;
    }
    if (node.node_type == NodeType.Document) {
        let child = node.first_child;
        while (child != NULL_NODE && @as(usize, child) < doc.nodes.items.len) {
            h2m_convertNode(allocator, doc, child, depth + 1, opts, writer, list_depth)?;
            child = doc.nodes.items[@as(usize, child)].next_sibling;
        }
        return;
    }

    // Element node
    if (h2m_isHiddenNode(node)) {
        return;
    }

    const tag = node.tag_name;

    // SVG: skip unless alt / aria-label / title
    if (std.ascii.eqlIgnoreCase(tag, "svg")) {
        h2m_renderSvgFallback(allocator, doc, node_id, depth, opts, writer)?;
        return;
    }

    // Headings h1..h6
    const hlevel = h2m_headingLevel(tag);
    if (hlevel > 0) {
        const inner = h2m_renderChildrenToOwned(allocator, doc, node_id, depth, opts, 0)?;
        defer allocator.free(inner);
        if (inner.len > 0) {
            let hbuf = std.ArrayListUnmanaged(u8).empty;
            defer hbuf.deinit(allocator);
            let k: u8 = 0;
            while (k < hlevel) : (k += 1) {
                hbuf.append(allocator, '#')?;
            }
            hbuf.append(allocator, ' ')?;
            let i: usize = 0;
            while (i < inner.len) : (i += 1) {
                if (inner[i] == '\n' || inner[i] == '\r') {
                    hbuf.append(allocator, ' ')?;
                } else {
                    hbuf.append(allocator, inner[i])?;
                }
            }
            writer.writeBlock(hbuf.items, 2, 2)?;
        }
        return;
    }

    // Line break
    if (std.ascii.eqlIgnoreCase(tag, "br")) {
        writer.writeHardBreak()?;
        return;
    }

    // Horizontal rule
    if (std.ascii.eqlIgnoreCase(tag, "hr")) {
        writer.writeBlock("---", 2, 2)?;
        return;
    }

    // Preformatted code block
    if (std.ascii.eqlIgnoreCase(tag, "pre")) {
        h2m_renderPre(allocator, doc, node_id, depth, opts, writer)?;
        return;
    }

    // Inline code
    if (std.ascii.eqlIgnoreCase(tag, "code")) {
        h2m_renderInlineCode(allocator, doc, node_id, depth, opts, writer)?;
        return;
    }

    // Blockquote
    if (std.ascii.eqlIgnoreCase(tag, "blockquote")) {
        h2m_renderBlockquote(allocator, doc, node_id, depth, opts, writer, list_depth)?;
        return;
    }

    // Lists
    if (std.ascii.eqlIgnoreCase(tag, "ul")) {
        h2m_renderList(allocator, doc, node_id, depth, opts, writer, list_depth, false)?;
        return;
    }
    if (std.ascii.eqlIgnoreCase(tag, "ol")) {
        h2m_renderList(allocator, doc, node_id, depth, opts, writer, list_depth, true)?;
        return;
    }

    // Tables
    if (std.ascii.eqlIgnoreCase(tag, "table")) {
        h2m_renderTable(allocator, doc, node_id, depth, opts, writer, list_depth)?;
        return;
    }

    // Inline formatting
    if (std.ascii.eqlIgnoreCase(tag, "strong") || std.ascii.eqlIgnoreCase(tag, "b")) {
        h2m_renderWrappedInline(allocator, doc, node_id, depth, opts, writer, list_depth, "**")?;
        return;
    }
    if (std.ascii.eqlIgnoreCase(tag, "em") || std.ascii.eqlIgnoreCase(tag, "i")) {
        h2m_renderWrappedInline(allocator, doc, node_id, depth, opts, writer, list_depth, "*")?;
        return;
    }
    if (std.ascii.eqlIgnoreCase(tag, "del") || std.ascii.eqlIgnoreCase(tag, "s") || std.ascii.eqlIgnoreCase(tag, "strike")) {
        h2m_renderWrappedInline(allocator, doc, node_id, depth, opts, writer, list_depth, "~~")?;
        return;
    }

    // Links
    if (std.ascii.eqlIgnoreCase(tag, "a")) {
        const inner = h2m_renderChildrenToOwned(allocator, doc, node_id, depth, opts, list_depth)?;
        defer allocator.free(inner);

        const opt_aria = node.getAttribute("aria-label");
        const opt_title = node.getAttribute("title");
        let label: []const u8 = inner;
        if (label.len == 0) {
            if (opt_aria != null) {
                label = h2m_trimAscii(opt_aria.?);
            } else if (opt_title != null) {
                label = h2m_trimAscii(opt_title.?);
            }
        }

        if (opts.include_links) {
            if (raw_href := node.getAttribute("href")) {
                const href = h2m_trimAscii(raw_href);
                if (h2m_isSafeHref(href) && label.len > 0) {
                    let link_buf = std.ArrayListUnmanaged(u8).empty;
                    defer link_buf.deinit(allocator);
                    link_buf.append(allocator, '[')?;
                    link_buf.appendSlice(allocator, label)?;
                    link_buf.appendSlice(allocator, "](")?;
                    h2m_appendEscapedUrl(allocator, &link_buf, href)?;
                    link_buf.append(allocator, ')')?;
                    writer.writeInlineRaw(link_buf.items)?;
                    return;
                }
            }
        }

        if (label.len > 0) {
            writer.writeInlineRaw(label)?;
        }
        return;
    }

    // Images
    if (std.ascii.eqlIgnoreCase(tag, "img")) {
        if (!opts.include_images) {
            return;
        }
        const alt = h2m_getImageAlt(node);
        if (src := h2m_getImageSrc(node)) {
            let img_buf = std.ArrayListUnmanaged(u8).empty;
            defer img_buf.deinit(allocator);
            img_buf.appendSlice(allocator, "![")?;
            h2m_appendEscapedAlt(allocator, &img_buf, alt)?;
            img_buf.appendSlice(allocator, "](")?;
            h2m_appendEscapedUrl(allocator, &img_buf, src)?;
            img_buf.append(allocator, ')')?;
            writer.writeInlineRaw(img_buf.items)?;
        } else if (alt.len > 0) {
            writer.writeInlineText(alt)?;
        }
        return;
    }

    // Generic block elements
    if (h2m_isBlockTag(tag)) {
        const sep: u8 = if (std.ascii.eqlIgnoreCase(tag, "p")) 2 else 2;
        writer.requestNewlines(sep);
        let child = node.first_child;
        while (child != NULL_NODE && @as(usize, child) < doc.nodes.items.len) {
            h2m_convertNode(allocator, doc, child, depth + 1, opts, writer, list_depth)?;
            child = doc.nodes.items[@as(usize, child)].next_sibling;
        }
        writer.requestNewlines(sep);
        return;
    }

    // Default: pass through children (html, body, span, etc.)
    let child = node.first_child;
    while (child != NULL_NODE && @as(usize, child) < doc.nodes.items.len) {
        h2m_convertNode(allocator, doc, child, depth + 1, opts, writer, list_depth)?;
        child = doc.nodes.items[@as(usize, child)].next_sibling;
    }
}

pub fn nodeToMarkdown(
    allocator: std.mem.Allocator,
    doc: *const Document,
    root: NodeId,
    opts: Html2MdOptions,
): []u8! {
    let writer = MdWriter.init(allocator);
    defer writer.deinit();
    if (root != NULL_NODE && @as(usize, root) < doc.nodes.items.len) {
        h2m_convertNode(allocator, doc, root, 0, opts, &writer, 0)?;
    }
    return writer.toOwnedTrimmed();
}

pub fn documentToMarkdown(
    allocator: std.mem.Allocator,
    doc: *const Document,
    opts: Html2MdOptions,
): []u8! {
    let root = doc.root_element;
    if (root == NULL_NODE && doc.nodes.items.len > 1) {
        root = 1;
    }
    return nodeToMarkdown(allocator, doc, root, opts);
}
