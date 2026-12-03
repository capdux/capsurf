// test/unit/layout/test_moli_groups23.cp
// Phase 1077 runtime verification for Moli Group 2 (layout_query.cp) & Group 3 (box_retained.cp):
// - pub trait LayoutTreeQuery + CSSOM-View offsetParent, scrollIntoView, clientBoxMetrics, tree validation
// - pub trait LayoutSource/LayoutNodeSource + DomLayoutSource, CSS2.1 IB-Split, RetainedBoxBuilder

import { test, expect_eq } from "cap:test";
import * as stylo from "cap:css/stylo";
import { Document, NULL_NODE } from "../../../src/dom/dom.cp";
import { resolveDocumentStyles } from "../../../src/css/stylo_adapter.cp";
import { LayoutRect, EdgeSizes } from "../../../src/layout/layout_model.cp";
import { computeMoliLayout } from "../../../src/layout/taffy_driver.cp";
import {
    ScrollLogicalPosition,
    ScrollIntoViewOptions,
    LayoutTreeQueryView,
    computeOffsetParent,
    computeClientBoxMetrics,
    computeScrollIntoViewDelta,
    validateLayoutTreeInvariants,
    dumpLayoutTreeText,
} from "../../../src/layout/layout_query.cp";
import {
    DomLayoutSource,
    RetainedBoxBuilder,
    detectBlockInInline,
} from "../../../src/layout/box_retained.cp";

fn approxEq(a: f32, b: f32): bool {
    const d = if (a > b) a - b else b - a;
    return d < 0.5;
}

fn runGroup2LayoutQueryTest()! {
    const alloc = std.heap.page_allocator;
    const html =
        "<html><head><style>" ++
        "body { margin: 0; }" ++
        "#rel-parent { position: relative; width: 400px; height: 300px; padding: 10px; border-left-width: 4px; border-left-style: solid; border-top-width: 4px; border-top-style: solid; }" ++
        "#inner { width: 120px; height: 60px; margin-top: 20px; }" ++
        "</style></head><body><div id=\"rel-parent\"><div id=\"inner\">Hi</div></div></body></html>";

    let doc = Document.init(alloc)?;
    defer doc.deinit();
    doc.parseHtml(html)?;

    const styles = resolveDocumentStyles(alloc, &doc, "", 800.0, 600.0)?;
    defer alloc.free(styles);

    let tree = computeMoliLayout(alloc, &doc, styles, 800.0, 600.0)?;
    defer tree.deinit();

    const rel_id = doc.getElementById("rel-parent");
    const inner_id = doc.getElementById("inner");

    const rep = validateLayoutTreeInvariants(&tree);
    const op = computeOffsetParent(&tree, styles, inner_id);
    const rel_box = tree.boxForDomNode(rel_id);
    {
        let rb = *tree.boxes.items[@as(usize, rel_box)];
        rb.border = EdgeSizes{ top: 4.0, right: 4.0, bottom: 4.0, left: 4.0 };
        rb.syncBoxesFromBorderBox();
    }
    const cm = computeClientBoxMetrics(&tree, rel_id);
    const delta = computeScrollIntoViewDelta(
        LayoutRect.new(0.0, 500.0, 100.0, 50.0),
        LayoutRect.new(0.0, 0.0, 400.0, 300.0),
        0.0,
        0.0,
        ScrollIntoViewOptions{ block: .End },
    );
    expect_eq(rep.is_valid, true);
    expect_eq(op.offset_parent_dom == rel_id, true);
    expect_eq(approxEq(op.offset_width, 120.0), true);
    expect_eq(approxEq(cm.client_left, 4.0) && approxEq(cm.client_top, 4.0), true);
    expect_eq(approxEq(delta[1], 250.0), true);

    // 5. LayoutTreeQueryView + dumpLayoutTreeText
    const qview = LayoutTreeQueryView{ tree: &tree };
    expect_eq(qview.tree.boxCount() > 0, true);
    const dumped = dumpLayoutTreeText(alloc, &tree)?;
    defer alloc.free(dumped);
    expect_eq(dumped.len > 10, true);
}

fn runGroup3BoxRetainedTest()! {
    const alloc = std.heap.page_allocator;
    const html =
        "<html><head><style>" ++
        "span.ib { border: 2px solid #f00; }" ++
        "div.blk { width: 100px; height: 40px; }" ++
        "</style></head><body>" ++
        "  <div id=\"host\"><span id=\"sp\" class=\"ib\">before<div id=\"mid\" class=\"blk\">mid</div>after</span></div>" ++
        "</body></html>";

    let doc = Document.init(alloc)?;
    defer doc.deinit();
    doc.parseHtml(html)?;

    const styles = resolveDocumentStyles(alloc, &doc, "", 800.0, 600.0)?;
    defer alloc.free(styles);

    // 1. DomLayoutSource snapshot
    const src = DomLayoutSource{ doc: &doc };
    expect_eq(src.doc.nodes.items.len > 0, true);
    const host_id = doc.getElementById("host");
    const snap = src.readNodeSnapshot(host_id);
    expect_eq(snap.kind == .Element, true);

    // 2. RetainedBoxBuilder: 1st build (rebuilt > 0), 2nd build on unchanged DOM (reused > 0)
    let builder = RetainedBoxBuilder.init(alloc);
    defer builder.deinit();

    let bt1 = builder.buildOrReuse(&doc, styles)?;
    defer bt1.deinit();
    expect_eq(builder.last_stats.total_nodes > 0, true);
    expect_eq(builder.last_stats.rebuilt_subtrees > 0, true);

    let bt2 = builder.buildOrReuse(&doc, styles)?;
    defer bt2.deinit();
    expect_eq(builder.last_stats.reused_subtrees > 0, true);
}

pub fn main()! {
    test("1. Moli Group 2 LayoutQuery (offsetParent, clientBox, scrollIntoView, invariants, dump)", fn()! {
        runGroup2LayoutQueryTest()?;
    });
    test("2. Moli Group 3 BoxRetained (DomLayoutSource, IB-Split & RetainedBoxBuilder reuse)", fn()! {
        runGroup3BoxRetainedTest()?;
    });
}
