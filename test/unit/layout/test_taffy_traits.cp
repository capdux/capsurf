// test/unit/layout/test_taffy_traits.cp
// External CapSurf runtime verification for Taffy Trait abstractions (traits.cp):
// TraversePartialTree, TraverseTree, LayoutPartialTree, LayoutContainingBlock,
// CacheTree, RoundTree (roundLayoutTree), PrintTree (formatLayoutTree),
// LayoutFlexboxContainer, LayoutGridContainer, LayoutBlockContainer & LayoutPartialTreeExt helpers.

import { test, expect_eq } from "cap:test";
import * as taffy from "taffy";

fn approxEq(a: f32, b: f32, eps: f32): bool {
    const d = if (a > b) a - b else b - a;
    return d <= eps;
}

fn runTraitsTest()! {
    const allocator = std.heap.page_allocator;
    let tree = taffy.TaffyTree.initWithAllocator(allocator);
        defer tree.deinit();

        let c1_style = taffy.Style.default();
        c1_style.size.width = taffy.Dimension.length(33.4);
        c1_style.size.height = taffy.Dimension.length(20.6);
        const c1 = tree.newLeaf(c1_style)?;

        let c2_style = taffy.Style.default();
        c2_style.size.width = taffy.Dimension.length(33.4);
        c2_style.size.height = taffy.Dimension.length(20.6);
        const c2 = tree.newLeaf(c2_style)?;

        let root_style = taffy.Style.default();
        root_style.display = .Flex;
        root_style.size.width = taffy.Dimension.length(100.0);
        root_style.size.height = taffy.Dimension.length(40.0);
        const kids: [2]taffy.NodeId = [c1, c2];
        const root = tree.newWithChildren(root_style, kids[0..])?;

        // 1) measureChildSize & measureChildSizeBoth
        const mw = taffy.measureChildSize(
            taffy.TaffyTree,
            *tree,
            c1,
            null,
            null,
            100.0,
            40.0,
            taffy.AvailableSpace.definite(100.0),
            taffy.AvailableSpace.definite(40.0),
            .InherentSize,
            .Horizontal
        );
        expect_eq(approxEq(mw, 33.4, 0.05), true);

        const mb = taffy.measureChildSizeBoth(
            taffy.TaffyTree,
            *tree,
            c1,
            null,
            null,
            100.0,
            40.0,
            taffy.AvailableSpace.definite(100.0),
            taffy.AvailableSpace.definite(40.0),
            .InherentSize
        );
        expect_eq(approxEq(mb.height, 20.6, 0.05), true);

        // 2) performChildLayout
        * = taffy.performChildLayout(
            taffy.TaffyTree,
            *tree,
            root,
            null,
            null,
            100.0,
            40.0,
            taffy.AvailableSpace.definite(100.0),
            taffy.AvailableSpace.definite(40.0),
            .InherentSize
        );

        // 3) roundLayoutTree: cumulative rounding snaps 33.4 -> 33.0, 33.4..66.8 -> 34.0, 20.6 -> 21.0
        taffy.roundLayoutTree(taffy.TaffyTree, *tree, root);
        const l1 = tree.layout(c1)?;
        const l2 = tree.layout(c2)?;
        expect_eq(approxEq(l1.size.width, 33.0, 0.01), true);
        expect_eq(approxEq(l2.size.width, 34.0, 0.01), true);
        expect_eq(approxEq(l1.size.height, 21.0, 0.01), true);

        // 4) formatLayoutTree (PrintTree)
        const printed = taffy.formatLayoutTree(taffy.TaffyTree, &tree, allocator, root)?;
        defer allocator.free(printed);
        expect_eq(std.mem.indexOf(u8, printed, "FLEX") != null, true);
        expect_eq(std.mem.indexOf(u8, printed, "BLOCK") != null, true);
}

fn runDeriveMacrosTest()! {
    const d1 = taffy.Display.Flex;
    const d2 = d1.clone();
    expect_eq(d1.eq(d2), true);
    expect_eq(d1.hash() == d2.hash(), true);

    const dim1 = taffy.Dimension.length(42.5);
    const dim2 = dim1.clone();
    expect_eq(dim1.eq(dim2), true);
    expect_eq(dim1.hash() == dim2.hash(), true);

    const cl1 = taffy.CompactLength.percent(0.5);
    const cl2 = cl1.clone();
    expect_eq(cl1.eq(cl2), true);
    expect_eq(cl1.hash() == cl2.hash(), true);

    const cb1 = taffy.ContainingBlockClaims.all();
    const cb2 = cb1.clone();
    expect_eq(cb1.eq(cb2), true);
    expect_eq(cb1.hash() == cb2.hash(), true);

    // Verify AbstractAxis PartialEq hygiene (__cp_other) + large value struct @Clone (self.*)
    const ax1 = taffy.AbstractAxis.Inline;
    const ax2 = ax1.other();
    expect_eq(ax1.eq(taffy.AbstractAxis.Inline), true);
    expect_eq(ax1.eq(ax2), false);

    const lay1 = taffy.Layout.zero();
    const lay2 = lay1.clone();
    expect_eq(lay1.eq(lay2), true);
    expect_eq(lay1.hash() == lay2.hash(), true);

    const fi1 = taffy.FloatInsets{ left: 4.0, right: 8.0 };
    const fi2 = fi1.clone();
    expect_eq(fi1.eq(fi2), true);
}

fn runOpsAndCfgTest()! {
    // Verify @cfg feature flags & zero-cost debug no-op
    expect_eq(taffy.ops.FEATURE_FLEXBOX, true);
    expect_eq(taffy.ops.FEATURE_GRID, true);
    expect_eq(taffy.ops.FEATURE_BLOCK_LAYOUT, true);
    expect_eq(taffy.ops.FEATURE_FLOAT_LAYOUT, true);
    expect_eq(taffy.ops.FEATURE_DEBUG, false);
    taffy.ops.debugLog("smoke");

    // Verify OriginZeroLine / GridLine structs from ops.cp
    const oz1 = taffy.ops.OriginZeroLine{ value: 2 };
    const oz2 = taffy.ops.OriginZeroLine{ value: 3 };
    expect_eq(oz1.value + oz2.value, 5);
}

fn runFloatIterChainTest()! {
    const allocator = std.heap.page_allocator;
    let fc = taffy.FloatContext.initWithAllocator(allocator);
    defer fc.deinit();
    fc.setWidth(200.0);

    const TaffySize = taffy.Size;
    const zero_insets = taffy.FloatInsets.zero();
    const b1 = TaffySize<f32>{ width: 60.0, height: 40.0 };
    const b2 = TaffySize<f32>{ width: 50.0, height: 80.0 };
    const p1 = fc.placeFloatedBox(1, b1, 0.0, zero_insets, .Left, .None);
    const p2 = fc.placeFloatedBox(2, b2, 0.0, zero_insets, .Right, .None);
    expect_eq(approxEq(p1.y, 0.0, 0.01), true);
    expect_eq(approxEq(p2.y, 0.0, 0.01), true);

    // Exercises .iter().position() & .iter().find() in findContentSlot / findBfcSlot
    const slot = fc.findContentSlot(10.0, 20.0, zero_insets, .None, null);
    expect_eq(approxEq(slot.x, 60.0, 0.01), true);
    expect_eq(approxEq(slot.width, 90.0, 0.01), true);

    const bfc = fc.findBfcSlot(10.0, 20.0, zero_insets, zero_insets, .Ltr, .None, null);
    expect_eq(approxEq(bfc.x, 60.0, 0.01), true);
    expect_eq(approxEq(bfc.border_width, 90.0, 0.01), true);

    // Clear left -> y >= 40.0, only right float (50px) remains -> width = 150px
    const slot_cleared = fc.findContentSlot(10.0, 20.0, zero_insets, .Left, null);
    expect_eq(approxEq(slot_cleared.y, 40.0, 0.01), true);
    expect_eq(approxEq(slot_cleared.width, 150.0, 0.01), true);
}

pub fn main()! {
    test("1. LayoutPartialTreeExt (measureChildSize / performChildLayout) + RoundTree + PrintTree", fn()! {
        runTraitsTest()?;
    });
    test("2. @[Copy, Clone, PartialEq, Eq, Debug, Hash] on taffy enums & value structs", fn()! {
        runDeriveMacrosTest()?;
    });
    test("3. taffy.ops generic traits & @cfg feature gates", fn()! {
        runOpsAndCfgTest()?;
    });
    test("4. FloatContext zero-cost .iter().position() / .iter().find() chains", fn()! {
        runFloatIterChainTest()?;
    });
}
