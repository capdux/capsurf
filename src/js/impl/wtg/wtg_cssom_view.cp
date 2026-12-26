// src/js/impl/wtg/wtg_cssom_view.cp
// Split module from window_tail_globals_impl.cp

import {
    JSContext,
    JSValue,
    JS_TAG_INT,
    JS_TAG_FLOAT64,
    JS_GetGlobalObject,
    JS_GetPropertyStr,
    JS_SetPropertyStr,
    JS_GetPropertyUint32,
    JS_SetPropertyUint32,
    JS_DefinePropertyValueStr,
    JS_DefinePropertyGetSet,
    JS_NewAtom,
    JS_FreeAtom,
    JS_NewObject,
    JS_NewArray,
    JS_NewCFunctionData2,
    JS_Call,
    JS_CallConstructor,
    JS_ToFloat64,
    JS_FreeValue,
    JS_DupValue,
    JS_GetException,
    JS_IsArray,
    JS_IsFunction,
    JS_Eval,
    JS_PROP_CONFIGURABLE,
    JS_PROP_WRITABLE,
    JS_PROP_C_W_E,
    jsInt,
    jsFloat,
    jsBool,
    jsNewString,
    jsUndefined,
    jsNull,
    jsException,
    jsIsUndefined,
    jsIsNull,
    jsIsException,
    jsToBool,
} from "../../qjs_engine.cp";
import { OwnedBytes } from "cap:col";
import {
    wtgClearExc,
    wtgCvTrimAscii,
    wtgGetArg,
    wtgGetInternalFrameElement,
    wtgGetOwnPropDesc,
    wtgIsObj,
    wtgMarkNative,
    wtgPromiseReject,
    wtgSameObj,
    wtgSetGlobalAll,
    wtgTdDispatchInputEv,
    wtgTdGetBoolProp,
    wtgTdInsertTextIntoFormEl,
    wtgTdIsContentEditableEl,
    wtgTdTagIs,
    wtgToSlice,
} from "./wtg_common.cp";

fn wtgCvPropF64(ctx: *JSContext, obj: JSValue, name: [*:0]const u8, fallback: f64): f64 {
    if (!wtgIsObj(obj)) return fallback;
    const v = unsafe { JS_GetPropertyStr(ctx, obj, name) };
    defer JS_FreeValue(ctx, v);
    if (jsIsException(v)) {
        wtgClearExc(ctx);
        return fallback;
    }
    if (v.tag != JS_TAG_INT && v.tag != JS_TAG_FLOAT64) return fallback;
    let out: f64 = fallback;
    if (JS_ToFloat64(ctx, &out, v) < 0) {
        wtgClearExc(ctx);
        return fallback;
    }
    if (std.math.isNan(out)) return fallback;
    return out;
}

fn wtgCvParseLeadingF64(s: []const u8): f64 {
    const t = wtgCvTrimAscii(s);
    if (t.len == 0) return 0.0;
    let end: usize = 0;
    if (end < t.len && (t[end] == '-' || t[end] == '+')) end += 1;
    let saw_dot = false;
    while (end < t.len) : (end += 1) {
        const ch = t[end];
        if (ch >= '0' && ch <= '9') continue;
        if (ch == '.' && !saw_dot) {
            saw_dot = true;
            continue;
        }
        break;
    }
    if (end == 0) return 0.0;
    return std.fmt.parseFloat(f64, t[0..end]) catch 0.0;
}

fn wtgCvCallMethod0(ctx: *JSContext, obj: JSValue, name: [*:0]const u8): JSValue {
    if (!wtgIsObj(obj)) return jsUndefined();
    const fn_v = unsafe { JS_GetPropertyStr(ctx, obj, name) };
    defer JS_FreeValue(ctx, fn_v);
    if (!JS_IsFunction(ctx, fn_v)) return jsUndefined();
    let dummy: [1]JSValue = [jsUndefined()];
    const res = unsafe { JS_Call(ctx, fn_v, obj, 0, @ptrCast(&dummy[0])) };
    if (jsIsException(res)) {
        wtgClearExc(ctx);
        return jsUndefined();
    }
    return res;
}

fn wtgCvGetAttrSlice(ctx: *JSContext, alloc: std.mem.Allocator, el: JSValue, attr: [*:0]const u8): []u8 {
    if (!wtgIsObj(el)) return "";
    const ga = unsafe { JS_GetPropertyStr(ctx, el, "getAttribute") };
    defer JS_FreeValue(ctx, ga);
    if (!JS_IsFunction(ctx, ga)) return "";
    const k = jsNewString(ctx, std.mem.span(attr));
    defer JS_FreeValue(ctx, k);
    let args: [1]JSValue = [k];
    const r = unsafe { JS_Call(ctx, ga, el, 1, @ptrCast(&args[0])) };
    if (jsIsException(r)) {
        wtgClearExc(ctx);
        return "";
    }
    defer JS_FreeValue(ctx, r);
    if (jsIsNull(r) || jsIsUndefined(r)) return "";
    return wtgToSlice(ctx, alloc, r);
}

fn wtgCvGetPropSlice(ctx: *JSContext, alloc: std.mem.Allocator, obj: JSValue, prop: [*:0]const u8): []u8 {
    if (!wtgIsObj(obj)) return "";
    const v = unsafe { JS_GetPropertyStr(ctx, obj, prop) };
    if (jsIsException(v)) {
        wtgClearExc(ctx);
        return "";
    }
    defer JS_FreeValue(ctx, v);
    if (jsIsNull(v) || jsIsUndefined(v)) return "";
    return wtgToSlice(ctx, alloc, v);
}

@c fn wtgCvElemScrollArgsWrapper(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = magic;
    const orig_fn = unsafe { func_data[0] };
    const res = unsafe { JS_Call(ctx, orig_fn, this_val, argc, argv) };
    if (jsIsException(res)) {
        if (wtgIsObj(this_val) && argc == 1) {
            const global = JS_GetGlobalObject(ctx);
            defer JS_FreeValue(ctx, global);
            const exc = JS_GetException(ctx);
            defer JS_FreeValue(ctx, exc);
            return wtgPromiseReject(ctx, global, exc);
        }
        return jsException();
    }
    return res;
}

@c fn wtgCvElemScrollLeftSetWrapper(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = magic;
    const orig_set = unsafe { func_data[0] };
    const orig_res = unsafe { JS_Call(ctx, orig_set, this_val, argc, argv) };
    if (jsIsException(orig_res)) return orig_res;
    JS_FreeValue(ctx, orig_res);

    if (!wtgIsObj(this_val) || argc < 1) return jsUndefined();

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    const doc = unsafe { JS_GetPropertyStr(ctx, global, "document") };
    defer JS_FreeValue(ctx, doc);
    if (wtgIsObj(doc)) {
        const de = unsafe { JS_GetPropertyStr(ctx, doc, "documentElement") };
        const is_de = wtgSameObj(this_val, de);
        JS_FreeValue(ctx, de);
        if (is_de) return jsUndefined();
    }

    const gcs = unsafe { JS_GetPropertyStr(ctx, global, "getComputedStyle") };
    defer JS_FreeValue(ctx, gcs);
    if (!JS_IsFunction(ctx, gcs)) return jsUndefined();

    let g_args: [1]JSValue = [this_val];
    const cs = unsafe { JS_Call(ctx, gcs, global, 1, @ptrCast(&g_args[0])) };
    if (jsIsException(cs)) {
        wtgClearExc(ctx);
        return jsUndefined();
    }
    defer JS_FreeValue(ctx, cs);
    if (!wtgIsObj(cs)) return jsUndefined();

    const alloc = std.heap.c_allocator;
    const dir_s = wtgCvGetPropSlice(ctx, alloc, cs, "direction");
    defer unsafe { alloc.free(dir_s); }
    if (!std.ascii.eqlIgnoreCase(wtgCvTrimAscii(dir_s), "rtl")) return jsUndefined();

    const ox_s = wtgCvGetPropSlice(ctx, alloc, cs, "overflowX");
    defer unsafe { alloc.free(ox_s); }
    const ox_t = wtgCvTrimAscii(ox_s);
    if (!std.ascii.eqlIgnoreCase(ox_t, "scroll") && !std.ascii.eqlIgnoreCase(ox_t, "auto") && !std.ascii.eqlIgnoreCase(ox_t, "hidden")) {
        return jsUndefined();
    }

    let wm_s = wtgCvGetPropSlice(ctx, alloc, cs, "writingMode");
    if (wtgCvTrimAscii(wm_s).len == 0) {
        unsafe { alloc.free(wm_s); }
        wm_s = wtgCvGetPropSlice(ctx, alloc, cs, "writing-mode");
    }
    defer unsafe { alloc.free(wm_s); }
    const wm_t = wtgCvTrimAscii(wm_s);
    const is_vlr = std.ascii.eqlIgnoreCase(wm_t, "vertical-lr") || std.ascii.eqlIgnoreCase(wm_t, "sideways-lr");
    const is_vrl = std.ascii.eqlIgnoreCase(wm_t, "vertical-rl") || std.ascii.eqlIgnoreCase(wm_t, "sideways-rl");

    let num: f64 = 0.0;
    if (JS_ToFloat64(ctx, &num, unsafe { argv[0] }) < 0) {
        wtgClearExc(ctx);
        return jsUndefined();
    }
    if (std.math.isNan(num)) num = 0.0;

    const cw = wtgCvPropF64(ctx, this_val, "clientWidth", 0.0);
    const ow = wtgCvPropF64(ctx, this_val, "offsetWidth", cw);
    const cl = wtgCvPropF64(ctx, this_val, "clientLeft", 0.0);
    const bdr_l_s = wtgCvGetPropSlice(ctx, alloc, cs, "borderLeftWidth");
    defer unsafe { alloc.free(bdr_l_s); }
    const bdr_l = wtgCvParseLeadingF64(bdr_l_s);
    const bdr_r_s = wtgCvGetPropSlice(ctx, alloc, cs, "borderRightWidth");
    defer unsafe { alloc.free(bdr_r_s); }
    const bdr_r = wtgCvParseLeadingF64(bdr_r_s);
    const sb_w = @max(0.0, ow - cw - bdr_l - bdr_r);

    const r = wtgCvCallMethod0(ctx, this_val, "getBoundingClientRect");
    defer JS_FreeValue(ctx, r);
    if (!wtgIsObj(r)) return jsUndefined();
    const r_left = wtgCvPropF64(ctx, r, "left", 0.0);

    if (!is_vlr && !is_vrl && (cl > bdr_l + 0.5 || sb_w > 0.5)) {
        // horizontal-tb; direction:rtl with left-side scrollbar
        // Measure unscrolled child geometry at _scrollLeft = 0 so orig_set's offset does not skew cr.left
        unsafe { * = JS_SetPropertyStr(ctx, this_val, "_scrollLeft", jsFloat(0.0)); }
        const left_off = @max(cl, bdr_l + sb_w);
        const pad_right_edge = r_left + left_off + cw;
        let max_w = cw;
        let child = unsafe { JS_GetPropertyStr(ctx, this_val, "firstElementChild") };
        let cnt: usize = 0;
        while (wtgIsObj(child) && cnt < 128) : (cnt += 1) {
            const cr = wtgCvCallMethod0(ctx, child, "getBoundingClientRect");
            if (wtgIsObj(cr)) {
                const cr_l = wtgCvPropF64(ctx, cr, "left", pad_right_edge);
                const cr_r = wtgCvPropF64(ctx, cr, "right", pad_right_edge);
                const neg_x = @max(pad_right_edge - cr_l, cr_r - cr_l);
                if (neg_x > max_w) max_w = neg_x;
            }
            JS_FreeValue(ctx, cr);
            const nxt = unsafe { JS_GetPropertyStr(ctx, child, "nextElementSibling") };
            JS_FreeValue(ctx, child);
            child = nxt;
        }
        JS_FreeValue(ctx, child);
        const max_scroll = @max(0.0, @round((max_w - cw) * 4.0) / 4.0);
        const target = @max(-max_scroll, @min(0.0, num));
        unsafe { * = JS_SetPropertyStr(ctx, this_val, "_scrollLeft", jsFloat(target)); }
    } else if (is_vlr && num > 0.0) {
        // vertical-lr; direction:rtl has positive scrollLeft axis
        const cur_sl = wtgCvPropF64(ctx, this_val, "_scrollLeft", 0.0);
        if (cur_sl == 0.0) {
            const pad_left_edge = r_left + cl;
            let max_w = cw;
            let child = unsafe { JS_GetPropertyStr(ctx, this_val, "firstElementChild") };
            let cnt: usize = 0;
            while (wtgIsObj(child) && cnt < 128) : (cnt += 1) {
                const cr = wtgCvCallMethod0(ctx, child, "getBoundingClientRect");
                if (wtgIsObj(cr)) {
                    const cr_l = wtgCvPropF64(ctx, cr, "left", pad_left_edge);
                    const cr_r = wtgCvPropF64(ctx, cr, "right", pad_left_edge);
                    const pos_x = @max(cr_r - pad_left_edge, cr_r - cr_l);
                    if (pos_x > max_w) max_w = pos_x;
                }
                JS_FreeValue(ctx, cr);
                const nxt = unsafe { JS_GetPropertyStr(ctx, child, "nextElementSibling") };
                JS_FreeValue(ctx, child);
                child = nxt;
            }
            JS_FreeValue(ctx, child);
            const max_scroll = @max(0.0, @round((max_w - cw) * 4.0) / 4.0);
            if (max_scroll > 0.0) {
                const target = @max(0.0, @min(max_scroll, num));
                unsafe { * = JS_SetPropertyStr(ctx, this_val, "_scrollLeft", jsFloat(target)); }
            }
        }
    }

    return jsUndefined();
}

@c fn wtgCvElemScrollIntoViewWrapper(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = magic;
    const orig_siv = unsafe { func_data[0] };
    if (wtgIsObj(this_val)) {
        const global = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, global);
        const gcs = unsafe { JS_GetPropertyStr(ctx, global, "getComputedStyle") };
        defer JS_FreeValue(ctx, gcs);
        if (JS_IsFunction(ctx, gcs)) {
            const alloc = std.heap.c_allocator;
            const doc = unsafe { JS_GetPropertyStr(ctx, global, "document") };
            defer JS_FreeValue(ctx, doc);
            const doc_body = if (wtgIsObj(doc)) unsafe { JS_GetPropertyStr(ctx, doc, "body") } else jsNull();
            defer JS_FreeValue(ctx, doc_body);
            const doc_el = if (wtgIsObj(doc)) unsafe { JS_GetPropertyStr(ctx, doc, "documentElement") } else jsNull();
            defer JS_FreeValue(ctx, doc_el);

            let found_sticky = false;
            let cur = JS_DupValue(ctx, this_val);
            let depth: usize = 0;
            while (wtgIsObj(cur) && depth < 32) : (depth += 1) {
                if (wtgSameObj(cur, doc_body) || wtgSameObj(cur, doc_el)) break;
                let g_args: [1]JSValue = [cur];
                const cs = unsafe { JS_Call(ctx, gcs, global, 1, @ptrCast(&g_args[0])) };
                if (jsIsException(cs)) {
                    wtgClearExc(ctx);
                } else if (wtgIsObj(cs)) {
                    const pos_s = wtgCvGetPropSlice(ctx, alloc, cs, "position");
                    const is_sticky = std.ascii.eqlIgnoreCase(wtgCvTrimAscii(pos_s), "sticky");
                    unsafe { alloc.free(pos_s); }
                    if (is_sticky) found_sticky = true;

                    const oy_s = wtgCvGetPropSlice(ctx, alloc, cs, "overflowY");
                    const oy_t = wtgCvTrimAscii(oy_s);
                    const sy_css = std.ascii.eqlIgnoreCase(oy_t, "auto") || std.ascii.eqlIgnoreCase(oy_t, "scroll") || std.ascii.eqlIgnoreCase(oy_t, "hidden");
                    unsafe { alloc.free(oy_s); }

                    const ox_s = wtgCvGetPropSlice(ctx, alloc, cs, "overflowX");
                    const ox_t = wtgCvTrimAscii(ox_s);
                    const sx_css = std.ascii.eqlIgnoreCase(ox_t, "auto") || std.ascii.eqlIgnoreCase(ox_t, "scroll") || std.ascii.eqlIgnoreCase(ox_t, "hidden");
                    unsafe { alloc.free(ox_s); }

                    const can_scroll = (sy_css && wtgCvPropF64(ctx, cur, "scrollHeight", 0.0) > wtgCvPropF64(ctx, cur, "clientHeight", 0.0)) ||
                        (sx_css && wtgCvPropF64(ctx, cur, "scrollWidth", 0.0) > wtgCvPropF64(ctx, cur, "clientWidth", 0.0));
                    JS_FreeValue(ctx, cs);

                    if (can_scroll) {
                        if (found_sticky) {
                            const cur_st = wtgCvPropF64(ctx, cur, "scrollTop", 0.0);
                            const cur_sl = wtgCvPropF64(ctx, cur, "scrollLeft", 0.0);
                            if (cur_st != 0.0 || cur_sl != 0.0) {
                                const unstuck_r = wtgCvCallMethod0(ctx, this_val, "getBoundingClientRect");
                                const prev_ign = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_ignore_sticky") };
                                unsafe { * = JS_SetPropertyStr(ctx, global, "__capsurf_ignore_sticky", jsBool(false)); }
                                const stuck_r = wtgCvCallMethod0(ctx, this_val, "getBoundingClientRect");
                                const cur_r = wtgCvCallMethod0(ctx, cur, "getBoundingClientRect");
                                unsafe { * = JS_SetPropertyStr(ctx, global, "__capsurf_ignore_sticky", prev_ign); }

                                let should_skip = false;
                                if (wtgIsObj(unstuck_r) && wtgIsObj(stuck_r) && wtgIsObj(cur_r)) {
                                    const ut = wtgCvPropF64(ctx, unstuck_r, "top", 0.0);
                                    const ul = wtgCvPropF64(ctx, unstuck_r, "left", 0.0);
                                    const st_top = wtgCvPropF64(ctx, stuck_r, "top", 0.0);
                                    const st_bot = wtgCvPropF64(ctx, stuck_r, "bottom", 0.0);
                                    const st_left = wtgCvPropF64(ctx, stuck_r, "left", 0.0);
                                    const st_right = wtgCvPropF64(ctx, stuck_r, "right", 0.0);
                                    const ct = wtgCvPropF64(ctx, cur_r, "top", 0.0);
                                    const cb = wtgCvPropF64(ctx, cur_r, "bottom", 0.0);
                                    const cl_r = wtgCvPropF64(ctx, cur_r, "left", 0.0);
                                    const cr_r = wtgCvPropF64(ctx, cur_r, "right", 0.0);
                                    const vw = wtgCvPropF64(ctx, global, "innerWidth", 1280.0);
                                    const vh = wtgCvPropF64(ctx, global, "innerHeight", 720.0);

                                    const is_stuck = (@abs(st_top - ut) > 0.5) || (@abs(st_left - ul) > 0.5);
                                    const in_cur = st_top >= ct - 0.5 && st_bot <= cb + 0.5 && st_left >= cl_r - 0.5 && st_right <= cr_r + 0.5;
                                    const in_vp = st_top >= -0.5 && st_bot <= vh + 0.5 && st_left >= -0.5 && st_right <= vw + 0.5;
                                    if (is_stuck && in_cur && in_vp) should_skip = true;
                                }
                                JS_FreeValue(ctx, unstuck_r);
                                JS_FreeValue(ctx, stuck_r);
                                JS_FreeValue(ctx, cur_r);
                                if (should_skip) {
                                    JS_FreeValue(ctx, cur);
                                    return jsUndefined();
                                }
                            }
                        }
                        break;
                    }
                } else {
                    JS_FreeValue(ctx, cs);
                }

                const pe = unsafe { JS_GetPropertyStr(ctx, cur, "parentElement") };
                JS_FreeValue(ctx, cur);
                cur = pe;
            }
            JS_FreeValue(ctx, cur);
        }
    }
    return unsafe { JS_Call(ctx, orig_siv, this_val, argc, argv) };
}

fn wtgCvGetIframeViewport(ctx: *JSContext, fe: JSValue): [2]f64 {
    const alloc = std.heap.c_allocator;
    let w: f64 = 0.0;
    let h: f64 = 0.0;

    // 1. Explicit inline style width/height (e.g. style="width: 200px")
    const st = unsafe { JS_GetPropertyStr(ctx, fe, "style") };
    if (wtgIsObj(st)) {
        const sw_s = wtgCvGetPropSlice(ctx, alloc, st, "width");
        const sw_t = wtgCvTrimAscii(sw_s);
        if (sw_t.len > 2 && std.ascii.eqlIgnoreCase(sw_t[sw_t.len - 2..], "px")) {
            w = wtgCvParseLeadingF64(sw_t);
        }
        unsafe { alloc.free(sw_s); }
        const sh_s = wtgCvGetPropSlice(ctx, alloc, st, "height");
        const sh_t = wtgCvTrimAscii(sh_s);
        if (sh_t.len > 2 && std.ascii.eqlIgnoreCase(sh_t[sh_t.len - 2..], "px")) {
            h = wtgCvParseLeadingF64(sh_t);
        }
        unsafe { alloc.free(sh_s); }
    }
    JS_FreeValue(ctx, st);

    // 2. IDL / JS properties (iframe.width / iframe.height)
    if (w <= 0.0) {
        const w_prop = wtgCvGetPropSlice(ctx, alloc, fe, "width");
        w = wtgCvParseLeadingF64(w_prop);
        unsafe { alloc.free(w_prop); }
    }
    if (h <= 0.0) {
        const h_prop = wtgCvGetPropSlice(ctx, alloc, fe, "height");
        h = wtgCvParseLeadingF64(h_prop);
        unsafe { alloc.free(h_prop); }
    }

    // 3. HTML attributes (getAttribute("width") / getAttribute("height"))
    if (w <= 0.0) {
        const w_attr = wtgCvGetAttrSlice(ctx, alloc, fe, "width");
        w = wtgCvParseLeadingF64(w_attr);
        unsafe { alloc.free(w_attr); }
    }
    if (h <= 0.0) {
        const h_attr = wtgCvGetAttrSlice(ctx, alloc, fe, "height");
        h = wtgCvParseLeadingF64(h_attr);
        unsafe { alloc.free(h_attr); }
    }

    // 4. Layout box fallback
    if (w <= 0.0 || h <= 0.0) {
        const r = wtgCvCallMethod0(ctx, fe, "getBoundingClientRect");
        if (wtgIsObj(r)) {
            if (w <= 0.0) w = wtgCvPropF64(ctx, r, "width", 0.0);
            if (h <= 0.0) h = wtgCvPropF64(ctx, r, "height", 0.0);
        }
        JS_FreeValue(ctx, r);
    }
    if (w <= 0.0) w = 300.0;
    if (h <= 0.0) h = 150.0;
    let out: [2]f64 = [w, h];
    return out;
}

fn wtgCvEvalAspectRatio(raw_q: []const u8, w: f64, h: f64): bool? {
    const tr = wtgCvTrimAscii(raw_q);
    if (tr.len < 16 || tr[0] != '(' || tr[tr.len - 1] != ')') return null;
    const inner = wtgCvTrimAscii(tr[1..(tr.len - 1)]);
    const colon = std.mem.indexOfScalar(u8, inner, ':') orelse return null;
    const feat = wtgCvTrimAscii(inner[0..colon]);
    const val = wtgCvTrimAscii(inner[(colon + 1)..]);
    let kind: i32 = 0;
    if (std.ascii.eqlIgnoreCase(feat, "aspect-ratio")) {
        kind = 1;
    } else if (std.ascii.eqlIgnoreCase(feat, "min-aspect-ratio")) {
        kind = 2;
    } else if (std.ascii.eqlIgnoreCase(feat, "max-aspect-ratio")) {
        kind = 3;
    } else {
        return null;
    }
    let target_ratio: f64 = 0.0;
    if (slash := std.mem.indexOfScalar(u8, val, '/')) {
        const num = wtgCvParseLeadingF64(val[0..slash]);
        const den = wtgCvParseLeadingF64(val[(slash + 1)..]);
        if (den <= 0.0 || num < 0.0) return false;
        target_ratio = num / den;
    } else {
        const num = wtgCvParseLeadingF64(val);
        if (num < 0.0) return false;
        target_ratio = num;
    }
    if (h <= 0.0) return false;
    const actual_ratio = w / h;
    if (kind == 1) return @abs(actual_ratio - target_ratio) < 1.0e-6;
    if (kind == 2) return actual_ratio >= target_ratio - 1.0e-9;
    return actual_ratio <= target_ratio + 1.0e-9;
}

fn wtgCvSyncIframeViewport(ctx: *JSContext, win: JSValue, fe: JSValue) {
    const wh = wtgCvGetIframeViewport(ctx, fe);
    const cur_w = wtgCvPropF64(ctx, win, "innerWidth", -1.0);
    const cur_h = wtgCvPropF64(ctx, win, "innerHeight", -1.0);
    if (@abs(cur_w - wh[0]) > 0.5) {
        unsafe { * = JS_DefinePropertyValueStr(ctx, win, "innerWidth", jsFloat(wh[0]), JS_PROP_C_W_E); }
    }
    if (@abs(cur_h - wh[1]) > 0.5) {
        unsafe { * = JS_DefinePropertyValueStr(ctx, win, "innerHeight", jsFloat(wh[1]), JS_PROP_C_W_E); }
    }
}

fn wtgCvNormalizeMediaQuery(alloc: std.mem.Allocator, raw_q: []const u8, cur_ser: []const u8, is_invalid: *bool): ([]u8)? {
    is_invalid.* = false;
    const tr = wtgCvTrimAscii(raw_q);
    if (std.mem.indexOf(u8, tr, "::") != null || std.mem.indexOf(u8, cur_ser, ": :") != null || (tr.len > 0 && tr[0] == ':')) {
        is_invalid.* = true;
        return unsafe { alloc.dupe(u8, "not all") } catch return null;
    }
    if (cur_ser.len == 0) return null;

    let out = OwnedBytes.init(alloc);
    let changed = false;
    let start: usize = 0;
    let first = true;
    let i: usize = 0;
    while (i <= cur_ser.len) : (i += 1) {
        if (i == cur_ser.len || cur_ser[i] == ',') {
            let br = wtgCvTrimAscii(cur_ser[start..i]);
            if (br.len >= 9 && std.ascii.eqlIgnoreCase(br[0..8], "all and ") && br[8] == '(') {
                br = br[8..];
                changed = true;
            }
            if (!first) {
                out.appendSlice(", ") catch { out.deinit(); return null; };
            }
            out.appendSlice(br) catch { out.deinit(); return null; };
            first = false;
            start = i + 1;
        }
    }
    if (!changed) {
        out.deinit();
        return null;
    }
    return out.toOwnedSlice() catch {
        out.deinit();
        return null;
    };
}

fn wtgCvCheckLiveMqls(ctx: *JSContext, global: JSValue) {
    const arr = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_live_mqls") };
    defer JS_FreeValue(ctx, arr);
    if (!JS_IsArray(arr)) return;
    const len_f = wtgCvPropF64(ctx, arr, "length", 0.0);
    const len: u32 = if (len_f > 0.0) @intFromFloat(@min(len_f, 128.0)) else 0;
    let i: u32 = 0;
    while (i < len) : (i += 1) {
        const entry = JS_GetPropertyUint32(ctx, arr, i);
        if (!wtgIsObj(entry)) {
            JS_FreeValue(ctx, entry);
            continue;
        }
        const fe = unsafe { JS_GetPropertyStr(ctx, entry, "fe") };
        const win = unsafe { JS_GetPropertyStr(ctx, entry, "win") };
        const mql = unsafe { JS_GetPropertyStr(ctx, entry, "mql") };
        const q = unsafe { JS_GetPropertyStr(ctx, entry, "query") };
        const orig_mm = unsafe { JS_GetPropertyStr(ctx, entry, "origMm") };
        const last_v = unsafe { JS_GetPropertyStr(ctx, entry, "lastMatches") };
        const last_m = jsToBool(ctx, last_v);
        JS_FreeValue(ctx, last_v);

        let connected = false;
        if (wtgIsObj(fe)) {
            const pn = unsafe { JS_GetPropertyStr(ctx, fe, "parentNode") };
            connected = wtgIsObj(pn);
            JS_FreeValue(ctx, pn);
        }

        if (connected && wtgIsObj(win) && wtgIsObj(mql) && JS_IsFunction(ctx, orig_mm)) {
            wtgCvSyncIframeViewport(ctx, win, fe);
            let q_args: [1]JSValue = [q];
            const tmp = unsafe { JS_Call(ctx, orig_mm, win, 1, @ptrCast(&q_args[0])) };
            if (!jsIsException(tmp) && wtgIsObj(tmp)) {
                const nm_v = unsafe { JS_GetPropertyStr(ctx, tmp, "matches") };
                let new_m = jsToBool(ctx, nm_v);
                JS_FreeValue(ctx, nm_v);
                const q_s = wtgToSlice(ctx, std.heap.c_allocator, q);
                const wh = wtgCvGetIframeViewport(ctx, fe);
                if (ar_m := wtgCvEvalAspectRatio(q_s, wh[0], wh[1])) {
                    new_m = ar_m;
                }
                unsafe { std.heap.c_allocator.free(q_s); }
                if (new_m != last_m) {
                    unsafe { * = JS_SetPropertyStr(ctx, entry, "lastMatches", jsBool(new_m)); }
                    unsafe { * = JS_DefinePropertyValueStr(ctx, mql, "matches", jsBool(new_m), JS_PROP_CONFIGURABLE); }
                    let mqle_ctor = unsafe { JS_GetPropertyStr(ctx, win, "MediaQueryListEvent") };
                    if (!JS_IsFunction(ctx, mqle_ctor)) {
                        JS_FreeValue(ctx, mqle_ctor);
                        mqle_ctor = unsafe { JS_GetPropertyStr(ctx, global, "MediaQueryListEvent") };
                    }
                    if (JS_IsFunction(ctx, mqle_ctor)) {
                        const init_obj = JS_NewObject(ctx);
                        const med_v = unsafe { JS_GetPropertyStr(ctx, mql, "media") };
                        unsafe { * = JS_SetPropertyStr(ctx, init_obj, "media", med_v); }
                        unsafe { * = JS_SetPropertyStr(ctx, init_obj, "matches", jsBool(new_m)); }
                        unsafe { * = JS_SetPropertyStr(ctx, init_obj, "bubbles", jsBool(false)); }
                        unsafe { * = JS_SetPropertyStr(ctx, init_obj, "cancelable", jsBool(false)); }
                        const ev_type = jsNewString(ctx, "change");
                        let c_args: [2]JSValue = [ev_type, init_obj];
                        const ev = unsafe { JS_CallConstructor(ctx, mqle_ctor, 2, @ptrCast(&c_args[0])) };
                        JS_FreeValue(ctx, ev_type);
                        JS_FreeValue(ctx, init_obj);
                        if (!jsIsException(ev) && wtgIsObj(ev)) {
                            const de_fn = unsafe { JS_GetPropertyStr(ctx, mql, "dispatchEvent") };
                            if (JS_IsFunction(ctx, de_fn)) {
                                let d_args: [1]JSValue = [ev];
                                const dr = unsafe { JS_Call(ctx, de_fn, mql, 1, @ptrCast(&d_args[0])) };
                                if (jsIsException(dr)) wtgClearExc(ctx) else JS_FreeValue(ctx, dr);
                            }
                            JS_FreeValue(ctx, de_fn);

                            const onch = unsafe { JS_GetPropertyStr(ctx, mql, "onchange") };
                            if (JS_IsFunction(ctx, onch)) {
                                let o_args: [1]JSValue = [ev];
                                const or_v = unsafe { JS_Call(ctx, onch, mql, 1, @ptrCast(&o_args[0])) };
                                if (jsIsException(or_v)) wtgClearExc(ctx) else JS_FreeValue(ctx, or_v);
                            }
                            JS_FreeValue(ctx, onch);
                        } else if (jsIsException(ev)) {
                            wtgClearExc(ctx);
                        }
                        JS_FreeValue(ctx, ev);
                    }
                    JS_FreeValue(ctx, mqle_ctor);
                }
            } else if (jsIsException(tmp)) {
                wtgClearExc(ctx);
            }
            JS_FreeValue(ctx, tmp);
        }

        JS_FreeValue(ctx, fe);
        JS_FreeValue(ctx, win);
        JS_FreeValue(ctx, mql);
        JS_FreeValue(ctx, q);
        JS_FreeValue(ctx, orig_mm);
        JS_FreeValue(ctx, entry);
    }
}

@c fn wtgCvRafCbTrampoline(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = magic;
    const user_cb = unsafe { func_data[0] };
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    wtgCvCheckLiveMqls(ctx, global);

    const doc = unsafe { JS_GetPropertyStr(ctx, global, "document") };
    defer JS_FreeValue(ctx, doc);
    if (wtgIsObj(doc)) {
        const tl = unsafe { JS_GetPropertyStr(ctx, doc, "timeline") };
        defer JS_FreeValue(ctx, tl);
        if (wtgIsObj(tl)) {
            const ct = unsafe { JS_GetPropertyStr(ctx, tl, "currentTime") };
            if (!jsIsException(ct)) {
                let ct_num: f64 = 0.0;
                if ((ct.tag == JS_TAG_INT || ct.tag == JS_TAG_FLOAT64) && JS_ToFloat64(ctx, &ct_num, ct) >= 0 && !std.math.isNan(ct_num)) {
                    let cb_args: [1]JSValue = [ct];
                    const res = unsafe { JS_Call(ctx, user_cb, this_val, 1, @ptrCast(&cb_args[0])) };
                    JS_FreeValue(ctx, ct);
                    return res;
                }
                JS_FreeValue(ctx, ct);
            } else {
                wtgClearExc(ctx);
            }
        }
    }
    return unsafe { JS_Call(ctx, user_cb, this_val, argc, argv) };
}

@c fn wtgCvRafWrapper(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = magic;
    const orig_raf = unsafe { func_data[0] };
    if (argc >= 1 && JS_IsFunction(ctx, unsafe { argv[0] })) {
        let cb_data: [1]JSValue = [unsafe { argv[0] }];
        const tramp = JS_NewCFunctionData2(ctx, wtgCvRafCbTrampoline, "", 1, 0, 1, unsafe { @ptrCast(&cb_data[0]) });
        defer JS_FreeValue(ctx, tramp);
        let r_args: [1]JSValue = [tramp];
        return unsafe { JS_Call(ctx, orig_raf, this_val, 1, @ptrCast(&r_args[0])) };
    }
    return unsafe { JS_Call(ctx, orig_raf, this_val, argc, argv) };
}

@c fn wtgCvMatchMediaWrapper(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = magic;
    const orig_mm = unsafe { func_data[0] };
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    const fe = if (wtgIsObj(this_val)) wtgGetInternalFrameElement(ctx, this_val) else jsNull();
    defer JS_FreeValue(ctx, fe);
    if (wtgIsObj(fe)) {
        wtgCvSyncIframeViewport(ctx, this_val, fe);
        const w_mqle = unsafe { JS_GetPropertyStr(ctx, this_val, "MediaQueryListEvent") };
        if (jsIsUndefined(w_mqle)) {
            const g_mqle = unsafe { JS_GetPropertyStr(ctx, global, "MediaQueryListEvent") };
            if (!jsIsUndefined(g_mqle)) {
                unsafe { * = JS_DefinePropertyValueStr(ctx, this_val, "MediaQueryListEvent", g_mqle, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
            } else {
                JS_FreeValue(ctx, g_mqle);
            }
        }
        JS_FreeValue(ctx, w_mqle);

        const w_mql = unsafe { JS_GetPropertyStr(ctx, this_val, "MediaQueryList") };
        if (jsIsUndefined(w_mql)) {
            const g_mql = unsafe { JS_GetPropertyStr(ctx, global, "MediaQueryList") };
            if (!jsIsUndefined(g_mql)) {
                unsafe { * = JS_DefinePropertyValueStr(ctx, this_val, "MediaQueryList", g_mql, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
            } else {
                JS_FreeValue(ctx, g_mql);
            }
        }
        JS_FreeValue(ctx, w_mql);
    }

    const mql = unsafe { JS_Call(ctx, orig_mm, this_val, argc, argv) };
    if (jsIsException(mql) || !wtgIsObj(mql)) return mql;

    const alloc = std.heap.c_allocator;
    const raw_q_js = wtgGetArg(argc, argv, 0);
    const raw_q = if (!jsIsUndefined(raw_q_js) && !jsIsNull(raw_q_js)) wtgToSlice(ctx, alloc, raw_q_js) else ("");
    defer unsafe { alloc.free(raw_q); }
    const cur_ser = wtgCvGetPropSlice(ctx, alloc, mql, "media");
    defer unsafe { alloc.free(cur_ser); }

    let is_invalid = false;
    if (fixed_ser := wtgCvNormalizeMediaQuery(alloc, raw_q, cur_ser, &is_invalid)) {
        defer unsafe { alloc.free(fixed_ser); }
        unsafe { * = JS_DefinePropertyValueStr(ctx, mql, "media", jsNewString(ctx, fixed_ser), JS_PROP_CONFIGURABLE); }
        if (is_invalid) {
            unsafe { * = JS_DefinePropertyValueStr(ctx, mql, "matches", jsBool(false), JS_PROP_CONFIGURABLE); }
        }
    }

    if (!is_invalid) {
        let vw: f64 = 1280.0;
        let vh: f64 = 720.0;
        if (wtgIsObj(fe)) {
            const wh = wtgCvGetIframeViewport(ctx, fe);
            vw = wh[0];
            vh = wh[1];
        } else {
            vw = wtgCvPropF64(ctx, global, "innerWidth", 1280.0);
            vh = wtgCvPropF64(ctx, global, "innerHeight", 720.0);
        }
        if (ar_m := wtgCvEvalAspectRatio(raw_q, vw, vh)) {
            unsafe { * = JS_DefinePropertyValueStr(ctx, mql, "matches", jsBool(ar_m), JS_PROP_CONFIGURABLE); }
        }
    }

    if (wtgIsObj(fe) && !is_invalid) {
        let arr = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_live_mqls") };
        if (!JS_IsArray(arr)) {
            JS_FreeValue(ctx, arr);
            arr = JS_NewArray(ctx);
            unsafe { * = JS_SetPropertyStr(ctx, global, "__capsurf_live_mqls", JS_DupValue(ctx, arr)); }
        }
        const len_f = wtgCvPropF64(ctx, arr, "length", 0.0);
        const idx: u32 = if (len_f >= 0.0) @intFromFloat(@min(len_f, 128.0)) else 0;
        if (idx < 64) {
            const entry = JS_NewObject(ctx);
            const mv = unsafe { JS_GetPropertyStr(ctx, mql, "matches") };
            const cur_m = jsToBool(ctx, mv);
            JS_FreeValue(ctx, mv);
            unsafe { * = JS_SetPropertyStr(ctx, entry, "mql", JS_DupValue(ctx, mql)); }
            unsafe { * = JS_SetPropertyStr(ctx, entry, "win", JS_DupValue(ctx, this_val)); }
            unsafe { * = JS_SetPropertyStr(ctx, entry, "fe", JS_DupValue(ctx, fe)); }
            unsafe { * = JS_SetPropertyStr(ctx, entry, "query", JS_DupValue(ctx, raw_q_js)); }
            unsafe { * = JS_SetPropertyStr(ctx, entry, "origMm", JS_DupValue(ctx, orig_mm)); }
            unsafe { * = JS_SetPropertyStr(ctx, entry, "lastMatches", jsBool(cur_m)); }
            * = JS_SetPropertyUint32(ctx, arr, idx, entry);
        }
        JS_FreeValue(ctx, arr);
    }

    return mql;
}

fn wtgCvWrapElemScrollFn(ctx: *JSContext, global: JSValue, el_proto: JSValue, nm: [*:0]const u8) {
    const orig = unsafe { JS_GetPropertyStr(ctx, el_proto, nm) };
    if (JS_IsFunction(ctx, orig)) {
        let d: [1]JSValue = [orig];
        const wrapped = JS_NewCFunctionData2(ctx, wtgCvElemScrollArgsWrapper, nm, 0, 0, 1, unsafe { @ptrCast(&d[0]) });
        wtgMarkNative(ctx, global, wrapped, std.mem.span(nm));
        unsafe { * = JS_DefinePropertyValueStr(ctx, el_proto, nm, wrapped, JS_PROP_C_W_E); }
    }
    JS_FreeValue(ctx, orig);
}

@tls let g_in_wtg_cv_client_prop: bool = false;

@c fn wtgCvClientPropGetWrapper(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    const orig_get = unsafe { func_data[0] };
    if (!JS_IsFunction(ctx, orig_get)) return jsInt(0);
    const raw_res = unsafe { JS_Call(ctx, orig_get, this_val, argc, argv) };
    if (jsIsException(raw_res) || !wtgIsObj(this_val)) return raw_res;
    if (raw_res.tag != JS_TAG_INT && raw_res.tag != JS_TAG_FLOAT64) return raw_res;

    let raw_val: f64 = 0.0;
    if (JS_ToFloat64(ctx, &raw_val, raw_res) < 0 || std.math.isNan(raw_val)) return raw_res;

    if (g_in_wtg_cv_client_prop) return raw_res;
    g_in_wtg_cv_client_prop = true;
    defer { g_in_wtg_cv_client_prop = false; }

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const vp_guard = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_in_vp_dims") };
    const in_vp_guard = !jsIsException(vp_guard) && jsToBool(ctx, vp_guard);
    if (jsIsException(vp_guard)) wtgClearExc(ctx);
    else JS_FreeValue(ctx, vp_guard);
    if (in_vp_guard) return raw_res;
    const gcs = unsafe { JS_GetPropertyStr(ctx, global, "getComputedStyle") };
    defer JS_FreeValue(ctx, gcs);
    if (!JS_IsFunction(ctx, gcs)) return raw_res;

    const alloc = std.heap.c_allocator;

    let self_cs = jsNull();
    let self_cs_loaded = false;
    defer JS_FreeValue(ctx, self_cs);

    // 1. Root element (documentElement): clientWidth/Height match viewport minus scrollbars (ignoring :root margin)
    if (magic == 0 || magic == 1) {
        const doc = unsafe { JS_GetPropertyStr(ctx, this_val, "ownerDocument") };
        defer JS_FreeValue(ctx, doc);
        if (wtgIsObj(doc)) {
            const de = unsafe { JS_GetPropertyStr(ctx, doc, "documentElement") };
            defer JS_FreeValue(ctx, de);
            if (wtgIsObj(de) && wtgSameObj(de, this_val)) {
                const cm_s = wtgCvGetPropSlice(ctx, alloc, doc, "compatMode");
                defer unsafe { alloc.free(cm_s); }
                if (!std.mem.eql(u8, cm_s, "BackCompat")) {
                    if (!self_cs_loaded) {
                        let g_args: [1]JSValue = [this_val];
                        self_cs = unsafe { JS_Call(ctx, gcs, global, 1, @ptrCast(&g_args[0])) };
                        self_cs_loaded = true;
                        if (jsIsException(self_cs)) {
                            wtgClearExc(ctx);
                            self_cs = jsNull();
                        }
                    }
                    if (wtgIsObj(self_cs)) {
                        const sbw_s = wtgCvGetPropSlice(ctx, alloc, self_cs, "scrollbarWidth");
                        defer unsafe { alloc.free(sbw_s); }
                        if (std.ascii.eqlIgnoreCase(wtgCvTrimAscii(sbw_s), "none")) {
                            const iv = wtgCvPropF64(ctx, global, if (magic == 0) "innerWidth" else "innerHeight", raw_val);
                            JS_FreeValue(ctx, raw_res);
                            return jsFloat(iv);
                        }
                    }
                }
            }
        }
    }

    // 2. Table with content-box + border (separated/collapsed)
    if (magic == 0 || magic == 1) {
        if (!self_cs_loaded) {
            let g_args: [1]JSValue = [this_val];
            self_cs = unsafe { JS_Call(ctx, gcs, global, 1, @ptrCast(&g_args[0])) };
            self_cs_loaded = true;
            if (jsIsException(self_cs)) {
                wtgClearExc(ctx);
                self_cs = jsNull();
            }
        }
        if (wtgIsObj(self_cs)) {
            const disp_s = wtgCvGetPropSlice(ctx, alloc, self_cs, "display");
            const bsz_s = wtgCvGetPropSlice(ctx, alloc, self_cs, "boxSizing");
            if (std.ascii.eqlIgnoreCase(wtgCvTrimAscii(disp_s), "table") &&
                std.ascii.eqlIgnoreCase(wtgCvTrimAscii(bsz_s), "content-box"))
            {
                const bc_s = wtgCvGetPropSlice(ctx, alloc, self_cs, "borderCollapse");
                const is_col = std.ascii.eqlIgnoreCase(wtgCvTrimAscii(bc_s), "collapse");
                unsafe { alloc.free(bc_s); }
                const sz_s = wtgCvGetPropSlice(ctx, alloc, self_cs, if (magic == 0) "width" else "height");
                const p1_s = wtgCvGetPropSlice(ctx, alloc, self_cs, if (magic == 0) "paddingLeft" else "paddingTop");
                const p2_s = wtgCvGetPropSlice(ctx, alloc, self_cs, if (magic == 0) "paddingRight" else "paddingBottom");
                const b1_s = wtgCvGetPropSlice(ctx, alloc, self_cs, if (magic == 0) "borderLeftWidth" else "borderTopWidth");
                const b2_s = wtgCvGetPropSlice(ctx, alloc, self_cs, if (magic == 0) "borderRightWidth" else "borderBottomWidth");
                const sz = wtgCvParseLeadingF64(sz_s);
                const pad = wtgCvParseLeadingF64(p1_s) + wtgCvParseLeadingF64(p2_s);
                let bdr = wtgCvParseLeadingF64(b1_s) + wtgCvParseLeadingF64(b2_s);
                unsafe { alloc.free(sz_s); }
                unsafe { alloc.free(p1_s); }
                unsafe { alloc.free(p2_s); }
                unsafe { alloc.free(b1_s); }
                unsafe { alloc.free(b2_s); }
                if (is_col) bdr *= 0.5;
                if (sz > 0.0 && bdr > 0.0 && raw_val < sz + pad + bdr - 0.5) {
                    unsafe { alloc.free(disp_s); }
                    unsafe { alloc.free(bsz_s); }
                    JS_FreeValue(ctx, raw_res);
                    return jsFloat(@round(sz + pad + bdr));
                }
            }
            unsafe { alloc.free(disp_s); }
            unsafe { alloc.free(bsz_s); }
        }
    }

    // 3. CSS zoom normalization for clientWidth/Height/Left/Top
    if (raw_val != 0.0) {
        let eff_zoom: f64 = 1.0;
        let cur = JS_DupValue(ctx, this_val);
        let depth: usize = 0;
        while (wtgIsObj(cur) && depth < 32) : (depth += 1) {
            if (depth == 0 && self_cs_loaded) {
                if (wtgIsObj(self_cs)) {
                    const z_s = wtgCvGetPropSlice(ctx, alloc, self_cs, "zoom");
                    const z_v = wtgCvParseLeadingF64(z_s);
                    unsafe { alloc.free(z_s); }
                    if (z_v > 0.0 && !std.math.isNan(z_v)) {
                        eff_zoom *= z_v;
                    }
                }
            } else {
                let z_args: [1]JSValue = [cur];
                const zcs = unsafe { JS_Call(ctx, gcs, global, 1, @ptrCast(&z_args[0])) };
                if (jsIsException(zcs)) {
                    wtgClearExc(ctx);
                } else if (wtgIsObj(zcs)) {
                    const z_s = wtgCvGetPropSlice(ctx, alloc, zcs, "zoom");
                    const z_v = wtgCvParseLeadingF64(z_s);
                    unsafe { alloc.free(z_s); }
                    if (z_v > 0.0 && !std.math.isNan(z_v)) {
                        eff_zoom *= z_v;
                    }
                }
                JS_FreeValue(ctx, zcs);
            }
            const nxt = unsafe { JS_GetPropertyStr(ctx, cur, "parentElement") };
            JS_FreeValue(ctx, cur);
            cur = nxt;
        }
        JS_FreeValue(ctx, cur);

        if (eff_zoom > 1.0001 || eff_zoom < 0.9999) {
            JS_FreeValue(ctx, raw_res);
            return jsFloat(@round(raw_val / eff_zoom));
        }
    }
    return raw_res;
}

pub fn installCssomViewFixes(ctx: *JSContext, global: JSValue) {
    // 1. Element.prototype scrollTo / scroll / scrollBy + scrollLeft + scrollIntoView
    const el_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Element") };
    if (wtgIsObj(el_ctor)) {
        const el_proto = unsafe { JS_GetPropertyStr(ctx, el_ctor, "prototype") };
        if (wtgIsObj(el_proto)) {
            wtgCvWrapElemScrollFn(ctx, global, el_proto, "scrollTo");
            wtgCvWrapElemScrollFn(ctx, global, el_proto, "scroll");
            wtgCvWrapElemScrollFn(ctx, global, el_proto, "scrollBy");

            // Wrap Element.prototype.scrollLeft setter for RTL left-scrollbar & vertical-lr;rtl
            const sl_desc = wtgGetOwnPropDesc(ctx, global, el_proto, "scrollLeft");
            if (wtgIsObj(sl_desc)) {
                const sl_get = unsafe { JS_GetPropertyStr(ctx, sl_desc, "get") };
                const sl_set = unsafe { JS_GetPropertyStr(ctx, sl_desc, "set") };
                if (JS_IsFunction(ctx, sl_get) && JS_IsFunction(ctx, sl_set)) {
                    let sd: [1]JSValue = [sl_set];
                    const wrapped_set = JS_NewCFunctionData2(ctx, wtgCvElemScrollLeftSetWrapper, "set scrollLeft", 1, 0, 1, unsafe { @ptrCast(&sd[0]) });
                    const atom = JS_NewAtom(ctx, "scrollLeft");
                    * = JS_DefinePropertyGetSet(ctx, el_proto, atom, JS_DupValue(ctx, sl_get), wrapped_set, JS_PROP_CONFIGURABLE);
                    JS_FreeAtom(ctx, atom);
                }
                JS_FreeValue(ctx, sl_get);
                JS_FreeValue(ctx, sl_set);
            }
            JS_FreeValue(ctx, sl_desc);

            // Wrap Element.prototype.scrollIntoView for stuck position:sticky ancestors
            const orig_siv = unsafe { JS_GetPropertyStr(ctx, el_proto, "scrollIntoView") };
            if (JS_IsFunction(ctx, orig_siv)) {
                let sv_d: [1]JSValue = [orig_siv];
                const wrapped_siv = JS_NewCFunctionData2(ctx, wtgCvElemScrollIntoViewWrapper, "scrollIntoView", 0, 0, 1, unsafe { @ptrCast(&sv_d[0]) });
                wtgMarkNative(ctx, global, wrapped_siv, "scrollIntoView");
                unsafe { * = JS_DefinePropertyValueStr(ctx, el_proto, "scrollIntoView", wrapped_siv, JS_PROP_C_W_E); }
            }
            JS_FreeValue(ctx, orig_siv);

            // Wrap Element.prototype.clientWidth / clientHeight / clientLeft / clientTop
            const cp_names: [4]string = ["clientWidth", "clientHeight", "clientLeft", "clientTop"];
            const cp_gnames: [4]string = ["get clientWidth", "get clientHeight", "get clientLeft", "get clientTop"];
            let cpi: usize = 0;
            while (cpi < 4) : (cpi += 1) {
                const cp_s = cp_names[cpi];
                const cp_cstr: [*:0]const u8 = unsafe { @ptrCast(cp_s.ptr) };
                const cp_desc = wtgGetOwnPropDesc(ctx, global, el_proto, cp_cstr);
                if (wtgIsObj(cp_desc)) {
                    const cp_get = unsafe { JS_GetPropertyStr(ctx, cp_desc, "get") };
                    if (JS_IsFunction(ctx, cp_get)) {
                        let cd: [1]JSValue = [cp_get];
                        const cp_gn: [*:0]const u8 = unsafe { @ptrCast(cp_gnames[cpi].ptr) };
                        const cp_pn: [*:0]const u8 = unsafe { @ptrCast(cp_s.ptr) };
                        const wrapped_cp = JS_NewCFunctionData2(ctx, wtgCvClientPropGetWrapper, cp_gn, 0, @as(i32, @intCast(cpi)), 1, unsafe { @ptrCast(&cd[0]) });
                        const cp_atom = unsafe { JS_NewAtom(ctx, cp_pn) };
                        * = JS_DefinePropertyGetSet(ctx, el_proto, cp_atom, wrapped_cp, jsUndefined(), JS_PROP_CONFIGURABLE);
                        unsafe { JS_FreeAtom(ctx, cp_atom); }
                    }
                    JS_FreeValue(ctx, cp_get);
                }
                JS_FreeValue(ctx, cp_desc);
            }
        }
        JS_FreeValue(ctx, el_proto);
    }
    JS_FreeValue(ctx, el_ctor);

    // 2. Wrap window.matchMedia & window.requestAnimationFrame
    const orig_mm = unsafe { JS_GetPropertyStr(ctx, global, "matchMedia") };
    if (JS_IsFunction(ctx, orig_mm)) {
        let mm_d: [1]JSValue = [orig_mm];
        const wrapped_mm = JS_NewCFunctionData2(ctx, wtgCvMatchMediaWrapper, "matchMedia", 1, 0, 1, unsafe { @ptrCast(&mm_d[0]) });
        wtgMarkNative(ctx, global, wrapped_mm, "matchMedia");
        wtgSetGlobalAll(ctx, global, "matchMedia", wrapped_mm);
        JS_FreeValue(ctx, wrapped_mm);
    }
    JS_FreeValue(ctx, orig_mm);

    const orig_raf = unsafe { JS_GetPropertyStr(ctx, global, "requestAnimationFrame") };
    if (JS_IsFunction(ctx, orig_raf)) {
        let raf_d: [1]JSValue = [orig_raf];
        const wrapped_raf = JS_NewCFunctionData2(ctx, wtgCvRafWrapper, "requestAnimationFrame", 1, 0, 1, unsafe { @ptrCast(&raf_d[0]) });
        wtgMarkNative(ctx, global, wrapped_raf, "requestAnimationFrame");
        wtgSetGlobalAll(ctx, global, "requestAnimationFrame", wrapped_raf);
        JS_FreeValue(ctx, wrapped_raf);
    }
    JS_FreeValue(ctx, orig_raf);
}

@c fn wtgDocCreateEventWrapper(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    const orig_fn = unsafe { func_data[0] };
    if (!JS_IsFunction(ctx, orig_fn)) return jsUndefined();
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    let is_text_ev = false;
    if (argc >= 1) {
        const alloc = std.heap.c_allocator;
        const name_s = wtgToSlice(ctx, alloc, unsafe { argv[0] });
        is_text_ev = std.ascii.eqlIgnoreCase(name_s, "textevent");
        unsafe { alloc.free(name_s); }
    }
    if (is_text_ev) {
        unsafe { * = JS_SetPropertyStr(ctx, global, "__capsurf_allow_textevent_ctor", jsBool(true)); }
    }
    const res = unsafe { JS_Call(ctx, orig_fn, this_val, argc, argv) };
    if (is_text_ev) {
        unsafe { * = JS_SetPropertyStr(ctx, global, "__capsurf_allow_textevent_ctor", jsBool(false)); }
    }
    return res;
}

@c fn wtgDocExecCommandWrapper(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    const orig_fn = unsafe { func_data[0] };
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    if (argc >= 1) {
        const alloc = std.heap.c_allocator;
        const cmd_s = wtgToSlice(ctx, alloc, unsafe { argv[0] });
        const is_insert_text = std.ascii.eqlIgnoreCase(cmd_s, "inserttext");
        unsafe { alloc.free(cmd_s); }
        if (is_insert_text) {
            const val_s = if (argc >= 3 && !jsIsUndefined(unsafe { argv[2] }) && !jsIsNull(unsafe { argv[2] }))
                wtgToSlice(ctx, alloc, unsafe { argv[2] })
            else
                unsafe { alloc.dupe(u8, "") } catch "";
            defer unsafe { alloc.free(val_s); }

            const doc = if (wtgIsObj(this_val)) JS_DupValue(ctx, this_val) else unsafe { JS_GetPropertyStr(ctx, global, "document") };
            defer JS_FreeValue(ctx, doc);
            const ae = if (wtgIsObj(doc)) unsafe { JS_GetPropertyStr(ctx, doc, "activeElement") } else jsNull();
            defer JS_FreeValue(ctx, ae);

            if (wtgIsObj(ae)) {
                let ewin = unsafe { JS_GetPropertyStr(ctx, doc, "defaultView") };
                if (!wtgIsObj(ewin)) {
                    JS_FreeValue(ctx, ewin);
                    ewin = unsafe { JS_GetPropertyStr(ctx, global, "window") };
                }
                if (!wtgIsObj(ewin)) {
                    JS_FreeValue(ctx, ewin);
                    ewin = JS_DupValue(ctx, global);
                }
                defer JS_FreeValue(ctx, ewin);

                const is_form = wtgTdTagIs(ctx, ae, "INPUT") || wtgTdTagIs(ctx, ae, "TEXTAREA");
                const is_ce = wtgTdIsContentEditableEl(ctx, alloc, ae);
                const is_disabled = wtgTdGetBoolProp(ctx, ae, "disabled") || wtgTdGetBoolProp(ctx, ae, "readOnly");
                if (!is_disabled && is_form) {
                    const mutated = wtgTdInsertTextIntoFormEl(ctx, alloc, ae, val_s, false, false);
                    if (mutated) {
                        // Spec: execCommand('insertText') fires 'input' (NOT 'textInput').
                        * = wtgTdDispatchInputEv(ctx, ewin, global, ae, "input", false, "insertText", val_s);
                        return jsBool(true);
                    }
                } else if (is_ce) {
                    const res_ce = if (JS_IsFunction(ctx, orig_fn))
                        unsafe { JS_Call(ctx, orig_fn, this_val, argc, argv) }
                    else
                        jsBool(false);
                    if (jsIsException(res_ce)) return res_ce;
                    if (jsToBool(ctx, res_ce)) {
                        return res_ce;
                    }
                    JS_FreeValue(ctx, res_ce);
                    if (val_s.len > 0) {
                        const prev_tc_v = unsafe { JS_GetPropertyStr(ctx, ae, "textContent") };
                        const prev_tc = if (!jsIsNull(prev_tc_v) && !jsIsUndefined(prev_tc_v))
                            wtgToSlice(ctx, alloc, prev_tc_v)
                        else
                            unsafe { alloc.dupe(u8, "") } catch "";
                        JS_FreeValue(ctx, prev_tc_v);
                        defer unsafe { alloc.free(prev_tc); }
                        const next_buf_opt = unsafe { alloc.alloc(u8, prev_tc.len + val_s.len) } catch null;
                        if (buf := next_buf_opt) {
                            defer unsafe { alloc.free(buf); }
                            @memcpy(buf[0..prev_tc.len], prev_tc);
                            @memcpy(buf[prev_tc.len..], val_s);
                            const j_next = jsNewString(ctx, buf);
                            unsafe { * = JS_SetPropertyStr(ctx, ae, "textContent", j_next); }
                            // Spec: execCommand('insertText') fires 'input' (NOT 'textInput').
                            * = wtgTdDispatchInputEv(ctx, ewin, global, ae, "input", false, "insertText", val_s);
                            return jsBool(true);
                        }
                    }
                    return jsBool(false);
                }
            }
        }
    }

    if (!JS_IsFunction(ctx, orig_fn)) return jsBool(false);
    return unsafe { JS_Call(ctx, orig_fn, this_val, argc, argv) };
}

fn wtgWrapExecCommandOnTarget(ctx: *JSContext, global: JSValue, target: JSValue) {
    if (!wtgIsObj(target)) return;
    const orig_ec = unsafe { JS_GetPropertyStr(ctx, target, "execCommand") };
    if (JS_IsFunction(ctx, orig_ec)) {
        if (!wtgTdGetBoolProp(ctx, orig_ec, "__capsurf_exec_command_wrapped")) {
            let ec_d: [1]JSValue = [orig_ec];
            const wrapped_ec = JS_NewCFunctionData2(ctx, wtgDocExecCommandWrapper, "execCommand", 1, 0, 1, unsafe { @ptrCast(&ec_d[0]) });
            wtgMarkNative(ctx, global, wrapped_ec, "execCommand");
            unsafe {
                * = JS_DefinePropertyValueStr(ctx, wrapped_ec, "__capsurf_exec_command_wrapped", jsBool(true), 0);
                * = JS_DefinePropertyValueStr(ctx, target, "execCommand", wrapped_ec, JS_PROP_C_W_E);
            }
        }
    }
    JS_FreeValue(ctx, orig_ec);
}

@c fn wtgInstallEditingCommandsWrapper(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    const orig_fn = unsafe { func_data[0] };
    const res = if (JS_IsFunction(ctx, orig_fn))
        unsafe { JS_Call(ctx, orig_fn, this_val, argc, argv) }
    else
        jsUndefined();
    if (!jsIsException(res) && argc >= 1 && wtgIsObj(unsafe { argv[0] })) {
        const global = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, global);
        wtgWrapExecCommandOnTarget(ctx, global, unsafe { argv[0] });
    }
    return res;
}

pub fn installDocumentEventAndEditFixes(ctx: *JSContext, global: JSValue) {
    const doc_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Document") };
    if (wtgIsObj(doc_ctor)) {
        const doc_proto = unsafe { JS_GetPropertyStr(ctx, doc_ctor, "prototype") };
        if (wtgIsObj(doc_proto)) {
            const orig_ce = unsafe { JS_GetPropertyStr(ctx, doc_proto, "createEvent") };
            if (JS_IsFunction(ctx, orig_ce)) {
                let ce_d: [1]JSValue = [orig_ce];
                const wrapped_ce = JS_NewCFunctionData2(ctx, wtgDocCreateEventWrapper, "createEvent", 1, 0, 1, unsafe { @ptrCast(&ce_d[0]) });
                wtgMarkNative(ctx, global, wrapped_ce, "createEvent");
                unsafe { * = JS_DefinePropertyValueStr(ctx, doc_proto, "createEvent", wrapped_ce, JS_PROP_C_W_E); }
            }
            JS_FreeValue(ctx, orig_ce);

            wtgWrapExecCommandOnTarget(ctx, global, doc_proto);
        }
        JS_FreeValue(ctx, doc_proto);
    }
    JS_FreeValue(ctx, doc_ctor);

    // Also wrap own properties on global.document if they shadow Document.prototype
    const doc_obj = unsafe { JS_GetPropertyStr(ctx, global, "document") };
    if (wtgIsObj(doc_obj)) {
        const ce_desc = wtgGetOwnPropDesc(ctx, global, doc_obj, "createEvent");
        if (wtgIsObj(ce_desc)) {
            const orig_ce = unsafe { JS_GetPropertyStr(ctx, doc_obj, "createEvent") };
            if (JS_IsFunction(ctx, orig_ce)) {
                let ce_d: [1]JSValue = [orig_ce];
                const wrapped_ce = JS_NewCFunctionData2(ctx, wtgDocCreateEventWrapper, "createEvent", 1, 0, 1, unsafe { @ptrCast(&ce_d[0]) });
                wtgMarkNative(ctx, global, wrapped_ce, "createEvent");
                unsafe { * = JS_DefinePropertyValueStr(ctx, doc_obj, "createEvent", wrapped_ce, JS_PROP_C_W_E); }
            }
            JS_FreeValue(ctx, orig_ce);
        }
        JS_FreeValue(ctx, ce_desc);

        const ec_desc = wtgGetOwnPropDesc(ctx, global, doc_obj, "execCommand");
        if (wtgIsObj(ec_desc)) {
            wtgWrapExecCommandOnTarget(ctx, global, doc_obj);
        }
        JS_FreeValue(ctx, ec_desc);
    }
    JS_FreeValue(ctx, doc_obj);

    // Wrap __capsurf_installEditingCommands so later callers (e.g. __capsurf_install_index_doc_ext)
    // do not clobber wtgDocExecCommandWrapper with the raw qjs_edit_exec_command.
    const orig_iec = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_installEditingCommands") };
    if (JS_IsFunction(ctx, orig_iec)) {
        if (!wtgTdGetBoolProp(ctx, orig_iec, "__capsurf_exec_command_wrapped")) {
            let iec_d: [1]JSValue = [orig_iec];
            const wrapped_iec = JS_NewCFunctionData2(ctx, wtgInstallEditingCommandsWrapper, "__capsurf_installEditingCommands", 1, 0, 1, unsafe { @ptrCast(&iec_d[0]) });
            unsafe {
                * = JS_DefinePropertyValueStr(ctx, wrapped_iec, "__capsurf_exec_command_wrapped", jsBool(true), 0);
                * = JS_DefinePropertyValueStr(ctx, global, "__capsurf_installEditingCommands", wrapped_iec, JS_PROP_C_W_E);
            }
        }
    }
    JS_FreeValue(ctx, orig_iec);
}

pub fn installEventHandlerAndMessagingFixes(ctx: *JSContext, global: JSValue) {
    const js_src: []const u8 =
        \\(function(g) {
        \\  var isGlobalReceiver = function(t) {
        \\    return t === undefined || t === null || t === g || (g.window && t === g.window);
        \\  };
        \\  var normalizeHandler = function(v) {
        \\    return (typeof v === "function" || (v !== null && typeof v === "object")) ? v : null;
        \\  };
        \\
        \\  // 1. Missing GlobalEventHandlers on window / globalThis
        \\  var winMissingHandlers = [
        \\    "onbeforematch", "onbeforetoggle", "oncommand", "oncontextlost",
        \\    "oncontextrestored", "oncopy", "oncuechange", "oncut", "onpaste",
        \\    "onsecuritypolicyviolation", "onslotchange",
        \\    "onwebkitanimationend", "onwebkitanimationiteration",
        \\    "onwebkitanimationstart", "onwebkittransitionend"
        \\  ];
        \\  var winHandlerStore = Object.create(null);
        \\  var winTargets = [g];
        \\  if (g.window && g.window !== g) winTargets.push(g.window);
        \\  for (var wi = 0; wi < winMissingHandlers.length; wi++) {
        \\    (function(prop) {
        \\      if (Object.prototype.hasOwnProperty.call(g, prop)) return;
        \\      var getter = function() {
        \\        if (!isGlobalReceiver(this)) throw new TypeError("Illegal invocation");
        \\        return Object.prototype.hasOwnProperty.call(winHandlerStore, prop) ? winHandlerStore[prop] : null;
        \\      };
        \\      var setter = function(v) {
        \\        if (!isGlobalReceiver(this)) throw new TypeError("Illegal invocation");
        \\        winHandlerStore[prop] = normalizeHandler(v);
        \\      };
        \\      try { Object.defineProperty(getter, "name", { value: "get " + prop, configurable: true }); } catch (e) {}
        \\      try { Object.defineProperty(setter, "name", { value: "set " + prop, configurable: true }); } catch (e) {}
        \\      for (var ti = 0; ti < winTargets.length; ti++) {
        \\        try {
        \\          Object.defineProperty(winTargets[ti], prop, {
        \\            get: getter,
        \\            set: setter,
        \\            enumerable: true,
        \\            configurable: true
        \\          });
        \\        } catch (e) {}
        \\      }
        \\    })(winMissingHandlers[wi]);
        \\  }
        \\
        \\  // 2. Missing GlobalEventHandlers on HTMLElement.prototype / Document.prototype / SVGElement.prototype
        \\  var isNativeObjFn = typeof g.__capsurf_isNativeObj === "function" ? g.__capsurf_isNativeObj : null;
        \\  var isValidHandlerTarget = function(t, targetProto) {
        \\    if (!t || typeof t !== "object" || t === targetProto) return false;
        \\    var p = Object.getPrototypeOf(t);
        \\    if (!p || !Object.prototype.hasOwnProperty.call(p, "constructor")) return false;
        \\    if (Object.prototype.hasOwnProperty.call(t, "constructor")) return false;
        \\    if (targetProto.isPrototypeOf && !targetProto.isPrototypeOf(t)) return false;
        \\    if (isNativeObjFn && isNativeObjFn(t)) return true;
        \\    if (Object.getOwnPropertyNames(t).length === 0) return false;
        \\    return true;
        \\  };
        \\  var elMissingHandlers = [
        \\    "oncommand", "oncontextlost", "oncontextrestored", "oncuechange",
        \\    "onsecuritypolicyviolation", "onslotchange",
        \\    "onwebkitanimationend", "onwebkitanimationiteration",
        \\    "onwebkitanimationstart", "onwebkittransitionend"
        \\  ];
        \\  var elHandlerMap = new WeakMap();
        \\  var targetProtos = [];
        \\  if (g.HTMLElement && g.HTMLElement.prototype) targetProtos.push(g.HTMLElement.prototype);
        \\  if (g.Document && g.Document.prototype) targetProtos.push(g.Document.prototype);
        \\  if (g.SVGElement && g.SVGElement.prototype) targetProtos.push(g.SVGElement.prototype);
        \\  if (g.MathMLElement && g.MathMLElement.prototype) targetProtos.push(g.MathMLElement.prototype);
        \\  for (var pi = 0; pi < targetProtos.length; pi++) {
        \\    var proto = targetProtos[pi];
        \\    for (var ei = 0; ei < elMissingHandlers.length; ei++) {
        \\      (function(targetProto, prop) {
        \\        if (Object.prototype.hasOwnProperty.call(targetProto, prop)) return;
        \\        var getter = function() {
        \\          if (!isValidHandlerTarget(this, targetProto)) {
        \\            throw new TypeError("Illegal invocation");
        \\          }
        \\          var m = elHandlerMap.get(this);
        \\          return (m && Object.prototype.hasOwnProperty.call(m, prop)) ? m[prop] : null;
        \\        };
        \\        var setter = function(v) {
        \\          if (!isValidHandlerTarget(this, targetProto)) {
        \\            throw new TypeError("Illegal invocation");
        \\          }
        \\          var m = elHandlerMap.get(this);
        \\          if (!m) { m = Object.create(null); elHandlerMap.set(this, m); }
        \\          m[prop] = normalizeHandler(v);
        \\        };
        \\        try { Object.defineProperty(getter, "name", { value: "get " + prop, configurable: true }); } catch (e) {}
        \\        try { Object.defineProperty(setter, "name", { value: "set " + prop, configurable: true }); } catch (e) {}
        \\        try {
        \\          Object.defineProperty(targetProto, prop, {
        \\            get: getter,
        \\            set: setter,
        \\            enumerable: true,
        \\            configurable: true
        \\          });
        \\        } catch (e) {}
        \\      })(proto, elMissingHandlers[ei]);
        \\    }
        \\  }
        \\
        \\  // 3. Forward onpagereveal and onpageswap on HTMLBodyElement & HTMLFrameSetElement to window
        \\  var bodyReflectingExtra = ["onpagereveal", "onpageswap"];
        \\  var bodyProtos = [];
        \\  if (g.HTMLBodyElement && g.HTMLBodyElement.prototype) bodyProtos.push(g.HTMLBodyElement.prototype);
        \\  if (g.HTMLFrameSetElement && g.HTMLFrameSetElement.prototype) bodyProtos.push(g.HTMLFrameSetElement.prototype);
        \\  for (var bi = 0; bi < bodyProtos.length; bi++) {
        \\    var bproto = bodyProtos[bi];
        \\    for (var ri = 0; ri < bodyReflectingExtra.length; ri++) {
        \\      (function(targetProto, prop) {
        \\        var getter = function() {
        \\          if (!isValidHandlerTarget(this, targetProto)) {
        \\            throw new TypeError("Illegal invocation");
        \\          }
        \\          var doc = this.ownerDocument;
        \\          var dv = doc && doc.defaultView;
        \\          if (dv) {
        \\            var v = dv[prop];
        \\            return v === undefined ? null : v;
        \\          }
        \\          var m = elHandlerMap.get(this);
        \\          return (m && Object.prototype.hasOwnProperty.call(m, prop)) ? m[prop] : null;
        \\        };
        \\        var setter = function(v) {
        \\          if (!isValidHandlerTarget(this, targetProto)) {
        \\            throw new TypeError("Illegal invocation");
        \\          }
        \\          var doc = this.ownerDocument;
        \\          var dv = doc && doc.defaultView;
        \\          if (dv) {
        \\            dv[prop] = v;
        \\            return;
        \\          }
        \\          var m = elHandlerMap.get(this);
        \\          if (!m) { m = Object.create(null); elHandlerMap.set(this, m); }
        \\          m[prop] = normalizeHandler(v);
        \\        };
        \\        try { Object.defineProperty(getter, "name", { value: "get " + prop, configurable: true }); } catch (e) {}
        \\        try { Object.defineProperty(setter, "name", { value: "set " + prop, configurable: true }); } catch (e) {}
        \\        try {
        \\          Object.defineProperty(targetProto, prop, {
        \\            get: getter,
        \\            set: setter,
        \\            enumerable: true,
        \\            configurable: true
        \\          });
        \\        } catch (e) {}
        \\      })(bproto, bodyReflectingExtra[ri]);
        \\    }
        \\  }
        \\
        \\  // 4. Forward WindowEventHandlers on SVGSVGElement.prototype to window
        \\  if (g.SVGSVGElement && g.SVGSVGElement.prototype) {
        \\    var svgWinHandlers = [
        \\      "onafterprint", "onbeforeprint", "onbeforeunload", "onhashchange",
        \\      "onlanguagechange", "onmessage", "onmessageerror", "onoffline",
        \\      "ononline", "onpagehide", "onpagereveal", "onpageshow", "onpageswap",
        \\      "onpopstate", "onrejectionhandled", "onstorage", "onunhandledrejection", "onunload"
        \\    ];
        \\    var sproto = g.SVGSVGElement.prototype;
        \\    for (var si = 0; si < svgWinHandlers.length; si++) {
        \\      (function(targetProto, prop) {
        \\        if (Object.prototype.hasOwnProperty.call(targetProto, prop)) return;
        \\        var getter = function() {
        \\          if (!isValidHandlerTarget(this, targetProto)) {
        \\            throw new TypeError("Illegal invocation");
        \\          }
        \\          var doc = this.ownerDocument;
        \\          var dv = doc && doc.defaultView;
        \\          if (dv) {
        \\            var v = dv[prop];
        \\            return v === undefined ? null : v;
        \\          }
        \\          var m = elHandlerMap.get(this);
        \\          return (m && Object.prototype.hasOwnProperty.call(m, prop)) ? m[prop] : null;
        \\        };
        \\        var setter = function(v) {
        \\          if (!isValidHandlerTarget(this, targetProto)) {
        \\            throw new TypeError("Illegal invocation");
        \\          }
        \\          var doc = this.ownerDocument;
        \\          var dv = doc && doc.defaultView;
        \\          if (dv) {
        \\            dv[prop] = v;
        \\            return;
        \\          }
        \\          var m = elHandlerMap.get(this);
        \\          if (!m) { m = Object.create(null); elHandlerMap.set(this, m); }
        \\          m[prop] = normalizeHandler(v);
        \\        };
        \\        try { Object.defineProperty(getter, "name", { value: "get " + prop, configurable: true }); } catch (e) {}
        \\        try { Object.defineProperty(setter, "name", { value: "set " + prop, configurable: true }); } catch (e) {}
        \\        try {
        \\          Object.defineProperty(targetProto, prop, {
        \\            get: getter,
        \\            set: setter,
        \\            enumerable: true,
        \\            configurable: true
        \\          });
        \\        } catch (e) {}
        \\      })(sproto, svgWinHandlers[si]);
        \\    }
        \\  }
        \\})
    ;
    const fn_val = unsafe { JS_Eval(ctx, js_src.ptr, js_src.len, "<wtg-events-messaging>", 0) };
    if (!jsIsException(fn_val) && JS_IsFunction(ctx, fn_val)) {
        const args: [1]JSValue = [ global ];
        const r = unsafe { JS_Call(ctx, fn_val, jsUndefined(), 1, @ptrCast(&args[0])) };
        if (jsIsException(r)) wtgClearExc(ctx) else JS_FreeValue(ctx, r);
    } else if (jsIsException(fn_val)) {
        wtgClearExc(ctx);
    }
    JS_FreeValue(ctx, fn_val);
}

pub fn installLegacyPlatformObjectFixes(ctx: *JSContext, global: JSValue) {
    const js_src: []const u8 =
        \\(function(g) {
        \\  if (typeof g.Proxy !== "function") return;
        \\  var WeakMapCtor = g.WeakMap;
        \\  var SetCtor = g.Set;
        \\  var ProxyCtor = g.Proxy;
        \\  var ReflectObj = g.Reflect;
        \\  var Obj = g.Object;
        \\  var TypeErr = g.TypeError;
        \\  var origDefineProp = Obj.defineProperty;
        \\  var origReflectDefineProp = ReflectObj.defineProperty;
        \\
        \\  function isArrayIndex(prop) {
        \\    if (typeof prop !== "string") return false;
        \\    if (prop === "0") return true;
        \\    if (prop.length === 0) return false;
        \\    var c0 = prop.charCodeAt(0);
        \\    if (c0 < 49 || c0 > 57) return false;
        \\    for (var i = 1; i < prop.length; i++) {
        \\      var ci = prop.charCodeAt(i);
        \\      if (ci < 48 || ci > 57) return false;
        \\    }
        \\    var n = Number(prop);
        \\    return n >= 0 && n <= 4294967294;
        \\  }
        \\
        \\  var targetFnCache = new WeakMapCtor();
        \\  function getBoundMethod(target, fn) {
        \\    var m = targetFnCache.get(target);
        \\    if (!m) {
        \\      m = new WeakMapCtor();
        \\      targetFnCache.set(target, m);
        \\    }
        \\    var b = m.get(fn);
        \\    if (!b) {
        \\      b = fn.bind(target);
        \\      m.set(fn, b);
        \\    }
        \\    return b;
        \\  }
        \\
        \\  function wrapGetterProxy(holder, propName, makeProxy) {
        \\    if (!holder) return;
        \\    var cur = holder;
        \\    var desc = null;
        \\    var owner = null;
        \\    while (cur) {
        \\      desc = Obj.getOwnPropertyDescriptor(cur, propName);
        \\      if (desc) { owner = cur; break; }
        \\      cur = Obj.getPrototypeOf(cur);
        \\    }
        \\    if (!desc || desc.configurable === false) return;
        \\    var origGet = typeof desc.get === "function" ? desc.get : null;
        \\    var origSet = typeof desc.set === "function" ? desc.set : null;
        \\    var hasVal = "value" in desc;
        \\    var stored = hasVal ? desc.value : undefined;
        \\    var cache = new WeakMapCtor();
        \\    var wrappedGet = function() {
        \\      var raw = origGet ? origGet.call(this) : stored;
        \\      if (!raw || (typeof raw !== "object" && typeof raw !== "function")) return raw;
        \\      var p = cache.get(raw);
        \\      if (!p) {
        \\        p = makeProxy(raw);
        \\        cache.set(raw, p);
        \\      }
        \\      return p;
        \\    };
        \\    try { origDefineProp(wrappedGet, "name", { value: "get " + propName, configurable: true }); } catch (e) {}
        \\    try {
        \\      origDefineProp(owner, propName, {
        \\        get: wrappedGet,
        \\        set: origSet || undefined,
        \\        enumerable: !!desc.enumerable,
        \\        configurable: true
        \\      });
        \\    } catch (e) {}
        \\  }
        \\
        \\  // 1. NamedNodeMap (Element.prototype.attributes): WebIDL [[OwnPropertyKeys]] order
        \\  function makeNamedNodeMapProxy(raw) {
        \\    return new ProxyCtor(raw, {
        \\      get: function(target, prop, receiver) {
        \\        if (prop === "constructor") return ReflectObj.get(target, prop, target);
        \\        var v = ReflectObj.get(target, prop, target);
        \\        if (typeof v === "function") return getBoundMethod(target, v);
        \\        return v;
        \\      },
        \\      set: function(target, prop, value, receiver) {
        \\        return ReflectObj.set(target, prop, value, target);
        \\      },
        \\      defineProperty: function(target, prop, desc) {
        \\        return ReflectObj.defineProperty(target, prop, desc);
        \\      },
        \\      deleteProperty: function(target, prop) {
        \\        return ReflectObj.deleteProperty(target, prop);
        \\      },
        \\      has: function(target, prop) {
        \\        return ReflectObj.has(target, prop);
        \\      },
        \\      getOwnPropertyDescriptor: function(target, prop) {
        \\        return ReflectObj.getOwnPropertyDescriptor(target, prop);
        \\      },
        \\      ownKeys: function(target) {
        \\        var len = target.length | 0;
        \\        var keys = [];
        \\        var seen = new SetCtor();
        \\        for (var i = 0; i < len; i++) {
        \\          var idx = String(i);
        \\          keys.push(idx);
        \\          seen.add(idx);
        \\        }
        \\        for (var i = 0; i < len; i++) {
        \\          var attr = target.item(i);
        \\          if (attr && typeof attr.name === "string" && !seen.has(attr.name)) {
        \\            keys.push(attr.name);
        \\            seen.add(attr.name);
        \\          }
        \\        }
        \\        var rawKeys = ReflectObj.ownKeys(target);
        \\        var syms = [];
        \\        for (var j = 0; j < rawKeys.length; j++) {
        \\          var k = rawKeys[j];
        \\          if (typeof k === "symbol") {
        \\            syms.push(k);
        \\          } else if (!seen.has(k)) {
        \\            keys.push(k);
        \\            seen.add(k);
        \\          }
        \\        }
        \\        for (var s = 0; s < syms.length; s++) {
        \\          keys.push(syms[s]);
        \\        }
        \\        return keys;
        \\      }
        \\    });
        \\  }
        \\  if (g.Element && g.Element.prototype) {
        \\    wrapGetterProxy(g.Element.prototype, "attributes", makeNamedNodeMapProxy);
        \\  }
        \\
        \\  // 2. Indexed-only legacy platform objects (NodeList, DOMTokenList): reject [[Set]]/[[DefineOwnProperty]] for array indices
        \\  function makeIndexedOnlyProxy(raw) {
        \\    return new ProxyCtor(raw, {
        \\      get: function(target, prop, receiver) {
        \\        if (prop === "constructor") return ReflectObj.get(target, prop, target);
        \\        var v = ReflectObj.get(target, prop, target);
        \\        if (typeof v === "function") return getBoundMethod(target, v);
        \\        return v;
        \\      },
        \\      set: function(target, prop, value, receiver) {
        \\        if (isArrayIndex(prop)) return false;
        \\        return ReflectObj.set(target, prop, value, target);
        \\      },
        \\      defineProperty: function(target, prop, desc) {
        \\        if (isArrayIndex(prop)) return false;
        \\        return ReflectObj.defineProperty(target, prop, desc);
        \\      },
        \\      deleteProperty: function(target, prop) {
        \\        if (isArrayIndex(prop)) return false;
        \\        return ReflectObj.deleteProperty(target, prop);
        \\      }
        \\    });
        \\  }
        \\  if (g.Node && g.Node.prototype) {
        \\    wrapGetterProxy(g.Node.prototype, "childNodes", makeIndexedOnlyProxy);
        \\  }
        \\  if (g.Document && g.Document.prototype && Obj.getOwnPropertyDescriptor(g.Document.prototype, "childNodes")) {
        \\    wrapGetterProxy(g.Document.prototype, "childNodes", makeIndexedOnlyProxy);
        \\  }
        \\  if (g.HTMLSelectElement && g.HTMLSelectElement.prototype && Obj.getOwnPropertyDescriptor(g.HTMLSelectElement.prototype, "childNodes")) {
        \\    wrapGetterProxy(g.HTMLSelectElement.prototype, "childNodes", makeIndexedOnlyProxy);
        \\  }
        \\  if (g.Element && g.Element.prototype) {
        \\    wrapGetterProxy(g.Element.prototype, "classList", makeIndexedOnlyProxy);
        \\  }
        \\  if (g.HTMLLinkElement && g.HTMLLinkElement.prototype && Obj.getOwnPropertyDescriptor(g.HTMLLinkElement.prototype, "relList")) {
        \\    wrapGetterProxy(g.HTMLLinkElement.prototype, "relList", makeIndexedOnlyProxy);
        \\  }
        \\  if (g.HTMLAnchorElement && g.HTMLAnchorElement.prototype && Obj.getOwnPropertyDescriptor(g.HTMLAnchorElement.prototype, "relList")) {
        \\    wrapGetterProxy(g.HTMLAnchorElement.prototype, "relList", makeIndexedOnlyProxy);
        \\  }
        \\  if (g.HTMLAreaElement && g.HTMLAreaElement.prototype && Obj.getOwnPropertyDescriptor(g.HTMLAreaElement.prototype, "relList")) {
        \\    wrapGetterProxy(g.HTMLAreaElement.prototype, "relList", makeIndexedOnlyProxy);
        \\  }
        \\
        \\  // 3. Storage (sessionStorage, localStorage): allow symbol property assignment
        \\  function makeStorageProxy(raw) {
        \\    var symStore = Obj.create(null);
        \\    return new ProxyCtor(raw, {
        \\      get: function(target, prop, receiver) {
        \\        if (typeof prop === "symbol") {
        \\          var sd = Obj.getOwnPropertyDescriptor(symStore, prop);
        \\          if (sd) {
        \\            if ("get" in sd || "set" in sd) {
        \\              return typeof sd.get === "function" ? sd.get.call(receiver) : undefined;
        \\            }
        \\            return sd.value;
        \\          }
        \\          return ReflectObj.get(target, prop, target);
        \\        }
        \\        if (prop === "constructor") return ReflectObj.get(target, prop, target);
        \\        var v = ReflectObj.get(target, prop, target);
        \\        if (typeof v === "function") return getBoundMethod(target, v);
        \\        return v;
        \\      },
        \\      set: function(target, prop, value, receiver) {
        \\        if (typeof prop === "symbol") {
        \\          var existing = Obj.getOwnPropertyDescriptor(symStore, prop);
        \\          if (existing) {
        \\            if ("get" in existing || "set" in existing) {
        \\              if (typeof existing.set === "function") { existing.set.call(receiver, value); return true; }
        \\              return false;
        \\            }
        \\            if (!existing.writable) return false;
        \\            return origReflectDefineProp(symStore, prop, { value: value });
        \\          }
        \\          return origReflectDefineProp(symStore, prop, { value: value, writable: true, enumerable: true, configurable: true });
        \\        }
        \\        return ReflectObj.set(target, prop, value, target);
        \\      },
        \\      has: function(target, prop) {
        \\        if (typeof prop === "symbol" && Obj.getOwnPropertyDescriptor(symStore, prop)) return true;
        \\        return ReflectObj.has(target, prop);
        \\      },
        \\      getOwnPropertyDescriptor: function(target, prop) {
        \\        if (typeof prop === "symbol") {
        \\          return Obj.getOwnPropertyDescriptor(symStore, prop);
        \\        }
        \\        return ReflectObj.getOwnPropertyDescriptor(target, prop);
        \\      },
        \\      defineProperty: function(target, prop, desc) {
        \\        if (typeof prop === "symbol") {
        \\          if (desc && desc.configurable === false) return false;
        \\          var existing = Obj.getOwnPropertyDescriptor(symStore, prop);
        \\          if (!existing && desc && !("configurable" in desc)) {
        \\            var copy = {};
        \\            for (var k in desc) copy[k] = desc[k];
        \\            copy.configurable = true;
        \\            return origReflectDefineProp(symStore, prop, copy);
        \\          }
        \\          return origReflectDefineProp(symStore, prop, desc);
        \\        }
        \\        return origReflectDefineProp(target, prop, desc);
        \\      },
        \\      deleteProperty: function(target, prop) {
        \\        if (typeof prop === "symbol") {
        \\          return ReflectObj.deleteProperty(symStore, prop);
        \\        }
        \\        return ReflectObj.deleteProperty(target, prop);
        \\      },
        \\      ownKeys: function(target) {
        \\        var keys = ReflectObj.ownKeys(target);
        \\        var syms = Obj.getOwnPropertySymbols(symStore);
        \\        for (var i = 0; i < syms.length; i++) keys.push(syms[i]);
        \\        return keys;
        \\      }
        \\    });
        \\  }
        \\  wrapGetterProxy(g, "sessionStorage", makeStorageProxy);
        \\  wrapGetterProxy(g, "localStorage", makeStorageProxy);
        \\
        \\  // 4. DOMStringMap (dataset): WebIDL [[DefineOwnProperty]] for named property setter
        \\  function datasetDefineProperty(O, P, Desc, isReflect) {
        \\    if (!Desc || typeof Desc !== "object") {
        \\      if (isReflect) return origReflectDefineProp(O, P, Desc);
        \\      return origDefineProp(O, P, Desc);
        \\    }
        \\    if ("get" in Desc || "set" in Desc) {
        \\      if (isReflect) return false;
        \\      throw new TypeErr("Cannot define accessor property for named property on DOMStringMap");
        \\    }
        \\    if ("value" in Desc) {
        \\      O[String(P)] = Desc.value;
        \\    }
        \\    return isReflect ? true : O;
        \\  }
        \\
        \\  // 5. HTMLSelectElement: WebIDL [[DefineOwnProperty]] for indexed property setter
        \\  function selectDefineProperty(O, P, Desc, isReflect) {
        \\    if (!Desc || typeof Desc !== "object") {
        \\      if (isReflect) return origReflectDefineProp(O, P, Desc);
        \\      return origDefineProp(O, P, Desc);
        \\    }
        \\    if ("get" in Desc || "set" in Desc) {
        \\      if (isReflect) return false;
        \\      throw new TypeErr("Cannot define accessor property for indexed property on HTMLSelectElement");
        \\    }
        \\    if ("value" in Desc) {
        \\      var idx = Number(P);
        \\      if (Desc.value === null || Desc.value === undefined) {
        \\        try { O.remove(idx); } catch (e) {}
        \\      } else {
        \\        try { O.add(Desc.value, (O.options && O.options[idx]) ? O.options[idx] : null); } catch (e) {}
        \\      }
        \\      origDefineProp(O, P, { value: Desc.value, writable: true, enumerable: true, configurable: true });
        \\    }
        \\    return isReflect ? true : O;
        \\  }
        \\  var wrappedObjDefineProp = function defineProperty(O, P, Desc) {
        \\    if (O && typeof O === "object" && g.HTMLSelectElement && (O instanceof g.HTMLSelectElement) && isArrayIndex(P)) {
        \\      return selectDefineProperty(O, P, Desc, false);
        \\    }
        \\    if (O && typeof O === "object" && g.DOMStringMap && (O instanceof g.DOMStringMap) && typeof P !== "symbol") {
        \\      return datasetDefineProperty(O, P, Desc, false);
        \\    }
        \\    return origDefineProp(O, P, Desc);
        \\  };
        \\  var wrappedReflectDefineProp = function defineProperty(O, P, Desc) {
        \\    if (O && typeof O === "object" && g.HTMLSelectElement && (O instanceof g.HTMLSelectElement) && isArrayIndex(P)) {
        \\      return selectDefineProperty(O, P, Desc, true);
        \\    }
        \\    if (O && typeof O === "object" && g.DOMStringMap && (O instanceof g.DOMStringMap) && typeof P !== "symbol") {
        \\      return datasetDefineProperty(O, P, Desc, true);
        \\    }
        \\    return origReflectDefineProp(O, P, Desc);
        \\  };
        \\  try { origDefineProp(wrappedObjDefineProp, "length", { value: 3, configurable: true }); } catch (e) {}
        \\  try { origDefineProp(wrappedReflectDefineProp, "length", { value: 3, configurable: true }); } catch (e) {}
        \\  try { origDefineProp(Obj, "defineProperty", { value: wrappedObjDefineProp, writable: true, enumerable: false, configurable: true }); } catch (e) {}
        \\  try { origDefineProp(ReflectObj, "defineProperty", { value: wrappedReflectDefineProp, writable: true, enumerable: false, configurable: true }); } catch (e) {}
        \\  var origGetProto = Obj.getPrototypeOf;
        \\  var origReflectGetProto = ReflectObj.getPrototypeOf;
        \\  var wrappedObjGetProto = function getPrototypeOf(O) {
        \\    var p = origGetProto(O);
        \\    var fp = g.__capsurf_formNamedPropsProxy;
        \\    if (fp && p === fp && g.HTMLFormElement && g.HTMLFormElement.prototype) {
        \\      return g.HTMLFormElement.prototype;
        \\    }
        \\    var sp = g.__capsurf_selectIndexedPropsProxy;
        \\    if (sp && p === sp && g.HTMLElement && g.HTMLElement.prototype) {
        \\      return g.HTMLElement.prototype;
        \\    }
        \\    return p;
        \\  };
        \\  var wrappedReflectGetProto = function getPrototypeOf(O) {
        \\    var p = origReflectGetProto(O);
        \\    var fp = g.__capsurf_formNamedPropsProxy;
        \\    if (fp && p === fp && g.HTMLFormElement && g.HTMLFormElement.prototype) {
        \\      return g.HTMLFormElement.prototype;
        \\    }
        \\    var sp = g.__capsurf_selectIndexedPropsProxy;
        \\    if (sp && p === sp && g.HTMLElement && g.HTMLElement.prototype) {
        \\      return g.HTMLElement.prototype;
        \\    }
        \\    return p;
        \\  };
        \\  try { origDefineProp(wrappedObjGetProto, "length", { value: 1, configurable: true }); } catch (e) {}
        \\  try { origDefineProp(wrappedReflectGetProto, "length", { value: 1, configurable: true }); } catch (e) {}
        \\  try { origDefineProp(Obj, "getPrototypeOf", { value: wrappedObjGetProto, writable: true, enumerable: false, configurable: true }); } catch (e) {}
        \\  try { origDefineProp(ReflectObj, "getPrototypeOf", { value: wrappedReflectGetProto, writable: true, enumerable: false, configurable: true }); } catch (e) {}
        \\})
    ;
    const fn_val = unsafe { JS_Eval(ctx, js_src.ptr, js_src.len, "<wtg-legacy-platform-obj>", 0) };
    if (!jsIsException(fn_val) && JS_IsFunction(ctx, fn_val)) {
        const args: [1]JSValue = [ global ];
        const r = unsafe { JS_Call(ctx, fn_val, jsUndefined(), 1, @ptrCast(&args[0])) };
        if (jsIsException(r)) wtgClearExc(ctx) else JS_FreeValue(ctx, r);
    } else if (jsIsException(fn_val)) {
        wtgClearExc(ctx);
    }
    JS_FreeValue(ctx, fn_val);
}

