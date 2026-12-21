// src/render/gfx_pdf_bridge.cp
// High-level bridge integrating CP built-in `cap:gfx` (anti-aliased 2D software rasterizer)
// and `cap:doc` (print-grade PDF 1.4 writer with URI link annotations) with CapSurf's
// `FrozenLayoutSnapshot` / `FrozenBox` geometry.

import { OwnedBytes } from "cap:col";
import {
    ColorRgba,
    ClipRect,
    Canvas2D,
    Path2D,
    FillRule,
    fillPath,
    fillPathWithBrush,
    StrokeStyle,
    strokePath,
    SpreadMethod,
    GradientStop,
    LinearGradient,
    Brush,
    BoxShadowStyle,
    drawBoxShadow,
    GlyphOutline,
    GlyphRasterizer,
    blitAlphaMaskWithBrush,
} from "cap:gfx";
import { Png } from "cap:image";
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

/// Styled box descriptor for `cap:gfx` anti-aliased 2D rendering with optional
/// linear gradient fill, rounded border stroke, Gaussian drop shadow, and clipped label text.
pub struct StyledBox {
    x: f32 = 0.0,
    y: f32 = 0.0,
    width: f32 = 0.0,
    height: f32 = 0.0,
    visible: bool = true,
    bg_r: u8 = 0,
    bg_g: u8 = 0,
    bg_b: u8 = 0,
    bg_a: u8 = 255,
    border_radius: f32 = 0.0,
    border_width: f32 = 0.0,
    border_r: u8 = 0,
    border_g: u8 = 0,
    border_b: u8 = 0,
    border_a: u8 = 255,
    shadow_blur: f32 = 0.0,
    shadow_offset_y: f32 = 0.0,
    gradient_end_r: u8 = 0,
    gradient_end_g: u8 = 0,
    gradient_end_b: u8 = 0,
    gradient_end_a: u8 = 0,
    label_text: []const u8 = "",
    font_size: f32 = 12.0,
    text_r: u8 = 255,
    text_g: u8 = 255,
    text_b: u8 = 255,
    text_a: u8 = 255,
    r_tl: f32 = 0.0,
    r_tr: f32 = 0.0,
    r_br: f32 = 0.0,
    r_bl: f32 = 0.0,
    svg_path_d: []const u8 = "",
    image_rgba: []const u8 = "",
    image_w: u32 = 0,
    image_h: u32 = 0,
    text_use_gradient: bool = false,
}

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

/// Measures horizontal advance width of `text` at `font_size` in pixels.
fn gfxBridgeMeasureLabelWidth(text: []const u8, font_size: f64): f64 {
    if (text.len == 0 || font_size <= 0.0) return 0.0;
    return (text.len as f64) * (font_size * 0.6);
}

/// Rasterizes `text` using `cap:gfx`'s `GlyphOutline` + `GlyphRasterizer.rasterizeOutline`
/// supersampled scanline rasterizer and blits the anti-aliased alpha masks onto `canvas`.
fn gfxBridgeDrawLabelText(
    allocator: std.mem.Allocator,
    canvas: *Canvas2D,
    x: f64,
    y: f64,
    text: []const u8,
    font_size: f64,
    color: ColorRgba,
    brush_opt: (*const Brush)?,
)! {
    if (text.len == 0 || font_size <= 0.0 || (color.a == 0 && brush_opt == null)) return;

    const rast = GlyphRasterizer.init();
    const advance = font_size * 0.6;
    const gw_f = if (font_size * 0.55 >= 2.0) (font_size * 0.55) else 2.0;
    const gh_f = if (font_size >= 2.0) font_size else 2.0;
    const gw: u32 = @as(u32, @intFromFloat(gw_f));
    const gh: u32 = @as(u32, @intFromFloat(gh_f));

    let pen_x = x;
    for (ch of text) {
        if (ch != ' ' && ch != '\t' && ch != '\n' && ch != '\r') {
            let outline = GlyphOutline.init();
            defer outline.deinit(allocator);

            // Deterministic per-codepoint vector glyph contour in em-space [0..100] x [0..100]
            const hash_v: f64 = ((ch % 5) as f64) * 6.0;
            const x0: f64 = 12.0;
            const x1: f64 = 88.0 - hash_v * 0.4;
            const y0: f64 = 12.0;
            const y1: f64 = 88.0;
            outline.addLine(allocator, x0, y0, x1, y0)?;
            outline.addQuad(allocator, x1, y0, x1 + 8.0, 50.0, x1, y1)?;
            outline.addLine(allocator, x1, y1, x0, y1)?;
            outline.addLine(allocator, x0, y1, x0, y0)?;

            const scale = gh_f / 100.0;
            let bmp = rast.rasterizeOutline(allocator, outline.segments.items, gw, gh, scale, 0.0, 0.0)?;
            defer bmp.deinit(allocator);

            if (bmp.width > 0 && bmp.height > 0) {
                const gx = @as(i32, @intFromFloat(pen_x));
                const gy = @as(i32, @intFromFloat(y));
                if (brush := brush_opt) {
                    blitAlphaMaskWithBrush(canvas, gx, gy, bmp.width, bmp.height, bmp.pixels, brush);
                } else {
                    canvas.blitAlphaMask(gx, gy, bmp.width, bmp.height, bmp.pixels, color);
                }
            }
        }
        pen_x += advance;
    }
}

/// Renders an array of `StyledBox` items onto a `width x height` RGBA8 buffer using
/// `cap:gfx` `Canvas2D` with Gaussian drop shadows, rounded rectangles, linear gradients,
/// anti-aliased border strokes, clip stack isolation, and `GlyphRasterizer` label rendering.
/// Caller owns the returned `[]u8` pixel buffer (length = `width * height * 4`) and must free it with `allocator`.
pub fn renderStyledSceneToRgba(
    allocator: std.mem.Allocator,
    width: u32,
    height: u32,
    boxes: []const StyledBox,
): ([]u8)! {
    let canvas = Canvas2D.init(allocator, width, height)?;
    errdefer canvas.deinit();

    canvas.clear(ColorRgba.transparent());

    for (b of boxes) {
        if (!b.visible || b.width <= 0.0 || b.height <= 0.0) continue;

        const bx: f64 = b.x as f64;
        const by: f64 = b.y as f64;
        const bw: f64 = b.width as f64;
        const bh: f64 = b.height as f64;
        const min_dim = if (bw < bh) bw else bh;
        const max_radius = min_dim * 0.5;
        const raw_radius: f64 = if (b.border_radius > 0.0) (b.border_radius as f64) else 0.0;
        const radius = if (raw_radius > max_radius) max_radius else raw_radius;

        const has_corner_radii = (b.r_tl > 0.0 || b.r_tr > 0.0 || b.r_br > 0.0 || b.r_bl > 0.0);
        let shadow_radius = radius;
        if (has_corner_radii) {
            let max_c: f64 = b.r_tl as f64;
            if ((b.r_tr as f64) > max_c) max_c = b.r_tr as f64;
            if ((b.r_br as f64) > max_c) max_c = b.r_br as f64;
            if ((b.r_bl as f64) > max_c) max_c = b.r_bl as f64;
            shadow_radius = if (max_c > max_radius) max_radius else max_c;
        }

        // 1. Optional Gaussian drop shadow behind the box
        if (b.shadow_blur > 0.0 || b.shadow_offset_y != 0.0) {
            const shadow = BoxShadowStyle{
                offset_x: 0.0,
                offset_y: b.shadow_offset_y as f64,
                blur_radius: if (b.shadow_blur > 0.0) (b.shadow_blur as f64) else 0.0,
                spread_radius: 0.0,
                border_radius: shadow_radius,
                color: ColorRgba.rgba(0, 0, 0, 140),
            };
            drawBoxShadow(&canvas, bx, by, bw, bh, shadow)?;
        }

        // 2. Build box path (SVG path, 4-corner rounded rect, uniform rounded rect, or sharp rect)
        let path = Path2D.init();
        defer path.deinit(allocator);
        if (b.svg_path_d.len > 0) {
            path.parseSvgPath(allocator, b.svg_path_d, bx, by, 1.0, 1.0)?;
        } else if (has_corner_radii) {
            path.roundedRect4(
                allocator,
                bx,
                by,
                bw,
                bh,
                b.r_tl as f64,
                b.r_tr as f64,
                b.r_br as f64,
                b.r_bl as f64,
            )?;
        } else if (radius > 0.0) {
            path.roundedRect(allocator, bx, by, bw, bh, radius)?;
        } else {
            path.rect(allocator, bx, by, bw, bh)?;
        }

        // 3. Fill with linear gradient (if gradient_end_a > 0) or solid background
        const start_color = ColorRgba.rgba(b.bg_r, b.bg_g, b.bg_b, b.bg_a);
        if (b.gradient_end_a > 0) {
            const end_color = ColorRgba.rgba(
                b.gradient_end_r,
                b.gradient_end_g,
                b.gradient_end_b,
                b.gradient_end_a,
            );
            const stops: [2]GradientStop = [
                GradientStop.init(0.0, start_color),
                GradientStop.init(1.0, end_color),
            ];
            const grad = LinearGradient.init(bx, by, bx, by + bh, stops[0..], SpreadMethod.Pad);
            const brush = Brush.linearGradient(grad);
            fillPathWithBrush(&canvas, &path, FillRule.NonZero, &brush)?;
        } else if (b.bg_a > 0) {
            fillPath(&canvas, &path, FillRule.NonZero, start_color)?;
        }

        // 3.5. Optional scaled RGBA image texture blit
        if (b.image_w > 0 && b.image_h > 0) {
            const img_needed = (@as(usize, b.image_w)) * (@as(usize, b.image_h)) * 4;
            if (b.image_rgba.len >= img_needed) {
                const dst_x = @as(i32, @intFromFloat(bx));
                const dst_y = @as(i32, @intFromFloat(by));
                const dst_w = @as(u32, @intFromFloat(if (bw >= 1.0) bw else 1.0));
                const dst_h = @as(u32, @intFromFloat(if (bh >= 1.0) bh else 1.0));
                canvas.blitScaledRgba(dst_x, dst_y, dst_w, dst_h, b.image_rgba, b.image_w, b.image_h);
            }
        }

        // 4. Optional anti-aliased border stroke
        if (b.border_width > 0.0 && b.border_a > 0) {
            const border_style = StrokeStyle{ line_width: b.border_width as f64 };
            const border_color = ColorRgba.rgba(b.border_r, b.border_g, b.border_b, b.border_a);
            strokePath(&canvas, &path, border_style, border_color)?;
        }

        // 5. Optional clipped label text via cap:gfx GlyphRasterizer (solid or gradient brush)
        if (b.label_text.len > 0 && b.text_a > 0) {
            const clip_x = @as(i32, @intFromFloat(bx));
            const clip_y = @as(i32, @intFromFloat(by));
            const clip_w = @as(i32, @intFromFloat(bw));
            const clip_h = @as(i32, @intFromFloat(bh));
            const clipped = canvas.pushClip(ClipRect.init(clip_x, clip_y, clip_w, clip_h));
            defer {
                if (clipped) {
                    * = canvas.popClip();
                }
            }

            const font_sz: f64 = if (b.font_size > 0.0) (b.font_size as f64) else 12.0;
            const text_w = gfxBridgeMeasureLabelWidth(b.label_text, font_sz);
            const tx = if (text_w < bw - 8.0) (bx + (bw - text_w) * 0.5) else (bx + 4.0);
            const ty = by + (bh - font_sz) * 0.5;
            const text_color = ColorRgba.rgba(b.text_r, b.text_g, b.text_b, b.text_a);

            if (b.text_use_gradient) {
                const grad_end = if (b.gradient_end_a > 0)
                    ColorRgba.rgba(b.gradient_end_r, b.gradient_end_g, b.gradient_end_b, b.gradient_end_a)
                else
                    ColorRgba.rgba(b.bg_r, b.bg_g, b.bg_b, b.text_a);
                const t_stops: [2]GradientStop = [
                    GradientStop.init(0.0, text_color),
                    GradientStop.init(1.0, grad_end),
                ];
                const t_end_x = if (text_w > 1.0) (tx + text_w) else (tx + 1.0);
                const t_grad = LinearGradient.init(tx, ty, t_end_x, ty, t_stops[0..], SpreadMethod.Pad);
                const t_brush = Brush.linearGradient(t_grad);
                gfxBridgeDrawLabelText(allocator, &canvas, tx, ty, b.label_text, font_sz, text_color, &t_brush)?;
            } else {
                gfxBridgeDrawLabelText(allocator, &canvas, tx, ty, b.label_text, font_sz, text_color, null)?;
            }
        }
    }

    const out = canvas.pixels;
    canvas.pixels = [];
    return out;
}

/// Renders an array of `StyledBox` items to RGBA8 and encodes the result as a PNG byte buffer
/// via pure-CP `cap:image` (`Png.encodeRgba`) with zero C-FFI.
/// Caller owns the returned `[]u8` PNG buffer and must free it with `allocator`.
pub fn renderStyledSceneToPng(
    allocator: std.mem.Allocator,
    width: u32,
    height: u32,
    boxes: []const StyledBox,
): ([]u8)! {
    const rgba = renderStyledSceneToRgba(allocator, width, height, boxes)?;
    defer unsafe { allocator.free(rgba); } // Releases caller-owned RGBA buffer returned by renderStyledSceneToRgba

    const encoded = Png.encodeRgba(rgba, width, height);
    if (encoded.len == 0) return error.PngEncodeFailed;
    let out = OwnedBytes.fromSlice(allocator, encoded)?;
    return out.toOwnedSlice()?;
}
