// test/unit/integration/test_parley_ifc.cp
// External CapSurf integration verification for official `parley@0.1.0` + `cap:css/stylo` + `taffy` 3-pillar stack.

import { test, expect_eq } from "cap:test";
import * as parley from "parley";
import * as stylo from "cap:css/stylo";
import * as taffy from "taffy";

fn assertNear(actual: f32, expected: f32, tol: f32): bool {
    const diff = if (actual > expected) actual - expected else expected - actual;
    return diff <= tol;
}

fn testRangedBuilderAndAlign()! {
    const gpa = std.heap.page_allocator;
    let font_ctx = parley.FontContext.init(gpa);
    defer font_ctx.deinit();

    let layout_ctx = parley.LayoutContext.init(gpa);
    defer layout_ctx.deinit();

    let builder = layout_ctx.rangedBuilder(.Ltr);
    defer builder.deinit();

    let base_style = parley.TextStyle.default();
    base_style.font_size = 16.0;
    builder.pushDefaultStyle(base_style);

    let bold_style = parley.TextStyle.default();
    bold_style.font_size = 20.0;
    bold_style.font_weight = parley.FontWeight.new(700.0);
    builder.pushStyleRange(6, 13, bold_style)?;

    builder.pushInlineBox(parley.InlineBox{
        id: 42,
        index: 5,
        width: 24.0,
        height: 20.0,
        kind: .InPlace,
        vertical_align: .Middle,
    })?;

    let layout = parley.Layout.init(gpa);
    defer layout.deinit();

    const text = "Hello CapSurf inline rich text layout!";
    builder.buildInto(&font_ctx, text, *layout)?;

    const cw = layout.calculateContentWidths(parley.IndentOptions.default());
    expect_eq(cw.min > 0.0, true);
    expect_eq(cw.max >= cw.min, true);

    layout.breakAllLines(140.0)?;
    expect_eq(layout.lineCount() >= 2, true);
    expect_eq(layout.height() > 20.0, true);

    layout.alignLines(200.0, .Center, parley.AlignmentOptions.default());
    expect_eq(layout.width() > 0.0, true);
}

fn testIncrementalLineBreaker()! {
    const gpa = std.heap.page_allocator;
    let font_ctx = parley.FontContext.init(gpa);
    defer font_ctx.deinit();
    let layout_ctx = parley.LayoutContext.init(gpa);
    defer layout_ctx.deinit();
    let builder = layout_ctx.rangedBuilder(.Ltr);
    defer builder.deinit();

    let st = parley.TextStyle.default();
    st.font_size = 14.0;
    builder.pushDefaultStyle(st);

    let layout = parley.Layout.init(gpa);
    defer layout.deinit();
    builder.buildInto(&font_ctx, "alpha beta gamma delta epsilon zeta eta theta", *layout)?;

    let breaker = layout.breakLines();
    let lines_yielded: usize = 0;
    while (!breaker.isDone()) {
        const w: f32 = if (lines_yielded == 0) 80.0 else 220.0;
        if (yd := breaker.breakNext(w)?) {
            switch (yd) {
                .LineBreak => { lines_yielded += 1; },
                else => {},
            }
        } else {
            break;
        }
    }
    breaker.finish();
    expect_eq(lines_yielded >= 2, true);
    expect_eq(layout.lineCount() == lines_yielded, true);
}

fn testThreePillarPipeline()! {
    const gpa = std.heap.page_allocator;
    // Step A: Resolve style via cap:css/stylo
    let ctx = stylo.StyleContext{};
    let cv = stylo.ComputedValues.initial();
    cv.applyDeclaration("font-size", "20px", &ctx, null);
    cv.applyDeclaration("direction", "rtl", &ctx, null);
    expect_eq(assertNear(cv.inherited_font.font_size_px, 20.0, 0.01), true);
    expect_eq(cv.inherited_box.direction == .Rtl, true);

    // Step B: Measure paragraph intrinsic width & wrapped height via parley
    let font_ctx = parley.FontContext.init(gpa);
    defer font_ctx.deinit();
    let layout_ctx = parley.LayoutContext.init(gpa);
    defer layout_ctx.deinit();
    let base_dir: parley.BaseDirection = if (cv.inherited_box.direction == .Rtl) .Rtl else .Ltr;
    let builder = layout_ctx.rangedBuilder(base_dir);
    defer builder.deinit();

    let pst = parley.TextStyle.default();
    pst.font_size = cv.inherited_font.font_size_px;
    builder.pushDefaultStyle(pst);

    let pl = parley.Layout.init(gpa);
    defer pl.deinit();
    builder.buildInto(&font_ctx, "CapSurf three pillar layout", *pl)?;
    pl.breakAllLines(180.0)?;
    const text_w = pl.width();
    const text_h = pl.height();
    expect_eq(text_w > 0.0 && text_w <= 185.0, true);
    expect_eq(text_h > 0.0, true);

    // Step C: Place measured IFC box inside a taffy RTL flex container
    let tree = taffy.TaffyTree.init();
    defer tree.deinit();

    let child_style = taffy.Style.default();
    child_style.size.width = taffy.Dimension.length(text_w);
    child_style.size.height = taffy.Dimension.length(text_h);
    const child = tree.newLeaf(child_style)?;

    let root_style = taffy.Style.default();
    root_style.display = .Flex;
    root_style.direction = .Rtl;
    root_style.size.width = taffy.Dimension.length(300.0);
    root_style.size.height = taffy.Dimension.auto();
    const kids: [1]taffy.NodeId = [child];
    const root = tree.newWithChildren(root_style, kids[0..])?;

    tree.computeLayout(root, {
        width: taffy.AvailableSpace.definite(300.0),
        height: taffy.AvailableSpace.maxContent(),
    })?;

    const child_layout = tree.layout(child)?;
    expect_eq(assertNear(child_layout.location.x, 300.0 - text_w, 1.0), true);
    expect_eq(assertNear(child_layout.size.height, text_h, 0.5), true);
}

pub fn main()! {
    test("1. RangedBuilder + InlineBox + ContentWidths + breakAllLines + alignLines", fn()! {
        testRangedBuilderAndAlign()?;
    });
    test("2. Incremental LineBreaker with per-line varying width", fn()! {
        testIncrementalLineBreaker()?;
    });
    test("3. 3-pillar pipeline: cap:css/stylo -> parley IFC -> taffy RTL layout", fn()! {
        testThreePillarPipeline()?;
    });
}
