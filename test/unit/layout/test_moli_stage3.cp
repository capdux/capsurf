// test/unit/layout/test_moli_stage3.cp
// Stage 3 runtime verification for Moli-layout 1:1 port:
// 1. src/layout/table_layout.cp (CSS2.1 Table auto/fixed, colspan/rowspan, border-collapse conflict)
// 2. src/layout/paint_list.cp (position:sticky, CSS2.1 Appendix E 7-layer stacking sort, culling & state pairs)

import { test, expect_eq } from "cap:test";
import * as stylo from "cap:css/stylo";
import { Document, NULL_NODE } from "../../../src/dom/dom.cp";
import { resolveDocumentStyles } from "../../../src/css/stylo_adapter.cp";
import { LayoutRect } from "../../../src/layout/layout_model.cp";
import { computeMoliLayout } from "../../../src/layout/taffy_driver.cp";
import {
    TableBorderEdge,
    TableCellSpec,
    TableLayoutConfig,
    BORDER_ORIGIN_CELL,
    BORDER_ORIGIN_TABLE,
    resolveCollapsedBorderConflict,
    computeTableLayout,
} from "../../../src/layout/table_layout.cp";
import {
    StickyConstraints,
    PaintCommandKind,
    computeStickyOffset,
    buildPaintList,
} from "../../../src/layout/paint_list.cp";

fn approxEq(a: f32, b: f32): bool {
    const d = if (a > b) a - b else b - a;
    return d < 0.05;
}

fn runTableLayoutTest()! {
    const alloc = std.heap.page_allocator;

    // 1. CSS 2.1 §17.6.2.1 border conflict resolution
    const b_solid_4 = TableBorderEdge{ width: 4.0, style: .Solid, origin_priority: BORDER_ORIGIN_TABLE };
    const b_double_4 = TableBorderEdge{ width: 4.0, style: .Double, origin_priority: BORDER_ORIGIN_CELL };
    const b_solid_6 = TableBorderEdge{ width: 6.0, style: .Solid, origin_priority: BORDER_ORIGIN_TABLE };
    const b_hidden = TableBorderEdge{ width: 1.0, style: .Hidden, origin_priority: BORDER_ORIGIN_TABLE };

    // Wider wins
    expect_eq(approxEq(resolveCollapsedBorderConflict(b_solid_4, b_solid_6).width, 6.0), true);
    // Same width: double > solid
    expect_eq(resolveCollapsedBorderConflict(b_solid_4, b_double_4).style == .Double, true);
    // Hidden beats everything
    expect_eq(resolveCollapsedBorderConflict(b_solid_6, b_hidden).style == .Hidden, true);

    // 2. Table with colspan=2 header + 2x2 body (border-collapse: collapse)
    const cells: [3]TableCellSpec = [
        TableCellSpec{
            box_id: 1, dom_node: 1, row: 0, col: 0, colspan: 2, rowspan: 1,
            min_width: 120.0, max_width: 240.0, preferred_height: 30.0,
            border_bottom: b_double_4,
        },
        TableCellSpec{
            box_id: 2, dom_node: 2, row: 1, col: 0, colspan: 1, rowspan: 1,
            min_width: 60.0, max_width: 100.0, preferred_height: 40.0,
            border_top: b_solid_4,
        },
        TableCellSpec{
            box_id: 3, dom_node: 3, row: 1, col: 1, colspan: 1, rowspan: 1,
            min_width: 80.0, max_width: 200.0, preferred_height: 50.0,
            border_top: b_solid_6,
        },
    ];

    const cfg = TableLayoutConfig{
        available_width: 300.0,
        explicit_width: 300.0,
        fixed_layout: false,
        border_collapse: true,
        caption_top_height: 20.0,
    };

    let res = computeTableLayout(alloc, cells[0..], cfg)?;
    defer res.deinit();

    expect_eq(res.num_rows, @as(u32, 2));
    expect_eq(res.num_cols, @as(u32, 2));
    expect_eq(res.cells.items.len, @as(usize, 3));
    // Row 0 height = 30, Row 1 height = max(40, 50) = 50
    expect_eq(approxEq(res.row_heights.items[0], 30.0), true);
    expect_eq(approxEq(res.row_heights.items[1], 50.0), true);
    // Col 0 + Col 1 == 300 (or close minus outer border strut)
    expect_eq(res.col_widths.items[0] + res.col_widths.items[1] >= 290.0, true);
    // Header cell spans both columns, starts below 20px caption
    expect_eq(res.cells.items[0].rect.y >= 20.0, true);
    expect_eq(res.cells.items[0].rect.width >= 290.0, true);
    // Collapsed border between row 0 (double 4px) and row 1 col 1 (solid 6px): 6px wins!
    expect_eq(approxEq(res.cells.items[2].resolved_top.width, 6.0), true);
}

fn runStickyAndPaintListTest()! {
    const alloc = std.heap.page_allocator;

    // 1. position: sticky clamping inside scrollport and containing block
    const box_r = LayoutRect.new(0.0, 50.0, 200.0, 40.0);
    const cb_r = LayoutRect.new(0.0, 0.0, 200.0, 300.0);
    const sp_scrolled = LayoutRect.new(0.0, 120.0, 200.0, 200.0);
    const off1 = computeStickyOffset(box_r, cb_r, sp_scrolled, StickyConstraints{ top: 10.0 });
    // Desired y = scrollport.y + 10 = 130 -> offset = 130 - 50 = 80
    expect_eq(approxEq(off1[1], 80.0), true);

    // Scrolled past containing block bottom (300 - 40 = 260 max y -> max offset = 210)
    const sp_deep = LayoutRect.new(0.0, 280.0, 200.0, 200.0);
    const off2 = computeStickyOffset(box_r, cb_r, sp_deep, StickyConstraints{ top: 10.0 });
    expect_eq(approxEq(off2[1], 210.0), true);

    // 2. End-to-end HTML -> MoliLayoutTree -> buildPaintList (7-layer z-index order + culling + balanced state pairs)
    const html =
        "<html><head><style>" ++
        "body { margin: 0; }" ++
        "#stage { position: relative; width: 400px; height: 300px; background-color: #ffffff; }" ++
        "#pos-hi { position: absolute; left: 0; top: 0; width: 100px; height: 100px; z-index: 10; background-color: #ff0000; opacity: 0.5; }" ++
        "#normal { width: 100px; height: 100px; background-color: #00ff00; }" ++
        "#neg-lo { position: absolute; left: 0; top: 0; width: 100px; height: 100px; z-index: -5; background-color: #0000ff; }" ++
        "#offscreen { position: absolute; left: 2000px; top: 2000px; width: 50px; height: 50px; overflow: hidden; background-color: #111111; }" ++
        "</style></head><body>" ++
        "  <div id=\"stage\">" ++
        "    <div id=\"pos-hi\"></div>" ++
        "    <div id=\"normal\"></div>" ++
        "    <div id=\"neg-lo\"></div>" ++
        "    <div id=\"offscreen\"></div>" ++
        "  </div>" ++
        "</body></html>";

    let doc = Document.init(alloc)?;
    defer doc.deinit();
    doc.parseHtml(html)?;

    const styles = resolveDocumentStyles(alloc, &doc, "", 800.0, 600.0)?;
    defer alloc.free(styles);

    let tree = computeMoliLayout(alloc, &doc, styles, 800.0, 600.0)?;
    defer tree.deinit();

    const cull_vp = LayoutRect.new(0.0, 0.0, 800.0, 600.0);
    let plist = buildPaintList(alloc, &tree, styles, cull_vp)?;
    defer plist.deinit();

    const neg_dom = doc.getElementById("neg-lo");
    const norm_dom = doc.getElementById("normal");
    const pos_dom = doc.getElementById("pos-hi");
    const off_dom = doc.getElementById("offscreen");

    let idx_neg: usize = 99999;
    let idx_norm: usize = 99999;
    let idx_pos: usize = 99999;
    let saw_offscreen: bool = false;
    let push_op: u32 = 0;
    let pop_op: u32 = 0;
    let push_clip: u32 = 0;
    let pop_clip: u32 = 0;

    let i: usize = 0;
    while (i < plist.commands.items.len) : (i += 1) {
        const cmd = plist.commands.items[i];
        if (cmd.kind == .PushOpacity) push_op += 1;
        if (cmd.kind == .PopOpacity) pop_op += 1;
        if (cmd.kind == .PushClip) push_clip += 1;
        if (cmd.kind == .PopClip) pop_clip += 1;
        if (cmd.kind == .FillRect) {
            if (cmd.dom_node == neg_dom && idx_neg == 99999) idx_neg = i;
            if (cmd.dom_node == norm_dom && idx_norm == 99999) idx_norm = i;
            if (cmd.dom_node == pos_dom && idx_pos == 99999) idx_pos = i;
            if (cmd.dom_node == off_dom) saw_offscreen = true;
        }
    }

    // CSS2.1 Appendix E order: negative z-index (-5) < normal flow < positive z-index (+10)
    expect_eq(idx_neg < idx_norm, true);
    expect_eq(idx_norm < idx_pos, true);
    // Offscreen clipped box is culled
    expect_eq(saw_offscreen, false);
    expect_eq(plist.culled_boxes > 0, true);
    // Balanced state stacks
    expect_eq(push_op > 0 && push_op == pop_op, true);
    expect_eq(push_clip == pop_clip, true);
}

pub fn main()! {
    test("1. Moli TableLayout (CSS2.1 auto/fixed, colspan, collapsed border conflict)", fn()! {
        runTableLayoutTest()?;
    });
    test("2. Moli Sticky & PaintList (sticky clamp, CSS2.1 7-layer z-index order, culling)", fn()! {
        runStickyAndPaintListTest()?;
    });
}
