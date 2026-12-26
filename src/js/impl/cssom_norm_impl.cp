// src/js/impl/cssom_norm_impl.cp
// QuickJS C-ABI facade for CSSOM specified value normalization, shorthand expansion,
// and shorthand serialization. Delegates implementation to modular `cssom_norm/*.cp`
// backed by `cap:css` (`shorthand.cp`, `shapes.cp`, `color4.cp`, `mathAstCore.cp`,
// `gridTemplate.cp`, `ident.cp`).

import { ManagedVec } from "cap:col";

import {
    JSContext,
    JSValue,
    JS_TAG_STRING,
    JS_TAG_UNDEFINED,
    JS_TAG_NULL,
    JS_GetGlobalObject,
    JS_SetPropertyUint32,
    JS_NewArray,
    JS_IsFunction,
    JS_Call,
    JS_ToCStringLen2,
    JS_FreeCString,
    JS_FreeValue,
    JS_DupValue,
    jsNull,
    jsUndefined,
    jsNewString,
    defineMethod,
} from "../qjs_engine.cp";

import { NormCtx, startsWithIgnoreCase, jsValToAllocSlice } from "./cssom_norm/common.cp";
import { canonicalizeDisplayValue } from "./cssom_norm/color_shape.cp";
import { normalizeCssSpecifiedValue } from "./cssom_norm/specified.cp";
import {
    getShorthandLonghands,
    expandCssShorthandLocal,
    serializeExpandedShorthandVals,
} from "./cssom_norm/shorthand.cp";

fn callGetValAppend(nctx: NormCtx, key: []const u8, get_val_fn: JSValue, prop: []const u8, out_list: *ManagedVec<[]const u8>): bool {
    const a0 = jsNewString(nctx.ctx, prop);
    defer JS_FreeValue(nctx.ctx, a0);
    let args: [1]JSValue = [ a0 ];
    const res = JS_Call(nctx.ctx, get_val_fn, nctx.global_obj, 1, unsafe { @ptrCast(&args[0]) });
    defer JS_FreeValue(nctx.ctx, res);
    if (res.tag != JS_TAG_STRING) return false;
    const v = jsValToAllocSlice(nctx.ctx, res, nctx.alloc) ?? return false;
    if (v.len == 0 && !(std.mem.eql(u8, key, "font") && std.mem.eql(u8, prop, "font-size"))) return false;
    out_list.push(v) catch return false;
    return true;
}

@c fn qjs_canonicalizeDisplayValue(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsNewString(ctx, "");
    const arg0 = unsafe { argv[0] };
    if (arg0.tag == JS_TAG_UNDEFINED || arg0.tag == JS_TAG_NULL) return jsNewString(ctx, "");
    let arena = std.heap.ArenaAllocator.init(std.heap.c_allocator);
    defer arena.deinit();
    const alloc = arena.allocator();
    const raw = jsValToAllocSlice(ctx, arg0, alloc) ?? return jsNewString(ctx, "");
    return jsNewString(ctx, canonicalizeDisplayValue(alloc, raw));
}

@c fn qjs_normalizeCssSpecifiedValue(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsUndefined();
    const arg0 = unsafe { argv[0] };
    const arg1 = unsafe { argv[1] };
    if (arg1.tag == JS_TAG_UNDEFINED || arg1.tag == JS_TAG_NULL) return JS_DupValue(ctx, arg1);
    if (arg1.tag == JS_TAG_STRING) {
        let fast_len: usize = 0;
        const fast_ptr = JS_ToCStringLen2(ctx, &fast_len, arg1, 0);
        if (fast_ptr != null) {
            defer JS_FreeCString(ctx, fast_ptr);
            if (fast_len >= 4 && fast_len <= 7) {
                const fast_s = unsafe { fast_ptr.?[0..fast_len] };
                if (std.mem.eql(u8, fast_s, "none") || std.mem.eql(u8, fast_s, "normal") || std.mem.eql(u8, fast_s, "auto") ||
                    std.mem.eql(u8, fast_s, "initial") || std.mem.eql(u8, fast_s, "inherit") || std.mem.eql(u8, fast_s, "unset")) {
                    return JS_DupValue(ctx, arg1);
                }
            }
        }
    }
    let arena = std.heap.ArenaAllocator.init(std.heap.c_allocator);
    defer arena.deinit();
    const alloc = arena.allocator();
    const key = jsValToAllocSlice(ctx, arg0, alloc) ?? return JS_DupValue(ctx, arg1);
    const raw = jsValToAllocSlice(ctx, arg1, alloc) ?? return JS_DupValue(ctx, arg1);
    if (raw.len == 0 || startsWithIgnoreCase(key, "--")) return JS_DupValue(ctx, arg1);
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const nctx = NormCtx{ ctx: ctx, global_obj: g, alloc: alloc };
    return jsNewString(ctx, normalizeCssSpecifiedValue(nctx, key, raw));
}

@c fn qjs_expandCssShorthand(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsNull();
    const arg0 = unsafe { argv[0] };
    const arg1 = unsafe { argv[1] };
    if (arg0.tag != JS_TAG_STRING || arg1.tag != JS_TAG_STRING) return jsNull();
    let arena = std.heap.ArenaAllocator.init(std.heap.c_allocator);
    defer arena.deinit();
    const alloc = arena.allocator();
    const key = jsValToAllocSlice(ctx, arg0, alloc) ?? return jsNull();
    const norm_v = jsValToAllocSlice(ctx, arg1, alloc) ?? return jsNull();
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const nctx = NormCtx{ ctx: ctx, global_obj: g, alloc: alloc };
    let pair_list = ManagedVec<[2][]const u8>.init(nctx.alloc);
    if (!expandCssShorthandLocal(nctx, key, norm_v, &pair_list)) return jsNull();
    const pairs = pair_list.items;
    const arr = JS_NewArray(ctx);
    let idx: usize = 0;
    while (idx < pairs.len) : (idx += 1) {
        const pr = pairs[idx];
        const pair_arr = JS_NewArray(ctx);
        * = JS_SetPropertyUint32(ctx, pair_arr, 0, jsNewString(ctx, pr[0]));
        * = JS_SetPropertyUint32(ctx, pair_arr, 1, jsNewString(ctx, pr[1]));
        * = JS_SetPropertyUint32(ctx, arr, @as(u32, @intCast(idx)), pair_arr);
    }
    return arr;
}

@c fn qjs_serializeExpandedShorthand(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsNewString(ctx, "");
    const arg0 = unsafe { argv[0] };
    const arg1 = unsafe { argv[1] };
    if (arg0.tag != JS_TAG_STRING || !JS_IsFunction(ctx, arg1)) return jsNewString(ctx, "");
    let arena = std.heap.ArenaAllocator.init(std.heap.c_allocator);
    defer arena.deinit();
    const alloc = arena.allocator();
    const key = jsValToAllocSlice(ctx, arg0, alloc) ?? return jsNewString(ctx, "");
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const nctx = NormCtx{ ctx: ctx, global_obj: g, alloc: alloc };
    const lhs = getShorthandLonghands(key) ?? return jsNewString(ctx, "");
    let val_list = ManagedVec<[]const u8>.init(nctx.alloc);
    let li: usize = 0;
    while (li < lhs.len) : (li += 1) {
        if (!callGetValAppend(nctx, key, arg1, lhs[li], &val_list)) return jsNewString(ctx, "");
    }
    return jsNewString(ctx, serializeExpandedShorthandVals(nctx, key, val_list.items));
}

pub fn registerCssomNormHelpers(ctx: *JSContext, global: JSValue) {
    defineMethod(ctx, global, "__capsurf_canonicalizeDisplayValue", qjs_canonicalizeDisplayValue, 1);
    defineMethod(ctx, global, "__capsurf_canonicalizeDisplay", qjs_canonicalizeDisplayValue, 1);
    defineMethod(ctx, global, "__capsurf_normalizeCssSpecifiedValue", qjs_normalizeCssSpecifiedValue, 2);
    defineMethod(ctx, global, "__capsurf_normalizeCssValue", qjs_normalizeCssSpecifiedValue, 2);
    defineMethod(ctx, global, "__capsurf_expandCssShorthand", qjs_expandCssShorthand, 2);
    defineMethod(ctx, global, "__capsurf_expandShorthand", qjs_expandCssShorthand, 2);
    defineMethod(ctx, global, "__capsurf_serializeExpandedShorthand", qjs_serializeExpandedShorthand, 2);
    defineMethod(ctx, global, "__capsurf_serializeShorthand", qjs_serializeExpandedShorthand, 2);
}
