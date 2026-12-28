// src/js/impl/wtg/wtg_test_driver_b.cp
// Split module from window_tail_globals_impl.cp

import {
    JSContext,
    JSValue,
    JS_TAG_STRING,
    JS_GetGlobalObject,
    JS_GetPropertyStr,
    JS_SetPropertyStr,
    JS_GetPropertyUint32,
    JS_DefinePropertyGetSet,
    JS_NewAtom,
    JS_FreeAtom,
    JS_NewObject,
    JS_NewCFunction2,
    JS_NewCFunctionData2,
    JS_CFUNC_generic,
    JS_Call,
    JS_CallConstructor,
    JS_ToCStringLen2,
    JS_FreeCString,
    JS_ToInt32,
    JS_FreeValue,
    JS_DupValue,
    JS_IsFunction,
    JS_Eval,
    JS_PROP_ENUMERABLE,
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
import { OwnedBytes, ManagedVec } from "cap:col";
import {
    wtgClearExc,
    wtgCvTrimAscii,
    wtgGetArg,
    wtgGetOwnPropDesc,
    wtgIsObj,
    wtgPromiseResolve,
    wtgSameObj,
    wtgTdDispatchInputEv,
    wtgTdGetBoolProp,
    wtgTdGetNumProp,
    wtgTdInsertTextIntoFormEl,
    wtgTdIsContentEditableEl,
    wtgTdTagIs,
    wtgToSlice,
} from "./wtg_common.cp";
import { wtgGetBidiLogState } from "./wtg_console_intl_notif.cp";
import {
    wtgResetStickyScrollIfNeeded,
    wtgTdArrLen,
    wtgTdButtonBit,
    wtgTdChainContains,
    wtgTdClick,
    wtgTdCollectAncestors,
    wtgTdCreateDataTransfer,
    wtgTdDispatchDragEvent,
    wtgTdDispatchMouse,
    wtgTdDispatchTouch,
    wtgTdDispatchWheel,
    wtgTdFindDraggableAncestor,
    wtgTdFindFocusableAncestor,
    wtgTdFindScrollbarTarget,
    wtgTdFreeChain,
    wtgTdGetComputedStyle,
    wtgTdGetOrCreateState,
    wtgTdGetStyleProp,
    wtgTdHandleDatalistOptionClick,
    wtgTdHitTest,
    wtgTdHitTestDeep,
    wtgTdInstallRafHoverHook,
    wtgTdIsConnected,
    wtgTdIsIframeWithDoc,
    wtgTdIsScrollKey,
    wtgTdIsScrollableEl,
    wtgTdIsTextEditable,
    wtgTdIsWheelTargetValid,
    wtgTdMakeSnapTrack,
    wtgTdPerformWheelScroll,
    wtgTdPerformWheelScrollEx,
    wtgTdReconcileSnapSuppressed,
    wtgTdSameVal,
    wtgTdScrollForKey,
    wtgTdShouldHandleLocally,
    wtgTdSyncHoverAtCurPos,
    wtgTdUpdateHover,
} from "./wtg_test_driver_a.cp";

fn wtgTdSelCollapse(ctx: *JSContext, sel: JSValue, node: JSValue, offset: i32) {
    const col_fn = unsafe { JS_GetPropertyStr(ctx, sel, "collapse") };
    defer JS_FreeValue(ctx, col_fn);
    if (JS_IsFunction(ctx, col_fn)) {
        const cargs: [2]JSValue = [node, jsInt(offset)];
        const cr = unsafe { JS_Call(ctx, col_fn, sel, 2, @ptrCast(&cargs[0])) };
        if (jsIsException(cr)) wtgClearExc(ctx) else JS_FreeValue(ctx, cr);
    }
}

fn wtgTdCollectTextNodes(ctx: *JSContext, alloc: std.mem.Allocator, root: JSValue, out: *ManagedVec<JSValue>, depth: u32) {
    if (!wtgIsObj(root) || depth > 32) return;
    if (@as(i32, @intFromFloat(wtgTdGetNumProp(ctx, root, "nodeType", 0.0))) == 3) {
        out.push(JS_DupValue(ctx, root)) catch return;
        return;
    }
    const kids = unsafe { JS_GetPropertyStr(ctx, root, "childNodes") };
    defer JS_FreeValue(ctx, kids);
    const klen = wtgTdArrLen(ctx, kids);
    let i: u32 = 0;
    while (i < klen) : (i += 1) {
        const child = JS_GetPropertyUint32(ctx, kids, i);
        wtgTdCollectTextNodes(ctx, alloc, child, out, depth + 1);
        JS_FreeValue(ctx, child);
    }
}

fn wtgTdCEHasVisibleContent(ctx: *JSContext, alloc: std.mem.Allocator, node: JSValue, depth: u32): bool {
    if (depth > 32 || !wtgIsObj(node)) return false;
    const clist = unsafe { JS_GetPropertyStr(ctx, node, "childNodes") };
    if (!wtgIsObj(clist)) {
        JS_FreeValue(ctx, clist);
        return false;
    }
    defer JS_FreeValue(ctx, clist);
    const clen = wtgTdArrLen(ctx, clist);
    let i: u32 = 0;
    while (i < clen) : (i += 1) {
        const ch = JS_GetPropertyUint32(ctx, clist, i);
        const nt = @as(i32, @intFromFloat(wtgTdGetNumProp(ctx, ch, "nodeType", 0.0)));
        if (nt == 3) {
            const dv = unsafe { JS_GetPropertyStr(ctx, ch, "data") };
            const td = wtgToSlice(ctx, alloc, dv);
            JS_FreeValue(ctx, dv);
            const non_empty = td.len > 0;
            unsafe { alloc.free(td); }
            if (non_empty) {
                JS_FreeValue(ctx, ch);
                return true;
            }
        } else if (nt == 1) {
            const is_void_vis = wtgTdTagIs(ctx, ch, "BR") || wtgTdTagIs(ctx, ch, "IMG") || wtgTdTagIs(ctx, ch, "HR") ||
                wtgTdTagIs(ctx, ch, "INPUT") || wtgTdTagIs(ctx, ch, "TEXTAREA") || wtgTdTagIs(ctx, ch, "SELECT") ||
                wtgTdTagIs(ctx, ch, "VIDEO") || wtgTdTagIs(ctx, ch, "AUDIO") || wtgTdTagIs(ctx, ch, "CANVAS") ||
                wtgTdTagIs(ctx, ch, "SVG") || wtgTdTagIs(ctx, ch, "IFRAME");
            if (is_void_vis || wtgTdCEHasVisibleContent(ctx, alloc, ch, depth + 1)) {
                JS_FreeValue(ctx, ch);
                return true;
            }
        }
        JS_FreeValue(ctx, ch);
    }
    return false;
}

fn wtgTdCENormalizeEmptyHost(ctx: *JSContext, doc: JSValue, alloc: std.mem.Allocator, host: JSValue, sel: JSValue) {
    if (!wtgIsObj(host) || !wtgIsObj(doc)) return;
    if (wtgTdCEHasVisibleContent(ctx, alloc, host, 0)) return;
    unsafe { * = JS_SetPropertyStr(ctx, host, "textContent", jsNewString(ctx, "")); }
    const ce_fn = unsafe { JS_GetPropertyStr(ctx, doc, "createElement") };
    defer JS_FreeValue(ctx, ce_fn);
    if (JS_IsFunction(ctx, ce_fn)) {
        const br_s = jsNewString(ctx, "br");
        defer JS_FreeValue(ctx, br_s);
        const cargs: [1]JSValue = [br_s];
        const br_el = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&cargs[0])) };
        if (!jsIsException(br_el) && wtgIsObj(br_el)) {
            const ac_fn = unsafe { JS_GetPropertyStr(ctx, host, "appendChild") };
            if (JS_IsFunction(ctx, ac_fn)) {
                const aargs: [1]JSValue = [br_el];
                const ar = unsafe { JS_Call(ctx, ac_fn, host, 1, @ptrCast(&aargs[0])) };
                if (jsIsException(ar)) wtgClearExc(ctx) else JS_FreeValue(ctx, ar);
            }
            JS_FreeValue(ctx, ac_fn);
            JS_FreeValue(ctx, br_el);
        } else if (jsIsException(br_el)) {
            wtgClearExc(ctx);
        } else {
            JS_FreeValue(ctx, br_el);
        }
    }
    if (wtgIsObj(sel)) wtgTdSelCollapse(ctx, sel, host, 0);
}

fn wtgTdUtf16ToByte(bytes: []const u8, target_u16: usize): usize {
    let bidx: usize = 0;
    let u16_pos: usize = 0;
    while (bidx < bytes.len && u16_pos < target_u16) {
        const b0 = bytes[bidx];
        const step: usize = if (b0 < 0x80) 1 else if ((b0 & 0xE0) == 0xC0 && bidx + 1 < bytes.len) 2 else if ((b0 & 0xF0) == 0xE0 && bidx + 2 < bytes.len) 3 else if ((b0 & 0xF8) == 0xF0 && bidx + 3 < bytes.len) 4 else 1;
        const u_step: usize = if (step == 4) 2 else 1;
        bidx += step;
        u16_pos += u_step;
    }
    return bidx;
}

fn wtgTdByteToUtf16(bytes: []const u8, target_byte: usize): usize {
    let bidx: usize = 0;
    let u16_pos: usize = 0;
    const lim = if (target_byte < bytes.len) target_byte else bytes.len;
    while (bidx < lim) {
        const b0 = bytes[bidx];
        const step: usize = if (b0 < 0x80) 1 else if ((b0 & 0xE0) == 0xC0 && bidx + 1 < bytes.len) 2 else if ((b0 & 0xF0) == 0xE0 && bidx + 2 < bytes.len) 3 else if ((b0 & 0xF8) == 0xF0 && bidx + 3 < bytes.len) 4 else 1;
        const u_step: usize = if (step == 4) 2 else 1;
        bidx += step;
        u16_pos += u_step;
    }
    return u16_pos;
}

fn wtgTdUtf8StepPrev(bytes: []const u8, byte_pos: usize): usize {
    if (byte_pos == 0) return 0;
    let p = byte_pos - 1;
    while (p > 0 && (bytes[p] & 0xC0) == 0x80) {
        p -= 1;
    }
    return p;
}

fn wtgTdUtf8StepNext(bytes: []const u8, byte_pos: usize): usize {
    if (byte_pos >= bytes.len) return bytes.len;
    const b0 = bytes[byte_pos];
    const step: usize = if (b0 < 0x80) 1 else if ((b0 & 0xE0) == 0xC0 && byte_pos + 1 < bytes.len) 2 else if ((b0 & 0xF0) == 0xE0 && byte_pos + 2 < bytes.len) 3 else if ((b0 & 0xF8) == 0xF0 && byte_pos + 3 < bytes.len) 4 else 1;
    return if (byte_pos + step <= bytes.len) byte_pos + step else bytes.len;
}

fn wtgTdHostCollapsesWs(ctx: *JSContext, alloc: std.mem.Allocator, ewin: JSValue, el: JSValue): bool {
    let ws_s: []u8 = [];
    const st = unsafe { JS_GetPropertyStr(ctx, el, "style") };
    if (wtgIsObj(st)) {
        const wsv = unsafe { JS_GetPropertyStr(ctx, st, "whiteSpace") };
        if (wsv.tag == JS_TAG_STRING) {
            ws_s = wtgToSlice(ctx, alloc, wsv);
        }
        JS_FreeValue(ctx, wsv);
    }
    JS_FreeValue(ctx, st);
    if (ws_s.len == 0 && wtgIsObj(ewin)) {
        const gcs = unsafe { JS_GetPropertyStr(ctx, ewin, "getComputedStyle") };
        if (JS_IsFunction(ctx, gcs)) {
            const gargs: [1]JSValue = [el];
            const cs = unsafe { JS_Call(ctx, gcs, ewin, 1, @ptrCast(&gargs[0])) };
            if (!jsIsException(cs) && wtgIsObj(cs)) {
                const wsv = unsafe { JS_GetPropertyStr(ctx, cs, "whiteSpace") };
                if (wsv.tag == JS_TAG_STRING) {
                    if (ws_s.len > 0) unsafe { alloc.free(ws_s); }
                    ws_s = wtgToSlice(ctx, alloc, wsv);
                }
                JS_FreeValue(ctx, wsv);
                JS_FreeValue(ctx, cs);
            } else if (jsIsException(cs)) {
                wtgClearExc(ctx);
            } else {
                JS_FreeValue(ctx, cs);
            }
        }
        JS_FreeValue(ctx, gcs);
    }
    defer if (ws_s.len > 0) unsafe { alloc.free(ws_s); }
    if (std.mem.eql(u8, ws_s, "pre") || std.mem.eql(u8, ws_s, "pre-wrap") || std.mem.eql(u8, ws_s, "break-spaces")) {
        return false;
    }
    return true;
}

fn wtgTdCanonicalizeSpaceAt(alloc: std.mem.Allocator, buf: []const u8, anchor: usize): ([]u8)? {
    if (buf.len == 0) return null;
    let rs = if (anchor <= buf.len) anchor else buf.len;
    while (rs > 0) {
        if (buf[rs - 1] == ' ') {
            rs -= 1;
        } else if (rs >= 2 && buf[rs - 2] == 0xC2 && buf[rs - 1] == 0xA0) {
            rs -= 2;
        } else {
            break;
        }
    }
    let re = if (anchor <= buf.len) anchor else buf.len;
    while (re < buf.len) {
        if (buf[re] == ' ') {
            re += 1;
        } else if (re + 1 < buf.len && buf[re] == 0xC2 && buf[re + 1] == 0xA0) {
            re += 2;
        } else {
            break;
        }
    }
    if (rs == re) return null;

    let cnt: usize = 0;
    let i = rs;
    while (i < re) {
        if (buf[i] == ' ') {
            cnt += 1;
            i += 1;
        } else if (i + 1 < re && buf[i] == 0xC2 && buf[i + 1] == 0xA0) {
            cnt += 1;
            i += 2;
        } else {
            i += 1;
        }
    }
    if (cnt == 0) return null;

    const nb_start = (rs == 0);
    const nb_end = (re == buf.len);

    let res = OwnedBytes.init(alloc);
    res.appendSlice(buf[0..rs]) catch {
        res.deinit();
        return null;
    };
    if (cnt == 1) {
        if (nb_start || nb_end) {
            res.appendSlice("\xC2\xA0") catch {};
        } else {
            res.appendByte(' ') catch {};
        }
    } else {
        let rem = cnt;
        if (nb_start) {
            res.appendSlice("\xC2\xA0") catch {};
            rem -= 1;
        }
        const body_n = if (nb_end && rem > 0) rem - 1 else rem;
        let k: usize = 0;
        while (k < body_n) : (k += 1) {
            if ((k & 1) == 0) {
                res.appendByte(' ') catch {};
            } else {
                res.appendSlice("\xC2\xA0") catch {};
            }
        }
        if (nb_end) {
            res.appendSlice("\xC2\xA0") catch {};
        }
    }
    res.appendSlice(buf[re..buf.len]) catch {};
    return res.toOwnedSlice() catch {
        res.deinit();
        return null;
    };
}

fn wtgTdMutateContentEditable(
    ctx: *JSContext,
    alloc: std.mem.Allocator,
    ewin: JSValue,
    edoc: JSValue,
    el: JSValue,
    ins: []const u8,
    is_enter: bool,
    is_backspace: bool,
    is_delete: bool,
): bool {
    if (is_enter) {
        const ce_fn = unsafe { JS_GetPropertyStr(ctx, edoc, "createElement") };
        defer JS_FreeValue(ctx, ce_fn);
        if (JS_IsFunction(ctx, ce_fn)) {
            const br_s = jsNewString(ctx, "br");
            defer JS_FreeValue(ctx, br_s);
            const cargs: [1]JSValue = [br_s];
            const br_el = unsafe { JS_Call(ctx, ce_fn, edoc, 1, @ptrCast(&cargs[0])) };
            if (!jsIsException(br_el) && wtgIsObj(br_el)) {
                const ac_fn = unsafe { JS_GetPropertyStr(ctx, el, "appendChild") };
                if (JS_IsFunction(ctx, ac_fn)) {
                    const aargs: [1]JSValue = [br_el];
                    const ar = unsafe { JS_Call(ctx, ac_fn, el, 1, @ptrCast(&aargs[0])) };
                    if (jsIsException(ar)) wtgClearExc(ctx) else JS_FreeValue(ctx, ar);
                }
                JS_FreeValue(ctx, ac_fn);
                JS_FreeValue(ctx, br_el);
                return true;
            }
            if (jsIsException(br_el)) wtgClearExc(ctx) else JS_FreeValue(ctx, br_el);
        }
        return false;
    }

    // Try Selection range first
    const gs_fn = unsafe { JS_GetPropertyStr(ctx, ewin, "getSelection") };
    defer JS_FreeValue(ctx, gs_fn);
    if (JS_IsFunction(ctx, gs_fn)) {
        let empty_a: [0]JSValue = [];
        const sel = unsafe { JS_Call(ctx, gs_fn, ewin, 0, &empty_a) };
        if (!jsIsException(sel) && wtgIsObj(sel)) {
            defer JS_FreeValue(ctx, sel);
            const rcnt = @as(i32, @intFromFloat(wtgTdGetNumProp(ctx, sel, "rangeCount", 0.0)));
            if (rcnt > 0) {
                const gra_fn = unsafe { JS_GetPropertyStr(ctx, sel, "getRangeAt") };
                defer JS_FreeValue(ctx, gra_fn);
                if (JS_IsFunction(ctx, gra_fn)) {
                    const rargs: [1]JSValue = [jsInt(0)];
                    const rng = unsafe { JS_Call(ctx, gra_fn, sel, 1, @ptrCast(&rargs[0])) };
                    if (!jsIsException(rng) && wtgIsObj(rng)) {
                        defer JS_FreeValue(ctx, rng);
                        const sc = unsafe { JS_GetPropertyStr(ctx, rng, "startContainer") };
                        const ec = unsafe { JS_GetPropertyStr(ctx, rng, "endContainer") };
                        defer JS_FreeValue(ctx, sc);
                        defer JS_FreeValue(ctx, ec);
                        let rng_in_el = wtgSameObj(el, sc);
                        if (!rng_in_el && wtgIsObj(sc)) {
                            const c_fn = unsafe { JS_GetPropertyStr(ctx, el, "contains") };
                            if (JS_IsFunction(ctx, c_fn)) {
                                const cargs: [1]JSValue = [sc];
                                const cr = unsafe { JS_Call(ctx, c_fn, el, 1, @ptrCast(&cargs[0])) };
                                if (jsIsException(cr)) {
                                    wtgClearExc(ctx);
                                } else {
                                    rng_in_el = jsToBool(ctx, cr);
                                    JS_FreeValue(ctx, cr);
                                }
                            }
                            JS_FreeValue(ctx, c_fn);
                        }
                        const so_i = @as(i32, @intFromFloat(wtgTdGetNumProp(ctx, rng, "startOffset", 0.0)));
                        const eo_i = @as(i32, @intFromFloat(wtgTdGetNumProp(ctx, rng, "endOffset", 0.0)));
                        const sc_nt = @as(i32, @intFromFloat(wtgTdGetNumProp(ctx, sc, "nodeType", 0.0)));
                        if (rng_in_el && sc_nt == 3 && wtgSameObj(sc, ec)) {
                            const dv = unsafe { JS_GetPropertyStr(ctx, sc, "data") };
                            const cur = wtgToSlice(ctx, alloc, dv);
                            JS_FreeValue(ctx, dv);
                            defer unsafe { alloc.free(cur); }
                            let s_u16: usize = if (so_i < 0) 0 else @as(usize, @intCast(so_i));
                            let e_u16: usize = if (eo_i < 0) 0 else @as(usize, @intCast(eo_i));
                            if (e_u16 < s_u16) e_u16 = s_u16;
                            const s_u = wtgTdUtf16ToByte(cur, s_u16);
                            const e_u = wtgTdUtf16ToByte(cur, e_u16);
                            let out = OwnedBytes.init(alloc);
                            defer out.deinit();
                            let next_b: usize = s_u;
                            let mutated = false;
                            if (is_backspace) {
                                if (e_u > s_u) {
                                    out.appendSlice(cur[0..s_u]) catch return false;
                                    out.appendSlice(cur[e_u..]) catch return false;
                                    next_b = s_u;
                                    mutated = true;
                                } else if (s_u > 0) {
                                    const prev_b = wtgTdUtf8StepPrev(cur, s_u);
                                    out.appendSlice(cur[0..prev_b]) catch return false;
                                    out.appendSlice(cur[s_u..]) catch return false;
                                    next_b = prev_b;
                                    mutated = true;
                                } else {
                                    let tnodes = ManagedVec<JSValue>.init(alloc);
                                    defer {
                                        for (tn of tnodes.items) JS_FreeValue(ctx, tn);
                                        tnodes.deinit();
                                    }
                                    wtgTdCollectTextNodes(ctx, alloc, el, &tnodes, 0);
                                    let ti: usize = 0;
                                    while (ti < tnodes.items.len) : (ti += 1) {
                                        if (wtgSameObj(tnodes.items[ti], sc)) {
                                            let pj = ti;
                                            while (pj > 0) {
                                                pj -= 1;
                                                const ptn = tnodes.items[pj];
                                                const pdv = unsafe { JS_GetPropertyStr(ctx, ptn, "data") };
                                                const pcur = wtgToSlice(ctx, alloc, pdv);
                                                JS_FreeValue(ctx, pdv);
                                                if (pcur.len > 0) {
                                                    const p_prev = wtgTdUtf8StepPrev(pcur, pcur.len);
                                                    unsafe { * = JS_SetPropertyStr(ctx, ptn, "data", jsNewString(ctx, pcur[0..p_prev])); }
                                                    const plen = @as(i32, @intCast(wtgTdByteToUtf16(pcur, p_prev)));
                                                    unsafe { alloc.free(pcur); }
                                                    wtgTdSelCollapse(ctx, sel, ptn, plen);
                                                    wtgTdCENormalizeEmptyHost(ctx, edoc, alloc, el, sel);
                                                    return true;
                                                }
                                                unsafe { alloc.free(pcur); }
                                            }
                                            break;
                                        }
                                    }
                                    return false;
                                }
                            } else if (is_delete) {
                                if (e_u > s_u) {
                                    out.appendSlice(cur[0..s_u]) catch return false;
                                    out.appendSlice(cur[e_u..]) catch return false;
                                    next_b = s_u;
                                    mutated = true;
                                } else if (s_u < cur.len) {
                                    const nxt_b = wtgTdUtf8StepNext(cur, s_u);
                                    out.appendSlice(cur[0..s_u]) catch return false;
                                    out.appendSlice(cur[nxt_b..]) catch return false;
                                    next_b = s_u;
                                    mutated = true;
                                }
                            } else {
                                out.appendSlice(cur[0..s_u]) catch return false;
                                out.appendSlice(ins) catch return false;
                                out.appendSlice(cur[e_u..]) catch return false;
                                next_b = s_u + ins.len;
                                mutated = true;
                            }
                            if (mutated) {
                                const next_o = wtgTdByteToUtf16(out.items, next_b);
                                let final_data: []const u8 = out.items;
                                let canon_owned: ([]u8)? = null;
                                defer if (co := canon_owned) unsafe { alloc.free(co); }
                                if (wtgTdHostCollapsesWs(ctx, alloc, ewin, el)) {
                                    const canon_anchor: usize = if (!is_backspace && !is_delete && s_u > 0 && (ins.len == 0 || (ins[0] != ' ' && !(ins.len >= 2 && ins[0] == 0xC2 && ins[1] == 0xA0)))) s_u else next_b;
                                    if (co := wtgTdCanonicalizeSpaceAt(alloc, out.items, canon_anchor)) {
                                        canon_owned = co;
                                        final_data = co;
                                    }
                                }
                                unsafe { * = JS_SetPropertyStr(ctx, sc, "data", jsNewString(ctx, final_data)); }
                                const ss_fn = unsafe { JS_GetPropertyStr(ctx, rng, "setStart") };
                                const se_fn = unsafe { JS_GetPropertyStr(ctx, rng, "setEnd") };
                                if (JS_IsFunction(ctx, ss_fn) && JS_IsFunction(ctx, se_fn)) {
                                    const p_args: [2]JSValue = [sc, jsInt(@as(i32, @intCast(next_o)))];
                                    const r1 = unsafe { JS_Call(ctx, ss_fn, rng, 2, @ptrCast(&p_args[0])) };
                                    if (jsIsException(r1)) wtgClearExc(ctx) else JS_FreeValue(ctx, r1);
                                    const r2 = unsafe { JS_Call(ctx, se_fn, rng, 2, @ptrCast(&p_args[0])) };
                                    if (jsIsException(r2)) wtgClearExc(ctx) else JS_FreeValue(ctx, r2);
                                }
                                JS_FreeValue(ctx, ss_fn);
                                JS_FreeValue(ctx, se_fn);
                                wtgTdSelCollapse(ctx, sel, sc, @as(i32, @intCast(next_o)));
                                if (is_backspace || is_delete) {
                                    wtgTdCENormalizeEmptyHost(ctx, edoc, alloc, el, sel);
                                }
                                return true;
                            }
                            return false;
                        } else if (rng_in_el && (is_backspace || is_delete) && (!wtgSameObj(sc, ec) || eo_i > so_i)) {
                            const dc_fn = unsafe { JS_GetPropertyStr(ctx, rng, "deleteContents") };
                            if (JS_IsFunction(ctx, dc_fn)) {
                                let ea: [0]JSValue = [];
                                const dr = unsafe { JS_Call(ctx, dc_fn, rng, 0, &ea) };
                                if (jsIsException(dr)) wtgClearExc(ctx) else JS_FreeValue(ctx, dr);
                            }
                            JS_FreeValue(ctx, dc_fn);
                            wtgTdSelCollapse(ctx, sel, sc, so_i);
                            wtgTdCENormalizeEmptyHost(ctx, edoc, alloc, el, sel);
                            return true;
                        } else if (rng_in_el && !is_backspace && !is_delete && ins.len > 0) {
                            const ctn_fn = unsafe { JS_GetPropertyStr(ctx, edoc, "createTextNode") };
                            defer JS_FreeValue(ctx, ctn_fn);
                            if (JS_IsFunction(ctx, ctn_fn)) {
                                const t_js = jsNewString(ctx, ins);
                                defer JS_FreeValue(ctx, t_js);
                                const targs: [1]JSValue = [t_js];
                                const tn = unsafe { JS_Call(ctx, ctn_fn, edoc, 1, @ptrCast(&targs[0])) };
                                if (!jsIsException(tn) && wtgIsObj(tn)) {
                                    const dc_fn = unsafe { JS_GetPropertyStr(ctx, rng, "deleteContents") };
                                    if (JS_IsFunction(ctx, dc_fn)) {
                                        let ea: [0]JSValue = [];
                                        const dr = unsafe { JS_Call(ctx, dc_fn, rng, 0, &ea) };
                                        if (jsIsException(dr)) wtgClearExc(ctx) else JS_FreeValue(ctx, dr);
                                    }
                                    JS_FreeValue(ctx, dc_fn);
                                    const in_fn = unsafe { JS_GetPropertyStr(ctx, rng, "insertNode") };
                                    if (JS_IsFunction(ctx, in_fn)) {
                                        const iargs: [1]JSValue = [tn];
                                        const ir = unsafe { JS_Call(ctx, in_fn, rng, 1, @ptrCast(&iargs[0])) };
                                        if (jsIsException(ir)) wtgClearExc(ctx) else JS_FreeValue(ctx, ir);
                                    }
                                    JS_FreeValue(ctx, in_fn);
                                    const ss_fn = unsafe { JS_GetPropertyStr(ctx, rng, "setStart") };
                                    const se_fn = unsafe { JS_GetPropertyStr(ctx, rng, "setEnd") };
                                    if (JS_IsFunction(ctx, ss_fn) && JS_IsFunction(ctx, se_fn)) {
                                        const p_args: [2]JSValue = [tn, jsInt(@as(i32, @intCast(ins.len)))];
                                        const r1 = unsafe { JS_Call(ctx, ss_fn, rng, 2, @ptrCast(&p_args[0])) };
                                        if (jsIsException(r1)) wtgClearExc(ctx) else JS_FreeValue(ctx, r1);
                                        const r2 = unsafe { JS_Call(ctx, se_fn, rng, 2, @ptrCast(&p_args[0])) };
                                        if (jsIsException(r2)) wtgClearExc(ctx) else JS_FreeValue(ctx, r2);
                                    }
                                    JS_FreeValue(ctx, ss_fn);
                                    JS_FreeValue(ctx, se_fn);
                                    JS_FreeValue(ctx, tn);
                                    return true;
                                }
                                if (jsIsException(tn)) wtgClearExc(ctx) else JS_FreeValue(ctx, tn);
                            }
                        }
                    } else if (jsIsException(rng)) {
                        wtgClearExc(ctx);
                    } else {
                        JS_FreeValue(ctx, rng);
                    }
                }
            }
        } else if (jsIsException(sel)) {
            wtgClearExc(ctx);
        } else {
            JS_FreeValue(ctx, sel);
        }
    }

    // Fallback: operate on el.textContent
    const tc_v = unsafe { JS_GetPropertyStr(ctx, el, "textContent") };
    const cur = wtgToSlice(ctx, alloc, tc_v);
    JS_FreeValue(ctx, tc_v);
    defer unsafe { alloc.free(cur); }
    let out = OwnedBytes.init(alloc);
    defer out.deinit();
    if (is_backspace) {
        if (cur.len == 0) return false;
        out.appendSlice(cur[0 .. cur.len - 1]) catch return false;
    } else if (is_delete) {
        return false;
    } else {
        out.appendSlice(cur) catch return false;
        out.appendSlice(ins) catch return false;
    }
    unsafe { * = JS_SetPropertyStr(ctx, el, "textContent", jsNewString(ctx, out.items)); }
    if (is_backspace && out.items.len == 0) {
        wtgTdCENormalizeEmptyHost(ctx, edoc, alloc, el, jsNull());
    }
    return true;
}

fn wtgTdDispatchKeyEv(
    ctx: *JSContext,
    ewin: JSValue,
    global: JSValue,
    el: JSValue,
    ev_type: []const u8,
    key_name: []const u8,
): bool {
    const kdisp = unsafe { JS_GetPropertyStr(ctx, el, "dispatchEvent") };
    defer JS_FreeValue(ctx, kdisp);
    if (!JS_IsFunction(ctx, kdisp)) return true;
    let kctor = unsafe { JS_GetPropertyStr(ctx, ewin, "KeyboardEvent") };
    if (!JS_IsFunction(ctx, kctor)) {
        JS_FreeValue(ctx, kctor);
        kctor = unsafe { JS_GetPropertyStr(ctx, global, "KeyboardEvent") };
    }
    defer JS_FreeValue(ctx, kctor);
    if (!JS_IsFunction(ctx, kctor)) return true;

    const kinit = JS_NewObject(ctx);
    defer JS_FreeValue(ctx, kinit);
    unsafe {
        * = JS_SetPropertyStr(ctx, kinit, "key", jsNewString(ctx, key_name));
        * = JS_SetPropertyStr(ctx, kinit, "bubbles", jsBool(true));
        * = JS_SetPropertyStr(ctx, kinit, "cancelable", jsBool(true));
        * = JS_SetPropertyStr(ctx, kinit, "composed", jsBool(true));
        * = JS_SetPropertyStr(ctx, kinit, "view", JS_DupValue(ctx, ewin));
    }
    const t_js = jsNewString(ctx, ev_type);
    defer JS_FreeValue(ctx, t_js);
    const kargs: [2]JSValue = [t_js, kinit];
    const kev = unsafe { JS_CallConstructor(ctx, kctor, 2, @ptrCast(&kargs[0])) };
    if (jsIsException(kev)) {
        wtgClearExc(ctx);
        return true;
    }
    defer JS_FreeValue(ctx, kev);
    const dargs: [1]JSValue = [kev];
    const kr = unsafe { JS_Call(ctx, kdisp, el, 1, @ptrCast(&dargs[0])) };
    if (jsIsException(kr)) wtgClearExc(ctx) else JS_FreeValue(ctx, kr);
    return !wtgTdGetBoolProp(ctx, kev, "defaultPrevented");
}

fn wtgTdDispatchTextInputEv(
    ctx: *JSContext,
    ewin: JSValue,
    edoc: JSValue,
    el: JSValue,
    text_data: []const u8,
): bool {
    const disp = unsafe { JS_GetPropertyStr(ctx, el, "dispatchEvent") };
    defer JS_FreeValue(ctx, disp);
    if (!JS_IsFunction(ctx, disp)) return true;

    const ce_fn = unsafe { JS_GetPropertyStr(ctx, edoc, "createEvent") };
    defer JS_FreeValue(ctx, ce_fn);
    if (!JS_IsFunction(ctx, ce_fn)) return true;

    const te_name = jsNewString(ctx, "TextEvent");
    defer JS_FreeValue(ctx, te_name);
    const cargs: [1]JSValue = [te_name];
    const tev = unsafe { JS_Call(ctx, ce_fn, edoc, 1, @ptrCast(&cargs[0])) };
    if (jsIsException(tev) || !wtgIsObj(tev)) {
        if (jsIsException(tev)) wtgClearExc(ctx) else JS_FreeValue(ctx, tev);
        return true;
    }
    defer JS_FreeValue(ctx, tev);

    const init_fn = unsafe { JS_GetPropertyStr(ctx, tev, "initTextEvent") };
    defer JS_FreeValue(ctx, init_fn);
    if (JS_IsFunction(ctx, init_fn)) {
        const type_js = jsNewString(ctx, "textInput");
        const data_js = jsNewString(ctx, text_data);
        defer JS_FreeValue(ctx, type_js);
        defer JS_FreeValue(ctx, data_js);
        const iargs: [5]JSValue = [type_js, jsBool(true), jsBool(true), ewin, data_js];
        const ir = unsafe { JS_Call(ctx, init_fn, tev, 5, @ptrCast(&iargs[0])) };
        if (jsIsException(ir)) wtgClearExc(ctx) else JS_FreeValue(ctx, ir);
    }

    const dargs: [1]JSValue = [tev];
    const dr = unsafe { JS_Call(ctx, disp, el, 1, @ptrCast(&dargs[0])) };
    if (jsIsException(dr)) wtgClearExc(ctx) else JS_FreeValue(ctx, dr);
    return !wtgTdGetBoolProp(ctx, tev, "defaultPrevented");
}

fn wtgTdHasModifierOrEmail(ctx: *JSContext, alloc: std.mem.Allocator, el: JSValue, keys_s: []const u8): bool {
    if (wtgTdTagIs(ctx, el, "INPUT")) {
        const tv = unsafe { JS_GetPropertyStr(ctx, el, "type") };
        const ts = wtgToSlice(ctx, alloc, tv);
        JS_FreeValue(ctx, tv);
        const is_email = std.ascii.eqlIgnoreCase(ts, "email");
        unsafe { alloc.free(ts); }
        if (is_email) return true;
    }
    let idx: usize = 0;
    while (idx + 2 < keys_s.len) : (idx += 1) {
        if (keys_s[idx] == 0xee && keys_s[idx + 1] == 0x80) {
            const b2 = keys_s[idx + 2];
            if (b2 == 0x88 || b2 == 0x89 || b2 == 0x8a || b2 == 0xbd) return true;
        }
        if (keys_s[idx] == 0xee && keys_s[idx + 1] == 0x81) {
            const b2 = keys_s[idx + 2];
            if (b2 == 0x90 || b2 == 0x91 || b2 == 0x92 || b2 == 0x93) return true;
        }
    }
    return false;
}

fn wtgTdIsButtonEl(ctx: *JSContext, alloc: std.mem.Allocator, el: JSValue): bool {
    if (!wtgIsObj(el)) return false;
    if (wtgTdTagIs(ctx, el, "BUTTON")) return true;
    if (wtgTdTagIs(ctx, el, "INPUT")) {
        const tv = unsafe { JS_GetPropertyStr(ctx, el, "type") };
        const ts = wtgToSlice(ctx, alloc, tv);
        JS_FreeValue(ctx, tv);
        const is_btn = std.ascii.eqlIgnoreCase(ts, "button");
        unsafe { alloc.free(ts); }
        return is_btn;
    }
    return false;
}

@c fn wtgTdSendKeysRun(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    * = magic;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const el = unsafe { func_data[0] };
    const keys_v = unsafe { func_data[1] };
    const orig_sk = unsafe { func_data[2] };
    const orig_this = unsafe { func_data[3] };
    const alloc = std.heap.c_allocator;

    const keys_s = wtgToSlice(ctx, alloc, keys_v);
    defer unsafe { alloc.free(keys_s); }

    if (wtgTdHasModifierOrEmail(ctx, alloc, el, keys_s)) {
        if (JS_IsFunction(ctx, orig_sk)) {
            const args: [2]JSValue = [el, keys_v];
            return unsafe { JS_Call(ctx, orig_sk, orig_this, 2, @ptrCast(&args[0])) };
        }
        return jsUndefined();
    }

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
    if (!wtgIsObj(ewin)) {
        JS_FreeValue(ctx, ewin);
        ewin = JS_DupValue(ctx, global);
    }
    defer JS_FreeValue(ctx, ewin);

    // Grant user activation if helper exists
    const gua = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_grant_user_activation") };
    if (JS_IsFunction(ctx, gua)) {
        const gargs: [1]JSValue = [ewin];
        const gr = unsafe { JS_Call(ctx, gua, global, 1, @ptrCast(&gargs[0])) };
        if (jsIsException(gr)) wtgClearExc(ctx) else JS_FreeValue(ctx, gr);
    }
    JS_FreeValue(ctx, gua);

    // Focus element if not already activeElement
    const ae = unsafe { JS_GetPropertyStr(ctx, edoc, "activeElement") };
    const already_focused = wtgSameObj(ae, el);
    JS_FreeValue(ctx, ae);
    if (!already_focused) {
        const foc = unsafe { JS_GetPropertyStr(ctx, el, "focus") };
        if (JS_IsFunction(ctx, foc)) {
            let ea: [0]JSValue = [];
            const fr = unsafe { JS_Call(ctx, foc, el, 0, &ea) };
            if (jsIsException(fr)) wtgClearExc(ctx) else JS_FreeValue(ctx, fr);
        }
        JS_FreeValue(ctx, foc);
    }

    const is_button_el = wtgTdIsButtonEl(ctx, alloc, el);
    const is_input = wtgTdTagIs(ctx, el, "INPUT") && !is_button_el;
    const is_ta = wtgTdTagIs(ctx, el, "TEXTAREA");
    const is_form = is_input || is_ta;
    const is_ce = !is_form && !is_button_el && wtgTdIsContentEditableEl(ctx, alloc, el);
    const is_btn_disabled = wtgTdGetBoolProp(ctx, el, "disabled");
    const is_disabled = is_btn_disabled || wtgTdGetBoolProp(ctx, el, "readOnly");

    let pos: usize = 0;
    while (pos < keys_s.len) {
        const b0 = keys_s[pos];
        const seq_len: usize = if (b0 < 0x80) 1 else if (b0 < 0xe0) 2 else if (b0 < 0xf0) 3 else 4;
        const end_pos = if (pos + seq_len <= keys_s.len) pos + seq_len else keys_s.len;
        const raw_ch = keys_s[pos..end_pos];
        pos = end_pos;

        let key_name: []const u8 = raw_ch;
        let is_enter = false;
        let is_backspace = false;
        let is_delete = false;
        let is_printable = false;

        if (std.mem.eql(u8, raw_ch, "\xee\x80\x83")) {
            key_name = "Backspace";
            is_backspace = true;
        } else if (std.mem.eql(u8, raw_ch, "\xee\x80\x86") || std.mem.eql(u8, raw_ch, "\xee\x80\x87") || std.mem.eql(u8, raw_ch, "\n") || std.mem.eql(u8, raw_ch, "\r")) {
            key_name = "Enter";
            is_enter = true;
        } else if (std.mem.eql(u8, raw_ch, "\xee\x80\x97")) {
            key_name = "Delete";
            is_delete = true;
        } else if (std.mem.eql(u8, raw_ch, "\xee\x80\x84")) {
            key_name = "Tab";
        } else if (std.mem.eql(u8, raw_ch, "\xee\x80\x8c")) {
            key_name = "Escape";
        } else if (std.mem.eql(u8, raw_ch, "\xee\x80\x8d")) {
            key_name = " ";
            is_printable = true;
        } else if (std.mem.eql(u8, raw_ch, "\xee\x80\x90")) {
            key_name = "End";
        } else if (std.mem.eql(u8, raw_ch, "\xee\x80\x91")) {
            key_name = "Home";
        } else if (std.mem.eql(u8, raw_ch, "\xee\x80\x92")) {
            key_name = "ArrowLeft";
        } else if (std.mem.eql(u8, raw_ch, "\xee\x80\x93")) {
            key_name = "ArrowUp";
        } else if (std.mem.eql(u8, raw_ch, "\xee\x80\x94")) {
            key_name = "ArrowRight";
        } else if (std.mem.eql(u8, raw_ch, "\xee\x80\x95")) {
            key_name = "ArrowDown";
        } else if (!(raw_ch.len == 3 && raw_ch[0] == 0xee && raw_ch[1] >= 0x80 && raw_ch[1] <= 0x81)) {
            is_printable = true;
        }

        const is_space = std.mem.eql(u8, key_name, " ");
        const is_tab = std.mem.eql(u8, key_name, "Tab");
        const is_ce_nav = is_ce && (
            std.mem.eql(u8, key_name, "ArrowLeft") ||
            std.mem.eql(u8, key_name, "ArrowRight") ||
            std.mem.eql(u8, key_name, "ArrowUp") ||
            std.mem.eql(u8, key_name, "ArrowDown") ||
            std.mem.eql(u8, key_name, "Home") ||
            std.mem.eql(u8, key_name, "End")
        );
        if (is_tab || is_ce_nav) {
            const disp_key_fn = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_dispatch_key_event") };
            defer JS_FreeValue(ctx, disp_key_fn);
            if (JS_IsFunction(ctx, disp_key_fn)) {
                const k_js = jsNewString(ctx, key_name);
                const c_js = jsNewString(ctx, key_name);
                const kd_type = jsNewString(ctx, "keydown");
                const ku_type = jsNewString(ctx, "keyup");
                defer JS_FreeValue(ctx, k_js);
                defer JS_FreeValue(ctx, c_js);
                defer JS_FreeValue(ctx, kd_type);
                defer JS_FreeValue(ctx, ku_type);
                const kd_args: [5]JSValue = [kd_type, k_js, c_js, jsInt(0), jsBool(false)];
                const dr1 = unsafe { JS_Call(ctx, disp_key_fn, global, 5, @ptrCast(&kd_args[0])) };
                if (jsIsException(dr1)) wtgClearExc(ctx) else JS_FreeValue(ctx, dr1);
                const ku_args: [5]JSValue = [ku_type, k_js, c_js, jsInt(0), jsBool(false)];
                const dr2 = unsafe { JS_Call(ctx, disp_key_fn, global, 5, @ptrCast(&ku_args[0])) };
                if (jsIsException(dr2)) wtgClearExc(ctx) else JS_FreeValue(ctx, dr2);
                continue;
            }
        }
        const kd_ok = wtgTdDispatchKeyEv(ctx, ewin, global, el, "keydown", key_name);
        let kp_ok = true;
        if (kd_ok && (is_printable || is_enter)) {
            kp_ok = wtgTdDispatchKeyEv(ctx, ewin, global, el, "keypress", key_name);
        }

        const should_text_input = is_printable || (is_enter && (is_ta || is_ce));
        const should_mutate = should_text_input || is_backspace || is_delete;

        if (kd_ok && kp_ok && !is_disabled && should_mutate && (is_form || is_ce)) {
            const input_type: []const u8 = if (is_printable)
                "insertText"
            else if (is_enter && is_ta)
                "insertLineBreak"
            else if (is_enter && is_ce)
                "insertParagraph"
            else if (is_backspace)
                "deleteContentBackward"
            else
                "deleteContentForward";
            const input_data: ([]const u8)? = if (is_printable) key_name else null;
            const text_data: []const u8 = if (is_enter) "\n" else key_name;

            const bi_ok = wtgTdDispatchInputEv(ctx, ewin, global, el, "beforeinput", true, input_type, input_data);
            if (bi_ok) {
                let ti_ok = true;
                if (should_text_input) {
                    ti_ok = wtgTdDispatchTextInputEv(ctx, ewin, edoc, el, text_data);
                }
                if (ti_ok) {
                    let mutated = false;
                    if (is_form) {
                        mutated = wtgTdInsertTextIntoFormEl(ctx, alloc, el, text_data, is_backspace, is_delete);
                    } else if (is_ce) {
                        mutated = wtgTdMutateContentEditable(ctx, alloc, ewin, edoc, el, text_data, is_enter, is_backspace, is_delete);
                    }
                    if (mutated) {
                        * = wtgTdDispatchInputEv(ctx, ewin, global, el, "input", false, input_type, input_data);
                    }
                }
            }
        }

        const ku_ok = wtgTdDispatchKeyEv(ctx, ewin, global, el, "keyup", key_name);
        if (is_button_el && (is_enter || is_space) && kd_ok && ku_ok && !is_btn_disabled) {
            const click_fn = unsafe { JS_GetPropertyStr(ctx, el, "click") };
            if (JS_IsFunction(ctx, click_fn)) {
                let ca: [0]JSValue = [];
                const cr = unsafe { JS_Call(ctx, click_fn, el, 0, &ca) };
                if (jsIsException(cr)) wtgClearExc(ctx) else JS_FreeValue(ctx, cr);
            }
            JS_FreeValue(ctx, click_fn);
        }
    }

    return jsUndefined();
}

@c fn wtgTdSendKeys(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const orig_sk = unsafe { func_data[1] };
    const el = wtgGetArg(argc, argv, 0);
    const keys_v = wtgGetArg(argc, argv, 1);

    const alloc = std.heap.c_allocator;
    const keys_s = wtgToSlice(ctx, alloc, keys_v);
    defer unsafe { alloc.free(keys_s); }

    const is_editable = wtgIsObj(el) && (wtgTdIsTextEditable(ctx, alloc, el) || wtgTdIsContentEditableEl(ctx, alloc, el));
    if (wtgIsObj(el) && wtgTdIsScrollKey(keys_s) && !is_editable && wtgTdIsScrollableEl(ctx, el)) {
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
        if (!wtgIsObj(ewin)) {
            JS_FreeValue(ctx, ewin);
            ewin = JS_DupValue(ctx, global);
        }
        defer JS_FreeValue(ctx, ewin);

        let key_name: []const u8 = keys_s;
        if (std.mem.eql(u8, keys_s, "\xee\x80\x8f")) key_name = "PageDown"
        else if (std.mem.eql(u8, keys_s, "\xee\x80\x8e")) key_name = "PageUp"
        else if (std.mem.eql(u8, keys_s, "\xee\x80\x95")) key_name = "ArrowDown"
        else if (std.mem.eql(u8, keys_s, "\xee\x80\x93")) key_name = "ArrowUp"
        else if (std.mem.eql(u8, keys_s, "\xee\x80\x94")) key_name = "ArrowRight"
        else if (std.mem.eql(u8, keys_s, "\xee\x80\x92")) key_name = "ArrowLeft";

        const kdisp = unsafe { JS_GetPropertyStr(ctx, el, "dispatchEvent") };
        defer JS_FreeValue(ctx, kdisp);
        let kctor = unsafe { JS_GetPropertyStr(ctx, ewin, "KeyboardEvent") };
        if (!JS_IsFunction(ctx, kctor)) {
            JS_FreeValue(ctx, kctor);
            kctor = unsafe { JS_GetPropertyStr(ctx, global, "KeyboardEvent") };
        }
        defer JS_FreeValue(ctx, kctor);

        let not_canceled = true;
        if (JS_IsFunction(ctx, kdisp) && JS_IsFunction(ctx, kctor)) {
            const kinit = JS_NewObject(ctx);
            defer JS_FreeValue(ctx, kinit);
            unsafe {
                * = JS_SetPropertyStr(ctx, kinit, "key", jsNewString(ctx, key_name));
                * = JS_SetPropertyStr(ctx, kinit, "bubbles", jsBool(true));
                * = JS_SetPropertyStr(ctx, kinit, "cancelable", jsBool(true));
            }
            const kd_type = jsNewString(ctx, "keydown");
            defer JS_FreeValue(ctx, kd_type);
            const kd_args: [2]JSValue = [kd_type, kinit];
            const kev = unsafe { JS_CallConstructor(ctx, kctor, 2, @ptrCast(&kd_args[0])) };
            if (!jsIsException(kev)) {
                const d_args: [1]JSValue = [kev];
                const kr = unsafe { JS_Call(ctx, kdisp, el, 1, @ptrCast(&d_args[0])) };
                if (jsIsException(kr)) wtgClearExc(ctx) else JS_FreeValue(ctx, kr);
                not_canceled = !wtgTdGetBoolProp(ctx, kev, "defaultPrevented");
                JS_FreeValue(ctx, kev);
            } else {
                wtgClearExc(ctx);
            }
        }
        if (not_canceled) {
            wtgTdScrollForKey(ctx, alloc, ewin, edoc, global, el, key_name);
        }
        if (JS_IsFunction(ctx, kdisp) && JS_IsFunction(ctx, kctor)) {
            const kinit2 = JS_NewObject(ctx);
            defer JS_FreeValue(ctx, kinit2);
            unsafe {
                * = JS_SetPropertyStr(ctx, kinit2, "key", jsNewString(ctx, key_name));
                * = JS_SetPropertyStr(ctx, kinit2, "bubbles", jsBool(true));
                * = JS_SetPropertyStr(ctx, kinit2, "cancelable", jsBool(true));
            }
            const ku_type = jsNewString(ctx, "keyup");
            defer JS_FreeValue(ctx, ku_type);
            const ku_args: [2]JSValue = [ku_type, kinit2];
            const kev2 = unsafe { JS_CallConstructor(ctx, kctor, 2, @ptrCast(&ku_args[0])) };
            if (!jsIsException(kev2)) {
                const d_args2: [1]JSValue = [kev2];
                const kr2 = unsafe { JS_Call(ctx, kdisp, el, 1, @ptrCast(&d_args2[0])) };
                if (jsIsException(kr2)) wtgClearExc(ctx) else JS_FreeValue(ctx, kr2);
                JS_FreeValue(ctx, kev2);
            } else {
                wtgClearExc(ctx);
            }
        }
        return wtgPromiseResolve(ctx, global, jsUndefined());
    }

    const is_button_el = wtgTdIsButtonEl(ctx, alloc, el);
    if ((is_editable || is_button_el) && keys_s.len > 0 && !wtgTdTagIs(ctx, el, "SELECT")) {
        wtgResetStickyScrollIfNeeded(ctx, alloc, global, el);
        // Defer via Promise.resolve().then(...) so callers doing el.focus(); setSelection(...)
        // have applied selection before key events fire.
        let fd: [4]JSValue = [el, keys_v, orig_sk, this_val];
        const run_fn = unsafe { JS_NewCFunctionData2(ctx, wtgTdSendKeysRun, "td_send_keys_run", 0, 0, 4, @ptrCast(&fd[0])) };
        defer JS_FreeValue(ctx, run_fn);
        const resolved = wtgPromiseResolve(ctx, global, jsUndefined());
        const then_fn = unsafe { JS_GetPropertyStr(ctx, resolved, "then") };
        if (JS_IsFunction(ctx, then_fn)) {
            const targs: [1]JSValue = [run_fn];
            const chained = unsafe { JS_Call(ctx, then_fn, resolved, 1, @ptrCast(&targs[0])) };
            JS_FreeValue(ctx, then_fn);
            JS_FreeValue(ctx, resolved);
            if (!jsIsException(chained)) return chained;
            wtgClearExc(ctx);
            return wtgPromiseResolve(ctx, global, jsUndefined());
        }
        JS_FreeValue(ctx, then_fn);
        JS_FreeValue(ctx, resolved);
        let no_args: [0]JSValue = [];
        const sr = unsafe { JS_Call(ctx, run_fn, global, 0, &no_args) };
        if (jsIsException(sr)) wtgClearExc(ctx) else JS_FreeValue(ctx, sr);
        return wtgPromiseResolve(ctx, global, jsUndefined());
    }

    if (JS_IsFunction(ctx, orig_sk)) {
        const args: [2]JSValue = [el, keys_v];
        return unsafe { JS_Call(ctx, orig_sk, this_val, 2, @ptrCast(&args[0])) };
    }
    return wtgPromiseResolve(ctx, global, jsUndefined());
}

@c fn wtgTdActionSequence(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const v = unsafe { func_data[0] };
    const orig_as = unsafe { func_data[1] };
    const actions_arr = wtgGetArg(argc, argv, 0);
    const context_win = wtgGetArg(argc, argv, 1);

    let win = if (wtgIsObj(context_win)) JS_DupValue(ctx, context_win) else unsafe { JS_GetPropertyStr(ctx, global, "window") };
    if (!wtgIsObj(win)) {
        JS_FreeValue(ctx, win);
        win = JS_DupValue(ctx, global);
    }
    defer JS_FreeValue(ctx, win);

    let doc = unsafe { JS_GetPropertyStr(ctx, win, "document") };
    if (!wtgIsObj(doc)) {
        JS_FreeValue(ctx, doc);
        doc = unsafe { JS_GetPropertyStr(ctx, global, "document") };
    }
    defer JS_FreeValue(ctx, doc);

    const alloc = std.heap.c_allocator;
    const in_auto = unsafe { JS_GetPropertyStr(ctx, v, "in_automation") };
    const is_auto = jsToBool(ctx, in_auto);
    JS_FreeValue(ctx, in_auto);
    if (is_auto && JS_IsFunction(ctx, orig_as) && !wtgTdShouldHandleLocally(ctx, alloc, doc, global, actions_arr)) {
        const args: [2]JSValue = [actions_arr, context_win];
        return unsafe { JS_Call(ctx, orig_as, this_val, 2, @ptrCast(&args[0])) };
    }

    if (!wtgIsObj(actions_arr)) {
        return wtgPromiseResolve(ctx, global, jsUndefined());
    }

    // Run asynchronously in a macrotask (setTimeout 0) so callers like
    // `actions_promise = actions.send()` have assigned `actions_promise` and
    // prior postMessage tasks to subframes are delivered before events fire.
    let fd: [3]JSValue = [win, doc, actions_arr];
    const run_fn = unsafe { JS_NewCFunctionData2(ctx, wtgTdActionSequenceRun, "td_action_run", 0, 0, 3, @ptrCast(&fd[0])) };
    defer JS_FreeValue(ctx, run_fn);
    const st_fn = unsafe { JS_GetPropertyStr(ctx, global, "setTimeout") };
    const has_st = JS_IsFunction(ctx, st_fn);
    JS_FreeValue(ctx, st_fn);
    if (has_st) {
        const sched_code: []const u8 =
            \\(function(fn){return new Promise(function(res,rej){setTimeout(function(){try{res(fn());}catch(e){rej(e);}},0);});})
        ;
        const sched_fn = unsafe { JS_Eval(ctx, sched_code.ptr, sched_code.len, "<td_sched>", 0) };
        if (!jsIsException(sched_fn) && JS_IsFunction(ctx, sched_fn)) {
            const sargs: [1]JSValue = [run_fn];
            const prom = unsafe { JS_Call(ctx, sched_fn, global, 1, @ptrCast(&sargs[0])) };
            JS_FreeValue(ctx, sched_fn);
            if (!jsIsException(prom)) return prom;
            wtgClearExc(ctx);
        } else {
            if (jsIsException(sched_fn)) wtgClearExc(ctx) else JS_FreeValue(ctx, sched_fn);
        }
    }
    const resolved = wtgPromiseResolve(ctx, global, jsUndefined());
    const then_fn = unsafe { JS_GetPropertyStr(ctx, resolved, "then") };
    if (JS_IsFunction(ctx, then_fn)) {
        const targs: [1]JSValue = [run_fn];
        const chained = unsafe { JS_Call(ctx, then_fn, resolved, 1, @ptrCast(&targs[0])) };
        JS_FreeValue(ctx, then_fn);
        JS_FreeValue(ctx, resolved);
        if (!jsIsException(chained)) return chained;
        wtgClearExc(ctx);
        return wtgPromiseResolve(ctx, global, jsUndefined());
    }
    JS_FreeValue(ctx, then_fn);
    JS_FreeValue(ctx, resolved);
    let no_args: [0]JSValue = [];
    const sr = unsafe { JS_Call(ctx, run_fn, global, 0, &no_args) };
    if (jsIsException(sr)) wtgClearExc(ctx) else JS_FreeValue(ctx, sr);
    return wtgPromiseResolve(ctx, global, jsUndefined());
}

@c fn wtgTdActionSequenceRun(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    * = magic;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const win = unsafe { func_data[0] };
    const doc = unsafe { func_data[1] };
    const actions_arr = unsafe { func_data[2] };
    const alloc = std.heap.c_allocator;

    const td_state = wtgTdGetOrCreateState(ctx, global);
    defer JS_FreeValue(ctx, td_state);

    const num_sources = wtgTdArrLen(ctx, actions_arr);
    let max_ticks: u32 = 0;
    let si: u32 = 0;
    while (si < num_sources) : (si += 1) {
        const src = JS_GetPropertyUint32(ctx, actions_arr, si);
        if (wtgIsObj(src)) {
            const sub = unsafe { JS_GetPropertyStr(ctx, src, "actions") };
            const slen = wtgTdArrLen(ctx, sub);
            if (slen > max_ticks) max_ticks = slen;
            JS_FreeValue(ctx, sub);
        }
        JS_FreeValue(ctx, src);
    }

    let wheel_tx_target = jsNull();
    let wheel_tx_win = jsNull();
    let wheel_tx_doc = jsNull();
    let wheel_tx_parent = jsNull();
    let wheel_tx_prev = jsNull();
    let wheel_tx_frames: [8]JSValue = [jsNull(), jsNull(), jsNull(), jsNull(), jsNull(), jsNull(), jsNull(), jsNull()];
    let wheel_tx_frame_wins: [8]JSValue = [jsNull(), jsNull(), jsNull(), jsNull(), jsNull(), jsNull(), jsNull(), jsNull()];
    let wheel_tx_frame_docs: [8]JSValue = [jsNull(), jsNull(), jsNull(), jsNull(), jsNull(), jsNull(), jsNull(), jsNull()];
    let wheel_tx_frame_depth: usize = 0;
    defer {
        JS_FreeValue(ctx, wheel_tx_target);
        JS_FreeValue(ctx, wheel_tx_win);
        JS_FreeValue(ctx, wheel_tx_doc);
        JS_FreeValue(ctx, wheel_tx_parent);
        JS_FreeValue(ctx, wheel_tx_prev);
        let fi: usize = 0;
        while (fi < wheel_tx_frame_depth) : (fi += 1) {
            JS_FreeValue(ctx, wheel_tx_frames[fi]);
            JS_FreeValue(ctx, wheel_tx_frame_wins[fi]);
            JS_FreeValue(ctx, wheel_tx_frame_docs[fi]);
        }
    }

    let touch_active = false;
    let touch_target = jsNull();
    let touch_win = jsNull();
    let touch_doc = jsNull();
    let touch_last_x: f64 = 0.0;
    let touch_last_y: f64 = 0.0;
    let snap_track = wtgTdMakeSnapTrack(true);
    defer {
        wtgTdReconcileSnapSuppressed(ctx, &snap_track);
        JS_FreeValue(ctx, touch_target);
        JS_FreeValue(ctx, touch_win);
        JS_FreeValue(ctx, touch_doc);
    }

    let sb_target = jsNull();
    let sb_down_y: f64 = 0.0;
    let sb_dragged = false;
    defer JS_FreeValue(ctx, sb_target);

    let cap_frame_win = jsNull();
    let cap_frame_doc = jsNull();
    let cap_down_target = jsNull();
    let cap_frame_left: f64 = 0.0;
    let cap_frame_top: f64 = 0.0;
    defer {
        JS_FreeValue(ctx, cap_frame_win);
        JS_FreeValue(ctx, cap_frame_doc);
        JS_FreeValue(ctx, cap_down_target);
    }

    let drag_source = jsNull();
    let drag_over_target = jsNull();
    let drag_dt = jsNull();
    let drag_started = false;
    let drag_over_prevented = false;
    let drag_down_x: f64 = 0.0;
    let drag_down_y: f64 = 0.0;
    defer {
        JS_FreeValue(ctx, drag_source);
        JS_FreeValue(ctx, drag_over_target);
        JS_FreeValue(ctx, drag_dt);
    }

    let tick: u32 = 0;
    while (tick < max_ticks) : (tick += 1) {
        let idx: u32 = 0;
        while (idx < num_sources) : (idx += 1) {
            const src = JS_GetPropertyUint32(ctx, actions_arr, idx);
            defer JS_FreeValue(ctx, src);
            if (!wtgIsObj(src)) continue;

            const sub = unsafe { JS_GetPropertyStr(ctx, src, "actions") };
            defer JS_FreeValue(ctx, sub);
            const slen = wtgTdArrLen(ctx, sub);
            if (tick >= slen) continue;

            const act = JS_GetPropertyUint32(ctx, sub, tick);
            defer JS_FreeValue(ctx, act);
            if (!wtgIsObj(act)) continue;

            let is_touch_src = false;
            {
                const params = unsafe { JS_GetPropertyStr(ctx, src, "parameters") };
                if (wtgIsObj(params)) {
                    const pt_v = unsafe { JS_GetPropertyStr(ctx, params, "pointerType") };
                    const pt = wtgToSlice(ctx, alloc, pt_v);
                    JS_FreeValue(ctx, pt_v);
                    is_touch_src = std.mem.eql(u8, pt, "touch");
                    unsafe { alloc.free(pt); }
                }
                JS_FreeValue(ctx, params);
            }

            const type_v = unsafe { JS_GetPropertyStr(ctx, act, "type") };
            const type_s = wtgToSlice(ctx, alloc, type_v);
            JS_FreeValue(ctx, type_v);
            defer unsafe { alloc.free(type_s); }

            if (std.mem.eql(u8, type_s, "pointerMove")) {
                const start_x = wtgTdGetNumProp(ctx, td_state, "curX", 0.0);
                const start_y = wtgTdGetNumProp(ctx, td_state, "curY", 0.0);
                const dx = wtgTdGetNumProp(ctx, act, "x", 0.0);
                const dy = wtgTdGetNumProp(ctx, act, "y", 0.0);
                const duration = wtgTdGetNumProp(ctx, act, "duration", 0.0);

                let target_x = dx;
                let target_y = dy;
                let move_win = JS_DupValue(ctx, win);
                let move_doc = JS_DupValue(ctx, doc);
                defer JS_FreeValue(ctx, move_win);
                defer JS_FreeValue(ctx, move_doc);

                const origin = unsafe { JS_GetPropertyStr(ctx, act, "origin") };
                const origin_is_obj = wtgIsObj(origin);
                if (origin.tag == JS_TAG_STRING) {
                    const os = wtgToSlice(ctx, alloc, origin);
                    defer unsafe { alloc.free(os); }
                    if (std.mem.eql(u8, os, "pointer")) {
                        target_x = start_x + dx;
                        target_y = start_y + dy;
                    }
                } else if (origin_is_obj) {
                    const od = unsafe { JS_GetPropertyStr(ctx, origin, "ownerDocument") };
                    if (wtgIsObj(od)) {
                        JS_FreeValue(ctx, move_doc);
                        move_doc = od;
                        const dv = unsafe { JS_GetPropertyStr(ctx, move_doc, "defaultView") };
                        if (wtgIsObj(dv)) {
                            JS_FreeValue(ctx, move_win);
                            move_win = dv;
                        } else {
                            JS_FreeValue(ctx, dv);
                        }
                    } else {
                        JS_FreeValue(ctx, od);
                    }
                    const gbcr = unsafe { JS_GetPropertyStr(ctx, origin, "getBoundingClientRect") };
                    if (JS_IsFunction(ctx, gbcr)) {
                        let no_args: [1]JSValue = [jsUndefined()];
                        const rect = unsafe { JS_Call(ctx, gbcr, origin, 0, @ptrCast(&no_args[0])) };
                        if (!jsIsException(rect) && wtgIsObj(rect)) {
                            const rl = wtgTdGetNumProp(ctx, rect, "left", 0.0);
                            const rt = wtgTdGetNumProp(ctx, rect, "top", 0.0);
                            const rw = wtgTdGetNumProp(ctx, rect, "width", 0.0);
                            const rh = wtgTdGetNumProp(ctx, rect, "height", 0.0);
                            target_x = rl + rw * 0.5 + dx;
                            target_y = rt + rh * 0.5 + dy;
                        } else {
                            wtgClearExc(ctx);
                        }
                        JS_FreeValue(ctx, rect);
                    } else if (wtgIsObj(move_doc) && wtgTdGetNumProp(ctx, origin, "nodeType", 0.0) == 3.0) {
                        const cr = unsafe { JS_GetPropertyStr(ctx, move_doc, "createRange") };
                        if (JS_IsFunction(ctx, cr)) {
                            let no_args: [1]JSValue = [jsUndefined()];
                            const range = unsafe { JS_Call(ctx, cr, move_doc, 0, @ptrCast(&no_args[0])) };
                            if (!jsIsException(range) && wtgIsObj(range)) {
                                const snc = unsafe { JS_GetPropertyStr(ctx, range, "selectNodeContents") };
                                if (JS_IsFunction(ctx, snc)) {
                                    let snc_args: [1]JSValue = [origin];
                                    const snc_res = unsafe { JS_Call(ctx, snc, range, 1, @ptrCast(&snc_args[0])) };
                                    if (jsIsException(snc_res)) wtgClearExc(ctx);
                                    JS_FreeValue(ctx, snc_res);
                                }
                                JS_FreeValue(ctx, snc);
                                const rgbcr = unsafe { JS_GetPropertyStr(ctx, range, "getBoundingClientRect") };
                                if (JS_IsFunction(ctx, rgbcr)) {
                                    const rect = unsafe { JS_Call(ctx, rgbcr, range, 0, @ptrCast(&no_args[0])) };
                                    if (!jsIsException(rect) && wtgIsObj(rect)) {
                                        const rl = wtgTdGetNumProp(ctx, rect, "left", 0.0);
                                        const rt = wtgTdGetNumProp(ctx, rect, "top", 0.0);
                                        const rw = wtgTdGetNumProp(ctx, rect, "width", 0.0);
                                        const rh = wtgTdGetNumProp(ctx, rect, "height", 0.0);
                                        target_x = rl + rw * 0.5 + dx;
                                        target_y = rt + rh * 0.5 + dy;
                                    } else {
                                        wtgClearExc(ctx);
                                    }
                                    JS_FreeValue(ctx, rect);
                                }
                                JS_FreeValue(ctx, rgbcr);
                            } else {
                                wtgClearExc(ctx);
                            }
                            JS_FreeValue(ctx, range);
                        }
                        JS_FreeValue(ctx, cr);
                    }
                    JS_FreeValue(ctx, gbcr);
                }

                if (is_touch_src) {
                    unsafe {
                        * = JS_SetPropertyStr(ctx, td_state, "curX", jsFloat(target_x));
                        * = JS_SetPropertyStr(ctx, td_state, "curY", jsFloat(target_y));
                    }
                    if (!touch_active) {
                        JS_FreeValue(ctx, touch_target);
                        JS_FreeValue(ctx, touch_win);
                        JS_FreeValue(ctx, touch_doc);
                        touch_win = JS_DupValue(ctx, move_win);
                        touch_doc = JS_DupValue(ctx, move_doc);
                        if (origin_is_obj) {
                            touch_target = JS_DupValue(ctx, origin);
                        } else {
                            touch_target = wtgTdHitTest(ctx, move_doc, target_x, target_y);
                        }
                    } else {
                        const scroll_dx = -(target_x - touch_last_x);
                        const scroll_dy = -(target_y - touch_last_y);
                        touch_last_x = target_x;
                        touch_last_y = target_y;
                        const not_canceled = wtgTdDispatchTouch(ctx, touch_win, global, touch_target, "touchmove", target_x, target_y);
                        if (not_canceled && (scroll_dx != 0.0 || scroll_dy != 0.0) && wtgIsObj(touch_target)) {
                            let empty_f: [0]JSValue = [];
                            wtgTdPerformWheelScrollEx(
                                ctx,
                                alloc,
                                touch_win,
                                touch_doc,
                                global,
                                touch_target,
                                scroll_dx,
                                scroll_dy,
                                empty_f[0..0],
                                empty_f[0..0],
                                empty_f[0..0],
                                &snap_track,
                            );
                        }
                    }
                    JS_FreeValue(ctx, origin);
                } else {
                    JS_FreeValue(ctx, origin);
                    if (wtgIsObj(sb_target)) {
                        const drag_dy = target_y - sb_down_y;
                        sb_down_y = target_y;
                        if (drag_dy != 0.0) {
                            sb_dragged = true;
                            const ch = wtgTdGetNumProp(ctx, sb_target, "clientHeight", 100.0);
                            const sh = wtgTdGetNumProp(ctx, sb_target, "scrollHeight", 100.0);
                            const ratio = if (ch > 0.0 && sh > ch) sh / ch else 1.0;
                            const cur_st = wtgTdGetNumProp(ctx, sb_target, "scrollTop", 0.0);
                            const next_st = @max(0.0, @min(sh - ch, cur_st + drag_dy * ratio));
                            unsafe { * = JS_SetPropertyStr(ctx, sb_target, "scrollTop", jsFloat(next_st)); }
                        }
                        unsafe {
                            * = JS_SetPropertyStr(ctx, td_state, "curX", jsFloat(target_x));
                            * = JS_SetPropertyStr(ctx, td_state, "curY", jsFloat(target_y));
                        }
                    } else {
                        let steps: u32 = 1;
                        if (duration > 16.0) {
                            const raw_steps = @as(u32, @intFromFloat(duration / 16.0));
                            steps = if (raw_steps < 2) 2 else if (raw_steps > 40) 40 else raw_steps;
                        }
                        const cur_buttons = @as(u32, @intFromFloat(wtgTdGetNumProp(ctx, td_state, "buttons", 0.0)));
                        unsafe { * = JS_SetPropertyStr(ctx, td_state, "hasPointer", jsBool(true)); }
                        wtgTdInstallRafHoverHook(ctx, move_win, move_doc, td_state);
                        let st_i: u32 = 1;
                        while (st_i <= steps) : (st_i += 1) {
                            const frac = @as(f64, @floatFromInt(st_i)) / @as(f64, @floatFromInt(steps));
                            const cx = start_x + (target_x - start_x) * frac;
                            const cy = start_y + (target_y - start_y) * frac;
                            unsafe {
                                * = JS_SetPropertyStr(ctx, td_state, "curX", jsFloat(cx));
                                * = JS_SetPropertyStr(ctx, td_state, "curY", jsFloat(cy));
                            }
                            if (wtgIsObj(cap_frame_doc)) {
                                const scx = cx - cap_frame_left;
                                const scy = cy - cap_frame_top;
                                const sub_hit = wtgTdHitTestDeep(ctx, alloc, cap_frame_doc, scx, scy);
                                defer JS_FreeValue(ctx, sub_hit);
                                const disp_t = if (wtgIsObj(sub_hit)) sub_hit else cap_down_target;
                                if (wtgIsObj(disp_t)) {
                                    * = wtgTdDispatchMouse(ctx, cap_frame_win, disp_t, "pointermove", true, true, scx, scy, 0, cur_buttons, 0, jsNull(), td_state);
                                    * = wtgTdDispatchMouse(ctx, cap_frame_win, disp_t, "mousemove", true, true, scx, scy, 0, cur_buttons, 0, jsNull(), td_state);
                                }
                                continue;
                            }
                            let hit = wtgTdHitTestDeep(ctx, alloc, move_doc, cx, cy);
                            if (wtgIsObj(hit) && wtgTdIsIframeWithDoc(ctx, hit)) {
                                const cdoc = unsafe { JS_GetPropertyStr(ctx, hit, "contentDocument") };
                                let cwin = unsafe { JS_GetPropertyStr(ctx, hit, "contentWindow") };
                                if (!wtgIsObj(cwin)) {
                                    JS_FreeValue(ctx, cwin);
                                    cwin = unsafe { JS_GetPropertyStr(ctx, cdoc, "defaultView") };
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
                                const scx = cx - fl;
                                const scy = cy - ft;
                                let sub_hit = wtgTdHitTestDeep(ctx, alloc, cdoc, scx, scy);
                                if (!wtgIsObj(sub_hit)) {
                                    JS_FreeValue(ctx, sub_hit);
                                    sub_hit = unsafe { JS_GetPropertyStr(ctx, cdoc, "body") };
                                    if (!wtgIsObj(sub_hit)) {
                                        JS_FreeValue(ctx, sub_hit);
                                        sub_hit = unsafe { JS_GetPropertyStr(ctx, cdoc, "documentElement") };
                                    }
                                }
                                if (wtgIsObj(sub_hit) && wtgIsObj(cwin)) {
                                    * = wtgTdDispatchMouse(ctx, cwin, sub_hit, "pointermove", true, true, scx, scy, 0, cur_buttons, 0, jsNull(), td_state);
                                    * = wtgTdDispatchMouse(ctx, cwin, sub_hit, "mousemove", true, true, scx, scy, 0, cur_buttons, 0, jsNull(), td_state);
                                }
                                JS_FreeValue(ctx, sub_hit);
                                JS_FreeValue(ctx, cwin);
                                JS_FreeValue(ctx, cdoc);
                                JS_FreeValue(ctx, hit);
                                continue;
                            }
                            wtgTdUpdateHover(ctx, alloc, move_win, td_state, hit, cx, cy, cur_buttons);
                            // Re-hit-test if mouseover/mouseenter disconnected the target
                            if (!wtgTdIsConnected(ctx, hit)) {
                                JS_FreeValue(ctx, hit);
                                hit = wtgTdHitTestDeep(ctx, alloc, move_doc, cx, cy);
                            }
                            if (wtgIsObj(hit)) {
                                * = wtgTdDispatchMouse(ctx, move_win, hit, "pointermove", true, true, cx, cy, 0, cur_buttons, 0, jsNull(), td_state);
                                * = wtgTdDispatchMouse(ctx, move_win, hit, "mousemove", true, true, cx, cy, 0, cur_buttons, 0, jsNull(), td_state);
                            }
                            if (wtgIsObj(drag_source) && !drag_started && (cx != drag_down_x || cy != drag_down_y)) {
                                drag_started = true;
                                JS_FreeValue(ctx, drag_dt);
                                drag_dt = wtgTdCreateDataTransfer(ctx, move_win);
                                JS_FreeValue(ctx, drag_over_target);
                                drag_over_target = jsNull();
                                drag_over_prevented = false;
                                const ds_ok = wtgTdDispatchDragEvent(ctx, move_win, drag_source, "dragstart", true, true, cx, cy, cur_buttons, jsNull(), drag_dt, td_state);
                                if (!ds_ok) {
                                    JS_FreeValue(ctx, drag_source);
                                    JS_FreeValue(ctx, drag_dt);
                                    drag_source = jsNull();
                                    drag_dt = jsNull();
                                    drag_started = false;
                                }
                            }
                            if (drag_started && wtgIsObj(drag_source)) {
                                if (!wtgTdSameVal(hit, drag_over_target)) {
                                    const prev_over = JS_DupValue(ctx, drag_over_target);
                                    defer JS_FreeValue(ctx, prev_over);
                                    if (wtgIsObj(prev_over)) {
                                        * = wtgTdDispatchDragEvent(ctx, move_win, prev_over, "dragleave", true, false, cx, cy, cur_buttons, hit, drag_dt, td_state);
                                    }
                                    JS_FreeValue(ctx, drag_over_target);
                                    drag_over_target = if (wtgIsObj(hit)) JS_DupValue(ctx, hit) else jsNull();
                                    drag_over_prevented = false;
                                    if (wtgIsObj(hit)) {
                                        const de_ok = wtgTdDispatchDragEvent(ctx, move_win, hit, "dragenter", true, true, cx, cy, cur_buttons, prev_over, drag_dt, td_state);
                                        if (!de_ok) drag_over_prevented = true;
                                    }
                                }
                                if (wtgIsObj(hit)) {
                                    const do_ok = wtgTdDispatchDragEvent(ctx, move_win, hit, "dragover", true, true, cx, cy, cur_buttons, jsNull(), drag_dt, td_state);
                                    if (!do_ok) drag_over_prevented = true;
                                }
                            }
                            JS_FreeValue(ctx, hit);
                        }
                    }
                }
            } else if (std.mem.eql(u8, type_s, "pointerDown")) {
                const cx = wtgTdGetNumProp(ctx, td_state, "curX", 0.0);
                const cy = wtgTdGetNumProp(ctx, td_state, "curY", 0.0);
                if (is_touch_src) {
                    if (!wtgIsObj(touch_target)) {
                        JS_FreeValue(ctx, touch_target);
                        JS_FreeValue(ctx, touch_win);
                        JS_FreeValue(ctx, touch_doc);
                        touch_win = JS_DupValue(ctx, win);
                        touch_doc = JS_DupValue(ctx, doc);
                        touch_target = wtgTdHitTest(ctx, doc, cx, cy);
                    }
                    touch_active = true;
                    touch_last_x = cx;
                    touch_last_y = cy;
                    if (wtgIsObj(touch_target)) {
                        * = wtgTdDispatchTouch(ctx, touch_win, global, touch_target, "touchstart", cx, cy);
                        * = wtgTdDispatchMouse(ctx, touch_win, touch_target, "pointerdown", true, true, cx, cy, 0, 1, 1, jsNull(), td_state);
                    }
                } else {
                    const btn = @as(i32, @intFromFloat(wtgTdGetNumProp(ctx, act, "button", 0.0)));
                    const old_btns = @as(u32, @intFromFloat(wtgTdGetNumProp(ctx, td_state, "buttons", 0.0)));
                    const new_btns = old_btns | wtgTdButtonBit(btn);
                    unsafe { * = JS_SetPropertyStr(ctx, td_state, "buttons", jsInt(@as(i32, @intCast(new_btns)))); }
                    const sb_hit = wtgTdFindScrollbarTarget(ctx, doc, cx, cy);
                    if (wtgIsObj(sb_hit)) {
                        JS_FreeValue(ctx, sb_target);
                        sb_target = sb_hit;
                        sb_down_y = cy;
                        sb_dragged = false;
                    } else {
                        JS_FreeValue(ctx, sb_hit);
                        const hit = wtgTdHitTestDeep(ctx, alloc, doc, cx, cy);
                        defer JS_FreeValue(ctx, hit);
                        if (wtgIsObj(hit) && wtgTdIsIframeWithDoc(ctx, hit)) {
                            const cdoc = unsafe { JS_GetPropertyStr(ctx, hit, "contentDocument") };
                            let cwin = unsafe { JS_GetPropertyStr(ctx, hit, "contentWindow") };
                            if (!wtgIsObj(cwin)) {
                                JS_FreeValue(ctx, cwin);
                                cwin = unsafe { JS_GetPropertyStr(ctx, cdoc, "defaultView") };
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
                            const scx = cx - fl;
                            const scy = cy - ft;
                            let sub_hit = wtgTdHitTestDeep(ctx, alloc, cdoc, scx, scy);
                            if (!wtgIsObj(sub_hit)) {
                                JS_FreeValue(ctx, sub_hit);
                                sub_hit = unsafe { JS_GetPropertyStr(ctx, cdoc, "body") };
                                if (!wtgIsObj(sub_hit)) {
                                    JS_FreeValue(ctx, sub_hit);
                                    sub_hit = unsafe { JS_GetPropertyStr(ctx, cdoc, "documentElement") };
                                }
                            }
                            JS_FreeValue(ctx, cap_frame_win);
                            JS_FreeValue(ctx, cap_frame_doc);
                            JS_FreeValue(ctx, cap_down_target);
                            cap_frame_win = cwin;
                            cap_frame_doc = cdoc;
                            cap_down_target = sub_hit;
                            cap_frame_left = fl;
                            cap_frame_top = ft;
                            if (wtgIsObj(cap_down_target) && wtgIsObj(cap_frame_win)) {
                                * = wtgTdDispatchMouse(ctx, cap_frame_win, cap_down_target, "pointerdown", true, true, scx, scy, btn, new_btns, 1, jsNull(), td_state);
                                * = wtgTdDispatchMouse(ctx, cap_frame_win, cap_down_target, "mousedown", true, true, scx, scy, btn, new_btns, 1, jsNull(), td_state);
                            }
                        } else {
                        wtgTdUpdateHover(ctx, alloc, win, td_state, hit, cx, cy, new_btns);
                        if (wtgIsObj(hit)) {
                            const last_click_t = unsafe { JS_GetPropertyStr(ctx, td_state, "lastClickTarget") };
                            const last_click_b = @as(i32, @intFromFloat(wtgTdGetNumProp(ctx, td_state, "lastClickButton", -1.0)));
                            let cur_cc = @as(i32, @intFromFloat(wtgTdGetNumProp(ctx, td_state, "clickCount", 0.0)));
                            if (!wtgSameObj(last_click_t, hit) || last_click_b != btn) {
                                cur_cc = 0;
                                unsafe { * = JS_SetPropertyStr(ctx, td_state, "clickCount", jsInt(0)); }
                            }
                            JS_FreeValue(ctx, last_click_t);
                            const next_detail = cur_cc + 1;
                            const pd_ok = wtgTdDispatchMouse(ctx, win, hit, "pointerdown", true, true, cx, cy, btn, new_btns, next_detail, jsNull(), td_state);
                            const md_ok = wtgTdDispatchMouse(ctx, win, hit, "mousedown", true, true, cx, cy, btn, new_btns, next_detail, jsNull(), td_state);
                            if (pd_ok && md_ok && btn == 0) {
                                JS_FreeValue(ctx, drag_source);
                                drag_source = wtgTdFindDraggableAncestor(ctx, alloc, hit);
                                drag_started = false;
                                drag_down_x = cx;
                                drag_down_y = cy;
                            }
                            if (pd_ok && md_ok && wtgIsObj(doc)) {
                                const focusable = wtgTdFindFocusableAncestor(ctx, hit);
                                defer JS_FreeValue(ctx, focusable);
                                if (wtgIsObj(focusable)) {
                                    const ae = unsafe { JS_GetPropertyStr(ctx, doc, "activeElement") };
                                    const same = wtgSameObj(ae, focusable);
                                    JS_FreeValue(ctx, ae);
                                    if (!same) {
                                        const focus_fn = unsafe { JS_GetPropertyStr(ctx, focusable, "focus") };
                                        if (JS_IsFunction(ctx, focus_fn)) {
                                            let empty_f: [0]JSValue = [];
                                            const fr = unsafe { JS_Call(ctx, focus_fn, focusable, 0, &empty_f) };
                                            if (jsIsException(fr)) wtgClearExc(ctx);
                                            JS_FreeValue(ctx, fr);
                                        }
                                        JS_FreeValue(ctx, focus_fn);
                                    }
                                } else {
                                    const ae = unsafe { JS_GetPropertyStr(ctx, doc, "_activeElement") };
                                    if (wtgIsObj(ae)) {
                                        const body = unsafe { JS_GetPropertyStr(ctx, doc, "body") };
                                        const de = unsafe { JS_GetPropertyStr(ctx, doc, "documentElement") };
                                        if (!wtgSameObj(ae, body) && !wtgSameObj(ae, de)) {
                                            const blur_fn = unsafe { JS_GetPropertyStr(ctx, ae, "blur") };
                                            if (JS_IsFunction(ctx, blur_fn)) {
                                                let empty_b: [0]JSValue = [];
                                                const br = unsafe { JS_Call(ctx, blur_fn, ae, 0, &empty_b) };
                                                if (jsIsException(br)) wtgClearExc(ctx);
                                                JS_FreeValue(ctx, br);
                                            }
                                            JS_FreeValue(ctx, blur_fn);
                                        }
                                        JS_FreeValue(ctx, body);
                                        JS_FreeValue(ctx, de);
                                    }
                                    JS_FreeValue(ctx, ae);
                                }
                                if (btn == 0) {
                                    let pcp_handled = false;
                                    const pcp_fn = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_place_caret_at_point") };
                                    if (JS_IsFunction(ctx, pcp_fn)) {
                                        const pargs: [4]JSValue = [hit, jsFloat(cx), jsFloat(cy), jsInt(next_detail)];
                                        const pr = unsafe { JS_Call(ctx, pcp_fn, global, 4, @ptrCast(&pargs[0])) };
                                        if (jsIsException(pr)) {
                                            wtgClearExc(ctx);
                                        } else {
                                            pcp_handled = jsToBool(ctx, pr);
                                            JS_FreeValue(ctx, pr);
                                        }
                                    }
                                    JS_FreeValue(ctx, pcp_fn);
                                    if (!pcp_handled && !wtgTdTagIs(ctx, hit, "INPUT") && !wtgTdTagIs(ctx, hit, "TEXTAREA") && !wtgTdTagIs(ctx, hit, "SELECT")) {
                                        let user_select_none = false;
                                        const cs = wtgTdGetComputedStyle(ctx, win, global, hit);
                                        if (wtgIsObj(cs)) {
                                            const us_s = wtgTdGetStyleProp(ctx, alloc, cs, "userSelect");
                                            if (std.ascii.eqlIgnoreCase(wtgCvTrimAscii(us_s), "none")) {
                                                user_select_none = true;
                                            }
                                            unsafe { alloc.free(us_s); }
                                        }
                                        JS_FreeValue(ctx, cs);
                                        if (!user_select_none) {
                                            let gs_fn = unsafe { JS_GetPropertyStr(ctx, doc, "getSelection") };
                                            let gs_owner = doc;
                                            if (!JS_IsFunction(ctx, gs_fn)) {
                                                JS_FreeValue(ctx, gs_fn);
                                                gs_fn = unsafe { JS_GetPropertyStr(ctx, win, "getSelection") };
                                                gs_owner = win;
                                            }
                                            if (JS_IsFunction(ctx, gs_fn)) {
                                                let empty_gs: [0]JSValue = [];
                                                const sel = unsafe { JS_Call(ctx, gs_fn, gs_owner, 0, &empty_gs) };
                                                if (!jsIsException(sel) && wtgIsObj(sel)) {
                                                    const rcnt = @as(i32, @intFromFloat(wtgTdGetNumProp(ctx, sel, "rangeCount", 0.0)));
                                                    if (rcnt == 0) {
                                                        const col_fn = unsafe { JS_GetPropertyStr(ctx, sel, "collapse") };
                                                        if (JS_IsFunction(ctx, col_fn)) {
                                                            let col_base = JS_DupValue(ctx, hit);
                                                            if (wtgTdTagIs(ctx, col_base, "HTML")) {
                                                                const b_el = unsafe { JS_GetPropertyStr(ctx, doc, "body") };
                                                                if (wtgIsObj(b_el)) {
                                                                    JS_FreeValue(ctx, col_base);
                                                                    col_base = b_el;
                                                                } else {
                                                                    JS_FreeValue(ctx, b_el);
                                                                }
                                                            }
                                                            if (!wtgTdTagIs(ctx, col_base, "HEAD")) {
                                                                const fc = unsafe { JS_GetPropertyStr(ctx, col_base, "firstChild") };
                                                                const col_target = if (wtgIsObj(fc)) fc else col_base;
                                                                const cargs: [2]JSValue = [col_target, jsInt(0)];
                                                                const cr = unsafe { JS_Call(ctx, col_fn, sel, 2, @ptrCast(&cargs[0])) };
                                                                if (jsIsException(cr)) wtgClearExc(ctx) else JS_FreeValue(ctx, cr);
                                                                JS_FreeValue(ctx, fc);
                                                            }
                                                            JS_FreeValue(ctx, col_base);
                                                        }
                                                        JS_FreeValue(ctx, col_fn);
                                                    }
                                                }
                                                if (jsIsException(sel)) wtgClearExc(ctx) else JS_FreeValue(ctx, sel);
                                            }
                                            JS_FreeValue(ctx, gs_fn);
                                        }
                                    }
                                }
                            }
                            unsafe {
                                * = JS_SetPropertyStr(ctx, td_state, "lastDownTarget", JS_DupValue(ctx, hit));
                                * = JS_SetPropertyStr(ctx, td_state, "lastDownButton", jsInt(btn));
                            }
                            if (!wtgTdIsConnected(ctx, hit)) {
                                wtgTdSyncHoverAtCurPos(ctx, alloc, win, doc, td_state);
                            }
                        }
                        }
                    }
                }
            } else if (std.mem.eql(u8, type_s, "pointerUp")) {
                const cx = wtgTdGetNumProp(ctx, td_state, "curX", 0.0);
                const cy = wtgTdGetNumProp(ctx, td_state, "curY", 0.0);
                if (is_touch_src) {
                    if (snap_track.len > 0) {
                        wtgTdReconcileSnapSuppressed(ctx, &snap_track);
                    }
                    if (wtgIsObj(touch_target)) {
                        * = wtgTdDispatchTouch(ctx, touch_win, global, touch_target, "touchend", cx, cy);
                        * = wtgTdDispatchMouse(ctx, touch_win, touch_target, "pointerup", true, true, cx, cy, 0, 0, 1, jsNull(), td_state);
                    }
                    touch_active = false;
                } else if (wtgIsObj(sb_target)) {
                    if (!sb_dragged) {
                        const ch = wtgTdGetNumProp(ctx, sb_target, "clientHeight", 100.0);
                        const sh = wtgTdGetNumProp(ctx, sb_target, "scrollHeight", 100.0);
                        const cur_st = wtgTdGetNumProp(ctx, sb_target, "scrollTop", 0.0);
                        const step = @max(40.0, ch * 0.8);
                        const next_st = @max(0.0, @min(sh - ch, cur_st + step));
                        unsafe { * = JS_SetPropertyStr(ctx, sb_target, "scrollTop", jsFloat(next_st)); }
                    }
                    JS_FreeValue(ctx, sb_target);
                    sb_target = jsNull();
                    sb_dragged = false;
                    const btn = @as(i32, @intFromFloat(wtgTdGetNumProp(ctx, act, "button", 0.0)));
                    const old_btns = @as(u32, @intFromFloat(wtgTdGetNumProp(ctx, td_state, "buttons", 0.0)));
                    const new_btns = old_btns & ~wtgTdButtonBit(btn);
                    unsafe { * = JS_SetPropertyStr(ctx, td_state, "buttons", jsInt(@as(i32, @intCast(new_btns)))); }
                } else {
                    const btn = @as(i32, @intFromFloat(wtgTdGetNumProp(ctx, act, "button", 0.0)));
                    const old_btns = @as(u32, @intFromFloat(wtgTdGetNumProp(ctx, td_state, "buttons", 0.0)));
                    const new_btns = old_btns & ~wtgTdButtonBit(btn);
                    unsafe { * = JS_SetPropertyStr(ctx, td_state, "buttons", jsInt(@as(i32, @intCast(new_btns)))); }
                    if (drag_started) {
                        if (drag_over_prevented && wtgIsObj(drag_over_target)) {
                            * = wtgTdDispatchDragEvent(ctx, win, drag_over_target, "drop", true, true, cx, cy, new_btns, jsNull(), drag_dt, td_state);
                        }
                        if (wtgIsObj(drag_source)) {
                            * = wtgTdDispatchDragEvent(ctx, win, drag_source, "dragend", true, false, cx, cy, new_btns, jsNull(), drag_dt, td_state);
                        }
                    }
                    JS_FreeValue(ctx, drag_source);
                    JS_FreeValue(ctx, drag_over_target);
                    JS_FreeValue(ctx, drag_dt);
                    drag_source = jsNull();
                    drag_over_target = jsNull();
                    drag_dt = jsNull();
                    drag_started = false;
                    drag_over_prevented = false;
                    if (wtgIsObj(cap_frame_doc)) {
                        const scx = cx - cap_frame_left;
                        const scy = cy - cap_frame_top;
                        const sub_hit = wtgTdHitTestDeep(ctx, alloc, cap_frame_doc, scx, scy);
                        defer JS_FreeValue(ctx, sub_hit);
                        const disp_t = if (wtgIsObj(sub_hit)) sub_hit else cap_down_target;
                        if (wtgIsObj(disp_t) && wtgIsObj(cap_frame_win)) {
                            * = wtgTdDispatchMouse(ctx, cap_frame_win, disp_t, "pointerup", true, true, scx, scy, btn, new_btns, 1, jsNull(), td_state);
                            * = wtgTdDispatchMouse(ctx, cap_frame_win, disp_t, "mouseup", true, true, scx, scy, btn, new_btns, 1, jsNull(), td_state);
                        }
                        JS_FreeValue(ctx, cap_frame_win);
                        JS_FreeValue(ctx, cap_frame_doc);
                        JS_FreeValue(ctx, cap_down_target);
                        cap_frame_win = jsNull();
                        cap_frame_doc = jsNull();
                        cap_down_target = jsNull();
                    } else {
                    const hit = wtgTdHitTestDeep(ctx, alloc, doc, cx, cy);
                    defer JS_FreeValue(ctx, hit);
                    wtgTdUpdateHover(ctx, alloc, win, td_state, hit, cx, cy, new_btns);
                    if (wtgIsObj(hit)) {
                        const last_down = unsafe { JS_GetPropertyStr(ctx, td_state, "lastDownTarget") };
                        const last_btn = @as(i32, @intFromFloat(wtgTdGetNumProp(ctx, td_state, "lastDownButton", -1.0)));
                        let click_target = jsNull();
                        if (last_btn == btn && wtgIsObj(last_down)) {
                            if (wtgSameObj(last_down, hit)) {
                                click_target = JS_DupValue(ctx, hit);
                            } else if (wtgTdIsConnected(ctx, last_down)) {
                                let c1 = wtgTdCollectAncestors(ctx, alloc, last_down);
                                defer wtgTdFreeChain(ctx, alloc, &c1);
                                let c2 = wtgTdCollectAncestors(ctx, alloc, hit);
                                defer wtgTdFreeChain(ctx, alloc, &c2);
                                for (anc of c1.items) {
                                    if (wtgTdChainContains(c2.items, anc)) {
                                        click_target = JS_DupValue(ctx, anc);
                                        break;
                                    }
                                }
                            }
                        }
                        defer JS_FreeValue(ctx, click_target);
                        const last_click_t = unsafe { JS_GetPropertyStr(ctx, td_state, "lastClickTarget") };
                        const last_click_b = @as(i32, @intFromFloat(wtgTdGetNumProp(ctx, td_state, "lastClickButton", -1.0)));
                        const prev_cc = @as(i32, @intFromFloat(wtgTdGetNumProp(ctx, td_state, "clickCount", 0.0)));
                        const up_detail: i32 = if (wtgIsObj(click_target) && wtgSameObj(click_target, last_click_t) && last_click_b == btn) (prev_cc + 1) else 1;
                        JS_FreeValue(ctx, last_click_t);

                        * = wtgTdDispatchMouse(ctx, win, hit, "pointerup", true, true, cx, cy, btn, new_btns, up_detail, jsNull(), td_state);
                        * = wtgTdDispatchMouse(ctx, win, hit, "mouseup", true, true, cx, cy, btn, new_btns, up_detail, jsNull(), td_state);
                        if (wtgIsObj(click_target)) {
                            unsafe {
                                * = JS_SetPropertyStr(ctx, td_state, "clickCount", jsInt(up_detail));
                                * = JS_SetPropertyStr(ctx, td_state, "lastClickTarget", JS_DupValue(ctx, click_target));
                                * = JS_SetPropertyStr(ctx, td_state, "lastClickButton", jsInt(btn));
                            }
                            if (btn == 0) {
                                * = wtgTdDispatchMouse(ctx, win, click_target, "click", true, true, cx, cy, btn, new_btns, up_detail, jsNull(), td_state);
                                wtgTdHandleDatalistOptionClick(ctx, global, doc, click_target);
                                if (up_detail == 2) {
                                    * = wtgTdDispatchMouse(ctx, win, click_target, "dblclick", true, true, cx, cy, btn, new_btns, 2, jsNull(), td_state);
                                }
                            } else {
                                if (btn == 2) {
                                    * = wtgTdDispatchMouse(ctx, win, click_target, "contextmenu", true, true, cx, cy, btn, new_btns, up_detail, jsNull(), td_state);
                                }
                                * = wtgTdDispatchMouse(ctx, win, click_target, "auxclick", true, true, cx, cy, btn, new_btns, up_detail, jsNull(), td_state);
                            }
                        }
                        JS_FreeValue(ctx, last_down);
                        // Sync hover after click/mouseup in case handler mutated layout/DOM under cursor
                        wtgTdSyncHoverAtCurPos(ctx, alloc, win, doc, td_state);
                    }
                    unsafe {
                        * = JS_SetPropertyStr(ctx, td_state, "lastDownTarget", jsNull());
                        * = JS_SetPropertyStr(ctx, td_state, "lastDownButton", jsInt(-1));
                    }
                    }
                }
            } else if (std.mem.eql(u8, type_s, "pause")) {
                if (!touch_active && !wtgIsObj(sb_target) && !wtgIsObj(cap_frame_doc)) {
                    wtgTdSyncHoverAtCurPos(ctx, alloc, win, doc, td_state);
                }
            } else if (std.mem.eql(u8, type_s, "keyDown") || std.mem.eql(u8, type_s, "keyUp")) {
                const is_down = std.mem.eql(u8, type_s, "keyDown");
                const val_v = unsafe { JS_GetPropertyStr(ctx, act, "value") };
                const val_s = wtgToSlice(ctx, alloc, val_v);
                JS_FreeValue(ctx, val_v);
                defer unsafe { alloc.free(val_s); }
                let key_name: []const u8 = val_s;
                if (std.mem.eql(u8, val_s, "\xee\x80\x88") || std.mem.eql(u8, val_s, "\xee\x81\x90") || std.mem.eql(u8, val_s, "Shift")) {
                    unsafe { * = JS_SetPropertyStr(ctx, td_state, "shiftKey", jsBool(is_down)); }
                    key_name = "Shift";
                } else if (std.mem.eql(u8, val_s, "\xee\x80\x89") || std.mem.eql(u8, val_s, "\xee\x81\x91") || std.mem.eql(u8, val_s, "Control")) {
                    unsafe { * = JS_SetPropertyStr(ctx, td_state, "ctrlKey", jsBool(is_down)); }
                    key_name = "Control";
                } else if (std.mem.eql(u8, val_s, "\xee\x80\x8a") || std.mem.eql(u8, val_s, "\xee\x81\x92") || std.mem.eql(u8, val_s, "Alt")) {
                    unsafe { * = JS_SetPropertyStr(ctx, td_state, "altKey", jsBool(is_down)); }
                    key_name = "Alt";
                } else if (std.mem.eql(u8, val_s, "\xee\x80\xbd") || std.mem.eql(u8, val_s, "\xee\x81\x93") || std.mem.eql(u8, val_s, "Meta")) {
                    unsafe { * = JS_SetPropertyStr(ctx, td_state, "metaKey", jsBool(is_down)); }
                    key_name = "Meta";
                } else if (std.mem.eql(u8, val_s, "\xee\x80\x83")) {
                    key_name = "Backspace";
                } else if (std.mem.eql(u8, val_s, "\xee\x80\x84")) {
                    key_name = "Tab";
                } else if (std.mem.eql(u8, val_s, "\xee\x80\x86") || std.mem.eql(u8, val_s, "\xee\x80\x87")) {
                    key_name = "Enter";
                } else if (std.mem.eql(u8, val_s, "\xee\x80\x8c")) {
                    key_name = "Escape";
                } else if (std.mem.eql(u8, val_s, "\xee\x80\x8d")) {
                    key_name = " ";
                } else if (std.mem.eql(u8, val_s, "\xee\x80\x8f")) {
                    key_name = "PageDown";
                } else if (std.mem.eql(u8, val_s, "\xee\x80\x8e")) {
                    key_name = "PageUp";
                } else if (std.mem.eql(u8, val_s, "\xee\x80\x90")) {
                    key_name = "End";
                } else if (std.mem.eql(u8, val_s, "\xee\x80\x91")) {
                    key_name = "Home";
                } else if (std.mem.eql(u8, val_s, "\xee\x80\x95")) {
                    key_name = "ArrowDown";
                } else if (std.mem.eql(u8, val_s, "\xee\x80\x93")) {
                    key_name = "ArrowUp";
                } else if (std.mem.eql(u8, val_s, "\xee\x80\x94")) {
                    key_name = "ArrowRight";
                } else if (std.mem.eql(u8, val_s, "\xee\x80\x92")) {
                    key_name = "ArrowLeft";
                } else if (std.mem.eql(u8, val_s, "\xee\x80\x97")) {
                    key_name = "Delete";
                }
                let k_win = JS_DupValue(ctx, win);
                let k_doc = JS_DupValue(ctx, doc);
                defer JS_FreeValue(ctx, k_win);
                defer JS_FreeValue(ctx, k_doc);
                let ktarget = unsafe { JS_GetPropertyStr(ctx, k_doc, "activeElement") };
                let kf_depth: u32 = 0;
                while (wtgIsObj(ktarget) && kf_depth < 8) : (kf_depth += 1) {
                    if (!wtgTdTagIs(ctx, ktarget, "IFRAME")) break;
                    let cdoc = unsafe { JS_GetPropertyStr(ctx, ktarget, "_contentDocument") };
                    if (!wtgIsObj(cdoc)) {
                        JS_FreeValue(ctx, cdoc);
                        cdoc = unsafe { JS_GetPropertyStr(ctx, ktarget, "contentDocument") };
                    }
                    if (!wtgIsObj(cdoc) || wtgSameObj(cdoc, k_doc)) {
                        JS_FreeValue(ctx, cdoc);
                        break;
                    }
                    let cwin = unsafe { JS_GetPropertyStr(ctx, ktarget, "_contentWindow") };
                    if (!wtgIsObj(cwin)) {
                        JS_FreeValue(ctx, cwin);
                        cwin = unsafe { JS_GetPropertyStr(ctx, ktarget, "contentWindow") };
                    }
                    if (!wtgIsObj(cwin)) {
                        JS_FreeValue(ctx, cwin);
                        cwin = unsafe { JS_GetPropertyStr(ctx, cdoc, "defaultView") };
                    }
                    if (!wtgIsObj(cwin)) {
                        JS_FreeValue(ctx, cwin);
                        cwin = JS_DupValue(ctx, k_win);
                    }
                    let inner_ae = unsafe { JS_GetPropertyStr(ctx, cdoc, "activeElement") };
                    if (!wtgIsObj(inner_ae)) {
                        JS_FreeValue(ctx, inner_ae);
                        inner_ae = unsafe { JS_GetPropertyStr(ctx, cdoc, "body") };
                    }
                    if (!wtgIsObj(inner_ae)) {
                        JS_FreeValue(ctx, inner_ae);
                        inner_ae = JS_DupValue(ctx, cwin);
                    }
                    JS_FreeValue(ctx, k_doc);
                    k_doc = cdoc;
                    JS_FreeValue(ctx, k_win);
                    k_win = cwin;
                    JS_FreeValue(ctx, ktarget);
                    ktarget = inner_ae;
                }
                if (!wtgIsObj(ktarget)) {
                    JS_FreeValue(ctx, ktarget);
                    ktarget = unsafe { JS_GetPropertyStr(ctx, k_doc, "body") };
                }
                if (!wtgIsObj(ktarget)) {
                    JS_FreeValue(ctx, ktarget);
                    ktarget = JS_DupValue(ctx, k_win);
                }
                defer JS_FreeValue(ctx, ktarget);
                const disp_key_fn = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_dispatch_key_event") };
                defer JS_FreeValue(ctx, disp_key_fn);
                if (JS_IsFunction(ctx, disp_key_fn)) {
                    const alt_b = wtgTdGetBoolProp(ctx, td_state, "altKey");
                    const ctrl_b = wtgTdGetBoolProp(ctx, td_state, "ctrlKey");
                    const meta_b = wtgTdGetBoolProp(ctx, td_state, "metaKey");
                    const shift_b = wtgTdGetBoolProp(ctx, td_state, "shiftKey");
                    const mods: i32 = (if (alt_b) @as(i32, 1) else 0) |
                        (if (ctrl_b) @as(i32, 2) else 0) |
                        (if (meta_b) @as(i32, 4) else 0) |
                        (if (shift_b) @as(i32, 8) else 0);
                    const ev_type = jsNewString(ctx, if (is_down) "keydown" else "keyup");
                    const k_js = jsNewString(ctx, key_name);
                    const c_js = jsNewString(ctx, key_name);
                    defer JS_FreeValue(ctx, ev_type);
                    defer JS_FreeValue(ctx, k_js);
                    defer JS_FreeValue(ctx, c_js);
                    const dargs: [5]JSValue = [ev_type, k_js, c_js, jsInt(mods), jsBool(false)];
                    const dr = unsafe { JS_Call(ctx, disp_key_fn, global, 5, @ptrCast(&dargs[0])) };
                    if (jsIsException(dr)) wtgClearExc(ctx) else JS_FreeValue(ctx, dr);
                    if (is_down && !ctrl_b && !meta_b && (key_name.len == 1 || std.mem.eql(u8, key_name, "Enter"))) {
                        const kp_type = jsNewString(ctx, "keypress");
                        defer JS_FreeValue(ctx, kp_type);
                        const kp_args: [5]JSValue = [kp_type, k_js, c_js, jsInt(mods), jsBool(false)];
                        const kpr = unsafe { JS_Call(ctx, disp_key_fn, global, 5, @ptrCast(&kp_args[0])) };
                        if (jsIsException(kpr)) wtgClearExc(ctx) else JS_FreeValue(ctx, kpr);
                    }
                    const not_prev = !wtgTdGetBoolProp(ctx, global, "__capsurf_last_key_prevented");
                    if (is_down && not_prev) {
                        wtgTdScrollForKey(ctx, alloc, k_win, k_doc, global, ktarget, key_name);
                    }
                } else {
                    const kdisp = unsafe { JS_GetPropertyStr(ctx, ktarget, "dispatchEvent") };
                    defer JS_FreeValue(ctx, kdisp);
                    const kctor = unsafe { JS_GetPropertyStr(ctx, k_win, "KeyboardEvent") };
                    defer JS_FreeValue(ctx, kctor);
                    let not_canceled = true;
                    if (JS_IsFunction(ctx, kdisp) && JS_IsFunction(ctx, kctor)) {
                        const kinit = JS_NewObject(ctx);
                        defer JS_FreeValue(ctx, kinit);
                        unsafe {
                            * = JS_SetPropertyStr(ctx, kinit, "key", jsNewString(ctx, key_name));
                            * = JS_SetPropertyStr(ctx, kinit, "bubbles", jsBool(true));
                            * = JS_SetPropertyStr(ctx, kinit, "cancelable", jsBool(true));
                            * = JS_SetPropertyStr(ctx, kinit, "ctrlKey", jsBool(wtgTdGetBoolProp(ctx, td_state, "ctrlKey")));
                            * = JS_SetPropertyStr(ctx, kinit, "shiftKey", jsBool(wtgTdGetBoolProp(ctx, td_state, "shiftKey")));
                            * = JS_SetPropertyStr(ctx, kinit, "altKey", jsBool(wtgTdGetBoolProp(ctx, td_state, "altKey")));
                            * = JS_SetPropertyStr(ctx, kinit, "metaKey", jsBool(wtgTdGetBoolProp(ctx, td_state, "metaKey")));
                        }
                        const ktype = jsNewString(ctx, if (is_down) "keydown" else "keyup");
                        defer JS_FreeValue(ctx, ktype);
                        const kargs: [2]JSValue = [ktype, kinit];
                        const kev = unsafe { JS_CallConstructor(ctx, kctor, 2, @ptrCast(&kargs[0])) };
                        if (!jsIsException(kev)) {
                            const kd_args: [1]JSValue = [kev];
                            const kr = unsafe { JS_Call(ctx, kdisp, ktarget, 1, @ptrCast(&kd_args[0])) };
                            if (jsIsException(kr)) wtgClearExc(ctx) else JS_FreeValue(ctx, kr);
                            not_canceled = !wtgTdGetBoolProp(ctx, kev, "defaultPrevented");
                            JS_FreeValue(ctx, kev);
                        } else {
                            wtgClearExc(ctx);
                        }
                    }
                    if (is_down && not_canceled) {
                        wtgTdScrollForKey(ctx, alloc, k_win, k_doc, global, ktarget, key_name);
                    }
                }
            } else if (std.mem.eql(u8, type_s, "scroll")) {
                const off_x = wtgTdGetNumProp(ctx, act, "x", 0.0);
                const off_y = wtgTdGetNumProp(ctx, act, "y", 0.0);
                const delta_x = wtgTdGetNumProp(ctx, act, "deltaX", 0.0);
                const delta_y = wtgTdGetNumProp(ctx, act, "deltaY", 0.0);

                let target_x = off_x;
                let target_y = off_y;
                let origin_win = JS_DupValue(ctx, win);
                let origin_doc = JS_DupValue(ctx, doc);
                defer JS_FreeValue(ctx, origin_win);
                defer JS_FreeValue(ctx, origin_doc);

                const origin = unsafe { JS_GetPropertyStr(ctx, act, "origin") };
                defer JS_FreeValue(ctx, origin);
                const origin_is_obj = wtgIsObj(origin);
                if (origin_is_obj) {
                    const od = unsafe { JS_GetPropertyStr(ctx, origin, "ownerDocument") };
                    if (wtgIsObj(od)) {
                        JS_FreeValue(ctx, origin_doc);
                        origin_doc = od;
                        const dv = unsafe { JS_GetPropertyStr(ctx, origin_doc, "defaultView") };
                        if (wtgIsObj(dv)) {
                            JS_FreeValue(ctx, origin_win);
                            origin_win = dv;
                        } else {
                            JS_FreeValue(ctx, dv);
                        }
                    } else {
                        JS_FreeValue(ctx, od);
                    }
                    const gbcr = unsafe { JS_GetPropertyStr(ctx, origin, "getBoundingClientRect") };
                    if (JS_IsFunction(ctx, gbcr)) {
                        let no_args: [1]JSValue = [jsUndefined()];
                        const rect = unsafe { JS_Call(ctx, gbcr, origin, 0, @ptrCast(&no_args[0])) };
                        if (!jsIsException(rect) && wtgIsObj(rect)) {
                            const rl = wtgTdGetNumProp(ctx, rect, "left", 0.0);
                            const rt = wtgTdGetNumProp(ctx, rect, "top", 0.0);
                            const rw = wtgTdGetNumProp(ctx, rect, "width", 0.0);
                            const rh = wtgTdGetNumProp(ctx, rect, "height", 0.0);
                            const vw = wtgTdGetNumProp(ctx, origin_win, "innerWidth", 800.0);
                            const vh = wtgTdGetNumProp(ctx, origin_win, "innerHeight", 600.0);
                            const cl = @max(0.0, rl);
                            const cr = @min(vw, rl + rw);
                            const ct = @max(0.0, rt);
                            const cb = @min(vh, rt + rh);
                            const cx0 = if (cr > cl) (cl + cr) * 0.5 else rl + rw * 0.5;
                            const cy0 = if (cb > ct) (ct + cb) * 0.5 else rt + rh * 0.5;
                            target_x = cx0 + off_x;
                            target_y = cy0 + off_y;
                        } else {
                            wtgClearExc(ctx);
                        }
                        JS_FreeValue(ctx, rect);
                    }
                    JS_FreeValue(ctx, gbcr);
                }

                let cur_client_x = target_x;
                let cur_client_y = target_y;
                let wheel_related_target = jsNull();
                defer JS_FreeValue(ctx, wheel_related_target);
                if (!wtgTdIsWheelTargetValid(ctx, alloc, wheel_tx_win, global, wheel_tx_target, wheel_tx_parent, wheel_tx_prev)) {
                    JS_FreeValue(ctx, wheel_tx_target);
                    JS_FreeValue(ctx, wheel_tx_win);
                    JS_FreeValue(ctx, wheel_tx_doc);
                    JS_FreeValue(ctx, wheel_tx_parent);
                    JS_FreeValue(ctx, wheel_tx_prev);
                    let rfi: usize = 0;
                    while (rfi < wheel_tx_frame_depth) : (rfi += 1) {
                        JS_FreeValue(ctx, wheel_tx_frames[rfi]);
                        JS_FreeValue(ctx, wheel_tx_frame_wins[rfi]);
                        JS_FreeValue(ctx, wheel_tx_frame_docs[rfi]);
                        wheel_tx_frames[rfi] = jsNull();
                        wheel_tx_frame_wins[rfi] = jsNull();
                        wheel_tx_frame_docs[rfi] = jsNull();
                    }
                    wheel_tx_frame_depth = 0;
                    wheel_tx_target = jsNull();
                    wheel_tx_win = JS_DupValue(ctx, origin_win);
                    wheel_tx_doc = JS_DupValue(ctx, origin_doc);
                    wheel_tx_parent = jsNull();
                    wheel_tx_prev = jsNull();

                    let hit = wtgTdHitTestDeep(ctx, alloc, wheel_tx_doc, cur_client_x, cur_client_y);
                    if (!wtgIsObj(hit) && origin_is_obj) {
                        JS_FreeValue(ctx, hit);
                        hit = JS_DupValue(ctx, origin);
                    }
                    // Route into nested iframes if hit target is an iframe element
                    while (wtgIsObj(hit) && wheel_tx_frame_depth < 8) {
                        let cdoc = unsafe { JS_GetPropertyStr(ctx, hit, "_contentDocument") };
                        if (!wtgIsObj(cdoc)) {
                            JS_FreeValue(ctx, cdoc);
                            cdoc = unsafe { JS_GetPropertyStr(ctx, hit, "contentDocument") };
                        }
                        if (!wtgIsObj(cdoc) || wtgSameObj(cdoc, wheel_tx_doc)) {
                            JS_FreeValue(ctx, cdoc);
                            break;
                        }
                        let cwin = unsafe { JS_GetPropertyStr(ctx, hit, "_contentWindow") };
                        if (!wtgIsObj(cwin)) {
                            JS_FreeValue(ctx, cwin);
                            cwin = unsafe { JS_GetPropertyStr(ctx, hit, "contentWindow") };
                        }
                        if (!wtgIsObj(cwin)) {
                            JS_FreeValue(ctx, cwin);
                            cwin = unsafe { JS_GetPropertyStr(ctx, cdoc, "defaultView") };
                        }
                        if (!wtgIsObj(cwin)) {
                            JS_FreeValue(ctx, cwin);
                            cwin = JS_DupValue(ctx, wheel_tx_win);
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

                        wheel_tx_frames[wheel_tx_frame_depth] = hit;
                        wheel_tx_frame_wins[wheel_tx_frame_depth] = wheel_tx_win;
                        wheel_tx_frame_docs[wheel_tx_frame_depth] = wheel_tx_doc;
                        wheel_tx_frame_depth += 1;

                        cur_client_x -= fl;
                        cur_client_y -= ft;
                        wheel_tx_doc = cdoc;
                        wheel_tx_win = cwin;
                        hit = wtgTdHitTestDeep(ctx, alloc, wheel_tx_doc, cur_client_x, cur_client_y);
                        // Guard against iframe elementFromPoint leaking hits from the parent document
                        if (wtgIsObj(hit)) {
                            const h_od = unsafe { JS_GetPropertyStr(ctx, hit, "ownerDocument") };
                            const wrong_doc = wtgIsObj(h_od) && !wtgSameObj(h_od, wheel_tx_doc);
                            JS_FreeValue(ctx, h_od);
                            if (wrong_doc) {
                                JS_FreeValue(ctx, hit);
                                let fb = unsafe { JS_GetPropertyStr(ctx, wheel_tx_doc, "body") };
                                if (!wtgIsObj(fb)) {
                                    JS_FreeValue(ctx, fb);
                                    fb = unsafe { JS_GetPropertyStr(ctx, wheel_tx_doc, "documentElement") };
                                }
                                hit = fb;
                                break;
                            }
                        }
                    }
                    // Wheel event transactions target elements, not text nodes
                    if (wtgIsObj(hit) && wtgTdGetNumProp(ctx, hit, "nodeType", 1.0) != 1.0) {
                        const pe = unsafe { JS_GetPropertyStr(ctx, hit, "parentElement") };
                        if (wtgIsObj(pe)) {
                            JS_FreeValue(ctx, hit);
                            hit = pe;
                        } else {
                            JS_FreeValue(ctx, pe);
                        }
                    }
                    wheel_tx_target = hit;
                    if (wtgIsObj(wheel_tx_target)) {
                        wheel_tx_parent = unsafe { JS_GetPropertyStr(ctx, wheel_tx_target, "parentNode") };
                        wheel_tx_prev = unsafe { JS_GetPropertyStr(ctx, wheel_tx_target, "previousSibling") };
                    }
                    wheel_related_target = JS_DupValue(ctx, wheel_tx_target);
                } else {
                    if (wheel_tx_frame_depth == 0) {
                        const cur_hit = wtgTdHitTestDeep(ctx, alloc, wheel_tx_doc, cur_client_x, cur_client_y);
                        if (wtgIsObj(cur_hit)) {
                            wheel_related_target = cur_hit;
                        } else {
                            JS_FreeValue(ctx, cur_hit);
                            wheel_related_target = JS_DupValue(ctx, wheel_tx_target);
                        }
                    } else {
                        wheel_related_target = JS_DupValue(ctx, wheel_tx_target);
                    }
                }

                if (wtgIsObj(wheel_tx_target)) {
                    const not_canceled = wtgTdDispatchWheel(
                        ctx,
                        wheel_tx_win,
                        global,
                        wheel_tx_target,
                        wheel_related_target,
                        cur_client_x,
                        cur_client_y,
                        delta_x,
                        delta_y,
                        td_state,
                    );
                    if (std.c.getenv("WPT_DEBUG_SCROLL") != null) {
                        const tg_v = unsafe { JS_GetPropertyStr(ctx, wheel_tx_target, "tagName") };
                        const id_v = unsafe { JS_GetPropertyStr(ctx, wheel_tx_target, "id") };
                        let tg_len: usize = 0;
                        let id_len: usize = 0;
                        const tg_p = JS_ToCStringLen2(ctx, &tg_len, tg_v, 0);
                        const id_p = JS_ToCStringLen2(ctx, &id_len, id_v, 0);
                        const tg_s = if (tg_p != null) unsafe { tg_p.?[0..tg_len] } else "";
                        const id_s = if (id_p != null) unsafe { id_p.?[0..id_len] } else "";
                        std.debug.print("[WPT_SCROLL] action target=({d},{d}) local=({d},{d}) delta=({d},{d}) depth={d} origin_obj={} hit=<{s}#{s}> not_canceled={}\n", .{ target_x, target_y, cur_client_x, cur_client_y, delta_x, delta_y, wheel_tx_frame_depth, origin_is_obj, tg_s, id_s, not_canceled });
                        if (tg_p != null) JS_FreeCString(ctx, tg_p);
                        if (id_p != null) JS_FreeCString(ctx, id_p);
                        JS_FreeValue(ctx, tg_v);
                        JS_FreeValue(ctx, id_v);
                    }
                    if (not_canceled) {
                        wtgTdPerformWheelScroll(
                            ctx,
                            alloc,
                            wheel_tx_win,
                            wheel_tx_doc,
                            global,
                            wheel_tx_target,
                            delta_x,
                            delta_y,
                            wheel_tx_frames[0..wheel_tx_frame_depth],
                            wheel_tx_frame_wins[0..wheel_tx_frame_depth],
                            wheel_tx_frame_docs[0..wheel_tx_frame_depth],
                        );
                    }
                }
            }
        }
    }

    return jsUndefined();
}

@c fn wtgTdInternalGet(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    * = magic;
    const state = unsafe { func_data[0] };
    return unsafe { JS_GetPropertyStr(ctx, state, "val") };
}

@c fn wtgBidiLogUnsubscribe(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    * = magic;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const st = unsafe { func_data[0] };
    const flag = unsafe { func_data[1] };
    const done_v = unsafe { JS_GetPropertyStr(ctx, flag, "done") };
    const already = jsToBool(ctx, done_v);
    JS_FreeValue(ctx, done_v);
    if (!already) {
        unsafe { * = JS_SetPropertyStr(ctx, flag, "done", jsBool(true)); }
        const subs_v = unsafe { JS_GetPropertyStr(ctx, st, "subs") };
        let subs: i32 = 0;
        * = JS_ToInt32(ctx, &subs, subs_v);
        JS_FreeValue(ctx, subs_v);
        if (subs > 0) {
            unsafe { * = JS_SetPropertyStr(ctx, st, "subs", jsInt(subs - 1)); }
        }
    }
    return wtgPromiseResolve(ctx, global, jsUndefined());
}

@c fn wtgBidiLogSubscribe(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const st = wtgGetBidiLogState(ctx, global, true);
    defer JS_FreeValue(ctx, st);
    const subs_v = unsafe { JS_GetPropertyStr(ctx, st, "subs") };
    let subs: i32 = 0;
    * = JS_ToInt32(ctx, &subs, subs_v);
    JS_FreeValue(ctx, subs_v);
    unsafe { * = JS_SetPropertyStr(ctx, st, "subs", jsInt(subs + 1)); }

    const flag = JS_NewObject(ctx);
    unsafe { * = JS_SetPropertyStr(ctx, flag, "done", jsBool(false)); }
    defer JS_FreeValue(ctx, flag);
    let fd: [2]JSValue = [ st, flag ];
    const unsub = unsafe { JS_NewCFunctionData2(ctx, wtgBidiLogUnsubscribe, "unsubscribe", 0, 0, 2, @ptrCast(&fd[0])) };
    defer JS_FreeValue(ctx, unsub);
    return wtgPromiseResolve(ctx, global, unsub);
}

@c fn wtgBidiLogRemoveListener(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    * = magic;
    const st = unsafe { func_data[0] };
    const cb = unsafe { func_data[1] };
    const listeners = unsafe { JS_GetPropertyStr(ctx, st, "listeners") };
    defer JS_FreeValue(ctx, listeners);
    if (!wtgIsObj(listeners)) return jsUndefined();
    const index_of = unsafe { JS_GetPropertyStr(ctx, listeners, "indexOf") };
    defer JS_FreeValue(ctx, index_of);
    const splice_fn = unsafe { JS_GetPropertyStr(ctx, listeners, "splice") };
    defer JS_FreeValue(ctx, splice_fn);
    if (JS_IsFunction(ctx, index_of) && JS_IsFunction(ctx, splice_fn)) {
        const io_args: [1]JSValue = [ cb ];
        const idx_v = unsafe { JS_Call(ctx, index_of, listeners, 1, @ptrCast(&io_args[0])) };
        let idx: i32 = -1;
        if (!jsIsException(idx_v)) {
            * = JS_ToInt32(ctx, &idx, idx_v);
            JS_FreeValue(ctx, idx_v);
        } else {
            wtgClearExc(ctx);
        }
        if (idx >= 0) {
            const sp_args: [2]JSValue = [ jsInt(idx), jsInt(1) ];
            const r = unsafe { JS_Call(ctx, splice_fn, listeners, 2, @ptrCast(&sp_args[0])) };
            if (jsIsException(r)) wtgClearExc(ctx) else JS_FreeValue(ctx, r);
        }
    }
    return jsUndefined();
}

@c fn wtgBidiLogOn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const st = wtgGetBidiLogState(ctx, global, true);
    defer JS_FreeValue(ctx, st);
    const cb = wtgGetArg(argc, argv, 0);
    if (JS_IsFunction(ctx, cb)) {
        const listeners = unsafe { JS_GetPropertyStr(ctx, st, "listeners") };
        defer JS_FreeValue(ctx, listeners);
        if (wtgIsObj(listeners)) {
            const push_fn = unsafe { JS_GetPropertyStr(ctx, listeners, "push") };
            defer JS_FreeValue(ctx, push_fn);
            if (JS_IsFunction(ctx, push_fn)) {
                const p_args: [1]JSValue = [ cb ];
                const r = unsafe { JS_Call(ctx, push_fn, listeners, 1, @ptrCast(&p_args[0])) };
                if (jsIsException(r)) wtgClearExc(ctx) else JS_FreeValue(ctx, r);
            }
        }
    }
    let fd: [2]JSValue = [ st, cb ];
    return unsafe { JS_NewCFunctionData2(ctx, wtgBidiLogRemoveListener, "removeListener", 0, 0, 2, @ptrCast(&fd[0])) };
}

@c fn wtgTdInternalSet(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = magic;
    const state = unsafe { func_data[0] };
    const v = wtgGetArg(argc, argv, 0);
    unsafe { * = JS_SetPropertyStr(ctx, state, "val", JS_DupValue(ctx, v)); }

    if (wtgIsObj(v)) {
        const wrapped_flag = unsafe { JS_GetPropertyStr(ctx, v, "__capsurf_wrapped") };
        const already = jsToBool(ctx, wrapped_flag);
        JS_FreeValue(ctx, wrapped_flag);

        // Preserve WPT native runner's automation hooks when testdriver.js replaces window.test_driver_internal.
        const global = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, global);
        const td_sk = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_test_driver_send_keys") };
        const td_cl = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_test_driver_click") };
        const td_as = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_test_driver_action_sequence") };
        const td_bl = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_test_driver_bless") };
        const td_gl = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_test_driver_get_computed_label") };
        const td_gr = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_test_driver_get_computed_role") };
        const td_sp = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_test_driver_set_permission") };
        const td_fr = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_test_driver_freeze") };
        if (JS_IsFunction(ctx, td_sk) || JS_IsFunction(ctx, td_cl) || JS_IsFunction(ctx, td_as) || JS_IsFunction(ctx, td_bl) || JS_IsFunction(ctx, td_gl) || JS_IsFunction(ctx, td_gr) || JS_IsFunction(ctx, td_sp) || JS_IsFunction(ctx, td_fr)) {
            unsafe { * = JS_SetPropertyStr(ctx, v, "in_automation", jsBool(true)); }
        }
        if (JS_IsFunction(ctx, td_sk)) {
            unsafe { * = JS_SetPropertyStr(ctx, v, "send_keys", td_sk); }
        } else {
            JS_FreeValue(ctx, td_sk);
        }
        if (!already && JS_IsFunction(ctx, td_cl)) {
            unsafe { * = JS_SetPropertyStr(ctx, v, "click", td_cl); }
        } else {
            JS_FreeValue(ctx, td_cl);
        }
        if (!already && JS_IsFunction(ctx, td_as)) {
            unsafe { * = JS_SetPropertyStr(ctx, v, "action_sequence", td_as); }
        } else {
            JS_FreeValue(ctx, td_as);
        }
        if (!already && JS_IsFunction(ctx, td_bl)) {
            unsafe { * = JS_SetPropertyStr(ctx, v, "bless", td_bl); }
        } else {
            JS_FreeValue(ctx, td_bl);
        }
        if (!already && JS_IsFunction(ctx, td_gl)) {
            unsafe { * = JS_SetPropertyStr(ctx, v, "get_computed_label", td_gl); }
        } else {
            JS_FreeValue(ctx, td_gl);
        }
        if (!already && JS_IsFunction(ctx, td_gr)) {
            unsafe { * = JS_SetPropertyStr(ctx, v, "get_computed_role", td_gr); }
        } else {
            JS_FreeValue(ctx, td_gr);
        }
        if (JS_IsFunction(ctx, td_sp)) {
            unsafe { * = JS_SetPropertyStr(ctx, v, "set_permission", td_sp); }
        } else {
            JS_FreeValue(ctx, td_sp);
        }
        if (JS_IsFunction(ctx, td_fr)) {
            unsafe { * = JS_SetPropertyStr(ctx, v, "freeze", td_fr); }
        } else {
            JS_FreeValue(ctx, td_fr);
        }

        const orig_click = unsafe { JS_GetPropertyStr(ctx, v, "click") };
        const orig_as = unsafe { JS_GetPropertyStr(ctx, v, "action_sequence") };
        const orig_sk = unsafe { JS_GetPropertyStr(ctx, v, "send_keys") };
        if (!already && (JS_IsFunction(ctx, orig_click) || JS_IsFunction(ctx, orig_as) || JS_IsFunction(ctx, orig_sk))) {
            unsafe { * = JS_SetPropertyStr(ctx, v, "__capsurf_wrapped", jsBool(true)); }
            if (JS_IsFunction(ctx, orig_click)) {
                let fd: [2]JSValue = [ v, orig_click ];
                const new_click = unsafe { JS_NewCFunctionData2(ctx, wtgTdClick, "click", 2, 0, 2, @ptrCast(&fd[0])) };
                unsafe { * = JS_SetPropertyStr(ctx, v, "click", new_click); }
            }
            if (JS_IsFunction(ctx, orig_as)) {
                let fd_as: [2]JSValue = [ v, orig_as ];
                const new_as = unsafe { JS_NewCFunctionData2(ctx, wtgTdActionSequence, "action_sequence", 2, 0, 2, @ptrCast(&fd_as[0])) };
                unsafe { * = JS_SetPropertyStr(ctx, v, "action_sequence", new_as); }
            }
            if (JS_IsFunction(ctx, orig_sk)) {
                let fd_sk: [2]JSValue = [ v, orig_sk ];
                const new_sk = unsafe { JS_NewCFunctionData2(ctx, wtgTdSendKeys, "send_keys", 2, 0, 2, @ptrCast(&fd_sk[0])) };
                unsafe { * = JS_SetPropertyStr(ctx, v, "send_keys", new_sk); }
            }
        }
        JS_FreeValue(ctx, orig_click);
        JS_FreeValue(ctx, orig_as);
        JS_FreeValue(ctx, orig_sk);

        const bidi_obj = unsafe { JS_GetPropertyStr(ctx, v, "bidi") };
        if (wtgIsObj(bidi_obj)) {
            const log_obj = unsafe { JS_GetPropertyStr(ctx, bidi_obj, "log") };
            if (wtgIsObj(log_obj)) {
                const ea_obj = unsafe { JS_GetPropertyStr(ctx, log_obj, "entry_added") };
                if (wtgIsObj(ea_obj)) {
                    const sub_fn = unsafe { JS_NewCFunction2(ctx, wtgBidiLogSubscribe, "subscribe", 1, JS_CFUNC_generic, 0) };
                    const on_fn = unsafe { JS_NewCFunction2(ctx, wtgBidiLogOn, "on", 1, JS_CFUNC_generic, 0) };
                    unsafe {
                        * = JS_SetPropertyStr(ctx, ea_obj, "subscribe", sub_fn);
                        * = JS_SetPropertyStr(ctx, ea_obj, "on", on_fn);
                    }
                }
                JS_FreeValue(ctx, ea_obj);
            }
            JS_FreeValue(ctx, log_obj);
        }
        JS_FreeValue(ctx, bidi_obj);
    }
    return jsUndefined();
}

pub fn installTestDriverInternal(ctx: *JSContext, global: JSValue) {
    const gt = unsafe { JS_GetPropertyStr(ctx, global, "globalThis") };
    defer JS_FreeValue(ctx, gt);
    if (!wtgIsObj(gt)) return;

    const desc = wtgGetOwnPropDesc(ctx, global, gt, "test_driver_internal");
    const has_desc = !jsIsUndefined(desc) && !jsIsNull(desc);
    JS_FreeValue(ctx, desc);
    if (has_desc) return;

    const state = JS_NewObject(ctx);
    unsafe { * = JS_SetPropertyStr(ctx, state, "val", jsUndefined()); }
    let s_arr: [1]JSValue = [ state ];
    const g = unsafe { JS_NewCFunctionData2(ctx, wtgTdInternalGet, "get test_driver_internal", 0, 0, 1, @ptrCast(&s_arr[0])) };
    const s = unsafe { JS_NewCFunctionData2(ctx, wtgTdInternalSet, "set test_driver_internal", 1, 0, 1, @ptrCast(&s_arr[0])) };
    JS_FreeValue(ctx, state);
    const atom = JS_NewAtom(ctx, "test_driver_internal");
    // Non-configurable so wpt_native_runner's Object.defineProperty falls back to assignment,
    // keeping wtgTdInternalSet active for testdriver.js's bidi.log.entry_added injection.
    const r = JS_DefinePropertyGetSet(ctx, gt, atom, g, s, JS_PROP_ENUMERABLE);
    if (r < 0) wtgClearExc(ctx);
    JS_FreeAtom(ctx, atom);
}

