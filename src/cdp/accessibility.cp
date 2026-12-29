// Migrated from vendor/kitesurf/packages/engine/src/cdp/accessibility.ts
// src/cdp/accessibility.cp
// CDP Accessibility Domain Handler for CapSurf
// Builds AXTree (Accessibility Tree) and handles CDP Accessibility protocol commands.

import { OwnedBytes, ManagedVec } from "cap:col";
import { CdpRequest, CdpResponse, CdpEvent, extractJsonString, extractJsonInt, extractJsonBool, MAX_CDP_EVENTS } from "./types.cp";
import { CdpPageSession } from "./session.cp";
import { NodeId, NULL_NODE, NodeData, NodeType, Document } from "../dom/dom.cp";
import { resolveUrl } from "../eval/script_gate.cp";
import { StyleSheet, Cascade, ComputedStyle, Display, DisplayKeyword, DisplayOutside, Visibility } from "../css/cascade.cp";
import { fetchExternalStylesheet } from "./css.cp";

pub const MAX_AX_NODES: usize = 256;
pub const MAX_CHILDREN_PER_AX_NODE: usize = 32;
pub const MAX_PROPERTIES_PER_AX_NODE: usize = 16;
pub const TEXT_POOL_SIZE: usize = 32768;
pub const ID_BUFFER_SIZE: usize = MAX_AX_NODES * 16;

@tls let ax_event_buf: [4096]u8 = [0; 4096];

pub enum AxValueKind {
    String,
    Number,
    Boolean,
}

pub struct AxValue {
    val_type: []const u8 = "string",
    str_val: []const u8 = "",
    num_val: i64 = 0,
    bool_val: bool = false,
    kind: AxValueKind = AxValueKind.String,

    static fn fromString(val_type: []const u8, s: []const u8): AxValue {
        return AxValue {
            val_type: val_type,
            str_val: s,
            kind: AxValueKind.String,
        };
    }

    static fn fromComputedString(s: []const u8): AxValue {
        return AxValue {
            val_type: "computedString",
            str_val: s,
            kind: AxValueKind.String,
        };
    }

    static fn fromRole(r: []const u8, is_internal: bool): AxValue {
        return AxValue {
            val_type: if (is_internal) "internalRole" else "role",
            str_val: r,
            kind: AxValueKind.String,
        };
    }

    static fn fromBool(val_type: []const u8, b: bool): AxValue {
        return AxValue {
            val_type: val_type,
            bool_val: b,
            kind: AxValueKind.Boolean,
        };
    }

    static fn fromInt(val_type: []const u8, n: i64): AxValue {
        return AxValue {
            val_type: val_type,
            num_val: n,
            kind: AxValueKind.Number,
        };
    }
}

pub struct AXProperty {
    name: []const u8 = "",
    value: AxValue = AxValue{},

    static fn create(name: []const u8, val: AxValue): AXProperty {
        return AXProperty {
            name: name,
            value: val,
        };
    }
}
pub const AxProperty = AXProperty;

pub struct AXNode {
    node_id: []const u8 = "",
    ignored: bool = false,
    ignored_reason: []const u8 = "notRendered",
    role: AxValue? = null,
    chrome_role: i64 = 0,
    name: AxValue? = null,
    description: AxValue? = null,
    value: AxValue? = null,
    backend_dom_node_id: NodeId = 0,
    parent_id: []const u8 = "",
    frame_id: []const u8 = "",
    child_ids: [MAX_CHILDREN_PER_AX_NODE][]const u8 = [""; MAX_CHILDREN_PER_AX_NODE],
    child_count: usize = 0,
    properties: [MAX_PROPERTIES_PER_AX_NODE]AXProperty = [AXProperty{}; MAX_PROPERTIES_PER_AX_NODE],
    prop_count: usize = 0,

    fn addChildId(*_, cid: []const u8) {
        if (_.child_count < MAX_CHILDREN_PER_AX_NODE) {
            _.child_ids[_.child_count] = cid;
            _.child_count += 1;
        }
    }

    fn addProperty(*_, prop: AXProperty) {
        // Kitesurf 577d49e: send one accessibility property per name (keep last winner).
        let i: usize = 0;
        while (i < _.prop_count) : (i += 1) {
            if (std.mem.eql(u8, _.properties[i].name, prop.name)) {
                _.properties[i] = prop;
                return;
            }
        }
        if (_.prop_count < MAX_PROPERTIES_PER_AX_NODE) {
            _.properties[_.prop_count] = prop;
            _.prop_count += 1;
        }
    }
}
pub const AxNode = AXNode;

pub struct JsonWriter {
    buf: []u8,
    pos: usize = 0,
    overflow: bool = false,

    static fn init(buf: []u8): JsonWriter {
        return JsonWriter {
            buf: buf,
            pos: 0,
            overflow: false,
        };
    }

    fn writeByte(*_, b: u8) {
        if (_.pos < _.buf.len) {
            _.buf[_.pos] = b;
            _.pos += 1;
        } else {
            _.overflow = true;
        }
    }

    fn writeRaw(*_, s: []const u8) {
        if (_.pos + s.len <= _.buf.len) {
            @memcpy(_.buf[_.pos .. _.pos + s.len], s);
            _.pos += s.len;
        } else {
            _.overflow = true;
        }
    }

    fn writeEscapedString(*_, s: []const u8) {
        _.writeByte('"');
        let i: usize = 0;
        while (i < s.len) : (i += 1) {
            const c = s[i];
            if (c == '"') {
                _.writeRaw("\\\"");
            } else if (c == '\\') {
                _.writeRaw("\\\\");
            } else if (c == '\n') {
                _.writeRaw("\\n");
            } else if (c == '\r') {
                _.writeRaw("\\r");
            } else if (c == '\t') {
                _.writeRaw("\\t");
            } else if (c < 0x20) {
                let hex_buf: [8]u8 = [0; 8];
                const hex_str = std.fmt.bufPrint(&hex_buf, "\\u00{x:0>2}", .{c}) catch "\\u0000";
                _.writeRaw(hex_str);
            } else {
                _.writeByte(c);
            }
        }
        _.writeByte('"');
    }

    fn writeInt(*_, n: i64) {
        let num_buf: [32]u8 = [0; 32];
        const num_str = std.fmt.bufPrint(&num_buf, "{d}", .{n}) catch "0";
        _.writeRaw(num_str);
    }

    fn writeBool(*_, b: bool) {
        if (b) {
            _.writeRaw("true");
        } else {
            _.writeRaw("false");
        }
    }

    fn writeAxValue(*_, val: AxValue) {
        _.writeRaw("{\"type\":");
        _.writeEscapedString(val.val_type);
        _.writeRaw(",\"value\":");
        if (val.kind == AxValueKind.Boolean) {
            _.writeBool(val.bool_val);
        } else if (val.kind == AxValueKind.Number) {
            _.writeInt(val.num_val);
        } else {
            _.writeEscapedString(val.str_val);
        }
        _.writeByte('}');
    }

    fn writeAxProperty(*_, prop: AXProperty) {
        _.writeRaw("{\"name\":");
        _.writeEscapedString(prop.name);
        _.writeRaw(",\"value\":");
        _.writeAxValue(prop.value);
        _.writeByte('}');
    }

    fn writeAxNode(*_, node: *const AXNode) {
        _.writeRaw("{\"nodeId\":");
        _.writeEscapedString(node.node_id);
        _.writeRaw(",\"ignored\":");
        _.writeBool(node.ignored);

        if (node.ignored) {
            _.writeRaw(",\"ignoredReasons\":[{\"name\":");
            _.writeEscapedString(node.ignored_reason);
            _.writeRaw(",\"value\":{\"type\":\"boolean\",\"value\":true}}]");
            _.writeRaw(",\"role\":{\"type\":\"internalRole\",\"value\":\"none\"}");
        } else {
            if (r := node.role) {
                _.writeRaw(",\"role\":");
                _.writeAxValue(r);
            }
            if (node.chrome_role > 0) {
                _.writeRaw(",\"chromeRole\":{\"type\":\"internalRole\",\"value\":");
                _.writeInt(node.chrome_role);
                _.writeByte('}');
            }
            if (n := node.name) {
                _.writeRaw(",\"name\":");
                _.writeAxValue(n);
            }
            if (d := node.description) {
                _.writeRaw(",\"description\":");
                _.writeAxValue(d);
            }
            if (v := node.value) {
                _.writeRaw(",\"value\":");
                _.writeAxValue(v);
            }
            if (node.prop_count > 0) {
                _.writeRaw(",\"properties\":[");
                let i: usize = 0;
                while (i < node.prop_count) : (i += 1) {
                    if (i > 0) _.writeByte(',');
                    _.writeAxProperty(node.properties[i]);
                }
                _.writeByte(']');
            }
        }

        if (node.child_count > 0) {
            _.writeRaw(",\"childIds\":[");
            let i: usize = 0;
            while (i < node.child_count) : (i += 1) {
                if (i > 0) _.writeByte(',');
                _.writeEscapedString(node.child_ids[i]);
            }
            _.writeByte(']');
        }

        if (node.parent_id.len > 0) {
            _.writeRaw(",\"parentId\":");
            _.writeEscapedString(node.parent_id);
        }

        _.writeRaw(",\"backendDOMNodeId\":");
        _.writeInt(@as(i64, @intCast(node.backend_dom_node_id)));

        if (node.frame_id.len > 0) {
            _.writeRaw(",\"frameId\":");
            _.writeEscapedString(node.frame_id);
        }

        _.writeByte('}');
    }

    fn getWritten(): []const u8 {
        return _.buf[0.._.pos];
    }
}

fn isSkipTag(tag: []const u8): bool {
    return std.ascii.eqlIgnoreCase(tag, "script") ||
        std.ascii.eqlIgnoreCase(tag, "style") ||
        std.ascii.eqlIgnoreCase(tag, "noscript") ||
        std.ascii.eqlIgnoreCase(tag, "template") ||
        std.ascii.eqlIgnoreCase(tag, "meta") ||
        std.ascii.eqlIgnoreCase(tag, "link") ||
        std.ascii.eqlIgnoreCase(tag, "base") ||
        std.ascii.eqlIgnoreCase(tag, "head") ||
        std.ascii.eqlIgnoreCase(tag, "title");
}

fn inlineStyleDisplayNone(style: []const u8): bool {
    let it = std.mem.splitScalar(u8, style, ';');
    while (decl := it.next()) {
        const colon_opt = std.mem.indexOfScalar(u8, decl, ':');
        if (colon_opt == null) continue;
        const colon = colon_opt.?;
        if (colon == 0) continue;
        const prop = std.mem.trim(u8, decl[0..colon], " \t\r\n");
        const val = std.mem.trim(u8, decl[colon + 1 ..], " \t\r\n");
        if (std.ascii.eqlIgnoreCase(prop, "display")) {
            if (std.ascii.startsWithIgnoreCase(val, "none")) {
                return true;
            }
        }
    }
    return false;
}

fn inlineStyleVisibilityHidden(style: []const u8): bool {
    let it = std.mem.splitScalar(u8, style, ';');
    while (decl := it.next()) {
        const colon_opt = std.mem.indexOfScalar(u8, decl, ':');
        if (colon_opt == null) continue;
        const colon = colon_opt.?;
        if (colon == 0) continue;
        const prop = std.mem.trim(u8, decl[0..colon], " \t\r\n");
        const val = std.mem.trim(u8, decl[colon + 1 ..], " \t\r\n");
        if (std.ascii.eqlIgnoreCase(prop, "visibility")) {
            if (std.ascii.startsWithIgnoreCase(val, "hidden")) {
                return true;
            }
        }
    }
    return false;
}

fn inlineStyleVisibilityVisible(style: []const u8): bool {
    let it = std.mem.splitScalar(u8, style, ';');
    while (decl := it.next()) {
        const colon_opt = std.mem.indexOfScalar(u8, decl, ':');
        if (colon_opt == null) continue;
        const colon = colon_opt.?;
        if (colon == 0) continue;
        const prop = std.mem.trim(u8, decl[0..colon], " \t\r\n");
        const val = std.mem.trim(u8, decl[colon + 1 ..], " \t\r\n");
        if (std.ascii.eqlIgnoreCase(prop, "visibility")) {
            if (std.ascii.startsWithIgnoreCase(val, "visible")) {
                return true;
            }
        }
    }
    return false;
}

fn isNoBox(node: *const NodeData): bool {
    if (node.getAttribute("hidden") != null) return true;
    if (std.ascii.eqlIgnoreCase(node.tag_name, "input")) {
        if (typ := node.getAttribute("type")) {
            if (std.ascii.eqlIgnoreCase(typ, "hidden")) return true;
        }
    }
    if (node.inline_style.len > 0) {
        if (inlineStyleDisplayNone(node.inline_style)) return true;
    }
    return false;
}

fn isTablePart(tag: []const u8): bool {
    return std.ascii.eqlIgnoreCase(tag, "caption") ||
        std.ascii.eqlIgnoreCase(tag, "thead") ||
        std.ascii.eqlIgnoreCase(tag, "tbody") ||
        std.ascii.eqlIgnoreCase(tag, "tfoot") ||
        std.ascii.eqlIgnoreCase(tag, "tr") ||
        std.ascii.eqlIgnoreCase(tag, "th") ||
        std.ascii.eqlIgnoreCase(tag, "td") ||
        std.ascii.eqlIgnoreCase(tag, "colgroup") ||
        std.ascii.eqlIgnoreCase(tag, "col");
}

fn isLayoutTable(doc: *const Document, table_id: NodeId): bool {
    if (t_node := doc.getNode(table_id)) {
        if (t_node.getAttribute("summary") != null) return false;
    }
    let data_signals: usize = 0;
    let stack: [64]NodeId = [@as(NodeId, 0); 64];
    let depths: [64]usize = [@as(usize, 0); 64];
    let stack_len: usize = 0;

    if (t_node := doc.getNode(table_id)) {
        let c = t_node.first_child;
        while (c != NULL_NODE) {
            if (stack_len < 64) {
                stack[stack_len] = c;
                depths[stack_len] = 1;
                stack_len += 1;
            }
            if (cn := doc.getNode(c)) {
                c = cn.next_sibling;
            } else break;
        }
    }

    while (stack_len > 0) {
        stack_len -= 1;
        const curr_id = stack[stack_len];
        const depth = depths[stack_len];
        if (curr := doc.getNode(curr_id)) {
            if (curr.node_type == NodeType.Element) {
                const tag = curr.tag_name;
                if (std.ascii.eqlIgnoreCase(tag, "caption") || std.ascii.eqlIgnoreCase(tag, "th")) {
                    data_signals += 1;
                    break;
                }
                if (std.ascii.eqlIgnoreCase(tag, "td")) {
                    if (curr.getAttribute("scope") != null ||
                        curr.getAttribute("headers") != null ||
                        curr.getAttribute("abbr") != null) {
                        data_signals += 1;
                        break;
                    }
                }
                if (std.ascii.eqlIgnoreCase(tag, "table")) continue;
                if (depth < 5) {
                    let c = curr.first_child;
                    while (c != NULL_NODE) {
                        if (stack_len < 64) {
                            stack[stack_len] = c;
                            depths[stack_len] = depth + 1;
                            stack_len += 1;
                        }
                        if (cn := doc.getNode(c)) {
                            c = cn.next_sibling;
                        } else break;
                    }
                }
            }
        }
    }

    return data_signals == 0;
}

fn getFirstToken(s: []const u8): []const u8 {
    let it = std.mem.tokenizeAny(u8, s, " \t\r\n");
    if (tok := it.next()) {
        return tok;
    }
    return "";
}

fn getExplicitRole(node: *const NodeData): ([]const u8)? {
    const role_opt = node.getAttribute("role");
    if (role_opt != null) {
        const tok = getFirstToken(role_opt.?);
        if (tok.len > 0) return tok;
    }
    return null;
}

fn computeImplicitRole(tag: []const u8, node: *const NodeData): []const u8 {
    if (std.ascii.eqlIgnoreCase(tag, "button")) return "button";
    if (std.ascii.eqlIgnoreCase(tag, "a") || std.ascii.eqlIgnoreCase(tag, "area")) {
        return if (node.getAttribute("href") != null) "link" else "generic";
    }
    if (tag.len == 2 && (tag[0] == 'h' || tag[0] == 'H') && tag[1] >= '1' && tag[1] <= '6') {
        return "heading";
    }
    if (std.ascii.eqlIgnoreCase(tag, "input")) {
        const typ = node.getAttribute("type") ?? "text";
        if (std.ascii.eqlIgnoreCase(typ, "button") ||
            std.ascii.eqlIgnoreCase(typ, "submit") ||
            std.ascii.eqlIgnoreCase(typ, "reset") ||
            std.ascii.eqlIgnoreCase(typ, "image") ||
            std.ascii.eqlIgnoreCase(typ, "file")) {
            return "button";
        }
        if (std.ascii.eqlIgnoreCase(typ, "checkbox")) return "checkbox";
        if (std.ascii.eqlIgnoreCase(typ, "radio")) return "radio";
        if (std.ascii.eqlIgnoreCase(typ, "range")) return "slider";
        if (std.ascii.eqlIgnoreCase(typ, "number")) return "spinbutton";
        if (std.ascii.eqlIgnoreCase(typ, "search")) return "searchbox";
        return "textbox";
    }
    if (std.ascii.eqlIgnoreCase(tag, "img")) {
        if (alt := node.getAttribute("alt")) {
            if (alt.len == 0) return "presentation";
        }
        return "image";
    }
    if (std.ascii.eqlIgnoreCase(tag, "form")) return "form";
    if (std.ascii.eqlIgnoreCase(tag, "select")) {
        if (node.getAttribute("multiple") != null) return "listbox";
        return "combobox";
    }
    if (std.ascii.eqlIgnoreCase(tag, "textarea")) return "textbox";
    if (std.ascii.eqlIgnoreCase(tag, "ul") ||
        std.ascii.eqlIgnoreCase(tag, "ol") ||
        std.ascii.eqlIgnoreCase(tag, "menu")) {
        return "list";
    }
    if (std.ascii.eqlIgnoreCase(tag, "li")) return "listitem";
    if (std.ascii.eqlIgnoreCase(tag, "table")) return "table";
    if (std.ascii.eqlIgnoreCase(tag, "tr")) return "row";
    if (std.ascii.eqlIgnoreCase(tag, "td")) return "cell";
    if (std.ascii.eqlIgnoreCase(tag, "th")) {
        if (sc := node.getAttribute("scope")) {
            if (std.ascii.eqlIgnoreCase(sc, "row")) return "rowheader";
        }
        return "columnheader";
    }
    if (std.ascii.eqlIgnoreCase(tag, "thead") ||
        std.ascii.eqlIgnoreCase(tag, "tbody") ||
        std.ascii.eqlIgnoreCase(tag, "tfoot")) {
        return "rowgroup";
    }
    if (std.ascii.eqlIgnoreCase(tag, "nav")) return "navigation";
    if (std.ascii.eqlIgnoreCase(tag, "header")) return "banner";
    if (std.ascii.eqlIgnoreCase(tag, "footer")) return "contentinfo";
    if (std.ascii.eqlIgnoreCase(tag, "main")) return "main";
    if (std.ascii.eqlIgnoreCase(tag, "aside")) return "complementary";
    if (std.ascii.eqlIgnoreCase(tag, "section")) {
        if (node.getAttribute("aria-label") != null || node.getAttribute("aria-labelledby") != null) {
            return "region";
        }
        return "generic";
    }
    if (std.ascii.eqlIgnoreCase(tag, "article")) return "article";
    if (std.ascii.eqlIgnoreCase(tag, "p")) return "paragraph";
    if (std.ascii.eqlIgnoreCase(tag, "hr")) return "separator";
    if (std.ascii.eqlIgnoreCase(tag, "dialog")) return "dialog";
    if (std.ascii.eqlIgnoreCase(tag, "summary")) return "generic";
    if (std.ascii.eqlIgnoreCase(tag, "figure")) return "figure";
    if (std.ascii.eqlIgnoreCase(tag, "caption") || std.ascii.eqlIgnoreCase(tag, "figcaption")) return "caption";
    if (std.ascii.eqlIgnoreCase(tag, "blockquote")) return "blockquote";
    if (std.ascii.eqlIgnoreCase(tag, "code")) return "code";
    if (std.ascii.eqlIgnoreCase(tag, "time")) return "time";
    if (std.ascii.eqlIgnoreCase(tag, "strong")) return "strong";
    if (std.ascii.eqlIgnoreCase(tag, "em")) return "emphasis";
    if (std.ascii.eqlIgnoreCase(tag, "sub")) return "subscript";
    if (std.ascii.eqlIgnoreCase(tag, "sup")) return "superscript";
    if (std.ascii.eqlIgnoreCase(tag, "mark")) return "mark";
    if (std.ascii.eqlIgnoreCase(tag, "del")) return "deletion";
    if (std.ascii.eqlIgnoreCase(tag, "ins")) return "insertion";
    if (std.ascii.eqlIgnoreCase(tag, "details") || std.ascii.eqlIgnoreCase(tag, "fieldset")) return "group";
    if (std.ascii.eqlIgnoreCase(tag, "svg")) return "graphics-document";
    if (std.ascii.eqlIgnoreCase(tag, "html")) return "document";
    if (std.ascii.eqlIgnoreCase(tag, "body")) return "generic";
    if (std.ascii.eqlIgnoreCase(tag, "option")) return "option";
    if (std.ascii.eqlIgnoreCase(tag, "datalist")) return "listbox";
    if (std.ascii.eqlIgnoreCase(tag, "meter")) return "meter";
    if (std.ascii.eqlIgnoreCase(tag, "progress")) return "progressbar";
    if (std.ascii.eqlIgnoreCase(tag, "search")) return "search";
    if (std.ascii.eqlIgnoreCase(tag, "iframe") || std.ascii.eqlIgnoreCase(tag, "frame")) return "iframe";
    return "generic";
}

fn isFocusable(tag: []const u8, node: *const NodeData): bool {
    if (node.getAttribute("disabled") != null) return false;
    if (std.ascii.eqlIgnoreCase(tag, "button") ||
        std.ascii.eqlIgnoreCase(tag, "select") ||
        std.ascii.eqlIgnoreCase(tag, "textarea") ||
        std.ascii.eqlIgnoreCase(tag, "summary") ||
        std.ascii.eqlIgnoreCase(tag, "iframe")) {
        return true;
    }
    if (std.ascii.eqlIgnoreCase(tag, "input")) {
        const typ = node.getAttribute("type") ?? "text";
        return !std.ascii.eqlIgnoreCase(typ, "hidden");
    }
    if (std.ascii.eqlIgnoreCase(tag, "a") || std.ascii.eqlIgnoreCase(tag, "area")) {
        return node.getAttribute("href") != null;
    }
    if (node.getAttribute("tabindex") != null) {
        return true;
    }
    if (ce := node.getAttribute("contenteditable")) {
        return !std.ascii.eqlIgnoreCase(ce, "false");
    }
    return false;
}

fn isInlineTag(tag: []const u8): bool {
    return std.ascii.eqlIgnoreCase(tag, "span") ||
        std.ascii.eqlIgnoreCase(tag, "a") ||
        std.ascii.eqlIgnoreCase(tag, "em") ||
        std.ascii.eqlIgnoreCase(tag, "strong") ||
        std.ascii.eqlIgnoreCase(tag, "b") ||
        std.ascii.eqlIgnoreCase(tag, "i") ||
        std.ascii.eqlIgnoreCase(tag, "u") ||
        std.ascii.eqlIgnoreCase(tag, "s") ||
        std.ascii.eqlIgnoreCase(tag, "small") ||
        std.ascii.eqlIgnoreCase(tag, "sub") ||
        std.ascii.eqlIgnoreCase(tag, "sup") ||
        std.ascii.eqlIgnoreCase(tag, "code") ||
        std.ascii.eqlIgnoreCase(tag, "label") ||
        std.ascii.eqlIgnoreCase(tag, "abbr") ||
        std.ascii.eqlIgnoreCase(tag, "cite") ||
        std.ascii.eqlIgnoreCase(tag, "q") ||
        std.ascii.eqlIgnoreCase(tag, "mark") ||
        std.ascii.eqlIgnoreCase(tag, "time") ||
        std.ascii.eqlIgnoreCase(tag, "del") ||
        std.ascii.eqlIgnoreCase(tag, "ins");
}

fn isAncestorOrSelf(doc: *const Document, node_id: NodeId, candidate_ancestor: NodeId): bool {
    if (node_id == NULL_NODE || candidate_ancestor == NULL_NODE) return false;
    let cur = node_id;
    let guard: usize = 0;
    while (cur != NULL_NODE && guard < 512) : (guard += 1) {
        if (cur == candidate_ancestor) return true;
        if (n := doc.getNode(cur)) {
            cur = n.parent;
        } else {
            break;
        }
    }
    return false;
}

fn isWhitespaceByte(c: u8): bool {
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

fn writeCollapsedText(src: []const u8, out: []u8, offset_ptr: *usize) {
    let i: usize = 0;
    while (i < src.len && offset_ptr.* < out.len) {
        if (isWhitespaceByte(src[i])) {
            while (i < src.len && isWhitespaceByte(src[i])) : (i += 1) {}
            if (offset_ptr.* > 0 && out[offset_ptr.* - 1] != ' ' && offset_ptr.* < out.len) {
                out[offset_ptr.*] = ' ';
                offset_ptr.* += 1;
            }
        } else {
            out[offset_ptr.*] = src[i];
            offset_ptr.* += 1;
            i += 1;
        }
    }
}

pub struct LiveSelect {
    select_nid: NodeId = NULL_NODE,
    selected_index: i32 = -1,
    selected_opts: [16]NodeId = [NULL_NODE; 16],
    selected_opts_len: usize = 0,
}

pub struct LiveInput {
    nid: NodeId = NULL_NODE,
    checked: bool = false,
    val_offset: usize = 0,
    val_len: usize = 0,
    has_value: bool = false,
}

pub struct AXTree {
    nodes: [MAX_AX_NODES]AXNode = [AXNode{}; MAX_AX_NODES],
    node_count: usize = 0,
    id_buffers: [ID_BUFFER_SIZE]u8 = [0; ID_BUFFER_SIZE],
    text_pool: [TEXT_POOL_SIZE]u8 = [0; TEXT_POOL_SIZE],
    text_pool_len: usize = 0,
    root_url: []const u8 = "",
    live_selects: [32]LiveSelect = [LiveSelect{}; 32],
    live_selects_len: usize = 0,
    live_inputs: [64]LiveInput = [LiveInput{}; 64],
    live_inputs_len: usize = 0,
    input_pool: [4096]u8 = [0; 4096],
    input_pool_len: usize = 0,
    has_live_state: bool = false,
    owned_by: [1024]NodeId = [NULL_NODE; 1024],
    styles: ([]ComputedStyle)? = null,

    fn allocNode(*_): usize? {
        if (_.node_count >= MAX_AX_NODES) return null;
        const idx = _.node_count;
        _.node_count += 1;
        _.nodes[idx] = AXNode{};
        return idx;
    }

    fn getIdBuffer(*_, ax_idx: usize): []u8 {
        const start = ax_idx * 16;
        return _.id_buffers[start .. start + 16];
    }

    fn getNodeStyle(dom_id: NodeId): ComputedStyle? {
        if (st_slice := _.styles) {
            const idx = @as(usize, dom_id);
            if (idx < st_slice.len) {
                return st_slice[idx];
            }
        }
        return null;
    }

    fn isElementHiddenByStyle(doc: *const Document, node: *const NodeData): bool {
        if (ah := node.getAttribute("aria-hidden")) {
            if (std.ascii.eqlIgnoreCase(ah, "true")) return true;
        }
        if (isNoBox(node)) return true;
        if (node.inline_style.len > 0 && inlineStyleVisibilityHidden(node.inline_style)) return true;
        if (st := _.getNodeStyle(node.id)) {
            if (st.display.is_keyword && st.display.keyword == DisplayKeyword.None) return true;
            if (st.visibility == Visibility.Hidden) return true;
        }
        * = doc;
        return false;
    }

    static fn effectiveContentParent(doc: *const Document, parent_id: NodeId): NodeId {
        if (parent_id != NULL_NODE && @as(usize, parent_id) < doc.nodes.items.len) {
            const sr = doc.nodes.items[@as(usize, parent_id)].shadow_root;
            if (sr != NULL_NODE && @as(usize, sr) < doc.nodes.items.len) {
                return sr;
            }
        }
        return parent_id;
    }

    static fn findShadowHostForSlot(doc: *const Document, slot_id: NodeId): NodeId {
        if (slot_id == NULL_NODE || @as(usize, slot_id) >= doc.nodes.items.len) return NULL_NODE;
        let cur = doc.nodes.items[@as(usize, slot_id)].parent;
        let guard: usize = 0;
        while (cur != NULL_NODE && @as(usize, cur) < doc.nodes.items.len && guard < 128) : (guard += 1) {
            const n = &doc.nodes.items[@as(usize, cur)];
            if (n.node_type == NodeType.Document && std.mem.eql(u8, n.tag_name, "#shadow-root")) {
                return n.parent;
            }
            cur = n.parent;
        }
        return NULL_NODE;
    }

    static fn appendSlottedOrFallback(
        doc: *const Document,
        slot_id: NodeId,
        out: *ManagedVec<NodeId>,
        depth: usize,
    ) {
        if (depth > 8 || slot_id == NULL_NODE || @as(usize, slot_id) >= doc.nodes.items.len) return;
        const slot_node = &doc.nodes.items[@as(usize, slot_id)];
        const host_id = AXTree.findShadowHostForSlot(doc, slot_id);
        let matched: usize = 0;
        if (host_id != NULL_NODE && @as(usize, host_id) < doc.nodes.items.len) {
            const slot_name = slot_node.getAttribute("name") orelse "";
            let lc = doc.nodes.items[@as(usize, host_id)].first_child;
            while (lc != NULL_NODE && @as(usize, lc) < doc.nodes.items.len) {
                const lnode = &doc.nodes.items[@as(usize, lc)];
                let matches = false;
                if (lnode.node_type == NodeType.Element) {
                    const target_slot = lnode.getAttribute("slot") orelse "";
                    matches = std.mem.eql(u8, target_slot, slot_name);
                } else if (lnode.node_type == NodeType.Text) {
                    matches = (slot_name.len == 0);
                }
                if (matches) {
                    if (lnode.node_type == NodeType.Element && std.ascii.eqlIgnoreCase(lnode.tag_name, "slot")) {
                        AXTree.appendSlottedOrFallback(doc, lc, out, depth + 1);
                    } else {
                        out.push(lc) catch {};
                    }
                    matched += 1;
                }
                lc = lnode.next_sibling;
            }
        }
        if (matched == 0) {
            let fc = slot_node.first_child;
            while (fc != NULL_NODE && @as(usize, fc) < doc.nodes.items.len) {
                const fnode = &doc.nodes.items[@as(usize, fc)];
                if (fnode.node_type == NodeType.Element && std.ascii.eqlIgnoreCase(fnode.tag_name, "slot")) {
                    AXTree.appendSlottedOrFallback(doc, fc, out, depth + 1);
                } else {
                    out.push(fc) catch {};
                }
                fc = fnode.next_sibling;
            }
        }
    }

    static fn collectEffectiveChildren(
        doc: *const Document,
        parent_id: NodeId,
        out: *ManagedVec<NodeId>,
    ) {
        const eff = AXTree.effectiveContentParent(doc, parent_id);
        if (eff == NULL_NODE || @as(usize, eff) >= doc.nodes.items.len) return;
        let ch = doc.nodes.items[@as(usize, eff)].first_child;
        while (ch != NULL_NODE && @as(usize, ch) < doc.nodes.items.len) {
            const cnode = &doc.nodes.items[@as(usize, ch)];
            if (cnode.node_type == NodeType.Element && std.ascii.eqlIgnoreCase(cnode.tag_name, "slot")) {
                AXTree.appendSlottedOrFallback(doc, ch, out, 0);
            } else {
                out.push(ch) catch {};
            }
            ch = cnode.next_sibling;
        }
    }

    fn collectSubtreeTextInternal(
        *_,
        doc: *const Document,
        node_id: NodeId,
        out: []u8,
        depth: usize,
        pending_space_ptr: *bool,
    ): usize {
        if (depth > 16 || out.len == 0) return 0;
        let is_closed_details = false;
        let elem_node: NodeData? = null;
        if (p := doc.getNode(node_id)) {
            if (p.node_type == NodeType.Element) {
                if (_.isElementHiddenByStyle(doc, &p)) return 0;
                elem_node = p;
                if (std.ascii.eqlIgnoreCase(p.tag_name, "details") && p.getAttribute("open") == null) {
                    is_closed_details = true;
                }
            }
        }

        let offset: usize = 0;

        // If element is <input> or <textarea>, extract its value if applicable
        if (en := elem_node) {
            if (std.ascii.eqlIgnoreCase(en.tag_name, "input")) {
                const typ = en.getAttribute("type") ?? "text";
                if (!std.ascii.eqlIgnoreCase(typ, "hidden") &&
                    !std.ascii.eqlIgnoreCase(typ, "checkbox") &&
                    !std.ascii.eqlIgnoreCase(typ, "radio") &&
                    !std.ascii.eqlIgnoreCase(typ, "file") &&
                    !std.ascii.eqlIgnoreCase(typ, "password")) {
                    let inp_val: []const u8 = "";
                    if (li := _.findLiveInput(node_id)) {
                        if (li.has_value) {
                            inp_val = _.input_pool[li.val_offset .. li.val_offset + li.val_len];
                        }
                    } else if (v := en.getAttribute("value")) {
                        inp_val = v;
                    }
                    const trimmed_v = std.mem.trim(u8, inp_val, " \t\r\n");
                    if (trimmed_v.len > 0) {
                        if (pending_space_ptr.* && offset < out.len) {
                            out[offset] = ' ';
                            offset += 1;
                        }
                        writeCollapsedText(trimmed_v, out, &offset);
                        pending_space_ptr.* = true;
                    }
                }
                return offset;
            }
            if (std.ascii.eqlIgnoreCase(en.tag_name, "textarea")) {
                if (li := _.findLiveInput(node_id)) {
                    if (li.has_value) {
                        const trimmed_v = std.mem.trim(u8, _.input_pool[li.val_offset .. li.val_offset + li.val_len], " \t\r\n");
                        if (trimmed_v.len > 0) {
                            if (pending_space_ptr.* && offset < out.len) {
                                out[offset] = ' ';
                                offset += 1;
                            }
                            writeCollapsedText(trimmed_v, out, &offset);
                            pending_space_ptr.* = true;
                            return offset;
                        }
                    }
                }
            }
        }

        // ::before pseudo-element content
        const node_style = _.getNodeStyle(node_id);
        if (st := node_style) {
            if (st.has_before_content && st.before_content_len > 0) {
                const before_hidden = (st.before_visibility != null && st.before_visibility.? == Visibility.Hidden) ||
                    (st.before_display != null && st.before_display.?.is_keyword && st.before_display.?.keyword == DisplayKeyword.None);
                if (!before_hidden) {
                    const before_is_block = st.before_display != null && !st.before_display.?.is_keyword && st.before_display.?.pair.outside == DisplayOutside.Block;
                    const b_txt = st.before_content_buf[0..st.before_content_len];
                    if ((before_is_block || pending_space_ptr.*) && offset < out.len) {
                        out[offset] = ' ';
                        offset += 1;
                    }
                    const copy_len = @min(b_txt.len, out.len - offset);
                    @memcpy(out[offset .. offset + copy_len], b_txt[0..copy_len]);
                    offset += copy_len;
                    pending_space_ptr.* = before_is_block;
                }
            }
        }

        let seen_summary = false;
        let eff_kids = ManagedVec<NodeId>.init(std.heap.page_allocator);
        AXTree.collectEffectiveChildren(doc, node_id, &eff_kids);
        for (curr of eff_kids.items) {
            if (offset >= out.len) break;
            if (n := doc.getNode(curr)) {
                let skip_child = false;
                if (is_closed_details) {
                    if (!seen_summary && n.node_type == NodeType.Element && std.ascii.eqlIgnoreCase(n.tag_name, "summary")) {
                        seen_summary = true;
                    } else {
                        skip_child = true;
                    }
                }
                if (!skip_child) {
                    if (n.node_type == NodeType.Text) {
                        const raw = n.text_content;
                        const trimmed = std.mem.trim(u8, raw, " \t\r\n");
                        if (trimmed.len == 0) {
                            if (raw.len > 0) {
                                pending_space_ptr.* = true;
                            }
                        } else {
                            if (isWhitespaceByte(raw[0])) {
                                pending_space_ptr.* = true;
                            }
                            if (pending_space_ptr.* && offset < out.len) {
                                if (offset == 0 || out[offset - 1] != ' ') {
                                    out[offset] = ' ';
                                    offset += 1;
                                }
                            }
                            writeCollapsedText(trimmed, out, &offset);
                            pending_space_ptr.* = isWhitespaceByte(raw[raw.len - 1]);
                        }
                    } else if (n.node_type == NodeType.Element) {
                        if (!isSkipTag(n.tag_name) && !_.isElementHiddenByStyle(doc, &n)) {
                            const child_is_inline = isInlineTag(n.tag_name);
                            if (!child_is_inline) {
                                pending_space_ptr.* = true;
                            }
                            const sub_len = _.collectSubtreeTextInternal(doc, curr, out[offset..], depth + 1, pending_space_ptr);
                            offset += sub_len;
                            if (!child_is_inline && sub_len > 0) {
                                pending_space_ptr.* = true;
                            }
                        }
                    }
                }
            }
        }

        // ::after pseudo-element content
        if (st := node_style) {
            if (st.has_after_content && st.after_content_len > 0) {
                const after_hidden = (st.after_visibility != null && st.after_visibility.? == Visibility.Hidden) ||
                    (st.after_display != null && st.after_display.?.is_keyword && st.after_display.?.keyword == DisplayKeyword.None);
                if (!after_hidden) {
                    const after_is_block = st.after_display != null && !st.after_display.?.is_keyword && st.after_display.?.pair.outside == DisplayOutside.Block;
                    const a_txt = st.after_content_buf[0..st.after_content_len];
                    if ((after_is_block || pending_space_ptr.*) && offset < out.len) {
                        if (offset == 0 || out[offset - 1] != ' ') {
                            out[offset] = ' ';
                            offset += 1;
                        }
                    }
                    const copy_len = @min(a_txt.len, out.len - offset);
                    @memcpy(out[offset .. offset + copy_len], a_txt[0..copy_len]);
                    offset += copy_len;
                    pending_space_ptr.* = after_is_block;
                }
            }
        }

        // aria-owns text contribution (with circular ownership protection)
        if (en := elem_node) {
            if (owns_str := en.getAttribute("aria-owns")) {
                let it = std.mem.tokenizeAny(u8, owns_str, " \t\r\n");
                while (id_tok := it.next()) {
                    if (offset >= out.len) break;
                    const target_id = doc.getElementById(id_tok);
                    if (target_id == NULL_NODE) continue;
                    if (isAncestorOrSelf(doc, node_id, target_id)) continue;
                    pending_space_ptr.* = true;
                    const sub_len = _.collectSubtreeTextInternal(doc, target_id, out[offset..], depth + 1, pending_space_ptr);
                    offset += sub_len;
                    if (sub_len > 0) {
                        pending_space_ptr.* = true;
                    }
                }
            }
        }

        return offset;
    }

    fn collectSubtreeText(*_, doc: *const Document, dom_id: NodeId): []const u8 {
        const remain = TEXT_POOL_SIZE - _.text_pool_len;
        if (remain < 16) return "";
        const out_slice = _.text_pool[_.text_pool_len..];
        let pending_space = false;
        const written = _.collectSubtreeTextInternal(doc, dom_id, out_slice, 0, &pending_space);
        let trim_start: usize = 0;
        while (trim_start < written && out_slice[trim_start] == ' ') : (trim_start += 1) {}
        let trim_end: usize = written;
        while (trim_end > trim_start && out_slice[trim_end - 1] == ' ') : (trim_end -= 1) {}
        if (trim_end <= trim_start) return "";
        const result = _.text_pool[_.text_pool_len + trim_start .. _.text_pool_len + trim_end];
        _.text_pool_len += written;
        return result;
    }

    fn findLabelFor(*_, doc: *const Document, id_val: []const u8): ([]const u8)? {
        if (id_val.len == 0) return null;
        let i: usize = 1;
        while (i < doc.nodeCount()) : (i += 1) {
            if (n := doc.getNode(@intCast(i))) {
                if (n.node_type == NodeType.Element && std.ascii.eqlIgnoreCase(n.tag_name, "label")) {
                    if (for_attr := n.getAttribute("for")) {
                        if (std.mem.eql(u8, for_attr, id_val)) {
                            return _.collectSubtreeText(doc, @intCast(i));
                        }
                    }
                }
            }
        }
        return null;
    }

    fn findWrappingLabel(*_, doc: *const Document, dom_id: NodeId): ([]const u8)? {
        let curr = doc.getParent(dom_id);
        let depth: usize = 0;
        while (curr != NULL_NODE && depth < 8) : (depth += 1) {
            if (n := doc.getNode(curr)) {
                if (n.node_type == NodeType.Element && std.ascii.eqlIgnoreCase(n.tag_name, "label")) {
                    return _.collectSubtreeText(doc, curr);
                }
                curr = n.parent;
            } else {
                break;
            }
        }
        return null;
    }

    fn findChildTextByTag(*_, doc: *const Document, parent_id: NodeId, tag: []const u8): ([]const u8)? {
        let curr = doc.getFirstChild(parent_id);
        while (curr != NULL_NODE) {
            if (n := doc.getNode(curr)) {
                if (n.node_type == NodeType.Element && std.ascii.eqlIgnoreCase(n.tag_name, tag)) {
                    return _.collectSubtreeText(doc, curr);
                }
                curr = n.next_sibling;
            } else {
                break;
            }
        }
        return null;
    }

    fn fetchLiveState(*_, session: *CdpPageSession) {
        if (!session.has_document) return;
        const js_expr = "(() => { const selects = document.querySelectorAll ? document.querySelectorAll('select') : []; const res = []; for (let i = 0; i < selects.length; i++) { const s = selects[i]; const s_nid = (typeof s._nid === 'number') ? s._nid : 0; const s_idx = typeof s.selectedIndex === 'number' ? s.selectedIndex : -1; const opts = s.options; const opt_ids = []; if (opts) { for (let j = 0; j < opts.length; j++) { if (opts[j].selected) { const o_nid = (typeof opts[j]._nid === 'number') ? opts[j]._nid : 0; if (o_nid > 0) opt_ids.push(o_nid); } } } res.push(s_nid + ':' + s_idx + ';' + opt_ids.join(',')); } return res.join('|'); })()";
        const val = session.ctx.eval(js_expr);
        const cstr = session.ctx.toCString(val);
        if (cstr.len > 0) {
            _.has_live_state = true;
            let sel_it = std.mem.splitScalar(u8, cstr, '|');
            while (sel_chunk := sel_it.next()) {
                if (_.live_selects_len >= 32) break;
                let semi_it = std.mem.splitScalar(u8, sel_chunk, ';');
                const head = semi_it.next() ?? "";
                const opts_str = semi_it.next() ?? "";

                let colon_it = std.mem.splitScalar(u8, head, ':');
                const s_nid_str = colon_it.next() ?? "";
                const s_idx_str = colon_it.next() ?? "";

                const s_nid = @as(NodeId, std.fmt.parseInt(u32, s_nid_str, 10) catch 0);
                const s_idx = std.fmt.parseInt(i32, s_idx_str, 10) catch -1;

                let ls = LiveSelect{
                    select_nid: s_nid,
                    selected_index: s_idx,
                    selected_opts: [NULL_NODE; 16],
                    selected_opts_len: 0,
                };

                if (opts_str.len > 0) {
                    let opt_it = std.mem.splitScalar(u8, opts_str, ',');
                    while (opt_str := opt_it.next()) {
                        if (ls.selected_opts_len >= 16) break;
                        const onid = @as(NodeId, std.fmt.parseInt(u32, opt_str, 10) catch 0);
                        if (onid != NULL_NODE) {
                            ls.selected_opts[ls.selected_opts_len] = onid;
                            ls.selected_opts_len += 1;
                        }
                    }
                }

                _.live_selects[_.live_selects_len] = ls;
                _.live_selects_len += 1;
            }
        }
        session.ctx.freeValue(val);

        const js_inp = "(() => { const list = document.querySelectorAll ? document.querySelectorAll('input, textarea') : []; const res = []; for (let i = 0; i < list.length && res.length < 64; i++) { const el = list[i]; const nid = (typeof el._nid === 'number') ? el._nid : 0; if (nid <= 0) continue; const chk = el.checked ? '1' : '0'; const v = (el.value !== undefined && el.value !== null) ? String(el.value) : ''; let hex = ''; for (let j = 0; j < v.length && j < 512; j++) { const cp = v.charCodeAt(j); if (cp < 0x80) { hex += (cp < 16 ? '0' : '') + cp.toString(16); } else if (cp < 0x800) { const b0 = 0xc0 | (cp >> 6); const b1 = 0x80 | (cp & 0x3f); hex += b0.toString(16) + b1.toString(16); } else if (cp >= 0xd800 && cp <= 0xdbff && j + 1 < v.length) { const cp2 = v.charCodeAt(j + 1); if (cp2 >= 0xdc00 && cp2 <= 0xdfff) { j++; const full = 0x10000 + (((cp - 0xd800) << 10) | (cp2 - 0xdc00)); const b0 = 0xf0 | (full >> 18); const b1 = 0x80 | ((full >> 12) & 0x3f); const b2 = 0x80 | ((full >> 6) & 0x3f); const b3 = 0x80 | (full & 0x3f); hex += b0.toString(16) + b1.toString(16) + b2.toString(16) + b3.toString(16); continue; } const b0 = 0xe0 | (cp >> 12); const b1 = 0x80 | ((cp >> 6) & 0x3f); const b2 = 0x80 | (cp & 0x3f); hex += b0.toString(16) + b1.toString(16) + b2.toString(16); } else { const b0 = 0xe0 | (cp >> 12); const b1 = 0x80 | ((cp >> 6) & 0x3f); const b2 = 0x80 | (cp & 0x3f); hex += b0.toString(16) + b1.toString(16) + b2.toString(16); } } res.push(nid + ':' + chk + ':' + hex); } return res.join('|'); })()";
        const val_inp = session.ctx.eval(js_inp);
        const cstr_inp = session.ctx.toCString(val_inp);
        if (cstr_inp.len > 0) {
            _.has_live_state = true;
            let inp_it = std.mem.splitScalar(u8, cstr_inp, '|');
            while (inp_chunk := inp_it.next()) {
                if (inp_chunk.len == 0 || _.live_inputs_len >= 64) continue;
                let col_it = std.mem.splitScalar(u8, inp_chunk, ':');
                const nid_s = col_it.next() ?? "";
                const chk_s = col_it.next() ?? "";
                const hex_s = col_it.next() ?? "";
                const inid = @as(NodeId, std.fmt.parseInt(u32, nid_s, 10) catch 0);
                if (inid == NULL_NODE) continue;
                let li = LiveInput{
                    nid: inid,
                    checked: std.mem.eql(u8, chk_s, "1"),
                    val_offset: _.input_pool_len,
                    val_len: 0,
                    has_value: false,
                };
                const byte_len = hex_s.len / 2;
                const remain = 4096 - _.input_pool_len;
                if (byte_len > 0 && byte_len <= remain) {
                    let bi: usize = 0;
                    while (bi < byte_len) : (bi += 1) {
                        const hi = std.fmt.charToDigit(hex_s[bi * 2], 16) catch 0;
                        const lo = std.fmt.charToDigit(hex_s[bi * 2 + 1], 16) catch 0;
                        _.input_pool[_.input_pool_len + bi] = (hi << 4) | lo;
                    }
                    _.input_pool_len += byte_len;
                    li.val_len = byte_len;
                    li.has_value = true;
                }
                _.live_inputs[_.live_inputs_len] = li;
                _.live_inputs_len += 1;
            }
        }
        session.ctx.freeValue(val_inp);
    }

    fn findLiveInput(nid: NodeId): LiveInput? {
        if (!_.has_live_state) return null;
        let i: usize = 0;
        while (i < _.live_inputs_len) : (i += 1) {
            if (_.live_inputs[i].nid == nid) return _.live_inputs[i];
        }
        return null;
    }

    fn findSelectedOptionText(*_, doc: *const Document, select_id: NodeId): ([]const u8)? {
        if (_.has_live_state) {
            let i: usize = 0;
            while (i < _.live_selects_len) : (i += 1) {
                if (_.live_selects[i].select_nid == select_id) {
                    const ls = &_.live_selects[i];
                    if (ls.selected_index < 0 || ls.selected_opts_len == 0) {
                        return null;
                    }
                    const chosen = ls.selected_opts[0];
                    if (chosen != NULL_NODE) {
                        if (opt_node := doc.getNode(chosen)) {
                            if (lbl := opt_node.getAttribute("label")) return lbl;
                            const txt = _.collectSubtreeText(doc, chosen);
                            if (txt.len > 0) return txt;
                            if (val := opt_node.getAttribute("value")) return val;
                        }
                    }
                    return null;
                }
            }
        }

        let first_opt: NodeId = NULL_NODE;
        let selected_opt: NodeId = NULL_NODE;
        let curr = doc.getFirstChild(select_id);
        while (curr != NULL_NODE) {
            if (n := doc.getNode(curr)) {
                if (n.node_type == NodeType.Element && std.ascii.eqlIgnoreCase(n.tag_name, "option")) {
                    if (first_opt == NULL_NODE) first_opt = curr;
                    if (n.getAttribute("selected") != null) {
                        selected_opt = curr;
                    }
                }
                curr = n.next_sibling;
            } else {
                break;
            }
        }
        const chosen = if (selected_opt != NULL_NODE) selected_opt else first_opt;
        if (chosen != NULL_NODE) {
            if (opt_node := doc.getNode(chosen)) {
                if (lbl := opt_node.getAttribute("label")) return lbl;
                const txt = _.collectSubtreeText(doc, chosen);
                if (txt.len > 0) return txt;
                if (val := opt_node.getAttribute("value")) return val;
            }
        }
        return null;
    }

    fn computeName(*_, doc: *const Document, node: *const NodeData, role: []const u8): []const u8 {
        // 1. aria-labelledby
        if (labelled_by := node.getAttribute("aria-labelledby")) {
            let it = std.mem.tokenizeAny(u8, labelled_by, " \t\r\n");
            let found_any = false;
            const start_pos = _.text_pool_len;
            while (id_tok := it.next()) {
                const target_id = doc.getElementById(id_tok);
                if (target_id != NULL_NODE) {
                    const txt = _.collectSubtreeText(doc, target_id);
                    if (txt.len > 0) {
                        found_any = true;
                    }
                }
            }
            if (found_any) {
                return _.text_pool[start_pos .. _.text_pool_len];
            }
        }

        // 2. aria-label
        if (aria_label := node.getAttribute("aria-label")) {
            const trimmed = std.mem.trim(u8, aria_label, " \t\r\n");
            if (trimmed.len > 0) return trimmed;
        }

        // 3. Tag-specific name calculation
        const tag = node.tag_name;
        if (std.ascii.eqlIgnoreCase(tag, "img") || std.ascii.eqlIgnoreCase(tag, "area")) {
            if (alt := node.getAttribute("alt")) return alt;
        }

        if (std.ascii.eqlIgnoreCase(tag, "input")) {
            const typ = node.getAttribute("type") ?? "text";
            if (std.ascii.eqlIgnoreCase(typ, "button") ||
                std.ascii.eqlIgnoreCase(typ, "submit") ||
                std.ascii.eqlIgnoreCase(typ, "reset")) {
                if (v := node.getAttribute("value")) return v;
                if (std.ascii.eqlIgnoreCase(typ, "submit")) return "Submit";
                if (std.ascii.eqlIgnoreCase(typ, "reset")) return "Reset";
            }
            if (std.ascii.eqlIgnoreCase(typ, "image")) {
                if (alt := node.getAttribute("alt")) return alt;
            }
            if (id_val := node.getAttribute("id")) {
                if (lbl := _.findLabelFor(doc, id_val)) return lbl;
            }
            if (lbl := _.findWrappingLabel(doc, node.id)) return lbl;
            if (std.ascii.eqlIgnoreCase(typ, "file")) {
                return "Choose File";
            }
            if (ph := node.getAttribute("placeholder")) return ph;
        }

        if (std.ascii.eqlIgnoreCase(tag, "textarea")) {
            if (id_val := node.getAttribute("id")) {
                if (lbl := _.findLabelFor(doc, id_val)) return lbl;
            }
            if (lbl := _.findWrappingLabel(doc, node.id)) return lbl;
            if (ph := node.getAttribute("placeholder")) return ph;
        }

        if (std.ascii.eqlIgnoreCase(tag, "select")) {
            if (id_val := node.getAttribute("id")) {
                if (lbl := _.findLabelFor(doc, id_val)) return lbl;
            }
            if (lbl := _.findWrappingLabel(doc, node.id)) return lbl;
        }

        if (std.ascii.eqlIgnoreCase(tag, "fieldset")) {
            if (legend := _.findChildTextByTag(doc, node.id, "legend")) return legend;
        }

        if (std.ascii.eqlIgnoreCase(tag, "table")) {
            if (caption := _.findChildTextByTag(doc, node.id, "caption")) return caption;
        }

        if (std.ascii.eqlIgnoreCase(tag, "figure")) {
            if (figcap := _.findChildTextByTag(doc, node.id, "figcaption")) return figcap;
        }

        if (std.ascii.eqlIgnoreCase(tag, "svg")) {
            if (title_text := _.findChildTextByTag(doc, node.id, "title")) return title_text;
        }

        // 4. Content naming tags / roles
        if (std.ascii.eqlIgnoreCase(tag, "button") ||
            std.ascii.eqlIgnoreCase(tag, "a") ||
            std.ascii.eqlIgnoreCase(tag, "th") ||
            std.ascii.eqlIgnoreCase(tag, "td") ||
            std.ascii.eqlIgnoreCase(tag, "option") ||
            std.ascii.eqlIgnoreCase(tag, "em") ||
            std.ascii.eqlIgnoreCase(tag, "strong") ||
            std.ascii.eqlIgnoreCase(tag, "code") ||
            (tag.len == 2 && (tag[0] == 'h' || tag[0] == 'H') && tag[1] >= '1' && tag[1] <= '6') ||
            std.mem.eql(u8, role, "button") ||
            std.mem.eql(u8, role, "link") ||
            std.mem.eql(u8, role, "heading") ||
            std.mem.eql(u8, role, "cell") ||
            std.mem.eql(u8, role, "checkbox") ||
            std.mem.eql(u8, role, "columnheader") ||
            std.mem.eql(u8, role, "gridcell") ||
            std.mem.eql(u8, role, "menuitem") ||
            std.mem.eql(u8, role, "option") ||
            std.mem.eql(u8, role, "radio") ||
            std.mem.eql(u8, role, "row") ||
            std.mem.eql(u8, role, "rowheader") ||
            std.mem.eql(u8, role, "switch") ||
            std.mem.eql(u8, role, "tab") ||
            std.mem.eql(u8, role, "tooltip") ||
            std.mem.eql(u8, role, "treeitem")) {
            const txt = _.collectSubtreeText(doc, node.id);
            if (txt.len > 0 && txt.len <= 900) return txt;
        }

        // 5. Title fallback
        if (title := node.getAttribute("title")) {
            const trimmed = std.mem.trim(u8, title, " \t\r\n");
            if (trimmed.len > 0) return trimmed;
        }

        // 6. Subtree text fallback (skip container/generic/non-name-from-contents roles and form controls)
        if (!std.ascii.eqlIgnoreCase(tag, "input") &&
            !std.ascii.eqlIgnoreCase(tag, "textarea") &&
            !std.ascii.eqlIgnoreCase(tag, "select") &&
            !std.mem.eql(u8, role, "generic") &&
            !std.mem.eql(u8, role, "none") &&
            !std.mem.eql(u8, role, "presentation") &&
            !std.mem.eql(u8, role, "group") &&
            !std.mem.eql(u8, role, "region") &&
            !std.mem.eql(u8, role, "textbox") &&
            !std.mem.eql(u8, role, "searchbox") &&
            !std.mem.eql(u8, role, "combobox") &&
            !std.mem.eql(u8, role, "listbox") &&
            !std.mem.eql(u8, role, "slider") &&
            !std.mem.eql(u8, role, "spinbutton") &&
            !std.mem.eql(u8, role, "list") &&
            !std.mem.eql(u8, role, "paragraph") &&
            !std.mem.eql(u8, role, "listitem") &&
            !std.mem.eql(u8, role, "blockquote") &&
            !std.mem.eql(u8, role, "caption") &&
            !std.mem.eql(u8, role, "definition") &&
            !std.mem.eql(u8, role, "term") &&
            !std.mem.eql(u8, role, "document") &&
            !std.mem.eql(u8, role, "RootWebArea")) {
            const fallback_txt = _.collectSubtreeText(doc, node.id);
            if (fallback_txt.len > 0 && fallback_txt.len <= 900) return fallback_txt;
        }

        return "";
    }

    fn computeDescription(*_, doc: *const Document, node: *const NodeData): []const u8 {
        if (described_by := node.getAttribute("aria-describedby")) {
            let it = std.mem.tokenizeAny(u8, described_by, " \t\r\n");
            let found_any = false;
            const start_pos = _.text_pool_len;
            while (id_tok := it.next()) {
                const target_id = doc.getElementById(id_tok);
                if (target_id != NULL_NODE) {
                    const txt = _.collectSubtreeText(doc, target_id);
                    if (txt.len > 0) {
                        found_any = true;
                    }
                }
            }
            if (found_any) {
                return _.text_pool[start_pos .. _.text_pool_len];
            }
        }
        if (aria_desc := node.getAttribute("aria-description")) {
            return std.mem.trim(u8, aria_desc, " \t\r\n");
        }
        return "";
    }

    fn computeValue(*_, doc: *const Document, node: *const NodeData): ([]const u8)? {
        if (vn := node.getAttribute("aria-valuenow")) return vn;
        if (std.ascii.eqlIgnoreCase(node.tag_name, "input")) {
            const typ = node.getAttribute("type") ?? "text";
            if (std.ascii.eqlIgnoreCase(typ, "checkbox") ||
                std.ascii.eqlIgnoreCase(typ, "radio") ||
                std.ascii.eqlIgnoreCase(typ, "file")) {
                return null;
            }
            if (li := _.findLiveInput(node.id)) {
                if (li.has_value) {
                    return _.input_pool[li.val_offset .. li.val_offset + li.val_len];
                }
                return null;
            }
            if (v := node.getAttribute("value")) return v;
        }
        if (std.ascii.eqlIgnoreCase(node.tag_name, "textarea")) {
            if (li := _.findLiveInput(node.id)) {
                if (li.has_value) {
                    return _.input_pool[li.val_offset .. li.val_offset + li.val_len];
                }
            }
            if (v := node.getAttribute("value")) return v;
            const txt = _.collectSubtreeText(doc, node.id);
            if (txt.len > 0 && txt.len <= 900) return txt;
        }
        if (std.ascii.eqlIgnoreCase(node.tag_name, "select")) {
            return _.findSelectedOptionText(doc, node.id);
        }
        if (vt := node.getAttribute("aria-valuetext")) return vt;
        return null;
    }

    fn resolveAttrUrl(*_, raw_url: []const u8): []const u8 {
        if (_.root_url.len == 0) return raw_url;
        const remain = TEXT_POOL_SIZE - _.text_pool_len;
        if (remain < 256) return raw_url;
        const start = _.text_pool_len;
        const res = resolveUrl(raw_url, _.root_url, _.text_pool[start..]);
        if (res.len > 0) {
            _.text_pool_len += res.len;
            return _.text_pool[start .. start + res.len];
        }
        return raw_url;
    }

    fn populateProperties(*_, doc: *const Document, ax_idx: usize, node: *const NodeData, role: []const u8) {
        let node_ref = &_.nodes[ax_idx];

        if (node.tag_name.len == 2 && (node.tag_name[0] == 'h' || node.tag_name[0] == 'H')) {
            const c = node.tag_name[1];
            if (c >= '1' && c <= '6') {
                node_ref.addProperty(AXProperty.create("level", AxValue.fromInt("integer", @as(i64, c - '0'))));
            }
        }
        if (al := node.getAttribute("aria-level")) {
            const level_num = std.fmt.parseInt(i64, std.mem.trim(u8, al, " \t\r\n"), 10) catch 0;
            if (level_num > 0) {
                node_ref.addProperty(AXProperty.create("level", AxValue.fromInt("integer", level_num)));
            }
        } else if (std.ascii.eqlIgnoreCase(node.tag_name, "li") || std.ascii.eqlIgnoreCase(role, "listitem")) {
            let depth: i64 = 0;
            let p_dom = node.parent;
            while (p_dom != NULL_NODE) {
                if (p_node := doc.getNode(p_dom)) {
                    if (p_node.node_type == NodeType.Element) {
                        if (std.ascii.eqlIgnoreCase(p_node.tag_name, "ul") ||
                            std.ascii.eqlIgnoreCase(p_node.tag_name, "ol") ||
                            std.ascii.eqlIgnoreCase(p_node.tag_name, "menu")) {
                            depth += 1;
                        }
                    }
                    p_dom = p_node.parent;
                } else {
                    break;
                }
            }
            if (depth > 0) {
                node_ref.addProperty(AXProperty.create("level", AxValue.fromInt("integer", depth)));
            }
        }

        if (std.mem.eql(u8, role, "link") || std.ascii.eqlIgnoreCase(node.tag_name, "a") || std.ascii.eqlIgnoreCase(node.tag_name, "area")) {
            if (href := node.getAttribute("href")) {
                node_ref.addProperty(AXProperty.create("url", AxValue.fromString("string", _.resolveAttrUrl(href))));
            }
        } else if (std.ascii.eqlIgnoreCase(node.tag_name, "img")) {
            if (src := node.getAttribute("src")) {
                node_ref.addProperty(AXProperty.create("url", AxValue.fromString("string", _.resolveAttrUrl(src))));
            }
        }

        if (aks := node.getAttribute("aria-keyshortcuts")) {
            node_ref.addProperty(AXProperty.create("keyshortcuts", AxValue.fromString("string", aks)));
        } else if (ak := node.getAttribute("accesskey")) {
            const remain = TEXT_POOL_SIZE - _.text_pool_len;
            if (remain >= 32) {
                const out_slice = _.text_pool[_.text_pool_len..];
                const ks_str = std.fmt.bufPrint(out_slice, "Ctrl+Alt+{s}", .{ak}) catch "";
                if (ks_str.len > 0) {
                    _.text_pool_len += ks_str.len;
                    node_ref.addProperty(AXProperty.create("keyshortcuts", AxValue.fromString("string", ks_str)));
                }
            }
        }

        // Kitesurf 737b3e9: propagate disabled state from enclosing <fieldset disabled> (first <legend> escapes),
        // <select disabled>/<optgroup disabled> (for <option>), and aria-disabled="true" ancestors.
        const is_ctrl_tag = std.ascii.eqlIgnoreCase(node.tag_name, "input") ||
            std.ascii.eqlIgnoreCase(node.tag_name, "textarea") ||
            std.ascii.eqlIgnoreCase(node.tag_name, "select") ||
            std.ascii.eqlIgnoreCase(node.tag_name, "button") ||
            std.ascii.eqlIgnoreCase(node.tag_name, "option") ||
            std.ascii.eqlIgnoreCase(node.tag_name, "optgroup") ||
            std.ascii.eqlIgnoreCase(node.tag_name, "fieldset");
        let anc_disabled_fieldset = false;
        let anc_disabled_choice = false;
        let anc_aria_disabled = false;
        if (is_ctrl_tag) {
            let child_id = node.id;
            let anc_id = node.parent;
            let depth_d: u32 = 0;
            while (anc_id != NULL_NODE && @as(usize, anc_id) < doc.nodes.items.len && depth_d < 64) : (depth_d += 1) {
                const an = &doc.nodes.items[@as(usize, anc_id)];
                if (an.node_type == NodeType.Element) {
                    if (std.ascii.eqlIgnoreCase(an.tag_name, "fieldset") && an.getAttribute("disabled") != null) {
                        // HTML disabled-ancestor rule: first <legend> child of this <fieldset> escapes it.
                        let first_legend: NodeId = NULL_NODE;
                        let fc = an.first_child;
                        while (fc != NULL_NODE && @as(usize, fc) < doc.nodes.items.len) {
                            const fcn = &doc.nodes.items[@as(usize, fc)];
                            if (fcn.node_type == NodeType.Element && std.ascii.eqlIgnoreCase(fcn.tag_name, "legend")) {
                                first_legend = fc;
                                break;
                            }
                            fc = fcn.next_sibling;
                        }
                        if (first_legend == NULL_NODE || child_id != first_legend) {
                            anc_disabled_fieldset = true;
                        }
                    } else if ((std.ascii.eqlIgnoreCase(an.tag_name, "select") || std.ascii.eqlIgnoreCase(an.tag_name, "optgroup")) && an.getAttribute("disabled") != null) {
                        if (std.ascii.eqlIgnoreCase(node.tag_name, "option")) {
                            anc_disabled_choice = true;
                        }
                    }
                    if (ad_anc := an.getAttribute("aria-disabled")) {
                        if (std.ascii.eqlIgnoreCase(ad_anc, "true")) {
                            anc_aria_disabled = true;
                        }
                    }
                }
                child_id = anc_id;
                anc_id = an.parent;
            }
        }

        if (isFocusable(node.tag_name, node) && !anc_disabled_fieldset) {
            node_ref.addProperty(AXProperty.create("focusable", AxValue.fromBool("booleanOrUndefined", true)));
        }

        if (node.getAttribute("disabled") != null || anc_disabled_fieldset || anc_disabled_choice || anc_aria_disabled) {
            node_ref.addProperty(AXProperty.create("disabled", AxValue.fromBool("boolean", true)));
        } else if (ad := node.getAttribute("aria-disabled")) {
            if (std.ascii.eqlIgnoreCase(ad, "true")) {
                node_ref.addProperty(AXProperty.create("disabled", AxValue.fromBool("boolean", true)));
            }
        }

        if (std.ascii.eqlIgnoreCase(node.tag_name, "input") || std.ascii.eqlIgnoreCase(node.tag_name, "textarea")) {
            if (ph := node.getAttribute("placeholder")) {
                if (ph.len > 0) {
                    node_ref.addProperty(AXProperty.create("placeholder", AxValue.fromString("string", ph)));
                }
            }
        }

        if (std.ascii.eqlIgnoreCase(node.tag_name, "input")) {
            const typ = node.getAttribute("type") ?? "text";
            if (std.ascii.eqlIgnoreCase(typ, "checkbox") || std.ascii.eqlIgnoreCase(typ, "radio")) {
                let is_chk = node.getAttribute("checked") != null;
                if (li := _.findLiveInput(node.id)) {
                    is_chk = li.checked;
                }
                node_ref.addProperty(AXProperty.create("checked", AxValue.fromString("tristate", if (is_chk) "true" else "false")));
            } else if (std.ascii.eqlIgnoreCase(typ, "range") || std.ascii.eqlIgnoreCase(typ, "number")) {
                if (min_str := node.getAttribute("min")) {
                    const min_val = std.fmt.parseInt(i64, std.mem.trim(u8, min_str, " \t\r\n"), 10) catch -1;
                    if (min_val >= 0) node_ref.addProperty(AXProperty.create("valuemin", AxValue.fromInt("number", min_val)));
                }
                if (max_str := node.getAttribute("max")) {
                    const max_val = std.fmt.parseInt(i64, std.mem.trim(u8, max_str, " \t\r\n"), 10) catch -1;
                    if (max_val >= 0) node_ref.addProperty(AXProperty.create("valuemax", AxValue.fromInt("number", max_val)));
                }
                let used_live_now = false;
                if (li := _.findLiveInput(node.id)) {
                    if (li.has_value && li.val_len > 0) {
                        const live_s = _.input_pool[li.val_offset .. li.val_offset + li.val_len];
                        const now_val = std.fmt.parseInt(i64, std.mem.trim(u8, live_s, " \t\r\n"), 10) catch -1;
                        if (now_val >= 0) {
                            node_ref.addProperty(AXProperty.create("valuenow", AxValue.fromInt("number", now_val)));
                            used_live_now = true;
                        }
                    }
                }
                if (!used_live_now) {
                    if (now_str := node.getAttribute("value")) {
                        const now_val = std.fmt.parseInt(i64, std.mem.trim(u8, now_str, " \t\r\n"), 10) catch -1;
                        if (now_val >= 0) node_ref.addProperty(AXProperty.create("valuenow", AxValue.fromInt("number", now_val)));
                    }
                }
            }
        } else if (ac := node.getAttribute("aria-checked")) {
            node_ref.addProperty(AXProperty.create("checked", AxValue.fromString("tristate", ac)));
        }

        if (vmin := node.getAttribute("aria-valuemin")) {
            const min_val = std.fmt.parseInt(i64, std.mem.trim(u8, vmin, " \t\r\n"), 10) catch 0;
            node_ref.addProperty(AXProperty.create("valuemin", AxValue.fromInt("number", min_val)));
        }
        if (vmax := node.getAttribute("aria-valuemax")) {
            const max_val = std.fmt.parseInt(i64, std.mem.trim(u8, vmax, " \t\r\n"), 10) catch 0;
            node_ref.addProperty(AXProperty.create("valuemax", AxValue.fromInt("number", max_val)));
        }
        if (vnow := node.getAttribute("aria-valuenow")) {
            const now_val = std.fmt.parseInt(i64, std.mem.trim(u8, vnow, " \t\r\n"), 10) catch 0;
            node_ref.addProperty(AXProperty.create("valuenow", AxValue.fromInt("number", now_val)));
        }

        if (ap := node.getAttribute("aria-pressed")) {
            node_ref.addProperty(AXProperty.create("pressed", AxValue.fromString("tristate", ap)));
        }

        if (node.getAttribute("required") != null) {
            node_ref.addProperty(AXProperty.create("required", AxValue.fromBool("boolean", true)));
        } else if (arq := node.getAttribute("aria-required")) {
            if (std.ascii.eqlIgnoreCase(arq, "true")) {
                node_ref.addProperty(AXProperty.create("required", AxValue.fromBool("boolean", true)));
            }
        }

        if (node.getAttribute("readonly") != null) {
            node_ref.addProperty(AXProperty.create("readonly", AxValue.fromBool("boolean", true)));
        } else if (aro := node.getAttribute("aria-readonly")) {
            if (std.ascii.eqlIgnoreCase(aro, "true")) {
                node_ref.addProperty(AXProperty.create("readonly", AxValue.fromBool("boolean", true)));
            }
        }

        let is_selected = false;
        let has_explicit_selected = false;
        if (asel := node.getAttribute("aria-selected")) {
            if (std.ascii.eqlIgnoreCase(asel, "true")) {
                is_selected = true;
                has_explicit_selected = true;
            } else if (std.ascii.eqlIgnoreCase(asel, "false")) {
                node_ref.addProperty(AXProperty.create("selected", AxValue.fromBool("boolean", false)));
                has_explicit_selected = true;
            }
        }
        if (!has_explicit_selected) {
            if (_.has_live_state && std.ascii.eqlIgnoreCase(node.tag_name, "option")) {
                let si: usize = 0;
                while (si < _.live_selects_len) : (si += 1) {
                    const ls = &_.live_selects[si];
                    let oi: usize = 0;
                    while (oi < ls.selected_opts_len) : (oi += 1) {
                        if (ls.selected_opts[oi] == node.id) {
                            is_selected = true;
                            break;
                        }
                    }
                    if (is_selected) break;
                }
            } else if (node.getAttribute("selected") != null) {
                is_selected = true;
            }
        }

        if (is_selected) {
            node_ref.addProperty(AXProperty.create("selected", AxValue.fromBool("boolean", true)));
        }

        if (ae := node.getAttribute("aria-expanded")) {
            if (std.ascii.eqlIgnoreCase(ae, "true")) {
                node_ref.addProperty(AXProperty.create("expanded", AxValue.fromBool("boolean", true)));
            } else if (std.ascii.eqlIgnoreCase(ae, "false")) {
                node_ref.addProperty(AXProperty.create("expanded", AxValue.fromBool("boolean", false)));
            }
        } else if (std.ascii.eqlIgnoreCase(node.tag_name, "details") && node.getAttribute("open") != null) {
            node_ref.addProperty(AXProperty.create("expanded", AxValue.fromBool("boolean", true)));
        }

        if (hp := node.getAttribute("aria-haspopup")) {
            if (!std.ascii.eqlIgnoreCase(hp, "false")) {
                const pop_val = if (std.ascii.eqlIgnoreCase(hp, "true")) "menu" else hp;
                node_ref.addProperty(AXProperty.create("hasPopup", AxValue.fromString("token", pop_val)));
            }
        }
    }

    fn collectAriaOwns(*_, doc: *const Document, dom_id: NodeId, depth: usize) {
        if (dom_id == NULL_NODE || depth > 64) return;
        const opt = doc.getNode(dom_id);
        if (opt == null) return;
        const node = opt.?;
        if (node.node_type != NodeType.Element) return;
        if (isSkipTag(node.tag_name)) return;

        if (owns_str := node.getAttribute("aria-owns")) {
            let it = std.mem.tokenizeAny(u8, owns_str, " \t\r\n");
            while (id_tok := it.next()) {
                const target_id = doc.getElementById(id_tok);
                if (target_id == NULL_NODE) continue;
                if (@as(usize, target_id) >= _.owned_by.len) continue;
                if (_.owned_by[@as(usize, target_id)] != NULL_NODE) continue;
                if (isAncestorOrSelf(doc, dom_id, target_id)) continue;
                _.owned_by[@as(usize, target_id)] = dom_id;
            }
        }

        let child_id = node.first_child;
        while (child_id != NULL_NODE) {
            if (c_node := doc.getNode(child_id)) {
                const next_sib = c_node.next_sibling;
                if (c_node.node_type == NodeType.Element) {
                    _.collectAriaOwns(doc, child_id, depth + 1);
                }
                child_id = next_sib;
            } else {
                break;
            }
        }
    }

    fn addPseudoTextNode(*_, parent_ax_idx: usize, dom_id: NodeId, suffix: []const u8, txt: []const u8, frame_id: []const u8) {
        if (txt.len == 0) return;
        const remain = TEXT_POOL_SIZE - _.text_pool_len;
        if (remain == 0) return;
        const copy_len = @min(txt.len, remain);
        const start = _.text_pool_len;
        @memcpy(_.text_pool[start .. start + copy_len], txt[0..copy_len]);
        _.text_pool_len += copy_len;
        const pooled_txt = _.text_pool[start .. start + copy_len];

        const ax_opt = _.allocNode();
        if (ax_opt == null) return;
        const p_ax_idx = ax_opt.?;

        const id_str = std.fmt.bufPrint(_.getIdBuffer(p_ax_idx), "{d}:{s}", .{ dom_id, suffix }) catch "0";
        _.nodes[p_ax_idx].node_id = id_str;
        _.nodes[p_ax_idx].backend_dom_node_id = 0;
        _.nodes[p_ax_idx].frame_id = frame_id;
        _.nodes[p_ax_idx].parent_id = _.nodes[parent_ax_idx].node_id;
        _.nodes[p_ax_idx].ignored = false;
        _.nodes[p_ax_idx].role = AxValue.fromRole("StaticText", true);
        _.nodes[p_ax_idx].name = AxValue.fromComputedString(pooled_txt);
        _.nodes[parent_ax_idx].addChildId(id_str);
    }

    fn buildNode(
        *_,
        doc: *const Document,
        dom_id: NodeId,
        parent_ax_idx: usize,
        frame_id: []const u8,
        inherited_hidden: bool,
        inherited_aria_hidden: bool,
        inherited_vis_hidden: bool,
        inh_layout_table: bool,
    ): usize? {
        if (dom_id == NULL_NODE) return null;
        const opt = doc.getNode(dom_id);
        if (opt == null) return null;
        const node = opt.?;

        if (node.node_type == NodeType.Text) {
            const txt = std.mem.trim(u8, node.text_content, " \t\r\n");
            if (txt.len == 0) return null;
            const ax_opt = _.allocNode();
            if (ax_opt == null) return null;
            const ax_idx = ax_opt.?;

            const id_str = std.fmt.bufPrint(_.getIdBuffer(ax_idx), "{d}", .{dom_id}) catch "0";
            _.nodes[ax_idx].node_id = id_str;
            _.nodes[ax_idx].backend_dom_node_id = dom_id;
            _.nodes[ax_idx].frame_id = frame_id;
            _.nodes[ax_idx].parent_id = _.nodes[parent_ax_idx].node_id;

            const text_hidden = inherited_hidden || inherited_vis_hidden;
            if (text_hidden) {
                _.nodes[ax_idx].ignored = true;
                _.nodes[ax_idx].ignored_reason = if (inherited_aria_hidden) "ariaHiddenSubtree" else "notRendered";
                _.nodes[ax_idx].role = AxValue.fromRole("none", true);
            } else {
                _.nodes[ax_idx].ignored = false;
                _.nodes[ax_idx].role = AxValue.fromRole("StaticText", true);
                _.nodes[ax_idx].name = AxValue.fromComputedString(txt);
            }

            _.nodes[parent_ax_idx].addChildId(id_str);
            return ax_idx;
        }

        if (node.node_type == NodeType.Element) {
            if (isSkipTag(node.tag_name)) return null;

            const ax_opt = _.allocNode();
            if (ax_opt == null) return null;
            const ax_idx = ax_opt.?;

            const id_str = std.fmt.bufPrint(_.getIdBuffer(ax_idx), "{d}", .{dom_id}) catch "0";
            _.nodes[ax_idx].node_id = id_str;
            _.nodes[ax_idx].backend_dom_node_id = dom_id;
            _.nodes[ax_idx].frame_id = frame_id;
            _.nodes[ax_idx].parent_id = _.nodes[parent_ax_idx].node_id;

            _.nodes[parent_ax_idx].addChildId(id_str);

            let self_aria_hidden = false;
            if (ah := node.getAttribute("aria-hidden")) {
                self_aria_hidden = std.ascii.eqlIgnoreCase(ah, "true");
            }
            const aria_hidden = inherited_aria_hidden || self_aria_hidden;
            let self_no_box = isNoBox(&node);
            let self_vis_hidden = false;
            let self_vis_visible = false;
            if (node.inline_style.len > 0) {
                self_vis_hidden = inlineStyleVisibilityHidden(node.inline_style);
                self_vis_visible = inlineStyleVisibilityVisible(node.inline_style);
            }
            if (st := _.getNodeStyle(dom_id)) {
                if (st.display.is_keyword && st.display.keyword == DisplayKeyword.None) {
                    self_no_box = true;
                }
                if (st.visibility == Visibility.Hidden || st.visibility == Visibility.Collapse) {
                    self_vis_hidden = true;
                    self_vis_visible = false;
                } else if (st.visibility == Visibility.Visible && !self_vis_hidden) {
                    self_vis_visible = true;
                }
            }

            const vis_hidden = if (self_vis_hidden) true else if (self_vis_visible) false else inherited_vis_hidden;

            const node_hidden = self_no_box || aria_hidden || vis_hidden;

            const explicit_role = getExplicitRole(&node);
            const role_str = if (explicit_role != null) explicit_role.? else computeImplicitRole(node.tag_name, &node);

            const is_table = std.ascii.eqlIgnoreCase(node.tag_name, "table") && explicit_role == null;
            const starts_layout_table = is_table && isLayoutTable(doc, dom_id);
            const in_layout_table = if (is_table) starts_layout_table else inh_layout_table;
            const demoted_by_table = starts_layout_table || (inh_layout_table && isTablePart(node.tag_name) && explicit_role == null);

            let ignored = false;
            let reason: []const u8 = "notRendered";

            if (node_hidden) {
                ignored = true;
                if (self_aria_hidden) {
                    reason = "ariaHiddenElement";
                } else if (aria_hidden) {
                    reason = "ariaHiddenSubtree";
                } else {
                    reason = "notRendered";
                }
            } else if (std.ascii.eqlIgnoreCase(role_str, "presentation") || std.ascii.eqlIgnoreCase(role_str, "none") || demoted_by_table) {
                ignored = true;
                reason = "presentationalRole";
            } else if (std.ascii.eqlIgnoreCase(node.tag_name, "html")) {
                ignored = true;
                reason = "uninteresting";
            }

            _.nodes[ax_idx].ignored = ignored;
            _.nodes[ax_idx].ignored_reason = reason;

            if (ignored) {
                _.nodes[ax_idx].role = AxValue.fromRole("none", true);
            } else {
                _.nodes[ax_idx].role = AxValue.fromRole(role_str, explicit_role == null);

                const name_str = _.computeName(doc, &node, role_str);
                if (name_str.len > 0) {
                    _.nodes[ax_idx].name = AxValue.fromComputedString(name_str);
                }

                const desc_str = _.computeDescription(doc, &node);
                if (desc_str.len > 0) {
                    _.nodes[ax_idx].description = AxValue.fromComputedString(desc_str);
                }

                if (val_str := _.computeValue(doc, &node)) {
                    _.nodes[ax_idx].value = AxValue.fromString("string", val_str);
                }

                _.populateProperties(doc, ax_idx, &node, role_str);
            }

            // If boxless (display:none or hidden attr), children are not rendered and have no boxes
            if (self_no_box) {
                return ax_idx;
            }

            // ::before pseudo-element StaticText child
            let before_tmp: [64]u8 = [0; 64];
            let pending_inline_before_len: usize = 0;
            const node_style_opt = if (!node_hidden && !aria_hidden) _.getNodeStyle(dom_id) else null;
            if (st := node_style_opt) {
                if (st.has_before_content && st.before_content_len > 0) {
                    const before_hidden = (st.before_visibility != null && st.before_visibility.? == Visibility.Hidden) ||
                        (st.before_display != null && st.before_display.?.is_keyword && st.before_display.?.keyword == DisplayKeyword.None);
                    if (!before_hidden) {
                        const before_is_block = st.before_display != null && !st.before_display.?.is_keyword && st.before_display.?.pair.outside == DisplayOutside.Block;
                        if (before_is_block) {
                            _.addPseudoTextNode(ax_idx, dom_id, "before", st.before_content_buf[0..st.before_content_len], frame_id);
                        } else {
                            const blen = @min(st.before_content_len, before_tmp.len);
                            @memcpy(before_tmp[0..blen], st.before_content_buf[0..blen]);
                            pending_inline_before_len = blen;
                        }
                    }
                }
            }

            // Recurse children (closed <details> only exposes its first <summary> child; shadow hosts & <slot> expand effective children)
            const is_closed_details = std.ascii.eqlIgnoreCase(node.tag_name, "details") && node.getAttribute("open") == null;
            const is_textarea = std.ascii.eqlIgnoreCase(node.tag_name, "textarea");
            let seen_summary = false;
            let eff_kids = ManagedVec<NodeId>.init(std.heap.page_allocator);
            AXTree.collectEffectiveChildren(doc, dom_id, &eff_kids);
            for (child_id of eff_kids.items) {
                if (c_node := doc.getNode(child_id)) {
                    let skip_child = false;
                    if (is_textarea && c_node.node_type == NodeType.Text) {
                        skip_child = true;
                    } else if (is_closed_details) {
                        if (!seen_summary && c_node.node_type == NodeType.Element && std.ascii.eqlIgnoreCase(c_node.tag_name, "summary")) {
                            seen_summary = true;
                        } else {
                            skip_child = true;
                        }
                    }
                    if (!skip_child) {
                        const is_reowned = @as(usize, child_id) < _.owned_by.len &&
                            _.owned_by[@as(usize, child_id)] != NULL_NODE &&
                            _.owned_by[@as(usize, child_id)] != dom_id;
                        if (!is_reowned) {
                            if (pending_inline_before_len > 0) {
                                if (c_node.node_type == NodeType.Text) {
                                    const trimmed_t = std.mem.trim(u8, c_node.text_content, " \t\r\n");
                                    if (trimmed_t.len > 0) {
                                        if (!isWhitespaceByte(c_node.text_content[0])) {
                                            const total_len = pending_inline_before_len + trimmed_t.len;
                                            const remain = TEXT_POOL_SIZE - _.text_pool_len;
                                            if (total_len <= remain) {
                                                const start = _.text_pool_len;
                                                @memcpy(_.text_pool[start .. start + pending_inline_before_len], before_tmp[0..pending_inline_before_len]);
                                                @memcpy(_.text_pool[start + pending_inline_before_len .. start + total_len], trimmed_t);
                                                _.text_pool_len += total_len;
                                                const combined_txt = _.text_pool[start .. start + total_len];
                                                if (c_ax_idx := _.allocNode()) {
                                                    const cid_str = std.fmt.bufPrint(_.getIdBuffer(c_ax_idx), "{d}", .{child_id}) catch "0";
                                                    _.nodes[c_ax_idx].node_id = cid_str;
                                                    _.nodes[c_ax_idx].backend_dom_node_id = child_id;
                                                    _.nodes[c_ax_idx].frame_id = frame_id;
                                                    _.nodes[c_ax_idx].parent_id = _.nodes[ax_idx].node_id;
                                                    if (node_hidden || vis_hidden) {
                                                        _.nodes[c_ax_idx].ignored = true;
                                                        _.nodes[c_ax_idx].ignored_reason = if (aria_hidden) "ariaHiddenSubtree" else "notRendered";
                                                        _.nodes[c_ax_idx].role = AxValue.fromRole("none", true);
                                                    } else {
                                                        _.nodes[c_ax_idx].ignored = false;
                                                        _.nodes[c_ax_idx].role = AxValue.fromRole("StaticText", true);
                                                        _.nodes[c_ax_idx].name = AxValue.fromComputedString(combined_txt);
                                                    }
                                                    _.nodes[ax_idx].addChildId(cid_str);
                                                }
                                                pending_inline_before_len = 0;
                                                continue;
                                            }
                                        }
                                        _.addPseudoTextNode(ax_idx, dom_id, "before", before_tmp[0..pending_inline_before_len], frame_id);
                                        pending_inline_before_len = 0;
                                    }
                                } else {
                                    _.addPseudoTextNode(ax_idx, dom_id, "before", before_tmp[0..pending_inline_before_len], frame_id);
                                    pending_inline_before_len = 0;
                                }
                            }
                            * = _.buildNode(doc, child_id, ax_idx, frame_id, node_hidden, aria_hidden, vis_hidden, in_layout_table);
                        }
                    }
                }
            }
            if (pending_inline_before_len > 0) {
                _.addPseudoTextNode(ax_idx, dom_id, "before", before_tmp[0..pending_inline_before_len], frame_id);
            }

            // ::after pseudo-element StaticText child
            if (st := node_style_opt) {
                if (st.has_after_content && st.after_content_len > 0) {
                    const after_hidden = (st.after_visibility != null && st.after_visibility.? == Visibility.Hidden) ||
                        (st.after_display != null && st.after_display.?.is_keyword && st.after_display.?.keyword == DisplayKeyword.None);
                    if (!after_hidden) {
                        _.addPseudoTextNode(ax_idx, dom_id, "after", st.after_content_buf[0..st.after_content_len], frame_id);
                    }
                }
            }

            // Append nodes owned via aria-owns
            if (owns_str := node.getAttribute("aria-owns")) {
                let it = std.mem.tokenizeAny(u8, owns_str, " \t\r\n");
                while (id_tok := it.next()) {
                    const target_id = doc.getElementById(id_tok);
                    if (target_id == NULL_NODE) continue;
                    if (@as(usize, target_id) >= _.owned_by.len) continue;
                    if (_.owned_by[@as(usize, target_id)] == dom_id) {
                        * = _.buildNode(doc, target_id, ax_idx, frame_id, node_hidden, aria_hidden, vis_hidden, in_layout_table);
                    }
                }
            }

            return ax_idx;
        }

        return null;
    }

    fn buildFromDoc(
        *_,
        doc: *const Document,
        root_title: []const u8,
        root_url: []const u8,
        frame_id: []const u8,
    ) {
        _.node_count = 0;
        _.text_pool_len = 0;
        _.root_url = root_url;
        @memset(_.owned_by[0..], NULL_NODE);

        if (doc.root_element != NULL_NODE) {
            _.collectAriaOwns(doc, doc.root_element, 0);
        }

        // Allocate node 0: RootWebArea
        const root_ax_opt = _.allocNode();
        if (root_ax_opt == null) return;
        const root_idx = root_ax_opt.?;

        _.nodes[root_idx].node_id = "root";
        _.nodes[root_idx].ignored = false;
        _.nodes[root_idx].role = AxValue.fromRole("RootWebArea", true);
        _.nodes[root_idx].chrome_role = 144;
        _.nodes[root_idx].name = AxValue.fromComputedString(root_title);
        _.nodes[root_idx].value = AxValue.fromString("string", root_url);
        _.nodes[root_idx].backend_dom_node_id = doc.root_element;
        _.nodes[root_idx].frame_id = frame_id;

        _.nodes[root_idx].addProperty(AXProperty.create("url", AxValue.fromString("string", root_url)));
        _.nodes[root_idx].addProperty(AXProperty.create("focusable", AxValue.fromBool("booleanOrUndefined", true)));

        if (doc.root_element != NULL_NODE) {
            * = _.buildNode(doc, doc.root_element, root_idx, frame_id, false, false, false, false);
        }
    }

    fn buildFromSession(*_, session: *CdpPageSession) {
        _.live_selects_len = 0;
        _.live_inputs_len = 0;
        _.input_pool_len = 0;
        _.has_live_state = false;
        _.styles = null;

        let css_buf = OwnedBytes.init(session.allocator);
        let styles_vec = ManagedVec<ComputedStyle>.init(session.allocator);
        defer {
            _.styles = null;
        }

        if (session.has_document) {
            _.fetchLiveState(session);

            if ((css_buf.reserve(65536) catch null) != null) {
                css_buf.len = 65536;
                css_buf.items = css_buf.buf[0..65536];
                let cb = css_buf.asMutSlice();
                let css_len: usize = 0;
                let snid: usize = 0;
                while (snid < session.doc.nodes.items.len) : (snid += 1) {
                    const sn = &session.doc.nodes.items[snid];
                    if (sn.node_type == NodeType.Element && std.ascii.eqlIgnoreCase(sn.tag_name, "style")) {
                        if (sn.text_content.len > 0 && css_len < cb.len) {
                            const copy_len = @min(sn.text_content.len, cb.len - css_len);
                            @memcpy(cb[css_len .. css_len + copy_len], sn.text_content[0..copy_len]);
                            css_len += copy_len;
                        }
                        let child = sn.first_child;
                        while (child != NULL_NODE && @as(usize, child) < session.doc.nodes.items.len) : (child = session.doc.nodes.items[@as(usize, child)].next_sibling) {
                            const scn = &session.doc.nodes.items[@as(usize, child)];
                            if (scn.node_type == NodeType.Text && scn.text_content.len > 0 && css_len < cb.len) {
                                const copy_len = @min(scn.text_content.len, cb.len - css_len);
                                @memcpy(cb[css_len .. css_len + copy_len], scn.text_content[0..copy_len]);
                                css_len += copy_len;
                            }
                        }
                    } else if (sn.node_type == NodeType.Element && std.ascii.eqlIgnoreCase(sn.tag_name, "link")) {
                        const rel_a = sn.getAttribute("rel") ?? "";
                        const href_a = sn.getAttribute("href") ?? "";
                        if (std.ascii.eqlIgnoreCase(rel_a, "stylesheet") && href_a.len > 0 && css_len + 2 < cb.len) {
                            let ext_buf_vec = OwnedBytes.init(session.allocator);
                            if ((ext_buf_vec.reserve(65536) catch null) != null) {
                                ext_buf_vec.len = 65536;
                                ext_buf_vec.items = ext_buf_vec.buf[0..65536];
                                const ext_buf = ext_buf_vec.asMutSlice();
                                const ext_text = fetchExternalStylesheet(session, href_a, ext_buf);
                                if (ext_text.len > 0) {
                                    const copy_len = @min(ext_text.len, cb.len - css_len);
                                    if (copy_len > 0) {
                                        @memcpy(cb[css_len .. css_len + copy_len], ext_text[0..copy_len]);
                                        css_len += copy_len;
                                    }
                                    if (css_len < cb.len) {
                                        cb[css_len] = '\n';
                                        css_len += 1;
                                    }
                                }
                            }
                        }
                    }
                }
                if (dctx := session.dom_ctx) {
                    if (ac := dctx.adopted_css) {
                        if (ac.len > 0 && css_len < cb.len) {
                            if (css_len > 0) {
                                cb[css_len] = '\n';
                                css_len += 1;
                            }
                            const copy_len = @min(ac.len, cb.len - css_len);
                            if (copy_len > 0) {
                                @memcpy(cb[css_len .. css_len + copy_len], ac[0..copy_len]);
                                css_len += copy_len;
                            }
                        }
                    }
                }
                // StyleSheet is a large struct; heap-allocate to avoid stack overflow
                let sheet_ptr = unsafe { std.heap.c_allocator.create(StyleSheet) } catch null;
                defer {
                    if (sheet_ptr != null) {
                        sheet_ptr.?.deinit();
                        unsafe { std.heap.c_allocator.destroy(sheet_ptr.?); }
                    }
                }
                if (sheet_ptr != null) {
                    sheet_ptr.?.* = StyleSheet{};
                    StyleSheet.parseInto(sheet_ptr.?, cb[0..css_len], session.viewport_width, session.dark_color_scheme);
                    const count = @max(@as(usize, 1), session.doc.nodeCount());
                    if ((styles_vec.reserve(count) catch null) != null) {
                        let si: usize = 0;
                        while (si < count) : (si += 1) {
                            styles_vec.push(ComputedStyle{}) catch break;
                        }
                        const sb = styles_vec.asMutSlice();
                        Cascade.computeStyles(&session.doc, sheet_ptr.?, sb, 16.0);
                        _.styles = sb;
                    }
                }
            }
        }
        _.buildFromDoc(&session.doc, session.title, session.url, session.frame_id);
    }
}
pub const AxTree = AXTree;
pub const AxTreeBuilder = AXTree;

fn findDocumentTitle(doc: *const Document): []const u8 {
    let i: usize = 1;
    while (i < doc.nodeCount()) : (i += 1) {
        if (n := doc.getNode(@intCast(i))) {
            if (n.node_type == NodeType.Element && std.ascii.eqlIgnoreCase(n.tag_name, "title")) {
                let curr = n.first_child;
                while (curr != NULL_NODE) {
                    if (c := doc.getNode(curr)) {
                        if (c.node_type == NodeType.Text) {
                            const trimmed = std.mem.trim(u8, c.text_content, " \t\r\n");
                            if (trimmed.len > 0) return trimmed;
                        }
                        curr = c.next_sibling;
                    } else {
                        break;
                    }
                }
            }
        }
    }
    return "";
}

pub fn buildAXTree(doc: *Document, out_buf: []u8): []const u8 {
    // AXTree is a large struct; heap-allocate to avoid stack overflow
    let tree = unsafe { std.heap.c_allocator.create(AXTree) } catch return "{\"nodes\":[]}";
    defer { unsafe { std.heap.c_allocator.destroy(tree); } }
    tree.* = AXTree{};

    let doc_title = findDocumentTitle(doc);
    if (doc_title.len == 0) doc_title = "Document";

    tree.buildFromDoc(doc, doc_title, "", "capsurf-frame-001");

    let w = JsonWriter.init(out_buf);
    w.writeRaw("{\"nodes\":[");
    let i: usize = 0;
    while (i < tree.node_count) : (i += 1) {
        if (i > 0) w.writeByte(',');
        w.writeAxNode(&tree.nodes[i]);
    }
    w.writeRaw("]}");
    if (w.overflow) {
        return "{\"nodes\":[]}";
    }
    return w.getWritten();
}

fn resolvePartialHtmlIntoBuilder(builder: *AXTree, doc: *Document, html: []const u8, tag: []const u8): u32 {
    doc.parseHtml(html) catch {};
    builder.* = AXTree{};
    builder.buildFromDoc(doc, "", "", "");
    let body_nid: NodeId = NULL_NODE;
    let idx: usize = 1;
    while (idx < doc.nodes.items.len) : (idx += 1) {
        const n = &doc.nodes.items[idx];
        if (n.node_type == NodeType.Element && std.ascii.eqlIgnoreCase(n.tag_name, "body")) {
            body_nid = @as(NodeId, @intCast(idx));
            break;
        }
    }
    let want_nid: NodeId = NULL_NODE;
    if (std.ascii.eqlIgnoreCase(tag, "html")) {
        want_nid = doc.root_element;
    } else if (std.ascii.eqlIgnoreCase(tag, "body")) {
        want_nid = body_nid;
    } else if (body_nid != NULL_NODE && @as(usize, body_nid) < doc.nodes.items.len) {
        let ch = doc.nodes.items[@as(usize, body_nid)].first_child;
        while (ch != NULL_NODE && @as(usize, ch) < doc.nodes.items.len) {
            if (doc.nodes.items[@as(usize, ch)].node_type == NodeType.Element) {
                want_nid = ch;
                break;
            }
            ch = doc.nodes.items[@as(usize, ch)].next_sibling;
        }
    }
    return @as(u32, want_nid);
}

pub struct AccessibilityHandler {
    static fn handle(
        session: *CdpPageSession,
        req: CdpRequest,
        out_buf: []u8,
        out_events: *[MAX_CDP_EVENTS]CdpEvent,
        event_count: *usize,
    ): CdpResponse {
        event_count.* = 0;

        if (std.mem.eql(u8, req.method, "Accessibility.disable")) {
            return CdpResponse.ok(req.id, "{}");
        }

        // AXTree is a large struct; heap-allocate to avoid stack overflow
        let builder = unsafe { std.heap.c_allocator.create(AXTree) } catch {
            return CdpResponse.err(req.id, -32000, "Out of memory");
        };
        defer { unsafe { std.heap.c_allocator.destroy(builder); } }
        builder.* = AXTree{};

        builder.buildFromSession(session);

        if (std.mem.eql(u8, req.method, "Accessibility.enable")) {
            if (builder.node_count > 0) {
                let ew = JsonWriter.init(&ax_event_buf);
                ew.writeRaw("{\"root\":");
                ew.writeAxNode(&builder.nodes[0]);
                ew.writeByte('}');
                if (!ew.overflow) {
                    out_events[0] = CdpEvent.create("Accessibility.loadComplete", ew.getWritten());
                    event_count.* = 1;
                }
            }
            return CdpResponse.ok(req.id, "{}");
        }

        if (std.mem.eql(u8, req.method, "Accessibility.getRootAXNode")) {
            if (builder.node_count == 0) {
                return CdpResponse.err(req.id, -32000, "No document loaded");
            }
            let w = JsonWriter.init(out_buf);
            w.writeRaw("{\"node\":");
            w.writeAxNode(&builder.nodes[0]);
            w.writeByte('}');
            if (w.overflow) {
                return CdpResponse.err(req.id, -32000, "Buffer overflow");
            }
            return CdpResponse.ok(req.id, w.getWritten());
        }

        if (std.mem.eql(u8, req.method, "Accessibility.getFullAXTree")) {
            let full_tmp_doc_ptr: (*Document)? = null;
            defer {
                if (full_tmp_doc_ptr != null) {
                    let td = full_tmp_doc_ptr.?;
                    td.deinit();
                    // Temporary iframe Document heap-allocated to avoid stack overflow
                    unsafe { std.heap.c_allocator.destroy(td); }
                }
            }
            if (req_fid := extractJsonString(req.params_raw, "frameId")) {
                if (req_fid.len > 0 && !std.mem.eql(u8, req_fid, session.frame_id)) {
                    const fid_val = session.ctx.newString(req_fid);
                    defer session.ctx.freeValue(fid_val);
                    session.ctx.setPropertyStr("__capsurf_ax_fid", fid_val);
                    const fdoc_val = session.ctx.eval(
                        "(() => {" ++
                        " const fid = globalThis.__capsurf_ax_fid || '';" ++
                        " function findFrameDoc(doc, depth) {" ++
                        "   if (!doc || depth > 6) return null;" ++
                        "   const dv = doc.defaultView;" ++
                        "   if (dv && dv.__capsurf_frame_id === fid) return doc;" ++
                        "   const frames = doc.querySelectorAll ? doc.querySelectorAll('iframe, frame') : [];" ++
                        "   for (let i = 0; i < frames.length; i++) {" ++
                        "     const f = frames[i];" ++
                        "     const cw = f._contentWindow || f.contentWindow;" ++
                        "     const cd = (cw && cw.document) || f.contentDocument;" ++
                        "     if ((cw && cw.__capsurf_frame_id === fid) || f._capsurf_frame_id === fid) return cd;" ++
                        "     if (cd) { const r = findFrameDoc(cd, depth + 1); if (r) return r; }" ++
                        "   }" ++
                        "   return null;" ++
                        " }" ++
                        " const td = findFrameDoc(document, 0);" ++
                        " if (!td || !td.documentElement) return '';" ++
                        " return td.documentElement.outerHTML || '';" ++
                        "})()"
                    );
                    defer session.ctx.freeValue(fdoc_val);
                    const fhtml = session.ctx.toCString(fdoc_val);
                    if (fhtml.len > 0) {
                        let td_opt = Document.init(std.heap.c_allocator) catch null;
                        if (*td_init := td_opt) {
                            // Temporary iframe Document heap-allocated to avoid stack overflow
                            if (td_alloc := unsafe { std.heap.c_allocator.create(Document) } catch null) {
                                td_alloc.* = td_init;
                                full_tmp_doc_ptr = td_alloc;
                                td_alloc.parseHtml(fhtml) catch {};
                                builder.* = AXTree{};
                                const doc_title = findDocumentTitle(td_alloc);
                                builder.buildFromDoc(td_alloc, doc_title, "", req_fid);
                            } else {
                                td_init.deinit();
                            }
                        }
                    }
                }
            }
            let w = JsonWriter.init(out_buf);
            w.writeRaw("{\"nodes\":[");
            let i: usize = 0;
            while (i < builder.node_count) : (i += 1) {
                if (i > 0) w.writeByte(',');
                w.writeAxNode(&builder.nodes[i]);
            }
            w.writeRaw("]}");
            if (w.overflow) {
                return CdpResponse.err(req.id, -32000, "Buffer overflow");
            }
            return CdpResponse.ok(req.id, w.getWritten());
        }

        if (std.mem.eql(u8, req.method, "Accessibility.getChildAXNodes")) {
            const id_str = extractJsonString(req.params_raw, "id") ?? "";
            let w = JsonWriter.init(out_buf);
            w.writeRaw("{\"nodes\":[");
            let parent_idx: usize? = null;
            let i: usize = 0;
            while (i < builder.node_count) : (i += 1) {
                if (std.mem.eql(u8, builder.nodes[i].node_id, id_str)) {
                    parent_idx = i;
                    break;
                }
            }
            if (parent_idx != null) {
                const parent = &builder.nodes[parent_idx.?];
                let c_idx: usize = 0;
                let written_count: usize = 0;
                while (c_idx < parent.child_count) : (c_idx += 1) {
                    const cid = parent.child_ids[c_idx];
                    let j: usize = 0;
                    while (j < builder.node_count) : (j += 1) {
                        if (std.mem.eql(u8, builder.nodes[j].node_id, cid)) {
                            if (written_count > 0) w.writeByte(',');
                            w.writeAxNode(&builder.nodes[j]);
                            written_count += 1;
                            break;
                        }
                    }
                }
            }
            w.writeRaw("]}");
            if (w.overflow) {
                return CdpResponse.err(req.id, -32000, "Buffer overflow");
            }
            return CdpResponse.ok(req.id, w.getWritten());
        }

        if (std.mem.eql(u8, req.method, "Accessibility.queryAXTree")) {
            const want_role = extractJsonString(req.params_raw, "role");
            const want_name = extractJsonString(req.params_raw, "accessibleName");
            let w = JsonWriter.init(out_buf);
            w.writeRaw("{\"nodes\":[");
            let matches: usize = 0;
            let i: usize = 0;
            while (i < builder.node_count) : (i += 1) {
                const n = &builder.nodes[i];
                if (n.ignored) continue;
                if (wr := want_role) {
                    if (r := n.role) {
                        if (!std.mem.eql(u8, r.str_val, wr)) continue;
                    } else {
                        continue;
                    }
                }
                if (wn := want_name) {
                    if (nm := n.name) {
                        if (!std.mem.eql(u8, nm.str_val, wn)) continue;
                    } else {
                        continue;
                    }
                }
                if (matches > 0) w.writeByte(',');
                w.writeAxNode(n);
                matches += 1;
            }
            w.writeRaw("]}");
            if (w.overflow) {
                return CdpResponse.err(req.id, -32000, "Buffer overflow");
            }
            return CdpResponse.ok(req.id, w.getWritten());
        }

        if (std.mem.eql(u8, req.method, "Accessibility.getPartialAXTree") ||
            std.mem.eql(u8, req.method, "Accessibility.getAXNodeAndAncestors")) {
            let target_idx: usize? = null;
            let target_dom_id: u32? = null;
            let has_explicit_ref = false;
            let tmp_doc_ptr: (*Document)? = null;
            defer {
                if (tmp_doc_ptr != null) {
                    let td = tmp_doc_ptr.?;
                    td.deinit();
                    // Temporary partial-tree Document heap-allocated to avoid stack overflow
                    unsafe { std.heap.c_allocator.destroy(td); }
                }
            }

            if (b_id := extractJsonInt(req.params_raw, "backendNodeId")) {
                has_explicit_ref = true;
                if (b_id > 0 && b_id < 1000000) {
                    target_dom_id = @as(u32, @intCast(b_id));
                } else if (b_id >= 1000000) {
                    let bid_sbuf: [32]u8 = [0; 32];
                    const bid_str = std.fmt.bufPrint(&bid_sbuf, "{d}", .{b_id}) catch "";
                    const bid_val = session.ctx.newString(bid_str);
                    defer session.ctx.freeValue(bid_val);
                    session.ctx.setPropertyStr("__capsurf_ax_bid", bid_val);
                    const js_res = session.ctx.eval(
                        "(() => {" ++
                        " const b = Number(globalThis.__capsurf_ax_bid || 0);" ++
                        " const oid = globalThis.__capsurf_sr_bmap ? globalThis.__capsurf_sr_bmap.get(b) : null;" ++
                        " const o = (oid && globalThis.__capsurf_get_object) ? globalThis.__capsurf_get_object(oid) : null;" ++
                        " if (!o || o.nodeType !== 1) return '';" ++
                        " if (o.ownerDocument === document && typeof o._nid === 'number' && o._nid > 0) return 'NID:' + String(o._nid);" ++
                        " const tag = String(o.localName || o.tagName || '').toLowerCase();" ++
                        " return 'HTML:' + tag + ':' + String(o.outerHTML || '');" ++
                        "})()"
                    );
                    defer session.ctx.freeValue(js_res);
                    const res_str = session.ctx.toCString(js_res);
                    if (std.mem.startsWith(u8, res_str, "NID:")) {
                        const parsed = std.fmt.parseInt(u32, res_str[4..], 10) catch 0;
                        if (parsed > 0) target_dom_id = parsed;
                    } else if (std.mem.startsWith(u8, res_str, "HTML:")) {
                        const after_prefix = res_str[5..];
                        if (colon := std.mem.indexOfScalar(u8, after_prefix, ':')) {
                            const tag = after_prefix[0..colon];
                            const html = after_prefix[colon + 1 ..];
                            if (html.len > 0) {
                                let td_opt = Document.init(std.heap.c_allocator) catch null;
                                if (*td_init := td_opt) {
                                    // Temporary partial-tree Document heap-allocated to avoid stack overflow
                                    if (td_alloc := unsafe { std.heap.c_allocator.create(Document) } catch null) {
                                        td_alloc.* = td_init;
                                        tmp_doc_ptr = td_alloc;
                                        const want_nid = resolvePartialHtmlIntoBuilder(builder, td_alloc, html, tag);
                                        if (want_nid != NULL_NODE) {
                                            target_dom_id = want_nid;
                                        } else if (builder.node_count > 0) {
                                            target_idx = 0;
                                        }
                                    } else {
                                        td_init.deinit();
                                    }
                                }
                            }
                        }
                    }
                }
            } else if (n_id := extractJsonInt(req.params_raw, "nodeId")) {
                has_explicit_ref = true;
                if (n_id > 0) target_dom_id = @as(u32, @intCast(n_id));
            } else if (obj_id := extractJsonString(req.params_raw, "objectId")) {
                has_explicit_ref = true;
                let num_str: []const u8 = "";
                if (std.mem.startsWith(u8, obj_id, "node:")) {
                    num_str = obj_id[5..];
                } else if (std.mem.startsWith(u8, obj_id, "ps:")) {
                    if (last_colon := std.mem.lastIndexOfScalar(u8, obj_id, ':')) {
                        num_str = obj_id[last_colon + 1 ..];
                    }
                }
                if (num_str.len > 0) {
                    const parsed = std.fmt.parseInt(u32, num_str, 10) catch 0;
                    if (parsed > 0) target_dom_id = parsed;
                } else {
                    const oid_val = session.ctx.newString(obj_id);
                    defer session.ctx.freeValue(oid_val);
                    session.ctx.setPropertyStr("__capsurf_ax_oid", oid_val);
                    const js_res = session.ctx.eval(
                        "(() => {" ++
                        " const o = globalThis.__capsurf_get_object ? globalThis.__capsurf_get_object(globalThis.__capsurf_ax_oid) : null;" ++
                        " if (!o || o.nodeType !== 1) return '';" ++
                        " if (o.ownerDocument === document && typeof o._nid === 'number' && o._nid > 0) return 'NID:' + String(o._nid);" ++
                        " const tag = String(o.localName || o.tagName || '').toLowerCase();" ++
                        " return 'HTML:' + tag + ':' + String(o.outerHTML || '');" ++
                        "})()"
                    );
                    defer session.ctx.freeValue(js_res);
                    const res_str = session.ctx.toCString(js_res);
                    if (std.mem.startsWith(u8, res_str, "NID:")) {
                        const parsed = std.fmt.parseInt(u32, res_str[4..], 10) catch 0;
                        if (parsed > 0) target_dom_id = parsed;
                    } else if (std.mem.startsWith(u8, res_str, "HTML:")) {
                        const after_prefix = res_str[5..];
                        if (colon := std.mem.indexOfScalar(u8, after_prefix, ':')) {
                            const tag = after_prefix[0..colon];
                            const html = after_prefix[colon + 1 ..];
                            if (html.len > 0) {
                                let td_opt = Document.init(std.heap.c_allocator) catch null;
                                if (*td_init := td_opt) {
                                    // Temporary partial-tree Document heap-allocated to avoid stack overflow
                                    if (td_alloc := unsafe { std.heap.c_allocator.create(Document) } catch null) {
                                        td_alloc.* = td_init;
                                        tmp_doc_ptr = td_alloc;
                                        const want_nid = resolvePartialHtmlIntoBuilder(builder, td_alloc, html, tag);
                                        if (want_nid != NULL_NODE) {
                                            target_dom_id = want_nid;
                                        } else if (builder.node_count > 0) {
                                            target_idx = 0;
                                        }
                                    } else {
                                        td_init.deinit();
                                    }
                                }
                            }
                        }
                    }
                }
            }

            if (target_idx == null) {
                if (dom_id := target_dom_id) {
                    // Match by backend_dom_node_id. Prefer element nodes (index >= 1)
                    let i: usize = 1;
                    while (i < builder.node_count) : (i += 1) {
                        if (builder.nodes[i].backend_dom_node_id == dom_id) {
                            target_idx = i;
                            break;
                        }
                    }
                    if (target_idx == null && builder.node_count > 0) {
                        if (builder.nodes[0].backend_dom_node_id == dom_id) {
                            target_idx = 0;
                        }
                    }
                } else if (id_str := extractJsonString(req.params_raw, "id")) {
                    let i: usize = 0;
                    while (i < builder.node_count) : (i += 1) {
                        if (std.mem.eql(u8, builder.nodes[i].node_id, id_str)) {
                            target_idx = i;
                            break;
                        }
                    }
                } else if (!has_explicit_ref) {
                    if (builder.node_count > 0) {
                        target_idx = 0;
                    }
                }
            }

            if (target_idx == null) {
                let w = JsonWriter.init(out_buf);
                w.writeRaw("{\"nodes\":[]}");
                if (w.overflow) {
                    return CdpResponse.err(req.id, -32000, "Buffer overflow");
                }
                return CdpResponse.ok(req.id, w.getWritten());
            }

            const t_idx = target_idx.?;
            const is_and_ancestors = std.mem.eql(u8, req.method, "Accessibility.getAXNodeAndAncestors");
            const want_subtree = !is_and_ancestors;
            const want_ancestors = if (is_and_ancestors) true else (extractJsonBool(req.params_raw, "fetchRelatives") ?? true);

            let selected: [256]bool = [false; 256];
            selected[t_idx] = true;

            if (want_subtree) {
                let stack: [256]usize = [@as(usize, 0); 256];
                let stack_len: usize = 1;
                stack[0] = t_idx;

                while (stack_len > 0) {
                    stack_len -= 1;
                    const curr_idx = stack[stack_len];
                    const curr_node = &builder.nodes[curr_idx];
                    let c: usize = 0;
                    while (c < curr_node.child_count) : (c += 1) {
                        const cid = curr_node.child_ids[c];
                        let j: usize = 0;
                        while (j < builder.node_count) : (j += 1) {
                            if (std.mem.eql(u8, builder.nodes[j].node_id, cid)) {
                                if (!selected[j]) {
                                    selected[j] = true;
                                    if (stack_len < MAX_AX_NODES) {
                                        stack[stack_len] = j;
                                        stack_len += 1;
                                    }
                                }
                                break;
                            }
                        }
                    }
                }
            }

            if (want_ancestors) {
                let cur_idx: usize? = t_idx;
                let depth: usize = 0;
                while (cur_idx != null && depth < MAX_AX_NODES) : (depth += 1) {
                    const cur_node = &builder.nodes[cur_idx.?];
                    if (cur_node.parent_id.len == 0) break;
                    let p_idx: usize? = null;
                    let j: usize = 0;
                    while (j < builder.node_count) : (j += 1) {
                        if (std.mem.eql(u8, builder.nodes[j].node_id, cur_node.parent_id)) {
                            p_idx = j;
                            break;
                        }
                    }
                    if (p_idx == null) break;
                    selected[p_idx.?] = true;
                    cur_idx = p_idx;
                }
            }

            let w = JsonWriter.init(out_buf);
            w.writeRaw("{\"nodes\":[");
            let written_count: usize = 0;
            let i: usize = 0;
            while (i < builder.node_count) : (i += 1) {
                if (selected[i]) {
                    if (written_count > 0) w.writeByte(',');
                    w.writeAxNode(&builder.nodes[i]);
                    written_count += 1;
                }
            }
            w.writeRaw("]}");
            if (w.overflow) {
                return CdpResponse.err(req.id, -32000, "Buffer overflow");
            }
            return CdpResponse.ok(req.id, w.getWritten());
        }

        return CdpResponse.ok(req.id, "{}");
    }
}
