// test/unit/layout/test_moli_batch1.cp
// Batch 1 runtime verification for Moli-layout deep 1:1 port:
// 1. src/layout/inline_ifc.cp (IFC LineBox, vertical-align, float avoidance, span chrome, LRU cache)
// 2. src/layout/projection.cp (CSS2.1 absolute/relative solver, scrollbar reservation, overflow & projection)

import { test, expect_eq } from "cap:test";
import * as stylo from "cap:css/stylo";
import * as taffy from "taffy";
import { ParleyTextStyle } from "../../../src/layout/style_bridge.cp";
import { LayoutRect, EdgeSizes, MoliLayoutTree } from "../../../src/layout/layout_model.cp";
import {
    InlineItem,
    InlineItemKind,
    InlineBoxSpan,
    VerticalAlignKind,
    VerticalAlignSpec,
    resolveStrutMetrics,
    computeIfcIntrinsicWidths,
    layoutInlineFormattingContext,
    InlineMeasurementCache,
} from "../../../src/layout/inline_ifc.cp";
import {
    PositionedConstraintInput,
    solveAbsolutePositionedBox,
    computeRelativeOffset,
    computeScrollbarReservation,
    CLASSIC_SCROLLBAR_THICKNESS,
    projectLayoutTree,
} from "../../../src/layout/projection.cp";

fn approxEq(a: f32, b: f32): bool {
    const d = if (a > b) a - b else b - a;
    return d < 0.5;
}

fn runInlineIfcTest()! {
    const alloc = std.heap.page_allocator;
    const pstyle = ParleyTextStyle{};
    const strut = resolveStrutMetrics(&pstyle);
    expect_eq(strut.line_height > 15.0, true);
    expect_eq(strut.ascent > 0.0 && strut.descent > 0.0, true);

    // Build an IFC with a <span> (padding/border) + text + atomic inline-block (vertical-align: top)
    const spans: [1]InlineBoxSpan = [
        InlineBoxSpan{
            dom_node: 10,
            style: pstyle,
            padding: EdgeSizes{ top: 2.0, right: 6.0, bottom: 2.0, left: 4.0 },
            border: EdgeSizes{ top: 1.0, right: 1.0, bottom: 1.0, left: 1.0 },
            margin: EdgeSizes{ top: 0.0, right: 2.0, bottom: 0.0, left: 2.0 },
        },
    ];
    const sample_txt = "Hello world from Moli IFC line box engine";
    const items: [4]InlineItem = [
        InlineItem{ kind: .OpenInlineBox, dom_node: 10, span_idx: 0 },
        InlineItem{ kind: .TextRun, dom_node: 11, span_idx: 0, text: sample_txt, text_start: 0, text_len: sample_txt.len },
        InlineItem{ kind: .CloseInlineBox, dom_node: 10, span_idx: 0 },
        InlineItem{
            kind: .AtomicInline,
            dom_node: 12,
            atomic_width: 40.0,
            atomic_height: 36.0,
            atomic_baseline: 30.0,
            vertical_align: VerticalAlignSpec{ kind: .Top },
        },
    ];

    const iw = computeIfcIntrinsicWidths(alloc, items[0..], spans[0..], &pstyle)?;
    expect_eq(iw.max_content > iw.min_content, true);
    expect_eq(iw.min_content >= 40.0, true);

    // Wrap into 120px available width
    let res = layoutInlineFormattingContext(alloc, items[0..], spans[0..], &pstyle, 120.0, null, 0)?;
    defer res.deinit();
    expect_eq(res.lines.items.len >= 2, true);
    expect_eq(res.total_height >= 36.0, true);
    expect_eq(res.fragments.items.len >= 2, true);

    // Line-clamp to 2 lines
    let clamped = layoutInlineFormattingContext(alloc, items[0..], spans[0..], &pstyle, 120.0, null, 2)?;
    defer clamped.deinit();
    expect_eq(clamped.lines.items.len <= 2, true);

    // Float avoidance: place a 60x40 left float in 200px container
    let fc = taffy.FloatContext.initWithAllocator(alloc);
    defer fc.deinit();
    fc.setWidth(200.0);
    const TSize = taffy.Size;
    * = fc.placeFloatedBox(1, TSize<f32>{ width: 60.0, height: 40.0 }, 0.0, taffy.FloatInsets.zero(), .Left, .None);
    let floated = layoutInlineFormattingContext(alloc, items[0..], spans[0..], &pstyle, 200.0, &fc, 0)?;
    defer floated.deinit();
    expect_eq(floated.lines.items.len >= 1, true);
    expect_eq(approxEq(floated.lines.items[0].float_left_inset, 60.0), true);
}

fn runProjectionAndPositionedTest()! {
    const alloc = std.heap.page_allocator;

    // 1. CSS2.1 §10.3.7 absolute auto-margin centering: cb=400x300, left=0, right=0, w=100, margin-left/right=auto -> x=150
    const abs_in = PositionedConstraintInput{
        cb_rect: LayoutRect.new(0.0, 0.0, 400.0, 300.0),
        left: stylo.DimValue.px(0.0),
        right: stylo.DimValue.px(0.0),
        top: stylo.DimValue.px(20.0),
        width: stylo.DimValue.px(100.0),
        height: stylo.DimValue.px(60.0),
        margin_left: stylo.DimValue.autoVal(),
        margin_right: stylo.DimValue.autoVal(),
    };
    const sol = solveAbsolutePositionedBox(abs_in);
    expect_eq(approxEq(sol.border_rect.x, 150.0), true);
    expect_eq(approxEq(sol.border_rect.y, 20.0), true);
    expect_eq(approxEq(sol.border_rect.width, 100.0), true);
    expect_eq(approxEq(sol.resolved_margin.left, 150.0), true);

    // 2. Relative offset: LTR left wins over right; RTL right wins over left
    const rel_ltr = computeRelativeOffset(
        stylo.DimValue.px(10.0),
        stylo.DimValue.px(50.0),
        stylo.DimValue.autoVal(),
        stylo.DimValue.px(15.0),
        400.0,
        300.0,
        false,
    );
    expect_eq(approxEq(rel_ltr[0], 15.0) && approxEq(rel_ltr[1], 10.0), true);
    const rel_rtl = computeRelativeOffset(
        stylo.DimValue.px(10.0),
        stylo.DimValue.px(50.0),
        stylo.DimValue.autoVal(),
        stylo.DimValue.px(15.0),
        400.0,
        300.0,
        true,
    );
    expect_eq(approxEq(rel_rtl[0], -50.0), true);

    // 3. Scrollbar reservation: overflow: scroll reserves 15px on inline-end (right in LTR) & block-end
    const sb = computeScrollbarReservation(
        LayoutRect.new(0.0, 0.0, 300.0, 200.0),
        600.0,
        500.0,
        0.0,
        0.0,
        .Scroll,
        .Scroll,
        .Auto,
        false,
        false,
    );
    expect_eq(sb.has_vertical && sb.has_horizontal, true);
    expect_eq(approxEq(sb.inline_end, CLASSIC_SCROLLBAR_THICKNESS), true);
    expect_eq(approxEq(sb.block_end, CLASSIC_SCROLLBAR_THICKNESS), true);

    // 4. Tree projection with root scroll offset (0, 50)
    let tree = MoliLayoutTree.init(alloc, 400.0, 300.0)?;
    defer tree.deinit();
    const root = tree.allocBox(1, .Block)?;
    tree.bindDomNode(1, root)?;
    {
        let b = *tree.boxes.items[@as(usize, root)];
        b.border_box = LayoutRect.new(0.0, 0.0, 400.0, 600.0);
        b.syncBoxesFromBorderBox();
    }
    const child = tree.allocBox(2, .Block)?;
    tree.bindDomNode(2, child)?;
    tree.appendChild(root, child);
    {
        let b = *tree.boxes.items[@as(usize, child)];
        b.border_box = LayoutRect.new(20.0, 100.0, 120.0, 50.0);
        b.syncBoxesFromBorderBox();
    }
    const empty_styles: [0]stylo.ComputedValues = [];
    let proj = projectLayoutTree(alloc, &tree, empty_styles[0..], LayoutRect.new(0.0, 0.0, 400.0, 300.0), 0.0, 50.0)?;
    defer proj.deinit();
    const vr = proj.getViewportRectForDom(&tree, 2);
    expect_eq(vr.visible && approxEq(vr.x, 20.0) && approxEq(vr.y, 50.0), true);
}

pub fn main()! {
    test("1. Moli Inline IFC (LineBox, vertical-align, span chrome, line-clamp, float avoidance)", fn()! {
        runInlineIfcTest()?;
    });
    test("2. Moli Projection (CSS2.1 absolute/relative, scrollbar reservation, scroll projection)", fn()! {
        runProjectionAndPositionedTest()?;
    });
}
