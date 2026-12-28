// src/dom/dom.cp
// CapSurf Zero-Cycle Arena DOM Tree (Milestone 1)
// Uses contiguous array storage indexed by 32-bit NodeId (u32), saving 40% memory
// over pointer-linked trees, eliminating borrow conflicts, and enabling cache-friendly
// O(N) linear array scanning for querySelector / querySelectorAll.

import { HtmlParser } from "../html/parser.cp";
import { OwnedBytes, ManagedVec, ManagedStringMap, RaiiColError } from "cap:col";

pub type NodeId = u32;
pub type StringSlice = []const u8;

pub const NULL_NODE: NodeId = 0;

pub const MAX_ATTRS_PER_NODE: usize = 16;
pub const MAX_CLASSES_PER_NODE: usize = 16;

pub const DEFAULT_STRING_SLAB_SIZE: usize = 4096;
pub const MAX_STRING_SLAB_SIZE: usize = 65536;

pub struct StringArena {
    slabs: ManagedVec<[]u8>;
    curr_idx: usize = 0;
    cursor: usize = 0;
    next_slab_size: usize = DEFAULT_STRING_SLAB_SIZE;
    total_bytes: usize = 0;

    static fn init(allocator: std.mem.Allocator): StringArena {
        return StringArena {
            slabs: ManagedVec<[]u8>.init(allocator),
        };
    }

    fn deinit(*_, allocator: std.mem.Allocator) {
        for (slab of _.slabs.items) {
            // Low-level slab arena allocator teardown.
            unsafe {
                allocator.free(slab);
            }
        }
        _.slabs.deinit();
        _.curr_idx = 0;
        _.cursor = 0;
        _.total_bytes = 0;
    }

    fn alloc(*_, allocator: std.mem.Allocator, len: usize): ([]u8)! {
        if (len == 0) {
            // Low-level slab arena returns empty owned slice.
            return unsafe { allocator.alloc(u8, 0) };
        }
        if (_.slabs.items.len > 0) {
            const curr = _.slabs.items[_.curr_idx];
            if (_.cursor + len <= curr.len) {
                const out = curr[_.cursor .. _.cursor + len];
                _.cursor += len;
                _.total_bytes += len;
                return out;
            }
        }
        let slab_size = _.next_slab_size;
        if (len > slab_size) {
            slab_size = len;
        }
        // Low-level slab arena allocation owned by `_.slabs`.
        const new_slab = unsafe { allocator.alloc(u8, slab_size) }?;
        errdefer unsafe {
            allocator.free(new_slab);
        }
        _.slabs.push(new_slab)?;
        _.curr_idx = _.slabs.items.len - 1;
        _.cursor = len;
        _.total_bytes += len;
        if (_.next_slab_size < MAX_STRING_SLAB_SIZE) {
            const doubled = _.next_slab_size * 2;
            _.next_slab_size = if (doubled > MAX_STRING_SLAB_SIZE) MAX_STRING_SLAB_SIZE else doubled;
        }
        return new_slab[0..len];
    }

    fn dupe(*_, allocator: std.mem.Allocator, s: []const u8): ([]const u8)! {
        if (s.len == 0) {
            return "";
        }
        const buf = _.alloc(allocator, s.len)?;
        @memcpy(buf, s);
        return buf;
    }

    fn concat(*_, allocator: std.mem.Allocator, a: []const u8, b: []const u8): ([]const u8)! {
        if (a.len == 0 && b.len == 0) {
            return "";
        }
        const buf = _.alloc(allocator, a.len + b.len)?;
        if (a.len > 0) {
            @memcpy(buf[0..a.len], a);
        }
        if (b.len > 0) {
            @memcpy(buf[a.len .. a.len + b.len], b);
        }
        return buf;
    }
}

pub enum NodeType {
    Document,
    Element,
    Text,
    Comment,
    ProcessingInstruction,
    DocumentFragment,
}

pub struct Attr {
    name: []const u8 = "";
    value: []const u8 = "";
    namespace: []const u8 = "";
}

pub struct IdEntry {
    primary: NodeId = NULL_NODE;
    dup_count: u32 = 0;
}

pub fn containsDisplayNone(style: []const u8): bool {
    if (style.len < 12) return false;
    let i: usize = 0;
    while (i + 12 <= style.len) : (i += 1) {
        if (std.ascii.eqlIgnoreCase(style[i .. i + 7], "display")) {
            let j = i + 7;
            while (j < style.len && (style[j] == ' ' || style[j] == '\t' || style[j] == '\r' || style[j] == '\n')) : (j += 1) {}
            if (j < style.len && style[j] == ':') {
                j += 1;
                while (j < style.len && (style[j] == ' ' || style[j] == '\t' || style[j] == '\r' || style[j] == '\n')) : (j += 1) {}
                if (j + 4 <= style.len && std.ascii.eqlIgnoreCase(style[j .. j + 4], "none")) {
                    const after = j + 4;
                    if (after == style.len || style[after] == ';' || style[after] == '!' || style[after] == ' ' || style[after] == '\t' || style[after] == '\r' || style[after] == '\n') {
                        return true;
                    }
                }
            }
        }
    }
    return false;
}

pub struct NodeData {
    id: NodeId = NULL_NODE;
    node_type: NodeType = NodeType.Element;

    // 4-byte index links (20 bytes total vs 40+ bytes for 64-bit pointers)
    parent: NodeId = NULL_NODE;
    first_child: NodeId = NULL_NODE;
    last_child: NodeId = NULL_NODE;
    prev_sibling: NodeId = NULL_NODE;
    next_sibling: NodeId = NULL_NODE;
    shadow_root: NodeId = NULL_NODE;

    // Precomputed structural indices for O(1) :first-child, :last-child, :only-child, :nth-child
    child_element_count: u32 = 0;
    element_index_in_parent: u32 = 0; // 1-based index among Element siblings

    // Fast-reject hash for tag name (lowercase FNV-1a 32-bit)
    local_name_hash: u32 = 0;

    // Element identity & attributes
    tag_name: []const u8 = "";
    namespace: []const u8 = "";
    id_attr: []const u8 = "";
    class_attr: []const u8 = "";
    inline_style: []const u8 = "";
    text_content: []const u8 = "";

    classes: [16][]const u8 = [""; 16];
    class_count: usize = 0;

    attrs: [16]Attr = [Attr{}; 16];
    attr_count: usize = 0;
    cryptographic_nonce: []const u8 = "";

    needs_restyle: bool = false;
    needs_layout: bool = false;
    is_display_none: bool = false;
    popover_open: bool = false;
    overlay_transition_in: bool = false;
    overlay_transition_out: bool = false;
    manual_slot_assignment: bool = false;
    manual_slot: NodeId = NULL_NODE;
    parser_form_owner: NodeId = NULL_NODE;
    checked_state: bool? = null;
    selected_state: bool? = null;
    disabled_state: bool? = null;
    source_line: u32 = 0;

    static fn extractLocalName(tag: []const u8): []const u8 {
        if (colon_idx := std.mem.indexOfScalar(u8, tag, ':')) {
            if (colon_idx + 1 < tag.len) {
                return tag[colon_idx + 1 .. tag.len];
            }
        }
        return tag;
    }

    static fn hashLowerAscii(s: []const u8): u32 {
        let h: u32 = 2166136261;
        let i: usize = 0;
        while (i < s.len) : (i += 1) {
            const c = std.ascii.toLower(s[i]);
            h = (h ^ @as(u32, c)) *% 16777619;
        }
        return h;
    }

    fn isElement(): bool {
        return _.node_type == NodeType.Element;
    }

    fn hasTag(tag: []const u8): bool {
        if (_.node_type != NodeType.Element) {
            return false;
        }
        if (tag.len == 1 && tag[0] == '*') {
            return true;
        }
        if (_.tag_name.len != tag.len) {
            return false;
        }
        if (_.local_name_hash != NodeData.hashLowerAscii(NodeData.extractLocalName(tag))) {
            return false;
        }
        return std.ascii.eqlIgnoreCase(_.tag_name, tag);
    }

    fn hasId(target_id: []const u8): bool {
        if (_.id_attr.len != target_id.len) {
            return false;
        }
        return std.mem.eql(u8, _.id_attr, target_id);
    }

    fn hasClass(cls: []const u8): bool {
        if (cls.len == 0 || _.class_count == 0) {
            return false;
        }
        let i: usize = 0;
        while (i < _.class_count) : (i += 1) {
            if (std.mem.eql(u8, _.classes[i], cls)) {
                return true;
            }
        }
        return false;
    }

    fn hasAttrInAttrs(name: []const u8): bool {
        let i: usize = 0;
        while (i < _.attr_count) : (i += 1) {
            if (std.ascii.eqlIgnoreCase(_.attrs[i].name, name)) {
                return true;
            }
        }
        return false;
    }

    fn getAttribute(attr_name: []const u8): ([]const u8)? {
        if (std.ascii.eqlIgnoreCase(attr_name, "id") && _.id_attr.len > 0) {
            return _.id_attr;
        }
        if (std.ascii.eqlIgnoreCase(attr_name, "class") && _.class_attr.len > 0) {
            return _.class_attr;
        }
        if (std.ascii.eqlIgnoreCase(attr_name, "style") && _.inline_style.len > 0) {
            return _.inline_style;
        }
        let i: usize = 0;
        while (i < _.attr_count) : (i += 1) {
            if (std.ascii.eqlIgnoreCase(_.attrs[i].name, attr_name)) {
                return _.attrs[i].value;
            }
        }
        return null;
    }

    fn getCryptographicNonce(): []const u8 {
        if (_.cryptographic_nonce.len > 0) {
            return _.cryptographic_nonce;
        }
        return _.getAttribute("nonce") ?? "";
    }

    fn getAttributeNS(ns: []const u8, local_name: []const u8): ([]const u8)? {
        let i: usize = 0;
        while (i < _.attr_count) : (i += 1) {
            const attr_name = _.attrs[i].name;
            let attr_local = attr_name;
            if (idx := std.mem.indexOfScalar(u8, attr_name, ':')) {
                attr_local = attr_name[idx + 1 ..];
            }
            if (!std.mem.eql(u8, attr_local, local_name)) {
                continue;
            }
            if (_.attrs[i].namespace.len > 0) {
                if (std.mem.eql(u8, _.attrs[i].namespace, ns)) {
                    return _.attrs[i].value;
                }
            } else {
                if (std.mem.startsWith(u8, attr_name, "xlink:") && std.mem.eql(u8, ns, "http://www.w3.org/1999/xlink")) {
                    return _.attrs[i].value;
                } else if (std.mem.startsWith(u8, attr_name, "xml:") && std.mem.eql(u8, ns, "http://www.w3.org/XML/1998/namespace")) {
                    return _.attrs[i].value;
                } else if ((std.mem.startsWith(u8, attr_name, "xmlns:") || std.mem.eql(u8, attr_name, "xmlns")) && std.mem.eql(u8, ns, "http://www.w3.org/2000/xmlns/")) {
                    return _.attrs[i].value;
                } else if (ns.len == 0 && std.mem.indexOfScalar(u8, attr_name, ':') == null) {
                    return _.attrs[i].value;
                }
            }
        }
        return null;
    }

    fn getAttributeNames(allocator: std.mem.Allocator): []StringSlice! {
        let names = ManagedVec<StringSlice>.init(allocator);
        let i: usize = 0;
        while (i < _.attr_count) : (i += 1) {
            names.push(_.attrs[i].name) catch unreachable;
        }
        if (_.id_attr.len > 0 && !_.hasAttrInAttrs("id")) {
            names.push("id") catch unreachable;
        }
        if (_.class_attr.len > 0 && !_.hasAttrInAttrs("class")) {
            names.push("class") catch unreachable;
        }
        if (_.inline_style.len > 0 && !_.hasAttrInAttrs("style")) {
            names.push("style") catch unreachable;
        }
        return names.toOwnedSlice();
    }

    fn hasAttribute(attr_name: []const u8): bool {
        return _.getAttribute(attr_name) != null;
    }

    fn isChecked(): bool {
        if (_.node_type != NodeType.Element) {
            return false;
        }
        if (std.ascii.eqlIgnoreCase(_.tag_name, "input")) {
            if (t := _.getAttribute("type")) {
                if (!std.ascii.eqlIgnoreCase(t, "checkbox") && !std.ascii.eqlIgnoreCase(t, "radio")) {
                    return false;
                }
            } else {
                return false;
            }
            if (v := _.checked_state) {
                return v;
            }
            return _.hasAttribute("checked");
        }
        if (std.ascii.eqlIgnoreCase(_.tag_name, "option")) {
            if (v := _.selected_state) {
                return v;
            }
            return _.hasAttribute("selected");
        }
        return false;
    }

    fn canBeDisabled(): bool {
        if (_.node_type != NodeType.Element) {
            return false;
        }
        return std.ascii.eqlIgnoreCase(_.tag_name, "button") ||
            std.ascii.eqlIgnoreCase(_.tag_name, "input") ||
            std.ascii.eqlIgnoreCase(_.tag_name, "select") ||
            std.ascii.eqlIgnoreCase(_.tag_name, "textarea") ||
            std.ascii.eqlIgnoreCase(_.tag_name, "fieldset") ||
            std.ascii.eqlIgnoreCase(_.tag_name, "optgroup") ||
            std.ascii.eqlIgnoreCase(_.tag_name, "option");
    }

    fn hasOwnDisabled(): bool {
        if (v := _.disabled_state) {
            return v;
        }
        return _.hasAttribute("disabled");
    }

    fn setAttribute(*_, name: []const u8, value: []const u8) {
        if (std.ascii.eqlIgnoreCase(name, "id")) {
            _.id_attr = value;
        } else if (std.ascii.eqlIgnoreCase(name, "class")) {
            _.setClassName(value);
        } else if (std.ascii.eqlIgnoreCase(name, "style")) {
            _.inline_style = value;
            _.is_display_none = containsDisplayNone(value);
        }

        let i: usize = 0;
        while (i < _.attr_count) : (i += 1) {
            if (std.ascii.eqlIgnoreCase(_.attrs[i].name, name)) {
                _.attrs[i].value = value;
                return;
            }
        }
        if (_.attr_count < MAX_ATTRS_PER_NODE) {
            _.attrs[_.attr_count] = Attr { name: name, value: value };
            _.attr_count += 1;
        }
    }

    fn setAttributeNS(*_, ns: []const u8, qualified_name: []const u8, value: []const u8) {
        let target_local = qualified_name;
        if (idx := std.mem.indexOfScalar(u8, qualified_name, ':')) {
            target_local = qualified_name[idx + 1 ..];
        }

        let i: usize = 0;
        while (i < _.attr_count) : (i += 1) {
            const attr_name = _.attrs[i].name;
            let attr_local = attr_name;
            if (idx := std.mem.indexOfScalar(u8, attr_name, ':')) {
                attr_local = attr_name[idx + 1 ..];
            }
            if (!std.mem.eql(u8, attr_local, target_local)) {
                continue;
            }
            let ns_match = false;
            if (_.attrs[i].namespace.len > 0) {
                ns_match = std.mem.eql(u8, _.attrs[i].namespace, ns);
            } else {
                if (std.mem.startsWith(u8, attr_name, "xlink:") && std.mem.eql(u8, ns, "http://www.w3.org/1999/xlink")) {
                    ns_match = true;
                } else if (std.mem.startsWith(u8, attr_name, "xml:") && std.mem.eql(u8, ns, "http://www.w3.org/XML/1998/namespace")) {
                    ns_match = true;
                } else if ((std.mem.startsWith(u8, attr_name, "xmlns:") || std.mem.eql(u8, attr_name, "xmlns")) && std.mem.eql(u8, ns, "http://www.w3.org/2000/xmlns/")) {
                    ns_match = true;
                } else if (ns.len == 0 && std.mem.indexOfScalar(u8, attr_name, ':') == null) {
                    ns_match = true;
                }
            }
            if (ns_match) {
                _.attrs[i].name = qualified_name;
                _.attrs[i].value = value;
                _.attrs[i].namespace = ns;
                if (std.ascii.eqlIgnoreCase(qualified_name, "id")) {
                    _.id_attr = value;
                } else if (std.ascii.eqlIgnoreCase(qualified_name, "class")) {
                    _.setClassName(value);
                } else if (std.ascii.eqlIgnoreCase(qualified_name, "style")) {
                    _.inline_style = value;
                    _.is_display_none = containsDisplayNone(value);
                }
                return;
            }
        }

        if (_.attr_count < MAX_ATTRS_PER_NODE) {
            _.attrs[_.attr_count] = Attr { name: qualified_name, value: value, namespace: ns };
            _.attr_count += 1;
        }
        if (std.ascii.eqlIgnoreCase(qualified_name, "id")) {
            _.id_attr = value;
        } else if (std.ascii.eqlIgnoreCase(qualified_name, "class")) {
            _.setClassName(value);
        } else if (std.ascii.eqlIgnoreCase(qualified_name, "style")) {
            _.inline_style = value;
            _.is_display_none = containsDisplayNone(value);
        }
    }

    fn removeAttribute(*_, name: []const u8): bool {
        let special_cleared = false;
        if (std.ascii.eqlIgnoreCase(name, "id")) {
            if (_.id_attr.len > 0) special_cleared = true;
            _.id_attr = "";
        } else if (std.ascii.eqlIgnoreCase(name, "class")) {
            if (_.class_attr.len > 0 || _.class_count > 0) special_cleared = true;
            _.class_attr = "";
            _.class_count = 0;
        } else if (std.ascii.eqlIgnoreCase(name, "style")) {
            if (_.inline_style.len > 0) special_cleared = true;
            _.inline_style = "";
            _.is_display_none = false;
        }

        let i: usize = 0;
        while (i < _.attr_count) : (i += 1) {
            if (std.ascii.eqlIgnoreCase(_.attrs[i].name, name)) {
                let j = i;
                while (j + 1 < _.attr_count) : (j += 1) {
                    _.attrs[j] = _.attrs[j + 1];
                }
                _.attr_count -= 1;
                return true;
            }
        }
        return special_cleared;
    }

    fn removeAttributeNS(*_, ns: []const u8, local_name: []const u8): bool {
        let i: usize = 0;
        while (i < _.attr_count) : (i += 1) {
            const attr_name = _.attrs[i].name;
            let attr_local = attr_name;
            if (idx := std.mem.indexOfScalar(u8, attr_name, ':')) {
                attr_local = attr_name[idx + 1 ..];
            }
            if (!std.mem.eql(u8, attr_local, local_name)) {
                continue;
            }
            let ns_match = false;
            if (_.attrs[i].namespace.len > 0) {
                ns_match = std.mem.eql(u8, _.attrs[i].namespace, ns);
            } else {
                if (std.mem.startsWith(u8, attr_name, "xlink:") && std.mem.eql(u8, ns, "http://www.w3.org/1999/xlink")) {
                    ns_match = true;
                } else if (std.mem.startsWith(u8, attr_name, "xml:") && std.mem.eql(u8, ns, "http://www.w3.org/XML/1998/namespace")) {
                    ns_match = true;
                } else if ((std.mem.startsWith(u8, attr_name, "xmlns:") || std.mem.eql(u8, attr_name, "xmlns")) && std.mem.eql(u8, ns, "http://www.w3.org/2000/xmlns/")) {
                    ns_match = true;
                } else if (ns.len == 0 && std.mem.indexOfScalar(u8, attr_name, ':') == null) {
                    ns_match = true;
                }
            }
            if (ns_match) {
                if (std.ascii.eqlIgnoreCase(attr_name, "id")) {
                    _.id_attr = "";
                } else if (std.ascii.eqlIgnoreCase(attr_name, "class")) {
                    _.class_attr = "";
                    _.class_count = 0;
                } else if (std.ascii.eqlIgnoreCase(attr_name, "style")) {
                    _.inline_style = "";
                    _.is_display_none = false;
                }
                let j = i;
                while (j + 1 < _.attr_count) : (j += 1) {
                    _.attrs[j] = _.attrs[j + 1];
                }
                _.attr_count -= 1;
                return true;
            }
        }
        return false;
    }

    fn setClassName(*_, class_str: []const u8) {
        _.class_attr = class_str;
        _.class_count = 0;
        let it = std.mem.tokenizeAny(u8, class_str, " \t\r\n");
        while (tok := it.next()) {
            if (_.class_count >= MAX_CLASSES_PER_NODE) {
                break;
            }
            _.classes[_.class_count] = tok;
            _.class_count += 1;
        }
        let i: usize = 0;
        while (i < _.attr_count) : (i += 1) {
            if (std.ascii.eqlIgnoreCase(_.attrs[i].name, "class")) {
                _.attrs[i].value = class_str;
                return;
            }
        }
    }
}

pub struct ElementHandle {
    doc: *Document;
    node_id: NodeId;

    static fn init(doc: *Document, node_id: NodeId): ElementHandle {
        return ElementHandle { doc: doc, node_id: node_id };
    }

    fn id(): NodeId {
        return _.node_id;
    }

    fn tagName(): []const u8 {
        return _.doc.nodes.items[_.node_id].tag_name;
    }

    fn getAttribute(name: []const u8): ([]const u8)? {
        return _.doc.getAttribute(_.node_id, name);
    }

    fn getAttributeNS(ns: []const u8, local_name: []const u8): ([]const u8)? {
        return _.doc.getAttributeNS(_.node_id, ns, local_name);
    }

    fn setAttributeNS(*_, ns: []const u8, qualified_name: []const u8, value: []const u8) {
        _.doc.setAttributeNS(_.node_id, ns, qualified_name, value);
    }

    fn removeAttributeNS(*_, ns: []const u8, local_name: []const u8): bool {
        return _.doc.removeAttributeNS(_.node_id, ns, local_name);
    }

    fn getAttributeNames(): []StringSlice! {
        return _.doc.getAttributeNames(_.node_id);
    }

    fn setAttribute(*_, name: []const u8, value: []const u8) {
        _.doc.setAttribute(_.node_id, name, value);
    }

    fn removeAttribute(*_, name: []const u8): bool {
        return _.doc.removeAttribute(_.node_id, name);
    }

    fn setId(*_, id_val: []const u8) {
        _.doc.setId(_.node_id, id_val);
    }

    fn setClassName(*_, cls: []const u8) {
        _.doc.setClassName(_.node_id, cls);
    }

    fn setInlineStyle(*_, style_str: []const u8) {
        _.doc.setInlineStyle(_.node_id, style_str);
    }

    fn appendChild(*_, child_id: NodeId) {
        _.doc.appendChild(_.node_id, child_id);
    }

    fn insertBefore(*_, child_id: NodeId, ref_id: NodeId) {
        _.doc.insertBefore(_.node_id, child_id, ref_id);
    }

    fn replaceChild(*_, new_child_id: NodeId, old_child_id: NodeId) {
        _.doc.replaceChild(_.node_id, new_child_id, old_child_id);
    }

    fn cloneNode(*_, deep: bool): NodeId! {
        return _.doc.cloneNode(_.node_id, deep);
    }

    fn getInnerHtml(): ([]const u8)! {
        return _.doc.getInnerHtml(_.node_id);
    }

    fn setInnerHtml(*_, html: []const u8)! {
        return _.doc.setInnerHtml(_.node_id, html);
    }

    fn getOuterHtml(): ([]const u8)! {
        return _.doc.getOuterHtml(_.node_id);
    }
}

pub struct HtmlSerializer {
    doc: *const Document;
    buf: OwnedBytes;

    static fn init(doc: *const Document): HtmlSerializer {
        return HtmlSerializer {
            doc: doc,
            buf: OwnedBytes.init(doc.allocator),
        };
    }

    static fn isVoidTag(tag: []const u8): bool {
        if (tag.len == 2) {
            return std.ascii.eqlIgnoreCase(tag, "br") || std.ascii.eqlIgnoreCase(tag, "hr");
        }
        if (tag.len == 3) {
            return std.ascii.eqlIgnoreCase(tag, "col") || std.ascii.eqlIgnoreCase(tag, "img") || std.ascii.eqlIgnoreCase(tag, "wbr");
        }
        if (tag.len == 4) {
            return std.ascii.eqlIgnoreCase(tag, "area") || std.ascii.eqlIgnoreCase(tag, "base") || std.ascii.eqlIgnoreCase(tag, "link") || std.ascii.eqlIgnoreCase(tag, "meta");
        }
        if (tag.len == 5) {
            return std.ascii.eqlIgnoreCase(tag, "embed") || std.ascii.eqlIgnoreCase(tag, "input") || std.ascii.eqlIgnoreCase(tag, "param") || std.ascii.eqlIgnoreCase(tag, "track");
        }
        if (tag.len == 6) {
            return std.ascii.eqlIgnoreCase(tag, "source");
        }
        return false;
    }

    static fn isRawTextTag(tag: []const u8): bool {
        return std.ascii.eqlIgnoreCase(tag, "script") || std.ascii.eqlIgnoreCase(tag, "style");
    }

    fn serializeNode(*_, node_id: NodeId)! {
        if (node_id == NULL_NODE || @as(usize, node_id) >= _.doc.nodes.items.len) {
            return;
        }
        const node = &_.doc.nodes.items[@as(usize, node_id)];
        switch (node.node_type) {
            NodeType.Text => {
                let is_raw = false;
                if (node.parent != NULL_NODE && @as(usize, node.parent) < _.doc.nodes.items.len) {
                    const ptag = _.doc.nodes.items[@as(usize, node.parent)].tag_name;
                    if (HtmlSerializer.isRawTextTag(ptag)) {
                        is_raw = true;
                    }
                }
                if (is_raw) {
                    _.buf.appendSlice(node.text_content)?;
                } else {
                    let i: usize = 0;
                    while (i < node.text_content.len) : (i += 1) {
                        const c = node.text_content[i];
                        if (c == 0xC2 && i + 1 < node.text_content.len && node.text_content[i + 1] == 0xA0) {
                            _.buf.appendSlice("&nbsp;")?;
                            i += 1;
                            continue;
                        }
                        switch (c) {
                            '&' => _.buf.appendSlice("&amp;")?,
                            '<' => _.buf.appendSlice("&lt;")?,
                            '>' => _.buf.appendSlice("&gt;")?,
                            else => _.buf.appendByte(c)?,
                        }
                    }
                }
            },
            NodeType.Comment => {
                _.buf.appendSlice("<!--")?;
                _.buf.appendSlice(node.text_content)?;
                _.buf.appendSlice("-->")?;
            },
            NodeType.ProcessingInstruction => {
                _.buf.appendSlice("<?")?;
                _.buf.appendSlice(node.tag_name)?;
                if (node.text_content.len > 0) {
                    _.buf.appendByte(' ')?;
                    _.buf.appendSlice(node.text_content)?;
                }
                _.buf.appendSlice("?>")?;
            },
            NodeType.Element => {
                _.buf.appendByte('<')?;
                _.buf.appendSlice(node.tag_name)?;

                let i: usize = 0;
                while (i < node.attr_count) : (i += 1) {
                    const aname = node.attrs[i].name;
                    const avalue = node.attrs[i].value;
                    _.buf.appendByte(' ')?;
                    _.buf.appendSlice(aname)?;
                    _.buf.appendSlice("=\"")?;
                    let j: usize = 0;
                    while (j < avalue.len) : (j += 1) {
                        const ac = avalue[j];
                        if (ac == 0xC2 && j + 1 < avalue.len && avalue[j + 1] == 0xA0) {
                            _.buf.appendSlice("&nbsp;")?;
                            j += 1;
                            continue;
                        }
                        switch (ac) {
                            '&' => _.buf.appendSlice("&amp;")?,
                            '"' => _.buf.appendSlice("&quot;")?,
                            '<' => _.buf.appendSlice("&lt;")?,
                            '>' => _.buf.appendSlice("&gt;")?,
                            else => _.buf.appendByte(ac)?,
                        }
                    }
                    _.buf.appendByte('"')?;
                }

                if (node.id_attr.len > 0 && !node.hasAttrInAttrs("id")) {
                    _.buf.appendSlice(" id=\"")?;
                    _.buf.appendSlice(node.id_attr)?;
                    _.buf.appendByte('"')?;
                }
                if (node.class_attr.len > 0 && !node.hasAttrInAttrs("class")) {
                    _.buf.appendSlice(" class=\"")?;
                    _.buf.appendSlice(node.class_attr)?;
                    _.buf.appendByte('"')?;
                }
                if (node.inline_style.len > 0 && !node.hasAttrInAttrs("style")) {
                    _.buf.appendSlice(" style=\"")?;
                    _.buf.appendSlice(node.inline_style)?;
                    _.buf.appendByte('"')?;
                }

                _.buf.appendByte('>')?;

                if (HtmlSerializer.isVoidTag(node.tag_name)) {
                    return;
                }

                let child = node.first_child;
                while (child != NULL_NODE) {
                    const next_child = _.doc.nodes.items[@as(usize, child)].next_sibling;
                    _.serializeNode(child)?;
                    child = next_child;
                }

                _.buf.appendSlice("</")?;
                _.buf.appendSlice(node.tag_name)?;
                _.buf.appendByte('>')?;
            },
            NodeType.Document, NodeType.DocumentFragment => {
                let child = node.first_child;
                while (child != NULL_NODE) {
                    const next_child = _.doc.nodes.items[@as(usize, child)].next_sibling;
                    _.serializeNode(child)?;
                    child = next_child;
                }
            },
        }
    }
}

pub struct ManualSlotEntry {
    slot_id: NodeId = NULL_NODE;
    node_id: NodeId = NULL_NODE;
}

// Compatibility wrapper preserving `.items` and `.append(alloc, id)` for `tree_builder.cp`.
pub struct LeadingCommentsList {
    items: []NodeId = &.{};
    buf: ManagedVec<NodeId>;

    static fn init(allocator: std.mem.Allocator): LeadingCommentsList {
        return LeadingCommentsList {
            buf: ManagedVec<NodeId>.init(allocator),
        };
    }

    fn append(*_, allocator: std.mem.Allocator, item: NodeId): RaiiColError!void {
        * = allocator;
        _.buf.push(item)?;
        _.items = _.buf.items;
    }

    fn deinit(*_) {
        _.buf.deinit();
        _.items = _.buf.items;
    }
}

pub struct Document {
    allocator: std.mem.Allocator;
    str_arena: StringArena;
    nodes: ManagedVec<NodeData>;
    damaged_nodes: ManagedVec<NodeId>;
    leading_comments: LeadingCommentsList;
    manual_slot_order: ManagedVec<ManualSlotEntry>;
    id_map: ManagedStringMap<IdEntry>;
    paint_damage_marked: bool = false;
    mutation_seq: u32 = 1;
    root_element: NodeId = NULL_NODE;
    focused_node: NodeId = NULL_NODE;
    hovered_node: NodeId = NULL_NODE;
    target_fragment: []const u8 = "";
    in_quirks_mode: bool = false;
    has_doctype: bool = false;
    doctype_name: []const u8 = "";
    doctype_public_id: []const u8 = "";
    doctype_system_id: []const u8 = "";

    static fn init(allocator: std.mem.Allocator): Document! {
        let doc = Document {
            allocator: allocator,
            str_arena: StringArena.init(allocator),
            nodes: ManagedVec<NodeData>.init(allocator),
            damaged_nodes: ManagedVec<NodeId>.init(allocator),
            leading_comments: LeadingCommentsList.init(allocator),
            manual_slot_order: ManagedVec<ManualSlotEntry>.init(allocator),
            id_map: ManagedStringMap<IdEntry>.init(allocator),
            paint_damage_marked: false,
            mutation_seq: 1,
            root_element: NULL_NODE,
            focused_node: NULL_NODE,
            hovered_node: NULL_NODE,
        };
        // Slot 0 is reserved for NULL_NODE sentinel
        doc.nodes.push(NodeData {
            id: NULL_NODE,
            node_type: NodeType.Document,
            tag_name: "#null",
        })?;
        return doc;
    }

    fn deinit(*_) {
        _.id_map.deinit();
        _.nodes.deinit();
        _.damaged_nodes.deinit();
        _.leading_comments.deinit();
        _.manual_slot_order.deinit();
        _.str_arena.deinit(_.allocator);
    }

    fn allocString(*_, s: []const u8): ([]const u8)! {
        return _.str_arena.dupe(_.allocator, s);
    }

    fn concatString(*_, a: []const u8, b: []const u8): ([]const u8)! {
        return _.str_arena.concat(_.allocator, a, b);
    }

    fn idMapAdd(*_, id_val: []const u8, node_id: NodeId) {
        if (id_val.len == 0) return;
        if (*entry := _.id_map.getPtr(id_val)) {
            if (entry.dup_count == 0) {
                entry.primary = node_id;
            }
            entry.dup_count += 1;
            return;
        }
        _.id_map.put(id_val, IdEntry {
            primary: node_id,
            dup_count: 1,
        }) catch {};
    }

    fn idMapRemove(*_, id_val: []const u8, node_id: NodeId) {
        if (id_val.len == 0) return;
        if (*entry := _.id_map.getPtr(id_val)) {
            if (entry.dup_count <= 1) {
                * = _.id_map.fetchRemove(id_val);
            } else {
                entry.dup_count -= 1;
                if (entry.primary == node_id) {
                    entry.primary = NULL_NODE;
                }
            }
        }
    }

    fn nodeCount(): usize {
        return _.nodes.items.len;
    }

    fn getNode(node_id: NodeId): NodeData? {
        if (node_id == NULL_NODE || @as(usize, node_id) >= _.nodes.items.len) {
            return null;
        }
        return _.nodes.items[@as(usize, node_id)];
    }

    fn getNodeMut(*_, node_id: NodeId): (*NodeData)? {
        if (node_id == NULL_NODE || @as(usize, node_id) >= _.nodes.items.len) {
            return null;
        }
        return &_.nodes.items[@as(usize, node_id)];
    }

    fn createElement(*_, tag_name: []const u8): NodeId! {
        const new_id: NodeId = @intCast(_.nodes.items.len);
        const local_name = NodeData.extractLocalName(tag_name);
        let node = NodeData {
            id: new_id,
            node_type: NodeType.Element,
            tag_name: tag_name,
            local_name_hash: NodeData.hashLowerAscii(local_name),
        };
        _.nodes.push(node)?;
        if (_.root_element == NULL_NODE) {
            _.root_element = new_id;
        }
        return new_id;
    }

    fn createElementWithAttrs(
        *_,
        tag_name: []const u8,
        id_val: []const u8,
        class_val: []const u8,
        inline_style: []const u8,
    ): NodeId! {
        const nid = _.createElement(tag_name)?;
        if (id_val.len > 0) {
            _.setId(nid, id_val);
        }
        if (class_val.len > 0) {
            _.setClassName(nid, class_val);
        }
        if (inline_style.len > 0) {
            _.setInlineStyle(nid, inline_style);
        }
        return nid;
    }

    fn createTextNode(*_, text: []const u8): NodeId! {
        const new_id: NodeId = @intCast(_.nodes.items.len);
        const node = NodeData {
            id: new_id,
            node_type: NodeType.Text,
            tag_name: "#text",
            text_content: text,
        };
        _.nodes.push(node)?;
        return new_id;
    }

    fn createCommentNode(*_, comment: []const u8): NodeId! {
        const new_id: NodeId = @intCast(_.nodes.items.len);
        const node = NodeData {
            id: new_id,
            node_type: NodeType.Comment,
            tag_name: "#comment",
            text_content: comment,
        };
        _.nodes.push(node)?;
        return new_id;
    }

    fn createProcessingInstructionNode(*_, target: []const u8, data: []const u8): NodeId! {
        const new_id: NodeId = @intCast(_.nodes.items.len);
        const node = NodeData {
            id: new_id,
            node_type: NodeType.ProcessingInstruction,
            tag_name: target,
            text_content: data,
        };
        _.nodes.push(node)?;
        return new_id;
    }

    fn createDocumentFragment(*_): NodeId! {
        const new_id: NodeId = @intCast(_.nodes.items.len);
        const node = NodeData {
            id: new_id,
            node_type: NodeType.DocumentFragment,
            tag_name: "#document-fragment",
        };
        _.nodes.push(node)?;
        return new_id;
    }

    fn attachShadowRoot(*_, host_nid: NodeId): NodeId! {
        if (host_nid == NULL_NODE || @as(usize, host_nid) >= _.nodes.items.len) {
            return NULL_NODE;
        }
        const existing = _.nodes.items[@as(usize, host_nid)].shadow_root;
        if (existing != NULL_NODE && @as(usize, existing) < _.nodes.items.len) {
            return existing;
        }
        const new_id: NodeId = @intCast(_.nodes.items.len);
        const sr_node = NodeData {
            id: new_id,
            node_type: NodeType.Document,
            parent: host_nid,
            tag_name: "#shadow-root",
        };
        _.nodes.push(sr_node)?;
        _.nodes.items[@as(usize, host_nid)].shadow_root = new_id;
        _.mutation_seq += 1;
        _.recordDamage(host_nid);
        return new_id;
    }

    fn setShadowSlotAssignment(*_, shadow_nid: NodeId, is_manual: bool) {
        if (shadow_nid == NULL_NODE || @as(usize, shadow_nid) >= _.nodes.items.len) return;
        _.nodes.items[@as(usize, shadow_nid)].manual_slot_assignment = is_manual;
        _.mutation_seq += 1;
        _.recordDamage(shadow_nid);
    }

    fn setManualSlotAssigned(*_, slot_nid: NodeId, assigned: []const NodeId) {
        if (slot_nid == NULL_NODE || @as(usize, slot_nid) >= _.nodes.items.len) return;
        let wi: usize = 0;
        let ri: usize = 0;
        while (ri < _.manual_slot_order.items.len) : (ri += 1) {
            const entry = _.manual_slot_order.items[ri];
            if (entry.slot_id == slot_nid) {
                if (@as(usize, entry.node_id) < _.nodes.items.len && _.nodes.items[@as(usize, entry.node_id)].manual_slot == slot_nid) {
                    _.nodes.items[@as(usize, entry.node_id)].manual_slot = NULL_NODE;
                }
                continue;
            }
            _.manual_slot_order.items[wi] = entry;
            wi += 1;
        }
        _.manual_slot_order.truncate(wi);

        let ai: usize = 0;
        while (ai < assigned.len) : (ai += 1) {
            const nid = assigned[ai];
            if (nid == NULL_NODE || @as(usize, nid) >= _.nodes.items.len) continue;
            const prev_slot = _.nodes.items[@as(usize, nid)].manual_slot;
            if (prev_slot == slot_nid) continue;
            if (prev_slot != NULL_NODE) {
                let swi: usize = 0;
                let sri: usize = 0;
                while (sri < _.manual_slot_order.items.len) : (sri += 1) {
                    const e = _.manual_slot_order.items[sri];
                    if (e.slot_id == prev_slot && e.node_id == nid) continue;
                    _.manual_slot_order.items[swi] = e;
                    swi += 1;
                }
                _.manual_slot_order.truncate(swi);
            }
            _.nodes.items[@as(usize, nid)].manual_slot = slot_nid;
            _.manual_slot_order.push(ManualSlotEntry { slot_id: slot_nid, node_id: nid }) catch {};
        }
        _.mutation_seq += 1;
        _.recordDamage(slot_nid);
    }

    fn cloneElementNode(*_, node_id: NodeId): NodeId! {
        if (node_id == NULL_NODE || @as(usize, node_id) >= _.nodes.items.len) {
            return NULL_NODE;
        }
        const src = &_.nodes.items[@as(usize, node_id)];
        const new_id: NodeId = @intCast(_.nodes.items.len);
        const clone = NodeData {
            id: new_id,
            node_type: src.node_type,
            tag_name: src.tag_name,
            local_name_hash: src.local_name_hash,
            id_attr: src.id_attr,
            class_attr: src.class_attr,
            inline_style: src.inline_style,
            classes: src.classes,
            class_count: src.class_count,
            attrs: src.attrs,
            attr_count: src.attr_count,
            cryptographic_nonce: src.cryptographic_nonce,
            is_display_none: src.is_display_none,
            popover_open: false,
            overlay_transition_in: false,
            overlay_transition_out: false,
            shadow_root: NULL_NODE,
        };
        const cloned_id = clone.id_attr;
        _.nodes.push(clone)?;
        if (cloned_id.len > 0) {
            _.idMapAdd(cloned_id, new_id);
        }
        return new_id;
    }

    fn cloneNode(*_, node_id: NodeId, deep: bool): NodeId! {
        if (node_id == NULL_NODE || @as(usize, node_id) >= _.nodes.items.len) {
            return NULL_NODE;
        }

        const sn_type = _.nodes.items[@as(usize, node_id)].node_type;
        const sn_text = _.nodes.items[@as(usize, node_id)].text_content;
        const sn_first_child = _.nodes.items[@as(usize, node_id)].first_child;

        let new_id: NodeId = NULL_NODE;

        if (sn_type == NodeType.Element) {
            new_id = _.cloneElementNode(node_id)?;
        } else if (sn_type == NodeType.Text) {
            new_id = _.createTextNode(sn_text)?;
        } else if (sn_type == NodeType.Comment) {
            new_id = _.createCommentNode(sn_text)?;
        } else if (sn_type == NodeType.DocumentFragment) {
            new_id = _.createDocumentFragment()?;
        } else {
            return NULL_NODE;
        }

        if (deep) {
            let child = sn_first_child;
            while (child != NULL_NODE) {
                const next_child = _.nodes.items[@as(usize, child)].next_sibling;
                const clone_child = _.cloneNode(child, true)?;
                _.appendChild(new_id, clone_child);
                child = next_child;
            }
        }
        return new_id;
    }

    fn getAttributeNS(node_id: NodeId, ns: []const u8, local_name: []const u8): ([]const u8)? {
        if (n := _.getNode(node_id)) {
            return n.getAttributeNS(ns, local_name);
        }
        return null;
    }

    fn setId(*_, node_id: NodeId, id_val: []const u8) {
        _.setAttribute(node_id, "id", id_val);
    }

    fn setClassName(*_, node_id: NodeId, class_val: []const u8) {
        if (*n := _.getNodeMut(node_id)) {
            n.setAttribute("class", class_val);
        }
    }

    fn setInlineStyle(*_, node_id: NodeId, style_val: []const u8) {
        if (*n := _.getNodeMut(node_id)) {
            n.setAttribute("style", style_val);
        }
    }

    fn markPaintDamage(*_) {
        _.damaged_nodes.clearRetainingCapacity();
        _.paint_damage_marked = true;
    }

    fn recordDamage(*_, node_id: NodeId) {
        if (!_.paint_damage_marked) return;
        if (node_id == NULL_NODE || @as(usize, node_id) >= _.nodes.items.len) return;
        let i: usize = 0;
        while (i < _.damaged_nodes.items.len) : (i += 1) {
            if (_.damaged_nodes.items[i] == node_id) return;
        }
        _.damaged_nodes.push(node_id) catch {};
    }

    fn isLineageOrSubtree(node_id: NodeId, target_id: NodeId): bool {
        if (target_id == NULL_NODE) return false;
        if (node_id == target_id) return true;

        let cur = target_id;
        while (cur != NULL_NODE && @as(usize, cur) < _.nodes.items.len) {
            if (cur == node_id) return true;
            cur = _.nodes.items[@as(usize, cur)].parent;
        }

        cur = node_id;
        while (cur != NULL_NODE && @as(usize, cur) < _.nodes.items.len) {
            if (cur == target_id) return true;
            cur = _.nodes.items[@as(usize, cur)].parent;
        }

        return false;
    }

    fn isNodeDisplayNone(node_id: NodeId): bool {
        let cur = node_id;
        while (cur != NULL_NODE && @as(usize, cur) < _.nodes.items.len) {
            const n = &_.nodes.items[@as(usize, cur)];
            if (n.is_display_none) return true;
            if (n.inline_style.len > 0 && containsDisplayNone(n.inline_style)) return true;
            cur = n.parent;
        }
        return false;
    }

    fn setAttribute(*_, node_id: NodeId, name: []const u8, value: []const u8) {
        _.mutation_seq += 1;
        _.recordDamage(node_id);
        const is_id = std.ascii.eqlIgnoreCase(name, "id");
        let old_id: []const u8 = "";
        let found = false;
        if (*n := _.getNodeMut(node_id)) {
            found = true;
            if (is_id) {
                old_id = n.id_attr;
            }
            n.setAttribute(name, value);
        }
        if (found && is_id && !std.mem.eql(u8, old_id, value)) {
            _.idMapRemove(old_id, node_id);
            _.idMapAdd(value, node_id);
        }
        if (std.ascii.eqlIgnoreCase(name, "dir") || std.ascii.eqlIgnoreCase(name, "lang")) {
            _.markSubtreeNeedsRestyle(node_id);
        }
    }

    fn setAttributeNS(*_, node_id: NodeId, ns: []const u8, qualified_name: []const u8, value: []const u8) {
        _.mutation_seq += 1;
        _.recordDamage(node_id);
        const is_id = std.ascii.eqlIgnoreCase(qualified_name, "id");
        let old_id: []const u8 = "";
        let found = false;
        if (*n := _.getNodeMut(node_id)) {
            found = true;
            if (is_id) {
                old_id = n.id_attr;
            }
            n.setAttributeNS(ns, qualified_name, value);
        }
        if (found && is_id && !std.mem.eql(u8, old_id, value)) {
            _.idMapRemove(old_id, node_id);
            _.idMapAdd(value, node_id);
        }
        let local_name = qualified_name;
        if (idx := std.mem.indexOfScalar(u8, qualified_name, ':')) {
            local_name = qualified_name[idx + 1 ..];
        }
        if (std.ascii.eqlIgnoreCase(local_name, "dir") || std.ascii.eqlIgnoreCase(local_name, "lang")) {
            _.markSubtreeNeedsRestyle(node_id);
        }
    }

    fn removeAttribute(*_, node_id: NodeId, name: []const u8): bool {
        _.mutation_seq += 1;
        _.recordDamage(node_id);
        const is_id = std.ascii.eqlIgnoreCase(name, "id");
        let old_id: []const u8 = "";
        let res = false;
        if (*n := _.getNodeMut(node_id)) {
            if (is_id) {
                old_id = n.id_attr;
            }
            res = n.removeAttribute(name);
        }
        if (is_id && old_id.len > 0) {
            _.idMapRemove(old_id, node_id);
        }
        if (std.ascii.eqlIgnoreCase(name, "dir") || std.ascii.eqlIgnoreCase(name, "lang")) {
            _.markSubtreeNeedsRestyle(node_id);
        }
        return res;
    }

    fn removeAttributeNS(*_, node_id: NodeId, ns: []const u8, local_name: []const u8): bool {
        _.mutation_seq += 1;
        _.recordDamage(node_id);
        let old_id: []const u8 = "";
        let id_cleared = false;
        let res = false;
        if (*n := _.getNodeMut(node_id)) {
            old_id = n.id_attr;
            res = n.removeAttributeNS(ns, local_name);
            if (res && old_id.len > 0 && n.id_attr.len == 0) {
                id_cleared = true;
            }
        }
        if (id_cleared) {
            _.idMapRemove(old_id, node_id);
        }
        if (std.ascii.eqlIgnoreCase(local_name, "dir") || std.ascii.eqlIgnoreCase(local_name, "lang")) {
            _.markSubtreeNeedsRestyle(node_id);
        }
        return res;
    }

    pub fn markSubtreeNeedsRestyle(*_, node_id: NodeId) {
        if (node_id == NULL_NODE || @as(usize, node_id) >= _.nodes.items.len) return;
        const parent_id = _.nodes.items[@as(usize, node_id)].parent;
        let scope_id = node_id;
        if (parent_id != NULL_NODE && @as(usize, parent_id) < _.nodes.items.len) {
            if (_.nodes.items[@as(usize, parent_id)].isElement()) {
                scope_id = parent_id;
            }
        }
        _.markNodeAndDescendantsRestyle(scope_id);
    }

    fn markNodeAndDescendantsRestyle(*_, root_id: NodeId) {
        if (root_id == NULL_NODE || @as(usize, root_id) >= _.nodes.items.len) return;
        let stack: [128]NodeId = [NULL_NODE; 128];
        let stack_len: usize = 0;
        stack[stack_len] = root_id;
        stack_len += 1;

        while (stack_len > 0) {
            stack_len -= 1;
            const cur_id = stack[stack_len];
            if (cur_id == NULL_NODE || @as(usize, cur_id) >= _.nodes.items.len) continue;
            _.nodes.items[@as(usize, cur_id)].needs_restyle = true;
            _.nodes.items[@as(usize, cur_id)].needs_layout = true;
            _.recordDamage(cur_id);

            let child = _.nodes.items[@as(usize, cur_id)].first_child;
            while (child != NULL_NODE && @as(usize, child) < _.nodes.items.len) : (child = _.nodes.items[@as(usize, child)].next_sibling) {
                if (stack_len < stack.len) {
                    stack[stack_len] = child;
                    stack_len += 1;
                }
            }
        }
    }

    fn findSlotInSubtree(root_id: NodeId, slot_name: []const u8): NodeId {
        if (root_id == NULL_NODE || @as(usize, root_id) >= _.nodes.items.len) return NULL_NODE;
        let ch = _.nodes.items[@as(usize, root_id)].first_child;
        while (ch != NULL_NODE && @as(usize, ch) < _.nodes.items.len) {
            const cn = &_.nodes.items[@as(usize, ch)];
            if (cn.isElement()) {
                if (cn.hasTag("slot")) {
                    const sname = cn.getAttribute("name") ?? "";
                    if (std.mem.eql(u8, sname, slot_name)) return ch;
                }
                const found = _.findSlotInSubtree(ch, slot_name);
                if (found != NULL_NODE) return found;
            }
            ch = cn.next_sibling;
        }
        return NULL_NODE;
    }

    pub fn resolveFlatTreeParent(node_id: NodeId): NodeId {
        if (node_id == NULL_NODE || @as(usize, node_id) >= _.nodes.items.len) return NULL_NODE;
        const node = &_.nodes.items[@as(usize, node_id)];
        const p = node.parent;
        if (p == NULL_NODE || @as(usize, p) >= _.nodes.items.len) return NULL_NODE;
        const p_node = &_.nodes.items[@as(usize, p)];
        if (p_node.shadow_root != NULL_NODE && @as(usize, p_node.shadow_root) < _.nodes.items.len) {
            const want_slot = if (node.isElement()) (node.getAttribute("slot") ?? "") else "";
            const slot_id = _.findSlotInSubtree(p_node.shadow_root, want_slot);
            if (slot_id != NULL_NODE) return slot_id;
        }
        if (p_node.node_type == NodeType.Document && std.mem.eql(u8, p_node.tag_name, "#shadow-root")) {
            return p_node.parent;
        }
        return p;
    }

    fn isTargetElement(node_id: NodeId): bool {
        if (_.target_fragment.len == 0 || node_id == NULL_NODE || @as(usize, node_id) >= _.nodes.items.len) return false;
        const node = &_.nodes.items[@as(usize, node_id)];
        if (!node.isElement()) return false;
        if (id_val := node.getAttribute("id")) {
            if (std.mem.eql(u8, id_val, _.target_fragment)) return true;
        }
        if (std.ascii.eqlIgnoreCase(node.tag_name, "a")) {
            if (nm := node.getAttribute("name")) {
                if (std.mem.eql(u8, nm, _.target_fragment)) return true;
            }
        }
        return false;
    }

    pub fn matchesDir(node_id: NodeId, raw_want: []const u8): bool {
        const want = std.mem.trim(u8, raw_want, " \t\r\n");
        if (want.len == 0) return false;
        const want_rtl = std.ascii.eqlIgnoreCase(want, "rtl");
        const want_ltr = std.ascii.eqlIgnoreCase(want, "ltr");
        if (!want_rtl && !want_ltr) return false;

        let cur = node_id;
        let hops: usize = 0;
        while (cur != NULL_NODE && @as(usize, cur) < _.nodes.items.len && hops < 128) : (hops += 1) {
            const node = &_.nodes.items[@as(usize, cur)];
            if (node.isElement()) {
                if (dir_attr := node.getAttribute("dir")) {
                    const d = std.mem.trim(u8, dir_attr, " \t\r\n'\"");
                    if (std.ascii.eqlIgnoreCase(d, "rtl")) {
                        return want_rtl;
                    } else if (std.ascii.eqlIgnoreCase(d, "ltr")) {
                        return want_ltr;
                    } else if (std.ascii.eqlIgnoreCase(d, "auto")) {
                        const auto_dir = _.getAutoDirection(cur);
                        if (std.ascii.eqlIgnoreCase(auto_dir, "rtl")) {
                            return want_rtl;
                        } else {
                            return want_ltr;
                        }
                    }
                }
            }
            cur = _.resolveFlatTreeParent(cur);
        }

        // HTML default directionality is LTR
        return want_ltr;
    }

    fn isInFirstLegendOfFieldset(node_id: NodeId, fieldset_id: NodeId): bool {
        const fs = &_.nodes.items[@as(usize, fieldset_id)];
        let first_legend: NodeId = NULL_NODE;
        let ch = fs.first_child;
        while (ch != NULL_NODE && @as(usize, ch) < _.nodes.items.len) {
            const cnode = &_.nodes.items[@as(usize, ch)];
            if (cnode.node_type == NodeType.Element && std.ascii.eqlIgnoreCase(cnode.tag_name, "legend")) {
                first_legend = ch;
                break;
            }
            ch = cnode.next_sibling;
        }
        if (first_legend == NULL_NODE) {
            return false;
        }
        let cur = node_id;
        let guard: usize = 0;
        while (cur != NULL_NODE && cur != fieldset_id && @as(usize, cur) < _.nodes.items.len && guard < 1024) : (guard += 1) {
            if (cur == first_legend) {
                return true;
            }
            cur = _.nodes.items[@as(usize, cur)].parent;
        }
        return false;
    }

    fn isElementDisabled(node_id: NodeId): bool {
        if (node_id == NULL_NODE || @as(usize, node_id) >= _.nodes.items.len) {
            return false;
        }
        const node = &_.nodes.items[@as(usize, node_id)];
        if (!node.canBeDisabled()) {
            return false;
        }
        if (node.hasOwnDisabled()) {
            return true;
        }
        if (std.ascii.eqlIgnoreCase(node.tag_name, "button") ||
            std.ascii.eqlIgnoreCase(node.tag_name, "input") ||
            std.ascii.eqlIgnoreCase(node.tag_name, "select") ||
            std.ascii.eqlIgnoreCase(node.tag_name, "textarea"))
        {
            let cur = node.parent;
            let guard: usize = 0;
            while (cur != NULL_NODE && @as(usize, cur) < _.nodes.items.len && guard < 1024) : (guard += 1) {
                const p = &_.nodes.items[@as(usize, cur)];
                if (p.node_type == NodeType.Element && std.ascii.eqlIgnoreCase(p.tag_name, "fieldset") && p.hasOwnDisabled()) {
                    if (!_.isInFirstLegendOfFieldset(node_id, cur)) {
                        return true;
                    }
                }
                cur = p.parent;
            }
            return false;
        }
        if (std.ascii.eqlIgnoreCase(node.tag_name, "optgroup")) {
            let cur = node.parent;
            let guard: usize = 0;
            while (cur != NULL_NODE && @as(usize, cur) < _.nodes.items.len && guard < 1024) : (guard += 1) {
                const p = &_.nodes.items[@as(usize, cur)];
                if (p.node_type == NodeType.Element) {
                    if (std.ascii.eqlIgnoreCase(p.tag_name, "datalist")) return false;
                    if (std.ascii.eqlIgnoreCase(p.tag_name, "select")) return _.isElementDisabled(cur);
                }
                cur = p.parent;
            }
            return false;
        }
        if (std.ascii.eqlIgnoreCase(node.tag_name, "option")) {
            let cur = node.parent;
            let guard: usize = 0;
            while (cur != NULL_NODE && @as(usize, cur) < _.nodes.items.len && guard < 1024) : (guard += 1) {
                const p = &_.nodes.items[@as(usize, cur)];
                if (p.node_type == NodeType.Element) {
                    if (std.ascii.eqlIgnoreCase(p.tag_name, "datalist")) return false;
                    if (std.ascii.eqlIgnoreCase(p.tag_name, "optgroup") && p.hasOwnDisabled()) return true;
                    if (std.ascii.eqlIgnoreCase(p.tag_name, "select")) return _.isElementDisabled(cur);
                }
                cur = p.parent;
            }
            return false;
        }
        return false;
    }

    fn isElementEnabled(node_id: NodeId): bool {
        if (node_id == NULL_NODE || @as(usize, node_id) >= _.nodes.items.len) {
            return false;
        }
        const node = &_.nodes.items[@as(usize, node_id)];
        return node.canBeDisabled() && !_.isElementDisabled(node_id);
    }

    pub fn getAutoDirection(node_id: NodeId): []const u8 {
        if (node_id == NULL_NODE || @as(usize, node_id) >= _.nodes.items.len) return "ltr";
        let stack: [64]NodeId = [NULL_NODE; 64];
        let stack_len: usize = 0;

        let children: [32]NodeId = [NULL_NODE; 32];
        let ch_count: usize = 0;

        const root_node = &_.nodes.items[@as(usize, node_id)];
        if (root_node.isElement() && root_node.hasTag("slot")) {
            let sr_id: NodeId = NULL_NODE;
            let up = root_node.parent;
            let hops: usize = 0;
            while (up != NULL_NODE && @as(usize, up) < _.nodes.items.len && hops < 128) : (hops += 1) {
                const un = &_.nodes.items[@as(usize, up)];
                if (un.node_type == NodeType.Document && std.mem.eql(u8, un.tag_name, "#shadow-root")) {
                    sr_id = up;
                    break;
                }
                up = un.parent;
            }
            if (sr_id != NULL_NODE) {
                const host_id = _.nodes.items[@as(usize, sr_id)].parent;
                const slot_name = root_node.getAttribute("name") ?? "";
                if (host_id != NULL_NODE && @as(usize, host_id) < _.nodes.items.len && _.findSlotInSubtree(sr_id, slot_name) == node_id) {
                    let hc = _.nodes.items[@as(usize, host_id)].first_child;
                    while (hc != NULL_NODE && @as(usize, hc) < _.nodes.items.len && ch_count < 32) : (hc = _.nodes.items[@as(usize, hc)].next_sibling) {
                        const hn = &_.nodes.items[@as(usize, hc)];
                        if (hn.node_type == NodeType.Text) {
                            if (slot_name.len == 0) {
                                children[ch_count] = hc;
                                ch_count += 1;
                            }
                        } else if (hn.isElement()) {
                            const want = hn.getAttribute("slot") ?? "";
                            if (std.mem.eql(u8, want, slot_name)) {
                                children[ch_count] = hc;
                                ch_count += 1;
                            }
                        }
                    }
                }
            }
        }

        if (ch_count == 0) {
            let child = root_node.first_child;
            while (child != NULL_NODE && @as(usize, child) < _.nodes.items.len && ch_count < 32) : (child = _.nodes.items[@as(usize, child)].next_sibling) {
                children[ch_count] = child;
                ch_count += 1;
            }
        }
        let ci = ch_count;
        while (ci > 0) {
            ci -= 1;
            stack[stack_len] = children[ci];
            stack_len += 1;
        }

        while (stack_len > 0) {
            stack_len -= 1;
            const cur_id = stack[stack_len];
            if (cur_id == NULL_NODE || @as(usize, cur_id) >= _.nodes.items.len) continue;
            const cur_node = &_.nodes.items[@as(usize, cur_id)];
            if (cur_node.node_type == NodeType.Text && cur_node.text_content.len > 0) {
                let ti: usize = 0;
                while (ti < cur_node.text_content.len) : (ti += 1) {
                    const b = cur_node.text_content[ti];
                    if ((b >= 'a' && b <= 'z') || (b >= 'A' && b <= 'Z')) {
                        return "ltr";
                    }
                    if (b >= 0xD6 && b <= 0xDB) {
                        return "rtl";
                    }
                }
            } else if (cur_node.isElement()) {
                if (cur_node.getAttribute("dir") != null) continue;
                if (cur_node.hasTag("bdi") || cur_node.hasTag("script") || cur_node.hasTag("style") || cur_node.hasTag("textarea")) continue;
                let sub_child = cur_node.first_child;
                let sub_children: [32]NodeId = [NULL_NODE; 32];
                let sub_count: usize = 0;
                while (sub_child != NULL_NODE && @as(usize, sub_child) < _.nodes.items.len && sub_count < 32) : (sub_child = _.nodes.items[@as(usize, sub_child)].next_sibling) {
                    sub_children[sub_count] = sub_child;
                    sub_count += 1;
                }
                let sci = sub_count;
                while (sci > 0) {
                    sci -= 1;
                    if (stack_len < stack.len) {
                        stack[stack_len] = sub_children[sci];
                        stack_len += 1;
                    }
                }
            }
        }
        return "ltr";
    }

    pub fn matchesLang(node_id: NodeId, raw_want: []const u8): bool {
        const want = std.mem.trim(u8, raw_want, " \t\r\n'\"");
        if (want.len == 0) return false;

        let cur = node_id;
        while (cur != NULL_NODE && @as(usize, cur) < _.nodes.items.len) {
            const node = &_.nodes.items[@as(usize, cur)];
            if (node.isElement()) {
                let raw_lang: ([]const u8)? = null;
                // 1. XML namespace lang attribute applies to all elements and takes precedence
                let ai: usize = 0;
                while (ai < node.attr_count) : (ai += 1) {
                    const attr = node.attrs[ai];
                    if (std.mem.eql(u8, attr.namespace, "http://www.w3.org/XML/1998/namespace") &&
                        (std.mem.eql(u8, attr.name, "lang") || std.mem.eql(u8, attr.name, "xml:lang")))
                    {
                        raw_lang = attr.value;
                        break;
                    }
                }
                // 2. Unnamespaced lang attribute only applies to HTML namespace elements
                if (raw_lang == null) {
                    const is_html_ns = node.namespace.len == 0 || std.mem.eql(u8, node.namespace, "http://www.w3.org/1999/xhtml");
                    if (is_html_ns) {
                        let bi: usize = 0;
                        while (bi < node.attr_count) : (bi += 1) {
                            const attr = node.attrs[bi];
                            if (attr.namespace.len == 0 && std.ascii.eqlIgnoreCase(attr.name, "lang")) {
                                raw_lang = attr.value;
                                break;
                            }
                        }
                    }
                }
                if (lang_attr := raw_lang) {
                    const l = std.mem.trim(u8, lang_attr, " \t\r\n'\"");
                    // Empty lang="" explicitly declares unknown language and blocks ancestor inheritance
                    if (l.len == 0) return false;
                    if (std.ascii.eqlIgnoreCase(l, want)) return true;
                    if (l.len > want.len && l[want.len] == '-') {
                        if (std.ascii.eqlIgnoreCase(l[0..want.len], want)) return true;
                    }
                    return false;
                }
            }
            cur = node.parent;
        }

        // 3. Fallback: pragma-set default language via <meta http-equiv="content-language" content="...">
        let ni: usize = 1;
        while (ni < _.nodes.items.len) : (ni += 1) {
            const mnode = &_.nodes.items[ni];
            if (mnode.isElement() && std.ascii.eqlIgnoreCase(mnode.tag_name, "meta")) {
                if (he := mnode.getAttribute("http-equiv")) {
                    if (std.ascii.eqlIgnoreCase(std.mem.trim(u8, he, " \t\r\n"), "content-language")) {
                        if (ct := mnode.getAttribute("content")) {
                            if (std.mem.indexOfScalar(u8, ct, ',') == null) {
                                const l = std.mem.trim(u8, ct, " \t\r\n'\"");
                                if (l.len > 0) {
                                    if (std.ascii.eqlIgnoreCase(l, want)) return true;
                                    if (l.len > want.len && l[want.len] == '-') {
                                        if (std.ascii.eqlIgnoreCase(l[0..want.len], want)) return true;
                                    }
                                    return false;
                                }
                            }
                        }
                    }
                }
            }
        }
        return false;
    }

    fn getAttributeNames(node_id: NodeId): []StringSlice! {
        if (node_id == NULL_NODE || @as(usize, node_id) >= _.nodes.items.len) {
            // Return owned empty slice to match caller contract.
            return unsafe { _.allocator.alloc(StringSlice, 0) };
        }
        return _.nodes.items[@as(usize, node_id)].getAttributeNames(_.allocator);
    }

    fn appendChild(*_, parent_id: NodeId, child_id: NodeId) {
        if (parent_id == NULL_NODE || child_id == NULL_NODE || parent_id == child_id) {
            return;
        }
        if (@as(usize, parent_id) >= _.nodes.items.len || @as(usize, child_id) >= _.nodes.items.len) {
            return;
        }
        if (_.nodes.items[@as(usize, child_id)].node_type == NodeType.DocumentFragment) {
            while (true) {
                const frag_child = _.nodes.items[@as(usize, child_id)].first_child;
                if (frag_child == NULL_NODE) break;
                _.removeChild(frag_child);
                _.appendChild(parent_id, frag_child);
            }
            return;
        }

        // Detach if already attached to a parent
        if (_.nodes.items[@as(usize, child_id)].parent != NULL_NODE) {
            _.removeChild(child_id);
        }

        _.mutation_seq += 1;
        _.recordDamage(parent_id);
        _.recordDamage(child_id);

        const prev_last = _.nodes.items[@as(usize, parent_id)].last_child;
        _.nodes.items[@as(usize, child_id)].parent = parent_id;
        _.nodes.items[@as(usize, child_id)].prev_sibling = prev_last;
        _.nodes.items[@as(usize, child_id)].next_sibling = NULL_NODE;

        if (prev_last != NULL_NODE) {
            _.nodes.items[@as(usize, prev_last)].next_sibling = child_id;
        } else {
            _.nodes.items[@as(usize, parent_id)].first_child = child_id;
        }
        _.nodes.items[@as(usize, parent_id)].last_child = child_id;

        if (_.nodes.items[@as(usize, child_id)].node_type == NodeType.Element) {
            _.nodes.items[@as(usize, parent_id)].child_element_count += 1;
            _.nodes.items[@as(usize, child_id)].element_index_in_parent =
                _.nodes.items[@as(usize, parent_id)].child_element_count;
            if (_.root_element == NULL_NODE &&
                _.nodes.items[@as(usize, parent_id)].node_type == NodeType.Document &&
                !std.mem.eql(u8, _.nodes.items[@as(usize, parent_id)].tag_name, "#shadow-root"))
            {
                _.root_element = child_id;
            }
        }
    }

    fn removeChild(*_, node_id: NodeId) {
        if (node_id == NULL_NODE || @as(usize, node_id) >= _.nodes.items.len) {
            return;
        }
        const parent_id = _.nodes.items[@as(usize, node_id)].parent;
        if (parent_id == NULL_NODE || @as(usize, parent_id) >= _.nodes.items.len) {
            if (node_id == _.root_element) {
                _.mutation_seq += 1;
                _.recordDamage(node_id);
                _.root_element = NULL_NODE;
                _.nodes.items[@as(usize, node_id)].prev_sibling = NULL_NODE;
                _.nodes.items[@as(usize, node_id)].next_sibling = NULL_NODE;
            }
            return;
        }

        _.mutation_seq += 1;
        _.recordDamage(node_id);
        _.recordDamage(parent_id);

        const prev_id = _.nodes.items[@as(usize, node_id)].prev_sibling;
        const next_id = _.nodes.items[@as(usize, node_id)].next_sibling;

        if (prev_id != NULL_NODE) {
            _.nodes.items[@as(usize, prev_id)].next_sibling = next_id;
        } else {
            _.nodes.items[@as(usize, parent_id)].first_child = next_id;
        }

        if (next_id != NULL_NODE) {
            _.nodes.items[@as(usize, next_id)].prev_sibling = prev_id;
        } else {
            _.nodes.items[@as(usize, parent_id)].last_child = prev_id;
        }

        if (_.nodes.items[@as(usize, node_id)].node_type == NodeType.Element) {
            _.reindexElementChildren(parent_id);
        }

        _.nodes.items[@as(usize, node_id)].parent = NULL_NODE;
        _.nodes.items[@as(usize, node_id)].prev_sibling = NULL_NODE;
        _.nodes.items[@as(usize, node_id)].next_sibling = NULL_NODE;
        if (node_id == _.root_element) {
            _.root_element = NULL_NODE;
        }
    }

    fn reindexElementChildren(*_, parent_id: NodeId) {
        if (parent_id == NULL_NODE || @as(usize, parent_id) >= _.nodes.items.len) {
            return;
        }
        let count: u32 = 0;
        let curr = _.nodes.items[@as(usize, parent_id)].first_child;
        while (curr != NULL_NODE && @as(usize, curr) < _.nodes.items.len) {
            if (_.nodes.items[@as(usize, curr)].node_type == NodeType.Element) {
                count += 1;
                _.nodes.items[@as(usize, curr)].element_index_in_parent = count;
            } else {
                _.nodes.items[@as(usize, curr)].element_index_in_parent = 0;
            }
            curr = _.nodes.items[@as(usize, curr)].next_sibling;
        }
        _.nodes.items[@as(usize, parent_id)].child_element_count = count;
    }

    fn insertBefore(*_, parent_id: NodeId, child_id: NodeId, ref_id: NodeId) {
        if (parent_id == NULL_NODE || child_id == NULL_NODE || parent_id == child_id || child_id == ref_id) {
            return;
        }
        if (ref_id == NULL_NODE) {
            _.appendChild(parent_id, child_id);
            return;
        }
        if (@as(usize, parent_id) >= _.nodes.items.len ||
            @as(usize, child_id) >= _.nodes.items.len ||
            @as(usize, ref_id) >= _.nodes.items.len) {
            return;
        }
        if (_.nodes.items[@as(usize, ref_id)].parent != parent_id) {
            return;
        }
        if (_.nodes.items[@as(usize, child_id)].node_type == NodeType.DocumentFragment) {
            while (true) {
                const frag_child = _.nodes.items[@as(usize, child_id)].first_child;
                if (frag_child == NULL_NODE) break;
                _.removeChild(frag_child);
                _.insertBefore(parent_id, frag_child, ref_id);
            }
            return;
        }
        if (_.nodes.items[@as(usize, child_id)].parent == parent_id &&
            _.nodes.items[@as(usize, child_id)].next_sibling == ref_id) {
            return;
        }

        // Detach if already attached
        if (_.nodes.items[@as(usize, child_id)].parent != NULL_NODE) {
            _.removeChild(child_id);
        }

        _.mutation_seq += 1;
        _.recordDamage(parent_id);
        _.recordDamage(child_id);
        _.recordDamage(ref_id);

        const prev_id = _.nodes.items[@as(usize, ref_id)].prev_sibling;

        _.nodes.items[@as(usize, child_id)].parent = parent_id;
        _.nodes.items[@as(usize, child_id)].next_sibling = ref_id;
        _.nodes.items[@as(usize, child_id)].prev_sibling = prev_id;

        _.nodes.items[@as(usize, ref_id)].prev_sibling = child_id;

        if (prev_id != NULL_NODE && ref_id != _.nodes.items[@as(usize, parent_id)].first_child) {
            _.nodes.items[@as(usize, prev_id)].next_sibling = child_id;
        } else {
            _.nodes.items[@as(usize, child_id)].prev_sibling = NULL_NODE;
            _.nodes.items[@as(usize, parent_id)].first_child = child_id;
        }

        if (_.nodes.items[@as(usize, parent_id)].last_child == NULL_NODE) {
            _.nodes.items[@as(usize, parent_id)].last_child = ref_id;
        }

        _.reindexElementChildren(parent_id);
        if (_.root_element == NULL_NODE &&
            _.nodes.items[@as(usize, child_id)].node_type == NodeType.Element &&
            _.nodes.items[@as(usize, parent_id)].node_type == NodeType.Document &&
            !std.mem.eql(u8, _.nodes.items[@as(usize, parent_id)].tag_name, "#shadow-root"))
        {
            _.root_element = child_id;
        }
    }

    fn replaceChild(*_, parent_id: NodeId, new_child_id: NodeId, old_child_id: NodeId) {
        if (parent_id == NULL_NODE || new_child_id == NULL_NODE || old_child_id == NULL_NODE) {
            return;
        }
        if (new_child_id == old_child_id) {
            return;
        }
        if (@as(usize, parent_id) >= _.nodes.items.len ||
            @as(usize, new_child_id) >= _.nodes.items.len ||
            @as(usize, old_child_id) >= _.nodes.items.len) {
            return;
        }
        if (_.nodes.items[@as(usize, old_child_id)].parent != parent_id) {
            return;
        }

        _.insertBefore(parent_id, new_child_id, old_child_id);
        _.removeChild(old_child_id);
        if (_.root_element == NULL_NODE &&
            _.nodes.items[@as(usize, new_child_id)].node_type == NodeType.Element &&
            _.nodes.items[@as(usize, parent_id)].node_type == NodeType.Document &&
            !std.mem.eql(u8, _.nodes.items[@as(usize, parent_id)].tag_name, "#shadow-root"))
        {
            _.root_element = new_child_id;
        }
    }

    fn reparentChildren(*_, from_id: NodeId, to_id: NodeId) {
        if (from_id == NULL_NODE || to_id == NULL_NODE || from_id == to_id) {
            return;
        }
        while (true) {
            const child_id = _.nodes.items[@as(usize, from_id)].first_child;
            if (child_id == NULL_NODE) {
                break;
            }
            _.removeChild(child_id);
            _.appendChild(to_id, child_id);
        }
    }

    fn prevElementSibling(node_id: NodeId): NodeId {
        if (node_id == NULL_NODE || @as(usize, node_id) >= _.nodes.items.len) {
            return NULL_NODE;
        }
        let curr = _.nodes.items[@as(usize, node_id)].prev_sibling;
        while (curr != NULL_NODE) {
            if (_.nodes.items[@as(usize, curr)].node_type == NodeType.Element) {
                return curr;
            }
            curr = _.nodes.items[@as(usize, curr)].prev_sibling;
        }
        return NULL_NODE;
    }

    fn nextElementSibling(node_id: NodeId): NodeId {
        if (node_id == NULL_NODE || @as(usize, node_id) >= _.nodes.items.len) {
            return NULL_NODE;
        }
        let curr = _.nodes.items[@as(usize, node_id)].next_sibling;
        while (curr != NULL_NODE) {
            if (_.nodes.items[@as(usize, curr)].node_type == NodeType.Element) {
                return curr;
            }
            curr = _.nodes.items[@as(usize, curr)].next_sibling;
        }
        return NULL_NODE;
    }

    fn isEmptyElement(node_id: NodeId): bool {
        if (node_id == NULL_NODE || @as(usize, node_id) >= _.nodes.items.len) {
            return true;
        }
        let child = _.nodes.items[@as(usize, node_id)].first_child;
        while (child != NULL_NODE) {
            const cnode = &_.nodes.items[@as(usize, child)];
            if (cnode.node_type == NodeType.Element) {
                return false;
            }
            if (cnode.node_type == NodeType.Text && cnode.text_content.len > 0) {
                return false;
            }
            child = cnode.next_sibling;
        }
        return true;
    }

    fn isConnectedNode(nid: NodeId): bool {
        if (nid == NULL_NODE || nid == 0) return false;
        if (_.root_element == NULL_NODE) return false;
        let curr = nid;
        while (curr != NULL_NODE && @as(usize, curr) < _.nodes.items.len) {
            if (curr == _.root_element) return true;
            const sn = &_.nodes.items[@as(usize, curr)];
            if (sn.node_type == NodeType.Element && std.ascii.eqlIgnoreCase(sn.tag_name, "template")) {
                if (curr != nid) return false;
            }
            curr = sn.parent;
        }
        return false;
    }

    fn getElementById(target_id: []const u8): NodeId {
        if (target_id.len == 0) {
            return NULL_NODE;
        }
        if (entry := _.id_map.get(target_id)) {
            if (entry.dup_count == 0) {
                return NULL_NODE;
            }
            if (entry.dup_count == 1 && entry.primary != NULL_NODE) {
                if (_.isConnectedNode(entry.primary)) {
                    return entry.primary;
                }
                return NULL_NODE;
            }
        } else {
            return NULL_NODE;
        }
        let i: usize = 1;
        while (i < _.nodes.items.len) : (i += 1) {
            let node = &_.nodes.items[i];
            if (node.node_type == NodeType.Element && node.hasId(target_id)) {
                const nid: NodeId = @intCast(i);
                if (_.isConnectedNode(nid)) {
                    return nid;
                }
            }
        }
        return NULL_NODE;
    }

    // 返回按文档节点顺序匹配的 NodeId 切片，调用方用 _.allocator 释放
    fn getElementsByName(target: []const u8): ([]NodeId)! {
        let out = ManagedVec<NodeId>.init(_.allocator);
        if (target.len == 0) {
            return out.toOwnedSlice();
        }
        let i: usize = 1;
        while (i < _.nodes.items.len) : (i += 1) {
            let node = &_.nodes.items[i];
            if (node.node_type == NodeType.Element) {
                if (v := node.getAttribute("name")) {
                    if (std.mem.eql(u8, v, target)) {
                        out.push(@intCast(i))?;
                    }
                }
            }
        }
        return out.toOwnedSlice();
    }

    fn getFirstChild(node_id: NodeId): NodeId {
        if (node_id == NULL_NODE || @as(usize, node_id) >= _.nodes.items.len) return NULL_NODE;
        return _.nodes.items[@as(usize, node_id)].first_child;
    }

    fn getParent(node_id: NodeId): NodeId {
        if (node_id == NULL_NODE || @as(usize, node_id) >= _.nodes.items.len) return NULL_NODE;
        return _.nodes.items[@as(usize, node_id)].parent;
    }

    fn getTextContent(node_id: NodeId): []const u8 {
        if (node_id == NULL_NODE || @as(usize, node_id) >= _.nodes.items.len) return "";
        return _.nodes.items[@as(usize, node_id)].text_content;
    }

    fn getTagName(node_id: NodeId): []const u8 {
        if (node_id == NULL_NODE || @as(usize, node_id) >= _.nodes.items.len) return "";
        return _.nodes.items[@as(usize, node_id)].tag_name;
    }

    fn isScriptElement(node_id: NodeId): bool {
        if (node_id == NULL_NODE || @as(usize, node_id) >= _.nodes.items.len) return false;
        const n = &_.nodes.items[@as(usize, node_id)];
        return n.node_type == NodeType.Element && std.ascii.eqlIgnoreCase(n.tag_name, "script");
    }

    fn getScriptText(node_id: NodeId, allocator: std.mem.Allocator): []const u8 {
        if (node_id == NULL_NODE || @as(usize, node_id) >= _.nodes.items.len) return "";
        const n = &_.nodes.items[@as(usize, node_id)];
        if (n.text_content.len > 0) return n.text_content;
        let buf = OwnedBytes.init(allocator);
        let child = n.first_child;
        while (child != NULL_NODE && @as(usize, child) < _.nodes.items.len) {
            const cn = &_.nodes.items[@as(usize, child)];
            if (cn.node_type == NodeType.Text && cn.text_content.len > 0) {
                buf.appendSlice(cn.text_content) catch break;
            }
            child = cn.next_sibling;
        }
        return buf.toOwnedSlice() catch "";
    }

    fn getAttribute(node_id: NodeId, name: []const u8): ([]const u8)? {
        if (node_id == NULL_NODE || @as(usize, node_id) >= _.nodes.items.len) return null;
        return _.nodes.items[@as(usize, node_id)].getAttribute(name);
    }

    fn getCryptographicNonce(node_id: NodeId): []const u8 {
        if (node_id == NULL_NODE || @as(usize, node_id) >= _.nodes.items.len) return "";
        return _.nodes.items[@as(usize, node_id)].getCryptographicNonce();
    }

    // HTML §6.6.6: Copy non-empty parser-inserted `nonce` content attributes into
    // [[CryptographicNonce]] and blank the content attribute to "" so CSS selectors
    // ([nonce=abc], [nonce*=secret]) cannot match them.
    fn hideNonceAttributes(*_) {
        let i: usize = 1;
        while (i < _.nodes.items.len) : (i += 1) {
            let node = &_.nodes.items[i];
            if (node.node_type != NodeType.Element) continue;
            if (std.mem.indexOfScalar(u8, node.tag_name, '-') != null) continue;
            let ai: usize = 0;
            while (ai < node.attr_count) : (ai += 1) {
                if (std.ascii.eqlIgnoreCase(node.attrs[ai].name, "nonce")) {
                    if (node.attrs[ai].value.len > 0) {
                        if (node.cryptographic_nonce.len == 0) {
                            node.cryptographic_nonce = node.attrs[ai].value;
                        }
                        node.attrs[ai].value = "";
                    }
                }
            }
        }
    }

    fn parseHtml(*_, html: []const u8)! {
        HtmlParser.parse(_, html)?;
    }

    fn parseHtmlFragment(*_, context_tag: []const u8, context_is_svg: bool, context_is_math: bool, html: []const u8)! {
        HtmlParser.parseFragment(_, context_tag, context_is_svg, context_is_math, html)?;
    }

    // 深拷贝 src 文档中的 src_id 子树到本文档并挂到 parent_id 下（字符串全部经 str_arena 分配）
    fn copySubtreeFrom(*_, src: *Document, src_id: NodeId, parent_id: NodeId)! {
        const sn = &src.nodes.items[@as(usize, src_id)];
        let new_id: NodeId = NULL_NODE;
        if (sn.node_type == NodeType.Element) {
            const tag = _.allocString(sn.tag_name)?;
            new_id = _.createElement(tag)?;
            if (sn.namespace.len > 0) {
                _.nodes.items[@as(usize, new_id)].namespace = _.allocString(sn.namespace)?;
            }
            let ai: usize = 0;
            while (ai < sn.attr_count) : (ai += 1) {
                const an = _.allocString(sn.attrs[ai].name)?;
                const av = _.allocString(sn.attrs[ai].value)?;
                if (sn.attrs[ai].namespace.len > 0) {
                    const ans = _.allocString(sn.attrs[ai].namespace)?;
                    _.setAttributeNS(new_id, ans, an, av);
                } else {
                    _.setAttribute(new_id, an, av);
                }
            }
        } else if (sn.node_type == NodeType.Text) {
            new_id = _.createTextNode(_.allocString(sn.text_content)?)?;
        } else if (sn.node_type == NodeType.Comment) {
            new_id = _.createCommentNode(_.allocString(sn.text_content)?)?;
        } else if (sn.node_type == NodeType.DocumentFragment) {
            new_id = _.createDocumentFragment()?;
        } else {
            return;
        }
        _.appendChild(parent_id, new_id);
        let child = sn.first_child;
        while (child != NULL_NODE) {
            _.copySubtreeFrom(src, child, new_id)?;
            child = src.nodes.items[@as(usize, child)].next_sibling;
        }
    }

    // innerHTML setter：清空子节点，解析片段并拷贝进 node_id
    fn setInnerHtml(*_, node_id: NodeId, html: []const u8)! {
        return _.setInnerHtmlWithNs(node_id, html, 0);
    }

    // ns_hint: 0=自动向上遍历 parent, 1=SVG, 2=MathML, 3=HTML
    fn setInnerHtmlWithNs(*_, node_id: NodeId, html: []const u8, ns_hint: u8)! {
        if (node_id == NULL_NODE || @as(usize, node_id) >= _.nodes.items.len) {
            return;
        }
        while (_.nodes.items[@as(usize, node_id)].first_child != NULL_NODE) {
            _.removeChild(_.nodes.items[@as(usize, node_id)].first_child);
        }
        const ctx_tag = _.nodes.items[@as(usize, node_id)].tag_name;
        if (html.len == 0 && !std.ascii.eqlIgnoreCase(ctx_tag, "html")) {
            return;
        }
        let context_is_svg = false;
        let context_is_math = false;
        if (ns_hint == 1) {
            context_is_svg = true;
        } else if (ns_hint == 2) {
            context_is_math = true;
        } else if (ns_hint == 0) {
            let walk_id = node_id;
            while (walk_id != NULL_NODE && @as(usize, walk_id) < _.nodes.items.len) {
                const wt = _.nodes.items[@as(usize, walk_id)].tag_name;
                if (std.ascii.eqlIgnoreCase(wt, "svg")) {
                    context_is_svg = true;
                    break;
                }
                if (std.ascii.eqlIgnoreCase(wt, "math")) {
                    context_is_math = true;
                    break;
                }
                if (walk_id != node_id && (std.ascii.eqlIgnoreCase(wt, "foreignobject") || std.ascii.eqlIgnoreCase(wt, "desc") || std.ascii.eqlIgnoreCase(wt, "title"))) {
                    break;
                }
                walk_id = _.nodes.items[@as(usize, walk_id)].parent;
            }
        }
        let tmp = Document.init(_.allocator)?;
        defer tmp.deinit();
        HtmlParser.parseFragment(&tmp, ctx_tag, context_is_svg, context_is_math, html)?;
        if (tmp.root_element != NULL_NODE && @as(usize, tmp.root_element) < tmp.nodes.items.len) {
            let c = tmp.nodes.items[@as(usize, tmp.root_element)].first_child;
            while (c != NULL_NODE) {
                _.copySubtreeFrom(&tmp, c, node_id)?;
                c = tmp.nodes.items[@as(usize, c)].next_sibling;
            }
        }
    }

    fn getInnerHtml(*_, node_id: NodeId): ([]const u8)! {
        if (node_id == NULL_NODE || @as(usize, node_id) >= _.nodes.items.len) {
            // Return owned empty slice to match caller contract.
            return unsafe { _.allocator.dupe(u8, "") };
        }
        let s = HtmlSerializer.init(_);

        let child = _.nodes.items[@as(usize, node_id)].first_child;
        while (child != NULL_NODE) {
            const next_child = _.nodes.items[@as(usize, child)].next_sibling;
            s.serializeNode(child)?;
            child = next_child;
        }

        return s.buf.toOwnedSlice();
    }

    fn getOuterHtml(*_, node_id: NodeId): ([]const u8)! {
        if (node_id == NULL_NODE || @as(usize, node_id) >= _.nodes.items.len) {
            // Return owned empty slice to match caller contract.
            return unsafe { _.allocator.dupe(u8, "") };
        }
        let s = HtmlSerializer.init(_);

        s.serializeNode(node_id)?;
        return s.buf.toOwnedSlice();
    }
}


pub const Doc = Document;

