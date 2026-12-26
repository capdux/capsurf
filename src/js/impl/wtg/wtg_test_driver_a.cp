// src/js/impl/wtg/wtg_test_driver_a.cp
// Split module from window_tail_globals_impl.cp

import {
    JSContext,
    JSValue,
    JS_TAG_STRING,
    JS_TAG_INT,
    JS_TAG_FLOAT64,
    JS_GetGlobalObject,
    JS_GetPropertyStr,
    JS_SetPropertyStr,
    JS_GetPropertyUint32,
    JS_SetPropertyUint32,
    JS_NewAtom,
    JS_FreeAtom,
    JS_NewObject,
    JS_NewArray,
    JS_NewCFunctionData2,
    JS_Call,
    JS_CallConstructor,
    JS_ToCStringLen2,
    JS_FreeCString,
    JS_ToFloat64,
    JS_FreeValue,
    JS_DupValue,
    JS_GetException,
    JS_IsFunction,
    jsInt,
    jsFloat,
    jsBool,
    jsNewString,
    jsUndefined,
    jsNull,
    jsIsUndefined,
    jsIsNull,
    jsIsException,
    jsToBool,
} from "../../qjs_engine.cp";
import { ManagedVec } from "cap:col";
import {
    JS_DeleteProperty,
    wtgClearExc,
    wtgGetArg,
    wtgGetInternalFrameElement,
    wtgIsObj,
    wtgPromiseResolve,
    wtgSameObj,
    wtgTdGetAttrSlice,
    wtgTdGetBoolProp,
    wtgTdGetNumProp,
    wtgTdHasAttr,
    wtgTdTagIs,
    wtgToSlice,
} from "./wtg_common.cp";

fn wtgGrantTransientUserActivation(ctx: *JSContext, global: JSValue, target_win: JSValue) {
    const grant_fn = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_grant_user_activation") };
    if (JS_IsFunction(ctx, grant_fn)) {
        const g_args: [1]JSValue = [ target_win ];
        const gr = unsafe { JS_Call(ctx, grant_fn, global, 1, @ptrCast(&g_args[0])) };
        if (jsIsException(gr)) wtgClearExc(ctx);
        JS_FreeValue(ctx, gr);
        JS_FreeValue(ctx, grant_fn);
        return;
    }
    JS_FreeValue(ctx, grant_fn);
    unsafe { * = JS_SetPropertyStr(ctx, global, "__capsurf_user_activation_active", jsBool(true)); }
    if (wtgIsObj(target_win)) {
        unsafe { * = JS_SetPropertyStr(ctx, target_win, "_userActivationActive", jsBool(true)); }
        const fe = wtgGetInternalFrameElement(ctx, target_win);
        if (wtgIsObj(fe)) {
            unsafe { * = JS_SetPropertyStr(ctx, fe, "_userActivationActive", jsBool(true)); }
        }
        JS_FreeValue(ctx, fe);
    }
}

fn wtgFlushPendingChange(ctx: *JSContext, global: JSValue, target: JSValue) {
    const pending = unsafe { JS_GetPropertyStr(ctx, global, "_capsurfPendingChangeEl") };
    if (wtgIsObj(pending)) {
        if (!wtgSameObj(pending, target)) {
            unsafe { * = JS_SetPropertyStr(ctx, global, "_capsurfPendingChangeEl", jsNull()); }
            const ev_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Event") };
            if (JS_IsFunction(ctx, ev_ctor)) {
                const init_obj = JS_NewObject(ctx);
                unsafe {
                    * = JS_SetPropertyStr(ctx, init_obj, "bubbles", jsBool(true));
                    * = JS_SetPropertyStr(ctx, init_obj, "cancelable", jsBool(false));
                    * = JS_SetPropertyStr(ctx, init_obj, "composed", jsBool(false));
                }
                const cname = jsNewString(ctx, "change");
                const e_args: [2]JSValue = [ cname, init_obj ];
                const ev = unsafe { JS_CallConstructor(ctx, ev_ctor, 2, @ptrCast(&e_args[0])) };
                JS_FreeValue(ctx, cname);
                JS_FreeValue(ctx, init_obj);
                if (!jsIsException(ev)) {
                    const disp_fn = unsafe { JS_GetPropertyStr(ctx, pending, "dispatchEvent") };
                    if (JS_IsFunction(ctx, disp_fn)) {
                        const d_args: [1]JSValue = [ ev ];
                        const r = unsafe { JS_Call(ctx, disp_fn, pending, 1, @ptrCast(&d_args[0])) };
                        if (jsIsException(r)) wtgClearExc(ctx);
                        JS_FreeValue(ctx, r);
                    }
                    JS_FreeValue(ctx, disp_fn);
                } else {
                    wtgClearExc(ctx);
                }
                JS_FreeValue(ctx, ev);
            }
            JS_FreeValue(ctx, ev_ctor);
        }
    }
    JS_FreeValue(ctx, pending);
}

fn wtgTdFocusAndFlushPendingChange(ctx: *JSContext, global: JSValue, target: JSValue) {
    if (wtgIsObj(target)) {
        const focus_fn = unsafe { JS_GetPropertyStr(ctx, target, "focus") };
        if (JS_IsFunction(ctx, focus_fn)) {
            let no_args: [1]JSValue = [ jsUndefined() ];
            const fr = unsafe { JS_Call(ctx, focus_fn, target, 0, @ptrCast(&no_args[0])) };
            if (jsIsException(fr)) wtgClearExc(ctx) else JS_FreeValue(ctx, fr);
        }
        JS_FreeValue(ctx, focus_fn);
    }
    wtgFlushPendingChange(ctx, global, target);
}

fn wtgTdIsDisabledFormControl(ctx: *JSContext, el: JSValue): bool {
    let cur = JS_DupValue(ctx, el);
    let depth: i32 = 0;
    while (wtgIsObj(cur) && depth < 128) : (depth += 1) {
        const nt = @as(i32, @intFromFloat(wtgTdGetNumProp(ctx, cur, "nodeType", 0.0)));
        if (nt != 1) {
            JS_FreeValue(ctx, cur);
            return false;
        }
        const tag_v = unsafe { JS_GetPropertyStr(ctx, cur, "tagName") };
        let is_ctrl = false;
        if (!jsIsUndefined(tag_v) && !jsIsNull(tag_v)) {
            let tlen: usize = 0;
            const tptr = JS_ToCStringLen2(ctx, &tlen, tag_v, 0);
            if (tptr != null) {
                const ts = unsafe { tptr.?[0..tlen] };
                if (std.ascii.eqlIgnoreCase(ts, "button") ||
                    std.ascii.eqlIgnoreCase(ts, "input") ||
                    std.ascii.eqlIgnoreCase(ts, "select") ||
                    std.ascii.eqlIgnoreCase(ts, "textarea")) {
                    is_ctrl = true;
                }
                JS_FreeCString(ctx, tptr);
            }
        }
        JS_FreeValue(ctx, tag_v);
        if (is_ctrl && (wtgTdGetBoolProp(ctx, cur, "disabled") || wtgTdHasAttr(ctx, cur, "disabled"))) {
            JS_FreeValue(ctx, cur);
            return true;
        }
        const parent = unsafe { JS_GetPropertyStr(ctx, cur, "parentElement") };
        JS_FreeValue(ctx, cur);
        cur = parent;
    }
    JS_FreeValue(ctx, cur);
    return false;
}

pub fn wtgTdHandleDatalistOptionClick(ctx: *JSContext, global: JSValue, doc: JSValue, target: JSValue) {
    if (!wtgIsObj(target) || !wtgIsObj(doc)) return;
    let opt = jsNull();
    let datalist = jsNull();
    let cur = JS_DupValue(ctx, target);
    let depth: i32 = 0;
    while (wtgIsObj(cur) && depth < 16) : (depth += 1) {
        const tag_v = unsafe { JS_GetPropertyStr(ctx, cur, "tagName") };
        let is_opt = false;
        let is_dl = false;
        if (!jsIsUndefined(tag_v) && !jsIsNull(tag_v)) {
            let tlen: usize = 0;
            const tptr = JS_ToCStringLen2(ctx, &tlen, tag_v, 0);
            if (tptr != null) {
                const ts = unsafe { tptr.?[0..tlen] };
                if (std.ascii.eqlIgnoreCase(ts, "option")) {
                    is_opt = true;
                } else if (std.ascii.eqlIgnoreCase(ts, "datalist")) {
                    is_dl = true;
                }
                JS_FreeCString(ctx, tptr);
            }
        }
        JS_FreeValue(ctx, tag_v);
        if (is_opt && !wtgIsObj(opt)) {
            opt = JS_DupValue(ctx, cur);
        }
        if (is_dl && wtgIsObj(opt)) {
            datalist = JS_DupValue(ctx, cur);
            JS_FreeValue(ctx, cur);
            break;
        }
        const parent = unsafe { JS_GetPropertyStr(ctx, cur, "parentElement") };
        JS_FreeValue(ctx, cur);
        cur = parent;
        if (depth == 15) JS_FreeValue(ctx, cur);
    }
    defer JS_FreeValue(ctx, opt);
    defer JS_FreeValue(ctx, datalist);
    if (!wtgIsObj(opt) || !wtgIsObj(datalist)) return;
    if (!wtgTdGetBoolProp(ctx, datalist, "_popoverOpen")) return;

    const dl_id = unsafe { JS_GetPropertyStr(ctx, datalist, "id") };
    defer JS_FreeValue(ctx, dl_id);
    if (jsIsUndefined(dl_id) || jsIsNull(dl_id)) return;
    let id_len: usize = 0;
    const id_ptr = JS_ToCStringLen2(ctx, &id_len, dl_id, 0);
    if (id_ptr == null) return;
    const id_s = unsafe { id_ptr.?[0..id_len] };
    defer JS_FreeCString(ctx, id_ptr);
    if (id_s.len == 0) return;

    // Find associated <input list="...">
    const gebt = unsafe { JS_GetPropertyStr(ctx, doc, "getElementsByTagName") };
    if (!JS_IsFunction(ctx, gebt)) {
        JS_FreeValue(ctx, gebt);
        return;
    }
    const inp_tag = jsNewString(ctx, "input");
    const g_args: [1]JSValue = [ inp_tag ];
    const inputs = unsafe { JS_Call(ctx, gebt, doc, 1, @ptrCast(&g_args[0])) };
    JS_FreeValue(ctx, inp_tag);
    JS_FreeValue(ctx, gebt);
    if (jsIsException(inputs) || !wtgIsObj(inputs)) {
        if (jsIsException(inputs)) wtgClearExc(ctx);
        JS_FreeValue(ctx, inputs);
        return;
    }
    defer JS_FreeValue(ctx, inputs);

    const n_inputs = @as(i32, @intFromFloat(wtgTdGetNumProp(ctx, inputs, "length", 0.0)));
    let matched_input = jsNull();
    let i: i32 = 0;
    while (i < n_inputs) : (i += 1) {
        const inp = JS_GetPropertyUint32(ctx, inputs, @as(u32, @intCast(i)));
        if (wtgIsObj(inp)) {
            const ga = unsafe { JS_GetPropertyStr(ctx, inp, "getAttribute") };
            if (JS_IsFunction(ctx, ga)) {
                const ln = jsNewString(ctx, "list");
                const la: [1]JSValue = [ ln ];
                const lv = unsafe { JS_Call(ctx, ga, inp, 1, @ptrCast(&la[0])) };
                JS_FreeValue(ctx, ln);
                if (!jsIsException(lv) && !jsIsNull(lv) && !jsIsUndefined(lv)) {
                    let ll: usize = 0;
                    const lp = JS_ToCStringLen2(ctx, &ll, lv, 0);
                    if (lp != null) {
                        const ls = unsafe { lp.?[0..ll] };
                        const eq = std.mem.eql(u8, ls, id_s);
                        JS_FreeCString(ctx, lp);
                        if (eq) {
                            JS_FreeValue(ctx, lv);
                            JS_FreeValue(ctx, ga);
                            matched_input = inp;
                            break;
                        }
                    }
                } else if (jsIsException(lv)) {
                    wtgClearExc(ctx);
                }
                JS_FreeValue(ctx, lv);
            }
            JS_FreeValue(ctx, ga);
        }
        JS_FreeValue(ctx, inp);
    }
    defer JS_FreeValue(ctx, matched_input);
    if (!wtgIsObj(matched_input)) return;

    // Value attribute takes precedence over textContent; label attribute is ignored.
    let chosen = jsNewString(ctx, "");
    const has_val_attr = wtgTdHasAttr(ctx, opt, "value");
    if (has_val_attr) {
        const ga = unsafe { JS_GetPropertyStr(ctx, opt, "getAttribute") };
        if (JS_IsFunction(ctx, ga)) {
            const vn = jsNewString(ctx, "value");
            const va: [1]JSValue = [ vn ];
            const vv = unsafe { JS_Call(ctx, ga, opt, 1, @ptrCast(&va[0])) };
            JS_FreeValue(ctx, vn);
            if (!jsIsException(vv) && !jsIsNull(vv) && !jsIsUndefined(vv)) {
                JS_FreeValue(ctx, chosen);
                chosen = vv;
            } else {
                if (jsIsException(vv)) wtgClearExc(ctx);
                JS_FreeValue(ctx, vv);
            }
        }
        JS_FreeValue(ctx, ga);
    } else {
        const tc = unsafe { JS_GetPropertyStr(ctx, opt, "textContent") };
        if (!jsIsException(tc) && !jsIsNull(tc) && !jsIsUndefined(tc)) {
            JS_FreeValue(ctx, chosen);
            chosen = tc;
        } else {
            if (jsIsException(tc)) wtgClearExc(ctx);
            JS_FreeValue(ctx, tc);
        }
    }
    unsafe { * = JS_SetPropertyStr(ctx, matched_input, "value", chosen); }

    // Close the datalist popover
    unsafe { * = JS_SetPropertyStr(ctx, datalist, "_popoverOpen", jsBool(false)); }
    const set_po = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_set_popover_open") };
    if (JS_IsFunction(ctx, set_po)) {
        const po_args: [2]JSValue = [ datalist, jsBool(false) ];
        const r = unsafe { JS_Call(ctx, set_po, global, 2, @ptrCast(&po_args[0])) };
        if (jsIsException(r)) wtgClearExc(ctx);
        JS_FreeValue(ctx, r);
    }
    JS_FreeValue(ctx, set_po);

    // Dispatch input & change events on the associated input
    const disp = unsafe { JS_GetPropertyStr(ctx, matched_input, "dispatchEvent") };
    const ev_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Event") };
    if (JS_IsFunction(ctx, disp) && JS_IsFunction(ctx, ev_ctor)) {
        const init_in = JS_NewObject(ctx);
        unsafe { * = JS_SetPropertyStr(ctx, init_in, "bubbles", jsBool(true)); }
        unsafe { * = JS_SetPropertyStr(ctx, init_in, "composed", jsBool(true)); }
        const n_in = jsNewString(ctx, "input");
        const ia: [2]JSValue = [ n_in, init_in ];
        const ev_in = unsafe { JS_CallConstructor(ctx, ev_ctor, 2, @ptrCast(&ia[0])) };
        JS_FreeValue(ctx, n_in);
        JS_FreeValue(ctx, init_in);
        if (!jsIsException(ev_in)) {
            const da: [1]JSValue = [ ev_in ];
            const r = unsafe { JS_Call(ctx, disp, matched_input, 1, @ptrCast(&da[0])) };
            if (jsIsException(r)) wtgClearExc(ctx);
            JS_FreeValue(ctx, r);
        } else {
            wtgClearExc(ctx);
        }
        JS_FreeValue(ctx, ev_in);

        const init_ch = JS_NewObject(ctx);
        unsafe { * = JS_SetPropertyStr(ctx, init_ch, "bubbles", jsBool(true)); }
        const n_ch = jsNewString(ctx, "change");
        const ca: [2]JSValue = [ n_ch, init_ch ];
        const ev_ch = unsafe { JS_CallConstructor(ctx, ev_ctor, 2, @ptrCast(&ca[0])) };
        JS_FreeValue(ctx, n_ch);
        JS_FreeValue(ctx, init_ch);
        if (!jsIsException(ev_ch)) {
            const da: [1]JSValue = [ ev_ch ];
            const r = unsafe { JS_Call(ctx, disp, matched_input, 1, @ptrCast(&da[0])) };
            if (jsIsException(r)) wtgClearExc(ctx);
            JS_FreeValue(ctx, r);
        } else {
            wtgClearExc(ctx);
        }
        JS_FreeValue(ctx, ev_ch);
    }
    JS_FreeValue(ctx, ev_ctor);
    JS_FreeValue(ctx, disp);
}

pub @c fn wtgTdClick(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const v = unsafe { func_data[0] };
    const orig_click = unsafe { func_data[1] };
    const element = wtgGetArg(argc, argv, 0);
    const coords = wtgGetArg(argc, argv, 1);

    const in_auto = unsafe { JS_GetPropertyStr(ctx, v, "in_automation") };
    const is_auto = jsToBool(ctx, in_auto);
    JS_FreeValue(ctx, in_auto);
    let x_val: f64 = 0.0;
    let y_val: f64 = 0.0;
    if (wtgIsObj(coords)) {
        const cx = unsafe { JS_GetPropertyStr(ctx, coords, "x") };
        if (cx.tag == JS_TAG_INT || cx.tag == JS_TAG_FLOAT64) * = JS_ToFloat64(ctx, &x_val, cx);
        JS_FreeValue(ctx, cx);
        const cy = unsafe { JS_GetPropertyStr(ctx, coords, "y") };
        if (cy.tag == JS_TAG_INT || cy.tag == JS_TAG_FLOAT64) * = JS_ToFloat64(ctx, &y_val, cy);
        JS_FreeValue(ctx, cy);
    } else if (wtgIsObj(element)) {
        const gbcr = unsafe { JS_GetPropertyStr(ctx, element, "getBoundingClientRect") };
        if (JS_IsFunction(ctx, gbcr)) {
            let no_args: [1]JSValue = [ jsUndefined() ];
            const rect = unsafe { JS_Call(ctx, gbcr, element, 0, @ptrCast(&no_args[0])) };
            if (!jsIsException(rect) && wtgIsObj(rect)) {
                let rl: f64 = 0.0;
                let rt: f64 = 0.0;
                let rw: f64 = 0.0;
                let rh: f64 = 0.0;
                const rl_v = unsafe { JS_GetPropertyStr(ctx, rect, "left") };
                const rt_v = unsafe { JS_GetPropertyStr(ctx, rect, "top") };
                const rw_v = unsafe { JS_GetPropertyStr(ctx, rect, "width") };
                const rh_v = unsafe { JS_GetPropertyStr(ctx, rect, "height") };
                if (rl_v.tag == JS_TAG_INT || rl_v.tag == JS_TAG_FLOAT64) * = JS_ToFloat64(ctx, &rl, rl_v);
                if (rt_v.tag == JS_TAG_INT || rt_v.tag == JS_TAG_FLOAT64) * = JS_ToFloat64(ctx, &rt, rt_v);
                if (rw_v.tag == JS_TAG_INT || rw_v.tag == JS_TAG_FLOAT64) * = JS_ToFloat64(ctx, &rw, rw_v);
                if (rh_v.tag == JS_TAG_INT || rh_v.tag == JS_TAG_FLOAT64) * = JS_ToFloat64(ctx, &rh, rh_v);
                JS_FreeValue(ctx, rl_v);
                JS_FreeValue(ctx, rt_v);
                JS_FreeValue(ctx, rw_v);
                JS_FreeValue(ctx, rh_v);
                x_val = rl + rw * 0.5;
                y_val = rt + rh * 0.5;
            } else {
                wtgClearExc(ctx);
            }
            JS_FreeValue(ctx, rect);
        }
        JS_FreeValue(ctx, gbcr);
    }

    let doc = if (wtgIsObj(element)) unsafe { JS_GetPropertyStr(ctx, element, "ownerDocument") } else jsUndefined();
    if (!jsToBool(ctx, doc)) {
        JS_FreeValue(ctx, doc);
        doc = unsafe { JS_GetPropertyStr(ctx, global, "document") };
    }
    defer JS_FreeValue(ctx, doc);

    let hit = jsNull();
    if (wtgIsObj(doc)) {
        const efp = unsafe { JS_GetPropertyStr(ctx, doc, "elementFromPoint") };
        if (JS_IsFunction(ctx, efp)) {
            const p_args: [2]JSValue = [ jsFloat(x_val), jsFloat(y_val) ];
            const r = unsafe { JS_Call(ctx, efp, doc, 2, @ptrCast(&p_args[0])) };
            if (!jsIsException(r)) {
                JS_FreeValue(ctx, hit);
                hit = r;
            } else {
                wtgClearExc(ctx);
            }
        }
        JS_FreeValue(ctx, efp);
    }
    if (!jsToBool(ctx, hit)) {
        JS_FreeValue(ctx, hit);
        hit = JS_DupValue(ctx, element);
    }
    defer JS_FreeValue(ctx, hit);

    if (wtgIsObj(hit) && wtgTdIsDisabledFormControl(ctx, hit)) {
        return wtgPromiseResolve(ctx, global, jsUndefined());
    }

    if (is_auto) {
        let ua_win = JS_DupValue(ctx, global);
        if (wtgIsObj(doc)) {
            const dv = unsafe { JS_GetPropertyStr(ctx, doc, "defaultView") };
            if (wtgIsObj(dv)) {
                JS_FreeValue(ctx, ua_win);
                ua_win = dv;
            } else {
                JS_FreeValue(ctx, dv);
            }
        }
        wtgGrantTransientUserActivation(ctx, global, ua_win);
        let trusted_failed = false;
        if (wtgIsObj(hit)) {
            let ev_ctor = unsafe { JS_GetPropertyStr(ctx, global, "MouseEvent") };
            if (!JS_IsFunction(ctx, ev_ctor)) {
                JS_FreeValue(ctx, ev_ctor);
                ev_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Event") };
            }
            let ptr_ctor = unsafe { JS_GetPropertyStr(ctx, global, "PointerEvent") };
            if (!JS_IsFunction(ctx, ptr_ctor)) {
                JS_FreeValue(ctx, ptr_ctor);
                ptr_ctor = JS_DupValue(ctx, ev_ctor);
            }
            const tdisp = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_dispatchTrustedEvent") };
            if (JS_IsFunction(ctx, ev_ctor)) {
                let phase: usize = 0;
                while (phase < 4) : (phase += 1) {
                    const ev_name: []const u8 = if (phase == 0) "pointerdown" else if (phase == 1) "mousedown" else if (phase == 2) "pointerup" else "mouseup";
                    const btns: i32 = if (phase < 2) 1 else 0;
                    const use_ctor = if (phase == 0 || phase == 2) ptr_ctor else ev_ctor;
                    const init_obj = JS_NewObject(ctx);
                    unsafe {
                        * = JS_SetPropertyStr(ctx, init_obj, "bubbles", jsBool(true));
                        * = JS_SetPropertyStr(ctx, init_obj, "cancelable", jsBool(true));
                        * = JS_SetPropertyStr(ctx, init_obj, "composed", jsBool(true));
                        * = JS_SetPropertyStr(ctx, init_obj, "view", JS_DupValue(ctx, ua_win));
                        * = JS_SetPropertyStr(ctx, init_obj, "detail", jsInt(1));
                        * = JS_SetPropertyStr(ctx, init_obj, "button", jsInt(0));
                        * = JS_SetPropertyStr(ctx, init_obj, "buttons", jsInt(btns));
                        * = JS_SetPropertyStr(ctx, init_obj, "clientX", jsFloat(x_val));
                        * = JS_SetPropertyStr(ctx, init_obj, "clientY", jsFloat(y_val));
                    }
                    const ename = jsNewString(ctx, ev_name);
                    const e_args: [2]JSValue = [ ename, init_obj ];
                    const ev = unsafe { JS_CallConstructor(ctx, use_ctor, 2, @ptrCast(&e_args[0])) };
                    JS_FreeValue(ctx, ename);
                    JS_FreeValue(ctx, init_obj);
                    if (!jsIsException(ev)) {
                        let dispatched = false;
                        if (JS_IsFunction(ctx, tdisp) && !trusted_failed) {
                            const d_args: [2]JSValue = [ hit, ev ];
                            const r = unsafe { JS_Call(ctx, tdisp, global, 2, @ptrCast(&d_args[0])) };
                            if (jsIsException(r)) {
                                wtgClearExc(ctx);
                                trusted_failed = true;
                            } else {
                                dispatched = true;
                            }
                            JS_FreeValue(ctx, r);
                        }
                        if (!dispatched) {
                            const disp_fn = unsafe { JS_GetPropertyStr(ctx, hit, "dispatchEvent") };
                            if (JS_IsFunction(ctx, disp_fn)) {
                                const d_args: [1]JSValue = [ ev ];
                                const r = unsafe { JS_Call(ctx, disp_fn, hit, 1, @ptrCast(&d_args[0])) };
                                if (jsIsException(r)) wtgClearExc(ctx);
                                JS_FreeValue(ctx, r);
                            }
                            JS_FreeValue(ctx, disp_fn);
                        }
                    } else {
                        wtgClearExc(ctx);
                    }
                    JS_FreeValue(ctx, ev);
                }
                if (trusted_failed) {
                    const init_c = JS_NewObject(ctx);
                    unsafe {
                        * = JS_SetPropertyStr(ctx, init_c, "bubbles", jsBool(true));
                        * = JS_SetPropertyStr(ctx, init_c, "cancelable", jsBool(true));
                        * = JS_SetPropertyStr(ctx, init_c, "composed", jsBool(true));
                        * = JS_SetPropertyStr(ctx, init_c, "view", JS_DupValue(ctx, ua_win));
                        * = JS_SetPropertyStr(ctx, init_c, "detail", jsInt(1));
                        * = JS_SetPropertyStr(ctx, init_c, "button", jsInt(0));
                        * = JS_SetPropertyStr(ctx, init_c, "clientX", jsFloat(x_val));
                        * = JS_SetPropertyStr(ctx, init_c, "clientY", jsFloat(y_val));
                        * = JS_SetPropertyStr(ctx, init_c, "pointerId", jsInt(-1));
                        * = JS_SetPropertyStr(ctx, init_c, "pointerType", jsNewString(ctx, ""));
                    }
                    const cname = jsNewString(ctx, "click");
                    const c_args: [2]JSValue = [ cname, init_c ];
                    const cev = unsafe { JS_CallConstructor(ctx, ptr_ctor, 2, @ptrCast(&c_args[0])) };
                    JS_FreeValue(ctx, cname);
                    JS_FreeValue(ctx, init_c);
                    if (!jsIsException(cev)) {
                        const disp_fn = unsafe { JS_GetPropertyStr(ctx, hit, "dispatchEvent") };
                        if (JS_IsFunction(ctx, disp_fn)) {
                            const d_args: [1]JSValue = [ cev ];
                            const r = unsafe { JS_Call(ctx, disp_fn, hit, 1, @ptrCast(&d_args[0])) };
                            if (jsIsException(r)) wtgClearExc(ctx);
                            JS_FreeValue(ctx, r);
                        }
                        JS_FreeValue(ctx, disp_fn);
                    } else {
                        wtgClearExc(ctx);
                    }
                    JS_FreeValue(ctx, cev);
                }
            }
            JS_FreeValue(ctx, tdisp);
            JS_FreeValue(ctx, ptr_ctor);
            JS_FreeValue(ctx, ev_ctor);
        }
        JS_FreeValue(ctx, ua_win);
        if (trusted_failed) {
            wtgTdFocusAndFlushPendingChange(ctx, global, hit);
            wtgTdHandleDatalistOptionClick(ctx, global, doc, hit);
            return wtgPromiseResolve(ctx, global, jsUndefined());
        }
        wtgTdHandleDatalistOptionClick(ctx, global, doc, hit);
        const args: [2]JSValue = [ element, coords ];
        return unsafe { JS_Call(ctx, orig_click, this_val, 2, @ptrCast(&args[0])) };
    }

    wtgTdFocusAndFlushPendingChange(ctx, global, hit);
    if (wtgIsObj(hit)) {
        const disp = unsafe { JS_GetPropertyStr(ctx, hit, "dispatchEvent") };
        if (JS_IsFunction(ctx, disp)) {
            let ev_ctor = unsafe { JS_GetPropertyStr(ctx, global, "PointerEvent") };
            if (!JS_IsFunction(ctx, ev_ctor)) {
                JS_FreeValue(ctx, ev_ctor);
                ev_ctor = unsafe { JS_GetPropertyStr(ctx, global, "MouseEvent") };
            }
            if (!JS_IsFunction(ctx, ev_ctor)) {
                JS_FreeValue(ctx, ev_ctor);
                ev_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Event") };
            }
            if (JS_IsFunction(ctx, ev_ctor)) {
                const init_obj = JS_NewObject(ctx);
                const win_v = unsafe { JS_GetPropertyStr(ctx, global, "window") };
                unsafe {
                    * = JS_SetPropertyStr(ctx, init_obj, "bubbles", jsBool(true));
                    * = JS_SetPropertyStr(ctx, init_obj, "cancelable", jsBool(true));
                    * = JS_SetPropertyStr(ctx, init_obj, "view", win_v);
                    * = JS_SetPropertyStr(ctx, init_obj, "clientX", jsFloat(x_val));
                    * = JS_SetPropertyStr(ctx, init_obj, "clientY", jsFloat(y_val));
                    * = JS_SetPropertyStr(ctx, init_obj, "pointerId", jsInt(-1));
                    * = JS_SetPropertyStr(ctx, init_obj, "pointerType", jsNewString(ctx, ""));
                }
                const cname = jsNewString(ctx, "click");
                const e_args: [2]JSValue = [ cname, init_obj ];
                const ev = unsafe { JS_CallConstructor(ctx, ev_ctor, 2, @ptrCast(&e_args[0])) };
                JS_FreeValue(ctx, cname);
                JS_FreeValue(ctx, init_obj);
                if (!jsIsException(ev)) {
                    const d_args: [1]JSValue = [ ev ];
                    const r = unsafe { JS_Call(ctx, disp, hit, 1, @ptrCast(&d_args[0])) };
                    if (jsIsException(r)) wtgClearExc(ctx);
                    JS_FreeValue(ctx, r);
                } else {
                    wtgClearExc(ctx);
                }
                JS_FreeValue(ctx, ev);
            }
            JS_FreeValue(ctx, ev_ctor);
        }
        JS_FreeValue(ctx, disp);
    }

    return wtgPromiseResolve(ctx, global, jsUndefined());
}

pub fn wtgTdArrLen(ctx: *JSContext, arr: JSValue): u32 {
    if (!wtgIsObj(arr)) return 0;
    const lv = unsafe { JS_GetPropertyStr(ctx, arr, "length") };
    defer JS_FreeValue(ctx, lv);
    let n: f64 = 0.0;
    if (lv.tag == JS_TAG_INT || lv.tag == JS_TAG_FLOAT64) {
        * = JS_ToFloat64(ctx, &n, lv);
    }
    if (n <= 0.0 || std.math.isNan(n) || std.math.isInf(n)) return 0;
    if (n > 10000.0) return 10000;
    return @as(u32, @intFromFloat(n));
}

pub fn wtgTdButtonBit(button: i32): u32 {
    if (button == 0) return 1;
    if (button == 1) return 4;
    if (button == 2) return 2;
    if (button == 3) return 8;
    if (button == 4) return 16;
    return 0;
}

pub fn wtgTdIsConnected(ctx: *JSContext, node: JSValue): bool {
    if (!wtgIsObj(node)) return false;
    return wtgTdGetBoolProp(ctx, node, "isConnected");
}

pub fn wtgTdCollectAncestors(ctx: *JSContext, alloc: std.mem.Allocator, start: JSValue): ManagedVec<JSValue> {
    let list = ManagedVec<JSValue>.init(alloc);
    if (!wtgIsObj(start)) return list;
    let cur = JS_DupValue(ctx, start);
    let guard: usize = 0;
    while (wtgIsObj(cur) && guard < 128) : (guard += 1) {
        const nt = wtgTdGetNumProp(ctx, cur, "nodeType", 0.0);
        if (nt == 9.0) {
            // Stop at Document
            JS_FreeValue(ctx, cur);
            break;
        }
        if (nt == 11.0) {
            // ShadowRoot: jump to host
            const host = unsafe { JS_GetPropertyStr(ctx, cur, "host") };
            JS_FreeValue(ctx, cur);
            cur = host;
            continue;
        }
        list.push(cur) catch {
            JS_FreeValue(ctx, cur);
            break;
        };
        const parent = unsafe { JS_GetPropertyStr(ctx, cur, "parentNode") };
        cur = parent;
    }
    if (guard >= 128) JS_FreeValue(ctx, cur);
    return list;
}

pub fn wtgTdFreeChain(ctx: *JSContext, alloc: std.mem.Allocator, chain: *ManagedVec<JSValue>) {
    for (v of chain.items) {
        JS_FreeValue(ctx, v);
    }
    chain.deinit();
}

pub fn wtgTdChainContains(chain: []const JSValue, target: JSValue): bool {
    for (v of chain) {
        if (wtgSameObj(v, target)) return true;
    }
    return false;
}

pub fn wtgTdFindFocusableAncestor(ctx: *JSContext, el: JSValue): JSValue {
    let cur = JS_DupValue(ctx, el);
    let depth: i32 = 0;
    while (wtgIsObj(cur) && depth < 128) : (depth += 1) {
        const nt = @as(i32, @intFromFloat(wtgTdGetNumProp(ctx, cur, "nodeType", 0.0)));
        if (nt != 1) break;
        const disabled = wtgTdGetBoolProp(ctx, cur, "disabled") || wtgTdHasAttr(ctx, cur, "disabled");
        if (!disabled) {
            const tag_v = unsafe { JS_GetPropertyStr(ctx, cur, "tagName") };
            let is_focusable = false;
            if (!jsIsUndefined(tag_v) && !jsIsNull(tag_v)) {
                let tlen: usize = 0;
                const tptr = JS_ToCStringLen2(ctx, &tlen, tag_v, 0);
                if (tptr != null) {
                    const ts = unsafe { tptr.?[0..tlen] };
                    if (std.ascii.eqlIgnoreCase(ts, "button") ||
                        std.ascii.eqlIgnoreCase(ts, "input") ||
                        std.ascii.eqlIgnoreCase(ts, "textarea") ||
                        std.ascii.eqlIgnoreCase(ts, "select")) {
                        is_focusable = true;
                    } else if (std.ascii.eqlIgnoreCase(ts, "a") && wtgTdHasAttr(ctx, cur, "href")) {
                        is_focusable = true;
                    }
                    JS_FreeCString(ctx, tptr);
                }
            }
            JS_FreeValue(ctx, tag_v);
            if (!is_focusable) {
                if (wtgTdHasAttr(ctx, cur, "tabindex")) {
                    is_focusable = true;
                } else if (wtgTdGetBoolProp(ctx, cur, "isContentEditable")) {
                    const pe = unsafe { JS_GetPropertyStr(ctx, cur, "parentElement") };
                    if (!wtgIsObj(pe) || !wtgTdGetBoolProp(ctx, pe, "isContentEditable")) {
                        is_focusable = true;
                    }
                    JS_FreeValue(ctx, pe);
                }
            }
            if (is_focusable) return cur;
        }
        let nxt = unsafe { JS_GetPropertyStr(ctx, cur, "parentElement") };
        if (!wtgIsObj(nxt)) {
            JS_FreeValue(ctx, nxt);
            nxt = unsafe { JS_GetPropertyStr(ctx, cur, "parentNode") };
        }
        JS_FreeValue(ctx, cur);
        cur = nxt;
    }
    JS_FreeValue(ctx, cur);
    return jsNull();
}

pub fn wtgTdDispatchMouse(
    ctx: *JSContext,
    win: JSValue,
    target: JSValue,
    ev_type: []const u8,
    bubbles: bool,
    cancelable: bool,
    client_x: f64,
    client_y: f64,
    button: i32,
    buttons: u32,
    detail: i32,
    related: JSValue,
    td_state: JSValue,
): bool {
    if (!wtgIsObj(target)) return true;
    const disp = unsafe { JS_GetPropertyStr(ctx, target, "dispatchEvent") };
    defer JS_FreeValue(ctx, disp);
    if (!JS_IsFunction(ctx, disp)) return true;

    const is_ptr = std.mem.startsWith(u8, ev_type, "pointer") || std.mem.eql(u8, ev_type, "click");
    let ev_ctor = if (is_ptr) unsafe { JS_GetPropertyStr(ctx, win, "PointerEvent") } else unsafe { JS_GetPropertyStr(ctx, win, "MouseEvent") };
    if (!JS_IsFunction(ctx, ev_ctor)) {
        JS_FreeValue(ctx, ev_ctor);
        ev_ctor = unsafe { JS_GetPropertyStr(ctx, win, "MouseEvent") };
    }
    if (!JS_IsFunction(ctx, ev_ctor)) {
        JS_FreeValue(ctx, ev_ctor);
        ev_ctor = unsafe { JS_GetPropertyStr(ctx, win, "Event") };
    }
    defer JS_FreeValue(ctx, ev_ctor);
    if (!JS_IsFunction(ctx, ev_ctor)) return true;

    const sx = wtgTdGetNumProp(ctx, win, "scrollX", 0.0);
    const sy = wtgTdGetNumProp(ctx, win, "scrollY", 0.0);

    const init_obj = JS_NewObject(ctx);
    defer JS_FreeValue(ctx, init_obj);
    unsafe {
        * = JS_SetPropertyStr(ctx, init_obj, "bubbles", jsBool(bubbles));
        * = JS_SetPropertyStr(ctx, init_obj, "cancelable", jsBool(cancelable));
        * = JS_SetPropertyStr(ctx, init_obj, "composed", jsBool(true));
        * = JS_SetPropertyStr(ctx, init_obj, "view", JS_DupValue(ctx, win));
        * = JS_SetPropertyStr(ctx, init_obj, "detail", jsInt(detail));
        * = JS_SetPropertyStr(ctx, init_obj, "clientX", jsFloat(client_x));
        * = JS_SetPropertyStr(ctx, init_obj, "clientY", jsFloat(client_y));
        * = JS_SetPropertyStr(ctx, init_obj, "pageX", jsFloat(client_x + sx));
        * = JS_SetPropertyStr(ctx, init_obj, "pageY", jsFloat(client_y + sy));
        * = JS_SetPropertyStr(ctx, init_obj, "screenX", jsFloat(client_x));
        * = JS_SetPropertyStr(ctx, init_obj, "screenY", jsFloat(client_y));
        * = JS_SetPropertyStr(ctx, init_obj, "button", jsInt(button));
        * = JS_SetPropertyStr(ctx, init_obj, "buttons", jsInt(@as(i32, @intCast(buttons))));
        * = JS_SetPropertyStr(ctx, init_obj, "ctrlKey", jsBool(wtgTdGetBoolProp(ctx, td_state, "ctrlKey")));
        * = JS_SetPropertyStr(ctx, init_obj, "shiftKey", jsBool(wtgTdGetBoolProp(ctx, td_state, "shiftKey")));
        * = JS_SetPropertyStr(ctx, init_obj, "altKey", jsBool(wtgTdGetBoolProp(ctx, td_state, "altKey")));
        * = JS_SetPropertyStr(ctx, init_obj, "metaKey", jsBool(wtgTdGetBoolProp(ctx, td_state, "metaKey")));
        if (wtgIsObj(related)) {
            * = JS_SetPropertyStr(ctx, init_obj, "relatedTarget", JS_DupValue(ctx, related));
        } else {
            * = JS_SetPropertyStr(ctx, init_obj, "relatedTarget", jsNull());
        }
        if (is_ptr) {
            * = JS_SetPropertyStr(ctx, init_obj, "pointerId", jsInt(1));
            * = JS_SetPropertyStr(ctx, init_obj, "pointerType", jsNewString(ctx, "mouse"));
            * = JS_SetPropertyStr(ctx, init_obj, "isPrimary", jsBool(true));
        }
    }

    const type_js = jsNewString(ctx, ev_type);
    defer JS_FreeValue(ctx, type_js);
    const e_args: [2]JSValue = [type_js, init_obj];
    const ev = unsafe { JS_CallConstructor(ctx, ev_ctor, 2, @ptrCast(&e_args[0])) };
    if (jsIsException(ev)) {
        wtgClearExc(ctx);
        return true;
    }
    defer JS_FreeValue(ctx, ev);

    const d_args: [1]JSValue = [ev];
    const r = unsafe { JS_Call(ctx, disp, target, 1, @ptrCast(&d_args[0])) };
    if (jsIsException(r)) {
        wtgClearExc(ctx);
        return true;
    }
    const not_canceled = jsToBool(ctx, r);
    JS_FreeValue(ctx, r);
    return not_canceled;
}

pub fn wtgTdHitTest(ctx: *JSContext, doc: JSValue, x: f64, y: f64): JSValue {
    if (wtgIsObj(doc)) {
        const efp = unsafe { JS_GetPropertyStr(ctx, doc, "elementFromPoint") };
        defer JS_FreeValue(ctx, efp);
        if (JS_IsFunction(ctx, efp)) {
            const p_args: [2]JSValue = [jsFloat(x), jsFloat(y)];
            const hit = unsafe { JS_Call(ctx, efp, doc, 2, @ptrCast(&p_args[0])) };
            if (!jsIsException(hit) && wtgIsObj(hit)) {
                return hit;
            }
            if (jsIsException(hit)) wtgClearExc(ctx) else JS_FreeValue(ctx, hit);
        }
        const body = unsafe { JS_GetPropertyStr(ctx, doc, "body") };
        if (wtgIsObj(body)) return body;
        JS_FreeValue(ctx, body);
        const de = unsafe { JS_GetPropertyStr(ctx, doc, "documentElement") };
        if (wtgIsObj(de)) return de;
        JS_FreeValue(ctx, de);
    }
    return jsNull();
}

fn wtgTdParseCoordList(alloc: std.mem.Allocator, s: []const u8): ManagedVec<f64> {
    let nums = ManagedVec<f64>.init(alloc);
    let i: usize = 0;
    while (i < s.len) {
        while (i < s.len && (s[i] == ' ' || s[i] == '\t' || s[i] == '\n' || s[i] == '\r' || s[i] == ',')) : (i += 1) {}
        if (i >= s.len) break;
        const start = i;
        while (i < s.len && s[i] != ' ' && s[i] != '\t' && s[i] != '\n' && s[i] != '\r' && s[i] != ',') : (i += 1) {}
        const tok = s[start..i];
        const v = std.fmt.parseFloat(f64, tok) catch 0.0;
        nums.push(v) catch break;
    }
    return nums;
}

fn wtgTdPointInArea(alloc: std.mem.Allocator, shape: []const u8, coords_s: []const u8, ix: f64, iy: f64): bool {
    if (std.ascii.eqlIgnoreCase(shape, "default")) return true;
    let coords = wtgTdParseCoordList(alloc, coords_s);
    defer coords.deinit();
    if (shape.len == 0 || std.ascii.eqlIgnoreCase(shape, "rect") || std.ascii.eqlIgnoreCase(shape, "rectangle")) {
        if (coords.items.len < 4) return false;
        const x1 = @min(coords.items[0], coords.items[2]);
        const x2 = @max(coords.items[0], coords.items[2]);
        const y1 = @min(coords.items[1], coords.items[3]);
        const y2 = @max(coords.items[1], coords.items[3]);
        return ix >= x1 && ix <= x2 && iy >= y1 && iy <= y2;
    }
    if (std.ascii.eqlIgnoreCase(shape, "circle") || std.ascii.eqlIgnoreCase(shape, "circ")) {
        if (coords.items.len < 3) return false;
        const dx = ix - coords.items[0];
        const dy = iy - coords.items[1];
        const r = coords.items[2];
        return r >= 0.0 && (dx * dx + dy * dy <= r * r);
    }
    if (std.ascii.eqlIgnoreCase(shape, "poly") || std.ascii.eqlIgnoreCase(shape, "polygon")) {
        const n = coords.items.len / 2;
        if (n < 3) return false;
        let inside = false;
        let j: usize = n - 1;
        let i: usize = 0;
        while (i < n) : (i += 1) {
            const xi = coords.items[i * 2];
            const yi = coords.items[i * 2 + 1];
            const xj = coords.items[j * 2];
            const yj = coords.items[j * 2 + 1];
            const intersect = ((yi > iy) != (yj > iy)) && (ix < (xj - xi) * (iy - yi) / (yj - yi) + xi);
            if (intersect) inside = !inside;
            j = i;
        }
        return inside;
    }
    return false;
}

fn wtgTdResolveImageMapArea(ctx: *JSContext, alloc: std.mem.Allocator, doc: JSValue, img_el: JSValue, client_x: f64, client_y: f64): JSValue {
    if (!wtgTdTagIs(ctx, img_el, "IMG")) return jsNull();
    const usemap = wtgTdGetAttrSlice(ctx, alloc, img_el, "usemap");
    defer unsafe { alloc.free(usemap); }
    if (usemap.len < 2 || usemap[0] != '#') return jsNull();
    const map_name = usemap[1..];

    let rl: f64 = 0.0;
    let rt: f64 = 0.0;
    const gbcr = unsafe { JS_GetPropertyStr(ctx, img_el, "getBoundingClientRect") };
    if (JS_IsFunction(ctx, gbcr)) {
        let no_args: [1]JSValue = [jsUndefined()];
        const rect = unsafe { JS_Call(ctx, gbcr, img_el, 0, @ptrCast(&no_args[0])) };
        if (!jsIsException(rect) && wtgIsObj(rect)) {
            rl = wtgTdGetNumProp(ctx, rect, "left", 0.0);
            rt = wtgTdGetNumProp(ctx, rect, "top", 0.0);
        } else {
            wtgClearExc(ctx);
        }
        JS_FreeValue(ctx, rect);
    }
    JS_FreeValue(ctx, gbcr);
    const ix = client_x - rl;
    const iy = client_y - rt;

    let map_el = jsNull();
    const get_by_tag = unsafe { JS_GetPropertyStr(ctx, doc, "getElementsByTagName") };
    if (JS_IsFunction(ctx, get_by_tag)) {
        const tag_js = jsNewString(ctx, "map");
        const margs: [1]JSValue = [tag_js];
        const maps = unsafe { JS_Call(ctx, get_by_tag, doc, 1, @ptrCast(&margs[0])) };
        JS_FreeValue(ctx, tag_js);
        if (!jsIsException(maps) && wtgIsObj(maps)) {
            const mlen = wtgTdArrLen(ctx, maps);
            let mi: u32 = 0;
            while (mi < mlen) : (mi += 1) {
                const m = JS_GetPropertyUint32(ctx, maps, mi);
                if (wtgIsObj(m)) {
                    const nm = wtgTdGetAttrSlice(ctx, alloc, m, "name");
                    const id = wtgTdGetAttrSlice(ctx, alloc, m, "id");
                    const matched = (nm.len > 0 && std.mem.eql(u8, nm, map_name)) || (id.len > 0 && std.mem.eql(u8, id, map_name));
                    unsafe { alloc.free(nm); }
                    unsafe { alloc.free(id); }
                    if (matched) {
                        map_el = m;
                        break;
                    }
                }
                JS_FreeValue(ctx, m);
            }
        } else {
            wtgClearExc(ctx);
        }
        JS_FreeValue(ctx, maps);
    }
    JS_FreeValue(ctx, get_by_tag);
    if (!wtgIsObj(map_el)) {
        JS_FreeValue(ctx, map_el);
        return jsNull();
    }
    defer JS_FreeValue(ctx, map_el);

    const a_fn = unsafe { JS_GetPropertyStr(ctx, map_el, "getElementsByTagName") };
    defer JS_FreeValue(ctx, a_fn);
    if (!JS_IsFunction(ctx, a_fn)) return jsNull();
    const atag_js = jsNewString(ctx, "area");
    defer JS_FreeValue(ctx, atag_js);
    const aargs: [1]JSValue = [atag_js];
    const areas = unsafe { JS_Call(ctx, a_fn, map_el, 1, @ptrCast(&aargs[0])) };
    if (jsIsException(areas)) {
        wtgClearExc(ctx);
        return jsNull();
    }
    defer JS_FreeValue(ctx, areas);
    if (!wtgIsObj(areas)) return jsNull();

    const alen = wtgTdArrLen(ctx, areas);
    let ai: u32 = 0;
    while (ai < alen) : (ai += 1) {
        const area = JS_GetPropertyUint32(ctx, areas, ai);
        if (wtgIsObj(area)) {
            const shape = wtgTdGetAttrSlice(ctx, alloc, area, "shape");
            const coords = wtgTdGetAttrSlice(ctx, alloc, area, "coords");
            const hit_ok = wtgTdPointInArea(alloc, shape, coords, ix, iy);
            unsafe { alloc.free(shape); }
            unsafe { alloc.free(coords); }
            if (hit_ok) return area;
        }
        JS_FreeValue(ctx, area);
    }
    return jsNull();
}

fn wtgTdElDepth(ctx: *JSContext, el: JSValue): u32 {
    let d: u32 = 0;
    let cur = unsafe { JS_GetPropertyStr(ctx, el, "parentElement") };
    while (wtgIsObj(cur) && d < 64) : (d += 1) {
        const p = unsafe { JS_GetPropertyStr(ctx, cur, "parentElement") };
        JS_FreeValue(ctx, cur);
        cur = p;
    }
    JS_FreeValue(ctx, cur);
    return d;
}

fn wtgTdIsOverflowClip(s: []const u8): bool {
    return std.ascii.eqlIgnoreCase(s, "hidden") ||
        std.ascii.eqlIgnoreCase(s, "scroll") ||
        std.ascii.eqlIgnoreCase(s, "auto") ||
        std.ascii.eqlIgnoreCase(s, "clip");
}

fn wtgTdCsAxisClipsOverflow(ctx: *JSContext, cs: JSValue, axis_prop: [*:0]const u8): bool {
    if (!wtgIsObj(cs)) return false;
    let v = unsafe { JS_GetPropertyStr(ctx, cs, axis_prop) };
    let len: usize = 0;
    let ptr = if (v.tag == JS_TAG_STRING) JS_ToCStringLen2(ctx, &len, v, 0) else null;
    if (ptr == null || len == 0) {
        if (ptr != null) JS_FreeCString(ctx, ptr);
        JS_FreeValue(ctx, v);
        v = unsafe { JS_GetPropertyStr(ctx, cs, "overflow") };
        if (v.tag != JS_TAG_STRING) {
            JS_FreeValue(ctx, v);
            return false;
        }
        len = 0;
        ptr = JS_ToCStringLen2(ctx, &len, v, 0);
        if (ptr == null) {
            JS_FreeValue(ctx, v);
            return false;
        }
    }
    defer JS_FreeCString(ctx, ptr);
    defer JS_FreeValue(ctx, v);
    return wtgTdIsOverflowClip(unsafe { ptr.?[0..len] });
}

fn wtgTdIsClippedByAncestorOverflow(ctx: *JSContext, doc: JSValue, win: JSValue, el: JSValue, x: f64, y: f64): bool {
    const doc_el = if (wtgIsObj(doc)) unsafe { JS_GetPropertyStr(ctx, doc, "documentElement") } else jsNull();
    defer JS_FreeValue(ctx, doc_el);
    let cur = unsafe { JS_GetPropertyStr(ctx, el, "parentElement") };
    let depth: u32 = 0;
    while (wtgIsObj(cur) && depth < 64) : (depth += 1) {
        if (wtgIsObj(doc_el) && wtgSameObj(cur, doc_el)) {
            JS_FreeValue(ctx, cur);
            return false;
        }
        const cs = wtgTdGetComputedStyle(ctx, win, win, cur);
        const clips_x = wtgTdCsAxisClipsOverflow(ctx, cs, "overflowX");
        const clips_y = wtgTdCsAxisClipsOverflow(ctx, cs, "overflowY");
        JS_FreeValue(ctx, cs);
        if (clips_x || clips_y) {
            const gbcr = unsafe { JS_GetPropertyStr(ctx, cur, "getBoundingClientRect") };
            let out_of_bounds = false;
            if (JS_IsFunction(ctx, gbcr)) {
                let no_args: [1]JSValue = [jsUndefined()];
                const rect = unsafe { JS_Call(ctx, gbcr, cur, 0, @ptrCast(&no_args[0])) };
                if (!jsIsException(rect) && wtgIsObj(rect)) {
                    const l = wtgTdGetNumProp(ctx, rect, "left", 0.0);
                    const t = wtgTdGetNumProp(ctx, rect, "top", 0.0);
                    const r = wtgTdGetNumProp(ctx, rect, "right", 0.0);
                    const b = wtgTdGetNumProp(ctx, rect, "bottom", 0.0);
                    if ((clips_x && (x < l || x >= r)) || (clips_y && (y < t || y >= b))) {
                        out_of_bounds = true;
                    }
                } else {
                    wtgClearExc(ctx);
                }
                JS_FreeValue(ctx, rect);
            }
            JS_FreeValue(ctx, gbcr);
            if (out_of_bounds) {
                JS_FreeValue(ctx, cur);
                return true;
            }
        }
        const p = unsafe { JS_GetPropertyStr(ctx, cur, "parentElement") };
        JS_FreeValue(ctx, cur);
        cur = p;
    }
    JS_FreeValue(ctx, cur);
    return false;
}

fn wtgTdSubdocHitTest(ctx: *JSContext, doc: JSValue, x: f64, y: f64): JSValue {
    if (!wtgIsObj(doc)) return jsNull();
    const win = unsafe { JS_GetPropertyStr(ctx, doc, "defaultView") };
    defer JS_FreeValue(ctx, win);
    const qsa = unsafe { JS_GetPropertyStr(ctx, doc, "querySelectorAll") };
    defer JS_FreeValue(ctx, qsa);
    if (!JS_IsFunction(ctx, qsa)) return jsNull();
    const sel = jsNewString(ctx, "*");
    defer JS_FreeValue(ctx, sel);
    const args: [1]JSValue = [sel];
    const list = unsafe { JS_Call(ctx, qsa, doc, 1, @ptrCast(&args[0])) };
    if (jsIsException(list)) {
        wtgClearExc(ctx);
        return jsNull();
    }
    defer JS_FreeValue(ctx, list);
    const len = wtgTdArrLen(ctx, list);
    let best = jsNull();
    let best_depth: u32 = 0;
    let i: u32 = 0;
    while (i < len) : (i += 1) {
        const el = JS_GetPropertyUint32(ctx, list, i);
        if (!wtgIsObj(el)) {
            JS_FreeValue(ctx, el);
            continue;
        }
        const gbcr = unsafe { JS_GetPropertyStr(ctx, el, "getBoundingClientRect") };
        let inside = false;
        if (JS_IsFunction(ctx, gbcr)) {
            let no_args: [1]JSValue = [jsUndefined()];
            const rect = unsafe { JS_Call(ctx, gbcr, el, 0, @ptrCast(&no_args[0])) };
            if (!jsIsException(rect) && wtgIsObj(rect)) {
                const l = wtgTdGetNumProp(ctx, rect, "left", 0.0);
                const t = wtgTdGetNumProp(ctx, rect, "top", 0.0);
                const r = wtgTdGetNumProp(ctx, rect, "right", 0.0);
                const b = wtgTdGetNumProp(ctx, rect, "bottom", 0.0);
                const w = wtgTdGetNumProp(ctx, rect, "width", r - l);
                const h = wtgTdGetNumProp(ctx, rect, "height", b - t);
                if (w > 0.0 && h > 0.0 && x >= l && x < r && y >= t && y < b) {
                    inside = true;
                }
            } else {
                wtgClearExc(ctx);
            }
            JS_FreeValue(ctx, rect);
        }
        JS_FreeValue(ctx, gbcr);
        if (inside && wtgTdIsClippedByAncestorOverflow(ctx, doc, win, el, x, y)) {
            inside = false;
        }
        if (inside) {
            const d = wtgTdElDepth(ctx, el);
            if (!wtgIsObj(best) || d >= best_depth) {
                JS_FreeValue(ctx, best);
                best = el;
                best_depth = d;
                continue;
            }
        }
        JS_FreeValue(ctx, el);
    }
    return best;
}

pub fn wtgTdHitTestDeep(ctx: *JSContext, alloc: std.mem.Allocator, doc: JSValue, x: f64, y: f64): JSValue {
    let hit = wtgTdHitTest(ctx, doc, x, y);
    if (!wtgIsObj(hit)) return hit;

    // Guard against iframe elementFromPoint leaking hits from the parent document
    if (wtgIsObj(doc)) {
        const h_od = unsafe { JS_GetPropertyStr(ctx, hit, "ownerDocument") };
        const wrong_doc = wtgIsObj(h_od) && !wtgSameObj(h_od, doc);
        JS_FreeValue(ctx, h_od);
        if (wrong_doc) {
            const sub_hit = wtgTdSubdocHitTest(ctx, doc, x, y);
            JS_FreeValue(ctx, hit);
            if (wtgIsObj(sub_hit)) {
                hit = sub_hit;
            } else {
                JS_FreeValue(ctx, sub_hit);
                let fb = unsafe { JS_GetPropertyStr(ctx, doc, "body") };
                if (!wtgIsObj(fb)) {
                    JS_FreeValue(ctx, fb);
                    fb = unsafe { JS_GetPropertyStr(ctx, doc, "documentElement") };
                }
                hit = fb;
            }
            if (!wtgIsObj(hit)) return hit;
        }
    }

    // Pierce open and closed shadow roots (events retarget at shadow boundaries during dispatch)
    let depth: usize = 0;
    while (wtgIsObj(hit) && depth < 8) : (depth += 1) {
        let sr = unsafe { JS_GetPropertyStr(ctx, hit, "shadowRoot") };
        if (!wtgIsObj(sr)) {
            JS_FreeValue(ctx, sr);
            sr = unsafe { JS_GetPropertyStr(ctx, hit, "_shadowRoot") };
        }
        if (!wtgIsObj(sr)) {
            JS_FreeValue(ctx, sr);
            break;
        }
        const efp = unsafe { JS_GetPropertyStr(ctx, sr, "elementFromPoint") };
        let next_hit = jsNull();
        if (JS_IsFunction(ctx, efp)) {
            const p_args: [2]JSValue = [jsFloat(x), jsFloat(y)];
            const sh = unsafe { JS_Call(ctx, efp, sr, 2, @ptrCast(&p_args[0])) };
            if (!jsIsException(sh) && wtgIsObj(sh) && !wtgSameObj(sh, hit)) {
                next_hit = sh;
            } else {
                if (jsIsException(sh)) wtgClearExc(ctx) else JS_FreeValue(ctx, sh);
            }
        }
        JS_FreeValue(ctx, efp);
        JS_FreeValue(ctx, sr);
        if (wtgIsObj(next_hit)) {
            JS_FreeValue(ctx, hit);
            hit = next_hit;
        } else {
            JS_FreeValue(ctx, next_hit);
            break;
        }
    }

    // Resolve <img usemap="#..."> to matching <area>
    if (wtgIsObj(hit)) {
        const area = wtgTdResolveImageMapArea(ctx, alloc, doc, hit, x, y);
        if (wtgIsObj(area)) {
            JS_FreeValue(ctx, hit);
            hit = area;
        } else {
            JS_FreeValue(ctx, area);
        }
    }
    return hit;
}

fn wtgTdHasShadowRoot(ctx: *JSContext, el: JSValue): bool {
    if (!wtgIsObj(el)) return false;
    let sr = unsafe { JS_GetPropertyStr(ctx, el, "shadowRoot") };
    if (!wtgIsObj(sr)) {
        JS_FreeValue(ctx, sr);
        sr = unsafe { JS_GetPropertyStr(ctx, el, "_shadowRoot") };
    }
    const ok = wtgIsObj(sr);
    JS_FreeValue(ctx, sr);
    return ok;
}

pub fn wtgTdIsIframeWithDoc(ctx: *JSContext, el: JSValue): bool {
    if (!wtgIsObj(el)) return false;
    const cd = unsafe { JS_GetPropertyStr(ctx, el, "contentDocument") };
    const ok = wtgIsObj(cd);
    JS_FreeValue(ctx, cd);
    return ok;
}

fn wtgTdHasDragHandler(ctx: *JSContext, el: JSValue): bool {
    const onds = unsafe { JS_GetPropertyStr(ctx, el, "ondragstart") };
    const has_onds = JS_IsFunction(ctx, onds);
    JS_FreeValue(ctx, onds);
    if (has_onds) return true;
    const ond = unsafe { JS_GetPropertyStr(ctx, el, "ondrag") };
    const has_ond = JS_IsFunction(ctx, ond);
    JS_FreeValue(ctx, ond);
    if (has_ond) return true;
    if (wtgTdHasAttr(ctx, el, "ondragstart") || wtgTdHasAttr(ctx, el, "ondrag")) return true;
    return false;
}

fn wtgTdFindDraggableAncestorEx(ctx: *JSContext, alloc: std.mem.Allocator, el: JSValue, explicit_img: bool): JSValue {
    let cur = JS_DupValue(ctx, el);
    let depth: usize = 0;
    while (wtgIsObj(cur) && depth < 64) : (depth += 1) {
        const da = wtgTdGetAttrSlice(ctx, alloc, cur, "draggable");
        const is_d = std.ascii.eqlIgnoreCase(da, "true");
        unsafe { alloc.free(da); }
        if (is_d) return cur;
        if (wtgTdGetBoolProp(ctx, cur, "draggable")) {
            if (!explicit_img || !wtgTdTagIs(ctx, cur, "IMG") || wtgTdHasDragHandler(ctx, cur)) {
                return cur;
            }
        }
        const p = unsafe { JS_GetPropertyStr(ctx, cur, "parentElement") };
        JS_FreeValue(ctx, cur);
        cur = p;
    }
    JS_FreeValue(ctx, cur);
    return jsNull();
}

pub fn wtgTdFindDraggableAncestor(ctx: *JSContext, alloc: std.mem.Allocator, el: JSValue): JSValue {
    return wtgTdFindDraggableAncestorEx(ctx, alloc, el, false);
}

pub fn wtgTdCreateDataTransfer(ctx: *JSContext, win: JSValue): JSValue {
    let dt_ctor = unsafe { JS_GetPropertyStr(ctx, win, "DataTransfer") };
    if (!JS_IsFunction(ctx, dt_ctor)) {
        JS_FreeValue(ctx, dt_ctor);
        const global = JS_GetGlobalObject(ctx);
        dt_ctor = unsafe { JS_GetPropertyStr(ctx, global, "DataTransfer") };
        JS_FreeValue(ctx, global);
    }
    defer JS_FreeValue(ctx, dt_ctor);
    if (!JS_IsFunction(ctx, dt_ctor)) return jsNull();
    let empty: [0]JSValue = [];
    const dt = unsafe { JS_CallConstructor(ctx, dt_ctor, 0, &empty) };
    if (jsIsException(dt)) {
        wtgClearExc(ctx);
        return jsNull();
    }
    return dt;
}

fn wtgTdGetRootNode(ctx: *JSContext, node: JSValue): JSValue {
    if (!wtgIsObj(node)) return jsNull();
    const grn = unsafe { JS_GetPropertyStr(ctx, node, "getRootNode") };
    defer JS_FreeValue(ctx, grn);
    if (!JS_IsFunction(ctx, grn)) return jsNull();
    let empty: [0]JSValue = [];
    const r = unsafe { JS_Call(ctx, grn, node, 0, &empty) };
    if (jsIsException(r)) {
        wtgClearExc(ctx);
        return jsNull();
    }
    return r;
}

fn wtgTdIsShadowIncludingInclusiveAncestor(ctx: *JSContext, anc: JSValue, node: JSValue): bool {
    if (!wtgIsObj(anc) || !wtgIsObj(node)) return false;
    let cur = JS_DupValue(ctx, node);
    let depth: usize = 0;
    while (wtgIsObj(cur) && depth < 128) : (depth += 1) {
        if (wtgSameObj(cur, anc)) {
            JS_FreeValue(ctx, cur);
            return true;
        }
        let next = unsafe { JS_GetPropertyStr(ctx, cur, "parentNode") };
        if (!wtgIsObj(next)) {
            JS_FreeValue(ctx, next);
            next = unsafe { JS_GetPropertyStr(ctx, cur, "host") };
        }
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return false;
}

fn wtgTdRetargetRelatedTarget(ctx: *JSContext, related: JSValue, target: JSValue): JSValue {
    if (!wtgIsObj(related)) return jsNull();
    let cur = JS_DupValue(ctx, related);
    let depth: usize = 0;
    while (wtgIsObj(cur) && depth < 64) : (depth += 1) {
        const root = wtgTdGetRootNode(ctx, cur);
        if (!wtgIsObj(root)) {
            JS_FreeValue(ctx, root);
            return cur;
        }
        const host = unsafe { JS_GetPropertyStr(ctx, root, "host") };
        if (!wtgIsObj(host)) {
            JS_FreeValue(ctx, host);
            JS_FreeValue(ctx, root);
            return cur;
        }
        if (wtgTdIsShadowIncludingInclusiveAncestor(ctx, root, target)) {
            JS_FreeValue(ctx, host);
            JS_FreeValue(ctx, root);
            return cur;
        }
        JS_FreeValue(ctx, root);
        JS_FreeValue(ctx, cur);
        cur = host;
    }
    return cur;
}

pub fn wtgTdDispatchDragEvent(
    ctx: *JSContext,
    win: JSValue,
    target: JSValue,
    ev_type: []const u8,
    bubbles: bool,
    cancelable: bool,
    client_x: f64,
    client_y: f64,
    buttons: u32,
    related: JSValue,
    data_transfer: JSValue,
    td_state: JSValue,
): bool {
    if (!wtgIsObj(target)) return true;
    const disp = unsafe { JS_GetPropertyStr(ctx, target, "dispatchEvent") };
    defer JS_FreeValue(ctx, disp);
    if (!JS_IsFunction(ctx, disp)) return true;

    let ev_ctor = unsafe { JS_GetPropertyStr(ctx, win, "DragEvent") };
    if (!JS_IsFunction(ctx, ev_ctor)) {
        JS_FreeValue(ctx, ev_ctor);
        ev_ctor = unsafe { JS_GetPropertyStr(ctx, win, "MouseEvent") };
    }
    if (!JS_IsFunction(ctx, ev_ctor)) {
        JS_FreeValue(ctx, ev_ctor);
        ev_ctor = unsafe { JS_GetPropertyStr(ctx, win, "Event") };
    }
    defer JS_FreeValue(ctx, ev_ctor);
    if (!JS_IsFunction(ctx, ev_ctor)) return true;

    const init_obj = JS_NewObject(ctx);
    defer JS_FreeValue(ctx, init_obj);
    unsafe {
        * = JS_SetPropertyStr(ctx, init_obj, "bubbles", jsBool(bubbles));
        * = JS_SetPropertyStr(ctx, init_obj, "cancelable", jsBool(cancelable));
        * = JS_SetPropertyStr(ctx, init_obj, "composed", jsBool(true));
        * = JS_SetPropertyStr(ctx, init_obj, "view", JS_DupValue(ctx, win));
        * = JS_SetPropertyStr(ctx, init_obj, "clientX", jsFloat(client_x));
        * = JS_SetPropertyStr(ctx, init_obj, "clientY", jsFloat(client_y));
        * = JS_SetPropertyStr(ctx, init_obj, "button", jsInt(0));
        * = JS_SetPropertyStr(ctx, init_obj, "buttons", jsInt(@as(i32, @intCast(buttons))));
        * = JS_SetPropertyStr(ctx, init_obj, "ctrlKey", jsBool(wtgTdGetBoolProp(ctx, td_state, "ctrlKey")));
        * = JS_SetPropertyStr(ctx, init_obj, "shiftKey", jsBool(wtgTdGetBoolProp(ctx, td_state, "shiftKey")));
        * = JS_SetPropertyStr(ctx, init_obj, "altKey", jsBool(wtgTdGetBoolProp(ctx, td_state, "altKey")));
        * = JS_SetPropertyStr(ctx, init_obj, "metaKey", jsBool(wtgTdGetBoolProp(ctx, td_state, "metaKey")));
        const retargeted_related = if (wtgIsObj(related)) wtgTdRetargetRelatedTarget(ctx, related, target) else jsNull();
        * = JS_SetPropertyStr(ctx, init_obj, "relatedTarget", retargeted_related);
        if (wtgIsObj(data_transfer)) {
            * = JS_SetPropertyStr(ctx, init_obj, "dataTransfer", JS_DupValue(ctx, data_transfer));
        }
    }
    const type_js = jsNewString(ctx, ev_type);
    defer JS_FreeValue(ctx, type_js);
    const e_args: [2]JSValue = [type_js, init_obj];
    const ev = unsafe { JS_CallConstructor(ctx, ev_ctor, 2, @ptrCast(&e_args[0])) };
    if (jsIsException(ev)) {
        wtgClearExc(ctx);
        return true;
    }
    defer JS_FreeValue(ctx, ev);
    if (wtgIsObj(data_transfer)) {
        const cur_dt = unsafe { JS_GetPropertyStr(ctx, ev, "dataTransfer") };
        if (!wtgIsObj(cur_dt)) {
            unsafe { * = JS_SetPropertyStr(ctx, ev, "dataTransfer", JS_DupValue(ctx, data_transfer)); }
        }
        JS_FreeValue(ctx, cur_dt);
    }
    const d_args: [1]JSValue = [ev];
    const r = unsafe { JS_Call(ctx, disp, target, 1, @ptrCast(&d_args[0])) };
    if (jsIsException(r)) {
        wtgClearExc(ctx);
        return true;
    }
    const not_canceled = jsToBool(ctx, r);
    JS_FreeValue(ctx, r);
    const dp = wtgTdGetBoolProp(ctx, ev, "defaultPrevented");
    return not_canceled && !dp;
}

pub fn wtgTdSyncHoverAtCurPos(ctx: *JSContext, alloc: std.mem.Allocator, win: JSValue, doc: JSValue, td_state: JSValue) {
    if (!wtgTdGetBoolProp(ctx, td_state, "hasPointer")) return;
    const cx = wtgTdGetNumProp(ctx, td_state, "curX", 0.0);
    const cy = wtgTdGetNumProp(ctx, td_state, "curY", 0.0);
    const btns = @as(u32, @intFromFloat(wtgTdGetNumProp(ctx, td_state, "buttons", 0.0)));
    const hit = wtgTdHitTestDeep(ctx, alloc, doc, cx, cy);
    defer JS_FreeValue(ctx, hit);
    wtgTdUpdateHover(ctx, alloc, win, td_state, hit, cx, cy, btns);
}

@c fn wtgTdRafCbTrampoline(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    const orig_cb = unsafe { func_data[0] };
    const win = unsafe { func_data[1] };
    const doc = unsafe { func_data[2] };
    const td_state = unsafe { func_data[3] };
    wtgTdSyncHoverAtCurPos(ctx, std.heap.c_allocator, win, doc, td_state);
    if (JS_IsFunction(ctx, orig_cb)) {
        const ts = wtgGetArg(argc, argv, 0);
        const args: [1]JSValue = [ts];
        return unsafe { JS_Call(ctx, orig_cb, this_val, 1, @ptrCast(&args[0])) };
    }
    return jsUndefined();
}

@c fn wtgTdRafWrapper(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    const orig_raf = unsafe { func_data[0] };
    const win = unsafe { func_data[1] };
    const doc = unsafe { func_data[2] };
    const td_state = unsafe { func_data[3] };
    const cb = wtgGetArg(argc, argv, 0);
    if (!JS_IsFunction(ctx, orig_raf)) return jsInt(0);
    if (!JS_IsFunction(ctx, cb)) {
        const args: [1]JSValue = [cb];
        return unsafe { JS_Call(ctx, orig_raf, this_val, 1, @ptrCast(&args[0])) };
    }
    let fd: [4]JSValue = [cb, win, doc, td_state];
    const tramp = unsafe { JS_NewCFunctionData2(ctx, wtgTdRafCbTrampoline, "raf_td_cb", 1, 0, 4, @ptrCast(&fd[0])) };
    defer JS_FreeValue(ctx, tramp);
    const args: [1]JSValue = [tramp];
    return unsafe { JS_Call(ctx, orig_raf, this_val, 1, @ptrCast(&args[0])) };
}

pub fn wtgTdInstallRafHoverHook(ctx: *JSContext, win: JSValue, doc: JSValue, td_state: JSValue) {
    if (!wtgIsObj(win) || !wtgIsObj(doc)) return;
    if (wtgTdGetBoolProp(ctx, win, "__capsurf_td_raf_wrapped")) return;
    const orig_raf = unsafe { JS_GetPropertyStr(ctx, win, "requestAnimationFrame") };
    defer JS_FreeValue(ctx, orig_raf);
    if (!JS_IsFunction(ctx, orig_raf)) return;
    unsafe { * = JS_SetPropertyStr(ctx, win, "__capsurf_td_raf_wrapped", jsBool(true)); }
    let fd: [4]JSValue = [orig_raf, win, doc, td_state];
    const wrapped = unsafe { JS_NewCFunctionData2(ctx, wtgTdRafWrapper, "requestAnimationFrame", 1, 0, 4, @ptrCast(&fd[0])) };
    unsafe { * = JS_SetPropertyStr(ctx, win, "requestAnimationFrame", wrapped); }
}

pub fn wtgTdUpdateHover(
    ctx: *JSContext,
    alloc: std.mem.Allocator,
    win: JSValue,
    td_state: JSValue,
    new_target: JSValue,
    x: f64,
    y: f64,
    buttons: u32,
) {
    const old_target = unsafe { JS_GetPropertyStr(ctx, td_state, "lastOver") };
    defer JS_FreeValue(ctx, old_target);

    let old_chain = ManagedVec<JSValue>.init(alloc);
    defer wtgTdFreeChain(ctx, alloc, &old_chain);
    const saved_chain = unsafe { JS_GetPropertyStr(ctx, td_state, "lastOverChain") };
    if (wtgIsObj(saved_chain)) {
        const clen = wtgTdArrLen(ctx, saved_chain);
        let ci: u32 = 0;
        while (ci < clen) : (ci += 1) {
            const item = JS_GetPropertyUint32(ctx, saved_chain, ci);
            if (wtgIsObj(item)) {
                old_chain.push(item) catch JS_FreeValue(ctx, item);
            } else {
                JS_FreeValue(ctx, item);
            }
        }
    }
    JS_FreeValue(ctx, saved_chain);

    let new_chain = wtgTdCollectAncestors(ctx, alloc, new_target);
    defer wtgTdFreeChain(ctx, alloc, &new_chain);

    const dbg_hover = std.c.getenv("WPT_DEBUG_HOVER") != null;
    let dbg_chain_changed = false;

    const same_connected_target = wtgIsObj(old_target) && wtgIsObj(new_target) && wtgSameObj(old_target, new_target) && wtgTdIsConnected(ctx, old_target);
    if (same_connected_target) {
        let chain_changed = false;
        if (old_chain.items.len != new_chain.items.len) {
            chain_changed = true;
        } else {
            let ci: usize = 0;
            while (ci < old_chain.items.len) : (ci += 1) {
                if (!wtgSameObj(old_chain.items[ci], new_chain.items[ci])) {
                    chain_changed = true;
                    break;
                }
            }
        }
        dbg_chain_changed = chain_changed;
        if (!chain_changed) {
            if (dbg_hover) {
                std.debug.print("[WPT_HOVER] old_connected=true same_connected_target=true chain_changed=false old_reparented=false old_chain.len={d} new_chain.len={d}\n", .{ old_chain.items.len, new_chain.items.len });
            }
            return;
        }
        // Only re-fire mouseleave/mouseover/mouseenter when at least one departed ancestor is still connected.
        let has_connected_left_ancestor = false;
        for (anc of old_chain.items) {
            if (!wtgTdChainContains(new_chain.items, anc) && wtgTdIsConnected(ctx, anc)) {
                has_connected_left_ancestor = true;
                break;
            }
        }
        if (!has_connected_left_ancestor) {
            if (dbg_hover) {
                std.debug.print("[WPT_HOVER] old_connected=true same_connected_target=true chain_changed={} old_reparented=false old_chain.len={d} new_chain.len={d}\n", .{ chain_changed, old_chain.items.len, new_chain.items.len });
            }
            const save_arr = JS_NewArray(ctx);
            let fi: u32 = 0;
            for (anc of new_chain.items) {
                * = JS_SetPropertyUint32(ctx, save_arr, fi, JS_DupValue(ctx, anc));
                fi += 1;
            }
            unsafe {
                * = JS_SetPropertyStr(ctx, td_state, "lastOver", JS_DupValue(ctx, new_target));
                * = JS_SetPropertyStr(ctx, td_state, "lastOverChain", save_arr);
            }
            return;
        }
    }

    const old_connected = wtgTdIsConnected(ctx, old_target);
    let old_reparented = false;
    if (old_connected && old_chain.items.len >= 2 && wtgIsObj(old_target) && wtgIsObj(new_target) && !wtgSameObj(old_target, new_target)) {
        const cur_old_parent = unsafe { JS_GetPropertyStr(ctx, old_target, "parentNode") };
        if (!wtgSameObj(cur_old_parent, old_chain.items[1])) {
            old_reparented = true;
        }
        JS_FreeValue(ctx, cur_old_parent);
    }
    if (dbg_hover) {
        if (!same_connected_target) {
            if (old_chain.items.len != new_chain.items.len) {
                dbg_chain_changed = true;
            } else {
                let ci: usize = 0;
                while (ci < old_chain.items.len) : (ci += 1) {
                    if (!wtgSameObj(old_chain.items[ci], new_chain.items[ci])) {
                        dbg_chain_changed = true;
                        break;
                    }
                }
            }
        }
        std.debug.print("[WPT_HOVER] old_connected={} same_connected_target={} chain_changed={} old_reparented={} old_chain.len={d} new_chain.len={d}\n", .{ old_connected, same_connected_target, dbg_chain_changed, old_reparented, old_chain.items.len, new_chain.items.len });
    }
    if (wtgIsObj(old_target) && old_connected && !old_reparented && (!wtgIsObj(new_target) || !wtgSameObj(old_target, new_target))) {
        * = wtgTdDispatchMouse(ctx, win, old_target, "pointerout", true, true, x, y, 0, buttons, 0, new_target, td_state);
        * = wtgTdDispatchMouse(ctx, win, old_target, "mouseout", true, true, x, y, 0, buttons, 0, new_target, td_state);
    }

    // Fire mouseleave on connected nodes in old_chain that are not in new_chain (innermost to outermost)
    for (anc of old_chain.items) {
        if (wtgTdIsConnected(ctx, anc) && !(old_reparented && wtgSameObj(anc, old_target)) && !wtgTdChainContains(new_chain.items, anc)) {
            * = wtgTdDispatchMouse(ctx, win, anc, "pointerleave", false, false, x, y, 0, buttons, 0, new_target, td_state);
            * = wtgTdDispatchMouse(ctx, win, anc, "mouseleave", false, false, x, y, 0, buttons, 0, new_target, td_state);
        }
    }

    const rel_old = if (old_connected) old_target else jsNull();
    if (wtgIsObj(new_target) && wtgTdIsConnected(ctx, new_target)) {
        * = wtgTdDispatchMouse(ctx, win, new_target, "pointerover", true, true, x, y, 0, buttons, 0, rel_old, td_state);
        * = wtgTdDispatchMouse(ctx, win, new_target, "mouseover", true, true, x, y, 0, buttons, 0, rel_old, td_state);

        // Use the pre-mouseover new_chain for mouseenter and lastOverChain so DOM mutations
        // inside mouseover are detected cleanly on the next hover sync (e.g. rAF).
        if (new_chain.items.len > 0) {
            // Fire mouseenter outermost to innermost for nodes not already in old_chain
            let idx = new_chain.items.len;
            while (idx > 0) {
                idx -= 1;
                const anc = new_chain.items[idx];
                if (!wtgTdChainContains(old_chain.items, anc) || (same_connected_target && wtgSameObj(anc, new_target))) {
                    * = wtgTdDispatchMouse(ctx, win, anc, "pointerenter", false, false, x, y, 0, buttons, 0, rel_old, td_state);
                    * = wtgTdDispatchMouse(ctx, win, anc, "mouseenter", false, false, x, y, 0, buttons, 0, rel_old, td_state);
                }
            }
        }

        // Persist updated lastOver & lastOverChain
        const save_arr = JS_NewArray(ctx);
        let fi: u32 = 0;
        for (anc of new_chain.items) {
            * = JS_SetPropertyUint32(ctx, save_arr, fi, JS_DupValue(ctx, anc));
            fi += 1;
        }
        unsafe {
            * = JS_SetPropertyStr(ctx, td_state, "lastOver", JS_DupValue(ctx, new_target));
            * = JS_SetPropertyStr(ctx, td_state, "lastOverChain", save_arr);
        }
    } else {
        const empty_arr = JS_NewArray(ctx);
        unsafe {
            * = JS_SetPropertyStr(ctx, td_state, "lastOver", jsNull());
            * = JS_SetPropertyStr(ctx, td_state, "lastOverChain", empty_arr);
        }
    }
}

pub fn wtgTdGetOrCreateState(ctx: *JSContext, global: JSValue): JSValue {
    let st = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_td_state") };
    if (wtgIsObj(st)) return st;
    JS_FreeValue(ctx, st);
    st = JS_NewObject(ctx);
    unsafe {
        * = JS_SetPropertyStr(ctx, st, "curX", jsFloat(0.0));
        * = JS_SetPropertyStr(ctx, st, "curY", jsFloat(0.0));
        * = JS_SetPropertyStr(ctx, st, "buttons", jsInt(0));
        * = JS_SetPropertyStr(ctx, st, "ctrlKey", jsBool(false));
        * = JS_SetPropertyStr(ctx, st, "shiftKey", jsBool(false));
        * = JS_SetPropertyStr(ctx, st, "altKey", jsBool(false));
        * = JS_SetPropertyStr(ctx, st, "metaKey", jsBool(false));
        * = JS_SetPropertyStr(ctx, st, "lastOver", jsNull());
        * = JS_SetPropertyStr(ctx, st, "lastOverChain", JS_NewArray(ctx));
        * = JS_SetPropertyStr(ctx, st, "lastDownTarget", jsNull());
        * = JS_SetPropertyStr(ctx, st, "lastDownButton", jsInt(-1));
        * = JS_SetPropertyStr(ctx, st, "hasPointer", jsBool(false));
        * = JS_SetPropertyStr(ctx, st, "clickCount", jsInt(0));
        * = JS_SetPropertyStr(ctx, st, "lastClickTarget", jsNull());
        * = JS_SetPropertyStr(ctx, st, "lastClickButton", jsInt(-1));
        * = JS_SetPropertyStr(ctx, global, "__capsurf_td_state", JS_DupValue(ctx, st));
    }
    return st;
}

pub fn wtgTdSameVal(a: JSValue, b: JSValue): bool {
    if (wtgIsObj(a) && wtgIsObj(b)) return wtgSameObj(a, b);
    if ((jsIsNull(a) || jsIsUndefined(a)) && (jsIsNull(b) || jsIsUndefined(b))) return true;
    return false;
}

pub fn wtgTdGetStyleProp(ctx: *JSContext, alloc: std.mem.Allocator, cs: JSValue, name: [*:0]const u8): []u8 {
    if (!wtgIsObj(cs)) return unsafe { alloc.alloc(u8, 0) } catch unreachable;
    const v = unsafe { JS_GetPropertyStr(ctx, cs, name) };
    defer JS_FreeValue(ctx, v);
    if (jsIsUndefined(v) || jsIsNull(v)) return unsafe { alloc.alloc(u8, 0) } catch unreachable;
    return wtgToSlice(ctx, alloc, v);
}

pub fn wtgTdGetComputedStyle(ctx: *JSContext, win: JSValue, global: JSValue, el: JSValue): JSValue {
    let gcs = if (wtgIsObj(win)) unsafe { JS_GetPropertyStr(ctx, win, "getComputedStyle") } else jsUndefined();
    let owner = win;
    if (!JS_IsFunction(ctx, gcs)) {
        JS_FreeValue(ctx, gcs);
        gcs = unsafe { JS_GetPropertyStr(ctx, global, "getComputedStyle") };
        owner = global;
    }
    defer JS_FreeValue(ctx, gcs);
    if (JS_IsFunction(ctx, gcs)) {
        const args: [1]JSValue = [el];
        const cs = unsafe { JS_Call(ctx, gcs, owner, 1, @ptrCast(&args[0])) };
        if (!jsIsException(cs) && wtgIsObj(cs)) return cs;
        if (jsIsException(cs)) wtgClearExc(ctx) else JS_FreeValue(ctx, cs);
    }
    return unsafe { JS_GetPropertyStr(ctx, el, "style") };
}

pub fn wtgTdIsWheelTargetValid(
    ctx: *JSContext,
    alloc: std.mem.Allocator,
    win: JSValue,
    global: JSValue,
    target: JSValue,
    orig_parent: JSValue,
    orig_prev: JSValue,
): bool {
    if (!wtgIsObj(target)) return false;
    if (!wtgTdIsConnected(ctx, target)) return false;

    const cur_parent = unsafe { JS_GetPropertyStr(ctx, target, "parentNode") };
    const same_parent = wtgTdSameVal(cur_parent, orig_parent);
    JS_FreeValue(ctx, cur_parent);
    if (!same_parent) return false;

    const cur_prev = unsafe { JS_GetPropertyStr(ctx, target, "previousSibling") };
    const same_prev = wtgTdSameVal(cur_prev, orig_prev);
    JS_FreeValue(ctx, cur_prev);
    if (!same_prev) return false;

    const cs = wtgTdGetComputedStyle(ctx, win, global, target);
    defer JS_FreeValue(ctx, cs);
    const disp = wtgTdGetStyleProp(ctx, alloc, cs, "display");
    defer unsafe { alloc.free(disp); }
    if (std.mem.eql(u8, disp, "none") || std.mem.eql(u8, disp, "contents")) return false;
    return true;
}

pub fn wtgTdDispatchWheel(
    ctx: *JSContext,
    win: JSValue,
    global: JSValue,
    target: JSValue,
    related_target: JSValue,
    client_x: f64,
    client_y: f64,
    delta_x: f64,
    delta_y: f64,
    td_state: JSValue,
): bool {
    if (!wtgIsObj(target)) return true;
    const disp = unsafe { JS_GetPropertyStr(ctx, target, "dispatchEvent") };
    defer JS_FreeValue(ctx, disp);
    if (!JS_IsFunction(ctx, disp)) return true;

    let ev_ctor = if (wtgIsObj(win)) unsafe { JS_GetPropertyStr(ctx, win, "WheelEvent") } else jsUndefined();
    if (!JS_IsFunction(ctx, ev_ctor)) {
        JS_FreeValue(ctx, ev_ctor);
        ev_ctor = unsafe { JS_GetPropertyStr(ctx, global, "WheelEvent") };
    }
    if (!JS_IsFunction(ctx, ev_ctor)) {
        JS_FreeValue(ctx, ev_ctor);
        ev_ctor = unsafe { JS_GetPropertyStr(ctx, global, "MouseEvent") };
    }
    if (!JS_IsFunction(ctx, ev_ctor)) {
        JS_FreeValue(ctx, ev_ctor);
        ev_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Event") };
    }
    defer JS_FreeValue(ctx, ev_ctor);
    if (!JS_IsFunction(ctx, ev_ctor)) return true;

    const sx = wtgTdGetNumProp(ctx, win, "scrollX", 0.0);
    const sy = wtgTdGetNumProp(ctx, win, "scrollY", 0.0);

    const init_obj = JS_NewObject(ctx);
    defer JS_FreeValue(ctx, init_obj);
    unsafe {
        * = JS_SetPropertyStr(ctx, init_obj, "bubbles", jsBool(true));
        * = JS_SetPropertyStr(ctx, init_obj, "cancelable", jsBool(true));
        * = JS_SetPropertyStr(ctx, init_obj, "composed", jsBool(true));
        * = JS_SetPropertyStr(ctx, init_obj, "view", JS_DupValue(ctx, win));
        * = JS_SetPropertyStr(ctx, init_obj, "clientX", jsFloat(client_x));
        * = JS_SetPropertyStr(ctx, init_obj, "clientY", jsFloat(client_y));
        * = JS_SetPropertyStr(ctx, init_obj, "pageX", jsFloat(client_x + sx));
        * = JS_SetPropertyStr(ctx, init_obj, "pageY", jsFloat(client_y + sy));
        * = JS_SetPropertyStr(ctx, init_obj, "screenX", jsFloat(client_x));
        * = JS_SetPropertyStr(ctx, init_obj, "screenY", jsFloat(client_y));
        * = JS_SetPropertyStr(ctx, init_obj, "deltaX", jsFloat(delta_x));
        * = JS_SetPropertyStr(ctx, init_obj, "deltaY", jsFloat(delta_y));
        * = JS_SetPropertyStr(ctx, init_obj, "deltaZ", jsFloat(0.0));
        * = JS_SetPropertyStr(ctx, init_obj, "deltaMode", jsInt(0));
        * = JS_SetPropertyStr(ctx, init_obj, "ctrlKey", jsBool(wtgTdGetBoolProp(ctx, td_state, "ctrlKey")));
        * = JS_SetPropertyStr(ctx, init_obj, "shiftKey", jsBool(wtgTdGetBoolProp(ctx, td_state, "shiftKey")));
        * = JS_SetPropertyStr(ctx, init_obj, "altKey", jsBool(wtgTdGetBoolProp(ctx, td_state, "altKey")));
        * = JS_SetPropertyStr(ctx, init_obj, "metaKey", jsBool(wtgTdGetBoolProp(ctx, td_state, "metaKey")));
        const eff_related = if (wtgIsObj(related_target)) related_target else target;
        * = JS_SetPropertyStr(ctx, init_obj, "relatedTarget", JS_DupValue(ctx, eff_related));
    }

    const type_js = jsNewString(ctx, "wheel");
    defer JS_FreeValue(ctx, type_js);
    const e_args: [2]JSValue = [type_js, init_obj];
    const ev = unsafe { JS_CallConstructor(ctx, ev_ctor, 2, @ptrCast(&e_args[0])) };
    if (jsIsException(ev)) {
        wtgClearExc(ctx);
        return true;
    }
    defer JS_FreeValue(ctx, ev);

    const d_args: [1]JSValue = [ev];
    const r = unsafe { JS_Call(ctx, disp, target, 1, @ptrCast(&d_args[0])) };
    if (jsIsException(r)) {
        wtgClearExc(ctx);
        return true;
    }
    const not_canceled = jsToBool(ctx, r);
    JS_FreeValue(ctx, r);
    const dp = wtgTdGetBoolProp(ctx, ev, "defaultPrevented");
    return not_canceled && !dp;
}

struct WtgSnapTrack {
    enabled: bool,
    nodes: [16]JSValue,
    len: usize,
}

pub fn wtgTdMakeSnapTrack(enabled: bool): WtgSnapTrack {
    return WtgSnapTrack{
        enabled: enabled,
        nodes: [
            jsNull(), jsNull(), jsNull(), jsNull(),
            jsNull(), jsNull(), jsNull(), jsNull(),
            jsNull(), jsNull(), jsNull(), jsNull(),
            jsNull(), jsNull(), jsNull(), jsNull(),
        ],
        len: 0,
    };
}

fn wtgTdRecordSnapSuppressed(ctx: *JSContext, el: JSValue, axis_bit: i32, track: *WtgSnapTrack) {
    const already = wtgTdGetBoolProp(ctx, el, "_suppressScrollSnap");
    if (!already) {
        unsafe { * = JS_SetPropertyStr(ctx, el, "_suppressScrollSnap", jsBool(true)); }
        if (track.len < 16) {
            track.nodes[track.len] = JS_DupValue(ctx, el);
            track.len += 1;
        }
    }
    const prev_axes = @as(i32, @intFromFloat(wtgTdGetNumProp(ctx, el, "__capsurfSnapAxes", 0.0)));
    const next_axes = prev_axes | axis_bit;
    unsafe { * = JS_SetPropertyStr(ctx, el, "__capsurfSnapAxes", jsInt(next_axes)); }
}

pub fn wtgTdReconcileSnapSuppressed(ctx: *JSContext, track: *WtgSnapTrack) {
    let i: usize = 0;
    while (i < track.len) : (i += 1) {
        const node = track.nodes[i];
        track.nodes[i] = jsNull();
        if (!wtgIsObj(node)) {
            JS_FreeValue(ctx, node);
            continue;
        }
        const axes = @as(i32, @intFromFloat(wtgTdGetNumProp(ctx, node, "__capsurfSnapAxes", 0.0)));
        unsafe { * = JS_SetPropertyStr(ctx, node, "_suppressScrollSnap", jsBool(false)); }
        const ss_atom = JS_NewAtom(ctx, "_suppressScrollSnap");
        * = JS_DeleteProperty(ctx, node, ss_atom, 0);
        JS_FreeAtom(ctx, ss_atom);
        const sa_atom = JS_NewAtom(ctx, "__capsurfSnapAxes");
        * = JS_DeleteProperty(ctx, node, sa_atom, 0);
        JS_FreeAtom(ctx, sa_atom);
        if ((axes & 1) != 0) {
            const cur_x = wtgTdGetNumProp(ctx, node, "scrollLeft", 0.0);
            unsafe { * = JS_SetPropertyStr(ctx, node, "scrollLeft", jsFloat(cur_x)); }
        }
        if ((axes & 2) != 0) {
            const cur_y = wtgTdGetNumProp(ctx, node, "scrollTop", 0.0);
            unsafe { * = JS_SetPropertyStr(ctx, node, "scrollTop", jsFloat(cur_y)); }
        }
        JS_FreeValue(ctx, node);
    }
    track.len = 0;
}

pub fn wtgTdPerformWheelScroll(
    ctx: *JSContext,
    alloc: std.mem.Allocator,
    win: JSValue,
    doc: JSValue,
    global: JSValue,
    target: JSValue,
    delta_x: f64,
    delta_y: f64,
    frame_els: []const JSValue,
    frame_wins: []const JSValue,
    frame_docs: []const JSValue,
) {
    let no_snap = wtgTdMakeSnapTrack(false);
    wtgTdPerformWheelScrollEx(ctx, alloc, win, doc, global, target, delta_x, delta_y, frame_els, frame_wins, frame_docs, &no_snap);
}

pub fn wtgTdPerformWheelScrollEx(
    ctx: *JSContext,
    alloc: std.mem.Allocator,
    win: JSValue,
    doc: JSValue,
    global: JSValue,
    target: JSValue,
    delta_x: f64,
    delta_y: f64,
    frame_els: []const JSValue,
    frame_wins: []const JSValue,
    frame_docs: []const JSValue,
    snap_track: *WtgSnapTrack,
) {
    if (delta_x == 0.0 && delta_y == 0.0) return;
    let rem_x = delta_x;
    let rem_y = delta_y;

    const doc_el = if (wtgIsObj(doc)) unsafe { JS_GetPropertyStr(ctx, doc, "documentElement") } else jsNull();
    const doc_body = if (wtgIsObj(doc)) unsafe { JS_GetPropertyStr(ctx, doc, "body") } else jsNull();
    defer JS_FreeValue(ctx, doc_el);
    defer JS_FreeValue(ctx, doc_body);

    let cur = JS_DupValue(ctx, target);
    let safety: i32 = 0;
    while (wtgIsObj(cur) && safety < 64) : (safety += 1) {
        if ((wtgIsObj(doc) && wtgSameObj(cur, doc)) ||
            (wtgIsObj(doc_el) && wtgSameObj(cur, doc_el)) ||
            (wtgIsObj(doc_body) && wtgSameObj(cur, doc_body)))
        {
            break;
        }
        const nt = wtgTdGetNumProp(ctx, cur, "nodeType", 0.0);
        if (nt == 1.0) {
            const cs = wtgTdGetComputedStyle(ctx, win, global, cur);
            defer JS_FreeValue(ctx, cs);

            let ox = wtgTdGetStyleProp(ctx, alloc, cs, "overflowX");
            if (ox.len == 0) {
                unsafe { alloc.free(ox); }
                ox = wtgTdGetStyleProp(ctx, alloc, cs, "overflow");
            }
            let oy = wtgTdGetStyleProp(ctx, alloc, cs, "overflowY");
            if (oy.len == 0) {
                unsafe { alloc.free(oy); }
                oy = wtgTdGetStyleProp(ctx, alloc, cs, "overflow");
            }

            if ((std.mem.eql(u8, ox, "auto") || std.mem.eql(u8, ox, "scroll")) && rem_x != 0.0) {
                const cw = wtgTdGetNumProp(ctx, cur, "clientWidth", 0.0);
                const sw = wtgTdGetNumProp(ctx, cur, "scrollWidth", 0.0);
                const cur_x = wtgTdGetNumProp(ctx, cur, "scrollLeft", 0.0);
                if (cw > 0.0 && sw > cw) {
                    const max_x = sw - cw;
                    const next_x = @min(max_x, @max(0.0, cur_x + rem_x));
                    if (next_x != cur_x) {
                        if (snap_track.enabled) {
                            wtgTdRecordSnapSuppressed(ctx, cur, 1, snap_track);
                        }
                        unsafe { * = JS_SetPropertyStr(ctx, cur, "scrollLeft", jsFloat(next_x)); }
                        const after_x = wtgTdGetNumProp(ctx, cur, "scrollLeft", cur_x);
                        rem_x -= (after_x - cur_x);
                    }
                }
            }
            if ((std.mem.eql(u8, oy, "auto") || std.mem.eql(u8, oy, "scroll")) && rem_y != 0.0) {
                const ch = wtgTdGetNumProp(ctx, cur, "clientHeight", 0.0);
                const sh = wtgTdGetNumProp(ctx, cur, "scrollHeight", 0.0);
                const cur_y = wtgTdGetNumProp(ctx, cur, "scrollTop", 0.0);
                if (ch > 0.0 && sh > ch) {
                    const max_y = sh - ch;
                    const next_y = @min(max_y, @max(0.0, cur_y + rem_y));
                    if (next_y != cur_y) {
                        if (snap_track.enabled) {
                            wtgTdRecordSnapSuppressed(ctx, cur, 2, snap_track);
                        }
                        unsafe { * = JS_SetPropertyStr(ctx, cur, "scrollTop", jsFloat(next_y)); }
                        const after_y = wtgTdGetNumProp(ctx, cur, "scrollTop", cur_y);
                        if (std.c.getenv("WPT_DEBUG_SCROLL") != null) {
                            const id_v = unsafe { JS_GetPropertyStr(ctx, cur, "id") };
                            let id_len: usize = 0;
                            const id_p = JS_ToCStringLen2(ctx, &id_len, id_v, 0);
                            const id_s = if (id_p != null) unsafe { id_p.?[0..id_len] } else "";
                            std.debug.print("[WPT_SCROLL] elem consume Y id={s} ch={d} sh={d} {d}->{d} rem_y={d}\n", .{ id_s, ch, sh, cur_y, after_y, rem_y - (after_y - cur_y) });
                            if (id_p != null) JS_FreeCString(ctx, id_p);
                            JS_FreeValue(ctx, id_v);
                        }
                        rem_y -= (after_y - cur_y);
                    }
                }
            }
            unsafe { alloc.free(ox); }
            unsafe { alloc.free(oy); }

            let obx = wtgTdGetStyleProp(ctx, alloc, cs, "overscrollBehaviorX");
            if (obx.len == 0) {
                unsafe { alloc.free(obx); }
                obx = wtgTdGetStyleProp(ctx, alloc, cs, "overscrollBehavior");
            }
            let oby = wtgTdGetStyleProp(ctx, alloc, cs, "overscrollBehaviorY");
            if (oby.len == 0) {
                unsafe { alloc.free(oby); }
                oby = wtgTdGetStyleProp(ctx, alloc, cs, "overscrollBehavior");
            }
            if (std.mem.eql(u8, obx, "contain") || std.mem.eql(u8, obx, "none")) rem_x = 0.0;
            if (std.mem.eql(u8, oby, "contain") || std.mem.eql(u8, oby, "none")) rem_y = 0.0;
            unsafe { alloc.free(obx); }
            unsafe { alloc.free(oby); }
            if (rem_x == 0.0 && rem_y == 0.0) break;
        }
        let nxt = unsafe { JS_GetPropertyStr(ctx, cur, "parentElement") };
        if (!wtgIsObj(nxt)) {
            JS_FreeValue(ctx, nxt);
            nxt = unsafe { JS_GetPropertyStr(ctx, cur, "parentNode") };
        }
        if (!wtgIsObj(nxt)) {
            JS_FreeValue(ctx, nxt);
            nxt = unsafe { JS_GetPropertyStr(ctx, cur, "host") };
        }
        JS_FreeValue(ctx, cur);
        cur = nxt;
    }
    JS_FreeValue(ctx, cur);

    if (rem_x != 0.0 || rem_y != 0.0) {
        let scrolled_root = false;
        const dbg_scroll = std.c.getenv("WPT_DEBUG_SCROLL") != null;
        if (wtgIsObj(win)) {
            const sb_fn = unsafe { JS_GetPropertyStr(ctx, win, "scrollBy") };
            defer JS_FreeValue(ctx, sb_fn);
            const is_sb_fn = JS_IsFunction(ctx, sb_fn);
            if (is_sb_fn) {
                const bx = wtgTdGetNumProp(ctx, win, "scrollX", 0.0);
                const by = wtgTdGetNumProp(ctx, win, "scrollY", 0.0);
                const s_args: [2]JSValue = [jsFloat(rem_x), jsFloat(rem_y)];
                const sr = unsafe { JS_Call(ctx, sb_fn, win, 2, @ptrCast(&s_args[0])) };
                let sb_exc = false;
                if (jsIsException(sr)) {
                    sb_exc = true;
                    if (dbg_scroll) {
                        const exc = JS_GetException(ctx);
                        let elen: usize = 0;
                        const ep = JS_ToCStringLen2(ctx, &elen, exc, 0);
                        const es = if (ep != null) unsafe { ep.?[0..elen] } else "<exc>";
                        std.debug.print("[WPT_SCROLL] win.scrollBy EXC: {s}\n", .{ es });
                        if (ep != null) JS_FreeCString(ctx, ep);
                        JS_FreeValue(ctx, exc);
                    } else {
                        wtgClearExc(ctx);
                    }
                } else {
                    JS_FreeValue(ctx, sr);
                }
                const ax = wtgTdGetNumProp(ctx, win, "scrollX", bx);
                const ay = wtgTdGetNumProp(ctx, win, "scrollY", by);
                if (dbg_scroll) {
                    const is_top = wtgSameObj(win, global);
                    std.debug.print("[WPT_SCROLL] win.scrollBy({d},{d}) is_top={} exc={} depth={d} ({d},{d})->({d},{d})\n", .{ rem_x, rem_y, is_top, sb_exc, frame_els.len, bx, by, ax, ay });
                }
                rem_x -= (ax - bx);
                rem_y -= (ay - by);
                scrolled_root = true;
            } else if (dbg_scroll) {
                std.debug.print("[WPT_SCROLL] win.scrollBy NOT function depth={d} rem=({d},{d})\n", .{ frame_els.len, rem_x, rem_y });
            }
        } else if (dbg_scroll) {
            std.debug.print("[WPT_SCROLL] win NOT obj depth={d} rem=({d},{d})\n", .{ frame_els.len, rem_x, rem_y });
        }
        if (!scrolled_root && wtgIsObj(doc)) {
            let se = unsafe { JS_GetPropertyStr(ctx, doc, "scrollingElement") };
            if (!wtgIsObj(se)) {
                JS_FreeValue(ctx, se);
                se = JS_DupValue(ctx, doc_el);
            }
            defer JS_FreeValue(ctx, se);
            if (wtgIsObj(se)) {
                if (rem_x != 0.0) {
                    const cur_x = wtgTdGetNumProp(ctx, se, "scrollLeft", 0.0);
                    unsafe { * = JS_SetPropertyStr(ctx, se, "scrollLeft", jsFloat(@max(0.0, cur_x + rem_x))); }
                    const after_x = wtgTdGetNumProp(ctx, se, "scrollLeft", cur_x);
                    rem_x -= (after_x - cur_x);
                }
                if (rem_y != 0.0) {
                    const cur_y = wtgTdGetNumProp(ctx, se, "scrollTop", 0.0);
                    unsafe { * = JS_SetPropertyStr(ctx, se, "scrollTop", jsFloat(@max(0.0, cur_y + rem_y))); }
                    const after_y = wtgTdGetNumProp(ctx, se, "scrollTop", cur_y);
                    rem_y -= (after_y - cur_y);
                }
            }
        }
        if ((rem_x != 0.0 || rem_y != 0.0) && frame_els.len > 0) {
            if (wtgIsObj(doc_el)) {
                const rcs = wtgTdGetComputedStyle(ctx, win, global, doc_el);
                defer JS_FreeValue(ctx, rcs);
                let robx = wtgTdGetStyleProp(ctx, alloc, rcs, "overscrollBehaviorX");
                if (robx.len == 0) {
                    unsafe { alloc.free(robx); }
                    robx = wtgTdGetStyleProp(ctx, alloc, rcs, "overscrollBehavior");
                }
                let roby = wtgTdGetStyleProp(ctx, alloc, rcs, "overscrollBehaviorY");
                if (roby.len == 0) {
                    unsafe { alloc.free(roby); }
                    roby = wtgTdGetStyleProp(ctx, alloc, rcs, "overscrollBehavior");
                }
                if (std.mem.eql(u8, robx, "contain") || std.mem.eql(u8, robx, "none")) rem_x = 0.0;
                if (std.mem.eql(u8, roby, "contain") || std.mem.eql(u8, roby, "none")) rem_y = 0.0;
                unsafe { alloc.free(robx); }
                unsafe { alloc.free(roby); }
            }
            if (rem_x != 0.0 || rem_y != 0.0) {
                const last_idx = frame_els.len - 1;
                const p_frame = frame_els[last_idx];
                const p_win = frame_wins[last_idx];
                const p_doc = frame_docs[last_idx];
                const p_target = unsafe { JS_GetPropertyStr(ctx, p_frame, "parentElement") };
                defer JS_FreeValue(ctx, p_target);
                if (wtgIsObj(p_target)) {
                    wtgTdPerformWheelScrollEx(
                        ctx,
                        alloc,
                        p_win,
                        p_doc,
                        global,
                        p_target,
                        rem_x,
                        rem_y,
                        frame_els[0..last_idx],
                        frame_wins[0..last_idx],
                        frame_docs[0..last_idx],
                        snap_track,
                    );
                }
            }
        }
    }
}

pub fn wtgTdIsTextEditable(ctx: *JSContext, alloc: std.mem.Allocator, el: JSValue): bool {
    if (!wtgIsObj(el)) return false;
    if (wtgTdGetBoolProp(ctx, el, "isContentEditable")) return true;
    const tn_v = unsafe { JS_GetPropertyStr(ctx, el, "tagName") };
    const tn = wtgToSlice(ctx, alloc, tn_v);
    JS_FreeValue(ctx, tn_v);
    defer unsafe { alloc.free(tn); }
    return std.ascii.eqlIgnoreCase(tn, "input") ||
        std.ascii.eqlIgnoreCase(tn, "textarea") ||
        std.ascii.eqlIgnoreCase(tn, "select");
}

pub fn wtgTdIsScrollableEl(ctx: *JSContext, el: JSValue): bool {
    if (!wtgIsObj(el)) return false;
    const cw = wtgTdGetNumProp(ctx, el, "clientWidth", 0.0);
    const sw = wtgTdGetNumProp(ctx, el, "scrollWidth", 0.0);
    const ch = wtgTdGetNumProp(ctx, el, "clientHeight", 0.0);
    const sh = wtgTdGetNumProp(ctx, el, "scrollHeight", 0.0);
    return (ch > 0.0 && sh > ch) || (cw > 0.0 && sw > cw);
}

pub fn wtgTdDispatchTouch(
    ctx: *JSContext,
    win: JSValue,
    global: JSValue,
    target: JSValue,
    ev_type: []const u8,
    cx: f64,
    cy: f64,
): bool {
    if (!wtgIsObj(target)) return true;
    const disp = unsafe { JS_GetPropertyStr(ctx, target, "dispatchEvent") };
    defer JS_FreeValue(ctx, disp);
    if (!JS_IsFunction(ctx, disp)) return true;

    let te_ctor = if (wtgIsObj(win)) unsafe { JS_GetPropertyStr(ctx, win, "TouchEvent") } else jsUndefined();
    if (!JS_IsFunction(ctx, te_ctor)) {
        JS_FreeValue(ctx, te_ctor);
        te_ctor = unsafe { JS_GetPropertyStr(ctx, global, "TouchEvent") };
    }
    defer JS_FreeValue(ctx, te_ctor);

    let t_ctor = if (wtgIsObj(win)) unsafe { JS_GetPropertyStr(ctx, win, "Touch") } else jsUndefined();
    if (!JS_IsFunction(ctx, t_ctor)) {
        JS_FreeValue(ctx, t_ctor);
        t_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Touch") };
    }
    defer JS_FreeValue(ctx, t_ctor);

    let ev = jsUndefined();
    if (JS_IsFunction(ctx, te_ctor) && JS_IsFunction(ctx, t_ctor)) {
        const t_init = JS_NewObject(ctx);
        defer JS_FreeValue(ctx, t_init);
        unsafe {
            * = JS_SetPropertyStr(ctx, t_init, "identifier", jsInt(0));
            * = JS_SetPropertyStr(ctx, t_init, "target", JS_DupValue(ctx, target));
            * = JS_SetPropertyStr(ctx, t_init, "clientX", jsFloat(cx));
            * = JS_SetPropertyStr(ctx, t_init, "clientY", jsFloat(cy));
            * = JS_SetPropertyStr(ctx, t_init, "screenX", jsFloat(cx));
            * = JS_SetPropertyStr(ctx, t_init, "screenY", jsFloat(cy));
            * = JS_SetPropertyStr(ctx, t_init, "pageX", jsFloat(cx));
            * = JS_SetPropertyStr(ctx, t_init, "pageY", jsFloat(cy));
        }
        const t_args: [1]JSValue = [t_init];
        const touch_obj = unsafe { JS_CallConstructor(ctx, t_ctor, 1, @ptrCast(&t_args[0])) };
        if (!jsIsException(touch_obj)) {
            const changed_arr = JS_NewArray(ctx);
            * = JS_SetPropertyUint32(ctx, changed_arr, 0, JS_DupValue(ctx, touch_obj));
            const is_end = std.mem.eql(u8, ev_type, "touchend") || std.mem.eql(u8, ev_type, "touchcancel");
            const active_arr = JS_NewArray(ctx);
            const target_arr = JS_NewArray(ctx);
            if (!is_end) {
                * = JS_SetPropertyUint32(ctx, active_arr, 0, JS_DupValue(ctx, touch_obj));
                * = JS_SetPropertyUint32(ctx, target_arr, 0, JS_DupValue(ctx, touch_obj));
            }
            JS_FreeValue(ctx, touch_obj);

            const init_obj = JS_NewObject(ctx);
            unsafe {
                * = JS_SetPropertyStr(ctx, init_obj, "bubbles", jsBool(true));
                * = JS_SetPropertyStr(ctx, init_obj, "cancelable", jsBool(true));
                * = JS_SetPropertyStr(ctx, init_obj, "composed", jsBool(true));
                * = JS_SetPropertyStr(ctx, init_obj, "touches", active_arr);
                * = JS_SetPropertyStr(ctx, init_obj, "targetTouches", target_arr);
                * = JS_SetPropertyStr(ctx, init_obj, "changedTouches", changed_arr);
            }
            const type_js = jsNewString(ctx, ev_type);
            const e_args: [2]JSValue = [type_js, init_obj];
            ev = unsafe { JS_CallConstructor(ctx, te_ctor, 2, @ptrCast(&e_args[0])) };
            JS_FreeValue(ctx, type_js);
            JS_FreeValue(ctx, init_obj);
            if (jsIsException(ev)) {
                wtgClearExc(ctx);
                ev = jsUndefined();
            }
        } else {
            wtgClearExc(ctx);
        }
    }

    if (jsIsUndefined(ev)) {
        let ev_ctor = if (wtgIsObj(win)) unsafe { JS_GetPropertyStr(ctx, win, "Event") } else jsUndefined();
        if (!JS_IsFunction(ctx, ev_ctor)) {
            JS_FreeValue(ctx, ev_ctor);
            ev_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Event") };
        }
        defer JS_FreeValue(ctx, ev_ctor);
        if (!JS_IsFunction(ctx, ev_ctor)) return true;

        const init_obj = JS_NewObject(ctx);
        defer JS_FreeValue(ctx, init_obj);
        unsafe {
            * = JS_SetPropertyStr(ctx, init_obj, "bubbles", jsBool(true));
            * = JS_SetPropertyStr(ctx, init_obj, "cancelable", jsBool(true));
            * = JS_SetPropertyStr(ctx, init_obj, "composed", jsBool(true));
        }
        const type_js = jsNewString(ctx, ev_type);
        defer JS_FreeValue(ctx, type_js);
        const e_args: [2]JSValue = [type_js, init_obj];
        ev = unsafe { JS_CallConstructor(ctx, ev_ctor, 2, @ptrCast(&e_args[0])) };
        if (jsIsException(ev)) {
            wtgClearExc(ctx);
            return true;
        }
    }
    defer JS_FreeValue(ctx, ev);

    const d_args: [1]JSValue = [ev];
    const r = unsafe { JS_Call(ctx, disp, target, 1, @ptrCast(&d_args[0])) };
    if (jsIsException(r)) {
        wtgClearExc(ctx);
        return true;
    }
    const not_canceled = jsToBool(ctx, r);
    JS_FreeValue(ctx, r);
    const dp = wtgTdGetBoolProp(ctx, ev, "defaultPrevented");
    return not_canceled && !dp;
}

pub fn wtgTdFindScrollbarTarget(ctx: *JSContext, doc: JSValue, x: f64, y: f64): JSValue {
    let cur_doc = JS_DupValue(ctx, doc);
    defer JS_FreeValue(ctx, cur_doc);
    let cx = x;
    let cy = y;
    let hit = wtgTdHitTest(ctx, cur_doc, cx, cy);
    let depth: u32 = 0;
    while (wtgIsObj(hit) && depth < 8) {
        let cdoc = unsafe { JS_GetPropertyStr(ctx, hit, "contentDocument") };
        if (!wtgIsObj(cdoc)) {
            JS_FreeValue(ctx, cdoc);
            cdoc = unsafe { JS_GetPropertyStr(ctx, hit, "_contentDocument") };
        }
        if (!wtgIsObj(cdoc) || wtgSameObj(cdoc, cur_doc)) {
            JS_FreeValue(ctx, cdoc);
            break;
        }
        let fl: f64 = 0.0;
        let ft: f64 = 0.0;
        const fgbcr = unsafe { JS_GetPropertyStr(ctx, hit, "getBoundingClientRect") };
        if (JS_IsFunction(ctx, fgbcr)) {
            let no_args: [1]JSValue = [jsUndefined()];
            const frect = unsafe { JS_Call(ctx, fgbcr, hit, 0, @ptrCast(&no_args[0])) };
            if (!jsIsException(frect) && wtgIsObj(frect)) {
                fl = wtgTdGetNumProp(ctx, frect, "left", 0.0);
                ft = wtgTdGetNumProp(ctx, frect, "top", 0.0);
            } else {
                wtgClearExc(ctx);
            }
            JS_FreeValue(ctx, frect);
        }
        JS_FreeValue(ctx, fgbcr);
        cx -= fl;
        cy -= ft;
        JS_FreeValue(ctx, cur_doc);
        cur_doc = cdoc;
        depth += 1;
        JS_FreeValue(ctx, hit);
        hit = wtgTdHitTest(ctx, cur_doc, cx, cy);
        // Guard against iframe elementFromPoint leaking hits from the parent document
        if (wtgIsObj(hit)) {
            const h_od = unsafe { JS_GetPropertyStr(ctx, hit, "ownerDocument") };
            const wrong_doc = wtgIsObj(h_od) && !wtgSameObj(h_od, cur_doc);
            JS_FreeValue(ctx, h_od);
            if (wrong_doc) {
                JS_FreeValue(ctx, hit);
                let fb = unsafe { JS_GetPropertyStr(ctx, cur_doc, "body") };
                if (!wtgIsObj(fb)) {
                    JS_FreeValue(ctx, fb);
                    fb = unsafe { JS_GetPropertyStr(ctx, cur_doc, "documentElement") };
                }
                hit = fb;
                break;
            }
        }
    }

    let cur = hit;
    let steps: u32 = 0;
    while (wtgIsObj(cur) && steps < 8) : (steps += 1) {
        const ow = wtgTdGetNumProp(ctx, cur, "offsetWidth", 0.0);
        const cw = wtgTdGetNumProp(ctx, cur, "clientWidth", 0.0);
        const ch = wtgTdGetNumProp(ctx, cur, "clientHeight", 0.0);
        const sh = wtgTdGetNumProp(ctx, cur, "scrollHeight", 0.0);
        if (ow > cw && ch > 0.0 && sh > ch) {
            const gbcr = unsafe { JS_GetPropertyStr(ctx, cur, "getBoundingClientRect") };
            let on_sb = false;
            if (JS_IsFunction(ctx, gbcr)) {
                let no_args: [1]JSValue = [jsUndefined()];
                const rect = unsafe { JS_Call(ctx, gbcr, cur, 0, @ptrCast(&no_args[0])) };
                if (!jsIsException(rect) && wtgIsObj(rect)) {
                    const rl = wtgTdGetNumProp(ctx, rect, "left", 0.0);
                    const rt = wtgTdGetNumProp(ctx, rect, "top", 0.0);
                    const rr = wtgTdGetNumProp(ctx, rect, "right", 0.0);
                    const rb = wtgTdGetNumProp(ctx, rect, "bottom", 0.0);
                    if (cx >= rl + cw - 1.0 && cx <= rr + 1.0 && cy >= rt - 1.0 && cy <= rb + 1.0) {
                        on_sb = true;
                    }
                } else {
                    wtgClearExc(ctx);
                }
                JS_FreeValue(ctx, rect);
            }
            JS_FreeValue(ctx, gbcr);
            if (on_sb) return cur;
        }
        const pe = unsafe { JS_GetPropertyStr(ctx, cur, "parentElement") };
        JS_FreeValue(ctx, cur);
        cur = pe;
    }
    JS_FreeValue(ctx, cur);
    if (depth > 0 && wtgIsObj(cur_doc)) {
        const qsa = unsafe { JS_GetPropertyStr(ctx, cur_doc, "querySelectorAll") };
        defer JS_FreeValue(ctx, qsa);
        if (JS_IsFunction(ctx, qsa)) {
            const sel_js = jsNewString(ctx, "*");
            defer JS_FreeValue(ctx, sel_js);
            const qargs: [1]JSValue = [sel_js];
            const list = unsafe { JS_Call(ctx, qsa, cur_doc, 1, @ptrCast(&qargs[0])) };
            if (!jsIsException(list) && wtgIsObj(list)) {
                const llen = wtgTdArrLen(ctx, list);
                let li = llen;
                while (li > 0) {
                    li -= 1;
                    const cand = JS_GetPropertyUint32(ctx, list, li);
                    if (!wtgIsObj(cand)) {
                        JS_FreeValue(ctx, cand);
                        continue;
                    }
                    const ow = wtgTdGetNumProp(ctx, cand, "offsetWidth", 0.0);
                    const cw = wtgTdGetNumProp(ctx, cand, "clientWidth", 0.0);
                    const ch = wtgTdGetNumProp(ctx, cand, "clientHeight", 0.0);
                    const sh = wtgTdGetNumProp(ctx, cand, "scrollHeight", 0.0);
                    if (ow > cw && ch > 0.0 && sh > ch) {
                        const gbcr = unsafe { JS_GetPropertyStr(ctx, cand, "getBoundingClientRect") };
                        let on_sb = false;
                        if (JS_IsFunction(ctx, gbcr)) {
                            let no_args: [1]JSValue = [jsUndefined()];
                            const rect = unsafe { JS_Call(ctx, gbcr, cand, 0, @ptrCast(&no_args[0])) };
                            if (!jsIsException(rect) && wtgIsObj(rect)) {
                                const rl = wtgTdGetNumProp(ctx, rect, "left", 0.0);
                                const rt = wtgTdGetNumProp(ctx, rect, "top", 0.0);
                                const rr = wtgTdGetNumProp(ctx, rect, "right", 0.0);
                                const rb = wtgTdGetNumProp(ctx, rect, "bottom", 0.0);
                                if (cx >= rl + cw - 1.0 && cx <= rr + 1.0 && cy >= rt - 1.0 && cy <= rb + 1.0) {
                                    on_sb = true;
                                }
                            } else {
                                wtgClearExc(ctx);
                            }
                            JS_FreeValue(ctx, rect);
                        }
                        JS_FreeValue(ctx, gbcr);
                        if (on_sb) {
                            JS_FreeValue(ctx, list);
                            return cand;
                        }
                    }
                    JS_FreeValue(ctx, cand);
                }
                JS_FreeValue(ctx, list);
            } else {
                if (jsIsException(list)) wtgClearExc(ctx) else JS_FreeValue(ctx, list);
            }
        }
    }
    return jsNull();
}

pub fn wtgTdIsScrollKey(val_s: []const u8): bool {
    return std.mem.eql(u8, val_s, "\xee\x80\x8f") ||
        std.mem.eql(u8, val_s, "\xee\x80\x8e") ||
        std.mem.eql(u8, val_s, "\xee\x80\x95") ||
        std.mem.eql(u8, val_s, "\xee\x80\x93") ||
        std.mem.eql(u8, val_s, "\xee\x80\x94") ||
        std.mem.eql(u8, val_s, "\xee\x80\x92") ||
        std.mem.eql(u8, val_s, "PageDown") ||
        std.mem.eql(u8, val_s, "PageUp") ||
        std.mem.eql(u8, val_s, "ArrowDown") ||
        std.mem.eql(u8, val_s, "ArrowUp") ||
        std.mem.eql(u8, val_s, "ArrowRight") ||
        std.mem.eql(u8, val_s, "ArrowLeft");
}

pub fn wtgTdScrollForKey(
    ctx: *JSContext,
    alloc: std.mem.Allocator,
    win: JSValue,
    doc: JSValue,
    global: JSValue,
    target: JSValue,
    key_name: []const u8,
) {
    if (!wtgIsObj(target) || wtgTdIsTextEditable(ctx, alloc, target)) return;
    let dx: f64 = 0.0;
    let dy: f64 = 0.0;
    if (std.mem.eql(u8, key_name, "PageDown")) {
        const ch = wtgTdGetNumProp(ctx, target, "clientHeight", 200.0);
        dy = if (ch > 0.0) ch else 200.0;
    } else if (std.mem.eql(u8, key_name, "PageUp")) {
        const ch = wtgTdGetNumProp(ctx, target, "clientHeight", 200.0);
        dy = -(if (ch > 0.0) ch else 200.0);
    } else if (std.mem.eql(u8, key_name, "ArrowDown")) {
        dy = 40.0;
    } else if (std.mem.eql(u8, key_name, "ArrowUp")) {
        dy = -40.0;
    } else if (std.mem.eql(u8, key_name, "ArrowRight")) {
        dx = 40.0;
    } else if (std.mem.eql(u8, key_name, "ArrowLeft")) {
        dx = -40.0;
    } else {
        return;
    }
    let empty_f: [0]JSValue = [];
    wtgTdPerformWheelScroll(ctx, alloc, win, doc, global, target, dx, dy, empty_f[0..0], empty_f[0..0], empty_f[0..0]);
}

fn wtgTdIsModifierKeyVal(val_s: []const u8): bool {
    return std.mem.eql(u8, val_s, "\xee\x80\x88") ||
        std.mem.eql(u8, val_s, "\xee\x81\x90") ||
        std.mem.eql(u8, val_s, "Shift") ||
        std.mem.eql(u8, val_s, "\xee\x80\x89") ||
        std.mem.eql(u8, val_s, "\xee\x81\x91") ||
        std.mem.eql(u8, val_s, "Control") ||
        std.mem.eql(u8, val_s, "\xee\x80\x8a") ||
        std.mem.eql(u8, val_s, "\xee\x81\x92") ||
        std.mem.eql(u8, val_s, "Alt") ||
        std.mem.eql(u8, val_s, "\xee\x80\xbd") ||
        std.mem.eql(u8, val_s, "\xee\x81\x93") ||
        std.mem.eql(u8, val_s, "Meta");
}

pub fn wtgTdShouldHandleLocally(ctx: *JSContext, alloc: std.mem.Allocator, doc: JSValue, global: JSValue, actions_arr: JSValue): bool {
    if (!wtgIsObj(actions_arr)) return false;
    const num_sources = wtgTdArrLen(ctx, actions_arr);
    let has_pointer_src = false;
    let has_pointer_move = false;
    let has_pointer_down = false;
    let has_pointer_up = false;
    let has_mod_key = false;
    let si: u32 = 0;
    while (si < num_sources) : (si += 1) {
        const src = JS_GetPropertyUint32(ctx, actions_arr, si);
        defer JS_FreeValue(ctx, src);
        if (!wtgIsObj(src)) continue;
        const stype_v = unsafe { JS_GetPropertyStr(ctx, src, "type") };
        const stype = wtgToSlice(ctx, alloc, stype_v);
        JS_FreeValue(ctx, stype_v);
        defer unsafe { alloc.free(stype); }

        if (std.mem.eql(u8, stype, "wheel")) return true;
        if (std.mem.eql(u8, stype, "pointer")) {
            has_pointer_src = true;
            const params = unsafe { JS_GetPropertyStr(ctx, src, "parameters") };
            if (wtgIsObj(params)) {
                const pt_v = unsafe { JS_GetPropertyStr(ctx, params, "pointerType") };
                const pt = wtgToSlice(ctx, alloc, pt_v);
                JS_FreeValue(ctx, pt_v);
                const is_touch = std.mem.eql(u8, pt, "touch");
                unsafe { alloc.free(pt); }
                JS_FreeValue(ctx, params);
                if (is_touch) return true;
            } else {
                JS_FreeValue(ctx, params);
            }
            const sub = unsafe { JS_GetPropertyStr(ctx, src, "actions") };
            defer JS_FreeValue(ctx, sub);
            const slen = wtgTdArrLen(ctx, sub);
            let ai: u32 = 0;
            while (ai < slen) : (ai += 1) {
                const act = JS_GetPropertyUint32(ctx, sub, ai);
                defer JS_FreeValue(ctx, act);
                if (!wtgIsObj(act)) continue;
                const at_v = unsafe { JS_GetPropertyStr(ctx, act, "type") };
                const at = wtgToSlice(ctx, alloc, at_v);
                JS_FreeValue(ctx, at_v);
                const is_pm = std.mem.eql(u8, at, "pointerMove");
                const is_pd = std.mem.eql(u8, at, "pointerDown");
                const is_pu = std.mem.eql(u8, at, "pointerUp");
                unsafe { alloc.free(at); }
                if (is_pm) has_pointer_move = true;
                if (is_pd) has_pointer_down = true;
                if (is_pu) has_pointer_up = true;
                if (is_pd || is_pu) {
                    const btn = @as(i32, @intFromFloat(wtgTdGetNumProp(ctx, act, "button", 0.0)));
                    if (btn != 0) return true;
                }
                if (is_pm) {
                    const orig = unsafe { JS_GetPropertyStr(ctx, act, "origin") };
                    defer JS_FreeValue(ctx, orig);
                    if (wtgIsObj(orig)) {
                        if (wtgTdIsIframeWithDoc(ctx, orig) || wtgTdHasShadowRoot(ctx, orig)) return true;
                        if (wtgTdTagIs(ctx, orig, "IMG") && wtgTdHasAttr(ctx, orig, "usemap")) return true;
                        const drg = wtgTdFindDraggableAncestorEx(ctx, alloc, orig, true);
                        const is_drg = wtgIsObj(drg);
                        JS_FreeValue(ctx, drg);
                        if (is_drg) return true;
                    } else {
                        const mx = wtgTdGetNumProp(ctx, act, "x", 0.0);
                        const my = wtgTdGetNumProp(ctx, act, "y", 0.0);
                        const sb = wtgTdFindScrollbarTarget(ctx, doc, mx, my);
                        const has_sb = wtgIsObj(sb);
                        JS_FreeValue(ctx, sb);
                        if (has_sb) return true;
                        const hit = wtgTdHitTest(ctx, doc, mx, my);
                        defer JS_FreeValue(ctx, hit);
                        if (wtgIsObj(hit)) {
                            if (wtgTdHasShadowRoot(ctx, hit) || wtgTdIsIframeWithDoc(ctx, hit)) return true;
                            if (wtgTdTagIs(ctx, hit, "IMG") && wtgTdHasAttr(ctx, hit, "usemap")) return true;
                        }
                    }
                }
            }
        } else if (std.mem.eql(u8, stype, "key")) {
            const sub = unsafe { JS_GetPropertyStr(ctx, src, "actions") };
            defer JS_FreeValue(ctx, sub);
            const slen = wtgTdArrLen(ctx, sub);
            let has_scroll_key = false;
            let ai: u32 = 0;
            while (ai < slen) : (ai += 1) {
                const act = JS_GetPropertyUint32(ctx, sub, ai);
                defer JS_FreeValue(ctx, act);
                if (!wtgIsObj(act)) continue;
                const at_v = unsafe { JS_GetPropertyStr(ctx, act, "type") };
                const at = wtgToSlice(ctx, alloc, at_v);
                JS_FreeValue(ctx, at_v);
                const is_kd = std.mem.eql(u8, at, "keyDown");
                const is_ku = std.mem.eql(u8, at, "keyUp");
                unsafe { alloc.free(at); }
                if (is_kd || is_ku) {
                    const kv = unsafe { JS_GetPropertyStr(ctx, act, "value") };
                    const ks = wtgToSlice(ctx, alloc, kv);
                    JS_FreeValue(ctx, kv);
                    if (is_kd && wtgTdIsScrollKey(ks)) has_scroll_key = true;
                    if (wtgTdIsModifierKeyVal(ks)) has_mod_key = true;
                    unsafe { alloc.free(ks); }
                }
            }
            if (has_scroll_key) {
                let ae = unsafe { JS_GetPropertyStr(ctx, doc, "activeElement") };
                let fdepth: u32 = 0;
                while (wtgIsObj(ae) && fdepth < 8) : (fdepth += 1) {
                    if (!wtgTdTagIs(ctx, ae, "IFRAME")) break;
                    let cdoc = unsafe { JS_GetPropertyStr(ctx, ae, "_contentDocument") };
                    if (!wtgIsObj(cdoc)) {
                        JS_FreeValue(ctx, cdoc);
                        cdoc = unsafe { JS_GetPropertyStr(ctx, ae, "contentDocument") };
                    }
                    if (!wtgIsObj(cdoc) || wtgSameObj(cdoc, doc)) {
                        JS_FreeValue(ctx, cdoc);
                        break;
                    }
                    const inner_ae = unsafe { JS_GetPropertyStr(ctx, cdoc, "activeElement") };
                    JS_FreeValue(ctx, cdoc);
                    if (!wtgIsObj(inner_ae)) {
                        JS_FreeValue(ctx, inner_ae);
                        break;
                    }
                    JS_FreeValue(ctx, ae);
                    ae = inner_ae;
                }
                defer JS_FreeValue(ctx, ae);
                if (wtgIsObj(ae) && !wtgTdIsTextEditable(ctx, alloc, ae) && wtgTdIsScrollableEl(ctx, ae)) {
                    return true;
                }
            }
        }
    }
    if (has_pointer_move && !has_pointer_down && !has_pointer_up) return true;
    if (has_mod_key && !has_pointer_down) {
        if (has_pointer_src) return true;
        const st = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_td_state") };
        defer JS_FreeValue(ctx, st);
        if (wtgIsObj(st) && wtgTdGetBoolProp(ctx, st, "hasPointer")) return true;
    }
    return false;
}

pub fn wtgResetStickyScrollIfNeeded(ctx: *JSContext, alloc: std.mem.Allocator, global: JSValue, el: JSValue) {
    if (!wtgIsObj(el)) return;
    let edoc = unsafe { JS_GetPropertyStr(ctx, el, "ownerDocument") };
    if (!wtgIsObj(edoc)) {
        JS_FreeValue(ctx, edoc);
        edoc = unsafe { JS_GetPropertyStr(ctx, global, "document") };
    }
    defer JS_FreeValue(ctx, edoc);
    let ewin = if (wtgIsObj(edoc)) unsafe { JS_GetPropertyStr(ctx, edoc, "defaultView") } else jsNull();
    if (!wtgIsObj(ewin)) {
        JS_FreeValue(ctx, ewin);
        ewin = unsafe { JS_GetPropertyStr(ctx, global, "window") };
    }
    defer JS_FreeValue(ctx, ewin);

    const cs = wtgTdGetComputedStyle(ctx, ewin, global, el);
    defer JS_FreeValue(ctx, cs);
    if (!wtgIsObj(cs)) return;
    const pos = wtgTdGetStyleProp(ctx, alloc, cs, "position");
    defer unsafe { alloc.free(pos); }
    if (!std.ascii.eqlIgnoreCase(pos, "sticky")) return;

    const top_s = wtgTdGetStyleProp(ctx, alloc, cs, "top");
    defer unsafe { alloc.free(top_s); }
    const left_s = wtgTdGetStyleProp(ctx, alloc, cs, "left");
    defer unsafe { alloc.free(left_s); }
    const has_top = (top_s.len > 0 && !std.ascii.eqlIgnoreCase(top_s, "auto"));
    const has_left = (left_s.len > 0 && !std.ascii.eqlIgnoreCase(left_s, "auto"));
    if (!has_top && !has_left) return;

    const doc_el = if (wtgIsObj(edoc)) unsafe { JS_GetPropertyStr(ctx, edoc, "documentElement") } else jsNull();
    defer JS_FreeValue(ctx, doc_el);
    const body = if (wtgIsObj(edoc)) unsafe { JS_GetPropertyStr(ctx, edoc, "body") } else jsNull();
    defer JS_FreeValue(ctx, body);

    let cur = unsafe { JS_GetPropertyStr(ctx, el, "parentElement") };
    let depth: usize = 0;
    while (wtgIsObj(cur) && depth < 128) : (depth += 1) {
        const is_root = (wtgIsObj(doc_el) && wtgSameObj(cur, doc_el)) || (wtgIsObj(body) && wtgSameObj(cur, body));
        if (is_root) {
            const sy = wtgTdGetNumProp(ctx, ewin, "scrollY", 0.0);
            const sx = wtgTdGetNumProp(ctx, ewin, "scrollX", 0.0);
            const target_y: f64 = if (has_top && sy > 0.0) 0.0 else sy;
            const target_x: f64 = if (has_left && sx > 0.0) 0.0 else sx;
            if (target_y != sy || target_x != sx) {
                const sto = unsafe { JS_GetPropertyStr(ctx, ewin, "scrollTo") };
                if (JS_IsFunction(ctx, sto)) {
                    const sargs: [2]JSValue = [jsFloat(target_x), jsFloat(target_y)];
                    const sr = unsafe { JS_Call(ctx, sto, ewin, 2, @ptrCast(&sargs[0])) };
                    if (jsIsException(sr)) wtgClearExc(ctx) else JS_FreeValue(ctx, sr);
                }
                JS_FreeValue(ctx, sto);
            }
            JS_FreeValue(ctx, cur);
            return;
        }
        const pcs = wtgTdGetComputedStyle(ctx, ewin, global, cur);
        if (wtgIsObj(pcs)) {
            const oy = wtgTdGetStyleProp(ctx, alloc, pcs, "overflowY");
            const ox = wtgTdGetStyleProp(ctx, alloc, pcs, "overflowX");
            JS_FreeValue(ctx, pcs);
            const scrolls_y = has_top && (std.ascii.eqlIgnoreCase(oy, "auto") || std.ascii.eqlIgnoreCase(oy, "scroll") || std.ascii.eqlIgnoreCase(oy, "hidden"));
            const scrolls_x = has_left && (std.ascii.eqlIgnoreCase(ox, "auto") || std.ascii.eqlIgnoreCase(ox, "scroll") || std.ascii.eqlIgnoreCase(ox, "hidden"));
            unsafe { alloc.free(oy); }
            unsafe { alloc.free(ox); }
            if (scrolls_y || scrolls_x) {
                if (scrolls_y && wtgTdGetNumProp(ctx, cur, "scrollTop", 0.0) > 0.0) {
                    unsafe { * = JS_SetPropertyStr(ctx, cur, "scrollTop", jsInt(0)); }
                }
                if (scrolls_x && wtgTdGetNumProp(ctx, cur, "scrollLeft", 0.0) > 0.0) {
                    unsafe { * = JS_SetPropertyStr(ctx, cur, "scrollLeft", jsInt(0)); }
                }
                JS_FreeValue(ctx, cur);
                return;
            }
        } else {
            JS_FreeValue(ctx, pcs);
        }
        const next_p = unsafe { JS_GetPropertyStr(ctx, cur, "parentElement") };
        JS_FreeValue(ctx, cur);
        cur = next_p;
    }
    JS_FreeValue(ctx, cur);
}

