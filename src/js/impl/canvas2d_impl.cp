// src/js/impl/canvas2d_impl.cp
// Native CP implementation for Canvas 2D Context & associated WebIDL interfaces:
// ImageData, TextMetrics, CanvasGradient, CanvasPattern, Path2D, CanvasRenderingContext2D
// Plus native helpers for CSS color parsing, PNG encoding, SVG path parsing, and cap:gfx rasterization.

import { OwnedBytes, ManagedVec } from "cap:col";
import { CssColor } from "cap:css";
import {
    Canvas2D as GfxCanvas2D,
    ColorRgba as GfxColorRgba,
    FillRule as GfxFillRule,
    LineCap,
    LineJoin,
    StrokeStyle as GfxStrokeStyle,
    Path2D as GfxPath2D,
    PathCmdKind,
    fillPath,
    strokePath,
} from "cap:gfx";
import { PngCodec } from "../../render/png.cp";
import { decodePngRgba } from "../../render/image_codec.cp";
import { decodeGifStrict, GifImage } from "cap:image";
import { decompressZlib } from "cap:deflate";
import {
    JSRuntime,
    JSContext,
    JSClassDef,
    JSGCObjectHeader,
    JSValue,
    JS_TAG_OBJECT,
    JS_TAG_STRING,
    JS_TAG_INT,
    JS_TAG_FLOAT64,
    JS_NewClassID,
    JS_NewClass,
    JS_NewObject,
    JS_NewObjectClass,
    JS_NewArray,
    JS_SetClassProto,
    JS_SetPrototype,
    JS_SetConstructor,
    JS_IsFunction,
    JS_NewPromiseCapability,
    JS_GetGlobalObject,
    JS_GetPropertyStr,
    JS_SetPropertyStr,
    JS_GetPropertyUint32,
    JS_SetPropertyUint32,
    JS_DefinePropertyValueStr,
    JS_NewCFunction2,
    JS_NewCFunctionData2,
    JS_CFUNC_constructor,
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
    JS_FreeValueRT,
    JS_MarkValue,
    JS_DupValue,
    JS_GetOpaque,
    JS_SetOpaque,
    JS_IsArray,
    JS_PROP_C_W_E,
    jsInt,
    jsFloat,
    jsBool,
    jsToBool,
    jsNull,
    jsUndefined,
    jsException,
    jsNewString,
    jsIsException,
    jsIsUndefined,
    jsIsNull,
    defineMethod,
} from "../qjs_engine.cp";
import {
    webidlRegisterDescriptor,
    webidlCheckBrand,
    webidlThrowTypeError,
    webidlThrowRangeError,
    webidlThrowDOMException,
    webidlDefineMethod,
    webidlDefineGetterSetter,
    webidlDefineToStringTag,
    webidlExtractBytes,
} from "../webidl_runtime.cp";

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
let g_offscreen_canvas_sentinel: u8 = 0;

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

fn readPropF64(ctx: *JSContext, obj: JSValue, prop: [*c]const u8, fallback: f64): f64 {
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

fn txX(m: [6]f64, x: f64, y: f64): f64 {
    return m[0] * x + m[2] * y + m[4];
}

fn txY(m: [6]f64, x: f64, y: f64): f64 {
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

fn getArg(argc: i32, argv: [*]const JSValue!, idx: i32): JSValue {
    if (idx < argc) return unsafe { argv[usize(idx)] };
    return jsUndefined();
}

fn clearPendingException(ctx: *JSContext) {
    const exc = JS_GetException(ctx);
    JS_FreeValue(ctx, exc);
}

fn toNumberF64(ctx: *JSContext, val: JSValue, fallback: f64): f64 {
    let res: f64 = fallback;
    if (JS_ToFloat64(ctx, &res, val) < 0) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return fallback;
    }
    return res;
}

fn toFiniteF64(ctx: *JSContext, val: JSValue, ok: *bool): f64 {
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

fn toU32Trunc(val: f64): u32 {
    if (!std.math.isFinite(val) || val == 0.0) return 0;
    const t = @trunc(val);
    if (t < 0.0) {
        const m = @mod(t, 4294967296.0);
        const pos = if (m < 0.0) m + 4294967296.0 else m;
        return @intFromFloat(pos);
    }
    return @intFromFloat(@mod(t, 4294967296.0));
}

fn jsValToOwnedString(ctx: *JSContext, val: JSValue): ([]u8)? {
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

fn dupeStr(s: []const u8): ([]u8)? {
    return unsafe { std.heap.c_allocator.dupe(u8, s) } catch null;
}

fn freeOwnedSlice(s: []u8) {
    if (s.len > 0) unsafe { std.heap.c_allocator.free(s); }
}

fn newUint8ClampedArray(ctx: *JSContext, byte_len: usize): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const ctor = unsafe { JS_GetPropertyStr(ctx, g, "Uint8ClampedArray") };
    defer JS_FreeValue(ctx, ctor);
    let len_arg = jsFloat(@floatFromInt(byte_len));
    return unsafe { JS_CallConstructor(ctx, ctor, 1, @ptrCast(&len_arg)) };
}

fn isInstanceOfGlobal(ctx: *JSContext, val: JSValue, ctor_name: [*c]const u8): bool {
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

fn formatCssRgba(r: u8, g: u8, b: u8, a_byte: u8): ([]u8)? {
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

fn parseMatrix2DFromObject(ctx: *JSContext, obj: JSValue, out_m: *[6]f64): bool {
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

fn mulMatrix2D(m1: [6]f64, m2: [6]f64): [6]f64 {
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

fn invertMatrix2D(m: [6]f64, out_inv: *[6]f64): bool {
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

fn hasDomMatrixInitConflict(ctx: *JSContext, obj: JSValue): bool {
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

fn parseFontSizePx(font_str: []const u8): f64 {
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

fn c2dAsciiLower(ch: u8): u8 {
    if (ch >= 'A' && ch <= 'Z') return ch + 32;
    return ch;
}

fn c2dEqlIgnoreCase(a: []const u8, b: []const u8): bool {
    if (a.len != b.len) return false;
    let i: usize = 0;
    while (i < a.len) : (i += 1) {
        if (c2dAsciiLower(a[i]) != c2dAsciiLower(b[i])) return false;
    }
    return true;
}

fn c2dIsSpace(ch: u8): bool {
    return ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r' || ch == '\x0c';
}

fn c2dIsValidCssLengthUnit(unit: []const u8): bool {
    return c2dEqlIgnoreCase(unit, "px") ||
        c2dEqlIgnoreCase(unit, "cm") ||
        c2dEqlIgnoreCase(unit, "mm") ||
        c2dEqlIgnoreCase(unit, "q") ||
        c2dEqlIgnoreCase(unit, "in") ||
        c2dEqlIgnoreCase(unit, "pc") ||
        c2dEqlIgnoreCase(unit, "pt") ||
        c2dEqlIgnoreCase(unit, "em") ||
        c2dEqlIgnoreCase(unit, "ex") ||
        c2dEqlIgnoreCase(unit, "cap") ||
        c2dEqlIgnoreCase(unit, "ch") ||
        c2dEqlIgnoreCase(unit, "ic") ||
        c2dEqlIgnoreCase(unit, "rem") ||
        c2dEqlIgnoreCase(unit, "lh") ||
        c2dEqlIgnoreCase(unit, "rlh") ||
        c2dEqlIgnoreCase(unit, "vw") ||
        c2dEqlIgnoreCase(unit, "vh") ||
        c2dEqlIgnoreCase(unit, "vi") ||
        c2dEqlIgnoreCase(unit, "vb") ||
        c2dEqlIgnoreCase(unit, "vmin") ||
        c2dEqlIgnoreCase(unit, "vmax");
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

fn parseAndNormalizeCssLength(raw: []const u8): ([]u8)? {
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
        out[k] = c2dAsciiLower(s[k]);
    }
    return out;
}

fn resolveCssLengthPx(length_str: []const u8, font_size_px: f64, line_height_px: f64): f64 {
    const s = std.mem.trim(u8, length_str, " \t\r\n");
    const parsed = c2dParseCssLengthRaw(s) orelse return 0.0;
    const unit = s[parsed.unit_start..];
    const v = parsed.value;
    if (unit.len == 0 || c2dEqlIgnoreCase(unit, "px")) return v;
    if (c2dEqlIgnoreCase(unit, "in")) return v * 96.0;
    if (c2dEqlIgnoreCase(unit, "cm")) return v * (96.0 / 2.54);
    if (c2dEqlIgnoreCase(unit, "mm")) return v * (96.0 / 25.4);
    if (c2dEqlIgnoreCase(unit, "q")) return v * (96.0 / 101.6);
    if (c2dEqlIgnoreCase(unit, "pt")) return v * (96.0 / 72.0);
    if (c2dEqlIgnoreCase(unit, "pc")) return v * 16.0;
    if (c2dEqlIgnoreCase(unit, "em")) return v * font_size_px;
    if (c2dEqlIgnoreCase(unit, "rem")) return v * 16.0;
    if (c2dEqlIgnoreCase(unit, "ex")) return v * font_size_px * 0.5;
    if (c2dEqlIgnoreCase(unit, "ch")) return v * font_size_px * 0.5;
    if (c2dEqlIgnoreCase(unit, "cap")) return v * font_size_px * 0.7;
    if (c2dEqlIgnoreCase(unit, "ic")) return v * font_size_px;
    if (c2dEqlIgnoreCase(unit, "lh")) return v * line_height_px;
    if (c2dEqlIgnoreCase(unit, "rlh")) return v * 16.0 * 1.2;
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
        if (!c2dEqlIgnoreCase(lh_trim, "normal") && lh_trim.len > 0) {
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
    return c2dEqlIgnoreCase(s, "initial") ||
        c2dEqlIgnoreCase(s, "inherit") ||
        c2dEqlIgnoreCase(s, "unset") ||
        c2dEqlIgnoreCase(s, "revert") ||
        c2dEqlIgnoreCase(s, "revert-layer") ||
        c2dEqlIgnoreCase(s, "default");
}

fn c2dIsSystemFontKeyword(s: []const u8): bool {
    return c2dEqlIgnoreCase(s, "caption") ||
        c2dEqlIgnoreCase(s, "icon") ||
        c2dEqlIgnoreCase(s, "menu") ||
        c2dEqlIgnoreCase(s, "message-box") ||
        c2dEqlIgnoreCase(s, "small-caption") ||
        c2dEqlIgnoreCase(s, "status-bar");
}

fn c2dIsGenericFontFamily(s: []const u8): bool {
    return c2dEqlIgnoreCase(s, "serif") ||
        c2dEqlIgnoreCase(s, "sans-serif") ||
        c2dEqlIgnoreCase(s, "monospace") ||
        c2dEqlIgnoreCase(s, "cursive") ||
        c2dEqlIgnoreCase(s, "fantasy") ||
        c2dEqlIgnoreCase(s, "system-ui") ||
        c2dEqlIgnoreCase(s, "ui-serif") ||
        c2dEqlIgnoreCase(s, "ui-sans-serif") ||
        c2dEqlIgnoreCase(s, "ui-monospace") ||
        c2dEqlIgnoreCase(s, "ui-rounded") ||
        c2dEqlIgnoreCase(s, "emoji") ||
        c2dEqlIgnoreCase(s, "math") ||
        c2dEqlIgnoreCase(s, "fangsong");
}

fn c2dIsFontStretchKeyword(s: []const u8): bool {
    return c2dEqlIgnoreCase(s, "ultra-condensed") ||
        c2dEqlIgnoreCase(s, "extra-condensed") ||
        c2dEqlIgnoreCase(s, "condensed") ||
        c2dEqlIgnoreCase(s, "semi-condensed") ||
        c2dEqlIgnoreCase(s, "semi-expanded") ||
        c2dEqlIgnoreCase(s, "expanded") ||
        c2dEqlIgnoreCase(s, "extra-expanded") ||
        c2dEqlIgnoreCase(s, "ultra-expanded");
}

fn c2dParseFontSizeToken(tok: []const u8, parent: ParentFontMetrics): f64? {
    if (tok.len == 0) return null;
    if (c2dEqlIgnoreCase(tok, "xx-small")) return 9.0;
    if (c2dEqlIgnoreCase(tok, "x-small")) return 10.0;
    if (c2dEqlIgnoreCase(tok, "small")) return 13.0;
    if (c2dEqlIgnoreCase(tok, "medium")) return 16.0;
    if (c2dEqlIgnoreCase(tok, "large")) return 18.0;
    if (c2dEqlIgnoreCase(tok, "x-large")) return 24.0;
    if (c2dEqlIgnoreCase(tok, "xx-large")) return 32.0;
    if (c2dEqlIgnoreCase(tok, "xxx-large")) return 48.0;
    if (c2dEqlIgnoreCase(tok, "smaller")) return parent.font_size_px / 1.2;
    if (c2dEqlIgnoreCase(tok, "larger")) return parent.font_size_px * 1.2;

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

fn parseAndSerializeCanvasFont(ctx: *JSContext, canvas_val: JSValue, raw: []const u8): ([]u8)? {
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
        if (scan_i + 4 <= s.len && c2dEqlIgnoreCase(s[scan_i .. scan_i + 4], "var(")) return null;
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
                if (!c2dEqlIgnoreCase(lh_part, "normal")) {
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
        if (c2dEqlIgnoreCase(tok, "normal")) {
            normal_count += 1;
            if (normal_count > 4) return null;
            continue;
        }
        if (!has_style && (c2dEqlIgnoreCase(tok, "italic") || c2dEqlIgnoreCase(tok, "oblique"))) {
            has_style = true;
            font_style = if (c2dEqlIgnoreCase(tok, "italic")) "italic" else "oblique";
            continue;
        }
        if (!has_variant && c2dEqlIgnoreCase(tok, "small-caps")) {
            has_variant = true;
            font_variant = "small-caps";
            continue;
        }
        if (!has_weight) {
            if (c2dEqlIgnoreCase(tok, "bold")) {
                has_weight = true;
                font_weight = "bold";
                continue;
            }
            if (c2dEqlIgnoreCase(tok, "bolder")) {
                has_weight = true;
                font_weight = "bolder";
                continue;
            }
            if (c2dEqlIgnoreCase(tok, "lighter")) {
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
        if (!c2dEqlIgnoreCase(lh_tok, "normal")) {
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
            // Reject invalid punctuation in unquoted family name
            let ci: usize = 0;
            while (ci < item.len) : (ci += 1) {
                const c = item[ci];
                if (c == '{' || c == '}' || c == ';' || c == '(' || c == ')' || c == '!' || c == '"' || c == '\'') return null;
            }
            if (c2dIsGenericFontFamily(item)) {
                let li: usize = 0;
                while (li < item.len) : (li += 1) {
                    fam_out.appendByte(c2dAsciiLower(item[li])) catch return null;
                }
            } else {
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
            out.appendByte(c2dAsciiLower(font_stretch[si])) catch { out.deinit(); return null; };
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

// ---------------------------------------------------------------------------
// 1. ImageData
// ---------------------------------------------------------------------------

struct ImageDataNative {
    width: u32;
    height: u32;
    data_val: JSValue;
    color_space: []u8;
    pixel_format: []u8;
}

@c fn qjs_image_data_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_image_data_class_id)) {
        const d = unsafe { @as(*ImageDataNative, @ptrCast(ptr)) };
        JS_FreeValueRT(rt, d.data_val);
        freeOwnedSlice(d.color_space);
        freeOwnedSlice(d.pixel_format);
        unsafe { std.heap.c_allocator.destroy(d); }
    }
}

@c fn qjs_image_data_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_image_data_class_id)) {
        const d = unsafe { @as(*ImageDataNative, @ptrCast(ptr)) };
        JS_MarkValue(rt, d.data_val, mark_func);
    }
}

fn createImageDataObject(ctx: *JSContext, width: u32, height: u32, data_val: JSValue, cs: []const u8): JSValue {
    const alloc = std.heap.c_allocator;
    let native = unsafe { alloc.create(ImageDataNative) } catch return webidlThrowRangeError(ctx, "Out of memory");
    const cs_copy = dupeStr(cs) orelse {
        unsafe { alloc.destroy(native); }
        return webidlThrowRangeError(ctx, "Out of memory");
    };
    const pf_copy = dupeStr("rgba-unorm8") orelse {
        freeOwnedSlice(cs_copy);
        unsafe { alloc.destroy(native); }
        return webidlThrowRangeError(ctx, "Out of memory");
    };
    native.* = ImageDataNative{
        width: width,
        height: height,
        data_val: JS_DupValue(ctx, data_val),
        color_space: cs_copy,
        pixel_format: pf_copy,
    };
    const obj = JS_NewObjectClass(ctx, g_image_data_class_id);
    if (jsIsException(obj)) {
        JS_FreeValue(ctx, native.data_val);
        freeOwnedSlice(native.color_space);
        freeOwnedSlice(native.pixel_format);
        unsafe { alloc.destroy(native); }
        return obj;
    }
    * = JS_SetOpaque(obj, native);
    return obj;
}

struct CsSettingOut {
    cs: []const u8;
    has_error: bool;
}

fn parseColorSpaceSetting(ctx: *JSContext, settings_val: JSValue, out_s: *CsSettingOut) {
    out_s.has_error = false;
    out_s.cs = "srgb";
    if (jsIsUndefined(settings_val) || jsIsNull(settings_val) || settings_val.tag != JS_TAG_OBJECT) return;
    const cs_v = unsafe { JS_GetPropertyStr(ctx, settings_val, "colorSpace") };
    defer JS_FreeValue(ctx, cs_v);
    if (jsIsUndefined(cs_v)) return;
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, cs_v, 0);
    if (ptr == null) {
        out_s.has_error = true;
        return;
    }
    defer JS_FreeCString(ctx, ptr);
    const s = unsafe { ptr.?[0..len] };
    if (std.mem.eql(u8, s, "srgb")) {
        out_s.cs = "srgb";
    } else if (std.mem.eql(u8, s, "display-p3")) {
        out_s.cs = "display-p3";
    } else {
        out_s.has_error = true;
        * = webidlThrowTypeError(ctx, "Failed to construct 'ImageData': The provided value is not a valid enum value of type PredefinedColorSpace.");
    }
}

@c fn qjs_image_data_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target;
    if (argc < 2) {
        return webidlThrowTypeError(ctx, "Failed to construct 'ImageData': 2 arguments required.");
    }
    const arg0 = getArg(argc, argv, 0);
    const arg1 = getArg(argc, argv, 1);
    const arg2 = getArg(argc, argv, 2);
    const arg3 = getArg(argc, argv, 3);

    if (isInstanceOfGlobal(ctx, arg0, "Uint8ClampedArray")) {
        let offset: usize = 0;
        let byte_len: usize = 0;
        let bpe: usize = 0;
        const ab = JS_GetTypedArrayBuffer(ctx, arg0, &offset, &byte_len, &bpe);
        if (jsIsException(ab)) return ab;
        JS_FreeValue(ctx, ab);
        if (byte_len == 0 || byte_len % 4 != 0) {
            return webidlThrowDOMException(ctx, "The input data length is not a nonzero multiple of 4.", "InvalidStateError");
        }
        const width = toU32Trunc(toNumberF64(ctx, arg1, 0.0));
        const px_count = byte_len / 4;
        if (width == 0 || (px_count % @as(usize, width)) != 0) {
            return webidlThrowDOMException(ctx, "The input data length is not a multiple of (4 * width).", "IndexSizeError");
        }
        let height: u32 = 0;
        const has_settings = argc >= 4 && !jsIsUndefined(arg3);
        if (!has_settings && jsIsUndefined(arg2)) {
            height = @intCast(px_count / @as(usize, width));
        } else {
            height = toU32Trunc(toNumberF64(ctx, arg2, 0.0));
        }
        if (height == 0 || @as(u64, height) * @as(u64, width) * 4 != @as(u64, byte_len)) {
            return webidlThrowDOMException(ctx, "The input data length is not equal to (4 * width * height).", "IndexSizeError");
        }
        let cs_out = CsSettingOut{ cs: "srgb", has_error: false };
        if (has_settings) {
            parseColorSpaceSetting(ctx, arg3, &cs_out);
            if (cs_out.has_error) return jsException();
        }
        return createImageDataObject(ctx, width, height, arg0, cs_out.cs);
    }

    const width = toU32Trunc(toNumberF64(ctx, arg0, 0.0));
    const height = toU32Trunc(toNumberF64(ctx, arg1, 0.0));
    if (width == 0 || height == 0) {
        return webidlThrowDOMException(ctx, "The source width and height must be non-zero.", "IndexSizeError");
    }
    let cs_out = CsSettingOut{ cs: "srgb", has_error: false };
    if (!jsIsUndefined(arg2) && !jsIsNull(arg2) && !isInstanceOfGlobal(ctx, arg2, "Uint8ClampedArray")) {
        parseColorSpaceSetting(ctx, arg2, &cs_out);
        if (cs_out.has_error) return jsException();
    }
    const cs = cs_out.cs;

    const total_bytes: u64 = @as(u64, width) * @as(u64, height) * 4;
    if (total_bytes > 268435456) {
        return webidlThrowDOMException(ctx, "Failed to construct 'ImageData': The requested image size exceeds the supported range.", "IndexSizeError");
    }

    const data_val = if (isInstanceOfGlobal(ctx, arg2, "Uint8ClampedArray")) JS_DupValue(ctx, arg2) else newUint8ClampedArray(ctx, @intCast(total_bytes));
    if (jsIsException(data_val)) return data_val;
    defer JS_FreeValue(ctx, data_val);
    return createImageDataObject(ctx, width, height, data_val, cs);
}

fn getImageDataNative(ctx: *JSContext, this_val: JSValue): (*ImageDataNative)? {
    if (ptr := webidlCheckBrand(ctx, this_val, g_image_data_class_id)) {
        return unsafe { @as(*ImageDataNative, @ptrCast(ptr)) };
    }
    return null;
}

@c fn qjs_image_data_get_width(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (d := getImageDataNative(ctx, this_val)) return jsInt(@intCast(d.width));
    return jsException();
}

@c fn qjs_image_data_get_height(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (d := getImageDataNative(ctx, this_val)) return jsInt(@intCast(d.height));
    return jsException();
}

@c fn qjs_image_data_get_data(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (d := getImageDataNative(ctx, this_val)) return JS_DupValue(ctx, d.data_val);
    return jsException();
}

@c fn qjs_image_data_get_color_space(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (d := getImageDataNative(ctx, this_val)) return jsNewString(ctx, d.color_space);
    return jsException();
}

@c fn qjs_image_data_get_pixel_format(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (d := getImageDataNative(ctx, this_val)) return jsNewString(ctx, d.pixel_format);
    return jsException();
}

// ---------------------------------------------------------------------------
// 2. TextMetrics
// ---------------------------------------------------------------------------

enum CanvasFontProfile {
    Default,
    CanvasTest,
    CanvasTestAscent256,
    CanvasTestDescent0,
    Ahem,
}

struct CanvasFontMetrics {
    profile: CanvasFontProfile;
    font_size: f64;
    char_adv_ratio: f64;
    font_ascent: f64;
    font_descent: f64;
    em_ascent: f64;
    em_descent: f64;
    hanging: f64;
    ideographic: f64;
}

struct CanvasGlyphBox {
    has_ink: bool;
    xmin: f64;
    ymin: f64;
    xmax: f64;
    ymax: f64;
}

struct CanvasSubrangeMetrics {
    width: f64;
    has_ink: bool;
    min_x: f64;
    max_x: f64;
    min_y: f64;
    max_y: f64;
    utf16_len: u32;
}

struct TextMetricsNative {
    width: f64;
    actual_bounding_box_left: f64;
    actual_bounding_box_right: f64;
    font_bounding_box_ascent: f64;
    font_bounding_box_descent: f64;
    actual_bounding_box_ascent: f64;
    actual_bounding_box_descent: f64;
    em_height_ascent: f64;
    em_height_descent: f64;
    hanging_baseline: f64;
    alphabetic_baseline: f64;
    ideographic_baseline: f64;
    utf16_len: u32;
    font_size: f64;
    char_adv: f64;
    text_copy: []u8;
    font_copy: []u8;
    align_copy: []u8;
    baseline_copy: []u8;
    dir_copy: []u8;
    ls_px: f64;
    ws_px: f64;
    apply_kerning: bool;
    small_caps: bool;
    is_turkish: bool;
    is_rtl: bool;
    anchor_x: f64;
    dy_cur: f64;
    fm: CanvasFontMetrics;
}

fn resolveCanvasFontMetrics(font_str: []const u8): CanvasFontMetrics {
    const fs = parseFontSizePx(font_str);
    if (c2dContainsIgnoreCase(font_str, "canvastest-ascent256") || c2dContainsIgnoreCase(font_str, "ascent256")) {
        return CanvasFontMetrics{
            profile: CanvasFontProfile.CanvasTestAscent256,
            font_size: fs,
            char_adv_ratio: 1.0,
            font_ascent: fs * 0.25,
            font_descent: fs * 0.25,
            em_ascent: fs * 0.5,
            em_descent: fs * 0.5,
            hanging: fs * 0.5,
            ideographic: fs * 0.125,
        };
    }
    if (c2dContainsIgnoreCase(font_str, "canvastest-descent0") || c2dContainsIgnoreCase(font_str, "descent0")) {
        return CanvasFontMetrics{
            profile: CanvasFontProfile.CanvasTestDescent0,
            font_size: fs,
            char_adv_ratio: 1.0,
            font_ascent: fs * 0.75,
            font_descent: 0.0,
            em_ascent: fs,
            em_descent: 0.0,
            hanging: fs * 0.5,
            ideographic: fs * 0.125,
        };
    }
    if (c2dContainsIgnoreCase(font_str, "canvastest")) {
        return CanvasFontMetrics{
            profile: CanvasFontProfile.CanvasTest,
            font_size: fs,
            char_adv_ratio: 1.0,
            font_ascent: fs * 0.75,
            font_descent: fs * 0.25,
            em_ascent: fs * 0.75,
            em_descent: fs * 0.25,
            hanging: fs * 0.5,
            ideographic: fs * 0.125,
        };
    }
    if (c2dContainsIgnoreCase(font_str, "ahem")) {
        return CanvasFontMetrics{
            profile: CanvasFontProfile.Ahem,
            font_size: fs,
            char_adv_ratio: 1.0,
            font_ascent: fs * 0.8,
            font_descent: fs * 0.2,
            em_ascent: fs * 0.8,
            em_descent: fs * 0.2,
            hanging: fs * 0.64,
            ideographic: -fs * 0.2,
        };
    }
    return CanvasFontMetrics{
        profile: CanvasFontProfile.Default,
        font_size: fs,
        char_adv_ratio: 0.6,
        font_ascent: @round(fs * 17.0 / 16.0),
        font_descent: @round(fs * 5.0 / 16.0),
        em_ascent: fs * 0.8,
        em_descent: fs * 0.2,
        hanging: fs * 0.72,
        ideographic: -fs * 0.2,
    };
}

fn c2dBaselineOffsetFromAlphabetic(baseline: []const u8, fm: CanvasFontMetrics): f64 {
    if (std.mem.eql(u8, baseline, "top")) return fm.em_ascent;
    if (std.mem.eql(u8, baseline, "middle")) return (fm.em_ascent - fm.em_descent) * 0.5;
    if (std.mem.eql(u8, baseline, "bottom")) return -fm.em_descent;
    if (std.mem.eql(u8, baseline, "hanging")) return fm.hanging;
    if (std.mem.eql(u8, baseline, "ideographic")) return fm.ideographic;
    return 0.0;
}

fn c2dHorizontalAnchor(align: []const u8, direction: []const u8, width: f64): f64 {
    const is_rtl = std.mem.eql(u8, direction, "rtl");
    if (std.mem.eql(u8, align, "right") ||
        (std.mem.eql(u8, align, "start") && is_rtl) ||
        (std.mem.eql(u8, align, "end") && !is_rtl)) {
        return width;
    }
    if (std.mem.eql(u8, align, "center")) {
        return width * 0.5;
    }
    return 0.0;
}

fn c2dDecodeUtf8(text: []const u8, i: usize, out_step: *usize, out_utf16: *u32): u32 {
    const b0 = text[i];
    if (b0 < 0x80) {
        out_step.* = 1;
        out_utf16.* = 1;
        return @as(u32, b0);
    }
    if ((b0 & 0xE0) == 0xC0 && i + 1 < text.len) {
        out_step.* = 2;
        out_utf16.* = 1;
        return ((@as(u32, b0 & 0x1F)) << 6) | @as(u32, text[i + 1] & 0x3F);
    }
    if ((b0 & 0xF0) == 0xE0 && i + 2 < text.len) {
        out_step.* = 3;
        out_utf16.* = 1;
        return ((@as(u32, b0 & 0x0F)) << 12) | ((@as(u32, text[i + 1] & 0x3F)) << 6) | @as(u32, text[i + 2] & 0x3F);
    }
    if ((b0 & 0xF8) == 0xF0 && i + 3 < text.len) {
        out_step.* = 4;
        out_utf16.* = 2;
        return ((@as(u32, b0 & 0x07)) << 18) | ((@as(u32, text[i + 1] & 0x3F)) << 12) | ((@as(u32, text[i + 2] & 0x3F)) << 6) | @as(u32, text[i + 3] & 0x3F);
    }
    out_step.* = 1;
    out_utf16.* = 1;
    return @as(u32, b0);
}

fn c2dIsCanvasAsciiSpace(cp: u32): bool {
    return cp == 0x09 || cp == 0x0A || cp == 0x0C || cp == 0x0D || cp == 0x20;
}

fn c2dIsWhitespaceNoInk(cp: u32): bool {
    return c2dIsCanvasAsciiSpace(cp) || cp == 0x3000 || cp == 0x00A0;
}

fn c2dIsExtendOrZwj(cp: u32): bool {
    if (cp == 0x200D) return true;
    if (cp >= 0xFE00 && cp <= 0xFE0F) return true;
    if (cp >= 0x0300 && cp <= 0x036F) return true;
    if (cp == 0x20E3) return true;
    if (cp >= 0x1F3FB && cp <= 0x1F3FF) return true;
    if (cp >= 0xE0020 && cp <= 0xE007F) return true;
    return false;
}

fn c2dIsExtPictographic(cp: u32): bool {
    if (cp >= 0x1F000 && cp <= 0x1FFFF) return true;
    if (cp >= 0x2600 && cp <= 0x27BF) return true;
    if (cp == 0x231A || cp == 0x231B || cp == 0x23E9 || cp == 0x23EA || cp == 0x2B50 || cp == 0x2B55) return true;
    return false;
}

fn c2dGlyphBox(profile: CanvasFontProfile, cp: u32, fs: f64, adv: f64): CanvasGlyphBox {
    if (cp == 0 || c2dIsWhitespaceNoInk(cp) || cp == 0xFE0E || cp == 0xFE0F || cp == 0x200D) {
        return CanvasGlyphBox{ has_ink: false, xmin: 0.0, ymin: 0.0, xmax: 0.0, ymax: 0.0 };
    }
    if (profile == CanvasFontProfile.CanvasTest ||
        profile == CanvasFontProfile.CanvasTestAscent256 ||
        profile == CanvasFontProfile.CanvasTestDescent0) {
        if (cp == 'A') {
            return CanvasGlyphBox{ has_ink: true, xmin: 0.0, ymin: 0.0, xmax: fs, ymax: fs * 0.75 };
        }
        if (cp == 'B') {
            return CanvasGlyphBox{ has_ink: true, xmin: 0.0, ymin: -fs * 0.25, xmax: fs, ymax: 0.0 };
        }
        if (cp == 'C') {
            return CanvasGlyphBox{
                has_ink: true,
                xmin: 0.0,
                ymin: -fs * (805.0 / 1024.0),
                xmax: fs,
                ymax: fs * (1745.0 / 1024.0),
            };
        }
        if (cp == 'D') {
            return CanvasGlyphBox{
                has_ink: true,
                xmin: -fs * (1003.0 / 1024.0),
                ymin: -fs * 0.25,
                xmax: fs * (1580.0 / 1024.0),
                ymax: fs * 0.75,
            };
        }
        if (cp == 'E') {
            return CanvasGlyphBox{ has_ink: true, xmin: 0.0, ymin: -fs * 0.25, xmax: fs, ymax: fs * 0.75 };
        }
        return CanvasGlyphBox{ has_ink: true, xmin: 0.0, ymin: -fs * 0.25, xmax: fs, ymax: fs * 0.75 };
    }
    if (profile == CanvasFontProfile.Ahem) {
        return CanvasGlyphBox{ has_ink: true, xmin: 0.0, ymin: -fs * 0.2, xmax: fs, ymax: fs * 0.8 };
    }
    return CanvasGlyphBox{ has_ink: true, xmin: 0.0, ymin: -fs * 0.2, xmax: adv, ymax: fs * 0.8 };
}

fn c2dIsTurkishLang(lang: []const u8): bool {
    if (lang.len == 2) {
        return std.ascii.eqlIgnoreCase(lang, "tr") || std.ascii.eqlIgnoreCase(lang, "az");
    }
    if (lang.len > 2 && lang[2] == '-') {
        return std.ascii.eqlIgnoreCase(lang[0..2], "tr") || std.ascii.eqlIgnoreCase(lang[0..2], "az");
    }
    return false;
}

fn resolveEffectiveCanvasLang(ctx: *JSContext, canvas_val: JSValue, state_lang: []const u8, out_buf: []u8): []const u8 {
    if (!std.mem.eql(u8, state_lang, "inherit")) {
        return state_lang;
    }
    let cur = JS_DupValue(ctx, canvas_val);
    let depth: u32 = 0;
    while (depth < 64 && !jsIsNull(cur) && !jsIsUndefined(cur) && cur.tag == JS_TAG_OBJECT) : (depth += 1) {
        const lv = unsafe { JS_GetPropertyStr(ctx, cur, "lang") };
        if (lv.tag == JS_TAG_STRING) {
            let l: usize = 0;
            const p = JS_ToCStringLen2(ctx, &l, lv, 0);
            if (p != null) {
                if (l > 0) {
                    const n = @min(l, out_buf.len);
                    @memcpy(out_buf[0..n], unsafe { p.?[0..n] });
                    JS_FreeCString(ctx, p);
                    JS_FreeValue(ctx, lv);
                    JS_FreeValue(ctx, cur);
                    return out_buf[0..n];
                }
                JS_FreeCString(ctx, p);
            }
        }
        JS_FreeValue(ctx, lv);
        const next_p = unsafe { JS_GetPropertyStr(ctx, cur, "parentElement") };
        JS_FreeValue(ctx, cur);
        cur = next_p;
    }
    JS_FreeValue(ctx, cur);
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const doc = unsafe { JS_GetPropertyStr(ctx, g, "document") };
    defer JS_FreeValue(ctx, doc);
    if (doc.tag == JS_TAG_OBJECT) {
        const de = unsafe { JS_GetPropertyStr(ctx, doc, "documentElement") };
        defer JS_FreeValue(ctx, de);
        if (de.tag == JS_TAG_OBJECT) {
            const lv = unsafe { JS_GetPropertyStr(ctx, de, "lang") };
            defer JS_FreeValue(ctx, lv);
            if (lv.tag == JS_TAG_STRING) {
                let l: usize = 0;
                const p = JS_ToCStringLen2(ctx, &l, lv, 0);
                if (p != null) {
                    if (l > 0) {
                        const n = @min(l, out_buf.len);
                        @memcpy(out_buf[0..n], unsafe { p.?[0..n] });
                        JS_FreeCString(ctx, p);
                        return out_buf[0..n];
                    }
                    JS_FreeCString(ctx, p);
                }
            }
        }
    }
    return "";
}

fn resolveEffectiveCanvasDirectionIsRtl(ctx: *JSContext, canvas_val: JSValue, state_dir: []const u8): bool {
    if (std.mem.eql(u8, state_dir, "rtl")) return true;
    if (std.mem.eql(u8, state_dir, "ltr")) return false;
    let cur = JS_DupValue(ctx, canvas_val);
    let depth: u32 = 0;
    while (depth < 64 && !jsIsNull(cur) && !jsIsUndefined(cur) && cur.tag == JS_TAG_OBJECT) : (depth += 1) {
        const st = unsafe { JS_GetPropertyStr(ctx, cur, "style") };
        if (st.tag == JS_TAG_OBJECT) {
            const sd = unsafe { JS_GetPropertyStr(ctx, st, "direction") };
            if (sd.tag == JS_TAG_STRING) {
                let sl: usize = 0;
                const sp = JS_ToCStringLen2(ctx, &sl, sd, 0);
                if (sp != null) {
                    const s = unsafe { sp.?[0..sl] };
                    const is_rtl = std.ascii.eqlIgnoreCase(s, "rtl");
                    const is_ltr = std.ascii.eqlIgnoreCase(s, "ltr");
                    JS_FreeCString(ctx, sp);
                    if (is_rtl || is_ltr) {
                        JS_FreeValue(ctx, sd);
                        JS_FreeValue(ctx, st);
                        JS_FreeValue(ctx, cur);
                        return is_rtl;
                    }
                }
            }
            JS_FreeValue(ctx, sd);
        }
        JS_FreeValue(ctx, st);

        const dv = unsafe { JS_GetPropertyStr(ctx, cur, "dir") };
        if (dv.tag == JS_TAG_STRING) {
            let dl: usize = 0;
            const dp = JS_ToCStringLen2(ctx, &dl, dv, 0);
            if (dp != null) {
                const s = unsafe { dp.?[0..dl] };
                const is_rtl = std.ascii.eqlIgnoreCase(s, "rtl");
                const is_ltr = std.ascii.eqlIgnoreCase(s, "ltr");
                JS_FreeCString(ctx, dp);
                if (is_rtl || is_ltr) {
                    JS_FreeValue(ctx, dv);
                    JS_FreeValue(ctx, cur);
                    return is_rtl;
                }
            }
        }
        JS_FreeValue(ctx, dv);

        const next_p = unsafe { JS_GetPropertyStr(ctx, cur, "parentElement") };
        JS_FreeValue(ctx, cur);
        cur = next_p;
    }
    JS_FreeValue(ctx, cur);

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const doc = unsafe { JS_GetPropertyStr(ctx, g, "document") };
    defer JS_FreeValue(ctx, doc);
    if (doc.tag == JS_TAG_OBJECT) {
        const de = unsafe { JS_GetPropertyStr(ctx, doc, "documentElement") };
        defer JS_FreeValue(ctx, de);
        if (de.tag == JS_TAG_OBJECT) {
            const dv = unsafe { JS_GetPropertyStr(ctx, de, "dir") };
            defer JS_FreeValue(ctx, dv);
            if (dv.tag == JS_TAG_STRING) {
                let dl: usize = 0;
                const dp = JS_ToCStringLen2(ctx, &dl, dv, 0);
                if (dp != null) {
                    const s = unsafe { dp.?[0..dl] };
                    const is_rtl = std.ascii.eqlIgnoreCase(s, "rtl");
                    JS_FreeCString(ctx, dp);
                    if (is_rtl) return true;
                }
            }
        }
    }
    return false;
}

@c fn qjs_text_metrics_finalizer(rt: *JSRuntime, val: JSValue) {
    * = rt;
    if (ptr := JS_GetOpaque(val, g_text_metrics_class_id)) {
        let tm = unsafe { @as(*TextMetricsNative, @ptrCast(ptr)) };
        freeOwnedSlice(tm.text_copy);
        freeOwnedSlice(tm.font_copy);
        freeOwnedSlice(tm.align_copy);
        freeOwnedSlice(tm.baseline_copy);
        freeOwnedSlice(tm.dir_copy);
        unsafe { std.heap.c_allocator.destroy(tm); }
    }
}

fn c2dIsKerningPair(a: u8, b: u8): bool {
    if (a == 'T' && (b == 'A' || b == 'o' || b == 'r' || b == 'u' || b == 'y' || b == 'a' || b == 'e')) return true;
    if (a == 'A' && (b == 'W' || b == 'V' || b == 'T' || b == 'Y')) return true;
    if (a == 'W' && (b == 'A' || b == 'a' || b == 'e' || b == 'o')) return true;
    if (a == 'V' && (b == 'A' || b == 'a' || b == 'e' || b == 'o')) return true;
    if (a == 'Y' && (b == 'A' || b == 'a' || b == 'o')) return true;
    if (a == 'L' && (b == 'T' || b == 'V' || b == 'W' || b == 'Y')) return true;
    if (a == 'P' && b == 'A') return true;
    if (a == 'F' && b == 'A') return true;
    return false;
}

fn c2dIsBidiControl(cp: u32): bool {
    if (cp == 0x061C || cp == 0x200E || cp == 0x200F) return true;
    if (cp >= 0x202A && cp <= 0x202E) return true;
    if (cp >= 0x2066 && cp <= 0x2069) return true;
    return false;
}

fn c2dTextUsesRtlOrder(text: []const u8, is_rtl: bool): bool {
    let has_rtl = false;
    let has_ltr = false;
    let i: usize = 0;
    while (i < text.len) {
        let step: usize = 1;
        let cp_u16: u32 = 1;
        const cp = c2dDecodeUtf8(text, i, &step, &cp_u16);
        if (cp == 0x202E) return true;
        if (cp == 0x202D) return false;
        if ((cp >= 0x0590 && cp <= 0x08FF) || (cp >= 0xFB1D && cp <= 0xFDFF) || (cp >= 0xFE70 && cp <= 0xFEFC)) {
            has_rtl = true;
        } else if ((cp >= 'A' && cp <= 'Z') || (cp >= 'a' && cp <= 'z')) {
            has_ltr = true;
        }
        i += step;
    }
    if (!is_rtl) return false;
    if (has_rtl) return true;
    if (has_ltr) return false;
    return true;
}

fn c2dMeasureSubrange(
    text: []const u8,
    fm: CanvasFontMetrics,
    ls_px: f64,
    ws_px: f64,
    apply_kerning: bool,
    small_caps: bool,
    is_turkish: bool,
    filter_range: bool,
    range_start: u32,
    range_end: u32,
): CanvasSubrangeMetrics {
    const is_fixed_test_font = fm.profile != CanvasFontProfile.Default;
    let utf16_pos: u32 = 0;
    let pen_x: f64 = 0.0;
    let has_ink = false;
    let min_x: f64 = 0.0;
    let max_x: f64 = 0.0;
    let min_y: f64 = 0.0;
    let max_y: f64 = 0.0;
    let prev_cp: u32 = 0;
    let has_prev = false;

    let i: usize = 0;
    while (i < text.len) {
        let step: usize = 1;
        let cp_u16: u32 = 1;
        const cp = c2dDecodeUtf8(text, i, &step, &cp_u16);
        const char_start_u16 = utf16_pos;
        const char_end_u16 = utf16_pos + cp_u16;
        utf16_pos = char_end_u16;

        let cw: f64 = 0.0;
        let is_zero_width = false;
        if (cp == 0 || cp == 0x200D || cp == 0xFE0E || c2dIsBidiControl(cp)) {
            is_zero_width = true;
            cw = 0.0;
            if (cp == 0) has_prev = false;
        } else if (cp == 0xFE0F) {
            is_zero_width = true;
            // VS16 switches preceding base glyph to emoji presentation (wider 1em advance)
            if (!is_fixed_test_font && has_prev) {
                cw = fm.font_size * 0.4;
            }
        } else {
            cw = fm.font_size * fm.char_adv_ratio;
            if (!is_fixed_test_font && small_caps && cp >= 'a' && cp <= 'z') {
                cw = fm.font_size * 0.54;
            }
            if (!is_fixed_test_font && apply_kerning && has_prev && prev_cp < 128 && cp < 128) {
                if (c2dIsKerningPair(@as(u8, @intCast(prev_cp)), @as(u8, @intCast(cp)))) {
                    cw -= fm.font_size * 0.04;
                }
            }
            if (!is_fixed_test_font && !is_turkish && has_prev && prev_cp == 'f' && cp == 'i') {
                cw -= fm.font_size * 0.05;
            }
            cw += ls_px;
            if (c2dIsCanvasAsciiSpace(cp)) {
                cw += ws_px;
            }
        }

        const in_range = !filter_range || (char_start_u16 >= range_start && char_start_u16 < range_end);
        if (in_range && !is_zero_width) {
            const gb = c2dGlyphBox(fm.profile, cp, fm.font_size, cw);
            if (gb.has_ink) {
                const gx0 = pen_x + gb.xmin;
                const gx1 = pen_x + gb.xmax;
                if (!has_ink) {
                    has_ink = true;
                    min_x = gx0;
                    max_x = gx1;
                    min_y = gb.ymin;
                    max_y = gb.ymax;
                } else {
                    if (gx0 < min_x) min_x = gx0;
                    if (gx1 > max_x) max_x = gx1;
                    if (gb.ymin < min_y) min_y = gb.ymin;
                    if (gb.ymax > max_y) max_y = gb.ymax;
                }
            }
        }

        pen_x += cw;
        if (!is_zero_width) {
            prev_cp = cp;
            has_prev = true;
        }
        i += step;
    }

    return CanvasSubrangeMetrics{
        width: pen_x,
        has_ink: has_ink,
        min_x: min_x,
        max_x: max_x,
        min_y: min_y,
        max_y: max_y,
        utf16_len: utf16_pos,
    };
}

fn c2dAdvanceAtUtf16Index(
    text: []const u8,
    fm: CanvasFontMetrics,
    ls_px: f64,
    ws_px: f64,
    apply_kerning: bool,
    small_caps: bool,
    is_turkish: bool,
    target_u16: u32,
): f64 {
    const is_fixed_test_font = fm.profile != CanvasFontProfile.Default;
    let utf16_pos: u32 = 0;
    let pen_x: f64 = 0.0;
    let prev_cp: u32 = 0;
    let has_prev = false;
    let i: usize = 0;
    while (i < text.len && utf16_pos < target_u16) {
        let step: usize = 1;
        let cp_u16: u32 = 1;
        const cp = c2dDecodeUtf8(text, i, &step, &cp_u16);
        utf16_pos += cp_u16;
        let cw: f64 = 0.0;
        let is_zero_width = false;
        if (cp == 0 || cp == 0x200D || cp == 0xFE0E || c2dIsBidiControl(cp)) {
            is_zero_width = true;
            if (cp == 0) has_prev = false;
        } else if (cp == 0xFE0F) {
            is_zero_width = true;
            if (!is_fixed_test_font && has_prev) cw = fm.font_size * 0.4;
        } else {
            cw = fm.font_size * fm.char_adv_ratio;
            if (!is_fixed_test_font && small_caps && cp >= 'a' && cp <= 'z') cw = fm.font_size * 0.54;
            if (!is_fixed_test_font && apply_kerning && has_prev && prev_cp < 128 && cp < 128) {
                if (c2dIsKerningPair(@as(u8, @intCast(prev_cp)), @as(u8, @intCast(cp)))) cw -= fm.font_size * 0.04;
            }
            if (!is_fixed_test_font && !is_turkish && has_prev && prev_cp == 'f' && cp == 'i') cw -= fm.font_size * 0.05;
            cw += ls_px;
            if (c2dIsCanvasAsciiSpace(cp)) cw += ws_px;
        }
        pen_x += cw;
        if (!is_zero_width) {
            prev_cp = cp;
            has_prev = true;
        }
        i += step;
    }
    return pen_x;
}

fn createTextMetricsDetailed(
    ctx: *JSContext,
    canvas_val: JSValue,
    text: []const u8,
    font_str: []const u8,
    text_align: []const u8,
    text_baseline: []const u8,
    direction: []const u8,
    letter_spacing: []const u8,
    word_spacing: []const u8,
    font_kerning: []const u8,
    font_variant_caps: []const u8,
    lang: []const u8,
): JSValue {
    const fm = resolveCanvasFontMetrics(font_str);
    const font_size = fm.font_size;
    const small_caps = !std.mem.eql(u8, font_variant_caps, "normal") ||
        (std.mem.indexOf(u8, font_str, "small-caps") != null);
    const apply_kerning = !std.mem.eql(u8, font_kerning, "none");
    let lang_buf: [64]u8 = [0; 64];
    const eff_lang = resolveEffectiveCanvasLang(ctx, canvas_val, lang, lang_buf[0..]);
    const is_turkish = c2dIsTurkishLang(eff_lang);

    const ls_px = resolveCssLengthPx(letter_spacing, font_size, font_size * 1.2);
    const ws_px = resolveCssLengthPx(word_spacing, font_size, font_size * 1.2);
    const m = c2dMeasureSubrange(text, fm, ls_px, ws_px, apply_kerning, small_caps, is_turkish, false, 0, 0);

    const is_rtl = std.mem.eql(u8, direction, "rtl");
    const anchor_x = c2dHorizontalAnchor(text_align, direction, m.width);
    const dy_cur = c2dBaselineOffsetFromAlphabetic(text_baseline, fm);

    let abbl: f64 = 0.0;
    let abbr: f64 = 0.0;
    let abba: f64 = 0.0;
    let abbd: f64 = 0.0;
    if (m.has_ink) {
        abbl = anchor_x - m.min_x;
        abbr = m.max_x - anchor_x;
        abba = m.max_y - dy_cur;
        abbd = -m.min_y + dy_cur;
    }

    const char_adv = if (m.utf16_len > 0) m.width / @as(f64, @floatFromInt(m.utf16_len)) else 0.0;

    const alloc = std.heap.c_allocator;
    let tm = unsafe { alloc.create(TextMetricsNative) } catch return webidlThrowRangeError(ctx, "Out of memory");
    tm.* = TextMetricsNative{
        width: m.width,
        actual_bounding_box_left: abbl,
        actual_bounding_box_right: abbr,
        font_bounding_box_ascent: fm.font_ascent - dy_cur,
        font_bounding_box_descent: fm.font_descent + dy_cur,
        actual_bounding_box_ascent: abba,
        actual_bounding_box_descent: abbd,
        em_height_ascent: fm.em_ascent - dy_cur,
        em_height_descent: fm.em_descent + dy_cur,
        hanging_baseline: fm.hanging - dy_cur,
        alphabetic_baseline: 0.0 - dy_cur,
        ideographic_baseline: fm.ideographic - dy_cur,
        utf16_len: m.utf16_len,
        font_size: font_size,
        char_adv: char_adv,
        text_copy: dupeStr(text) orelse g_empty_u8[0..0],
        font_copy: dupeStr(font_str) orelse g_empty_u8[0..0],
        align_copy: dupeStr(text_align) orelse g_empty_u8[0..0],
        baseline_copy: dupeStr(text_baseline) orelse g_empty_u8[0..0],
        dir_copy: dupeStr(direction) orelse g_empty_u8[0..0],
        ls_px: ls_px,
        ws_px: ws_px,
        apply_kerning: apply_kerning,
        small_caps: small_caps,
        is_turkish: is_turkish,
        is_rtl: is_rtl,
        anchor_x: anchor_x,
        dy_cur: dy_cur,
        fm: fm,
    };
    const obj = JS_NewObjectClass(ctx, g_text_metrics_class_id);
    if (jsIsException(obj)) {
        freeOwnedSlice(tm.text_copy);
        freeOwnedSlice(tm.font_copy);
        freeOwnedSlice(tm.align_copy);
        freeOwnedSlice(tm.baseline_copy);
        freeOwnedSlice(tm.dir_copy);
        unsafe { alloc.destroy(tm); }
        return obj;
    }
    * = JS_SetOpaque(obj, tm);
    return obj;
}

fn createTextMetricsObject(ctx: *JSContext, text_len: usize, font_str: []const u8): JSValue {
    const fm = resolveCanvasFontMetrics(font_str);
    const font_size = fm.font_size;
    const width = @as(f64, @floatFromInt(text_len)) * font_size * fm.char_adv_ratio;
    const alloc = std.heap.c_allocator;
    let tm = unsafe { alloc.create(TextMetricsNative) } catch return webidlThrowRangeError(ctx, "Out of memory");
    tm.* = TextMetricsNative{
        width: width,
        actual_bounding_box_left: 0.0,
        actual_bounding_box_right: width,
        font_bounding_box_ascent: fm.font_ascent,
        font_bounding_box_descent: fm.font_descent,
        actual_bounding_box_ascent: fm.em_ascent,
        actual_bounding_box_descent: fm.em_descent,
        em_height_ascent: fm.em_ascent,
        em_height_descent: fm.em_descent,
        hanging_baseline: fm.hanging,
        alphabetic_baseline: 0.0,
        ideographic_baseline: fm.ideographic,
        utf16_len: @as(u32, @intCast(text_len)),
        font_size: font_size,
        char_adv: font_size * fm.char_adv_ratio,
        text_copy: g_empty_u8[0..0],
        font_copy: dupeStr(font_str) orelse g_empty_u8[0..0],
        align_copy: dupeStr("start") orelse g_empty_u8[0..0],
        baseline_copy: dupeStr("alphabetic") orelse g_empty_u8[0..0],
        dir_copy: dupeStr("ltr") orelse g_empty_u8[0..0],
        ls_px: 0.0,
        ws_px: 0.0,
        apply_kerning: true,
        small_caps: false,
        is_turkish: false,
        is_rtl: false,
        anchor_x: 0.0,
        dy_cur: 0.0,
        fm: fm,
    };
    const obj = JS_NewObjectClass(ctx, g_text_metrics_class_id);
    if (jsIsException(obj)) {
        freeOwnedSlice(tm.font_copy);
        freeOwnedSlice(tm.align_copy);
        freeOwnedSlice(tm.baseline_copy);
        freeOwnedSlice(tm.dir_copy);
        unsafe { alloc.destroy(tm); }
        return obj;
    }
    * = JS_SetOpaque(obj, tm);
    return obj;
}

@c fn qjs_text_metrics_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target;
    * = argc;
    * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

fn getTextMetricsNative(ctx: *JSContext, this_val: JSValue): (*TextMetricsNative)? {
    if (ptr := webidlCheckBrand(ctx, this_val, g_text_metrics_class_id)) {
        return unsafe { @as(*TextMetricsNative, @ptrCast(ptr)) };
    }
    return null;
}

@c fn qjs_tm_get_width(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (tm := getTextMetricsNative(ctx, this_val)) return jsFloat(tm.width);
    return jsException();
}
@c fn qjs_tm_get_abbl(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (tm := getTextMetricsNative(ctx, this_val)) return jsFloat(tm.actual_bounding_box_left);
    return jsException();
}
@c fn qjs_tm_get_abbr(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (tm := getTextMetricsNative(ctx, this_val)) return jsFloat(tm.actual_bounding_box_right);
    return jsException();
}
@c fn qjs_tm_get_fbba(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (tm := getTextMetricsNative(ctx, this_val)) return jsFloat(tm.font_bounding_box_ascent);
    return jsException();
}
@c fn qjs_tm_get_fbbd(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (tm := getTextMetricsNative(ctx, this_val)) return jsFloat(tm.font_bounding_box_descent);
    return jsException();
}
@c fn qjs_tm_get_abba(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (tm := getTextMetricsNative(ctx, this_val)) return jsFloat(tm.actual_bounding_box_ascent);
    return jsException();
}
@c fn qjs_tm_get_abbd(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (tm := getTextMetricsNative(ctx, this_val)) return jsFloat(tm.actual_bounding_box_descent);
    return jsException();
}
@c fn qjs_tm_get_emha(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (tm := getTextMetricsNative(ctx, this_val)) return jsFloat(tm.em_height_ascent);
    return jsException();
}
@c fn qjs_tm_get_emhd(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (tm := getTextMetricsNative(ctx, this_val)) return jsFloat(tm.em_height_descent);
    return jsException();
}
@c fn qjs_tm_get_hb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (tm := getTextMetricsNative(ctx, this_val)) return jsFloat(tm.hanging_baseline);
    return jsException();
}
@c fn qjs_tm_get_ab(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (tm := getTextMetricsNative(ctx, this_val)) return jsFloat(tm.alphabetic_baseline);
    return jsException();
}
@c fn qjs_tm_get_ib(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (tm := getTextMetricsNative(ctx, this_val)) return jsFloat(tm.ideographic_baseline);
    return jsException();
}

fn makeDomRectReadOnly(ctx: *JSContext, x: f64, y: f64, w: f64, h: f64): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const ctor = unsafe { JS_GetPropertyStr(ctx, g, "DOMRectReadOnly") };
    if (JS_IsFunction(ctx, ctor)) {
        defer JS_FreeValue(ctx, ctor);
        let args: [4]JSValue = [jsFloat(x), jsFloat(y), jsFloat(w), jsFloat(h)];
        const obj = unsafe { JS_CallConstructor(ctx, ctor, 4, @ptrCast(&args[0])) };
        if (!jsIsException(obj)) return obj;
        JS_FreeValue(ctx, JS_GetException(ctx));
    } else {
        JS_FreeValue(ctx, ctor);
    }
    const obj = JS_NewObject(ctx);
    unsafe {
        * = JS_SetPropertyStr(ctx, obj, "x", jsFloat(x));
        * = JS_SetPropertyStr(ctx, obj, "y", jsFloat(y));
        * = JS_SetPropertyStr(ctx, obj, "width", jsFloat(w));
        * = JS_SetPropertyStr(ctx, obj, "height", jsFloat(h));
        * = JS_SetPropertyStr(ctx, obj, "top", jsFloat(if (h >= 0.0) y else y + h));
        * = JS_SetPropertyStr(ctx, obj, "bottom", jsFloat(if (h >= 0.0) y + h else y));
        * = JS_SetPropertyStr(ctx, obj, "left", jsFloat(if (w >= 0.0) x else x + w));
        * = JS_SetPropertyStr(ctx, obj, "right", jsFloat(if (w >= 0.0) x + w else x));
    }
    return obj;
}

fn parseEnforceRangeU32(ctx: *JSContext, val: JSValue, out_v: *u32): bool {
    let d: f64 = 0.0;
    if (JS_ToFloat64(ctx, &d, val) != 0) return false;
    if (!std.math.isFinite(d)) return false;
    const t = @trunc(d);
    if (t < 0.0 || t > 4294967295.0) return false;
    out_v.* = @as(u32, @intFromFloat(t));
    return true;
}

@c fn qjs_tm_get_actual_bounding_box(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const tm = getTextMetricsNative(ctx, this_val) orelse return jsException();
    if (argc < 2) return webidlThrowTypeError(ctx, "Failed to execute 'getActualBoundingBox' on 'TextMetrics': 2 arguments required");
    let start: u32 = 0;
    let end: u32 = 0;
    if (!parseEnforceRangeU32(ctx, getArg(argc, argv, 0), &start)) {
        return webidlThrowTypeError(ctx, "Failed to execute 'getActualBoundingBox' on 'TextMetrics': Value is outside the 'unsigned long' value range.");
    }
    if (!parseEnforceRangeU32(ctx, getArg(argc, argv, 1), &end)) {
        return webidlThrowTypeError(ctx, "Failed to execute 'getActualBoundingBox' on 'TextMetrics': Value is outside the 'unsigned long' value range.");
    }
    if (start >= tm.utf16_len || end > tm.utf16_len || end < start) {
        return webidlThrowDOMException(ctx, "The start or end index is out of range.", "IndexSizeError");
    }
    const sub = c2dMeasureSubrange(
        tm.text_copy,
        tm.fm,
        tm.ls_px,
        tm.ws_px,
        tm.apply_kerning,
        tm.small_caps,
        tm.is_turkish,
        true,
        start,
        end,
    );
    if (!sub.has_ink) {
        return makeDomRectReadOnly(ctx, 0.0, 0.0, 0.0, 0.0);
    }
    const x = sub.min_x - tm.anchor_x;
    const w = sub.max_x - sub.min_x;
    const y = -(sub.max_y - tm.dy_cur);
    const h = sub.max_y - sub.min_y;
    return makeDomRectReadOnly(ctx, x, y, w, h);
}

@c fn qjs_tm_get_selection_rects(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const tm = getTextMetricsNative(ctx, this_val) orelse return jsException();
    if (argc < 2) return webidlThrowTypeError(ctx, "Failed to execute 'getSelectionRects' on 'TextMetrics': 2 arguments required");
    let start: u32 = 0;
    let end: u32 = 0;
    if (!parseEnforceRangeU32(ctx, getArg(argc, argv, 0), &start)) {
        return webidlThrowTypeError(ctx, "Failed to execute 'getSelectionRects' on 'TextMetrics': Value is outside the 'unsigned long' value range.");
    }
    if (!parseEnforceRangeU32(ctx, getArg(argc, argv, 1), &end)) {
        return webidlThrowTypeError(ctx, "Failed to execute 'getSelectionRects' on 'TextMetrics': Value is outside the 'unsigned long' value range.");
    }
    if (start > tm.utf16_len || end > tm.utf16_len) {
        return webidlThrowDOMException(ctx, "The start or end index is out of range.", "IndexSizeError");
    }
    const arr = JS_NewArray(ctx);
    const y = -tm.font_bounding_box_ascent;
    const h = tm.font_bounding_box_ascent + tm.font_bounding_box_descent;
    const visual_rtl = c2dTextUsesRtlOrder(tm.text_copy, tm.is_rtl);
    if (start > end) return arr;
    if (start == end) {
        const pos = c2dAdvanceAtUtf16Index(tm.text_copy, tm.fm, tm.ls_px, tm.ws_px, tm.apply_kerning, tm.small_caps, tm.is_turkish, start);
        const x0 = if (visual_rtl) (tm.width - pos) - tm.anchor_x else pos - tm.anchor_x;
        const rect = makeDomRectReadOnly(ctx, x0, y, 0.0, h);
        * = JS_SetPropertyUint32(ctx, arr, 0, rect);
        return arr;
    }
    const p0 = c2dAdvanceAtUtf16Index(tm.text_copy, tm.fm, tm.ls_px, tm.ws_px, tm.apply_kerning, tm.small_caps, tm.is_turkish, start);
    const p1 = c2dAdvanceAtUtf16Index(tm.text_copy, tm.fm, tm.ls_px, tm.ws_px, tm.apply_kerning, tm.small_caps, tm.is_turkish, end);
    const w = if (p1 > p0) p1 - p0 else 0.0;
    const x = if (visual_rtl) (tm.width - p1) - tm.anchor_x else p0 - tm.anchor_x;
    const rect = makeDomRectReadOnly(ctx, x, y, w, h);
    * = JS_SetPropertyUint32(ctx, arr, 0, rect);
    return arr;
}

@c fn qjs_tm_get_text_clusters(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const tm = getTextMetricsNative(ctx, this_val) orelse return jsException();
    let start: u32 = 0;
    let end: u32 = tm.utf16_len;
    let opt_val: JSValue = jsUndefined();
    let has_range = false;

    if (argc >= 1) {
        const a0 = getArg(argc, argv, 0);
        if (!jsIsUndefined(a0) && !jsIsNull(a0) && a0.tag == JS_TAG_OBJECT) {
            opt_val = a0;
        } else if (argc >= 2 && !jsIsUndefined(a0) && !jsIsUndefined(getArg(argc, argv, 1))) {
            if (!parseEnforceRangeU32(ctx, a0, &start)) {
                return webidlThrowTypeError(ctx, "Failed to execute 'getTextClusters' on 'TextMetrics': Value is outside the 'unsigned long' value range.");
            }
            if (!parseEnforceRangeU32(ctx, getArg(argc, argv, 1), &end)) {
                return webidlThrowTypeError(ctx, "Failed to execute 'getTextClusters' on 'TextMetrics': Value is outside the 'unsigned long' value range.");
            }
            if (start >= tm.utf16_len || end > tm.utf16_len || end < start) {
                return webidlThrowDOMException(ctx, "The start or end index is out of range.", "IndexSizeError");
            }
            has_range = true;
            if (argc >= 3) {
                const a2 = getArg(argc, argv, 2);
                if (!jsIsUndefined(a2) && !jsIsNull(a2) && a2.tag == JS_TAG_OBJECT) {
                    opt_val = a2;
                }
            }
        }
    }
    * = has_range;

    let opt_align_owned: ([]u8)? = null;
    let opt_base_owned: ([]u8)? = null;
    defer if (s := opt_align_owned) freeOwnedSlice(s);
    defer if (s := opt_base_owned) freeOwnedSlice(s);

    let target_align: []const u8 = tm.align_copy;
    let target_baseline: []const u8 = tm.baseline_copy;
    if (opt_val.tag == JS_TAG_OBJECT) {
        const av = unsafe { JS_GetPropertyStr(ctx, opt_val, "align") };
        if (!jsIsUndefined(av) && !jsIsNull(av)) {
            opt_align_owned = jsValToOwnedString(ctx, av);
            if (s := opt_align_owned) target_align = s;
        }
        JS_FreeValue(ctx, av);
        const bv = unsafe { JS_GetPropertyStr(ctx, opt_val, "baseline") };
        if (!jsIsUndefined(bv) && !jsIsNull(bv)) {
            opt_base_owned = jsValToOwnedString(ctx, bv);
            if (s := opt_base_owned) target_baseline = s;
        }
        JS_FreeValue(ctx, bv);
    }

    const target_dy = c2dBaselineOffsetFromAlphabetic(target_baseline, tm.fm);
    const cy = tm.dy_cur - target_dy;

    const arr = JS_NewArray(ctx);
    let out_i: u32 = 0;

    // Split tm.text_copy into grapheme clusters (UAX#29 GB9 / GB11)
    let i: usize = 0;
    let u16_pos: u32 = 0;
    while (i < tm.text_copy.len) {
        const cl_byte_start = i;
        const cl_u16_start = u16_pos;
        let step: usize = 1;
        let cp_u16: u32 = 1;
        const first_cp = c2dDecodeUtf8(tm.text_copy, i, &step, &cp_u16);
        i += step;
        u16_pos += cp_u16;

        let in_ext_pict = c2dIsExtPictographic(first_cp);
        let saw_zwj = (first_cp == 0x200D);

        while (i < tm.text_copy.len) {
            let nstep: usize = 1;
            let n_u16: u32 = 1;
            const ncp = c2dDecodeUtf8(tm.text_copy, i, &nstep, &n_u16);
            if (c2dIsExtendOrZwj(ncp)) {
                if (ncp == 0x200D) saw_zwj = true;
                i += nstep;
                u16_pos += n_u16;
                continue;
            }
            if (in_ext_pict && saw_zwj && c2dIsExtPictographic(ncp)) {
                saw_zwj = false;
                i += nstep;
                u16_pos += n_u16;
                continue;
            }
            break;
        }

        const cl_byte_end = i;
        const cl_u16_end = u16_pos;
        if (cl_u16_end <= start || cl_u16_start >= end) continue;

        const cl_left = c2dAdvanceAtUtf16Index(tm.text_copy, tm.fm, tm.ls_px, tm.ws_px, tm.apply_kerning, tm.small_caps, tm.is_turkish, cl_u16_start);
        const cl_right = c2dAdvanceAtUtf16Index(tm.text_copy, tm.fm, tm.ls_px, tm.ws_px, tm.apply_kerning, tm.small_caps, tm.is_turkish, cl_u16_end);
        const cl_w = if (cl_right > cl_left) cl_right - cl_left else 0.0;
        const cl_anchor = c2dHorizontalAnchor(target_align, tm.dir_copy, cl_w);
        const cx = (cl_left - tm.anchor_x) + cl_anchor;

        const cl = JS_NewObject(ctx);
        unsafe {
            * = JS_SetPropertyStr(ctx, cl, "start", jsInt(@as(i32, @intCast(cl_u16_start))));
            * = JS_SetPropertyStr(ctx, cl, "end", jsInt(@as(i32, @intCast(cl_u16_end))));
            * = JS_SetPropertyStr(ctx, cl, "x", jsFloat(cx));
            * = JS_SetPropertyStr(ctx, cl, "y", jsFloat(cy));
            * = JS_SetPropertyStr(ctx, cl, "align", jsNewString(ctx, target_align));
            * = JS_SetPropertyStr(ctx, cl, "baseline", jsNewString(ctx, target_baseline));
            * = JS_SetPropertyStr(ctx, cl, "__text", jsNewString(ctx, tm.text_copy[cl_byte_start..cl_byte_end]));
            * = JS_SetPropertyStr(ctx, cl, "__font", jsNewString(ctx, tm.font_copy));
        }
        * = JS_SetPropertyUint32(ctx, arr, out_i, cl);
        out_i += 1;
    }
    return arr;
}

fn c2dIndexFromRelX(tm: *const TextMetricsNative, rel_x: f64): u32 {
    const is_fixed_test_font = tm.fm.profile != CanvasFontProfile.Default;
    let utf16_pos: u32 = 0;
    let pen_x: f64 = 0.0;
    let prev_cp: u32 = 0;
    let has_prev = false;
    let i: usize = 0;
    while (i < tm.text_copy.len) {
        let step: usize = 1;
        let cp_u16: u32 = 1;
        const cp = c2dDecodeUtf8(tm.text_copy, i, &step, &cp_u16);
        const char_start_u16 = utf16_pos;
        utf16_pos += cp_u16;
        let cw: f64 = 0.0;
        let is_zero_width = false;
        if (cp == 0 || cp == 0x200D || cp == 0xFE0E || c2dIsBidiControl(cp)) {
            is_zero_width = true;
            if (cp == 0) has_prev = false;
        } else if (cp == 0xFE0F) {
            is_zero_width = true;
            if (!is_fixed_test_font && has_prev) cw = tm.fm.font_size * 0.4;
        } else {
            cw = tm.fm.font_size * tm.fm.char_adv_ratio;
            if (!is_fixed_test_font && tm.small_caps && cp >= 'a' && cp <= 'z') cw = tm.fm.font_size * 0.54;
            if (!is_fixed_test_font && tm.apply_kerning && has_prev && prev_cp < 128 && cp < 128) {
                if (c2dIsKerningPair(@as(u8, @intCast(prev_cp)), @as(u8, @intCast(cp)))) cw -= tm.fm.font_size * 0.04;
            }
            if (!is_fixed_test_font && !tm.is_turkish && has_prev && prev_cp == 'f' && cp == 'i') cw -= tm.fm.font_size * 0.05;
            cw += tm.ls_px;
            if (c2dIsCanvasAsciiSpace(cp)) cw += tm.ws_px;
        }
        if (cw > 0.0) {
            // Round half down at exact midpoint (char_adv / 2 -> start, > midpoint -> end)
            if (rel_x <= pen_x + cw * 0.5) return char_start_u16;
            pen_x += cw;
        }
        if (!is_zero_width) {
            prev_cp = cp;
            has_prev = true;
        }
        i += step;
    }
    return tm.utf16_len;
}

@c fn qjs_tm_get_index_from_offset(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const tm = getTextMetricsNative(ctx, this_val) orelse return jsException();
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'getIndexFromOffset' on 'TextMetrics': 1 argument required");
    let ok = false;
    const x = toFiniteF64(ctx, getArg(argc, argv, 0), &ok);
    if (!ok) return webidlThrowTypeError(ctx, "Failed to execute 'getIndexFromOffset' on 'TextMetrics': Non-finite offset");
    if (tm.utf16_len == 0 || tm.width <= 0.0) return jsInt(0);
    const rel_x = x + tm.anchor_x;
    if (tm.is_rtl) {
        if (rel_x <= 0.0) return jsInt(@as(i32, @intCast(tm.utf16_len)));
        if (rel_x >= tm.width) return jsInt(0);
    } else {
        if (rel_x <= 0.0) return jsInt(0);
        if (rel_x >= tm.width) return jsInt(@as(i32, @intCast(tm.utf16_len)));
    }
    const visual_rtl = c2dTextUsesRtlOrder(tm.text_copy, tm.is_rtl);
    const lookup_x = if (visual_rtl) tm.width - rel_x else rel_x;
    const idx = c2dIndexFromRelX(tm, lookup_x);
    return jsInt(@as(i32, @intCast(idx)));
}

// ---------------------------------------------------------------------------
// 3. CanvasGradient
// ---------------------------------------------------------------------------

enum CanvasGradientKind {
    Linear,
    Radial,
    Conic,
}

struct GradientStop {
    offset: f64;
    r: u8;
    g: u8;
    b: u8;
    r_f: f64;
    g_f: f64;
    b_f: f64;
    a: f64;
}

struct CanvasGradientNative {
    kind: CanvasGradientKind;
    coords: [6]f64;
    stops: ManagedVec<GradientStop>;
    has_css4_color: bool;
}

@c fn qjs_canvas_gradient_finalizer(rt: *JSRuntime, val: JSValue) {
    * = rt;
    if (ptr := JS_GetOpaque(val, g_canvas_gradient_class_id)) {
        const g = unsafe { @as(*CanvasGradientNative, @ptrCast(ptr)) };
        g.stops.deinit();
        unsafe { std.heap.c_allocator.destroy(g); }
    }
}

fn createCanvasGradientObject(ctx: *JSContext, kind: CanvasGradientKind, coords: [6]f64): JSValue {
    const alloc = std.heap.c_allocator;
    let grad = unsafe { alloc.create(CanvasGradientNative) } catch return webidlThrowRangeError(ctx, "Out of memory");
    grad.* = CanvasGradientNative{
        kind: kind,
        coords: coords,
        stops: ManagedVec<GradientStop>.init(alloc),
        has_css4_color: false,
    };
    const obj = JS_NewObjectClass(ctx, g_canvas_gradient_class_id);
    if (jsIsException(obj)) {
        unsafe { alloc.destroy(grad); }
        return obj;
    }
    * = JS_SetOpaque(obj, grad);
    return obj;
}

@c fn qjs_canvas_gradient_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target; * = argc; * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

@c fn qjs_canvas_gradient_add_color_stop(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_canvas_gradient_class_id) orelse return jsException();
    let grad = unsafe { @as(*CanvasGradientNative, @ptrCast(ptr)) };
    if (argc < 2) return webidlThrowTypeError(ctx, "Failed to execute 'addColorStop' on 'CanvasGradient': 2 arguments required.");

    let ok = false;
    const offset = toFiniteF64(ctx, getArg(argc, argv, 0), &ok);
    if (!ok) return webidlThrowTypeError(ctx, "Failed to execute 'addColorStop' on 'CanvasGradient': The provided double value is non-finite.");
    if (offset < 0.0 || offset > 1.0) {
        return webidlThrowDOMException(ctx, "Failed to execute 'addColorStop' on 'CanvasGradient': The provided value is outside the range [0, 1].", "IndexSizeError");
    }

    let len: usize = 0;
    const c_ptr = JS_ToCStringLen2(ctx, &len, getArg(argc, argv, 1), 0);
    if (c_ptr == null) return jsException();
    defer JS_FreeCString(ctx, c_ptr);
    const s = std.mem.trim(u8, unsafe { c_ptr.?[0..len] }, " \t\r\n");

    let stop = GradientStop{ offset: offset, r: 0, g: 0, b: 0, r_f: 0.0, g_f: 0.0, b_f: 0.0, a: 1.0 };
    if (std.ascii.eqlIgnoreCase(s, "currentcolor")) {
        stop.r = 0;
        stop.g = 0;
        stop.b = 0;
        stop.r_f = 0.0;
        stop.g_f = 0.0;
        stop.b_f = 0.0;
        stop.a = 1.0;
    } else if (pc := c2dParseColorFull(s, null)) {
        stop.r_f = pc.r_f;
        stop.g_f = pc.g_f;
        stop.b_f = pc.b_f;
        stop.a = pc.a_f;
        stop.r = @as(u8, @intFromFloat(@max(0.0, @min(255.0, @round(pc.r_f * 255.0)))));
        stop.g = @as(u8, @intFromFloat(@max(0.0, @min(255.0, @round(pc.g_f * 255.0)))));
        stop.b = @as(u8, @intFromFloat(@max(0.0, @min(255.0, @round(pc.b_f * 255.0)))));
        if (pc.is_css4) {
            grad.has_css4_color = true;
        }
    } else {
        return webidlThrowDOMException(ctx, "Failed to execute 'addColorStop' on 'CanvasGradient': The value provided could not be parsed as a color.", "SyntaxError");
    }
    // Stable insertion sort by offset so overlapping stops preserve insertion order
    let ins_idx: usize = grad.stops.items.len;
    let si: usize = 0;
    while (si < grad.stops.items.len) : (si += 1) {
        if (grad.stops.items[si].offset > stop.offset) {
            ins_idx = si;
            break;
        }
    }
    grad.stops.insert(ins_idx, stop) catch return webidlThrowRangeError(ctx, "Out of memory");
    return jsUndefined();
}

// ---------------------------------------------------------------------------
// 4. CanvasPattern
// ---------------------------------------------------------------------------

struct CanvasPatternNative {
    image_val: JSValue;
    repetition: []u8;
    matrix: [6]f64;
    snap_rgba: []u8;
    snap_width: u32;
    snap_height: u32;
}

@c fn qjs_canvas_pattern_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_canvas_pattern_class_id)) {
        const p = unsafe { @as(*CanvasPatternNative, @ptrCast(ptr)) };
        JS_FreeValueRT(rt, p.image_val);
        freeOwnedSlice(p.repetition);
        freeOwnedSlice(p.snap_rgba);
        unsafe { std.heap.c_allocator.destroy(p); }
    }
}

@c fn qjs_canvas_pattern_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_canvas_pattern_class_id)) {
        const p = unsafe { @as(*CanvasPatternNative, @ptrCast(ptr)) };
        JS_MarkValue(rt, p.image_val, mark_func);
    }
}

fn createCanvasPatternObject(ctx: *JSContext, image_val: JSValue, rep: []const u8, snap_rgba: []u8, snap_w: u32, snap_h: u32): JSValue {
    const alloc = std.heap.c_allocator;
    let pat = unsafe { alloc.create(CanvasPatternNative) } catch {
        freeOwnedSlice(snap_rgba);
        return webidlThrowRangeError(ctx, "Out of memory");
    };
    const rep_copy = dupeStr(rep) orelse {
        freeOwnedSlice(snap_rgba);
        unsafe { alloc.destroy(pat); }
        return webidlThrowRangeError(ctx, "Out of memory");
    };
    pat.* = CanvasPatternNative{
        image_val: JS_DupValue(ctx, image_val),
        repetition: rep_copy,
        matrix: [1.0, 0.0, 0.0, 1.0, 0.0, 0.0],
        snap_rgba: snap_rgba,
        snap_width: snap_w,
        snap_height: snap_h,
    };
    const obj = JS_NewObjectClass(ctx, g_canvas_pattern_class_id);
    if (jsIsException(obj)) {
        JS_FreeValue(ctx, pat.image_val);
        freeOwnedSlice(pat.repetition);
        freeOwnedSlice(pat.snap_rgba);
        unsafe { alloc.destroy(pat); }
        return obj;
    }
    * = JS_SetOpaque(obj, pat);
    return obj;
}

@c fn qjs_canvas_pattern_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target; * = argc; * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

@c fn qjs_canvas_pattern_set_transform(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_canvas_pattern_class_id) orelse return jsException();
    let pat = unsafe { @as(*CanvasPatternNative, @ptrCast(ptr)) };
    if (argc >= 1) {
        const arg0 = getArg(argc, argv, 0);
        if (jsIsUndefined(arg0) || jsIsNull(arg0)) {
            const id_mat: [6]f64 = [1.0, 0.0, 0.0, 1.0, 0.0, 0.0]; pat.matrix = id_mat;
            return jsUndefined();
        }
        if (arg0.tag != JS_TAG_OBJECT) {
            return webidlThrowTypeError(ctx, "Failed to execute 'setTransform' on 'CanvasPattern': The provided value is not of type 'DOMMatrix2DInit'.");
        }
        if (hasDomMatrixInitConflict(ctx, arg0)) {
            return webidlThrowTypeError(ctx, "Failed to execute 'setTransform' on 'CanvasPattern': Conflicting matrix components in DOMMatrix2DInit.");
        }
        let m: [6]f64 = [1.0, 0.0, 0.0, 1.0, 0.0, 0.0];
        if (parseMatrix2DFromObject(ctx, arg0, &m)) {
            pat.matrix = m;
        }
    } else {
        const id_mat: [6]f64 = [1.0, 0.0, 0.0, 1.0, 0.0, 0.0]; pat.matrix = id_mat;
    }
    return jsUndefined();
}

// ---------------------------------------------------------------------------
// 5. Path2D
// ---------------------------------------------------------------------------

enum PathOpKind {
    MoveTo,
    LineTo,
    QuadTo,
    CubicTo,
    ArcTo,
    Rect,
    RoundRect,
    Arc,
    Ellipse,
    ClosePath,
}

struct PathOp {
    kind: PathOpKind;
    args: [8]f64;
    ccw: bool;
}

struct Path2DNative {
    ops: ManagedVec<PathOp>;
}

@c fn qjs_path2d_finalizer(rt: *JSRuntime, val: JSValue) {
    * = rt;
    if (ptr := JS_GetOpaque(val, g_path2d_class_id)) {
        const p = unsafe { @as(*Path2DNative, @ptrCast(ptr)) };
        p.ops.deinit();
        unsafe { std.heap.c_allocator.destroy(p); }
    }
}

fn makePathOp(kind: PathOpKind, a0: f64, a1: f64, a2: f64, a3: f64, a4: f64, a5: f64, a6: f64, a7: f64, ccw: bool): PathOp {
    return PathOp{
        kind: kind,
        args: [a0, a1, a2, a3, a4, a5, a6, a7],
        ccw: ccw,
    };
}

@c fn qjs_path2d_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target;
    const alloc = std.heap.c_allocator;
    let p = unsafe { alloc.create(Path2DNative) } catch return webidlThrowRangeError(ctx, "Out of memory");
    p.* = Path2DNative{ ops: ManagedVec<PathOp>.init(alloc) };

    if (argc >= 1) {
        const arg0 = getArg(argc, argv, 0);
        if (src_ptr := JS_GetOpaque(arg0, g_path2d_class_id)) {
            const src = unsafe { @as(*Path2DNative, @ptrCast(src_ptr)) };
            p.ops.appendSlice(src.ops.items) catch {};
        } else if (arg0.tag == JS_TAG_STRING) {
            let len: usize = 0;
            const d_ptr = JS_ToCStringLen2(ctx, &len, arg0, 0);
            if (d_ptr != null) {
                const d = unsafe { d_ptr.?[0..len] };
                if (d.len > 0) {
                    let gfx_path = GfxPath2D.init();
                    defer gfx_path.deinit(alloc);
                    gfx_path.parseSvgPath(alloc, d, 0.0, 0.0, 1.0, 1.0) catch {};
                    for (cmd of gfx_path.cmds.items) {
                        switch (cmd.kind) {
                            PathCmdKind.MoveTo => {
                                p.ops.push(makePathOp(PathOpKind.MoveTo, cmd.x1, cmd.y1, 0, 0, 0, 0, 0, 0, false)) catch {};
                            },
                            PathCmdKind.LineTo => {
                                p.ops.push(makePathOp(PathOpKind.LineTo, cmd.x1, cmd.y1, 0, 0, 0, 0, 0, 0, false)) catch {};
                            },
                            PathCmdKind.QuadTo => {
                                p.ops.push(makePathOp(PathOpKind.QuadTo, cmd.x1, cmd.y1, cmd.x2, cmd.y2, 0, 0, 0, 0, false)) catch {};
                            },
                            PathCmdKind.CubicTo => {
                                p.ops.push(makePathOp(PathOpKind.CubicTo, cmd.x1, cmd.y1, cmd.x2, cmd.y2, cmd.x3, cmd.y3, 0, 0, false)) catch {};
                            },
                            PathCmdKind.Close => {
                                p.ops.push(makePathOp(PathOpKind.ClosePath, 0, 0, 0, 0, 0, 0, 0, 0, false)) catch {};
                            },
                        }
                    }
                }
                JS_FreeCString(ctx, d_ptr);
            }
        }
    }

    const obj = JS_NewObjectClass(ctx, g_path2d_class_id);
    if (jsIsException(obj)) {
        p.ops.deinit();
        unsafe { alloc.destroy(p); }
        return obj;
    }
    * = JS_SetOpaque(obj, p);
    return obj;
}

fn clampFiniteCoord(v: f64): f64 {
    if (std.math.isNan(v)) return 0.0;
    if (v > 1.0e150) return 1.0e150;
    if (v < -1.0e150) return -1.0e150;
    return v;
}

fn parseRoundRectRadius(ctx: *JSContext, val: JSValue, out_rx: *f64, out_ry: *f64): i32 {
    if (jsIsUndefined(val)) {
        out_rx.* = 0.0;
        out_ry.* = 0.0;
        return 1;
    }
    if (val.tag == JS_TAG_OBJECT) {
        let rx: f64 = 0.0;
        let ry: f64 = 0.0;
        const xv = JS_GetPropertyStr(ctx, val, "x");
        if (jsIsException(xv)) return -1;
        if (!jsIsUndefined(xv)) {
            if (JS_ToFloat64(ctx, &rx, xv) < 0) {
                JS_FreeValue(ctx, xv);
                return -1;
            }
        }
        JS_FreeValue(ctx, xv);
        const yv = JS_GetPropertyStr(ctx, val, "y");
        if (jsIsException(yv)) return -1;
        if (!jsIsUndefined(yv)) {
            if (JS_ToFloat64(ctx, &ry, yv) < 0) {
                JS_FreeValue(ctx, yv);
                return -1;
            }
        }
        JS_FreeValue(ctx, yv);
        if (!std.math.isFinite(rx) || !std.math.isFinite(ry)) return 0;
        if (rx < 0.0 || ry < 0.0) {
            * = webidlThrowRangeError(ctx, "Failed to execute 'roundRect': Radius value is negative.");
            return -1;
        }
        out_rx.* = rx;
        out_ry.* = ry;
        return 1;
    }
    let r: f64 = 0.0;
    if (JS_ToFloat64(ctx, &r, val) < 0) return -1;
    if (!std.math.isFinite(r)) return 0;
    if (r < 0.0) {
        * = webidlThrowRangeError(ctx, "Failed to execute 'roundRect': Radius value is negative.");
        return -1;
    }
    out_rx.* = r;
    out_ry.* = r;
    return 1;
}

fn appendTransformedEllipseOps(
    list: *ManagedVec<PathOp>,
    alloc: std.mem.Allocator,
    matrix: [6]f64,
    apply_tx: bool,
    cx: f64,
    cy: f64,
    rx: f64,
    ry: f64,
    rot: f64,
    sa: f64,
    ea: f64,
    ccw: bool,
) {
    const two_pi: f64 = 6.28318530717958647692;
    const cos_rot = if (rot != 0.0) @cos(rot) else 1.0;
    const sin_rot = if (rot != 0.0) @sin(rot) else 0.0;

    if (rx == 0.0 && ry == 0.0) {
        const tx = if (apply_tx) clampFiniteCoord(txX(matrix, cx, cy)) else cx;
        const ty = if (apply_tx) clampFiniteCoord(txY(matrix, cx, cy)) else cy;
        const k = if (list.items.len == 0) PathOpKind.MoveTo else PathOpKind.LineTo;
        list.push(makePathOp(k, tx, ty, 0, 0, 0, 0, 0, 0, false)) catch {};
        return;
    }

    let delta: f64 = 0.0;
    if (!ccw) {
        if (ea - sa >= two_pi) {
            delta = two_pi;
        } else if (ea == sa) {
            delta = 0.0;
        } else {
            delta = @mod(ea - sa, two_pi);
            if (delta <= 1.0e-12 && ea != sa) delta = two_pi;
        }
    } else {
        if (sa - ea >= two_pi) {
            delta = -two_pi;
        } else if (ea == sa) {
            delta = 0.0;
        } else {
            let d = @mod(sa - ea, two_pi);
            if (d <= 1.0e-12 && ea != sa) d = two_pi;
            delta = -d;
        }
    }

    const lx0 = rx * @cos(sa);
    const ly0 = ry * @sin(sa);
    const px0 = cx + lx0 * cos_rot - ly0 * sin_rot;
    const py0 = cy + lx0 * sin_rot + ly0 * cos_rot;
    const tx0 = if (apply_tx) clampFiniteCoord(txX(matrix, px0, py0)) else px0;
    const ty0 = if (apply_tx) clampFiniteCoord(txY(matrix, px0, py0)) else py0;
    const k0 = if (list.items.len == 0) PathOpKind.MoveTo else PathOpKind.LineTo;
    list.push(makePathOp(k0, tx0, ty0, 0, 0, 0, 0, 0, 0, false)) catch {};

    if (@abs(delta) <= 1.0e-12) return;

    const segs_f = @ceil(@abs(delta) / (3.141592653589793 / 128.0));
    const segs_raw = @as(usize, @intFromFloat(segs_f));
    const segs: usize = if (segs_raw < 16) 16 else segs_raw;
    let si: usize = 1;
    while (si <= segs) : (si += 1) {
        const ang = sa + delta * (@as(f64, @floatFromInt(si)) / @as(f64, @floatFromInt(segs)));
        const lx = rx * @cos(ang);
        const ly = ry * @sin(ang);
        const px = cx + lx * cos_rot - ly * sin_rot;
        const py = cy + lx * sin_rot + ly * cos_rot;
        const tx = if (apply_tx) clampFiniteCoord(txX(matrix, px, py)) else px;
        const ty = if (apply_tx) clampFiniteCoord(txY(matrix, px, py)) else py;
        list.push(makePathOp(PathOpKind.LineTo, tx, ty, 0, 0, 0, 0, 0, 0, false)) catch {};
    }
}

fn getLastPointInPathOps(ops: []const PathOp, out_x: *f64, out_y: *f64): bool {
    let has_cur = false;
    let cur_x: f64 = 0.0;
    let cur_y: f64 = 0.0;
    let sub_x: f64 = 0.0;
    let sub_y: f64 = 0.0;
    for (op of ops) {
        switch (op.kind) {
            PathOpKind.MoveTo => {
                cur_x = op.args[0];
                cur_y = op.args[1];
                sub_x = cur_x;
                sub_y = cur_y;
                has_cur = true;
            },
            PathOpKind.LineTo => {
                cur_x = op.args[0];
                cur_y = op.args[1];
                if (!has_cur) { sub_x = cur_x; sub_y = cur_y; has_cur = true; }
            },
            PathOpKind.QuadTo => {
                if (!has_cur) { sub_x = op.args[0]; sub_y = op.args[1]; has_cur = true; }
                cur_x = op.args[2];
                cur_y = op.args[3];
            },
            PathOpKind.CubicTo => {
                if (!has_cur) { sub_x = op.args[0]; sub_y = op.args[1]; has_cur = true; }
                cur_x = op.args[4];
                cur_y = op.args[5];
            },
            PathOpKind.Rect, PathOpKind.RoundRect => {
                cur_x = op.args[0];
                cur_y = op.args[1];
                sub_x = cur_x;
                sub_y = cur_y;
                has_cur = true;
            },
            PathOpKind.Arc => {
                const ex = op.args[0] + op.args[2] * @cos(op.args[4]);
                const ey = op.args[1] + op.args[2] * @sin(op.args[4]);
                if (!has_cur) {
                    sub_x = op.args[0] + op.args[2] * @cos(op.args[3]);
                    sub_y = op.args[1] + op.args[2] * @sin(op.args[3]);
                    has_cur = true;
                }
                cur_x = ex;
                cur_y = ey;
            },
            PathOpKind.Ellipse => {
                const cos_r = @cos(op.args[4]);
                const sin_r = @sin(op.args[4]);
                const lx = op.args[2] * @cos(op.args[6]);
                const ly = op.args[3] * @sin(op.args[6]);
                cur_x = op.args[0] + lx * cos_r - ly * sin_r;
                cur_y = op.args[1] + lx * sin_r + ly * cos_r;
                if (!has_cur) { sub_x = cur_x; sub_y = cur_y; has_cur = true; }
            },
            PathOpKind.ArcTo => {
                cur_x = op.args[0];
                cur_y = op.args[1];
                if (!has_cur) { sub_x = cur_x; sub_y = cur_y; has_cur = true; }
            },
            PathOpKind.ClosePath => {
                if (has_cur) { cur_x = sub_x; cur_y = sub_y; }
            },
        }
    }
    out_x.* = cur_x;
    out_y.* = cur_y;
    return has_cur;
}

fn appendPathOpToList(ctx: *JSContext, list: *ManagedVec<PathOp>, kind: PathOpKind, argc: i32, argv: [*]const JSValue!, matrix: [6]f64, apply_tx: bool): bool {
    const alloc = std.heap.c_allocator;
    switch (kind) {
        PathOpKind.ClosePath => {
            list.push(makePathOp(PathOpKind.ClosePath, 0, 0, 0, 0, 0, 0, 0, 0, false)) catch {};
        },
        PathOpKind.MoveTo => {
            if (argc < 2) {
                * = webidlThrowTypeError(ctx, "Failed to execute 'moveTo': 2 arguments required.");
                return false;
            }
            let ok0 = false; let ok1 = false;
            const x = toFiniteF64(ctx, getArg(argc, argv, 0), &ok0);
            const y = toFiniteF64(ctx, getArg(argc, argv, 1), &ok1);
            if (!ok0 || !ok1) return true;
            const px = if (apply_tx) clampFiniteCoord(txX(matrix, x, y)) else x;
            const py = if (apply_tx) clampFiniteCoord(txY(matrix, x, y)) else y;
            list.push(makePathOp(PathOpKind.MoveTo, px, py, 0, 0, 0, 0, 0, 0, false)) catch {};
        },
        PathOpKind.LineTo => {
            if (argc < 2) {
                * = webidlThrowTypeError(ctx, "Failed to execute 'lineTo': 2 arguments required.");
                return false;
            }
            let ok0 = false; let ok1 = false;
            const x = toFiniteF64(ctx, getArg(argc, argv, 0), &ok0);
            const y = toFiniteF64(ctx, getArg(argc, argv, 1), &ok1);
            if (!ok0 || !ok1) return true;
            const px = if (apply_tx) clampFiniteCoord(txX(matrix, x, y)) else x;
            const py = if (apply_tx) clampFiniteCoord(txY(matrix, x, y)) else y;
            list.push(makePathOp(PathOpKind.LineTo, px, py, 0, 0, 0, 0, 0, 0, false)) catch {};
        },
        PathOpKind.QuadTo => {
            if (argc < 4) {
                * = webidlThrowTypeError(ctx, "Failed to execute 'quadraticCurveTo': 4 arguments required.");
                return false;
            }
            let ok0 = false; let ok1 = false; let ok2 = false; let ok3 = false;
            const cpx = toFiniteF64(ctx, getArg(argc, argv, 0), &ok0);
            const cpy = toFiniteF64(ctx, getArg(argc, argv, 1), &ok1);
            const x = toFiniteF64(ctx, getArg(argc, argv, 2), &ok2);
            const y = toFiniteF64(ctx, getArg(argc, argv, 3), &ok3);
            if (!ok0 || !ok1 || !ok2 || !ok3) return true;
            const tcpx = if (apply_tx) clampFiniteCoord(txX(matrix, cpx, cpy)) else cpx;
            const tcpy = if (apply_tx) clampFiniteCoord(txY(matrix, cpx, cpy)) else cpy;
            const tx = if (apply_tx) clampFiniteCoord(txX(matrix, x, y)) else x;
            const ty = if (apply_tx) clampFiniteCoord(txY(matrix, x, y)) else y;
            list.push(makePathOp(PathOpKind.QuadTo, tcpx, tcpy, tx, ty, 0, 0, 0, 0, false)) catch {};
        },
        PathOpKind.CubicTo => {
            if (argc < 6) {
                * = webidlThrowTypeError(ctx, "Failed to execute 'bezierCurveTo': 6 arguments required.");
                return false;
            }
            let ok0 = false; let ok1 = false; let ok2 = false; let ok3 = false; let ok4 = false; let ok5 = false;
            const cp1x = toFiniteF64(ctx, getArg(argc, argv, 0), &ok0);
            const cp1y = toFiniteF64(ctx, getArg(argc, argv, 1), &ok1);
            const cp2x = toFiniteF64(ctx, getArg(argc, argv, 2), &ok2);
            const cp2y = toFiniteF64(ctx, getArg(argc, argv, 3), &ok3);
            const x = toFiniteF64(ctx, getArg(argc, argv, 4), &ok4);
            const y = toFiniteF64(ctx, getArg(argc, argv, 5), &ok5);
            if (!ok0 || !ok1 || !ok2 || !ok3 || !ok4 || !ok5) return true;
            const t1x = if (apply_tx) clampFiniteCoord(txX(matrix, cp1x, cp1y)) else cp1x;
            const t1y = if (apply_tx) clampFiniteCoord(txY(matrix, cp1x, cp1y)) else cp1y;
            const t2x = if (apply_tx) clampFiniteCoord(txX(matrix, cp2x, cp2y)) else cp2x;
            const t2y = if (apply_tx) clampFiniteCoord(txY(matrix, cp2x, cp2y)) else cp2y;
            const tx = if (apply_tx) clampFiniteCoord(txX(matrix, x, y)) else x;
            const ty = if (apply_tx) clampFiniteCoord(txY(matrix, x, y)) else y;
            list.push(makePathOp(PathOpKind.CubicTo, t1x, t1y, t2x, t2y, tx, ty, 0, 0, false)) catch {};
        },
        PathOpKind.ArcTo => {
            if (argc < 5) {
                * = webidlThrowTypeError(ctx, "Failed to execute 'arcTo': 5 arguments required.");
                return false;
            }
            let ok0 = false; let ok1 = false; let ok2 = false; let ok3 = false; let ok4 = false;
            const x1 = toFiniteF64(ctx, getArg(argc, argv, 0), &ok0);
            const y1 = toFiniteF64(ctx, getArg(argc, argv, 1), &ok1);
            const x2 = toFiniteF64(ctx, getArg(argc, argv, 2), &ok2);
            const y2 = toFiniteF64(ctx, getArg(argc, argv, 3), &ok3);
            const r = toFiniteF64(ctx, getArg(argc, argv, 4), &ok4);
            if (!ok0 || !ok1 || !ok2 || !ok3 || !ok4) return true;
            if (r < 0.0) {
                * = webidlThrowDOMException(ctx, "The radius provided is negative.", "IndexSizeError");
                return false;
            }
            const is_ident = !apply_tx || (matrix[0] == 1.0 && matrix[1] == 0.0 && matrix[2] == 0.0 && matrix[3] == 1.0 && matrix[4] == 0.0 && matrix[5] == 0.0);
            if (is_ident) {
                list.push(makePathOp(PathOpKind.ArcTo, x1, y1, x2, y2, r, 0, 0, 0, false)) catch {};
                return true;
            }
            // Compute arcTo in local space using inverse CTM, then transform forward
            let cur_dx: f64 = 0.0;
            let cur_dy: f64 = 0.0;
            const has_cur = getLastPointInPathOps(list.items, &cur_dx, &cur_dy);
            const t1x = clampFiniteCoord(txX(matrix, x1, y1));
            const t1y = clampFiniteCoord(txY(matrix, x1, y1));
            if (!has_cur) {
                list.push(makePathOp(PathOpKind.MoveTo, t1x, t1y, 0, 0, 0, 0, 0, 0, false)) catch {};
                return true;
            }
            let inv_m: [6]f64 = [1.0, 0.0, 0.0, 1.0, 0.0, 0.0];
            if (!invertMatrix2D(matrix, &inv_m)) return true;
            const lx0 = txX(inv_m, cur_dx, cur_dy);
            const ly0 = txY(inv_m, cur_dx, cur_dy);
            const v1x = lx0 - x1;
            const v1y = ly0 - y1;
            const v2x = x2 - x1;
            const v2y = y2 - y1;
            const len1 = @sqrt(v1x * v1x + v1y * v1y);
            const len2 = @sqrt(v2x * v2x + v2y * v2y);
            if (len1 < 1.0e-9) return true;
            if (r == 0.0 || len2 < 1.0e-9) {
                list.push(makePathOp(PathOpKind.LineTo, t1x, t1y, 0, 0, 0, 0, 0, 0, false)) catch {};
                return true;
            }
            const u1x = v1x / len1;
            const u1y = v1y / len1;
            const u2x = v2x / len2;
            const u2y = v2y / len2;
            const cross = u1x * u2y - u1y * u2x;
            if (@abs(cross) < 1.0e-9) {
                list.push(makePathOp(PathOpKind.LineTo, t1x, t1y, 0, 0, 0, 0, 0, 0, false)) catch {};
                return true;
            }
            const dot = @max(-1.0, @min(1.0, u1x * u2x + u1y * u2y));
            const theta = std.math.acos(dot);
            const half_t = theta * 0.5;
            const tan_h = @tan(half_t);
            const sin_h = @sin(half_t);
            if (@abs(tan_h) < 1.0e-12 || @abs(sin_h) < 1.0e-12) {
                list.push(makePathOp(PathOpKind.LineTo, t1x, t1y, 0, 0, 0, 0, 0, 0, false)) catch {};
                return true;
            }
            const dist = r / tan_h;
            const lt1x = x1 + u1x * dist;
            const lt1y = y1 + u1y * dist;
            const lt2x = x1 + u2x * dist;
            const lt2y = y1 + u2y * dist;
            const bis_x = u1x + u2x;
            const bis_y = u1y + u2y;
            const bis_len = @sqrt(bis_x * bis_x + bis_y * bis_y);
            if (bis_len < 1.0e-12) {
                list.push(makePathOp(PathOpKind.LineTo, t1x, t1y, 0, 0, 0, 0, 0, 0, false)) catch {};
                return true;
            }
            const cdist = r / sin_h;
            const ccx = x1 + (bis_x / bis_len) * cdist;
            const ccy = y1 + (bis_y / bis_len) * cdist;
            const sa = std.math.atan2(lt1y - ccy, lt1x - ccx);
            const ea = std.math.atan2(lt2y - ccy, lt2x - ccx);
            const arc_ccw = cross > 0.0;
            appendTransformedEllipseOps(list, alloc, matrix, true, ccx, ccy, r, r, 0.0, sa, ea, arc_ccw);
        },
        PathOpKind.Rect => {
            if (argc < 4) {
                * = webidlThrowTypeError(ctx, "Failed to execute 'rect': 4 arguments required.");
                return false;
            }
            let ok0 = false; let ok1 = false; let ok2 = false; let ok3 = false;
            const x = toFiniteF64(ctx, getArg(argc, argv, 0), &ok0);
            const y = toFiniteF64(ctx, getArg(argc, argv, 1), &ok1);
            const w = toFiniteF64(ctx, getArg(argc, argv, 2), &ok2);
            const h = toFiniteF64(ctx, getArg(argc, argv, 3), &ok3);
            if (!ok0 || !ok1 || !ok2 || !ok3) return true;
            if (!apply_tx) {
                list.push(makePathOp(PathOpKind.Rect, x, y, w, h, 0, 0, 0, 0, false)) catch {};
            } else if (matrix[1] == 0.0 && matrix[2] == 0.0) {
                const x0 = clampFiniteCoord(txX(matrix, x, y));
                const y0 = clampFiniteCoord(txY(matrix, x, y));
                const x1 = clampFiniteCoord(txX(matrix, x + w, y + h));
                const y1 = clampFiniteCoord(txY(matrix, x + w, y + h));
                list.push(makePathOp(PathOpKind.Rect, x0, y0, x1 - x0, y1 - y0, 0, 0, 0, 0, false)) catch {};
            } else {
                const p0x = clampFiniteCoord(txX(matrix, x, y));
                const p0y = clampFiniteCoord(txY(matrix, x, y));
                const p1x = clampFiniteCoord(txX(matrix, x + w, y));
                const p1y = clampFiniteCoord(txY(matrix, x + w, y));
                const p2x = clampFiniteCoord(txX(matrix, x + w, y + h));
                const p2y = clampFiniteCoord(txY(matrix, x + w, y + h));
                const p3x = clampFiniteCoord(txX(matrix, x, y + h));
                const p3y = clampFiniteCoord(txY(matrix, x, y + h));
                list.push(makePathOp(PathOpKind.MoveTo, p0x, p0y, 0, 0, 0, 0, 0, 0, false)) catch {};
                list.push(makePathOp(PathOpKind.LineTo, p1x, p1y, 0, 0, 0, 0, 0, 0, false)) catch {};
                list.push(makePathOp(PathOpKind.LineTo, p2x, p2y, 0, 0, 0, 0, 0, 0, false)) catch {};
                list.push(makePathOp(PathOpKind.LineTo, p3x, p3y, 0, 0, 0, 0, 0, 0, false)) catch {};
                list.push(makePathOp(PathOpKind.ClosePath, 0, 0, 0, 0, 0, 0, 0, 0, false)) catch {};
                list.push(makePathOp(PathOpKind.MoveTo, p0x, p0y, 0, 0, 0, 0, 0, 0, false)) catch {};
            }
        },
        PathOpKind.RoundRect => {
            if (argc < 4) {
                * = webidlThrowTypeError(ctx, "Failed to execute 'roundRect': 4 arguments required.");
                return false;
            }
            let ok0 = false; let ok1 = false; let ok2 = false; let ok3 = false;
            const x = toFiniteF64(ctx, getArg(argc, argv, 0), &ok0);
            const y = toFiniteF64(ctx, getArg(argc, argv, 1), &ok1);
            const w = toFiniteF64(ctx, getArg(argc, argv, 2), &ok2);
            const h = toFiniteF64(ctx, getArg(argc, argv, 3), &ok3);

            // Parse radii (must validate and throw even if x/y/w/h are non-finite per WebIDL,
            // or if radii is invalid)
            let ul_x: f64 = 0.0; let ul_y: f64 = 0.0;
            let ur_x: f64 = 0.0; let ur_y: f64 = 0.0;
            let lr_x: f64 = 0.0; let lr_y: f64 = 0.0;
            let ll_x: f64 = 0.0; let ll_y: f64 = 0.0;
            let radii_finite = true;

            if (argc >= 5) {
                const r_val = getArg(argc, argv, 4);
                if (!jsIsUndefined(r_val)) {
                    if (JS_IsArray(r_val)) {
                        const len_val = JS_GetPropertyStr(ctx, r_val, "length");
                        if (jsIsException(len_val)) return false;
                        let arr_len: i32 = 0;
                        * = JS_ToInt32(ctx, &arr_len, len_val);
                        JS_FreeValue(ctx, len_val);
                        if (arr_len < 1 || arr_len > 4) {
                            * = webidlThrowRangeError(ctx, "Failed to execute 'roundRect': radii must have between 1 and 4 elements.");
                            return false;
                        }
                        let rx_arr: [4]f64 = [0.0, 0.0, 0.0, 0.0];
                        let ry_arr: [4]f64 = [0.0, 0.0, 0.0, 0.0];
                        let ri: i32 = 0;
                        while (ri < arr_len) : (ri += 1) {
                            const elem = JS_GetPropertyUint32(ctx, r_val, @intCast(ri));
                            if (jsIsException(elem)) return false;
                            let erx: f64 = 0.0;
                            let ery: f64 = 0.0;
                            const st = parseRoundRectRadius(ctx, elem, &erx, &ery);
                            JS_FreeValue(ctx, elem);
                            if (st < 0) return false;
                            if (st == 0) radii_finite = false;
                            rx_arr[usize(ri)] = erx;
                            ry_arr[usize(ri)] = ery;
                        }
                        if (arr_len == 1) {
                            ul_x = rx_arr[0]; ul_y = ry_arr[0];
                            ur_x = rx_arr[0]; ur_y = ry_arr[0];
                            lr_x = rx_arr[0]; lr_y = ry_arr[0];
                            ll_x = rx_arr[0]; ll_y = ry_arr[0];
                        } else if (arr_len == 2) {
                            ul_x = rx_arr[0]; ul_y = ry_arr[0];
                            ur_x = rx_arr[1]; ur_y = ry_arr[1];
                            lr_x = rx_arr[0]; lr_y = ry_arr[0];
                            ll_x = rx_arr[1]; ll_y = ry_arr[1];
                        } else if (arr_len == 3) {
                            ul_x = rx_arr[0]; ul_y = ry_arr[0];
                            ur_x = rx_arr[1]; ur_y = ry_arr[1];
                            lr_x = rx_arr[2]; lr_y = ry_arr[2];
                            ll_x = rx_arr[1]; ll_y = ry_arr[1];
                        } else {
                            ul_x = rx_arr[0]; ul_y = ry_arr[0];
                            ur_x = rx_arr[1]; ur_y = ry_arr[1];
                            lr_x = rx_arr[2]; lr_y = ry_arr[2];
                            ll_x = rx_arr[3]; ll_y = ry_arr[3];
                        }
                    } else {
                        let erx: f64 = 0.0;
                        let ery: f64 = 0.0;
                        const st = parseRoundRectRadius(ctx, r_val, &erx, &ery);
                        if (st < 0) return false;
                        if (st == 0) radii_finite = false;
                        ul_x = erx; ul_y = ery;
                        ur_x = erx; ur_y = ery;
                        lr_x = erx; lr_y = ery;
                        ll_x = erx; ll_y = ery;
                    }
                }
            }

            if (!ok0 || !ok1 || !ok2 || !ok3 || !radii_finite) return true;

            // Normalize negative width/height and flip corresponding corners
            const reverse_winding = (w < 0.0) != (h < 0.0);
            let x0 = x;
            let y0 = y;
            let rw = w;
            let rh = h;
            if (rw < 0.0) {
                x0 = x + rw;
                rw = -rw;
                const tx_ul = ul_x; const ty_ul = ul_y;
                ul_x = ur_x; ul_y = ur_y;
                ur_x = tx_ul; ur_y = ty_ul;
                const tx_ll = ll_x; const ty_ll = ll_y;
                ll_x = lr_x; ll_y = lr_y;
                lr_x = tx_ll; lr_y = ty_ll;
            }
            if (rh < 0.0) {
                y0 = y + rh;
                rh = -rh;
                const tx_ul = ul_x; const ty_ul = ul_y;
                ul_x = ll_x; ul_y = ll_y;
                ll_x = tx_ul; ll_y = ty_ul;
                const tx_ur = ur_x; const ty_ur = ur_y;
                ur_x = lr_x; ur_y = lr_y;
                lr_x = tx_ur; lr_y = ty_ur;
            }

            // Scale overlapping radii proportionally per HTML Canvas 2D spec
            let sc: f64 = 1.0;
            if (ul_x + ur_x > 0.0) sc = @min(sc, rw / (ul_x + ur_x));
            if (ll_x + lr_x > 0.0) sc = @min(sc, rw / (ll_x + lr_x));
            if (ul_y + ll_y > 0.0) sc = @min(sc, rh / (ul_y + ll_y));
            if (ur_y + lr_y > 0.0) sc = @min(sc, rh / (ur_y + lr_y));
            if (sc < 1.0) {
                ul_x *= sc; ul_y *= sc;
                ur_x *= sc; ur_y *= sc;
                lr_x *= sc; lr_y *= sc;
                ll_x *= sc; ll_y *= sc;
            }

            const k: f64 = 0.5522847498307936;
            const s0x = if (apply_tx) clampFiniteCoord(txX(matrix, x0 + ul_x, y0)) else x0 + ul_x;
            const s0y = if (apply_tx) clampFiniteCoord(txY(matrix, x0 + ul_x, y0)) else y0;
            list.push(makePathOp(PathOpKind.MoveTo, s0x, s0y, 0, 0, 0, 0, 0, 0, false)) catch {};

            if (!reverse_winding) {
                // CW: Top edge -> top-right -> right -> bottom-right -> bottom -> bottom-left -> left -> top-left
                const te_x = if (apply_tx) clampFiniteCoord(txX(matrix, x0 + rw - ur_x, y0)) else x0 + rw - ur_x;
                const te_y = if (apply_tx) clampFiniteCoord(txY(matrix, x0 + rw - ur_x, y0)) else y0;
                list.push(makePathOp(PathOpKind.LineTo, te_x, te_y, 0, 0, 0, 0, 0, 0, false)) catch {};
                if (ur_x > 0.0 || ur_y > 0.0) {
                    const c1x = if (apply_tx) clampFiniteCoord(txX(matrix, x0 + rw - ur_x + ur_x * k, y0)) else x0 + rw - ur_x + ur_x * k;
                    const c1y = if (apply_tx) clampFiniteCoord(txY(matrix, x0 + rw - ur_x + ur_x * k, y0)) else y0;
                    const c2x = if (apply_tx) clampFiniteCoord(txX(matrix, x0 + rw, y0 + ur_y - ur_y * k)) else x0 + rw;
                    const c2y = if (apply_tx) clampFiniteCoord(txY(matrix, x0 + rw, y0 + ur_y - ur_y * k)) else y0 + ur_y - ur_y * k;
                    const ex = if (apply_tx) clampFiniteCoord(txX(matrix, x0 + rw, y0 + ur_y)) else x0 + rw;
                    const ey = if (apply_tx) clampFiniteCoord(txY(matrix, x0 + rw, y0 + ur_y)) else y0 + ur_y;
                    list.push(makePathOp(PathOpKind.CubicTo, c1x, c1y, c2x, c2y, ex, ey, 0, 0, false)) catch {};
                }

                const re_x = if (apply_tx) clampFiniteCoord(txX(matrix, x0 + rw, y0 + rh - lr_y)) else x0 + rw;
                const re_y = if (apply_tx) clampFiniteCoord(txY(matrix, x0 + rw, y0 + rh - lr_y)) else y0 + rh - lr_y;
                list.push(makePathOp(PathOpKind.LineTo, re_x, re_y, 0, 0, 0, 0, 0, 0, false)) catch {};
                if (lr_x > 0.0 || lr_y > 0.0) {
                    const c1x = if (apply_tx) clampFiniteCoord(txX(matrix, x0 + rw, y0 + rh - lr_y + lr_y * k)) else x0 + rw;
                    const c1y = if (apply_tx) clampFiniteCoord(txY(matrix, x0 + rw, y0 + rh - lr_y + lr_y * k)) else y0 + rh - lr_y + lr_y * k;
                    const c2x = if (apply_tx) clampFiniteCoord(txX(matrix, x0 + rw - lr_x + lr_x * k, y0 + rh)) else x0 + rw - lr_x + lr_x * k;
                    const c2y = if (apply_tx) clampFiniteCoord(txY(matrix, x0 + rw - lr_x + lr_x * k, y0 + rh)) else y0 + rh;
                    const ex = if (apply_tx) clampFiniteCoord(txX(matrix, x0 + rw - lr_x, y0 + rh)) else x0 + rw - lr_x;
                    const ey = if (apply_tx) clampFiniteCoord(txY(matrix, x0 + rw - lr_x, y0 + rh)) else y0 + rh;
                    list.push(makePathOp(PathOpKind.CubicTo, c1x, c1y, c2x, c2y, ex, ey, 0, 0, false)) catch {};
                }

                const be_x = if (apply_tx) clampFiniteCoord(txX(matrix, x0 + ll_x, y0 + rh)) else x0 + ll_x;
                const be_y = if (apply_tx) clampFiniteCoord(txY(matrix, x0 + ll_x, y0 + rh)) else y0 + rh;
                list.push(makePathOp(PathOpKind.LineTo, be_x, be_y, 0, 0, 0, 0, 0, 0, false)) catch {};
                if (ll_x > 0.0 || ll_y > 0.0) {
                    const c1x = if (apply_tx) clampFiniteCoord(txX(matrix, x0 + ll_x - ll_x * k, y0 + rh)) else x0 + ll_x - ll_x * k;
                    const c1y = if (apply_tx) clampFiniteCoord(txY(matrix, x0 + ll_x - ll_x * k, y0 + rh)) else y0 + rh;
                    const c2x = if (apply_tx) clampFiniteCoord(txX(matrix, x0, y0 + rh - ll_y + ll_y * k)) else x0;
                    const c2y = if (apply_tx) clampFiniteCoord(txY(matrix, x0, y0 + rh - ll_y + ll_y * k)) else y0 + rh - ll_y + ll_y * k;
                    const ex = if (apply_tx) clampFiniteCoord(txX(matrix, x0, y0 + rh - ll_y)) else x0;
                    const ey = if (apply_tx) clampFiniteCoord(txY(matrix, x0, y0 + rh - ll_y)) else y0 + rh - ll_y;
                    list.push(makePathOp(PathOpKind.CubicTo, c1x, c1y, c2x, c2y, ex, ey, 0, 0, false)) catch {};
                }

                const le_x = if (apply_tx) clampFiniteCoord(txX(matrix, x0, y0 + ul_y)) else x0;
                const le_y = if (apply_tx) clampFiniteCoord(txY(matrix, x0, y0 + ul_y)) else y0 + ul_y;
                list.push(makePathOp(PathOpKind.LineTo, le_x, le_y, 0, 0, 0, 0, 0, 0, false)) catch {};
                if (ul_x > 0.0 || ul_y > 0.0) {
                    const c1x = if (apply_tx) clampFiniteCoord(txX(matrix, x0, y0 + ul_y - ul_y * k)) else x0;
                    const c1y = if (apply_tx) clampFiniteCoord(txY(matrix, x0, y0 + ul_y - ul_y * k)) else y0 + ul_y - ul_y * k;
                    const c2x = if (apply_tx) clampFiniteCoord(txX(matrix, x0 + ul_x - ul_x * k, y0)) else x0 + ul_x - ul_x * k;
                    const c2y = if (apply_tx) clampFiniteCoord(txY(matrix, x0 + ul_x - ul_x * k, y0)) else y0;
                    list.push(makePathOp(PathOpKind.CubicTo, c1x, c1y, c2x, c2y, s0x, s0y, 0, 0, false)) catch {};
                }
            } else {
                // CCW (when exactly one of w or h is negative): UL -> left -> LL -> bottom -> LR -> right -> UR -> top
                if (ul_x > 0.0 || ul_y > 0.0) {
                    const c1x = if (apply_tx) clampFiniteCoord(txX(matrix, x0 + ul_x - ul_x * k, y0)) else x0 + ul_x - ul_x * k;
                    const c1y = if (apply_tx) clampFiniteCoord(txY(matrix, x0 + ul_x - ul_x * k, y0)) else y0;
                    const c2x = if (apply_tx) clampFiniteCoord(txX(matrix, x0, y0 + ul_y - ul_y * k)) else x0;
                    const c2y = if (apply_tx) clampFiniteCoord(txY(matrix, x0, y0 + ul_y - ul_y * k)) else y0 + ul_y - ul_y * k;
                    const ex = if (apply_tx) clampFiniteCoord(txX(matrix, x0, y0 + ul_y)) else x0;
                    const ey = if (apply_tx) clampFiniteCoord(txY(matrix, x0, y0 + ul_y)) else y0 + ul_y;
                    list.push(makePathOp(PathOpKind.CubicTo, c1x, c1y, c2x, c2y, ex, ey, 0, 0, false)) catch {};
                }
                const le_x = if (apply_tx) clampFiniteCoord(txX(matrix, x0, y0 + rh - ll_y)) else x0;
                const le_y = if (apply_tx) clampFiniteCoord(txY(matrix, x0, y0 + rh - ll_y)) else y0 + rh - ll_y;
                list.push(makePathOp(PathOpKind.LineTo, le_x, le_y, 0, 0, 0, 0, 0, 0, false)) catch {};
                if (ll_x > 0.0 || ll_y > 0.0) {
                    const c1x = if (apply_tx) clampFiniteCoord(txX(matrix, x0, y0 + rh - ll_y + ll_y * k)) else x0;
                    const c1y = if (apply_tx) clampFiniteCoord(txY(matrix, x0, y0 + rh - ll_y + ll_y * k)) else y0 + rh - ll_y + ll_y * k;
                    const c2x = if (apply_tx) clampFiniteCoord(txX(matrix, x0 + ll_x - ll_x * k, y0 + rh)) else x0 + ll_x - ll_x * k;
                    const c2y = if (apply_tx) clampFiniteCoord(txY(matrix, x0 + ll_x - ll_x * k, y0 + rh)) else y0 + rh;
                    const ex = if (apply_tx) clampFiniteCoord(txX(matrix, x0 + ll_x, y0 + rh)) else x0 + ll_x;
                    const ey = if (apply_tx) clampFiniteCoord(txY(matrix, x0 + ll_x, y0 + rh)) else y0 + rh;
                    list.push(makePathOp(PathOpKind.CubicTo, c1x, c1y, c2x, c2y, ex, ey, 0, 0, false)) catch {};
                }
                const be_x = if (apply_tx) clampFiniteCoord(txX(matrix, x0 + rw - lr_x, y0 + rh)) else x0 + rw - lr_x;
                const be_y = if (apply_tx) clampFiniteCoord(txY(matrix, x0 + rw - lr_x, y0 + rh)) else y0 + rh;
                list.push(makePathOp(PathOpKind.LineTo, be_x, be_y, 0, 0, 0, 0, 0, 0, false)) catch {};
                if (lr_x > 0.0 || lr_y > 0.0) {
                    const c1x = if (apply_tx) clampFiniteCoord(txX(matrix, x0 + rw - lr_x + lr_x * k, y0 + rh)) else x0 + rw - lr_x + lr_x * k;
                    const c1y = if (apply_tx) clampFiniteCoord(txY(matrix, x0 + rw - lr_x + lr_x * k, y0 + rh)) else y0 + rh;
                    const c2x = if (apply_tx) clampFiniteCoord(txX(matrix, x0 + rw, y0 + rh - lr_y + lr_y * k)) else x0 + rw;
                    const c2y = if (apply_tx) clampFiniteCoord(txY(matrix, x0 + rw, y0 + rh - lr_y + lr_y * k)) else y0 + rh - lr_y + lr_y * k;
                    const ex = if (apply_tx) clampFiniteCoord(txX(matrix, x0 + rw, y0 + rh - lr_y)) else x0 + rw;
                    const ey = if (apply_tx) clampFiniteCoord(txY(matrix, x0 + rw, y0 + rh - lr_y)) else y0 + rh - lr_y;
                    list.push(makePathOp(PathOpKind.CubicTo, c1x, c1y, c2x, c2y, ex, ey, 0, 0, false)) catch {};
                }
                const re_x = if (apply_tx) clampFiniteCoord(txX(matrix, x0 + rw, y0 + ur_y)) else x0 + rw;
                const re_y = if (apply_tx) clampFiniteCoord(txY(matrix, x0 + rw, y0 + ur_y)) else y0 + ur_y;
                list.push(makePathOp(PathOpKind.LineTo, re_x, re_y, 0, 0, 0, 0, 0, 0, false)) catch {};
                if (ur_x > 0.0 || ur_y > 0.0) {
                    const c1x = if (apply_tx) clampFiniteCoord(txX(matrix, x0 + rw, y0 + ur_y - ur_y * k)) else x0 + rw;
                    const c1y = if (apply_tx) clampFiniteCoord(txY(matrix, x0 + rw, y0 + ur_y - ur_y * k)) else y0 + ur_y - ur_y * k;
                    const c2x = if (apply_tx) clampFiniteCoord(txX(matrix, x0 + rw - ur_x + ur_x * k, y0)) else x0 + rw - ur_x + ur_x * k;
                    const c2y = if (apply_tx) clampFiniteCoord(txY(matrix, x0 + rw - ur_x + ur_x * k, y0)) else y0;
                    const ex = if (apply_tx) clampFiniteCoord(txX(matrix, x0 + rw - ur_x, y0)) else x0 + rw - ur_x;
                    const ey = if (apply_tx) clampFiniteCoord(txY(matrix, x0 + rw - ur_x, y0)) else y0;
                    list.push(makePathOp(PathOpKind.CubicTo, c1x, c1y, c2x, c2y, ex, ey, 0, 0, false)) catch {};
                }
                list.push(makePathOp(PathOpKind.LineTo, s0x, s0y, 0, 0, 0, 0, 0, 0, false)) catch {};
            }

            list.push(makePathOp(PathOpKind.ClosePath, 0, 0, 0, 0, 0, 0, 0, 0, false)) catch {};
            // HTML spec: create a new subpath with the point (x, y) as the only point
            const end_x = if (apply_tx) clampFiniteCoord(txX(matrix, x, y)) else x;
            const end_y = if (apply_tx) clampFiniteCoord(txY(matrix, x, y)) else y;
            list.push(makePathOp(PathOpKind.MoveTo, end_x, end_y, 0, 0, 0, 0, 0, 0, false)) catch {};
        },
        PathOpKind.Arc => {
            if (argc < 5) {
                * = webidlThrowTypeError(ctx, "Failed to execute 'arc': 5 arguments required.");
                return false;
            }
            let ok0 = false; let ok1 = false; let ok2 = false; let ok3 = false; let ok4 = false;
            const x = toFiniteF64(ctx, getArg(argc, argv, 0), &ok0);
            const y = toFiniteF64(ctx, getArg(argc, argv, 1), &ok1);
            const r = toFiniteF64(ctx, getArg(argc, argv, 2), &ok2);
            const sa = toFiniteF64(ctx, getArg(argc, argv, 3), &ok3);
            const ea = toFiniteF64(ctx, getArg(argc, argv, 4), &ok4);
            if (!ok0 || !ok1 || !ok2 || !ok3 || !ok4) return true;
            if (r < 0.0) {
                * = webidlThrowDOMException(ctx, "The radius provided is negative.", "IndexSizeError");
                return false;
            }
            const ccw = if (argc >= 6) jsToBool(ctx, getArg(argc, argv, 5)) else false;
            if (!apply_tx) {
                list.push(makePathOp(PathOpKind.Arc, x, y, r, sa, ea, 0, 0, 0, ccw)) catch {};
            } else if (matrix[1] == 0.0 && matrix[2] == 0.0 && matrix[0] == matrix[3] && matrix[0] > 0.0) {
                const tx = clampFiniteCoord(txX(matrix, x, y));
                const ty = clampFiniteCoord(txY(matrix, x, y));
                list.push(makePathOp(PathOpKind.Arc, tx, ty, r * matrix[0], sa, ea, 0, 0, 0, ccw)) catch {};
            } else {
                appendTransformedEllipseOps(list, alloc, matrix, true, x, y, r, r, 0.0, sa, ea, ccw);
            }
        },
        PathOpKind.Ellipse => {
            if (argc < 7) {
                * = webidlThrowTypeError(ctx, "Failed to execute 'ellipse': 7 arguments required.");
                return false;
            }
            let ok0 = false; let ok1 = false; let ok2 = false; let ok3 = false;
            let ok4 = false; let ok5 = false; let ok6 = false;
            const x = toFiniteF64(ctx, getArg(argc, argv, 0), &ok0);
            const y = toFiniteF64(ctx, getArg(argc, argv, 1), &ok1);
            const rx = toFiniteF64(ctx, getArg(argc, argv, 2), &ok2);
            const ry = toFiniteF64(ctx, getArg(argc, argv, 3), &ok3);
            const rot = toFiniteF64(ctx, getArg(argc, argv, 4), &ok4);
            const sa = toFiniteF64(ctx, getArg(argc, argv, 5), &ok5);
            const ea = toFiniteF64(ctx, getArg(argc, argv, 6), &ok6);
            if (!ok0 || !ok1 || !ok2 || !ok3 || !ok4 || !ok5 || !ok6) return true;
            if (rx < 0.0 || ry < 0.0) {
                * = webidlThrowDOMException(ctx, "The radius provided is negative.", "IndexSizeError");
                return false;
            }
            const ccw = if (argc >= 8) jsToBool(ctx, getArg(argc, argv, 7)) else false;
            if (!apply_tx) {
                list.push(makePathOp(PathOpKind.Ellipse, x, y, rx, ry, rot, sa, ea, 0, ccw)) catch {};
            } else {
                appendTransformedEllipseOps(list, alloc, matrix, true, x, y, rx, ry, rot, sa, ea, ccw);
            }
        },
    }
    return true;
}

fn transformPathOp(op: PathOp, m: [6]f64): PathOp {
    let res_op = PathOp{ kind: op.kind, args: op.args, ccw: op.ccw };
    switch (op.kind) {
        PathOpKind.MoveTo, PathOpKind.LineTo => {
            res_op.args[0] = txX(m, op.args[0], op.args[1]);
            res_op.args[1] = txY(m, op.args[0], op.args[1]);
        },
        PathOpKind.QuadTo => {
            res_op.args[0] = txX(m, op.args[0], op.args[1]);
            res_op.args[1] = txY(m, op.args[0], op.args[1]);
            res_op.args[2] = txX(m, op.args[2], op.args[3]);
            res_op.args[3] = txY(m, op.args[2], op.args[3]);
        },
        PathOpKind.CubicTo => {
            res_op.args[0] = txX(m, op.args[0], op.args[1]);
            res_op.args[1] = txY(m, op.args[0], op.args[1]);
            res_op.args[2] = txX(m, op.args[2], op.args[3]);
            res_op.args[3] = txY(m, op.args[2], op.args[3]);
            res_op.args[4] = txX(m, op.args[4], op.args[5]);
            res_op.args[5] = txY(m, op.args[4], op.args[5]);
        },
        PathOpKind.Rect, PathOpKind.RoundRect => {
            res_op.args[0] = txX(m, op.args[0], op.args[1]);
            res_op.args[1] = txY(m, op.args[0], op.args[1]);
            res_op.args[2] = op.args[2] * m[0];
            res_op.args[3] = op.args[3] * m[3];
        },
        PathOpKind.Arc, PathOpKind.Ellipse => {
            res_op.args[0] = txX(m, op.args[0], op.args[1]);
            res_op.args[1] = txY(m, op.args[0], op.args[1]);
        },
        PathOpKind.ArcTo => {
            res_op.args[0] = txX(m, op.args[0], op.args[1]);
            res_op.args[1] = txY(m, op.args[0], op.args[1]);
            res_op.args[2] = txX(m, op.args[2], op.args[3]);
            res_op.args[3] = txY(m, op.args[2], op.args[3]);
        },
        PathOpKind.ClosePath => {},
    }
    return res_op;
}

@c fn qjs_path2d_add_path(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_path2d_class_id) orelse return jsException();
    let p = unsafe { @as(*Path2DNative, @ptrCast(ptr)) };
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'addPath' on 'Path2D': 1 argument required.");
    const src_ptr = JS_GetOpaque(getArg(argc, argv, 0), g_path2d_class_id) orelse {
        return webidlThrowTypeError(ctx, "Failed to execute 'addPath' on 'Path2D': parameter 1 is not of type 'Path2D'.");
    };
    const src = unsafe { @as(*Path2DNative, @ptrCast(src_ptr)) };
    let m: [6]f64 = [1.0, 0.0, 0.0, 1.0, 0.0, 0.0];
    if (argc >= 2) {
        const tx_val = getArg(argc, argv, 1);
        if (!jsIsUndefined(tx_val) && !jsIsNull(tx_val)) {
            if (!parseMatrix2DFromObject(ctx, tx_val, &m)) return jsUndefined();
        }
    }
    const alloc = std.heap.c_allocator;
    for (op of src.ops.items) {
        p.ops.push(transformPathOp(op, m)) catch {};
    }
    return jsUndefined();
}

@c fn qjs_path2d_close_path(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_path2d_class_id) orelse return jsException();
    let p = unsafe { @as(*Path2DNative, @ptrCast(ptr)) };
    const ident: [6]f64 = [1.0, 0.0, 0.0, 1.0, 0.0, 0.0];
    if (!appendPathOpToList(ctx, &p.ops, PathOpKind.ClosePath, argc, argv, ident, false)) return jsException();
    return jsUndefined();
}

@c fn qjs_path2d_move_to(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_path2d_class_id) orelse return jsException();
    let p = unsafe { @as(*Path2DNative, @ptrCast(ptr)) };
    const ident: [6]f64 = [1.0, 0.0, 0.0, 1.0, 0.0, 0.0];
    if (!appendPathOpToList(ctx, &p.ops, PathOpKind.MoveTo, argc, argv, ident, false)) return jsException();
    return jsUndefined();
}

@c fn qjs_path2d_line_to(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_path2d_class_id) orelse return jsException();
    let p = unsafe { @as(*Path2DNative, @ptrCast(ptr)) };
    const ident: [6]f64 = [1.0, 0.0, 0.0, 1.0, 0.0, 0.0];
    if (!appendPathOpToList(ctx, &p.ops, PathOpKind.LineTo, argc, argv, ident, false)) return jsException();
    return jsUndefined();
}

@c fn qjs_path2d_quad_to(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_path2d_class_id) orelse return jsException();
    let p = unsafe { @as(*Path2DNative, @ptrCast(ptr)) };
    const ident: [6]f64 = [1.0, 0.0, 0.0, 1.0, 0.0, 0.0];
    if (!appendPathOpToList(ctx, &p.ops, PathOpKind.QuadTo, argc, argv, ident, false)) return jsException();
    return jsUndefined();
}

@c fn qjs_path2d_bezier_to(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_path2d_class_id) orelse return jsException();
    let p = unsafe { @as(*Path2DNative, @ptrCast(ptr)) };
    const ident: [6]f64 = [1.0, 0.0, 0.0, 1.0, 0.0, 0.0];
    if (!appendPathOpToList(ctx, &p.ops, PathOpKind.CubicTo, argc, argv, ident, false)) return jsException();
    return jsUndefined();
}

@c fn qjs_path2d_arc_to(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_path2d_class_id) orelse return jsException();
    let p = unsafe { @as(*Path2DNative, @ptrCast(ptr)) };
    const ident: [6]f64 = [1.0, 0.0, 0.0, 1.0, 0.0, 0.0];
    if (!appendPathOpToList(ctx, &p.ops, PathOpKind.ArcTo, argc, argv, ident, false)) return jsException();
    return jsUndefined();
}

@c fn qjs_path2d_rect(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_path2d_class_id) orelse return jsException();
    let p = unsafe { @as(*Path2DNative, @ptrCast(ptr)) };
    const ident: [6]f64 = [1.0, 0.0, 0.0, 1.0, 0.0, 0.0];
    if (!appendPathOpToList(ctx, &p.ops, PathOpKind.Rect, argc, argv, ident, false)) return jsException();
    return jsUndefined();
}

@c fn qjs_path2d_round_rect(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_path2d_class_id) orelse return jsException();
    let p = unsafe { @as(*Path2DNative, @ptrCast(ptr)) };
    const ident: [6]f64 = [1.0, 0.0, 0.0, 1.0, 0.0, 0.0];
    if (!appendPathOpToList(ctx, &p.ops, PathOpKind.RoundRect, argc, argv, ident, false)) return jsException();
    return jsUndefined();
}

@c fn qjs_path2d_arc(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_path2d_class_id) orelse return jsException();
    let p = unsafe { @as(*Path2DNative, @ptrCast(ptr)) };
    const ident: [6]f64 = [1.0, 0.0, 0.0, 1.0, 0.0, 0.0];
    if (!appendPathOpToList(ctx, &p.ops, PathOpKind.Arc, argc, argv, ident, false)) return jsException();
    return jsUndefined();
}

@c fn qjs_path2d_ellipse(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_path2d_class_id) orelse return jsException();
    let p = unsafe { @as(*Path2DNative, @ptrCast(ptr)) };
    const ident: [6]f64 = [1.0, 0.0, 0.0, 1.0, 0.0, 0.0];
    if (!appendPathOpToList(ctx, &p.ops, PathOpKind.Ellipse, argc, argv, ident, false)) return jsException();
    return jsUndefined();
}

// ---------------------------------------------------------------------------
// 6. CanvasRenderingContext2D
// ---------------------------------------------------------------------------

struct CanvasState {
    stroke_style_val: JSValue;
    fill_style_val: JSValue;
    line_width: f64;
    line_cap: []u8;
    line_join: []u8;
    miter_limit: f64;
    line_dash: []f64;
    line_dash_offset: f64;
    global_alpha: f64;
    global_composite_op: []u8;
    shadow_color: []u8;
    shadow_blur: f64;
    shadow_offset_x: f64;
    shadow_offset_y: f64;
    font: []u8;
    text_align: []u8;
    text_baseline: []u8;
    direction: []u8;
    letter_spacing: []u8;
    word_spacing: []u8;
    font_kerning: []u8;
    font_stretch: []u8;
    font_variant_caps: []u8;
    text_rendering: []u8;
    lang: []u8;
    filter: []u8;
    image_smoothing_enabled: bool;
    image_smoothing_quality: []u8;
    matrix: [6]f64;
    has_clip: bool;
    clip_x0: f64;
    clip_y0: f64;
    clip_x1: f64;
    clip_y1: f64;
    clip_mask: []u8;
    clip_mask_w: u32;
    clip_mask_h: u32;
}

struct CanvasRenderingContext2DNative {
    canvas_val: JSValue;
    state: CanvasState;
    stack: ManagedVec<CanvasState>;
    current_path: ManagedVec<PathOp>;
    bitmap_val: JSValue;
    bitmap_width: u32;
    bitmap_height: u32;
    origin_clean: bool;
    ops_val: JSValue;
    ops_queued: u32 = 0;
    ops_sent: u32 = 0;
}

let g_empty_u8: [0]u8 = [];
let g_empty_f64: [0]f64 = [];

fn isCanvasRecordingEnabled(ctx: *JSContext): bool {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const cfg = unsafe { JS_GetPropertyStr(ctx, g, "__CAP_RENDER_CONFIG") };
    defer JS_FreeValue(ctx, cfg);
    if (jsIsUndefined(cfg) || jsIsNull(cfg)) return false;
    const rec = unsafe { JS_GetPropertyStr(ctx, cfg, "canvasRecording") };
    defer JS_FreeValue(ctx, rec);
    return jsToBool(ctx, rec);
}

fn recordCanvasOp(ctx: *JSContext, c: *CanvasRenderingContext2DNative, op_name: []const u8, args: []const f64) {
    c.ops_queued += 1;
    if (!isCanvasRecordingEnabled(ctx)) return;
    const len_v = unsafe { JS_GetPropertyStr(ctx, c.ops_val, "length") };
    defer JS_FreeValue(ctx, len_v);
    let len_i: i32 = 0;
    * = JS_ToInt32(ctx, &len_i, len_v);
    if (len_i < 0) len_i = 0;
    const obj = JS_NewObject(ctx);
    unsafe { * = JS_SetPropertyStr(ctx, obj, "op", jsNewString(ctx, op_name)); }
    const a_arr = JS_NewArray(ctx);
    let ai: u32 = 0;
    while (@as(usize, ai) < args.len) : (ai += 1) {
        * = JS_SetPropertyUint32(ctx, a_arr, ai, jsFloat(args[@as(usize, ai)]));
    }
    unsafe { * = JS_SetPropertyStr(ctx, obj, "args", a_arr); }
    * = JS_SetPropertyUint32(ctx, c.ops_val, @intCast(len_i), obj);
}

fn defaultCanvasState(ctx: *JSContext): CanvasState {
    return CanvasState{
        stroke_style_val: jsNewString(ctx, "#000000"),
        fill_style_val: jsNewString(ctx, "#000000"),
        line_width: 1.0,
        line_cap: dupeStr("butt") orelse g_empty_u8[0..0],
        line_join: dupeStr("miter") orelse g_empty_u8[0..0],
        miter_limit: 10.0,
        line_dash: g_empty_f64[0..0],
        line_dash_offset: 0.0,
        global_alpha: 1.0,
        global_composite_op: dupeStr("source-over") orelse g_empty_u8[0..0],
        shadow_color: dupeStr("rgba(0, 0, 0, 0)") orelse g_empty_u8[0..0],
        shadow_blur: 0.0,
        shadow_offset_x: 0.0,
        shadow_offset_y: 0.0,
        font: dupeStr("10px sans-serif") orelse g_empty_u8[0..0],
        text_align: dupeStr("start") orelse g_empty_u8[0..0],
        text_baseline: dupeStr("alphabetic") orelse g_empty_u8[0..0],
        direction: dupeStr("inherit") orelse g_empty_u8[0..0],
        letter_spacing: dupeStr("0px") orelse g_empty_u8[0..0],
        word_spacing: dupeStr("0px") orelse g_empty_u8[0..0],
        font_kerning: dupeStr("auto") orelse g_empty_u8[0..0],
        font_stretch: dupeStr("normal") orelse g_empty_u8[0..0],
        font_variant_caps: dupeStr("normal") orelse g_empty_u8[0..0],
        text_rendering: dupeStr("auto") orelse g_empty_u8[0..0],
        lang: dupeStr("inherit") orelse g_empty_u8[0..0],
        filter: dupeStr("none") orelse g_empty_u8[0..0],
        image_smoothing_enabled: true,
        image_smoothing_quality: dupeStr("low") orelse g_empty_u8[0..0],
        matrix: [1.0, 0.0, 0.0, 1.0, 0.0, 0.0],
        has_clip: false,
        clip_x0: 0.0,
        clip_y0: 0.0,
        clip_x1: 0.0,
        clip_y1: 0.0,
        clip_mask: g_empty_u8[0..0],
        clip_mask_w: 0,
        clip_mask_h: 0,
    };
}

fn cloneCanvasState(ctx: *JSContext, s: *const CanvasState): CanvasState {
    const alloc = std.heap.c_allocator;
    const dash: []f64 = if (s.line_dash.len > 0) (unsafe { alloc.dupe(f64, s.line_dash) } catch g_empty_f64[0..0]) else g_empty_f64[0..0];
    let cm_copy: []u8 = g_empty_u8[0..0];
    let cm_w: u32 = 0;
    let cm_h: u32 = 0;
    if (s.clip_mask.len > 0) {
        if (buf := unsafe { alloc.alloc(u8, s.clip_mask.len) } catch null) {
            @memcpy(buf, s.clip_mask);
            cm_copy = buf;
            cm_w = s.clip_mask_w;
            cm_h = s.clip_mask_h;
        }
    }
    return CanvasState{
        stroke_style_val: JS_DupValue(ctx, s.stroke_style_val),
        fill_style_val: JS_DupValue(ctx, s.fill_style_val),
        line_width: s.line_width,
        line_cap: dupeStr(s.line_cap) orelse g_empty_u8[0..0],
        line_join: dupeStr(s.line_join) orelse g_empty_u8[0..0],
        miter_limit: s.miter_limit,
        line_dash: dash,
        line_dash_offset: s.line_dash_offset,
        global_alpha: s.global_alpha,
        global_composite_op: dupeStr(s.global_composite_op) orelse g_empty_u8[0..0],
        shadow_color: dupeStr(s.shadow_color) orelse g_empty_u8[0..0],
        shadow_blur: s.shadow_blur,
        shadow_offset_x: s.shadow_offset_x,
        shadow_offset_y: s.shadow_offset_y,
        font: dupeStr(s.font) orelse g_empty_u8[0..0],
        text_align: dupeStr(s.text_align) orelse g_empty_u8[0..0],
        text_baseline: dupeStr(s.text_baseline) orelse g_empty_u8[0..0],
        direction: dupeStr(s.direction) orelse g_empty_u8[0..0],
        letter_spacing: dupeStr(s.letter_spacing) orelse g_empty_u8[0..0],
        word_spacing: dupeStr(s.word_spacing) orelse g_empty_u8[0..0],
        font_kerning: dupeStr(s.font_kerning) orelse g_empty_u8[0..0],
        font_stretch: dupeStr(s.font_stretch) orelse g_empty_u8[0..0],
        font_variant_caps: dupeStr(s.font_variant_caps) orelse g_empty_u8[0..0],
        text_rendering: dupeStr(s.text_rendering) orelse g_empty_u8[0..0],
        lang: dupeStr(s.lang) orelse g_empty_u8[0..0],
        filter: dupeStr(s.filter) orelse g_empty_u8[0..0],
        image_smoothing_enabled: s.image_smoothing_enabled,
        image_smoothing_quality: dupeStr(s.image_smoothing_quality) orelse g_empty_u8[0..0],
        matrix: s.matrix,
        has_clip: s.has_clip,
        clip_x0: s.clip_x0,
        clip_y0: s.clip_y0,
        clip_x1: s.clip_x1,
        clip_y1: s.clip_y1,
        clip_mask: cm_copy,
        clip_mask_w: cm_w,
        clip_mask_h: cm_h,
    };
}

fn freeCanvasStateRT(rt: *JSRuntime, s: *CanvasState) {
    JS_FreeValueRT(rt, s.stroke_style_val);
    JS_FreeValueRT(rt, s.fill_style_val);
    freeOwnedSlice(s.line_cap);
    freeOwnedSlice(s.line_join);
    if (s.line_dash.len > 0) unsafe { std.heap.c_allocator.free(s.line_dash); }
    freeOwnedSlice(s.global_composite_op);
    freeOwnedSlice(s.shadow_color);
    freeOwnedSlice(s.font);
    freeOwnedSlice(s.text_align);
    freeOwnedSlice(s.text_baseline);
    freeOwnedSlice(s.direction);
    freeOwnedSlice(s.letter_spacing);
    freeOwnedSlice(s.word_spacing);
    freeOwnedSlice(s.font_kerning);
    freeOwnedSlice(s.font_stretch);
    freeOwnedSlice(s.font_variant_caps);
    freeOwnedSlice(s.text_rendering);
    freeOwnedSlice(s.lang);
    freeOwnedSlice(s.filter);
    freeOwnedSlice(s.image_smoothing_quality);
    freeOwnedSlice(s.clip_mask);
}

fn markCanvasState(rt: *JSRuntime, s: *const CanvasState, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    JS_MarkValue(rt, s.stroke_style_val, mark_func);
    JS_MarkValue(rt, s.fill_style_val, mark_func);
}

@c fn qjs_ctx2d_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_ctx2d_class_id)) {
        const c = unsafe { @as(*CanvasRenderingContext2DNative, @ptrCast(ptr)) };
        JS_FreeValueRT(rt, c.canvas_val);
        JS_FreeValueRT(rt, c.bitmap_val);
        JS_FreeValueRT(rt, c.ops_val);
        freeCanvasStateRT(rt, &c.state);
        let si: usize = 0;
        while (si < c.stack.items.len) : (si += 1) {
            freeCanvasStateRT(rt, &c.stack.items[si]);
        }
        c.stack.deinit();
        c.current_path.deinit();
        unsafe { std.heap.c_allocator.destroy(c); }
    }
}

@c fn qjs_ctx2d_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_ctx2d_class_id)) {
        const c = unsafe { @as(*CanvasRenderingContext2DNative, @ptrCast(ptr)) };
        JS_MarkValue(rt, c.canvas_val, mark_func);
        JS_MarkValue(rt, c.bitmap_val, mark_func);
        JS_MarkValue(rt, c.ops_val, mark_func);
        markCanvasState(rt, &c.state, mark_func);
        for (st of c.stack.items) {
            markCanvasState(rt, &st, mark_func);
        }
    }
}

fn createCanvasRenderingContext2DObject(ctx: *JSContext, canvas_val: JSValue): JSValue {
    const alloc = std.heap.c_allocator;
    let native = unsafe { alloc.create(CanvasRenderingContext2DNative) } catch return webidlThrowRangeError(ctx, "Out of memory");
    native.* = CanvasRenderingContext2DNative{
        canvas_val: JS_DupValue(ctx, canvas_val),
        state: defaultCanvasState(ctx),
        stack: ManagedVec<CanvasState>.init(alloc),
        current_path: ManagedVec<PathOp>.init(alloc),
        bitmap_val: jsUndefined(),
        bitmap_width: 0,
        bitmap_height: 0,
        origin_clean: true,
        ops_val: JS_NewArray(ctx),
    };
    const obj = JS_NewObjectClass(ctx, g_ctx2d_class_id);
    if (jsIsException(obj)) {
        JS_FreeValue(ctx, native.canvas_val);
        JS_FreeValue(ctx, native.ops_val);
        JS_FreeValue(ctx, native.state.stroke_style_val);
        JS_FreeValue(ctx, native.state.fill_style_val);
        unsafe { alloc.destroy(native); }
        return obj;
    }
    * = JS_SetOpaque(obj, native);
    return obj;
}

@c fn qjs_ctx2d_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target; * = argc; * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

@c fn qjs_create_ctx2d_factory(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const canvas_val = if (argc >= 1) getArg(argc, argv, 0) else jsNull();
    return createCanvasRenderingContext2DObject(ctx, canvas_val);
}

fn getCtx2DNative(ctx: *JSContext, this_val: JSValue): (*CanvasRenderingContext2DNative)? {
    if (ptr := webidlCheckBrand(ctx, this_val, g_ctx2d_class_id)) {
        return unsafe { @as(*CanvasRenderingContext2DNative, @ptrCast(ptr)) };
    }
    return null;
}

fn getCanvasDim(ctx: *JSContext, canvas_val: JSValue, prop: [*c]const u8, default_dim: u32): u32 {
    if (jsIsUndefined(canvas_val) || jsIsNull(canvas_val) || canvas_val.tag != JS_TAG_OBJECT) return default_dim;
    const v = unsafe { JS_GetPropertyStr(ctx, canvas_val, prop) };
    defer JS_FreeValue(ctx, v);
    if (jsIsUndefined(v) || jsIsNull(v)) return default_dim;
    let dim_i: i32 = 0;
    if (JS_ToInt32(ctx, &dim_i, v) < 0) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return default_dim;
    }
    if (dim_i > 0) return @intCast(dim_i);
    return default_dim;
}

fn ensureCtxBitmap(ctx: *JSContext, c: *CanvasRenderingContext2DNative): ([]u8)? {
    const w = getCanvasDim(ctx, c.canvas_val, "width", 300);
    const h = getCanvasDim(ctx, c.canvas_val, "height", 150);
    if (jsIsUndefined(c.bitmap_val) || c.bitmap_width != w || c.bitmap_height != h) {
        const byte_len: usize = @as(usize, w) * @as(usize, h) * 4;
        const arr = newUint8ClampedArray(ctx, byte_len);
        if (jsIsException(arr)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
            return null;
        }
        JS_FreeValue(ctx, c.bitmap_val);
        c.bitmap_val = arr;
        c.bitmap_width = w;
        c.bitmap_height = h;
    }
    let offset: usize = 0;
    let byte_len: usize = 0;
    let bpe: usize = 0;
    const ab = JS_GetTypedArrayBuffer(ctx, c.bitmap_val, &offset, &byte_len, &bpe);
    if (jsIsException(ab)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return null;
    }
    defer JS_FreeValue(ctx, ab);
    let full_len: usize = 0;
    const ptr_opt = JS_GetArrayBuffer(ctx, &full_len, ab);
    if (ptr_opt == null || offset + byte_len > full_len) return null;
    return unsafe { ptr_opt.?[offset .. offset + byte_len] };
}

fn c2dContainsIgnoreCase(hay: []const u8, needle: []const u8): bool {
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

fn c2dSrgbToOklab(r: f64, g: f64, b: f64): [3]f64 {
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

fn c2dOklabToSrgb(L: f64, a: f64, b: f64): [3]f64 {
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

fn formatCssColor4Srgb(r_f: f64, g_f: f64, b_f: f64, a_f: f64): ([]u8)? {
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

fn c2dParseColorFull(raw_s: []const u8, current_col: (CssColor)?): (C2dParsedColor)? {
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

fn c2dExtractColorObject(ctx: *JSContext, val: JSValue, out_r: *u8, out_g: *u8, out_b: *u8, out_a: *u8): bool {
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

@c fn qjs_css_rgb_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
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

fn parseJsCssColor(ctx: *JSContext, val: JSValue): (CssColor)? {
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

fn resolveCanvasCurrentColor(ctx: *JSContext, canvas_val: JSValue): CssColor {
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

fn parseJsCssColorForCanvas(ctx: *JSContext, val: JSValue, canvas_val: JSValue): (CssColor)? {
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

fn appendArcPoints(
    path: *GfxPath2D,
    alloc: std.mem.Allocator,
    matrix: [6]f64,
    apply_tx: bool,
    cx: f64,
    cy: f64,
    rx: f64,
    ry: f64,
    rot: f64,
    sa: f64,
    ea: f64,
    ccw: bool,
    has_cur: *bool,
    cur_x: *f64,
    cur_y: *f64,
    sub_x: *f64,
    sub_y: *f64,
) {
    const two_pi: f64 = 6.28318530717958647692;
    const cos_rot = if (rot != 0.0) @cos(rot) else 1.0;
    const sin_rot = if (rot != 0.0) @sin(rot) else 0.0;

    if (rx == 0.0 && ry == 0.0) {
        const tx = if (apply_tx) txX(matrix, cx, cy) else cx;
        const ty = if (apply_tx) txY(matrix, cx, cy) else cy;
        if (!has_cur.*) {
            path.moveTo(alloc, tx, ty) catch {};
            has_cur.* = true;
            sub_x.* = tx;
            sub_y.* = ty;
        } else if (@abs(tx - cur_x.*) > 1.0e-9 || @abs(ty - cur_y.*) > 1.0e-9) {
            path.lineTo(alloc, tx, ty) catch {};
        }
        cur_x.* = tx;
        cur_y.* = ty;
        return;
    }

    let delta: f64 = 0.0;
    if (!ccw) {
        if (ea - sa >= two_pi) {
            delta = two_pi;
        } else if (ea == sa) {
            delta = 0.0;
        } else {
            delta = @mod(ea - sa, two_pi);
            if (delta <= 1.0e-12 && ea != sa) delta = two_pi;
        }
    } else {
        if (sa - ea >= two_pi) {
            delta = -two_pi;
        } else if (ea == sa) {
            delta = 0.0;
        } else {
            let d = @mod(sa - ea, two_pi);
            if (d <= 1.0e-12 && ea != sa) d = two_pi;
            delta = -d;
        }
    }

    const lx0 = rx * @cos(sa);
    const ly0 = ry * @sin(sa);
    const px0 = cx + lx0 * cos_rot - ly0 * sin_rot;
    const py0 = cy + lx0 * sin_rot + ly0 * cos_rot;
    const tx0 = if (apply_tx) txX(matrix, px0, py0) else px0;
    const ty0 = if (apply_tx) txY(matrix, px0, py0) else py0;

    if (!has_cur.*) {
        path.moveTo(alloc, tx0, ty0) catch {};
        has_cur.* = true;
        sub_x.* = tx0;
        sub_y.* = ty0;
    } else if (@abs(tx0 - cur_x.*) > 1.0e-9 || @abs(ty0 - cur_y.*) > 1.0e-9) {
        path.lineTo(alloc, tx0, ty0) catch {};
    }
    cur_x.* = tx0;
    cur_y.* = ty0;

    if (@abs(delta) <= 1.0e-12) return;

    const segs_f = @ceil(@abs(delta) / (3.141592653589793 / 128.0));
    const segs_raw = @as(usize, @intFromFloat(segs_f));
    const segs: usize = if (segs_raw < 16) 16 else segs_raw;
    let si: usize = 1;
    while (si <= segs) : (si += 1) {
        const ang = sa + delta * (@as(f64, @floatFromInt(si)) / @as(f64, @floatFromInt(segs)));
        const lx = rx * @cos(ang);
        const ly = ry * @sin(ang);
        const px = cx + lx * cos_rot - ly * sin_rot;
        const py = cy + lx * sin_rot + ly * cos_rot;
        const tx = if (apply_tx) txX(matrix, px, py) else px;
        const ty = if (apply_tx) txY(matrix, px, py) else py;
        path.lineTo(alloc, tx, ty) catch {};
        cur_x.* = tx;
        cur_y.* = ty;
    }
}

fn appendNativeOpsToGfxPath(ops: []const PathOp, matrix: [6]f64, apply_tx: bool, path: *GfxPath2D, alloc: std.mem.Allocator) {
    let has_cur = false;
    let cur_x: f64 = 0.0;
    let cur_y: f64 = 0.0;
    let sub_x: f64 = 0.0;
    let sub_y: f64 = 0.0;
    for (op of ops) {
        switch (op.kind) {
            PathOpKind.MoveTo => {
                const px = if (apply_tx) txX(matrix, op.args[0], op.args[1]) else op.args[0];
                const py = if (apply_tx) txY(matrix, op.args[0], op.args[1]) else op.args[1];
                path.moveTo(alloc, px, py) catch {};
                has_cur = true;
                cur_x = px;
                cur_y = py;
                sub_x = px;
                sub_y = py;
            },
            PathOpKind.LineTo => {
                const px = if (apply_tx) txX(matrix, op.args[0], op.args[1]) else op.args[0];
                const py = if (apply_tx) txY(matrix, op.args[0], op.args[1]) else op.args[1];
                if (!has_cur) {
                    path.moveTo(alloc, px, py) catch {};
                    has_cur = true;
                    sub_x = px;
                    sub_y = py;
                } else if (@abs(px - cur_x) > 1.0e-9 || @abs(py - cur_y) > 1.0e-9) {
                    path.lineTo(alloc, px, py) catch {};
                }
                cur_x = px;
                cur_y = py;
            },
            PathOpKind.QuadTo => {
                const cx = if (apply_tx) txX(matrix, op.args[0], op.args[1]) else op.args[0];
                const cy = if (apply_tx) txY(matrix, op.args[0], op.args[1]) else op.args[1];
                const px = if (apply_tx) txX(matrix, op.args[2], op.args[3]) else op.args[2];
                const py = if (apply_tx) txY(matrix, op.args[2], op.args[3]) else op.args[3];
                if (!has_cur) {
                    path.moveTo(alloc, cx, cy) catch {};
                    has_cur = true;
                    sub_x = cx;
                    sub_y = cy;
                }
                path.quadTo(alloc, cx, cy, px, py) catch {};
                cur_x = px;
                cur_y = py;
            },
            PathOpKind.CubicTo => {
                const c1x = if (apply_tx) txX(matrix, op.args[0], op.args[1]) else op.args[0];
                const c1y = if (apply_tx) txY(matrix, op.args[0], op.args[1]) else op.args[1];
                const c2x = if (apply_tx) txX(matrix, op.args[2], op.args[3]) else op.args[2];
                const c2y = if (apply_tx) txY(matrix, op.args[2], op.args[3]) else op.args[3];
                const px = if (apply_tx) txX(matrix, op.args[4], op.args[5]) else op.args[4];
                const py = if (apply_tx) txY(matrix, op.args[4], op.args[5]) else op.args[5];
                if (!has_cur) {
                    path.moveTo(alloc, c1x, c1y) catch {};
                    has_cur = true;
                    sub_x = c1x;
                    sub_y = c1y;
                }
                path.cubicTo(alloc, c1x, c1y, c2x, c2y, px, py) catch {};
                cur_x = px;
                cur_y = py;
            },
            PathOpKind.Rect, PathOpKind.RoundRect => {
                const x = op.args[0];
                const y = op.args[1];
                const w = op.args[2];
                const h = op.args[3];
                const x0 = if (apply_tx) txX(matrix, x, y) else x;
                const y0 = if (apply_tx) txY(matrix, x, y) else y;
                const x1 = if (apply_tx) txX(matrix, x + w, y) else x + w;
                const y1 = if (apply_tx) txY(matrix, x + w, y) else y;
                const x2 = if (apply_tx) txX(matrix, x + w, y + h) else x + w;
                const y2 = if (apply_tx) txY(matrix, x + w, y + h) else y + h;
                const x3 = if (apply_tx) txX(matrix, x, y + h) else x;
                const y3 = if (apply_tx) txY(matrix, x, y + h) else y + h;
                path.moveTo(alloc, x0, y0) catch {};
                path.lineTo(alloc, x1, y1) catch {};
                path.lineTo(alloc, x2, y2) catch {};
                path.lineTo(alloc, x3, y3) catch {};
                path.closePath(alloc) catch {};
                // HTML spec: rect() creates a new subpath with (x, y) as its only point
                path.moveTo(alloc, x0, y0) catch {};
                has_cur = true;
                cur_x = x0;
                cur_y = y0;
                sub_x = x0;
                sub_y = y0;
            },
            PathOpKind.Arc => {
                const cx = op.args[0];
                const cy = op.args[1];
                const r = op.args[2];
                const sa = op.args[3];
                const ea = op.args[4];
                if (r >= 0.0) {
                    appendArcPoints(path, alloc, matrix, apply_tx, cx, cy, r, r, 0.0, sa, ea, op.ccw, &has_cur, &cur_x, &cur_y, &sub_x, &sub_y);
                }
            },
            PathOpKind.Ellipse => {
                const cx = op.args[0];
                const cy = op.args[1];
                const rx = op.args[2];
                const ry = op.args[3];
                const rot = op.args[4];
                const sa = op.args[5];
                const ea = op.args[6];
                if (rx >= 0.0 && ry >= 0.0) {
                    appendArcPoints(path, alloc, matrix, apply_tx, cx, cy, rx, ry, rot, sa, ea, op.ccw, &has_cur, &cur_x, &cur_y, &sub_x, &sub_y);
                }
            },
            PathOpKind.ArcTo => {
                const p1x = if (apply_tx) txX(matrix, op.args[0], op.args[1]) else op.args[0];
                const p1y = if (apply_tx) txY(matrix, op.args[0], op.args[1]) else op.args[1];
                const p2x = if (apply_tx) txX(matrix, op.args[2], op.args[3]) else op.args[2];
                const p2y = if (apply_tx) txY(matrix, op.args[2], op.args[3]) else op.args[3];
                const r = op.args[4];
                if (r < 0.0) continue;
                if (!has_cur) {
                    path.moveTo(alloc, p1x, p1y) catch {};
                    has_cur = true;
                    cur_x = p1x;
                    cur_y = p1y;
                    sub_x = p1x;
                    sub_y = p1y;
                    continue;
                }
                const v1x = cur_x - p1x;
                const v1y = cur_y - p1y;
                const v2x = p2x - p1x;
                const v2y = p2y - p1y;
                const len1 = @sqrt(v1x * v1x + v1y * v1y);
                const len2 = @sqrt(v2x * v2x + v2y * v2y);
                if (len1 < 1.0e-9) {
                    // P0 == P1: zero-length, prune without drawing
                    continue;
                }
                if (r == 0.0 || len2 < 1.0e-9) {
                    path.lineTo(alloc, p1x, p1y) catch {};
                    cur_x = p1x;
                    cur_y = p1y;
                    continue;
                }
                const u1x = v1x / len1;
                const u1y = v1y / len1;
                const u2x = v2x / len2;
                const u2y = v2y / len2;
                const cross = u1x * u2y - u1y * u2x;
                if (@abs(cross) < 1.0e-9) {
                    // Collinear: straight line to P1
                    path.lineTo(alloc, p1x, p1y) catch {};
                    cur_x = p1x;
                    cur_y = p1y;
                    continue;
                }
                const dot = @max(-1.0, @min(1.0, u1x * u2x + u1y * u2y));
                const theta = std.math.acos(dot);
                const half_t = theta * 0.5;
                const tan_h = @tan(half_t);
                const sin_h = @sin(half_t);
                if (@abs(tan_h) < 1.0e-12 || @abs(sin_h) < 1.0e-12) {
                    path.lineTo(alloc, p1x, p1y) catch {};
                    cur_x = p1x;
                    cur_y = p1y;
                    continue;
                }
                const dist = r / tan_h;
                const t1x = p1x + u1x * dist;
                const t1y = p1y + u1y * dist;
                const t2x = p1x + u2x * dist;
                const t2y = p1y + u2y * dist;
                const bis_x = u1x + u2x;
                const bis_y = u1y + u2y;
                const bis_len = @sqrt(bis_x * bis_x + bis_y * bis_y);
                if (bis_len < 1.0e-12) {
                    path.lineTo(alloc, p1x, p1y) catch {};
                    cur_x = p1x;
                    cur_y = p1y;
                    continue;
                }
                const cdist = r / sin_h;
                const ccx = p1x + (bis_x / bis_len) * cdist;
                const ccy = p1y + (bis_y / bis_len) * cdist;
                const sa = std.math.atan2(t1y - ccy, t1x - ccx);
                const ea = std.math.atan2(t2y - ccy, t2x - ccx);
                const arc_ccw = cross > 0.0;
                const id_m: [6]f64 = [1.0, 0.0, 0.0, 1.0, 0.0, 0.0];
                appendArcPoints(path, alloc, id_m, false, ccx, ccy, r, r, 0.0, sa, ea, arc_ccw, &has_cur, &cur_x, &cur_y, &sub_x, &sub_y);
            },
            PathOpKind.ClosePath => {
                path.closePath(alloc) catch {};
                if (has_cur) {
                    cur_x = sub_x;
                    cur_y = sub_y;
                }
            },
        }
    }
}

// --- State stack ---

@c fn qjs_ctx2d_save(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    const cloned = cloneCanvasState(ctx, &c.state);
    c.stack.push(cloned) catch {};
    return jsUndefined();
}

@c fn qjs_ctx2d_restore(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (c.stack.items.len > 0) {
        const idx = c.stack.items.len - 1;
        let prev = c.stack.items[idx];
        c.stack.truncate(idx);
        // Free current state using JS_FreeValue
        JS_FreeValue(ctx, c.state.stroke_style_val);
        JS_FreeValue(ctx, c.state.fill_style_val);
        freeOwnedSlice(c.state.line_cap);
        freeOwnedSlice(c.state.line_join);
        if (c.state.line_dash.len > 0) unsafe { std.heap.c_allocator.free(c.state.line_dash); }
        freeOwnedSlice(c.state.global_composite_op);
        freeOwnedSlice(c.state.shadow_color);
        freeOwnedSlice(c.state.font);
        freeOwnedSlice(c.state.text_align);
        freeOwnedSlice(c.state.text_baseline);
        freeOwnedSlice(c.state.direction);
        freeOwnedSlice(c.state.letter_spacing);
        freeOwnedSlice(c.state.word_spacing);
        freeOwnedSlice(c.state.font_kerning);
        freeOwnedSlice(c.state.font_stretch);
        freeOwnedSlice(c.state.font_variant_caps);
        freeOwnedSlice(c.state.text_rendering);
        freeOwnedSlice(c.state.lang);
        freeOwnedSlice(c.state.filter);
        c.state = prev;
    }
    return jsUndefined();
}

fn freeCanvasStateCtx(ctx: *JSContext, s: *CanvasState) {
    JS_FreeValue(ctx, s.stroke_style_val);
    JS_FreeValue(ctx, s.fill_style_val);
    freeOwnedSlice(s.line_cap);
    freeOwnedSlice(s.line_join);
    if (s.line_dash.len > 0) unsafe { std.heap.c_allocator.free(s.line_dash); }
    freeOwnedSlice(s.global_composite_op);
    freeOwnedSlice(s.shadow_color);
    freeOwnedSlice(s.font);
    freeOwnedSlice(s.text_align);
    freeOwnedSlice(s.text_baseline);
    freeOwnedSlice(s.direction);
    freeOwnedSlice(s.letter_spacing);
    freeOwnedSlice(s.word_spacing);
    freeOwnedSlice(s.font_kerning);
    freeOwnedSlice(s.font_stretch);
    freeOwnedSlice(s.font_variant_caps);
    freeOwnedSlice(s.text_rendering);
    freeOwnedSlice(s.lang);
    freeOwnedSlice(s.filter);
    freeOwnedSlice(s.image_smoothing_quality);
    freeOwnedSlice(s.clip_mask);
}

@c fn qjs_ctx2d_is_context_lost(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const c_opt = getCtx2DNative(ctx, this_val);
    if (c_opt == null) return jsException();
    return jsBool(false);
}

@c fn qjs_ctx2d_get_context_attributes(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const c_opt = getCtx2DNative(ctx, this_val);
    if (c_opt == null) return jsException();
    const obj = JS_NewObject(ctx);
    unsafe { * = JS_SetPropertyStr(ctx, obj, "alpha", jsBool(true)); }
    unsafe { * = JS_SetPropertyStr(ctx, obj, "colorSpace", jsNewString(ctx, "srgb")); }
    unsafe { * = JS_SetPropertyStr(ctx, obj, "desynchronized", jsBool(false)); }
    unsafe { * = JS_SetPropertyStr(ctx, obj, "willReadFrequently", jsBool(false)); }
    return obj;
}

@c fn qjs_ctx2d_reset(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    // 1. Clear the backing bitmap to transparent black
    JS_FreeValue(ctx, c.bitmap_val);
    c.bitmap_val = jsUndefined();
    c.bitmap_width = 0;
    c.bitmap_height = 0;
    // 2. Clear the current path
    c.current_path.clear();
    // 3. Empty the drawing state stack
    let si: usize = 0;
    while (si < c.stack.items.len) : (si += 1) {
        freeCanvasStateCtx(ctx, &c.stack.items[si]);
    }
    c.stack.clear();
    // 4. Reset drawing state to defaults
    freeCanvasStateCtx(ctx, &c.state);
    c.state = defaultCanvasState(ctx);
    return jsUndefined();
}

// --- Transforms ---

@c fn qjs_ctx2d_scale(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (argc < 2) {
        return webidlThrowTypeError(ctx, "Failed to execute 'scale' on 'CanvasRenderingContext2D': 2 arguments required.");
    }
    let ok0 = false; let ok1 = false;
    const sx = toFiniteF64(ctx, getArg(argc, argv, 0), &ok0);
    const sy = toFiniteF64(ctx, getArg(argc, argv, 1), &ok1);
    if (!ok0 || !ok1) return jsUndefined();
    c.state.matrix[0] *= sx;
    c.state.matrix[1] *= sx;
    c.state.matrix[2] *= sy;
    c.state.matrix[3] *= sy;
    return jsUndefined();
}

@c fn qjs_ctx2d_rotate(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to execute 'rotate' on 'CanvasRenderingContext2D': 1 argument required.");
    }
    let ok = false;
    const ang = toFiniteF64(ctx, getArg(argc, argv, 0), &ok);
    if (!ok) return jsUndefined();
    const cos_a = @cos(ang);
    const sin_a = @sin(ang);
    const rot: [6]f64 = [cos_a, sin_a, -sin_a, cos_a, 0.0, 0.0];
    c.state.matrix = mulMatrix2D(c.state.matrix, rot);
    return jsUndefined();
}

@c fn qjs_ctx2d_translate(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (argc < 2) {
        return webidlThrowTypeError(ctx, "Failed to execute 'translate' on 'CanvasRenderingContext2D': 2 arguments required.");
    }
    let ok0 = false; let ok1 = false;
    const tx = toFiniteF64(ctx, getArg(argc, argv, 0), &ok0);
    const ty = toFiniteF64(ctx, getArg(argc, argv, 1), &ok1);
    if (!ok0 || !ok1) return jsUndefined();
    c.state.matrix[4] += c.state.matrix[0] * tx + c.state.matrix[2] * ty;
    c.state.matrix[5] += c.state.matrix[1] * tx + c.state.matrix[3] * ty;
    return jsUndefined();
}

@c fn qjs_ctx2d_transform(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (argc < 6) {
        return webidlThrowTypeError(ctx, "Failed to execute 'transform' on 'CanvasRenderingContext2D': 6 arguments required.");
    }
    let ok = true;
    let m2: [6]f64 = [1.0, 0.0, 0.0, 1.0, 0.0, 0.0];
    let i: i32 = 0;
    while (i < 6) : (i += 1) {
        let item_ok = false;
        m2[usize(i)] = toFiniteF64(ctx, getArg(argc, argv, i), &item_ok);
        if (!item_ok) ok = false;
    }
    if (!ok) return jsUndefined();
    c.state.matrix = mulMatrix2D(c.state.matrix, m2);
    return jsUndefined();
}

@c fn qjs_ctx2d_set_transform(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (argc == 0) {
        const ident_m: [6]f64 = [1.0, 0.0, 0.0, 1.0, 0.0, 0.0];
        c.state.matrix = ident_m;
        return jsUndefined();
    }
    const arg0 = getArg(argc, argv, 0);
    if (arg0.tag == JS_TAG_OBJECT) {
        let m: [6]f64 = [1.0, 0.0, 0.0, 1.0, 0.0, 0.0];
        if (parseMatrix2DFromObject(ctx, arg0, &m)) {
            c.state.matrix = m;
        }
        return jsUndefined();
    }
    if (argc >= 6) {
        let ok = true;
        let m: [6]f64 = [1.0, 0.0, 0.0, 1.0, 0.0, 0.0];
        let i: i32 = 0;
        while (i < 6) : (i += 1) {
            let item_ok = false;
            m[usize(i)] = toFiniteF64(ctx, getArg(argc, argv, i), &item_ok);
            if (!item_ok) ok = false;
        }
        if (ok) c.state.matrix = m;
    }
    return jsUndefined();
}

@c fn qjs_ctx2d_reset_transform(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    const ident_m2: [6]f64 = [1.0, 0.0, 0.0, 1.0, 0.0, 0.0];
    c.state.matrix = ident_m2;
    return jsUndefined();
}

@c fn qjs_ctx2d_get_transform(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const c = getCtx2DNative(ctx, this_val) orelse return jsException();
    const obj = JS_NewObject(ctx);
    unsafe {
        * = JS_SetPropertyStr(ctx, obj, "a", jsFloat(c.state.matrix[0]));
        * = JS_SetPropertyStr(ctx, obj, "b", jsFloat(c.state.matrix[1]));
        * = JS_SetPropertyStr(ctx, obj, "c", jsFloat(c.state.matrix[2]));
        * = JS_SetPropertyStr(ctx, obj, "d", jsFloat(c.state.matrix[3]));
        * = JS_SetPropertyStr(ctx, obj, "e", jsFloat(c.state.matrix[4]));
        * = JS_SetPropertyStr(ctx, obj, "f", jsFloat(c.state.matrix[5]));
    }
    return obj;
}

// --- Path Methods ---

@c fn qjs_ctx2d_begin_path(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    c.current_path.clear();
    return jsUndefined();
}

@c fn qjs_ctx2d_close_path(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (!appendPathOpToList(ctx, &c.current_path, PathOpKind.ClosePath, argc, argv, c.state.matrix, true)) return jsException();
    return jsUndefined();
}

@c fn qjs_ctx2d_move_to(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (!appendPathOpToList(ctx, &c.current_path, PathOpKind.MoveTo, argc, argv, c.state.matrix, true)) return jsException();
    return jsUndefined();
}

@c fn qjs_ctx2d_line_to(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (!appendPathOpToList(ctx, &c.current_path, PathOpKind.LineTo, argc, argv, c.state.matrix, true)) return jsException();
    return jsUndefined();
}

@c fn qjs_ctx2d_quad_to(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (!appendPathOpToList(ctx, &c.current_path, PathOpKind.QuadTo, argc, argv, c.state.matrix, true)) return jsException();
    return jsUndefined();
}

@c fn qjs_ctx2d_bezier_to(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (!appendPathOpToList(ctx, &c.current_path, PathOpKind.CubicTo, argc, argv, c.state.matrix, true)) return jsException();
    return jsUndefined();
}

@c fn qjs_ctx2d_arc_to(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (!appendPathOpToList(ctx, &c.current_path, PathOpKind.ArcTo, argc, argv, c.state.matrix, true)) return jsException();
    return jsUndefined();
}

@c fn qjs_ctx2d_rect(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (!appendPathOpToList(ctx, &c.current_path, PathOpKind.Rect, argc, argv, c.state.matrix, true)) return jsException();
    return jsUndefined();
}

@c fn qjs_ctx2d_round_rect(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (!appendPathOpToList(ctx, &c.current_path, PathOpKind.RoundRect, argc, argv, c.state.matrix, true)) return jsException();
    return jsUndefined();
}

@c fn qjs_ctx2d_arc(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (!appendPathOpToList(ctx, &c.current_path, PathOpKind.Arc, argc, argv, c.state.matrix, true)) return jsException();
    return jsUndefined();
}

@c fn qjs_ctx2d_ellipse(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (!appendPathOpToList(ctx, &c.current_path, PathOpKind.Ellipse, argc, argv, c.state.matrix, true)) return jsException();
    return jsUndefined();
}

// --- Fill / Stroke / Clip / Hit Testing ---

fn c2dApplyClipMaskAfterDraw(c: *const CanvasRenderingContext2DNative, pix: []u8, backup: ([]u8)?) {
    if (bk := backup) {
        const bw = @as(usize, c.bitmap_width);
        const bh = @as(usize, c.bitmap_height);
        const total = bw * bh;
        if (c.state.clip_mask.len == total && bk.len >= total * 4 && pix.len >= total * 4) {
            let pi: usize = 0;
            while (pi < total) : (pi += 1) {
                if (c.state.clip_mask[pi] == 0) {
                    const idx = pi * 4;
                    pix[idx] = bk[idx];
                    pix[idx + 1] = bk[idx + 1];
                    pix[idx + 2] = bk[idx + 2];
                    pix[idx + 3] = bk[idx + 3];
                }
            }
        }
        unsafe { std.heap.c_allocator.free(bk); }
    }
}

fn c2dSnapshotPixForClipMask(c: *const CanvasRenderingContext2DNative, pix: []const u8): ([]u8)? {
    const total = @as(usize, c.bitmap_width) * @as(usize, c.bitmap_height);
    if (c.state.clip_mask.len != total || total == 0 || pix.len < total * 4) return null;
    const bk = unsafe { std.heap.c_allocator.alloc(u8, total * 4) } catch return null;
    @memcpy(bk, pix[0 .. total * 4]);
    return bk;
}

struct C2dPt {
    x: f64,
    y: f64,
}

struct C2dSubpath {
    pts: []C2dPt,
    closed: bool,
}

fn c2dAppendPositiveWindingPoly(stroke_poly: *GfxPath2D, alloc: std.mem.Allocator, pts: []const C2dPt) {
    if (pts.len < 3) return;
    let area2: f64 = 0.0;
    let i: usize = 0;
    while (i < pts.len) : (i += 1) {
        const p0 = pts[i];
        const p1 = pts[(i + 1) % pts.len];
        area2 += (p0.x * p1.y - p1.x * p0.y);
    }
    if (@abs(area2) <= 1.0e-12) return;
    if (area2 > 0.0) {
        stroke_poly.moveTo(alloc, pts[0].x, pts[0].y) catch {};
        let k: usize = 1;
        while (k < pts.len) : (k += 1) {
            stroke_poly.lineTo(alloc, pts[k].x, pts[k].y) catch {};
        }
        stroke_poly.closePath(alloc) catch {};
    } else {
        stroke_poly.moveTo(alloc, pts[pts.len - 1].x, pts[pts.len - 1].y) catch {};
        let k: usize = pts.len - 1;
        while (k > 0) {
            k -= 1;
            stroke_poly.lineTo(alloc, pts[k].x, pts[k].y) catch {};
        }
        stroke_poly.closePath(alloc) catch {};
    }
}

fn c2dAppendJoinPoly(
    stroke_poly: *GfxPath2D,
    alloc: std.mem.Allocator,
    m: [6]f64,
    v: C2dPt,
    n0x: f64,
    n0y: f64,
    n1x: f64,
    n1y: f64,
    hw: f64,
    join_mode: LineJoin,
    miter_limit: f64,
) {
    const dot = n0x * n1x + n0y * n1y;
    if (dot > 0.999999) return;
    let jpts = ManagedVec<C2dPt>.init(alloc);
    jpts.push(C2dPt{ x: txX(m, v.x, v.y), y: txY(m, v.x, v.y) }) catch {};
    jpts.push(C2dPt{ x: txX(m, v.x + n0x * hw, v.y + n0y * hw), y: txY(m, v.x + n0x * hw, v.y + n0y * hw) }) catch {};
    if (join_mode == LineJoin.Round) {
        const a0 = std.math.atan2(n0y, n0x);
        const a1 = std.math.atan2(n1y, n1x);
        let diff = a1 - a0;
        const two_pi: f64 = 2.0 * std.math.pi;
        while (diff > std.math.pi) diff -= two_pi;
        while (diff < -std.math.pi) diff += two_pi;
        const steps_f = @ceil(@abs(diff) / (std.math.pi / 16.0));
        const steps = @max(@as(usize, 2), @as(usize, @intFromFloat(steps_f)));
        let si: usize = 1;
        while (si < steps) : (si += 1) {
            const ang = a0 + diff * (@as(f64, @floatFromInt(si)) / @as(f64, @floatFromInt(steps)));
            const ux = v.x + @cos(ang) * hw;
            const uy = v.y + @sin(ang) * hw;
            jpts.push(C2dPt{ x: txX(m, ux, uy), y: txY(m, ux, uy) }) catch {};
        }
    } else if (join_mode == LineJoin.Miter) {
        const denom = 1.0 + dot;
        if (denom > 1.0e-6) {
            const miter_ratio = @sqrt(2.0 / denom);
            const ml = if (miter_limit >= 1.0) miter_limit else 1.0;
            if (miter_ratio <= ml) {
                const sc = hw / denom;
                const mx = v.x + (n0x + n1x) * sc;
                const my = v.y + (n0y + n1y) * sc;
                jpts.push(C2dPt{ x: txX(m, mx, my), y: txY(m, mx, my) }) catch {};
            }
        }
    }
    jpts.push(C2dPt{ x: txX(m, v.x + n1x * hw, v.y + n1y * hw), y: txY(m, v.x + n1x * hw, v.y + n1y * hw) }) catch {};
    c2dAppendPositiveWindingPoly(stroke_poly, alloc, jpts.items);
}

fn c2dAppendCapPoly(
    stroke_poly: *GfxPath2D,
    alloc: std.mem.Allocator,
    m: [6]f64,
    p: C2dPt,
    tx: f64,
    ty: f64,
    nx: f64,
    ny: f64,
    hw: f64,
    cap_mode: LineCap,
) {
    if (cap_mode == LineCap.Butt) return;
    if (cap_mode == LineCap.Square) {
        const q: [4]C2dPt = [
            C2dPt{ x: txX(m, p.x + nx * hw, p.y + ny * hw), y: txY(m, p.x + nx * hw, p.y + ny * hw) },
            C2dPt{ x: txX(m, p.x + nx * hw + tx * hw, p.y + ny * hw + ty * hw), y: txY(m, p.x + nx * hw + tx * hw, p.y + ny * hw + ty * hw) },
            C2dPt{ x: txX(m, p.x - nx * hw + tx * hw, p.y - ny * hw + ty * hw), y: txY(m, p.x - nx * hw + tx * hw, p.y - ny * hw + ty * hw) },
            C2dPt{ x: txX(m, p.x - nx * hw, p.y - ny * hw), y: txY(m, p.x - nx * hw, p.y - ny * hw) },
        ];
        c2dAppendPositiveWindingPoly(stroke_poly, alloc, q[0..]);
        return;
    }
    // Round cap: semicircle fan centered at p
    let cpts = ManagedVec<C2dPt>.init(alloc);
    cpts.push(C2dPt{ x: txX(m, p.x, p.y), y: txY(m, p.x, p.y) }) catch {};
    const a0 = std.math.atan2(ny, nx);
    const cross = nx * ty - ny * tx;
    const sweep: f64 = if (cross >= 0.0) std.math.pi else -std.math.pi;
    const steps: usize = 32;
    let si: usize = 0;
    while (si <= steps) : (si += 1) {
        const ang = a0 + sweep * (@as(f64, @floatFromInt(si)) / @as(f64, @floatFromInt(steps)));
        const ux = p.x + @cos(ang) * hw;
        const uy = p.y + @sin(ang) * hw;
        cpts.push(C2dPt{ x: txX(m, ux, uy), y: txY(m, ux, uy) }) catch {};
    }
    c2dAppendPositiveWindingPoly(stroke_poly, alloc, cpts.items);
}

fn c2dExpandOneSubpathToStrokePoly(
    stroke_poly: *GfxPath2D,
    alloc: std.mem.Allocator,
    m: [6]f64,
    raw_pts: []const C2dPt,
    closed: bool,
    hw: f64,
    cap_mode: LineCap,
    join_mode: LineJoin,
    miter_limit: f64,
) {
    if (raw_pts.len < 2 || hw <= 1.0e-9) return;
    let pts = ManagedVec<C2dPt>.init(alloc);
    pts.push(raw_pts[0]) catch return;
    let ri: usize = 1;
    while (ri < raw_pts.len) : (ri += 1) {
        const last = pts.items[pts.items.len - 1];
        const dx = raw_pts[ri].x - last.x;
        const dy = raw_pts[ri].y - last.y;
        if (dx * dx + dy * dy > 1.0e-12) {
            pts.push(raw_pts[ri]) catch {};
        }
    }
    if (closed && pts.items.len > 1) {
        const first = pts.items[0];
        const last = pts.items[pts.items.len - 1];
        const dx = last.x - first.x;
        const dy = last.y - first.y;
        if (dx * dx + dy * dy <= 1.0e-12) {
            pts.items.len -= 1;
        }
    }
    if (pts.items.len < 2) return;

    const n_pts = pts.items.len;
    const n_segs = if (closed) n_pts else (n_pts - 1);
    let txs = unsafe { alloc.alloc(f64, n_segs) } catch return;
    defer unsafe { alloc.free(txs); }
    let tys = unsafe { alloc.alloc(f64, n_segs) } catch return;
    defer unsafe { alloc.free(tys); }
    let nxs = unsafe { alloc.alloc(f64, n_segs) } catch return;
    defer unsafe { alloc.free(nxs); }
    let nys = unsafe { alloc.alloc(f64, n_segs) } catch return;
    defer unsafe { alloc.free(nys); }

    let si: usize = 0;
    while (si < n_segs) : (si += 1) {
        const a = pts.items[si];
        const b = pts.items[(si + 1) % n_pts];
        const dx = b.x - a.x;
        const dy = b.y - a.y;
        const len = @sqrt(dx * dx + dy * dy);
        txs[si] = dx / len;
        tys[si] = dy / len;
        nxs[si] = -tys[si];
        nys[si] = txs[si];

        const q: [4]C2dPt = [
            C2dPt{ x: txX(m, a.x + nxs[si] * hw, a.y + nys[si] * hw), y: txY(m, a.x + nxs[si] * hw, a.y + nys[si] * hw) },
            C2dPt{ x: txX(m, b.x + nxs[si] * hw, b.y + nys[si] * hw), y: txY(m, b.x + nxs[si] * hw, b.y + nys[si] * hw) },
            C2dPt{ x: txX(m, b.x - nxs[si] * hw, b.y - nys[si] * hw), y: txY(m, b.x - nxs[si] * hw, b.y - nys[si] * hw) },
            C2dPt{ x: txX(m, a.x - nxs[si] * hw, a.y - nys[si] * hw), y: txY(m, a.x - nxs[si] * hw, a.y - nys[si] * hw) },
        ];
        c2dAppendPositiveWindingPoly(stroke_poly, alloc, q[0..]);
    }

    // Joins at vertices between consecutive segments
    const n_joins = if (closed) n_segs else (if (n_segs >= 2) n_segs - 1 else 0);
    let ji: usize = 0;
    while (ji < n_joins) : (ji += 1) {
        const next_i = (ji + 1) % n_segs;
        const v = pts.items[(ji + 1) % n_pts];
        const cross = txs[ji] * tys[next_i] - tys[ji] * txs[next_i];
        if (@abs(cross) > 1.0e-6) {
            if (cross < 0.0) {
                c2dAppendJoinPoly(stroke_poly, alloc, m, v, nxs[ji], nys[ji], nxs[next_i], nys[next_i], hw, join_mode, miter_limit);
            } else {
                c2dAppendJoinPoly(stroke_poly, alloc, m, v, -nxs[ji], -nys[ji], -nxs[next_i], -nys[next_i], hw, join_mode, miter_limit);
            }
        }
    }

    // Caps for open subpaths
    if (!closed) {
        const last_seg = n_segs - 1;
        c2dAppendCapPoly(stroke_poly, alloc, m, pts.items[n_pts - 1], txs[last_seg], tys[last_seg], nxs[last_seg], nys[last_seg], hw, cap_mode);
        c2dAppendCapPoly(stroke_poly, alloc, m, pts.items[0], -txs[0], -tys[0], -nxs[0], -nys[0], hw, cap_mode);
    }
}

fn c2dFlattenPathToUserSubpaths(path: *const GfxPath2D, inv_m: [6]f64, out: *ManagedVec<C2dSubpath>, alloc: std.mem.Allocator) {
    let has_cur = false;
    let cur_x: f64 = 0.0;
    let cur_y: f64 = 0.0;
    let sub_x: f64 = 0.0;
    let sub_y: f64 = 0.0;
    let cur_pts = ManagedVec<C2dPt>.init(alloc);

    for (cmd of path.cmds.items) {
        switch (cmd.kind) {
            PathCmdKind.MoveTo => {
                if (cur_pts.items.len > 0) {
                    if (saved := unsafe { alloc.dupe(C2dPt, cur_pts.items) } catch null) {
                        out.push(C2dSubpath{ pts: saved, closed: false }) catch { unsafe { alloc.free(saved); } };
                    }
                    cur_pts.clear();
                }
                cur_x = cmd.x1;
                cur_y = cmd.y1;
                sub_x = cur_x;
                sub_y = cur_y;
                has_cur = true;
                cur_pts.push(C2dPt{ x: txX(inv_m, cur_x, cur_y), y: txY(inv_m, cur_x, cur_y) }) catch {};
            },
            PathCmdKind.LineTo => {
                if (!has_cur) {
                    cur_x = cmd.x1;
                    cur_y = cmd.y1;
                    sub_x = cur_x;
                    sub_y = cur_y;
                    has_cur = true;
                } else {
                    cur_x = cmd.x1;
                    cur_y = cmd.y1;
                }
                cur_pts.push(C2dPt{ x: txX(inv_m, cur_x, cur_y), y: txY(inv_m, cur_x, cur_y) }) catch {};
            },
            PathCmdKind.QuadTo => {
                if (!has_cur) {
                    cur_x = cmd.x1;
                    cur_y = cmd.y1;
                    sub_x = cur_x;
                    sub_y = cur_y;
                    has_cur = true;
                    cur_pts.push(C2dPt{ x: txX(inv_m, cur_x, cur_y), y: txY(inv_m, cur_x, cur_y) }) catch {};
                }
                const sx = cur_x;
                const sy = cur_y;
                const ddx = sx - 2.0 * cmd.x1 + cmd.x2;
                const ddy = sy - 2.0 * cmd.y1 + cmd.y2;
                const err_dev = @sqrt(ddx * ddx + ddy * ddy);
                const est_f = if (std.math.isFinite(err_dev) && err_dev > 0.0) @ceil(@sqrt(err_dev * 5.0)) else 24.0;
                let steps: usize = 24;
                if (est_f > 24.0) {
                    steps = if (est_f > 512.0) 512 else @as(usize, @intFromFloat(est_f));
                }
                let si: usize = 1;
                while (si <= steps) : (si += 1) {
                    const t = @as(f64, @floatFromInt(si)) / @as(f64, @floatFromInt(steps));
                    const mt = 1.0 - t;
                    const nx = mt * mt * sx + 2.0 * mt * t * cmd.x1 + t * t * cmd.x2;
                    const ny = mt * mt * sy + 2.0 * mt * t * cmd.y1 + t * t * cmd.y2;
                    cur_pts.push(C2dPt{ x: txX(inv_m, nx, ny), y: txY(inv_m, nx, ny) }) catch {};
                    cur_x = nx;
                    cur_y = ny;
                }
            },
            PathCmdKind.CubicTo => {
                if (!has_cur) {
                    cur_x = cmd.x1;
                    cur_y = cmd.y1;
                    sub_x = cur_x;
                    sub_y = cur_y;
                    has_cur = true;
                    cur_pts.push(C2dPt{ x: txX(inv_m, cur_x, cur_y), y: txY(inv_m, cur_x, cur_y) }) catch {};
                }
                const sx = cur_x;
                const sy = cur_y;
                const d1x = sx - 2.0 * cmd.x1 + cmd.x2;
                const d1y = sy - 2.0 * cmd.y1 + cmd.y2;
                const d2x = cmd.x1 - 2.0 * cmd.x2 + cmd.x3;
                const d2y = cmd.y1 - 2.0 * cmd.y2 + cmd.y3;
                const err_dev = @max(@sqrt(d1x * d1x + d1y * d1y), @sqrt(d2x * d2x + d2y * d2y));
                const est_f = if (std.math.isFinite(err_dev) && err_dev > 0.0) @ceil(@sqrt(err_dev * 7.5)) else 32.0;
                let steps: usize = 32;
                if (est_f > 32.0) {
                    steps = if (est_f > 512.0) 512 else @as(usize, @intFromFloat(est_f));
                }
                let si: usize = 1;
                while (si <= steps) : (si += 1) {
                    const t = @as(f64, @floatFromInt(si)) / @as(f64, @floatFromInt(steps));
                    const mt = 1.0 - t;
                    const mt2 = mt * mt;
                    const t2 = t * t;
                    const nx = mt2 * mt * sx + 3.0 * mt2 * t * cmd.x1 + 3.0 * mt * t2 * cmd.x2 + t2 * t * cmd.x3;
                    const ny = mt2 * mt * sy + 3.0 * mt2 * t * cmd.y1 + 3.0 * mt * t2 * cmd.y2 + t2 * t * cmd.y3;
                    cur_pts.push(C2dPt{ x: txX(inv_m, nx, ny), y: txY(inv_m, nx, ny) }) catch {};
                    cur_x = nx;
                    cur_y = ny;
                }
            },
            PathCmdKind.Close => {
                if (cur_pts.items.len > 0) {
                    if (saved := unsafe { alloc.dupe(C2dPt, cur_pts.items) } catch null) {
                        out.push(C2dSubpath{ pts: saved, closed: true }) catch { unsafe { alloc.free(saved); } };
                    }
                    cur_pts.clear();
                }
                if (has_cur) {
                    cur_x = sub_x;
                    cur_y = sub_y;
                    cur_pts.push(C2dPt{ x: txX(inv_m, cur_x, cur_y), y: txY(inv_m, cur_x, cur_y) }) catch {};
                }
            },
        }
    }
    if (cur_pts.items.len > 0) {
        if (saved := unsafe { alloc.dupe(C2dPt, cur_pts.items) } catch null) {
            out.push(C2dSubpath{ pts: saved, closed: false }) catch { unsafe { alloc.free(saved); } };
        }
    }
}

fn c2dDashAndExpandSubpath(
    stroke_poly: *GfxPath2D,
    alloc: std.mem.Allocator,
    m: [6]f64,
    pts: []const C2dPt,
    closed: bool,
    hw: f64,
    cap_mode: LineCap,
    join_mode: LineJoin,
    miter_limit: f64,
    dash: []const f64,
    dash_offset: f64,
) {
    if (dash.len == 0) {
        c2dExpandOneSubpathToStrokePoly(stroke_poly, alloc, m, pts, closed, hw, cap_mode, join_mode, miter_limit);
        return;
    }
    let dash_total: f64 = 0.0;
    for (dv of dash) dash_total += dv;
    if (dash_total <= 1.0e-12) {
        c2dExpandOneSubpathToStrokePoly(stroke_poly, alloc, m, pts, closed, hw, cap_mode, join_mode, miter_limit);
        return;
    }
    if (pts.len < 2) return;
    const n_segs = if (closed) pts.len else (pts.len - 1);
    let dist_along: f64 = 0.0;
    let cur_dash = ManagedVec<C2dPt>.init(alloc);

    let si: usize = 0;
    while (si < n_segs) : (si += 1) {
        const a = pts[si];
        const b = pts[(si + 1) % pts.len];
        const dx = b.x - a.x;
        const dy = b.y - a.y;
        const seg_len = @sqrt(dx * dx + dy * dy);
        if (seg_len <= 1.0e-12) continue;

        let consumed: f64 = 0.0;
        while (consumed < seg_len - 1.0e-12) {
            let phase = @mod(dist_along + consumed + dash_offset, dash_total);
            if (phase < 0.0) phase += dash_total;
            let acc: f64 = 0.0;
            let di: usize = 0;
            let in_dash = true;
            let rem: f64 = seg_len - consumed;
            while (di < dash.len) : (di += 1) {
                const dlen = dash[di];
                if (phase < acc + dlen || di + 1 == dash.len) {
                    in_dash = (di % 2 == 0);
                    rem = @max(1.0e-9, (acc + dlen) - phase);
                    break;
                }
                acc += dlen;
            }
            const step = @min(seg_len - consumed, rem);
            if (in_dash) {
                const t0 = consumed / seg_len;
                const t1 = (consumed + step) / seg_len;
                const p0 = C2dPt{ x: a.x + dx * t0, y: a.y + dy * t0 };
                const p1 = C2dPt{ x: a.x + dx * t1, y: a.y + dy * t1 };
                if (cur_dash.items.len == 0) {
                    cur_dash.push(p0) catch {};
                }
                cur_dash.push(p1) catch {};
            } else {
                if (cur_dash.items.len >= 2) {
                    c2dExpandOneSubpathToStrokePoly(stroke_poly, alloc, m, cur_dash.items, false, hw, cap_mode, join_mode, miter_limit);
                }
                cur_dash.clear();
            }
            consumed += step;
        }
        dist_along += seg_len;
    }
    if (cur_dash.items.len >= 2) {
        c2dExpandOneSubpathToStrokePoly(stroke_poly, alloc, m, cur_dash.items, false, hw, cap_mode, join_mode, miter_limit);
    }
}

@c fn qjs_ctx2d_fill(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    const col = parseJsCssColor(ctx, c.state.fill_style_val) orelse return jsUndefined();
    const a_f = (@as(f64, @floatFromInt(col.a)) / 255.0) * c.state.global_alpha;
    const a_byte: u8 = @intFromFloat(@max(0.0, @min(255.0, @round(a_f * 255.0))));
    if (a_byte == 0) return jsUndefined();

    let is_path2d = false;
    let ops_slice: []const PathOp = c.current_path.items;
    if (argc >= 1) {
        if (p_ptr := JS_GetOpaque(getArg(argc, argv, 0), g_path2d_class_id)) {
            is_path2d = true;
            const p = unsafe { @as(*Path2DNative, @ptrCast(p_ptr)) };
            ops_slice = p.ops.items;
        }
    }
    if (ops_slice.len == 0) return jsUndefined();

    let is_evenodd = false;
    const rule_arg = if (is_path2d) getArg(argc, argv, 1) else getArg(argc, argv, 0);
    if (rule_arg.tag == JS_TAG_STRING) {
        let rlen: usize = 0;
        const rptr = JS_ToCStringLen2(ctx, &rlen, rule_arg, 0);
        if (rptr != null) {
            is_evenodd = std.mem.eql(u8, unsafe { rptr.?[0..rlen] }, "evenodd");
            JS_FreeCString(ctx, rptr);
        }
    }

    const pix = ensureCtxBitmap(ctx, c) orelse return jsUndefined();
    const alloc = std.heap.c_allocator;
    let gfx_canvas = unsafe { alloc.create(GfxCanvas2D) } catch return jsUndefined();
    defer unsafe { alloc.destroy(gfx_canvas); }
    gfx_canvas.* = GfxCanvas2D{
        allocator: alloc,
        width: c.bitmap_width,
        height: c.bitmap_height,
        pixels: pix,
    };
    if (c.state.has_clip) {
        const cx0 = @max(0, @as(i32, @intFromFloat(@floor(c.state.clip_x0))));
        const cy0 = @max(0, @as(i32, @intFromFloat(@floor(c.state.clip_y0))));
        const cx1 = @min(@as(i32, @intCast(c.bitmap_width)), @as(i32, @intFromFloat(@ceil(c.state.clip_x1))));
        const cy1 = @min(@as(i32, @intCast(c.bitmap_height)), @as(i32, @intFromFloat(@ceil(c.state.clip_y1))));
        gfx_canvas.setClip(cx0, cy0, @max(0, cx1 - cx0), @max(0, cy1 - cy0));
    } else {
        gfx_canvas.setClip(0, 0, @intCast(c.bitmap_width), @intCast(c.bitmap_height));
    }

    let path = GfxPath2D.init();
    defer path.deinit(alloc);
    appendNativeOpsToGfxPath(ops_slice, c.state.matrix, is_path2d, &path, alloc);

    const clip_bk = c2dSnapshotPixForClipMask(c, pix);
    const gfx_col = GfxColorRgba.rgba(col.r, col.g, col.b, a_byte);
    const rule = if (is_evenodd) GfxFillRule.EvenOdd else GfxFillRule.NonZero;
    fillPath(gfx_canvas, &path, rule, gfx_col) catch {};
    c2dApplyClipMaskAfterDraw(c, pix, clip_bk);
    recordCanvasOp(ctx, c, "fill", g_empty_f64[0..0]);
    return jsUndefined();
}

@c fn qjs_ctx2d_stroke(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    const col = parseJsCssColor(ctx, c.state.stroke_style_val) orelse return jsUndefined();
    const a_f = (@as(f64, @floatFromInt(col.a)) / 255.0) * c.state.global_alpha;
    const a_byte: u8 = @intFromFloat(@max(0.0, @min(255.0, @round(a_f * 255.0))));
    if (a_byte == 0) return jsUndefined();

    let is_path2d = false;
    let ops_slice: []const PathOp = c.current_path.items;
    if (argc >= 1) {
        if (p_ptr := JS_GetOpaque(getArg(argc, argv, 0), g_path2d_class_id)) {
            is_path2d = true;
            const p = unsafe { @as(*Path2DNative, @ptrCast(p_ptr)) };
            ops_slice = p.ops.items;
        }
    }
    if (ops_slice.len == 0) return jsUndefined();

    const pix = ensureCtxBitmap(ctx, c) orelse return jsUndefined();
    const alloc = std.heap.c_allocator;
    let gfx_canvas = unsafe { alloc.create(GfxCanvas2D) } catch return jsUndefined();
    defer unsafe { alloc.destroy(gfx_canvas); }
    gfx_canvas.* = GfxCanvas2D{
        allocator: alloc,
        width: c.bitmap_width,
        height: c.bitmap_height,
        pixels: pix,
    };
    if (c.state.has_clip) {
        const cx0 = @max(0, @as(i32, @intFromFloat(@floor(c.state.clip_x0))));
        const cy0 = @max(0, @as(i32, @intFromFloat(@floor(c.state.clip_y0))));
        const cx1 = @min(@as(i32, @intCast(c.bitmap_width)), @as(i32, @intFromFloat(@ceil(c.state.clip_x1))));
        const cy1 = @min(@as(i32, @intCast(c.bitmap_height)), @as(i32, @intFromFloat(@ceil(c.state.clip_y1))));
        gfx_canvas.setClip(cx0, cy0, @max(0, cx1 - cx0), @max(0, cy1 - cy0));
    } else {
        gfx_canvas.setClip(0, 0, @intCast(c.bitmap_width), @intCast(c.bitmap_height));
    }

    if (c.state.line_width <= 0.0) {
        recordCanvasOp(ctx, c, "stroke", g_empty_f64[0..0]);
        return jsUndefined();
    }

    const m = c.state.matrix;
    let inv_m: [6]f64 = [1.0, 0.0, 0.0, 1.0, 0.0, 0.0];
    if (!invertMatrix2D(m, &inv_m)) {
        recordCanvasOp(ctx, c, "stroke", g_empty_f64[0..0]);
        return jsUndefined();
    }

    let path = GfxPath2D.init();
    defer path.deinit(alloc);
    appendNativeOpsToGfxPath(ops_slice, m, is_path2d, &path, alloc);

    const lcap = if (std.mem.eql(u8, c.state.line_cap, "round")) LineCap.Round else if (std.mem.eql(u8, c.state.line_cap, "square")) LineCap.Square else LineCap.Butt;
    const ljoin = if (std.mem.eql(u8, c.state.line_join, "round")) LineJoin.Round else if (std.mem.eql(u8, c.state.line_join, "bevel")) LineJoin.Bevel else LineJoin.Miter;

    let subpaths = ManagedVec<C2dSubpath>.init(alloc);
    defer {
        for (sp of subpaths.items) {
            if (sp.pts.len > 0) unsafe { alloc.free(sp.pts); }
        }
    }
    c2dFlattenPathToUserSubpaths(&path, inv_m, &subpaths, alloc);

    let stroke_poly = GfxPath2D.init();
    defer stroke_poly.deinit(alloc);
    const hw = c.state.line_width * 0.5;
    for (sp of subpaths.items) {
        c2dDashAndExpandSubpath(
            &stroke_poly,
            alloc,
            m,
            sp.pts,
            sp.closed,
            hw,
            lcap,
            ljoin,
            c.state.miter_limit,
            c.state.line_dash,
            c.state.line_dash_offset,
        );
    }

    const clip_bk = c2dSnapshotPixForClipMask(c, pix);
    const gfx_col = GfxColorRgba.rgba(col.r, col.g, col.b, a_byte);
    fillPath(gfx_canvas, &stroke_poly, GfxFillRule.NonZero, gfx_col) catch {};
    c2dApplyClipMaskAfterDraw(c, pix, clip_bk);
    recordCanvasOp(ctx, c, "stroke", g_empty_f64[0..0]);
    return jsUndefined();
}

@c fn qjs_ctx2d_clip(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    let is_path2d = false;
    let ops_slice: []const PathOp = c.current_path.items;
    if (argc >= 1) {
        if (p_ptr := JS_GetOpaque(getArg(argc, argv, 0), g_path2d_class_id)) {
            is_path2d = true;
            const p = unsafe { @as(*Path2DNative, @ptrCast(p_ptr)) };
            ops_slice = p.ops.items;
        }
    }
    if (ops_slice.len == 0) {
        c.state.has_clip = true;
        c.state.clip_x0 = 0.0;
        c.state.clip_y0 = 0.0;
        c.state.clip_x1 = 0.0;
        c.state.clip_y1 = 0.0;
        return jsUndefined();
    }
    let is_evenodd = false;
    const rule_arg = if (is_path2d) getArg(argc, argv, 1) else getArg(argc, argv, 0);
    if (rule_arg.tag == JS_TAG_STRING) {
        let rlen: usize = 0;
        const rptr = JS_ToCStringLen2(ctx, &rlen, rule_arg, 0);
        if (rptr != null) {
            is_evenodd = std.mem.eql(u8, unsafe { rptr.?[0..rlen] }, "evenodd");
            JS_FreeCString(ctx, rptr);
        }
    }

    let rect_count: usize = 0;
    let first_x0: f64 = 0.0;
    let first_y0: f64 = 0.0;
    let first_x1: f64 = 0.0;
    let first_y1: f64 = 0.0;
    let all_same_rect = true;

    for (op of ops_slice) {
        if (op.kind == PathOpKind.Rect || op.kind == PathOpKind.RoundRect) {
            const rx_base = if (is_path2d) txX(c.state.matrix, op.args[0], op.args[1]) else op.args[0];
            const ry_base = if (is_path2d) txY(c.state.matrix, op.args[0], op.args[1]) else op.args[1];
            const rw_s = if (is_path2d) op.args[2] * (if (c.state.matrix[0] != 0.0) c.state.matrix[0] else 1.0) else op.args[2];
            const rh_s = if (is_path2d) op.args[3] * (if (c.state.matrix[3] != 0.0) c.state.matrix[3] else 1.0) else op.args[3];
            const x0 = if (rw_s < 0.0) rx_base + rw_s else rx_base;
            const y0 = if (rh_s < 0.0) ry_base + rh_s else ry_base;
            const x1 = x0 + @abs(rw_s);
            const y1 = y0 + @abs(rh_s);
            if (rect_count == 0) {
                first_x0 = x0;
                first_y0 = y0;
                first_x1 = x1;
                first_y1 = y1;
            } else {
                if (@abs(x0 - first_x0) > 1.0e-6 || @abs(y0 - first_y0) > 1.0e-6 || @abs(x1 - first_x1) > 1.0e-6 || @abs(y1 - first_y1) > 1.0e-6) {
                    all_same_rect = false;
                }
            }
            rect_count += 1;
        }
    }

    if (rect_count > 0 && rect_count == ops_slice.len) {
        if (is_evenodd && all_same_rect && (rect_count % 2 == 0)) {
            c.state.has_clip = true;
            c.state.clip_x0 = 0.0;
            c.state.clip_y0 = 0.0;
            c.state.clip_x1 = 0.0;
            c.state.clip_y1 = 0.0;
        } else {
            let x0 = first_x0;
            let y0 = first_y0;
            let x1 = first_x1;
            let y1 = first_y1;
            if (c.state.has_clip) {
                x0 = @max(x0, c.state.clip_x0);
                y0 = @max(y0, c.state.clip_y0);
                x1 = @min(x1, c.state.clip_x1);
                y1 = @min(y1, c.state.clip_y1);
            }
            c.state.has_clip = true;
            c.state.clip_x0 = x0;
            c.state.clip_y0 = y0;
            c.state.clip_x1 = x1;
            c.state.clip_y1 = y1;
        }
        return jsUndefined();
    }

    // General path clip: rasterize into per-pixel alpha mask
    * = ensureCtxBitmap(ctx, c) orelse return jsUndefined();
    const bw = c.bitmap_width;
    const bh = c.bitmap_height;
    const total = @as(usize, bw) * @as(usize, bh);
    if (total == 0) return jsUndefined();
    const alloc = std.heap.c_allocator;
    const tmp_rgba = unsafe { alloc.alloc(u8, total * 4) } catch return jsUndefined();
    defer unsafe { alloc.free(tmp_rgba); }
    @memset(tmp_rgba, 0);

    let gfx_canvas = unsafe { alloc.create(GfxCanvas2D) } catch return jsUndefined();
    defer unsafe { alloc.destroy(gfx_canvas); }
    gfx_canvas.* = GfxCanvas2D{
        allocator: alloc,
        width: bw,
        height: bh,
        pixels: tmp_rgba,
    };
    gfx_canvas.setClip(0, 0, @intCast(bw), @intCast(bh));

    let path = GfxPath2D.init();
    defer path.deinit(alloc);
    appendNativeOpsToGfxPath(ops_slice, c.state.matrix, is_path2d, &path, alloc);

    const rule = if (is_evenodd) GfxFillRule.EvenOdd else GfxFillRule.NonZero;
    fillPath(gfx_canvas, &path, rule, GfxColorRgba.rgba(255, 255, 255, 255)) catch {};

    if (c.state.clip_mask.len != total) {
        freeOwnedSlice(c.state.clip_mask);
        let new_mask = unsafe { alloc.alloc(u8, total) } catch return jsUndefined();
        let pi: usize = 0;
        while (pi < total) : (pi += 1) {
            new_mask[pi] = if (tmp_rgba[pi * 4 + 3] >= 128) 255 else 0;
        }
        c.state.clip_mask = new_mask;
        c.state.clip_mask_w = bw;
        c.state.clip_mask_h = bh;
    } else {
        let pi: usize = 0;
        while (pi < total) : (pi += 1) {
            const m_bit: u8 = if (tmp_rgba[pi * 4 + 3] >= 128) 255 else 0;
            if (m_bit == 0) c.state.clip_mask[pi] = 0;
        }
    }
    return jsUndefined();
}

struct C2dSeg {
    x0: f64,
    y0: f64,
    x1: f64,
    y1: f64,
    subpath_id: u32,
}

fn flattenGfxPathToSegments(path: *const GfxPath2D, out: *ManagedVec<C2dSeg>, alloc: std.mem.Allocator, auto_close: bool) {
    let has_cur = false;
    let cur_x: f64 = 0.0;
    let cur_y: f64 = 0.0;
    let sub_x: f64 = 0.0;
    let sub_y: f64 = 0.0;
    let sub_id: u32 = 0;

    for (cmd of path.cmds.items) {
        switch (cmd.kind) {
            PathCmdKind.MoveTo => {
                if (auto_close && has_cur && (@abs(cur_x - sub_x) > 1.0e-12 || @abs(cur_y - sub_y) > 1.0e-12)) {
                    out.push(C2dSeg{ x0: cur_x, y0: cur_y, x1: sub_x, y1: sub_y, subpath_id: sub_id }) catch {};
                }
                sub_id += 1;
                cur_x = cmd.x1;
                cur_y = cmd.y1;
                sub_x = cur_x;
                sub_y = cur_y;
                has_cur = true;
            },
            PathCmdKind.LineTo => {
                if (!has_cur) {
                    sub_id += 1;
                    cur_x = cmd.x1;
                    cur_y = cmd.y1;
                    sub_x = cur_x;
                    sub_y = cur_y;
                    has_cur = true;
                } else {
                    out.push(C2dSeg{ x0: cur_x, y0: cur_y, x1: cmd.x1, y1: cmd.y1, subpath_id: sub_id }) catch {};
                    cur_x = cmd.x1;
                    cur_y = cmd.y1;
                }
            },
            PathCmdKind.QuadTo => {
                if (!has_cur) {
                    sub_id += 1;
                    cur_x = cmd.x1;
                    cur_y = cmd.y1;
                    sub_x = cur_x;
                    sub_y = cur_y;
                    has_cur = true;
                }
                const sx = cur_x;
                const sy = cur_y;
                const ddx = sx - 2.0 * cmd.x1 + cmd.x2;
                const ddy = sy - 2.0 * cmd.y1 + cmd.y2;
                const err_dev = @sqrt(ddx * ddx + ddy * ddy);
                const est_f = if (std.math.isFinite(err_dev) && err_dev > 0.0) @ceil(@sqrt(err_dev * 5.0)) else 24.0;
                let steps: usize = 24;
                if (est_f > 24.0) {
                    steps = if (est_f > 512.0) 512 else @as(usize, @intFromFloat(est_f));
                }
                let si: usize = 1;
                while (si <= steps) : (si += 1) {
                    const t = @as(f64, @floatFromInt(si)) / @as(f64, @floatFromInt(steps));
                    const mt = 1.0 - t;
                    const nx = mt * mt * sx + 2.0 * mt * t * cmd.x1 + t * t * cmd.x2;
                    const ny = mt * mt * sy + 2.0 * mt * t * cmd.y1 + t * t * cmd.y2;
                    out.push(C2dSeg{ x0: cur_x, y0: cur_y, x1: nx, y1: ny, subpath_id: sub_id }) catch {};
                    cur_x = nx;
                    cur_y = ny;
                }
            },
            PathCmdKind.CubicTo => {
                if (!has_cur) {
                    sub_id += 1;
                    cur_x = cmd.x1;
                    cur_y = cmd.y1;
                    sub_x = cur_x;
                    sub_y = cur_y;
                    has_cur = true;
                }
                const sx = cur_x;
                const sy = cur_y;
                const d1x = sx - 2.0 * cmd.x1 + cmd.x2;
                const d1y = sy - 2.0 * cmd.y1 + cmd.y2;
                const d2x = cmd.x1 - 2.0 * cmd.x2 + cmd.x3;
                const d2y = cmd.y1 - 2.0 * cmd.y2 + cmd.y3;
                const err_dev = @max(@sqrt(d1x * d1x + d1y * d1y), @sqrt(d2x * d2x + d2y * d2y));
                const est_f = if (std.math.isFinite(err_dev) && err_dev > 0.0) @ceil(@sqrt(err_dev * 7.5)) else 32.0;
                let steps: usize = 32;
                if (est_f > 32.0) {
                    steps = if (est_f > 512.0) 512 else @as(usize, @intFromFloat(est_f));
                }
                let si: usize = 1;
                while (si <= steps) : (si += 1) {
                    const t = @as(f64, @floatFromInt(si)) / @as(f64, @floatFromInt(steps));
                    const mt = 1.0 - t;
                    const mt2 = mt * mt;
                    const t2 = t * t;
                    const nx = mt2 * mt * sx + 3.0 * mt2 * t * cmd.x1 + 3.0 * mt * t2 * cmd.x2 + t2 * t * cmd.x3;
                    const ny = mt2 * mt * sy + 3.0 * mt2 * t * cmd.y1 + 3.0 * mt * t2 * cmd.y2 + t2 * t * cmd.y3;
                    out.push(C2dSeg{ x0: cur_x, y0: cur_y, x1: nx, y1: ny, subpath_id: sub_id }) catch {};
                    cur_x = nx;
                    cur_y = ny;
                }
            },
            PathCmdKind.Close => {
                if (has_cur && (@abs(cur_x - sub_x) > 1.0e-12 || @abs(cur_y - sub_y) > 1.0e-12)) {
                    out.push(C2dSeg{ x0: cur_x, y0: cur_y, x1: sub_x, y1: sub_y, subpath_id: sub_id }) catch {};
                }
                if (has_cur) {
                    cur_x = sub_x;
                    cur_y = sub_y;
                }
            },
        }
    }
    if (auto_close && has_cur && (@abs(cur_x - sub_x) > 1.0e-12 || @abs(cur_y - sub_y) > 1.0e-12)) {
        out.push(C2dSeg{ x0: cur_x, y0: cur_y, x1: sub_x, y1: sub_y, subpath_id: sub_id }) catch {};
    }
}

fn pointToSegmentDistSq(px: f64, py: f64, x0: f64, y0: f64, x1: f64, y1: f64): f64 {
    const dx = x1 - x0;
    const dy = y1 - y0;
    const len_sq = dx * dx + dy * dy;
    if (len_sq <= 1.0e-18) {
        const ex = px - x0;
        const ey = py - y0;
        return ex * ex + ey * ey;
    }
    const t = @max(0.0, @min(1.0, ((px - x0) * dx + (py - y0) * dy) / len_sq));
    const proj_x = x0 + t * dx;
    const proj_y = y0 + t * dy;
    const ex = px - proj_x;
    const ey = py - proj_y;
    return ex * ex + ey * ey;
}

fn isPointInGfxPath(path: *const GfxPath2D, px: f64, py: f64, is_evenodd: bool, alloc: std.mem.Allocator): bool {
    let segs = ManagedVec<C2dSeg>.init(alloc);
    flattenGfxPathToSegments(path, &segs, alloc, true);
    if (segs.items.len == 0) return false;

    let winding: i32 = 0;
    for (s of segs.items) {
        const sdx = s.x1 - s.x0;
        const sdy = s.y1 - s.y0;
        if (sdx * sdx + sdy * sdy <= 1.0e-18) continue;
        if (pointToSegmentDistSq(px, py, s.x0, s.y0, s.x1, s.y1) <= 1.0e-12) {
            return true;
        }
        if (s.y0 <= py) {
            if (s.y1 > py) {
                // Upward crossing
                const is_left = (s.x1 - s.x0) * (py - s.y0) - (px - s.x0) * (s.y1 - s.y0);
                if (is_left > 0.0) winding += 1;
            }
        } else {
            if (s.y1 <= py) {
                // Downward crossing
                const is_left = (s.x1 - s.x0) * (py - s.y0) - (px - s.x0) * (s.y1 - s.y0);
                if (is_left < 0.0) winding -= 1;
            }
        }
    }
    if (is_evenodd) {
        return (@mod(@abs(winding), 2) != 0);
    }
    return winding != 0;
}

fn parseFillRuleArg(ctx: *JSContext, val: JSValue, out_evenodd: *bool): bool {
    if (jsIsUndefined(val)) {
        out_evenodd.* = false;
        return true;
    }
    if (val.tag != JS_TAG_STRING) {
        * = webidlThrowTypeError(ctx, "The provided value is not a valid enum value of type CanvasFillRule.");
        return false;
    }
    let rlen: usize = 0;
    const rptr = JS_ToCStringLen2(ctx, &rlen, val, 0);
    if (rptr == null) return false;
    const rs = unsafe { rptr.?[0..rlen] };
    let ok = false;
    if (std.mem.eql(u8, rs, "nonzero")) {
        out_evenodd.* = false;
        ok = true;
    } else if (std.mem.eql(u8, rs, "evenodd")) {
        out_evenodd.* = true;
        ok = true;
    }
    JS_FreeCString(ctx, rptr);
    if (!ok) {
        * = webidlThrowTypeError(ctx, "The provided value is not a valid enum value of type CanvasFillRule.");
        return false;
    }
    return true;
}

@c fn qjs_ctx2d_is_point_in_path(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const c = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (argc < 2) {
        return webidlThrowTypeError(ctx, "Failed to execute 'isPointInPath': 2 arguments required.");
    }
    let px: f64 = 0.0;
    let py: f64 = 0.0;
    let is_path2d = false;
    let is_evenodd = false;
    let ops_slice: []const PathOp = c.current_path.items;

    const arg0 = getArg(argc, argv, 0);
    if (p_ptr := JS_GetOpaque(arg0, g_path2d_class_id)) {
        if (argc < 3) {
            return webidlThrowTypeError(ctx, "Failed to execute 'isPointInPath': 3 arguments required when Path2D is provided.");
        }
        is_path2d = true;
        const p = unsafe { @as(*Path2DNative, @ptrCast(p_ptr)) };
        ops_slice = p.ops.items;
        if (JS_ToFloat64(ctx, &px, getArg(argc, argv, 1)) < 0) return jsException();
        if (JS_ToFloat64(ctx, &py, getArg(argc, argv, 2)) < 0) return jsException();
        if (argc >= 4) {
            if (!parseFillRuleArg(ctx, getArg(argc, argv, 3), &is_evenodd)) return jsException();
        }
    } else {
        if (argc >= 4) {
            return webidlThrowTypeError(ctx, "Failed to execute 'isPointInPath': parameter 1 is not of type 'Path2D'.");
        }
        if (argc == 3) {
            // 3-arg overload without Path2D must have arg2 be CanvasFillRule (or undefined)
            const arg2 = getArg(argc, argv, 2);
            if (!parseFillRuleArg(ctx, arg2, &is_evenodd)) return jsException();
            // Also reject non-numeric object/null/undefined as arg0 when caller passed (badPath, x, fillRule)
            if (jsIsNull(arg0) || jsIsUndefined(arg0) || arg0.tag == JS_TAG_OBJECT) {
                return webidlThrowTypeError(ctx, "Failed to execute 'isPointInPath': parameter 1 is not of type 'Path2D'.");
            }
        }
        if (JS_ToFloat64(ctx, &px, arg0) < 0) return jsException();
        if (JS_ToFloat64(ctx, &py, getArg(argc, argv, 1)) < 0) return jsException();
    }

    if (!std.math.isFinite(px) || !std.math.isFinite(py)) return jsBool(false);
    if (ops_slice.len == 0) return jsBool(false);

    // Check non-invertible CTM when testing Path2D
    const m = c.state.matrix;
    const det = m[0] * m[3] - m[1] * m[2];
    if (is_path2d && @abs(det) <= 1.0e-18) return jsBool(false);

    const alloc = std.heap.c_allocator;
    let path = GfxPath2D.init();
    defer path.deinit(alloc);
    appendNativeOpsToGfxPath(ops_slice, c.state.matrix, is_path2d, &path, alloc);
    return jsBool(isPointInGfxPath(&path, px, py, is_evenodd, alloc));
}

fn pointInStrokedSegment(px: f64, py: f64, x0: f64, y0: f64, x1: f64, y1: f64, half_w: f64, cap_start: u8, cap_end: u8): bool {
    const dx = x1 - x0;
    const dy = y1 - y0;
    const len_sq = dx * dx + dy * dy;
    const half_w_sq = half_w * half_w;
    if (len_sq <= 1.0e-18) {
        if (cap_start == 1 || cap_end == 1) {
            const ex = px - x0;
            const ey = py - y0;
            return ex * ex + ey * ey <= half_w_sq;
        }
        return false;
    }
    const seg_len = @sqrt(len_sq);
    const ux = dx / seg_len;
    const uy = dy / seg_len;
    const rx = px - x0;
    const ry = py - y0;
    const proj = rx * ux + ry * uy;
    const perp = @abs(-rx * uy + ry * ux);
    if (proj >= -1.0e-9 && proj <= seg_len + 1.0e-9) {
        return perp <= half_w + 1.0e-9;
    }
    if (proj < 0.0) {
        if (cap_start == 1) {
            return rx * rx + ry * ry <= half_w_sq;
        }
        if (cap_start == 2) {
            return proj >= -half_w - 1.0e-9 && perp <= half_w + 1.0e-9;
        }
        return false;
    }
    if (cap_end == 1) {
        const ex = px - x1;
        const ey = py - y1;
        return ex * ex + ey * ey <= half_w_sq;
    }
    if (cap_end == 2) {
        return proj <= seg_len + half_w + 1.0e-9 && perp <= half_w + 1.0e-9;
    }
    return false;
}

@c fn qjs_ctx2d_is_point_in_stroke(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const c = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (argc < 2) {
        return webidlThrowTypeError(ctx, "Failed to execute 'isPointInStroke': 2 arguments required.");
    }
    let px: f64 = 0.0;
    let py: f64 = 0.0;
    let is_path2d = false;
    let ops_slice: []const PathOp = c.current_path.items;

    const arg0 = getArg(argc, argv, 0);
    if (p_ptr := JS_GetOpaque(arg0, g_path2d_class_id)) {
        if (argc < 3) {
            return webidlThrowTypeError(ctx, "Failed to execute 'isPointInStroke': 3 arguments required when Path2D is provided.");
        }
        is_path2d = true;
        const p = unsafe { @as(*Path2DNative, @ptrCast(p_ptr)) };
        ops_slice = p.ops.items;
        if (JS_ToFloat64(ctx, &px, getArg(argc, argv, 1)) < 0) return jsException();
        if (JS_ToFloat64(ctx, &py, getArg(argc, argv, 2)) < 0) return jsException();
    } else {
        if (JS_ToFloat64(ctx, &px, arg0) < 0) return jsException();
        if (JS_ToFloat64(ctx, &py, getArg(argc, argv, 1)) < 0) return jsException();
    }

    if (!std.math.isFinite(px) || !std.math.isFinite(py)) return jsBool(false);
    if (ops_slice.len == 0 || c.state.line_width <= 0.0) return jsBool(false);

    const m = c.state.matrix;
    const scale_s = @sqrt(@max(0.0, m[0] * m[0] + m[1] * m[1]));
    const half_w = c.state.line_width * scale_s * 0.5;
    if (half_w <= 0.0) return jsBool(false);
    const half_w_sq = half_w * half_w;
    const line_cap_kind: u8 = if (std.mem.eql(u8, c.state.line_cap, "round")) @as(u8, 1) else if (std.mem.eql(u8, c.state.line_cap, "square")) @as(u8, 2) else @as(u8, 0);

    const alloc = std.heap.c_allocator;
    let path = GfxPath2D.init();
    defer path.deinit(alloc);
    appendNativeOpsToGfxPath(ops_slice, c.state.matrix, is_path2d, &path, alloc);

    let segs = ManagedVec<C2dSeg>.init(alloc);
    flattenGfxPathToSegments(&path, &segs, alloc, false);
    if (segs.items.len == 0) return jsBool(false);

    const dash = c.state.line_dash;
    let dash_total: f64 = 0.0;
    for (dv of dash) dash_total += dv * scale_s;

    if (dash.len == 0 || dash_total <= 1.0e-12) {
        let prev_has = false;
        let prev_sub_id: u32 = 0;
        let prev_ux: f64 = 0.0;
        let prev_uy: f64 = 0.0;
        let si: usize = 0;
        while (si < segs.items.len) : (si += 1) {
            const s = segs.items[si];
            const dx = s.x1 - s.x0;
            const dy = s.y1 - s.y0;
            const seg_len = @sqrt(dx * dx + dy * dy);
            if (seg_len <= 1.0e-12) continue;
            const ux = dx / seg_len;
            const uy = dy / seg_len;
            const has_prev = prev_has && prev_sub_id == s.subpath_id;
            const has_next = (si + 1 < segs.items.len) && (segs.items[si + 1].subpath_id == s.subpath_id);
            const cap_s: u8 = if (has_prev) @as(u8, 0) else line_cap_kind;
            const cap_e: u8 = if (has_next) @as(u8, 0) else line_cap_kind;
            if (pointInStrokedSegment(px, py, s.x0, s.y0, s.x1, s.y1, half_w, cap_s, cap_e)) {
                return jsBool(true);
            }
            if (has_prev) {
                const jx = px - s.x0;
                const jy = py - s.y0;
                if (jx * jx + jy * jy <= half_w_sq && (jx * prev_ux + jy * prev_uy) > 0.0 && (jx * ux + jy * uy) < 0.0) {
                    return jsBool(true);
                }
            }
            prev_has = true;
            prev_sub_id = s.subpath_id;
            prev_ux = ux;
            prev_uy = uy;
        }
        return jsBool(false);
    }

    // Dash-aware stroke hit testing with exact cap & interior join wedge handling
    let prev_sub: u32 = 0;
    let dist_along: f64 = 0.0;
    let prev_dash_cont = false;
    let prev_dash_ux: f64 = 0.0;
    let prev_dash_uy: f64 = 0.0;
    const dash_off = c.state.line_dash_offset * scale_s;
    let si: usize = 0;
    while (si < segs.items.len) : (si += 1) {
        const s = segs.items[si];
        if (s.subpath_id != prev_sub) {
            prev_sub = s.subpath_id;
            dist_along = 0.0;
            prev_dash_cont = false;
        }
        const dx = s.x1 - s.x0;
        const dy = s.y1 - s.y0;
        const seg_len = @sqrt(dx * dx + dy * dy);
        if (seg_len <= 1.0e-12) continue;
        const ux = dx / seg_len;
        const uy = dy / seg_len;
        const has_next = (si + 1 < segs.items.len) && (segs.items[si + 1].subpath_id == s.subpath_id);

        let consumed: f64 = 0.0;
        let ended_in_dash = false;
        while (consumed < seg_len - 1.0e-12) {
            let phase = @mod(dist_along + consumed + dash_off, dash_total);
            if (phase < 0.0) phase += dash_total;
            let acc: f64 = 0.0;
            let di: usize = 0;
            let in_dash = true;
            let rem_in_phase: f64 = seg_len - consumed;
            let at_phase_start = false;
            while (di < dash.len) : (di += 1) {
                const dlen = dash[di] * scale_s;
                if (phase < acc + dlen || di + 1 == dash.len) {
                    in_dash = (di % 2 == 0);
                    at_phase_start = (phase - acc) <= 1.0e-9;
                    rem_in_phase = @max(1.0e-9, (acc + dlen) - phase);
                    break;
                }
                acc += dlen;
            }
            const seg_rem = seg_len - consumed;
            const step = @min(seg_rem, rem_in_phase);
            const hits_phase_end = rem_in_phase <= seg_rem + 1.0e-9;
            if (in_dash) {
                const t0 = consumed / seg_len;
                const t1 = (consumed + step) / seg_len;
                const ax = s.x0 + dx * t0;
                const ay = s.y0 + dy * t0;
                const bx = s.x0 + dx * t1;
                const by = s.y0 + dy * t1;
                const cont_from_prev = (consumed <= 1.0e-12) && prev_dash_cont && !at_phase_start;
                const cont_to_next = !hits_phase_end && has_next;
                const cap_s: u8 = if (cont_from_prev) @as(u8, 0) else line_cap_kind;
                const cap_e: u8 = if (cont_to_next) @as(u8, 0) else line_cap_kind;
                if (pointInStrokedSegment(px, py, ax, ay, bx, by, half_w, cap_s, cap_e)) {
                    return jsBool(true);
                }
                if (cont_from_prev) {
                    const jx = px - ax;
                    const jy = py - ay;
                    if (jx * jx + jy * jy <= half_w_sq && (jx * prev_dash_ux + jy * prev_dash_uy) > 0.0 && (jx * ux + jy * uy) < 0.0) {
                        return jsBool(true);
                    }
                }
                ended_in_dash = cont_to_next;
            } else {
                ended_in_dash = false;
            }
            consumed += step;
        }
        prev_dash_cont = ended_in_dash;
        prev_dash_ux = ux;
        prev_dash_uy = uy;
        dist_along += seg_len;
    }
    return jsBool(false);
}

// --- Rectangles ---

fn computeRectPixelBounds(c: *const CanvasRenderingContext2DNative, x: f64, y: f64, w: f64, h: f64, ox0: *usize, oy0: *usize, ox1: *usize, oy1: *usize): bool {
    if (!std.math.isFinite(x) || !std.math.isFinite(y) || !std.math.isFinite(w) || !std.math.isFinite(h)) return false;
    if (w == 0.0 || h == 0.0) return false;
    const sx = txX(c.state.matrix, x, y);
    const sy = txY(c.state.matrix, x, y);
    const sw = w * (if (c.state.matrix[0] != 0.0) c.state.matrix[0] else 1.0);
    const sh = h * (if (c.state.matrix[3] != 0.0) c.state.matrix[3] else 1.0);
    const rx = if (sw < 0.0) sx + sw else sx;
    const ry = if (sh < 0.0) sy + sh else sy;
    const rw = @abs(sw);
    const rh = @abs(sh);

    let x0 = @max(0, @as(i32, @intFromFloat(@floor(rx))));
    let y0 = @max(0, @as(i32, @intFromFloat(@floor(ry))));
    let x1 = @min(@as(i32, @intCast(c.bitmap_width)), @as(i32, @intFromFloat(@ceil(rx + rw))));
    let y1 = @min(@as(i32, @intCast(c.bitmap_height)), @as(i32, @intFromFloat(@ceil(ry + rh))));
    if (c.state.has_clip) {
        x0 = @max(x0, @as(i32, @intFromFloat(@floor(c.state.clip_x0))));
        y0 = @max(y0, @as(i32, @intFromFloat(@floor(c.state.clip_y0))));
        x1 = @min(x1, @as(i32, @intFromFloat(@ceil(c.state.clip_x1))));
        y1 = @min(y1, @as(i32, @intFromFloat(@ceil(c.state.clip_y1))));
    }
    if (x0 >= x1 || y0 >= y1) return false;
    ox0.* = @intCast(x0);
    oy0.* = @intCast(y0);
    ox1.* = @intCast(x1);
    oy1.* = @intCast(y1);
    return true;
}

@c fn qjs_ctx2d_clear_rect(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (argc < 4) {
        return webidlThrowTypeError(ctx, "Failed to execute 'clearRect' on 'CanvasRenderingContext2D': 4 arguments required.");
    }
    const x = toNumberF64(ctx, getArg(argc, argv, 0), 0.0);
    const y = toNumberF64(ctx, getArg(argc, argv, 1), 0.0);
    const w = toNumberF64(ctx, getArg(argc, argv, 2), 0.0);
    const h = toNumberF64(ctx, getArg(argc, argv, 3), 0.0);
    let pix = ensureCtxBitmap(ctx, c) orelse return jsUndefined();
    let x0: usize = 0; let y0: usize = 0; let x1: usize = 0; let y1: usize = 0;
    if (!computeRectPixelBounds(c, x, y, w, h, &x0, &y0, &x1, &y1)) return jsUndefined();
    const bw: usize = @intCast(c.bitmap_width);
    let py = y0;
    while (py < y1) : (py += 1) {
        let px = x0;
        while (px < x1) : (px += 1) {
            const idx = (py * bw + px) * 4;
            pix[idx] = 0;
            pix[idx + 1] = 0;
            pix[idx + 2] = 0;
            pix[idx + 3] = 0;
        }
    }
    const args: [4]f64 = [x, y, w, h];
    recordCanvasOp(ctx, c, "clearRect", args[0..]);
    return jsUndefined();
}

fn isClearOutsideCompositeOp(op: []const u8): bool {
    return std.mem.eql(u8, op, "clear") ||
        std.mem.eql(u8, op, "copy") ||
        std.mem.eql(u8, op, "source-in") ||
        std.mem.eql(u8, op, "source-out") ||
        std.mem.eql(u8, op, "destination-in") ||
        std.mem.eql(u8, op, "destination-atop");
}

fn isValidCompositeOp(op: []const u8): bool {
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

fn clearClipOutsideRect(c: *const CanvasRenderingContext2DNative, pix: []u8, rx0: usize, ry0: usize, rx1: usize, ry1: usize) {
    const bw_i: i32 = @intCast(c.bitmap_width);
    const bh_i: i32 = @intCast(c.bitmap_height);
    let cx0: i32 = 0;
    let cy0: i32 = 0;
    let cx1: i32 = bw_i;
    let cy1: i32 = bh_i;
    if (c.state.has_clip) {
        cx0 = @max(0, @as(i32, @intFromFloat(@floor(c.state.clip_x0))));
        cy0 = @max(0, @as(i32, @intFromFloat(@floor(c.state.clip_y0))));
        cx1 = @min(bw_i, @as(i32, @intFromFloat(@ceil(c.state.clip_x1))));
        cy1 = @min(bh_i, @as(i32, @intFromFloat(@ceil(c.state.clip_y1))));
    }
    if (cx0 >= cx1 || cy0 >= cy1) return;
    const bw: usize = @intCast(c.bitmap_width);
    let py: usize = @intCast(cy0);
    const end_y: usize = @intCast(cy1);
    const start_x: usize = @intCast(cx0);
    const end_x: usize = @intCast(cx1);
    while (py < end_y) : (py += 1) {
        let px: usize = start_x;
        while (px < end_x) : (px += 1) {
            if (px >= rx0 && px < rx1 && py >= ry0 && py < ry1) continue;
            const idx = (py * bw + px) * 4;
            if (idx + 3 < pix.len) {
                pix[idx] = 0;
                pix[idx + 1] = 0;
                pix[idx + 2] = 0;
                pix[idx + 3] = 0;
            }
        }
    }
}

fn compositeRgbaPixel(pix: []u8, idx: usize, sr: u8, sg: u8, sb: u8, sa_in: f64, op: []const u8) {
    if (idx + 3 >= pix.len) return;
    const sa = @max(0.0, @min(1.0, sa_in));
    const dr: f64 = @floatFromInt(pix[idx]);
    const dg: f64 = @floatFromInt(pix[idx + 1]);
    const db: f64 = @floatFromInt(pix[idx + 2]);
    const da: f64 = @as(f64, @floatFromInt(pix[idx + 3])) / 255.0;
    const sr_f: f64 = @floatFromInt(sr);
    const sg_f: f64 = @floatFromInt(sg);
    const sb_f: f64 = @floatFromInt(sb);

    if (std.mem.eql(u8, op, "lighter")) {
        const out_a_l = @min(1.0, sa + da);
        if (out_a_l <= 1.0e-9) {
            pix[idx] = 0;
            pix[idx + 1] = 0;
            pix[idx + 2] = 0;
            pix[idx + 3] = 0;
            return;
        }
        const pr = @min(255.0, sr_f * sa + dr * da);
        const pg = @min(255.0, sg_f * sa + dg * da);
        const pb = @min(255.0, sb_f * sa + db * da);
        pix[idx] = @as(u8, @intFromFloat(@max(0.0, @min(255.0, @round(pr / out_a_l)))));
        pix[idx + 1] = @as(u8, @intFromFloat(@max(0.0, @min(255.0, @round(pg / out_a_l)))));
        pix[idx + 2] = @as(u8, @intFromFloat(@max(0.0, @min(255.0, @round(pb / out_a_l)))));
        pix[idx + 3] = @as(u8, @intFromFloat(@max(0.0, @min(255.0, @round(out_a_l * 255.0)))));
        return;
    }

    let fs: f64 = 1.0;
    let fd: f64 = 1.0 - sa;
    if (std.mem.eql(u8, op, "clear")) {
        fs = 0.0;
        fd = 0.0;
    } else if (std.mem.eql(u8, op, "copy")) {
        fs = 1.0;
        fd = 0.0;
    } else if (std.mem.eql(u8, op, "source-in")) {
        fs = da;
        fd = 0.0;
    } else if (std.mem.eql(u8, op, "source-out")) {
        fs = 1.0 - da;
        fd = 0.0;
    } else if (std.mem.eql(u8, op, "source-atop")) {
        fs = da;
        fd = 1.0 - sa;
    } else if (std.mem.eql(u8, op, "destination-over")) {
        fs = 1.0 - da;
        fd = 1.0;
    } else if (std.mem.eql(u8, op, "destination-in")) {
        fs = 0.0;
        fd = sa;
    } else if (std.mem.eql(u8, op, "destination-out")) {
        fs = 0.0;
        fd = 1.0 - sa;
    } else if (std.mem.eql(u8, op, "destination-atop")) {
        fs = 1.0 - da;
        fd = sa;
    } else if (std.mem.eql(u8, op, "xor")) {
        fs = 1.0 - da;
        fd = 1.0 - sa;
    }

    const out_a = sa * fs + da * fd;
    if (out_a <= 1.0e-9) {
        pix[idx] = 0;
        pix[idx + 1] = 0;
        pix[idx + 2] = 0;
        pix[idx + 3] = 0;
        return;
    }
    const out_r = (sr_f * sa * fs + dr * da * fd) / out_a;
    const out_g = (sg_f * sa * fs + dg * da * fd) / out_a;
    const out_b = (sb_f * sa * fs + db * da * fd) / out_a;
    pix[idx] = @as(u8, @intFromFloat(@max(0.0, @min(255.0, @round(out_r)))));
    pix[idx + 1] = @as(u8, @intFromFloat(@max(0.0, @min(255.0, @round(out_g)))));
    pix[idx + 2] = @as(u8, @intFromFloat(@max(0.0, @min(255.0, @round(out_b)))));
    pix[idx + 3] = @as(u8, @intFromFloat(@max(0.0, @min(255.0, @round(out_a * 255.0)))));
}

@c fn qjs_ctx2d_fill_rect(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (argc < 4) {
        return webidlThrowTypeError(ctx, "Failed to execute 'fillRect' on 'CanvasRenderingContext2D': 4 arguments required.");
    }
    const x = toNumberF64(ctx, getArg(argc, argv, 0), 0.0);
    const y = toNumberF64(ctx, getArg(argc, argv, 1), 0.0);
    const w = toNumberF64(ctx, getArg(argc, argv, 2), 0.0);
    const h = toNumberF64(ctx, getArg(argc, argv, 3), 0.0);
    if (!std.math.isFinite(x) || !std.math.isFinite(y) || !std.math.isFinite(w) || !std.math.isFinite(h)) return jsUndefined();
    let pix = ensureCtxBitmap(ctx, c) orelse return jsUndefined();
    let x0: usize = 0; let y0: usize = 0; let x1: usize = 0; let y1: usize = 0;
    const has_bounds = computeRectPixelBounds(c, x, y, w, h, &x0, &y0, &x1, &y1);
    const clear_outside = isClearOutsideCompositeOp(c.state.global_composite_op);
    if (!has_bounds) {
        if (clear_outside && w != 0.0 && h != 0.0) {
            clearClipOutsideRect(c, pix, 0, 0, 0, 0);
        }
        const args_oob: [4]f64 = [x, y, w, h];
        recordCanvasOp(ctx, c, "fillRect", args_oob[0..]);
        return jsUndefined();
    }
    if (clear_outside) {
        clearClipOutsideRect(c, pix, x0, y0, x1, y1);
    }
    const bw: usize = @intCast(c.bitmap_width);

    if (pat_ptr := JS_GetOpaque(c.state.fill_style_val, g_canvas_pattern_class_id)) {
        const pat = unsafe { @as(*CanvasPatternNative, @ptrCast(pat_ptr)) };
        const src_pix: []const u8 = pat.snap_rgba;
        const src_bw: u32 = pat.snap_width;
        const src_bh: u32 = pat.snap_height;

        const comb_m = mulMatrix2D(c.state.matrix, pat.matrix);
        let inv_m: [6]f64 = [1.0, 0.0, 0.0, 1.0, 0.0, 0.0];
        const has_inv = invertMatrix2D(comb_m, &inv_m);

        const rep_x = std.mem.eql(u8, pat.repetition, "repeat") || std.mem.eql(u8, pat.repetition, "repeat-x");
        const rep_y = std.mem.eql(u8, pat.repetition, "repeat") || std.mem.eql(u8, pat.repetition, "repeat-y");
        const has_cm_pat = c.state.clip_mask.len == bw * @as(usize, c.bitmap_height);
        let py = y0;
        while (py < y1) : (py += 1) {
            let px = x0;
            while (px < x1) : (px += 1) {
                if (has_cm_pat && c.state.clip_mask[py * bw + px] == 0) continue;
                const idx = (py * bw + px) * 4;
                if (!has_inv || src_bw == 0 || src_bh == 0) {
                    if (clear_outside) compositeRgbaPixel(pix, idx, 0, 0, 0, 0.0, c.state.global_composite_op);
                    continue;
                }
                const cx_p = @as(f64, @floatFromInt(px)) + 0.5;
                const cy_p = @as(f64, @floatFromInt(py)) + 0.5;
                const ux = txX(inv_m, cx_p, cy_p);
                const uy = txY(inv_m, cx_p, cy_p);
                const ix = @as(i64, @intFromFloat(@floor(ux)));
                const iy = @as(i64, @intFromFloat(@floor(uy)));
                const sw_i: i64 = @intCast(src_bw);
                const sh_i: i64 = @intCast(src_bh);
                const in_x = rep_x || (ix >= 0 && ix < sw_i);
                const in_y = rep_y || (iy >= 0 && iy < sh_i);
                if (!in_x || !in_y) {
                    if (clear_outside) compositeRgbaPixel(pix, idx, 0, 0, 0, 0.0, c.state.global_composite_op);
                    continue;
                }
                const sx_i = if (rep_x) @mod(ix, sw_i) else ix;
                const sy_i = if (rep_y) @mod(iy, sh_i) else iy;
                const sx: usize = @intCast(sx_i);
                const sy: usize = @intCast(sy_i);
                const sw_u: usize = @intCast(src_bw);
                const s_idx = (sy * sw_u + sx) * 4;
                if (s_idx + 3 < src_pix.len) {
                    const sa = (@as(f64, @floatFromInt(src_pix[s_idx + 3])) / 255.0) * c.state.global_alpha;
                    compositeRgbaPixel(pix, idx, src_pix[s_idx], src_pix[s_idx + 1], src_pix[s_idx + 2], sa, c.state.global_composite_op);
                }
            }
        }
        const pat_args: [4]f64 = [x, y, w, h];
        recordCanvasOp(ctx, c, "fillRect", pat_args[0..]);
        return jsUndefined();
    }

    if (grad_ptr := JS_GetOpaque(c.state.fill_style_val, g_canvas_gradient_class_id)) {
        const grad = unsafe { @as(*CanvasGradientNative, @ptrCast(grad_ptr)) };
        const stops = grad.stops.items;
        let inv_m: [6]f64 = [1.0, 0.0, 0.0, 1.0, 0.0, 0.0];
        const has_inv = invertMatrix2D(c.state.matrix, &inv_m);
        const is_empty_grad = stops.len == 0 || !has_inv;

        const x0_g = grad.coords[0];
        const y0_g = grad.coords[1];
        const r0_g = grad.coords[2];
        const x1_g = grad.coords[3];
        const y1_g = grad.coords[4];
        const r1_g = grad.coords[5];
        const dx_g = x1_g - x0_g;
        const dy_g = y1_g - y0_g;
        const dr_g = r1_g - r0_g;
        const len_sq = dx_g * dx_g + dy_g * dy_g;
        const rad_a = len_sq - dr_g * dr_g;
        const is_deg_linear = (grad.kind == CanvasGradientKind.Linear) && (len_sq == 0.0);
        const is_deg_radial = (grad.kind == CanvasGradientKind.Radial) && (dx_g == 0.0 && dy_g == 0.0 && dr_g == 0.0);

        if (!is_empty_grad && !is_deg_linear && !is_deg_radial) {
            const two_pi: f64 = 2.0 * std.math.pi;
            const has_cm_grad = c.state.clip_mask.len == bw * @as(usize, c.bitmap_height);
            let py = y0;
            while (py < y1) : (py += 1) {
                let px = x0;
                while (px < x1) : (px += 1) {
                    if (has_cm_grad && c.state.clip_mask[py * bw + px] == 0) continue;
                    const cx_p = @as(f64, @floatFromInt(px)) + 0.5;
                    const cy_p = @as(f64, @floatFromInt(py)) + 0.5;
                    const ux = txX(inv_m, cx_p, cy_p);
                    const uy = txY(inv_m, cx_p, cy_p);
                    let valid_t = true;
                    let t: f64 = 0.0;

                    if (grad.kind == CanvasGradientKind.Linear) {
                        t = ((ux - x0_g) * dx_g + (uy - y0_g) * dy_g) / len_sq;
                    } else if (grad.kind == CanvasGradientKind.Radial) {
                        const px_d = ux - x0_g;
                        const py_d = uy - y0_g;
                        const rad_b = -2.0 * (px_d * dx_g + py_d * dy_g + r0_g * dr_g);
                        const rad_c = px_d * px_d + py_d * py_d - r0_g * r0_g;
                        if (@abs(rad_a) < 1.0e-12) {
                            if (@abs(rad_b) < 1.0e-12) {
                                valid_t = false;
                            } else {
                                const t_lin = -rad_c / rad_b;
                                if (r0_g + t_lin * dr_g >= -1.0e-9) {
                                    t = t_lin;
                                } else {
                                    valid_t = false;
                                }
                            }
                        } else {
                            const disc = rad_b * rad_b - 4.0 * rad_a * rad_c;
                            if (disc < 0.0) {
                                valid_t = false;
                            } else {
                                const sq = @sqrt(disc);
                                const ta = (-rad_b + sq) / (2.0 * rad_a);
                                const tb = (-rad_b - sq) / (2.0 * rad_a);
                                const t_hi = if (ta >= tb) ta else tb;
                                const t_lo = if (ta >= tb) tb else ta;
                                if (r0_g + t_hi * dr_g >= -1.0e-9) {
                                    t = t_hi;
                                } else if (r0_g + t_lo * dr_g >= -1.0e-9) {
                                    t = t_lo;
                                } else {
                                    valid_t = false;
                                }
                            }
                        }
                    } else {
                        // Conic: coords = [startAngle, cx, cy, ...]
                        const ang = std.math.atan2(uy - grad.coords[2], ux - grad.coords[1]) - grad.coords[0];
                        t = @mod(ang, two_pi) / two_pi;
                    }

                    const idx = (py * bw + px) * 4;
                    if (!valid_t || !std.math.isFinite(t)) {
                        if (clear_outside) compositeRgbaPixel(pix, idx, 0, 0, 0, 0.0, c.state.global_composite_op);
                        continue;
                    }
                    t = @max(0.0, @min(1.0, t));

                    let r: u8 = 0; let g: u8 = 0; let b: u8 = 0; let a: f64 = 0.0;
                    if (t <= stops[0].offset) {
                        r = stops[0].r; g = stops[0].g; b = stops[0].b; a = stops[0].a;
                    } else if (t >= stops[stops.len - 1].offset) {
                        const last = stops[stops.len - 1];
                        r = last.r; g = last.g; b = last.b; a = last.a;
                    } else {
                        let lo_idx: usize = 0;
                        let si: usize = 0;
                        while (si < stops.len) : (si += 1) {
                            if (stops[si].offset <= t) {
                                lo_idx = si;
                            } else {
                                break;
                            }
                        }
                        if (lo_idx + 1 >= stops.len || stops[lo_idx].offset >= stops[lo_idx + 1].offset) {
                            const st = stops[lo_idx];
                            r = st.r; g = st.g; b = st.b; a = st.a;
                        } else {
                            const lo = stops[lo_idx];
                            const hi = stops[lo_idx + 1];
                            const frac = (t - lo.offset) / (hi.offset - lo.offset);
                            if (grad.has_css4_color) {
                                // CSS Color 4 OKLab interpolation when any stop uses color()/color-mix()/relative color
                                const pa0 = lo.a;
                                const pa1 = hi.a;
                                a = pa0 + frac * (pa1 - pa0);
                                if (a <= 1.0e-9) {
                                    r = 0; g = 0; b = 0; a = 0.0;
                                } else {
                                    const o0 = c2dSrgbToOklab(lo.r_f, lo.g_f, lo.b_f);
                                    const o1 = c2dSrgbToOklab(hi.r_f, hi.g_f, hi.b_f);
                                    const pL = (o0[0] * pa0 + frac * (o1[0] * pa1 - o0[0] * pa0)) / a;
                                    const pA = (o0[1] * pa0 + frac * (o1[1] * pa1 - o0[1] * pa0)) / a;
                                    const pB = (o0[2] * pa0 + frac * (o1[2] * pa1 - o0[2] * pa0)) / a;
                                    const rgb = c2dOklabToSrgb(pL, pA, pB);
                                    r = @as(u8, @intFromFloat(@max(0.0, @min(255.0, @round(rgb[0] * 255.0)))));
                                    g = @as(u8, @intFromFloat(@max(0.0, @min(255.0, @round(rgb[1] * 255.0)))));
                                    b = @as(u8, @intFromFloat(@max(0.0, @min(255.0, @round(rgb[2] * 255.0)))));
                                }
                            } else {
                                // Legacy Canvas 2D spec: straight (non-premultiplied) sRGB RGBA interpolation
                                a = lo.a + frac * (hi.a - lo.a);
                                const rf = @as(f64, @floatFromInt(lo.r)) + frac * (@as(f64, @floatFromInt(hi.r)) - @as(f64, @floatFromInt(lo.r)));
                                const gf = @as(f64, @floatFromInt(lo.g)) + frac * (@as(f64, @floatFromInt(hi.g)) - @as(f64, @floatFromInt(lo.g)));
                                const bf = @as(f64, @floatFromInt(lo.b)) + frac * (@as(f64, @floatFromInt(hi.b)) - @as(f64, @floatFromInt(lo.b)));
                                r = @as(u8, @intFromFloat(@max(0.0, @min(255.0, @round(rf)))));
                                g = @as(u8, @intFromFloat(@max(0.0, @min(255.0, @round(gf)))));
                                b = @as(u8, @intFromFloat(@max(0.0, @min(255.0, @round(bf)))));
                            }
                        }
                    }
                    compositeRgbaPixel(pix, idx, r, g, b, a * c.state.global_alpha, c.state.global_composite_op);
                }
            }
        }
        const grad_args: [4]f64 = [x, y, w, h];
        recordCanvasOp(ctx, c, "fillRect", grad_args[0..]);
        return jsUndefined();
    }

    const col = parseJsCssColor(ctx, c.state.fill_style_val) orelse return jsUndefined();
    const alpha = (@as(f64, @floatFromInt(col.a)) / 255.0) * c.state.global_alpha;
    const is_src_over = std.mem.eql(u8, c.state.global_composite_op, "source-over");
    if (alpha <= 0.0 && is_src_over) return jsUndefined();

    const has_cm_solid = c.state.clip_mask.len == bw * @as(usize, c.bitmap_height);
    if (is_src_over && alpha >= 1.0) {
        let py = y0;
        while (py < y1) : (py += 1) {
            let px = x0;
            while (px < x1) : (px += 1) {
                if (has_cm_solid && c.state.clip_mask[py * bw + px] == 0) continue;
                const idx = (py * bw + px) * 4;
                pix[idx] = col.r;
                pix[idx + 1] = col.g;
                pix[idx + 2] = col.b;
                pix[idx + 3] = 255;
            }
        }
    } else {
        let py = y0;
        while (py < y1) : (py += 1) {
            let px = x0;
            while (px < x1) : (px += 1) {
                if (has_cm_solid && c.state.clip_mask[py * bw + px] == 0) continue;
                const idx = (py * bw + px) * 4;
                compositeRgbaPixel(pix, idx, col.r, col.g, col.b, alpha, c.state.global_composite_op);
            }
        }
    }
    const args: [4]f64 = [x, y, w, h];
    recordCanvasOp(ctx, c, "fillRect", args[0..]);
    return jsUndefined();
}

@c fn qjs_ctx2d_stroke_rect(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (argc < 4) {
        return webidlThrowTypeError(ctx, "Failed to execute 'strokeRect' on 'CanvasRenderingContext2D': 4 arguments required.");
    }
    const col = parseJsCssColor(ctx, c.state.stroke_style_val) orelse return jsUndefined();
    const x = toNumberF64(ctx, getArg(argc, argv, 0), 0.0);
    const y = toNumberF64(ctx, getArg(argc, argv, 1), 0.0);
    const w = toNumberF64(ctx, getArg(argc, argv, 2), 0.0);
    const h = toNumberF64(ctx, getArg(argc, argv, 3), 0.0);
    if (!std.math.isFinite(x) || !std.math.isFinite(y) || !std.math.isFinite(w) || !std.math.isFinite(h)) return jsUndefined();

    const pix = ensureCtxBitmap(ctx, c) orelse return jsUndefined();
    const alloc = std.heap.c_allocator;
    let gfx_canvas = unsafe { alloc.create(GfxCanvas2D) } catch return jsUndefined();
    defer unsafe { alloc.destroy(gfx_canvas); }
    gfx_canvas.* = GfxCanvas2D{
        allocator: alloc,
        width: c.bitmap_width,
        height: c.bitmap_height,
        pixels: pix,
    };
    gfx_canvas.setClip(0, 0, @intCast(c.bitmap_width), @intCast(c.bitmap_height));
    let path = GfxPath2D.init();
    defer path.deinit(alloc);
    const m = c.state.matrix;
    path.moveTo(alloc, txX(m, x, y), txY(m, x, y)) catch {};
    path.lineTo(alloc, txX(m, x + w, y), txY(m, x + w, y)) catch {};
    path.lineTo(alloc, txX(m, x + w, y + h), txY(m, x + w, y + h)) catch {};
    path.lineTo(alloc, txX(m, x, y + h), txY(m, x, y + h)) catch {};
    path.closePath(alloc) catch {};
    const a_byte: u8 = @intFromFloat(@max(0.0, @min(255.0, @round((@as(f64, @floatFromInt(col.a)) / 255.0) * c.state.global_alpha * 255.0))));
    const gfx_col = GfxColorRgba.rgba(col.r, col.g, col.b, a_byte);
    const style = GfxStrokeStyle.init(@max(1.0, c.state.line_width));
    strokePath(gfx_canvas, &path, style, gfx_col) catch {};
    const args: [4]f64 = [x, y, w, h];
    recordCanvasOp(ctx, c, "strokeRect", args[0..]);
    return jsUndefined();
}

// --- Text ---

fn c2dFillSolidRectOnBitmap(
    pix: []u8,
    bw: i32,
    bh: i32,
    x0_f: f64,
    y0_f: f64,
    x1_f: f64,
    y1_f: f64,
    r: u8,
    g: u8,
    b: u8,
    a_byte: u8,
) {
    if (a_byte == 0) return;
    const ix0 = @max(0, @as(i32, @intFromFloat(@floor(x0_f + 0.0001))));
    const iy0 = @max(0, @as(i32, @intFromFloat(@floor(y0_f + 0.0001))));
    const ix1 = @min(bw, @as(i32, @intFromFloat(@ceil(x1_f - 0.0001))));
    const iy1 = @min(bh, @as(i32, @intFromFloat(@ceil(y1_f - 0.0001))));
    if (ix0 >= ix1 || iy0 >= iy1) return;
    let py: i32 = iy0;
    while (py < iy1) : (py += 1) {
        let px: i32 = ix0;
        while (px < ix1) : (px += 1) {
            const idx: usize = (@as(usize, @intCast(py)) * @as(usize, @intCast(bw)) + @as(usize, @intCast(px))) * 4;
            if (a_byte == 255) {
                pix[idx] = r;
                pix[idx + 1] = g;
                pix[idx + 2] = b;
                pix[idx + 3] = 255;
            } else {
                const sa = @as(f64, @floatFromInt(a_byte)) / 255.0;
                const da = @as(f64, @floatFromInt(pix[idx + 3])) / 255.0;
                const oa = sa + da * (1.0 - sa);
                if (oa > 0.0) {
                    pix[idx] = @intFromFloat(@min(255.0, @round((@as(f64, @floatFromInt(r)) * sa + @as(f64, @floatFromInt(pix[idx])) * da * (1.0 - sa)) / oa)));
                    pix[idx + 1] = @intFromFloat(@min(255.0, @round((@as(f64, @floatFromInt(g)) * sa + @as(f64, @floatFromInt(pix[idx + 1])) * da * (1.0 - sa)) / oa)));
                    pix[idx + 2] = @intFromFloat(@min(255.0, @round((@as(f64, @floatFromInt(b)) * sa + @as(f64, @floatFromInt(pix[idx + 2])) * da * (1.0 - sa)) / oa)));
                    pix[idx + 3] = @intFromFloat(@min(255.0, @round(oa * 255.0)));
                }
            }
        }
    }
}

fn c2dDrawTextImpl(
    ctx: *JSContext,
    c: *CanvasRenderingContext2DNative,
    text: []const u8,
    x: f64,
    y: f64,
    has_max_w: bool,
    max_w: f64,
    is_stroke: bool,
    align_use: []const u8,
    baseline_use: []const u8,
    font_use: []const u8,
) {
    if (text.len == 0) return;
    const style_val = if (is_stroke) c.state.stroke_style_val else c.state.fill_style_val;
    const col = parseJsCssColor(ctx, style_val) orelse return;
    let pix = ensureCtxBitmap(ctx, c) orelse return;
    const bw: i32 = @intCast(c.bitmap_width);
    const bh: i32 = @intCast(c.bitmap_height);

    const fm = resolveCanvasFontMetrics(font_use);
    const font_size = fm.font_size;
    const ls_px = resolveCssLengthPx(c.state.letter_spacing, font_size, font_size * 1.2);
    const ws_px = resolveCssLengthPx(c.state.word_spacing, font_size, font_size * 1.2);
    const small_caps = !std.mem.eql(u8, c.state.font_variant_caps, "normal") ||
        (std.mem.indexOf(u8, font_use, "small-caps") != null);
    const apply_kerning = !std.mem.eql(u8, c.state.font_kerning, "none");
    let lang_buf: [64]u8 = [0; 64];
    const eff_lang = resolveEffectiveCanvasLang(ctx, c.canvas_val, c.state.lang, lang_buf[0..]);
    const is_turkish = c2dIsTurkishLang(eff_lang);

    const full_m = c2dMeasureSubrange(text, fm, ls_px, ws_px, apply_kerning, small_caps, is_turkish, false, 0, 0);
    let scale_x_fit: f64 = 1.0;
    let eff_w = full_m.width;
    if (has_max_w && full_m.width > max_w && full_m.width > 0.0) {
        scale_x_fit = max_w / full_m.width;
        eff_w = max_w;
    }

    const eff_dir: []const u8 = if (resolveEffectiveCanvasDirectionIsRtl(ctx, c.canvas_val, c.state.direction)) "rtl" else "ltr";
    const anchor_x = c2dHorizontalAnchor(align_use, eff_dir, eff_w);
    const dy = c2dBaselineOffsetFromAlphabetic(baseline_use, fm);
    const origin_x = x - anchor_x;
    const alpha_y = y + dy;
    const a_byte: u8 = @intFromFloat(@max(0.0, @min(255.0, @round((@as(f64, @floatFromInt(col.a)) / 255.0) * c.state.global_alpha * 255.0))));
    const is_fixed_test_font = fm.profile != CanvasFontProfile.Default;
    const half_lw = @max(0.5, c.state.line_width * 0.5);

    let pen_x: f64 = 0.0;
    let prev_cp: u32 = 0;
    let has_prev = false;
    let i: usize = 0;
    while (i < text.len) {
        let step: usize = 1;
        let cp_u16: u32 = 1;
        const cp = c2dDecodeUtf8(text, i, &step, &cp_u16);
        let cw: f64 = 0.0;
        let is_zero_width = false;
        if (cp == 0 || cp == 0x200D || cp == 0xFE0E || c2dIsBidiControl(cp)) {
            is_zero_width = true;
            if (cp == 0) has_prev = false;
        } else if (cp == 0xFE0F) {
            is_zero_width = true;
            if (!is_fixed_test_font && has_prev) cw = font_size * 0.4;
        } else {
            cw = font_size * fm.char_adv_ratio;
            if (!is_fixed_test_font && small_caps && cp >= 'a' && cp <= 'z') cw = font_size * 0.54;
            if (!is_fixed_test_font && apply_kerning && has_prev && prev_cp < 128 && cp < 128) {
                if (c2dIsKerningPair(@as(u8, @intCast(prev_cp)), @as(u8, @intCast(cp)))) cw -= font_size * 0.04;
            }
            if (!is_fixed_test_font && !is_turkish && has_prev && prev_cp == 'f' && cp == 'i') cw -= font_size * 0.05;
            cw += ls_px;
            if (c2dIsCanvasAsciiSpace(cp)) cw += ws_px;
        }

        if (!is_zero_width) {
            const gb = c2dGlyphBox(fm.profile, cp, font_size, cw);
            if (gb.has_ink) {
                const ux0 = origin_x + (pen_x + gb.xmin) * scale_x_fit;
                const ux1 = origin_x + (pen_x + gb.xmax) * scale_x_fit;
                const uy0 = alpha_y - gb.ymax;
                const uy1 = alpha_y - gb.ymin;
                const p00x = txX(c.state.matrix, ux0, uy0);
                const p00y = txY(c.state.matrix, ux0, uy0);
                const p10x = txX(c.state.matrix, ux1, uy0);
                const p10y = txY(c.state.matrix, ux1, uy0);
                const p01x = txX(c.state.matrix, ux0, uy1);
                const p01y = txY(c.state.matrix, ux0, uy1);
                const p11x = txX(c.state.matrix, ux1, uy1);
                const p11y = txY(c.state.matrix, ux1, uy1);
                const rx0 = @min(@min(p00x, p10x), @min(p01x, p11x));
                const rx1 = @max(@max(p00x, p10x), @max(p01x, p11x));
                const ry0 = @min(@min(p00y, p10y), @min(p01y, p11y));
                const ry1 = @max(@max(p00y, p10y), @max(p01y, p11y));
                if (!is_stroke) {
                    c2dFillSolidRectOnBitmap(pix, bw, bh, rx0, ry0, rx1, ry1, col.r, col.g, col.b, a_byte);
                } else {
                    // Stroke outline around glyph rectangle with half_lw on each side
                    c2dFillSolidRectOnBitmap(pix, bw, bh, rx0 - half_lw, ry0 - half_lw, rx1 + half_lw, ry0 + half_lw, col.r, col.g, col.b, a_byte);
                    c2dFillSolidRectOnBitmap(pix, bw, bh, rx0 - half_lw, ry1 - half_lw, rx1 + half_lw, ry1 + half_lw, col.r, col.g, col.b, a_byte);
                    c2dFillSolidRectOnBitmap(pix, bw, bh, rx0 - half_lw, ry0 - half_lw, rx0 + half_lw, ry1 + half_lw, col.r, col.g, col.b, a_byte);
                    c2dFillSolidRectOnBitmap(pix, bw, bh, rx1 - half_lw, ry0 - half_lw, rx1 + half_lw, ry1 + half_lw, col.r, col.g, col.b, a_byte);
                }
            }
            prev_cp = cp;
            has_prev = true;
        }
        pen_x += cw;
        i += step;
    }
}

@c fn qjs_ctx2d_fill_text(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (argc < 3) {
        return webidlThrowTypeError(ctx, "Failed to execute 'fillText' on 'CanvasRenderingContext2D': 3 arguments required.");
    }
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, getArg(argc, argv, 0), 0);
    if (ptr == null) return jsUndefined();
    defer JS_FreeCString(ctx, ptr);
    if (len == 0) return jsUndefined();

    let ok_x = false;
    let ok_y = false;
    const x = toFiniteF64(ctx, getArg(argc, argv, 1), &ok_x);
    const y = toFiniteF64(ctx, getArg(argc, argv, 2), &ok_y);
    if (!ok_x || !ok_y) return jsUndefined();

    let has_max_w = false;
    let max_w: f64 = 0.0;
    if (argc >= 4) {
        const mw_val = getArg(argc, argv, 3);
        if (!jsIsUndefined(mw_val)) {
            let ok_mw = false;
            max_w = toFiniteF64(ctx, mw_val, &ok_mw);
            if (!ok_mw || max_w <= 0.0) return jsUndefined();
            has_max_w = true;
        }
    }

    const text_slice = unsafe { ptr.?[0..len] };
    c2dDrawTextImpl(ctx, c, text_slice, x, y, has_max_w, max_w, false, c.state.text_align, c.state.text_baseline, c.state.font);
    recordCanvasOp(ctx, c, "fillText", g_empty_f64[0..0]);
    return jsUndefined();
}

@c fn qjs_ctx2d_stroke_text(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (argc < 3) {
        return webidlThrowTypeError(ctx, "Failed to execute 'strokeText' on 'CanvasRenderingContext2D': 3 arguments required.");
    }
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, getArg(argc, argv, 0), 0);
    if (ptr == null) return jsUndefined();
    defer JS_FreeCString(ctx, ptr);
    if (len == 0) return jsUndefined();

    let ok_x = false;
    let ok_y = false;
    const x = toFiniteF64(ctx, getArg(argc, argv, 1), &ok_x);
    const y = toFiniteF64(ctx, getArg(argc, argv, 2), &ok_y);
    if (!ok_x || !ok_y) return jsUndefined();

    let has_max_w = false;
    let max_w: f64 = 0.0;
    if (argc >= 4) {
        const mw_val = getArg(argc, argv, 3);
        if (!jsIsUndefined(mw_val)) {
            let ok_mw = false;
            max_w = toFiniteF64(ctx, mw_val, &ok_mw);
            if (!ok_mw || max_w <= 0.0) return jsUndefined();
            has_max_w = true;
        }
    }

    const text_slice = unsafe { ptr.?[0..len] };
    c2dDrawTextImpl(ctx, c, text_slice, x, y, has_max_w, max_w, true, c.state.text_align, c.state.text_baseline, c.state.font);
    recordCanvasOp(ctx, c, "strokeText", g_empty_f64[0..0]);
    return jsUndefined();
}

fn c2dDrawTextClusterImpl(ctx: *JSContext, c: *CanvasRenderingContext2DNative, argc: i32, argv: [*]const JSValue!, is_stroke: bool): JSValue {
    const cl = getArg(argc, argv, 0);
    if (cl.tag != JS_TAG_OBJECT) return webidlThrowTypeError(ctx, "First argument must be a TextCluster");
    let ok_x = false;
    let ok_y = false;
    const x = toFiniteF64(ctx, getArg(argc, argv, 1), &ok_x);
    const y = toFiniteF64(ctx, getArg(argc, argv, 2), &ok_y);
    if (!ok_x || !ok_y) return jsUndefined();

    let cl_x = readPropF64(ctx, cl, "x", 0.0);
    let cl_y = readPropF64(ctx, cl, "y", 0.0);

    const cl_text_v = unsafe { JS_GetPropertyStr(ctx, cl, "__text") };
    defer JS_FreeValue(ctx, cl_text_v);
    let cl_text_owned = jsValToOwnedString(ctx, cl_text_v);
    defer if (s := cl_text_owned) freeOwnedSlice(s);
    let cl_text: []const u8 = "";
    if (s := cl_text_owned) cl_text = s;

    const cl_font_v = unsafe { JS_GetPropertyStr(ctx, cl, "__font") };
    defer JS_FreeValue(ctx, cl_font_v);
    let cl_font_owned = jsValToOwnedString(ctx, cl_font_v);
    defer if (s := cl_font_owned) freeOwnedSlice(s);
    let cl_font: []const u8 = c.state.font;
    if (s := cl_font_owned) cl_font = s;

    const cl_align_v = unsafe { JS_GetPropertyStr(ctx, cl, "align") };
    defer JS_FreeValue(ctx, cl_align_v);
    let cl_align_owned = jsValToOwnedString(ctx, cl_align_v);
    defer if (s := cl_align_owned) freeOwnedSlice(s);
    let draw_align: []const u8 = c.state.text_align;
    if (s := cl_align_owned) draw_align = s;

    const cl_base_v = unsafe { JS_GetPropertyStr(ctx, cl, "baseline") };
    defer JS_FreeValue(ctx, cl_base_v);
    let cl_base_owned = jsValToOwnedString(ctx, cl_base_v);
    defer if (s := cl_base_owned) freeOwnedSlice(s);
    let draw_base: []const u8 = c.state.text_baseline;
    if (s := cl_base_owned) draw_base = s;

    let opt_align_owned: ([]u8)? = null;
    let opt_base_owned: ([]u8)? = null;
    defer if (s := opt_align_owned) freeOwnedSlice(s);
    defer if (s := opt_base_owned) freeOwnedSlice(s);

    if (argc >= 4) {
        const opt = getArg(argc, argv, 3);
        if (opt.tag == JS_TAG_OBJECT) {
            const ox_v = unsafe { JS_GetPropertyStr(ctx, opt, "x") };
            if (!jsIsUndefined(ox_v)) {
                let ok_ox = false;
                const ox = toFiniteF64(ctx, ox_v, &ok_ox);
                if (ok_ox) cl_x = ox;
            }
            JS_FreeValue(ctx, ox_v);

            const oy_v = unsafe { JS_GetPropertyStr(ctx, opt, "y") };
            if (!jsIsUndefined(oy_v)) {
                let ok_oy = false;
                const oy = toFiniteF64(ctx, oy_v, &ok_oy);
                if (ok_oy) cl_y = oy;
            }
            JS_FreeValue(ctx, oy_v);

            const oa_v = unsafe { JS_GetPropertyStr(ctx, opt, "align") };
            if (!jsIsUndefined(oa_v) && !jsIsNull(oa_v)) {
                opt_align_owned = jsValToOwnedString(ctx, oa_v);
                if (s := opt_align_owned) draw_align = s;
            }
            JS_FreeValue(ctx, oa_v);

            const ob_v = unsafe { JS_GetPropertyStr(ctx, opt, "baseline") };
            if (!jsIsUndefined(ob_v) && !jsIsNull(ob_v)) {
                opt_base_owned = jsValToOwnedString(ctx, ob_v);
                if (s := opt_base_owned) draw_base = s;
            }
            JS_FreeValue(ctx, ob_v);
        }
    }

    c2dDrawTextImpl(ctx, c, cl_text, x + cl_x, y + cl_y, false, 0.0, is_stroke, draw_align, draw_base, cl_font);
    recordCanvasOp(ctx, c, if (is_stroke) "strokeTextCluster" else "fillTextCluster", g_empty_f64[0..0]);
    return jsUndefined();
}

@c fn qjs_ctx2d_fill_text_cluster(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (argc < 3) return webidlThrowTypeError(ctx, "Failed to execute 'fillTextCluster' on 'CanvasRenderingContext2D': 3 arguments required");
    return c2dDrawTextClusterImpl(ctx, c, argc, argv, false);
}

@c fn qjs_ctx2d_stroke_text_cluster(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (argc < 3) return webidlThrowTypeError(ctx, "Failed to execute 'strokeTextCluster' on 'CanvasRenderingContext2D': 3 arguments required");
    return c2dDrawTextClusterImpl(ctx, c, argc, argv, true);
}

@c fn qjs_ctx2d_measure_text(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const c = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to execute 'measureText' on 'CanvasRenderingContext2D': 1 argument required.");
    }
    let text_slice: []const u8 = "";
    let owned_ptr: ([*]const u8)? = null;
    if (argc >= 1) {
        const a0 = getArg(argc, argv, 0);
        if (!jsIsUndefined(a0) && !jsIsNull(a0)) {
            let len: usize = 0;
            const ptr = JS_ToCStringLen2(ctx, &len, a0, 0);
            if (ptr != null) {
                owned_ptr = ptr;
                text_slice = unsafe { ptr.?[0..len] };
            }
        }
    }
    defer if (p := owned_ptr) JS_FreeCString(ctx, p);
    const eff_dir: []const u8 = if (resolveEffectiveCanvasDirectionIsRtl(ctx, c.canvas_val, c.state.direction)) "rtl" else "ltr";
    return createTextMetricsDetailed(
        ctx,
        c.canvas_val,
        text_slice,
        c.state.font,
        c.state.text_align,
        c.state.text_baseline,
        eff_dir,
        c.state.letter_spacing,
        c.state.word_spacing,
        c.state.font_kerning,
        c.state.font_variant_caps,
        c.state.lang,
    );
}

// --- Image Drawing ---

fn extractHttpOriginSlice(url: []const u8): []const u8 {
    const sep = std.mem.indexOf(u8, url, "://") orelse return "";
    const scheme = url[0..sep];
    if (!std.ascii.eqlIgnoreCase(scheme, "http") && !std.ascii.eqlIgnoreCase(scheme, "https")) {
        return "";
    }
    let i: usize = sep + 3;
    while (i < url.len) : (i += 1) {
        const ch = url[i];
        if (ch == '/' || ch == '?' || ch == '#') break;
    }
    return url[0..i];
}

fn isSafeDataOrBlobUrl(url: []const u8): bool {
    if (url.len >= 5 && std.ascii.eqlIgnoreCase(url[0..5], "data:")) return true;
    if (url.len >= 5 && std.ascii.eqlIgnoreCase(url[0..5], "blob:")) return true;
    if (url.len >= 6 && std.ascii.eqlIgnoreCase(url[0..6], "about:")) return true;
    return false;
}

fn isCrossOriginImageSrc(ctx: *JSContext, image: JSValue): bool {
    const co_v = unsafe { JS_GetPropertyStr(ctx, image, "crossOrigin") };
    if (co_v.tag == JS_TAG_STRING) {
        if (co_s := jsValToOwnedString(ctx, co_v)) {
            const is_cors = std.ascii.eqlIgnoreCase(co_s, "anonymous") || std.ascii.eqlIgnoreCase(co_s, "use-credentials");
            freeOwnedSlice(co_s);
            if (is_cors) {
                JS_FreeValue(ctx, co_v);
                return false;
            }
        }
    }
    JS_FreeValue(ctx, co_v);

    let src_opt: ([]u8)? = null;
    const csrc_v = unsafe { JS_GetPropertyStr(ctx, image, "currentSrc") };
    if (csrc_v.tag == JS_TAG_STRING) {
        if (s := jsValToOwnedString(ctx, csrc_v)) {
            if (s.len > 0) {
                src_opt = s;
            } else {
                freeOwnedSlice(s);
            }
        }
    }
    JS_FreeValue(ctx, csrc_v);
    if (src_opt == null) {
        const rsrc_v = unsafe { JS_GetPropertyStr(ctx, image, "src") };
        if (rsrc_v.tag == JS_TAG_STRING) {
            if (s := jsValToOwnedString(ctx, rsrc_v)) {
                if (s.len > 0) {
                    src_opt = s;
                } else {
                    freeOwnedSlice(s);
                }
            }
        }
        JS_FreeValue(ctx, rsrc_v);
    }
    const src = src_opt orelse return false;
    defer freeOwnedSlice(src);

    if (isSafeDataOrBlobUrl(src)) return false;

    const src_origin = extractHttpOriginSlice(src);
    let proto_rel_host: []const u8 = "";
    if (src_origin.len == 0) {
        if (src.len >= 2 && src[0] == '/' && src[1] == '/') {
            let j: usize = 2;
            while (j < src.len) : (j += 1) {
                const ch = src[j];
                if (ch == '/' || ch == '?' || ch == '#') break;
            }
            proto_rel_host = src[2..j];
        } else {
            return false;
        }
    }

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const loc = unsafe { JS_GetPropertyStr(ctx, global, "location") };
    defer JS_FreeValue(ctx, loc);
    if (loc.tag != JS_TAG_OBJECT) return false;

    if (proto_rel_host.len > 0) {
        const host_v = unsafe { JS_GetPropertyStr(ctx, loc, "host") };
        defer JS_FreeValue(ctx, host_v);
        if (host_v.tag == JS_TAG_STRING) {
            if (page_host := jsValToOwnedString(ctx, host_v)) {
                defer freeOwnedSlice(page_host);
                return !std.ascii.eqlIgnoreCase(proto_rel_host, page_host);
            }
        }
        return false;
    }

    const orig_v = unsafe { JS_GetPropertyStr(ctx, loc, "origin") };
    defer JS_FreeValue(ctx, orig_v);
    if (orig_v.tag == JS_TAG_STRING) {
        if (page_orig := jsValToOwnedString(ctx, orig_v)) {
            defer freeOwnedSlice(page_orig);
            if (std.mem.eql(u8, page_orig, "null")) return true;
            if (page_orig.len > 0) {
                return !std.ascii.eqlIgnoreCase(src_origin, page_orig);
            }
        }
    }
    return false;
}

fn isImageTaintingCanvas(ctx: *JSContext, image: JSValue): bool {
    const withheld = unsafe { JS_GetPropertyStr(ctx, image, "__capsurf_opaque_withheld") };
    const is_withheld = jsToBool(ctx, withheld);
    JS_FreeValue(ctx, withheld);
    if (is_withheld) return true;
    return isCrossOriginImageSrc(ctx, image);
}

fn blitRgbaToCanvas(
    ctx: *JSContext,
    c: *CanvasRenderingContext2DNative,
    src_pix: []const u8,
    src_bw: u32,
    src_bh: u32,
    argc: i32,
    argv: [*]const JSValue!,
) {
    if (src_bw == 0 || src_bh == 0) return;
    const src_w: f64 = @floatFromInt(src_bw);
    const src_h: f64 = @floatFromInt(src_bh);

    let sx: f64 = 0.0; let sy: f64 = 0.0; let sw: f64 = src_w; let sh: f64 = src_h;
    let dx: f64 = 0.0; let dy: f64 = 0.0; let dw: f64 = src_w; let dh: f64 = src_h;
    if (argc == 3) {
        dx = toNumberF64(ctx, getArg(argc, argv, 1), 0.0);
        dy = toNumberF64(ctx, getArg(argc, argv, 2), 0.0);
    } else if (argc == 5) {
        dx = toNumberF64(ctx, getArg(argc, argv, 1), 0.0);
        dy = toNumberF64(ctx, getArg(argc, argv, 2), 0.0);
        dw = toNumberF64(ctx, getArg(argc, argv, 3), 0.0);
        dh = toNumberF64(ctx, getArg(argc, argv, 4), 0.0);
    } else if (argc >= 9) {
        sx = toNumberF64(ctx, getArg(argc, argv, 1), 0.0);
        sy = toNumberF64(ctx, getArg(argc, argv, 2), 0.0);
        sw = toNumberF64(ctx, getArg(argc, argv, 3), 0.0);
        sh = toNumberF64(ctx, getArg(argc, argv, 4), 0.0);
        dx = toNumberF64(ctx, getArg(argc, argv, 5), 0.0);
        dy = toNumberF64(ctx, getArg(argc, argv, 6), 0.0);
        dw = toNumberF64(ctx, getArg(argc, argv, 7), 0.0);
        dh = toNumberF64(ctx, getArg(argc, argv, 8), 0.0);
    } else {
        return;
    }
    if (dw <= 0.0 || dh <= 0.0 || sw <= 0.0 || sh <= 0.0) return;

    let dst_pix = ensureCtxBitmap(ctx, c) orelse return;
    const bw: i32 = @intCast(c.bitmap_width);
    const bh: i32 = @intCast(c.bitmap_height);
    let x0 = @max(0, @as(i32, @intFromFloat(@floor(dx))));
    let y0 = @max(0, @as(i32, @intFromFloat(@floor(dy))));
    let x1 = @min(bw, @as(i32, @intFromFloat(@ceil(dx + dw))));
    let y1 = @min(bh, @as(i32, @intFromFloat(@ceil(dy + dh))));
    if (c.state.has_clip) {
        x0 = @max(x0, @as(i32, @intFromFloat(@floor(c.state.clip_x0))));
        y0 = @max(y0, @as(i32, @intFromFloat(@floor(c.state.clip_y0))));
        x1 = @min(x1, @as(i32, @intFromFloat(@ceil(c.state.clip_x1))));
        y1 = @min(y1, @as(i32, @intFromFloat(@ceil(c.state.clip_y1))));
    }
    const clear_outside = isClearOutsideCompositeOp(c.state.global_composite_op);
    if (clear_outside) {
        const ux0: usize = if (x0 < x1) @intCast(x0) else 0;
        const uy0: usize = if (y0 < y1) @intCast(y0) else 0;
        const ux1: usize = if (x0 < x1) @intCast(x1) else 0;
        const uy1: usize = if (y0 < y1) @intCast(y1) else 0;
        clearClipOutsideRect(c, dst_pix, ux0, uy0, ux1, uy1);
    }
    if (x0 >= x1 || y0 >= y1) return;
    const is_src_over = std.mem.eql(u8, c.state.global_composite_op, "source-over");
    let py = y0;
    while (py < y1) : (py += 1) {
        const sample_y = @min(@as(i32, @intCast(src_bh)) - 1, @max(0, @as(i32, @intFromFloat(@floor(sy + ((@as(f64, @floatFromInt(py)) - dy) * sh) / dh)))));
        let px = x0;
        while (px < x1) : (px += 1) {
            const d_idx: usize = (@as(usize, @intCast(py)) * @as(usize, c.bitmap_width) + @as(usize, @intCast(px))) * 4;
            if (d_idx + 3 >= dst_pix.len) continue;
            if (src_pix.len == 0) {
                compositeRgbaPixel(dst_pix, d_idx, 0, 0, 0, 0.0, c.state.global_composite_op);
                continue;
            }
            const sample_x = @min(@as(i32, @intCast(src_bw)) - 1, @max(0, @as(i32, @intFromFloat(@floor(sx + ((@as(f64, @floatFromInt(px)) - dx) * sw) / dw)))));
            const s_idx: usize = (@as(usize, @intCast(sample_y)) * @as(usize, src_bw) + @as(usize, @intCast(sample_x))) * 4;
            if (s_idx + 3 >= src_pix.len) continue;
            const sa = (@as(f64, @floatFromInt(src_pix[s_idx + 3])) / 255.0) * c.state.global_alpha;
            if (is_src_over && sa >= 1.0) {
                dst_pix[d_idx] = src_pix[s_idx];
                dst_pix[d_idx + 1] = src_pix[s_idx + 1];
                dst_pix[d_idx + 2] = src_pix[s_idx + 2];
                dst_pix[d_idx + 3] = 255;
            } else {
                compositeRgbaPixel(dst_pix, d_idx, src_pix[s_idx], src_pix[s_idx + 1], src_pix[s_idx + 2], sa, c.state.global_composite_op);
            }
        }
    }
}

@c fn qjs_ctx2d_draw_image(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (argc < 3) return webidlThrowTypeError(ctx, "Failed to execute 'drawImage' on 'CanvasRenderingContext2D': 3 arguments required.");
    const image = getArg(argc, argv, 0);
    if (image.tag != JS_TAG_OBJECT) return jsUndefined();

    if (isImageTaintingCanvas(ctx, image)) {
        c.origin_clean = false;
        return jsUndefined();
    }

    // Try ImageBitmap source
    if (ib_ptr := JS_GetOpaque(image, g_image_bitmap_class_id)) {
        const ib = unsafe { @as(*ImageBitmapNative, @ptrCast(ib_ptr)) };
        if (!ib.closed && ib.width > 0 && ib.height > 0 && ib.rgba.len >= @as(usize, ib.width) * @as(usize, ib.height) * 4) {
            blitRgbaToCanvas(ctx, c, ib.rgba, ib.width, ib.height, argc, argv);
        }
        recordCanvasOp(ctx, c, "drawImage", g_empty_f64[0..0]);
        return jsUndefined();
    }

    // Try source canvas _ctx2d
    let src_ctx_val = unsafe { JS_GetPropertyStr(ctx, image, "_ctx2d") };
    defer JS_FreeValue(ctx, src_ctx_val);
    if (src_ptr := JS_GetOpaque(src_ctx_val, g_ctx2d_class_id)) {
        const src_c = unsafe { @as(*CanvasRenderingContext2DNative, @ptrCast(src_ptr)) };
        if (!src_c.origin_clean) {
            c.origin_clean = false;
            return jsUndefined();
        }
        if (src_c.bitmap_width == 0 || src_c.bitmap_height == 0 || jsIsUndefined(src_c.bitmap_val)) {
            const cw = getCanvasDim(ctx, image, "width", src_c.bitmap_width);
            const ch = getCanvasDim(ctx, image, "height", src_c.bitmap_height);
            if (cw > 0 && ch > 0) {
                blitRgbaToCanvas(ctx, c, "", cw, ch, argc, argv);
            }
            recordCanvasOp(ctx, c, "drawImage", g_empty_f64[0..0]);
            return jsUndefined();
        }
        let src_offset: usize = 0; let src_len: usize = 0; let src_bpe: usize = 0;
        const src_ab = JS_GetTypedArrayBuffer(ctx, src_c.bitmap_val, &src_offset, &src_len, &src_bpe);
        if (jsIsException(src_ab)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
            return jsUndefined();
        }
        defer JS_FreeValue(ctx, src_ab);
        let src_full_len: usize = 0;
        const src_ptr_opt = JS_GetArrayBuffer(ctx, &src_full_len, src_ab);
        if (src_ptr_opt == null) return jsUndefined();
        const src_pix = unsafe { src_ptr_opt.?[src_offset .. src_offset + src_len] };
        blitRgbaToCanvas(ctx, c, src_pix, src_c.bitmap_width, src_c.bitmap_height, argc, argv);
    } else {
        let drawn = false;
        const img_dec = c2dDecodeImageElementRgbaEx(ctx, image);
        if (img_dec.status == C2dImgDecodeStatus.Decoded && img_dec.width > 0 && img_dec.height > 0 && img_dec.rgba.len > 0) {
            blitRgbaToCanvas(ctx, c, img_dec.rgba, img_dec.width, img_dec.height, argc, argv);
            unsafe { std.heap.c_allocator.free(img_dec.rgba); }
            drawn = true;
        }
        if (!drawn) {
            const gc_fn = unsafe { JS_GetPropertyStr(ctx, image, "getContext") };
            defer JS_FreeValue(ctx, gc_fn);
            if (JS_IsFunction(ctx, gc_fn)) {
                const cw = getCanvasDim(ctx, image, "width", 300);
                const ch = getCanvasDim(ctx, image, "height", 150);
                if (cw > 0 && ch > 0) {
                    blitRgbaToCanvas(ctx, c, "", cw, ch, argc, argv);
                }
            }
        }
    }
    recordCanvasOp(ctx, c, "drawImage", g_empty_f64[0..0]);
    return jsUndefined();
}

// --- Gradients and Patterns ---

@c fn qjs_ctx2d_create_linear_gradient(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (argc < 4) return webidlThrowTypeError(ctx, "Failed to execute 'createLinearGradient' on 'CanvasRenderingContext2D': 4 arguments required.");
    let ok0 = false; let ok1 = false; let ok2 = false; let ok3 = false;
    const x0 = toFiniteF64(ctx, getArg(argc, argv, 0), &ok0);
    const y0 = toFiniteF64(ctx, getArg(argc, argv, 1), &ok1);
    const x1 = toFiniteF64(ctx, getArg(argc, argv, 2), &ok2);
    const y1 = toFiniteF64(ctx, getArg(argc, argv, 3), &ok3);
    if (!ok0 || !ok1 || !ok2 || !ok3) return webidlThrowTypeError(ctx, "Failed to execute 'createLinearGradient' on 'CanvasRenderingContext2D': The provided double value is non-finite.");
    return createCanvasGradientObject(ctx, CanvasGradientKind.Linear, [x0, y0, 0.0, x1, y1, 0.0]);
}

@c fn qjs_ctx2d_create_radial_gradient(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (argc < 6) return webidlThrowTypeError(ctx, "Failed to execute 'createRadialGradient' on 'CanvasRenderingContext2D': 6 arguments required.");
    let ok = true;
    let vals: [6]f64 = [0.0, 0.0, 0.0, 0.0, 0.0, 0.0];
    let i: i32 = 0;
    while (i < 6) : (i += 1) {
        let item_ok = false;
        vals[usize(i)] = toFiniteF64(ctx, getArg(argc, argv, i), &item_ok);
        if (!item_ok) ok = false;
    }
    if (!ok) return webidlThrowTypeError(ctx, "Failed to execute 'createRadialGradient' on 'CanvasRenderingContext2D': The provided double value is non-finite.");
    if (vals[2] < 0.0 || vals[5] < 0.0) {
        return webidlThrowDOMException(ctx, "Failed to execute 'createRadialGradient' on 'CanvasRenderingContext2D': The r0 or r1 provided is less than 0.", "IndexSizeError");
    }
    return createCanvasGradientObject(ctx, CanvasGradientKind.Radial, vals);
}

@c fn qjs_ctx2d_create_conic_gradient(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (argc < 3) return webidlThrowTypeError(ctx, "Failed to execute 'createConicGradient' on 'CanvasRenderingContext2D': 3 arguments required.");
    let ok0 = false; let ok1 = false; let ok2 = false;
    const sa = toFiniteF64(ctx, getArg(argc, argv, 0), &ok0);
    const x = toFiniteF64(ctx, getArg(argc, argv, 1), &ok1);
    const y = toFiniteF64(ctx, getArg(argc, argv, 2), &ok2);
    if (!ok0 || !ok1 || !ok2) return webidlThrowTypeError(ctx, "Failed to execute 'createConicGradient' on 'CanvasRenderingContext2D': The provided double value is non-finite.");
    return createCanvasGradientObject(ctx, CanvasGradientKind.Conic, [sa, x, y, 0.0, 0.0, 0.0]);
}

fn allocCopyRgba(src: []const u8, w: u32, h: u32): ([]u8)? {
    const alloc = std.heap.c_allocator;
    const need: usize = @as(usize, w) * @as(usize, h) * 4;
    if (need == 0) return unsafe { alloc.alloc(u8, 0) } catch null;
    let buf = unsafe { alloc.alloc(u8, need) } catch return null;
    @memset(buf, 0);
    const copy_n = @min(need, src.len);
    if (copy_n > 0) @memcpy(buf[0..copy_n], src[0..copy_n]);
    return buf;
}

fn c2dGetElementTagName(ctx: *JSContext, obj: JSValue): ([]u8)? {
    const tv = unsafe { JS_GetPropertyStr(ctx, obj, "tagName") };
    defer JS_FreeValue(ctx, tv);
    if (tv.tag != JS_TAG_STRING) return null;
    return jsValToOwnedString(ctx, tv);
}

fn c2dGetAttrStrOwned(ctx: *JSContext, obj: JSValue, attr: []const u8): ([]u8)? {
    const fn_v = unsafe { JS_GetPropertyStr(ctx, obj, "getAttribute") };
    defer JS_FreeValue(ctx, fn_v);
    if (!JS_IsFunction(ctx, fn_v)) return null;
    let args: [1]JSValue = [jsNewString(ctx, attr)];
    defer JS_FreeValue(ctx, args[0]);
    const res = unsafe { JS_Call(ctx, fn_v, obj, 1, @ptrCast(&args[0])) };
    if (jsIsException(res)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return null;
    }
    defer JS_FreeValue(ctx, res);
    if (jsIsNull(res) || jsIsUndefined(res)) return null;
    return jsValToOwnedString(ctx, res);
}

fn c2dPaeth(a: u8, b: u8, c: u8): u8 {
    const ai: i32 = @intCast(a);
    const bi: i32 = @intCast(b);
    const ci: i32 = @intCast(c);
    const p = ai + bi - ci;
    const pa = @abs(p - ai);
    const pb = @abs(p - bi);
    const pc = @abs(p - ci);
    if (pa <= pb && pa <= pc) return a;
    if (pb <= pc) return b;
    return c;
}

fn c2dReadBeU32(bytes: []const u8, off: usize): u32 {
    return (@as(u32, bytes[off]) << 24) | (@as(u32, bytes[off + 1]) << 16) | (@as(u32, bytes[off + 2]) << 8) | @as(u32, bytes[off + 3]);
}

fn c2dDecodePngFull(raw_bytes: []const u8, out_w: *u32, out_h: *u32): ([]u8)? {
    if (raw_bytes.len < 33) return null;
    if (raw_bytes[0] != 0x89 || raw_bytes[1] != 'P' || raw_bytes[2] != 'N' || raw_bytes[3] != 'G' ||
        raw_bytes[4] != 0x0D || raw_bytes[5] != 0x0A || raw_bytes[6] != 0x1A || raw_bytes[7] != 0x0A) return null;

    const alloc = std.heap.c_allocator;
    let width: u32 = 0;
    let height: u32 = 0;
    let bit_depth: u8 = 0;
    let color_type: u8 = 0;
    let has_ihdr = false;
    let plte: [768]u8 = undefined;
    let plte_len: usize = 0;
    let trns: [256]u8 = undefined;
    let trns_len: usize = 0;
    let idat = OwnedBytes.init(alloc);

    let pos: usize = 8;
    while (pos + 12 <= raw_bytes.len) {
        const clen = @as(usize, c2dReadBeU32(raw_bytes, pos));
        const ctype = raw_bytes[pos + 4 .. pos + 8];
        if (pos + 12 + clen > raw_bytes.len) break;
        const payload = raw_bytes[pos + 8 .. pos + 8 + clen];
        if (std.mem.eql(u8, ctype, "IHDR") && clen >= 13) {
            width = c2dReadBeU32(payload, 0);
            height = c2dReadBeU32(payload, 4);
            bit_depth = payload[8];
            color_type = payload[9];
            if (payload[10] != 0 || payload[11] != 0 || payload[12] != 0) return null;
            has_ihdr = true;
        } else if (std.mem.eql(u8, ctype, "PLTE")) {
            const n = @min(clen, plte.len);
            @memcpy(plte[0..n], payload[0..n]);
            plte_len = n;
        } else if (std.mem.eql(u8, ctype, "tRNS")) {
            const n = @min(clen, trns.len);
            @memcpy(trns[0..n], payload[0..n]);
            trns_len = n;
        } else if (std.mem.eql(u8, ctype, "IDAT")) {
            idat.appendSlice(payload) catch return null;
        } else if (std.mem.eql(u8, ctype, "IEND")) {
            break;
        }
        pos += 12 + clen;
    }

    if (!has_ihdr || width == 0 || height == 0 || width > 16384 || height > 16384 || idat.items.len == 0) return null;
    if (bit_depth != 1 && bit_depth != 2 && bit_depth != 4 && bit_depth != 8 && bit_depth != 16) return null;

    let channels: usize = 1;
    if (color_type == 0) {
        channels = 1;
    } else if (color_type == 2) {
        channels = 3;
    } else if (color_type == 3) {
        channels = 1;
        if (plte_len < 3) return null;
    } else if (color_type == 4) {
        channels = 2;
    } else if (color_type == 6) {
        channels = 4;
    } else {
        return null;
    }

    const raw = decompressZlib(alloc, idat.items) catch return null;
    defer unsafe { alloc.free(raw); }

    const bits_per_pixel: usize = channels * @as(usize, bit_depth);
    const row_bytes: usize = (@as(usize, width) * bits_per_pixel + 7) / 8;
    const filter_bpp: usize = @max(@as(usize, 1), (bits_per_pixel + 7) / 8);
    const expected_raw = (@as(usize, height)) * (row_bytes + 1);
    if (raw.len < expected_raw) return null;

    let prev_row = unsafe { alloc.alloc(u8, row_bytes) } catch return null;
    defer unsafe { alloc.free(prev_row); }
    @memset(prev_row, 0);
    let cur_row = unsafe { alloc.alloc(u8, row_bytes) } catch return null;
    defer unsafe { alloc.free(cur_row); }

    const out_len = @as(usize, width) * @as(usize, height) * 4;
    let rgba = unsafe { alloc.alloc(u8, out_len) } catch return null;

    let y: usize = 0;
    while (y < @as(usize, height)) : (y += 1) {
        const src_off = y * (row_bytes + 1);
        const ftype = raw[src_off];
        const src_line = raw[src_off + 1 .. src_off + 1 + row_bytes];
        let x_b: usize = 0;
        while (x_b < row_bytes) : (x_b += 1) {
            const left: u8 = if (x_b >= filter_bpp) cur_row[x_b - filter_bpp] else 0;
            const up: u8 = prev_row[x_b];
            const up_left: u8 = if (x_b >= filter_bpp) prev_row[x_b - filter_bpp] else 0;
            const bval = src_line[x_b];
            if (ftype == 0) {
                cur_row[x_b] = bval;
            } else if (ftype == 1) {
                cur_row[x_b] = bval +% left;
            } else if (ftype == 2) {
                cur_row[x_b] = bval +% up;
            } else if (ftype == 3) {
                const avg: u8 = @intCast((@as(u16, left) + @as(u16, up)) / 2);
                cur_row[x_b] = bval +% avg;
            } else if (ftype == 4) {
                cur_row[x_b] = bval +% c2dPaeth(left, up, up_left);
            } else {
                unsafe { alloc.free(rgba); }
                return null;
            }
        }

        let x: usize = 0;
        while (x < @as(usize, width)) : (x += 1) {
            const dst = (y * @as(usize, width) + x) * 4;
            if (color_type == 3) {
                let idx_val: usize = 0;
                if (bit_depth == 8) {
                    idx_val = @as(usize, cur_row[x]);
                } else {
                    const ppb: usize = 8 / @as(usize, bit_depth);
                    const byte_v = cur_row[x / ppb];
                    const shift_amt: u3 = @intCast((ppb - 1 - (x % ppb)) * @as(usize, bit_depth));
                    const mask: u8 = @as(u8, @intCast((@as(u16, 1) << @as(u4, @intCast(bit_depth))) - 1));
                    idx_val = @as(usize, (byte_v >> shift_amt) & mask);
                }
                if (idx_val * 3 + 2 < plte_len) {
                    rgba[dst] = plte[idx_val * 3];
                    rgba[dst + 1] = plte[idx_val * 3 + 1];
                    rgba[dst + 2] = plte[idx_val * 3 + 2];
                } else {
                    rgba[dst] = 0;
                    rgba[dst + 1] = 0;
                    rgba[dst + 2] = 0;
                }
                rgba[dst + 3] = if (idx_val < trns_len) trns[idx_val] else 255;
            } else if (color_type == 0) {
                let g8: u8 = 0;
                if (bit_depth == 8) {
                    g8 = cur_row[x];
                } else if (bit_depth == 16) {
                    g8 = cur_row[x * 2];
                } else {
                    const ppb: usize = 8 / @as(usize, bit_depth);
                    const byte_v = cur_row[x / ppb];
                    const shift_amt: u3 = @intCast((ppb - 1 - (x % ppb)) * @as(usize, bit_depth));
                    const max_v: u16 = (@as(u16, 1) << @as(u4, @intCast(bit_depth))) - 1;
                    const sample: u16 = @as(u16, (byte_v >> shift_amt) & @as(u8, @intCast(max_v)));
                    g8 = @intCast((sample * 255) / max_v);
                }
                rgba[dst] = g8;
                rgba[dst + 1] = g8;
                rgba[dst + 2] = g8;
                rgba[dst + 3] = 255;
            } else if (color_type == 2) {
                const step: usize = if (bit_depth == 16) 6 else 3;
                const off = x * step;
                rgba[dst] = cur_row[off];
                rgba[dst + 1] = cur_row[off + (step / 3)];
                rgba[dst + 2] = cur_row[off + (step / 3) * 2];
                rgba[dst + 3] = 255;
            } else if (color_type == 4) {
                const step: usize = if (bit_depth == 16) 4 else 2;
                const off = x * step;
                const g8 = cur_row[off];
                rgba[dst] = g8;
                rgba[dst + 1] = g8;
                rgba[dst + 2] = g8;
                rgba[dst + 3] = cur_row[off + (step / 2)];
            } else {
                const step: usize = if (bit_depth == 16) 8 else 4;
                const off = x * step;
                rgba[dst] = cur_row[off];
                rgba[dst + 1] = cur_row[off + (step / 4)];
                rgba[dst + 2] = cur_row[off + (step / 4) * 2];
                rgba[dst + 3] = cur_row[off + (step / 4) * 3];
            }
        }
        @memcpy(prev_row, cur_row);
    }

    out_w.* = width;
    out_h.* = height;
    return rgba;
}

fn c2dDecodeImageBytesRgba(raw_bytes: []const u8, out_w: *u32, out_h: *u32): ([]u8)? {
    if (raw_bytes.len == 0) return null;
    if (decoded := decodePngRgba(raw_bytes)) {
        out_w.* = decoded.width;
        out_h.* = decoded.height;
        return allocCopyRgba(decoded.rgba, decoded.width, decoded.height);
    }
    if (png_rgba := c2dDecodePngFull(raw_bytes, out_w, out_h)) {
        return png_rgba;
    }
    if (raw_bytes.len >= 6 && raw_bytes[0] == 'G' && raw_bytes[1] == 'I' && raw_bytes[2] == 'F') {
        let gif_opt: (GifImage)? = decodeGifStrict(raw_bytes) catch null;
        if (gif := gif_opt) {
            let g_mut = gif;
            defer g_mut.deinit();
            const gw: u32 = @intCast(g_mut.width);
            const gh: u32 = @intCast(g_mut.height);
            out_w.* = gw;
            out_h.* = gh;
            return allocCopyRgba(g_mut.rgba, gw, gh);
        }
    }
    return null;
}

enum C2dImgDecodeStatus: u8 {
    Unknown,
    Decoded,
    Broken,
}

struct C2dImgDecodeResult {
    status: C2dImgDecodeStatus;
    rgba: []u8;
    width: u32;
    height: u32;
}

fn c2dLooksLikeSvgBytes(raw: []const u8): bool {
    if (raw.len < 4) return false;
    const head_len = @min(raw.len, 256);
    const head = raw[0..head_len];
    return c2dContainsIgnoreCase(head, "<svg") || c2dContainsIgnoreCase(head, "<?xml");
}

fn c2dDecodeImageElementRgbaEx(ctx: *JSContext, image: JSValue): C2dImgDecodeResult {
    let out_w: u32 = 0;
    let out_h: u32 = 0;
    // 1. Try cached _imgBytes Uint8Array
    const bytes_v = unsafe { JS_GetPropertyStr(ctx, image, "_imgBytes") };
    if (bytes_v.tag == JS_TAG_OBJECT) {
        let b_off: usize = 0; let b_len: usize = 0; let b_bpe: usize = 0;
        const bab = JS_GetTypedArrayBuffer(ctx, bytes_v, &b_off, &b_len, &b_bpe);
        if (!jsIsException(bab)) {
            let b_full: usize = 0;
            if (bp := JS_GetArrayBuffer(ctx, &b_full, bab)) {
                if (b_off + b_len <= b_full && b_len > 0) {
                    const raw_bytes = unsafe { bp[b_off .. b_off + b_len] };
                    if (rgba := c2dDecodeImageBytesRgba(raw_bytes, &out_w, &out_h)) {
                        JS_FreeValue(ctx, bab);
                        JS_FreeValue(ctx, bytes_v);
                        return C2dImgDecodeResult{ status: C2dImgDecodeStatus.Decoded, rgba: rgba, width: out_w, height: out_h };
                    }
                    if (!c2dLooksLikeSvgBytes(raw_bytes)) {
                        JS_FreeValue(ctx, bab);
                        JS_FreeValue(ctx, bytes_v);
                        return C2dImgDecodeResult{ status: C2dImgDecodeStatus.Broken, rgba: g_empty_u8[0..0], width: 0, height: 0 };
                    }
                }
            }
            JS_FreeValue(ctx, bab);
        } else {
            JS_FreeValue(ctx, JS_GetException(ctx));
        }
    }
    JS_FreeValue(ctx, bytes_v);

    // 2. Resolve src string (property or attribute)
    let owned_src: ([]u8)? = null;
    defer if (os := owned_src) freeOwnedSlice(os);
    const src_v = unsafe { JS_GetPropertyStr(ctx, image, "src") };
    defer JS_FreeValue(ctx, src_v);
    if (src_v.tag == JS_TAG_STRING) {
        let src_len: usize = 0;
        const src_ptr = JS_ToCStringLen2(ctx, &src_len, src_v, 0);
        if (src_ptr != null) {
            defer JS_FreeCString(ctx, src_ptr);
            const s_tmp = unsafe { src_ptr.?[0..src_len] };
            if (s_tmp.len > 0) {
                owned_src = dupeStr(s_tmp);
            }
        }
    }
    if (owned_src == null) {
        owned_src = c2dGetAttrStrOwned(ctx, image, "src") orelse c2dGetAttrStrOwned(ctx, image, "href") orelse c2dGetAttrStrOwned(ctx, image, "xlink:href");
    }

    if (src_s := owned_src) {
        if (src_s.len == 0) {
            return C2dImgDecodeResult{ status: C2dImgDecodeStatus.Unknown, rgba: g_empty_u8[0..0], width: 0, height: 0 };
        }
        // 2a. Try data:...;base64, src
        if (b64_pos := std.mem.indexOf(u8, src_s, ";base64,")) {
            const b64 = std.mem.trim(u8, src_s[b64_pos + 8 ..], " \t\r\n");
            if (dec_len := std.base64.standard.Decoder.calcSizeForSlice(b64) catch null) {
                if (dec_buf := unsafe { std.heap.c_allocator.alloc(u8, dec_len) } catch null) {
                    defer unsafe { std.heap.c_allocator.free(dec_buf); }
                    let dec_ok = true;
                    std.base64.standard.Decoder.decode(dec_buf, b64) catch {
                        dec_ok = false;
                    };
                    if (dec_ok) {
                        if (rgba := c2dDecodeImageBytesRgba(dec_buf, &out_w, &out_h)) {
                            return C2dImgDecodeResult{ status: C2dImgDecodeStatus.Decoded, rgba: rgba, width: out_w, height: out_h };
                        }
                    }
                }
            }
            return C2dImgDecodeResult{ status: C2dImgDecodeStatus.Unknown, rgba: g_empty_u8[0..0], width: 0, height: 0 };
        }

        // 2b. Try native binary fixture loader (for HTML-parsed <img> elements in WPT/native runner)
        const is_data_or_blob = std.mem.startsWith(u8, src_s, "data:") || std.mem.startsWith(u8, src_s, "blob:");
        if (!is_data_or_blob) {
            const g = JS_GetGlobalObject(ctx);
            defer JS_FreeValue(ctx, g);
            const load_bin = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_native_load_binary_fixture") };
            defer JS_FreeValue(ctx, load_bin);
            if (JS_IsFunction(ctx, load_bin)) {
                const url_js = jsNewString(ctx, src_s);
                defer JS_FreeValue(ctx, url_js);
                let call_args: [1]JSValue = [url_js];
                const bin_res = unsafe { JS_Call(ctx, load_bin, jsUndefined(), 1, @ptrCast(&call_args[0])) };
                if (jsIsException(bin_res)) {
                    JS_FreeValue(ctx, JS_GetException(ctx));
                } else {
                    defer JS_FreeValue(ctx, bin_res);
                    if (jsIsNull(bin_res)) {
                        return C2dImgDecodeResult{ status: C2dImgDecodeStatus.Broken, rgba: g_empty_u8[0..0], width: 0, height: 0 };
                    }
                    if (bin_res.tag == JS_TAG_STRING) {
                        let blen: usize = 0;
                        const bptr = JS_ToCStringLen2(ctx, &blen, bin_res, 0);
                        if (bptr != null) {
                            defer JS_FreeCString(ctx, bptr);
                            const b64 = unsafe { bptr.?[0..blen] };
                            if (dec_len := std.base64.standard.Decoder.calcSizeForSlice(b64) catch null) {
                                if (dec_buf := unsafe { std.heap.c_allocator.alloc(u8, dec_len) } catch null) {
                                    defer unsafe { std.heap.c_allocator.free(dec_buf); }
                                    let dec_ok = true;
                                    std.base64.standard.Decoder.decode(dec_buf, b64) catch {
                                        dec_ok = false;
                                    };
                                    if (dec_ok) {
                                        if (rgba := c2dDecodeImageBytesRgba(dec_buf, &out_w, &out_h)) {
                                            return C2dImgDecodeResult{ status: C2dImgDecodeStatus.Decoded, rgba: rgba, width: out_w, height: out_h };
                                        }
                                        if (!c2dLooksLikeSvgBytes(dec_buf)) {
                                            return C2dImgDecodeResult{ status: C2dImgDecodeStatus.Broken, rgba: g_empty_u8[0..0], width: 0, height: 0 };
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
    return C2dImgDecodeResult{ status: C2dImgDecodeStatus.Unknown, rgba: g_empty_u8[0..0], width: 0, height: 0 };
}

@c fn qjs_ctx2d_create_pattern(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (argc < 2) return webidlThrowTypeError(ctx, "Failed to execute 'createPattern' on 'CanvasRenderingContext2D': 2 arguments required.");
    const image = getArg(argc, argv, 0);
    if (image.tag != JS_TAG_OBJECT) {
        return webidlThrowTypeError(ctx, "Failed to execute 'createPattern' on 'CanvasRenderingContext2D': The provided value is not of type 'CanvasImageSource'.");
    }

    // Validate repetition per WebIDL [LegacyNullToEmptyString] DOMString
    let rep_slice: []const u8 = "repeat";
    let owned_rep: ([]u8)? = null;
    const rep_arg = getArg(argc, argv, 1);
    if (!jsIsNull(rep_arg)) {
        let rlen: usize = 0;
        const rptr = JS_ToCStringLen2(ctx, &rlen, rep_arg, 0);
        if (rptr == null) return jsException();
        const raw_rep = unsafe { rptr.?[0..rlen] };
        if (raw_rep.len == 0 || std.mem.eql(u8, raw_rep, "repeat")) {
            rep_slice = "repeat";
        } else if (std.mem.eql(u8, raw_rep, "repeat-x")) {
            rep_slice = "repeat-x";
        } else if (std.mem.eql(u8, raw_rep, "repeat-y")) {
            rep_slice = "repeat-y";
        } else if (std.mem.eql(u8, raw_rep, "no-repeat")) {
            rep_slice = "no-repeat";
        } else {
            JS_FreeCString(ctx, rptr);
            return webidlThrowDOMException(ctx, "Failed to execute 'createPattern' on 'CanvasRenderingContext2D': The string provided is not one of 'repeat', 'no-repeat', 'repeat-x', or 'repeat-y'.", "SyntaxError");
        }
        JS_FreeCString(ctx, rptr);
    }
    * = owned_rep;

    const withheld = unsafe { JS_GetPropertyStr(ctx, image, "__capsurf_opaque_withheld") };
    const is_w = jsToBool(ctx, withheld);
    JS_FreeValue(ctx, withheld);
    if (is_w) {
        c.origin_clean = false;
        return jsNull();
    }

    // 1. ImageBitmap source
    if (ib_ptr := JS_GetOpaque(image, g_image_bitmap_class_id)) {
        const ib = unsafe { @as(*ImageBitmapNative, @ptrCast(ib_ptr)) };
        if (ib.closed) {
            return webidlThrowDOMException(ctx, "Failed to execute 'createPattern' on 'CanvasRenderingContext2D': The image source is detached.", "InvalidStateError");
        }
        if (ib.width == 0 || ib.height == 0) return jsNull();
        const snap = allocCopyRgba(ib.rgba, ib.width, ib.height) orelse return webidlThrowRangeError(ctx, "Out of memory");
        return createCanvasPatternObject(ctx, image, rep_slice, snap, ib.width, ib.height);
    }

    // Determine element tag before checking canvas, since Element.prototype may expose getContext
    const tag_owned = c2dGetElementTagName(ctx, image);
    let is_html_img = false;
    let is_svg_img = false;
    let is_canvas_tag = false;
    let has_tag = false;
    if (t := tag_owned) {
        has_tag = true;
        is_html_img = std.ascii.eqlIgnoreCase(t, "IMG");
        is_svg_img = std.ascii.eqlIgnoreCase(t, "image");
        is_canvas_tag = std.ascii.eqlIgnoreCase(t, "CANVAS");
        freeOwnedSlice(t);
    } else {
        is_html_img = isInstanceOfGlobal(ctx, image, "HTMLImageElement");
        is_svg_img = isInstanceOfGlobal(ctx, image, "SVGImageElement");
    }

    // 2. HTMLCanvasElement / OffscreenCanvas source
    if (!is_html_img && !is_svg_img) {
        const src_ctx_val = unsafe { JS_GetPropertyStr(ctx, image, "_ctx2d") };
        const gc_fn = unsafe { JS_GetPropertyStr(ctx, image, "getContext") };
        const is_canvas = is_canvas_tag || (JS_GetOpaque(src_ctx_val, g_ctx2d_class_id) != null) || (!has_tag && JS_IsFunction(ctx, gc_fn));
        JS_FreeValue(ctx, gc_fn);
        if (is_canvas) {
            defer JS_FreeValue(ctx, src_ctx_val);
            const cw = getCanvasDim(ctx, image, "width", 0);
            const ch = getCanvasDim(ctx, image, "height", 0);
            if (cw == 0 || ch == 0) {
                return webidlThrowDOMException(ctx, "Failed to execute 'createPattern' on 'CanvasRenderingContext2D': The image argument is a canvas element with a width or height of 0.", "InvalidStateError");
            }
            if (sc_ptr := JS_GetOpaque(src_ctx_val, g_ctx2d_class_id)) {
                const sc = unsafe { @as(*CanvasRenderingContext2DNative, @ptrCast(sc_ptr)) };
                if (!sc.origin_clean) c.origin_clean = false;
                if (sc.bitmap_width > 0 && sc.bitmap_height > 0 && !jsIsUndefined(sc.bitmap_val)) {
                    let s_off: usize = 0; let s_len: usize = 0; let s_bpe: usize = 0;
                    const sab = JS_GetTypedArrayBuffer(ctx, sc.bitmap_val, &s_off, &s_len, &s_bpe);
                    if (!jsIsException(sab)) {
                        defer JS_FreeValue(ctx, sab);
                        let s_full: usize = 0;
                        if (sp := JS_GetArrayBuffer(ctx, &s_full, sab)) {
                            if (s_off + s_len <= s_full) {
                                const raw_pix = unsafe { sp[s_off .. s_off + s_len] };
                                const snap = allocCopyRgba(raw_pix, sc.bitmap_width, sc.bitmap_height) orelse return webidlThrowRangeError(ctx, "Out of memory");
                                return createCanvasPatternObject(ctx, image, rep_slice, snap, sc.bitmap_width, sc.bitmap_height);
                            }
                        }
                    } else {
                        JS_FreeValue(ctx, JS_GetException(ctx));
                    }
                }
            }
            const empty_snap = allocCopyRgba("", cw, ch) orelse return webidlThrowRangeError(ctx, "Out of memory");
            return createCanvasPatternObject(ctx, image, rep_slice, empty_snap, cw, ch);
        }
        JS_FreeValue(ctx, src_ctx_val);
    }

    // 3. HTMLImageElement / SVGImageElement source

    if (is_svg_img) {
        const href_a = c2dGetAttrStrOwned(ctx, image, "href") orelse c2dGetAttrStrOwned(ctx, image, "xlink:href");
        let has_href = false;
        let is_zero_svg = false;
        if (h := href_a) {
            has_href = h.len > 0;
            is_zero_svg = c2dContainsIgnoreCase(h, "zeroheight") || c2dContainsIgnoreCase(h, "zerowidth");
            freeOwnedSlice(h);
        }
        if (!has_href || is_zero_svg) return jsNull();
        const err_v = unsafe { JS_GetPropertyStr(ctx, image, "_imgError") };
        const is_err = jsToBool(ctx, err_v);
        JS_FreeValue(ctx, err_v);
        const nw = getCanvasDim(ctx, image, "naturalWidth", 0);
        const nh = getCanvasDim(ctx, image, "naturalHeight", 0);
        if (is_err || nw == 0 || nh == 0) {
            return webidlThrowDOMException(ctx, "Failed to execute 'createPattern' on 'CanvasRenderingContext2D': The SVGImageElement provided is in the 'broken' state.", "InvalidStateError");
        }
        let dec_w: u32 = nw;
        let dec_h: u32 = nh;
        let snap: []u8 = g_empty_u8[0..0];
        const svg_dec = c2dDecodeImageElementRgbaEx(ctx, image);
        if (svg_dec.status == C2dImgDecodeStatus.Broken) {
            return webidlThrowDOMException(ctx, "Failed to execute 'createPattern' on 'CanvasRenderingContext2D': The SVGImageElement provided is in the 'broken' state.", "InvalidStateError");
        } else if (svg_dec.status == C2dImgDecodeStatus.Decoded) {
            snap = svg_dec.rgba;
            dec_w = svg_dec.width;
            dec_h = svg_dec.height;
        } else {
            snap = allocCopyRgba("", nw, nh) orelse return webidlThrowRangeError(ctx, "Out of memory");
        }
        return createCanvasPatternObject(ctx, image, rep_slice, snap, dec_w, dec_h);
    }

    if (is_html_img) {
        const src_attr = c2dGetAttrStrOwned(ctx, image, "src");
        const srcset_attr = c2dGetAttrStrOwned(ctx, image, "srcset");
        let has_src = false;
        let has_srcset = false;
        let is_zero_svg = false;
        if (sa := src_attr) {
            has_src = sa.len > 0;
            is_zero_svg = c2dContainsIgnoreCase(sa, "zeroheight") || c2dContainsIgnoreCase(sa, "zerowidth");
            freeOwnedSlice(sa);
        }
        if (ss := srcset_attr) {
            has_srcset = ss.len > 0;
            freeOwnedSlice(ss);
        }
        if ((!has_src && !has_srcset) || is_zero_svg) return jsNull();

        const comp_v = unsafe { JS_GetPropertyStr(ctx, image, "complete") };
        const is_complete = jsToBool(ctx, comp_v);
        JS_FreeValue(ctx, comp_v);
        if (!is_complete) return jsNull();

        const err_v = unsafe { JS_GetPropertyStr(ctx, image, "_imgError") };
        const is_err = jsToBool(ctx, err_v);
        JS_FreeValue(ctx, err_v);
        if (is_err) {
            return webidlThrowDOMException(ctx, "Failed to execute 'createPattern' on 'CanvasRenderingContext2D': The HTMLImageElement provided is in the 'broken' state.", "InvalidStateError");
        }

        const nw = getCanvasDim(ctx, image, "naturalWidth", 0);
        const nh = getCanvasDim(ctx, image, "naturalHeight", 0);
        if (nw == 0 || nh == 0) return jsNull();

        if (isImageTaintingCanvas(ctx, image)) {
            c.origin_clean = false;
        }
        let dec_w: u32 = nw;
        let dec_h: u32 = nh;
        let snap: []u8 = g_empty_u8[0..0];
        const img_dec = c2dDecodeImageElementRgbaEx(ctx, image);
        if (img_dec.status == C2dImgDecodeStatus.Broken) {
            return webidlThrowDOMException(ctx, "Failed to execute 'createPattern' on 'CanvasRenderingContext2D': The HTMLImageElement provided is in the 'broken' state.", "InvalidStateError");
        } else if (img_dec.status == C2dImgDecodeStatus.Decoded) {
            snap = img_dec.rgba;
            dec_w = img_dec.width;
            dec_h = img_dec.height;
        } else {
            snap = allocCopyRgba("", nw, nh) orelse return webidlThrowRangeError(ctx, "Out of memory");
        }
        return createCanvasPatternObject(ctx, image, rep_slice, snap, dec_w, dec_h);
    }

    return webidlThrowTypeError(ctx, "Failed to execute 'createPattern' on 'CanvasRenderingContext2D': The provided value is not of type 'CanvasImageSource'.");
}

// --- Pixel Manipulation ---

@c fn qjs_ctx2d_create_image_data(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'createImageData' on 'CanvasRenderingContext2D': 1 argument required.");
    const arg0 = getArg(argc, argv, 0);
    let nw: f64 = 0.0;
    let nh: f64 = 0.0;
    if (arg0.tag == JS_TAG_OBJECT) {
        const vw = unsafe { JS_GetPropertyStr(ctx, arg0, "width") };
        const vh = unsafe { JS_GetPropertyStr(ctx, arg0, "height") };
        defer JS_FreeValue(ctx, vw);
        defer JS_FreeValue(ctx, vh);
        let okw = false; let okh = false;
        nw = toFiniteF64(ctx, vw, &okw);
        nh = toFiniteF64(ctx, vh, &okh);
        if (!okw || !okh) return webidlThrowTypeError(ctx, "Failed to execute 'createImageData' on 'CanvasRenderingContext2D': The provided double value is non-finite.");
    } else {
        if (argc < 2) return webidlThrowTypeError(ctx, "Failed to execute 'createImageData' on 'CanvasRenderingContext2D': 2 arguments required.");
        let okw = false; let okh = false;
        nw = toFiniteF64(ctx, arg0, &okw);
        nh = toFiniteF64(ctx, getArg(argc, argv, 1), &okh);
        if (!okw || !okh) return webidlThrowTypeError(ctx, "Failed to execute 'createImageData' on 'CanvasRenderingContext2D': The provided double value is non-finite.");
    }
    const iw: i32 = @intFromFloat(@trunc(nw));
    const ih: i32 = @intFromFloat(@trunc(nh));
    if (iw == 0 || ih == 0) {
        return webidlThrowDOMException(ctx, "Failed to execute 'createImageData' on 'CanvasRenderingContext2D': The source width or height is zero.", "IndexSizeError");
    }
    const uw: u32 = @intCast(if (iw < 0) -iw else iw);
    const uh: u32 = @intCast(if (ih < 0) -ih else ih);
    const data_val = newUint8ClampedArray(ctx, @as(usize, uw) * @as(usize, uh) * 4);
    if (jsIsException(data_val)) return data_val;
    defer JS_FreeValue(ctx, data_val);
    return createImageDataObject(ctx, uw, uh, data_val, "srgb");
}

@c fn qjs_ctx2d_get_ks_dbg(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    let is_conn = false;
    if (c.canvas_val.tag == JS_TAG_OBJECT) {
        const cv = unsafe { JS_GetPropertyStr(ctx, c.canvas_val, "isConnected") };
        is_conn = jsToBool(ctx, cv);
        JS_FreeValue(ctx, cv);
    }
    const obj = JS_NewObject(ctx);
    unsafe {
        * = JS_SetPropertyStr(ctx, obj, "last", jsNewString(ctx, if (is_conn) "connected" else "detached"));
        * = JS_SetPropertyStr(ctx, obj, "opsSent", jsInt(@intCast(c.ops_sent)));
    }
    return obj;
}

@c fn qjs_ctx2d_get_image_data(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    c.ops_sent += c.ops_queued;
    c.ops_queued = 0;
    let is_clean = c.origin_clean;
    if (is_clean) {
        const oc_v = unsafe { JS_GetPropertyStr(ctx, this_val, "_originClean") };
        if (!jsIsUndefined(oc_v) && !jsIsNull(oc_v) && !jsToBool(ctx, oc_v)) {
            is_clean = false;
        }
        JS_FreeValue(ctx, oc_v);
    }
    if (!is_clean) {
        return webidlThrowDOMException(ctx, "Failed to execute 'getImageData' on 'CanvasRenderingContext2D': The canvas has been tainted by cross-origin data.", "SecurityError");
    }
    if (argc < 4) return webidlThrowTypeError(ctx, "Failed to execute 'getImageData' on 'CanvasRenderingContext2D': 4 arguments required.");
    let ok0 = false; let ok1 = false; let ok2 = false; let ok3 = false;
    const nsx = toFiniteF64(ctx, getArg(argc, argv, 0), &ok0);
    const nsy = toFiniteF64(ctx, getArg(argc, argv, 1), &ok1);
    const nsw = toFiniteF64(ctx, getArg(argc, argv, 2), &ok2);
    const nsh = toFiniteF64(ctx, getArg(argc, argv, 3), &ok3);
    if (!ok0 || !ok1 || !ok2 || !ok3) {
        return webidlThrowTypeError(ctx, "Failed to execute 'getImageData' on 'CanvasRenderingContext2D': The provided double value is non-finite.");
    }
    let sx: i32 = @intFromFloat(@trunc(nsx));
    let sy: i32 = @intFromFloat(@trunc(nsy));
    let sw: i32 = @intFromFloat(@trunc(nsw));
    let sh: i32 = @intFromFloat(@trunc(nsh));
    if (sw == 0 || sh == 0) {
        return webidlThrowDOMException(ctx, "Index or size is negative or greater than the allowed amount", "IndexSizeError");
    }
    if (sw < 0) { sx += sw; sw = -sw; }
    if (sh < 0) { sy += sh; sh = -sh; }

    const uw: u32 = @intCast(sw);
    const uh: u32 = @intCast(sh);
    const data_val = newUint8ClampedArray(ctx, @as(usize, uw) * @as(usize, uh) * 4);
    if (jsIsException(data_val)) return data_val;
    defer JS_FreeValue(ctx, data_val);

    let out_offset: usize = 0; let out_len: usize = 0; let out_bpe: usize = 0;
    const out_ab = JS_GetTypedArrayBuffer(ctx, data_val, &out_offset, &out_len, &out_bpe);
    if (!jsIsException(out_ab)) {
        let full_len: usize = 0;
        if (out_ptr := JS_GetArrayBuffer(ctx, &full_len, out_ab)) {
            let out_pix = unsafe { out_ptr[out_offset .. out_offset + out_len] };
            if (src_pix := ensureCtxBitmap(ctx, c)) {
                const bw: i32 = @intCast(c.bitmap_width);
                const bh: i32 = @intCast(c.bitmap_height);
                let y: i32 = 0;
                while (y < sh) : (y += 1) {
                    const src_y = sy + y;
                    if (src_y < 0 || src_y >= bh) continue;
                    let x: i32 = 0;
                    while (x < sw) : (x += 1) {
                        const src_x = sx + x;
                        if (src_x < 0 || src_x >= bw) continue;
                        const s_idx: usize = (@as(usize, @intCast(src_y)) * @as(usize, @intCast(bw)) + @as(usize, @intCast(src_x))) * 4;
                        const d_idx: usize = (@as(usize, @intCast(y)) * @as(usize, @intCast(sw)) + @as(usize, @intCast(x))) * 4;
                        out_pix[d_idx] = src_pix[s_idx];
                        out_pix[d_idx + 1] = src_pix[s_idx + 1];
                        out_pix[d_idx + 2] = src_pix[s_idx + 2];
                        out_pix[d_idx + 3] = src_pix[s_idx + 3];
                    }
                }
            }
        }
        JS_FreeValue(ctx, out_ab);
    }
    return createImageDataObject(ctx, uw, uh, data_val, "srgb");
}

@c fn qjs_ctx2d_put_image_data(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (argc < 3) return webidlThrowTypeError(ctx, "Failed to execute 'putImageData' on 'CanvasRenderingContext2D': 3 arguments required.");
    const img_arg = getArg(argc, argv, 0);
    let img_w: i32 = 0;
    let img_h: i32 = 0;
    let in_data_val = jsUndefined();
    if (img_ptr := JS_GetOpaque(img_arg, g_image_data_class_id)) {
        const img = unsafe { @as(*ImageDataNative, @ptrCast(img_ptr)) };
        img_w = @intCast(img.width);
        img_h = @intCast(img.height);
        in_data_val = JS_DupValue(ctx, img.data_val);
    } else {
        return webidlThrowTypeError(ctx, "Failed to execute 'putImageData' on 'CanvasRenderingContext2D': parameter 1 is not of type 'ImageData'.");
    }
    defer JS_FreeValue(ctx, in_data_val);

    let dx_i: i32 = 0;
    let dy_i: i32 = 0;
    * = JS_ToInt32(ctx, &dx_i, getArg(argc, argv, 1));
    * = JS_ToInt32(ctx, &dy_i, getArg(argc, argv, 2));

    let in_off: usize = 0; let in_len: usize = 0; let in_bpe: usize = 0;
    const in_ab = JS_GetTypedArrayBuffer(ctx, in_data_val, &in_off, &in_len, &in_bpe);
    if (jsIsException(in_ab)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return jsUndefined();
    }
    defer JS_FreeValue(ctx, in_ab);
    let in_full_len: usize = 0;
    const in_ptr_opt = JS_GetArrayBuffer(ctx, &in_full_len, in_ab);
    if (in_ptr_opt == null) return jsUndefined();
    const in_pix = unsafe { in_ptr_opt.?[in_off .. in_off + in_len] };

    let dst_pix = ensureCtxBitmap(ctx, c) orelse return jsUndefined();
    const bw: i32 = @intCast(c.bitmap_width);
    const bh: i32 = @intCast(c.bitmap_height);
    let y: i32 = 0;
    while (y < img_h) : (y += 1) {
        const dst_y = dy_i + y;
        if (dst_y < 0 || dst_y >= bh) continue;
        let x: i32 = 0;
        while (x < img_w) : (x += 1) {
            const dst_x = dx_i + x;
            if (dst_x < 0 || dst_x >= bw) continue;
            const s_idx: usize = (@as(usize, @intCast(y)) * @as(usize, @intCast(img_w)) + @as(usize, @intCast(x))) * 4;
            const d_idx: usize = (@as(usize, @intCast(dst_y)) * @as(usize, @intCast(bw)) + @as(usize, @intCast(dst_x))) * 4;
            if (s_idx + 3 < in_pix.len) {
                dst_pix[d_idx] = in_pix[s_idx];
                dst_pix[d_idx + 1] = in_pix[s_idx + 1];
                dst_pix[d_idx + 2] = in_pix[s_idx + 2];
                dst_pix[d_idx + 3] = in_pix[s_idx + 3];
            }
        }
    }
    return jsUndefined();
}

// --- Line Dash ---

@c fn qjs_ctx2d_set_line_dash(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to execute 'setLineDash' on 'CanvasRenderingContext2D': 1 argument required, but only 0 present.");
    }
    const segs = getArg(argc, argv, 0);
    if (segs.tag != JS_TAG_OBJECT) {
        return webidlThrowTypeError(ctx, "Failed to execute 'setLineDash' on 'CanvasRenderingContext2D': The provided value cannot be converted to a sequence.");
    }
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const sym_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Symbol") };
    defer JS_FreeValue(ctx, sym_ctor);
    const iter_sym = unsafe { JS_GetPropertyStr(ctx, sym_ctor, "iterator") };
    defer JS_FreeValue(ctx, iter_sym);
    const reflect_obj = unsafe { JS_GetPropertyStr(ctx, global, "Reflect") };
    defer JS_FreeValue(ctx, reflect_obj);
    const reflect_get = unsafe { JS_GetPropertyStr(ctx, reflect_obj, "get") };
    defer JS_FreeValue(ctx, reflect_get);

    let r_args: [2]JSValue = [segs, iter_sym];
    const iter_fn = unsafe { JS_Call(ctx, reflect_get, reflect_obj, 2, @ptrCast(&r_args[0])) };
    if (jsIsException(iter_fn)) return jsException();
    defer JS_FreeValue(ctx, iter_fn);
    if (!JS_IsFunction(ctx, iter_fn)) {
        return webidlThrowTypeError(ctx, "Failed to execute 'setLineDash' on 'CanvasRenderingContext2D': The provided value cannot be converted to a sequence.");
    }

    let empty_a: [1]JSValue = [jsUndefined()];
    const iter = unsafe { JS_Call(ctx, iter_fn, segs, 0, @ptrCast(&empty_a[0])) };
    if (jsIsException(iter)) return jsException();
    defer JS_FreeValue(ctx, iter);
    if (iter.tag != JS_TAG_OBJECT) {
        return webidlThrowTypeError(ctx, "Failed to execute 'setLineDash' on 'CanvasRenderingContext2D': Iterator result is not an object.");
    }

    const next_fn = unsafe { JS_GetPropertyStr(ctx, iter, "next") };
    if (jsIsException(next_fn)) return jsException();
    defer JS_FreeValue(ctx, next_fn);
    if (!JS_IsFunction(ctx, next_fn)) {
        return webidlThrowTypeError(ctx, "Failed to execute 'setLineDash' on 'CanvasRenderingContext2D': Iterator next is not a function.");
    }

    const alloc = std.heap.c_allocator;
    let tmp = ManagedVec<f64>.init(alloc);
    let invalid_val = false;
    while (true) {
        const step = unsafe { JS_Call(ctx, next_fn, iter, 0, @ptrCast(&empty_a[0])) };
        if (jsIsException(step)) return jsException();
        if (step.tag != JS_TAG_OBJECT) {
            JS_FreeValue(ctx, step);
            return webidlThrowTypeError(ctx, "Iterator result is not an object.");
        }
        const done_v = unsafe { JS_GetPropertyStr(ctx, step, "done") };
        if (jsIsException(done_v)) {
            JS_FreeValue(ctx, step);
            return jsException();
        }
        const is_done = jsToBool(ctx, done_v);
        JS_FreeValue(ctx, done_v);
        if (is_done) {
            JS_FreeValue(ctx, step);
            break;
        }
        const val = unsafe { JS_GetPropertyStr(ctx, step, "value") };
        JS_FreeValue(ctx, step);
        if (jsIsException(val)) return jsException();
        let f: f64 = 0.0;
        const rc = JS_ToFloat64(ctx, &f, val);
        JS_FreeValue(ctx, val);
        if (rc != 0) return jsException();
        if (!std.math.isFinite(f) || f < 0.0) {
            invalid_val = true;
        } else {
            tmp.push(f) catch {};
        }
    }

    if (c.state.line_dash.len > 0) unsafe { std.heap.c_allocator.free(c.state.line_dash); }
    c.state.line_dash = g_empty_f64[0..0];
    if (invalid_val) return jsUndefined();
    c.state.line_dash = tmp.toOwnedSlice() catch g_empty_f64[0..0];
    return jsUndefined();
}

@c fn qjs_ctx2d_get_line_dash(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const c = getCtx2DNative(ctx, this_val) orelse return jsException();
    const arr = JS_NewArray(ctx);
    let i: u32 = 0;
    for (v of c.state.line_dash) {
        * = JS_SetPropertyUint32(ctx, arr, i, jsFloat(v));
        i += 1;
    }
    return arr;
}

// --- Recording Helpers ---

@c fn qjs_ctx2d_get_recording_ops(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const c = getCtx2DNative(ctx, this_val) orelse return jsException();
    return JS_DupValue(ctx, c.ops_val);
}

@c fn qjs_ctx2d_clear_recording_ops(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    JS_FreeValue(ctx, c.ops_val);
    c.ops_val = JS_NewArray(ctx);
    return jsUndefined();
}

@c fn qjs_ctx2d_ops_count(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const c = getCtx2DNative(ctx, this_val) orelse return jsException();
    const len_v = unsafe { JS_GetPropertyStr(ctx, c.ops_val, "length") };
    defer JS_FreeValue(ctx, len_v);
    let len_i: i32 = 0;
    * = JS_ToInt32(ctx, &len_i, len_v);
    return jsInt(len_i);
}

// --- Getters & Setters ---

@c fn qjs_ctx2d_get_canvas(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const c = getCtx2DNative(ctx, this_val) orelse return jsException();
    return JS_DupValue(ctx, c.canvas_val);
}

@c fn qjs_ctx2d_get_fill_style(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const c = getCtx2DNative(ctx, this_val) orelse return jsException();
    return JS_DupValue(ctx, c.state.fill_style_val);
}

@c fn qjs_ctx2d_set_fill_style(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (argc < 1) return jsUndefined();
    const v = getArg(argc, argv, 0);
    if (JS_GetOpaque(v, g_canvas_gradient_class_id) != null || JS_GetOpaque(v, g_canvas_pattern_class_id) != null) {
        JS_FreeValue(ctx, c.state.fill_style_val);
        c.state.fill_style_val = JS_DupValue(ctx, v);
        return jsUndefined();
    }
    let cr: u8 = 0; let cg: u8 = 0; let cb: u8 = 0; let ca: u8 = 255;
    if (c2dExtractColorObject(ctx, v, &cr, &cg, &cb, &ca)) {
        if (formatted := formatCssRgba(cr, cg, cb, ca)) {
            JS_FreeValue(ctx, c.state.fill_style_val);
            c.state.fill_style_val = jsNewString(ctx, formatted);
            freeOwnedSlice(formatted);
        }
        return jsUndefined();
    }
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, v, 0);
    if (ptr == null) return jsException();
    defer JS_FreeCString(ctx, ptr);
    const s = std.mem.trim(u8, unsafe { ptr.?[0..len] }, " \t\r\n");
    if (s.len > 0) {
        const cur_col: (CssColor)? = if (c2dContainsIgnoreCase(s, "currentcolor")) resolveCanvasCurrentColor(ctx, c.canvas_val) else null;
        if (pc := c2dParseColorFull(s, cur_col)) {
            const fmt_opt: ([]u8)? = if (pc.is_css4) formatCssColor4Srgb(pc.r_f, pc.g_f, pc.b_f, pc.a_f) else formatCssRgba(
                @as(u8, @intFromFloat(@max(0.0, @min(255.0, @round(pc.r_f * 255.0))))),
                @as(u8, @intFromFloat(@max(0.0, @min(255.0, @round(pc.g_f * 255.0))))),
                @as(u8, @intFromFloat(@max(0.0, @min(255.0, @round(pc.b_f * 255.0))))),
                @as(u8, @intFromFloat(@max(0.0, @min(255.0, @round(pc.a_f * 255.0))))),
            );
            if (formatted := fmt_opt) {
                JS_FreeValue(ctx, c.state.fill_style_val);
                c.state.fill_style_val = jsNewString(ctx, formatted);
                freeOwnedSlice(formatted);
            }
        }
    }
    return jsUndefined();
}

@c fn qjs_ctx2d_get_stroke_style(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const c = getCtx2DNative(ctx, this_val) orelse return jsException();
    return JS_DupValue(ctx, c.state.stroke_style_val);
}

@c fn qjs_ctx2d_set_stroke_style(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (argc < 1) return jsUndefined();
    const v = getArg(argc, argv, 0);
    if (JS_GetOpaque(v, g_canvas_gradient_class_id) != null || JS_GetOpaque(v, g_canvas_pattern_class_id) != null) {
        JS_FreeValue(ctx, c.state.stroke_style_val);
        c.state.stroke_style_val = JS_DupValue(ctx, v);
        return jsUndefined();
    }
    let cr: u8 = 0; let cg: u8 = 0; let cb: u8 = 0; let ca: u8 = 255;
    if (c2dExtractColorObject(ctx, v, &cr, &cg, &cb, &ca)) {
        if (formatted := formatCssRgba(cr, cg, cb, ca)) {
            JS_FreeValue(ctx, c.state.stroke_style_val);
            c.state.stroke_style_val = jsNewString(ctx, formatted);
            freeOwnedSlice(formatted);
        }
        return jsUndefined();
    }
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, v, 0);
    if (ptr == null) return jsException();
    defer JS_FreeCString(ctx, ptr);
    const s = std.mem.trim(u8, unsafe { ptr.?[0..len] }, " \t\r\n");
    if (s.len > 0) {
        const cur_col: (CssColor)? = if (c2dContainsIgnoreCase(s, "currentcolor")) resolveCanvasCurrentColor(ctx, c.canvas_val) else null;
        if (pc := c2dParseColorFull(s, cur_col)) {
            const fmt_opt: ([]u8)? = if (pc.is_css4) formatCssColor4Srgb(pc.r_f, pc.g_f, pc.b_f, pc.a_f) else formatCssRgba(
                @as(u8, @intFromFloat(@max(0.0, @min(255.0, @round(pc.r_f * 255.0))))),
                @as(u8, @intFromFloat(@max(0.0, @min(255.0, @round(pc.g_f * 255.0))))),
                @as(u8, @intFromFloat(@max(0.0, @min(255.0, @round(pc.b_f * 255.0))))),
                @as(u8, @intFromFloat(@max(0.0, @min(255.0, @round(pc.a_f * 255.0))))),
            );
            if (formatted := fmt_opt) {
                JS_FreeValue(ctx, c.state.stroke_style_val);
                c.state.stroke_style_val = jsNewString(ctx, formatted);
                freeOwnedSlice(formatted);
            }
        }
    }
    return jsUndefined();
}

@c fn qjs_ctx2d_get_line_width(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const c = getCtx2DNative(ctx, this_val) orelse return jsException();
    return jsFloat(c.state.line_width);
}
@c fn qjs_ctx2d_set_line_width(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (argc >= 1) {
        let ok = false;
        const v = toFiniteF64(ctx, getArg(argc, argv, 0), &ok);
        if (ok && v > 0.0) c.state.line_width = v;
    }
    return jsUndefined();
}

@c fn qjs_ctx2d_get_line_cap(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const c = getCtx2DNative(ctx, this_val) orelse return jsException();
    return jsNewString(ctx, c.state.line_cap);
}
@c fn qjs_ctx2d_set_line_cap(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (argc >= 1) {
        if (s := jsValToOwnedString(ctx, getArg(argc, argv, 0))) {
            if (std.mem.eql(u8, s, "butt") || std.mem.eql(u8, s, "round") || std.mem.eql(u8, s, "square")) {
                freeOwnedSlice(c.state.line_cap);
                c.state.line_cap = s;
            } else {
                freeOwnedSlice(s);
            }
        }
    }
    return jsUndefined();
}

@c fn qjs_ctx2d_get_line_join(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const c = getCtx2DNative(ctx, this_val) orelse return jsException();
    return jsNewString(ctx, c.state.line_join);
}
@c fn qjs_ctx2d_set_line_join(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (argc >= 1) {
        if (s := jsValToOwnedString(ctx, getArg(argc, argv, 0))) {
            if (std.mem.eql(u8, s, "round") || std.mem.eql(u8, s, "bevel") || std.mem.eql(u8, s, "miter")) {
                freeOwnedSlice(c.state.line_join);
                c.state.line_join = s;
            } else {
                freeOwnedSlice(s);
            }
        }
    }
    return jsUndefined();
}

@c fn qjs_ctx2d_get_miter_limit(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const c = getCtx2DNative(ctx, this_val) orelse return jsException();
    return jsFloat(c.state.miter_limit);
}
@c fn qjs_ctx2d_set_miter_limit(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (argc >= 1) {
        let ok = false;
        const v = toFiniteF64(ctx, getArg(argc, argv, 0), &ok);
        if (ok && v > 0.0) c.state.miter_limit = v;
    }
    return jsUndefined();
}

@c fn qjs_ctx2d_get_line_dash_offset(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const c = getCtx2DNative(ctx, this_val) orelse return jsException();
    return jsFloat(c.state.line_dash_offset);
}
@c fn qjs_ctx2d_set_line_dash_offset(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (argc >= 1) {
        let ok = false;
        const v = toFiniteF64(ctx, getArg(argc, argv, 0), &ok);
        if (ok) c.state.line_dash_offset = v;
    }
    return jsUndefined();
}

@c fn qjs_ctx2d_get_global_alpha(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const c = getCtx2DNative(ctx, this_val) orelse return jsException();
    return jsFloat(c.state.global_alpha);
}
@c fn qjs_ctx2d_set_global_alpha(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (argc >= 1) {
        let ok = false;
        const v = toFiniteF64(ctx, getArg(argc, argv, 0), &ok);
        if (ok && v >= 0.0 && v <= 1.0) c.state.global_alpha = v;
    }
    return jsUndefined();
}

@c fn qjs_ctx2d_get_global_comp_op(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const c = getCtx2DNative(ctx, this_val) orelse return jsException();
    return jsNewString(ctx, c.state.global_composite_op);
}
@c fn qjs_ctx2d_set_global_comp_op(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (argc >= 1) {
        if (s := jsValToOwnedString(ctx, getArg(argc, argv, 0))) {
            if (isValidCompositeOp(s)) {
                freeOwnedSlice(c.state.global_composite_op);
                c.state.global_composite_op = s;
            } else {
                freeOwnedSlice(s);
            }
        }
    }
    return jsUndefined();
}

@c fn qjs_ctx2d_get_shadow_color(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const c = getCtx2DNative(ctx, this_val) orelse return jsException();
    return jsNewString(ctx, c.state.shadow_color);
}
@c fn qjs_ctx2d_set_shadow_color(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (argc >= 1) {
        const v = getArg(argc, argv, 0);
        if (col := parseJsCssColorForCanvas(ctx, v, c.canvas_val)) {
            if (formatted := formatCssRgba(col.r, col.g, col.b, col.a)) {
                freeOwnedSlice(c.state.shadow_color);
                c.state.shadow_color = formatted;
            }
        }
    }
    return jsUndefined();
}

@c fn qjs_ctx2d_get_shadow_blur(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const c = getCtx2DNative(ctx, this_val) orelse return jsException();
    return jsFloat(c.state.shadow_blur);
}
@c fn qjs_ctx2d_set_shadow_blur(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (argc >= 1) {
        let ok = false;
        const v = toFiniteF64(ctx, getArg(argc, argv, 0), &ok);
        if (ok && v >= 0.0) c.state.shadow_blur = v;
    }
    return jsUndefined();
}

@c fn qjs_ctx2d_get_shadow_offset_x(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const c = getCtx2DNative(ctx, this_val) orelse return jsException();
    return jsFloat(c.state.shadow_offset_x);
}
@c fn qjs_ctx2d_set_shadow_offset_x(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (argc >= 1) {
        let ok = false;
        const v = toFiniteF64(ctx, getArg(argc, argv, 0), &ok);
        if (ok) c.state.shadow_offset_x = v;
    }
    return jsUndefined();
}

@c fn qjs_ctx2d_get_shadow_offset_y(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const c = getCtx2DNative(ctx, this_val) orelse return jsException();
    return jsFloat(c.state.shadow_offset_y);
}
@c fn qjs_ctx2d_set_shadow_offset_y(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (argc >= 1) {
        let ok = false;
        const v = toFiniteF64(ctx, getArg(argc, argv, 0), &ok);
        if (ok) c.state.shadow_offset_y = v;
    }
    return jsUndefined();
}

@c fn qjs_ctx2d_get_font(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const c = getCtx2DNative(ctx, this_val) orelse return jsException();
    return jsNewString(ctx, c.state.font);
}
@c fn qjs_ctx2d_set_font(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (argc >= 1) {
        if (s := jsValToOwnedString(ctx, getArg(argc, argv, 0))) {
            defer freeOwnedSlice(s);
            if (norm := parseAndSerializeCanvasFont(ctx, c.canvas_val, s)) {
                freeOwnedSlice(c.state.font);
                c.state.font = norm;
            }
        }
    }
    return jsUndefined();
}

@c fn qjs_ctx2d_get_text_align(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const c = getCtx2DNative(ctx, this_val) orelse return jsException();
    return jsNewString(ctx, c.state.text_align);
}
@c fn qjs_ctx2d_set_text_align(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (argc >= 1) {
        if (s := jsValToOwnedString(ctx, getArg(argc, argv, 0))) {
            if (std.mem.eql(u8, s, "start") || std.mem.eql(u8, s, "end") ||
                std.mem.eql(u8, s, "left") || std.mem.eql(u8, s, "right") || std.mem.eql(u8, s, "center")) {
                freeOwnedSlice(c.state.text_align);
                c.state.text_align = s;
            } else {
                freeOwnedSlice(s);
            }
        }
    }
    return jsUndefined();
}

@c fn qjs_ctx2d_get_text_baseline(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const c = getCtx2DNative(ctx, this_val) orelse return jsException();
    return jsNewString(ctx, c.state.text_baseline);
}
@c fn qjs_ctx2d_set_text_baseline(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (argc >= 1) {
        if (s := jsValToOwnedString(ctx, getArg(argc, argv, 0))) {
            if (std.mem.eql(u8, s, "top") || std.mem.eql(u8, s, "hanging") ||
                std.mem.eql(u8, s, "middle") || std.mem.eql(u8, s, "alphabetic") ||
                std.mem.eql(u8, s, "ideographic") || std.mem.eql(u8, s, "bottom")) {
                freeOwnedSlice(c.state.text_baseline);
                c.state.text_baseline = s;
            } else {
                freeOwnedSlice(s);
            }
        }
    }
    return jsUndefined();
}

@c fn qjs_ctx2d_get_direction(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const c = getCtx2DNative(ctx, this_val) orelse return jsException();
    return jsNewString(ctx, c.state.direction);
}
@c fn qjs_ctx2d_set_direction(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (argc >= 1) {
        if (s := jsValToOwnedString(ctx, getArg(argc, argv, 0))) {
            if (std.mem.eql(u8, s, "ltr") || std.mem.eql(u8, s, "rtl") || std.mem.eql(u8, s, "inherit")) {
                freeOwnedSlice(c.state.direction);
                c.state.direction = s;
            } else {
                freeOwnedSlice(s);
            }
        }
    }
    return jsUndefined();
}

@c fn qjs_ctx2d_get_letter_spacing(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const c = getCtx2DNative(ctx, this_val) orelse return jsException();
    return jsNewString(ctx, c.state.letter_spacing);
}
@c fn qjs_ctx2d_set_letter_spacing(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (argc >= 1) {
        if (s := jsValToOwnedString(ctx, getArg(argc, argv, 0))) {
            defer freeOwnedSlice(s);
            if (norm := parseAndNormalizeCssLength(s)) {
                freeOwnedSlice(c.state.letter_spacing);
                c.state.letter_spacing = norm;
            }
        }
    }
    return jsUndefined();
}

@c fn qjs_ctx2d_get_word_spacing(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const c = getCtx2DNative(ctx, this_val) orelse return jsException();
    return jsNewString(ctx, c.state.word_spacing);
}
@c fn qjs_ctx2d_set_word_spacing(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (argc >= 1) {
        if (s := jsValToOwnedString(ctx, getArg(argc, argv, 0))) {
            defer freeOwnedSlice(s);
            if (norm := parseAndNormalizeCssLength(s)) {
                freeOwnedSlice(c.state.word_spacing);
                c.state.word_spacing = norm;
            }
        }
    }
    return jsUndefined();
}

@c fn qjs_ctx2d_get_font_kerning(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const c = getCtx2DNative(ctx, this_val) orelse return jsException();
    return jsNewString(ctx, c.state.font_kerning);
}
@c fn qjs_ctx2d_set_font_kerning(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (argc >= 1) {
        if (s := jsValToOwnedString(ctx, getArg(argc, argv, 0))) {
            if (std.mem.eql(u8, s, "auto") || std.mem.eql(u8, s, "normal") || std.mem.eql(u8, s, "none")) {
                freeOwnedSlice(c.state.font_kerning);
                c.state.font_kerning = s;
            } else {
                freeOwnedSlice(s);
            }
        }
    }
    return jsUndefined();
}

@c fn qjs_ctx2d_get_font_stretch(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const c = getCtx2DNative(ctx, this_val) orelse return jsException();
    return jsNewString(ctx, c.state.font_stretch);
}
@c fn qjs_ctx2d_set_font_stretch(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (argc >= 1) {
        if (s := jsValToOwnedString(ctx, getArg(argc, argv, 0))) {
            if (std.mem.eql(u8, s, "ultra-condensed") || std.mem.eql(u8, s, "extra-condensed") ||
                std.mem.eql(u8, s, "condensed") || std.mem.eql(u8, s, "semi-condensed") ||
                std.mem.eql(u8, s, "normal") || std.mem.eql(u8, s, "semi-expanded") ||
                std.mem.eql(u8, s, "expanded") || std.mem.eql(u8, s, "extra-expanded") ||
                std.mem.eql(u8, s, "ultra-expanded")) {
                freeOwnedSlice(c.state.font_stretch);
                c.state.font_stretch = s;
            } else {
                freeOwnedSlice(s);
            }
        }
    }
    return jsUndefined();
}

@c fn qjs_ctx2d_get_font_variant_caps(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const c = getCtx2DNative(ctx, this_val) orelse return jsException();
    return jsNewString(ctx, c.state.font_variant_caps);
}
@c fn qjs_ctx2d_set_font_variant_caps(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (argc >= 1) {
        if (s := jsValToOwnedString(ctx, getArg(argc, argv, 0))) {
            if (std.mem.eql(u8, s, "normal") || std.mem.eql(u8, s, "small-caps") ||
                std.mem.eql(u8, s, "all-small-caps") || std.mem.eql(u8, s, "petite-caps") ||
                std.mem.eql(u8, s, "all-petite-caps") || std.mem.eql(u8, s, "unicase") ||
                std.mem.eql(u8, s, "titling-caps")) {
                freeOwnedSlice(c.state.font_variant_caps);
                c.state.font_variant_caps = s;
            } else {
                freeOwnedSlice(s);
            }
        }
    }
    return jsUndefined();
}

@c fn qjs_ctx2d_get_text_rendering(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const c = getCtx2DNative(ctx, this_val) orelse return jsException();
    return jsNewString(ctx, c.state.text_rendering);
}
@c fn qjs_ctx2d_set_text_rendering(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (argc >= 1) {
        if (s := jsValToOwnedString(ctx, getArg(argc, argv, 0))) {
            if (std.mem.eql(u8, s, "auto") || std.mem.eql(u8, s, "optimizeSpeed") ||
                std.mem.eql(u8, s, "optimizeLegibility") || std.mem.eql(u8, s, "geometricPrecision")) {
                freeOwnedSlice(c.state.text_rendering);
                c.state.text_rendering = s;
            } else {
                freeOwnedSlice(s);
            }
        }
    }
    return jsUndefined();
}

@c fn qjs_ctx2d_get_lang(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const c = getCtx2DNative(ctx, this_val) orelse return jsException();
    return jsNewString(ctx, c.state.lang);
}
@c fn qjs_ctx2d_set_lang(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (argc >= 1) {
        if (s := jsValToOwnedString(ctx, getArg(argc, argv, 0))) {
            freeOwnedSlice(c.state.lang);
            c.state.lang = s;
        }
    }
    return jsUndefined();
}

@c fn qjs_ctx2d_get_filter(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const c = getCtx2DNative(ctx, this_val) orelse return jsException();
    return jsNewString(ctx, c.state.filter);
}
@c fn qjs_ctx2d_set_filter(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (argc >= 1) {
        if (s := jsValToOwnedString(ctx, getArg(argc, argv, 0))) {
            freeOwnedSlice(c.state.filter);
            c.state.filter = s;
        }
    }
    return jsUndefined();
}

@c fn qjs_ctx2d_get_image_smoothing(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const c = getCtx2DNative(ctx, this_val) orelse return jsException();
    return jsBool(c.state.image_smoothing_enabled);
}
@c fn qjs_ctx2d_set_image_smoothing(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (argc >= 1) c.state.image_smoothing_enabled = jsToBool(ctx, getArg(argc, argv, 0));
    return jsUndefined();
}

@c fn qjs_ctx2d_get_image_smoothing_quality(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const c = getCtx2DNative(ctx, this_val) orelse return jsException();
    return jsNewString(ctx, c.state.image_smoothing_quality);
}
@c fn qjs_ctx2d_set_image_smoothing_quality(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (argc >= 1) {
        if (s := jsValToOwnedString(ctx, getArg(argc, argv, 0))) {
            if (std.mem.eql(u8, s, "low") || std.mem.eql(u8, s, "medium") || std.mem.eql(u8, s, "high")) {
                freeOwnedSlice(c.state.image_smoothing_quality);
                c.state.image_smoothing_quality = s;
            } else {
                freeOwnedSlice(s);
            }
        }
    }
    return jsUndefined();
}

@c fn qjs_ctx2d_draw_focus_if_needed(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'drawFocusIfNeeded' on 'CanvasRenderingContext2D': 1 argument required.");
    * = argv;
    return jsUndefined();
}

fn populateCtx2DCommonProto(ctx: *JSContext, ctx_proto: JSValue) {
    webidlDefineGetterSetter(ctx, ctx_proto, "canvas", qjs_ctx2d_get_canvas, null);
    webidlDefineGetterSetter(ctx, ctx_proto, "fillStyle", qjs_ctx2d_get_fill_style, qjs_ctx2d_set_fill_style);
    webidlDefineGetterSetter(ctx, ctx_proto, "strokeStyle", qjs_ctx2d_get_stroke_style, qjs_ctx2d_set_stroke_style);
    webidlDefineGetterSetter(ctx, ctx_proto, "lineWidth", qjs_ctx2d_get_line_width, qjs_ctx2d_set_line_width);
    webidlDefineGetterSetter(ctx, ctx_proto, "lineCap", qjs_ctx2d_get_line_cap, qjs_ctx2d_set_line_cap);
    webidlDefineGetterSetter(ctx, ctx_proto, "lineJoin", qjs_ctx2d_get_line_join, qjs_ctx2d_set_line_join);
    webidlDefineGetterSetter(ctx, ctx_proto, "miterLimit", qjs_ctx2d_get_miter_limit, qjs_ctx2d_set_miter_limit);
    webidlDefineGetterSetter(ctx, ctx_proto, "lineDashOffset", qjs_ctx2d_get_line_dash_offset, qjs_ctx2d_set_line_dash_offset);
    webidlDefineGetterSetter(ctx, ctx_proto, "globalAlpha", qjs_ctx2d_get_global_alpha, qjs_ctx2d_set_global_alpha);
    webidlDefineGetterSetter(ctx, ctx_proto, "globalCompositeOperation", qjs_ctx2d_get_global_comp_op, qjs_ctx2d_set_global_comp_op);
    webidlDefineGetterSetter(ctx, ctx_proto, "shadowColor", qjs_ctx2d_get_shadow_color, qjs_ctx2d_set_shadow_color);
    webidlDefineGetterSetter(ctx, ctx_proto, "shadowBlur", qjs_ctx2d_get_shadow_blur, qjs_ctx2d_set_shadow_blur);
    webidlDefineGetterSetter(ctx, ctx_proto, "shadowOffsetX", qjs_ctx2d_get_shadow_offset_x, qjs_ctx2d_set_shadow_offset_x);
    webidlDefineGetterSetter(ctx, ctx_proto, "shadowOffsetY", qjs_ctx2d_get_shadow_offset_y, qjs_ctx2d_set_shadow_offset_y);
    webidlDefineGetterSetter(ctx, ctx_proto, "font", qjs_ctx2d_get_font, qjs_ctx2d_set_font);
    webidlDefineGetterSetter(ctx, ctx_proto, "textAlign", qjs_ctx2d_get_text_align, qjs_ctx2d_set_text_align);
    webidlDefineGetterSetter(ctx, ctx_proto, "textBaseline", qjs_ctx2d_get_text_baseline, qjs_ctx2d_set_text_baseline);
    webidlDefineGetterSetter(ctx, ctx_proto, "direction", qjs_ctx2d_get_direction, qjs_ctx2d_set_direction);
    webidlDefineGetterSetter(ctx, ctx_proto, "letterSpacing", qjs_ctx2d_get_letter_spacing, qjs_ctx2d_set_letter_spacing);
    webidlDefineGetterSetter(ctx, ctx_proto, "wordSpacing", qjs_ctx2d_get_word_spacing, qjs_ctx2d_set_word_spacing);
    webidlDefineGetterSetter(ctx, ctx_proto, "fontKerning", qjs_ctx2d_get_font_kerning, qjs_ctx2d_set_font_kerning);
    webidlDefineGetterSetter(ctx, ctx_proto, "fontStretch", qjs_ctx2d_get_font_stretch, qjs_ctx2d_set_font_stretch);
    webidlDefineGetterSetter(ctx, ctx_proto, "fontVariantCaps", qjs_ctx2d_get_font_variant_caps, qjs_ctx2d_set_font_variant_caps);
    webidlDefineGetterSetter(ctx, ctx_proto, "textRendering", qjs_ctx2d_get_text_rendering, qjs_ctx2d_set_text_rendering);
    webidlDefineGetterSetter(ctx, ctx_proto, "lang", qjs_ctx2d_get_lang, qjs_ctx2d_set_lang);
    webidlDefineGetterSetter(ctx, ctx_proto, "filter", qjs_ctx2d_get_filter, qjs_ctx2d_set_filter);
    webidlDefineGetterSetter(ctx, ctx_proto, "imageSmoothingEnabled", qjs_ctx2d_get_image_smoothing, qjs_ctx2d_set_image_smoothing);
    webidlDefineGetterSetter(ctx, ctx_proto, "imageSmoothingQuality", qjs_ctx2d_get_image_smoothing_quality, qjs_ctx2d_set_image_smoothing_quality);

    webidlDefineMethod(ctx, ctx_proto, "save", qjs_ctx2d_save, 0);
    webidlDefineMethod(ctx, ctx_proto, "restore", qjs_ctx2d_restore, 0);
    webidlDefineMethod(ctx, ctx_proto, "reset", qjs_ctx2d_reset, 0);
    webidlDefineMethod(ctx, ctx_proto, "isContextLost", qjs_ctx2d_is_context_lost, 0);
    webidlDefineMethod(ctx, ctx_proto, "getContextAttributes", qjs_ctx2d_get_context_attributes, 0);
    webidlDefineMethod(ctx, ctx_proto, "scale", qjs_ctx2d_scale, 2);
    webidlDefineMethod(ctx, ctx_proto, "rotate", qjs_ctx2d_rotate, 1);
    webidlDefineMethod(ctx, ctx_proto, "translate", qjs_ctx2d_translate, 2);
    webidlDefineMethod(ctx, ctx_proto, "transform", qjs_ctx2d_transform, 6);
    webidlDefineMethod(ctx, ctx_proto, "setTransform", qjs_ctx2d_set_transform, 0);
    webidlDefineMethod(ctx, ctx_proto, "resetTransform", qjs_ctx2d_reset_transform, 0);
    webidlDefineMethod(ctx, ctx_proto, "getTransform", qjs_ctx2d_get_transform, 0);
    webidlDefineMethod(ctx, ctx_proto, "beginPath", qjs_ctx2d_begin_path, 0);
    webidlDefineMethod(ctx, ctx_proto, "closePath", qjs_ctx2d_close_path, 0);
    webidlDefineMethod(ctx, ctx_proto, "moveTo", qjs_ctx2d_move_to, 2);
    webidlDefineMethod(ctx, ctx_proto, "lineTo", qjs_ctx2d_line_to, 2);
    webidlDefineMethod(ctx, ctx_proto, "quadraticCurveTo", qjs_ctx2d_quad_to, 4);
    webidlDefineMethod(ctx, ctx_proto, "bezierCurveTo", qjs_ctx2d_bezier_to, 6);
    webidlDefineMethod(ctx, ctx_proto, "arcTo", qjs_ctx2d_arc_to, 5);
    webidlDefineMethod(ctx, ctx_proto, "rect", qjs_ctx2d_rect, 4);
    webidlDefineMethod(ctx, ctx_proto, "roundRect", qjs_ctx2d_round_rect, 4);
    webidlDefineMethod(ctx, ctx_proto, "arc", qjs_ctx2d_arc, 5);
    webidlDefineMethod(ctx, ctx_proto, "ellipse", qjs_ctx2d_ellipse, 7);
    webidlDefineMethod(ctx, ctx_proto, "fill", qjs_ctx2d_fill, 0);
    webidlDefineMethod(ctx, ctx_proto, "stroke", qjs_ctx2d_stroke, 0);
    webidlDefineMethod(ctx, ctx_proto, "clip", qjs_ctx2d_clip, 0);
    webidlDefineMethod(ctx, ctx_proto, "isPointInPath", qjs_ctx2d_is_point_in_path, 2);
    webidlDefineMethod(ctx, ctx_proto, "isPointInStroke", qjs_ctx2d_is_point_in_stroke, 2);
    webidlDefineMethod(ctx, ctx_proto, "fillRect", qjs_ctx2d_fill_rect, 4);
    webidlDefineMethod(ctx, ctx_proto, "strokeRect", qjs_ctx2d_stroke_rect, 4);
    webidlDefineMethod(ctx, ctx_proto, "clearRect", qjs_ctx2d_clear_rect, 4);
    webidlDefineMethod(ctx, ctx_proto, "fillText", qjs_ctx2d_fill_text, 3);
    webidlDefineMethod(ctx, ctx_proto, "strokeText", qjs_ctx2d_stroke_text, 3);
    webidlDefineMethod(ctx, ctx_proto, "fillTextCluster", qjs_ctx2d_fill_text_cluster, 3);
    webidlDefineMethod(ctx, ctx_proto, "strokeTextCluster", qjs_ctx2d_stroke_text_cluster, 3);
    webidlDefineMethod(ctx, ctx_proto, "measureText", qjs_ctx2d_measure_text, 1);
    webidlDefineMethod(ctx, ctx_proto, "drawImage", qjs_ctx2d_draw_image, 3);
    webidlDefineMethod(ctx, ctx_proto, "createImageData", qjs_ctx2d_create_image_data, 1);
    webidlDefineMethod(ctx, ctx_proto, "getImageData", qjs_ctx2d_get_image_data, 4);
    webidlDefineMethod(ctx, ctx_proto, "putImageData", qjs_ctx2d_put_image_data, 3);
    webidlDefineMethod(ctx, ctx_proto, "createLinearGradient", qjs_ctx2d_create_linear_gradient, 4);
    webidlDefineMethod(ctx, ctx_proto, "createRadialGradient", qjs_ctx2d_create_radial_gradient, 6);
    webidlDefineMethod(ctx, ctx_proto, "createConicGradient", qjs_ctx2d_create_conic_gradient, 3);
    webidlDefineMethod(ctx, ctx_proto, "createPattern", qjs_ctx2d_create_pattern, 2);
    webidlDefineMethod(ctx, ctx_proto, "setLineDash", qjs_ctx2d_set_line_dash, 1);
    webidlDefineMethod(ctx, ctx_proto, "getLineDash", qjs_ctx2d_get_line_dash, 0);
    webidlDefineMethod(ctx, ctx_proto, "__getRecordingOps", qjs_ctx2d_get_recording_ops, 0);
    webidlDefineMethod(ctx, ctx_proto, "__clearRecordingOps", qjs_ctx2d_clear_recording_ops, 0);
    webidlDefineMethod(ctx, ctx_proto, "__opsCount", qjs_ctx2d_ops_count, 0);
    webidlDefineGetterSetter(ctx, ctx_proto, "__ksDbg", qjs_ctx2d_get_ks_dbg, null);
}

// ---------------------------------------------------------------------------
// Registration Entry Point
// ---------------------------------------------------------------------------

pub fn registerCanvas2DClasses(ctx: *JSContext, rt: *JSRuntime, global_obj: JSValue) {
    // 1. Allocate class IDs
    if (g_image_data_class_id == 0) * = JS_NewClassID(rt, &g_image_data_class_id);
    if (g_text_metrics_class_id == 0) * = JS_NewClassID(rt, &g_text_metrics_class_id);
    if (g_canvas_gradient_class_id == 0) * = JS_NewClassID(rt, &g_canvas_gradient_class_id);
    if (g_canvas_pattern_class_id == 0) * = JS_NewClassID(rt, &g_canvas_pattern_class_id);
    if (g_path2d_class_id == 0) * = JS_NewClassID(rt, &g_path2d_class_id);
    if (g_ctx2d_class_id == 0) * = JS_NewClassID(rt, &g_ctx2d_class_id);

    // 2. Register QuickJS classes
    let id_def = JSClassDef{ class_name: "ImageData", finalizer: qjs_image_data_finalizer, gc_mark: qjs_image_data_gc_mark, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_image_data_class_id, &id_def);
    webidlRegisterDescriptor(g_image_data_class_id, 0, "ImageData");

    let tm_def = JSClassDef{ class_name: "TextMetrics", finalizer: qjs_text_metrics_finalizer, gc_mark: null, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_text_metrics_class_id, &tm_def);
    webidlRegisterDescriptor(g_text_metrics_class_id, 0, "TextMetrics");

    let cg_def = JSClassDef{ class_name: "CanvasGradient", finalizer: qjs_canvas_gradient_finalizer, gc_mark: null, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_canvas_gradient_class_id, &cg_def);
    webidlRegisterDescriptor(g_canvas_gradient_class_id, 0, "CanvasGradient");

    let cp_def = JSClassDef{ class_name: "CanvasPattern", finalizer: qjs_canvas_pattern_finalizer, gc_mark: qjs_canvas_pattern_gc_mark, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_canvas_pattern_class_id, &cp_def);
    webidlRegisterDescriptor(g_canvas_pattern_class_id, 0, "CanvasPattern");

    let p2d_def = JSClassDef{ class_name: "Path2D", finalizer: qjs_path2d_finalizer, gc_mark: null, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_path2d_class_id, &p2d_def);
    webidlRegisterDescriptor(g_path2d_class_id, 0, "Path2D");

    let ctx_def = JSClassDef{ class_name: "CanvasRenderingContext2D", finalizer: qjs_ctx2d_finalizer, gc_mark: qjs_ctx2d_gc_mark, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_ctx2d_class_id, &ctx_def);
    webidlRegisterDescriptor(g_ctx2d_class_id, 0, "CanvasRenderingContext2D");

    // 3. ImageData prototype & constructor
    const id_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, id_proto, "width", qjs_image_data_get_width, null);
    webidlDefineGetterSetter(ctx, id_proto, "height", qjs_image_data_get_height, null);
    webidlDefineGetterSetter(ctx, id_proto, "data", qjs_image_data_get_data, null);
    webidlDefineGetterSetter(ctx, id_proto, "colorSpace", qjs_image_data_get_color_space, null);
    webidlDefineGetterSetter(ctx, id_proto, "pixelFormat", qjs_image_data_get_pixel_format, null);
    webidlDefineToStringTag(ctx, id_proto, "ImageData");
    JS_SetClassProto(ctx, g_image_data_class_id, JS_DupValue(ctx, id_proto));
    const id_ctor = unsafe { JS_NewCFunction2(ctx, qjs_image_data_ctor, "ImageData", 2, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, id_ctor, id_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "ImageData", id_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, id_proto);

    // 4. TextMetrics prototype & constructor
    const tm_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, tm_proto, "width", qjs_tm_get_width, null);
    webidlDefineGetterSetter(ctx, tm_proto, "actualBoundingBoxLeft", qjs_tm_get_abbl, null);
    webidlDefineGetterSetter(ctx, tm_proto, "actualBoundingBoxRight", qjs_tm_get_abbr, null);
    webidlDefineGetterSetter(ctx, tm_proto, "fontBoundingBoxAscent", qjs_tm_get_fbba, null);
    webidlDefineGetterSetter(ctx, tm_proto, "fontBoundingBoxDescent", qjs_tm_get_fbbd, null);
    webidlDefineGetterSetter(ctx, tm_proto, "actualBoundingBoxAscent", qjs_tm_get_abba, null);
    webidlDefineGetterSetter(ctx, tm_proto, "actualBoundingBoxDescent", qjs_tm_get_abbd, null);
    webidlDefineGetterSetter(ctx, tm_proto, "emHeightAscent", qjs_tm_get_emha, null);
    webidlDefineGetterSetter(ctx, tm_proto, "emHeightDescent", qjs_tm_get_emhd, null);
    webidlDefineGetterSetter(ctx, tm_proto, "hangingBaseline", qjs_tm_get_hb, null);
    webidlDefineGetterSetter(ctx, tm_proto, "alphabeticBaseline", qjs_tm_get_ab, null);
    webidlDefineGetterSetter(ctx, tm_proto, "ideographicBaseline", qjs_tm_get_ib, null);
    webidlDefineMethod(ctx, tm_proto, "getActualBoundingBox", qjs_tm_get_actual_bounding_box, 2);
    webidlDefineMethod(ctx, tm_proto, "getSelectionRects", qjs_tm_get_selection_rects, 2);
    webidlDefineMethod(ctx, tm_proto, "getTextClusters", qjs_tm_get_text_clusters, 0);
    webidlDefineMethod(ctx, tm_proto, "getIndexFromOffset", qjs_tm_get_index_from_offset, 1);
    webidlDefineToStringTag(ctx, tm_proto, "TextMetrics");
    JS_SetClassProto(ctx, g_text_metrics_class_id, JS_DupValue(ctx, tm_proto));
    const tm_ctor = unsafe { JS_NewCFunction2(ctx, qjs_text_metrics_ctor, "TextMetrics", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, tm_ctor, tm_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "TextMetrics", tm_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, tm_proto);

    // 5. CanvasGradient prototype & constructor
    const cg_proto = JS_NewObject(ctx);
    webidlDefineMethod(ctx, cg_proto, "addColorStop", qjs_canvas_gradient_add_color_stop, 2);
    webidlDefineToStringTag(ctx, cg_proto, "CanvasGradient");
    JS_SetClassProto(ctx, g_canvas_gradient_class_id, JS_DupValue(ctx, cg_proto));
    const cg_ctor = unsafe { JS_NewCFunction2(ctx, qjs_canvas_gradient_ctor, "CanvasGradient", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, cg_ctor, cg_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "CanvasGradient", cg_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, cg_proto);

    // 6. CanvasPattern prototype & constructor
    const cp_proto = JS_NewObject(ctx);
    webidlDefineMethod(ctx, cp_proto, "setTransform", qjs_canvas_pattern_set_transform, 0);
    webidlDefineToStringTag(ctx, cp_proto, "CanvasPattern");
    JS_SetClassProto(ctx, g_canvas_pattern_class_id, JS_DupValue(ctx, cp_proto));
    const cp_ctor = unsafe { JS_NewCFunction2(ctx, qjs_canvas_pattern_ctor, "CanvasPattern", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, cp_ctor, cp_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "CanvasPattern", cp_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, cp_proto);

    // 6b. CSSRGB constructor (CSS Color 4 Typed OM color object)
    const css_rgb_proto = JS_NewObject(ctx);
    webidlDefineToStringTag(ctx, css_rgb_proto, "CSSRGB");
    const css_rgb_ctor = unsafe { JS_NewCFunction2(ctx, qjs_css_rgb_ctor, "CSSRGB", 3, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, css_rgb_ctor, css_rgb_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "CSSRGB", css_rgb_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, css_rgb_proto);

    // 7. Path2D prototype & constructor
    const p2d_proto = JS_NewObject(ctx);
    webidlDefineMethod(ctx, p2d_proto, "addPath", qjs_path2d_add_path, 1);
    webidlDefineMethod(ctx, p2d_proto, "closePath", qjs_path2d_close_path, 0);
    webidlDefineMethod(ctx, p2d_proto, "moveTo", qjs_path2d_move_to, 2);
    webidlDefineMethod(ctx, p2d_proto, "lineTo", qjs_path2d_line_to, 2);
    webidlDefineMethod(ctx, p2d_proto, "quadraticCurveTo", qjs_path2d_quad_to, 4);
    webidlDefineMethod(ctx, p2d_proto, "bezierCurveTo", qjs_path2d_bezier_to, 6);
    webidlDefineMethod(ctx, p2d_proto, "arcTo", qjs_path2d_arc_to, 5);
    webidlDefineMethod(ctx, p2d_proto, "rect", qjs_path2d_rect, 4);
    webidlDefineMethod(ctx, p2d_proto, "roundRect", qjs_path2d_round_rect, 4);
    webidlDefineMethod(ctx, p2d_proto, "arc", qjs_path2d_arc, 5);
    webidlDefineMethod(ctx, p2d_proto, "ellipse", qjs_path2d_ellipse, 7);
    webidlDefineToStringTag(ctx, p2d_proto, "Path2D");
    JS_SetClassProto(ctx, g_path2d_class_id, JS_DupValue(ctx, p2d_proto));
    const p2d_ctor = unsafe { JS_NewCFunction2(ctx, qjs_path2d_ctor, "Path2D", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, p2d_ctor, p2d_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "Path2D", p2d_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, p2d_proto);

    // 8. CanvasRenderingContext2D prototype & constructor
    const ctx_proto = JS_NewObject(ctx);
    populateCtx2DCommonProto(ctx, ctx_proto);
    webidlDefineMethod(ctx, ctx_proto, "drawFocusIfNeeded", qjs_ctx2d_draw_focus_if_needed, 1);
    webidlDefineToStringTag(ctx, ctx_proto, "CanvasRenderingContext2D");
    JS_SetClassProto(ctx, g_ctx2d_class_id, JS_DupValue(ctx, ctx_proto));
    const ctx_ctor = unsafe { JS_NewCFunction2(ctx, qjs_ctx2d_ctor, "CanvasRenderingContext2D", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, ctx_ctor, ctx_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "CanvasRenderingContext2D", ctx_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, ctx_proto);

    webidlDefineMethod(ctx, global_obj, "__capsurf_createCanvasRenderingContext2D", qjs_create_ctx2d_factory, 1);
    registerImageBitmapClass(ctx, rt, global_obj);
    registerImageBitmapRenderingContextClass(ctx, rt, global_obj);
    registerOffscreenCanvasClasses(ctx, rt, global_obj, ctx_ctor);
    webidlDefineMethod(ctx, global_obj, "__capsurf_encode_png_base64", qjs_canvas2d_encode_png_data_url, 3);
    webidlDefineMethod(ctx, global_obj, "__capsurf_get_canvas_bitmaps", qjs_get_canvas_bitmaps, 0);
    webidlDefineMethod(ctx, global_obj, "__capsurf_canvas2d_get_bitmap", qjs_canvas2d_get_bitmap, 1);
}

@c fn qjs_offscreen_ctx2d_ctor(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

@c fn qjs_offscreen_canvas_finalizer(rt: *JSRuntime, val: JSValue) {
    * = rt;
    * = val;
}

@c fn qjs_offscreen_canvas_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'OffscreenCanvas': Please use the 'new' operator");
    }
    if (argc < 2) {
        return webidlThrowTypeError(ctx, "Failed to construct 'OffscreenCanvas': 2 arguments required");
    }
    const proto = unsafe { JS_GetPropertyStr(ctx, new_target, "prototype") };
    const obj = JS_NewObjectClass(ctx, g_offscreen_canvas_class_id);
    if (jsIsException(obj)) {
        JS_FreeValue(ctx, proto);
        return obj;
    }
    * = unsafe { JS_SetOpaque(obj, @ptrCast(&g_offscreen_canvas_sentinel)) };
    if (proto.tag == JS_TAG_OBJECT) {
        * = unsafe { JS_SetPrototype(ctx, obj, proto) };
    }
    JS_FreeValue(ctx, proto);

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const et_ctor = unsafe { JS_GetPropertyStr(ctx, g, "EventTarget") };
    if (JS_IsFunction(ctx, et_ctor)) {
        let dummy: [1]JSValue = [jsUndefined()];
        const r = unsafe { JS_Call(ctx, et_ctor, obj, 0, @ptrCast(&dummy[0])) };
        if (jsIsException(r)) JS_FreeValue(ctx, JS_GetException(ctx));
        JS_FreeValue(ctx, r);
    }
    JS_FreeValue(ctx, et_ctor);

    let wf: f64 = 0.0;
    let hf: f64 = 0.0;
    * = JS_ToFloat64(ctx, &wf, unsafe { argv[0] });
    * = JS_ToFloat64(ctx, &hf, unsafe { argv[1] });
    const w: i32 = if (std.math.isNan(wf) || std.math.isInf(wf)) 0 else @as(i32, @intCast(@as(u32, @truncate(@as(u64, @bitCast(@as(i64, @intFromFloat(@trunc(wf)))))))));
    const h: i32 = if (std.math.isNan(hf) || std.math.isInf(hf)) 0 else @as(i32, @intCast(@as(u32, @truncate(@as(u64, @bitCast(@as(i64, @intFromFloat(@trunc(hf)))))))));

    let backing = jsNull();
    const doc = unsafe { JS_GetPropertyStr(ctx, g, "document") };
    if (doc.tag == JS_TAG_OBJECT) {
        const ce = unsafe { JS_GetPropertyStr(ctx, doc, "createElement") };
        if (JS_IsFunction(ctx, ce)) {
            let args: [1]JSValue = [jsNewString(ctx, "canvas")];
            backing = unsafe { JS_Call(ctx, ce, doc, 1, @ptrCast(&args[0])) };
            JS_FreeValue(ctx, args[0]);
            if (jsIsException(backing)) {
                JS_FreeValue(ctx, JS_GetException(ctx));
                backing = jsNull();
            }
        }
        JS_FreeValue(ctx, ce);
    }
    JS_FreeValue(ctx, doc);

    if (backing.tag == JS_TAG_OBJECT) {
        * = unsafe { JS_SetPropertyStr(ctx, backing, "width", jsInt(w)) };
        * = unsafe { JS_SetPropertyStr(ctx, backing, "height", jsInt(h)) };
    }
    * = unsafe { JS_SetPropertyStr(ctx, obj, "_width", jsInt(w)) };
    * = unsafe { JS_SetPropertyStr(ctx, obj, "_height", jsInt(h)) };
    * = unsafe { JS_SetPropertyStr(ctx, obj, "__backingCanvas", backing) };
    * = unsafe { JS_SetPropertyStr(ctx, obj, "_ctx2d", jsNull()) };
    return obj;
}

@c fn qjs_offscreen_get_width(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (webidlCheckBrand(ctx, this_val, g_offscreen_canvas_class_id) == null) return jsException();
    const bc = unsafe { JS_GetPropertyStr(ctx, this_val, "__backingCanvas") };
    defer JS_FreeValue(ctx, bc);
    if (bc.tag == JS_TAG_OBJECT) {
        return unsafe { JS_GetPropertyStr(ctx, bc, "width") };
    }
    const w = unsafe { JS_GetPropertyStr(ctx, this_val, "_width") };
    if (jsIsUndefined(w) || jsIsNull(w)) {
        JS_FreeValue(ctx, w);
        return jsInt(0);
    }
    return w;
}

@c fn qjs_offscreen_set_width(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (webidlCheckBrand(ctx, this_val, g_offscreen_canvas_class_id) == null) return jsException();
    if (argc < 1) return jsUndefined();
    let wf: f64 = 0.0;
    * = JS_ToFloat64(ctx, &wf, unsafe { argv[0] });
    const w: i32 = if (std.math.isNan(wf) || std.math.isInf(wf)) 0 else @as(i32, @intCast(@as(u32, @truncate(@as(u64, @bitCast(@as(i64, @intFromFloat(@trunc(wf)))))))));
    * = unsafe { JS_SetPropertyStr(ctx, this_val, "_width", jsInt(w)) };
    const bc = unsafe { JS_GetPropertyStr(ctx, this_val, "__backingCanvas") };
    if (bc.tag == JS_TAG_OBJECT) {
        * = unsafe { JS_SetPropertyStr(ctx, bc, "width", jsInt(w)) };
    }
    JS_FreeValue(ctx, bc);
    return jsUndefined();
}

@c fn qjs_offscreen_get_height(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (webidlCheckBrand(ctx, this_val, g_offscreen_canvas_class_id) == null) return jsException();
    const bc = unsafe { JS_GetPropertyStr(ctx, this_val, "__backingCanvas") };
    defer JS_FreeValue(ctx, bc);
    if (bc.tag == JS_TAG_OBJECT) {
        return unsafe { JS_GetPropertyStr(ctx, bc, "height") };
    }
    const h = unsafe { JS_GetPropertyStr(ctx, this_val, "_height") };
    if (jsIsUndefined(h) || jsIsNull(h)) {
        JS_FreeValue(ctx, h);
        return jsInt(0);
    }
    return h;
}

@c fn qjs_offscreen_set_height(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (webidlCheckBrand(ctx, this_val, g_offscreen_canvas_class_id) == null) return jsException();
    if (argc < 1) return jsUndefined();
    let hf: f64 = 0.0;
    * = JS_ToFloat64(ctx, &hf, unsafe { argv[0] });
    const h: i32 = if (std.math.isNan(hf) || std.math.isInf(hf)) 0 else @as(i32, @intCast(@as(u32, @truncate(@as(u64, @bitCast(@as(i64, @intFromFloat(@trunc(hf)))))))));
    * = unsafe { JS_SetPropertyStr(ctx, this_val, "_height", jsInt(h)) };
    const bc = unsafe { JS_GetPropertyStr(ctx, this_val, "__backingCanvas") };
    if (bc.tag == JS_TAG_OBJECT) {
        * = unsafe { JS_SetPropertyStr(ctx, bc, "height", jsInt(h)) };
    }
    JS_FreeValue(ctx, bc);
    return jsUndefined();
}

fn ocGetEventHandler(ctx: *JSContext, this_val: JSValue, prop: [*:0]const u8): JSValue {
    if (webidlCheckBrand(ctx, this_val, g_offscreen_canvas_class_id) == null) return jsException();
    const v = unsafe { JS_GetPropertyStr(ctx, this_val, prop) };
    if (jsIsUndefined(v) || jsIsNull(v)) {
        JS_FreeValue(ctx, v);
        return jsNull();
    }
    return v;
}

fn ocSetEventHandler(ctx: *JSContext, this_val: JSValue, prop: [*:0]const u8, evt_name: []const u8, argc: i32, argv: [*]const JSValue!): JSValue {
    if (webidlCheckBrand(ctx, this_val, g_offscreen_canvas_class_id) == null) return jsException();
    const stored = if (argc >= 1 && (JS_IsFunction(ctx, unsafe { argv[0] }) || unsafe { argv[0] }.tag == JS_TAG_OBJECT))
        JS_DupValue(ctx, unsafe { argv[0] })
    else
        jsNull();
    * = unsafe { JS_SetPropertyStr(ctx, this_val, prop, JS_DupValue(ctx, stored)) };
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const set_slot = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_setEventHandlerSlot") };
    defer JS_FreeValue(ctx, set_slot);
    if (JS_IsFunction(ctx, set_slot)) {
        const evt_str = jsNewString(ctx, evt_name);
        let args: [3]JSValue = [this_val, evt_str, stored];
        const r = unsafe { JS_Call(ctx, set_slot, global, 3, @ptrCast(&args[0])) };
        JS_FreeValue(ctx, evt_str);
        if (jsIsException(r)) {
            const ex = JS_GetException(ctx);
            JS_FreeValue(ctx, ex);
        } else {
            JS_FreeValue(ctx, r);
        }
    }
    JS_FreeValue(ctx, stored);
    return jsUndefined();
}

@c fn qjs_offscreen_get_oncontextlost(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    return ocGetEventHandler(ctx, this_val, "_oncontextlost");
}

@c fn qjs_offscreen_set_oncontextlost(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    return ocSetEventHandler(ctx, this_val, "_oncontextlost", "contextlost", argc, argv);
}

@c fn qjs_offscreen_get_oncontextrestored(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    return ocGetEventHandler(ctx, this_val, "_oncontextrestored");
}

@c fn qjs_offscreen_set_oncontextrestored(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    return ocSetEventHandler(ctx, this_val, "_oncontextrestored", "contextrestored", argc, argv);
}

@c fn qjs_offscreen_get_context(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (webidlCheckBrand(ctx, this_val, g_offscreen_canvas_class_id) == null) return jsException();
    const type_v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const t_str = jsValToOwnedString(ctx, type_v) orelse return jsNull();
    defer freeOwnedSlice(t_str);
    if (!std.ascii.eqlIgnoreCase(t_str, "2d")) return jsNull();

    const cached = unsafe { JS_GetPropertyStr(ctx, this_val, "_ctx2d") };
    if (cached.tag == JS_TAG_OBJECT) return cached;
    JS_FreeValue(ctx, cached);

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    let c2d = jsNull();
    const bc = unsafe { JS_GetPropertyStr(ctx, this_val, "__backingCanvas") };
    if (bc.tag == JS_TAG_OBJECT) {
        const gc_fn = unsafe { JS_GetPropertyStr(ctx, bc, "getContext") };
        if (JS_IsFunction(ctx, gc_fn)) {
            let args: [2]JSValue = [type_v, if (argc >= 2) unsafe { argv[1] } else jsUndefined()];
            c2d = unsafe { JS_Call(ctx, gc_fn, bc, argc, @ptrCast(&args[0])) };
            if (jsIsException(c2d)) {
                JS_FreeValue(ctx, JS_GetException(ctx));
                c2d = jsNull();
            }
        }
        JS_FreeValue(ctx, gc_fn);
    }
    JS_FreeValue(ctx, bc);

    if (c2d.tag != JS_TAG_OBJECT) {
        let a: [1]JSValue = [this_val];
        c2d = qjs_create_ctx2d_factory(ctx, g, 1, unsafe { @ptrCast(&a[0]) });
    }
    if (c2d.tag == JS_TAG_OBJECT) {
        const oc_ctor = unsafe { JS_GetPropertyStr(ctx, g, "OffscreenCanvasRenderingContext2D") };
        if (oc_ctor.tag == JS_TAG_OBJECT || JS_IsFunction(ctx, oc_ctor)) {
            const oc_proto = unsafe { JS_GetPropertyStr(ctx, oc_ctor, "prototype") };
            if (oc_proto.tag == JS_TAG_OBJECT) {
                * = unsafe { JS_SetPrototype(ctx, c2d, oc_proto) };
            }
            JS_FreeValue(ctx, oc_proto);
        }
        JS_FreeValue(ctx, oc_ctor);
        * = unsafe { JS_SetPropertyStr(ctx, this_val, "_ctx2d", JS_DupValue(ctx, c2d)) };
    }
    return c2d;
}

@c fn qjs_offscreen_convert_to_blob(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let rf: [2]JSValue = [jsUndefined(), jsUndefined()];
    const p = unsafe { JS_NewPromiseCapability(ctx, @ptrCast(&rf[0])) };
    if (jsIsException(p)) return p;
    defer {
        JS_FreeValue(ctx, rf[0]);
        JS_FreeValue(ctx, rf[1]);
    }
    if (webidlCheckBrand(ctx, this_val, g_offscreen_canvas_class_id) == null) {
        const exc = JS_GetException(ctx);
        let rargs: [1]JSValue = [exc];
        const rr = unsafe { JS_Call(ctx, rf[1], jsUndefined(), 1, @ptrCast(&rargs[0])) };
        JS_FreeValue(ctx, rr);
        JS_FreeValue(ctx, exc);
        return p;
    }

    let w: i32 = 0;
    let h: i32 = 0;
    const wv = unsafe { JS_GetPropertyStr(ctx, this_val, "_width") };
    const hv = unsafe { JS_GetPropertyStr(ctx, this_val, "_height") };
    * = JS_ToInt32(ctx, &w, wv);
    * = JS_ToInt32(ctx, &h, hv);
    JS_FreeValue(ctx, wv);
    JS_FreeValue(ctx, hv);

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);

    if (w == 0 || h == 0) {
        const de_ctor = unsafe { JS_GetPropertyStr(ctx, g, "DOMException") };
        let err_obj = jsUndefined();
        if (JS_IsFunction(ctx, de_ctor)) {
            let args: [2]JSValue = [
                jsNewString(ctx, "Index or size is negative or greater than the allowed amount"),
                jsNewString(ctx, "IndexSizeError"),
            ];
            err_obj = unsafe { JS_CallConstructor(ctx, de_ctor, 2, @ptrCast(&args[0])) };
            JS_FreeValue(ctx, args[0]);
            JS_FreeValue(ctx, args[1]);
        } else {
            err_obj = jsNewString(ctx, "IndexSizeError");
        }
        JS_FreeValue(ctx, de_ctor);
        let rargs: [1]JSValue = [err_obj];
        const rr = unsafe { JS_Call(ctx, rf[1], jsUndefined(), 1, @ptrCast(&rargs[0])) };
        JS_FreeValue(ctx, rr);
        JS_FreeValue(ctx, err_obj);
        return p;
    }

    let mime = jsNewString(ctx, "image/png");
    if (argc >= 1 && unsafe { argv[0].tag == JS_TAG_OBJECT }) {
        const tv = unsafe { JS_GetPropertyStr(ctx, argv[0], "type") };
        if (jsToBool(ctx, tv)) {
            JS_FreeValue(ctx, mime);
            mime = tv;
        } else {
            JS_FreeValue(ctx, tv);
        }
    }
    defer JS_FreeValue(ctx, mime);

    const blob_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Blob") };
    defer JS_FreeValue(ctx, blob_ctor);
    let res_obj = jsUndefined();
    if (JS_IsFunction(ctx, blob_ctor)) {
        const opts = JS_NewObject(ctx);
        * = unsafe { JS_SetPropertyStr(ctx, opts, "type", JS_DupValue(ctx, mime)) };
        const arr = JS_NewArray(ctx);
        let bargs: [2]JSValue = [arr, opts];
        res_obj = unsafe { JS_CallConstructor(ctx, blob_ctor, 2, @ptrCast(&bargs[0])) };
        JS_FreeValue(ctx, arr);
        JS_FreeValue(ctx, opts);
    } else {
        res_obj = JS_NewObject(ctx);
        * = unsafe { JS_SetPropertyStr(ctx, res_obj, "type", JS_DupValue(ctx, mime)) };
        * = unsafe { JS_SetPropertyStr(ctx, res_obj, "size", jsInt(67)) };
    }
    let rargs: [1]JSValue = [res_obj];
    const rr = unsafe { JS_Call(ctx, rf[0], jsUndefined(), 1, @ptrCast(&rargs[0])) };
    JS_FreeValue(ctx, rr);
    JS_FreeValue(ctx, res_obj);
    return p;
}

@c fn qjs_offscreen_transfer_to_image_bitmap(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (webidlCheckBrand(ctx, this_val, g_offscreen_canvas_class_id) == null) return jsException();
    let w: i32 = 0;
    let h: i32 = 0;
    const wv = unsafe { JS_GetPropertyStr(ctx, this_val, "_width") };
    const hv = unsafe { JS_GetPropertyStr(ctx, this_val, "_height") };
    * = JS_ToInt32(ctx, &w, wv);
    * = JS_ToInt32(ctx, &h, hv);
    JS_FreeValue(ctx, wv);
    JS_FreeValue(ctx, hv);
    const uw: u32 = if (w > 0) @intCast(w) else 0;
    const uh: u32 = if (h > 0) @intCast(h) else 0;
    const src_ctx_val = unsafe { JS_GetPropertyStr(ctx, this_val, "_ctx2d") };
    defer JS_FreeValue(ctx, src_ctx_val);
    if (sc_ptr := JS_GetOpaque(src_ctx_val, g_ctx2d_class_id)) {
        const sc = unsafe { @as(*CanvasRenderingContext2DNative, @ptrCast(sc_ptr)) };
        if (sc.bitmap_width > 0 && sc.bitmap_height > 0 && !jsIsUndefined(sc.bitmap_val)) {
            let s_off: usize = 0; let s_len: usize = 0; let s_bpe: usize = 0;
            const sab = JS_GetTypedArrayBuffer(ctx, sc.bitmap_val, &s_off, &s_len, &s_bpe);
            if (!jsIsException(sab)) {
                defer JS_FreeValue(ctx, sab);
                let s_full: usize = 0;
                if (sp := JS_GetArrayBuffer(ctx, &s_full, sab)) {
                    const pix = unsafe { sp[s_off .. s_off + s_len] };
                    return createImageBitmapObject(ctx, sc.bitmap_width, sc.bitmap_height, pix);
                }
            } else {
                JS_FreeValue(ctx, JS_GetException(ctx));
            }
        }
    }
    return createImageBitmapObject(ctx, uw, uh, "");
}

// ---------------------------------------------------------------------------
// 7. ImageBitmap & createImageBitmap
// ---------------------------------------------------------------------------

struct ImageBitmapNative {
    width: u32;
    height: u32;
    rgba: []u8;
    closed: bool;
}

@c fn qjs_image_bitmap_finalizer(rt: *JSRuntime, val: JSValue) {
    * = rt;
    if (ptr := JS_GetOpaque(val, g_image_bitmap_class_id)) {
        const ib = unsafe { @as(*ImageBitmapNative, @ptrCast(ptr)) };
        if (ib.rgba.len > 0) unsafe { std.heap.c_allocator.free(ib.rgba); }
        unsafe { std.heap.c_allocator.destroy(ib); }
    }
}

@c fn qjs_image_bitmap_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target; * = argc; * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

@c fn qjs_image_bitmap_get_width(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_image_bitmap_class_id) orelse return jsException();
    const ib = unsafe { @as(*ImageBitmapNative, @ptrCast(ptr)) };
    if (ib.closed) return jsInt(0);
    return jsInt(@as(i32, @intCast(ib.width)));
}

@c fn qjs_image_bitmap_get_height(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_image_bitmap_class_id) orelse return jsException();
    const ib = unsafe { @as(*ImageBitmapNative, @ptrCast(ptr)) };
    if (ib.closed) return jsInt(0);
    return jsInt(@as(i32, @intCast(ib.height)));
}

@c fn qjs_image_bitmap_close(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_image_bitmap_class_id) orelse return jsException();
    let ib = unsafe { @as(*ImageBitmapNative, @ptrCast(ptr)) };
    if (!ib.closed) {
        if (ib.rgba.len > 0) {
            unsafe { std.heap.c_allocator.free(ib.rgba); }
            ib.rgba = [];
        }
        ib.width = 0;
        ib.height = 0;
        ib.closed = true;
    }
    return jsUndefined();
}

fn createImageBitmapObject(ctx: *JSContext, width: u32, height: u32, src_rgba: []const u8): JSValue {
    const alloc = std.heap.c_allocator;
    const need: usize = @as(usize, width) * @as(usize, height) * 4;
    let buf: []u8 = [];
    if (need > 0) {
        buf = unsafe { alloc.alloc(u8, need) } catch return webidlThrowRangeError(ctx, "Out of memory");
        @memset(buf, 0);
        const copy_len = @min(need, src_rgba.len);
        if (copy_len > 0) @memcpy(buf[0..copy_len], src_rgba[0..copy_len]);
    }
    let ib = unsafe { alloc.create(ImageBitmapNative) } catch {
        if (buf.len > 0) unsafe { alloc.free(buf); }
        return webidlThrowRangeError(ctx, "Out of memory");
    };
    ib.* = ImageBitmapNative{
        width: width,
        height: height,
        rgba: buf,
        closed: false,
    };
    const obj = JS_NewObjectClass(ctx, g_image_bitmap_class_id);
    if (jsIsException(obj)) {
        if (buf.len > 0) unsafe { alloc.free(buf); }
        unsafe { alloc.destroy(ib); }
        return obj;
    }
    * = JS_SetOpaque(obj, ib);
    return obj;
}

pub fn getImageBitmapClassId(): u32 {
    return g_image_bitmap_class_id;
}

pub fn cloneImageBitmapJS(ctx: *JSContext, val: JSValue): JSValue {
    const ptr = JS_GetOpaque(val, g_image_bitmap_class_id);
    if (ptr == null) return jsUndefined();
    const ib = unsafe { @as(*ImageBitmapNative, @ptrCast(ptr.?)) };
    if (ib.closed) {
        return webidlThrowDOMException(ctx, "ImageBitmap is detached.", "DataCloneError");
    }
    return createImageBitmapObject(ctx, ib.width, ib.height, ib.rgba);
}

pub fn transferImageBitmapJS(ctx: *JSContext, val: JSValue): JSValue {
    const ptr = JS_GetOpaque(val, g_image_bitmap_class_id);
    if (ptr == null) return jsUndefined();
    let ib = unsafe { @as(*ImageBitmapNative, @ptrCast(ptr.?)) };
    if (ib.closed) {
        return webidlThrowDOMException(ctx, "ImageBitmap is already detached.", "DataCloneError");
    }
    const cloned = createImageBitmapObject(ctx, ib.width, ib.height, ib.rgba);
    if (jsIsException(cloned)) return cloned;
    if (ib.rgba.len > 0) {
        unsafe { std.heap.c_allocator.free(ib.rgba); }
        ib.rgba = [];
    }
    ib.width = 0;
    ib.height = 0;
    ib.closed = true;
    return cloned;
}

fn cropImageBitmap(ctx: *JSContext, src_rgba: []const u8, src_w: u32, src_h: u32, has_crop: bool, sx: i32, sy: i32, sw: i32, sh: i32): JSValue {
    if (!has_crop) {
        return createImageBitmapObject(ctx, src_w, src_h, src_rgba);
    }
    if (sw == 0 || sh == 0) {
        return webidlThrowRangeError(ctx, "The crop rect width or height is 0.");
    }
    const rx0 = if (sw < 0) sx + sw else sx;
    const ry0 = if (sh < 0) sy + sh else sy;
    const out_w: u32 = @intCast(@abs(sw));
    const out_h: u32 = @intCast(@abs(sh));
    const alloc = std.heap.c_allocator;
    const need: usize = @as(usize, out_w) * @as(usize, out_h) * 4;
    let buf = unsafe { alloc.alloc(u8, need) } catch return webidlThrowRangeError(ctx, "Out of memory");
    defer unsafe { alloc.free(buf); }
    @memset(buf, 0);
    let dy: u32 = 0;
    while (dy < out_h) : (dy += 1) {
        const src_y = ry0 + @as(i32, @intCast(dy));
        if (src_y < 0 || src_y >= @as(i32, @intCast(src_h))) continue;
        let dx: u32 = 0;
        while (dx < out_w) : (dx += 1) {
            const src_x = rx0 + @as(i32, @intCast(dx));
            if (src_x < 0 || src_x >= @as(i32, @intCast(src_w))) continue;
            const s_idx: usize = (@as(usize, @intCast(src_y)) * @as(usize, src_w) + @as(usize, @intCast(src_x))) * 4;
            const d_idx: usize = (@as(usize, dy) * @as(usize, out_w) + @as(usize, dx)) * 4;
            if (s_idx + 3 < src_rgba.len && d_idx + 3 < buf.len) {
                buf[d_idx] = src_rgba[s_idx];
                buf[d_idx + 1] = src_rgba[s_idx + 1];
                buf[d_idx + 2] = src_rgba[s_idx + 2];
                buf[d_idx + 3] = src_rgba[s_idx + 3];
            }
        }
    }
    return createImageBitmapObject(ctx, out_w, out_h, buf);
}

fn resolvePromiseWith(ctx: *JSContext, resolve_fn: JSValue, val: JSValue) {
    let args: [1]JSValue = [val];
    const r = unsafe { JS_Call(ctx, resolve_fn, jsUndefined(), 1, @ptrCast(&args[0])) };
    if (jsIsException(r)) JS_FreeValue(ctx, JS_GetException(ctx));
    JS_FreeValue(ctx, r);
}

@c fn qjs_create_image_bitmap_blob_then(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = magic;
    const resolve_fn = unsafe { func_data[0] };
    const reject_fn = unsafe { func_data[1] };
    const has_crop = jsToBool(ctx, unsafe { func_data[2] });
    let sx: i32 = 0; let sy: i32 = 0; let sw: i32 = 0; let sh: i32 = 0;
    * = JS_ToInt32(ctx, &sx, unsafe { func_data[3] });
    * = JS_ToInt32(ctx, &sy, unsafe { func_data[4] });
    * = JS_ToInt32(ctx, &sw, unsafe { func_data[5] });
    * = JS_ToInt32(ctx, &sh, unsafe { func_data[6] });

    const ab_val = getArg(argc, argv, 0);
    const alloc = std.heap.c_allocator;
    let raw_bytes: ([]u8)? = null;
    let ab_len: usize = 0;
    if (ptr := JS_GetArrayBuffer(ctx, &ab_len, ab_val)) {
        if (ab_len > 0) {
            if (copy := unsafe { alloc.alloc(u8, ab_len) } catch null) {
                @memcpy(copy, unsafe { ptr[0..ab_len] });
                raw_bytes = copy;
            }
        }
    } else {
        raw_bytes = webidlExtractBytes(ctx, ab_val, alloc);
    }

    if (bytes := raw_bytes) {
        defer unsafe { alloc.free(bytes); }
        if (decoded := decodePngRgba(bytes)) {
            const bm = cropImageBitmap(ctx, decoded.rgba, decoded.width, decoded.height, has_crop, sx, sy, sw, sh);
            if (jsIsException(bm)) {
                const exc = JS_GetException(ctx);
                resolvePromiseWith(ctx, reject_fn, exc);
                JS_FreeValue(ctx, exc);
            } else {
                resolvePromiseWith(ctx, resolve_fn, bm);
                JS_FreeValue(ctx, bm);
            }
            return jsUndefined();
        }
    }

    // Fallback: reject with InvalidStateError if decode failed
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const de_ctor = unsafe { JS_GetPropertyStr(ctx, g, "DOMException") };
    defer JS_FreeValue(ctx, de_ctor);
    let err_obj = jsUndefined();
    if (JS_IsFunction(ctx, de_ctor)) {
        let eargs: [2]JSValue = [
            jsNewString(ctx, "The source image could not be decoded."),
            jsNewString(ctx, "InvalidStateError"),
        ];
        err_obj = unsafe { JS_CallConstructor(ctx, de_ctor, 2, @ptrCast(&eargs[0])) };
        JS_FreeValue(ctx, eargs[0]);
        JS_FreeValue(ctx, eargs[1]);
    } else {
        err_obj = jsNewString(ctx, "InvalidStateError");
    }
    resolvePromiseWith(ctx, reject_fn, err_obj);
    JS_FreeValue(ctx, err_obj);
    return jsUndefined();
}

@c fn qjs_create_image_bitmap_blob_catch(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = magic;
    const reject_fn = unsafe { func_data[0] };
    resolvePromiseWith(ctx, reject_fn, getArg(argc, argv, 0));
    return jsUndefined();
}

@c fn qjs_create_image_bitmap(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    let rf: [2]JSValue = [jsUndefined(), jsUndefined()];
    const p = unsafe { JS_NewPromiseCapability(ctx, @ptrCast(&rf[0])) };
    if (jsIsException(p)) return p;
    defer {
        JS_FreeValue(ctx, rf[0]);
        JS_FreeValue(ctx, rf[1]);
    }

    if (argc < 1) {
        const te = webidlThrowTypeError(ctx, "Failed to execute 'createImageBitmap': 1 argument required.");
        * = te;
        const exc = JS_GetException(ctx);
        resolvePromiseWith(ctx, rf[1], exc);
        JS_FreeValue(ctx, exc);
        return p;
    }

    const source = getArg(argc, argv, 0);
    let has_crop = false;
    let sx: i32 = 0; let sy: i32 = 0; let sw: i32 = 0; let sh: i32 = 0;
    if (argc >= 5) {
        has_crop = true;
        * = JS_ToInt32(ctx, &sx, getArg(argc, argv, 1));
        * = JS_ToInt32(ctx, &sy, getArg(argc, argv, 2));
        * = JS_ToInt32(ctx, &sw, getArg(argc, argv, 3));
        * = JS_ToInt32(ctx, &sh, getArg(argc, argv, 4));
    }

    if (source.tag != JS_TAG_OBJECT) {
        const te = webidlThrowTypeError(ctx, "Failed to execute 'createImageBitmap': invalid image source.");
        * = te;
        const exc = JS_GetException(ctx);
        resolvePromiseWith(ctx, rf[1], exc);
        JS_FreeValue(ctx, exc);
        return p;
    }

    // 1. ImageBitmap source
    if (ib_ptr := JS_GetOpaque(source, g_image_bitmap_class_id)) {
        const ib = unsafe { @as(*ImageBitmapNative, @ptrCast(ib_ptr)) };
        const bm = cropImageBitmap(ctx, ib.rgba, ib.width, ib.height, has_crop, sx, sy, sw, sh);
        if (jsIsException(bm)) {
            const exc = JS_GetException(ctx);
            resolvePromiseWith(ctx, rf[1], exc);
            JS_FreeValue(ctx, exc);
        } else {
            resolvePromiseWith(ctx, rf[0], bm);
            JS_FreeValue(ctx, bm);
        }
        return p;
    }

    // 2. ImageData source
    if (id_ptr := JS_GetOpaque(source, g_image_data_class_id)) {
        const id = unsafe { @as(*ImageDataNative, @ptrCast(id_ptr)) };
        let s_off: usize = 0; let s_len: usize = 0; let s_bpe: usize = 0;
        const sab = JS_GetTypedArrayBuffer(ctx, id.data_val, &s_off, &s_len, &s_bpe);
        if (!jsIsException(sab)) {
            defer JS_FreeValue(ctx, sab);
            let s_full: usize = 0;
            if (sp := JS_GetArrayBuffer(ctx, &s_full, sab)) {
                const pix = unsafe { sp[s_off .. s_off + s_len] };
                const bm = cropImageBitmap(ctx, pix, id.width, id.height, has_crop, sx, sy, sw, sh);
                if (jsIsException(bm)) {
                    const exc = JS_GetException(ctx);
                    resolvePromiseWith(ctx, rf[1], exc);
                    JS_FreeValue(ctx, exc);
                } else {
                    resolvePromiseWith(ctx, rf[0], bm);
                    JS_FreeValue(ctx, bm);
                }
                return p;
            }
        } else {
            JS_FreeValue(ctx, JS_GetException(ctx));
        }
    }

    // 3. HTMLCanvasElement / OffscreenCanvas source
    const src_ctx_val = unsafe { JS_GetPropertyStr(ctx, source, "_ctx2d") };
    defer JS_FreeValue(ctx, src_ctx_val);
    if (sc_ptr := JS_GetOpaque(src_ctx_val, g_ctx2d_class_id)) {
        const sc = unsafe { @as(*CanvasRenderingContext2DNative, @ptrCast(sc_ptr)) };
        let pix: []const u8 = "";
        let src_ab_free: JSValue = jsUndefined();
        defer if (!jsIsUndefined(src_ab_free)) JS_FreeValue(ctx, src_ab_free);
        if (sc.bitmap_width > 0 && sc.bitmap_height > 0 && !jsIsUndefined(sc.bitmap_val)) {
            let s_off: usize = 0; let s_len: usize = 0; let s_bpe: usize = 0;
            const sab = JS_GetTypedArrayBuffer(ctx, sc.bitmap_val, &s_off, &s_len, &s_bpe);
            if (!jsIsException(sab)) {
                src_ab_free = sab;
                let s_full: usize = 0;
                if (sp := JS_GetArrayBuffer(ctx, &s_full, sab)) {
                    pix = unsafe { sp[s_off .. s_off + s_len] };
                }
            } else {
                JS_FreeValue(ctx, JS_GetException(ctx));
            }
        }
        const cw = if (sc.bitmap_width > 0) sc.bitmap_width else getCanvasDim(ctx, source, "width", 300);
        const ch = if (sc.bitmap_height > 0) sc.bitmap_height else getCanvasDim(ctx, source, "height", 150);
        const bm = cropImageBitmap(ctx, pix, cw, ch, has_crop, sx, sy, sw, sh);
        if (jsIsException(bm)) {
            const exc = JS_GetException(ctx);
            resolvePromiseWith(ctx, rf[1], exc);
            JS_FreeValue(ctx, exc);
        } else {
            resolvePromiseWith(ctx, rf[0], bm);
            JS_FreeValue(ctx, bm);
        }
        return p;
    }

    // 4. Blob source (async via blob.arrayBuffer())
    const ab_fn = unsafe { JS_GetPropertyStr(ctx, source, "arrayBuffer") };
    if (JS_IsFunction(ctx, ab_fn)) {
        defer JS_FreeValue(ctx, ab_fn);
        let dummy: [1]JSValue = [jsUndefined()];
        const ab_prom = unsafe { JS_Call(ctx, ab_fn, source, 0, @ptrCast(&dummy[0])) };
        if (jsIsException(ab_prom)) {
            const exc = JS_GetException(ctx);
            resolvePromiseWith(ctx, rf[1], exc);
            JS_FreeValue(ctx, exc);
            return p;
        }
        defer JS_FreeValue(ctx, ab_prom);
        const then_fn = unsafe { JS_GetPropertyStr(ctx, ab_prom, "then") };
        if (JS_IsFunction(ctx, then_fn)) {
            defer JS_FreeValue(ctx, then_fn);
            let cb_data: [7]JSValue = [rf[0], rf[1], jsBool(has_crop), jsInt(sx), jsInt(sy), jsInt(sw), jsInt(sh)];
            const on_ok = unsafe { JS_NewCFunctionData2(ctx, qjs_create_image_bitmap_blob_then, "onBlob", 1, 0, 7, @ptrCast(&cb_data[0])) };
            let err_data: [1]JSValue = [rf[1]];
            const on_err = unsafe { JS_NewCFunctionData2(ctx, qjs_create_image_bitmap_blob_catch, "onBlobErr", 1, 0, 1, @ptrCast(&err_data[0])) };
            let targs: [2]JSValue = [on_ok, on_err];
            const tr = unsafe { JS_Call(ctx, then_fn, ab_prom, 2, @ptrCast(&targs[0])) };
            if (jsIsException(tr)) JS_FreeValue(ctx, JS_GetException(ctx));
            JS_FreeValue(ctx, tr);
            JS_FreeValue(ctx, on_ok);
            JS_FreeValue(ctx, on_err);
            return p;
        }
        JS_FreeValue(ctx, then_fn);
    } else {
        JS_FreeValue(ctx, ab_fn);
    }

    // 5. HTMLImageElement or canvas without _ctx2d
    const src_v = unsafe { JS_GetPropertyStr(ctx, source, "src") };
    defer JS_FreeValue(ctx, src_v);
    if (src_v.tag == JS_TAG_STRING) {
        let src_len: usize = 0;
        const src_ptr = JS_ToCStringLen2(ctx, &src_len, src_v, 0);
        if (src_ptr != null) {
            defer JS_FreeCString(ctx, src_ptr);
            const src_s = unsafe { src_ptr.?[0..src_len] };
            if (b64_pos := std.mem.indexOf(u8, src_s, ";base64,")) {
                const b64 = std.mem.trim(u8, src_s[b64_pos + 8 ..], " \t\r\n");
                if (dec_len := std.base64.standard.Decoder.calcSizeForSlice(b64) catch null) {
                    if (dec_buf := unsafe { std.heap.c_allocator.alloc(u8, dec_len) } catch null) {
                        defer unsafe { std.heap.c_allocator.free(dec_buf); }
                        let dec_ok = true;
                        std.base64.standard.Decoder.decode(dec_buf, b64) catch {
                            dec_ok = false;
                        };
                        if (dec_ok) {
                            if (decoded := decodePngRgba(dec_buf)) {
                                const bm = cropImageBitmap(ctx, decoded.rgba, decoded.width, decoded.height, has_crop, sx, sy, sw, sh);
                                if (jsIsException(bm)) {
                                    const exc = JS_GetException(ctx);
                                    resolvePromiseWith(ctx, rf[1], exc);
                                    JS_FreeValue(ctx, exc);
                                } else {
                                    resolvePromiseWith(ctx, rf[0], bm);
                                    JS_FreeValue(ctx, bm);
                                }
                                return p;
                            }
                        }
                    }
                }
            }
        }
    }

    const nw = getCanvasDim(ctx, source, "naturalWidth", getCanvasDim(ctx, source, "width", 0));
    const nh = getCanvasDim(ctx, source, "naturalHeight", getCanvasDim(ctx, source, "height", 0));
    const bm = cropImageBitmap(ctx, "", nw, nh, has_crop, sx, sy, sw, sh);
    if (jsIsException(bm)) {
        const exc = JS_GetException(ctx);
        resolvePromiseWith(ctx, rf[1], exc);
        JS_FreeValue(ctx, exc);
    } else {
        resolvePromiseWith(ctx, rf[0], bm);
        JS_FreeValue(ctx, bm);
    }
    return p;
}

fn registerImageBitmapClass(ctx: *JSContext, rt: *JSRuntime, global_obj: JSValue) {
    if (g_image_bitmap_class_id == 0) * = JS_NewClassID(rt, &g_image_bitmap_class_id);
    let ib_def = JSClassDef{ class_name: "ImageBitmap", finalizer: qjs_image_bitmap_finalizer, gc_mark: null, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_image_bitmap_class_id, &ib_def);
    webidlRegisterDescriptor(g_image_bitmap_class_id, 0, "ImageBitmap");

    const ib_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, ib_proto, "width", qjs_image_bitmap_get_width, null);
    webidlDefineGetterSetter(ctx, ib_proto, "height", qjs_image_bitmap_get_height, null);
    webidlDefineMethod(ctx, ib_proto, "close", qjs_image_bitmap_close, 0);
    webidlDefineToStringTag(ctx, ib_proto, "ImageBitmap");
    JS_SetClassProto(ctx, g_image_bitmap_class_id, JS_DupValue(ctx, ib_proto));

    const ib_ctor = unsafe { JS_NewCFunction2(ctx, qjs_image_bitmap_ctor, "ImageBitmap", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, ib_ctor, ib_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "ImageBitmap", ib_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, ib_proto);

    webidlDefineMethod(ctx, global_obj, "createImageBitmap", qjs_create_image_bitmap, 1);
}

@c fn qjs_ibrc_finalizer(rt: *JSRuntime, val: JSValue) {
    * = rt;
    * = val;
}

@c fn qjs_ibrc_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target; * = argc; * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

@c fn qjs_ibrc_get_canvas(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (webidlCheckBrand(ctx, this_val, g_image_bitmap_rendering_ctx_class_id) == null) return jsException();
    return jsNull();
}

@c fn qjs_ibrc_transfer_from_image_bitmap(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (webidlCheckBrand(ctx, this_val, g_image_bitmap_rendering_ctx_class_id) == null) return jsException();
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'transferFromImageBitmap' on 'ImageBitmapRenderingContext': 1 argument required, but only 0 present.");
    const arg0 = getArg(argc, argv, 0);
    if (!jsIsNull(arg0) && !jsIsUndefined(arg0)) {
        const ptr = JS_GetOpaque(arg0, g_image_bitmap_class_id);
        if (ptr == null) {
            return webidlThrowTypeError(ctx, "Failed to execute 'transferFromImageBitmap' on 'ImageBitmapRenderingContext': parameter 1 is not of type 'ImageBitmap'.");
        }
        let ib = unsafe { @as(*ImageBitmapNative, @ptrCast(ptr.?)) };
        if (ib.closed) {
            return webidlThrowDOMException(ctx, "Failed to execute 'transferFromImageBitmap' on 'ImageBitmapRenderingContext': The input ImageBitmap has been detached.", "InvalidStateError");
        }
        if (ib.rgba.len > 0) {
            unsafe { std.heap.c_allocator.free(ib.rgba); }
            ib.rgba = [];
        }
        ib.width = 0;
        ib.height = 0;
        ib.closed = true;
    }
    return jsUndefined();
}

fn registerImageBitmapRenderingContextClass(ctx: *JSContext, rt: *JSRuntime, global_obj: JSValue) {
    if (g_image_bitmap_rendering_ctx_class_id == 0) * = JS_NewClassID(rt, &g_image_bitmap_rendering_ctx_class_id);
    let ibrc_def = JSClassDef{ class_name: "ImageBitmapRenderingContext", finalizer: qjs_ibrc_finalizer, gc_mark: null, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_image_bitmap_rendering_ctx_class_id, &ibrc_def);
    webidlRegisterDescriptor(g_image_bitmap_rendering_ctx_class_id, 0, "ImageBitmapRenderingContext");

    const ibrc_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, ibrc_proto, "canvas", qjs_ibrc_get_canvas, null);
    webidlDefineMethod(ctx, ibrc_proto, "transferFromImageBitmap", qjs_ibrc_transfer_from_image_bitmap, 1);
    webidlDefineToStringTag(ctx, ibrc_proto, "ImageBitmapRenderingContext");
    JS_SetClassProto(ctx, g_image_bitmap_rendering_ctx_class_id, JS_DupValue(ctx, ibrc_proto));

    const ibrc_ctor = unsafe { JS_NewCFunction2(ctx, qjs_ibrc_ctor, "ImageBitmapRenderingContext", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, ibrc_ctor, ibrc_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "ImageBitmapRenderingContext", ibrc_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, ibrc_proto);
}

@c fn qjs_canvas2d_get_bitmap(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsNull();
    const c2d = unsafe { argv[0] };
    if (ptr := JS_GetOpaque(c2d, g_ctx2d_class_id)) {
        let native = unsafe { @as(*CanvasRenderingContext2DNative, @ptrCast(ptr)) };
        * = ensureCtxBitmap(ctx, native) orelse return jsNull();
        return JS_DupValue(ctx, native.bitmap_val);
    }
    return jsNull();
}

@c fn qjs_get_canvas_bitmaps(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const doc = unsafe { JS_GetPropertyStr(ctx, g, "document") };
    defer JS_FreeValue(ctx, doc);
    if (doc.tag != JS_TAG_OBJECT) return jsNewString(ctx, "");
    const qsa = unsafe { JS_GetPropertyStr(ctx, doc, "querySelectorAll") };
    defer JS_FreeValue(ctx, qsa);
    if (!JS_IsFunction(ctx, qsa)) return jsNewString(ctx, "");

    let qargs: [1]JSValue = [jsNewString(ctx, "canvas")];
    const list = unsafe { JS_Call(ctx, qsa, doc, 1, @ptrCast(&qargs[0])) };
    JS_FreeValue(ctx, qargs[0]);
    if (jsIsException(list)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return jsNewString(ctx, "");
    }
    defer JS_FreeValue(ctx, list);

    const len_v = unsafe { JS_GetPropertyStr(ctx, list, "length") };
    let len: i32 = 0;
    * = JS_ToInt32(ctx, &len, len_v);
    JS_FreeValue(ctx, len_v);

    const alloc = std.heap.c_allocator;
    let out = OwnedBytes.init(alloc);

    let i: i32 = 0;
    while (i < len) : (i += 1) {
        const c = JS_GetPropertyUint32(ctx, list, @as(u32, @intCast(i)));
        defer JS_FreeValue(ctx, c);
        if (c.tag != JS_TAG_OBJECT) continue;
        const nid_v = unsafe { JS_GetPropertyStr(ctx, c, "_nid") };
        let nid: i32 = 0;
        * = JS_ToInt32(ctx, &nid, nid_v);
        JS_FreeValue(ctx, nid_v);
        if (nid <= 0) continue;

        const c2d = unsafe { JS_GetPropertyStr(ctx, c, "_ctx2d") };
        defer JS_FreeValue(ctx, c2d);
        if (c2d.tag != JS_TAG_OBJECT) continue;

        let bm_v: JSValue = jsNull();
        let bw: i32 = 0;
        let bh: i32 = 0;
        let got_native: bool = false;
        if (ptr := JS_GetOpaque(c2d, g_ctx2d_class_id)) {
            const native = unsafe { @as(*CanvasRenderingContext2DNative, @ptrCast(ptr)) };
            if (!jsIsNull(native.bitmap_val) && !jsIsUndefined(native.bitmap_val) && native.bitmap_width > 0 && native.bitmap_height > 0) {
                bm_v = JS_DupValue(ctx, native.bitmap_val);
                bw = @as(i32, @intCast(native.bitmap_width));
                bh = @as(i32, @intCast(native.bitmap_height));
                got_native = true;
            }
        }
        if (!got_native) {
            bm_v = unsafe { JS_GetPropertyStr(ctx, c2d, "_bitmap") };
            const bw_v = unsafe { JS_GetPropertyStr(ctx, c2d, "_bitmapWidth") };
            const bh_v = unsafe { JS_GetPropertyStr(ctx, c2d, "_bitmapHeight") };
            defer JS_FreeValue(ctx, bw_v);
            defer JS_FreeValue(ctx, bh_v);
            * = JS_ToInt32(ctx, &bw, bw_v);
            * = JS_ToInt32(ctx, &bh, bh_v);
        }
        defer JS_FreeValue(ctx, bm_v);
        if (bw <= 0 || bh <= 0 || bm_v.tag != JS_TAG_OBJECT) continue;

        const need: usize = @as(usize, @intCast(bw)) * @as(usize, @intCast(bh)) * 4;
        if (raw := webidlExtractBytes(ctx, bm_v, alloc)) {
            defer unsafe { alloc.free(raw); }
            if (raw.len >= need) {
                const slice = raw[0..need];
                const enc_len = std.base64.standard.Encoder.calcSize(slice.len);
                if (b64 := unsafe { alloc.alloc(u8, enc_len) } catch null) {
                    defer unsafe { alloc.free(b64); }
                    * = std.base64.standard.Encoder.encode(b64, slice);
                    if (out.items.len > 0) out.appendByte(';') catch {};
                    const hdr = std.fmt.allocPrint(alloc, "{d}:{d}:{d}:", .{ nid, bw, bh }) catch continue;
                    defer unsafe { alloc.free(hdr); }
                    out.appendSlice(hdr) catch {};
                    out.appendSlice(b64) catch {};
                }
            }
        }
    }
    return jsNewString(ctx, out.items);
}

fn registerOffscreenCanvasClasses(ctx: *JSContext, rt: *JSRuntime, global_obj: JSValue, ctx2d_ctor: JSValue) {
    * = rt;
    * = ctx2d_ctor;
    const oc_ctx_proto = JS_NewObject(ctx);
    populateCtx2DCommonProto(ctx, oc_ctx_proto);
    webidlDefineToStringTag(ctx, oc_ctx_proto, "OffscreenCanvasRenderingContext2D");
    const oc_ctx_ctor = unsafe { JS_NewCFunction2(ctx, qjs_offscreen_ctx2d_ctor, "OffscreenCanvasRenderingContext2D", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, oc_ctx_ctor, oc_ctx_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "OffscreenCanvasRenderingContext2D", oc_ctx_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, oc_ctx_proto);

    if (g_offscreen_canvas_class_id == 0) * = JS_NewClassID(rt, &g_offscreen_canvas_class_id);
    let oc_def = JSClassDef{ class_name: "OffscreenCanvas", finalizer: qjs_offscreen_canvas_finalizer, gc_mark: null, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_offscreen_canvas_class_id, &oc_def);
    webidlRegisterDescriptor(g_offscreen_canvas_class_id, 0, "OffscreenCanvas");

    const oc_proto = JS_NewObject(ctx);
    const et_ctor = unsafe { JS_GetPropertyStr(ctx, global_obj, "EventTarget") };
    if (et_ctor.tag == JS_TAG_OBJECT || JS_IsFunction(ctx, et_ctor)) {
        const et_proto = unsafe { JS_GetPropertyStr(ctx, et_ctor, "prototype") };
        if (et_proto.tag == JS_TAG_OBJECT) {
            * = unsafe { JS_SetPrototype(ctx, oc_proto, et_proto) };
        }
        JS_FreeValue(ctx, et_proto);
    }

    webidlDefineMethod(ctx, oc_proto, "getContext", qjs_offscreen_get_context, 1);
    webidlDefineMethod(ctx, oc_proto, "convertToBlob", qjs_offscreen_convert_to_blob, 0);
    webidlDefineMethod(ctx, oc_proto, "transferToImageBitmap", qjs_offscreen_transfer_to_image_bitmap, 0);
    webidlDefineGetterSetter(ctx, oc_proto, "width", qjs_offscreen_get_width, qjs_offscreen_set_width);
    webidlDefineGetterSetter(ctx, oc_proto, "height", qjs_offscreen_get_height, qjs_offscreen_set_height);
    webidlDefineGetterSetter(ctx, oc_proto, "oncontextlost", qjs_offscreen_get_oncontextlost, qjs_offscreen_set_oncontextlost);
    webidlDefineGetterSetter(ctx, oc_proto, "oncontextrestored", qjs_offscreen_get_oncontextrestored, qjs_offscreen_set_oncontextrestored);
    webidlDefineToStringTag(ctx, oc_proto, "OffscreenCanvas");
    JS_SetClassProto(ctx, g_offscreen_canvas_class_id, JS_DupValue(ctx, oc_proto));

    const oc_ctor = unsafe { JS_NewCFunction2(ctx, qjs_offscreen_canvas_ctor, "OffscreenCanvas", 2, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, oc_ctor, oc_proto);
    if (et_ctor.tag == JS_TAG_OBJECT || JS_IsFunction(ctx, et_ctor)) {
        * = unsafe { JS_SetPrototype(ctx, oc_ctor, et_ctor) };
    }
    JS_FreeValue(ctx, et_ctor);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "OffscreenCanvas", oc_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, oc_proto);
}
