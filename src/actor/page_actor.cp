// src/actor/page_actor.cp
// CapSurf Native Beam Page Actor Kernel
// Implements Moli's "Structure first, Pixels on demand" execution model:
// - DOM & style mutations update OutputFence without triggering layout or paint.
// - AI extraction commands (semantic_tree_text / semantic_tree_json / markdown / html)
//   read the live Arena DOM directly with ZERO layout/paint overhead.
// - Geometry & coordinate hit-test commands trigger a single on-demand layout pass
//   (when LayoutPolicy == on_demand), freeze results into FrozenLayoutSnapshot, and
//   reuse the frozen snapshot until invalidated.

import { Document, NodeType, NodeId, NULL_NODE } from "../dom/dom.cp";
import { StyleSheet, Cascade, ComputedStyle } from "../css/cascade.cp";
import { Rect } from "../layout/layout.cp";
import { TaffyLayoutBridge } from "../layout/taffy_bridge.cp";
import { SemanticTree } from "../ax/semantic_tree.cp";
import { renderDocumentToPng, ScreenshotOptions } from "../render/painter.cp";
import { htmlToMarkdownDefault } from "cap:markdown/html2md";
import { OwnedBytes, ManagedVec } from "cap:col";
import {
    LayoutPolicy,
    DumpFormat,
    ResourcePolicy,
    OutputFence,
    FrozenBox,
    FrozenLayoutSnapshot,
    PageCommand,
    PageReply,
    TextReply,
    RectReply,
    PageErrorReply,
} from "./protocol.cp";

pub struct PageActor {
    allocator: std.mem.Allocator;
    doc: Document;
    url: []const u8 = "about:blank";
    viewport_width: f32 = 1280.0;
    viewport_height: f32 = 720.0;
    scroll_x: f32 = 0.0;
    scroll_y: f32 = 0.0;
    focused_node_id: NodeId = NULL_NODE;
    layout_policy: LayoutPolicy = LayoutPolicy.mock;
    resource_policy: ResourcePolicy = ResourcePolicy{};
    fence: OutputFence = OutputFence{};
    frozen_layout: FrozenLayoutSnapshot? = null;
    closed: bool = false;

    static fn init(allocator: std.mem.Allocator, vw: f32, vh: f32): PageActor! {
        let doc = Document.init(allocator)?;
        return PageActor{
            allocator: allocator,
            doc: doc,
            viewport_width: vw,
            viewport_height: vh,
        };
    }

    fn deinit(*_) {
        if (*snap := _.frozen_layout) {
            snap.deinit(_.allocator);
            _.frozen_layout = null;
        }
        _.doc.deinit();
    }

    fn invalidateLayout(*_) {
        if (*snap := _.frozen_layout) {
            snap.deinit(_.allocator);
            _.frozen_layout = null;
        }
    }

    /// Load HTML directly into the Arena DOM without running layout or paint.
    fn loadHtml(*_, html: []const u8)! {
        _.invalidateLayout();
        _.doc.deinit();
        _.doc = Document.init(_.allocator)?;
        _.doc.parseHtml(html)?;
        _.scroll_x = 0.0;
        _.scroll_y = 0.0;
        _.focused_node_id = NULL_NODE;
        _.fence.document_gen += 1;
        _.fence.style_gen += 1;
    }

    static fn collectInlineCss(out: *OwnedBytes, doc: *const Document) {
        let i: usize = 1;
        while (i < doc.nodes.items.len) : (i += 1) {
            const n = &doc.nodes.items[i];
            if (n.node_type == NodeType.Element && n.hasTag("style")) {
                let cid = n.first_child;
                while (cid != NULL_NODE && @as(usize, cid) < doc.nodes.items.len) {
                    const cn = &doc.nodes.items[@as(usize, cid)];
                    if (cn.node_type == NodeType.Text && cn.text_content.len > 0) {
                        * = out.appendSlice(cn.text_content) catch {};
                        * = out.appendByte('\n') catch {};
                    }
                    cid = cn.next_sibling;
                }
            }
        }
    }

    /// Perform a one-shot on-demand layout pass and freeze canonical boxes.
    fn ensureFrozenLayout(*_)! {
        if (_.frozen_layout != null) return;

        let css_buf = OwnedBytes.init(_.allocator);
        PageActor.collectInlineCss(&css_buf, &_.doc);
        let sheet = StyleSheet.parse(css_buf.asSlice(), _.viewport_width, false);
        const node_count = @max(@as(usize, 1), _.doc.nodeCount());
        let styles = ManagedVec<ComputedStyle>.init(_.allocator);
        styles.reserve(node_count)?;

        let si: usize = 0;
        while (si < node_count) : (si += 1) {
            styles.push(ComputedStyle{})?;
        }
        Cascade.computeStyles(&_.doc, &sheet, styles.items[0.._.doc.nodeCount()], 16.0);

        _.fence.layout_gen += 1;
        const bridge = TaffyLayoutBridge.init(_.allocator);
        const snap = bridge.computeSnapshot(&_.doc, styles.items[0.._.doc.nodeCount()], _.viewport_width, _.viewport_height, _.fence)?;
        _.frozen_layout = snap;
    }

    /// Render the live Arena DOM into real PNG frame bytes for Live Takeover / screencast.
    fn renderPng(*_, out_alloc: std.mem.Allocator, req_w: u32, req_h: u32): ([]u8)! {
        const vw_u32: u32 = if (req_w > 0) @min(req_w, @as(u32, 3840)) else @as(u32, @intFromFloat(@max(1.0, _.viewport_width)));
        const vh_u32: u32 = if (req_h > 0) @min(req_h, @as(u32, 2160)) else @as(u32, @intFromFloat(@max(1.0, _.viewport_height)));
        const vw_f = @as(f32, @floatFromInt(vw_u32));
        const vh_f = @as(f32, @floatFromInt(vh_u32));
        if (vw_f != _.viewport_width || vh_f != _.viewport_height) {
            _.viewport_width = vw_f;
            _.viewport_height = vh_f;
            _.invalidateLayout();
        }
        if (_.layout_policy == LayoutPolicy.mock) {
            _.layout_policy = LayoutPolicy.on_demand;
        }
        _.ensureFrozenLayout()?;

        let css_buf = OwnedBytes.init(out_alloc);
        PageActor.collectInlineCss(&css_buf, &_.doc);
        let sheet = StyleSheet.parse(css_buf.asSlice(), vw_f, false);
        const ncount = @max(@as(usize, 1), _.doc.nodeCount());
        let styles = ManagedVec<ComputedStyle>.init(out_alloc);
        styles.reserve(ncount)?;
        let rects = ManagedVec<Rect>.init(out_alloc);
        rects.reserve(ncount)?;
        let i: usize = 0;
        while (i < ncount) : (i += 1) {
            styles.push(ComputedStyle{})?;
            rects.push(Rect{})?;
        }
        Cascade.computeStyles(&_.doc, &sheet, styles.items[0.._.doc.nodeCount()], 16.0);
        if (snap := _.frozen_layout) {
            let bi: usize = 0;
            while (bi < snap.boxes.items.len) : (bi += 1) {
                const b = snap.boxes.items[bi];
                const idx = @as(usize, b.node_id);
                if (idx < rects.items.len) {
                    rects.items[idx] = Rect{
                        x: b.x,
                        y: b.y,
                        width: b.width,
                        height: b.height,
                    };
                }
            }
        }
        const opts = ScreenshotOptions{
            viewport_w: vw_u32,
            viewport_h: vh_u32,
            viewport_scroll_x: _.scroll_x,
            viewport_scroll_y: _.scroll_y,
        };
        return renderDocumentToPng(out_alloc, &_.doc, styles.items[0.._.doc.nodeCount()], rects.items[0.._.doc.nodeCount()], opts);
    }

    static fn isFocusableNode(doc: *const Document, nid: NodeId): bool {
        if (nid == NULL_NODE || @as(usize, nid) >= doc.nodes.items.len) return false;
        const n = &doc.nodes.items[@as(usize, nid)];
        if (n.node_type != NodeType.Element) return false;
        return n.hasTag("input") || n.hasTag("textarea") || n.hasTag("button") || n.hasTag("a") || n.hasTag("select");
    }

    fn hitTestXY(*_, x: f32, y: f32): NodeId {
        if (_.layout_policy == LayoutPolicy.mock) {
            _.layout_policy = LayoutPolicy.on_demand;
        }
        _.ensureFrozenLayout() catch return NULL_NODE;
        const doc_x = x + _.scroll_x;
        const doc_y = y + _.scroll_y;
        let hit: NodeId = NULL_NODE;
        if (snap := _.frozen_layout) {
            let i: usize = snap.boxes.items.len;
            while (i > 0) {
                i -= 1;
                const b = snap.boxes.items[i];
                if (!b.visible || b.width <= 0.0 || b.height <= 0.0) continue;
                if (doc_x >= b.x && doc_x <= b.x + b.width && doc_y >= b.y && doc_y <= b.y + b.height) {
                    hit = b.node_id;
                    if (PageActor.isFocusableNode(&_.doc, hit)) break;
                }
            }
        }
        if (hit != NULL_NODE) {
            _.focused_node_id = hit;
            if (@as(usize, hit) < _.doc.nodes.items.len) {
                const n = &_.doc.nodes.items[@as(usize, hit)];
                if (n.node_type == NodeType.Element && n.hasTag("input")) {
                    const typ = n.getAttribute("type") ?? "";
                    if (std.ascii.eqlIgnoreCase(typ, "checkbox")) {
                        if (n.getAttribute("checked") != null) {
                            _.doc.removeAttribute(hit, "checked");
                        } else {
                            _.doc.setAttribute(hit, "checked", "");
                        }
                    }
                }
            }
            _.fence.document_gen += 1;
        }
        return hit;
    }

    fn resolveEditableFocus(*_): NodeId {
        if (_.focused_node_id != NULL_NODE && @as(usize, _.focused_node_id) < _.doc.nodes.items.len) {
            const n = &_.doc.nodes.items[@as(usize, _.focused_node_id)];
            if (n.node_type == NodeType.Element && (n.hasTag("input") || n.hasTag("textarea"))) {
                return _.focused_node_id;
            }
        }
        let i: usize = 1;
        while (i < _.doc.nodes.items.len) : (i += 1) {
            const n = &_.doc.nodes.items[i];
            if (n.node_type == NodeType.Element && (n.hasTag("input") || n.hasTag("textarea"))) {
                _.focused_node_id = @as(NodeId, @intCast(i));
                return _.focused_node_id;
            }
        }
        return _.focused_node_id;
    }

    fn typeText(*_, text: []const u8): NodeId {
        const nid = _.resolveEditableFocus();
        if (nid == NULL_NODE || @as(usize, nid) >= _.doc.nodes.items.len) return NULL_NODE;
        const cur = _.doc.nodes.items[@as(usize, nid)].getAttribute("value") ?? "";
        let next_val = OwnedBytes.init(_.allocator);
        * = next_val.appendSlice(cur) catch return nid;
        * = next_val.appendSlice(text) catch return nid;
        const owned_slice = next_val.toOwnedSlice() catch return nid;
        _.doc.setAttribute(nid, "value", owned_slice);
        _.fence.document_gen += 1;
        return nid;
    }

    fn pressKey(*_, key: []const u8): NodeId {
        if (std.mem.eql(u8, key, "ArrowDown")) {
            _.scrollBy(0.0, 40.0);
            return _.focused_node_id;
        }
        if (std.mem.eql(u8, key, "ArrowUp")) {
            _.scrollBy(0.0, -40.0);
            return _.focused_node_id;
        }
        if (std.mem.eql(u8, key, "PageDown")) {
            _.scrollBy(0.0, _.viewport_height * 0.85);
            return _.focused_node_id;
        }
        if (std.mem.eql(u8, key, "PageUp")) {
            _.scrollBy(0.0, -(_.viewport_height * 0.85));
            return _.focused_node_id;
        }
        if (std.mem.eql(u8, key, "Escape")) {
            _.focused_node_id = NULL_NODE;
            return NULL_NODE;
        }
        if (std.mem.eql(u8, key, "Tab")) {
            const start = @as(usize, _.focused_node_id) + 1;
            let i: usize = start;
            while (i < _.doc.nodes.items.len) : (i += 1) {
                if (PageActor.isFocusableNode(&_.doc, @as(NodeId, @intCast(i)))) {
                    _.focused_node_id = @as(NodeId, @intCast(i));
                    return _.focused_node_id;
                }
            }
            let j: usize = 1;
            while (j < start && j < _.doc.nodes.items.len) : (j += 1) {
                if (PageActor.isFocusableNode(&_.doc, @as(NodeId, @intCast(j)))) {
                    _.focused_node_id = @as(NodeId, @intCast(j));
                    return _.focused_node_id;
                }
            }
            return _.focused_node_id;
        }
        if (std.mem.eql(u8, key, "Backspace")) {
            const nid = _.resolveEditableFocus();
            if (nid != NULL_NODE && @as(usize, nid) < _.doc.nodes.items.len) {
                const cur = _.doc.nodes.items[@as(usize, nid)].getAttribute("value") ?? "";
                if (cur.len > 0) {
                    let cut = cur.len - 1;
                    while (cut > 0 && (cur[cut] & 0xC0) == 0x80) : (cut -= 1) {}
                    let next_val = OwnedBytes.fromSlice(_.allocator, cur[0..cut]) catch return nid;
                    const owned_slice = next_val.toOwnedSlice() catch return nid;
                    _.doc.setAttribute(nid, "value", owned_slice);
                    _.fence.document_gen += 1;
                }
            }
            return nid;
        }
        _.fence.document_gen += 1;
        return _.focused_node_id;
    }

    fn scrollBy(*_, dx: f32, dy: f32) {
        _.scroll_x = @max(0.0, _.scroll_x + dx);
        _.scroll_y = @max(0.0, _.scroll_y + dy);
        _.fence.document_gen += 1;
    }

    /// Dump page representation without triggering layout for structure-first formats.
    fn dumpAllocated(*_, out_alloc: std.mem.Allocator, fmt: DumpFormat): ([]u8)! {
        if (fmt == DumpFormat.semantic_tree_text) {
            let tree = SemanticTree.buildFromDocument(out_alloc, &_.doc)?;
            defer tree.deinit();
            return tree.renderText(out_alloc);
        }
        if (fmt == DumpFormat.semantic_tree_json) {
            let tree = SemanticTree.buildFromDocument(out_alloc, &_.doc)?;
            defer tree.deinit();
            return tree.renderJson(out_alloc);
        }
        if (fmt == DumpFormat.markdown) {
            const raw = _.doc.getInnerHtml(1)?;
            return htmlToMarkdownDefault(out_alloc, raw);
        }
        if (fmt == DumpFormat.html) {
            const raw = _.doc.getInnerHtml(1)?;
            let owned = OwnedBytes.fromSlice(out_alloc, raw)?;
            return owned.toOwnedSlice();
        }
        let empty = OwnedBytes.init(out_alloc);
        return empty.toOwnedSlice();
    }

    /// Execute a typed Beam Actor PageCommand and return a zero-copy PageReply.
    fn handleCommand(*_, reply_alloc: std.mem.Allocator, cmd: PageCommand): PageReply {
        if (_.closed) {
            return PageReply{ failure: PageErrorReply{ code: -32000, message: "PageActor is closed" } };
        }
        switch (cmd) {
            .set_content => |html| {
                _.loadHtml(html) catch {
                    return PageReply{ failure: PageErrorReply{ code: -32001, message: "Failed to parse HTML content" } };
                };
                return PageReply{ ok: _.fence };
            },
            .set_layout_policy => |pol| {
                _.layout_policy = pol;
                if (pol == LayoutPolicy.mock) {
                    _.invalidateLayout();
                }
                return PageReply{ ok: _.fence };
            },
            .set_resource_policy => |rpol| {
                _.resource_policy = rpol;
                return PageReply{ ok: _.fence };
            },
            .dump => |d| {
                const text = _.dumpAllocated(reply_alloc, d.format) catch {
                    return PageReply{ failure: PageErrorReply{ code: -32002, message: "Dump extraction failed" } };
                };
                return PageReply{ text: TextReply{ fence: _.fence, content: text } };
            },
            .fill_node => |f| {
                const nid: NodeId = f.backend_node_id;
                if (nid == NULL_NODE || nid >= @as(u32, @intCast(_.doc.nodeCount()))) {
                    return PageReply{ failure: PageErrorReply{ code: -32003, message: "Invalid backendNodeId" } };
                }
                _.doc.setAttribute(nid, "value", f.value);
                _.fence.document_gen += 1;
                return PageReply{ ok: _.fence };
            },
            .click_node => |c| {
                const nid: NodeId = c.backend_node_id;
                if (nid == NULL_NODE || nid >= @as(u32, @intCast(_.doc.nodeCount()))) {
                    return PageReply{ failure: PageErrorReply{ code: -32003, message: "Invalid backendNodeId" } };
                }
                _.fence.document_gen += 1;
                return PageReply{ ok: _.fence };
            },
            .get_bounding_rect => |nid| {
                if (_.layout_policy == LayoutPolicy.mock) {
                    return PageReply{
                        rect: RectReply{
                            fence: _.fence,
                            box: FrozenBox{ node_id: nid, x: 0.0, y: 0.0, width: 0.0, height: 0.0, visible: false },
                        },
                    };
                }
                _.ensureFrozenLayout() catch {
                    return PageReply{ failure: PageErrorReply{ code: -32005, message: "On-demand layout failed" } };
                };
                if (snap := _.frozen_layout) {
                    if (b := snap.findBox(nid)) {
                        return PageReply{ rect: RectReply{ fence: _.fence, box: b } };
                    }
                }
                return PageReply{
                    rect: RectReply{
                        fence: _.fence,
                        box: FrozenBox{ node_id: nid, x: 0.0, y: 0.0, width: 0.0, height: 0.0, visible: false },
                    },
                };
            },
            .close => {
                _.invalidateLayout();
                _.closed = true;
                return PageReply{ ok: _.fence };
            },
            else => {
                return PageReply{ failure: PageErrorReply{ code: -32601, message: "Command requires full network/JS session" } };
            },
        }
    }
}
