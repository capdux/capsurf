// test/unit/render/test_gfx_pdf_bridge.cp
// Unit tests for src/render/gfx_pdf_bridge.cp verifying `cap:gfx` anti-aliased RGBA
// box rasterization and `cap:doc` print-grade PDF 1.4 generation with link annotations.

import { test, expect_eq, expect_true } from "cap:test";
import { PdfInspector } from "cap:doc";
import { FrozenBox, FrozenLayoutSnapshot, OutputFence } from "../../../src/actor/protocol.cp";
import {
    renderBoxesToAntiAliasedRgba,
    renderSnapshotToAntiAliasedRgba,
    renderDocumentSummaryPdf,
    isValidSummaryPdf,
} from "../../../src/render/gfx_pdf_bridge.cp";

fn pixelAlpha(rgba: []const u8, width: u32, x: u32, y: u32): u8 {
    const off: usize = ((@as(usize, y) * @as(usize, width)) + @as(usize, x)) * 4;
    return rgba[off + 3];
}

fn containsBytes(haystack: []const u8, needle: []const u8): bool {
    return std.mem.indexOf(u8, haystack, needle) != null;
}

fn testRenderBoxesAntiAliasedRgba()! {
    const alloc = std.heap.page_allocator;
    const width: u32 = 128;
    const height: u32 = 96;

    const boxes: [3]FrozenBox = [
        // Visible rounded box at (12, 12) size 48x36
        FrozenBox{
            node_id: 1,
            x: 12.0,
            y: 12.0,
            width: 48.0,
            height: 36.0,
            visible: true,
            z_index: 0,
        },
        // Hidden box should not be painted
        FrozenBox{
            node_id: 2,
            x: 72.0,
            y: 12.0,
            width: 40.0,
            height: 30.0,
            visible: false,
            z_index: 0,
        },
        // Second visible box at (70, 50) size 44x32
        FrozenBox{
            node_id: 3,
            x: 70.0,
            y: 50.0,
            width: 44.0,
            height: 32.0,
            visible: true,
            z_index: 1,
        },
    ];

    const rgba = renderBoxesToAntiAliasedRgba(alloc, width, height, boxes[0..])?;
    defer alloc.free(rgba);

    expect_eq(rgba.len, (@as(usize, width) * @as(usize, height) * 4));

    // Interior of box 1 (center around 36, 30) must be opaque non-blank
    expect_eq(pixelAlpha(rgba, width, 36, 30), @as(u8, 255));

    // Interior of box 3 (center around 92, 66) must be opaque non-blank
    expect_eq(pixelAlpha(rgba, width, 92, 66), @as(u8, 255));

    // Hidden box 2 interior (92, 27) must remain blank (alpha == 0)
    expect_eq(pixelAlpha(rgba, width, 92, 27), @as(u8, 0));

    // Background corner (2, 2) must remain blank
    expect_eq(pixelAlpha(rgba, width, 2, 2), @as(u8, 0));

    // Verify anti-aliased fringe pixels exist near the rounded corner of box 1 (12..22, 12..22)
    let aa_fringe_count: usize = 0;
    let py: u32 = 11;
    while (py < 24) : (py += 1) {
        let px: u32 = 11;
        while (px < 24) : (px += 1) {
            const a = pixelAlpha(rgba, width, px, py);
            if (a > 0 && a < 255) {
                aa_fringe_count += 1;
            }
        }
    }
    expect_true(aa_fringe_count > 0);
}

fn testRenderSnapshotHelper()! {
    const alloc = std.heap.page_allocator;
    let snap = FrozenLayoutSnapshot.init(OutputFence{}, 64.0, 64.0);
    defer snap.deinit(alloc);

    snap.pushBox(alloc, FrozenBox{
        node_id: 4,
        x: 10.0,
        y: 10.0,
        width: 40.0,
        height: 40.0,
        visible: true,
        z_index: 0,
    })?;

    const rgba = renderSnapshotToAntiAliasedRgba(alloc, snap)?;
    defer alloc.free(rgba);

    expect_eq(rgba.len, @as(usize, 64 * 64 * 4));
    expect_eq(pixelAlpha(rgba, 64, 30, 30), @as(u8, 255));
    expect_eq(pixelAlpha(rgba, 64, 1, 1), @as(u8, 0));
}

fn testRenderDocumentSummaryPdf()! {
    const alloc = std.heap.page_allocator;
    const lines: [3][]const u8 = [
        "Engine: CapSurf Native Headless Browser",
        "Layout: FrozenLayoutSnapshot + cap:gfx AA Rasterizer",
        "Export: Print-Grade PDF 1.4 via cap:doc",
    ];
    const url = "https://capsurf.dev/render-bridge";

    const pdf = renderDocumentSummaryPdf(alloc, "CapSurf Page Snapshot", lines[0..], url)?;
    defer alloc.free(pdf);

    // Must start with %PDF-1.4 and pass PdfInspector structural validation
    expect_true(pdf.len > 256);
    expect_true(std.mem.startsWith(u8, pdf, "%PDF-1.4"));
    expect_true(isValidSummaryPdf(pdf));

    const info = PdfInspector.inspect(pdf)?;
    expect_eq(info.page_count, @as(usize, 1));
    expect_true(info.has_xref);
    expect_true(info.has_eof);

    // Verify title, body text, and clickable URI link annotation are embedded
    expect_true(containsBytes(pdf, "CapSurf Page Snapshot"));
    expect_true(containsBytes(pdf, "Engine: CapSurf Native Headless Browser"));
    expect_true(containsBytes(pdf, "/Subtype /Link"));
    expect_true(containsBytes(pdf, "/URI (https://capsurf.dev/render-bridge)"));
}

fn main() {
    test("gfx_pdf_bridge: anti-aliased RGBA box rendering via cap:gfx", () => {
        testRenderBoxesAntiAliasedRgba()?;
    });
    test("gfx_pdf_bridge: FrozenLayoutSnapshot convenience rasterizer", () => {
        testRenderSnapshotHelper()?;
    });
    test("gfx_pdf_bridge: %PDF-1.4 summary generation with clickable link via cap:doc", () => {
        testRenderDocumentSummaryPdf()?;
    });
}
