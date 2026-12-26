// src/js/impl/canvas2d/c2d_path_styles.cp
// CanvasGradient, CanvasPattern, Path2D, CanvasState/Context2D native core & state accessors.

import { ManagedVec } from "cap:col";
import { webidlBindReceiverRealmProtoWithMark } from "../realm_proto_impl.cp";
import { CssColor } from "cap:css";
import { Path2D as GfxPath2D, PathCmdKind } from "cap:gfx";
import {
    JSRuntime,
    JSContext,
    JSGCObjectHeader,
    JSValue,
    JS_TAG_OBJECT,
    JS_TAG_STRING,
    JS_NewObject,
    JS_NewObjectClass,
    JS_NewArray,
    JS_IsFunction,
    JS_GetGlobalObject,
    JS_GetPropertyStr,
    JS_SetPropertyStr,
    JS_GetPropertyUint32,
    JS_SetPropertyUint32,
    JS_Call,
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
} from "../../qjs_engine.cp";
import { webidlCheckBrand, webidlThrowTypeError, webidlThrowRangeError, webidlThrowDOMException } from "../../webidl_runtime.cp";
import * as core from "./c2d_core_helpers.cp";
import {
    c2dContainsIgnoreCase,
    c2dExtractColorObject,
    c2dParseColorFull,
    dupeStr,
    formatCssColor4Srgb,
    formatCssRgba,
    freeOwnedSlice,
    getArg,
    hasDomMatrixInitConflict,
    invertMatrix2D,
    isValidCompositeOp,
    jsValToOwnedString,
    newUint8ClampedArray,
    parseAndNormalizeCssLength,
    parseAndSerializeCanvasFont,
    parseJsCssColorForCanvas,
    parseMatrix2DFromObject,
    resolveCanvasCurrentColor,
    toFiniteF64,
    txX,
    txY,
} from "./c2d_core_helpers.cp";


// ---------------------------------------------------------------------------
// 3. CanvasGradient
// ---------------------------------------------------------------------------

pub enum CanvasGradientKind {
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


pub struct CanvasGradientNative {
    kind: CanvasGradientKind;
    coords: [6]f64;
    stops: ManagedVec<GradientStop>;
    has_css4_color: bool;
}


pub @c fn qjs_canvas_gradient_finalizer(rt: *JSRuntime, val: JSValue) {
    * = rt;
    if (ptr := JS_GetOpaque(val, core.g_canvas_gradient_class_id)) {
        const g = unsafe { @as(*CanvasGradientNative, @ptrCast(ptr)) };
        g.stops.deinit();
        unsafe { std.heap.c_allocator.destroy(g); }
    }
}


pub fn createCanvasGradientObject(ctx: *JSContext, kind: CanvasGradientKind, coords: [6]f64): JSValue {
    const alloc = std.heap.c_allocator;
    let grad = unsafe { alloc.create(CanvasGradientNative) } catch return webidlThrowRangeError(ctx, "Out of memory");
    grad.* = CanvasGradientNative{
        kind: kind,
        coords: coords,
        stops: ManagedVec<GradientStop>.init(alloc),
        has_css4_color: false,
    };
    const obj = JS_NewObjectClass(ctx, core.g_canvas_gradient_class_id);
    if (jsIsException(obj)) {
        unsafe { alloc.destroy(grad); }
        return obj;
    }
    * = JS_SetOpaque(obj, grad);
    return obj;
}


pub @c fn qjs_canvas_gradient_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target; * = argc; * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}


pub @c fn qjs_canvas_gradient_add_color_stop(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, core.g_canvas_gradient_class_id) orelse return jsException();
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

pub struct CanvasPatternNative {
    image_val: JSValue;
    repetition: []u8;
    matrix: [6]f64;
    snap_rgba: []u8;
    snap_width: u32;
    snap_height: u32;
}


pub @c fn qjs_canvas_pattern_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, core.g_canvas_pattern_class_id)) {
        const p = unsafe { @as(*CanvasPatternNative, @ptrCast(ptr)) };
        JS_FreeValueRT(rt, p.image_val);
        freeOwnedSlice(p.repetition);
        freeOwnedSlice(p.snap_rgba);
        unsafe { std.heap.c_allocator.destroy(p); }
    }
}


pub @c fn qjs_canvas_pattern_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, core.g_canvas_pattern_class_id)) {
        const p = unsafe { @as(*CanvasPatternNative, @ptrCast(ptr)) };
        JS_MarkValue(rt, p.image_val, mark_func);
    }
}


pub fn createCanvasPatternObject(ctx: *JSContext, image_val: JSValue, rep: []const u8, snap_rgba: []u8, snap_w: u32, snap_h: u32): JSValue {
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
    const obj = JS_NewObjectClass(ctx, core.g_canvas_pattern_class_id);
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


pub @c fn qjs_canvas_pattern_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target; * = argc; * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}


pub @c fn qjs_canvas_pattern_set_transform(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, core.g_canvas_pattern_class_id) orelse return jsException();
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

pub enum PathOpKind {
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


pub struct PathOp {
    kind: PathOpKind;
    args: [8]f64;
    ccw: bool;
}


pub struct Path2DNative {
    ops: ManagedVec<PathOp>;
}


pub @c fn qjs_path2d_finalizer(rt: *JSRuntime, val: JSValue) {
    * = rt;
    if (ptr := JS_GetOpaque(val, core.g_path2d_class_id)) {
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


pub @c fn qjs_path2d_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target;
    const alloc = std.heap.c_allocator;
    let p = unsafe { alloc.create(Path2DNative) } catch return webidlThrowRangeError(ctx, "Out of memory");
    p.* = Path2DNative{ ops: ManagedVec<PathOp>.init(alloc) };

    if (argc >= 1) {
        const arg0 = getArg(argc, argv, 0);
        if (src_ptr := JS_GetOpaque(arg0, core.g_path2d_class_id)) {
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

    const obj = JS_NewObjectClass(ctx, core.g_path2d_class_id);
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


pub fn appendPathOpToList(ctx: *JSContext, list: *ManagedVec<PathOp>, kind: PathOpKind, argc: i32, argv: [*]const JSValue!, matrix: [6]f64, apply_tx: bool): bool {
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


pub @c fn qjs_path2d_add_path(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, core.g_path2d_class_id) orelse return jsException();
    let p = unsafe { @as(*Path2DNative, @ptrCast(ptr)) };
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'addPath' on 'Path2D': 1 argument required.");
    const src_ptr = JS_GetOpaque(getArg(argc, argv, 0), core.g_path2d_class_id) orelse {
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


pub @c fn qjs_path2d_close_path(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, core.g_path2d_class_id) orelse return jsException();
    let p = unsafe { @as(*Path2DNative, @ptrCast(ptr)) };
    const ident: [6]f64 = [1.0, 0.0, 0.0, 1.0, 0.0, 0.0];
    if (!appendPathOpToList(ctx, &p.ops, PathOpKind.ClosePath, argc, argv, ident, false)) return jsException();
    return jsUndefined();
}


pub @c fn qjs_path2d_move_to(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, core.g_path2d_class_id) orelse return jsException();
    let p = unsafe { @as(*Path2DNative, @ptrCast(ptr)) };
    const ident: [6]f64 = [1.0, 0.0, 0.0, 1.0, 0.0, 0.0];
    if (!appendPathOpToList(ctx, &p.ops, PathOpKind.MoveTo, argc, argv, ident, false)) return jsException();
    return jsUndefined();
}


pub @c fn qjs_path2d_line_to(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, core.g_path2d_class_id) orelse return jsException();
    let p = unsafe { @as(*Path2DNative, @ptrCast(ptr)) };
    const ident: [6]f64 = [1.0, 0.0, 0.0, 1.0, 0.0, 0.0];
    if (!appendPathOpToList(ctx, &p.ops, PathOpKind.LineTo, argc, argv, ident, false)) return jsException();
    return jsUndefined();
}


pub @c fn qjs_path2d_quad_to(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, core.g_path2d_class_id) orelse return jsException();
    let p = unsafe { @as(*Path2DNative, @ptrCast(ptr)) };
    const ident: [6]f64 = [1.0, 0.0, 0.0, 1.0, 0.0, 0.0];
    if (!appendPathOpToList(ctx, &p.ops, PathOpKind.QuadTo, argc, argv, ident, false)) return jsException();
    return jsUndefined();
}


pub @c fn qjs_path2d_bezier_to(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, core.g_path2d_class_id) orelse return jsException();
    let p = unsafe { @as(*Path2DNative, @ptrCast(ptr)) };
    const ident: [6]f64 = [1.0, 0.0, 0.0, 1.0, 0.0, 0.0];
    if (!appendPathOpToList(ctx, &p.ops, PathOpKind.CubicTo, argc, argv, ident, false)) return jsException();
    return jsUndefined();
}


pub @c fn qjs_path2d_arc_to(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, core.g_path2d_class_id) orelse return jsException();
    let p = unsafe { @as(*Path2DNative, @ptrCast(ptr)) };
    const ident: [6]f64 = [1.0, 0.0, 0.0, 1.0, 0.0, 0.0];
    if (!appendPathOpToList(ctx, &p.ops, PathOpKind.ArcTo, argc, argv, ident, false)) return jsException();
    return jsUndefined();
}


pub @c fn qjs_path2d_rect(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, core.g_path2d_class_id) orelse return jsException();
    let p = unsafe { @as(*Path2DNative, @ptrCast(ptr)) };
    const ident: [6]f64 = [1.0, 0.0, 0.0, 1.0, 0.0, 0.0];
    if (!appendPathOpToList(ctx, &p.ops, PathOpKind.Rect, argc, argv, ident, false)) return jsException();
    return jsUndefined();
}


pub @c fn qjs_path2d_round_rect(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, core.g_path2d_class_id) orelse return jsException();
    let p = unsafe { @as(*Path2DNative, @ptrCast(ptr)) };
    const ident: [6]f64 = [1.0, 0.0, 0.0, 1.0, 0.0, 0.0];
    if (!appendPathOpToList(ctx, &p.ops, PathOpKind.RoundRect, argc, argv, ident, false)) return jsException();
    return jsUndefined();
}


pub @c fn qjs_path2d_arc(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, core.g_path2d_class_id) orelse return jsException();
    let p = unsafe { @as(*Path2DNative, @ptrCast(ptr)) };
    const ident: [6]f64 = [1.0, 0.0, 0.0, 1.0, 0.0, 0.0];
    if (!appendPathOpToList(ctx, &p.ops, PathOpKind.Arc, argc, argv, ident, false)) return jsException();
    return jsUndefined();
}


pub @c fn qjs_path2d_ellipse(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, core.g_path2d_class_id) orelse return jsException();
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


pub struct CanvasRenderingContext2DNative {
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


pub fn recordCanvasOp(ctx: *JSContext, c: *CanvasRenderingContext2DNative, op_name: []const u8, args: []const f64) {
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


pub fn defaultCanvasState(ctx: *JSContext): CanvasState {
    return CanvasState{
        stroke_style_val: jsNewString(ctx, "#000000"),
        fill_style_val: jsNewString(ctx, "#000000"),
        line_width: 1.0,
        line_cap: dupeStr("butt") orelse core.g_empty_u8[0..0],
        line_join: dupeStr("miter") orelse core.g_empty_u8[0..0],
        miter_limit: 10.0,
        line_dash: core.g_empty_f64[0..0],
        line_dash_offset: 0.0,
        global_alpha: 1.0,
        global_composite_op: dupeStr("source-over") orelse core.g_empty_u8[0..0],
        shadow_color: dupeStr("rgba(0, 0, 0, 0)") orelse core.g_empty_u8[0..0],
        shadow_blur: 0.0,
        shadow_offset_x: 0.0,
        shadow_offset_y: 0.0,
        font: dupeStr("10px sans-serif") orelse core.g_empty_u8[0..0],
        text_align: dupeStr("start") orelse core.g_empty_u8[0..0],
        text_baseline: dupeStr("alphabetic") orelse core.g_empty_u8[0..0],
        direction: dupeStr("inherit") orelse core.g_empty_u8[0..0],
        letter_spacing: dupeStr("0px") orelse core.g_empty_u8[0..0],
        word_spacing: dupeStr("0px") orelse core.g_empty_u8[0..0],
        font_kerning: dupeStr("auto") orelse core.g_empty_u8[0..0],
        font_stretch: dupeStr("normal") orelse core.g_empty_u8[0..0],
        font_variant_caps: dupeStr("normal") orelse core.g_empty_u8[0..0],
        text_rendering: dupeStr("auto") orelse core.g_empty_u8[0..0],
        lang: dupeStr("inherit") orelse core.g_empty_u8[0..0],
        filter: dupeStr("none") orelse core.g_empty_u8[0..0],
        image_smoothing_enabled: true,
        image_smoothing_quality: dupeStr("low") orelse core.g_empty_u8[0..0],
        matrix: [1.0, 0.0, 0.0, 1.0, 0.0, 0.0],
        has_clip: false,
        clip_x0: 0.0,
        clip_y0: 0.0,
        clip_x1: 0.0,
        clip_y1: 0.0,
        clip_mask: core.g_empty_u8[0..0],
        clip_mask_w: 0,
        clip_mask_h: 0,
    };
}


pub fn cloneCanvasState(ctx: *JSContext, s: *const CanvasState): CanvasState {
    const alloc = std.heap.c_allocator;
    const dash: []f64 = if (s.line_dash.len > 0) (unsafe { alloc.dupe(f64, s.line_dash) } catch core.g_empty_f64[0..0]) else core.g_empty_f64[0..0];
    let cm_copy: []u8 = core.g_empty_u8[0..0];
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
        line_cap: dupeStr(s.line_cap) orelse core.g_empty_u8[0..0],
        line_join: dupeStr(s.line_join) orelse core.g_empty_u8[0..0],
        miter_limit: s.miter_limit,
        line_dash: dash,
        line_dash_offset: s.line_dash_offset,
        global_alpha: s.global_alpha,
        global_composite_op: dupeStr(s.global_composite_op) orelse core.g_empty_u8[0..0],
        shadow_color: dupeStr(s.shadow_color) orelse core.g_empty_u8[0..0],
        shadow_blur: s.shadow_blur,
        shadow_offset_x: s.shadow_offset_x,
        shadow_offset_y: s.shadow_offset_y,
        font: dupeStr(s.font) orelse core.g_empty_u8[0..0],
        text_align: dupeStr(s.text_align) orelse core.g_empty_u8[0..0],
        text_baseline: dupeStr(s.text_baseline) orelse core.g_empty_u8[0..0],
        direction: dupeStr(s.direction) orelse core.g_empty_u8[0..0],
        letter_spacing: dupeStr(s.letter_spacing) orelse core.g_empty_u8[0..0],
        word_spacing: dupeStr(s.word_spacing) orelse core.g_empty_u8[0..0],
        font_kerning: dupeStr(s.font_kerning) orelse core.g_empty_u8[0..0],
        font_stretch: dupeStr(s.font_stretch) orelse core.g_empty_u8[0..0],
        font_variant_caps: dupeStr(s.font_variant_caps) orelse core.g_empty_u8[0..0],
        text_rendering: dupeStr(s.text_rendering) orelse core.g_empty_u8[0..0],
        lang: dupeStr(s.lang) orelse core.g_empty_u8[0..0],
        filter: dupeStr(s.filter) orelse core.g_empty_u8[0..0],
        image_smoothing_enabled: s.image_smoothing_enabled,
        image_smoothing_quality: dupeStr(s.image_smoothing_quality) orelse core.g_empty_u8[0..0],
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


pub @c fn qjs_ctx2d_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, core.g_ctx2d_class_id)) {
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


pub @c fn qjs_ctx2d_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, core.g_ctx2d_class_id)) {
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
    const obj = JS_NewObjectClass(ctx, core.g_ctx2d_class_id);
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


pub @c fn qjs_ctx2d_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target; * = argc; * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}


pub @c fn qjs_create_ctx2d_factory(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const canvas_val = if (argc >= 1) getArg(argc, argv, 0) else jsNull();
    const ctx2d = createCanvasRenderingContext2DObject(ctx, canvas_val);
    if (!jsIsException(ctx2d)) {
        webidlBindReceiverRealmProtoWithMark(ctx, ctx2d, canvas_val, "CanvasRenderingContext2D");
    }
    return ctx2d;
}


pub fn getCtx2DNative(ctx: *JSContext, this_val: JSValue): (*CanvasRenderingContext2DNative)? {
    if (ptr := webidlCheckBrand(ctx, this_val, core.g_ctx2d_class_id)) {
        return unsafe { @as(*CanvasRenderingContext2DNative, @ptrCast(ptr)) };
    }
    return null;
}


pub fn getCanvasDim(ctx: *JSContext, canvas_val: JSValue, prop: [*c]const u8, default_dim: u32): u32 {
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


pub fn ensureCtxBitmap(ctx: *JSContext, c: *CanvasRenderingContext2DNative): ([]u8)? {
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


pub fn appendNativeOpsToGfxPath(ops: []const PathOp, matrix: [6]f64, apply_tx: bool, path: *GfxPath2D, alloc: std.mem.Allocator) {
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


pub fn freeCanvasStateCtx(ctx: *JSContext, s: *CanvasState) {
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


// --- Line Dash ---

pub @c fn qjs_ctx2d_set_line_dash(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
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
    c.state.line_dash = core.g_empty_f64[0..0];
    if (invalid_val) return jsUndefined();
    c.state.line_dash = tmp.toOwnedSlice() catch core.g_empty_f64[0..0];
    return jsUndefined();
}


pub @c fn qjs_ctx2d_get_line_dash(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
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

pub @c fn qjs_ctx2d_get_recording_ops(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const c = getCtx2DNative(ctx, this_val) orelse return jsException();
    return JS_DupValue(ctx, c.ops_val);
}


pub @c fn qjs_ctx2d_clear_recording_ops(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    JS_FreeValue(ctx, c.ops_val);
    c.ops_val = JS_NewArray(ctx);
    return jsUndefined();
}


pub @c fn qjs_ctx2d_ops_count(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const c = getCtx2DNative(ctx, this_val) orelse return jsException();
    const len_v = unsafe { JS_GetPropertyStr(ctx, c.ops_val, "length") };
    defer JS_FreeValue(ctx, len_v);
    let len_i: i32 = 0;
    * = JS_ToInt32(ctx, &len_i, len_v);
    return jsInt(len_i);
}


// --- Getters & Setters ---

pub @c fn qjs_ctx2d_get_canvas(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const c = getCtx2DNative(ctx, this_val) orelse return jsException();
    return JS_DupValue(ctx, c.canvas_val);
}


pub @c fn qjs_ctx2d_get_fill_style(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const c = getCtx2DNative(ctx, this_val) orelse return jsException();
    return JS_DupValue(ctx, c.state.fill_style_val);
}


fn c2dSetStyleProp(ctx: *JSContext, canvas_val: JSValue, slot: *JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 1) return jsUndefined();
    const v = getArg(argc, argv, 0);
    if (JS_GetOpaque(v, core.g_canvas_gradient_class_id) != null || JS_GetOpaque(v, core.g_canvas_pattern_class_id) != null) {
        JS_FreeValue(ctx, slot.*);
        slot.* = JS_DupValue(ctx, v);
        return jsUndefined();
    }
    let cr: u8 = 0; let cg: u8 = 0; let cb: u8 = 0; let ca: u8 = 255;
    if (c2dExtractColorObject(ctx, v, &cr, &cg, &cb, &ca)) {
        if (formatted := formatCssRgba(cr, cg, cb, ca)) {
            JS_FreeValue(ctx, slot.*);
            slot.* = jsNewString(ctx, formatted);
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
        const cur_col: (CssColor)? = if (c2dContainsIgnoreCase(s, "currentcolor")) resolveCanvasCurrentColor(ctx, canvas_val) else null;
        if (pc := c2dParseColorFull(s, cur_col)) {
            const fmt_opt: ([]u8)? = if (pc.is_css4) formatCssColor4Srgb(pc.r_f, pc.g_f, pc.b_f, pc.a_f) else formatCssRgba(
                @as(u8, @intFromFloat(@max(0.0, @min(255.0, @round(pc.r_f * 255.0))))),
                @as(u8, @intFromFloat(@max(0.0, @min(255.0, @round(pc.g_f * 255.0))))),
                @as(u8, @intFromFloat(@max(0.0, @min(255.0, @round(pc.b_f * 255.0))))),
                @as(u8, @intFromFloat(@max(0.0, @min(255.0, @round(pc.a_f * 255.0))))),
            );
            if (formatted := fmt_opt) {
                JS_FreeValue(ctx, slot.*);
                slot.* = jsNewString(ctx, formatted);
                freeOwnedSlice(formatted);
            }
        }
    }
    return jsUndefined();
}

pub @c fn qjs_ctx2d_set_fill_style(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    return c2dSetStyleProp(ctx, c.canvas_val, &c.state.fill_style_val, argc, argv);
}


pub @c fn qjs_ctx2d_get_stroke_style(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const c = getCtx2DNative(ctx, this_val) orelse return jsException();
    return JS_DupValue(ctx, c.state.stroke_style_val);
}


pub @c fn qjs_ctx2d_set_stroke_style(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    return c2dSetStyleProp(ctx, c.canvas_val, &c.state.stroke_style_val, argc, argv);
}


pub @c fn qjs_ctx2d_get_line_width(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const c = getCtx2DNative(ctx, this_val) orelse return jsException();
    return jsFloat(c.state.line_width);
}

pub @c fn qjs_ctx2d_set_line_width(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (argc >= 1) {
        let ok = false;
        const v = toFiniteF64(ctx, getArg(argc, argv, 0), &ok);
        if (ok && v > 0.0) c.state.line_width = v;
    }
    return jsUndefined();
}


pub @c fn qjs_ctx2d_get_line_cap(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const c = getCtx2DNative(ctx, this_val) orelse return jsException();
    return jsNewString(ctx, c.state.line_cap);
}

pub @c fn qjs_ctx2d_set_line_cap(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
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


pub @c fn qjs_ctx2d_get_line_join(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const c = getCtx2DNative(ctx, this_val) orelse return jsException();
    return jsNewString(ctx, c.state.line_join);
}

pub @c fn qjs_ctx2d_set_line_join(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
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


pub @c fn qjs_ctx2d_get_miter_limit(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const c = getCtx2DNative(ctx, this_val) orelse return jsException();
    return jsFloat(c.state.miter_limit);
}

pub @c fn qjs_ctx2d_set_miter_limit(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (argc >= 1) {
        let ok = false;
        const v = toFiniteF64(ctx, getArg(argc, argv, 0), &ok);
        if (ok && v > 0.0) c.state.miter_limit = v;
    }
    return jsUndefined();
}


pub @c fn qjs_ctx2d_get_line_dash_offset(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const c = getCtx2DNative(ctx, this_val) orelse return jsException();
    return jsFloat(c.state.line_dash_offset);
}

pub @c fn qjs_ctx2d_set_line_dash_offset(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (argc >= 1) {
        let ok = false;
        const v = toFiniteF64(ctx, getArg(argc, argv, 0), &ok);
        if (ok) c.state.line_dash_offset = v;
    }
    return jsUndefined();
}


pub @c fn qjs_ctx2d_get_global_alpha(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const c = getCtx2DNative(ctx, this_val) orelse return jsException();
    return jsFloat(c.state.global_alpha);
}

pub @c fn qjs_ctx2d_set_global_alpha(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (argc >= 1) {
        let ok = false;
        const v = toFiniteF64(ctx, getArg(argc, argv, 0), &ok);
        if (ok && v >= 0.0 && v <= 1.0) c.state.global_alpha = v;
    }
    return jsUndefined();
}


pub @c fn qjs_ctx2d_get_global_comp_op(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const c = getCtx2DNative(ctx, this_val) orelse return jsException();
    return jsNewString(ctx, c.state.global_composite_op);
}

pub @c fn qjs_ctx2d_set_global_comp_op(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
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


pub @c fn qjs_ctx2d_get_shadow_color(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const c = getCtx2DNative(ctx, this_val) orelse return jsException();
    return jsNewString(ctx, c.state.shadow_color);
}

pub @c fn qjs_ctx2d_set_shadow_color(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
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


pub @c fn qjs_ctx2d_get_shadow_blur(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const c = getCtx2DNative(ctx, this_val) orelse return jsException();
    return jsFloat(c.state.shadow_blur);
}

pub @c fn qjs_ctx2d_set_shadow_blur(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (argc >= 1) {
        let ok = false;
        const v = toFiniteF64(ctx, getArg(argc, argv, 0), &ok);
        if (ok && v >= 0.0) c.state.shadow_blur = v;
    }
    return jsUndefined();
}


pub @c fn qjs_ctx2d_get_shadow_offset_x(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const c = getCtx2DNative(ctx, this_val) orelse return jsException();
    return jsFloat(c.state.shadow_offset_x);
}

pub @c fn qjs_ctx2d_set_shadow_offset_x(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (argc >= 1) {
        let ok = false;
        const v = toFiniteF64(ctx, getArg(argc, argv, 0), &ok);
        if (ok) c.state.shadow_offset_x = v;
    }
    return jsUndefined();
}


pub @c fn qjs_ctx2d_get_shadow_offset_y(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const c = getCtx2DNative(ctx, this_val) orelse return jsException();
    return jsFloat(c.state.shadow_offset_y);
}

pub @c fn qjs_ctx2d_set_shadow_offset_y(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (argc >= 1) {
        let ok = false;
        const v = toFiniteF64(ctx, getArg(argc, argv, 0), &ok);
        if (ok) c.state.shadow_offset_y = v;
    }
    return jsUndefined();
}


pub @c fn qjs_ctx2d_get_font(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const c = getCtx2DNative(ctx, this_val) orelse return jsException();
    return jsNewString(ctx, c.state.font);
}

pub @c fn qjs_ctx2d_set_font(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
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


pub @c fn qjs_ctx2d_get_text_align(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const c = getCtx2DNative(ctx, this_val) orelse return jsException();
    return jsNewString(ctx, c.state.text_align);
}

pub @c fn qjs_ctx2d_set_text_align(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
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


pub @c fn qjs_ctx2d_get_text_baseline(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const c = getCtx2DNative(ctx, this_val) orelse return jsException();
    return jsNewString(ctx, c.state.text_baseline);
}

pub @c fn qjs_ctx2d_set_text_baseline(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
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


pub @c fn qjs_ctx2d_get_direction(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const c = getCtx2DNative(ctx, this_val) orelse return jsException();
    return jsNewString(ctx, c.state.direction);
}

pub @c fn qjs_ctx2d_set_direction(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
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


pub @c fn qjs_ctx2d_get_letter_spacing(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const c = getCtx2DNative(ctx, this_val) orelse return jsException();
    return jsNewString(ctx, c.state.letter_spacing);
}

pub @c fn qjs_ctx2d_set_letter_spacing(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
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


pub @c fn qjs_ctx2d_get_word_spacing(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const c = getCtx2DNative(ctx, this_val) orelse return jsException();
    return jsNewString(ctx, c.state.word_spacing);
}

pub @c fn qjs_ctx2d_set_word_spacing(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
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


pub @c fn qjs_ctx2d_get_font_kerning(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const c = getCtx2DNative(ctx, this_val) orelse return jsException();
    return jsNewString(ctx, c.state.font_kerning);
}

pub @c fn qjs_ctx2d_set_font_kerning(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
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


pub @c fn qjs_ctx2d_get_font_stretch(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const c = getCtx2DNative(ctx, this_val) orelse return jsException();
    return jsNewString(ctx, c.state.font_stretch);
}

pub @c fn qjs_ctx2d_set_font_stretch(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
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


pub @c fn qjs_ctx2d_get_font_variant_caps(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const c = getCtx2DNative(ctx, this_val) orelse return jsException();
    return jsNewString(ctx, c.state.font_variant_caps);
}

pub @c fn qjs_ctx2d_set_font_variant_caps(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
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


pub @c fn qjs_ctx2d_get_text_rendering(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const c = getCtx2DNative(ctx, this_val) orelse return jsException();
    return jsNewString(ctx, c.state.text_rendering);
}

pub @c fn qjs_ctx2d_set_text_rendering(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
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


pub @c fn qjs_ctx2d_get_lang(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const c = getCtx2DNative(ctx, this_val) orelse return jsException();
    return jsNewString(ctx, c.state.lang);
}

pub @c fn qjs_ctx2d_set_lang(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (argc >= 1) {
        if (s := jsValToOwnedString(ctx, getArg(argc, argv, 0))) {
            freeOwnedSlice(c.state.lang);
            c.state.lang = s;
        }
    }
    return jsUndefined();
}


pub @c fn qjs_ctx2d_get_filter(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const c = getCtx2DNative(ctx, this_val) orelse return jsException();
    return jsNewString(ctx, c.state.filter);
}

pub @c fn qjs_ctx2d_set_filter(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (argc >= 1) {
        if (s := jsValToOwnedString(ctx, getArg(argc, argv, 0))) {
            freeOwnedSlice(c.state.filter);
            c.state.filter = s;
        }
    }
    return jsUndefined();
}


pub @c fn qjs_ctx2d_get_image_smoothing(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const c = getCtx2DNative(ctx, this_val) orelse return jsException();
    return jsBool(c.state.image_smoothing_enabled);
}

pub @c fn qjs_ctx2d_set_image_smoothing(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let c = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (argc >= 1) c.state.image_smoothing_enabled = jsToBool(ctx, getArg(argc, argv, 0));
    return jsUndefined();
}


pub @c fn qjs_ctx2d_get_image_smoothing_quality(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const c = getCtx2DNative(ctx, this_val) orelse return jsException();
    return jsNewString(ctx, c.state.image_smoothing_quality);
}

pub @c fn qjs_ctx2d_set_image_smoothing_quality(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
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


pub @c fn qjs_ctx2d_draw_focus_if_needed(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = getCtx2DNative(ctx, this_val) orelse return jsException();
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'drawFocusIfNeeded' on 'CanvasRenderingContext2D': 1 argument required.");
    * = argv;
    return jsUndefined();
}
