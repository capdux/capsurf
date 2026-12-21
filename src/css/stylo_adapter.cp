// src/css/stylo_adapter.cp
// Thin adapter bridging CapSurf's Arena DOM (Document) to cap:css/stylo (ElementView & StyleResolver)
// Zero anyopaque, Pure CP

import { OwnedBytes, ManagedVec } from "cap:col";
import { Document, NodeId, NodeType, NULL_NODE } from "../dom/dom.cp";
import { MediaQueryList, MediaEnv, MediaType } from "cap:css";
import * as stylo from "cap:css/stylo";

fn sa_getDoc(ctx: usize): *const Document! {
    return unsafe { @ptrFromInt(ctx) };
}

fn sa_tagName(ctx: usize, el: stylo.ElementHandle): []const u8 {
    const doc = sa_getDoc(ctx);
    const idx: usize = @as(usize, el);
    if (el == NULL_NODE || idx >= unsafe { doc.nodes.items.len }) return "";
    return unsafe { doc.nodes.items[idx].tag_name };
}

fn sa_elementId(ctx: usize, el: stylo.ElementHandle): []const u8 {
    const doc = sa_getDoc(ctx);
    const idx: usize = @as(usize, el);
    if (el == NULL_NODE || idx >= unsafe { doc.nodes.items.len }) return "";
    return unsafe { doc.nodes.items[idx].id_attr };
}

fn sa_className(ctx: usize, el: stylo.ElementHandle): []const u8 {
    const doc = sa_getDoc(ctx);
    const idx: usize = @as(usize, el);
    if (el == NULL_NODE || idx >= unsafe { doc.nodes.items.len }) return "";
    return unsafe { doc.nodes.items[idx].class_attr };
}

fn sa_getAttr(ctx: usize, el: stylo.ElementHandle, name: []const u8): ([]const u8)? {
    const doc = sa_getDoc(ctx);
    const idx: usize = @as(usize, el);
    if (el == NULL_NODE || idx >= unsafe { doc.nodes.items.len }) return null;
    return unsafe { doc.nodes.items[idx].getAttribute(name) };
}

fn sa_parent(ctx: usize, el: stylo.ElementHandle): stylo.ElementHandle {
    const doc = sa_getDoc(ctx);
    const idx: usize = @as(usize, el);
    if (el == NULL_NODE || idx >= unsafe { doc.nodes.items.len }) return stylo.NULL_ELEMENT;
    return unsafe { doc.nodes.items[idx].parent };
}

fn sa_prevSibling(ctx: usize, el: stylo.ElementHandle): stylo.ElementHandle {
    const doc = sa_getDoc(ctx);
    const idx: usize = @as(usize, el);
    if (el == NULL_NODE || idx >= unsafe { doc.nodes.items.len }) return stylo.NULL_ELEMENT;
    return unsafe { doc.nodes.items[idx].prev_sibling };
}

fn sa_nextSibling(ctx: usize, el: stylo.ElementHandle): stylo.ElementHandle {
    const doc = sa_getDoc(ctx);
    const idx: usize = @as(usize, el);
    if (el == NULL_NODE || idx >= unsafe { doc.nodes.items.len }) return stylo.NULL_ELEMENT;
    return unsafe { doc.nodes.items[idx].next_sibling };
}

fn sa_firstChild(ctx: usize, el: stylo.ElementHandle): stylo.ElementHandle {
    const doc = sa_getDoc(ctx);
    const idx: usize = @as(usize, el);
    if (el == NULL_NODE || idx >= unsafe { doc.nodes.items.len }) return stylo.NULL_ELEMENT;
    return unsafe { doc.nodes.items[idx].first_child };
}

fn sa_isElement(ctx: usize, el: stylo.ElementHandle): bool {
    const doc = sa_getDoc(ctx);
    const idx: usize = @as(usize, el);
    if (el == NULL_NODE || idx >= unsafe { doc.nodes.items.len }) return false;
    return unsafe { doc.nodes.items[idx].node_type == NodeType.Element };
}

fn sa_isEmpty(ctx: usize, el: stylo.ElementHandle): bool {
    const doc = sa_getDoc(ctx);
    const idx: usize = @as(usize, el);
    if (el == NULL_NODE || idx >= unsafe { doc.nodes.items.len }) return true;
    let child = unsafe { doc.nodes.items[idx].first_child };
    const total = unsafe { doc.nodes.items.len };
    while (child != NULL_NODE && @as(usize, child) < total) {
        const cidx: usize = @as(usize, child);
        const nt = unsafe { doc.nodes.items[cidx].node_type };
        if (nt == NodeType.Element) return false;
        if (nt == NodeType.Text && unsafe { doc.nodes.items[cidx].text_content.len > 0 }) {
            return false;
        }
        child = unsafe { doc.nodes.items[cidx].next_sibling };
    }
    return true;
}

fn sa_isHovered(ctx: usize, el: stylo.ElementHandle): bool {
    const doc = sa_getDoc(ctx);
    return el != NULL_NODE && unsafe { doc.hovered_node == el };
}

fn sa_isFocused(ctx: usize, el: stylo.ElementHandle): bool {
    const doc = sa_getDoc(ctx);
    return el != NULL_NODE && unsafe { doc.focused_node == el };
}

fn sa_isChecked(ctx: usize, el: stylo.ElementHandle): bool {
    const doc = sa_getDoc(ctx);
    const idx: usize = @as(usize, el);
    if (el == NULL_NODE || idx >= unsafe { doc.nodes.items.len }) return false;
    return unsafe { doc.nodes.items[idx].isChecked() };
}

fn sa_isDisabled(ctx: usize, el: stylo.ElementHandle): bool {
    return sa_getAttr(ctx, el, "disabled") != null;
}

/// Create a zero-copy DOM-agnostic `stylo.ElementView` backed by a CapSurf `Document`.
pub fn makeDocumentElementView(doc: *const Document): stylo.ElementView {
    return stylo.ElementView{
        ctx: unsafe { @intFromPtr(doc) },
        tag_name: sa_tagName,
        id: sa_elementId,
        class_name: sa_className,
        get_attr: sa_getAttr,
        parent: sa_parent,
        prev_sibling: sa_prevSibling,
        next_sibling: sa_nextSibling,
        first_child: sa_firstChild,
        is_element: sa_isElement,
        is_empty: sa_isEmpty,
        is_hovered: sa_isHovered,
        is_focused: sa_isFocused,
        is_checked: sa_isChecked,
        is_disabled: sa_isDisabled,
    };
}

fn isInsideShadowRoot(doc: *const Document, nid: NodeId): bool {
    let cur = nid;
    const total = doc.nodes.items.len;
    while (cur != NULL_NODE && @as(usize, cur) < total) {
        const cn = &doc.nodes.items[@as(usize, cur)];
        if (cn.node_type == NodeType.Document && std.mem.eql(u8, cn.tag_name, "#shadow-root")) {
            return true;
        }
        cur = cn.parent;
    }
    return false;
}

const UA_DEFAULT_CSS: []const u8 =
    "html, body, div, p, section, main, article, header, footer, nav, aside, ul, ol, li, h1, h2, h3, h4, h5, h6 { display: block; }\n" ++
    "head, style, script, meta, link, title { display: none; }\n";

/// Resolve `stylo.ComputedValues` for every node in `doc` using `cap:css/stylo`.
/// Automatically extracts all `<style>` element text and per-element inline `style=""` attributes.
/// Caller owns the returned slice and must free it with `alloc.free(...)`.
pub fn resolveDocumentStyles(
    alloc: std.mem.Allocator,
    doc: *const Document,
    extra_css: []const u8,
    vw: f32,
    vh: f32,
): ([]stylo.ComputedValues)! {
    const node_count = doc.nodes.items.len;
    let out_styles_vec = ManagedVec<stylo.ComputedValues>.init(alloc);
    out_styles_vec.reserve(node_count)?;

    let i: usize = 0;
    while (i < node_count) : (i += 1) {
        out_styles_vec.push(stylo.ComputedValues.initial())?;
    }
    let out_styles = out_styles_vec.asMutSlice();

    let resolver: stylo.StyleResolver = stylo.StyleResolver.init(alloc)?;
    defer resolver.deinit();

    // 1. Minimal UA stylesheet
    resolver.addStylesheet(UA_DEFAULT_CSS, .UserAgent)?;

    // 2. Collect all <style> elements in document order
    let style_buf = OwnedBytes.init(alloc);

    let ni: usize = 1;
    while (ni < node_count) : (ni += 1) {
        const node = doc.nodes.items[ni];
        if (node.node_type == NodeType.Element && std.ascii.eqlIgnoreCase(node.tag_name, "style")) {
            if (isInsideShadowRoot(doc, @as(NodeId, @intCast(ni)))) continue;
            if (media_raw := node.getAttribute("media")) {
                const m_trim = std.mem.trim(u8, media_raw, " \t\r\n");
                if (m_trim.len > 0) {
                    const mql = MediaQueryList.parse(m_trim) catch continue;
                    const env = MediaEnv{
                        media_type: MediaType.screen,
                        width: @as(f64, vw),
                        height: @as(f64, vh),
                    };
                    if (!mql.evaluate(env)) continue;
                }
            }
            style_buf.clearRetainingCapacity();
            let child = node.first_child;
            while (child != NULL_NODE && @as(usize, child) < node_count) {
                const cn = doc.nodes.items[@as(usize, child)];
                if (cn.node_type == NodeType.Text && cn.text_content.len > 0) {
                    style_buf.appendSlice(cn.text_content)?;
                }
                child = cn.next_sibling;
            }
            if (style_buf.asSlice().len > 0) {
                resolver.addStylesheet(style_buf.asSlice(), .Author)?;
            }
        }
    }

    // 3. Optional extra Author stylesheet
    if (extra_css.len > 0) {
        resolver.addStylesheet(extra_css, .Author)?;
    }

    // 4. Resolve entire subtree from root element
    const view = makeDocumentElementView(doc);
    const ctx = stylo.StyleContext{
        root_font_size: 16.0,
        parent_font_size: 16.0,
        viewport_w: vw,
        viewport_h: vh,
        container_w: vw,
        container_h: vh,
    };

    let root: stylo.ElementHandle = @as(stylo.ElementHandle, doc.root_element);
    if (root == stylo.NULL_ELEMENT && node_count > 1) {
        root = @as(stylo.ElementHandle, 1);
    }
    if (root != stylo.NULL_ELEMENT) {
        resolver.resolveSubtree(&view, root, &ctx, out_styles)?;
    }

    return out_styles_vec.toOwnedSlice()?;
}
