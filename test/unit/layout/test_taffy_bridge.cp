// test/unit/layout/test_taffy_bridge.cp
// Unit tests for CapSurf <-> @cap/taffy Layout Bridge (src/layout/taffy_bridge.cp)

import { Document, NodeId } from "../../../src/dom/dom.cp";
import {
    ComputedStyle,
    Display,
    FlexDirection,
    FlexWrap,
    JustifyContent,
    AlignItems,
    BoxSizing,
    CssPosition,
    LengthPercentageOrAuto,
    TableLayout,
    BorderCollapse,
} from "../../../src/css/cascade.cp";
import { Direction } from "../../../src/css/bidi.cp";
import { OutputFence } from "../../../src/actor/protocol.cp";
import { TaffyLayoutBridge } from "../../../src/layout/taffy_bridge.cp";

fn approxEq(actual: f32, expected: f32, eps: f32): bool {
    const diff = if (actual >= expected) (actual - expected) else (expected - actual);
    return diff <= eps;
}

fn testBlockStacking(allocator: std.mem.Allocator)! {
    let doc = Document.init(allocator)?;
    defer doc.deinit();

    const root = doc.createElement("div")?;
    doc.root_element = root;
    const child1 = doc.createElement("div")?;
    const child2 = doc.createElement("div")?;
    const text_node = doc.createTextNode("Hello Taffy")?;
    doc.appendChild(root, child1);
    doc.appendChild(root, child2);
    doc.appendChild(child2, text_node);

    let styles = allocator.alloc(ComputedStyle, doc.nodes.items.len)?;
    defer allocator.free(styles);
    let i: usize = 0;
    while (i < styles.len) : (i += 1) {
        styles[i] = ComputedStyle{};
    }

    // Root: 400px wide, 20px padding all around, border-box
    styles[root].display = Display.block();
    styles[root].box_sizing = BoxSizing.BorderBox;
    styles[root].width = LengthPercentageOrAuto.px(400.0);
    styles[root].padding_left = LengthPercentageOrAuto.px(20.0);
    styles[root].padding_right = LengthPercentageOrAuto.px(20.0);
    styles[root].padding_top = LengthPercentageOrAuto.px(10.0);
    styles[root].padding_bottom = LengthPercentageOrAuto.px(10.0);

    // Child 1: 100x50 with margin-top 10, margin-bottom 15, margin-left 5
    styles[child1].display = Display.block();
    styles[child1].width = LengthPercentageOrAuto.px(100.0);
    styles[child1].height = LengthPercentageOrAuto.px(50.0);
    styles[child1].margin_top = LengthPercentageOrAuto.px(10.0);
    styles[child1].margin_bottom = LengthPercentageOrAuto.px(15.0);
    styles[child1].margin_left = LengthPercentageOrAuto.px(5.0);

    // Child 2: auto height containing text leaf ("Hello Taffy" = 11 chars @ 16px)
    styles[child2].display = Display.block();
    styles[child2].width = LengthPercentageOrAuto.px(200.0);
    styles[child2].font_size_px = 16.0;

    const bridge = TaffyLayoutBridge.init(allocator);
    let snap = bridge.computeSnapshot(&doc, styles, 800.0, 600.0, OutputFence{ document_gen: 1, style_gen: 1, layout_gen: 1 })?;
    defer snap.deinit(allocator);

    const rbox = snap.findBox(root) ?? return error.MissingRootBox;
    const c1 = snap.findBox(child1) ?? return error.MissingChild1Box;
    const c2 = snap.findBox(child2) ?? return error.MissingChild2Box;
    const tbox = snap.findBox(text_node) ?? return error.MissingTextBox;

    if (!approxEq(rbox.width, 400.0, 0.5)) return error.BadRootWidth;
    if (!approxEq(c1.x, 25.0, 0.5)) return error.BadChild1X;
    if (!approxEq(c1.y, 20.0, 0.5)) return error.BadChild1Y;
    if (!approxEq(c1.width, 100.0, 0.5)) return error.BadChild1W;
    if (!approxEq(c1.height, 50.0, 0.5)) return error.BadChild1H;

    // Child 2 starts after child1 bottom (20 + 50) + child1 margin_bottom (15) = 85
    if (!approxEq(c2.x, 20.0, 0.5)) return error.BadChild2X;
    if (!approxEq(c2.y, 85.0, 0.5)) return error.BadChild2Y;
    if (!approxEq(c2.width, 200.0, 0.5)) return error.BadChild2W;
    // Text node intrinsic height should be > 0 (~19.2px for 1 line at 16px)
    if (tbox.width <= 0.0 || tbox.height <= 0.0) return error.BadTextMeasure;
    if (c2.height < 18.0) return error.BadChild2IntrinsicHeight;
}

fn testFlexboxLayouts(allocator: std.mem.Allocator)! {
    // 1. Row with flex-grow & gap
    {
        let doc = Document.init(allocator)?;
        defer doc.deinit();

        const root = doc.createElement("div")?;
        doc.root_element = root;
        const a = doc.createElement("div")?;
        const b = doc.createElement("div")?;
        doc.appendChild(root, a);
        doc.appendChild(root, b);

        let styles = allocator.alloc(ComputedStyle, doc.nodes.items.len)?;
        defer allocator.free(styles);
        let i: usize = 0;
        while (i < styles.len) : (i += 1) {
            styles[i] = ComputedStyle{};
        }

        styles[root].display = Display.flex();
        styles[root].flex_direction = FlexDirection.Row;
        styles[root].width = LengthPercentageOrAuto.px(320.0);
        styles[root].height = LengthPercentageOrAuto.px(100.0);
        styles[root].column_gap = 20.0;

        styles[a].flex_grow = 1.0;
        styles[a].height = LengthPercentageOrAuto.px(40.0);
        styles[b].flex_grow = 2.0;
        styles[b].height = LengthPercentageOrAuto.px(40.0);

        const bridge = TaffyLayoutBridge.init(allocator);
        let snap = bridge.computeSnapshot(&doc, styles, 800.0, 600.0, OutputFence{})?;
        defer snap.deinit(allocator);

        const ba = snap.findBox(a) ?? return error.MissingFlexA;
        const bb = snap.findBox(b) ?? return error.MissingFlexB;

        // Remaining space = 320 - 20 = 300 -> a = 100, b = 200, b.x = 120
        if (!approxEq(ba.x, 0.0, 0.5)) return error.BadFlexAX;
        if (!approxEq(ba.width, 100.0, 0.5)) return error.BadFlexAW;
        if (!approxEq(bb.x, 120.0, 0.5)) return error.BadFlexBX;
        if (!approxEq(bb.width, 200.0, 0.5)) return error.BadFlexBW;
    }

    // 2. Row with justify-content: space-between
    {
        let doc = Document.init(allocator)?;
        defer doc.deinit();

        const root = doc.createElement("div")?;
        doc.root_element = root;
        const a = doc.createElement("div")?;
        const b = doc.createElement("div")?;
        const c = doc.createElement("div")?;
        doc.appendChild(root, a);
        doc.appendChild(root, b);
        doc.appendChild(root, c);

        let styles = allocator.alloc(ComputedStyle, doc.nodes.items.len)?;
        defer allocator.free(styles);
        let i: usize = 0;
        while (i < styles.len) : (i += 1) {
            styles[i] = ComputedStyle{};
        }

        styles[root].display = Display.flex();
        styles[root].flex_direction = FlexDirection.Row;
        styles[root].justify_content = JustifyContent.SpaceBetween;
        styles[root].width = LengthPercentageOrAuto.px(300.0);
        styles[root].height = LengthPercentageOrAuto.px(50.0);

        styles[a].width = LengthPercentageOrAuto.px(40.0);
        styles[a].height = LengthPercentageOrAuto.px(50.0);
        styles[b].width = LengthPercentageOrAuto.px(40.0);
        styles[b].height = LengthPercentageOrAuto.px(50.0);
        styles[c].width = LengthPercentageOrAuto.px(40.0);
        styles[c].height = LengthPercentageOrAuto.px(50.0);

        const bridge = TaffyLayoutBridge.init(allocator);
        let snap = bridge.computeSnapshot(&doc, styles, 800.0, 600.0, OutputFence{})?;
        defer snap.deinit(allocator);

        const ba = snap.findBox(a) ?? return error.MissingSbA;
        const bb = snap.findBox(b) ?? return error.MissingSbB;
        const bc = snap.findBox(c) ?? return error.MissingSbC;

        // Free space = 300 - 120 = 180 -> 90px between items -> x = 0, 130, 260
        if (!approxEq(ba.x, 0.0, 0.5)) return error.BadSbAX;
        if (!approxEq(bb.x, 130.0, 0.5)) return error.BadSbBX;
        if (!approxEq(bc.x, 260.0, 0.5)) return error.BadSbCX;
    }

    // 3. Flex-wrap: wrap + column direction test
    {
        let doc = Document.init(allocator)?;
        defer doc.deinit();

        const root = doc.createElement("div")?;
        doc.root_element = root;
        const w1 = doc.createElement("div")?;
        const w2 = doc.createElement("div")?;
        const w3 = doc.createElement("div")?;
        doc.appendChild(root, w1);
        doc.appendChild(root, w2);
        doc.appendChild(root, w3);

        let styles = allocator.alloc(ComputedStyle, doc.nodes.items.len)?;
        defer allocator.free(styles);
        let i: usize = 0;
        while (i < styles.len) : (i += 1) {
            styles[i] = ComputedStyle{};
        }

        styles[root].display = Display.flex();
        styles[root].flex_direction = FlexDirection.Row;
        styles[root].flex_wrap = FlexWrap.Wrap;
        styles[root].align_items = AlignItems.FlexStart;
        styles[root].width = LengthPercentageOrAuto.px(200.0);
        styles[root].row_gap = 10.0;

        styles[w1].width = LengthPercentageOrAuto.px(100.0);
        styles[w1].height = LengthPercentageOrAuto.px(40.0);
        styles[w2].width = LengthPercentageOrAuto.px(100.0);
        styles[w2].height = LengthPercentageOrAuto.px(40.0);
        styles[w3].width = LengthPercentageOrAuto.px(100.0);
        styles[w3].height = LengthPercentageOrAuto.px(40.0);

        const bridge = TaffyLayoutBridge.init(allocator);
        let snap = bridge.computeSnapshot(&doc, styles, 800.0, 600.0, OutputFence{})?;
        defer snap.deinit(allocator);

        const b1 = snap.findBox(w1) ?? return error.MissingWrap1;
        const b2 = snap.findBox(w2) ?? return error.MissingWrap2;
        const b3 = snap.findBox(w3) ?? return error.MissingWrap3;

        if (!approxEq(b1.x, 0.0, 0.5) || !approxEq(b1.y, 0.0, 0.5)) return error.BadWrap1;
        if (!approxEq(b2.x, 100.0, 0.5) || !approxEq(b2.y, 0.0, 0.5)) return error.BadWrap2;
        // 3rd item wraps onto row 2 at x=0, y=40+10=50
        if (!approxEq(b3.x, 0.0, 0.5) || !approxEq(b3.y, 50.0, 0.5)) return error.BadWrap3;
    }

    // 4. Column flex with gap
    {
        let doc = Document.init(allocator)?;
        defer doc.deinit();

        const root = doc.createElement("div")?;
        doc.root_element = root;
        const c1 = doc.createElement("div")?;
        const c2 = doc.createElement("div")?;
        doc.appendChild(root, c1);
        doc.appendChild(root, c2);

        let styles = allocator.alloc(ComputedStyle, doc.nodes.items.len)?;
        defer allocator.free(styles);
        let i: usize = 0;
        while (i < styles.len) : (i += 1) {
            styles[i] = ComputedStyle{};
        }

        styles[root].display = Display.flex();
        styles[root].flex_direction = FlexDirection.Column;
        styles[root].width = LengthPercentageOrAuto.px(200.0);
        styles[root].height = LengthPercentageOrAuto.px(150.0);
        styles[root].row_gap = 10.0;

        styles[c1].flex_grow = 1.0;
        styles[c2].flex_grow = 1.0;

        const bridge = TaffyLayoutBridge.init(allocator);
        let snap = bridge.computeSnapshot(&doc, styles, 800.0, 600.0, OutputFence{})?;
        defer snap.deinit(allocator);

        const bc1 = snap.findBox(c1) ?? return error.MissingCol1;
        const bc2 = snap.findBox(c2) ?? return error.MissingCol2;

        // Remaining height = 150 - 10 = 140 -> 70 each, c2.y = 80
        if (!approxEq(bc1.height, 70.0, 0.5)) return error.BadCol1H;
        if (!approxEq(bc2.y, 80.0, 0.5) || !approxEq(bc2.height, 70.0, 0.5)) return error.BadCol2;
    }
}

fn testCssGridMultiColumn(allocator: std.mem.Allocator)! {
    let doc = Document.init(allocator)?;
    defer doc.deinit();

    const grid = doc.createElement("div")?;
    doc.root_element = grid;
    const g1 = doc.createElement("div")?;
    const g2 = doc.createElement("div")?;
    const g3 = doc.createElement("div")?;
    const g4 = doc.createElement("div")?;
    doc.appendChild(grid, g1);
    doc.appendChild(grid, g2);
    doc.appendChild(grid, g3);
    doc.appendChild(grid, g4);

    let styles = allocator.alloc(ComputedStyle, doc.nodes.items.len)?;
    defer allocator.free(styles);
    let i: usize = 0;
    while (i < styles.len) : (i += 1) {
        styles[i] = ComputedStyle{};
    }

    // 3-column equal grid: width 320, column_gap 10 -> 3 columns of 100px each
    styles[grid].display = Display.grid();
    styles[grid].width = LengthPercentageOrAuto.px(320.0);
    styles[grid].column_gap = 10.0;
    styles[grid].row_gap = 20.0;
    styles[grid].grid_cols = 3;
    styles[grid].grid_col_track_count = 3;
    styles[grid].grid_col_tracks[0] = LengthPercentageOrAuto.autoVal();
    styles[grid].grid_col_tracks[1] = LengthPercentageOrAuto.autoVal();
    styles[grid].grid_col_tracks[2] = LengthPercentageOrAuto.autoVal();

    styles[g1].height = LengthPercentageOrAuto.px(40.0);
    styles[g2].height = LengthPercentageOrAuto.px(40.0);
    styles[g3].height = LengthPercentageOrAuto.px(40.0);
    styles[g4].height = LengthPercentageOrAuto.px(50.0);

    const bridge = TaffyLayoutBridge.init(allocator);
    let snap = bridge.computeSnapshot(&doc, styles, 800.0, 600.0, OutputFence{})?;
    defer snap.deinit(allocator);

    const b1 = snap.findBox(g1) ?? return error.MissingGrid1;
    const b2 = snap.findBox(g2) ?? return error.MissingGrid2;
    const b3 = snap.findBox(g3) ?? return error.MissingGrid3;
    const b4 = snap.findBox(g4) ?? return error.MissingGrid4;

    if (!approxEq(b1.x, 0.0, 0.5) || !approxEq(b1.width, 100.0, 0.5)) return error.BadGrid1;
    if (!approxEq(b2.x, 110.0, 0.5) || !approxEq(b2.width, 100.0, 0.5)) return error.BadGrid2;
    if (!approxEq(b3.x, 220.0, 0.5) || !approxEq(b3.width, 100.0, 0.5)) return error.BadGrid3;
    // Row 2 starts at y = 40 + 20 = 60, x = 0
    if (!approxEq(b4.x, 0.0, 0.5) || !approxEq(b4.y, 60.0, 0.5) || !approxEq(b4.height, 50.0, 0.5)) return error.BadGrid4;
}

fn testDisplayNoneAndHitTest(allocator: std.mem.Allocator)! {
    let doc = Document.init(allocator)?;
    defer doc.deinit();

    const root = doc.createElement("div")?;
    doc.root_element = root;
    const visible_box = doc.createElement("div")?;
    const hidden_box = doc.createElement("div")?;
    const hidden_child = doc.createElement("div")?;
    const overlay_box = doc.createElement("div")?;
    doc.appendChild(root, visible_box);
    doc.appendChild(root, hidden_box);
    doc.appendChild(hidden_box, hidden_child);
    doc.appendChild(root, overlay_box);

    let styles = allocator.alloc(ComputedStyle, doc.nodes.items.len)?;
    defer allocator.free(styles);
    let i: usize = 0;
    while (i < styles.len) : (i += 1) {
        styles[i] = ComputedStyle{};
    }

    styles[root].display = Display.block();
    styles[root].width = LengthPercentageOrAuto.px(400.0);
    styles[root].height = LengthPercentageOrAuto.px(400.0);

    styles[visible_box].display = Display.block();
    styles[visible_box].width = LengthPercentageOrAuto.px(200.0);
    styles[visible_box].height = LengthPercentageOrAuto.px(100.0);
    styles[visible_box].z_index = 1;

    styles[hidden_box].display = Display.none();
    styles[hidden_box].width = LengthPercentageOrAuto.px(200.0);
    styles[hidden_box].height = LengthPercentageOrAuto.px(100.0);
    styles[hidden_box].z_index = 100;

    styles[hidden_child].display = Display.block();
    styles[hidden_child].width = LengthPercentageOrAuto.px(100.0);
    styles[hidden_child].height = LengthPercentageOrAuto.px(50.0);
    styles[hidden_child].z_index = 200;

    // Absolute overlay overlapping (50..150, 20..80) with higher z-index
    styles[overlay_box].display = Display.block();
    styles[overlay_box].position = CssPosition.Absolute;
    styles[overlay_box].left = LengthPercentageOrAuto.px(50.0);
    styles[overlay_box].top = LengthPercentageOrAuto.px(20.0);
    styles[overlay_box].width = LengthPercentageOrAuto.px(100.0);
    styles[overlay_box].height = LengthPercentageOrAuto.px(60.0);
    styles[overlay_box].z_index = 10;

    const bridge = TaffyLayoutBridge.init(allocator);
    let snap = bridge.computeSnapshot(&doc, styles, 800.0, 600.0, OutputFence{ document_gen: 2, style_gen: 2, layout_gen: 1 })?;
    defer snap.deinit(allocator);

    const hb = snap.findBox(hidden_box) ?? return error.MissingHiddenBox;
    const hcb = snap.findBox(hidden_child) ?? return error.MissingHiddenChildBox;
    if (hb.visible || hb.width != 0.0 || hb.height != 0.0) return error.HiddenBoxShouldBeInvisible;
    if (hcb.visible || hcb.width != 0.0 || hcb.height != 0.0) return error.HiddenChildShouldBeInvisible;

    // Hit inside visible_box only (x=10, y=10) -> visible_box
    const hit1 = snap.hitTest(10.0, 10.0);
    if (hit1 != visible_box) return error.BadHitTestVisibleBox;

    // Hit inside overlap region (x=75, y=40) -> overlay_box wins over visible_box, hidden_box ignored
    const hit2 = snap.hitTest(75.0, 40.0);
    if (hit2 != overlay_box) return error.BadHitTestOverlayBox;

    // Hit inside root outside child boxes (x=350, y=350) -> root
    const hit3 = snap.hitTest(350.0, 350.0);
    if (hit3 != root) return error.BadHitTestRoot;

    // Hit outside root (x=500, y=500) -> 0 (NULL_NODE)
    const hit4 = snap.hitTest(500.0, 500.0);
    if (hit4 != 0) return error.BadHitTestMiss;
}

fn testCssTableLayout(allocator: std.mem.Allocator)! {
    let doc = Document.init(allocator)?;
    defer doc.deinit();

    const table = doc.createElement("table")?;
    doc.root_element = table;
    const thead = doc.createElement("thead")?;
    const tr_head = doc.createElement("tr")?;
    const th_span = doc.createElement("th")?;
    doc.nodes.items[th_span].setAttribute("colspan", "2");

    const tbody = doc.createElement("tbody")?;
    const tr_body = doc.createElement("tr")?;
    const td1 = doc.createElement("td")?;
    const td2 = doc.createElement("td")?;

    doc.appendChild(table, thead);
    doc.appendChild(thead, tr_head);
    doc.appendChild(tr_head, th_span);

    doc.appendChild(table, tbody);
    doc.appendChild(tbody, tr_body);
    doc.appendChild(tr_body, td1);
    doc.appendChild(tr_body, td2);

    let styles = allocator.alloc(ComputedStyle, doc.nodes.items.len)?;
    defer allocator.free(styles);
    let i: usize = 0;
    while (i < styles.len) : (i += 1) {
        styles[i] = ComputedStyle{};
    }

    styles[table].display = Display.table();
    styles[table].table_layout = TableLayout.Fixed;
    styles[table].border_collapse = BorderCollapse.Separate;
    styles[table].border_spacing_h = 10.0;
    styles[table].border_spacing_v = 10.0;
    styles[table].width = LengthPercentageOrAuto.px(230.0);

    styles[thead].display = Display.tableHeaderGroup();
    styles[tr_head].display = Display.tableRow();
    styles[th_span].display = Display.tableCell();
    styles[th_span].height = LengthPercentageOrAuto.px(30.0);

    styles[tbody].display = Display.tableRowGroup();
    styles[tr_body].display = Display.tableRow();
    styles[td1].display = Display.tableCell();
    styles[td1].width = LengthPercentageOrAuto.px(100.0);
    styles[td1].height = LengthPercentageOrAuto.px(40.0);
    styles[td2].display = Display.tableCell();
    styles[td2].width = LengthPercentageOrAuto.px(100.0);
    styles[td2].height = LengthPercentageOrAuto.px(40.0);

    const bridge = TaffyLayoutBridge.init(allocator);
    let snap = bridge.computeSnapshot(&doc, styles, 800.0, 600.0, OutputFence{ document_gen: 3, style_gen: 3, layout_gen: 1 })?;
    defer snap.deinit(allocator);

    const b_th = snap.findBox(th_span) ?? return error.MissingTableHeaderCell;
    const b_td1 = snap.findBox(td1) ?? return error.MissingTableCell1;
    const b_td2 = snap.findBox(td2) ?? return error.MissingTableCell2;

    // 2 cols of 100px + border-spacing 10px => table width 230px:
    // th (colspan=2): x=10, y=10, width=210, height=30
    if (!approxEq(b_th.x, 10.0, 0.5)) return error.BadTableThX;
    if (!approxEq(b_th.y, 10.0, 0.5)) return error.BadTableThY;
    if (!approxEq(b_th.width, 210.0, 0.5)) return error.BadTableThW;
    if (!approxEq(b_th.height, 30.0, 0.5)) return error.BadTableThH;

    // td1: x=10, y=50 (10 + 30 + 10), width=100, height=40
    if (!approxEq(b_td1.x, 10.0, 0.5)) return error.BadTableTd1X;
    if (!approxEq(b_td1.y, 50.0, 0.5)) return error.BadTableTd1Y;
    if (!approxEq(b_td1.width, 100.0, 0.5)) return error.BadTableTd1W;
    if (!approxEq(b_td1.height, 40.0, 0.5)) return error.BadTableTd1H;

    // td2: x=120 (10 + 100 + 10), y=50, width=100, height=40
    if (!approxEq(b_td2.x, 120.0, 0.5)) return error.BadTableTd2X;
    if (!approxEq(b_td2.y, 50.0, 0.5)) return error.BadTableTd2Y;
    if (!approxEq(b_td2.width, 100.0, 0.5)) return error.BadTableTd2W;
    if (!approxEq(b_td2.height, 40.0, 0.5)) return error.BadTableTd2H;
}

fn testRtlFlexboxLayout(allocator: std.mem.Allocator)! {
    let doc = Document.init(allocator)?;
    defer doc.deinit();

    const root = doc.createElement("div")?;
    doc.root_element = root;
    const first = doc.createElement("div")?;
    const second = doc.createElement("div")?;
    doc.appendChild(root, first);
    doc.appendChild(root, second);

    let styles = allocator.alloc(ComputedStyle, doc.nodes.items.len)?;
    defer allocator.free(styles);
    let i: usize = 0;
    while (i < styles.len) : (i += 1) {
        styles[i] = ComputedStyle{};
    }

    styles[root].display = Display.flex();
    styles[root].direction = Direction.Rtl;
    styles[root].flex_direction = FlexDirection.Row;
    styles[root].width = LengthPercentageOrAuto.px(300.0);
    styles[root].height = LengthPercentageOrAuto.px(60.0);
    styles[root].column_gap = 20.0;

    styles[first].width = LengthPercentageOrAuto.px(80.0);
    styles[first].height = LengthPercentageOrAuto.px(40.0);
    styles[second].width = LengthPercentageOrAuto.px(100.0);
    styles[second].height = LengthPercentageOrAuto.px(40.0);

    const bridge = TaffyLayoutBridge.init(allocator);
    let snap = bridge.computeSnapshot(&doc, styles, 800.0, 600.0, OutputFence{ document_gen: 4, style_gen: 4, layout_gen: 1 })?;
    defer snap.deinit(allocator);

    const b1 = snap.findBox(first) ?? return error.MissingRtlFirst;
    const b2 = snap.findBox(second) ?? return error.MissingRtlSecond;

    // RTL row: first child is placed on the right (x = 300 - 80 = 220),
    // second child is placed to its left (x = 220 - 20 - 100 = 100).
    if (!(b1.x > b2.x)) return error.RtlFirstNotRightOfSecond;
    if (!approxEq(b1.x, 220.0, 0.5)) return error.BadRtlFirstX;
    if (!approxEq(b2.x, 100.0, 0.5)) return error.BadRtlSecondX;
}

pub fn main()! {
    const allocator = std.heap.page_allocator;
    testBlockStacking(allocator)?;
    testFlexboxLayouts(allocator)?;
    testCssGridMultiColumn(allocator)?;
    testDisplayNoneAndHitTest(allocator)?;
    testCssTableLayout(allocator)?;
    testRtlFlexboxLayout(allocator)?;
    std.debug.print("[PASS] test_taffy_bridge: block stacking, flexbox (grow/gap/space-between/wrap/column), grid multi-column, display:none & hitTest, css table & rtl flexbox all passed!\n", .{});
}
