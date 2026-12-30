// src/js/impl/html_classes_batch3_impl.cp
// Native CP implementation for Batch 3 HTML Element classes:
// HTMLSlotElement, HTMLPictureElement, HTMLSourceElement, HTMLDataListElement,
// HTMLTrackElement, HTMLMediaElement, HTMLVideoElement, HTMLAudioElement (+ Audio),
// HTMLTemplateElement, HTMLEmbedElement

import { OwnedBytes } from "cap:col";
import {
    JSRuntime,
    JSContext,
    JSClassDef,
    JSGCObjectHeader,
    JSValue,
    JSPropertyDescriptor,
    JS_GetRuntime,
    JS_NewClassID,
    JS_NewClass,
    JS_NewObject,
    JS_NewObjectClass,
    JS_NewArray,
    JS_IsFunction,
    JS_IsArray,
    JS_SetClassProto,
    JS_SetPrototype,
    JS_SetConstructor,
    JS_GetPropertyStr,
    JS_SetPropertyStr,
    JS_GetProperty,
    JS_DefinePropertyValue,
    JS_GetPropertyUint32,
    JS_SetPropertyUint32,
    JS_NewAtom,
    JS_FreeAtom,
    JS_ValueToAtom,
    JS_AtomToCStringLen,
    JS_DefinePropertyGetSet,
    JS_DefinePropertyValueStr,
    JS_NewCFunction2,
    JS_NewCFunctionData2,
    JS_CFUNC_generic,
    JS_CFUNC_constructor,
    JS_Call,
    JS_CallConstructor,
    JS_ToCStringLen2,
    JS_FreeCString,
    JS_ToBool,
    JS_ToInt32,
    JS_ToFloat64,
    JS_FreeValue,
    JS_FreeValueRT,
    JS_DupValue,
    JS_GetOpaque,
    JS_SetOpaque,
    JS_MarkValue,
    JS_GetGlobalObject,
    JS_GetException,
    JS_NewPromiseCapability,
    JS_PROP_C_W_E,
    JS_PROP_CONFIGURABLE,
    JS_PROP_ENUMERABLE,
    JS_TAG_OBJECT,
    JS_TAG_UNDEFINED,
    JS_TAG_NULL,
    JS_TAG_BOOL,
    JS_TAG_INT,
    JS_TAG_STRING,
    jsInt,
    jsFloat,
    jsBool,
    jsNull,
    jsUndefined,
    jsException,
    jsNewString,
    jsIsNull,
    jsIsUndefined,
    jsIsException,
} from "../qjs_engine.cp";
import {
    webidlRegisterDescriptor,
    webidlThrowTypeError,
    webidlThrowDOMException,
    webidlDefineMethod,
    webidlDefineGetterSetter,
    webidlDefineToStringTag,
} from "../webidl_runtime.cp";
import { createEmptyTimeRanges, createMediaError } from "./web_apis_misc_impl.cp";

@c {
    fn JS_CallConstructor2(ctx: *JSContext, func_obj: JSValue, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue;
}
import {
    htmlReflectGetStr,
    htmlReflectSetStr,
    htmlReflectGetBool,
    htmlReflectSetBool,
} from "./html_reflect_impl.cp";

@c {
    "quickjs.h",
    fn JS_GetOwnProperty(ctx: *JSContext, desc: *JSPropertyDescriptor, obj: JSValue, prop: u32): i32;
    fn JS_NewDate(ctx: *JSContext, epoch_ms: f64): JSValue;
}

pub let g_batch3_realm_state_class_id: u32 = 0;
pub fn getBatch3RealmStateClassId(): u32 { return g_batch3_realm_state_class_id; }
pub let g_html_slot_element_class_id: u32 = 0;
pub let g_html_picture_element_class_id: u32 = 0;
pub let g_html_source_element_class_id: u32 = 0;
pub let g_html_datalist_element_class_id: u32 = 0;
pub let g_html_track_element_class_id: u32 = 0;
pub let g_html_media_element_class_id: u32 = 0;
pub let g_html_video_element_class_id: u32 = 0;
pub let g_html_audio_element_class_id: u32 = 0;
pub let g_html_template_element_class_id: u32 = 0;
pub let g_html_embed_element_class_id: u32 = 0;
pub let g_audio_track_list_class_id: u32 = 0;
pub let g_video_track_list_class_id: u32 = 0;
pub let g_audio_track_class_id: u32 = 0;
pub let g_video_track_class_id: u32 = 0;
pub let g_media_source_class_id: u32 = 0;

struct Batch3RealmState {
    media_state: JSValue,
}

@c fn qjs_batch3_realm_state_gc_mark(
    rt: *JSRuntime,
    val: JSValue,
    mark_func: (@c fn(*JSRuntime, *JSGCObjectHeader))?,
) {
    if (ptr := JS_GetOpaque(val, g_batch3_realm_state_class_id)) {
        const s = unsafe { @as(*Batch3RealmState, @ptrCast(ptr)) };
        JS_MarkValue(rt, s.media_state, mark_func);
    }
}

@c fn qjs_batch3_realm_state_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_batch3_realm_state_class_id)) {
        const s = unsafe { @as(*Batch3RealmState, @ptrCast(ptr)) };
        JS_FreeValueRT(rt, s.media_state);
        // QuickJS GC opaque state lifetime is owned by this finalizer.
        unsafe { std.heap.c_allocator.destroy(s); }
    }
}

// ============================================================================
// JS Call & Value Helpers
// ============================================================================

fn isObjectOrFunction(v: JSValue): bool {
    return v.tag == JS_TAG_OBJECT;
}

fn jsCall0(ctx: *JSContext, func: JSValue, this_val: JSValue): JSValue {
    let dummy: [1]JSValue = [jsUndefined()];
    return JS_Call(ctx, func, this_val, 0, unsafe { @ptrCast(&dummy[0]) });
}

fn jsCall1(ctx: *JSContext, func: JSValue, this_val: JSValue, a0: JSValue): JSValue {
    let args: [1]JSValue = [a0];
    return JS_Call(ctx, func, this_val, 1, unsafe { @ptrCast(&args[0]) });
}

fn jsCall2(ctx: *JSContext, func: JSValue, this_val: JSValue, a0: JSValue, a1: JSValue): JSValue {
    let args: [2]JSValue = [a0, a1];
    return JS_Call(ctx, func, this_val, 2, unsafe { @ptrCast(&args[0]) });
}

fn jsNewGlobalInstance(ctx: *JSContext, ctor_name: [*:0]const u8): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const ctor = unsafe { JS_GetPropertyStr(ctx, g, ctor_name) };
    defer JS_FreeValue(ctx, ctor);
    if (!JS_IsFunction(ctx, ctor)) return jsUndefined();
    let dummy: [1]JSValue = [jsUndefined()];
    return JS_CallConstructor(ctx, ctor, 0, unsafe { @ptrCast(&dummy[0]) });
}

fn jsNewGlobalInstance1(ctx: *JSContext, ctor_name: [*:0]const u8, a0: JSValue): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const ctor = unsafe { JS_GetPropertyStr(ctx, g, ctor_name) };
    defer JS_FreeValue(ctx, ctor);
    if (!JS_IsFunction(ctx, ctor)) return jsUndefined();
    let args: [1]JSValue = [a0];
    return JS_CallConstructor(ctx, ctor, 1, unsafe { @ptrCast(&args[0]) });
}

fn jsNewGlobalInstance2(ctx: *JSContext, ctor_name: [*:0]const u8, a0: JSValue, a1: JSValue): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const ctor = unsafe { JS_GetPropertyStr(ctx, g, ctor_name) };
    defer JS_FreeValue(ctx, ctor);
    if (!JS_IsFunction(ctx, ctor)) return jsUndefined();
    let args: [2]JSValue = [a0, a1];
    return JS_CallConstructor(ctx, ctor, 2, unsafe { @ptrCast(&args[0]) });
}

fn jsObjectIs(ctx: *JSContext, a: JSValue, b: JSValue): bool {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const obj_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Object") };
    defer JS_FreeValue(ctx, obj_ctor);
    const is_fn = unsafe { JS_GetPropertyStr(ctx, obj_ctor, "is") };
    defer JS_FreeValue(ctx, is_fn);
    if (JS_IsFunction(ctx, is_fn)) {
        const res = jsCall2(ctx, is_fn, obj_ctor, a, b);
        const eq = JS_ToBool(ctx, res) > 0;
        JS_FreeValue(ctx, res);
        return eq;
    }
    return false;
}

fn getJsArrayLen(ctx: *JSContext, arr: JSValue): u32 {
    const lv = unsafe { JS_GetPropertyStr(ctx, arr, "length") };
    defer JS_FreeValue(ctx, lv);
    let n: i32 = 0;
    * = JS_ToInt32(ctx, &n, lv);
    return if (n > 0) @as(u32, @intCast(n)) else 0;
}

fn jsArrayFrom(ctx: *JSContext, val: JSValue): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const arr_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Array") };
    defer JS_FreeValue(ctx, arr_ctor);
    const from_fn = unsafe { JS_GetPropertyStr(ctx, arr_ctor, "from") };
    defer JS_FreeValue(ctx, from_fn);
    if (JS_IsFunction(ctx, from_fn)) {
        return jsCall1(ctx, from_fn, arr_ctor, val);
    }
    return JS_NewArray(ctx);
}

fn getBatch3MediaWeakMap(ctx: *JSContext): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const holder = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_batch3_realm_state") };
    defer JS_FreeValue(ctx, holder);
    if (ptr := JS_GetOpaque(holder, g_batch3_realm_state_class_id)) {
        const s = unsafe { @as(*Batch3RealmState, @ptrCast(ptr)) };
        return s.media_state;
    }
    return jsUndefined();
}

fn toJsStringVal(ctx: *JSContext, v: JSValue): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const str_ctor = unsafe { JS_GetPropertyStr(ctx, g, "String") };
    defer JS_FreeValue(ctx, str_ctor);
    if (JS_IsFunction(ctx, str_ctor)) {
        return jsCall1(ctx, str_ctor, jsUndefined(), v);
    }
    return JS_DupValue(ctx, v);
}

fn callGetAttribute(ctx: *JSContext, el: JSValue, attr_name: []const u8): JSValue {
    const fn_val = unsafe { JS_GetPropertyStr(ctx, el, "getAttribute") };
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return jsNull();
    const k = jsNewString(ctx, attr_name);
    defer JS_FreeValue(ctx, k);
    return jsCall1(ctx, fn_val, el, k);
}

fn callSetAttribute(ctx: *JSContext, el: JSValue, attr_name: []const u8, val: JSValue): JSValue {
    const fn_val = unsafe { JS_GetPropertyStr(ctx, el, "setAttribute") };
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return jsUndefined();
    const k = jsNewString(ctx, attr_name);
    defer JS_FreeValue(ctx, k);
    const s = toJsStringVal(ctx, val);
    defer JS_FreeValue(ctx, s);
    return jsCall2(ctx, fn_val, el, k, s);
}

fn callRemoveAttribute(ctx: *JSContext, el: JSValue, attr_name: []const u8): JSValue {
    const fn_val = unsafe { JS_GetPropertyStr(ctx, el, "removeAttribute") };
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return jsUndefined();
    const k = jsNewString(ctx, attr_name);
    defer JS_FreeValue(ctx, k);
    return jsCall1(ctx, fn_val, el, k);
}

fn callHasAttribute(ctx: *JSContext, el: JSValue, attr_name: []const u8): bool {
    const fn_val = unsafe { JS_GetPropertyStr(ctx, el, "hasAttribute") };
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return false;
    const k = jsNewString(ctx, attr_name);
    defer JS_FreeValue(ctx, k);
    const res = jsCall1(ctx, fn_val, el, k);
    if (jsIsException(res)) {
        b3ClearExc(ctx);
        return false;
    }
    const b = JS_ToBool(ctx, res) > 0;
    JS_FreeValue(ctx, res);
    return b;
}

fn upgradeElementIfAvail(ctx: *JSContext, node: JSValue): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const upg = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_upgradeElement") };
    defer JS_FreeValue(ctx, upg);
    if (JS_IsFunction(ctx, upg)) {
        const res = jsCall1(ctx, upg, jsUndefined(), node);
        if (!jsIsException(res) && !jsIsUndefined(res)) return res;
        JS_FreeValue(ctx, res);
    }
    return JS_DupValue(ctx, node);
}

fn dispatchSimpleEvent(ctx: *JSContext, target: JSValue, ev_name: []const u8, bubbles: bool, cancelable: bool, composed: bool) {
    if (!isObjectOrFunction(target)) return;
    const disp = unsafe { JS_GetPropertyStr(ctx, target, "dispatchEvent") };
    defer JS_FreeValue(ctx, disp);
    if (!JS_IsFunction(ctx, disp)) return;
    const ename = jsNewString(ctx, ev_name);
    defer JS_FreeValue(ctx, ename);
    const opts = JS_NewObject(ctx);
    unsafe {
        * = JS_SetPropertyStr(ctx, opts, "bubbles", jsBool(bubbles));
        * = JS_SetPropertyStr(ctx, opts, "cancelable", jsBool(cancelable));
        * = JS_SetPropertyStr(ctx, opts, "composed", jsBool(composed));
    }
    defer JS_FreeValue(ctx, opts);
    const ev = jsNewGlobalInstance2(ctx, "Event", ename, opts);
    defer JS_FreeValue(ctx, ev);
    if (isObjectOrFunction(ev)) {
        const res = jsCall1(ctx, disp, target, ev);
        JS_FreeValue(ctx, res);
    }
}

fn scheduleMicrotaskWithData(ctx: *JSContext, cb: @c fn(*JSContext, JSValue, i32, [*]const JSValue!, i32, [*]JSValue!): JSValue, data_len: i32, data: [*]JSValue!) {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const fn_val = unsafe { JS_NewCFunctionData2(ctx, cb, "", 0, 0, data_len, data) };
    defer JS_FreeValue(ctx, fn_val);
    const qm = unsafe { JS_GetPropertyStr(ctx, g, "queueMicrotask") };
    defer JS_FreeValue(ctx, qm);
    if (JS_IsFunction(ctx, qm)) {
        const res = jsCall1(ctx, qm, jsUndefined(), fn_val);
        JS_FreeValue(ctx, res);
        return;
    }
    const prom_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Promise") };
    defer JS_FreeValue(ctx, prom_ctor);
    const resolve_fn = unsafe { JS_GetPropertyStr(ctx, prom_ctor, "resolve") };
    defer JS_FreeValue(ctx, resolve_fn);
    if (JS_IsFunction(ctx, resolve_fn)) {
        const p = jsCall0(ctx, resolve_fn, prom_ctor);
        defer JS_FreeValue(ctx, p);
        const then_fn = unsafe { JS_GetPropertyStr(ctx, p, "then") };
        defer JS_FreeValue(ctx, then_fn);
        if (JS_IsFunction(ctx, then_fn)) {
            const res = jsCall1(ctx, then_fn, p, fn_val);
            JS_FreeValue(ctx, res);
        }
    }
}

fn asciiLowerEq(a: []const u8, b_lower: []const u8): bool {
    if (a.len != b_lower.len) return false;
    let i: usize = 0;
    while (i < a.len) : (i += 1) {
        let ch = a[i];
        if (ch >= 'A' && ch <= 'Z') ch += 32;
        if (ch != b_lower[i]) return false;
    }
    return true;
}

fn asciiStartsWith(s: []const u8, prefix: []const u8): bool {
    if (s.len < prefix.len) return false;
    return std.mem.eql(u8, s[0..prefix.len], prefix);
}

fn asciiTrimSpace(s: []const u8): []const u8 {
    let start: usize = 0;
    while (start < s.len && (s[start] == ' ' || s[start] == '\t' || s[start] == '\n' || s[start] == '\r' || s[start] == '\x0c')) : (start += 1) {}
    let end: usize = s.len;
    while (end > start && (s[end - 1] == ' ' || s[end - 1] == '\t' || s[end - 1] == '\n' || s[end - 1] == '\r' || s[end - 1] == '\x0c')) : (end -= 1) {}
    return s[start..end];
}

fn asciiTrimControl(s: []const u8): []const u8 {
    let start: usize = 0;
    while (start < s.len && s[start] <= 0x20) : (start += 1) {}
    let end: usize = s.len;
    while (end > start && s[end - 1] <= 0x20) : (end -= 1) {}
    return s[start..end];
}

fn getLowerTagName(ctx: *JSContext, node: JSValue): []const u8 {
    let tag_v = unsafe { JS_GetPropertyStr(ctx, node, "localName") };
    if (jsIsUndefined(tag_v) || jsIsNull(tag_v)) {
        JS_FreeValue(ctx, tag_v);
        tag_v = unsafe { JS_GetPropertyStr(ctx, node, "tagName") };
    }
    if (jsIsUndefined(tag_v) || jsIsNull(tag_v)) {
        JS_FreeValue(ctx, tag_v);
        return "";
    }
    let tlen: usize = 0;
    const tptr = JS_ToCStringLen2(ctx, &tlen, tag_v, 0);
    defer {
        if (tptr != null) JS_FreeCString(ctx, tptr);
        JS_FreeValue(ctx, tag_v);
    }
    if (tptr == null) return "";
    const ts = unsafe { tptr.?[0..tlen] };
    if (asciiLowerEq(ts, "slot")) return "slot";
    if (asciiLowerEq(ts, "option")) return "option";
    if (asciiLowerEq(ts, "track")) return "track";
    return "";
}

fn b3HasCesu8Surrogate(s: []const u8): bool {
    let i: usize = 0;
    while (i + 2 < s.len) : (i += 1) {
        if (s[i] == 0xED && s[i + 1] >= 0xA0 && s[i + 1] <= 0xBF && s[i + 2] >= 0x80 && s[i + 2] <= 0xBF) {
            return true;
        }
    }
    return false;
}

fn b3SanitizeUSVAlloc(s: []const u8, alloc: std.mem.Allocator): OwnedBytes? {
    let out = OwnedBytes.init(alloc);
    let i: usize = 0;
    while (i < s.len) {
        if (s[i] == 0xED && i + 2 < s.len && s[i + 1] >= 0xA0 && s[i + 1] <= 0xBF && s[i + 2] >= 0x80 && s[i + 2] <= 0xBF) {
            if (s[i + 1] <= 0xAF && i + 5 < s.len && s[i + 3] == 0xED && s[i + 4] >= 0xB0 && s[i + 4] <= 0xBF && s[i + 5] >= 0x80 && s[i + 5] <= 0xBF) {
                out.appendSlice(s[i .. i + 6]) catch {
                    return null;
                };
                i += 6;
                continue;
            }
            out.appendSlice("\xEF\xBF\xBD") catch {
                return null;
            };
            i += 3;
            continue;
        }
        out.appendByte(s[i]) catch {
            return null;
        };
        i += 1;
    }
    return out;
}

fn b3ToUSVJsValue(ctx: *JSContext, val: JSValue): JSValue {
    let len: usize = 0;
    const cstr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (cstr == null) return JS_DupValue(ctx, val);
    defer JS_FreeCString(ctx, cstr);
    const slice = unsafe { cstr.?[0..len] };
    if (!b3HasCesu8Surrogate(slice)) return jsNewString(ctx, slice);
    const alloc = std.heap.c_allocator;
    if (san := b3SanitizeUSVAlloc(slice, alloc)) {
        return jsNewString(ctx, san.asSlice());
    }
    return jsNewString(ctx, slice);
}

fn resolveUrlAgainstBase(ctx: *JSContext, raw_js: JSValue, base_js: JSValue): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const url_ctor = unsafe { JS_GetPropertyStr(ctx, g, "URL") };
    defer JS_FreeValue(ctx, url_ctor);
    if (!JS_IsFunction(ctx, url_ctor)) return b3ToUSVJsValue(ctx, raw_js);
    let args: [2]JSValue = [raw_js, base_js];
    const u = JS_CallConstructor(ctx, url_ctor, 2, unsafe { @ptrCast(&args[0]) });
    if (jsIsException(u)) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
        return b3ToUSVJsValue(ctx, raw_js);
    }
    defer JS_FreeValue(ctx, u);
    const href = unsafe { JS_GetPropertyStr(ctx, u, "href") };
    if (jsIsUndefined(href) || jsIsException(href)) {
        if (jsIsException(href)) {
            const exc = JS_GetException(ctx);
            JS_FreeValue(ctx, exc);
        }
        JS_FreeValue(ctx, href);
        return b3ToUSVJsValue(ctx, raw_js);
    }
    return href;
}

fn getDocOrLocationBaseURI(ctx: *JSContext, fallback_url: []const u8): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const doc = unsafe { JS_GetPropertyStr(ctx, g, "document") };
    if (isObjectOrFunction(doc)) {
        const bu = unsafe { JS_GetPropertyStr(ctx, doc, "baseURI") };
        JS_FreeValue(ctx, doc);
        if (!jsIsUndefined(bu) && !jsIsNull(bu) && JS_ToBool(ctx, bu) > 0) {
            return bu;
        }
        JS_FreeValue(ctx, bu);
    } else {
        JS_FreeValue(ctx, doc);
    }
    const loc = unsafe { JS_GetPropertyStr(ctx, g, "location") };
    if (isObjectOrFunction(loc)) {
        const lh = unsafe { JS_GetPropertyStr(ctx, loc, "href") };
        JS_FreeValue(ctx, loc);
        if (!jsIsUndefined(lh) && !jsIsNull(lh) && JS_ToBool(ctx, lh) > 0) {
            return lh;
        }
        JS_FreeValue(ctx, lh);
    } else {
        JS_FreeValue(ctx, loc);
    }
    return jsNewString(ctx, fallback_url);
}

fn resolveMediaUrlJS(ctx: *JSContext, el: JSValue, raw: JSValue): JSValue {
    if (jsIsNull(raw) || jsIsUndefined(raw)) return jsNewString(ctx, "");
    const str_val = toJsStringVal(ctx, raw);
    defer JS_FreeValue(ctx, str_val);
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, str_val, 0);
    if (ptr == null) return jsNewString(ctx, "");
    const trimmed = asciiTrimControl(unsafe { ptr.?[0..len] });
    const trimmed_js = jsNewString(ctx, trimmed);
    JS_FreeCString(ctx, ptr);
    defer JS_FreeValue(ctx, trimmed_js);

    let base_js = jsUndefined();
    if (isObjectOrFunction(el)) {
        const owner_doc = unsafe { JS_GetPropertyStr(ctx, el, "ownerDocument") };
        if (isObjectOrFunction(owner_doc)) {
            const bu = unsafe { JS_GetPropertyStr(ctx, owner_doc, "baseURI") };
            if (!jsIsUndefined(bu) && !jsIsNull(bu)) {
                let blen: usize = 0;
                const bptr = JS_ToCStringLen2(ctx, &blen, bu, 0);
                if (bptr != null) {
                    const bs = unsafe { bptr.?[0..blen] };
                    if (bs.len > 0 && !std.mem.eql(u8, bs, "about:blank")) {
                        base_js = JS_DupValue(ctx, bu);
                    }
                    JS_FreeCString(ctx, bptr);
                }
            }
            JS_FreeValue(ctx, bu);
        }
        JS_FreeValue(ctx, owner_doc);
    }
    if (jsIsUndefined(base_js)) {
        const g = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, g);
        const loc = unsafe { JS_GetPropertyStr(ctx, g, "location") };
        if (isObjectOrFunction(loc)) {
            const lh = unsafe { JS_GetPropertyStr(ctx, loc, "href") };
            if (!jsIsUndefined(lh) && !jsIsNull(lh) && JS_ToBool(ctx, lh) > 0) {
                base_js = lh;
            } else {
                JS_FreeValue(ctx, lh);
            }
        }
        JS_FreeValue(ctx, loc);
    }
    if (jsIsUndefined(base_js)) {
        base_js = jsNewString(ctx, "about:blank");
    }
    defer JS_FreeValue(ctx, base_js);
    return resolveUrlAgainstBase(ctx, trimmed_js, base_js);
}

// ============================================================================
// Reflected Attribute Helpers
// ============================================================================

const B3_STR_ATTRS: [11][]const u8 = [
    "name",
    "srcset",
    "type",
    "media",
    "sizes",
    "width",
    "height",
    "align",
    "srclang",
    "label",
    "preload",
];

const B3_BRAND_NONE: i32 = 0;
const B3_BRAND_EMBED: i32 = 1;
const B3_BRAND_TEMPLATE: i32 = 2;
const B3_BRAND_SOURCE: i32 = 3;
const B3_BRAND_TRACK: i32 = 4;
const B3_BRAND_SLOT: i32 = 5;
const B3_BRAND_VIDEO: i32 = 6;
const B3_BRAND_MEDIA: i32 = 7;

fn b3CheckBrand(ctx: *JSContext, this_val: JSValue, brand: i32): bool {
    if (brand == B3_BRAND_EMBED) return b3RequireLocalBrand(ctx, this_val, "embed");
    if (brand == B3_BRAND_TEMPLATE) return b3RequireLocalBrand(ctx, this_val, "template");
    if (brand == B3_BRAND_SOURCE) return b3RequireLocalBrand(ctx, this_val, "source");
    if (brand == B3_BRAND_TRACK) return b3RequireLocalBrand(ctx, this_val, "track");
    if (brand == B3_BRAND_SLOT) return b3RequireLocalBrand(ctx, this_val, "slot");
    if (brand == B3_BRAND_VIDEO) return b3RequireLocalBrand(ctx, this_val, "video");
    if (brand == B3_BRAND_MEDIA) return b3RequireMediaBrand(ctx, this_val);
    return true;
}

@c fn qjs_b3_reflect_str_get(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = argc;
    * = argv;
    * = func_data;
    const brand = magic >> 8;
    const attr_idx = magic & 0xFF;
    if (brand != B3_BRAND_NONE && !b3CheckBrand(ctx, this_val, brand)) {
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    if (attr_idx < 0 || attr_idx >= 11) return jsNewString(ctx, "");
    const attr = B3_STR_ATTRS[@as(usize, @intCast(attr_idx))];
    return htmlReflectGetStr(ctx, this_val, attr);
}

@c fn qjs_b3_reflect_str_set(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = func_data;
    const brand = magic >> 8;
    const attr_idx = magic & 0xFF;
    if (brand != B3_BRAND_NONE && !b3CheckBrand(ctx, this_val, brand)) {
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    if (attr_idx < 0 || attr_idx >= 11) return jsUndefined();
    const attr = B3_STR_ATTRS[@as(usize, @intCast(attr_idx))];
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    return htmlReflectSetStr(ctx, this_val, attr, v);
}

fn defineB3ReflectStrBranded(ctx: *JSContext, proto: JSValue, prop_name: [*:0]const u8, magic: i32, brand: i32) {
    const atom = unsafe { JS_NewAtom(ctx, prop_name) };
    defer JS_FreeAtom(ctx, atom);
    const packed_magic = (brand << 8) | (magic & 0xFF);
    let dummy: [1]JSValue = [jsUndefined()];
    const g = unsafe { JS_NewCFunctionData2(ctx, qjs_b3_reflect_str_get, prop_name, 0, packed_magic, 0, @ptrCast(&dummy[0])) };
    const s = unsafe { JS_NewCFunctionData2(ctx, qjs_b3_reflect_str_set, prop_name, 1, packed_magic, 0, @ptrCast(&dummy[0])) };
    * = JS_DefinePropertyGetSet(ctx, proto, atom, g, s, JS_PROP_C_W_E);
}

fn defineB3ReflectStr(ctx: *JSContext, proto: JSValue, prop_name: [*:0]const u8, magic: i32) {
    defineB3ReflectStrBranded(ctx, proto, prop_name, magic, B3_BRAND_NONE);
}

const B3_BOOL_ATTRS: [9][]const u8 = [
    "default",
    "autoplay",
    "controls",
    "loop",
    "muted",
    "shadowrootdelegatesfocus",
    "shadowrootclonable",
    "shadowrootserializable",
    "playsinline",
];

fn b3ClearExc(ctx: *JSContext) {
    const exc = JS_GetException(ctx);
    JS_FreeValue(ctx, exc);
}

fn b3HasOwnCtor(ctx: *JSContext, this_val: JSValue): bool {
    const ctor_atom = unsafe { JS_NewAtom(ctx, "constructor") };
    let own_desc: JSPropertyDescriptor = undefined;
    const rc = unsafe { JS_GetOwnProperty(ctx, &own_desc, this_val, ctor_atom) };
    JS_FreeAtom(ctx, ctor_atom);
    if (rc < 0) {
        b3ClearExc(ctx);
        return true;
    }
    if (rc > 0) {
        JS_FreeValue(ctx, own_desc.value);
        JS_FreeValue(ctx, own_desc.getter);
        JS_FreeValue(ctx, own_desc.setter);
        return true;
    }
    return false;
}

fn b3RequireMediaBrand(ctx: *JSContext, this_val: JSValue): bool {
    if (!isObjectOrFunction(this_val)) return false;
    if (b3HasOwnCtor(ctx, this_val)) return false;
    const nt_v = unsafe { JS_GetPropertyStr(ctx, this_val, "nodeType") };
    if (jsIsException(nt_v)) {
        b3ClearExc(ctx);
        return false;
    }
    if (jsIsUndefined(nt_v) || jsIsNull(nt_v)) {
        JS_FreeValue(ctx, nt_v);
        return false;
    }
    let nt: i32 = 0;
    const rc = unsafe { JS_ToInt32(ctx, &nt, nt_v) };
    JS_FreeValue(ctx, nt_v);
    if (rc < 0) {
        b3ClearExc(ctx);
        return false;
    }
    if (nt != 1) return false;

    const tv = unsafe { JS_GetPropertyStr(ctx, this_val, "tagName") };
    if (jsIsException(tv)) {
        b3ClearExc(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, tv);
    if (jsIsUndefined(tv) || jsIsNull(tv)) return false;
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, tv, 0);
    if (ptr == null) {
        b3ClearExc(ctx);
        return false;
    }
    defer JS_FreeCString(ctx, ptr);
    if (len != 5) return false;
    const s = unsafe { ptr.?[0..5] };
    return std.ascii.eqlIgnoreCase(s, "VIDEO") || std.ascii.eqlIgnoreCase(s, "AUDIO");
}

fn b3RequireLocalBrand(ctx: *JSContext, this_val: JSValue, expected_local: []const u8): bool {
    if (!isObjectOrFunction(this_val)) return false;
    if (b3HasOwnCtor(ctx, this_val)) return false;
    const nt_v = unsafe { JS_GetPropertyStr(ctx, this_val, "nodeType") };
    if (jsIsException(nt_v)) {
        b3ClearExc(ctx);
        return false;
    }
    if (jsIsUndefined(nt_v) || jsIsNull(nt_v)) {
        JS_FreeValue(ctx, nt_v);
        return false;
    }
    let nt: i32 = 0;
    const rc = unsafe { JS_ToInt32(ctx, &nt, nt_v) };
    JS_FreeValue(ctx, nt_v);
    if (rc < 0) {
        b3ClearExc(ctx);
        return false;
    }
    if (nt != 1) return false;

    const tv = unsafe { JS_GetPropertyStr(ctx, this_val, "localName") };
    if (jsIsException(tv)) {
        b3ClearExc(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, tv);
    if (jsIsUndefined(tv) || jsIsNull(tv)) return false;
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, tv, 0);
    if (ptr == null) {
        b3ClearExc(ctx);
        return false;
    }
    defer JS_FreeCString(ctx, ptr);
    if (len != expected_local.len) return false;
    const s = unsafe { ptr.?[0..len] };
    return std.ascii.eqlIgnoreCase(s, expected_local);
}

@c fn qjs_b3_reflect_bool_get(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = argc;
    * = argv;
    * = func_data;
    const brand = magic >> 8;
    const attr_idx = magic & 0xFF;
    if (brand != B3_BRAND_NONE && !b3CheckBrand(ctx, this_val, brand)) {
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    if (attr_idx >= 1 && attr_idx <= 4) {
        if (!b3RequireMediaBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    if (attr_idx < 0 || attr_idx >= 9) return jsBool(false);
    const attr = B3_BOOL_ATTRS[@as(usize, @intCast(attr_idx))];
    return htmlReflectGetBool(ctx, this_val, attr);
}

@c fn qjs_b3_reflect_bool_set(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = func_data;
    const brand = magic >> 8;
    const attr_idx = magic & 0xFF;
    if (brand != B3_BRAND_NONE && !b3CheckBrand(ctx, this_val, brand)) {
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    if (attr_idx >= 1 && attr_idx <= 4) {
        if (!b3RequireMediaBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    if (attr_idx < 0 || attr_idx >= 9) return jsUndefined();
    const attr = B3_BOOL_ATTRS[@as(usize, @intCast(attr_idx))];
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    return htmlReflectSetBool(ctx, this_val, attr, v);
}

@c fn qjs_b3_media_loading_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b3RequireLocalBrand(ctx, this_val, "video") && !b3RequireLocalBrand(ctx, this_val, "audio")) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = callGetAttribute(ctx, this_val, "loading");
    defer JS_FreeValue(ctx, v);
    if (jsIsNull(v) || jsIsUndefined(v)) return jsNewString(ctx, "eager");
    let l: usize = 0;
    const p = JS_ToCStringLen2(ctx, &l, v, 0);
    if (p == null) return jsNewString(ctx, "eager");
    defer JS_FreeCString(ctx, p);
    const s = unsafe { p.?[0..l] };
    if (asciiLowerEq(s, "lazy")) return jsNewString(ctx, "lazy");
    return jsNewString(ctx, "eager");
}

@c fn qjs_b3_media_loading_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b3RequireLocalBrand(ctx, this_val, "video") && !b3RequireLocalBrand(ctx, this_val, "audio")) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    return htmlReflectSetStr(ctx, this_val, "loading", v);
}

fn defineB3ReflectBoolBranded(ctx: *JSContext, proto: JSValue, prop_name: [*:0]const u8, magic: i32, brand: i32) {
    const atom = unsafe { JS_NewAtom(ctx, prop_name) };
    defer JS_FreeAtom(ctx, atom);
    const packed_magic = (brand << 8) | (magic & 0xFF);
    let dummy: [1]JSValue = [jsUndefined()];
    const g = unsafe { JS_NewCFunctionData2(ctx, qjs_b3_reflect_bool_get, prop_name, 0, packed_magic, 0, @ptrCast(&dummy[0])) };
    const s = unsafe { JS_NewCFunctionData2(ctx, qjs_b3_reflect_bool_set, prop_name, 1, packed_magic, 0, @ptrCast(&dummy[0])) };
    * = JS_DefinePropertyGetSet(ctx, proto, atom, g, s, JS_PROP_C_W_E);
}

fn defineB3ReflectBool(ctx: *JSContext, proto: JSValue, prop_name: [*:0]const u8, magic: i32) {
    defineB3ReflectBoolBranded(ctx, proto, prop_name, magic, B3_BRAND_NONE);
}

// ============================================================================
// 1. HTMLSlotElement
// ============================================================================

fn collectSlotsWalk(ctx: *JSContext, node: JSValue, slots_arr: JSValue, idx_ptr: *u32) {
    if (!isObjectOrFunction(node)) return;
    let kids = unsafe { JS_GetPropertyStr(ctx, node, "_children") };
    if (!JS_IsArray(kids)) {
        JS_FreeValue(ctx, kids);
        const cn = unsafe { JS_GetPropertyStr(ctx, node, "childNodes") };
        if (isObjectOrFunction(cn)) {
            kids = jsArrayFrom(ctx, cn);
        } else {
            kids = JS_NewArray(ctx);
        }
        JS_FreeValue(ctx, cn);
    }
    defer JS_FreeValue(ctx, kids);
    const len = getJsArrayLen(ctx, kids);
    let i: u32 = 0;
    while (i < len) : (i += 1) {
        const c = JS_GetPropertyUint32(ctx, kids, i);
        defer JS_FreeValue(ctx, c);
        if (!isObjectOrFunction(c)) continue;
        const ntv = unsafe { JS_GetPropertyStr(ctx, c, "nodeType") };
        let nt: i32 = 0;
        * = JS_ToInt32(ctx, &nt, ntv);
        JS_FreeValue(ctx, ntv);
        if (nt == 1) {
            const tag = getLowerTagName(ctx, c);
            if (std.mem.eql(u8, tag, "slot")) {
                const up = upgradeElementIfAvail(ctx, c);
                * = JS_SetPropertyUint32(ctx, slots_arr, idx_ptr.*, up);
                idx_ptr.* += 1;
            }
            collectSlotsWalk(ctx, c, slots_arr, idx_ptr);
        }
    }
}

fn collectSlotsInShadowRootJS(ctx: *JSContext, root: JSValue): JSValue {
    const slots = JS_NewArray(ctx);
    let idx: u32 = 0;
    if (isObjectOrFunction(root)) {
        collectSlotsWalk(ctx, root, slots, &idx);
    }
    return slots;
}

fn getAttrStrOrEmpty(ctx: *JSContext, el: JSValue, attr: []const u8): JSValue {
    const v = callGetAttribute(ctx, el, attr);
    if (jsIsNull(v) || jsIsUndefined(v)) {
        JS_FreeValue(ctx, v);
        return jsNewString(ctx, "");
    }
    const sv = toJsStringVal(ctx, v);
    JS_FreeValue(ctx, v);
    return sv;
}

fn jsStringsEqual(ctx: *JSContext, a: JSValue, b: JSValue): bool {
    let alen: usize = 0;
    const aptr = JS_ToCStringLen2(ctx, &alen, a, 0);
    let blen: usize = 0;
    const bptr = JS_ToCStringLen2(ctx, &blen, b, 0);
    defer {
        if (aptr != null) JS_FreeCString(ctx, aptr);
        if (bptr != null) JS_FreeCString(ctx, bptr);
    }
    if (aptr == null || bptr == null) return false;
    return std.mem.eql(u8, unsafe { aptr.?[0..alen] }, unsafe { bptr.?[0..blen] });
}

fn computeAssignedNodesForSlotJS(ctx: *JSContext, slot: JSValue): JSValue {
    const empty = JS_NewArray(ctx);
    if (!isObjectOrFunction(slot)) return empty;
    const grn = unsafe { JS_GetPropertyStr(ctx, slot, "getRootNode") };
    defer JS_FreeValue(ctx, grn);
    if (!JS_IsFunction(ctx, grn)) return empty;
    const root = jsCall0(ctx, grn, slot);
    defer JS_FreeValue(ctx, root);
    if (!isObjectOrFunction(root)) return empty;
    const host = unsafe { JS_GetPropertyStr(ctx, root, "host") };
    defer JS_FreeValue(ctx, host);
    if (!isObjectOrFunction(host)) return empty;

    const sa = unsafe { JS_GetPropertyStr(ctx, root, "slotAssignment") };
    let is_manual = false;
    if (!jsIsUndefined(sa) && !jsIsNull(sa)) {
        let salen: usize = 0;
        const saptr = JS_ToCStringLen2(ctx, &salen, sa, 0);
        if (saptr != null) {
            is_manual = std.mem.eql(u8, unsafe { saptr.?[0..salen] }, "manual");
            JS_FreeCString(ctx, saptr);
        }
    }
    JS_FreeValue(ctx, sa);

    if (is_manual) {
        const manual = unsafe { JS_GetPropertyStr(ctx, slot, "_manualAssignedNodes") };
        defer JS_FreeValue(ctx, manual);
        if (!JS_IsArray(manual)) return empty;
        const mlen = getJsArrayLen(ctx, manual);
        let out_idx: u32 = 0;
        let i: u32 = 0;
        while (i < mlen) : (i += 1) {
            const n = JS_GetPropertyUint32(ctx, manual, i);
            if (isObjectOrFunction(n)) {
                const pn = unsafe { JS_GetPropertyStr(ctx, n, "parentNode") };
                const ms = unsafe { JS_GetPropertyStr(ctx, n, "_manualSlot") };
                const ok = jsObjectIs(ctx, pn, host) && jsObjectIs(ctx, ms, slot);
                JS_FreeValue(ctx, pn);
                JS_FreeValue(ctx, ms);
                if (ok) {
                    * = JS_SetPropertyUint32(ctx, empty, out_idx, n);
                    out_idx += 1;
                    continue;
                }
            }
            JS_FreeValue(ctx, n);
        }
        return empty;
    }

    const slot_name = getAttrStrOrEmpty(ctx, slot, "name");
    defer JS_FreeValue(ctx, slot_name);
    const slots = collectSlotsInShadowRootJS(ctx, root);
    defer JS_FreeValue(ctx, slots);
    const slen = getJsArrayLen(ctx, slots);
    let first_match = jsNull();
    let si: u32 = 0;
    while (si < slen) : (si += 1) {
        const s = JS_GetPropertyUint32(ctx, slots, si);
        const sname = getAttrStrOrEmpty(ctx, s, "name");
        const eq = jsStringsEqual(ctx, sname, slot_name);
        JS_FreeValue(ctx, sname);
        if (eq) {
            first_match = s;
            break;
        }
        JS_FreeValue(ctx, s);
    }
    defer JS_FreeValue(ctx, first_match);
    if (!jsObjectIs(ctx, first_match, slot)) return empty;

    let host_kids = unsafe { JS_GetPropertyStr(ctx, host, "childNodes") };
    if (isObjectOrFunction(host_kids)) {
        const arr = jsArrayFrom(ctx, host_kids);
        JS_FreeValue(ctx, host_kids);
        host_kids = arr;
    } else {
        JS_FreeValue(ctx, host_kids);
        const ch = unsafe { JS_GetPropertyStr(ctx, host, "_children") };
        host_kids = if (isObjectOrFunction(ch)) jsArrayFrom(ctx, ch) else JS_NewArray(ctx);
        JS_FreeValue(ctx, ch);
    }
    defer JS_FreeValue(ctx, host_kids);

    let slot_name_len: usize = 0;
    const sn_ptr = JS_ToCStringLen2(ctx, &slot_name_len, slot_name, 0);
    const is_empty_slot_name = slot_name_len == 0;
    if (sn_ptr != null) JS_FreeCString(ctx, sn_ptr);

    const hlen = getJsArrayLen(ctx, host_kids);
    let out_idx: u32 = 0;
    let hi: u32 = 0;
    while (hi < hlen) : (hi += 1) {
        const child = JS_GetPropertyUint32(ctx, host_kids, hi);
        if (!isObjectOrFunction(child)) {
            JS_FreeValue(ctx, child);
            continue;
        }
        const ntv = unsafe { JS_GetPropertyStr(ctx, child, "nodeType") };
        let nt: i32 = 0;
        * = JS_ToInt32(ctx, &nt, ntv);
        JS_FreeValue(ctx, ntv);
        if (nt == 1) {
            const cslot = getAttrStrOrEmpty(ctx, child, "slot");
            const eq = jsStringsEqual(ctx, cslot, slot_name);
            JS_FreeValue(ctx, cslot);
            if (eq) {
                * = JS_SetPropertyUint32(ctx, empty, out_idx, child);
                out_idx += 1;
                continue;
            }
        } else if (nt == 3 && is_empty_slot_name) {
            * = JS_SetPropertyUint32(ctx, empty, out_idx, child);
            out_idx += 1;
            continue;
        }
        JS_FreeValue(ctx, child);
    }
    return empty;
}

fn callScheduleSlotChange(ctx: *JSContext, host: JSValue) {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const fn_val = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_scheduleSlotChange") };
    defer JS_FreeValue(ctx, fn_val);
    if (JS_IsFunction(ctx, fn_val)) {
        const res = jsCall1(ctx, fn_val, jsUndefined(), host);
        JS_FreeValue(ctx, res);
    }
}

@c fn qjs_slot_assign(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b3RequireLocalBrand(ctx, this_val, "slot")) return webidlThrowTypeError(ctx, "Illegal invocation");
    let i: i32 = 0;
    while (i < argc) : (i += 1) {
        const n = unsafe { argv[i] };
        let ok = false;
        if (isObjectOrFunction(n)) {
            const ntv = unsafe { JS_GetPropertyStr(ctx, n, "nodeType") };
            let nt: i32 = 0;
            * = JS_ToInt32(ctx, &nt, ntv);
            JS_FreeValue(ctx, ntv);
            if (nt == 1 || nt == 3) ok = true;
        }
        if (!ok) {
            let buf: [160]u8 = undefined;
            const msg = std.fmt.bufPrint(&buf, "Failed to execute 'assign' on 'HTMLSlotElement': parameter {d} is not of type '(Element or Text)'.", .{i + 1}) catch "Failed to execute 'assign' on 'HTMLSlotElement': invalid parameter.";
            return webidlThrowTypeError(ctx, msg);
        }
    }

    let root = jsNull();
    const grn = unsafe { JS_GetPropertyStr(ctx, this_val, "getRootNode") };
    if (JS_IsFunction(ctx, grn)) {
        root = jsCall0(ctx, grn, this_val);
    }
    JS_FreeValue(ctx, grn);
    defer JS_FreeValue(ctx, root);

    let prev = unsafe { JS_GetPropertyStr(ctx, this_val, "_manualAssignedNodes") };
    if (!JS_IsArray(prev)) {
        JS_FreeValue(ctx, prev);
        prev = JS_NewArray(ctx);
    }
    defer JS_FreeValue(ctx, prev);

    const prev_len = getJsArrayLen(ctx, prev);
    let pi: u32 = 0;
    while (pi < prev_len) : (pi += 1) {
        const pn = JS_GetPropertyUint32(ctx, prev, pi);
        if (isObjectOrFunction(pn)) {
            const ms = unsafe { JS_GetPropertyStr(ctx, pn, "_manualSlot") };
            if (jsObjectIs(ctx, ms, this_val)) {
                unsafe { * = JS_SetPropertyStr(ctx, pn, "_manualSlot", jsNull()); }
            }
            JS_FreeValue(ctx, ms);
        }
        JS_FreeValue(ctx, pn);
    }

    const next = JS_NewArray(ctx);
    const seen = jsNewGlobalInstance(ctx, "Set");
    defer JS_FreeValue(ctx, seen);
    const stolen_hosts = JS_NewArray(ctx);
    defer JS_FreeValue(ctx, stolen_hosts);
    let stolen_count: u32 = 0;
    let next_idx: u32 = 0;

    let ni: i32 = 0;
    while (ni < argc) : (ni += 1) {
        const n = unsafe { argv[ni] };
        if (!isObjectOrFunction(n)) continue;
        // seen.has(n)
        const has_fn = unsafe { JS_GetPropertyStr(ctx, seen, "has") };
        const has_res = if (JS_IsFunction(ctx, has_fn)) jsCall1(ctx, has_fn, seen, n) else jsBool(false);
        JS_FreeValue(ctx, has_fn);
        const already = JS_ToBool(ctx, has_res) > 0;
        JS_FreeValue(ctx, has_res);
        if (already) continue;

        const add_fn = unsafe { JS_GetPropertyStr(ctx, seen, "add") };
        if (JS_IsFunction(ctx, add_fn)) {
            const ar = jsCall1(ctx, add_fn, seen, n);
            JS_FreeValue(ctx, ar);
        }
        JS_FreeValue(ctx, add_fn);

        const old_slot = unsafe { JS_GetPropertyStr(ctx, n, "_manualSlot") };
        if (isObjectOrFunction(old_slot) && !jsObjectIs(ctx, old_slot, this_val)) {
            unsafe { * = JS_SetPropertyStr(ctx, old_slot, "_slotchangeDirty", jsBool(true)); }
            const old_arr = unsafe { JS_GetPropertyStr(ctx, old_slot, "_manualAssignedNodes") };
            if (JS_IsArray(old_arr)) {
                const filtered = JS_NewArray(ctx);
                const olen = getJsArrayLen(ctx, old_arr);
                let fi: u32 = 0;
                let oi: u32 = 0;
                while (oi < olen) : (oi += 1) {
                    const item = JS_GetPropertyUint32(ctx, old_arr, oi);
                    if (!jsObjectIs(ctx, item, n)) {
                        * = JS_SetPropertyUint32(ctx, filtered, fi, item);
                        fi += 1;
                    } else {
                        JS_FreeValue(ctx, item);
                    }
                }
                unsafe { * = JS_SetPropertyStr(ctx, old_slot, "_manualAssignedNodes", filtered); }
            }
            JS_FreeValue(ctx, old_arr);

            const old_grn = unsafe { JS_GetPropertyStr(ctx, old_slot, "getRootNode") };
            const old_root = if (JS_IsFunction(ctx, old_grn)) jsCall0(ctx, old_grn, old_slot) else jsNull();
            JS_FreeValue(ctx, old_grn);
            if (isObjectOrFunction(old_root)) {
                const old_host = unsafe { JS_GetPropertyStr(ctx, old_root, "host") };
                const old_sa = unsafe { JS_GetPropertyStr(ctx, old_root, "slotAssignment") };
                let old_manual = false;
                let salen: usize = 0;
                const saptr = JS_ToCStringLen2(ctx, &salen, old_sa, 0);
                if (saptr != null) {
                    old_manual = std.mem.eql(u8, unsafe { saptr.?[0..salen] }, "manual");
                    JS_FreeCString(ctx, saptr);
                }
                JS_FreeValue(ctx, old_sa);
                if (isObjectOrFunction(old_host) && old_manual) {
                    let pss = unsafe { JS_GetPropertyStr(ctx, old_host, "_pendingSlotSet") };
                    if (!isObjectOrFunction(pss)) {
                        JS_FreeValue(ctx, pss);
                        pss = jsNewGlobalInstance(ctx, "Set");
                        unsafe { * = JS_SetPropertyStr(ctx, old_host, "_pendingSlotSet", JS_DupValue(ctx, pss)); }
                    }
                    const sadd = unsafe { JS_GetPropertyStr(ctx, pss, "add") };
                    if (JS_IsFunction(ctx, sadd)) {
                        const sr = jsCall1(ctx, sadd, pss, old_slot);
                        JS_FreeValue(ctx, sr);
                    }
                    JS_FreeValue(ctx, sadd);
                    JS_FreeValue(ctx, pss);
                    * = JS_SetPropertyUint32(ctx, stolen_hosts, stolen_count, JS_DupValue(ctx, old_host));
                    stolen_count += 1;
                }
                JS_FreeValue(ctx, old_host);
            }
            JS_FreeValue(ctx, old_root);
        }
        JS_FreeValue(ctx, old_slot);

        unsafe { * = JS_SetPropertyStr(ctx, n, "_manualSlot", JS_DupValue(ctx, this_val)); }
        * = JS_SetPropertyUint32(ctx, next, next_idx, JS_DupValue(ctx, n));
        next_idx += 1;
    }

    let self_changed = prev_len != next_idx;
    if (!self_changed) {
        let ci: u32 = 0;
        while (ci < next_idx) : (ci += 1) {
            const a = JS_GetPropertyUint32(ctx, prev, ci);
            const b = JS_GetPropertyUint32(ctx, next, ci);
            const eq = jsObjectIs(ctx, a, b);
            JS_FreeValue(ctx, a);
            JS_FreeValue(ctx, b);
            if (!eq) {
                self_changed = true;
                break;
            }
        }
    }
    if (self_changed) {
        unsafe { * = JS_SetPropertyStr(ctx, this_val, "_slotchangeDirty", jsBool(true)); }
    }
    unsafe { * = JS_SetPropertyStr(ctx, this_val, "_manualAssignedNodes", next); }

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const assign_native_fn = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_slot_assign_native") };
    if (JS_IsFunction(ctx, assign_native_fn)) {
        const cur_next = unsafe { JS_GetPropertyStr(ctx, this_val, "_manualAssignedNodes") };
        let an_args: [2]JSValue = [this_val, cur_next];
        const an_res = unsafe { JS_Call(ctx, assign_native_fn, g, 2, @ptrCast(&an_args[0])) };
        JS_FreeValue(ctx, an_res);
        JS_FreeValue(ctx, cur_next);
    }
    JS_FreeValue(ctx, assign_native_fn);
    const ep = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_domMutationEpoch") };
    let ep_n: i32 = 0;
    * = JS_ToInt32(ctx, &ep_n, ep);
    JS_FreeValue(ctx, ep);
    unsafe { * = JS_SetPropertyStr(ctx, g, "__capsurf_domMutationEpoch", jsInt(ep_n + 1)); }

    let root_host = jsNull();
    let root_manual = false;
    if (isObjectOrFunction(root)) {
        root_host = unsafe { JS_GetPropertyStr(ctx, root, "host") };
        const rsa = unsafe { JS_GetPropertyStr(ctx, root, "slotAssignment") };
        let rsalen: usize = 0;
        const rsaptr = JS_ToCStringLen2(ctx, &rsalen, rsa, 0);
        if (rsaptr != null) {
            root_manual = std.mem.eql(u8, unsafe { rsaptr.?[0..rsalen] }, "manual");
            JS_FreeCString(ctx, rsaptr);
        }
        JS_FreeValue(ctx, rsa);
    }
    defer JS_FreeValue(ctx, root_host);

    let shi: u32 = 0;
    while (shi < stolen_count) : (shi += 1) {
        const sh = JS_GetPropertyUint32(ctx, stolen_hosts, shi);
        if (!isObjectOrFunction(root) || !jsObjectIs(ctx, sh, root_host)) {
            callScheduleSlotChange(ctx, sh);
        }
        JS_FreeValue(ctx, sh);
    }

    if (isObjectOrFunction(root_host) && root_manual) {
        let pss = unsafe { JS_GetPropertyStr(ctx, root_host, "_pendingSlotSet") };
        if (!isObjectOrFunction(pss)) {
            JS_FreeValue(ctx, pss);
            pss = jsNewGlobalInstance(ctx, "Set");
            unsafe { * = JS_SetPropertyStr(ctx, root_host, "_pendingSlotSet", JS_DupValue(ctx, pss)); }
        }
        const sadd = unsafe { JS_GetPropertyStr(ctx, pss, "add") };
        if (JS_IsFunction(ctx, sadd)) {
            const sr = jsCall1(ctx, sadd, pss, this_val);
            JS_FreeValue(ctx, sr);
        }
        JS_FreeValue(ctx, sadd);
        JS_FreeValue(ctx, pss);
        callScheduleSlotChange(ctx, root_host);
    }

    return jsUndefined();
}

@c fn qjs_slot_assigned_nodes(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b3RequireLocalBrand(ctx, this_val, "slot")) return webidlThrowTypeError(ctx, "Illegal invocation");
    const assigned = computeAssignedNodesForSlotJS(ctx, this_val);
    unsafe { * = JS_SetPropertyStr(ctx, this_val, "_lastAssignedNodes", JS_DupValue(ctx, assigned)); }

    let flatten = false;
    if (argc >= 1 && isObjectOrFunction(unsafe { argv[0] })) {
        const fv = unsafe { JS_GetPropertyStr(ctx, argv[0], "flatten") };
        flatten = JS_ToBool(ctx, fv) > 0;
        JS_FreeValue(ctx, fv);
    }
    if (!flatten) return assigned;

    // Per DOM spec ("find flattened slotables" Step 2):
    // If slot's root is not a shadow root, return empty list.
    const self_grn = unsafe { JS_GetPropertyStr(ctx, this_val, "getRootNode") };
    const self_rn = if (JS_IsFunction(ctx, self_grn)) jsCall0(ctx, self_grn, this_val) else jsNull();
    JS_FreeValue(ctx, self_grn);
    let self_in_shadow = false;
    if (isObjectOrFunction(self_rn)) {
        const sr_nt_v = unsafe { JS_GetPropertyStr(ctx, self_rn, "nodeType") };
        let sr_nt: i32 = 0;
        * = JS_ToInt32(ctx, &sr_nt, sr_nt_v);
        JS_FreeValue(ctx, sr_nt_v);
        const sr_host = unsafe { JS_GetPropertyStr(ctx, self_rn, "host") };
        self_in_shadow = (sr_nt == 11) && isObjectOrFunction(sr_host);
        JS_FreeValue(ctx, sr_host);
    }
    JS_FreeValue(ctx, self_rn);
    if (!self_in_shadow) {
        JS_FreeValue(ctx, assigned);
        return JS_NewArray(ctx);
    }

    const alen = getJsArrayLen(ctx, assigned);
    let base = jsUndefined();
    if (alen > 0) {
        base = assigned;
    } else {
        JS_FreeValue(ctx, assigned);
        let cn = unsafe { JS_GetPropertyStr(ctx, this_val, "childNodes") };
        if (!isObjectOrFunction(cn)) {
            JS_FreeValue(ctx, cn);
            cn = unsafe { JS_GetPropertyStr(ctx, this_val, "_children") };
        }
        base = if (isObjectOrFunction(cn)) jsArrayFrom(ctx, cn) else JS_NewArray(ctx);
        JS_FreeValue(ctx, cn);
    }
    defer JS_FreeValue(ctx, base);

    const out = JS_NewArray(ctx);
    let out_idx: u32 = 0;
    const blen = getJsArrayLen(ctx, base);
    let i: u32 = 0;
    while (i < blen) : (i += 1) {
        const n = JS_GetPropertyUint32(ctx, base, i);
        if (isObjectOrFunction(n)) {
            const ntv = unsafe { JS_GetPropertyStr(ctx, n, "nodeType") };
            let nt: i32 = 0;
            * = JS_ToInt32(ctx, &nt, ntv);
            JS_FreeValue(ctx, ntv);
            if (nt == 1 && std.mem.eql(u8, getLowerTagName(ctx, n), "slot")) {
                const grn = unsafe { JS_GetPropertyStr(ctx, n, "getRootNode") };
                const rn = if (JS_IsFunction(ctx, grn)) jsCall0(ctx, grn, n) else jsNull();
                JS_FreeValue(ctx, grn);
                let is_shadow_slot = false;
                if (isObjectOrFunction(rn)) {
                    const rnt_v = unsafe { JS_GetPropertyStr(ctx, rn, "nodeType") };
                    let rnt: i32 = 0;
                    * = JS_ToInt32(ctx, &rnt, rnt_v);
                    JS_FreeValue(ctx, rnt_v);
                    const rhost = unsafe { JS_GetPropertyStr(ctx, rn, "host") };
                    is_shadow_slot = (rnt == 11) && isObjectOrFunction(rhost);
                    JS_FreeValue(ctx, rhost);
                }
                JS_FreeValue(ctx, rn);
                if (is_shadow_slot) {
                    const an_fn = unsafe { JS_GetPropertyStr(ctx, n, "assignedNodes") };
                    if (JS_IsFunction(ctx, an_fn)) {
                        const opts = JS_NewObject(ctx);
                        unsafe { * = JS_SetPropertyStr(ctx, opts, "flatten", jsBool(true)); }
                        const sub = jsCall1(ctx, an_fn, n, opts);
                        JS_FreeValue(ctx, opts);
                        if (JS_IsArray(sub)) {
                            const slen = getJsArrayLen(ctx, sub);
                            let j: u32 = 0;
                            while (j < slen) : (j += 1) {
                                * = JS_SetPropertyUint32(ctx, out, out_idx, JS_GetPropertyUint32(ctx, sub, j));
                                out_idx += 1;
                            }
                        }
                        JS_FreeValue(ctx, sub);
                    }
                    JS_FreeValue(ctx, an_fn);
                    JS_FreeValue(ctx, n);
                    continue;
                }
            }
        }
        * = JS_SetPropertyUint32(ctx, out, out_idx, n);
        out_idx += 1;
    }
    return out;
}

@c fn qjs_slot_assigned_elements(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b3RequireLocalBrand(ctx, this_val, "slot")) return webidlThrowTypeError(ctx, "Illegal invocation");
    const an_fn = unsafe { JS_GetPropertyStr(ctx, this_val, "assignedNodes") };
    defer JS_FreeValue(ctx, an_fn);
    let nodes = jsUndefined();
    if (JS_IsFunction(ctx, an_fn)) {
        nodes = if (argc >= 1) jsCall1(ctx, an_fn, this_val, unsafe { argv[0] }) else jsCall0(ctx, an_fn, this_val);
    } else {
        nodes = computeAssignedNodesForSlotJS(ctx, this_val);
    }
    if (jsIsException(nodes)) return nodes;
    defer JS_FreeValue(ctx, nodes);
    const els = JS_NewArray(ctx);
    const nlen = getJsArrayLen(ctx, nodes);
    let out_idx: u32 = 0;
    let i: u32 = 0;
    while (i < nlen) : (i += 1) {
        const n = JS_GetPropertyUint32(ctx, nodes, i);
        if (isObjectOrFunction(n)) {
            const ntv = unsafe { JS_GetPropertyStr(ctx, n, "nodeType") };
            let nt: i32 = 0;
            * = JS_ToInt32(ctx, &nt, ntv);
            JS_FreeValue(ctx, ntv);
            if (nt == 1) {
                * = JS_SetPropertyUint32(ctx, els, out_idx, n);
                out_idx += 1;
                continue;
            }
        }
        JS_FreeValue(ctx, n);
    }
    return els;
}

// ============================================================================
// 2 & 3. HTMLSourceElement & HTMLEmbedElement
// ============================================================================

@c fn qjs_source_src_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!isObjectOrFunction(this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const raw = callGetAttribute(ctx, this_val, "src");
    defer JS_FreeValue(ctx, raw);
    if (jsIsNull(raw) || jsIsUndefined(raw)) return jsNewString(ctx, "");
    const base = getDocOrLocationBaseURI(ctx, "http://localhost/");
    defer JS_FreeValue(ctx, base);
    return resolveUrlAgainstBase(ctx, raw, base);
}

@c fn qjs_source_src_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!isObjectOrFunction(this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const uv = b3ToUSVJsValue(ctx, v);
    defer JS_FreeValue(ctx, uv);
    const res = callSetAttribute(ctx, this_val, "src", uv);
    JS_FreeValue(ctx, res);
    return jsUndefined();
}

@c fn qjs_source_srcset_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b3RequireLocalBrand(ctx, this_val, "source")) return webidlThrowTypeError(ctx, "Illegal invocation");
    return htmlReflectGetStr(ctx, this_val, "srcset");
}

@c fn qjs_source_srcset_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b3RequireLocalBrand(ctx, this_val, "source")) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const uv = b3ToUSVJsValue(ctx, v);
    defer JS_FreeValue(ctx, uv);
    return htmlReflectSetStr(ctx, this_val, "srcset", uv);
}

@c fn qjs_source_uint_get(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = argc;
    * = argv;
    * = func_data;
    const brand = magic >> 8;
    const is_height = (magic & 0xFF) != 0;
    const ok_brand = if (brand == 0) b3RequireLocalBrand(ctx, this_val, "source") else b3CheckBrand(ctx, this_val, brand);
    if (!ok_brand) return webidlThrowTypeError(ctx, "Illegal invocation");
    const attr: []const u8 = if (!is_height) "width" else "height";
    const raw = callGetAttribute(ctx, this_val, attr);
    defer JS_FreeValue(ctx, raw);
    if (jsIsNull(raw) || jsIsUndefined(raw)) return jsInt(0);
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, raw, 0);
    if (ptr == null) return jsInt(0);
    defer JS_FreeCString(ctx, ptr);
    const trimmed = asciiTrimSpace(unsafe { ptr.?[0..len] });
    if (trimmed.len == 0) return jsInt(0);
    // parseInt base 10 prefix
    let i: usize = 0;
    let neg = false;
    if (trimmed[0] == '-') {
        neg = true;
        i = 1;
    } else if (trimmed[0] == '+') {
        i = 1;
    }
    if (i >= trimmed.len || trimmed[i] < '0' || trimmed[i] > '9') return jsInt(0);
    let acc: i64 = 0;
    while (i < trimmed.len && trimmed[i] >= '0' && trimmed[i] <= '9') : (i += 1) {
        acc = acc * 10 + @as(i64, trimmed[i] - '0');
        if (acc > 2147483647) return jsInt(0);
    }
    if (neg) return jsInt(0);
    return jsInt(@as(i32, @intCast(acc)));
}

@c fn qjs_source_uint_set(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = func_data;
    const brand = magic >> 8;
    const is_height = (magic & 0xFF) != 0;
    const ok_brand = if (brand == 0) b3RequireLocalBrand(ctx, this_val, "source") else b3CheckBrand(ctx, this_val, brand);
    if (!ok_brand) return webidlThrowTypeError(ctx, "Illegal invocation");
    const attr: []const u8 = if (!is_height) "width" else "height";
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    let f: f64 = 0.0;
    if (JS_ToFloat64(ctx, &f, v) != 0) return jsException();
    let u: u32 = 0;
    if (!std.math.isNan(f) && !std.math.isInf(f) && f != 0.0) {
        let t = if (f < 0.0) -@floor(-f) else @floor(f);
        t = @mod(t, 4294967296.0);
        if (t < 0.0) t += 4294967296.0;
        u = @as(u32, @intFromFloat(t));
    }
    if (u > 2147483647) u = 0;
    let buf: [24]u8 = undefined;
    const s = std.fmt.bufPrint(&buf, "{d}", .{u}) catch "0";
    const jstr = jsNewString(ctx, s);
    defer JS_FreeValue(ctx, jstr);
    const res = callSetAttribute(ctx, this_val, attr, jstr);
    JS_FreeValue(ctx, res);
    return jsUndefined();
}

// ============================================================================
// 4. HTMLDataListElement
// ============================================================================

fn collectDatalistOptionsWalk(ctx: *JSContext, node: JSValue, out: JSValue, idx_ptr: *u32) {
    let ch = unsafe { JS_GetPropertyStr(ctx, node, "firstChild") };
    while (isObjectOrFunction(ch)) {
        const ntv = unsafe { JS_GetPropertyStr(ctx, ch, "nodeType") };
        let nt: i32 = 0;
        * = JS_ToInt32(ctx, &nt, ntv);
        JS_FreeValue(ctx, ntv);
        if (nt == 1) {
            if (std.mem.eql(u8, getLowerTagName(ctx, ch), "option")) {
                const up = upgradeElementIfAvail(ctx, ch);
                * = JS_SetPropertyUint32(ctx, out, idx_ptr.*, up);
                idx_ptr.* += 1;
            }
            collectDatalistOptionsWalk(ctx, ch, out, idx_ptr);
        }
        const next = unsafe { JS_GetPropertyStr(ctx, ch, "nextSibling") };
        JS_FreeValue(ctx, ch);
        ch = next;
    }
    JS_FreeValue(ctx, ch);
}

@c fn qjs_datalist_options_source(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    * = magic;
    const dl = unsafe { func_data[0] };
    const out = JS_NewArray(ctx);
    let idx: u32 = 0;
    if (isObjectOrFunction(dl)) {
        collectDatalistOptionsWalk(ctx, dl, out, &idx);
    }
    return out;
}

@c fn qjs_datalist_options_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b3RequireLocalBrand(ctx, this_val, "datalist")) return webidlThrowTypeError(ctx, "Illegal invocation");
    let data: [1]JSValue = [this_val];
    const src_fn = unsafe { JS_NewCFunctionData2(ctx, qjs_datalist_options_source, "", 0, 0, 1, @ptrCast(&data[0])) };
    defer JS_FreeValue(ctx, src_fn);
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const make_fn = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_makeHtmlCollection") };
    defer JS_FreeValue(ctx, make_fn);
    if (JS_IsFunction(ctx, make_fn)) {
        return jsCall1(ctx, make_fn, jsUndefined(), src_fn);
    }
    return jsNewGlobalInstance1(ctx, "HTMLCollection", src_fn);
}

// ============================================================================
// 5. HTMLTrackElement & VTT Loader
// ============================================================================

fn getOrCreateTrackObjectJS(ctx: *JSContext, track_el: JSValue): JSValue {
    if (!isObjectOrFunction(track_el)) return jsNull();
    const existing = unsafe { JS_GetPropertyStr(ctx, track_el, "_textTrack") };
    if (isObjectOrFunction(existing)) return existing;
    JS_FreeValue(ctx, existing);
    const g = JS_GetGlobalObject(ctx);
    const factory = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_createTextTrack") };
    JS_FreeValue(ctx, g);
    const tt = if (JS_IsFunction(ctx, factory)) jsCall1(ctx, factory, jsUndefined(), track_el) else jsUndefined();
    JS_FreeValue(ctx, factory);
    if (!jsIsUndefined(tt) && !jsIsException(tt)) {
        unsafe { * = JS_SetPropertyStr(ctx, track_el, "_textTrack", JS_DupValue(ctx, tt)); }
    }
    return tt;
}

fn parseVttTimestamp(s: []const u8): f64 {
    const t = asciiTrimSpace(s);
    if (t.len < 9) return std.math.nan(f64);
    // Find dot or comma for ms
    let sep_idx: usize = t.len;
    let i: usize = 0;
    while (i < t.len) : (i += 1) {
        if (t[i] == '.' || t[i] == ',') {
            sep_idx = i;
            break;
        }
    }
    if (sep_idx + 4 != t.len) return std.math.nan(f64);
    const ms_s = t[sep_idx + 1 .. t.len];
    let ms: i64 = 0;
    let mi: usize = 0;
    while (mi < 3) : (mi += 1) {
        if (ms_s[mi] < '0' || ms_s[mi] > '9') return std.math.nan(f64);
        ms = ms * 10 + @as(i64, ms_s[mi] - '0');
    }
    const hms = t[0..sep_idx];
    // Split by ':' from right
    let parts: [3]i64 = [0, 0, 0];
    let p_count: usize = 0;
    let end: usize = hms.len;
    let k: usize = hms.len;
    while (k > 0) {
        k -= 1;
        if (hms[k] == ':') {
            if (p_count >= 2) return std.math.nan(f64);
            const seg = hms[k + 1 .. end];
            if (seg.len != 2) return std.math.nan(f64);
            let v: i64 = 0;
            if (seg[0] < '0' || seg[0] > '9' || seg[1] < '0' || seg[1] > '9') return std.math.nan(f64);
            v = @as(i64, seg[0] - '0') * 10 + @as(i64, seg[1] - '0');
            parts[p_count] = v;
            p_count += 1;
            end = k;
        }
    }
    const first = hms[0..end];
    if (first.len == 0) return std.math.nan(f64);
    if (p_count == 1 && first.len != 2) return std.math.nan(f64);
    let fv: i64 = 0;
    let fi: usize = 0;
    while (fi < first.len) : (fi += 1) {
        if (first[fi] < '0' || first[fi] > '9') return std.math.nan(f64);
        fv = fv * 10 + @as(i64, first[fi] - '0');
    }
    parts[p_count] = fv;
    const sec = parts[0];
    const min = parts[1];
    const hr = if (p_count == 2) parts[2] else 0;
    return @as(f64, @floatFromInt(hr * 3600 + min * 60 + sec)) + @as(f64, @floatFromInt(ms)) / 1000.0;
}

fn finishTrackVtt(ctx: *JSContext, track_el: JSValue, seq: i32, vtt_text: []const u8) {
    const cur_seq_v = unsafe { JS_GetPropertyStr(ctx, track_el, "_vttSeq") };
    let cur_seq: i32 = 0;
    * = JS_ToInt32(ctx, &cur_seq, cur_seq_v);
    JS_FreeValue(ctx, cur_seq_v);
    if (cur_seq != seq) return;

    const tt = getOrCreateTrackObjectJS(ctx, track_el);
    defer JS_FreeValue(ctx, tt);
    const add_cue = unsafe { JS_GetPropertyStr(ctx, tt, "addCue") };
    defer JS_FreeValue(ctx, add_cue);

    // Parse blocks separated by blank lines (\n\n or \r\n\r\n)
    let pos: usize = 0;
    while (pos < vtt_text.len) {
        // Skip leading newlines
        while (pos < vtt_text.len && (vtt_text[pos] == '\n' || vtt_text[pos] == '\r')) : (pos += 1) {}
        if (pos >= vtt_text.len) break;
        // Find block end (double newline)
        let block_end = pos;
        while (block_end < vtt_text.len) {
            if (vtt_text[block_end] == '\n') {
                if (block_end + 1 < vtt_text.len && (vtt_text[block_end + 1] == '\n' || (vtt_text[block_end + 1] == '\r' && block_end + 2 < vtt_text.len && vtt_text[block_end + 2] == '\n'))) {
                    break;
                }
            } else if (vtt_text[block_end] == '\r' && block_end + 1 < vtt_text.len && vtt_text[block_end + 1] == '\n') {
                if (block_end + 2 < vtt_text.len && vtt_text[block_end + 2] == '\r' && block_end + 3 < vtt_text.len && vtt_text[block_end + 3] == '\n') {
                    break;
                }
            }
            block_end += 1;
        }
        const block = vtt_text[pos..block_end];
        pos = block_end;

        // Collect non-empty lines in block
        let line_starts: [32]usize = undefined;
        let line_ends: [32]usize = undefined;
        let line_count: usize = 0;
        let lp: usize = 0;
        while (lp < block.len && line_count < 32) {
            let le = lp;
            while (le < block.len && block[le] != '\n' && block[le] != '\r') : (le += 1) {}
            const trimmed = asciiTrimSpace(block[lp..le]);
            if (trimmed.len > 0) {
                line_starts[line_count] = unsafe { @intFromPtr(trimmed.ptr) - @intFromPtr(block.ptr) };
                line_ends[line_count] = line_starts[line_count] + trimmed.len;
                line_count += 1;
            }
            lp = le;
            if (lp < block.len && block[lp] == '\r') lp += 1;
            if (lp < block.len && block[lp] == '\n') lp += 1;
        }
        if (line_count == 0) continue;

        let arrow_idx: usize = line_count;
        let arrow_pos: usize = 0;
        let li: usize = 0;
        while (li < line_count) : (li += 1) {
            const ln = block[line_starts[li]..line_ends[li]];
            if (idx := std.mem.indexOf(u8, ln, "-->")) {
                arrow_idx = li;
                arrow_pos = idx;
                break;
            }
        }
        if (arrow_idx >= line_count) continue;

        const arrow_ln = block[line_starts[arrow_idx]..line_ends[arrow_idx]];
        const t1_s = arrow_ln[0..arrow_pos];
        const rest_s = asciiTrimSpace(arrow_ln[arrow_pos + 3 .. arrow_ln.len]);
        let t2_end: usize = 0;
        while (t2_end < rest_s.len && rest_s[t2_end] != ' ' && rest_s[t2_end] != '\t') : (t2_end += 1) {}
        const t2_s = rest_s[0..t2_end];
        const start_t = parseVttTimestamp(t1_s);
        const end_t = parseVttTimestamp(t2_s);
        if (!std.math.isNan(start_t) && !std.math.isNan(end_t)) {
            // Join payload lines with \n
            let payload_buf: [4096]u8 = undefined;
            let plen: usize = 0;
            let pi: usize = arrow_idx + 1;
            while (pi < line_count) : (pi += 1) {
                if (pi > arrow_idx + 1 && plen < payload_buf.len) {
                    payload_buf[plen] = '\n';
                    plen += 1;
                }
                const pl = block[line_starts[pi]..line_ends[pi]];
                const copy_n = @min(pl.len, payload_buf.len - plen);
                @memcpy(payload_buf[plen .. plen + copy_n], pl[0..copy_n]);
                plen += copy_n;
            }
            const g = JS_GetGlobalObject(ctx);
            const vc_ctor = unsafe { JS_GetPropertyStr(ctx, g, "VTTCue") };
            JS_FreeValue(ctx, g);
            if (JS_IsFunction(ctx, vc_ctor)) {
                const txt_js = jsNewString(ctx, payload_buf[0..plen]);
                let cargs: [3]JSValue = [jsFloat(start_t), jsFloat(end_t), txt_js];
                const cue = JS_CallConstructor(ctx, vc_ctor, 3, unsafe { @ptrCast(&cargs[0]) });
                JS_FreeValue(ctx, txt_js);
                if (isObjectOrFunction(cue)) {
                    if (arrow_idx > 0) {
                        const id_js = jsNewString(ctx, block[line_starts[0]..line_ends[0]]);
                        unsafe { * = JS_SetPropertyStr(ctx, cue, "id", id_js); }
                    }
                    if (JS_IsFunction(ctx, add_cue)) {
                        const ar = jsCall1(ctx, add_cue, tt, cue);
                        JS_FreeValue(ctx, ar);
                    }
                }
                JS_FreeValue(ctx, cue);
            }
            JS_FreeValue(ctx, vc_ctor);
        }
    }
    unsafe { * = JS_SetPropertyStr(ctx, track_el, "_readyState", jsInt(2)); }
    dispatchSimpleEvent(ctx, track_el, "load", false, false, false);
}

@c fn qjs_track_fetch_ok(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = this_val;
    const track_el = unsafe { func_data[0] };
    const vtt_js = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, vtt_js, 0);
    if (ptr != null) {
        finishTrackVtt(ctx, track_el, magic, unsafe { ptr.?[0..len] });
        JS_FreeCString(ctx, ptr);
    } else {
        finishTrackVtt(ctx, track_el, magic, "");
    }
    return jsUndefined();
}

@c fn qjs_track_fetch_err(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    const track_el = unsafe { func_data[0] };
    const cur_seq_v = unsafe { JS_GetPropertyStr(ctx, track_el, "_vttSeq") };
    let cur_seq: i32 = 0;
    * = JS_ToInt32(ctx, &cur_seq, cur_seq_v);
    JS_FreeValue(ctx, cur_seq_v);
    if (cur_seq == magic) {
        unsafe { * = JS_SetPropertyStr(ctx, track_el, "_readyState", jsInt(3)); }
        dispatchSimpleEvent(ctx, track_el, "error", false, false, false);
    }
    return jsUndefined();
}

@c fn qjs_track_fetch_res(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = this_val;
    * = magic;
    * = func_data;
    const res = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    if (isObjectOrFunction(res)) {
        const okv = unsafe { JS_GetPropertyStr(ctx, res, "ok") };
        const is_ok = JS_ToBool(ctx, okv) > 0;
        JS_FreeValue(ctx, okv);
        let type_ok = true;
        if (magic == 0) {
            const tv = unsafe { JS_GetPropertyStr(ctx, res, "type") };
            if (!jsIsUndefined(tv) && !jsIsNull(tv)) {
                let tlen: usize = 0;
                const tptr = JS_ToCStringLen2(ctx, &tlen, tv, 0);
                if (tptr != null) {
                    const ts = unsafe { tptr.?[0..tlen] };
                    type_ok = std.mem.eql(u8, ts, "basic") || std.mem.eql(u8, ts, "default");
                    JS_FreeCString(ctx, tptr);
                }
            }
            JS_FreeValue(ctx, tv);
        }
        if (is_ok && type_ok) {
            const text_fn = unsafe { JS_GetPropertyStr(ctx, res, "text") };
            defer JS_FreeValue(ctx, text_fn);
            if (JS_IsFunction(ctx, text_fn)) {
                return jsCall0(ctx, text_fn, res);
            }
        }
    }
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const p_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Promise") };
    defer JS_FreeValue(ctx, p_ctor);
    const rej_fn = unsafe { JS_GetPropertyStr(ctx, p_ctor, "reject") };
    defer JS_FreeValue(ctx, rej_fn);
    if (JS_IsFunction(ctx, rej_fn)) return jsCall0(ctx, rej_fn, p_ctor);
    return jsUndefined();
}

@c fn qjs_track_load_microtask(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    const track_el = unsafe { func_data[0] };
    const resolved_js = unsafe { func_data[1] };
    const cur_seq_v = unsafe { JS_GetPropertyStr(ctx, track_el, "_vttSeq") };
    let cur_seq: i32 = 0;
    * = JS_ToInt32(ctx, &cur_seq, cur_seq_v);
    JS_FreeValue(ctx, cur_seq_v);
    if (cur_seq != magic) return jsUndefined();

    let rlen: usize = 0;
    const rptr = JS_ToCStringLen2(ctx, &rlen, resolved_js, 0);
    if (rptr == null) return jsUndefined();
    const rs = unsafe { rptr.?[0..rlen] };
    const is_data = asciiStartsWith(rs, "data:");
    if (is_data) {
        let comma_idx: usize = rs.len;
        if (ci := std.mem.indexOf(u8, rs, ",")) comma_idx = ci;
        const raw_data = if (comma_idx < rs.len) rs[comma_idx + 1 .. rs.len] else "";
        const raw_js = jsNewString(ctx, raw_data);
        JS_FreeCString(ctx, rptr);
        defer JS_FreeValue(ctx, raw_js);

        const g = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, g);
        const dec_fn = unsafe { JS_GetPropertyStr(ctx, g, "decodeURIComponent") };
        defer JS_FreeValue(ctx, dec_fn);
        let decoded_js = JS_DupValue(ctx, raw_js);
        if (JS_IsFunction(ctx, dec_fn)) {
            const d = jsCall1(ctx, dec_fn, jsUndefined(), raw_js);
            if (!jsIsException(d)) {
                JS_FreeValue(ctx, decoded_js);
                decoded_js = d;
            } else {
                const exc = JS_GetException(ctx);
                JS_FreeValue(ctx, exc);
            }
        }
        defer JS_FreeValue(ctx, decoded_js);
        let dlen: usize = 0;
        const dptr = JS_ToCStringLen2(ctx, &dlen, decoded_js, 0);
        if (dptr != null) {
            finishTrackVtt(ctx, track_el, magic, unsafe { dptr.?[0..dlen] });
            JS_FreeCString(ctx, dptr);
        }
        return jsUndefined();
    }
    JS_FreeCString(ctx, rptr);

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    let fetch_fn = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_native_fetch") };
    if (!JS_IsFunction(ctx, fetch_fn)) {
        JS_FreeValue(ctx, fetch_fn);
        fetch_fn = unsafe { JS_GetPropertyStr(ctx, g, "fetch") };
    }
    defer JS_FreeValue(ctx, fetch_fn);
    if (JS_IsFunction(ctx, fetch_fn)) {
        let owner_win = JS_DupValue(ctx, g);
        const od = unsafe { JS_GetPropertyStr(ctx, track_el, "ownerDocument") };
        if (isObjectOrFunction(od)) {
            const dv = unsafe { JS_GetPropertyStr(ctx, od, "defaultView") };
            if (isObjectOrFunction(dv)) {
                JS_FreeValue(ctx, owner_win);
                owner_win = dv;
            } else {
                JS_FreeValue(ctx, dv);
            }
        }
        JS_FreeValue(ctx, od);
        defer JS_FreeValue(ctx, owner_win);

        let has_co = false;
        const ha_fn = unsafe { JS_GetPropertyStr(ctx, track_el, "hasAttribute") };
        if (JS_IsFunction(ctx, ha_fn)) {
            const ck = jsNewString(ctx, "crossorigin");
            const hv = jsCall1(ctx, ha_fn, track_el, ck);
            JS_FreeValue(ctx, ck);
            has_co = JS_ToBool(ctx, hv) > 0;
            JS_FreeValue(ctx, hv);
        }
        JS_FreeValue(ctx, ha_fn);

        const init_obj = JS_NewObject(ctx);
        defer JS_FreeValue(ctx, init_obj);
        unsafe {
            * = JS_SetPropertyStr(ctx, init_obj, "_resourceType", jsNewString(ctx, "track"));
            if (!has_co) {
                * = JS_SetPropertyStr(ctx, init_obj, "mode", jsNewString(ctx, "same-origin"));
                * = JS_SetPropertyStr(ctx, init_obj, "credentials", jsNewString(ctx, "same-origin"));
            }
        }
        let fargs: [2]JSValue = [resolved_js, init_obj];
        const fp = unsafe { JS_Call(ctx, fetch_fn, owner_win, 2, @ptrCast(&fargs[0])) };
        if (isObjectOrFunction(fp)) {
            const then1 = unsafe { JS_GetPropertyStr(ctx, fp, "then") };
            if (JS_IsFunction(ctx, then1)) {
                let dummy: [1]JSValue = [jsUndefined()];
                const cb_magic: i32 = if (has_co) 1 else 0;
                const cb1 = unsafe { JS_NewCFunctionData2(ctx, qjs_track_fetch_res, "", 1, cb_magic, 0, @ptrCast(&dummy[0])) };
                const fp2 = jsCall1(ctx, then1, fp, cb1);
                JS_FreeValue(ctx, cb1);
                if (isObjectOrFunction(fp2)) {
                    const then2 = unsafe { JS_GetPropertyStr(ctx, fp2, "then") };
                    if (JS_IsFunction(ctx, then2)) {
                        let fdata: [1]JSValue = [track_el];
                        const ok_cb = unsafe { JS_NewCFunctionData2(ctx, qjs_track_fetch_ok, "", 1, magic, 1, @ptrCast(&fdata[0])) };
                        const err_cb = unsafe { JS_NewCFunctionData2(ctx, qjs_track_fetch_err, "", 1, magic, 1, @ptrCast(&fdata[0])) };
                        const fp3 = jsCall2(ctx, then2, fp2, ok_cb, err_cb);
                        JS_FreeValue(ctx, ok_cb);
                        JS_FreeValue(ctx, err_cb);
                        JS_FreeValue(ctx, fp3);
                    }
                    JS_FreeValue(ctx, then2);
                }
                JS_FreeValue(ctx, fp2);
            }
            JS_FreeValue(ctx, then1);
        }
        JS_FreeValue(ctx, fp);
    }
    return jsUndefined();
}

fn loadTrackVttJS(ctx: *JSContext, track_el: JSValue) {
    if (!isObjectOrFunction(track_el)) return;
    const src_raw = callGetAttribute(ctx, track_el, "src");
    defer JS_FreeValue(ctx, src_raw);
    if (jsIsNull(src_raw) || jsIsUndefined(src_raw) || JS_ToBool(ctx, src_raw) == 0) return;

    const seq_v = unsafe { JS_GetPropertyStr(ctx, track_el, "_vttSeq") };
    let seq: i32 = 0;
    * = JS_ToInt32(ctx, &seq, seq_v);
    JS_FreeValue(ctx, seq_v);
    seq += 1;
    unsafe {
        * = JS_SetPropertyStr(ctx, track_el, "_vttSeq", jsInt(seq));
        * = JS_SetPropertyStr(ctx, track_el, "_readyState", jsInt(1));
    }
    const resolved = resolveMediaUrlJS(ctx, track_el, src_raw);
    defer JS_FreeValue(ctx, resolved);

    let data: [2]JSValue = [track_el, resolved];
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const p_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Promise") };
    defer JS_FreeValue(ctx, p_ctor);
    const res_fn = unsafe { JS_GetPropertyStr(ctx, p_ctor, "resolve") };
    defer JS_FreeValue(ctx, res_fn);
    if (JS_IsFunction(ctx, res_fn)) {
        const p = jsCall0(ctx, res_fn, p_ctor);
        defer JS_FreeValue(ctx, p);
        const then_fn = unsafe { JS_GetPropertyStr(ctx, p, "then") };
        defer JS_FreeValue(ctx, then_fn);
        if (JS_IsFunction(ctx, then_fn)) {
            const cb = unsafe { JS_NewCFunctionData2(ctx, qjs_track_load_microtask, "", 0, seq, 2, @ptrCast(&data[0])) };
            const r = jsCall1(ctx, then_fn, p, cb);
            JS_FreeValue(ctx, cb);
            JS_FreeValue(ctx, r);
        }
    }
}

@c fn qjs_track_kind_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b3RequireLocalBrand(ctx, this_val, "track")) return webidlThrowTypeError(ctx, "Illegal invocation");
    const tt = getOrCreateTrackObjectJS(ctx, this_val);
    defer JS_FreeValue(ctx, tt);
    if (!isObjectOrFunction(tt)) return jsNewString(ctx, "metadata");
    return unsafe { JS_GetPropertyStr(ctx, tt, "kind") };
}

@c fn qjs_track_kind_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b3RequireLocalBrand(ctx, this_val, "track")) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const res = callSetAttribute(ctx, this_val, "kind", v);
    JS_FreeValue(ctx, res);
    return jsUndefined();
}

@c fn qjs_track_src_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b3RequireLocalBrand(ctx, this_val, "track")) return webidlThrowTypeError(ctx, "Illegal invocation");
    const raw = callGetAttribute(ctx, this_val, "src");
    defer JS_FreeValue(ctx, raw);
    if (jsIsNull(raw) || jsIsUndefined(raw)) return jsNewString(ctx, "");
    return resolveMediaUrlJS(ctx, this_val, raw);
}

@c fn qjs_track_src_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b3RequireLocalBrand(ctx, this_val, "track")) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const res = callSetAttribute(ctx, this_val, "src", v);
    JS_FreeValue(ctx, res);
    loadTrackVttJS(ctx, this_val);
    return jsUndefined();
}

@c fn qjs_track_track_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b3RequireLocalBrand(ctx, this_val, "track")) return webidlThrowTypeError(ctx, "Illegal invocation");
    return getOrCreateTrackObjectJS(ctx, this_val);
}

@c fn qjs_track_ready_state_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b3RequireLocalBrand(ctx, this_val, "track")) return webidlThrowTypeError(ctx, "Illegal invocation");
    const rs = unsafe { JS_GetPropertyStr(ctx, this_val, "_readyState") };
    defer JS_FreeValue(ctx, rs);
    if (rs.tag == JS_TAG_INT) return JS_DupValue(ctx, rs);
    return jsInt(0);
}

// ============================================================================
// 6. HTMLMediaElement, HTMLVideoElement, HTMLAudioElement, Audio
// ============================================================================

fn getMediaStateObj(ctx: *JSContext, el: JSValue): JSValue {
    const wm = getBatch3MediaWeakMap(ctx);
    if (!isObjectOrFunction(wm)) return JS_NewObject(ctx);
    const get_fn = unsafe { JS_GetPropertyStr(ctx, wm, "get") };
    let st = if (JS_IsFunction(ctx, get_fn)) jsCall1(ctx, get_fn, wm, el) else jsUndefined();
    JS_FreeValue(ctx, get_fn);
    if (isObjectOrFunction(st)) return st;
    JS_FreeValue(ctx, st);

    st = JS_NewObject(ctx);
    unsafe {
        * = JS_SetPropertyStr(ctx, st, "paused", jsBool(true));
        * = JS_SetPropertyStr(ctx, st, "volume", jsFloat(1.0));
        * = JS_SetPropertyStr(ctx, st, "muted", jsBool(false));
        * = JS_SetPropertyStr(ctx, st, "playbackRate", jsFloat(1.0));
        * = JS_SetPropertyStr(ctx, st, "defaultPlaybackRate", jsFloat(1.0));
        * = JS_SetPropertyStr(ctx, st, "currentTime", jsFloat(0.0));
        * = JS_SetPropertyStr(ctx, st, "duration", jsFloat(std.math.nan(f64)));
        * = JS_SetPropertyStr(ctx, st, "ended", jsBool(false));
        * = JS_SetPropertyStr(ctx, st, "seeking", jsBool(false));
        * = JS_SetPropertyStr(ctx, st, "readyState", jsInt(0));
        * = JS_SetPropertyStr(ctx, st, "networkState", jsInt(0));
        * = JS_SetPropertyStr(ctx, st, "currentSrc", jsNewString(ctx, ""));
        * = JS_SetPropertyStr(ctx, st, "preservesPitch", jsBool(true));
    }
    const set_fn = unsafe { JS_GetPropertyStr(ctx, wm, "set") };
    if (JS_IsFunction(ctx, set_fn)) {
        const sr = jsCall2(ctx, set_fn, wm, el, st);
        JS_FreeValue(ctx, sr);
    }
    JS_FreeValue(ctx, set_fn);
    return st;
}

@c fn qjs_media_cross_origin_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b3RequireMediaBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = callGetAttribute(ctx, this_val, "crossorigin");
    defer JS_FreeValue(ctx, v);
    if (jsIsNull(v) || jsIsUndefined(v)) return jsNull();
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, v, 0);
    if (ptr == null) return jsNewString(ctx, "anonymous");
    const is_uc = asciiLowerEq(unsafe { ptr.?[0..len] }, "use-credentials");
    JS_FreeCString(ctx, ptr);
    return jsNewString(ctx, if (is_uc) "use-credentials" else "anonymous");
}

@c fn qjs_media_cross_origin_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b3RequireMediaBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    if (jsIsNull(v) || jsIsUndefined(v)) {
        const res = callRemoveAttribute(ctx, this_val, "crossorigin");
        JS_FreeValue(ctx, res);
    } else {
        const res = callSetAttribute(ctx, this_val, "crossorigin", v);
        JS_FreeValue(ctx, res);
    }
    return jsUndefined();
}

@c fn qjs_media_state_prop_get(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = argc;
    * = argv;
    * = func_data;
    if (!b3RequireMediaBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const st = getMediaStateObj(ctx, this_val);
    defer JS_FreeValue(ctx, st);
    if (magic == 0) return unsafe { JS_GetPropertyStr(ctx, st, "paused") };
    if (magic == 1) return unsafe { JS_GetPropertyStr(ctx, st, "volume") };
    if (magic == 2) return unsafe { JS_GetPropertyStr(ctx, st, "muted") };
    if (magic == 3) return unsafe { JS_GetPropertyStr(ctx, st, "playbackRate") };
    if (magic == 4) return unsafe { JS_GetPropertyStr(ctx, st, "defaultPlaybackRate") };
    if (magic == 5) return unsafe { JS_GetPropertyStr(ctx, st, "currentTime") };
    if (magic == 6) return unsafe { JS_GetPropertyStr(ctx, st, "duration") };
    if (magic == 7) return unsafe { JS_GetPropertyStr(ctx, st, "ended") };
    if (magic == 8) return unsafe { JS_GetPropertyStr(ctx, st, "seeking") };
    if (magic == 9) return unsafe { JS_GetPropertyStr(ctx, st, "readyState") };
    if (magic == 10) return unsafe { JS_GetPropertyStr(ctx, st, "networkState") };
    if (magic == 11) return unsafe { JS_GetPropertyStr(ctx, st, "preservesPitch") };
    return jsUndefined();
}

@c fn qjs_media_volume_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b3RequireMediaBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    let num: f64 = 0.0;
    if (JS_ToFloat64(ctx, &num, v) != 0) return jsException();
    if (std.math.isNan(num) || std.math.isInf(num) || num < 0.0 || num > 1.0) {
        let buf: [160]u8 = undefined;
        const msg = std.fmt.bufPrint(&buf, "Failed to set the 'volume' property on 'HTMLMediaElement': The volume provided ({d}) is outside the range [0, 1].", .{num}) catch "Invalid volume";
        return webidlThrowDOMException(ctx, msg, "IndexSizeError");
    }
    const st = getMediaStateObj(ctx, this_val);
    defer JS_FreeValue(ctx, st);
    unsafe { * = JS_SetPropertyStr(ctx, st, "volume", jsFloat(num)); }
    return jsUndefined();
}

@c fn qjs_media_muted_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b3RequireMediaBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const st = getMediaStateObj(ctx, this_val);
    defer JS_FreeValue(ctx, st);
    unsafe { * = JS_SetPropertyStr(ctx, st, "muted", jsBool(JS_ToBool(ctx, v) > 0)); }
    return jsUndefined();
}

@c fn qjs_media_preserves_pitch_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b3RequireMediaBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const st = getMediaStateObj(ctx, this_val);
    defer JS_FreeValue(ctx, st);
    unsafe { * = JS_SetPropertyStr(ctx, st, "preservesPitch", jsBool(JS_ToBool(ctx, v) > 0)); }
    return jsUndefined();
}

@c fn qjs_media_rate_set(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = func_data;
    if (!b3RequireMediaBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    let num: f64 = 0.0;
    if (JS_ToFloat64(ctx, &num, v) != 0) return jsException();
    if (std.math.isNan(num) || std.math.isInf(num)) {
        const msg = if (magic == 0)
            "Failed to set the 'playbackRate' property on 'HTMLMediaElement': The provided double value is non-finite."
        else
            "Failed to set the 'defaultPlaybackRate' property on 'HTMLMediaElement': The provided double value is non-finite.";
        return webidlThrowTypeError(ctx, msg);
    }
    const st = getMediaStateObj(ctx, this_val);
    defer JS_FreeValue(ctx, st);
    if (magic == 0) {
        unsafe { * = JS_SetPropertyStr(ctx, st, "playbackRate", jsFloat(num)); }
    } else {
        unsafe { * = JS_SetPropertyStr(ctx, st, "defaultPlaybackRate", jsFloat(num)); }
    }
    return jsUndefined();
}

@c fn qjs_media_current_time_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b3RequireMediaBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    let num: f64 = 0.0;
    if (JS_ToFloat64(ctx, &num, v) != 0) return jsException();
    if (std.math.isNan(num) || std.math.isInf(num)) {
        return webidlThrowTypeError(ctx, "Failed to set the 'currentTime' property on 'HTMLMediaElement': The provided double value is non-finite.");
    }
    const st = getMediaStateObj(ctx, this_val);
    defer JS_FreeValue(ctx, st);
    unsafe { * = JS_SetPropertyStr(ctx, st, "currentTime", jsFloat(if (num < 0.0) 0.0 else num)); }
    return jsUndefined();
}

@c fn qjs_media_fast_seek(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b3RequireMediaBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to execute 'fastSeek' on 'HTMLMediaElement': 1 argument required, but only 0 present.");
    }
    let num: f64 = 0.0;
    if (JS_ToFloat64(ctx, &num, unsafe { argv[0] }) != 0) return jsException();
    if (std.math.isNan(num) || std.math.isInf(num)) {
        return webidlThrowTypeError(ctx, "Failed to execute 'fastSeek' on 'HTMLMediaElement': The provided double value is non-finite.");
    }
    const st = getMediaStateObj(ctx, this_val);
    defer JS_FreeValue(ctx, st);
    unsafe { * = JS_SetPropertyStr(ctx, st, "currentTime", jsFloat(if (num < 0.0) 0.0 else num)); }
    return jsUndefined();
}

@c fn qjs_media_get_start_date(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b3RequireMediaBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return JS_NewDate(ctx, std.math.nan(f64));
}

fn finishMediaLoadJS(ctx: *JSContext, el: JSValue, st: JSValue, seq: i32, ok: bool) {
    const cur_v = unsafe { JS_GetPropertyStr(ctx, st, "_loadSeq") };
    let cur_seq: i32 = 0;
    * = JS_ToInt32(ctx, &cur_seq, cur_v);
    JS_FreeValue(ctx, cur_v);
    if (cur_seq != seq) return;
    if (ok) {
        unsafe {
            * = JS_SetPropertyStr(ctx, st, "readyState", jsInt(4));
            * = JS_SetPropertyStr(ctx, st, "_error", jsNull());
        }
    } else {
        unsafe {
            * = JS_SetPropertyStr(ctx, st, "networkState", jsInt(3));
            * = JS_SetPropertyStr(ctx, st, "_error", createMediaError(ctx, 4, ""));
        }
    }
    if (ok) {
        dispatchSimpleEvent(ctx, el, "loadeddata", false, false, false);
        dispatchSimpleEvent(ctx, el, "canplay", false, false, false);
        dispatchSimpleEvent(ctx, el, "canplaythrough", false, false, false);
        if (callHasAttribute(ctx, el, "autoplay")) {
            const pv = unsafe { JS_GetPropertyStr(ctx, st, "paused") };
            const is_paused = JS_ToBool(ctx, pv) > 0;
            JS_FreeValue(ctx, pv);
            if (is_paused) {
                const play_fn = unsafe { JS_GetPropertyStr(ctx, el, "play") };
                if (JS_IsFunction(ctx, play_fn)) {
                    const pr = jsCall0(ctx, play_fn, el);
                    if (jsIsException(pr)) b3ClearExc(ctx) else JS_FreeValue(ctx, pr);
                }
                JS_FreeValue(ctx, play_fn);
            }
        }
    } else {
        dispatchSimpleEvent(ctx, el, "error", false, false, false);
    }
    const cb = if (ok) unsafe { JS_GetPropertyStr(ctx, el, "onload") } else unsafe { JS_GetPropertyStr(ctx, el, "onerror") };
    defer JS_FreeValue(ctx, cb);
    if (JS_IsFunction(ctx, cb)) {
        const ename = jsNewString(ctx, if (ok) "load" else "error");
        defer JS_FreeValue(ctx, ename);
        const opts = JS_NewObject(ctx);
        unsafe {
            * = JS_SetPropertyStr(ctx, opts, "bubbles", jsBool(false));
            * = JS_SetPropertyStr(ctx, opts, "cancelable", jsBool(false));
        }
        defer JS_FreeValue(ctx, opts);
        const ev = jsNewGlobalInstance2(ctx, "Event", ename, opts);
        defer JS_FreeValue(ctx, ev);
        const r = jsCall1(ctx, cb, el, ev);
        if (jsIsException(r)) {
            const exc = JS_GetException(ctx);
            JS_FreeValue(ctx, exc);
        } else {
            JS_FreeValue(ctx, r);
        }
    }
}

@c fn qjs_media_fetch_ok(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = this_val;
    const el = unsafe { func_data[0] };
    const st = unsafe { func_data[1] };
    const res = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    let ok = false;
    if (isObjectOrFunction(res)) {
        const okv = unsafe { JS_GetPropertyStr(ctx, res, "ok") };
        if (JS_ToBool(ctx, okv) > 0) ok = true;
        JS_FreeValue(ctx, okv);
        if (!ok) {
            const tv = unsafe { JS_GetPropertyStr(ctx, res, "type") };
            let tlen: usize = 0;
            const tptr = JS_ToCStringLen2(ctx, &tlen, tv, 0);
            if (tptr != null) {
                ok = std.mem.eql(u8, unsafe { tptr.?[0..tlen] }, "opaque");
                JS_FreeCString(ctx, tptr);
            }
            JS_FreeValue(ctx, tv);
        }
    }
    finishMediaLoadJS(ctx, el, st, magic, ok);
    return jsUndefined();
}

@c fn qjs_media_fetch_err(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    const el = unsafe { func_data[0] };
    const st = unsafe { func_data[1] };
    finishMediaLoadJS(ctx, el, st, magic, false);
    return jsUndefined();
}

fn b3CspExtractOrigin(url: []const u8): []const u8 {
    let scheme_end: usize = 0;
    if (se := std.mem.indexOf(u8, url, "://")) {
        scheme_end = se;
    } else {
        return "";
    }
    const after_scheme = scheme_end + 3;
    const slash = std.mem.indexOfScalarPos(u8, url, after_scheme, '/') ?? url.len;
    const q = std.mem.indexOfScalarPos(u8, url, after_scheme, '?') ?? url.len;
    const h = std.mem.indexOfScalarPos(u8, url, after_scheme, '#') ?? url.len;
    const end = @min(slash, @min(q, h));
    return url[0..end];
}

fn b3CspTokenMatchesUrl(tok: []const u8, doc_origin: []const u8, url: []const u8): bool {
    if (tok.len == 0) return false;
    if (std.ascii.eqlIgnoreCase(tok, "'none'")) return false;
    if (std.mem.eql(u8, tok, "*")) {
        if (std.ascii.startsWithIgnoreCase(url, "blob:") ||
            std.ascii.startsWithIgnoreCase(url, "data:") ||
            std.ascii.startsWithIgnoreCase(url, "filesystem:"))
        {
            return false;
        }
        return true;
    }
    if (std.ascii.eqlIgnoreCase(tok, "'self'")) {
        if (doc_origin.len == 0) return false;
        if (std.ascii.startsWithIgnoreCase(url, "blob:") ||
            std.ascii.startsWithIgnoreCase(url, "data:") ||
            std.ascii.startsWithIgnoreCase(url, "filesystem:"))
        {
            return false;
        }
        const u_orig = b3CspExtractOrigin(url);
        return u_orig.len > 0 && std.ascii.eqlIgnoreCase(u_orig, doc_origin);
    }
    if (tok[tok.len - 1] == ':') {
        return std.ascii.startsWithIgnoreCase(url, tok);
    }
    // Host / origin source match
    let target = url;
    let pat = tok;
    if (ps := std.mem.indexOf(u8, pat, "://")) {
        let ts: usize = 0;
        if (tsi := std.mem.indexOf(u8, target, "://")) {
            ts = tsi;
        } else {
            return false;
        }
        if (!std.ascii.eqlIgnoreCase(target[0..ts], pat[0..ps])) return false;
        target = target[ts + 3 ..];
        pat = pat[ps + 3 ..];
    } else if (ts := std.mem.indexOf(u8, target, "://")) {
        target = target[ts + 3 ..];
    }
    const p_slash = std.mem.indexOfScalar(u8, pat, '/');
    let p_host = pat;
    let p_path: []const u8 = "";
    if (i := p_slash) {
        p_host = pat[0..i];
        p_path = pat[i..];
    }
    const t_slash = std.mem.indexOfScalar(u8, target, '/');
    let t_host = target;
    let t_path: []const u8 = "/";
    if (i := t_slash) {
        t_host = target[0..i];
        t_path = target[i..];
    }
    let host_ok = false;
    if (std.mem.startsWith(u8, p_host, "*.")) {
        const suffix = p_host[1..];
        host_ok = t_host.len > suffix.len && std.ascii.endsWithIgnoreCase(t_host, suffix);
    } else {
        host_ok = std.ascii.eqlIgnoreCase(t_host, p_host);
    }
    if (!host_ok) return false;
    if (p_path.len == 0) return true;
    if (p_path[p_path.len - 1] == '/') return std.mem.startsWith(u8, t_path, p_path);
    return std.mem.eql(u8, t_path, p_path);
}

fn b3CspAllowsMediaSrc(doc_csp: []const u8, doc_origin: []const u8, url: []const u8): bool {
    if (doc_csp.len == 0) return true;
    let pol_it = std.mem.splitScalar(u8, doc_csp, '\n');
    while (pol_raw := pol_it.next()) {
        const pol = std.mem.trim(u8, pol_raw, " \t\r\n");
        if (pol.len == 0) continue;
        let has_media = false;
        let media_val: []const u8 = "";
        let has_default = false;
        let default_val: []const u8 = "";
        let dir_it = std.mem.splitScalar(u8, pol, ';');
        while (dir_raw := dir_it.next()) {
            const dir = std.mem.trim(u8, dir_raw, " \t\r\n");
            if (dir.len == 0) continue;
            let sp: usize = 0;
            while (sp < dir.len && dir[sp] != ' ' && dir[sp] != '\t' && dir[sp] != '\r' && dir[sp] != '\n') : (sp += 1) {}
            const name = dir[0..sp];
            const val = std.mem.trim(u8, dir[sp..], " \t\r\n");
            if (std.ascii.eqlIgnoreCase(name, "media-src")) {
                has_media = true;
                media_val = val;
            } else if (std.ascii.eqlIgnoreCase(name, "default-src")) {
                has_default = true;
                default_val = val;
            }
        }
        if (!has_media && !has_default) continue;
        const eff = if (has_media) media_val else default_val;
        if (eff.len == 0) return false;
        let matched = false;
        let tok_it = std.mem.tokenizeAny(u8, eff, " \t\r\n");
        while (tok := tok_it.next()) {
            if (b3CspTokenMatchesUrl(tok, doc_origin, url)) {
                matched = true;
                break;
            }
        }
        if (!matched) return false;
    }
    return true;
}

fn b3DispatchMediaCspViolation(ctx: *JSContext, g: JSValue, el: JSValue, blocked_uri: []const u8, original_policy: []const u8) {
    let target = el;
    let owns_target = false;
    const is_conn = unsafe { JS_GetPropertyStr(ctx, el, "isConnected") };
    const connected = JS_ToBool(ctx, is_conn) > 0;
    JS_FreeValue(ctx, is_conn);
    const doc = unsafe { JS_GetPropertyStr(ctx, el, "ownerDocument") };
    defer JS_FreeValue(ctx, doc);
    if (!connected && isObjectOrFunction(doc)) {
        target = doc;
    }
    let doc_uri_val = jsNewString(ctx, "");
    if (isObjectOrFunction(doc)) {
        const du = unsafe { JS_GetPropertyStr(ctx, doc, "URL") };
        if (JS_ToBool(ctx, du) > 0) {
            JS_FreeValue(ctx, doc_uri_val);
            doc_uri_val = du;
        } else {
            JS_FreeValue(ctx, du);
        }
    }
    defer JS_FreeValue(ctx, doc_uri_val);
    const disp = unsafe { JS_GetPropertyStr(ctx, target, "dispatchEvent") };
    defer JS_FreeValue(ctx, disp);
    if (!JS_IsFunction(ctx, disp)) return;

    const spv_ctor = unsafe { JS_GetPropertyStr(ctx, g, "SecurityPolicyViolationEvent") };
    defer JS_FreeValue(ctx, spv_ctor);
    let ev = jsUndefined();
    if (JS_IsFunction(ctx, spv_ctor)) {
        const ename = jsNewString(ctx, "securitypolicyviolation");
        defer JS_FreeValue(ctx, ename);
        const init = JS_NewObject(ctx);
        defer JS_FreeValue(ctx, init);
        unsafe {
            * = JS_SetPropertyStr(ctx, init, "documentURI", JS_DupValue(ctx, doc_uri_val));
            * = JS_SetPropertyStr(ctx, init, "blockedURI", jsNewString(ctx, blocked_uri));
            * = JS_SetPropertyStr(ctx, init, "violatedDirective", jsNewString(ctx, "media-src"));
            * = JS_SetPropertyStr(ctx, init, "effectiveDirective", jsNewString(ctx, "media-src"));
            * = JS_SetPropertyStr(ctx, init, "originalPolicy", jsNewString(ctx, original_policy));
            * = JS_SetPropertyStr(ctx, init, "disposition", jsNewString(ctx, "enforce"));
            * = JS_SetPropertyStr(ctx, init, "sample", jsNewString(ctx, ""));
            * = JS_SetPropertyStr(ctx, init, "bubbles", jsBool(true));
            * = JS_SetPropertyStr(ctx, init, "cancelable", jsBool(false));
            * = JS_SetPropertyStr(ctx, init, "composed", jsBool(true));
        }
        ev = jsNewGlobalInstance2(ctx, "SecurityPolicyViolationEvent", ename, init);
    } else {
        const ename = jsNewString(ctx, "securitypolicyviolation");
        defer JS_FreeValue(ctx, ename);
        const init = JS_NewObject(ctx);
        defer JS_FreeValue(ctx, init);
        unsafe {
            * = JS_SetPropertyStr(ctx, init, "bubbles", jsBool(true));
            * = JS_SetPropertyStr(ctx, init, "cancelable", jsBool(false));
            * = JS_SetPropertyStr(ctx, init, "composed", jsBool(true));
        }
        ev = jsNewGlobalInstance2(ctx, "Event", ename, init);
    }
    defer JS_FreeValue(ctx, ev);
    if (isObjectOrFunction(ev)) {
        const r = jsCall1(ctx, disp, target, ev);
        JS_FreeValue(ctx, r);
    }
    * = owns_target;
}

@c fn qjs_media_src_microtask(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    const el = unsafe { func_data[0] };
    const st = unsafe { func_data[1] };
    const resolved_js = unsafe { func_data[2] };

    const cur_v = unsafe { JS_GetPropertyStr(ctx, st, "_loadSeq") };
    let cur_seq: i32 = 0;
    * = JS_ToInt32(ctx, &cur_seq, cur_v);
    JS_FreeValue(ctx, cur_v);
    if (cur_seq != magic) return jsUndefined();

    let rlen: usize = 0;
    const rptr = JS_ToCStringLen2(ctx, &rlen, resolved_js, 0);
    if (rptr != null) {
        const is_invalid_data = std.mem.eql(u8, unsafe { rptr.?[0..rlen] }, "data:,");
        JS_FreeCString(ctx, rptr);
        if (is_invalid_data) {
            finishMediaLoadJS(ctx, el, st, magic, false);
            return jsUndefined();
        }
    }

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);

    // CSP media-src check before fetch
    const csp_v = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_doc_csp") };
    defer JS_FreeValue(ctx, csp_v);
    let csp_len: usize = 0;
    const csp_ptr = JS_ToCStringLen2(ctx, &csp_len, csp_v, 0);
    if (csp_ptr != null) {
        defer JS_FreeCString(ctx, csp_ptr);
        const csp_s = unsafe { csp_ptr.?[0..csp_len] };
        if (csp_s.len > 0) {
            let ulen: usize = 0;
            const uptr = JS_ToCStringLen2(ctx, &ulen, resolved_js, 0);
            if (uptr != null) {
                defer JS_FreeCString(ctx, uptr);
                const url_s = unsafe { uptr.?[0..ulen] };
                let orig_v = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_doc_origin") };
                if (orig_v.tag != JS_TAG_STRING) {
                    JS_FreeValue(ctx, orig_v);
                    orig_v = jsUndefined();
                    const loc_v = unsafe { JS_GetPropertyStr(ctx, g, "location") };
                    if (isObjectOrFunction(loc_v)) {
                        orig_v = unsafe { JS_GetPropertyStr(ctx, loc_v, "origin") };
                    }
                    JS_FreeValue(ctx, loc_v);
                }
                defer JS_FreeValue(ctx, orig_v);
                let olen: usize = 0;
                const optr = if (orig_v.tag == JS_TAG_STRING) JS_ToCStringLen2(ctx, &olen, orig_v, 0) else null;
                defer if (optr != null) JS_FreeCString(ctx, optr);
                const doc_orig = if (optr != null) unsafe { optr.?[0..olen] } else "";
                if (!b3CspAllowsMediaSrc(csp_s, doc_orig, url_s)) {
                    const blocked_uri = if (std.ascii.startsWithIgnoreCase(url_s, "blob:"))
                        "blob"
                    else if (std.ascii.startsWithIgnoreCase(url_s, "data:"))
                        "data"
                    else
                        url_s;
                    b3DispatchMediaCspViolation(ctx, g, el, blocked_uri, csp_s);
                    finishMediaLoadJS(ctx, el, st, magic, false);
                    return jsUndefined();
                }
            }
        }
    }

    let fetch_fn = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_native_fetch") };
    if (!JS_IsFunction(ctx, fetch_fn)) {
        JS_FreeValue(ctx, fetch_fn);
        fetch_fn = unsafe { JS_GetPropertyStr(ctx, g, "fetch") };
    }
    defer JS_FreeValue(ctx, fetch_fn);
    if (!JS_IsFunction(ctx, fetch_fn)) {
        finishMediaLoadJS(ctx, el, st, magic, true);
        return jsUndefined();
    }

    let is_audio_tag = false;
    {
        const tn_v = unsafe { JS_GetPropertyStr(ctx, el, "tagName") };
        if (tn_v.tag == JS_TAG_STRING) {
            let tnlen: usize = 0;
            const tnptr = JS_ToCStringLen2(ctx, &tnlen, tn_v, 0);
            if (tnptr != null) {
                is_audio_tag = std.ascii.eqlIgnoreCase(unsafe { tnptr.?[0..tnlen] }, "audio");
                JS_FreeCString(ctx, tnptr);
            }
        }
        if (jsIsException(tn_v)) b3ClearExc(ctx) else JS_FreeValue(ctx, tn_v);
    }
    const res_type: []const u8 = if (is_audio_tag) "audio" else "video";
    let co_is_null = true;
    let co_use_creds = false;
    {
        const ga_fn = unsafe { JS_GetPropertyStr(ctx, el, "getAttribute") };
        if (JS_IsFunction(ctx, ga_fn)) {
            const co_key = jsNewString(ctx, "crossorigin");
            const co_v = jsCall1(ctx, ga_fn, el, co_key);
            JS_FreeValue(ctx, co_key);
            if (!jsIsException(co_v) && !jsIsNull(co_v) && !jsIsUndefined(co_v)) {
                co_is_null = false;
                if (co_v.tag == JS_TAG_STRING) {
                    let colen: usize = 0;
                    const coptr = JS_ToCStringLen2(ctx, &colen, co_v, 0);
                    if (coptr != null) {
                        const cos = std.mem.trim(u8, unsafe { coptr.?[0..colen] }, " \t\r\n");
                        if (std.ascii.eqlIgnoreCase(cos, "use-credentials")) {
                            co_use_creds = true;
                        }
                        JS_FreeCString(ctx, coptr);
                    }
                }
            }
            if (jsIsException(co_v)) b3ClearExc(ctx) else JS_FreeValue(ctx, co_v);
        }
        JS_FreeValue(ctx, ga_fn);
    }
    const f_mode: []const u8 = if (co_is_null) "no-cors" else "cors";
    const f_creds: []const u8 = if (co_is_null || co_use_creds) "include" else "same-origin";
    let fetch_this = jsUndefined();
    let owns_ft = false;
    const od_m = unsafe { JS_GetPropertyStr(ctx, el, "ownerDocument") };
    if (isObjectOrFunction(od_m)) {
        const dv_m = unsafe { JS_GetPropertyStr(ctx, od_m, "defaultView") };
        if (isObjectOrFunction(dv_m)) {
            fetch_this = dv_m;
            owns_ft = true;
        } else {
            JS_FreeValue(ctx, dv_m);
        }
    }
    JS_FreeValue(ctx, od_m);
    const opts = JS_NewObject(ctx);
    unsafe {
        * = JS_SetPropertyStr(ctx, opts, "mode", jsNewString(ctx, f_mode));
        * = JS_SetPropertyStr(ctx, opts, "credentials", jsNewString(ctx, f_creds));
        * = JS_SetPropertyStr(ctx, opts, "_resourceType", jsNewString(ctx, res_type));
    }
    const fp = jsCall2(ctx, fetch_fn, fetch_this, resolved_js, opts);
    JS_FreeValue(ctx, opts);
    if (owns_ft) JS_FreeValue(ctx, fetch_this);
    if (isObjectOrFunction(fp)) {
        const then_fn = unsafe { JS_GetPropertyStr(ctx, fp, "then") };
        if (JS_IsFunction(ctx, then_fn)) {
            let fdata: [2]JSValue = [el, st];
            const ok_cb = unsafe { JS_NewCFunctionData2(ctx, qjs_media_fetch_ok, "", 1, magic, 2, @ptrCast(&fdata[0])) };
            const err_cb = unsafe { JS_NewCFunctionData2(ctx, qjs_media_fetch_err, "", 1, magic, 2, @ptrCast(&fdata[0])) };
            const fp2 = jsCall2(ctx, then_fn, fp, ok_cb, err_cb);
            JS_FreeValue(ctx, ok_cb);
            JS_FreeValue(ctx, err_cb);
            JS_FreeValue(ctx, fp2);
        }
        JS_FreeValue(ctx, then_fn);
    }
    JS_FreeValue(ctx, fp);
    return jsUndefined();
}

@c fn qjs_media_src_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b3RequireMediaBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const raw = callGetAttribute(ctx, this_val, "src");
    defer JS_FreeValue(ctx, raw);
    if (jsIsNull(raw) || jsIsUndefined(raw)) return jsNewString(ctx, "");
    return resolveMediaUrlJS(ctx, this_val, raw);
}

@c fn qjs_media_src_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b3RequireMediaBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const s = toJsStringVal(ctx, v);
    defer JS_FreeValue(ctx, s);
    const ar = callSetAttribute(ctx, this_val, "src", s);
    JS_FreeValue(ctx, ar);

    const resolved = resolveMediaUrlJS(ctx, this_val, s);
    defer JS_FreeValue(ctx, resolved);
    const st = getMediaStateObj(ctx, this_val);
    defer JS_FreeValue(ctx, st);
    unsafe {
        * = JS_SetPropertyStr(ctx, st, "currentSrc", JS_DupValue(ctx, resolved));
        * = JS_SetPropertyStr(ctx, st, "_error", jsNull());
    }

    const seq_v = unsafe { JS_GetPropertyStr(ctx, st, "_loadSeq") };
    let seq: i32 = 0;
    * = JS_ToInt32(ctx, &seq, seq_v);
    JS_FreeValue(ctx, seq_v);
    seq += 1;
    unsafe { * = JS_SetPropertyStr(ctx, st, "_loadSeq", jsInt(seq)); }

    if (JS_ToBool(ctx, resolved) > 0) {
        let data: [3]JSValue = [this_val, st, resolved];
        const g = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, g);
        const p_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Promise") };
        defer JS_FreeValue(ctx, p_ctor);
        const res_fn = unsafe { JS_GetPropertyStr(ctx, p_ctor, "resolve") };
        defer JS_FreeValue(ctx, res_fn);
        if (JS_IsFunction(ctx, res_fn)) {
            const p = jsCall0(ctx, res_fn, p_ctor);
            defer JS_FreeValue(ctx, p);
            const then_fn = unsafe { JS_GetPropertyStr(ctx, p, "then") };
            defer JS_FreeValue(ctx, then_fn);
            if (JS_IsFunction(ctx, then_fn)) {
                unsafe { * = JS_SetPropertyStr(ctx, this_val, "__capsurf_media_src_queued", jsBool(true)); }
                const cb = unsafe { JS_NewCFunctionData2(ctx, qjs_media_src_microtask, "", 0, seq, 3, @ptrCast(&data[0])) };
                const r = jsCall1(ctx, then_fn, p, cb);
                JS_FreeValue(ctx, cb);
                JS_FreeValue(ctx, r);
            }
        }
    }
    return jsUndefined();
}

@c fn qjs_capsurf_trigger_media_load(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsUndefined();
    const el = unsafe { argv[0] };
    const s = unsafe { argv[1] };
    if (el.tag != JS_TAG_OBJECT) return jsUndefined();
    const resolved = resolveMediaUrlJS(ctx, el, s);
    defer JS_FreeValue(ctx, resolved);
    if (JS_ToBool(ctx, resolved) == 0) return jsUndefined();
    const st = getMediaStateObj(ctx, el);
    defer JS_FreeValue(ctx, st);
    unsafe {
        * = JS_SetPropertyStr(ctx, st, "currentSrc", JS_DupValue(ctx, resolved));
        * = JS_SetPropertyStr(ctx, st, "_error", jsNull());
    }
    const seq_v = unsafe { JS_GetPropertyStr(ctx, st, "_loadSeq") };
    let seq: i32 = 0;
    * = JS_ToInt32(ctx, &seq, seq_v);
    JS_FreeValue(ctx, seq_v);
    seq += 1;
    unsafe { * = JS_SetPropertyStr(ctx, st, "_loadSeq", jsInt(seq)); }
    let data: [3]JSValue = [el, st, resolved];
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const p_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Promise") };
    defer JS_FreeValue(ctx, p_ctor);
    const res_fn = unsafe { JS_GetPropertyStr(ctx, p_ctor, "resolve") };
    defer JS_FreeValue(ctx, res_fn);
    if (JS_IsFunction(ctx, res_fn)) {
        const p = jsCall0(ctx, res_fn, p_ctor);
        defer JS_FreeValue(ctx, p);
        const then_fn = unsafe { JS_GetPropertyStr(ctx, p, "then") };
        defer JS_FreeValue(ctx, then_fn);
        if (JS_IsFunction(ctx, then_fn)) {
            unsafe { * = JS_SetPropertyStr(ctx, el, "__capsurf_media_src_queued", jsBool(true)); }
            const cb = unsafe { JS_NewCFunctionData2(ctx, qjs_media_src_microtask, "", 0, seq, 3, @ptrCast(&data[0])) };
            const r = jsCall1(ctx, then_fn, p, cb);
            JS_FreeValue(ctx, cb);
            JS_FreeValue(ctx, r);
        }
    }
    return jsUndefined();
}

@c fn qjs_media_error_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b3RequireMediaBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const st = getMediaStateObj(ctx, this_val);
    defer JS_FreeValue(ctx, st);
    const ev = unsafe { JS_GetPropertyStr(ctx, st, "_error") };
    if (ev.tag == JS_TAG_OBJECT) return ev;
    JS_FreeValue(ctx, ev);
    return jsNull();
}

@c fn qjs_media_src_object_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b3RequireMediaBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const st = getMediaStateObj(ctx, this_val);
    defer JS_FreeValue(ctx, st);
    const v = unsafe { JS_GetPropertyStr(ctx, st, "_srcObject") };
    if (jsIsUndefined(v) || jsIsNull(v)) {
        JS_FreeValue(ctx, v);
        return jsNull();
    }
    return v;
}

@c fn qjs_media_src_object_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b3RequireMediaBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    if (!jsIsNull(v) && !jsIsUndefined(v) && !isObjectOrFunction(v)) {
        return webidlThrowTypeError(ctx, "Failed to set the 'srcObject' property on 'HTMLMediaElement': The provided value is not of type 'MediaStream or MediaSource or Blob'.");
    }
    const st = getMediaStateObj(ctx, this_val);
    defer JS_FreeValue(ctx, st);
    if (jsIsNull(v) || jsIsUndefined(v)) {
        * = unsafe { JS_SetPropertyStr(ctx, st, "_srcObject", jsNull()) };
    } else {
        * = unsafe { JS_SetPropertyStr(ctx, st, "_srcObject", JS_DupValue(ctx, v)) };
    }
    return jsUndefined();
}

@c fn qjs_media_current_src_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b3RequireMediaBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const st = getMediaStateObj(ctx, this_val);
    defer JS_FreeValue(ctx, st);
    const cs = unsafe { JS_GetPropertyStr(ctx, st, "currentSrc") };
    if (JS_ToBool(ctx, cs) > 0) return cs;
    JS_FreeValue(ctx, cs);
    const raw = callGetAttribute(ctx, this_val, "src");
    defer JS_FreeValue(ctx, raw);
    if (jsIsNull(raw) || jsIsUndefined(raw) || JS_ToBool(ctx, raw) == 0) return jsNewString(ctx, "");
    return resolveMediaUrlJS(ctx, this_val, raw);
}

@c fn qjs_media_preload_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b3RequireMediaBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const raw = callGetAttribute(ctx, this_val, "preload");
    defer JS_FreeValue(ctx, raw);
    if (jsIsNull(raw) || jsIsUndefined(raw)) return jsNewString(ctx, "metadata");
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, raw, 0);
    if (ptr == null) return jsNewString(ctx, "metadata");
    const s = unsafe { ptr.?[0..len] };
    const is_auto = s.len == 0 || asciiLowerEq(s, "auto");
    const is_none = asciiLowerEq(s, "none");
    JS_FreeCString(ctx, ptr);
    if (is_auto) return jsNewString(ctx, "auto");
    if (is_none) return jsNewString(ctx, "none");
    return jsNewString(ctx, "metadata");
}

@c fn qjs_media_preload_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b3RequireMediaBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const r = callSetAttribute(ctx, this_val, "preload", v);
    JS_FreeValue(ctx, r);
    return jsUndefined();
}

@c fn qjs_media_play_microtask(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    * = magic;
    const media_el = unsafe { func_data[0] };
    const st = unsafe { func_data[1] };
    const resolve_fn = unsafe { func_data[2] };
    const reject_fn = unsafe { func_data[3] };

    const pending = unsafe { JS_GetPropertyStr(ctx, st, "_pendingPlayReject") };
    const is_same = jsObjectIs(ctx, pending, reject_fn);
    JS_FreeValue(ctx, pending);
    if (!is_same) return jsUndefined();

    unsafe { * = JS_SetPropertyStr(ctx, st, "_pendingPlayReject", jsNull()); }
    const pv = unsafe { JS_GetPropertyStr(ctx, st, "paused") };
    const is_paused = JS_ToBool(ctx, pv) > 0;
    JS_FreeValue(ctx, pv);

    if (!is_paused) {
        unsafe { * = JS_SetPropertyStr(ctx, st, "_hasPlayed", jsBool(true)); }
        const g = JS_GetGlobalObject(ctx);
        const sync_fn = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_syncActiveCues") };
        JS_FreeValue(ctx, g);
        if (JS_IsFunction(ctx, sync_fn)) {
            const tracks2 = unsafe { JS_GetPropertyStr(ctx, media_el, "textTracks") };
            if (isObjectOrFunction(tracks2)) {
                const tlen = getJsArrayLen(ctx, tracks2);
                let ti: u32 = 0;
                while (ti < tlen) : (ti += 1) {
                    const tt = JS_GetPropertyUint32(ctx, tracks2, ti);
                    const sr = jsCall1(ctx, sync_fn, jsUndefined(), tt);
                    JS_FreeValue(ctx, sr);
                    JS_FreeValue(ctx, tt);
                }
            }
            JS_FreeValue(ctx, tracks2);
        }
        JS_FreeValue(ctx, sync_fn);
        dispatchSimpleEvent(ctx, media_el, "playing", false, false, false);
        const rr = jsCall0(ctx, resolve_fn, jsUndefined());
        JS_FreeValue(ctx, rr);
    } else {
        const msg = jsNewString(ctx, "The play() request was interrupted by a call to pause().");
        const name = jsNewString(ctx, "AbortError");
        const err_obj = jsNewGlobalInstance2(ctx, "DOMException", msg, name);
        JS_FreeValue(ctx, msg);
        JS_FreeValue(ctx, name);
        const rr = jsCall1(ctx, reject_fn, jsUndefined(), err_obj);
        JS_FreeValue(ctx, err_obj);
        JS_FreeValue(ctx, rr);
    }
    return jsUndefined();
}

fn b3RejectTypeError(ctx: *JSContext, msg: []const u8): JSValue {
    * = webidlThrowTypeError(ctx, msg);
    const err_val = JS_GetException(ctx);
    defer JS_FreeValue(ctx, err_val);
    let funcs: [2]JSValue = [jsUndefined(), jsUndefined()];
    const promise = JS_NewPromiseCapability(ctx, unsafe { @ptrCast(&funcs[0]) });
    if (jsIsException(promise)) return promise;
    const resolve_fn = funcs[0];
    const reject_fn = funcs[1];
    defer {
        JS_FreeValue(ctx, resolve_fn);
        JS_FreeValue(ctx, reject_fn);
    }
    const rr = jsCall1(ctx, reject_fn, jsUndefined(), err_val);
    JS_FreeValue(ctx, rr);
    return promise;
}

@c fn qjs_media_play(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b3RequireMediaBrand(ctx, this_val)) return b3RejectTypeError(ctx, "Illegal invocation");
    const st = getMediaStateObj(ctx, this_val);
    defer JS_FreeValue(ctx, st);
    const pv = unsafe { JS_GetPropertyStr(ctx, st, "paused") };
    const was_paused = JS_ToBool(ctx, pv) > 0;
    JS_FreeValue(ctx, pv);
    if (was_paused) {
        unsafe { * = JS_SetPropertyStr(ctx, st, "paused", jsBool(false)); }
        const tracks = unsafe { JS_GetPropertyStr(ctx, this_val, "textTracks") };
        if (isObjectOrFunction(tracks)) {
            const tlen = getJsArrayLen(ctx, tracks);
            let ti: u32 = 0;
            while (ti < tlen) : (ti += 1) {
                const tt = JS_GetPropertyUint32(ctx, tracks, ti);
                if (isObjectOrFunction(tt)) {
                    const tel = unsafe { JS_GetPropertyStr(ctx, tt, "_trackEl") };
                    const has_def = if (isObjectOrFunction(tel)) callHasAttribute(ctx, tel, "default") else false;
                    JS_FreeValue(ctx, tel);
                    if (has_def) {
                        const mv = unsafe { JS_GetPropertyStr(ctx, tt, "_mode") };
                        let mlen: usize = 0;
                        const mptr = JS_ToCStringLen2(ctx, &mlen, mv, 0);
                        if (mptr != null) {
                            if (std.mem.eql(u8, unsafe { mptr.?[0..mlen] }, "disabled")) {
                                unsafe { * = JS_SetPropertyStr(ctx, tt, "_mode", jsNewString(ctx, "showing")); }
                            }
                            JS_FreeCString(ctx, mptr);
                        }
                        JS_FreeValue(ctx, mv);
                    }
                }
                JS_FreeValue(ctx, tt);
            }
        }
        JS_FreeValue(ctx, tracks);
        dispatchSimpleEvent(ctx, this_val, "play", false, false, false);
    }

    let funcs: [2]JSValue = [jsUndefined(), jsUndefined()];
    const promise = JS_NewPromiseCapability(ctx, unsafe { @ptrCast(&funcs[0]) });
    if (jsIsException(promise)) return promise;
    const resolve_fn = funcs[0];
    const reject_fn = funcs[1];
    defer {
        JS_FreeValue(ctx, resolve_fn);
        JS_FreeValue(ctx, reject_fn);
    }
    unsafe { * = JS_SetPropertyStr(ctx, st, "_pendingPlayReject", JS_DupValue(ctx, reject_fn)); }
    let data: [4]JSValue = [this_val, st, resolve_fn, reject_fn];
    scheduleMicrotaskWithData(ctx, qjs_media_play_microtask, 4, unsafe { @ptrCast(&data[0]) });
    return promise;
}

@c fn qjs_media_pause(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b3RequireMediaBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const st = getMediaStateObj(ctx, this_val);
    defer JS_FreeValue(ctx, st);
    const pv = unsafe { JS_GetPropertyStr(ctx, st, "paused") };
    const is_paused = JS_ToBool(ctx, pv) > 0;
    JS_FreeValue(ctx, pv);
    if (!is_paused) {
        unsafe { * = JS_SetPropertyStr(ctx, st, "paused", jsBool(true)); }
        const rej = unsafe { JS_GetPropertyStr(ctx, st, "_pendingPlayReject") };
        if (JS_IsFunction(ctx, rej)) {
            unsafe { * = JS_SetPropertyStr(ctx, st, "_pendingPlayReject", jsNull()); }
            const msg = jsNewString(ctx, "The play() request was interrupted by a call to pause().");
            const name = jsNewString(ctx, "AbortError");
            const err_obj = jsNewGlobalInstance2(ctx, "DOMException", msg, name);
            JS_FreeValue(ctx, msg);
            JS_FreeValue(ctx, name);
            const rr = jsCall1(ctx, rej, jsUndefined(), err_obj);
            JS_FreeValue(ctx, err_obj);
            JS_FreeValue(ctx, rr);
        }
        JS_FreeValue(ctx, rej);
        dispatchSimpleEvent(ctx, this_val, "pause", false, false, false);
    }
    return jsUndefined();
}

@c fn qjs_media_load(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b3RequireMediaBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const st = getMediaStateObj(ctx, this_val);
    defer JS_FreeValue(ctx, st);
    unsafe {
        * = JS_SetPropertyStr(ctx, st, "paused", jsBool(true));
        * = JS_SetPropertyStr(ctx, st, "readyState", jsInt(0));
        * = JS_SetPropertyStr(ctx, st, "networkState", jsInt(0));
    }
    const rej = unsafe { JS_GetPropertyStr(ctx, st, "_pendingPlayReject") };
    if (JS_IsFunction(ctx, rej)) {
        unsafe { * = JS_SetPropertyStr(ctx, st, "_pendingPlayReject", jsNull()); }
        const msg = jsNewString(ctx, "The play() request was interrupted by a new load request.");
        const name = jsNewString(ctx, "AbortError");
        const err_obj = jsNewGlobalInstance2(ctx, "DOMException", msg, name);
        JS_FreeValue(ctx, msg);
        JS_FreeValue(ctx, name);
        const rr = jsCall1(ctx, rej, jsUndefined(), err_obj);
        JS_FreeValue(ctx, err_obj);
        JS_FreeValue(ctx, rr);
    }
    JS_FreeValue(ctx, rej);
    dispatchSimpleEvent(ctx, this_val, "emptied", false, false, false);
    return jsUndefined();
}

fn codecAllowedForContainer(mime_lower: []const u8, base_codec: []const u8): bool {
    if (std.mem.eql(u8, mime_lower, "audio/mpeg")) return std.mem.eql(u8, base_codec, "mp3");
    if (std.mem.eql(u8, mime_lower, "video/mp4")) {
        return std.mem.eql(u8, base_codec, "avc1") || std.mem.eql(u8, base_codec, "avc3") ||
            std.mem.eql(u8, base_codec, "mp4a") || std.mem.eql(u8, base_codec, "hev1") ||
            std.mem.eql(u8, base_codec, "hvc1") || std.mem.eql(u8, base_codec, "vp09") ||
            std.mem.eql(u8, base_codec, "av01");
    }
    if (std.mem.eql(u8, mime_lower, "audio/mp4")) {
        return std.mem.eql(u8, base_codec, "mp4a") || std.mem.eql(u8, base_codec, "ac-3") ||
            std.mem.eql(u8, base_codec, "ec-3") || std.mem.eql(u8, base_codec, "opus") ||
            std.mem.eql(u8, base_codec, "flac");
    }
    if (std.mem.eql(u8, mime_lower, "video/webm")) {
        return std.mem.eql(u8, base_codec, "vp8") || std.mem.eql(u8, base_codec, "vp9") ||
            std.mem.eql(u8, base_codec, "vp09") || std.mem.eql(u8, base_codec, "av01") ||
            std.mem.eql(u8, base_codec, "vorbis") || std.mem.eql(u8, base_codec, "opus");
    }
    if (std.mem.eql(u8, mime_lower, "audio/webm")) {
        return std.mem.eql(u8, base_codec, "vorbis") || std.mem.eql(u8, base_codec, "opus");
    }
    if (std.mem.eql(u8, mime_lower, "video/ogg")) {
        return std.mem.eql(u8, base_codec, "theora") || std.mem.eql(u8, base_codec, "opus") ||
            std.mem.eql(u8, base_codec, "vorbis") || std.mem.eql(u8, base_codec, "flac");
    }
    if (std.mem.eql(u8, mime_lower, "audio/ogg")) {
        return std.mem.eql(u8, base_codec, "vorbis") || std.mem.eql(u8, base_codec, "opus") ||
            std.mem.eql(u8, base_codec, "flac") || std.mem.eql(u8, base_codec, "speex");
    }
    if (std.mem.eql(u8, mime_lower, "audio/wav")) return std.mem.eql(u8, base_codec, "1");
    return false;
}

fn mseCodecAllowedForContainer(mime_lower: []const u8, base_codec: []const u8): bool {
    if (std.mem.eql(u8, mime_lower, "video/mp4")) {
        return std.ascii.eqlIgnoreCase(base_codec, "avc1") ||
            std.ascii.eqlIgnoreCase(base_codec, "avc3") ||
            std.ascii.eqlIgnoreCase(base_codec, "mp4a") ||
            std.ascii.eqlIgnoreCase(base_codec, "hev1") ||
            std.ascii.eqlIgnoreCase(base_codec, "hvc1") ||
            std.ascii.eqlIgnoreCase(base_codec, "vp09") ||
            std.ascii.eqlIgnoreCase(base_codec, "vp9") ||
            std.ascii.eqlIgnoreCase(base_codec, "av01") ||
            std.ascii.eqlIgnoreCase(base_codec, "opus") ||
            std.ascii.eqlIgnoreCase(base_codec, "flac") ||
            std.ascii.eqlIgnoreCase(base_codec, "ac-3") ||
            std.ascii.eqlIgnoreCase(base_codec, "ec-3");
    }
    if (std.mem.eql(u8, mime_lower, "audio/mp4")) {
        return std.ascii.eqlIgnoreCase(base_codec, "mp4a") ||
            std.ascii.eqlIgnoreCase(base_codec, "ac-3") ||
            std.ascii.eqlIgnoreCase(base_codec, "ec-3") ||
            std.ascii.eqlIgnoreCase(base_codec, "opus") ||
            std.ascii.eqlIgnoreCase(base_codec, "flac");
    }
    if (std.mem.eql(u8, mime_lower, "video/webm")) {
        return std.ascii.eqlIgnoreCase(base_codec, "vp8") ||
            std.ascii.eqlIgnoreCase(base_codec, "vp9") ||
            std.ascii.eqlIgnoreCase(base_codec, "vp09") ||
            std.ascii.eqlIgnoreCase(base_codec, "av01") ||
            std.ascii.eqlIgnoreCase(base_codec, "vorbis") ||
            std.ascii.eqlIgnoreCase(base_codec, "opus");
    }
    if (std.mem.eql(u8, mime_lower, "audio/webm")) {
        return std.ascii.eqlIgnoreCase(base_codec, "vorbis") ||
            std.ascii.eqlIgnoreCase(base_codec, "opus");
    }
    if (std.mem.eql(u8, mime_lower, "audio/mpeg")) {
        return std.ascii.eqlIgnoreCase(base_codec, "mp3");
    }
    if (std.mem.eql(u8, mime_lower, "audio/aac")) {
        return std.ascii.eqlIgnoreCase(base_codec, "mp4a") ||
            std.ascii.eqlIgnoreCase(base_codec, "aac");
    }
    return false;
}

fn mseIsTypeSupportedStr(raw: []const u8): bool {
    const orig = asciiTrimSpace(raw);
    if (orig.len == 0) return false;

    let semi_idx: usize = orig.len;
    if (si := std.mem.indexOf(u8, orig, ";")) semi_idx = si;
    const mime_raw = asciiTrimSpace(orig[0..semi_idx]);
    if (mime_raw.len == 0 || mime_raw.len > 64) return false;
    let mime_buf: [64]u8 = undefined;
    let mi: usize = 0;
    while (mi < mime_raw.len) : (mi += 1) {
        let ch = mime_raw[mi];
        if (ch >= 'A' && ch <= 'Z') ch += 32;
        mime_buf[mi] = ch;
    }
    const mime = mime_buf[0..mime_raw.len];

    const is_supported_mime = std.mem.eql(u8, mime, "video/mp4") ||
        std.mem.eql(u8, mime, "audio/mp4") ||
        std.mem.eql(u8, mime, "video/webm") ||
        std.mem.eql(u8, mime, "audio/webm") ||
        std.mem.eql(u8, mime, "audio/mpeg") ||
        std.mem.eql(u8, mime, "audio/aac");
    if (!is_supported_mime) return false;

    const params = if (semi_idx < orig.len) asciiTrimSpace(orig[semi_idx + 1 .. orig.len]) else "";
    if (params.len == 0) return true;

    let codecs_slice: []const u8 = "";
    let has_codecs = false;
    let pp: usize = 0;
    while (pp < params.len) {
        let p_end = params.len;
        if (ni := std.mem.indexOfPos(u8, params, pp, ";")) p_end = ni;
        const part = asciiTrimSpace(params[pp..p_end]);
        if (part.len >= 7 && asciiLowerEq(part[0..6], "codecs")) {
            const after_key = asciiTrimSpace(part[6..part.len]);
            if (after_key.len >= 1 && after_key[0] == '=') {
                const raw_val = asciiTrimSpace(after_key[1..after_key.len]);
                if (raw_val.len >= 2 && ((raw_val[0] == '"' && raw_val[raw_val.len - 1] == '"') || (raw_val[0] == '\'' && raw_val[raw_val.len - 1] == '\''))) {
                    codecs_slice = asciiTrimSpace(raw_val[1 .. raw_val.len - 1]);
                } else {
                    codecs_slice = raw_val;
                }
                has_codecs = true;
                break;
            }
        }
        pp = if (p_end < params.len) p_end + 1 else params.len;
    }

    if (!has_codecs) return true;
    if (codecs_slice.len == 0) return false;

    let cp: usize = 0;
    let non_empty_parts: usize = 0;
    while (cp < codecs_slice.len) {
        let c_end = codecs_slice.len;
        if (ci := std.mem.indexOfPos(u8, codecs_slice, cp, ",")) c_end = ci;
        const c = asciiTrimSpace(codecs_slice[cp..c_end]);
        if (c.len == 0) return false;
        non_empty_parts += 1;

        let dot_idx: usize = c.len;
        if (di := std.mem.indexOf(u8, c, ".")) dot_idx = di;
        const base_codec = c[0..dot_idx];
        if (base_codec.len == 0) return false;
        if (!mseCodecAllowedForContainer(mime, base_codec)) return false;

        if (c_end < codecs_slice.len) {
            cp = c_end + 1;
            if (cp >= codecs_slice.len) return false;
        } else {
            cp = codecs_slice.len;
        }
    }
    return non_empty_parts > 0;
}

fn b3RequireMediaSourceBrand(ctx: *JSContext, this_val: JSValue): bool {
    if (!isObjectOrFunction(this_val)) return false;
    if (b3HasOwnCtor(ctx, this_val)) return false;
    const atom = unsafe { JS_NewAtom(ctx, "_isMediaSource") };
    let own_desc: JSPropertyDescriptor = undefined;
    const rc = unsafe { JS_GetOwnProperty(ctx, &own_desc, this_val, atom) };
    JS_FreeAtom(ctx, atom);
    if (rc < 0) {
        b3ClearExc(ctx);
        return false;
    }
    if (rc == 0) return false;
    const ok = JS_ToBool(ctx, own_desc.value) > 0;
    JS_FreeValue(ctx, own_desc.value);
    JS_FreeValue(ctx, own_desc.getter);
    JS_FreeValue(ctx, own_desc.setter);
    return ok;
}

@c fn qjs_media_source_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'MediaSource': Please use the 'new' operator, this DOM object constructor cannot be called as a function.");
    }
    const obj = JS_NewObjectClass(ctx, g_media_source_class_id);
    if (jsIsException(obj)) return obj;
    const nt_proto = unsafe { JS_GetPropertyStr(ctx, new_target, "prototype") };
    if (isObjectOrFunction(nt_proto)) {
        * = JS_SetPrototype(ctx, obj, nt_proto);
    }
    JS_FreeValue(ctx, nt_proto);
    const internal_flags = JS_PROP_C_W_E ^ JS_PROP_ENUMERABLE;
    unsafe {
        * = JS_DefinePropertyValueStr(ctx, obj, "_isMediaSource", jsBool(true), 0);
        * = JS_DefinePropertyValueStr(ctx, obj, "_readyState", jsNewString(ctx, "closed"), internal_flags);
        * = JS_DefinePropertyValueStr(ctx, obj, "_duration", jsFloat(std.math.nan(f64)), internal_flags);
        * = JS_DefinePropertyValueStr(ctx, obj, "_sourceBuffers", JS_NewArray(ctx), internal_flags);
        * = JS_DefinePropertyValueStr(ctx, obj, "_activeSourceBuffers", JS_NewArray(ctx), internal_flags);
    }
    return obj;
}

@c fn qjs_media_source_is_type_supported(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'isTypeSupported' on 'MediaSource': 1 argument required, but only 0 present.");
    const tv = toJsStringVal(ctx, unsafe { argv[0] });
    if (jsIsException(tv)) return tv;
    defer JS_FreeValue(ctx, tv);
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, tv, 0);
    if (ptr == null) return jsBool(false);
    defer JS_FreeCString(ctx, ptr);
    return jsBool(mseIsTypeSupportedStr(unsafe { ptr.?[0..len] }));
}

@c fn qjs_media_source_can_construct_in_worker_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = ctx;
    * = this_val;
    * = argc;
    * = argv;
    return jsBool(true);
}

@c fn qjs_media_source_ready_state_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b3RequireMediaSourceBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = unsafe { JS_GetPropertyStr(ctx, this_val, "_readyState") };
    if (v.tag == JS_TAG_STRING) return v;
    JS_FreeValue(ctx, v);
    return jsNewString(ctx, "closed");
}

@c fn qjs_media_source_duration_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b3RequireMediaSourceBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return unsafe { JS_GetPropertyStr(ctx, this_val, "_duration") };
}

@c fn qjs_media_source_duration_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b3RequireMediaSourceBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const arg = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    let val: f64 = 0.0;
    if (JS_ToFloat64(ctx, &val, arg) != 0) return jsException();
    if (val < 0.0 || std.math.isNan(val)) {
        return webidlThrowTypeError(ctx, "Failed to set the 'duration' property on 'MediaSource': The duration provided is negative or NaN.");
    }
    unsafe { * = JS_SetPropertyStr(ctx, this_val, "_duration", jsFloat(val)); }
    return jsUndefined();
}

@c fn qjs_media_source_source_buffers_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b3RequireMediaSourceBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return unsafe { JS_GetPropertyStr(ctx, this_val, "_sourceBuffers") };
}

@c fn qjs_media_source_active_source_buffers_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b3RequireMediaSourceBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return unsafe { JS_GetPropertyStr(ctx, this_val, "_activeSourceBuffers") };
}

@c fn qjs_media_source_add_source_buffer(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b3RequireMediaSourceBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'addSourceBuffer' on 'MediaSource': 1 argument required, but only 0 present.");
    const tv = toJsStringVal(ctx, unsafe { argv[0] });
    if (jsIsException(tv)) return tv;
    defer JS_FreeValue(ctx, tv);
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, tv, 0);
    if (ptr == null) return webidlThrowTypeError(ctx, "Failed to execute 'addSourceBuffer' on 'MediaSource': The type provided is empty.");
    defer JS_FreeCString(ctx, ptr);
    const s = unsafe { ptr.?[0..len] };
    if (s.len == 0) return webidlThrowTypeError(ctx, "Failed to execute 'addSourceBuffer' on 'MediaSource': The type provided is empty.");
    if (!mseIsTypeSupportedStr(s)) {
        return webidlThrowDOMException(ctx, "Failed to execute 'addSourceBuffer' on 'MediaSource': The type provided is unsupported.", "NotSupportedError");
    }
    return webidlThrowDOMException(ctx, "Failed to execute 'addSourceBuffer' on 'MediaSource': The MediaSource's readyState is not 'open'.", "InvalidStateError");
}

@c fn qjs_media_source_noop_method(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b3RequireMediaSourceBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return jsUndefined();
}

@c fn qjs_media_can_play_type(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b3RequireMediaBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'canPlayType' on 'HTMLMediaElement': 1 argument required, but only 0 present.");
    const tv = toJsStringVal(ctx, unsafe { argv[0] });
    defer JS_FreeValue(ctx, tv);
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, tv, 0);
    if (ptr == null) return jsNewString(ctx, "");
    defer JS_FreeCString(ctx, ptr);
    const orig = asciiTrimSpace(unsafe { ptr.?[0..len] });
    if (orig.len == 0) return jsNewString(ctx, "");

    let semi_idx: usize = orig.len;
    if (si := std.mem.indexOf(u8, orig, ";")) semi_idx = si;
    const mime_raw = asciiTrimSpace(orig[0..semi_idx]);
    if (mime_raw.len > 64) return jsNewString(ctx, "");
    let mime_buf: [64]u8 = undefined;
    let mi: usize = 0;
    while (mi < mime_raw.len) : (mi += 1) {
        let ch = mime_raw[mi];
        if (ch >= 'A' && ch <= 'Z') ch += 32;
        mime_buf[mi] = ch;
    }
    const mime = mime_buf[0..mime_raw.len];

    const is_single = std.mem.eql(u8, mime, "audio/mp3") || std.mem.eql(u8, mime, "audio/aac") || std.mem.eql(u8, mime, "audio/flac");
    const is_container = std.mem.eql(u8, mime, "audio/mpeg") || std.mem.eql(u8, mime, "video/mp4") ||
        std.mem.eql(u8, mime, "audio/mp4") || std.mem.eql(u8, mime, "video/webm") ||
        std.mem.eql(u8, mime, "audio/webm") || std.mem.eql(u8, mime, "video/ogg") ||
        std.mem.eql(u8, mime, "audio/ogg") || std.mem.eql(u8, mime, "audio/wav");

    if (!is_single && !is_container) return jsNewString(ctx, "");

    // Extract codecs=... from params
    const params = if (semi_idx < orig.len) asciiTrimSpace(orig[semi_idx + 1 .. orig.len]) else "";
    let codecs_slice: []const u8 = "";
    let has_codecs = false;
    if (params.len > 0) {
        let pp: usize = 0;
        while (pp < params.len) {
            let p_end = params.len;
            if (ni := std.mem.indexOfPos(u8, params, pp, ";")) p_end = ni;
            const part = asciiTrimSpace(params[pp..p_end]);
            if (part.len >= 7 && asciiLowerEq(part[0..6], "codecs")) {
                const after_key = asciiTrimSpace(part[6..part.len]);
                if (after_key.len >= 1 && after_key[0] == '=') {
                    const raw_val = asciiTrimSpace(after_key[1..after_key.len]);
                    if (raw_val.len >= 2 && ((raw_val[0] == '"' && raw_val[raw_val.len - 1] == '"') || (raw_val[0] == '\'' && raw_val[raw_val.len - 1] == '\''))) {
                        codecs_slice = asciiTrimSpace(raw_val[1 .. raw_val.len - 1]);
                    } else {
                        codecs_slice = raw_val;
                    }
                    has_codecs = true;
                    break;
                }
            }
            pp = if (p_end < params.len) p_end + 1 else params.len;
        }
    }

    if (is_single) {
        if (has_codecs && codecs_slice.len > 0) return jsNewString(ctx, "");
        return jsNewString(ctx, "probably");
    }

    if (!has_codecs || codecs_slice.len == 0) {
        return jsNewString(ctx, if (std.mem.eql(u8, mime, "audio/mpeg")) "probably" else "maybe");
    }

    let all_have_profile = true;
    let cp: usize = 0;
    let non_empty_parts: usize = 0;
    while (cp < codecs_slice.len) {
        let c_end = codecs_slice.len;
        if (ci := std.mem.indexOfPos(u8, codecs_slice, cp, ",")) c_end = ci;
        const c = asciiTrimSpace(codecs_slice[cp..c_end]);
        cp = if (c_end < codecs_slice.len) c_end + 1 else codecs_slice.len;
        if (c.len == 0) continue;
        non_empty_parts += 1;

        let dot_idx: usize = c.len;
        if (di := std.mem.indexOf(u8, c, ".")) dot_idx = di;
        const base_codec = c[0..dot_idx];
        if (!codecAllowedForContainer(mime, base_codec)) return jsNewString(ctx, "");
        if (std.mem.eql(u8, base_codec, "mp4a")) {
            let dot_count: usize = 0;
            let k: usize = 0;
            while (k < c.len) : (k += 1) {
                if (c[k] == '.') dot_count += 1;
            }
            if (dot_count < 2) all_have_profile = false;
        } else if (dot_idx == c.len &&
            !std.mem.eql(u8, base_codec, "vp8") &&
            !std.mem.eql(u8, base_codec, "vp9") &&
            !std.mem.eql(u8, base_codec, "opus") &&
            !std.mem.eql(u8, base_codec, "vorbis") &&
            !std.mem.eql(u8, base_codec, "flac") &&
            !std.mem.eql(u8, base_codec, "1") &&
            !std.mem.eql(u8, base_codec, "mp3")) {
            all_have_profile = false;
        }
    }
    if (non_empty_parts == 0) {
        return jsNewString(ctx, if (std.mem.eql(u8, mime, "audio/mpeg")) "probably" else "maybe");
    }
    return jsNewString(ctx, if (all_have_profile) "probably" else "maybe");
}

fn collectTextTracksArray(ctx: *JSContext, media_el: JSValue): JSValue {
    const out = JS_NewArray(ctx);
    let out_idx: u32 = 0;
    if (!isObjectOrFunction(media_el)) return out;
    let child = unsafe { JS_GetPropertyStr(ctx, media_el, "firstChild") };
    while (isObjectOrFunction(child)) {
        const ntv = unsafe { JS_GetPropertyStr(ctx, child, "nodeType") };
        let nt: i32 = 0;
        * = JS_ToInt32(ctx, &nt, ntv);
        JS_FreeValue(ctx, ntv);
        if (nt == 1 && std.mem.eql(u8, getLowerTagName(ctx, child), "track")) {
            const up = upgradeElementIfAvail(ctx, child);
            const tt = getOrCreateTrackObjectJS(ctx, up);
            JS_FreeValue(ctx, up);
            * = JS_SetPropertyUint32(ctx, out, out_idx, tt);
            out_idx += 1;
        }
        const next = unsafe { JS_GetPropertyStr(ctx, child, "nextSibling") };
        JS_FreeValue(ctx, child);
        child = next;
    }
    JS_FreeValue(ctx, child);

    const manual = unsafe { JS_GetPropertyStr(ctx, media_el, "_manualTextTracks") };
    if (JS_IsArray(manual)) {
        const mlen = getJsArrayLen(ctx, manual);
        let mi: u32 = 0;
        while (mi < mlen) : (mi += 1) {
            * = JS_SetPropertyUint32(ctx, out, out_idx, JS_GetPropertyUint32(ctx, manual, mi));
            out_idx += 1;
        }
    }
    JS_FreeValue(ctx, manual);
    return out;
}

@c fn qjs_ttl_get_track_by_id(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = this_val;
    * = magic;
    const media_el = unsafe { func_data[0] };
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'getTrackById' on 'TextTrackList': 1 argument required, but only 0 present.");
    const needle = toJsStringVal(ctx, unsafe { argv[0] });
    defer JS_FreeValue(ctx, needle);
    const list = collectTextTracksArray(ctx, media_el);
    defer JS_FreeValue(ctx, list);
    const len = getJsArrayLen(ctx, list);
    let i: u32 = 0;
    while (i < len) : (i += 1) {
        const tr = JS_GetPropertyUint32(ctx, list, i);
        if (isObjectOrFunction(tr)) {
            const tid = unsafe { JS_GetPropertyStr(ctx, tr, "id") };
            const eq = jsStringsEqual(ctx, tid, needle);
            JS_FreeValue(ctx, tid);
            if (eq) return tr;
        }
        JS_FreeValue(ctx, tr);
    }
    return jsNull();
}

@c fn qjs_ttl_iter_next(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    * = magic;
    const arr = unsafe { func_data[0] };
    const state = unsafe { func_data[1] };
    const iv = unsafe { JS_GetPropertyStr(ctx, state, "idx") };
    let idx: i32 = 0;
    * = JS_ToInt32(ctx, &idx, iv);
    JS_FreeValue(ctx, iv);
    const len = getJsArrayLen(ctx, arr);
    const res = JS_NewObject(ctx);
    if (idx >= 0 && @as(u32, @intCast(idx)) < len) {
        unsafe {
            * = JS_SetPropertyStr(ctx, state, "idx", jsInt(idx + 1));
            * = JS_SetPropertyStr(ctx, res, "value", JS_GetPropertyUint32(ctx, arr, @as(u32, @intCast(idx))));
            * = JS_SetPropertyStr(ctx, res, "done", jsBool(false));
        }
    } else {
        unsafe {
            * = JS_SetPropertyStr(ctx, res, "value", jsUndefined());
            * = JS_SetPropertyStr(ctx, res, "done", jsBool(true));
        }
    }
    return res;
}

@c fn qjs_ttl_iter(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    * = magic;
    const media_el = unsafe { func_data[0] };
    const arr = collectTextTracksArray(ctx, media_el);
    defer JS_FreeValue(ctx, arr);
    const state = JS_NewObject(ctx);
    unsafe { * = JS_SetPropertyStr(ctx, state, "idx", jsInt(0)); }
    defer JS_FreeValue(ctx, state);
    let data: [2]JSValue = [arr, state];
    const next_fn = unsafe { JS_NewCFunctionData2(ctx, qjs_ttl_iter_next, "next", 0, 0, 2, @ptrCast(&data[0])) };
    const iter_obj = JS_NewObject(ctx);
    unsafe { * = JS_SetPropertyStr(ctx, iter_obj, "next", next_fn); }
    return iter_obj;
}

fn isAllDigits(s: []const u8): bool {
    if (s.len == 0) return false;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        if (s[i] < '0' || s[i] > '9') return false;
    }
    return true;
}

@c fn qjs_ttl_proxy_get(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = this_val;
    * = magic;
    if (argc < 2) return jsUndefined();
    const t = unsafe { argv[0] };
    const prop = unsafe { argv[1] };
    const media_el = unsafe { func_data[0] };

    const g = JS_GetGlobalObject(ctx);
    const sym_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Symbol") };
    const sym_iter = unsafe { JS_GetPropertyStr(ctx, sym_ctor, "iterator") };
    JS_FreeValue(ctx, sym_ctor);
    JS_FreeValue(ctx, g);
    const is_iter = jsObjectIs(ctx, prop, sym_iter);
    JS_FreeValue(ctx, sym_iter);
    if (is_iter) {
        let data: [1]JSValue = [media_el];
        return unsafe { JS_NewCFunctionData2(ctx, qjs_ttl_iter, "", 0, 0, 1, @ptrCast(&data[0])) };
    }

    if (prop.tag == JS_TAG_STRING) {
        let plen: usize = 0;
        const pptr = JS_ToCStringLen2(ctx, &plen, prop, 0);
        if (pptr != null) {
            const ps = unsafe { pptr.?[0..plen] };
            const is_len = std.mem.eql(u8, ps, "length");
            const is_num = isAllDigits(ps);
            JS_FreeCString(ctx, pptr);
            if (is_len) {
                const arr = collectTextTracksArray(ctx, media_el);
                const alen = getJsArrayLen(ctx, arr);
                JS_FreeValue(ctx, arr);
                return jsInt(@as(i32, @intCast(alen)));
            }
            if (is_num) {
                let idx: i32 = 0;
                * = JS_ToInt32(ctx, &idx, prop);
                const arr = collectTextTracksArray(ctx, media_el);
                const alen = getJsArrayLen(ctx, arr);
                let out = jsUndefined();
                if (idx >= 0 && @as(u32, @intCast(idx)) < alen) {
                    out = JS_GetPropertyUint32(ctx, arr, @as(u32, @intCast(idx)));
                }
                JS_FreeValue(ctx, arr);
                return out;
            }
        }
    }
    const atom = JS_ValueToAtom(ctx, prop);
    const val = unsafe { JS_GetProperty(ctx, t, atom) };
    JS_FreeAtom(ctx, atom);
    return val;
}

@c fn qjs_ttl_proxy_has(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = this_val;
    * = magic;
    if (argc < 2) return jsBool(false);
    const t = unsafe { argv[0] };
    const prop = unsafe { argv[1] };
    const media_el = unsafe { func_data[0] };
    if (prop.tag == JS_TAG_STRING) {
        let plen: usize = 0;
        const pptr = JS_ToCStringLen2(ctx, &plen, prop, 0);
        if (pptr != null) {
            const ps = unsafe { pptr.?[0..plen] };
            const is_len = std.mem.eql(u8, ps, "length");
            const is_num = isAllDigits(ps);
            JS_FreeCString(ctx, pptr);
            if (is_len) return jsBool(true);
            if (is_num) {
                let idx: i32 = 0;
                * = JS_ToInt32(ctx, &idx, prop);
                const arr = collectTextTracksArray(ctx, media_el);
                const alen = getJsArrayLen(ctx, arr);
                JS_FreeValue(ctx, arr);
                return jsBool(idx >= 0 && @as(u32, @intCast(idx)) < alen);
            }
        }
    }
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const refl = unsafe { JS_GetPropertyStr(ctx, g, "Reflect") };
    defer JS_FreeValue(ctx, refl);
    const has_fn = unsafe { JS_GetPropertyStr(ctx, refl, "has") };
    defer JS_FreeValue(ctx, has_fn);
    if (JS_IsFunction(ctx, has_fn)) {
        return jsCall2(ctx, has_fn, refl, t, prop);
    }
    return jsBool(false);
}

@c fn qjs_ttl_proxy_set(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = this_val;
    * = magic;
    * = func_data;
    if (argc < 3) return jsBool(false);
    const t = unsafe { argv[0] };
    const prop = unsafe { argv[1] };
    const val = unsafe { argv[2] };
    if (prop.tag == JS_TAG_STRING) {
        let plen: usize = 0;
        const pptr = JS_ToCStringLen2(ctx, &plen, prop, 0);
        if (pptr != null) {
            const is_num = isAllDigits(unsafe { pptr.?[0..plen] });
            JS_FreeCString(ctx, pptr);
            if (is_num) return jsBool(false);
        }
    }
    const atom = JS_ValueToAtom(ctx, prop);
    * = JS_DefinePropertyValue(ctx, t, atom, JS_DupValue(ctx, val), JS_PROP_C_W_E);
    JS_FreeAtom(ctx, atom);
    return jsBool(true);
}

fn b3RequireTrackListBrand(ctx: *JSContext, this_val: JSValue, kind: i32): bool {
    if (!isObjectOrFunction(this_val)) return false;
    if (b3HasOwnCtor(ctx, this_val)) return false;
    const prop = if (kind == 1) "_isVideoTrackList" else "_isAudioTrackList";
    const atom = unsafe { JS_NewAtom(ctx, prop) };
    let own_desc: JSPropertyDescriptor = undefined;
    const rc = unsafe { JS_GetOwnProperty(ctx, &own_desc, this_val, atom) };
    JS_FreeAtom(ctx, atom);
    if (rc < 0) {
        b3ClearExc(ctx);
        return false;
    }
    if (rc == 0) return false;
    const ok = JS_ToBool(ctx, own_desc.value) > 0;
    JS_FreeValue(ctx, own_desc.value);
    JS_FreeValue(ctx, own_desc.getter);
    JS_FreeValue(ctx, own_desc.setter);
    return ok;
}

@c fn qjs_track_list_length_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = argc;
    * = argv;
    * = func_data;
    if (!b3RequireTrackListBrand(ctx, this_val, magic)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return jsInt(0);
}

@c fn qjs_track_list_selected_index_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = argc;
    * = argv;
    * = func_data;
    if (!b3RequireTrackListBrand(ctx, this_val, magic)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return jsInt(-1);
}

@c fn qjs_empty_track_get_by_id(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = argv;
    * = func_data;
    if (!b3RequireTrackListBrand(ctx, this_val, magic)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'getTrackById': 1 argument required, but only 0 present.");
    return jsNull();
}

fn trackListEventStorageProp(magic: i32): [*:0]const u8 {
    if (magic == 1) return "_onaddtrack";
    if (magic == 2) return "_onremovetrack";
    return "_onchange";
}

@c fn qjs_track_list_event_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = argc;
    * = argv;
    * = func_data;
    if (!b3RequireTrackListBrand(ctx, this_val, magic >> 2)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = unsafe { JS_GetPropertyStr(ctx, this_val, trackListEventStorageProp(magic & 3)) };
    if (jsIsUndefined(v)) {
        JS_FreeValue(ctx, v);
        return jsNull();
    }
    return v;
}

@c fn qjs_track_list_event_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = func_data;
    if (!b3RequireTrackListBrand(ctx, this_val, magic >> 2)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const val = if (argc >= 1 && JS_IsFunction(ctx, unsafe { argv[0] })) JS_DupValue(ctx, unsafe { argv[0] }) else jsNull();
    unsafe { * = JS_SetPropertyStr(ctx, this_val, trackListEventStorageProp(magic & 3), val); }
    return jsUndefined();
}

fn defineTrackListInterfaceProps(ctx: *JSContext, proto: JSValue, kind: i32) {
    let dummy: [1]JSValue = [jsUndefined()];
    const len_atom = unsafe { JS_NewAtom(ctx, "length") };
    const len_get = unsafe { JS_NewCFunctionData2(ctx, qjs_track_list_length_get, "get length", 0, kind, 0, @ptrCast(&dummy[0])) };
    * = JS_DefinePropertyGetSet(ctx, proto, len_atom, len_get, jsUndefined(), JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    JS_FreeAtom(ctx, len_atom);

    if (kind == 1) {
        const si_atom = unsafe { JS_NewAtom(ctx, "selectedIndex") };
        const si_get = unsafe { JS_NewCFunctionData2(ctx, qjs_track_list_selected_index_get, "get selectedIndex", 0, kind, 0, @ptrCast(&dummy[0])) };
        * = JS_DefinePropertyGetSet(ctx, proto, si_atom, si_get, jsUndefined(), JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
        JS_FreeAtom(ctx, si_atom);
    }

    const gbi_fn = unsafe { JS_NewCFunctionData2(ctx, qjs_empty_track_get_by_id, "getTrackById", 1, kind, 0, @ptrCast(&dummy[0])) };
    unsafe { * = JS_DefinePropertyValueStr(ctx, proto, "getTrackById", gbi_fn, JS_PROP_C_W_E); }

    const base_magic = kind << 2;
    const oc_atom = unsafe { JS_NewAtom(ctx, "onchange") };
    const oc_get = unsafe { JS_NewCFunctionData2(ctx, qjs_track_list_event_get, "get onchange", 0, base_magic, 0, @ptrCast(&dummy[0])) };
    const oc_set = unsafe { JS_NewCFunctionData2(ctx, qjs_track_list_event_set, "set onchange", 1, base_magic, 0, @ptrCast(&dummy[0])) };
    * = JS_DefinePropertyGetSet(ctx, proto, oc_atom, oc_get, oc_set, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    JS_FreeAtom(ctx, oc_atom);

    const oa_atom = unsafe { JS_NewAtom(ctx, "onaddtrack") };
    const oa_get = unsafe { JS_NewCFunctionData2(ctx, qjs_track_list_event_get, "get onaddtrack", 0, base_magic | 1, 0, @ptrCast(&dummy[0])) };
    const oa_set = unsafe { JS_NewCFunctionData2(ctx, qjs_track_list_event_set, "set onaddtrack", 1, base_magic | 1, 0, @ptrCast(&dummy[0])) };
    * = JS_DefinePropertyGetSet(ctx, proto, oa_atom, oa_get, oa_set, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    JS_FreeAtom(ctx, oa_atom);

    const or_atom = unsafe { JS_NewAtom(ctx, "onremovetrack") };
    const or_get = unsafe { JS_NewCFunctionData2(ctx, qjs_track_list_event_get, "get onremovetrack", 0, base_magic | 2, 0, @ptrCast(&dummy[0])) };
    const or_set = unsafe { JS_NewCFunctionData2(ctx, qjs_track_list_event_set, "set onremovetrack", 1, base_magic | 2, 0, @ptrCast(&dummy[0])) };
    * = JS_DefinePropertyGetSet(ctx, proto, or_atom, or_get, or_set, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    JS_FreeAtom(ctx, or_atom);
}

fn b3RequireTrackBrand(ctx: *JSContext, this_val: JSValue, kind: i32): bool {
    if (!isObjectOrFunction(this_val)) return false;
    if (b3HasOwnCtor(ctx, this_val)) return false;
    const prop = if (kind == 1) "_isVideoTrack" else "_isAudioTrack";
    const atom = unsafe { JS_NewAtom(ctx, prop) };
    let own_desc: JSPropertyDescriptor = undefined;
    const rc = unsafe { JS_GetOwnProperty(ctx, &own_desc, this_val, atom) };
    JS_FreeAtom(ctx, atom);
    if (rc < 0) {
        b3ClearExc(ctx);
        return false;
    }
    if (rc == 0) return false;
    const ok = JS_ToBool(ctx, own_desc.value) > 0;
    JS_FreeValue(ctx, own_desc.value);
    JS_FreeValue(ctx, own_desc.getter);
    JS_FreeValue(ctx, own_desc.setter);
    return ok;
}

fn trackStrStorageProp(field: i32): [*:0]const u8 {
    if (field == 1) return "_kind";
    if (field == 2) return "_label";
    if (field == 3) return "_language";
    return "_id";
}

@c fn qjs_track_str_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = argc;
    * = argv;
    * = func_data;
    if (!b3RequireTrackBrand(ctx, this_val, magic >> 2)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = unsafe { JS_GetPropertyStr(ctx, this_val, trackStrStorageProp(magic & 3)) };
    if (jsIsUndefined(v) || jsIsNull(v)) {
        JS_FreeValue(ctx, v);
        return jsNewString(ctx, "");
    }
    return v;
}

fn trackBoolStorageProp(kind: i32): [*:0]const u8 {
    if (kind == 1) return "_selected";
    return "_enabled";
}

@c fn qjs_track_bool_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = argc;
    * = argv;
    * = func_data;
    if (!b3RequireTrackBrand(ctx, this_val, magic)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = unsafe { JS_GetPropertyStr(ctx, this_val, trackBoolStorageProp(magic)) };
    defer JS_FreeValue(ctx, v);
    if (jsIsUndefined(v)) return jsBool(false);
    return jsBool(JS_ToBool(ctx, v) > 0);
}

@c fn qjs_track_bool_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = func_data;
    if (!b3RequireTrackBrand(ctx, this_val, magic)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const val = if (argc >= 1) JS_ToBool(ctx, unsafe { argv[0] }) > 0 else false;
    unsafe { * = JS_SetPropertyStr(ctx, this_val, trackBoolStorageProp(magic), jsBool(val)); }
    return jsUndefined();
}

fn trackBoolAttrName(kind: i32): [*:0]const u8 {
    if (kind == 1) return "selected";
    return "enabled";
}

fn trackBoolGetterName(kind: i32): [*:0]const u8 {
    if (kind == 1) return "get selected";
    return "get enabled";
}

fn trackBoolSetterName(kind: i32): [*:0]const u8 {
    if (kind == 1) return "set selected";
    return "set enabled";
}

fn defineTrackInterfaceProps(ctx: *JSContext, proto: JSValue, kind: i32) {
    let dummy: [1]JSValue = [jsUndefined()];
    const base_magic = kind << 2;

    const id_atom = unsafe { JS_NewAtom(ctx, "id") };
    const id_get = unsafe { JS_NewCFunctionData2(ctx, qjs_track_str_get, "get id", 0, base_magic, 0, @ptrCast(&dummy[0])) };
    * = JS_DefinePropertyGetSet(ctx, proto, id_atom, id_get, jsUndefined(), JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    JS_FreeAtom(ctx, id_atom);

    const kind_atom = unsafe { JS_NewAtom(ctx, "kind") };
    const kind_get = unsafe { JS_NewCFunctionData2(ctx, qjs_track_str_get, "get kind", 0, base_magic | 1, 0, @ptrCast(&dummy[0])) };
    * = JS_DefinePropertyGetSet(ctx, proto, kind_atom, kind_get, jsUndefined(), JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    JS_FreeAtom(ctx, kind_atom);

    const label_atom = unsafe { JS_NewAtom(ctx, "label") };
    const label_get = unsafe { JS_NewCFunctionData2(ctx, qjs_track_str_get, "get label", 0, base_magic | 2, 0, @ptrCast(&dummy[0])) };
    * = JS_DefinePropertyGetSet(ctx, proto, label_atom, label_get, jsUndefined(), JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    JS_FreeAtom(ctx, label_atom);

    const lang_atom = unsafe { JS_NewAtom(ctx, "language") };
    const lang_get = unsafe { JS_NewCFunctionData2(ctx, qjs_track_str_get, "get language", 0, base_magic | 3, 0, @ptrCast(&dummy[0])) };
    * = JS_DefinePropertyGetSet(ctx, proto, lang_atom, lang_get, jsUndefined(), JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    JS_FreeAtom(ctx, lang_atom);

    const b_atom = unsafe { JS_NewAtom(ctx, trackBoolAttrName(kind)) };
    const b_get = unsafe { JS_NewCFunctionData2(ctx, qjs_track_bool_get, trackBoolGetterName(kind), 0, kind, 0, @ptrCast(&dummy[0])) };
    const b_set = unsafe { JS_NewCFunctionData2(ctx, qjs_track_bool_set, trackBoolSetterName(kind), 1, kind, 0, @ptrCast(&dummy[0])) };
    * = JS_DefinePropertyGetSet(ctx, proto, b_atom, b_get, b_set, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    JS_FreeAtom(ctx, b_atom);
}

fn makeEmptyTrackList(ctx: *JSContext, this_val: JSValue, cache_prop: [*:0]const u8, class_name: [*:0]const u8, brand_prop: [*:0]const u8): JSValue {
    if (!b3RequireMediaBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const existing = unsafe { JS_GetPropertyStr(ctx, this_val, cache_prop) };
    if (isObjectOrFunction(existing)) return existing;
    JS_FreeValue(ctx, existing);

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const ctor = unsafe { JS_GetPropertyStr(ctx, g, class_name) };
    defer JS_FreeValue(ctx, ctor);
    const proto = if (isObjectOrFunction(ctor)) unsafe { JS_GetPropertyStr(ctx, ctor, "prototype") } else jsUndefined();
    defer JS_FreeValue(ctx, proto);

    const list = JS_NewObject(ctx);
    if (isObjectOrFunction(proto)) {
        * = JS_SetPrototype(ctx, list, proto);
    }
    unsafe { * = JS_DefinePropertyValueStr(ctx, list, "_isTrackList", jsBool(true), 0); }
    unsafe { * = JS_DefinePropertyValueStr(ctx, list, brand_prop, jsBool(true), 0); }
    const et_ctor = unsafe { JS_GetPropertyStr(ctx, g, "EventTarget") };
    if (JS_IsFunction(ctx, et_ctor)) {
        const er = jsCall0(ctx, et_ctor, list);
        JS_FreeValue(ctx, er);
    }
    JS_FreeValue(ctx, et_ctor);
    unsafe { * = JS_SetPropertyStr(ctx, this_val, cache_prop, JS_DupValue(ctx, list)); }
    return list;
}

@c fn qjs_media_audio_tracks_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    return makeEmptyTrackList(ctx, this_val, "_audioTracks", "AudioTrackList", "_isAudioTrackList");
}

@c fn qjs_media_video_tracks_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    return makeEmptyTrackList(ctx, this_val, "_videoTracks", "VideoTrackList", "_isVideoTrackList");
}

@c fn qjs_media_text_tracks_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b3RequireMediaBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const existing = unsafe { JS_GetPropertyStr(ctx, this_val, "_textTracks") };
    if (isObjectOrFunction(existing)) return existing;
    JS_FreeValue(ctx, existing);

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const ttl_ctor = unsafe { JS_GetPropertyStr(ctx, g, "TextTrackList") };
    defer JS_FreeValue(ctx, ttl_ctor);
    const ttl_proto = if (isObjectOrFunction(ttl_ctor)) unsafe { JS_GetPropertyStr(ctx, ttl_ctor, "prototype") } else jsUndefined();
    defer JS_FreeValue(ctx, ttl_proto);

    const target = JS_NewObject(ctx);
    unsafe { * = JS_DefinePropertyValueStr(ctx, target, "_isTextTrackList", jsBool(true), 0); }
    if (isObjectOrFunction(ttl_proto)) {
        * = JS_SetPrototype(ctx, target, ttl_proto);
    }
    const et_ctor = unsafe { JS_GetPropertyStr(ctx, g, "EventTarget") };
    if (JS_IsFunction(ctx, et_ctor)) {
        const er = jsCall0(ctx, et_ctor, target);
        JS_FreeValue(ctx, er);
    }
    JS_FreeValue(ctx, et_ctor);

    let data: [1]JSValue = [this_val];
    const get_by_id = unsafe { JS_NewCFunctionData2(ctx, qjs_ttl_get_track_by_id, "getTrackById", 1, 0, 1, @ptrCast(&data[0])) };
    unsafe { * = JS_SetPropertyStr(ctx, target, "getTrackById", get_by_id); }

    const handler = JS_NewObject(ctx);
    unsafe {
        * = JS_SetPropertyStr(ctx, handler, "get", JS_NewCFunctionData2(ctx, qjs_ttl_proxy_get, "get", 2, 0, 1, @ptrCast(&data[0])));
        * = JS_SetPropertyStr(ctx, handler, "has", JS_NewCFunctionData2(ctx, qjs_ttl_proxy_has, "has", 2, 0, 1, @ptrCast(&data[0])));
        * = JS_SetPropertyStr(ctx, handler, "set", JS_NewCFunctionData2(ctx, qjs_ttl_proxy_set, "set", 3, 0, 1, @ptrCast(&data[0])));
    }
    const proxy = jsNewGlobalInstance2(ctx, "Proxy", target, handler);
    JS_FreeValue(ctx, target);
    JS_FreeValue(ctx, handler);
    if (isObjectOrFunction(proxy)) {
        unsafe { * = JS_SetPropertyStr(ctx, this_val, "_textTracks", JS_DupValue(ctx, proxy)); }
    }
    return proxy;
}

@c fn qjs_media_add_text_track(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b3RequireMediaBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'addTextTrack' on 'HTMLMediaElement': 1 argument required.");
    const k_js = toJsStringVal(ctx, unsafe { argv[0] });
    defer JS_FreeValue(ctx, k_js);
    let klen: usize = 0;
    const kptr = JS_ToCStringLen2(ctx, &klen, k_js, 0);
    if (kptr == null) return webidlThrowTypeError(ctx, "Invalid kind");
    const ks = unsafe { kptr.?[0..klen] };
    const valid = std.mem.eql(u8, ks, "subtitles") || std.mem.eql(u8, ks, "captions") ||
        std.mem.eql(u8, ks, "descriptions") || std.mem.eql(u8, ks, "chapters") ||
        std.mem.eql(u8, ks, "metadata");
    if (!valid) {
        let buf: [192]u8 = undefined;
        const msg = std.fmt.bufPrint(&buf, "Failed to execute 'addTextTrack' on 'HTMLMediaElement': The provided value '{s}' is not a valid enum value of type TextTrackKind.", .{ks}) catch "Invalid TextTrackKind";
        JS_FreeCString(ctx, kptr);
        return webidlThrowTypeError(ctx, msg);
    }
    JS_FreeCString(ctx, kptr);

    const opts = JS_NewObject(ctx);
    const lbl_js = if (argc >= 2 && !jsIsUndefined(unsafe { argv[1] })) toJsStringVal(ctx, unsafe { argv[1] }) else jsNewString(ctx, "");
    const lang_js = if (argc >= 3 && !jsIsUndefined(unsafe { argv[2] })) toJsStringVal(ctx, unsafe { argv[2] }) else jsNewString(ctx, "");
    unsafe {
        * = JS_SetPropertyStr(ctx, opts, "kind", JS_DupValue(ctx, k_js));
        * = JS_SetPropertyStr(ctx, opts, "label", lbl_js);
        * = JS_SetPropertyStr(ctx, opts, "language", lang_js);
    }
    const g_tt = JS_GetGlobalObject(ctx);
    const factory_tt = unsafe { JS_GetPropertyStr(ctx, g_tt, "__capsurf_createTextTrack") };
    JS_FreeValue(ctx, g_tt);
    const tr = if (JS_IsFunction(ctx, factory_tt)) jsCall2(ctx, factory_tt, jsUndefined(), jsNull(), opts) else jsUndefined();
    JS_FreeValue(ctx, factory_tt);
    JS_FreeValue(ctx, opts);
    if (isObjectOrFunction(tr)) {
        let arr = unsafe { JS_GetPropertyStr(ctx, this_val, "_manualTextTracks") };
        if (!JS_IsArray(arr)) {
            JS_FreeValue(ctx, arr);
            arr = JS_NewArray(ctx);
            unsafe { * = JS_SetPropertyStr(ctx, this_val, "_manualTextTracks", JS_DupValue(ctx, arr)); }
        }
        unsafe { * = JS_SetPropertyStr(ctx, tr, "_mediaEl", JS_DupValue(ctx, this_val)); }
        const alen = getJsArrayLen(ctx, arr);
        * = JS_SetPropertyUint32(ctx, arr, alen, JS_DupValue(ctx, tr));
        JS_FreeValue(ctx, arr);
    }
    return tr;
}

@c fn qjs_video_poster_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b3RequireLocalBrand(ctx, this_val, "video")) return webidlThrowTypeError(ctx, "Illegal invocation");
    const raw = callGetAttribute(ctx, this_val, "poster");
    defer JS_FreeValue(ctx, raw);
    if (jsIsNull(raw) || jsIsUndefined(raw)) return jsNewString(ctx, "");
    return resolveMediaUrlJS(ctx, this_val, raw);
}

@c fn qjs_video_poster_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b3RequireLocalBrand(ctx, this_val, "video")) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const r = callSetAttribute(ctx, this_val, "poster", v);
    JS_FreeValue(ctx, r);
    return jsUndefined();
}

@c fn qjs_zero_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b3RequireLocalBrand(ctx, this_val, "video")) return webidlThrowTypeError(ctx, "Illegal invocation");
    return jsInt(0);
}

@c fn qjs_audio_loadstart_microtask(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    * = magic;
    const el = unsafe { func_data[0] };
    dispatchSimpleEvent(ctx, el, "loadstart", false, false, false);
    return jsUndefined();
}

@c fn qjs_audio_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'Audio': Please use the 'new' operator, this DOM object constructor cannot be called as a function.");
    }
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const doc = unsafe { JS_GetPropertyStr(ctx, g, "document") };
    defer JS_FreeValue(ctx, doc);
    let el = jsUndefined();
    if (isObjectOrFunction(doc)) {
        const ce = unsafe { JS_GetPropertyStr(ctx, doc, "createElement") };
        if (JS_IsFunction(ctx, ce)) {
            const tag = jsNewString(ctx, "audio");
            el = jsCall1(ctx, ce, doc, tag);
            JS_FreeValue(ctx, tag);
        }
        JS_FreeValue(ctx, ce);
    }
    if (jsIsException(el)) return el;
    if (jsIsUndefined(el)) {
        el = JS_NewObjectClass(ctx, g_html_audio_element_class_id);
    }
    const preload_v = jsNewString(ctx, "auto");
    const sr = callSetAttribute(ctx, el, "preload", preload_v);
    JS_FreeValue(ctx, preload_v);
    JS_FreeValue(ctx, sr);

    if (argc >= 1 && !jsIsUndefined(unsafe { argv[0] })) {
        const sr2 = callSetAttribute(ctx, el, "src", unsafe { argv[0] });
        JS_FreeValue(ctx, sr2);
        let data: [1]JSValue = [el];
        const p_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Promise") };
        const res_fn = unsafe { JS_GetPropertyStr(ctx, p_ctor, "resolve") };
        if (JS_IsFunction(ctx, res_fn)) {
            const p = jsCall0(ctx, res_fn, p_ctor);
            const then_fn = unsafe { JS_GetPropertyStr(ctx, p, "then") };
            if (JS_IsFunction(ctx, then_fn)) {
                const cb = unsafe { JS_NewCFunctionData2(ctx, qjs_audio_loadstart_microtask, "", 0, 0, 1, @ptrCast(&data[0])) };
                const r = jsCall1(ctx, then_fn, p, cb);
                JS_FreeValue(ctx, cb);
                JS_FreeValue(ctx, r);
            }
            JS_FreeValue(ctx, then_fn);
            JS_FreeValue(ctx, p);
        }
        JS_FreeValue(ctx, res_fn);
        JS_FreeValue(ctx, p_ctor);
    }
    return el;
}

// ============================================================================
// 7. HTMLTemplateElement
// ============================================================================

fn getInertTemplateDocJS(ctx: *JSContext, doc: JSValue): JSValue {
    if (!isObjectOrFunction(doc)) return jsNull();
    const existing = unsafe { JS_GetPropertyStr(ctx, doc, "_inertTemplateDoc") };
    if (isObjectOrFunction(existing)) return existing;
    JS_FreeValue(ctx, existing);

    let inert = jsNull();
    const impl_obj = unsafe { JS_GetPropertyStr(ctx, doc, "implementation") };
    if (isObjectOrFunction(impl_obj)) {
        const chd = unsafe { JS_GetPropertyStr(ctx, impl_obj, "createHTMLDocument") };
        if (JS_IsFunction(ctx, chd)) {
            const empty_s = jsNewString(ctx, "");
            const d = jsCall1(ctx, chd, impl_obj, empty_s);
            JS_FreeValue(ctx, empty_s);
            if (!jsIsException(d) && isObjectOrFunction(d)) {
                inert = d;
            } else {
                if (jsIsException(d)) {
                    const exc = JS_GetException(ctx);
                    JS_FreeValue(ctx, exc);
                } else {
                    JS_FreeValue(ctx, d);
                }
            }
        }
        JS_FreeValue(ctx, chd);
    }
    JS_FreeValue(ctx, impl_obj);

    if (!isObjectOrFunction(inert)) {
        inert = JS_NewObject(ctx);
        unsafe { * = JS_SetPropertyStr(ctx, inert, "nodeType", jsInt(9)); }
    }
    const inert_ct_v = unsafe { JS_GetPropertyStr(ctx, inert, "contentType") };
    if (jsIsUndefined(inert_ct_v)) {
        unsafe {
            * = JS_SetPropertyStr(ctx, inert, "_contentType", jsNewString(ctx, "text/html"));
            * = JS_DefinePropertyValueStr(ctx, inert, "contentType", jsNewString(ctx, "text/html"), JS_PROP_C_W_E);
        }
    }
    JS_FreeValue(ctx, inert_ct_v);
    let host_doc = unsafe { JS_GetPropertyStr(ctx, doc, "_hostDoc") };
    if (!isObjectOrFunction(host_doc)) {
        JS_FreeValue(ctx, host_doc);
        host_doc = JS_DupValue(ctx, doc);
    }
    unsafe {
        * = JS_DefinePropertyValueStr(ctx, inert, "_isTemplateDoc", jsBool(true), JS_PROP_CONFIGURABLE);
        * = JS_DefinePropertyValueStr(ctx, inert, "_isInertTemplateDocument", jsBool(true), JS_PROP_CONFIGURABLE);
        * = JS_DefinePropertyValueStr(ctx, inert, "_hostDoc", host_doc, JS_PROP_CONFIGURABLE);
        * = JS_SetPropertyStr(ctx, doc, "_inertTemplateDoc", JS_DupValue(ctx, inert));
    }
    return inert;
}

fn initTemplateContentJS(ctx: *JSContext, template: JSValue): JSValue {
    const existing = unsafe { JS_GetPropertyStr(ctx, template, "_templateContent") };
    if (isObjectOrFunction(existing)) return existing;
    JS_FreeValue(ctx, existing);

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    let doc = unsafe { JS_GetPropertyStr(ctx, template, "ownerDocument") };
    if (!isObjectOrFunction(doc)) {
        JS_FreeValue(ctx, doc);
        doc = unsafe { JS_GetPropertyStr(ctx, g, "document") };
    }
    defer JS_FreeValue(ctx, doc);
    const inert_doc = getInertTemplateDocJS(ctx, doc);
    defer JS_FreeValue(ctx, inert_doc);

    let frag = jsUndefined();
    if (isObjectOrFunction(doc)) {
        const g_cdf = JS_GetGlobalObject(ctx);
        const native_cdf = unsafe { JS_GetPropertyStr(ctx, g_cdf, "__capsurf_native_createDocumentFragment") };
        if (JS_IsFunction(ctx, native_cdf)) {
            frag = jsCall0(ctx, native_cdf, doc);
        } else {
            const cdf = unsafe { JS_GetPropertyStr(ctx, doc, "createDocumentFragment") };
            if (JS_IsFunction(ctx, cdf)) {
                frag = jsCall0(ctx, cdf, doc);
            }
            JS_FreeValue(ctx, cdf);
        }
        JS_FreeValue(ctx, native_cdf);
        JS_FreeValue(ctx, g_cdf);
    }
    if (!isObjectOrFunction(frag)) {
        JS_FreeValue(ctx, frag);
        frag = jsNewGlobalInstance(ctx, "DocumentFragment");
    }
    if (isObjectOrFunction(inert_doc) && isObjectOrFunction(frag)) {
        unsafe { * = JS_DefinePropertyValueStr(ctx, frag, "ownerDocument", JS_DupValue(ctx, inert_doc), JS_PROP_C_W_E); }
    } else if (isObjectOrFunction(doc) && isObjectOrFunction(frag)) {
        unsafe { * = JS_DefinePropertyValueStr(ctx, frag, "ownerDocument", JS_DupValue(ctx, doc), JS_PROP_C_W_E); }
    }
    unsafe { * = JS_SetPropertyStr(ctx, template, "_templateContent", JS_DupValue(ctx, frag)); }

    const append_fn = unsafe { JS_GetPropertyStr(ctx, frag, "appendChild") };
    defer JS_FreeValue(ctx, append_fn);

    // Move JS _children
    const js_kids = unsafe { JS_GetPropertyStr(ctx, template, "_children") };
    if (JS_IsArray(js_kids)) {
        const klen = getJsArrayLen(ctx, js_kids);
        if (klen > 0) {
            const copy = JS_NewArray(ctx);
            let i: u32 = 0;
            while (i < klen) : (i += 1) {
                * = JS_SetPropertyUint32(ctx, copy, i, JS_GetPropertyUint32(ctx, js_kids, i));
            }
            unsafe { * = JS_SetPropertyStr(ctx, js_kids, "length", jsInt(0)); }
            i = 0;
            while (i < klen) : (i += 1) {
                const k = JS_GetPropertyUint32(ctx, copy, i);
                if (isObjectOrFunction(k) && JS_IsFunction(ctx, append_fn)) {
                    const up = upgradeElementIfAvail(ctx, k);
                    const ar = jsCall1(ctx, append_fn, frag, up);
                    JS_FreeValue(ctx, ar);
                    JS_FreeValue(ctx, up);
                }
                JS_FreeValue(ctx, k);
            }
            JS_FreeValue(ctx, copy);
        }
    }
    JS_FreeValue(ctx, js_kids);

    // Move remaining children (native CP or DOM children) via standard firstChild/removeChild
    const rem_fn = unsafe { JS_GetPropertyStr(ctx, template, "removeChild") };
    defer JS_FreeValue(ctx, rem_fn);
    if (JS_IsFunction(ctx, rem_fn)) {
        let guard: u32 = 0;
        while (guard < 100000) : (guard += 1) {
            const c = unsafe { JS_GetPropertyStr(ctx, template, "firstChild") };
            if (jsIsException(c)) {
                const exc = JS_GetException(ctx);
                JS_FreeValue(ctx, exc);
                JS_FreeValue(ctx, c);
                break;
            }
            if (!isObjectOrFunction(c)) {
                JS_FreeValue(ctx, c);
                break;
            }
            const rr = jsCall1(ctx, rem_fn, template, c);
            if (jsIsException(rr)) {
                const exc = JS_GetException(ctx);
                JS_FreeValue(ctx, exc);
                JS_FreeValue(ctx, rr);
                JS_FreeValue(ctx, c);
                break;
            }
            JS_FreeValue(ctx, rr);
            const up = upgradeElementIfAvail(ctx, c);
            if (isObjectOrFunction(up)) {
                unsafe { * = JS_SetPropertyStr(ctx, up, "_ownerFragment", JS_DupValue(ctx, frag)); }
                if (JS_IsFunction(ctx, append_fn)) {
                    const ar = jsCall1(ctx, append_fn, frag, up);
                    if (jsIsException(ar)) {
                        const exc = JS_GetException(ctx);
                        JS_FreeValue(ctx, exc);
                    }
                    JS_FreeValue(ctx, ar);
                }
            }
            JS_FreeValue(ctx, up);
            JS_FreeValue(ctx, c);
        }
    }
    const pst_fn = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_processSubtreeTemplates") };
    if (JS_IsFunction(ctx, pst_fn)) {
        const pr = jsCall1(ctx, pst_fn, g, frag);
        if (jsIsException(pr)) {
            const exc = JS_GetException(ctx);
            JS_FreeValue(ctx, exc);
        }
        JS_FreeValue(ctx, pr);
    }
    JS_FreeValue(ctx, pst_fn);
    return frag;
}

@c fn qjs_source_branded_src_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b3RequireLocalBrand(ctx, this_val, "source")) return webidlThrowTypeError(ctx, "Illegal invocation");
    return qjs_source_src_get(ctx, this_val, argc, argv);
}

@c fn qjs_source_branded_src_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b3RequireLocalBrand(ctx, this_val, "source")) return webidlThrowTypeError(ctx, "Illegal invocation");
    return qjs_source_src_set(ctx, this_val, argc, argv);
}

@c fn qjs_embed_src_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b3RequireLocalBrand(ctx, this_val, "embed")) return webidlThrowTypeError(ctx, "Illegal invocation");
    return qjs_source_src_get(ctx, this_val, argc, argv);
}

@c fn qjs_embed_src_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b3RequireLocalBrand(ctx, this_val, "embed")) return webidlThrowTypeError(ctx, "Illegal invocation");
    return qjs_source_src_set(ctx, this_val, argc, argv);
}

@c fn qjs_template_content_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b3RequireLocalBrand(ctx, this_val, "template")) return webidlThrowTypeError(ctx, "Illegal invocation");
    return initTemplateContentJS(ctx, this_val);
}

@c fn qjs_template_inner_html_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b3RequireLocalBrand(ctx, this_val, "template")) return webidlThrowTypeError(ctx, "Illegal invocation");
    const content = unsafe { JS_GetPropertyStr(ctx, this_val, "content") };
    defer JS_FreeValue(ctx, content);
    if (!isObjectOrFunction(content)) return jsNewString(ctx, "");

    let kids = unsafe { JS_GetPropertyStr(ctx, content, "childNodes") };
    if (!isObjectOrFunction(kids)) {
        JS_FreeValue(ctx, kids);
        kids = unsafe { JS_GetPropertyStr(ctx, content, "_children") };
    }
    if (!isObjectOrFunction(kids)) {
        JS_FreeValue(ctx, kids);
        return jsNewString(ctx, "");
    }
    defer JS_FreeValue(ctx, kids);

    let html = jsNewString(ctx, "");
    const len = getJsArrayLen(ctx, kids);
    let i: u32 = 0;
    while (i < len) : (i += 1) {
        const k = JS_GetPropertyUint32(ctx, kids, i);
        if (isObjectOrFunction(k)) {
            const ntv = unsafe { JS_GetPropertyStr(ctx, k, "nodeType") };
            let nt: i32 = 0;
            * = JS_ToInt32(ctx, &nt, ntv);
            JS_FreeValue(ctx, ntv);
            let piece = jsUndefined();
            if (nt == 1) {
                piece = unsafe { JS_GetPropertyStr(ctx, k, "outerHTML") };
            } else if (nt == 3) {
                piece = unsafe { JS_GetPropertyStr(ctx, k, "textContent") };
            } else if (nt == 8) {
                const dv = unsafe { JS_GetPropertyStr(ctx, k, "data") };
                const c0 = jsNewString(ctx, "<!--");
                const c1 = jsNewString(ctx, "-->");
                const ds = if (jsIsNull(dv) || jsIsUndefined(dv)) jsNewString(ctx, "") else toJsStringVal(ctx, dv);
                const cat_fn = unsafe { JS_GetPropertyStr(ctx, c0, "concat") };
                if (JS_IsFunction(ctx, cat_fn)) {
                    piece = jsCall2(ctx, cat_fn, c0, ds, c1);
                }
                JS_FreeValue(ctx, cat_fn);
                JS_FreeValue(ctx, ds);
                JS_FreeValue(ctx, c1);
                JS_FreeValue(ctx, c0);
                JS_FreeValue(ctx, dv);
            }
            if (!jsIsUndefined(piece) && !jsIsNull(piece)) {
                const cat_fn = unsafe { JS_GetPropertyStr(ctx, html, "concat") };
                if (JS_IsFunction(ctx, cat_fn)) {
                    const next_html = jsCall1(ctx, cat_fn, html, piece);
                    JS_FreeValue(ctx, html);
                    html = next_html;
                }
                JS_FreeValue(ctx, cat_fn);
            }
            JS_FreeValue(ctx, piece);
        }
        JS_FreeValue(ctx, k);
    }
    return html;
}

@c fn qjs_template_inner_html_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b3RequireLocalBrand(ctx, this_val, "template")) return webidlThrowTypeError(ctx, "Illegal invocation");
    const val = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const content = unsafe { JS_GetPropertyStr(ctx, this_val, "content") };
    defer JS_FreeValue(ctx, content);
    if (!isObjectOrFunction(content)) return jsUndefined();

    const rem_fn = unsafe { JS_GetPropertyStr(ctx, content, "removeChild") };
    defer JS_FreeValue(ctx, rem_fn);
    if (JS_IsFunction(ctx, rem_fn)) {
        while (true) {
            const fc = unsafe { JS_GetPropertyStr(ctx, content, "firstChild") };
            if (!isObjectOrFunction(fc)) {
                JS_FreeValue(ctx, fc);
                break;
            }
            const rr = jsCall1(ctx, rem_fn, content, fc);
            JS_FreeValue(ctx, rr);
            JS_FreeValue(ctx, fc);
        }
    }

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    let doc = unsafe { JS_GetPropertyStr(ctx, content, "ownerDocument") };
    if (!isObjectOrFunction(doc)) {
        JS_FreeValue(ctx, doc);
        doc = unsafe { JS_GetPropertyStr(ctx, this_val, "ownerDocument") };
    }
    if (!isObjectOrFunction(doc)) {
        JS_FreeValue(ctx, doc);
        doc = unsafe { JS_GetPropertyStr(ctx, g, "document") };
    }
    defer JS_FreeValue(ctx, doc);
    if (isObjectOrFunction(doc)) {
        const ce = unsafe { JS_GetPropertyStr(ctx, doc, "createElement") };
        if (JS_IsFunction(ctx, ce)) {
            const div_s = jsNewString(ctx, "div");
            const temp = jsCall1(ctx, ce, doc, div_s);
            JS_FreeValue(ctx, div_s);
            if (isObjectOrFunction(temp)) {
                unsafe {
                    * = JS_SetPropertyStr(ctx, temp, "_skipTableUnwrap", jsBool(true));
                    * = JS_SetPropertyStr(ctx, temp, "innerHTML", JS_DupValue(ctx, val));
                }
                const app_fn = unsafe { JS_GetPropertyStr(ctx, content, "appendChild") };
                if (JS_IsFunction(ctx, app_fn)) {
                    while (true) {
                        const fc = unsafe { JS_GetPropertyStr(ctx, temp, "firstChild") };
                        if (!isObjectOrFunction(fc)) {
                            JS_FreeValue(ctx, fc);
                            break;
                        }
                        const ar = jsCall1(ctx, app_fn, content, fc);
                        JS_FreeValue(ctx, ar);
                        JS_FreeValue(ctx, fc);
                    }
                }
                JS_FreeValue(ctx, app_fn);
            }
            JS_FreeValue(ctx, temp);
        }
        JS_FreeValue(ctx, ce);
    }
    return jsUndefined();
}

@c fn qjs_template_shadow_root_mode_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b3RequireLocalBrand(ctx, this_val, "template")) return webidlThrowTypeError(ctx, "Illegal invocation");
    const raw = callGetAttribute(ctx, this_val, "shadowrootmode");
    defer JS_FreeValue(ctx, raw);
    if (jsIsNull(raw) || jsIsUndefined(raw)) return jsNewString(ctx, "");
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, raw, 0);
    if (ptr == null) return jsNewString(ctx, "");
    const s = unsafe { ptr.?[0..len] };
    const is_open = asciiLowerEq(s, "open");
    const is_closed = asciiLowerEq(s, "closed");
    JS_FreeCString(ctx, ptr);
    if (is_open) return jsNewString(ctx, "open");
    if (is_closed) return jsNewString(ctx, "closed");
    return jsNewString(ctx, "");
}

@c fn qjs_template_shadow_root_mode_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b3RequireLocalBrand(ctx, this_val, "template")) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const r = callSetAttribute(ctx, this_val, "shadowrootmode", v);
    JS_FreeValue(ctx, r);
    return jsUndefined();
}

@c fn qjs_template_shadow_root_slot_assignment_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b3RequireLocalBrand(ctx, this_val, "template")) return webidlThrowTypeError(ctx, "Illegal invocation");
    const raw = callGetAttribute(ctx, this_val, "shadowrootslotassignment");
    defer JS_FreeValue(ctx, raw);
    if (jsIsNull(raw) || jsIsUndefined(raw)) return jsNewString(ctx, "named");
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, raw, 0);
    if (ptr == null) return jsNewString(ctx, "named");
    const s = unsafe { ptr.?[0..len] };
    const is_manual = asciiLowerEq(s, "manual");
    JS_FreeCString(ctx, ptr);
    if (is_manual) return jsNewString(ctx, "manual");
    return jsNewString(ctx, "named");
}

@c fn qjs_template_shadow_root_slot_assignment_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b3RequireLocalBrand(ctx, this_val, "template")) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const r = callSetAttribute(ctx, this_val, "shadowrootslotassignment", v);
    JS_FreeValue(ctx, r);
    return jsUndefined();
}

@c fn qjs_template_shadow_root_custom_element_registry_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b3RequireLocalBrand(ctx, this_val, "template")) return webidlThrowTypeError(ctx, "Illegal invocation");
    return htmlReflectGetStr(ctx, this_val, "shadowrootcustomelementregistry");
}

@c fn qjs_template_shadow_root_custom_element_registry_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b3RequireLocalBrand(ctx, this_val, "template")) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    return htmlReflectSetStr(ctx, this_val, "shadowrootcustomelementregistry", v);
}

// ============================================================================
// Class Registration Helpers
// ============================================================================

@c fn qjs_html_batch3_elem_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const html_el = unsafe { JS_GetPropertyStr(ctx, g, "HTMLElement") };
    defer JS_FreeValue(ctx, html_el);
    if (JS_IsFunction(ctx, html_el)) {
        let dummy: [1]JSValue = [jsUndefined()];
        const res = unsafe { JS_CallConstructor2(ctx, html_el, new_target, 0, @ptrCast(&dummy[0])) };
        if (jsIsException(res)) return res;
        if (!jsIsUndefined(res) && !jsIsNull(res) && JS_ToBool(ctx, res) > 0) {
            return res;
        }
        JS_FreeValue(ctx, res);
    }
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

@c fn qjs_html_batch3_noop_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (jsIsUndefined(new_target)) return webidlThrowTypeError(ctx, "Illegal constructor");
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const html_el = unsafe { JS_GetPropertyStr(ctx, g, "HTMLElement") };
    defer JS_FreeValue(ctx, html_el);
    if (JS_IsFunction(ctx, html_el)) {
        let dummy: [1]JSValue = [jsUndefined()];
        const res = unsafe { JS_CallConstructor2(ctx, html_el, new_target, 0, @ptrCast(&dummy[0])) };
        if (jsIsException(res)) return res;
        if (!jsIsUndefined(res) && !jsIsNull(res) && JS_ToBool(ctx, res) > 0) {
            return res;
        }
        JS_FreeValue(ctx, res);
    }
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

@c fn qjs_html_batch3_illegal_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target;
    * = argc;
    * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

fn initBatch3Class(
    ctx: *JSContext,
    rt: *JSRuntime,
    global_obj: JSValue,
    cid: *u32,
    name: [*:0]const u8,
    name_slice: []const u8,
    parent_ctor: JSValue,
    parent_proto: JSValue,
    ctor_fn: @c fn(*JSContext, JSValue, i32, [*]const JSValue!): JSValue,
): JSValue {
    if (cid.* == 0) {
        * = JS_NewClassID(rt, cid);
    }
    let class_def = JSClassDef {
        class_name: name,
        finalizer: null,
        gc_mark: null,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, cid.*, &class_def);
    webidlRegisterDescriptor(cid.*, 0, name_slice);

    const proto = JS_NewObject(ctx);
    if (isObjectOrFunction(parent_proto)) {
        * = JS_SetPrototype(ctx, proto, parent_proto);
    }
    webidlDefineToStringTag(ctx, proto, name_slice);

    JS_SetClassProto(ctx, cid.*, JS_DupValue(ctx, proto));
    const ctor = unsafe { JS_NewCFunction2(ctx, ctor_fn, name, 0, JS_CFUNC_constructor, 0) };
    if (isObjectOrFunction(parent_ctor)) {
        * = JS_SetPrototype(ctx, ctor, parent_ctor);
    }
    * = JS_SetConstructor(ctx, ctor, proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, name, JS_DupValue(ctx, ctor), JS_PROP_C_W_E); }
    const gt = unsafe { JS_GetPropertyStr(ctx, global_obj, "globalThis") };
    if (isObjectOrFunction(gt) && !jsObjectIs(ctx, gt, global_obj)) {
        unsafe { * = JS_DefinePropertyValueStr(ctx, gt, name, JS_DupValue(ctx, ctor), JS_PROP_C_W_E); }
    }
    JS_FreeValue(ctx, gt);
    const win = unsafe { JS_GetPropertyStr(ctx, global_obj, "window") };
    if (isObjectOrFunction(win)) {
        unsafe { * = JS_DefinePropertyValueStr(ctx, win, name, ctor, JS_PROP_C_W_E); }
    } else {
        JS_FreeValue(ctx, ctor);
    }
    JS_FreeValue(ctx, win);
    return proto;
}

fn defineConstOnCtorAndProto(ctx: *JSContext, ctor: JSValue, proto: JSValue, name: [*:0]const u8, val: i32) {
    if (isObjectOrFunction(ctor)) {
        unsafe { * = JS_DefinePropertyValueStr(ctx, ctor, name, jsInt(val), JS_PROP_ENUMERABLE); }
    }
    unsafe { * = JS_DefinePropertyValueStr(ctx, proto, name, jsInt(val), JS_PROP_ENUMERABLE); }
}

@c fn qjs_media_buffered_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b3RequireMediaBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const tr = createEmptyTimeRanges(ctx);
    if (isObjectOrFunction(tr)) return tr;
    JS_FreeValue(ctx, tr);
    return JS_NewObject(ctx);
}

@c fn qjs_media_played_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b3RequireMediaBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const tr = createEmptyTimeRanges(ctx);
    if (isObjectOrFunction(tr)) return tr;
    JS_FreeValue(ctx, tr);
    return JS_NewObject(ctx);
}

@c fn qjs_media_seekable_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b3RequireMediaBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const tr = createEmptyTimeRanges(ctx);
    if (isObjectOrFunction(tr)) return tr;
    JS_FreeValue(ctx, tr);
    return JS_NewObject(ctx);
}

fn defineMediaStateProp(ctx: *JSContext, proto: JSValue, name: [*:0]const u8, magic: i32, setter: JSValue) {
    let dummy: [1]JSValue = [jsUndefined()];
    const p_atom = unsafe { JS_NewAtom(ctx, name) };
    const pg = unsafe { JS_NewCFunctionData2(ctx, qjs_media_state_prop_get, name, 0, magic, 0, @ptrCast(&dummy[0])) };
    * = JS_DefinePropertyGetSet(ctx, proto, p_atom, pg, setter, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    JS_FreeAtom(ctx, p_atom);
}

fn registerHtmlClassesBatch3Impl(ctx: *JSContext, rt: *JSRuntime, global_obj: JSValue) {
    // 0. Realm state with gc_mark & finalizer
    if (g_batch3_realm_state_class_id == 0) {
        * = JS_NewClassID(rt, &g_batch3_realm_state_class_id);
    }
    let state_def = JSClassDef {
        class_name: "__CapsurfBatch3RealmState",
        finalizer: qjs_batch3_realm_state_finalizer,
        gc_mark: qjs_batch3_realm_state_gc_mark,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_batch3_realm_state_class_id, &state_def);
    // QuickJS GC opaque state lifetime is owned by qjs_batch3_realm_state_finalizer.
    const rs = unsafe { std.heap.c_allocator.create(Batch3RealmState) } catch null;
    if (state_ptr := rs) {
        state_ptr.* = Batch3RealmState {
            media_state: jsNewGlobalInstance(ctx, "WeakMap"),
        };
        const holder = JS_NewObjectClass(ctx, g_batch3_realm_state_class_id);
        if (!jsIsUndefined(holder) && !jsIsException(holder)) {
            * = unsafe { JS_SetOpaque(holder, @ptrCast(state_ptr)) };
            unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "__capsurf_batch3_realm_state", holder, 0); }
        } else {
            JS_FreeValue(ctx, state_ptr.media_state);
            unsafe { std.heap.c_allocator.destroy(state_ptr); }
        }
    }

    // Resolve HTMLElement & HTMLElement.prototype
    const html_el_ctor = unsafe { JS_GetPropertyStr(ctx, global_obj, "HTMLElement") };
    defer JS_FreeValue(ctx, html_el_ctor);
    let html_el_proto = jsUndefined();
    if (!jsIsUndefined(html_el_ctor) && !jsIsNull(html_el_ctor)) {
        html_el_proto = unsafe { JS_GetPropertyStr(ctx, html_el_ctor, "prototype") };
    } else {
        const el_ctor = unsafe { JS_GetPropertyStr(ctx, global_obj, "Element") };
        if (!jsIsUndefined(el_ctor) && !jsIsNull(el_ctor)) {
            html_el_proto = unsafe { JS_GetPropertyStr(ctx, el_ctor, "prototype") };
        }
        JS_FreeValue(ctx, el_ctor);
    }
    defer JS_FreeValue(ctx, html_el_proto);

    // 1. HTMLSlotElement
    const slot_proto = initBatch3Class(ctx, rt, global_obj, &g_html_slot_element_class_id, "HTMLSlotElement", "HTMLSlotElement", html_el_ctor, html_el_proto, qjs_html_batch3_elem_ctor);
    defer JS_FreeValue(ctx, slot_proto);
    defineB3ReflectStrBranded(ctx, slot_proto, "name", 0, B3_BRAND_SLOT);
    webidlDefineMethod(ctx, slot_proto, "assign", qjs_slot_assign, 0);
    webidlDefineMethod(ctx, slot_proto, "assignedNodes", qjs_slot_assigned_nodes, 0);
    webidlDefineMethod(ctx, slot_proto, "assignedElements", qjs_slot_assigned_elements, 0);

    // 2. HTMLPictureElement
    const pic_proto = initBatch3Class(ctx, rt, global_obj, &g_html_picture_element_class_id, "HTMLPictureElement", "HTMLPictureElement", html_el_ctor, html_el_proto, qjs_html_batch3_noop_ctor);
    defer JS_FreeValue(ctx, pic_proto);

    // 3. HTMLSourceElement
    const src_proto = initBatch3Class(ctx, rt, global_obj, &g_html_source_element_class_id, "HTMLSourceElement", "HTMLSourceElement", html_el_ctor, html_el_proto, qjs_html_batch3_noop_ctor);
    defer JS_FreeValue(ctx, src_proto);
    webidlDefineGetterSetter(ctx, src_proto, "src", qjs_source_branded_src_get, qjs_source_branded_src_set);
    webidlDefineGetterSetter(ctx, src_proto, "srcset", qjs_source_srcset_get, qjs_source_srcset_set);
    defineB3ReflectStrBranded(ctx, src_proto, "type", 2, B3_BRAND_SOURCE);
    defineB3ReflectStrBranded(ctx, src_proto, "media", 3, B3_BRAND_SOURCE);
    defineB3ReflectStrBranded(ctx, src_proto, "sizes", 4, B3_BRAND_SOURCE);
    {
        let dummy: [1]JSValue = [jsUndefined()];
        const w_atom = unsafe { JS_NewAtom(ctx, "width") };
        const wg = unsafe { JS_NewCFunctionData2(ctx, qjs_source_uint_get, "width", 0, 0, 0, @ptrCast(&dummy[0])) };
        const ws = unsafe { JS_NewCFunctionData2(ctx, qjs_source_uint_set, "width", 1, 0, 0, @ptrCast(&dummy[0])) };
        * = JS_DefinePropertyGetSet(ctx, src_proto, w_atom, wg, ws, JS_PROP_C_W_E);
        JS_FreeAtom(ctx, w_atom);

        const h_atom = unsafe { JS_NewAtom(ctx, "height") };
        const hg = unsafe { JS_NewCFunctionData2(ctx, qjs_source_uint_get, "height", 0, 1, 0, @ptrCast(&dummy[0])) };
        const hs = unsafe { JS_NewCFunctionData2(ctx, qjs_source_uint_set, "height", 1, 1, 0, @ptrCast(&dummy[0])) };
        * = JS_DefinePropertyGetSet(ctx, src_proto, h_atom, hg, hs, JS_PROP_C_W_E);
        JS_FreeAtom(ctx, h_atom);
    }

    // 4. HTMLDataListElement
    const dl_proto = initBatch3Class(ctx, rt, global_obj, &g_html_datalist_element_class_id, "HTMLDataListElement", "HTMLDataListElement", html_el_ctor, html_el_proto, qjs_html_batch3_noop_ctor);
    defer JS_FreeValue(ctx, dl_proto);
    webidlDefineGetterSetter(ctx, dl_proto, "options", qjs_datalist_options_get, null);

    // 5. HTMLEmbedElement
    const embed_proto = initBatch3Class(ctx, rt, global_obj, &g_html_embed_element_class_id, "HTMLEmbedElement", "HTMLEmbedElement", html_el_ctor, html_el_proto, qjs_html_batch3_noop_ctor);
    defer JS_FreeValue(ctx, embed_proto);
    webidlDefineGetterSetter(ctx, embed_proto, "src", qjs_embed_src_get, qjs_embed_src_set);
    webidlDefineGetterSetter(ctx, embed_proto, "contentWindow", qjs_embed_content_window_get, null);
    webidlDefineMethod(ctx, embed_proto, "getSVGDocument", qjs_embed_get_svg_document, 0);
    defineB3ReflectStrBranded(ctx, embed_proto, "type", 2, B3_BRAND_EMBED);
    defineB3ReflectStrBranded(ctx, embed_proto, "width", 5, B3_BRAND_EMBED);
    defineB3ReflectStrBranded(ctx, embed_proto, "height", 6, B3_BRAND_EMBED);
    defineB3ReflectStrBranded(ctx, embed_proto, "align", 7, B3_BRAND_EMBED);
    defineB3ReflectStrBranded(ctx, embed_proto, "name", 0, B3_BRAND_EMBED);

    // 6. HTMLTrackElement
    const track_proto = initBatch3Class(ctx, rt, global_obj, &g_html_track_element_class_id, "HTMLTrackElement", "HTMLTrackElement", html_el_ctor, html_el_proto, qjs_html_batch3_noop_ctor);
    defer JS_FreeValue(ctx, track_proto);
    webidlDefineGetterSetter(ctx, track_proto, "kind", qjs_track_kind_get, qjs_track_kind_set);
    webidlDefineGetterSetter(ctx, track_proto, "src", qjs_track_src_get, qjs_track_src_set);
    defineB3ReflectStrBranded(ctx, track_proto, "srclang", 8, B3_BRAND_TRACK);
    defineB3ReflectStrBranded(ctx, track_proto, "label", 9, B3_BRAND_TRACK);
    defineB3ReflectBoolBranded(ctx, track_proto, "default", 0, B3_BRAND_TRACK);
    webidlDefineGetterSetter(ctx, track_proto, "track", qjs_track_track_get, null);
    webidlDefineGetterSetter(ctx, track_proto, "readyState", qjs_track_ready_state_get, null);
    const track_ctor = unsafe { JS_GetPropertyStr(ctx, global_obj, "HTMLTrackElement") };
    defer JS_FreeValue(ctx, track_ctor);
    defineConstOnCtorAndProto(ctx, track_ctor, track_proto, "NONE", 0);
    defineConstOnCtorAndProto(ctx, track_ctor, track_proto, "LOADING", 1);
    defineConstOnCtorAndProto(ctx, track_ctor, track_proto, "LOADED", 2);
    defineConstOnCtorAndProto(ctx, track_ctor, track_proto, "ERROR", 3);

    // 7. HTMLMediaElement
    const media_proto = initBatch3Class(ctx, rt, global_obj, &g_html_media_element_class_id, "HTMLMediaElement", "HTMLMediaElement", html_el_ctor, html_el_proto, qjs_html_batch3_illegal_ctor);
    defer JS_FreeValue(ctx, media_proto);
    const media_ctor = unsafe { JS_GetPropertyStr(ctx, global_obj, "HTMLMediaElement") };
    defer JS_FreeValue(ctx, media_ctor);
    defineConstOnCtorAndProto(ctx, media_ctor, media_proto, "NETWORK_EMPTY", 0);
    defineConstOnCtorAndProto(ctx, media_ctor, media_proto, "NETWORK_IDLE", 1);
    defineConstOnCtorAndProto(ctx, media_ctor, media_proto, "NETWORK_LOADING", 2);
    defineConstOnCtorAndProto(ctx, media_ctor, media_proto, "NETWORK_NO_SOURCE", 3);
    defineConstOnCtorAndProto(ctx, media_ctor, media_proto, "HAVE_NOTHING", 0);
    defineConstOnCtorAndProto(ctx, media_ctor, media_proto, "HAVE_METADATA", 1);
    defineConstOnCtorAndProto(ctx, media_ctor, media_proto, "HAVE_CURRENT_DATA", 2);
    defineConstOnCtorAndProto(ctx, media_ctor, media_proto, "HAVE_FUTURE_DATA", 3);
    defineConstOnCtorAndProto(ctx, media_ctor, media_proto, "HAVE_ENOUGH_DATA", 4);

    webidlDefineGetterSetter(ctx, media_proto, "crossOrigin", qjs_media_cross_origin_get, qjs_media_cross_origin_set);
    defineMediaStateProp(ctx, media_proto, "paused", 0, jsUndefined());
    defineMediaStateProp(ctx, media_proto, "volume", 1, unsafe { JS_NewCFunction2(ctx, qjs_media_volume_set, "volume", 1, JS_CFUNC_generic, 0) });
    defineMediaStateProp(ctx, media_proto, "muted", 2, unsafe { JS_NewCFunction2(ctx, qjs_media_muted_set, "muted", 1, JS_CFUNC_generic, 0) });
    {
        let dummy: [1]JSValue = [jsUndefined()];
        defineMediaStateProp(ctx, media_proto, "playbackRate", 3, unsafe { JS_NewCFunctionData2(ctx, qjs_media_rate_set, "playbackRate", 1, 0, 0, @ptrCast(&dummy[0])) });
        defineMediaStateProp(ctx, media_proto, "defaultPlaybackRate", 4, unsafe { JS_NewCFunctionData2(ctx, qjs_media_rate_set, "defaultPlaybackRate", 1, 1, 0, @ptrCast(&dummy[0])) });
    }
    defineMediaStateProp(ctx, media_proto, "currentTime", 5, unsafe { JS_NewCFunction2(ctx, qjs_media_current_time_set, "currentTime", 1, JS_CFUNC_generic, 0) });
    defineMediaStateProp(ctx, media_proto, "duration", 6, jsUndefined());
    defineMediaStateProp(ctx, media_proto, "ended", 7, jsUndefined());
    defineMediaStateProp(ctx, media_proto, "seeking", 8, jsUndefined());
    defineMediaStateProp(ctx, media_proto, "readyState", 9, jsUndefined());
    defineMediaStateProp(ctx, media_proto, "networkState", 10, jsUndefined());
    defineMediaStateProp(ctx, media_proto, "preservesPitch", 11, unsafe { JS_NewCFunction2(ctx, qjs_media_preserves_pitch_set, "preservesPitch", 1, JS_CFUNC_generic, 0) });
    webidlDefineGetterSetter(ctx, media_proto, "src", qjs_media_src_get, qjs_media_src_set);
    webidlDefineGetterSetter(ctx, media_proto, "currentSrc", qjs_media_current_src_get, null);
    {
        const err_atom = unsafe { JS_NewAtom(ctx, "error") };
        const err_get = unsafe { JS_NewCFunction2(ctx, qjs_media_error_get, "get error", 0, JS_CFUNC_generic, 0) };
        * = JS_DefinePropertyGetSet(ctx, media_proto, err_atom, err_get, jsUndefined(), JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
        JS_FreeAtom(ctx, err_atom);
        const so_atom = unsafe { JS_NewAtom(ctx, "srcObject") };
        const so_get = unsafe { JS_NewCFunction2(ctx, qjs_media_src_object_get, "get srcObject", 0, JS_CFUNC_generic, 0) };
        const so_set = unsafe { JS_NewCFunction2(ctx, qjs_media_src_object_set, "set srcObject", 1, JS_CFUNC_generic, 0) };
        * = JS_DefinePropertyGetSet(ctx, media_proto, so_atom, so_get, so_set, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
        JS_FreeAtom(ctx, so_atom);
        const buf_atom = unsafe { JS_NewAtom(ctx, "buffered") };
        const buf_get = unsafe { JS_NewCFunction2(ctx, qjs_media_buffered_get, "get buffered", 0, JS_CFUNC_generic, 0) };
        * = JS_DefinePropertyGetSet(ctx, media_proto, buf_atom, buf_get, jsUndefined(), JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
        JS_FreeAtom(ctx, buf_atom);
        const ply_atom = unsafe { JS_NewAtom(ctx, "played") };
        const ply_get = unsafe { JS_NewCFunction2(ctx, qjs_media_played_get, "get played", 0, JS_CFUNC_generic, 0) };
        * = JS_DefinePropertyGetSet(ctx, media_proto, ply_atom, ply_get, jsUndefined(), JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
        JS_FreeAtom(ctx, ply_atom);
        const skb_atom = unsafe { JS_NewAtom(ctx, "seekable") };
        const skb_get = unsafe { JS_NewCFunction2(ctx, qjs_media_seekable_get, "get seekable", 0, JS_CFUNC_generic, 0) };
        * = JS_DefinePropertyGetSet(ctx, media_proto, skb_atom, skb_get, jsUndefined(), JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
        JS_FreeAtom(ctx, skb_atom);
        const ld_atom = unsafe { JS_NewAtom(ctx, "loading") };
        const ld_get = unsafe { JS_NewCFunction2(ctx, qjs_b3_media_loading_get, "get loading", 0, JS_CFUNC_generic, 0) };
        const ld_set = unsafe { JS_NewCFunction2(ctx, qjs_b3_media_loading_set, "set loading", 1, JS_CFUNC_generic, 0) };
        * = JS_DefinePropertyGetSet(ctx, media_proto, ld_atom, ld_get, ld_set, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
        JS_FreeAtom(ctx, ld_atom);
        const at_atom = unsafe { JS_NewAtom(ctx, "audioTracks") };
        const at_get = unsafe { JS_NewCFunction2(ctx, qjs_media_audio_tracks_get, "get audioTracks", 0, JS_CFUNC_generic, 0) };
        * = JS_DefinePropertyGetSet(ctx, media_proto, at_atom, at_get, jsUndefined(), JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
        JS_FreeAtom(ctx, at_atom);
        const vt_atom = unsafe { JS_NewAtom(ctx, "videoTracks") };
        const vt_get = unsafe { JS_NewCFunction2(ctx, qjs_media_video_tracks_get, "get videoTracks", 0, JS_CFUNC_generic, 0) };
        * = JS_DefinePropertyGetSet(ctx, media_proto, vt_atom, vt_get, jsUndefined(), JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
        JS_FreeAtom(ctx, vt_atom);
    }
    defineB3ReflectBoolBranded(ctx, media_proto, "autoplay", 1, B3_BRAND_MEDIA);
    defineB3ReflectBoolBranded(ctx, media_proto, "controls", 2, B3_BRAND_MEDIA);
    defineB3ReflectBoolBranded(ctx, media_proto, "loop", 3, B3_BRAND_MEDIA);
    defineB3ReflectBoolBranded(ctx, media_proto, "defaultMuted", 4, B3_BRAND_MEDIA);
    webidlDefineGetterSetter(ctx, media_proto, "preload", qjs_media_preload_get, qjs_media_preload_set);
    webidlDefineMethod(ctx, media_proto, "play", qjs_media_play, 0);
    webidlDefineMethod(ctx, media_proto, "pause", qjs_media_pause, 0);
    webidlDefineMethod(ctx, media_proto, "load", qjs_media_load, 0);
    webidlDefineMethod(ctx, media_proto, "canPlayType", qjs_media_can_play_type, 1);
    webidlDefineGetterSetter(ctx, media_proto, "textTracks", qjs_media_text_tracks_get, null);
    webidlDefineMethod(ctx, media_proto, "addTextTrack", qjs_media_add_text_track, 1);
    webidlDefineMethod(ctx, media_proto, "fastSeek", qjs_media_fast_seek, 1);
    webidlDefineMethod(ctx, media_proto, "getStartDate", qjs_media_get_start_date, 0);

    // 8. HTMLVideoElement (inherits HTMLMediaElement)
    const video_proto = initBatch3Class(ctx, rt, global_obj, &g_html_video_element_class_id, "HTMLVideoElement", "HTMLVideoElement", media_ctor, media_proto, qjs_html_batch3_illegal_ctor);
    defer JS_FreeValue(ctx, video_proto);
    webidlDefineGetterSetter(ctx, video_proto, "poster", qjs_video_poster_get, qjs_video_poster_set);
    webidlDefineGetterSetter(ctx, video_proto, "videoWidth", qjs_zero_get, null);
    webidlDefineGetterSetter(ctx, video_proto, "videoHeight", qjs_zero_get, null);
    defineB3ReflectBoolBranded(ctx, video_proto, "playsInline", 8, B3_BRAND_VIDEO);
    {
        let dummy: [1]JSValue = [jsUndefined()];
        const w_atom = unsafe { JS_NewAtom(ctx, "width") };
        const wg = unsafe { JS_NewCFunctionData2(ctx, qjs_source_uint_get, "width", 0, B3_BRAND_VIDEO << 8, 0, @ptrCast(&dummy[0])) };
        const ws = unsafe { JS_NewCFunctionData2(ctx, qjs_source_uint_set, "width", 1, B3_BRAND_VIDEO << 8, 0, @ptrCast(&dummy[0])) };
        * = JS_DefinePropertyGetSet(ctx, video_proto, w_atom, wg, ws, JS_PROP_C_W_E);
        JS_FreeAtom(ctx, w_atom);

        const h_atom = unsafe { JS_NewAtom(ctx, "height") };
        const hg = unsafe { JS_NewCFunctionData2(ctx, qjs_source_uint_get, "height", 0, (B3_BRAND_VIDEO << 8) | 1, 0, @ptrCast(&dummy[0])) };
        const hs = unsafe { JS_NewCFunctionData2(ctx, qjs_source_uint_set, "height", 1, (B3_BRAND_VIDEO << 8) | 1, 0, @ptrCast(&dummy[0])) };
        * = JS_DefinePropertyGetSet(ctx, video_proto, h_atom, hg, hs, JS_PROP_C_W_E);
        JS_FreeAtom(ctx, h_atom);
    }

    // 9. HTMLAudioElement (inherits HTMLMediaElement) & Audio constructor
    const audio_proto = initBatch3Class(ctx, rt, global_obj, &g_html_audio_element_class_id, "HTMLAudioElement", "HTMLAudioElement", media_ctor, media_proto, qjs_html_batch3_illegal_ctor);
    defer JS_FreeValue(ctx, audio_proto);

    const audio_ctor = unsafe { JS_NewCFunction2(ctx, qjs_audio_ctor, "Audio", 0, JS_CFUNC_constructor, 0) };
    unsafe { * = JS_DefinePropertyValueStr(ctx, audio_ctor, "prototype", JS_DupValue(ctx, audio_proto), 0); }
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "Audio", JS_DupValue(ctx, audio_ctor), JS_PROP_C_W_E); }
    const gt_aud = unsafe { JS_GetPropertyStr(ctx, global_obj, "globalThis") };
    if (isObjectOrFunction(gt_aud) && !jsObjectIs(ctx, gt_aud, global_obj)) {
        unsafe { * = JS_DefinePropertyValueStr(ctx, gt_aud, "Audio", JS_DupValue(ctx, audio_ctor), JS_PROP_C_W_E); }
    }
    JS_FreeValue(ctx, gt_aud);
    const win_aud = unsafe { JS_GetPropertyStr(ctx, global_obj, "window") };
    if (isObjectOrFunction(win_aud)) {
        unsafe { * = JS_DefinePropertyValueStr(ctx, win_aud, "Audio", audio_ctor, JS_PROP_C_W_E); }
    } else {
        JS_FreeValue(ctx, audio_ctor);
    }
    JS_FreeValue(ctx, win_aud);

    // 10. HTMLTemplateElement
    const tmpl_proto = initBatch3Class(ctx, rt, global_obj, &g_html_template_element_class_id, "HTMLTemplateElement", "HTMLTemplateElement", html_el_ctor, html_el_proto, qjs_html_batch3_elem_ctor);
    defer JS_FreeValue(ctx, tmpl_proto);
    webidlDefineGetterSetter(ctx, tmpl_proto, "content", qjs_template_content_get, null);
    webidlDefineGetterSetter(ctx, tmpl_proto, "innerHTML", qjs_template_inner_html_get, qjs_template_inner_html_set);
    webidlDefineGetterSetter(ctx, tmpl_proto, "shadowRootMode", qjs_template_shadow_root_mode_get, qjs_template_shadow_root_mode_set);
    defineB3ReflectBoolBranded(ctx, tmpl_proto, "shadowRootDelegatesFocus", 5, B3_BRAND_TEMPLATE);
    webidlDefineGetterSetter(ctx, tmpl_proto, "shadowRootSlotAssignment", qjs_template_shadow_root_slot_assignment_get, qjs_template_shadow_root_slot_assignment_set);
    defineB3ReflectBoolBranded(ctx, tmpl_proto, "shadowRootClonable", 6, B3_BRAND_TEMPLATE);
    defineB3ReflectBoolBranded(ctx, tmpl_proto, "shadowRootSerializable", 7, B3_BRAND_TEMPLATE);
    webidlDefineGetterSetter(ctx, tmpl_proto, "shadowRootCustomElementRegistry", qjs_template_shadow_root_custom_element_registry_get, qjs_template_shadow_root_custom_element_registry_set);

    // 11. AudioTrackList & VideoTrackList (inherit EventTarget, non-constructible)
    const et_ctor = unsafe { JS_GetPropertyStr(ctx, global_obj, "EventTarget") };
    defer JS_FreeValue(ctx, et_ctor);
    const et_proto = if (isObjectOrFunction(et_ctor)) unsafe { JS_GetPropertyStr(ctx, et_ctor, "prototype") } else jsUndefined();
    defer JS_FreeValue(ctx, et_proto);

    const atl_proto = initBatch3Class(ctx, rt, global_obj, &g_audio_track_list_class_id, "AudioTrackList", "AudioTrackList", et_ctor, et_proto, qjs_html_batch3_illegal_ctor);
    defer JS_FreeValue(ctx, atl_proto);
    defineTrackListInterfaceProps(ctx, atl_proto, 0);

    const vtl_proto = initBatch3Class(ctx, rt, global_obj, &g_video_track_list_class_id, "VideoTrackList", "VideoTrackList", et_ctor, et_proto, qjs_html_batch3_illegal_ctor);
    defer JS_FreeValue(ctx, vtl_proto);
    defineTrackListInterfaceProps(ctx, vtl_proto, 1);

    // 12. AudioTrack & VideoTrack (non-constructible)
    const at_proto = initBatch3Class(ctx, rt, global_obj, &g_audio_track_class_id, "AudioTrack", "AudioTrack", jsUndefined(), jsUndefined(), qjs_html_batch3_illegal_ctor);
    defer JS_FreeValue(ctx, at_proto);
    defineTrackInterfaceProps(ctx, at_proto, 0);

    const vt_proto = initBatch3Class(ctx, rt, global_obj, &g_video_track_class_id, "VideoTrack", "VideoTrack", jsUndefined(), jsUndefined(), qjs_html_batch3_illegal_ctor);
    defer JS_FreeValue(ctx, vt_proto);
    defineTrackInterfaceProps(ctx, vt_proto, 1);

    // 13. MediaSource (inherits EventTarget, constructible, static isTypeSupported)
    const ms_proto = initBatch3Class(ctx, rt, global_obj, &g_media_source_class_id, "MediaSource", "MediaSource", et_ctor, et_proto, qjs_media_source_ctor);
    defer JS_FreeValue(ctx, ms_proto);
    webidlDefineGetterSetter(ctx, ms_proto, "readyState", qjs_media_source_ready_state_get, null);
    webidlDefineGetterSetter(ctx, ms_proto, "duration", qjs_media_source_duration_get, qjs_media_source_duration_set);
    webidlDefineGetterSetter(ctx, ms_proto, "sourceBuffers", qjs_media_source_source_buffers_get, null);
    webidlDefineGetterSetter(ctx, ms_proto, "activeSourceBuffers", qjs_media_source_active_source_buffers_get, null);
    webidlDefineMethod(ctx, ms_proto, "addSourceBuffer", qjs_media_source_add_source_buffer, 1);
    webidlDefineMethod(ctx, ms_proto, "removeSourceBuffer", qjs_media_source_noop_method, 1);
    webidlDefineMethod(ctx, ms_proto, "endOfStream", qjs_media_source_noop_method, 0);
    webidlDefineMethod(ctx, ms_proto, "setLiveSeekableRange", qjs_media_source_noop_method, 2);
    webidlDefineMethod(ctx, ms_proto, "clearLiveSeekableRange", qjs_media_source_noop_method, 0);
    const ms_ctor = unsafe { JS_GetPropertyStr(ctx, global_obj, "MediaSource") };
    defer JS_FreeValue(ctx, ms_ctor);
    if (isObjectOrFunction(ms_ctor)) {
        webidlDefineMethod(ctx, ms_ctor, "isTypeSupported", qjs_media_source_is_type_supported, 1);
        webidlDefineGetterSetter(ctx, ms_ctor, "canConstructInDedicatedWorker", qjs_media_source_can_construct_in_worker_get, null);
    }
}

@c fn qjs_embed_content_window_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b3RequireLocalBrand(ctx, this_val, "embed")) return webidlThrowTypeError(ctx, "Illegal invocation");
    const cached = unsafe { JS_GetPropertyStr(ctx, this_val, "_contentWindow") };
    if (cached.tag == JS_TAG_OBJECT) return cached;
    JS_FreeValue(ctx, cached);

    const conn_v = unsafe { JS_GetPropertyStr(ctx, this_val, "isConnected") };
    const is_conn = JS_ToBool(ctx, conn_v) > 0;
    JS_FreeValue(ctx, conn_v);
    if (!is_conn) return jsNull();

    const src_v = callGetAttribute(ctx, this_val, "src");
    defer JS_FreeValue(ctx, src_v);
    if (src_v.tag != JS_TAG_STRING) return jsNull();
    let src_len: usize = 0;
    const src_c = JS_ToCStringLen2(ctx, &src_len, src_v, 0);
    if (src_c == null) return jsNull();
    defer JS_FreeCString(ctx, src_c);
    const src_s = std.mem.trim(u8, unsafe { src_c.?[0..src_len] }, " \t\r\n");
    if (src_s.len == 0) return jsNull();

    const type_v = callGetAttribute(ctx, this_val, "type");
    defer JS_FreeValue(ctx, type_v);
    let is_doc_mime = false;
    if (type_v.tag == JS_TAG_STRING) {
        let type_len: usize = 0;
        const type_c = JS_ToCStringLen2(ctx, &type_len, type_v, 0);
        if (type_c != null) {
            defer JS_FreeCString(ctx, type_c);
            const trimmed = std.mem.trim(u8, unsafe { type_c.?[0..type_len] }, " \t\r\n");
            const semi = std.mem.indexOfScalar(u8, trimmed, ';') ?? trimmed.len;
            const mime = std.mem.trim(u8, trimmed[0..semi], " \t\r\n");
            if (mime.len > 0) {
                is_doc_mime = std.ascii.eqlIgnoreCase(mime, "text/html") ||
                    std.ascii.eqlIgnoreCase(mime, "application/xhtml+xml") ||
                    std.ascii.eqlIgnoreCase(mime, "image/svg+xml") ||
                    std.ascii.eqlIgnoreCase(mime, "application/xml") ||
                    std.ascii.eqlIgnoreCase(mime, "text/xml");
                if (!is_doc_mime) return jsNull();
            }
        }
    }
    if (!is_doc_mime) {
        const q_pos = std.mem.indexOfScalar(u8, src_s, '?') ?? src_s.len;
        const h_pos = std.mem.indexOfScalar(u8, src_s[0..q_pos], '#') ?? q_pos;
        const path_s = src_s[0..h_pos];
        if (path_s.len >= 4 && std.ascii.eqlIgnoreCase(path_s[path_s.len - 4 ..], ".svg")) {
            is_doc_mime = true;
        } else if (path_s.len >= 5 && std.ascii.eqlIgnoreCase(path_s[path_s.len - 5 ..], ".html")) {
            is_doc_mime = true;
        } else if (path_s.len >= 4 && std.ascii.eqlIgnoreCase(path_s[path_s.len - 4 ..], ".htm")) {
            is_doc_mime = true;
        } else if (path_s.len >= 6 && std.ascii.eqlIgnoreCase(path_s[path_s.len - 6 ..], ".xhtml")) {
            is_doc_mime = true;
        } else if (path_s.len >= 4 && std.ascii.eqlIgnoreCase(path_s[path_s.len - 4 ..], ".xml")) {
            is_doc_mime = true;
        } else if (src_s.len >= 18 && std.ascii.eqlIgnoreCase(src_s[0..18], "data:image/svg+xml")) {
            is_doc_mime = true;
        } else if (src_s.len >= 14 && std.ascii.eqlIgnoreCase(src_s[0..14], "data:text/html")) {
            is_doc_mime = true;
        } else if (src_s.len >= 26 && std.ascii.eqlIgnoreCase(src_s[0..26], "data:application/xhtml+xml")) {
            is_doc_mime = true;
        } else if (src_s.len >= 20 && std.ascii.eqlIgnoreCase(src_s[0..20], "data:application/xml")) {
            is_doc_mime = true;
        } else if (src_s.len >= 13 && std.ascii.eqlIgnoreCase(src_s[0..13], "data:text/xml")) {
            is_doc_mime = true;
        }
    }
    if (!is_doc_mime) return jsNull();

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const get_fn = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_getOrCreateIframeWindow") };
    defer JS_FreeValue(ctx, get_fn);
    if (!JS_IsFunction(ctx, get_fn)) return jsNull();
    let args: [1]JSValue = [ this_val ];
    const cw = unsafe { JS_Call(ctx, get_fn, g, 1, @ptrCast(&args[0])) };
    if (jsIsException(cw)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return jsNull();
    }
    return cw;
}

fn b3IsCrossDomainDoc(ctx: *JSContext, elem: JSValue, target_doc: JSValue): bool {
    const owner_doc = unsafe { JS_GetPropertyStr(ctx, elem, "ownerDocument") };
    defer JS_FreeValue(ctx, owner_doc);
    if (owner_doc.tag != JS_TAG_OBJECT) return false;
    const od_set_v = unsafe { JS_GetPropertyStr(ctx, owner_doc, "_capsurf_domain_set") };
    const wd_set_v = unsafe { JS_GetPropertyStr(ctx, target_doc, "_capsurf_domain_set") };
    const od_set = JS_ToBool(ctx, od_set_v) > 0;
    const wd_set = JS_ToBool(ctx, wd_set_v) > 0;
    JS_FreeValue(ctx, od_set_v);
    JS_FreeValue(ctx, wd_set_v);
    if (od_set != wd_set) return true;
    if (od_set && wd_set) {
        const od_dv = unsafe { JS_GetPropertyStr(ctx, owner_doc, "_capsurf_domain") };
        defer JS_FreeValue(ctx, od_dv);
        const wd_dv = unsafe { JS_GetPropertyStr(ctx, target_doc, "_capsurf_domain") };
        defer JS_FreeValue(ctx, wd_dv);
        if (od_dv.tag != JS_TAG_STRING || wd_dv.tag != JS_TAG_STRING) return true;
        let od_len: usize = 0;
        let wd_len: usize = 0;
        const od_c = JS_ToCStringLen2(ctx, &od_len, od_dv, 0);
        if (od_c == null) return true;
        defer JS_FreeCString(ctx, od_c);
        const wd_c = JS_ToCStringLen2(ctx, &wd_len, wd_dv, 0);
        if (wd_c == null) return true;
        defer JS_FreeCString(ctx, wd_c);
        if (!std.mem.eql(u8, unsafe { od_c.?[0..od_len] }, unsafe { wd_c.?[0..wd_len] })) return true;
    }
    return false;
}

@c fn qjs_embed_get_svg_document(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b3RequireLocalBrand(ctx, this_val, "embed")) return webidlThrowTypeError(ctx, "Illegal invocation");
    const cached_doc = unsafe { JS_GetPropertyStr(ctx, this_val, "_contentDocument") };
    if (cached_doc.tag == JS_TAG_OBJECT) {
        if (b3IsCrossDomainDoc(ctx, this_val, cached_doc)) {
            JS_FreeValue(ctx, cached_doc);
            return jsNull();
        }
        return cached_doc;
    }
    JS_FreeValue(ctx, cached_doc);
    const cw = qjs_embed_content_window_get(ctx, this_val, argc, argv);
    defer JS_FreeValue(ctx, cw);
    if (cw.tag != JS_TAG_OBJECT) return jsNull();
    const doc = unsafe { JS_GetPropertyStr(ctx, cw, "document") };
    if (jsIsException(doc)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return jsNull();
    }
    if (doc.tag == JS_TAG_OBJECT) {
        if (b3IsCrossDomainDoc(ctx, this_val, doc)) {
            JS_FreeValue(ctx, doc);
            return jsNull();
        }
        return doc;
    }
    JS_FreeValue(ctx, doc);
    return jsNull();
}

@c fn qjs_register_html_classes_batch3(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    const rt: *JSRuntime = unsafe { @ptrFromInt(@intFromPtr(JS_GetRuntime(ctx))) };
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    registerHtmlClassesBatch3Impl(ctx, rt, g);
    return jsUndefined();
}

pub fn registerHtmlClassesBatch3(ctx: *JSContext, global: JSValue) {
    webidlDefineMethod(ctx, global, "__capsurf_register_html_classes_batch3", qjs_register_html_classes_batch3, 0);
    webidlDefineMethod(ctx, global, "__capsurf_trigger_media_load", qjs_capsurf_trigger_media_load, 2);
}
