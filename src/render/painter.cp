// src/render/painter.cp
// Thin public facade preserving 100% of CapSurf 2D Software Rasterizer & Screenshot API.
// Acyclic implementation submodules live under `src/render/paint/`.

import { Document } from "../dom/dom.cp";
import { ComputedStyle } from "../css/cascade.cp";
import { Rect } from "../layout/layout.cp";

import * as CanvasMod from "./paint/canvas.cp";
import * as SvgImagesMod from "./paint/svg_images.cp";
import * as TreeRenderMod from "./paint/tree_render.cp";

/// Exported types & structs (100% backward-compatible with all callers)
pub type Color = CanvasMod.Color;
pub type PaintStyle = CanvasMod.PaintStyle;
pub type ClipRect = CanvasMod.ClipRect;
pub type ResolvedClipShape = CanvasMod.ResolvedClipShape;
pub type CanvasBitmap = CanvasMod.CanvasBitmap;
pub type SelectionSpan = CanvasMod.SelectionSpan;
pub type FormControlValue = CanvasMod.FormControlValue;
pub type ScrollOffset = CanvasMod.ScrollOffset;
pub type ScreenshotOptions = CanvasMod.ScreenshotOptions;
pub type Canvas = CanvasMod.Canvas;

pub fn setCaptureBeyondViewport(enabled: bool) {
    CanvasMod.setCaptureBeyondViewport(enabled);
}

pub fn loadBgPngBytes(src: []const u8, out_buf: []u8): ([]const u8)? {
    return SvgImagesMod.loadBgPngBytes(src, out_buf);
}

pub fn renderDocumentToPng(
    allocator: std.mem.Allocator,
    doc: *const Document,
    styles: []const ComputedStyle,
    rects: []const Rect,
    opts: ScreenshotOptions,
): ([]u8)! {
    return TreeRenderMod.renderDocumentToPng(allocator, doc, styles, rects, opts);
}

pub fn renderDocumentToRgba(
    allocator: std.mem.Allocator,
    doc: *const Document,
    styles: []const ComputedStyle,
    rects: []const Rect,
    opts: ScreenshotOptions,
): ([]u8)! {
    return TreeRenderMod.renderDocumentToRgba(allocator, doc, styles, rects, opts);
}

pub fn encodeRgbaRectToPng(
    allocator: std.mem.Allocator,
    rgba: []const u8,
    full_w: u32,
    full_h: u32,
    clip_x: i32,
    clip_y: i32,
    clip_w: u32,
    clip_h: u32,
    compress_level: u8,
): ([]u8)! {
    return TreeRenderMod.encodeRgbaRectToPng(allocator, rgba, full_w, full_h, clip_x, clip_y, clip_w, clip_h, compress_level);
}

pub fn encodeCanvasToPngWithLevel(
    allocator: std.mem.Allocator,
    canvas: *const Canvas,
    compress_level: u8,
): ([]u8)! {
    return TreeRenderMod.encodeCanvasToPngWithLevel(allocator, canvas, compress_level);
}

pub fn scaleRgbaBuffer(
    allocator: std.mem.Allocator,
    src: []const u8,
    src_w: u32,
    src_h: u32,
    dst_w: u32,
    dst_h: u32,
): ([]u8)! {
    return TreeRenderMod.scaleRgbaBuffer(allocator, src, src_w, src_h, dst_w, dst_h);
}
