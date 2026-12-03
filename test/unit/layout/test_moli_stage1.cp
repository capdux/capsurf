// test/unit/layout/test_moli_stage1.cp
// Stage 1 runtime verification for Moli-layout 1:1 port:
// 1. src/layout/style_bridge.cp (cap:css/stylo -> ResolvedLayoutStyle + taffy.Style + ParleyTextStyle)
// 2. src/layout/layout_model.cp (MoliLayoutTree Arena, getBoundingClientRect, ScrollMetrics, CSS2.1 HitTest)

import { test, expect_eq } from "cap:test";
import * as stylo from "cap:css/stylo";
import * as taffy from "taffy";
import { Document, NULL_NODE } from "../../../src/dom/dom.cp";
import { resolveDocumentStyles } from "../../../src/css/stylo_adapter.cp";
import {
    resolveLayoutStyle,
    anonymousBlockStyle,
    LayoutDisplay,
    LayoutPosition,
} from "../../../src/layout/style_bridge.cp";
import {
    MoliLayoutTree,
    LayoutRect,
    EdgeSizes,
    LayoutNodeKind,
} from "../../../src/layout/layout_model.cp";

fn approxEq(a: f32, b: f32): bool {
    const d = if (a > b) a - b else b - a;
    return d < 0.05;
}

fn runStyleBridgeTest()! {
    const html =
        "<html><head><style>" ++
        "#card {" ++
        "  display: flex;" ++
        "  position: relative;" ++
        "  width: 50%;" ++
        "  height: 200px;" ++
        "  padding: 12px;" ++
        "  border: 2px solid #00ff00;" ++
        "  aspect-ratio: 16 / 9;" ++
        "  transform: translate(10px, 20px) scale(2);" ++
        "  mix-blend-mode: multiply;" ++
        "  isolation: isolate;" ++
        "  contain: layout paint;" ++
        "  z-index: 5;" ++
        "  opacity: 0.8;" ++
        "  text-transform: uppercase;" ++
        "  text-decoration: underline;" ++
        "  overflow: hidden;" ++
        "}" ++
        "</style></head><body><div id=\"card\">Hello</div></body></html>";

    const alloc = std.heap.page_allocator;
    let doc = Document.init(alloc)?;
    defer doc.deinit();
    doc.parseHtml(html)?;

    const styles = resolveDocumentStyles(alloc, &doc, "", 1024.0, 768.0)?;
    defer alloc.free(styles);

    const card_id = doc.getElementById("card");
    expect_eq(card_id != NULL_NODE, true);

    const cv = styles[@as(usize, card_id)];
    const r = resolveLayoutStyle(&cv);

    expect_eq(r.display == .Flex, true);
    expect_eq(r.position == .Relative, true);
    expect_eq(r.out_of_flow, false);
    expect_eq(r.taffy_style.display == .Flex, true);
    expect_eq(r.taffy_style.size.width.kind == .Percent, true);
    expect_eq(approxEq(r.taffy_style.size.width.value, 0.5), true);
    expect_eq(r.taffy_style.size.height.kind == .Length, true);
    expect_eq(approxEq(r.taffy_style.size.height.value, 200.0), true);
    expect_eq(r.preferred_aspect_ratio != null && approxEq(r.preferred_aspect_ratio.?, 16.0 / 9.0), true);
    expect_eq(r.establishesStackingContext(false, false, true), true);
    expect_eq(r.establishesAbsoluteContainingBlock(false, true, true), true);
    expect_eq(r.establishesFixedContainingBlock(false, true, true), true);
    expect_eq(r.clipsOverflow(), true);
    expect_eq(r.effectiveZIndex(), @as(i32, 5));
    expect_eq(r.parley_style.hasUnderline(), true);
    expect_eq(r.parley_style.text_transform == .Uppercase, true);

    // Anonymous block inherits text_transform, resets non-inherited border/opacity
    const anon = anonymousBlockStyle(&cv);
    expect_eq(anon.display == .Block, true);
    expect_eq(approxEq(anon.opacity, 1.0), true);
    expect_eq(anon.parley_style.text_transform == .Uppercase, true);
}

fn runLayoutModelAndHitTest()! {
    const alloc = std.heap.page_allocator;
    let tree = MoliLayoutTree.init(alloc, 400.0, 300.0)?;
    defer tree.deinit();

    // Root container: (0, 0, 400, 300), overflow: hidden
    const root = tree.allocBox(1, .Block)?;
    tree.bindDomNode(1, root)?;
    {
        let b = *tree.boxes.items[@as(usize, root)];
        b.border_box = LayoutRect.new(0.0, 0.0, 400.0, 300.0);
        b.padding = EdgeSizes{ top: 10.0, right: 10.0, bottom: 10.0, left: 10.0 };
        b.syncBoxesFromBorderBox();
        b.clips_overflow = true;
        b.scroll.overflow_x_clips = true;
        b.scroll.overflow_y_clips = true;
        b.establishes_stacking_context = true;
    }

    // Child A (dom 2): z-index 10, (20, 20, 100, 100)
    const child_a = tree.allocBox(2, .Block)?;
    tree.bindDomNode(2, child_a)?;
    tree.appendChild(root, child_a);
    {
        let b = *tree.boxes.items[@as(usize, child_a)];
        b.border_box = LayoutRect.new(20.0, 20.0, 100.0, 100.0);
        b.syncBoxesFromBorderBox();
        b.z_index = 10;
        b.establishes_stacking_context = true;
    }

    // Child B (dom 3): later in DOM order, overlaps A at (50, 50), z-index 1 -> A must win!
    const child_b = tree.allocBox(3, .Block)?;
    tree.bindDomNode(3, child_b)?;
    tree.appendChild(root, child_b);
    {
        let b = *tree.boxes.items[@as(usize, child_b)];
        b.border_box = LayoutRect.new(40.0, 40.0, 100.0, 100.0);
        b.syncBoxesFromBorderBox();
        b.z_index = 1;
        b.establishes_stacking_context = true;
    }

    // Child C (dom 4): z-index 20, overlaps A at (60, 60), but pointer_events = false -> A still wins!
    const child_c = tree.allocBox(4, .Block)?;
    tree.bindDomNode(4, child_c)?;
    tree.appendChild(root, child_c);
    {
        let b = *tree.boxes.items[@as(usize, child_c)];
        b.border_box = LayoutRect.new(50.0, 50.0, 100.0, 100.0);
        b.syncBoxesFromBorderBox();
        b.z_index = 20;
        b.establishes_stacking_context = true;
        b.pointer_events = false;
    }

    // Child D (dom 5): extends outside root (x=350, w=200 -> right=550) to test scrollWidth + overflow clip
    const child_d = tree.allocBox(5, .Block)?;
    tree.bindDomNode(5, child_d)?;
    tree.appendChild(root, child_d);
    {
        let b = *tree.boxes.items[@as(usize, child_d)];
        b.border_box = LayoutRect.new(350.0, 20.0, 200.0, 50.0);
        b.syncBoxesFromBorderBox();
    }

    // 1. HitTest at (60, 60): skips C (pointer-events: none), A (z=10) beats B (z=1)
    const hit1 = tree.hitTest(60.0, 60.0);
    expect_eq(hit1 != null && hit1.?.dom_node == 2, true);

    // 2. HitTest at (130, 60): outside A (right=120), skips C, hits B (dom 3)
    const hit2 = tree.hitTest(130.0, 60.0);
    expect_eq(hit2 != null && hit2.?.dom_node == 3, true);

    // 3. HitTest at (450, 40): inside D's rect, but clipped by root overflow: hidden (right=400) -> miss!
    const hit3 = tree.hitTest(450.0, 40.0);
    expect_eq(hit3 == null, true);

    // 4. Scroll metrics on root: scroll_width >= 550, maxScrollX >= 150
    const sm = tree.computeScrollMetrics(root);
    expect_eq(sm.scroll_width >= 549.0, true);
    expect_eq(approxEq(sm.client_width, 400.0), true);

    // 5. getBoundingClientRect
    const rect_a = tree.getBoundingClientRect(2);
    expect_eq(approxEq(rect_a.x, 20.0) && approxEq(rect_a.width, 100.0), true);
}

pub fn main()! {
    test("1. Moli StyleBridge (cap:css/stylo -> ResolvedLayoutStyle + taffy.Style + ParleyTextStyle)", fn()! {
        runStyleBridgeTest()?;
    });
    test("2. Moli LayoutModel (Arena, getBoundingClientRect, ScrollMetrics & CSS2.1 HitTest)", fn()! {
        runLayoutModelAndHitTest()?;
    });
}
