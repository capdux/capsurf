// src/js/impl/canvas2d_impl.cp
// Native CP backend for Canvas2D Color Parsing (cap:css) & PNG Encoding (cap:image) (Phase 1316)

import { CssColor } from "cap:css";
import {
    Canvas2D as GfxCanvas2D,
    ColorRgba as GfxColorRgba,
    FillRule as GfxFillRule,
    StrokeStyle as GfxStrokeStyle,
    Path2D,
    PathCmdKind,
    fillPath,
    strokePath,
} from "cap:gfx";
import { PngCodec } from "../../render/png.cp";
import {
    JSContext,
    JSValue,
    JS_ToCStringLen2,
    JS_FreeCString,
    JS_ToInt32,
    JS_ToFloat64,
    JS_NewObject,
    JS_NewArray,
    JS_GetPropertyStr,
    JS_SetPropertyStr,
    JS_GetPropertyUint32,
    JS_SetPropertyUint32,
    JS_GetArrayBuffer,
    JS_GetTypedArrayBuffer,
    JS_GetException,
    JS_FreeValue,
    jsInt,
    jsFloat,
    jsNull,
    jsUndefined,
    jsNewString,
    jsIsException,
    jsIsUndefined,
    jsIsNull,
    defineMethod,
} from "../qjs_engine.cp";
import { webidlExtractBytes } from "../webidl_runtime.cp";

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

@c fn qjs_canvas2d_encode_png_data_url(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 3) return jsNewString(ctx, "data:image/png;base64,");
    let w_i: i32 = 0;
    let h_i: i32 = 0;
    * = JS_ToInt32(ctx, &w_i, unsafe { argv[0] });
    * = JS_ToInt32(ctx, &h_i, unsafe { argv[1] });
    if (w_i <= 0 || h_i <= 0) return jsNewString(ctx, "data:image/png;base64,");

    const alloc = std.heap.c_allocator;
    const raw = webidlExtractBytes(ctx, unsafe { argv[2] }, alloc) orelse return jsNewString(ctx, "data:image/png;base64,");
    defer alloc.free(raw);

    const png_bytes = PngCodec.encodeRgbaWithLevel(raw, @intCast(w_i), @intCast(h_i), 1);
    if (png_bytes.len == 0) return jsNewString(ctx, "data:image/png;base64,");

    const prefix = "data:image/png;base64,";
    const enc_len = std.base64.standard.Encoder.calcSize(png_bytes.len);
    const out = alloc.alloc(u8, prefix.len + enc_len) catch return jsNewString(ctx, "data:image/png;base64,");
    defer alloc.free(out);
    @memcpy(out[0..prefix.len], prefix);
    * = std.base64.standard.Encoder.encode(out[prefix.len..], png_bytes);
    return jsNewString(ctx, out);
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
    let path = Path2D.init();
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

fn readPropF64(ctx: *JSContext, obj: JSValue, prop: [*c]const u8, fallback: f64): f64 {
    const v = unsafe { JS_GetPropertyStr(ctx, obj, prop) };
    defer JS_FreeValue(ctx, v);
    if (jsIsUndefined(v) || jsIsNull(v)) return fallback;
    let res: f64 = fallback;
    if (JS_ToFloat64(ctx, &res, v) < 0) return fallback;
    return res;
}

fn readElemF64(ctx: *JSContext, arr: JSValue, idx: u32, fallback: f64): f64 {
    const v = JS_GetPropertyUint32(ctx, arr, idx);
    defer JS_FreeValue(ctx, v);
    if (jsIsUndefined(v) || jsIsNull(v)) return fallback;
    let res: f64 = fallback;
    if (JS_ToFloat64(ctx, &res, v) < 0) return fallback;
    return res;
}

fn txX(m: [6]f64, x: f64, y: f64): f64 {
    return m[0] * x + m[2] * y + m[4];
}

fn txY(m: [6]f64, x: f64, y: f64): f64 {
    return m[1] * x + m[3] * y + m[5];
}

fn appendJsOpsToPath2D(ctx: *JSContext, ops_val: JSValue, m: [6]f64, path: *Path2D, alloc: std.mem.Allocator) {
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
    let canvas_ptr = alloc.create(GfxCanvas2D) catch return jsUndefined();
    defer alloc.destroy(canvas_ptr);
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

    let path = Path2D.init();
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
    let canvas_ptr = alloc.create(GfxCanvas2D) catch return jsUndefined();
    defer alloc.destroy(canvas_ptr);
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

    let path = Path2D.init();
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
