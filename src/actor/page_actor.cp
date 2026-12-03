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
import { LayoutTree } from "../layout/layout.cp";
import { SemanticTree } from "../ax/semantic_tree.cp";
import { htmlToMarkdownDefault } from "html2md";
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
        _.fence.document_gen += 1;
        _.fence.style_gen += 1;
    }

    /// Perform a one-shot on-demand layout pass and freeze canonical boxes.
    fn ensureFrozenLayout(*_)! {
        if (_.frozen_layout != null) return;

        let sheet = StyleSheet.parse("", _.viewport_width, false);
        const node_count = @max(@as(usize, 1), _.doc.nodeCount());
        let styles = _.allocator.alloc(ComputedStyle, node_count)?;
        defer _.allocator.free(styles);

        let si: usize = 0;
        while (si < styles.len) : (si += 1) {
            styles[si] = ComputedStyle{};
        }
        Cascade.computeStyles(&_.doc, &sheet, styles[0.._.doc.nodeCount()], 16.0);

        let layout = LayoutTree.init(_.allocator, _.viewport_width, _.viewport_height)?;
        defer layout.deinit();
        layout.computeLayout(&_.doc, styles[0.._.doc.nodeCount()])?;

        _.fence.layout_gen += 1;
        let snap = FrozenLayoutSnapshot.init(_.fence, _.viewport_width, _.viewport_height);
        let nid: u32 = 1;
        while (nid < @as(u32, @intCast(_.doc.nodeCount()))) : (nid += 1) {
            const r = layout.getBoundingClientRect(nid);
            if (r.visible || r.width > 0.0 || r.height > 0.0) {
                snap.pushBox(_.allocator, FrozenBox{
                    node_id: nid,
                    x: r.x,
                    y: r.y,
                    width: r.width,
                    height: r.height,
                    visible: r.visible,
                    z_index: 0,
                })?;
            }
        }
        _.frozen_layout = snap;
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
            return out_alloc.dupe(u8, raw);
        }
        return out_alloc.dupe(u8, "");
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
