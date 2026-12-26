// src/js/impl/canvas2d/c2d_core_helpers.cp
// Canvas 2D global class IDs, __capsurf_* native helpers, matrix/font/CSS-length & CSS Color 4 parsers.

import { OwnedBytes } from "cap:col";
import { CssColor } from "cap:css";
import {
    Canvas2D as GfxCanvas2D,
    ColorRgba as GfxColorRgba,
    FillRule as GfxFillRule,
    StrokeStyle as GfxStrokeStyle,
    Path2D as GfxPath2D,
    PathCmdKind,
    fillPath,
    strokePath,
} from "cap:gfx";
import { PngCodec } from "../../../render/png.cp";
import {
    JSContext,
    JSValue,
    JS_TAG_OBJECT,
    JS_TAG_STRING,
    JS_TAG_INT,
    JS_TAG_FLOAT64,
    JS_NewObject,
    JS_NewArray,
    JS_IsFunction,
    JS_GetGlobalObject,
    JS_GetPropertyStr,
    JS_SetPropertyStr,
    JS_GetPropertyUint32,
    JS_SetPropertyUint32,
    JS_Call,
    JS_CallConstructor,
    JS_ToCStringLen2,
    JS_FreeCString,
    JS_ToInt32,
    JS_ToFloat64,
    JS_GetArrayBuffer,
    JS_GetTypedArrayBuffer,
    JS_GetException,
    JS_FreeValue,
    JS_DupValue,
    jsInt,
    jsFloat,
    jsToBool,
    jsNull,
    jsUndefined,
    jsNewString,
    jsIsException,
    jsIsUndefined,
    jsIsNull,
    defineMethod,
} from "../../qjs_engine.cp";
import { webidlThrowTypeError, webidlExtractBytes } from "../../webidl_runtime.cp";

// ---------------------------------------------------------------------------
// Global Class IDs
// ---------------------------------------------------------------------------

pub let g_image_data_class_id: u32 = 0;

pub let g_image_bitmap_class_id: u32 = 0;

pub let g_image_bitmap_rendering_ctx_class_id: u32 = 0;

pub let g_text_metrics_class_id: u32 = 0;

pub let g_canvas_gradient_class_id: u32 = 0;

pub let g_canvas_pattern_class_id: u32 = 0;

pub let g_path2d_class_id: u32 = 0;

pub let g_ctx2d_class_id: u32 = 0;

pub let g_offscreen_canvas_class_id: u32 = 0;

pub let g_offscreen_canvas_sentinel: u8 = 0;


// ---------------------------------------------------------------------------
// Existing __capsurf_* Canvas2D Helpers (preserved for dom_binding.cp)
// ---------------------------------------------------------------------------

@c fn qjs_canvas2d_parse_color(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsNull();
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, unsafe { argv[0] }, 0);
    if (ptr == null) return jsNull();
    defer JS_FreeCString(ctx, ptr);
    const s = std.mem.trim(u8, unsafe { ptr.?[0..len] }, " \t\r\n");
    if (s.len == 0) return jsNull();

    if (c := CssColor.parse(s)) {
        const arr = JS_NewArray(ctx);
        * = JS_SetPropertyUint32(ctx, arr, 0, jsInt(@as(i32, c.r)));
        * = JS_SetPropertyUint32(ctx, arr, 1, jsInt(@as(i32, c.g)));
        * = JS_SetPropertyUint32(ctx, arr, 2, jsInt(@as(i32, c.b)));
        * = JS_SetPropertyUint32(ctx, arr, 3, jsFloat(@as(f64, c.a) / 255.0));
        return arr;
    }
    return jsNull();
}


pub @c fn qjs_canvas2d_encode_png_data_url(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 3) return jsNewString(ctx, "data:image/png;base64,");
    let w_i: i32 = 0;
    let h_i: i32 = 0;
    * = JS_ToInt32(ctx, &w_i, unsafe { argv[0] });
    * = JS_ToInt32(ctx, &h_i, unsafe { argv[1] });
    if (w_i <= 0 || h_i <= 0) return jsNewString(ctx, "data:image/png;base64,");

    const alloc = std.heap.c_allocator;
    const raw = webidlExtractBytes(ctx, unsafe { argv[2] }, alloc) orelse return jsNewString(ctx, "data:image/png;base64,");
    defer unsafe { alloc.free(raw); }

    const png_bytes = PngCodec.encodeRgbaWithLevel(raw, @intCast(w_i), @intCast(h_i), 1);
    if (png_bytes.len == 0) return jsNewString(ctx, "data:image/png;base64,");

    const prefix = "data:image/png;base64,";
    const enc_len = std.base64.standard.Encoder.calcSize(png_bytes.len);
    let b64_buf = unsafe { alloc.alloc(u8, prefix.len + enc_len) } catch return jsNewString(ctx, "data:image/png;base64,");
    defer unsafe { alloc.free(b64_buf); }
    @memcpy(b64_buf[0..prefix.len], prefix);
    * = std.base64.standard.Encoder.encode(b64_buf[prefix.len..], png_bytes);
    return jsNewString(ctx, b64_buf);
}


fn pushPathOp(ctx: *JSContext, arr: JSValue, idx: u32, op_name: [*c]const u8, args: []const f64) {
    const obj = JS_NewObject(ctx);
    unsafe { * = JS_SetPropertyStr(ctx, obj, "op", jsNewString(ctx, std.mem.span(op_name))); }
    const a_arr = JS_NewArray(ctx);
    let ai: u32 = 0;
    while (@as(usize, ai) < args.len) : (ai += 1) {
        * = JS_SetPropertyUint32(ctx, a_arr, ai, jsFloat(args[@as(usize, ai)]));
    }
    unsafe { * = JS_SetPropertyStr(ctx, obj, "args", a_arr); }
    * = JS_SetPropertyUint32(ctx, arr, idx, obj);
}


@c fn qjs_canvas2d_parse_svg_path(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const arr = JS_NewArray(ctx);
    if (argc < 1) return arr;
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, unsafe { argv[0] }, 0);
    if (ptr == null) return arr;
    defer JS_FreeCString(ctx, ptr);
    const d = unsafe { ptr.?[0..len] };
    if (d.len == 0) return arr;

    const alloc = std.heap.c_allocator;
    let path = GfxPath2D.init();
    defer path.deinit(alloc);
    path.parseSvgPath(alloc, d, 0.0, 0.0, 1.0, 1.0) catch return arr;

    let out_idx: u32 = 0;
    for (cmd of path.cmds.items) {
        switch (cmd.kind) {
            PathCmdKind.MoveTo => {
                const args: [2]f64 = [cmd.x1, cmd.y1];
                pushPathOp(ctx, arr, out_idx, "moveTo", args[0..]);
                out_idx += 1;
            },
            PathCmdKind.LineTo => {
                const args: [2]f64 = [cmd.x1, cmd.y1];
                pushPathOp(ctx, arr, out_idx, "lineTo", args[0..]);
                out_idx += 1;
            },
            PathCmdKind.QuadTo => {
                const args: [4]f64 = [cmd.x1, cmd.y1, cmd.x2, cmd.y2];
                pushPathOp(ctx, arr, out_idx, "quadraticCurveTo", args[0..]);
                out_idx += 1;
            },
            PathCmdKind.CubicTo => {
                const args: [6]f64 = [cmd.x1, cmd.y1, cmd.x2, cmd.y2, cmd.x3, cmd.y3];
                pushPathOp(ctx, arr, out_idx, "bezierCurveTo", args[0..]);
                out_idx += 1;
            },
            PathCmdKind.Close => {
                let empty: [0]f64 = [];
                pushPathOp(ctx, arr, out_idx, "closePath", empty[0..0]);
                out_idx += 1;
            },
        }
    }
    return arr;
}


pub fn readPropF64(ctx: *JSContext, obj: JSValue, prop: [*c]const u8, fallback: f64): f64 {
    const v = unsafe { JS_GetPropertyStr(ctx, obj, prop) };
    defer JS_FreeValue(ctx, v);
    if (jsIsUndefined(v) || jsIsNull(v)) return fallback;
    let res: f64 = fallback;
    if (JS_ToFloat64(ctx, &res, v) < 0) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
        return fallback;
    }
    if (!std.math.isFinite(res)) return fallback;
    return res;
}


fn readElemF64(ctx: *JSContext, arr: JSValue, idx: u32, fallback: f64): f64 {
    const v = JS_GetPropertyUint32(ctx, arr, idx);
    defer JS_FreeValue(ctx, v);
    if (jsIsUndefined(v) || jsIsNull(v)) return fallback;
    let res: f64 = fallback;
    if (JS_ToFloat64(ctx, &res, v) < 0) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
        return fallback;
    }
    if (!std.math.isFinite(res)) return fallback;
    return res;
}


pub fn txX(m: [6]f64, x: f64, y: f64): f64 {
    return m[0] * x + m[2] * y + m[4];
}


pub fn txY(m: [6]f64, x: f64, y: f64): f64 {
    return m[1] * x + m[3] * y + m[5];
}


fn appendJsOpsToPath2D(ctx: *JSContext, ops_val: JSValue, m: [6]f64, path: *GfxPath2D, alloc: std.mem.Allocator) {
    const len_v = unsafe { JS_GetPropertyStr(ctx, ops_val, "length") };
    defer JS_FreeValue(ctx, len_v);
    let len_i: i32 = 0;
    * = JS_ToInt32(ctx, &len_i, len_v);
    if (len_i <= 0) return;

    let i: u32 = 0;
    const count: u32 = @intCast(len_i);
    while (i < count) : (i += 1) {
        const item = JS_GetPropertyUint32(ctx, ops_val, i);
        defer JS_FreeValue(ctx, item);
        if (jsIsUndefined(item) || jsIsNull(item)) continue;

        const op_v = unsafe { JS_GetPropertyStr(ctx, item, "op") };
        defer JS_FreeValue(ctx, op_v);
        let op_len: usize = 0;
        const op_ptr = JS_ToCStringLen2(ctx, &op_len, op_v, 0);
        if (op_ptr == null) continue;
        defer JS_FreeCString(ctx, op_ptr);
        const op = unsafe { op_ptr.?[0..op_len] };

        const args_v = unsafe { JS_GetPropertyStr(ctx, item, "args") };
        defer JS_FreeValue(ctx, args_v);
        const has_args = !jsIsUndefined(args_v) && !jsIsNull(args_v);

        if (std.mem.eql(u8, op, "moveTo")) {
            const x = if (has_args) readElemF64(ctx, args_v, 0, 0.0) else readPropF64(ctx, item, "x", 0.0);
            const y = if (has_args) readElemF64(ctx, args_v, 1, 0.0) else readPropF64(ctx, item, "y", 0.0);
            path.moveTo(alloc, txX(m, x, y), txY(m, x, y)) catch {};
        } else if (std.mem.eql(u8, op, "lineTo")) {
            const x = if (has_args) readElemF64(ctx, args_v, 0, 0.0) else readPropF64(ctx, item, "x", 0.0);
            const y = if (has_args) readElemF64(ctx, args_v, 1, 0.0) else readPropF64(ctx, item, "y", 0.0);
            path.lineTo(alloc, txX(m, x, y), txY(m, x, y)) catch {};
        } else if (std.mem.eql(u8, op, "closePath")) {
            path.closePath(alloc) catch {};
        } else if (std.mem.eql(u8, op, "rect")) {
            const x = if (has_args) readElemF64(ctx, args_v, 0, 0.0) else readPropF64(ctx, item, "x", 0.0);
            const y = if (has_args) readElemF64(ctx, args_v, 1, 0.0) else readPropF64(ctx, item, "y", 0.0);
            const w = if (has_args) readElemF64(ctx, args_v, 2, 0.0) else readPropF64(ctx, item, "w", 0.0);
            const h = if (has_args) readElemF64(ctx, args_v, 3, 0.0) else readPropF64(ctx, item, "h", 0.0);
            path.moveTo(alloc, txX(m, x, y), txY(m, x, y)) catch {};
            path.lineTo(alloc, txX(m, x + w, y), txY(m, x + w, y)) catch {};
            path.lineTo(alloc, txX(m, x + w, y + h), txY(m, x + w, y + h)) catch {};
            path.lineTo(alloc, txX(m, x, y + h), txY(m, x, y + h)) catch {};
            path.closePath(alloc) catch {};
        } else if (std.mem.eql(u8, op, "quadraticCurveTo") && has_args) {
            const cpx = readElemF64(ctx, args_v, 0, 0.0);
            const cpy = readElemF64(ctx, args_v, 1, 0.0);
            const x = readElemF64(ctx, args_v, 2, 0.0);
            const y = readElemF64(ctx, args_v, 3, 0.0);
            path.quadTo(alloc, txX(m, cpx, cpy), txY(m, cpx, cpy), txX(m, x, y), txY(m, x, y)) catch {};
        } else if (std.mem.eql(u8, op, "bezierCurveTo") && has_args) {
            const cp1x = readElemF64(ctx, args_v, 0, 0.0);
            const cp1y = readElemF64(ctx, args_v, 1, 0.0);
            const cp2x = readElemF64(ctx, args_v, 2, 0.0);
            const cp2y = readElemF64(ctx, args_v, 3, 0.0);
            const x = readElemF64(ctx, args_v, 4, 0.0);
            const y = readElemF64(ctx, args_v, 5, 0.0);
            path.cubicTo(alloc, txX(m, cp1x, cp1y), txY(m, cp1x, cp1y), txX(m, cp2x, cp2y), txY(m, cp2x, cp2y), txX(m, x, y), txY(m, x, y)) catch {};
        } else if (std.mem.eql(u8, op, "arc")) {
            const cx = if (has_args) readElemF64(ctx, args_v, 0, 0.0) else readPropF64(ctx, item, "x", 0.0);
            const cy = if (has_args) readElemF64(ctx, args_v, 1, 0.0) else readPropF64(ctx, item, "y", 0.0);
            const r = if (has_args) readElemF64(ctx, args_v, 2, 0.0) else readPropF64(ctx, item, "r", 0.0);
            if (r > 0.0) {
                const segs: usize = 32;
                let si: usize = 0;
                while (si <= segs) : (si += 1) {
                    const ang = (@as(f64, @floatFromInt(si)) / @as(f64, @floatFromInt(segs))) * 6.283185307179586;
                    const px = cx + r * @cos(ang);
                    const py = cy + r * @sin(ang);
                    if (si == 0) {
                        path.moveTo(alloc, txX(m, px, py), txY(m, px, py)) catch {};
                    } else {
                        path.lineTo(alloc, txX(m, px, py), txY(m, px, py)) catch {};
                    }
                }
                path.closePath(alloc) catch {};
            }
        } else if (std.mem.eql(u8, op, "addPath")) {
            const sub_ops = unsafe { JS_GetPropertyStr(ctx, item, "pathOps") };
            defer JS_FreeValue(ctx, sub_ops);
            if (!jsIsUndefined(sub_ops) && !jsIsNull(sub_ops)) {
                appendJsOpsToPath2D(ctx, sub_ops, m, path, alloc);
            }
        }
    }
}


fn readMatrix6(ctx: *JSContext, m_val: JSValue): [6]f64 {
    const ident: [6]f64 = [1.0, 0.0, 0.0, 1.0, 0.0, 0.0];
    if (jsIsUndefined(m_val) || jsIsNull(m_val)) return ident;
    const out: [6]f64 = [
        readElemF64(ctx, m_val, 0, 1.0),
        readElemF64(ctx, m_val, 1, 0.0),
        readElemF64(ctx, m_val, 2, 0.0),
        readElemF64(ctx, m_val, 3, 1.0),
        readElemF64(ctx, m_val, 4, 0.0),
        readElemF64(ctx, m_val, 5, 0.0),
    ];
    return out;
}


fn computeClipBounds(ctx: *JSContext, clip_val: JSValue, bw: u32, bh: u32, ox: *i32, oy: *i32, ow: *i32, oh: *i32) {
    if (!jsIsUndefined(clip_val) && !jsIsNull(clip_val)) {
        const cx0 = @as(i32, @intFromFloat(@floor(readPropF64(ctx, clip_val, "x0", 0.0))));
        const cy0 = @as(i32, @intFromFloat(@floor(readPropF64(ctx, clip_val, "y0", 0.0))));
        const cx1 = @as(i32, @intFromFloat(@ceil(readPropF64(ctx, clip_val, "x1", @floatFromInt(bw)))));
        const cy1 = @as(i32, @intFromFloat(@ceil(readPropF64(ctx, clip_val, "y1", @floatFromInt(bh)))));
        const nx0 = @max(0, cx0);
        const ny0 = @max(0, cy0);
        const nx1 = @min(@as(i32, @intCast(bw)), cx1);
        const ny1 = @min(@as(i32, @intCast(bh)), cy1);
        ox.* = nx0;
        oy.* = ny0;
        ow.* = @max(0, nx1 - nx0);
        oh.* = @max(0, ny1 - ny0);
    } else {
        ox.* = 0;
        oy.* = 0;
        ow.* = @intCast(bw);
        oh.* = @intCast(bh);
    }
}


fn extractBitmapSlice(ctx: *JSContext, bitmap_val: JSValue, bw: u32, bh: u32, out_view_ab: *JSValue): ([]u8)? {
    let offset: usize = 0;
    let byte_len: usize = 0;
    let bpe: usize = 0;
    const view_ab = JS_GetTypedArrayBuffer(ctx, bitmap_val, &offset, &byte_len, &bpe);
    if (jsIsException(view_ab)) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
        return null;
    }
    let full_len: usize = 0;
    const full_ptr_opt = JS_GetArrayBuffer(ctx, &full_len, view_ab);
    if (full_ptr_opt == null || offset + byte_len > full_len || byte_len < @as(usize, bw) * @as(usize, bh) * 4) {
        JS_FreeValue(ctx, view_ab);
        return null;
    }
    out_view_ab.* = view_ab;
    return unsafe { full_ptr_opt.?[offset .. offset + byte_len] };
}


@c fn qjs_canvas2d_fill_ops(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 11) return jsUndefined();
    let bw_i: i32 = 0;
    let bh_i: i32 = 0;
    let r_i: i32 = 0;
    let g_i: i32 = 0;
    let b_i: i32 = 0;
    let a_i: i32 = 255;
    let eo_i: i32 = 0;
    * = JS_ToInt32(ctx, &bw_i, unsafe { argv[1] });
    * = JS_ToInt32(ctx, &bh_i, unsafe { argv[2] });
    * = JS_ToInt32(ctx, &r_i, unsafe { argv[5] });
    * = JS_ToInt32(ctx, &g_i, unsafe { argv[6] });
    * = JS_ToInt32(ctx, &b_i, unsafe { argv[7] });
    * = JS_ToInt32(ctx, &a_i, unsafe { argv[8] });
    * = JS_ToInt32(ctx, &eo_i, unsafe { argv[9] });
    if (bw_i <= 0 || bh_i <= 0) return jsUndefined();

    let view_ab = jsUndefined();
    const pix = extractBitmapSlice(ctx, unsafe { argv[0] }, @intCast(bw_i), @intCast(bh_i), &view_ab) orelse return jsUndefined();
    defer JS_FreeValue(ctx, view_ab);
    const alloc = std.heap.c_allocator;
    let canvas_ptr = unsafe { alloc.create(GfxCanvas2D) } catch return jsUndefined();
    defer unsafe { alloc.destroy(canvas_ptr); }
    canvas_ptr.* = GfxCanvas2D{
        allocator: alloc,
        width: @intCast(bw_i),
        height: @intCast(bh_i),
        pixels: pix,
    };
    let cx0: i32 = 0;
    let cy0: i32 = 0;
    let cw: i32 = bw_i;
    let ch: i32 = bh_i;
    computeClipBounds(ctx, unsafe { argv[10] }, @intCast(bw_i), @intCast(bh_i), &cx0, &cy0, &cw, &ch);
    canvas_ptr.setClip(cx0, cy0, cw, ch);

    let path = GfxPath2D.init();
    defer path.deinit(alloc);
    appendJsOpsToPath2D(ctx, unsafe { argv[3] }, readMatrix6(ctx, unsafe { argv[4] }), &path, alloc);

    const col = GfxColorRgba.rgba(@intCast(@max(0, @min(255, r_i))), @intCast(@max(0, @min(255, g_i))), @intCast(@max(0, @min(255, b_i))), @intCast(@max(0, @min(255, a_i))));
    const rule = if (eo_i != 0) GfxFillRule.EvenOdd else GfxFillRule.NonZero;
    fillPath(canvas_ptr, &path, rule, col) catch {};
    return jsUndefined();
}


@c fn qjs_canvas2d_stroke_ops(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 11) return jsUndefined();
    let bw_i: i32 = 0;
    let bh_i: i32 = 0;
    let r_i: i32 = 0;
    let g_i: i32 = 0;
    let b_i: i32 = 0;
    let a_i: i32 = 255;
    let lw: f64 = 1.0;
    * = JS_ToInt32(ctx, &bw_i, unsafe { argv[1] });
    * = JS_ToInt32(ctx, &bh_i, unsafe { argv[2] });
    * = JS_ToInt32(ctx, &r_i, unsafe { argv[5] });
    * = JS_ToInt32(ctx, &g_i, unsafe { argv[6] });
    * = JS_ToInt32(ctx, &b_i, unsafe { argv[7] });
    * = JS_ToInt32(ctx, &a_i, unsafe { argv[8] });
    * = JS_ToFloat64(ctx, &lw, unsafe { argv[9] });
    if (bw_i <= 0 || bh_i <= 0) return jsUndefined();

    let view_ab = jsUndefined();
    const pix = extractBitmapSlice(ctx, unsafe { argv[0] }, @intCast(bw_i), @intCast(bh_i), &view_ab) orelse return jsUndefined();
    defer JS_FreeValue(ctx, view_ab);
    const alloc = std.heap.c_allocator;
    let canvas_ptr = unsafe { alloc.create(GfxCanvas2D) } catch return jsUndefined();
    defer unsafe { alloc.destroy(canvas_ptr); }
    canvas_ptr.* = GfxCanvas2D{
        allocator: alloc,
        width: @intCast(bw_i),
        height: @intCast(bh_i),
        pixels: pix,
    };
    let cx0: i32 = 0;
    let cy0: i32 = 0;
    let cw: i32 = bw_i;
    let ch: i32 = bh_i;
    computeClipBounds(ctx, unsafe { argv[10] }, @intCast(bw_i), @intCast(bh_i), &cx0, &cy0, &cw, &ch);
    canvas_ptr.setClip(cx0, cy0, cw, ch);

    let path = GfxPath2D.init();
    defer path.deinit(alloc);
    appendJsOpsToPath2D(ctx, unsafe { argv[3] }, readMatrix6(ctx, unsafe { argv[4] }), &path, alloc);

    const col = GfxColorRgba.rgba(@intCast(@max(0, @min(255, r_i))), @intCast(@max(0, @min(255, g_i))), @intCast(@max(0, @min(255, b_i))), @intCast(@max(0, @min(255, a_i))));
    const style = GfxStrokeStyle.init(@max(1.0, lw));
    strokePath(canvas_ptr, &path, style, col) catch {};
    return jsUndefined();
}


pub fn registerCanvas2dHelpers(ctx: *JSContext, global_obj: JSValue) {
    defineMethod(ctx, global_obj, "__capsurf_css_parse_rgba", qjs_canvas2d_parse_color, 1);
    defineMethod(ctx, global_obj, "__capsurf_encode_png_data_url", qjs_canvas2d_encode_png_data_url, 3);
    defineMethod(ctx, global_obj, "__capsurf_parse_svg_path", qjs_canvas2d_parse_svg_path, 1);
    defineMethod(ctx, global_obj, "__capsurf_canvas_fill_ops", qjs_canvas2d_fill_ops, 11);
    defineMethod(ctx, global_obj, "__capsurf_canvas_stroke_ops", qjs_canvas2d_stroke_ops, 11);
}


// ---------------------------------------------------------------------------
// Shared Native Helpers for Canvas2D Classes
// ---------------------------------------------------------------------------

pub fn getArg(argc: i32, argv: [*]const JSValue!, idx: i32): JSValue {
    if (idx < argc) return unsafe { argv[usize(idx)] };
    return jsUndefined();
}


fn clearPendingException(ctx: *JSContext) {
    const exc = JS_GetException(ctx);
    JS_FreeValue(ctx, exc);
}


pub fn toNumberF64(ctx: *JSContext, val: JSValue, fallback: f64): f64 {
    let res: f64 = fallback;
    if (JS_ToFloat64(ctx, &res, val) < 0) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return fallback;
    }
    return res;
}


pub fn toFiniteF64(ctx: *JSContext, val: JSValue, ok: *bool): f64 {
    let res: f64 = 0.0;
    if (JS_ToFloat64(ctx, &res, val) < 0) {
        ok.* = false;
        return 0.0;
    }
    if (!std.math.isFinite(res)) {
        ok.* = false;
        return 0.0;
    }
    ok.* = true;
    return res;
}


pub fn toU32Trunc(val: f64): u32 {
    if (!std.math.isFinite(val) || val == 0.0) return 0;
    const t = @trunc(val);
    if (t < 0.0) {
        const m = @mod(t, 4294967296.0);
        const pos = if (m < 0.0) m + 4294967296.0 else m;
        return @intFromFloat(pos);
    }
    return @intFromFloat(@mod(t, 4294967296.0));
}


pub fn jsValToOwnedString(ctx: *JSContext, val: JSValue): ([]u8)? {
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (ptr == null) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return null;
    }
    defer JS_FreeCString(ctx, ptr);
    const slice = unsafe { ptr.?[0..len] };
    return unsafe { std.heap.c_allocator.dupe(u8, slice) } catch null;
}


pub fn dupeStr(s: []const u8): ([]u8)? {
    return unsafe { std.heap.c_allocator.dupe(u8, s) } catch null;
}


pub fn freeOwnedSlice(s: []u8) {
    if (s.len > 0) unsafe { std.heap.c_allocator.free(s); }
}


pub fn newUint8ClampedArray(ctx: *JSContext, byte_len: usize): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const ctor = unsafe { JS_GetPropertyStr(ctx, g, "Uint8ClampedArray") };
    defer JS_FreeValue(ctx, ctor);
    let len_arg = jsFloat(@floatFromInt(byte_len));
    return unsafe { JS_CallConstructor(ctx, ctor, 1, @ptrCast(&len_arg)) };
}


pub fn isInstanceOfGlobal(ctx: *JSContext, val: JSValue, ctor_name: [*c]const u8): bool {
    if (val.tag != JS_TAG_OBJECT) return false;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const ctor = unsafe { JS_GetPropertyStr(ctx, g, ctor_name) };
    defer JS_FreeValue(ctx, ctor);
    if (jsIsUndefined(ctor) || jsIsNull(ctor)) return false;
    const proto = unsafe { JS_GetPropertyStr(ctx, ctor, "prototype") };
    defer JS_FreeValue(ctx, proto);
    if (jsIsUndefined(proto) || jsIsNull(proto)) return false;
    // Check via JS_GetPropertyStr/Object.prototype.isPrototypeOf
    const is_proto_fn = unsafe { JS_GetPropertyStr(ctx, proto, "isPrototypeOf") };
    defer JS_FreeValue(ctx, is_proto_fn);
    if (jsIsUndefined(is_proto_fn) || jsIsNull(is_proto_fn)) return false;
    let arg = val;
    const res = unsafe { JS_Call(ctx, is_proto_fn, proto, 1, @ptrCast(&arg)) };
    defer JS_FreeValue(ctx, res);
    if (jsIsException(res)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return false;
    }
    return jsToBool(ctx, res);
}


pub fn formatCssRgba(r: u8, g: u8, b: u8, a_byte: u8): ([]u8)? {
    const alloc = std.heap.c_allocator;
    if (a_byte == 255) {
        return std.fmt.allocPrint(alloc, "#{x:0>2}{x:0>2}{x:0>2}", .{ r, g, b }) catch null;
    }
    if (a_byte == 0) {
        return std.fmt.allocPrint(alloc, "rgba({d}, {d}, {d}, 0)", .{ r, g, b }) catch null;
    }
    const a_f = @as(f64, @floatFromInt(a_byte)) / 255.0;
    const a2 = @round(a_f * 100.0) / 100.0;
    const back2 = @as(u8, @intFromFloat(@max(0.0, @min(255.0, @round(a2 * 255.0)))));
    if (back2 == a_byte) {
        return std.fmt.allocPrint(alloc, "rgba({d}, {d}, {d}, {d})", .{ r, g, b, a2 }) catch null;
    }
    const a3 = @round(a_f * 1000.0) / 1000.0;
    return std.fmt.allocPrint(alloc, "rgba({d}, {d}, {d}, {d})", .{ r, g, b, a3 }) catch null;
}


pub fn parseMatrix2DFromObject(ctx: *JSContext, obj: JSValue, out_m: *[6]f64): bool {
    if (obj.tag != JS_TAG_OBJECT) return false;
    let a: f64 = 1.0;
    let b: f64 = 0.0;
    let c: f64 = 0.0;
    let d: f64 = 1.0;
    let e: f64 = 0.0;
    let f: f64 = 0.0;

    const va = unsafe { JS_GetPropertyStr(ctx, obj, "a") };
    if (!jsIsUndefined(va)) {
        a = toNumberF64(ctx, va, 1.0);
        JS_FreeValue(ctx, va);
    } else {
        JS_FreeValue(ctx, va);
        a = readPropF64(ctx, obj, "m11", 1.0);
    }

    const vb = unsafe { JS_GetPropertyStr(ctx, obj, "b") };
    if (!jsIsUndefined(vb)) {
        b = toNumberF64(ctx, vb, 0.0);
        JS_FreeValue(ctx, vb);
    } else {
        JS_FreeValue(ctx, vb);
        b = readPropF64(ctx, obj, "m12", 0.0);
    }

    const vc = unsafe { JS_GetPropertyStr(ctx, obj, "c") };
    if (!jsIsUndefined(vc)) {
        c = toNumberF64(ctx, vc, 0.0);
        JS_FreeValue(ctx, vc);
    } else {
        JS_FreeValue(ctx, vc);
        c = readPropF64(ctx, obj, "m21", 0.0);
    }

    const vd = unsafe { JS_GetPropertyStr(ctx, obj, "d") };
    if (!jsIsUndefined(vd)) {
        d = toNumberF64(ctx, vd, 1.0);
        JS_FreeValue(ctx, vd);
    } else {
        JS_FreeValue(ctx, vd);
        d = readPropF64(ctx, obj, "m22", 1.0);
    }

    const ve = unsafe { JS_GetPropertyStr(ctx, obj, "e") };
    if (!jsIsUndefined(ve)) {
        e = toNumberF64(ctx, ve, 0.0);
        JS_FreeValue(ctx, ve);
    } else {
        JS_FreeValue(ctx, ve);
        e = readPropF64(ctx, obj, "m41", 0.0);
    }

    const vf = unsafe { JS_GetPropertyStr(ctx, obj, "f") };
    if (!jsIsUndefined(vf)) {
        f = toNumberF64(ctx, vf, 0.0);
        JS_FreeValue(ctx, vf);
    } else {
        JS_FreeValue(ctx, vf);
        f = readPropF64(ctx, obj, "m42", 0.0);
    }

    if (!std.math.isFinite(a) || !std.math.isFinite(b) || !std.math.isFinite(c) ||
        !std.math.isFinite(d) || !std.math.isFinite(e) || !std.math.isFinite(f)) {
        return false;
    }
    const res_m: [6]f64 = [a, b, c, d, e, f];
    out_m.* = res_m;
    return true;
}


pub fn mulMatrix2D(m1: [6]f64, m2: [6]f64): [6]f64 {
    const res_m: [6]f64 = [
        m1[0] * m2[0] + m1[2] * m2[1],
        m1[1] * m2[0] + m1[3] * m2[1],
        m1[0] * m2[2] + m1[2] * m2[3],
        m1[1] * m2[2] + m1[3] * m2[3],
        m1[0] * m2[4] + m1[2] * m2[5] + m1[4],
        m1[1] * m2[4] + m1[3] * m2[5] + m1[5],
    ];
    return res_m;
}


pub fn invertMatrix2D(m: [6]f64, out_inv: *[6]f64): bool {
    const det = m[0] * m[3] - m[1] * m[2];
    if (!std.math.isFinite(det) || @abs(det) < 1.0e-12) return false;
    const inv_det = 1.0 / det;
    const res_inv: [6]f64 = [
        m[3] * inv_det,
        -m[1] * inv_det,
        -m[2] * inv_det,
        m[0] * inv_det,
        (m[2] * m[5] - m[3] * m[4]) * inv_det,
        (m[1] * m[4] - m[0] * m[5]) * inv_det,
    ];
    out_inv.* = res_inv;
    return true;
}


fn checkDomMatrixPairConflict(ctx: *JSContext, obj: JSValue, k1: [*c]const u8, k2: [*c]const u8): bool {
    const v1 = unsafe { JS_GetPropertyStr(ctx, obj, k1) };
    defer JS_FreeValue(ctx, v1);
    const v2 = unsafe { JS_GetPropertyStr(ctx, obj, k2) };
    defer JS_FreeValue(ctx, v2);
    if (!jsIsUndefined(v1) && !jsIsUndefined(v2)) {
        const n1 = toNumberF64(ctx, v1, 0.0);
        const n2 = toNumberF64(ctx, v2, 0.0);
        if (std.math.isNan(n1) && std.math.isNan(n2)) return false;
        if (n1 != n2) return true;
    }
    return false;
}


pub fn hasDomMatrixInitConflict(ctx: *JSContext, obj: JSValue): bool {
    if (checkDomMatrixPairConflict(ctx, obj, "a", "m11")) return true;
    if (checkDomMatrixPairConflict(ctx, obj, "b", "m12")) return true;
    if (checkDomMatrixPairConflict(ctx, obj, "c", "m21")) return true;
    if (checkDomMatrixPairConflict(ctx, obj, "d", "m22")) return true;
    if (checkDomMatrixPairConflict(ctx, obj, "e", "m41")) return true;
    if (checkDomMatrixPairConflict(ctx, obj, "f", "m42")) return true;
    const is2d_v = unsafe { JS_GetPropertyStr(ctx, obj, "is2D") };
    defer JS_FreeValue(ctx, is2d_v);
    if (!jsIsUndefined(is2d_v) && !jsToBool(ctx, is2d_v)) return true;
    return false;
}


pub fn parseFontSizePx(font_str: []const u8): f64 {
    if (font_str.len == 0) return 10.0;
    let i: usize = 0;
    while (i + 2 < font_str.len) : (i += 1) {
        if (font_str[i] >= '0' && font_str[i] <= '9') {
            let j = i;
            let has_dot = false;
            while (j < font_str.len) : (j += 1) {
                const ch = font_str[j];
                if (ch >= '0' && ch <= '9') continue;
                if (ch == '.' && !has_dot) {
                    has_dot = true;
                    continue;
                }
                break;
            }
            if (j + 1 < font_str.len && font_str[j] == 'p' && font_str[j + 1] == 'x') {
                const num_str = font_str[i..j];
                return std.fmt.parseFloat(f64, num_str) catch 10.0;
            }
            i = j;
        }
    }
    return 10.0;
}


fn c2dIsSpace(ch: u8): bool {
    return ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r' || ch == '\x0c';
}


fn c2dIsValidCssLengthUnit(unit: []const u8): bool {
    return std.ascii.eqlIgnoreCase(unit, "px") ||
        std.ascii.eqlIgnoreCase(unit, "cm") ||
        std.ascii.eqlIgnoreCase(unit, "mm") ||
        std.ascii.eqlIgnoreCase(unit, "q") ||
        std.ascii.eqlIgnoreCase(unit, "in") ||
        std.ascii.eqlIgnoreCase(unit, "pc") ||
        std.ascii.eqlIgnoreCase(unit, "pt") ||
        std.ascii.eqlIgnoreCase(unit, "em") ||
        std.ascii.eqlIgnoreCase(unit, "ex") ||
        std.ascii.eqlIgnoreCase(unit, "cap") ||
        std.ascii.eqlIgnoreCase(unit, "ch") ||
        std.ascii.eqlIgnoreCase(unit, "ic") ||
        std.ascii.eqlIgnoreCase(unit, "rem") ||
        std.ascii.eqlIgnoreCase(unit, "lh") ||
        std.ascii.eqlIgnoreCase(unit, "rlh") ||
        std.ascii.eqlIgnoreCase(unit, "vw") ||
        std.ascii.eqlIgnoreCase(unit, "vh") ||
        std.ascii.eqlIgnoreCase(unit, "vi") ||
        std.ascii.eqlIgnoreCase(unit, "vb") ||
        std.ascii.eqlIgnoreCase(unit, "vmin") ||
        std.ascii.eqlIgnoreCase(unit, "vmax");
}


struct ParsedCssLength {
    value: f64;
    unit_start: usize;
}


fn c2dParseCssLengthRaw(s: []const u8): (ParsedCssLength)? {
    if (s.len == 0) return null;
    let i: usize = 0;
    if (s[i] == '+' || s[i] == '-') i += 1;
    let digits_before: usize = 0;
    while (i < s.len && s[i] >= '0' && s[i] <= '9') : (i += 1) {
        digits_before += 1;
    }
    let digits_after: usize = 0;
    if (i < s.len && s[i] == '.') {
        i += 1;
        while (i < s.len && s[i] >= '0' && s[i] <= '9') : (i += 1) {
            digits_after += 1;
        }
    }
    if (digits_before == 0 && digits_after == 0) return null;
    if (i < s.len && (s[i] == 'e' || s[i] == 'E')) {
        // Distinguish scientific notation (e.g. 1e2px) from 'em'/'ex' unit
        let exp_i = i + 1;
        if (exp_i < s.len && (s[exp_i] == '+' || s[exp_i] == '-')) exp_i += 1;
        let exp_digits: usize = 0;
        while (exp_i < s.len && s[exp_i] >= '0' && s[exp_i] <= '9') : (exp_i += 1) {
            exp_digits += 1;
        }
        if (exp_digits > 0) {
            i = exp_i;
        }
    }
    const num_slice = s[0..i];
    const val = std.fmt.parseFloat(f64, num_slice) catch return null;
    if (!std.math.isFinite(val)) return null;
    return ParsedCssLength{ value: val, unit_start: i };
}


pub fn parseAndNormalizeCssLength(raw: []const u8): ([]u8)? {
    const s = std.mem.trim(u8, raw, " \t\r\n");
    const parsed = c2dParseCssLengthRaw(s) orelse return null;
    const unit = s[parsed.unit_start..];
    if (unit.len == 0) {
        if (parsed.value == 0.0) return dupeStr("0px");
        return null;
    }
    if (!c2dIsValidCssLengthUnit(unit)) return null;
    const alloc = std.heap.c_allocator;
    let out = unsafe { alloc.alloc(u8, s.len) } catch return null;
    let k: usize = 0;
    while (k < parsed.unit_start) : (k += 1) {
        out[k] = s[k];
    }
    while (k < s.len) : (k += 1) {
        out[k] = std.ascii.toLower(s[k]);
    }
    return out;
}


pub fn resolveCssLengthPx(length_str: []const u8, font_size_px: f64, line_height_px: f64): f64 {
    const s = std.mem.trim(u8, length_str, " \t\r\n");
    const parsed = c2dParseCssLengthRaw(s) orelse return 0.0;
    const unit = s[parsed.unit_start..];
    const v = parsed.value;
    if (unit.len == 0 || std.ascii.eqlIgnoreCase(unit, "px")) return v;
    if (std.ascii.eqlIgnoreCase(unit, "in")) return v * 96.0;
    if (std.ascii.eqlIgnoreCase(unit, "cm")) return v * (96.0 / 2.54);
    if (std.ascii.eqlIgnoreCase(unit, "mm")) return v * (96.0 / 25.4);
    if (std.ascii.eqlIgnoreCase(unit, "q")) return v * (96.0 / 101.6);
    if (std.ascii.eqlIgnoreCase(unit, "pt")) return v * (96.0 / 72.0);
    if (std.ascii.eqlIgnoreCase(unit, "pc")) return v * 16.0;
    if (std.ascii.eqlIgnoreCase(unit, "em")) return v * font_size_px;
    if (std.ascii.eqlIgnoreCase(unit, "rem")) return v * 16.0;
    if (std.ascii.eqlIgnoreCase(unit, "ex")) return v * font_size_px * 0.5;
    if (std.ascii.eqlIgnoreCase(unit, "ch")) return v * font_size_px * 0.5;
    if (std.ascii.eqlIgnoreCase(unit, "cap")) return v * font_size_px * 0.7;
    if (std.ascii.eqlIgnoreCase(unit, "ic")) return v * font_size_px;
    if (std.ascii.eqlIgnoreCase(unit, "lh")) return v * line_height_px;
    if (std.ascii.eqlIgnoreCase(unit, "rlh")) return v * 16.0 * 1.2;
    return v;
}


struct ParentFontMetrics {
    font_size_px: f64;
    line_height_px: f64;
}


fn resolveCanvasParentFontMetrics(ctx: *JSContext, canvas_val: JSValue): ParentFontMetrics {
    let res = ParentFontMetrics{ font_size_px: 10.0, line_height_px: 12.0 };
    if (canvas_val.tag != JS_TAG_OBJECT) return res;
    const conn_v = unsafe { JS_GetPropertyStr(ctx, canvas_val, "isConnected") };
    const is_conn = jsToBool(ctx, conn_v);
    JS_FreeValue(ctx, conn_v);
    if (!is_conn) return res;

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const gcs = unsafe { JS_GetPropertyStr(ctx, g, "getComputedStyle") };
    defer JS_FreeValue(ctx, gcs);
    if (!JS_IsFunction(ctx, gcs)) return res;

    let args: [1]JSValue = [canvas_val];
    const cs = unsafe { JS_Call(ctx, gcs, g, 1, @ptrCast(&args[0])) };
    if (jsIsException(cs)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return res;
    }
    defer JS_FreeValue(ctx, cs);
    if (cs.tag != JS_TAG_OBJECT) return res;

    const fs_v = unsafe { JS_GetPropertyStr(ctx, cs, "fontSize") };
    defer JS_FreeValue(ctx, fs_v);
    if (fs_s := jsValToOwnedString(ctx, fs_v)) {
        defer freeOwnedSlice(fs_s);
        const fs_trim = std.mem.trim(u8, fs_s, " \t\r\n");
        if (parsed_fs := c2dParseCssLengthRaw(fs_trim)) {
            if (parsed_fs.value > 0.0) {
                res.font_size_px = resolveCssLengthPx(fs_trim, 16.0, 19.2);
                res.line_height_px = res.font_size_px * 1.2;
            }
        }
    }

    const lh_v = unsafe { JS_GetPropertyStr(ctx, cs, "lineHeight") };
    defer JS_FreeValue(ctx, lh_v);
    if (lh_s := jsValToOwnedString(ctx, lh_v)) {
        defer freeOwnedSlice(lh_s);
        const lh_trim = std.mem.trim(u8, lh_s, " \t\r\n");
        if (!std.ascii.eqlIgnoreCase(lh_trim, "normal") && lh_trim.len > 0) {
            if (parsed_lh := c2dParseCssLengthRaw(lh_trim)) {
                const lh_unit = lh_trim[parsed_lh.unit_start..];
                if (lh_unit.len == 0) {
                    res.line_height_px = parsed_lh.value * res.font_size_px;
                } else if (std.mem.eql(u8, lh_unit, "%")) {
                    res.line_height_px = (parsed_lh.value / 100.0) * res.font_size_px;
                } else if (c2dIsValidCssLengthUnit(lh_unit)) {
                    res.line_height_px = resolveCssLengthPx(lh_trim, res.font_size_px, res.font_size_px * 1.2);
                }
            }
        }
    }
    return res;
}


fn c2dIsCssWideKeyword(s: []const u8): bool {
    return std.ascii.eqlIgnoreCase(s, "initial") ||
        std.ascii.eqlIgnoreCase(s, "inherit") ||
        std.ascii.eqlIgnoreCase(s, "unset") ||
        std.ascii.eqlIgnoreCase(s, "revert") ||
        std.ascii.eqlIgnoreCase(s, "revert-layer") ||
        std.ascii.eqlIgnoreCase(s, "default");
}


fn c2dIsSystemFontKeyword(s: []const u8): bool {
    return std.ascii.eqlIgnoreCase(s, "caption") ||
        std.ascii.eqlIgnoreCase(s, "icon") ||
        std.ascii.eqlIgnoreCase(s, "menu") ||
        std.ascii.eqlIgnoreCase(s, "message-box") ||
        std.ascii.eqlIgnoreCase(s, "small-caption") ||
        std.ascii.eqlIgnoreCase(s, "status-bar");
}


pub fn c2dIsGenericFontFamily(s: []const u8): bool {
    return std.ascii.eqlIgnoreCase(s, "serif") ||
        std.ascii.eqlIgnoreCase(s, "sans-serif") ||
        std.ascii.eqlIgnoreCase(s, "monospace") ||
        std.ascii.eqlIgnoreCase(s, "cursive") ||
        std.ascii.eqlIgnoreCase(s, "fantasy") ||
        std.ascii.eqlIgnoreCase(s, "system-ui") ||
        std.ascii.eqlIgnoreCase(s, "ui-serif") ||
        std.ascii.eqlIgnoreCase(s, "ui-sans-serif") ||
        std.ascii.eqlIgnoreCase(s, "ui-monospace") ||
        std.ascii.eqlIgnoreCase(s, "ui-rounded") ||
        std.ascii.eqlIgnoreCase(s, "emoji") ||
        std.ascii.eqlIgnoreCase(s, "math") ||
        std.ascii.eqlIgnoreCase(s, "fangsong") ||
        std.ascii.eqlIgnoreCase(s, "generic(fangsong)") ||
        std.ascii.eqlIgnoreCase(s, "generic(kai)") ||
        std.ascii.eqlIgnoreCase(s, "generic(khmer-mul)") ||
        std.ascii.eqlIgnoreCase(s, "generic(nastaliq)");
}


fn c2dIsFontStretchKeyword(s: []const u8): bool {
    return std.ascii.eqlIgnoreCase(s, "ultra-condensed") ||
        std.ascii.eqlIgnoreCase(s, "extra-condensed") ||
        std.ascii.eqlIgnoreCase(s, "condensed") ||
        std.ascii.eqlIgnoreCase(s, "semi-condensed") ||
        std.ascii.eqlIgnoreCase(s, "semi-expanded") ||
        std.ascii.eqlIgnoreCase(s, "expanded") ||
        std.ascii.eqlIgnoreCase(s, "extra-expanded") ||
        std.ascii.eqlIgnoreCase(s, "ultra-expanded");
}


fn c2dParseFontSizeToken(tok: []const u8, parent: ParentFontMetrics): f64? {
    if (tok.len == 0) return null;
    if (std.ascii.eqlIgnoreCase(tok, "xx-small")) return 9.0;
    if (std.ascii.eqlIgnoreCase(tok, "x-small")) return 10.0;
    if (std.ascii.eqlIgnoreCase(tok, "small")) return 13.0;
    if (std.ascii.eqlIgnoreCase(tok, "medium")) return 16.0;
    if (std.ascii.eqlIgnoreCase(tok, "large")) return 18.0;
    if (std.ascii.eqlIgnoreCase(tok, "x-large")) return 24.0;
    if (std.ascii.eqlIgnoreCase(tok, "xx-large")) return 32.0;
    if (std.ascii.eqlIgnoreCase(tok, "xxx-large")) return 48.0;
    if (std.ascii.eqlIgnoreCase(tok, "smaller")) return parent.font_size_px / 1.2;
    if (std.ascii.eqlIgnoreCase(tok, "larger")) return parent.font_size_px * 1.2;

    const parsed = c2dParseCssLengthRaw(tok) orelse return null;
    if (parsed.value < 0.0) return null;
    const unit = tok[parsed.unit_start..];
    if (unit.len == 0) {
        if (parsed.value == 0.0) return 0.0;
        return null;
    }
    if (std.mem.eql(u8, unit, "%")) {
        return parent.font_size_px * (parsed.value / 100.0);
    }
    if (!c2dIsValidCssLengthUnit(unit)) return null;
    return resolveCssLengthPx(tok, parent.font_size_px, parent.line_height_px);
}


fn c2dFormatPxNumber(alloc: std.mem.Allocator, out: *OwnedBytes, px: f64) {
    * = alloc;
    const rounded = @round(px);
    if (@abs(px - rounded) < 0.0001 && rounded >= 0.0 && rounded < 1000000.0) {
        const iv: i64 = @intFromFloat(rounded);
        const s = std.fmt.allocPrint(alloc, "{d}px", .{ iv }) catch return;
        defer unsafe { alloc.free(s); }
        out.appendSlice(s) catch {};
    } else {
        const s = std.fmt.allocPrint(alloc, "{d:.4}px", .{ px }) catch return;
        defer unsafe { alloc.free(s); }
        // Strip trailing zeros before "px"
        let end = s.len - 2;
        while (end > 0 && s[end - 1] == '0') : (end -= 1) {}
        if (end > 0 && s[end - 1] == '.') end -= 1;
        out.appendSlice(s[0..end]) catch {};
        out.appendSlice("px") catch {};
    }
}


pub fn parseAndSerializeCanvasFont(ctx: *JSContext, canvas_val: JSValue, raw: []const u8): ([]u8)? {
    const s = std.mem.trim(u8, raw, " \t\r\n");
    if (s.len == 0) return null;
    if (c2dIsCssWideKeyword(s)) return null;
    if (c2dIsSystemFontKeyword(s)) return dupeStr("10px sans-serif");

    // Reject unquoted ';', '{', '}', or 'var(' anywhere in the shorthand
    let scan_i: usize = 0;
    let in_q: u8 = 0;
    while (scan_i < s.len) : (scan_i += 1) {
        const ch = s[scan_i];
        if (in_q != 0) {
            if (ch == '\\' && scan_i + 1 < s.len) {
                scan_i += 1;
                continue;
            }
            if (ch == in_q) in_q = 0;
            continue;
        }
        if (ch == '"' || ch == '\'') {
            in_q = ch;
            continue;
        }
        if (ch == ';' || ch == '{' || ch == '}') return null;
        if (scan_i + 4 <= s.len && std.ascii.eqlIgnoreCase(s[scan_i .. scan_i + 4], "var(")) return null;
    }
    if (in_q != 0) return null;

    const parent = resolveCanvasParentFontMetrics(ctx, canvas_val);

    let font_style: []const u8 = "";
    let font_variant: []const u8 = "";
    let font_weight: []const u8 = "";
    let font_stretch: []const u8 = "";
    let has_style = false;
    let has_variant = false;
    let has_weight = false;
    let has_stretch = false;
    let normal_count: u32 = 0;

    let pos: usize = 0;
    let font_size_px: f64 = -1.0;

    while (pos < s.len) {
        while (pos < s.len && c2dIsSpace(s[pos])) : (pos += 1) {}
        if (pos >= s.len) break;
        const tok_start = pos;
        while (pos < s.len && !c2dIsSpace(s[pos])) : (pos += 1) {}
        const tok = s[tok_start..pos];

        // Check if tok is font-size or font-size/line-height
        let size_part = tok;
        let has_lh = false;
        let lh_part: []const u8 = "";
        if (slash_pos := std.mem.indexOfScalar(u8, tok, '/')) {
            size_part = tok[0..slash_pos];
            lh_part = tok[slash_pos + 1 ..];
            has_lh = true;
        }
        if (fs_px := c2dParseFontSizeToken(size_part, parent)) {
            if (has_lh) {
                // Validate line-height token is non-empty (or next token if bare '/')
                if (lh_part.len == 0) {
                    while (pos < s.len && c2dIsSpace(s[pos])) : (pos += 1) {}
                    if (pos >= s.len) return null;
                    const lh_s = pos;
                    while (pos < s.len && !c2dIsSpace(s[pos])) : (pos += 1) {}
                    lh_part = s[lh_s..pos];
                }
                if (lh_part.len == 0) return null;
                if (!std.ascii.eqlIgnoreCase(lh_part, "normal")) {
                    const plh = c2dParseCssLengthRaw(lh_part) orelse return null;
                    if (plh.value < 0.0) return null;
                    const lhu = lh_part[plh.unit_start..];
                    if (lhu.len > 0 && !std.mem.eql(u8, lhu, "%") && !c2dIsValidCssLengthUnit(lhu)) return null;
                }
            }
            font_size_px = fs_px;
            break;
        }

        // Otherwise must be a pre-size keyword: style / variant / weight / stretch / normal
        if (std.ascii.eqlIgnoreCase(tok, "normal")) {
            normal_count += 1;
            if (normal_count > 4) return null;
            continue;
        }
        if (!has_style && (std.ascii.eqlIgnoreCase(tok, "italic") || std.ascii.eqlIgnoreCase(tok, "oblique"))) {
            has_style = true;
            font_style = if (std.ascii.eqlIgnoreCase(tok, "italic")) "italic" else "oblique";
            continue;
        }
        if (!has_variant && std.ascii.eqlIgnoreCase(tok, "small-caps")) {
            has_variant = true;
            font_variant = "small-caps";
            continue;
        }
        if (!has_weight) {
            if (std.ascii.eqlIgnoreCase(tok, "bold")) {
                has_weight = true;
                font_weight = "bold";
                continue;
            }
            if (std.ascii.eqlIgnoreCase(tok, "bolder")) {
                has_weight = true;
                font_weight = "bolder";
                continue;
            }
            if (std.ascii.eqlIgnoreCase(tok, "lighter")) {
                has_weight = true;
                font_weight = "lighter";
                continue;
            }
            if (w_val := std.fmt.parseFloat(f64, tok) catch null) {
                if (w_val >= 1.0 && w_val <= 1000.0) {
                    has_weight = true;
                    if (@abs(w_val - 400.0) < 0.0001) {
                        font_weight = "";
                    } else if (@abs(w_val - 700.0) < 0.0001) {
                        font_weight = "bold";
                    } else {
                        font_weight = tok;
                    }
                    continue;
                }
            }
        }
        if (!has_stretch && c2dIsFontStretchKeyword(tok)) {
            has_stretch = true;
            font_stretch = tok;
            continue;
        }
        return null;
    }

    if (font_size_px < 0.0) return null;

    // Handle optional " / line-height" separated by whitespace
    while (pos < s.len && c2dIsSpace(s[pos])) : (pos += 1) {}
    if (pos < s.len && s[pos] == '/') {
        pos += 1;
        while (pos < s.len && c2dIsSpace(s[pos])) : (pos += 1) {}
        if (pos >= s.len) return null;
        const lh_start = pos;
        while (pos < s.len && !c2dIsSpace(s[pos])) : (pos += 1) {}
        const lh_tok = s[lh_start..pos];
        if (!std.ascii.eqlIgnoreCase(lh_tok, "normal")) {
            const plh = c2dParseCssLengthRaw(lh_tok) orelse return null;
            if (plh.value < 0.0) return null;
            const lhu = lh_tok[plh.unit_start..];
            if (lhu.len > 0 && !std.mem.eql(u8, lhu, "%") && !c2dIsValidCssLengthUnit(lhu)) return null;
        }
        while (pos < s.len && c2dIsSpace(s[pos])) : (pos += 1) {}
    }

    if (pos >= s.len) return null;
    const fam_raw = std.mem.trim(u8, s[pos..], " \t\r\n");
    if (fam_raw.len == 0) return null;

    // Parse and normalize comma-separated font-family list
    const alloc = std.heap.c_allocator;
    let fam_out = OwnedBytes.init(alloc);

    let fi: usize = 0;
    let fam_count: usize = 0;
    while (true) {
        while (fi < fam_raw.len && c2dIsSpace(fam_raw[fi])) : (fi += 1) {}
        if (fi >= fam_raw.len) return null;

        if (fam_count > 0) fam_out.appendSlice(", ") catch return null;

        if (fam_raw[fi] == '"' || fam_raw[fi] == '\'') {
            const q = fam_raw[fi];
            fi += 1;
            const inner_start = fi;
            let closed = false;
            while (fi < fam_raw.len) : (fi += 1) {
                if (fam_raw[fi] == '\\' && fi + 1 < fam_raw.len) {
                    fi += 1;
                    continue;
                }
                if (fam_raw[fi] == q) {
                    closed = true;
                    break;
                }
            }
            if (!closed) return null;
            const inner = fam_raw[inner_start..fi];
            fi += 1; // skip closing quote
            fam_out.appendByte('"') catch return null;
            fam_out.appendSlice(inner) catch return null;
            fam_out.appendByte('"') catch return null;

            while (fi < fam_raw.len && c2dIsSpace(fam_raw[fi])) : (fi += 1) {}
            if (fi < fam_raw.len && fam_raw[fi] != ',') return null;
        } else {
            const item_start = fi;
            while (fi < fam_raw.len && fam_raw[fi] != ',') : (fi += 1) {}
            const item = std.mem.trim(u8, fam_raw[item_start..fi], " \t\r\n");
            if (item.len == 0) return null;
            if (c2dIsCssWideKeyword(item)) return null;
            if (c2dIsGenericFontFamily(item)) {
                let li: usize = 0;
                while (li < item.len) : (li += 1) {
                    fam_out.appendByte(std.ascii.toLower(item[li])) catch return null;
                }
            } else {
                // Reject invalid punctuation in unquoted family name
                let ci: usize = 0;
                while (ci < item.len) : (ci += 1) {
                    const c = item[ci];
                    if (c == '{' || c == '}' || c == ';' || c == '(' || c == ')' || c == '!' || c == '"' || c == '\'') return null;
                }
                // Collapse internal whitespace to single spaces
                let wi: usize = 0;
                let prev_sp = false;
                while (wi < item.len) : (wi += 1) {
                    if (c2dIsSpace(item[wi])) {
                        if (!prev_sp) {
                            fam_out.appendByte(' ') catch return null;
                            prev_sp = true;
                        }
                    } else {
                        fam_out.appendByte(item[wi]) catch return null;
                        prev_sp = false;
                    }
                }
            }
        }

        fam_count += 1;
        if (fi >= fam_raw.len) break;
        if (fam_raw[fi] == ',') {
            fi += 1;
            if (fi >= fam_raw.len) return null; // trailing comma invalid
        }
    }

    let out = OwnedBytes.init(alloc);
    if (font_style.len > 0) {
        out.appendSlice(font_style) catch { out.deinit(); return null; };
        out.appendByte(' ') catch { out.deinit(); return null; };
    }
    if (font_variant.len > 0) {
        out.appendSlice(font_variant) catch { out.deinit(); return null; };
        out.appendByte(' ') catch { out.deinit(); return null; };
    }
    if (font_weight.len > 0) {
        out.appendSlice(font_weight) catch { out.deinit(); return null; };
        out.appendByte(' ') catch { out.deinit(); return null; };
    }
    if (font_stretch.len > 0) {
        let si: usize = 0;
        while (si < font_stretch.len) : (si += 1) {
            out.appendByte(std.ascii.toLower(font_stretch[si])) catch { out.deinit(); return null; };
        }
        out.appendByte(' ') catch { out.deinit(); return null; };
    }
    c2dFormatPxNumber(alloc, &out, font_size_px);
    out.appendByte(' ') catch { out.deinit(); return null; };
    out.appendSlice(fam_out.items) catch { out.deinit(); return null; };

    const slice = out.toOwnedSlice() catch {
        out.deinit();
        return null;
    };
    return slice;
}


pub let g_empty_u8: [0]u8 = [];

pub let g_empty_f64: [0]f64 = [];


pub fn c2dContainsIgnoreCase(hay: []const u8, needle: []const u8): bool {
    if (needle.len == 0 || hay.len < needle.len) return false;
    let i: usize = 0;
    while (i + needle.len <= hay.len) : (i += 1) {
        if (std.ascii.eqlIgnoreCase(hay[i .. i + needle.len], needle)) return true;
    }
    return false;
}


fn c2dHasTrailingDot(s: []const u8): bool {
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        if (s[i] == '.') {
            if (i + 1 >= s.len) return true;
            const nxt = s[i + 1];
            if (nxt < '0' || nxt > '9') return true;
        }
    }
    return false;
}


fn c2dLookupSystemColor(s: []const u8): (CssColor)? {
    if (std.ascii.eqlIgnoreCase(s, "threeddarkshadow") || std.ascii.eqlIgnoreCase(s, "threedshadow") ||
        std.ascii.eqlIgnoreCase(s, "buttonshadow") || std.ascii.eqlIgnoreCase(s, "graytext") ||
        std.ascii.eqlIgnoreCase(s, "activeborder") || std.ascii.eqlIgnoreCase(s, "inactiveborder") ||
        std.ascii.eqlIgnoreCase(s, "inactivecaption") || std.ascii.eqlIgnoreCase(s, "buttonborder") ||
        std.ascii.eqlIgnoreCase(s, "appworkspace")) {
        return CssColor{ r: 105, g: 105, b: 105, a: 255 };
    }
    if (std.ascii.eqlIgnoreCase(s, "threedface") || std.ascii.eqlIgnoreCase(s, "buttonface") ||
        std.ascii.eqlIgnoreCase(s, "threedlightshadow") || std.ascii.eqlIgnoreCase(s, "menu") ||
        std.ascii.eqlIgnoreCase(s, "scrollbar")) {
        return CssColor{ r: 240, g: 240, b: 240, a: 255 };
    }
    if (std.ascii.eqlIgnoreCase(s, "threedhighlight") || std.ascii.eqlIgnoreCase(s, "buttonhighlight") ||
        std.ascii.eqlIgnoreCase(s, "window") || std.ascii.eqlIgnoreCase(s, "canvas") ||
        std.ascii.eqlIgnoreCase(s, "field") || std.ascii.eqlIgnoreCase(s, "highlighttext") ||
        std.ascii.eqlIgnoreCase(s, "infobackground") || std.ascii.eqlIgnoreCase(s, "accentcolortext") ||
        std.ascii.eqlIgnoreCase(s, "selecteditemtext")) {
        return CssColor{ r: 255, g: 255, b: 255, a: 255 };
    }
    if (std.ascii.eqlIgnoreCase(s, "buttontext") || std.ascii.eqlIgnoreCase(s, "captiontext") ||
        std.ascii.eqlIgnoreCase(s, "inactivecaptiontext") || std.ascii.eqlIgnoreCase(s, "infotext") ||
        std.ascii.eqlIgnoreCase(s, "menutext") || std.ascii.eqlIgnoreCase(s, "windowframe") ||
        std.ascii.eqlIgnoreCase(s, "windowtext") || std.ascii.eqlIgnoreCase(s, "canvastext") ||
        std.ascii.eqlIgnoreCase(s, "fieldtext") || std.ascii.eqlIgnoreCase(s, "marktext") ||
        std.ascii.eqlIgnoreCase(s, "background") || std.ascii.eqlIgnoreCase(s, "activecaption")) {
        return CssColor{ r: 0, g: 0, b: 0, a: 255 };
    }
    if (std.ascii.eqlIgnoreCase(s, "highlight") || std.ascii.eqlIgnoreCase(s, "accentcolor") ||
        std.ascii.eqlIgnoreCase(s, "selecteditem") || std.ascii.eqlIgnoreCase(s, "linktext")) {
        return CssColor{ r: 0, g: 102, b: 204, a: 255 };
    }
    if (std.ascii.eqlIgnoreCase(s, "visitedtext")) {
        return CssColor{ r: 85, g: 26, b: 139, a: 255 };
    }
    if (std.ascii.eqlIgnoreCase(s, "activetext")) {
        return CssColor{ r: 204, g: 0, b: 0, a: 255 };
    }
    if (std.ascii.eqlIgnoreCase(s, "mark")) {
        return CssColor{ r: 255, g: 255, b: 0, a: 255 };
    }
    return null;
}


fn c2dValidateFuncColorArgs(fname: []const u8, inner: []const u8): bool {
    if (c2dContainsIgnoreCase(inner, "nan")) return false;
    if (c2dHasTrailingDot(inner)) return false;
    const is_rgb = std.ascii.eqlIgnoreCase(fname, "rgb") || std.ascii.eqlIgnoreCase(fname, "rgba");
    const is_hsl = std.ascii.eqlIgnoreCase(fname, "hsl") || std.ascii.eqlIgnoreCase(fname, "hsla");
    if (!is_rgb && !is_hsl) return true;
    // Check comma-separated legacy syntax rules
    if (std.mem.indexOfScalar(u8, inner, ',') != null) {
        let parts: [4][]const u8 = ["", "", "", ""];
        let count: usize = 0;
        let start: usize = 0;
        let i: usize = 0;
        while (i <= inner.len) : (i += 1) {
            if (i == inner.len || inner[i] == ',') {
                if (count >= 4) return false;
                parts[count] = std.mem.trim(u8, inner[start..i], " \t\r\n");
                count += 1;
                start = i + 1;
            }
        }
        if (count < 3) return false;
        if (is_rgb) {
            const p0 = parts[0].len > 0 && parts[0][parts[0].len - 1] == '%';
            const p1 = parts[1].len > 0 && parts[1][parts[1].len - 1] == '%';
            const p2 = parts[2].len > 0 && parts[2][parts[2].len - 1] == '%';
            if ((p0 != p1) || (p1 != p2)) return false;
        } else if (is_hsl) {
            const p1 = parts[1].len > 0 && parts[1][parts[1].len - 1] == '%';
            const p2 = parts[2].len > 0 && parts[2][parts[2].len - 1] == '%';
            if (!p1 || !p2) return false;
        }
    }
    return true;
}


struct C2dParsedColor {
    r_f: f64;
    g_f: f64;
    b_f: f64;
    a_f: f64;
    is_css4: bool;
}


fn c2dSrgbToLinear(c: f64): f64 {
    if (c <= 0.04045) return c / 12.92;
    return std.math.pow(f64, (c + 0.055) / 1.055, 2.4);
}


fn c2dLinearToSrgb(c_in: f64): f64 {
    const c = @max(0.0, @min(1.0, c_in));
    if (c <= 0.0031308) return 12.92 * c;
    return 1.055 * std.math.pow(f64, c, 1.0 / 2.4) - 0.055;
}


fn c2dCbrtSigned(v: f64): f64 {
    if (v == 0.0) return 0.0;
    if (v < 0.0) return -std.math.pow(f64, -v, 1.0 / 3.0);
    return std.math.pow(f64, v, 1.0 / 3.0);
}


pub fn c2dSrgbToOklab(r: f64, g: f64, b: f64): [3]f64 {
    const lr = c2dSrgbToLinear(r);
    const lg = c2dSrgbToLinear(g);
    const lb = c2dSrgbToLinear(b);
    const l = 0.4122214708 * lr + 0.5363325363 * lg + 0.0514459929 * lb;
    const m = 0.2119034982 * lr + 0.6806995451 * lg + 0.1073969566 * lb;
    const s = 0.0883024619 * lr + 0.2817188376 * lg + 0.6299787005 * lb;
    const l_ = c2dCbrtSigned(l);
    const m_ = c2dCbrtSigned(m);
    const s_ = c2dCbrtSigned(s);
    const out: [3]f64 = [
        0.2104542553 * l_ + 0.7936177850 * m_ - 0.0040720468 * s_,
        1.9779984951 * l_ - 2.4285922050 * m_ + 0.4505937099 * s_,
        0.0259040371 * l_ + 0.7827717662 * m_ - 0.8086757660 * s_,
    ];
    return out;
}


pub fn c2dOklabToSrgb(L: f64, a: f64, b: f64): [3]f64 {
    const l_ = L + 0.3963377774 * a + 0.2158037573 * b;
    const m_ = L - 0.1055613458 * a - 0.0638541728 * b;
    const s_ = L - 0.0894841775 * a - 1.2914855480 * b;
    const l = l_ * l_ * l_;
    const m = m_ * m_ * m_;
    const s = s_ * s_ * s_;
    const lr = 4.0767416621 * l - 3.3077115913 * m + 0.2309699292 * s;
    const lg = -1.2684380046 * l + 2.6097574011 * m - 0.3413193965 * s;
    const lb = -0.0041960863 * l - 0.7034186147 * m + 1.7076147010 * s;
    const out: [3]f64 = [c2dLinearToSrgb(lr), c2dLinearToSrgb(lg), c2dLinearToSrgb(lb)];
    return out;
}


fn c2dAppendShortFloat(alloc: std.mem.Allocator, out: *OwnedBytes, v_in: f64) {
    * = alloc;
    let v = v_in;
    if (@abs(v) < 1.0e-7) v = 0.0;
    let buf: [48]u8 = undefined;
    const s = std.fmt.bufPrint(&buf, "{d:.6}", .{v}) catch return;
    let end = s.len;
    if (std.mem.indexOfScalar(u8, s, '.') != null) {
        while (end > 0 && s[end - 1] == '0') {
            end -= 1;
        }
        if (end > 0 && s[end - 1] == '.') {
            end -= 1;
        }
    }
    if (end == 0 || (end == 2 && s[0] == '-' && s[1] == '0')) {
        out.appendByte('0') catch {};
        return;
    }
    out.appendSlice(s[0..end]) catch {};
}


pub fn formatCssColor4Srgb(r_f: f64, g_f: f64, b_f: f64, a_f: f64): ([]u8)? {
    const alloc = std.heap.c_allocator;
    let out = OwnedBytes.init(alloc);
    out.appendSlice("color(srgb ") catch {
        out.deinit();
        return null;
    };
    c2dAppendShortFloat(alloc, &out, r_f);
    out.appendByte(' ') catch {};
    c2dAppendShortFloat(alloc, &out, g_f);
    out.appendByte(' ') catch {};
    c2dAppendShortFloat(alloc, &out, b_f);
    const ac = @max(0.0, @min(1.0, a_f));
    if (ac < 1.0 - 1.0e-7) {
        out.appendSlice(" / ") catch {};
        c2dAppendShortFloat(alloc, &out, ac);
    }
    out.appendByte(')') catch {};
    return out.toOwnedSlice() catch {
        out.deinit();
        return null;
    };
}


fn c2dSplitTopLevel(s: []const u8, delim: u8, out_parts: [][]const u8): usize {
    let count: usize = 0;
    let depth: i32 = 0;
    let start: usize = 0;
    let i: usize = 0;
    while (i <= s.len) : (i += 1) {
        if (i < s.len) {
            if (s[i] == '(') depth += 1 else if (s[i] == ')') depth -= 1;
        }
        if (i == s.len || (depth == 0 && s[i] == delim)) {
            if (count < out_parts.len) {
                out_parts[count] = std.mem.trim(u8, s[start..i], " \t\r\n");
                count += 1;
            }
            start = i + 1;
        }
    }
    return count;
}


fn c2dSplitTopLevelTokens(s: []const u8, out_toks: [][]const u8): usize {
    let count: usize = 0;
    let depth: i32 = 0;
    let i: usize = 0;
    while (i < s.len) {
        while (i < s.len && c2dIsSpace(s[i])) : (i += 1) {}
        if (i >= s.len) break;
        if (s[i] == '/' && depth == 0) {
            if (count < out_toks.len) {
                out_toks[count] = s[i .. i + 1];
                count += 1;
            }
            i += 1;
            continue;
        }
        const start = i;
        while (i < s.len) : (i += 1) {
            const ch = s[i];
            if (ch == '(') {
                depth += 1;
            } else if (ch == ')') {
                if (depth > 0) depth -= 1;
            } else if (depth == 0 && (c2dIsSpace(ch) || ch == '/')) {
                break;
            }
        }
        if (i > start && count < out_toks.len) {
            out_toks[count] = s[start..i];
            count += 1;
        }
    }
    return count;
}


fn c2dParsePercent01(tok: []const u8): f64? {
    if (tok.len < 2 || tok[tok.len - 1] != '%') return null;
    const num = std.fmt.parseFloat(f64, tok[0 .. tok.len - 1]) catch return null;
    if (!std.math.isFinite(num) || num < 0.0 || num > 100.0) return null;
    return num / 100.0;
}


fn c2dParseRelChannel(tok: []const u8, orig: C2dParsedColor, is_rgb255: bool, is_alpha: bool): f64? {
    if (std.ascii.eqlIgnoreCase(tok, "none")) return 0.0;
    if (std.ascii.eqlIgnoreCase(tok, "r")) return orig.r_f;
    if (std.ascii.eqlIgnoreCase(tok, "g")) return orig.g_f;
    if (std.ascii.eqlIgnoreCase(tok, "b")) return orig.b_f;
    if (std.ascii.eqlIgnoreCase(tok, "alpha")) return orig.a_f;
    if (tok.len >= 2 && tok[tok.len - 1] == '%') {
        const num = std.fmt.parseFloat(f64, tok[0 .. tok.len - 1]) catch return null;
        if (!std.math.isFinite(num)) return null;
        return num / 100.0;
    }
    const num = std.fmt.parseFloat(f64, tok) catch return null;
    if (!std.math.isFinite(num)) return null;
    if (is_rgb255 && !is_alpha) return num / 255.0;
    return num;
}


fn c2dParseColorMixItem(raw_item: []const u8, current_col: (CssColor)?, out_pct: *f64, out_has_pct: *bool): (C2dParsedColor)? {
    let toks: [8][]const u8 = ["", "", "", "", "", "", "", ""];
    const n = c2dSplitTopLevelTokens(raw_item, toks[0..]);
    if (n == 0 || n > 2) return null;
    out_has_pct.* = false;
    out_pct.* = 0.5;
    if (n == 1) {
        return c2dParseColorFull(toks[0], current_col);
    }
    if (p := c2dParsePercent01(toks[1])) {
        out_has_pct.* = true;
        out_pct.* = p;
        return c2dParseColorFull(toks[0], current_col);
    }
    if (p := c2dParsePercent01(toks[0])) {
        out_has_pct.* = true;
        out_pct.* = p;
        return c2dParseColorFull(toks[1], current_col);
    }
    return null;
}


pub fn c2dParseColorFull(raw_s: []const u8, current_col: (CssColor)?): (C2dParsedColor)? {
    const s = std.mem.trim(u8, raw_s, " \t\r\n");
    if (s.len == 0) return null;

    if (std.ascii.eqlIgnoreCase(s, "currentcolor")) {
        if (cc := current_col) {
            return C2dParsedColor{
                r_f: @as(f64, @floatFromInt(cc.r)) / 255.0,
                g_f: @as(f64, @floatFromInt(cc.g)) / 255.0,
                b_f: @as(f64, @floatFromInt(cc.b)) / 255.0,
                a_f: @as(f64, @floatFromInt(cc.a)) / 255.0,
                is_css4: false,
            };
        }
        return C2dParsedColor{ r_f: 0.0, g_f: 0.0, b_f: 0.0, a_f: 1.0, is_css4: false };
    }

    if (lparen := std.mem.indexOfScalar(u8, s, '(')) {
        if (s[s.len - 1] == ')') {
            const fname = std.mem.trim(u8, s[0..lparen], " \t\r\n");
            const inner = std.mem.trim(u8, s[lparen + 1 .. s.len - 1], " \t\r\n");

            // 1. color-mix(in <space>, <c1> [p1%], <c2> [p2%])
            if (std.ascii.eqlIgnoreCase(fname, "color-mix")) {
                let parts: [4][]const u8 = ["", "", "", ""];
                const pn = c2dSplitTopLevel(inner, ',', parts[0..]);
                if (pn != 3) return null;
                let sp_toks: [4][]const u8 = ["", "", "", ""];
                const sn = c2dSplitTopLevelTokens(parts[0], sp_toks[0..]);
                if (sn < 2 || !std.ascii.eqlIgnoreCase(sp_toks[0], "in")) return null;
                const space = sp_toks[1];
                let p1: f64 = 0.5; let has_p1 = false;
                let p2: f64 = 0.5; let has_p2 = false;
                const c1 = c2dParseColorMixItem(parts[1], current_col, &p1, &has_p1) orelse return null;
                const c2 = c2dParseColorMixItem(parts[2], current_col, &p2, &has_p2) orelse return null;
                if (!has_p1 && !has_p2) {
                    p1 = 0.5; p2 = 0.5;
                } else if (has_p1 && !has_p2) {
                    p2 = 1.0 - p1;
                } else if (!has_p1 && has_p2) {
                    p1 = 1.0 - p2;
                }
                const sum = p1 + p2;
                if (sum <= 0.0) return null;
                let alpha_mult: f64 = 1.0;
                if (sum < 1.0) {
                    alpha_mult = sum;
                }
                const w1 = p1 / sum;
                const w2 = p2 / sum;
                const out_a = (c1.a_f * w1 + c2.a_f * w2) * alpha_mult;
                const denom = c1.a_f * w1 + c2.a_f * w2;
                if (std.ascii.eqlIgnoreCase(space, "srgb")) {
                    if (denom <= 1.0e-12) {
                        return C2dParsedColor{ r_f: 0.0, g_f: 0.0, b_f: 0.0, a_f: 0.0, is_css4: true };
                    }
                    const mr = (c1.r_f * c1.a_f * w1 + c2.r_f * c2.a_f * w2) / denom;
                    const mg = (c1.g_f * c1.a_f * w1 + c2.g_f * c2.a_f * w2) / denom;
                    const mb = (c1.b_f * c1.a_f * w1 + c2.b_f * c2.a_f * w2) / denom;
                    return C2dParsedColor{ r_f: mr, g_f: mg, b_f: mb, a_f: out_a, is_css4: true };
                } else if (std.ascii.eqlIgnoreCase(space, "srgb-linear")) {
                    if (denom <= 1.0e-12) {
                        return C2dParsedColor{ r_f: 0.0, g_f: 0.0, b_f: 0.0, a_f: 0.0, is_css4: true };
                    }
                    const mr = (c2dSrgbToLinear(c1.r_f) * c1.a_f * w1 + c2dSrgbToLinear(c2.r_f) * c2.a_f * w2) / denom;
                    const mg = (c2dSrgbToLinear(c1.g_f) * c1.a_f * w1 + c2dSrgbToLinear(c2.g_f) * c2.a_f * w2) / denom;
                    const mb = (c2dSrgbToLinear(c1.b_f) * c1.a_f * w1 + c2dSrgbToLinear(c2.b_f) * c2.a_f * w2) / denom;
                    return C2dParsedColor{ r_f: c2dLinearToSrgb(mr), g_f: c2dLinearToSrgb(mg), b_f: c2dLinearToSrgb(mb), a_f: out_a, is_css4: true };
                } else if (std.ascii.eqlIgnoreCase(space, "oklab")) {
                    if (denom <= 1.0e-12) {
                        return C2dParsedColor{ r_f: 0.0, g_f: 0.0, b_f: 0.0, a_f: 0.0, is_css4: true };
                    }
                    const o1 = c2dSrgbToOklab(c1.r_f, c1.g_f, c1.b_f);
                    const o2 = c2dSrgbToOklab(c2.r_f, c2.g_f, c2.b_f);
                    const mL = (o1[0] * c1.a_f * w1 + o2[0] * c2.a_f * w2) / denom;
                    const ma = (o1[1] * c1.a_f * w1 + o2[1] * c2.a_f * w2) / denom;
                    const mb = (o1[2] * c1.a_f * w1 + o2[2] * c2.a_f * w2) / denom;
                    const rgb = c2dOklabToSrgb(mL, ma, mb);
                    return C2dParsedColor{ r_f: rgb[0], g_f: rgb[1], b_f: rgb[2], a_f: out_a, is_css4: true };
                }
                return null;
            }

            // 2. color(...) - both absolute color(srgb r g b [/ a]) and relative color(from <orig> srgb r g b [/ a])
            if (std.ascii.eqlIgnoreCase(fname, "color")) {
                let toks: [12][]const u8 = ["", "", "", "", "", "", "", "", "", "", "", ""];
                const tn = c2dSplitTopLevelTokens(inner, toks[0..]);
                if (tn >= 6 && std.ascii.eqlIgnoreCase(toks[0], "from")) {
                    const orig = c2dParseColorFull(toks[1], current_col) orelse return null;
                    const space = toks[2];
                    if (!std.ascii.eqlIgnoreCase(space, "srgb") && !std.ascii.eqlIgnoreCase(space, "srgb-linear")) return null;
                    const r_v = c2dParseRelChannel(toks[3], orig, false, false) orelse return null;
                    const g_v = c2dParseRelChannel(toks[4], orig, false, false) orelse return null;
                    const b_v = c2dParseRelChannel(toks[5], orig, false, false) orelse return null;
                    let a_v: f64 = orig.a_f;
                    if (tn == 8 && std.mem.eql(u8, toks[6], "/")) {
                        a_v = c2dParseRelChannel(toks[7], orig, false, true) orelse return null;
                    } else if (tn != 6) {
                        return null;
                    }
                    if (std.ascii.eqlIgnoreCase(space, "srgb-linear")) {
                        return C2dParsedColor{ r_f: c2dLinearToSrgb(r_v), g_f: c2dLinearToSrgb(g_v), b_f: c2dLinearToSrgb(b_v), a_f: @max(0.0, @min(1.0, a_v)), is_css4: true };
                    }
                    return C2dParsedColor{ r_f: r_v, g_f: g_v, b_f: b_v, a_f: @max(0.0, @min(1.0, a_v)), is_css4: true };
                } else if (tn >= 4) {
                    const space = toks[0];
                    if (!std.ascii.eqlIgnoreCase(space, "srgb") && !std.ascii.eqlIgnoreCase(space, "srgb-linear")) return null;
                    const dummy = C2dParsedColor{ r_f: 0.0, g_f: 0.0, b_f: 0.0, a_f: 1.0, is_css4: true };
                    const r_v = c2dParseRelChannel(toks[1], dummy, false, false) orelse return null;
                    const g_v = c2dParseRelChannel(toks[2], dummy, false, false) orelse return null;
                    const b_v = c2dParseRelChannel(toks[3], dummy, false, false) orelse return null;
                    let a_v: f64 = 1.0;
                    if (tn == 6 && std.mem.eql(u8, toks[4], "/")) {
                        a_v = c2dParseRelChannel(toks[5], dummy, false, true) orelse return null;
                    } else if (tn != 4) {
                        return null;
                    }
                    if (std.ascii.eqlIgnoreCase(space, "srgb-linear")) {
                        return C2dParsedColor{ r_f: c2dLinearToSrgb(r_v), g_f: c2dLinearToSrgb(g_v), b_f: c2dLinearToSrgb(b_v), a_f: @max(0.0, @min(1.0, a_v)), is_css4: true };
                    }
                    return C2dParsedColor{ r_f: r_v, g_f: g_v, b_f: b_v, a_f: @max(0.0, @min(1.0, a_v)), is_css4: true };
                }
                return null;
            }

            // 3. Relative rgb(from <orig> r g b [/ a]) / rgba(from <orig> r g b [/ a])
            if (std.ascii.eqlIgnoreCase(fname, "rgb") || std.ascii.eqlIgnoreCase(fname, "rgba")) {
                let toks: [10][]const u8 = ["", "", "", "", "", "", "", "", "", ""];
                const tn = c2dSplitTopLevelTokens(inner, toks[0..]);
                if (tn >= 5 && std.ascii.eqlIgnoreCase(toks[0], "from")) {
                    const orig = c2dParseColorFull(toks[1], current_col) orelse return null;
                    const r_v = c2dParseRelChannel(toks[2], orig, true, false) orelse return null;
                    const g_v = c2dParseRelChannel(toks[3], orig, true, false) orelse return null;
                    const b_v = c2dParseRelChannel(toks[4], orig, true, false) orelse return null;
                    let a_v: f64 = orig.a_f;
                    if (tn == 7 && std.mem.eql(u8, toks[5], "/")) {
                        a_v = c2dParseRelChannel(toks[6], orig, true, true) orelse return null;
                    } else if (tn != 5) {
                        return null;
                    }
                    return C2dParsedColor{
                        r_f: @max(0.0, @min(1.0, r_v)),
                        g_f: @max(0.0, @min(1.0, g_v)),
                        b_f: @max(0.0, @min(1.0, b_v)),
                        a_f: @max(0.0, @min(1.0, a_v)),
                        is_css4: true,
                    };
                }
            }
        }
    }

    if (legacy := parseCanvasCssColorLegacy(s)) {
        return C2dParsedColor{
            r_f: @as(f64, @floatFromInt(legacy.r)) / 255.0,
            g_f: @as(f64, @floatFromInt(legacy.g)) / 255.0,
            b_f: @as(f64, @floatFromInt(legacy.b)) / 255.0,
            a_f: @as(f64, @floatFromInt(legacy.a)) / 255.0,
            is_css4: false,
        };
    }
    return null;
}


fn c2dReadColorChannelVal(ctx: *JSContext, v: JSValue, out_f: *f64): bool {
    if (v.tag == JS_TAG_INT || v.tag == JS_TAG_FLOAT64) {
        let f: f64 = 0.0;
        if (JS_ToFloat64(ctx, &f, v) < 0) {
            clearPendingException(ctx);
            return false;
        }
        if (!std.math.isFinite(f)) return false;
        out_f.* = f;
        return true;
    }
    if (v.tag == JS_TAG_OBJECT) {
        const val_p = unsafe { JS_GetPropertyStr(ctx, v, "value") };
        const unit_p = unsafe { JS_GetPropertyStr(ctx, v, "unit") };
        defer JS_FreeValue(ctx, val_p);
        defer JS_FreeValue(ctx, unit_p);
        if ((val_p.tag == JS_TAG_INT || val_p.tag == JS_TAG_FLOAT64) && unit_p.tag == JS_TAG_STRING) {
            let num: f64 = 0.0;
            if (JS_ToFloat64(ctx, &num, val_p) < 0 || !std.math.isFinite(num)) {
                clearPendingException(ctx);
                return false;
            }
            let ulen: usize = 0;
            const uptr = JS_ToCStringLen2(ctx, &ulen, unit_p, 0);
            if (uptr == null) {
                clearPendingException(ctx);
                return false;
            }
            defer JS_FreeCString(ctx, uptr);
            const u = unsafe { uptr.?[0..ulen] };
            if (std.ascii.eqlIgnoreCase(u, "percent")) {
                out_f.* = num / 100.0;
                return true;
            }
            if (std.ascii.eqlIgnoreCase(u, "number")) {
                out_f.* = num;
                return true;
            }
        }
    }
    return false;
}


pub fn c2dExtractColorObject(ctx: *JSContext, val: JSValue, out_r: *u8, out_g: *u8, out_b: *u8, out_a: *u8): bool {
    if (val.tag != JS_TAG_OBJECT) return false;
    const rv = unsafe { JS_GetPropertyStr(ctx, val, "r") };
    const gv = unsafe { JS_GetPropertyStr(ctx, val, "g") };
    const bv = unsafe { JS_GetPropertyStr(ctx, val, "b") };
    defer JS_FreeValue(ctx, rv);
    defer JS_FreeValue(ctx, gv);
    defer JS_FreeValue(ctx, bv);
    if (jsIsUndefined(rv) || jsIsUndefined(gv) || jsIsUndefined(bv)) return false;

    let rf: f64 = 0.0;
    let gf: f64 = 0.0;
    let bf: f64 = 0.0;
    if (!c2dReadColorChannelVal(ctx, rv, &rf)) return false;
    if (!c2dReadColorChannelVal(ctx, gv, &gf)) return false;
    if (!c2dReadColorChannelVal(ctx, bv, &bf)) return false;

    let af: f64 = 1.0;
    const alphav = unsafe { JS_GetPropertyStr(ctx, val, "alpha") };
    defer JS_FreeValue(ctx, alphav);
    if (!jsIsUndefined(alphav)) {
        if (!c2dReadColorChannelVal(ctx, alphav, &af)) return false;
    } else {
        const av = unsafe { JS_GetPropertyStr(ctx, val, "a") };
        defer JS_FreeValue(ctx, av);
        if (!jsIsUndefined(av)) {
            if (!c2dReadColorChannelVal(ctx, av, &af)) return false;
        }
    }

    out_r.* = @as(u8, @intFromFloat(@max(0.0, @min(255.0, @round(@max(0.0, @min(1.0, rf)) * 255.0)))));
    out_g.* = @as(u8, @intFromFloat(@max(0.0, @min(255.0, @round(@max(0.0, @min(1.0, gf)) * 255.0)))));
    out_b.* = @as(u8, @intFromFloat(@max(0.0, @min(255.0, @round(@max(0.0, @min(1.0, bf)) * 255.0)))));
    out_a.* = @as(u8, @intFromFloat(@max(0.0, @min(255.0, @round(@max(0.0, @min(1.0, af)) * 255.0)))));
    return true;
}


pub @c fn qjs_css_rgb_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target;
    if (argc < 3) return webidlThrowTypeError(ctx, "Failed to construct 'CSSRGB': 3 arguments required.");
    const obj = JS_NewObject(ctx);
    if (jsIsException(obj)) return obj;
    const r_v = getArg(argc, argv, 0);
    const g_v = getArg(argc, argv, 1);
    const b_v = getArg(argc, argv, 2);
    const a_v = if (argc >= 4 && !jsIsUndefined(getArg(argc, argv, 3))) getArg(argc, argv, 3) else jsFloat(1.0);
    unsafe {
        * = JS_SetPropertyStr(ctx, obj, "r", JS_DupValue(ctx, r_v));
        * = JS_SetPropertyStr(ctx, obj, "g", JS_DupValue(ctx, g_v));
        * = JS_SetPropertyStr(ctx, obj, "b", JS_DupValue(ctx, b_v));
        * = JS_SetPropertyStr(ctx, obj, "alpha", JS_DupValue(ctx, a_v));
    }
    return obj;
}


fn parseCanvasCssColorLegacy(raw_s: []const u8): (CssColor)? {
    const s = std.mem.trim(u8, raw_s, " \t\r\n");
    if (s.len == 0) return null;
    if (sys_c := c2dLookupSystemColor(s)) {
        return sys_c;
    }
    // Check functional color syntax: rgb/rgba/hsl/hsla (including EOF auto-close ')')
    if (lparen := std.mem.indexOfScalar(u8, s, '(')) {
        const fname = std.mem.trim(u8, s[0..lparen], " \t\r\n");
        const is_legacy_fn = std.ascii.eqlIgnoreCase(fname, "rgb") || std.ascii.eqlIgnoreCase(fname, "rgba") ||
            std.ascii.eqlIgnoreCase(fname, "hsl") || std.ascii.eqlIgnoreCase(fname, "hsla");
        if (is_legacy_fn) {
            const has_rparen = std.mem.indexOfScalar(u8, s[lparen + 1 ..], ')') != null;
            if (!has_rparen) {
                const inner = s[lparen + 1 ..];
                if (!c2dValidateFuncColorArgs(fname, inner)) return null;
                let buf: [256]u8 = undefined;
                if (s.len + 1 <= buf.len) {
                    @memcpy(buf[0..s.len], s);
                    buf[s.len] = ')';
                    return CssColor.parse(buf[0 .. s.len + 1]);
                }
            } else if (s[s.len - 1] == ')') {
                const inner = s[lparen + 1 .. s.len - 1];
                if (!c2dValidateFuncColorArgs(fname, inner)) return null;
            }
        }
    }
    return CssColor.parse(s);
}


fn parseCanvasCssColor(raw_s: []const u8): (CssColor)? {
    if (pc := c2dParseColorFull(raw_s, null)) {
        return CssColor{
            r: @as(u8, @intFromFloat(@max(0.0, @min(255.0, @round(pc.r_f * 255.0))))),
            g: @as(u8, @intFromFloat(@max(0.0, @min(255.0, @round(pc.g_f * 255.0))))),
            b: @as(u8, @intFromFloat(@max(0.0, @min(255.0, @round(pc.b_f * 255.0))))),
            a: @as(u8, @intFromFloat(@max(0.0, @min(255.0, @round(pc.a_f * 255.0))))),
        };
    }
    return null;
}


pub fn parseJsCssColor(ctx: *JSContext, val: JSValue): (CssColor)? {
    if (val.tag != JS_TAG_STRING) return null;
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (ptr == null) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return null;
    }
    defer JS_FreeCString(ctx, ptr);
    const s = std.mem.trim(u8, unsafe { ptr.?[0..len] }, " \t\r\n");
    if (s.len == 0) return null;
    return parseCanvasCssColor(s);
}


pub fn resolveCanvasCurrentColor(ctx: *JSContext, canvas_val: JSValue): CssColor {
    const black = CssColor{ r: 0, g: 0, b: 0, a: 255 };
    if (canvas_val.tag != JS_TAG_OBJECT) return black;
    const conn_v = unsafe { JS_GetPropertyStr(ctx, canvas_val, "isConnected") };
    const is_conn = jsToBool(ctx, conn_v);
    JS_FreeValue(ctx, conn_v);
    if (!is_conn) return black;

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const gcs = unsafe { JS_GetPropertyStr(ctx, g, "getComputedStyle") };
    defer JS_FreeValue(ctx, gcs);
    if (!JS_IsFunction(ctx, gcs)) return black;

    let args: [1]JSValue = [canvas_val];
    const cs = unsafe { JS_Call(ctx, gcs, g, 1, @ptrCast(&args[0])) };
    if (jsIsException(cs)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return black;
    }
    defer JS_FreeValue(ctx, cs);
    if (cs.tag != JS_TAG_OBJECT) return black;

    const col_v = unsafe { JS_GetPropertyStr(ctx, cs, "color") };
    defer JS_FreeValue(ctx, col_v);
    if (col := parseJsCssColor(ctx, col_v)) {
        return col;
    }
    return black;
}


pub fn parseJsCssColorForCanvas(ctx: *JSContext, val: JSValue, canvas_val: JSValue): (CssColor)? {
    if (val.tag != JS_TAG_STRING) return null;
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (ptr == null) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return null;
    }
    defer JS_FreeCString(ctx, ptr);
    const s = std.mem.trim(u8, unsafe { ptr.?[0..len] }, " \t\r\n");
    if (s.len == 0) return null;
    if (std.ascii.eqlIgnoreCase(s, "currentcolor")) {
        return resolveCanvasCurrentColor(ctx, canvas_val);
    }
    return parseCanvasCssColor(s);
}


pub fn isClearOutsideCompositeOp(op: []const u8): bool {
    return std.mem.eql(u8, op, "clear") ||
        std.mem.eql(u8, op, "copy") ||
        std.mem.eql(u8, op, "source-in") ||
        std.mem.eql(u8, op, "source-out") ||
        std.mem.eql(u8, op, "destination-in") ||
        std.mem.eql(u8, op, "destination-atop");
}


pub fn isValidCompositeOp(op: []const u8): bool {
    return std.mem.eql(u8, op, "source-over") ||
        std.mem.eql(u8, op, "source-in") ||
        std.mem.eql(u8, op, "source-out") ||
        std.mem.eql(u8, op, "source-atop") ||
        std.mem.eql(u8, op, "destination-over") ||
        std.mem.eql(u8, op, "destination-in") ||
        std.mem.eql(u8, op, "destination-out") ||
        std.mem.eql(u8, op, "destination-atop") ||
        std.mem.eql(u8, op, "lighter") ||
        std.mem.eql(u8, op, "copy") ||
        std.mem.eql(u8, op, "xor") ||
        std.mem.eql(u8, op, "clear") ||
        std.mem.eql(u8, op, "multiply") ||
        std.mem.eql(u8, op, "screen") ||
        std.mem.eql(u8, op, "overlay") ||
        std.mem.eql(u8, op, "darken") ||
        std.mem.eql(u8, op, "lighten") ||
        std.mem.eql(u8, op, "color-dodge") ||
        std.mem.eql(u8, op, "color-burn") ||
        std.mem.eql(u8, op, "hard-light") ||
        std.mem.eql(u8, op, "soft-light") ||
        std.mem.eql(u8, op, "difference") ||
        std.mem.eql(u8, op, "exclusion") ||
        std.mem.eql(u8, op, "hue") ||
        std.mem.eql(u8, op, "saturation") ||
        std.mem.eql(u8, op, "color") ||
        std.mem.eql(u8, op, "luminosity");
}
