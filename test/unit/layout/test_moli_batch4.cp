// test/unit/layout/test_moli_batch4.cp
// Batch 4 runtime verification for Moli-layout deep 1:1 port:
// 1. LayoutWorld incremental invalidation pipeline (FullRebuild -> Unchanged -> ScrollOnly -> PaintOnly)
//    plus snapshot summary, viewport bounding rect projection & viewport hit-testing.
// 2. CSS Paged Media print pagination (A4 page slicing with break-inside: avoid).
// 3. Screenshot / capture tiling plan (FullPage multi-tile HiDPI & ElementClip).

import { test, expect_eq } from "cap:test";
import { Document, NULL_NODE } from "../../../src/dom/dom.cp";
import { resolveDocumentStyles } from "../../../src/css/stylo_adapter.cp";
import { LayoutRect, LayoutSize } from "../../../src/layout/layout_model.cp";
import {
    LayoutEnvironment,
    LayoutUpdatePath,
    DIRTY_PAINT,
    DIRTY_SCROLL,
    DIRTY_STYLE,
    DIRTY_STRUCTURE,
    LayoutWorld,
    buildSnapshotSummary,
    snapshotBoundingRect,
    snapshotHitTest,
    PrintPageConfig,
    computePrintPagination,
    CaptureMode,
    buildCapturePlan,
} from "../../../src/layout/layout_world.cp";

fn approxEq(a: f32, b: f32): bool {
    const d = if (a > b) a - b else b - a;
    return d < 0.5;
}

fn runLayoutWorldIncrementalTest()! {
    const alloc = std.heap.page_allocator;

    const html =
        "<html><head><style>" ++
        "body { margin: 0; padding: 0; }" ++
        "#hero { width: 300px; height: 120px; background-color: #224488; }" ++
        "#card { width: 240px; height: 100px; margin-top: 20px; background-color: #44aa66; }" ++
        "#spacer { width: 200px; height: 900px; background-color: #eeeeee; }" ++
        "</style></head><body>" ++
        "  <div id=\"hero\"></div>" ++
        "  <div id=\"card\"></div>" ++
        "  <div id=\"spacer\"></div>" ++
        "</body></html>";

    let doc = Document.init(alloc)?;
    defer doc.deinit();
    doc.parseHtml(html)?;

    const styles = resolveDocumentStyles(alloc, &doc, "", 800.0, 600.0)?;
    defer alloc.free(styles);

    const env = LayoutEnvironment{
        viewport_width: 800.0,
        viewport_height: 600.0,
        device_pixel_ratio: 1.0,
        scrollbars_hidden: false,
    };
    let world = LayoutWorld.init(alloc, env)?;
    defer world.deinit();

    // 1. Initial update -> FullRebuild + snapshot queries
    const m1 = world.update(&doc, styles)?;
    expect_eq(m1.update_path == LayoutUpdatePath.FullRebuild, true);

    const summary = buildSnapshotSummary(&world);
    expect_eq(summary.box_count > 0, true);

    const card_dom = doc.getElementById("card");
    expect_eq(card_dom != NULL_NODE, true);

    const r1 = snapshotBoundingRect(&world, card_dom);
    expect_eq(r1.visible, true);
    expect_eq(approxEq(r1.width, 240.0), true);
    expect_eq(approxEq(r1.height, 100.0), true);
    expect_eq(approxEq(r1.y, 140.0), true);

    const hit1 = snapshotHitTest(&world, r1.x + 20.0, r1.y + 20.0);
    expect_eq(hit1 != null, true);
    if (h := hit1) {
        expect_eq(h.dom_node == card_dom, true);
    }

    // 2. Clean re-update -> Unchanged fast path
    const m2 = world.update(&doc, styles)?;
    expect_eq(m2.update_path == LayoutUpdatePath.Unchanged, true);

    // 3. Root scroll (0, 40) -> ScrollOnly fast path & viewport y shifted by -40px
    world.setRootScroll(0.0, 40.0);
    const m3 = world.update(&doc, styles)?;
    expect_eq(m3.update_path == LayoutUpdatePath.ScrollOnly, true);

    const r2 = snapshotBoundingRect(&world, card_dom);
    expect_eq(r2.visible, true);
    expect_eq(approxEq(r2.y, r1.y - 40.0), true);

    const hit2 = snapshotHitTest(&world, r2.x + 20.0, r2.y + 20.0);
    expect_eq(hit2 != null, true);
    if (h := hit2) {
        expect_eq(h.dom_node == card_dom, true);
    }

    // 4. Paint-only dirty flag -> PaintOnly fast path
    world.markDirty(DIRTY_PAINT);
    const m4 = world.update(&doc, styles)?;
    expect_eq(m4.update_path == LayoutUpdatePath.PaintOnly, true);

    // Reference remaining dirty-flag constants to verify contract exports
    const combined_flags = DIRTY_SCROLL | DIRTY_STYLE | DIRTY_STRUCTURE;
    expect_eq(combined_flags != 0, true);
}

fn runPrintPaginationTest()! {
    const alloc = std.heap.page_allocator;

    // Default A4 page config (printable_height ~ 769.89)
    const cfg = PrintPageConfig{};

    // One break-inside: avoid block straddling page 1 bottom (y=740, h=80 -> [740, 820])
    const avoid_rects: [1]LayoutRect = [
        LayoutRect.new(0.0, 740.0, 500.0, 80.0),
    ];

    let plan = computePrintPagination(alloc, 2000.0, avoid_rects[0..], cfg)?;
    defer plan.deinit();

    // Document height 2000.0 across A4 printable pages must produce >= 3 pages
    expect_eq(plan.pages.items.len >= 3, true);

    // Page 1 must break early at y <= 740.0 to avoid slicing the break-inside: avoid block
    const p0 = plan.pages.items[0];
    expect_eq(p0.source_y_start <= 0.01, true);
    expect_eq(p0.source_y_end > 0.0 && p0.source_y_end <= 740.01, true);

    // Page 2 resumes right where Page 1 broke so the avoid block starts cleanly on Page 2
    const p1 = plan.pages.items[1];
    expect_eq(approxEq(p1.source_y_start, p0.source_y_end), true);
    expect_eq(p1.source_y_end >= 820.0, true);

    // Last page reaches the end of the 2000px document
    const last_p = plan.pages.items[plan.pages.items.len - 1];
    expect_eq(last_p.source_y_end >= 1999.5, true);
}

fn runCapturePlanTest()! {
    const alloc = std.heap.page_allocator;

    const viewport = LayoutRect.new(0.0, 0.0, 1200.0, 800.0);
    const doc_size = LayoutSize.new(1200.0, 2500.0);

    // 1. FullPage HiDPI capture (1200x2500 @ 2.0x -> 2400x5000, max_tile_dim=2048 -> >= 4 tiles)
    let full = buildCapturePlan(
        alloc,
        CaptureMode.FullPage,
        viewport,
        doc_size,
        LayoutRect.zero(),
        2.0,
        2048,
    )?;
    defer full.deinit();

    expect_eq(full.tiles.items.len >= 4, true);
    expect_eq(full.total_pixel_width == 2400, true);
    expect_eq(full.total_pixel_height == 5000, true);

    // 2. ElementClip capture precisely clipped to target element rect (320x180 @ 2.0x -> 640x360)
    const elem_rect = LayoutRect.new(100.0, 150.0, 320.0, 180.0);
    let clip = buildCapturePlan(
        alloc,
        CaptureMode.ElementClip,
        viewport,
        doc_size,
        elem_rect,
        2.0,
        2048,
    )?;
    defer clip.deinit();

    expect_eq(clip.tiles.items.len >= 1, true);
    expect_eq(clip.total_pixel_width == 640, true);
    expect_eq(clip.total_pixel_height == 360, true);
    expect_eq(approxEq(clip.target_rect.x, 100.0) && approxEq(clip.target_rect.y, 150.0), true);
    expect_eq(approxEq(clip.target_rect.width, 320.0) && approxEq(clip.target_rect.height, 180.0), true);
}

pub fn main()! {
    test("1. Moli LayoutWorld incremental pipeline (FullRebuild, Unchanged, ScrollOnly, PaintOnly)", fn()! {
        runLayoutWorldIncrementalTest()?;
    });
    test("2. Moli Print Pagination (A4 slicing & break-inside: avoid)", fn()! {
        runPrintPaginationTest()?;
    });
    test("3. Moli Capture Plan (FullPage HiDPI tiling & ElementClip)", fn()! {
        runCapturePlanTest()?;
    });
}
