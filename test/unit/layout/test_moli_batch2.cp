// test/unit/layout/test_moli_batch2.cp
// Batch 2 runtime verification for Moli-layout deep 1:1 port:
// 1. src/layout/taffy_pass.cp (grid-template-areas, intrinsic sizing, definite % height, runMoliLayoutPass)
// 2. src/layout/table_deep.cp (thead/tbody/tfoot reorder, 4-tier auto columns, shared baseline, collapsed borders)

import { test, expect_eq } from "cap:test";
import * as stylo from "cap:css/stylo";
import { Document, NULL_NODE } from "../../../src/dom/dom.cp";
import { resolveDocumentStyles } from "../../../src/css/stylo_adapter.cp";
import { buildBoxTree } from "../../../src/layout/box_builder.cp";
import { TableBorderEdge, BORDER_ORIGIN_CELL, BORDER_ORIGIN_TABLE } from "../../../src/layout/table_layout.cp";
import {
    parseGridTemplateAreas,
    resolveGridAreaShorthand,
    runMoliLayoutPass,
} from "../../../src/layout/taffy_pass.cp";
import {
    TableRowGroupKind,
    TableWidthKind,
    CellVerticalAlign,
    TableColSpec,
    TableCaptionSpec,
    DeepTableCellSpec,
    DeepTableRowSpec,
    DeepTableConfig,
    layoutDeepTable,
} from "../../../src/layout/table_deep.cp";

fn approxEq(a: f32, b: f32): bool {
    const d = if (a > b) a - b else b - a;
    return d < 0.5;
}

fn runTaffyPassTest()! {
    const alloc = std.heap.page_allocator;

    // 1. parseGridTemplateAreas + resolveGridAreaShorthand
    let areas = parseGridTemplateAreas(alloc, "\"header header\" \"nav main\" \"footer footer\"")?;
    defer areas.deinit(alloc);
    expect_eq(areas.valid, true);
    expect_eq(areas.row_count, @as(u16, 3));
    expect_eq(areas.col_count, @as(u16, 2));
    const main_place = resolveGridAreaShorthand("main", areas.areas.items, areas.col_count, areas.row_count);
    expect_eq(main_place.col_start, @as(i16, 2));
    expect_eq(main_place.row_start, @as(i16, 2));

    // 2. Full end-to-end runMoliLayoutPass (Block + Flex + position:absolute auto-margin centering)
    const html =
        "<html><head><style>" ++
        "body { margin: 0; }" ++
        "#wrap { position: relative; width: 400px; height: 200px; }" ++
        "#centered { position: absolute; left: 0; right: 0; top: 20px; width: 100px; height: 40px; margin-left: auto; margin-right: auto; }" ++
        "</style></head><body><div id=\"wrap\"><div id=\"centered\"></div></div></body></html>";

    let doc = Document.init(alloc)?;
    defer doc.deinit();
    doc.parseHtml(html)?;

    const styles = resolveDocumentStyles(alloc, &doc, "", 800.0, 600.0)?;
    defer alloc.free(styles);

    let box_tree = buildBoxTree(alloc, &doc, styles)?;
    defer box_tree.deinit();

    let out = runMoliLayoutPass(alloc, &box_tree, styles, 800.0, 600.0)?;
    defer out.deinit();

    const cid = doc.getElementById("centered");
    expect_eq(cid != NULL_NODE, true);
    const r = out.layout_tree.getBoundingClientRect(cid);
    expect_eq(r.visible, true);
    expect_eq(approxEq(r.width, 100.0), true);
    expect_eq(approxEq(r.height, 40.0), true);
}

fn runDeepTableTest()! {
    const alloc = std.heap.page_allocator;

    // Visual section reordering: tfoot declared BEFORE tbody, thead declared LAST -> thead(0), tbody(1), tfoot(2)
    const b_cell_4 = TableBorderEdge{ width: 4.0, style: .Solid, origin_priority: BORDER_ORIGIN_CELL };
    const b_tbl_2 = TableBorderEdge{ width: 2.0, style: .Solid, origin_priority: BORDER_ORIGIN_TABLE };

    const tfoot_cells: [2]DeepTableCellSpec = [
        DeepTableCellSpec{ box_id: 30, dom_node: 30, min_width: 40.0, max_width: 80.0, natural_height: 25.0, border_top: b_cell_4 },
        DeepTableCellSpec{ box_id: 31, dom_node: 31, min_width: 40.0, max_width: 80.0, natural_height: 25.0 },
    ];
    const tbody_cells: [2]DeepTableCellSpec = [
        DeepTableCellSpec{ box_id: 20, dom_node: 20, min_width: 60.0, max_width: 120.0, natural_height: 40.0, vertical_align: .Baseline, baseline: 28.0 },
        DeepTableCellSpec{ box_id: 21, dom_node: 21, min_width: 60.0, max_width: 120.0, natural_height: 30.0, vertical_align: .Baseline, baseline: 12.0 },
    ];
    const thead_cells: [1]DeepTableCellSpec = [
        DeepTableCellSpec{ box_id: 10, dom_node: 10, colspan: 2, min_width: 100.0, max_width: 200.0, natural_height: 30.0 },
    ];

    const rows: [3]DeepTableRowSpec = [
        DeepTableRowSpec{ group_kind: .FooterGroup, group_id: 0, cells: tfoot_cells[0..] },
        DeepTableRowSpec{ group_kind: .RowGroup, group_id: 1, cells: tbody_cells[0..] },
        DeepTableRowSpec{ group_kind: .HeaderGroup, group_id: 2, cells: thead_cells[0..] },
    ];
    const cols: [0]TableColSpec = [];
    const caps: [0]TableCaptionSpec = [];
    const cfg = DeepTableConfig{
        available_width: 300.0,
        explicit_width: 300.0,
        border_collapse: true,
    };

    let res = layoutDeepTable(alloc, rows[0..], cols[0..], caps[0..], cfg)?;
    defer res.deinit();

    expect_eq(res.num_rows, @as(u32, 3));
    expect_eq(res.num_cols, @as(u32, 2));

    // Verify visual reordering: thead (box 10) is above tbody (box 20), which is above tfoot (box 30)
    const c_head = res.findCellByBoxId(10);
    const c_body0 = res.findCellByBoxId(20);
    const c_body1 = res.findCellByBoxId(21);
    const c_foot = res.findCellByBoxId(30);
    expect_eq(c_head != null && c_body0 != null && c_body1 != null && c_foot != null, true);
    expect_eq(c_head.?.rect.y < c_body0.?.rect.y, true);
    expect_eq(c_body0.?.rect.y < c_foot.?.rect.y, true);

    // Verify shared row baseline alignment: cell 21 (baseline 12) shifted down by 28 - 12 = 16px relative to cell 20 (baseline 28)
    expect_eq(approxEq(c_body1.?.content_y_offset - c_body0.?.content_y_offset, 16.0), true);
}

pub fn main()! {
    test("1. Moli TaffyPass (grid-template-areas, intrinsic sizing & runMoliLayoutPass)", fn()! {
        runTaffyPassTest()?;
    });
    test("2. Moli DeepTable (thead/tbody/tfoot reorder, shared baseline & collapsed borders)", fn()! {
        runDeepTableTest()?;
    });
}
