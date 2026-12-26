// src/js/impl/canvas2d/c2d_ctx_draw.cp
// CanvasRenderingContext2D state/transform/path commands, fill/stroke/clip/hit-testing, rects & text drawing.

import { ManagedVec } from "cap:col";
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
import {
    JSContext,
    JSValue,
    JS_TAG_OBJECT,
    JS_TAG_STRING,
    JS_NewObject,
    JS_GetPropertyStr,
    JS_SetPropertyStr,
    JS_ToCStringLen2,
    JS_FreeCString,
    JS_ToFloat64,
    JS_FreeValue,
    JS_GetOpaque,
    jsFloat,
    jsBool,
    jsUndefined,
    jsException,
    jsNewString,
    jsIsUndefined,
    jsIsNull,
} from "../../qjs_engine.cp";
import { webidlThrowTypeError } from "../../webidl_runtime.cp";
import * as core from "./c2d_core_helpers.cp";
import {
    c2dOklabToSrgb,
    c2dSrgbToOklab,
    freeOwnedSlice,
    getArg,
    invertMatrix2D,
    isClearOutsideCompositeOp,
    jsValToOwnedString,
    mulMatrix2D,
    parseJsCssColor,
    parseMatrix2DFromObject,
    readPropF64,
    resolveCssLengthPx,
    toFiniteF64,
    toNumberF64,
    txX,
    txY,
} from "./c2d_core_helpers.cp";
import {
    CanvasFontProfile,
    c2dBaselineOffsetFromAlphabetic,
    c2dDecodeUtf8,
    c2dGlyphBox,
    c2dHorizontalAnchor,
    c2dIsBidiControl,
    c2dIsCanvasAsciiSpace,
    c2dIsKerningPair,
    c2dIsTurkishLang,
    c2dMeasureSubrange,
    createTextMetricsDetailed,
    resolveCanvasFontMetricsWithCtx,
    resolveEffectiveCanvasDirectionIsRtl,
    resolveEffectiveCanvasLang,
} from "./c2d_imagedata_text.cp";
import {
    CanvasGradientKind,
    CanvasGradientNative,
    CanvasPatternNative,
    CanvasRenderingContext2DNative,
    Path2DNative,
    PathOp,
    PathOpKind,
    appendNativeOpsToGfxPath,
    appendPathOpToList,
    cloneCanvasState,
    defaultCanvasState,
    ensureCtxBitmap,
    freeCanvasStateCtx,
    getCtx2DNative,
    recordCanvasOp,
} from "./c2d_path_styles.cp";


// --- State stack ---

pub @c fn qjs_ctx2d_save(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    const cloned = cloneCanvasState(ctx, &c.state);
    c.stack.push(cloned) catch {};
    return jsUndefined();
}


pub @c fn qjs_ctx2d_restore(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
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


pub @c fn qjs_ctx2d_is_context_lost(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const c_opt = getCtx2DNative(ctx, this_val);
    if (c_opt == null) return jsException();
    return jsBool(false);
}


pub @c fn qjs_ctx2d_get_context_attributes(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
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


pub @c fn qjs_ctx2d_reset(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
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

pub @c fn qjs_ctx2d_scale(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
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


pub @c fn qjs_ctx2d_rotate(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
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


pub @c fn qjs_ctx2d_translate(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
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


pub @c fn qjs_ctx2d_transform(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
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


pub @c fn qjs_ctx2d_set_transform(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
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


pub @c fn qjs_ctx2d_reset_transform(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    const ident_m2: [6]f64 = [1.0, 0.0, 0.0, 1.0, 0.0, 0.0];
    c.state.matrix = ident_m2;
    return jsUndefined();
}


pub @c fn qjs_ctx2d_get_transform(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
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

pub @c fn qjs_ctx2d_begin_path(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    c.current_path.clear();
    return jsUndefined();
}


pub @c fn qjs_ctx2d_close_path(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (!appendPathOpToList(ctx, &c.current_path, PathOpKind.ClosePath, argc, argv, c.state.matrix, true)) return jsException();
    return jsUndefined();
}


pub @c fn qjs_ctx2d_move_to(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (!appendPathOpToList(ctx, &c.current_path, PathOpKind.MoveTo, argc, argv, c.state.matrix, true)) return jsException();
    return jsUndefined();
}


pub @c fn qjs_ctx2d_line_to(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (!appendPathOpToList(ctx, &c.current_path, PathOpKind.LineTo, argc, argv, c.state.matrix, true)) return jsException();
    return jsUndefined();
}


pub @c fn qjs_ctx2d_quad_to(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (!appendPathOpToList(ctx, &c.current_path, PathOpKind.QuadTo, argc, argv, c.state.matrix, true)) return jsException();
    return jsUndefined();
}


pub @c fn qjs_ctx2d_bezier_to(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (!appendPathOpToList(ctx, &c.current_path, PathOpKind.CubicTo, argc, argv, c.state.matrix, true)) return jsException();
    return jsUndefined();
}


pub @c fn qjs_ctx2d_arc_to(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (!appendPathOpToList(ctx, &c.current_path, PathOpKind.ArcTo, argc, argv, c.state.matrix, true)) return jsException();
    return jsUndefined();
}


pub @c fn qjs_ctx2d_rect(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (!appendPathOpToList(ctx, &c.current_path, PathOpKind.Rect, argc, argv, c.state.matrix, true)) return jsException();
    return jsUndefined();
}


pub @c fn qjs_ctx2d_round_rect(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (!appendPathOpToList(ctx, &c.current_path, PathOpKind.RoundRect, argc, argv, c.state.matrix, true)) return jsException();
    return jsUndefined();
}


pub @c fn qjs_ctx2d_arc(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (!appendPathOpToList(ctx, &c.current_path, PathOpKind.Arc, argc, argv, c.state.matrix, true)) return jsException();
    return jsUndefined();
}


pub @c fn qjs_ctx2d_ellipse(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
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


pub @c fn qjs_ctx2d_fill(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    const col = parseJsCssColor(ctx, c.state.fill_style_val) orelse return jsUndefined();
    const a_f = (@as(f64, @floatFromInt(col.a)) / 255.0) * c.state.global_alpha;
    const a_byte: u8 = @intFromFloat(@max(0.0, @min(255.0, @round(a_f * 255.0))));
    if (a_byte == 0) return jsUndefined();

    let is_path2d = false;
    let ops_slice: []const PathOp = c.current_path.items;
    if (argc >= 1) {
        if (p_ptr := JS_GetOpaque(getArg(argc, argv, 0), core.g_path2d_class_id)) {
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
    recordCanvasOp(ctx, c, "fill", core.g_empty_f64[0..0]);
    return jsUndefined();
}


pub @c fn qjs_ctx2d_stroke(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    const col = parseJsCssColor(ctx, c.state.stroke_style_val) orelse return jsUndefined();
    const a_f = (@as(f64, @floatFromInt(col.a)) / 255.0) * c.state.global_alpha;
    const a_byte: u8 = @intFromFloat(@max(0.0, @min(255.0, @round(a_f * 255.0))));
    if (a_byte == 0) return jsUndefined();

    let is_path2d = false;
    let ops_slice: []const PathOp = c.current_path.items;
    if (argc >= 1) {
        if (p_ptr := JS_GetOpaque(getArg(argc, argv, 0), core.g_path2d_class_id)) {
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
        recordCanvasOp(ctx, c, "stroke", core.g_empty_f64[0..0]);
        return jsUndefined();
    }

    const m = c.state.matrix;
    let inv_m: [6]f64 = [1.0, 0.0, 0.0, 1.0, 0.0, 0.0];
    if (!invertMatrix2D(m, &inv_m)) {
        recordCanvasOp(ctx, c, "stroke", core.g_empty_f64[0..0]);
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
    recordCanvasOp(ctx, c, "stroke", core.g_empty_f64[0..0]);
    return jsUndefined();
}


pub @c fn qjs_ctx2d_clip(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    let is_path2d = false;
    let ops_slice: []const PathOp = c.current_path.items;
    if (argc >= 1) {
        if (p_ptr := JS_GetOpaque(getArg(argc, argv, 0), core.g_path2d_class_id)) {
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


pub @c fn qjs_ctx2d_is_point_in_path(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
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
    if (p_ptr := JS_GetOpaque(arg0, core.g_path2d_class_id)) {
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


pub @c fn qjs_ctx2d_is_point_in_stroke(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const c = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (argc < 2) {
        return webidlThrowTypeError(ctx, "Failed to execute 'isPointInStroke': 2 arguments required.");
    }
    let px: f64 = 0.0;
    let py: f64 = 0.0;
    let is_path2d = false;
    let ops_slice: []const PathOp = c.current_path.items;

    const arg0 = getArg(argc, argv, 0);
    if (p_ptr := JS_GetOpaque(arg0, core.g_path2d_class_id)) {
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


pub @c fn qjs_ctx2d_clear_rect(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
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


pub fn clearClipOutsideRect(c: *const CanvasRenderingContext2DNative, pix: []u8, rx0: usize, ry0: usize, rx1: usize, ry1: usize) {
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


pub fn compositeRgbaPixel(pix: []u8, idx: usize, sr: u8, sg: u8, sb: u8, sa_in: f64, op: []const u8) {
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


pub @c fn qjs_ctx2d_fill_rect(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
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

    if (pat_ptr := JS_GetOpaque(c.state.fill_style_val, core.g_canvas_pattern_class_id)) {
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

    if (grad_ptr := JS_GetOpaque(c.state.fill_style_val, core.g_canvas_gradient_class_id)) {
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


pub @c fn qjs_ctx2d_stroke_rect(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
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

    const fm = resolveCanvasFontMetricsWithCtx(ctx, font_use);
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


pub @c fn qjs_ctx2d_fill_text(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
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
    recordCanvasOp(ctx, c, "fillText", core.g_empty_f64[0..0]);
    return jsUndefined();
}


pub @c fn qjs_ctx2d_stroke_text(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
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
    recordCanvasOp(ctx, c, "strokeText", core.g_empty_f64[0..0]);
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
    recordCanvasOp(ctx, c, if (is_stroke) "strokeTextCluster" else "fillTextCluster", core.g_empty_f64[0..0]);
    return jsUndefined();
}


pub @c fn qjs_ctx2d_fill_text_cluster(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (argc < 3) return webidlThrowTypeError(ctx, "Failed to execute 'fillTextCluster' on 'CanvasRenderingContext2D': 3 arguments required");
    return c2dDrawTextClusterImpl(ctx, c, argc, argv, false);
}


pub @c fn qjs_ctx2d_stroke_text_cluster(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (argc < 3) return webidlThrowTypeError(ctx, "Failed to execute 'strokeTextCluster' on 'CanvasRenderingContext2D': 3 arguments required");
    return c2dDrawTextClusterImpl(ctx, c, argc, argv, true);
}


pub @c fn qjs_ctx2d_measure_text(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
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
