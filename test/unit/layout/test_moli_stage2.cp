// test/unit/layout/test_moli_stage2.cp
// Stage 2 runtime verification for Moli-layout 1:1 port:
// 1. src/layout/box_builder.cp (buildBoxTree, BoxTree, BoxKind)
// 2. src/layout/inline_text.cp (normalizeWhitespace, measureInlineText, replaced sizing, form controls, list markers)
// 3. src/layout/taffy_driver.cp (computeMoliLayout -> MoliLayoutTree end-to-end)

import { test, expect_eq } from "cap:test";
import { Document, NULL_NODE } from "../../../src/dom/dom.cp";
import { resolveDocumentStyles } from "../../../src/css/stylo_adapter.cp";
import { ParleyTextStyle } from "../../../src/layout/style_bridge.cp";
import {
    MoliLayoutTree,
    NULL_BOX,
} from "../../../src/layout/layout_model.cp";
import {
    buildBoxTree,
    BoxTree,
    BoxKind,
    AnonymousReason,
    NULL_BOX_ID,
} from "../../../src/layout/box_builder.cp";
import {
    normalizeWhitespace,
    measureInlineText,
    resolveReplacedIntrinsicSize,
    computeReplacedConcreteSize,
    measureFormControl,
    formatAndMeasureListMarker,
} from "../../../src/layout/inline_text.cp";
import { computeMoliLayout } from "../../../src/layout/taffy_driver.cp";

fn approxEq(a: f32, b: f32): bool {
    const d = if (a > b) a - b else b - a;
    return d < 0.05;
}

// ============================================================================
// 1. BoxBuilder: display:none, display:contents, AnonymousBlock, TableRow, ListMarker
// ============================================================================

fn runBoxBuilderTest()! {
    const html =
        "<html><head><style>" ++
        "#hidden { display: none; }" ++
        "#flat { display: contents; }" ++
        "#tbl { display: table; }" ++
        "#cell1 { display: table-cell; }" ++
        "li { display: list-item; }" ++
        "</style></head><body>" ++
        "<div id=\"hidden\"><span id=\"hidden-child\">Gone</span></div>" ++
        "<div id=\"flat-host\"><div id=\"flat\"><div id=\"flat-child\">Visible</div></div></div>" ++
        "<div id=\"mixed\">Hello <span id=\"inline-s\">inline</span><div id=\"blk\">block</div></div>" ++
        "<div id=\"tbl\"><div id=\"cell1\">Cell</div></div>" ++
        "<ol id=\"olist\"><li id=\"item1\">First</li><li id=\"item2\">Second</li></ol>" ++
        "</body></html>";

    const alloc = std.heap.page_allocator;
    let doc = Document.init(alloc)?;
    defer doc.deinit();
    doc.parseHtml(html)?;

    const styles = resolveDocumentStyles(alloc, &doc, "", 800.0, 600.0)?;
    defer alloc.free(styles);

    let box_tree: BoxTree = buildBoxTree(alloc, &doc, styles)?;
    defer box_tree.deinit();

    expect_eq(box_tree.root != NULL_BOX_ID, true);

    // 1. display: none pruning (both element and its descendant produce no box)
    const hidden_dom = doc.getElementById("hidden");
    const hidden_child_dom = doc.getElementById("hidden-child");
    expect_eq(hidden_dom != NULL_NODE, true);
    expect_eq(box_tree.boxForDom(hidden_dom) == NULL_BOX_ID, true);
    expect_eq(box_tree.boxForDom(hidden_child_dom) == NULL_BOX_ID, true);

    // 2. display: contents flattening (element itself has no box, child hoisted to parent)
    const flat_host_dom = doc.getElementById("flat-host");
    const flat_dom = doc.getElementById("flat");
    const flat_child_dom = doc.getElementById("flat-child");
    const flat_host_box = box_tree.boxForDom(flat_host_dom);
    const flat_child_box = box_tree.boxForDom(flat_child_dom);
    expect_eq(box_tree.boxForDom(flat_dom) == NULL_BOX_ID, true);
    expect_eq(flat_host_box != NULL_BOX_ID, true);
    expect_eq(flat_child_box != NULL_BOX_ID, true);
    if (fc := box_tree.getBox(flat_child_box)) {
        expect_eq(fc.parent == flat_host_box, true);
    } else {
        expect_eq(false, true);
    }

    // 3. Mixed block + inline children -> AnonymousBlock wrapping inline run
    const mixed_dom = doc.getElementById("mixed");
    const mixed_box = box_tree.boxForDom(mixed_dom);
    const blk_dom = doc.getElementById("blk");
    const blk_box = box_tree.boxForDom(blk_dom);
    expect_eq(mixed_box != NULL_BOX_ID, true);
    expect_eq(blk_box != NULL_BOX_ID, true);

    let found_anon_block = false;
    let found_real_block = false;
    if (mb := box_tree.getBox(mixed_box)) {
        let cur = mb.first_child;
        while (cur != NULL_BOX_ID) {
            if (child := box_tree.getBox(cur)) {
                if (child.kind == BoxKind.AnonymousBlock && child.is_anonymous && child.anonymous_reason == AnonymousReason.MixedFlowInlineRun) {
                    found_anon_block = true;
                }
                if (cur == blk_box && child.kind == BoxKind.Block) {
                    found_real_block = true;
                }
                cur = child.next_sibling;
            } else {
                break;
            }
        }
    }
    expect_eq(found_anon_block, true);
    expect_eq(found_real_block, true);

    // 4. display: table-cell directly inside display: table -> anonymous TableRow wrapper
    const tbl_dom = doc.getElementById("tbl");
    const cell1_dom = doc.getElementById("cell1");
    const tbl_box = box_tree.boxForDom(tbl_dom);
    const cell1_box = box_tree.boxForDom(cell1_dom);
    expect_eq(tbl_box != NULL_BOX_ID, true);
    expect_eq(cell1_box != NULL_BOX_ID, true);
    if (cb := box_tree.getBox(cell1_box)) {
        expect_eq(cb.kind == BoxKind.TableCell, true);
        expect_eq(cb.parent != NULL_BOX_ID, true);
        expect_eq(cb.parent != tbl_box, true);
        if (row_box := box_tree.getBox(cb.parent)) {
            expect_eq(row_box.kind == BoxKind.TableRow, true);
            expect_eq(row_box.is_anonymous, true);
            expect_eq(row_box.anonymous_reason == AnonymousReason.MissingTableRow, true);
        } else {
            expect_eq(false, true);
        }
    } else {
        expect_eq(false, true);
    }

    // 5. <ol><li> list marker box generation with sequential indices
    const item1_dom = doc.getElementById("item1");
    const item2_dom = doc.getElementById("item2");
    const item1_box = box_tree.boxForDom(item1_dom);
    const item2_box = box_tree.boxForDom(item2_dom);
    expect_eq(item1_box != NULL_BOX_ID, true);
    expect_eq(item2_box != NULL_BOX_ID, true);

    if (li1 := box_tree.getBox(item1_box)) {
        expect_eq(li1.first_child != NULL_BOX_ID, true);
        if (m1 := box_tree.getBox(li1.first_child)) {
            expect_eq(m1.kind == BoxKind.ListMarker, true);
            expect_eq(m1.is_anonymous, true);
            expect_eq(m1.anonymous_reason == AnonymousReason.GeneratedMarker, true);
            expect_eq(m1.list_index == 1, true);
        } else {
            expect_eq(false, true);
        }
    }
    if (li2 := box_tree.getBox(item2_box)) {
        expect_eq(li2.first_child != NULL_BOX_ID, true);
        if (m2 := box_tree.getBox(li2.first_child)) {
            expect_eq(m2.kind == BoxKind.ListMarker, true);
            expect_eq(m2.list_index == 2, true);
        } else {
            expect_eq(false, true);
        }
    }
}

// ============================================================================
// 2. InlineText, Replaced Sizing, Form Controls & List Marker Formatting
// ============================================================================

fn runInlineTextAndReplacedTest()! {
    const alloc = std.heap.page_allocator;

    // 1. normalizeWhitespace: Normal + Uppercase vs Pre + Uppercase
    const norm1 = normalizeWhitespace(alloc, "hello   \t\n  world", .Normal, .Uppercase)?;
    defer alloc.free(norm1);
    expect_eq(std.mem.eql(u8, norm1, "HELLO WORLD"), true);

    const norm2 = normalizeWhitespace(alloc, "  a  \n  b", .Pre, .Uppercase)?;
    defer alloc.free(norm2);
    expect_eq(std.mem.eql(u8, norm2, "  A  \n  B"), true);

    // 2. measureInlineText: soft wrapping, line_clamp truncation, baselines
    let text_style = ParleyTextStyle.default();
    text_style.font_size = 16.0;
    text_style.line_height_px = 20.0;

    const sample = "alpha beta gamma delta epsilon zeta eta theta iota kappa";
    const wrapped = measureInlineText(sample, &text_style, 80.0, 0);
    expect_eq(wrapped.line_count > 2, true);
    expect_eq(wrapped.width > 0.0 && wrapped.width <= 80.05, true);
    expect_eq(wrapped.height >= 60.0, true);
    expect_eq(wrapped.first_baseline > 0.0, true);
    expect_eq(wrapped.last_baseline > wrapped.first_baseline, true);
    expect_eq(wrapped.clamped, false);

    const clamped = measureInlineText(sample, &text_style, 80.0, 2);
    expect_eq(clamped.clamped, true);
    expect_eq(clamped.line_count == 2, true);
    expect_eq(clamped.height < wrapped.height, true);

    // 3. resolveReplacedIntrinsicSize + computeReplacedConcreteSize (16:9 img)
    const img_info = resolveReplacedIntrinsicSize("img", 320.0, 180.0, null, null);
    expect_eq(img_info.width != null && approxEq(img_info.width.?, 320.0), true);
    expect_eq(img_info.height != null && approxEq(img_info.height.?, 180.0), true);
    expect_eq(img_info.aspect_ratio != null && approxEq(img_info.aspect_ratio.?, 16.0 / 9.0), true);

    const inf_f32 = std.math.inf(f32);
    const sized_by_w = computeReplacedConcreteSize(img_info, 160.0, null, null, 0.0, inf_f32, 0.0, inf_f32);
    expect_eq(approxEq(sized_by_w[0], 160.0), true);
    expect_eq(approxEq(sized_by_w[1], 90.0), true);

    const sized_by_h = computeReplacedConcreteSize(img_info, null, 45.0, null, 0.0, inf_f32, 0.0, inf_f32);
    expect_eq(approxEq(sized_by_h[0], 80.0), true);
    expect_eq(approxEq(sized_by_h[1], 45.0), true);

    // 4. measureFormControl: input, button, textarea
    const text_input_sz = measureFormControl("input", "text", "", "", 16.0, 20, 0);
    expect_eq(approxEq(text_input_sz[0], 192.0), true);
    expect_eq(approxEq(text_input_sz[1], 19.2), true);

    const checkbox_sz = measureFormControl("input", "checkbox", "", "", 16.0, 0, 0);
    expect_eq(approxEq(checkbox_sz[0], 13.0), true);
    expect_eq(approxEq(checkbox_sz[1], 13.0), true);

    const button_sz = measureFormControl("button", "", "Submit Form", "", 16.0, 0, 0);
    expect_eq(approxEq(button_sz[0], 105.6), true);
    expect_eq(approxEq(button_sz[1], 19.2), true);

    const textarea_sz = measureFormControl("textarea", "", "", "", 16.0, 20, 4);
    expect_eq(approxEq(textarea_sz[0], 207.0), true);
    expect_eq(approxEq(textarea_sz[1], 76.8), true);

    // 5. formatAndMeasureListMarker: LowerRoman 14 -> "xiv."
    let marker_buf: [32]u8 = undefined;
    const marker_res = formatAndMeasureListMarker(.LowerRoman, 14, &text_style, &marker_buf);
    expect_eq(std.mem.eql(u8, marker_buf[0..4], "xiv."), true);
    expect_eq(marker_res.line_count == 1, true);
    expect_eq(marker_res.width > 0.0, true);
    expect_eq(marker_res.height > 0.0, true);
}

// ============================================================================
// 3. End-to-End Block Stacking, Flexbox (grow/gap/space-between), display:none & img
// ============================================================================

fn runEndToEndFlexBlockLayoutTest()! {
    const html =
        "<html><head><style>" ++
        "html, body { margin: 0; padding: 0; }" ++
        "#b1 { width: 400px; height: 40px; }" ++
        "#b2 { width: 400px; height: 60px; }" ++
        "#flex-grow-row { display: flex; width: 420px; height: 50px; gap: 20px; }" ++
        "#fg1 { flex-grow: 1; height: 50px; }" ++
        "#fg2 { flex-grow: 3; height: 50px; }" ++
        "#flex-sb { display: flex; width: 400px; height: 40px; justify-content: space-between; }" ++
        "#sb1 { width: 80px; height: 40px; }" ++
        "#sb2 { width: 80px; height: 40px; }" ++
        "#gone { display: none; width: 100px; height: 100px; }" ++
        "</style></head><body>" ++
        "<div id=\"b1\"></div>" ++
        "<div id=\"b2\"></div>" ++
        "<div id=\"flex-grow-row\"><div id=\"fg1\"></div><div id=\"fg2\"></div></div>" ++
        "<div id=\"flex-sb\"><div id=\"sb1\"></div><div id=\"sb2\"></div></div>" ++
        "<div id=\"gone\"></div>" ++
        "<img id=\"pic\" width=\"120\" height=\"60\">" ++
        "</body></html>";

    const alloc = std.heap.page_allocator;
    let doc = Document.init(alloc)?;
    defer doc.deinit();
    doc.parseHtml(html)?;

    const styles = resolveDocumentStyles(alloc, &doc, "", 800.0, 600.0)?;
    defer alloc.free(styles);

    let layout_tree: MoliLayoutTree = computeMoliLayout(alloc, &doc, styles, 800.0, 600.0)?;
    defer layout_tree.deinit();

    // 1. Block vertical stacking
    const r_b1 = layout_tree.getBoundingClientRect(doc.getElementById("b1"));
    const r_b2 = layout_tree.getBoundingClientRect(doc.getElementById("b2"));
    expect_eq(r_b1.visible, true);
    expect_eq(approxEq(r_b1.x, 0.0) && approxEq(r_b1.y, 0.0), true);
    expect_eq(approxEq(r_b1.width, 400.0) && approxEq(r_b1.height, 40.0), true);
    expect_eq(r_b2.visible, true);
    expect_eq(approxEq(r_b2.x, 0.0) && approxEq(r_b2.y, 40.0), true);
    expect_eq(approxEq(r_b2.width, 400.0) && approxEq(r_b2.height, 60.0), true);

    // 2. Flexbox flex-grow + gap (420 - 20 gap = 400 -> 1:3 => 100 and 300)
    const r_fg1 = layout_tree.getBoundingClientRect(doc.getElementById("fg1"));
    const r_fg2 = layout_tree.getBoundingClientRect(doc.getElementById("fg2"));
    expect_eq(r_fg1.visible && r_fg2.visible, true);
    expect_eq(approxEq(r_fg1.x, 0.0) && approxEq(r_fg1.y, 100.0), true);
    expect_eq(approxEq(r_fg1.width, 100.0) && approxEq(r_fg1.height, 50.0), true);
    expect_eq(approxEq(r_fg2.x, 120.0) && approxEq(r_fg2.y, 100.0), true);
    expect_eq(approxEq(r_fg2.width, 300.0) && approxEq(r_fg2.height, 50.0), true);

    // 3. Flexbox justify-content: space-between (400px container, two 80px items -> x=0 and x=320)
    const r_sb1 = layout_tree.getBoundingClientRect(doc.getElementById("sb1"));
    const r_sb2 = layout_tree.getBoundingClientRect(doc.getElementById("sb2"));
    expect_eq(r_sb1.visible && r_sb2.visible, true);
    expect_eq(approxEq(r_sb1.x, 0.0) && approxEq(r_sb1.y, 150.0), true);
    expect_eq(approxEq(r_sb2.x, 320.0) && approxEq(r_sb2.y, 150.0), true);

    // 4. display: none is not laid out / invisible
    const gone_dom = doc.getElementById("gone");
    const r_gone = layout_tree.getBoundingClientRect(gone_dom);
    expect_eq(r_gone.visible, false);
    expect_eq(layout_tree.boxForDomNode(gone_dom) == NULL_BOX, true);

    // 5. Replaced <img width="120" height="60">
    const r_pic = layout_tree.getBoundingClientRect(doc.getElementById("pic"));
    expect_eq(r_pic.visible, true);
    expect_eq(approxEq(r_pic.width, 120.0) && approxEq(r_pic.height, 60.0), true);
}

// ============================================================================
// 4. End-to-End position:absolute + z-index HitTest, pointer-events:none & overflow:hidden Scroll
// ============================================================================

fn runEndToEndPositionHitTestScrollTest()! {
    const html =
        "<html><head><style>" ++
        "html, body { margin: 0; padding: 0; }" ++
        "#stage { position: relative; width: 300px; height: 200px; overflow: hidden; }" ++
        "#layer-low { position: absolute; left: 20px; top: 20px; width: 120px; height: 120px; z-index: 2; }" ++
        "#layer-high { position: absolute; left: 40px; top: 40px; width: 120px; height: 120px; z-index: 10; }" ++
        "#layer-ghost { position: absolute; left: 50px; top: 50px; width: 120px; height: 120px; z-index: 50; pointer-events: none; }" ++
        "#wide-child { position: absolute; left: 250px; top: 10px; width: 200px; height: 40px; }" ++
        "</style></head><body>" ++
        "<div id=\"stage\">" ++
        "  <div id=\"layer-low\"></div>" ++
        "  <div id=\"layer-high\"></div>" ++
        "  <div id=\"layer-ghost\"></div>" ++
        "  <div id=\"wide-child\"></div>" ++
        "</div>" ++
        "</body></html>";

    const alloc = std.heap.page_allocator;
    let doc = Document.init(alloc)?;
    defer doc.deinit();
    doc.parseHtml(html)?;

    const styles = resolveDocumentStyles(alloc, &doc, "", 500.0, 400.0)?;
    defer alloc.free(styles);

    let layout_tree: MoliLayoutTree = computeMoliLayout(alloc, &doc, styles, 500.0, 400.0)?;
    defer layout_tree.deinit();

    const stage_dom = doc.getElementById("stage");
    const low_dom = doc.getElementById("layer-low");
    const high_dom = doc.getElementById("layer-high");
    const wide_dom = doc.getElementById("wide-child");

    // 1. Overlap at (60, 60): skips #layer-ghost (pointer-events: none, z=50), #layer-high (z=10) beats #layer-low (z=2)
    const hit_overlap = layout_tree.hitTest(60.0, 60.0);
    expect_eq(hit_overlap != null && hit_overlap.?.dom_node == high_dom, true);

    // 2. Non-overlapping corner of #layer-low at (25, 25) hits #layer-low
    const hit_low = layout_tree.hitTest(25.0, 25.0);
    expect_eq(hit_low != null && hit_low.?.dom_node == low_dom, true);

    // 3. Point (350, 25) lies inside #wide-child (left=250, width=200), but clipped by #stage overflow:hidden (width=300)
    const hit_clipped = layout_tree.hitTest(350.0, 25.0);
    let hit_wide = false;
    if (h := hit_clipped) {
        hit_wide = h.dom_node == wide_dom;
    }
    expect_eq(hit_wide, false);

    // 4. computeScrollMetrics on #stage reports scroll_width = 450 (250 + 200) and client_width = 300
    const stage_box = layout_tree.boxForDomNode(stage_dom);
    expect_eq(stage_box != NULL_BOX, true);
    const sm = layout_tree.computeScrollMetrics(stage_box);
    expect_eq(approxEq(sm.client_width, 300.0), true);
    expect_eq(approxEq(sm.scroll_width, 450.0), true);
    expect_eq(approxEq(sm.maxScrollX(), 150.0), true);
}

pub fn main()! {
    test("1. Moli BoxBuilder (display:none/contents, AnonymousBlock, TableRow, ListMarker)", fn()! {
        runBoxBuilderTest()?;
    });
    test("2. Moli InlineText & Replaced (Whitespace, LineClamp, 16:9 Img, FormControl, ListMarker)", fn()! {
        runInlineTextAndReplacedTest()?;
    });
    test("3. Moli E2E Block & Flexbox (Stacking, flex-grow/gap, space-between, display:none, img)", fn()! {
        runEndToEndFlexBlockLayoutTest()?;
    });
    test("4. Moli E2E Position, HitTest & Scroll (z-index, pointer-events:none, overflow:hidden)", fn()! {
        runEndToEndPositionHitTestScrollTest()?;
    });
}
