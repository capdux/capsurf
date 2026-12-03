// src/render/gfx_pdf_bridge.cp
// High-level bridge integrating CP built-in `cap:gfx` (anti-aliased 2D software rasterizer)
// and `cap:doc` (print-grade PDF 1.4 writer with URI link annotations) with CapSurf's
// `FrozenLayoutSnapshot` / `FrozenBox` geometry.

import {
    ColorRgba,
    Canvas2D,
    Path2D,
    FillRule,
    fillPath,
    StrokeStyle,
    strokePath,
} from "cap:gfx";
import {
    PdfFont,
    PageSize,
    PdfDocument,
    PdfInspector,
} from "cap:doc";
import {
    FrozenBox,
    FrozenLayoutSnapshot,
} from "../actor/protocol.cp";

/// Deterministic palette color for a frozen box based on its `node_id`.
fn gfxBridgeBoxColor(node_id: u32): ColorRgba {
    const idx = node_id % 6;
    if (idx == 0) return ColorRgba.rgb(66, 133, 244);   // blue
    if (idx == 1) return ColorRgba.rgb(52, 168, 83);    // green
    if (idx == 2) return ColorRgba.rgb(251, 188, 5);    // amber
    if (idx == 3) return ColorRgba.rgb(234, 67, 53);    // red
    if (idx == 4) return ColorRgba.rgb(142, 68, 173);   // purple
    return ColorRgba.rgb(0, 172, 193);                  // teal
}

/// Renders an array of `FrozenBox` rectangles onto a `width x height` RGBA8 buffer
/// using `cap:gfx`'s anti-aliased 2D path rasterizer (`Canvas2D`, `Path2D`, `fillPath`).
/// Caller owns the returned `[]u8` pixel buffer (length = `width * height * 4`) and must free it with `allocator`.
pub fn renderBoxesToAntiAliasedRgba(
    allocator: std.mem.Allocator,
    width: u32,
    height: u32,
    boxes: []const FrozenBox,
): ([]u8)! {
    let canvas = Canvas2D.init(allocator, width, height)?;
    errdefer canvas.deinit();

    canvas.clear(ColorRgba.transparent());

    const border_color = ColorRgba.rgba(20, 24, 31, 200);
    const border_style = StrokeStyle{ line_width: 1.0 };

    for (b of boxes) {
        if (!b.visible || b.width <= 0.0 || b.height <= 0.0) continue;

        let path = Path2D.init();
        defer path.deinit(allocator);

        const bx: f64 = b.x as f64;
        const by: f64 = b.y as f64;
        const bw: f64 = b.width as f64;
        const bh: f64 = b.height as f64;
        const min_dim = if (bw < bh) bw else bh;

        if (min_dim >= 8.0) {
            const raw_radius = min_dim * 0.2;
            const radius = if (raw_radius > 6.0) 6.0 else raw_radius;
            path.roundedRect(allocator, bx, by, bw, bh, radius)?;
        } else {
            path.rect(allocator, bx, by, bw, bh)?;
        }

        const fill_color = gfxBridgeBoxColor(b.node_id);
        fillPath(&canvas, &path, FillRule.NonZero, fill_color)?;
        strokePath(&canvas, &path, border_style, border_color)?;
    }

    // Transfer ownership of canvas.pixels to caller without extra copy.
    const out = canvas.pixels;
    canvas.pixels = [];
    return out;
}

/// Convenience helper that rasterizes a `FrozenLayoutSnapshot` at its viewport dimensions.
pub fn renderSnapshotToAntiAliasedRgba(
    allocator: std.mem.Allocator,
    snapshot: FrozenLayoutSnapshot,
): ([]u8)! {
    const w_f = if (snapshot.viewport_width >= 1.0) snapshot.viewport_width else 1.0;
    const h_f = if (snapshot.viewport_height >= 1.0) snapshot.viewport_height else 1.0;
    const width: u32 = @as(u32, @intFromFloat(w_f));
    const height: u32 = @as(u32, @intFromFloat(h_f));
    return renderBoxesToAntiAliasedRgba(allocator, width, height, snapshot.boxes.items);
}

/// Generates a print-grade `%PDF-1.4` summary document via `cap:doc` containing
/// a styled title header, body text lines (with automatic A4 pagination), and an
/// optional clickable external URI link annotation (`/Subtype /Link`).
/// Caller owns the returned `[]u8` PDF byte buffer and must free it with `allocator`.
pub fn renderDocumentSummaryPdf(
    allocator: std.mem.Allocator,
    title: []const u8,
    lines: []const []const u8,
    link_url: []const u8,
): ([]u8)! {
    let doc = PdfDocument.init(allocator);
    defer doc.deinit();

    doc.setCreator("CapSurf Render Bridge")?;
    if (title.len > 0) {
        doc.setTitle(title)?;
    }

    let page_idx: usize = 0;
    let page = doc.addPage(PageSize.a4())?;

    // Header accent bar
    page.setFillColorRgb(0.12, 0.25, 0.48)?;
    page.fillRect(48.0, 772.0, 500.0, 32.0)?;

    // Title text in white over the header bar
    page.setFillColorRgb(1.0, 1.0, 1.0)?;
    const display_title = if (title.len > 0) title else "CapSurf Document Summary";
    page.drawText(58.0, 782.0, PdfFont.HelveticaBold, 15.0, display_title)?;

    // Body lines
    page.setFillColorRgb(0.1, 0.1, 0.12)?;
    let cur_y: f64 = 742.0;
    for (line of lines) {
        if (cur_y < 84.0) {
            page = doc.addPage(PageSize.a4())?;
            page_idx += 1;
            page.setFillColorRgb(0.1, 0.1, 0.12)?;
            cur_y = 780.0;
        }
        if (line.len > 0) {
            page.drawText(50.0, cur_y, PdfFont.Helvetica, 11.0, line)?;
        }
        cur_y -= 16.0;
    }

    // Optional clickable external URI link annotation
    if (link_url.len > 0) {
        if (cur_y < 64.0) {
            page = doc.addPage(PageSize.a4())?;
            page_idx += 1;
            cur_y = 780.0;
        }
        cur_y -= 8.0;
        page.setFillColorRgb(0.06, 0.32, 0.78)?;
        page.drawText(50.0, cur_y, PdfFont.Helvetica, 11.0, link_url)?;
        doc.addLinkAnnotation(page_idx, 50.0, cur_y - 4.0, 480.0, 16.0, link_url)?;
    }

    return doc.build(allocator)?;
}

/// Validates that `pdf_bytes` is a structurally well-formed `%PDF-` document via `cap:doc`.
pub fn isValidSummaryPdf(pdf_bytes: []const u8): bool {
    return PdfInspector.isValidPdf(pdf_bytes);
}
