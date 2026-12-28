// src/js/impl/formdata_filereader_impl.cp
// Native CP implementation for FormData & FileReader (WHATWG XHR / HTML / File API)

import { Base64, standard } from "cap:encoding";
import { OwnedBytes, ManagedVec } from "cap:col";
import {
    JSRuntime,
    JSContext,
    JSClassDef,
    JSGCObjectHeader,
    JSValue,
    JS_TAG_OBJECT,
    JS_TAG_STRING,
    JS_NewClassID,
    JS_NewClass,
    JS_NewObject,
    JS_NewObjectClass,
    JS_NewArray,
    JS_SetClassProto,
    JS_SetPrototype,
    JS_SetConstructor,
    JS_GetGlobalObject,
    JS_GetPropertyStr,
    JS_GetPropertyUint32,
    JS_SetPropertyStr,
    JS_SetPropertyUint32,
    JS_DefinePropertyValue,
    JS_DefinePropertyValueStr,
    JS_FreeAtom,
    JS_ValueToAtom,
    JS_NewCFunction2,
    JS_NewCFunctionData2,
    JS_CFUNC_generic,
    JS_CFUNC_constructor,
    JS_Call,
    JS_CallConstructor,
    JS_NewStringLen,
    JS_NewUint8ArrayCopy,
    JS_ToCStringLen2,
    JS_ToFloat64,
    JS_FreeCString,
    JS_FreeValue,
    JS_FreeValueRT,
    JS_MarkValue,
    JS_DupValue,
    JS_GetOpaque,
    JS_SetOpaque,
    JS_GetArrayBuffer,
    JS_GetException,
    JS_IsFunction,
    JS_PROP_CONFIGURABLE,
    JS_PROP_WRITABLE,
    JS_PROP_C_W_E,
    jsInt,
    jsFloat,
    jsBool,
    jsToBool,
    jsUndefined,
    jsNull,
    jsException,
    jsIsUndefined,
    jsIsNull,
    jsIsException,
} from "../qjs_engine.cp";
import {
    webidlRegisterDescriptor,
    webidlCheckBrand,
    webidlThrowTypeError,
    webidlThrowDOMException,
    webidlRequireArgc,
    webidlDefineMethod,
    webidlDefineGetterSetter,
    webidlDefineToStringTag,
    webidlDefineConstant,
} from "../webidl_runtime.cp";

let g_formdata_class_id: u32 = 0;
let g_formdata_iter_class_id: u32 = 0;
let g_filereader_class_id: u32 = 0;

struct FormDataEntry {
    name: []u8,
    value: JSValue,
}

struct FormDataData {
    entries: ManagedVec<FormDataEntry>,
}

struct FormDataIterData {
    fd_obj: JSValue,
    index: usize,
    kind: u8, // 0 = keys, 1 = values, 2 = entries
}

struct FileReaderData {
    gen: u64,
    ready_state: i32, // 0 = EMPTY, 1 = LOADING, 2 = DONE
    result: JSValue,
    fr_error: JSValue,
    onloadstart: JSValue,
    onprogress: JSValue,
    onload: JSValue,
    onabort: JSValue,
    onerror: JSValue,
    onloadend: JSValue,
}

// ============================================================================
// Shared Helpers
// ============================================================================

fn ffClearPendingException(ctx: *JSContext) {
    const exc = JS_GetException(ctx);
    JS_FreeValue(ctx, exc);
}

fn ffNewJsStr(ctx: *JSContext, s: []const u8): JSValue {
    if (s.len == 0) {
        return unsafe { JS_NewStringLen(ctx, @ptrCast(""), 0) };
    }
    return unsafe { JS_NewStringLen(ctx, @ptrCast(s.ptr), s.len) };
}

fn ffDupSlice(s: []const u8): ([]u8)? {
    const alloc = std.heap.c_allocator;
    if (s.len == 0) {
        let empty: [0]u8 = [];
        return empty[0..0];
    }
    // Owned byte copy stored in QuickJS opaque FormDataEntry / released via ffFreeSlice
    const buf = unsafe { alloc.alloc(u8, s.len) } catch return null;
    @memcpy(buf, s);
    return buf;
}

fn ffFreeSlice(s: []u8) {
    if (s.len > 0) {
        // Matches ffDupSlice / OwnedBytes.toOwnedSlice() allocation
        unsafe { std.heap.c_allocator.free(s); }
    }
}

fn ffGetSymbolIteratorAtom(ctx: *JSContext): u32 {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const sym_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Symbol") };
    defer JS_FreeValue(ctx, sym_ctor);
    if (jsIsUndefined(sym_ctor) || jsIsException(sym_ctor)) return 0;
    const iter_sym = unsafe { JS_GetPropertyStr(ctx, sym_ctor, "iterator") };
    defer JS_FreeValue(ctx, iter_sym);
    if (jsIsUndefined(iter_sym) || jsIsException(iter_sym)) return 0;
    return JS_ValueToAtom(ctx, iter_sym);
}

fn ffIsInstanceOfGlobalCtor(ctx: *JSContext, val: JSValue, ctor_name: [*c]const u8): bool {
    if (val.tag != JS_TAG_OBJECT) return false;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const ctor = unsafe { JS_GetPropertyStr(ctx, global, ctor_name) };
    defer JS_FreeValue(ctx, ctor);
    if (jsIsUndefined(ctor) || jsIsException(ctor)) return false;
    const proto = unsafe { JS_GetPropertyStr(ctx, ctor, "prototype") };
    defer JS_FreeValue(ctx, proto);
    if (jsIsUndefined(proto) || jsIsException(proto)) return false;
    const is_proto = unsafe { JS_GetPropertyStr(ctx, proto, "isPrototypeOf") };
    defer JS_FreeValue(ctx, is_proto);
    if (!JS_IsFunction(ctx, is_proto)) return false;
    let args: [1]JSValue = [val];
    const res = JS_Call(ctx, is_proto, proto, 1, unsafe { @ptrCast(&args) });
    if (jsIsException(res)) {
        ffClearPendingException(ctx);
        return false;
    }
    const ok = jsToBool(ctx, res);
    JS_FreeValue(ctx, res);
    return ok;
}

fn ffHasCesu8Surrogate(s: []const u8): bool {
    let i: usize = 0;
    while (i + 2 < s.len) : (i += 1) {
        if (s[i] == 0xED && s[i + 1] >= 0xA0 && s[i + 1] <= 0xBF && s[i + 2] >= 0x80 && s[i + 2] <= 0xBF) {
            return true;
        }
    }
    return false;
}

fn ffSanitizeUSVSlice(s: []const u8): ([]u8)? {
    if (!ffHasCesu8Surrogate(s)) return ffDupSlice(s);
    const alloc = std.heap.c_allocator;
    let out = OwnedBytes.init(alloc);
    let i: usize = 0;
    while (i < s.len) {
        if (i + 2 < s.len && s[i] == 0xED && s[i + 1] >= 0xA0 && s[i + 1] <= 0xBF && s[i + 2] >= 0x80 && s[i + 2] <= 0xBF) {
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
    return out.toOwnedSlice() catch null;
}

fn ffToUSVSlice(ctx: *JSContext, val: JSValue): ([]u8)? {
    let len: usize = 0;
    const cstr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (cstr == null) return null;
    defer JS_FreeCString(ctx, cstr);
    const slice = unsafe { cstr.?[0..len] };
    return ffSanitizeUSVSlice(slice);
}

fn ffToUSVStringVal(ctx: *JSContext, val: JSValue): JSValue {
    let len: usize = 0;
    const cstr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (cstr == null) return jsException();
    defer JS_FreeCString(ctx, cstr);
    const slice = unsafe { cstr.?[0..len] };
    if (!ffHasCesu8Surrogate(slice)) return ffNewJsStr(ctx, slice);
    const san = ffSanitizeUSVSlice(slice) ?? return jsException();
    defer ffFreeSlice(san);
    return ffNewJsStr(ctx, san);
}

fn ffEqAsciiIgnoreCase(a: []const u8, b: []const u8): bool {
    if (a.len != b.len) return false;
    let i: usize = 0;
    while (i < a.len) : (i += 1) {
        let ca = a[i];
        let cb = b[i];
        if (ca >= 'A' && ca <= 'Z') ca += 32;
        if (cb >= 'A' && cb <= 'Z') cb += 32;
        if (ca != cb) return false;
    }
    return true;
}

fn ffGetPropUSVSlice(ctx: *JSContext, obj: JSValue, prop: [*c]const u8): ([]u8)? {
    const v = unsafe { JS_GetPropertyStr(ctx, obj, prop) };
    if (jsIsException(v)) {
        ffClearPendingException(ctx);
        return ffDupSlice("");
    }
    defer JS_FreeValue(ctx, v);
    if (jsIsUndefined(v) || jsIsNull(v)) {
        return ffDupSlice("");
    }
    return ffToUSVSlice(ctx, v);
}

// ============================================================================
// FormData Implementation
// ============================================================================

@c fn qjs_formdata_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_formdata_class_id)) {
        const data = unsafe { @as(*FormDataData, @ptrCast(ptr)) };
        for (entry of data.entries.items) {
            ffFreeSlice(entry.name);
            JS_FreeValueRT(rt, entry.value);
        }
        data.entries.deinit();
        // QuickJS opaque FormDataData destroyed in GC finalizer
        unsafe { std.heap.c_allocator.destroy(data); }
    }
}

@c fn qjs_formdata_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(*JSRuntime, *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_formdata_class_id)) {
        const data = unsafe { @as(*FormDataData, @ptrCast(ptr)) };
        for (entry of data.entries.items) {
            JS_MarkValue(rt, entry.value, mark_func);
        }
    }
}

fn fdNormalizeValue(ctx: *JSContext, value: JSValue, has_filename: bool, filename_val: JSValue, out_val: *JSValue!): bool {
    const is_file = ffIsInstanceOfGlobalCtor(ctx, value, "File");
    const is_blob = is_file || ffIsInstanceOfGlobalCtor(ctx, value, "Blob");
    if (is_file) {
        if (!has_filename || jsIsUndefined(filename_val)) {
            unsafe { out_val.* = JS_DupValue(ctx, value); }
            return true;
        }
        const global = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, global);
        const file_ctor = unsafe { JS_GetPropertyStr(ctx, global, "File") };
        defer JS_FreeValue(ctx, file_ctor);
        if (!JS_IsFunction(ctx, file_ctor)) {
            unsafe { out_val.* = JS_DupValue(ctx, value); }
            return true;
        }

        const parts = JS_NewArray(ctx);
        if (jsIsException(parts)) return false;
        * = JS_SetPropertyUint32(ctx, parts, 0, JS_DupValue(ctx, value));

        const fname = ffToUSVStringVal(ctx, filename_val);
        if (jsIsException(fname)) {
            JS_FreeValue(ctx, parts);
            return false;
        }
        const opts = JS_NewObject(ctx);
        const btype = unsafe { JS_GetPropertyStr(ctx, value, "type") };
        * = unsafe { JS_SetPropertyStr(ctx, opts, "type", btype) };
        const lmod = unsafe { JS_GetPropertyStr(ctx, value, "lastModified") };
        * = unsafe { JS_SetPropertyStr(ctx, opts, "lastModified", lmod) };

        let args: [3]JSValue = [parts, fname, opts];
        const res = unsafe { JS_CallConstructor(ctx, file_ctor, 3, @ptrCast(&args)) };
        JS_FreeValue(ctx, parts);
        JS_FreeValue(ctx, fname);
        JS_FreeValue(ctx, opts);
        if (jsIsException(res)) return false;
        unsafe { out_val.* = res; }
        return true;
    }
    if (is_blob) {
        const global = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, global);
        const file_ctor = unsafe { JS_GetPropertyStr(ctx, global, "File") };
        defer JS_FreeValue(ctx, file_ctor);
        if (!JS_IsFunction(ctx, file_ctor)) {
            unsafe { out_val.* = JS_DupValue(ctx, value); }
            return true;
        }

        const parts = JS_NewArray(ctx);
        if (jsIsException(parts)) return false;
        * = JS_SetPropertyUint32(ctx, parts, 0, JS_DupValue(ctx, value));

        let fname = jsUndefined();
        if (has_filename && !jsIsUndefined(filename_val)) {
            fname = ffToUSVStringVal(ctx, filename_val);
            if (jsIsException(fname)) {
                JS_FreeValue(ctx, parts);
                return false;
            }
        } else {
            fname = ffNewJsStr(ctx, "blob");
        }
        const opts = JS_NewObject(ctx);
        const btype = unsafe { JS_GetPropertyStr(ctx, value, "type") };
        * = unsafe { JS_SetPropertyStr(ctx, opts, "type", btype) };

        let args: [3]JSValue = [parts, fname, opts];
        const res = unsafe { JS_CallConstructor(ctx, file_ctor, 3, @ptrCast(&args)) };
        JS_FreeValue(ctx, parts);
        JS_FreeValue(ctx, fname);
        JS_FreeValue(ctx, opts);
        if (jsIsException(res)) return false;
        unsafe { out_val.* = res; }
        return true;
    }
    const res = ffToUSVStringVal(ctx, value);
    if (jsIsException(res)) return false;
    unsafe { out_val.* = res; }
    return true;
}

fn fdAppendRaw(ctx: *JSContext, data: *FormDataData, name_val: JSValue, value_val: JSValue, has_filename: bool, filename_val: JSValue): bool {
    const name_slice = ffToUSVSlice(ctx, name_val) ?? return false;
    let norm_val = jsUndefined();
    if (!fdNormalizeValue(ctx, value_val, has_filename, filename_val, &norm_val)) {
        ffFreeSlice(name_slice);
        return false;
    }
    const entry = FormDataEntry{
        name: name_slice,
        value: norm_val,
    };
    data.entries.push(entry) catch {
        ffFreeSlice(name_slice);
        JS_FreeValue(ctx, norm_val);
        return false;
    };
    return true;
}

fn fdAppendSlice(ctx: *JSContext, data: *FormDataData, name: []const u8, value_val: JSValue): bool {
    const name_slice = ffDupSlice(name) ?? return false;
    let norm_val = jsUndefined();
    if (!fdNormalizeValue(ctx, value_val, false, jsUndefined(), &norm_val)) {
        ffFreeSlice(name_slice);
        return false;
    }
    const entry = FormDataEntry{
        name: name_slice,
        value: norm_val,
    };
    data.entries.push(entry) catch {
        ffFreeSlice(name_slice);
        JS_FreeValue(ctx, norm_val);
        return false;
    };
    return true;
}

fn fdAppendStrPair(ctx: *JSContext, data: *FormDataData, name: []const u8, val: []const u8): bool {
    const v = ffNewJsStr(ctx, val);
    if (jsIsException(v)) return false;
    defer JS_FreeValue(ctx, v);
    return fdAppendSlice(ctx, data, name, v);
}

fn fdIsControlDisabled(ctx: *JSContext, el: JSValue): bool {
    if (el.tag != JS_TAG_OBJECT) return false;
    const nt = unsafe { JS_GetPropertyStr(ctx, el, "nodeType") };
    defer JS_FreeValue(ctx, nt);
    let nt_f: f64 = 0.0;
    if (JS_ToFloat64(ctx, &nt_f, nt) != 0 || nt_f != 1.0) return false;

    const dis = unsafe { JS_GetPropertyStr(ctx, el, "disabled") };
    const is_dis = jsToBool(ctx, dis);
    JS_FreeValue(ctx, dis);
    if (is_dis) return true;

    const has_attr_fn = unsafe { JS_GetPropertyStr(ctx, el, "hasAttribute") };
    if (JS_IsFunction(ctx, has_attr_fn)) {
        const attr_name = ffNewJsStr(ctx, "disabled");
        let args: [1]JSValue = [attr_name];
        const ha_res = unsafe { JS_Call(ctx, has_attr_fn, el, 1, @ptrCast(&args)) };
        JS_FreeValue(ctx, attr_name);
        if (!jsIsException(ha_res)) {
            const has_d = jsToBool(ctx, ha_res);
            JS_FreeValue(ctx, ha_res);
            if (has_d) {
                JS_FreeValue(ctx, has_attr_fn);
                return true;
            }
        } else {
            ffClearPendingException(ctx);
        }
    }
    JS_FreeValue(ctx, has_attr_fn);

    let cur = JS_DupValue(ctx, el);
    let parent = unsafe { JS_GetPropertyStr(ctx, el, "parentElement") };
    if (jsIsNull(parent) || jsIsUndefined(parent)) {
        JS_FreeValue(ctx, parent);
        parent = unsafe { JS_GetPropertyStr(ctx, el, "parentNode") };
    }
    while (parent.tag == JS_TAG_OBJECT) {
        const pnt = unsafe { JS_GetPropertyStr(ctx, parent, "nodeType") };
        let pnt_f: f64 = 0.0;
        const ok_pnt = JS_ToFloat64(ctx, &pnt_f, pnt) == 0 && pnt_f == 1.0;
        JS_FreeValue(ctx, pnt);
        if (!ok_pnt) break;

        if (ptag := ffGetPropUSVSlice(ctx, parent, "tagName")) {
            defer ffFreeSlice(ptag);
            if (ffEqAsciiIgnoreCase(ptag, "fieldset")) {
                const pdis = unsafe { JS_GetPropertyStr(ctx, parent, "disabled") };
                let p_disabled = jsToBool(ctx, pdis);
                JS_FreeValue(ctx, pdis);
                if (!p_disabled) {
                    const pha = unsafe { JS_GetPropertyStr(ctx, parent, "hasAttribute") };
                    if (JS_IsFunction(ctx, pha)) {
                        const an = ffNewJsStr(ctx, "disabled");
                        let args2: [1]JSValue = [an];
                        const hr = unsafe { JS_Call(ctx, pha, parent, 1, @ptrCast(&args2)) };
                        JS_FreeValue(ctx, an);
                        if (!jsIsException(hr)) {
                            p_disabled = jsToBool(ctx, hr);
                            JS_FreeValue(ctx, hr);
                        } else {
                            ffClearPendingException(ctx);
                        }
                    }
                    JS_FreeValue(ctx, pha);
                }
                if (p_disabled) {
                    let first_legend = jsNull();
                    let ch = unsafe { JS_GetPropertyStr(ctx, parent, "firstChild") };
                    while (ch.tag == JS_TAG_OBJECT) {
                        const cnt = unsafe { JS_GetPropertyStr(ctx, ch, "nodeType") };
                        let cnt_f: f64 = 0.0;
                        const is_elem = JS_ToFloat64(ctx, &cnt_f, cnt) == 0 && cnt_f == 1.0;
                        JS_FreeValue(ctx, cnt);
                        if (is_elem) {
                            if (ctag := ffGetPropUSVSlice(ctx, ch, "tagName")) {
                                const is_leg = ffEqAsciiIgnoreCase(ctag, "legend");
                                ffFreeSlice(ctag);
                                if (is_leg) {
                                    first_legend = JS_DupValue(ctx, ch);
                                    break;
                                }
                            }
                        }
                        const nxt = unsafe { JS_GetPropertyStr(ctx, ch, "nextSibling") };
                        JS_FreeValue(ctx, ch);
                        ch = nxt;
                    }
                    JS_FreeValue(ctx, ch);
                    const cur_is_leg = !jsIsNull(first_legend) && unsafe { cur.u.uint64 == first_legend.u.uint64 && cur.tag == first_legend.tag };
                    JS_FreeValue(ctx, first_legend);
                    if (!cur_is_leg) {
                        JS_FreeValue(ctx, cur);
                        JS_FreeValue(ctx, parent);
                        return true;
                    }
                }
            }
        }
        JS_FreeValue(ctx, cur);
        cur = parent;
        parent = unsafe { JS_GetPropertyStr(ctx, cur, "parentElement") };
        if (jsIsNull(parent) || jsIsUndefined(parent)) {
            JS_FreeValue(ctx, parent);
            parent = unsafe { JS_GetPropertyStr(ctx, cur, "parentNode") };
        }
    }
    JS_FreeValue(ctx, cur);
    JS_FreeValue(ctx, parent);
    return false;
}

fn fdSameJsObj(a: JSValue, b: JSValue): bool {
    if (a.tag != JS_TAG_OBJECT || b.tag != JS_TAG_OBJECT) return false;
    return unsafe { a.u.uint64 == b.u.uint64 && a.tag == b.tag };
}

fn fdGetAttrUSVSlice(ctx: *JSContext, el: JSValue, attr_name: []const u8): ([]u8)? {
    const get_attr = unsafe { JS_GetPropertyStr(ctx, el, "getAttribute") };
    if (JS_IsFunction(ctx, get_attr)) {
        const aname = ffNewJsStr(ctx, attr_name);
        let args: [1]JSValue = [aname];
        const res = unsafe { JS_Call(ctx, get_attr, el, 1, @ptrCast(&args)) };
        JS_FreeValue(ctx, aname);
        JS_FreeValue(ctx, get_attr);
        if (jsIsException(res)) {
            ffClearPendingException(ctx);
            return null;
        }
        defer JS_FreeValue(ctx, res);
        if (jsIsNull(res) || jsIsUndefined(res)) return null;
        return ffToUSVSlice(ctx, res);
    }
    JS_FreeValue(ctx, get_attr);
    return null;
}

fn fdAppendDirnameIfPresent(ctx: *JSContext, global: JSValue, data: *FormDataData, el: JSValue) {
    if (dname := fdGetAttrUSVSlice(ctx, el, "dirname")) {
        defer ffFreeSlice(dname);
        if (dname.len == 0) return;

        let is_rtl = false;
        const dir_fn = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_getNodeDirectionality") };
        if (JS_IsFunction(ctx, dir_fn)) {
            let args: [1]JSValue = [el];
            const dres = unsafe { JS_Call(ctx, dir_fn, global, 1, @ptrCast(&args)) };
            if (!jsIsException(dres)) {
                if (dslice := ffToUSVSlice(ctx, dres)) {
                    is_rtl = ffEqAsciiIgnoreCase(dslice, "rtl");
                    ffFreeSlice(dslice);
                }
                JS_FreeValue(ctx, dres);
            } else {
                ffClearPendingException(ctx);
            }
        }
        JS_FreeValue(ctx, dir_fn);

        const dir_val: []const u8 = if (is_rtl) "rtl" else "ltr";
        * = fdAppendStrPair(ctx, data, dname, dir_val);
    }
}

fn fdPopulateFromForm(ctx: *JSContext, fd_obj: JSValue, data: *FormDataData, form: JSValue, submitter: JSValue): bool {
    * = fd_obj;
    const tag_slice = ffGetPropUSVSlice(ctx, form, "tagName") ?? return true;
    defer ffFreeSlice(tag_slice);
    if (!ffEqAsciiIgnoreCase(tag_slice, "FORM")) return true;

    const constructing = unsafe { JS_GetPropertyStr(ctx, form, "_constructingEntryList") };
    const is_constructing = jsToBool(ctx, constructing);
    JS_FreeValue(ctx, constructing);
    if (is_constructing) {
        * = webidlThrowDOMException(ctx, "Failed to construct 'FormData': The form is already constructing an entry list.", "InvalidStateError");
        return false;
    }

    let has_submitter = false;
    if (submitter.tag == JS_TAG_OBJECT && !fdIsControlDisabled(ctx, submitter)) {
        const sname = ffGetPropUSVSlice(ctx, submitter, "name") ?? ffDupSlice("").?;
        defer ffFreeSlice(sname);
        const stype = ffGetPropUSVSlice(ctx, submitter, "type") ?? ffDupSlice("").?;
        defer ffFreeSlice(stype);
        if (sname.len > 0 || ffEqAsciiIgnoreCase(stype, "image")) {
            has_submitter = true;
        }
    }

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    let controls = jsUndefined();
    let collect_fn = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_collectFormControls") };
    if (!JS_IsFunction(ctx, collect_fn)) {
        JS_FreeValue(ctx, collect_fn);
        collect_fn = unsafe { JS_GetPropertyStr(ctx, global, "collectFormControls") };
    }
    if (JS_IsFunction(ctx, collect_fn)) {
        let args: [1]JSValue = [form];
        controls = unsafe { JS_Call(ctx, collect_fn, global, 1, @ptrCast(&args)) };
        if (jsIsException(controls)) {
            ffClearPendingException(ctx);
            controls = jsUndefined();
        }
    }
    JS_FreeValue(ctx, collect_fn);
    if (jsIsUndefined(controls) || jsIsNull(controls)) {
        controls = unsafe { JS_GetPropertyStr(ctx, form, "elements") };
    }
    defer JS_FreeValue(ctx, controls);

    let submitter_appended = false;
    if (controls.tag == JS_TAG_OBJECT) {
        const len_val = unsafe { JS_GetPropertyStr(ctx, controls, "length") };
        let len_f: f64 = 0.0;
        const has_len = JS_ToFloat64(ctx, &len_f, len_val) == 0 && len_f >= 0.0;
        JS_FreeValue(ctx, len_val);
        if (has_len) {
            const clen = @as(u32, @intFromFloat(len_f));
            let i: u32 = 0;
            while (i < clen) : (i += 1) {
                const c = JS_GetPropertyUint32(ctx, controls, i);
                defer JS_FreeValue(ctx, c);
                if (c.tag != JS_TAG_OBJECT) continue;

                const ctag = ffGetPropUSVSlice(ctx, c, "tagName") ?? continue;
                defer ffFreeSlice(ctag);
                if (ffEqAsciiIgnoreCase(ctag, "fieldset") || ffEqAsciiIgnoreCase(ctag, "output") || ffEqAsciiIgnoreCase(ctag, "object")) continue;

                // Check if inside <datalist>
                let in_datalist = false;
                let anc = unsafe { JS_GetPropertyStr(ctx, c, "parentNode") };
                while (anc.tag == JS_TAG_OBJECT) {
                    const ant = unsafe { JS_GetPropertyStr(ctx, anc, "nodeType") };
                    let ant_f: f64 = 0.0;
                    const is_el = JS_ToFloat64(ctx, &ant_f, ant) == 0 && ant_f == 1.0;
                    JS_FreeValue(ctx, ant);
                    if (is_el) {
                        if (atag := ffGetPropUSVSlice(ctx, anc, "tagName")) {
                            const is_dl = ffEqAsciiIgnoreCase(atag, "datalist");
                            ffFreeSlice(atag);
                            if (is_dl) {
                                in_datalist = true;
                                break;
                            }
                        }
                    }
                    const nxt = unsafe { JS_GetPropertyStr(ctx, anc, "parentNode") };
                    JS_FreeValue(ctx, anc);
                    anc = nxt;
                }
                JS_FreeValue(ctx, anc);
                if (in_datalist) continue;

                if (fdIsControlDisabled(ctx, c)) continue;

                const ctype = ffGetPropUSVSlice(ctx, c, "type") ?? ffDupSlice("").?;
                defer ffFreeSlice(ctype);
                const cname_prop = ffGetPropUSVSlice(ctx, c, "name");
                let cname = cname_prop ?? ffDupSlice("").?;
                if (cname.len == 0 && std.mem.indexOfScalar(u8, ctag, '-') != null) {
                    const ga = unsafe { JS_GetPropertyStr(ctx, c, "getAttribute") };
                    if (JS_IsFunction(ctx, ga)) {
                        const nk = ffNewJsStr(ctx, "name");
                        let gargs: [1]JSValue = [nk];
                        const nv = unsafe { JS_Call(ctx, ga, c, 1, @ptrCast(&gargs[0])) };
                        JS_FreeValue(ctx, nk);
                        if (!jsIsException(nv) && !jsIsNull(nv) && !jsIsUndefined(nv)) {
                            if (an := ffToUSVSlice(ctx, nv)) {
                                ffFreeSlice(cname);
                                cname = an;
                            }
                        } else if (jsIsException(nv)) {
                            ffClearPendingException(ctx);
                        }
                        JS_FreeValue(ctx, nv);
                    }
                    JS_FreeValue(ctx, ga);
                }
                defer ffFreeSlice(cname);

                const is_sub = has_submitter && fdSameJsObj(c, submitter);
                if (cname.len == 0 && !(ffEqAsciiIgnoreCase(ctype, "image") && is_sub)) continue;

                if (ffEqAsciiIgnoreCase(ctag, "button") || ffEqAsciiIgnoreCase(ctype, "submit") || ffEqAsciiIgnoreCase(ctype, "reset") || ffEqAsciiIgnoreCase(ctype, "button") || ffEqAsciiIgnoreCase(ctype, "image")) {
                    if (is_sub) {
                        if (ffEqAsciiIgnoreCase(ctype, "image")) {
                            const alloc = std.heap.c_allocator;
                            if (cname.len > 0) {
                                let px = OwnedBytes.init(alloc);
                                if ((px.appendSlice(cname) catch null) != null) {
                                    * = px.appendSlice(".x") catch {};
                                    * = fdAppendStrPair(ctx, data, px.asSlice(), "0");
                                    px.truncate(cname.len + 1);
                                    * = px.appendByte('y') catch {};
                                    * = fdAppendStrPair(ctx, data, px.asSlice(), "0");
                                }
                            } else {
                                * = fdAppendStrPair(ctx, data, "x", "0");
                                * = fdAppendStrPair(ctx, data, "y", "0");
                            }
                        } else {
                            const cval = unsafe { JS_GetPropertyStr(ctx, c, "value") };
                            if (jsIsUndefined(cval)) {
                                * = fdAppendStrPair(ctx, data, cname, "");
                            } else {
                                * = fdAppendSlice(ctx, data, cname, cval);
                            }
                            JS_FreeValue(ctx, cval);
                        }
                        submitter_appended = true;
                    }
                    continue;
                }

                if (ffEqAsciiIgnoreCase(ctype, "checkbox") || ffEqAsciiIgnoreCase(ctype, "radio")) {
                    const chk = unsafe { JS_GetPropertyStr(ctx, c, "checked") };
                    const is_chk = jsToBool(ctx, chk);
                    JS_FreeValue(ctx, chk);
                    if (!is_chk) continue;
                }

                if (ffEqAsciiIgnoreCase(ctag, "select")) {
                    const opts = unsafe { JS_GetPropertyStr(ctx, c, "options") };
                    if (opts.tag == JS_TAG_OBJECT) {
                        const olen_v = unsafe { JS_GetPropertyStr(ctx, opts, "length") };
                        let olen_f: f64 = 0.0;
                        if (JS_ToFloat64(ctx, &olen_f, olen_v) == 0 && olen_f > 0.0) {
                            const olen = @as(u32, @intFromFloat(olen_f));
                            let j: u32 = 0;
                            while (j < olen) : (j += 1) {
                                const opt = JS_GetPropertyUint32(ctx, opts, j);
                                const osel = unsafe { JS_GetPropertyStr(ctx, opt, "selected") };
                                const odis = unsafe { JS_GetPropertyStr(ctx, opt, "disabled") };
                                const keep = jsToBool(ctx, osel) && !jsToBool(ctx, odis);
                                JS_FreeValue(ctx, osel);
                                JS_FreeValue(ctx, odis);
                                if (keep) {
                                    const oval = unsafe { JS_GetPropertyStr(ctx, opt, "value") };
                                    * = fdAppendSlice(ctx, data, cname, oval);
                                    JS_FreeValue(ctx, oval);
                                }
                                JS_FreeValue(ctx, opt);
                            }
                        }
                        JS_FreeValue(ctx, olen_v);
                    }
                    JS_FreeValue(ctx, opts);
                } else if (ffEqAsciiIgnoreCase(ctag, "input") && ffEqAsciiIgnoreCase(ctype, "file")) {
                    const files = unsafe { JS_GetPropertyStr(ctx, c, "files") };
                    let appended_files = false;
                    if (files.tag == JS_TAG_OBJECT) {
                        const flen_v = unsafe { JS_GetPropertyStr(ctx, files, "length") };
                        let flen_f: f64 = 0.0;
                        if (JS_ToFloat64(ctx, &flen_f, flen_v) == 0 && flen_f > 0.0) {
                            const flen = @as(u32, @intFromFloat(flen_f));
                            let j: u32 = 0;
                            while (j < flen) : (j += 1) {
                                const fitem = JS_GetPropertyUint32(ctx, files, j);
                                * = fdAppendSlice(ctx, data, cname, fitem);
                                JS_FreeValue(ctx, fitem);
                            }
                            appended_files = true;
                        }
                        JS_FreeValue(ctx, flen_v);
                    }
                    JS_FreeValue(ctx, files);
                    if (!appended_files) {
                        const file_ctor = unsafe { JS_GetPropertyStr(ctx, global, "File") };
                        if (JS_IsFunction(ctx, file_ctor)) {
                            const parts = JS_NewArray(ctx);
                            const empty_name = ffNewJsStr(ctx, "");
                            const fopts = JS_NewObject(ctx);
                            * = unsafe { JS_SetPropertyStr(ctx, fopts, "type", ffNewJsStr(ctx, "application/octet-stream")) };
                            let fargs: [3]JSValue = [parts, empty_name, fopts];
                            const empty_file = unsafe { JS_CallConstructor(ctx, file_ctor, 3, @ptrCast(&fargs)) };
                            JS_FreeValue(ctx, parts);
                            JS_FreeValue(ctx, empty_name);
                            JS_FreeValue(ctx, fopts);
                            if (!jsIsException(empty_file)) {
                                * = fdAppendSlice(ctx, data, cname, empty_file);
                                JS_FreeValue(ctx, empty_file);
                            } else {
                                ffClearPendingException(ctx);
                            }
                        }
                        JS_FreeValue(ctx, file_ctor);
                    }
                } else {
                    if (cname.len > 0) {
                        if (ffEqAsciiIgnoreCase(ctag, "input") && ffEqAsciiIgnoreCase(ctype, "hidden") && std.mem.eql(u8, cname, "_charset_")) {
                            const cs = unsafe { JS_GetPropertyStr(ctx, form, "_capsurfSubmitCharset") };
                            if (jsIsUndefined(cs) || jsIsNull(cs) || !jsToBool(ctx, cs)) {
                                * = fdAppendStrPair(ctx, data, cname, "UTF-8");
                            } else {
                                * = fdAppendSlice(ctx, data, cname, cs);
                            }
                            JS_FreeValue(ctx, cs);
                        } else {
                            if (std.mem.indexOfScalar(u8, ctag, '-') != null) {
                                const fv = unsafe { JS_GetPropertyStr(ctx, c, "_capsurf_form_value") };
                                if (!jsIsNull(fv) && !jsIsUndefined(fv)) {
                                    * = fdAppendSlice(ctx, data, cname, fv);
                                }
                                JS_FreeValue(ctx, fv);
                            } else {
                                const cval = unsafe { JS_GetPropertyStr(ctx, c, "value") };
                                * = fdAppendSlice(ctx, data, cname, cval);
                                JS_FreeValue(ctx, cval);
                            }
                        }
                        if (ffEqAsciiIgnoreCase(ctag, "input") || ffEqAsciiIgnoreCase(ctag, "textarea")) {
                            fdAppendDirnameIfPresent(ctx, global, data, c);
                        }
                    }
                }
            }
        }
    }

    if (!submitter_appended && has_submitter) {
        const sname = ffGetPropUSVSlice(ctx, submitter, "name") ?? ffDupSlice("").?;
        defer ffFreeSlice(sname);
        const stype = ffGetPropUSVSlice(ctx, submitter, "type") ?? ffDupSlice("").?;
        defer ffFreeSlice(stype);
        if (ffEqAsciiIgnoreCase(stype, "image")) {
            const alloc = std.heap.c_allocator;
            if (sname.len > 0) {
                let px = OwnedBytes.init(alloc);
                if ((px.appendSlice(sname) catch null) != null) {
                    * = px.appendSlice(".x") catch {};
                    * = fdAppendStrPair(ctx, data, px.asSlice(), "0");
                    px.truncate(sname.len + 1);
                    * = px.appendByte('y') catch {};
                    * = fdAppendStrPair(ctx, data, px.asSlice(), "0");
                }
            } else {
                * = fdAppendStrPair(ctx, data, "x", "0");
                * = fdAppendStrPair(ctx, data, "y", "0");
            }
        } else {
            const sval = unsafe { JS_GetPropertyStr(ctx, submitter, "value") };
            if (jsIsUndefined(sval)) {
                * = fdAppendStrPair(ctx, data, sname, "");
            } else {
                * = fdAppendSlice(ctx, data, sname, sval);
            }
            JS_FreeValue(ctx, sval);
        }
    }

    // Dispatch "formdata" event per WHATWG HTML spec
    * = unsafe { JS_SetPropertyStr(ctx, form, "_constructingEntryList", jsBool(true)) };
    const fd_ctor = unsafe { JS_GetPropertyStr(ctx, global, "FormData") };
    if (JS_IsFunction(ctx, fd_ctor)) {
        let no_args: [0]JSValue = [];
        const event_fd = unsafe { JS_CallConstructor(ctx, fd_ctor, 0, @ptrCast(&no_args)) };
        if (!jsIsException(event_fd)) {
            if (eptr := JS_GetOpaque(event_fd, g_formdata_class_id)) {
                const edata = unsafe { @as(*FormDataData, @ptrCast(eptr)) };
                for (entry of data.entries.items) {
                    if (ncopy := ffDupSlice(entry.name)) {
                        edata.entries.push(FormDataEntry{
                            name: ncopy,
                            value: JS_DupValue(ctx, entry.value),
                        }) catch {
                            ffFreeSlice(ncopy);
                        };
                    }
                }
                const fde_ctor = unsafe { JS_GetPropertyStr(ctx, global, "FormDataEvent") };
                let evt = jsUndefined();
                if (JS_IsFunction(ctx, fde_ctor)) {
                    const etype = ffNewJsStr(ctx, "formdata");
                    const einit = JS_NewObject(ctx);
                    * = unsafe { JS_SetPropertyStr(ctx, einit, "bubbles", jsBool(true)) };
                    * = unsafe { JS_SetPropertyStr(ctx, einit, "cancelable", jsBool(false)) };
                    * = unsafe { JS_SetPropertyStr(ctx, einit, "formData", JS_DupValue(ctx, event_fd)) };
                    let eargs: [2]JSValue = [etype, einit];
                    evt = unsafe { JS_CallConstructor(ctx, fde_ctor, 2, @ptrCast(&eargs)) };
                    JS_FreeValue(ctx, etype);
                    JS_FreeValue(ctx, einit);
                    if (jsIsException(evt)) {
                        ffClearPendingException(ctx);
                        evt = jsUndefined();
                    }
                }
                JS_FreeValue(ctx, fde_ctor);
                if (!jsIsUndefined(evt)) {
                    const disp = unsafe { JS_GetPropertyStr(ctx, form, "dispatchEvent") };
                    if (JS_IsFunction(ctx, disp)) {
                        let dargs: [1]JSValue = [evt];
                        const dres = unsafe { JS_Call(ctx, disp, form, 1, @ptrCast(&dargs)) };
                        if (jsIsException(dres)) ffClearPendingException(ctx) else JS_FreeValue(ctx, dres);
                    }
                    JS_FreeValue(ctx, disp);
                    JS_FreeValue(ctx, evt);
                }
                // Copy back entries from event_fd
                for (old_entry of data.entries.items) {
                    ffFreeSlice(old_entry.name);
                    JS_FreeValue(ctx, old_entry.value);
                }
                data.entries.clearRetainingCapacity();
                for (new_entry of edata.entries.items) {
                    if (ncopy := ffDupSlice(new_entry.name)) {
                        data.entries.push(FormDataEntry{
                            name: ncopy,
                            value: JS_DupValue(ctx, new_entry.value),
                        }) catch {
                            ffFreeSlice(ncopy);
                        };
                    }
                }
            }
            JS_FreeValue(ctx, event_fd);
        } else {
            ffClearPendingException(ctx);
        }
    }
    JS_FreeValue(ctx, fd_ctor);
    * = unsafe { JS_SetPropertyStr(ctx, form, "_constructingEntryList", jsBool(false)) };
    return true;
}

@c fn qjs_formdata_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'FormData': Please use the 'new' operator.");
    }
    const alloc = std.heap.c_allocator;
    // QuickJS opaque FormDataData allocated for GC finalizer lifetime
    let data = unsafe { alloc.create(FormDataData) } catch return jsException();
    data.* = FormDataData{
        entries: ManagedVec<FormDataEntry>.init(alloc),
    };

    const proto = unsafe { JS_GetPropertyStr(ctx, new_target, "prototype") };
    const obj = JS_NewObjectClass(ctx, g_formdata_class_id);
    if (jsIsException(obj)) {
        JS_FreeValue(ctx, proto);
        unsafe { alloc.destroy(data); }
        return obj;
    }
    if (proto.tag == JS_TAG_OBJECT) {
        * = JS_SetPrototype(ctx, obj, proto);
    }
    JS_FreeValue(ctx, proto);
    unsafe { JS_SetOpaque(obj, @ptrCast(data)); }

    if (argc >= 1) {
        const form = unsafe { argv[0] };
        if (form.tag == JS_TAG_OBJECT) {
            let submitter = jsUndefined();
            if (argc >= 2) submitter = unsafe { argv[1] };
            if (!fdPopulateFromForm(ctx, obj, data, form, submitter)) {
                JS_FreeValue(ctx, obj);
                return jsException();
            }
        }
    }
    return obj;
}

@c fn qjs_formdata_append(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_formdata_class_id) ?? return jsException();
    if (!webidlRequireArgc(ctx, argc, 2, "FormData", "append")) return jsException();
    const data = unsafe { @as(*FormDataData, @ptrCast(ptr)) };
    const name_val = unsafe { argv[0] };
    const val_arg = unsafe { argv[1] };
    if (argc >= 3) {
        const is_blob = ffIsInstanceOfGlobalCtor(ctx, val_arg, "Blob");
        if (!is_blob) {
            return webidlThrowTypeError(ctx, "Failed to execute 'append' on 'FormData': parameter 2 is not of type 'Blob'.");
        }
        const fn_arg = unsafe { argv[2] };
        if (!fdAppendRaw(ctx, data, name_val, val_arg, true, fn_arg)) return jsException();
    } else {
        if (!fdAppendRaw(ctx, data, name_val, val_arg, false, jsUndefined())) return jsException();
    }
    return jsUndefined();
}

@c fn qjs_formdata_delete(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_formdata_class_id) ?? return jsException();
    if (!webidlRequireArgc(ctx, argc, 1, "FormData", "delete")) return jsException();
    const data = unsafe { @as(*FormDataData, @ptrCast(ptr)) };
    const n = ffToUSVSlice(ctx, unsafe { argv[0] }) ?? return jsException();
    defer ffFreeSlice(n);

    let write_idx: usize = 0;
    let i: usize = 0;
    while (i < data.entries.items.len) : (i += 1) {
        if (std.mem.eql(u8, data.entries.items[i].name, n)) {
            ffFreeSlice(data.entries.items[i].name);
            JS_FreeValue(ctx, data.entries.items[i].value);
        } else {
            data.entries.items[write_idx] = data.entries.items[i];
            write_idx += 1;
        }
    }
    data.entries.truncate(write_idx);
    return jsUndefined();
}

@c fn qjs_formdata_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_formdata_class_id) ?? return jsException();
    if (!webidlRequireArgc(ctx, argc, 1, "FormData", "get")) return jsException();
    const data = unsafe { @as(*FormDataData, @ptrCast(ptr)) };
    const n = ffToUSVSlice(ctx, unsafe { argv[0] }) ?? return jsException();
    defer ffFreeSlice(n);

    for (entry of data.entries.items) {
        if (std.mem.eql(u8, entry.name, n)) {
            return JS_DupValue(ctx, entry.value);
        }
    }
    return jsNull();
}

@c fn qjs_formdata_get_all(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_formdata_class_id) ?? return jsException();
    if (!webidlRequireArgc(ctx, argc, 1, "FormData", "getAll")) return jsException();
    const data = unsafe { @as(*FormDataData, @ptrCast(ptr)) };
    const n = ffToUSVSlice(ctx, unsafe { argv[0] }) ?? return jsException();
    defer ffFreeSlice(n);

    const arr = JS_NewArray(ctx);
    if (jsIsException(arr)) return arr;
    let idx: u32 = 0;
    for (entry of data.entries.items) {
        if (std.mem.eql(u8, entry.name, n)) {
            * = JS_SetPropertyUint32(ctx, arr, idx, JS_DupValue(ctx, entry.value));
            idx += 1;
        }
    }
    return arr;
}

@c fn qjs_formdata_has(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_formdata_class_id) ?? return jsException();
    if (!webidlRequireArgc(ctx, argc, 1, "FormData", "has")) return jsException();
    const data = unsafe { @as(*FormDataData, @ptrCast(ptr)) };
    const n = ffToUSVSlice(ctx, unsafe { argv[0] }) ?? return jsException();
    defer ffFreeSlice(n);

    for (entry of data.entries.items) {
        if (std.mem.eql(u8, entry.name, n)) {
            return jsBool(true);
        }
    }
    return jsBool(false);
}

@c fn qjs_formdata_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_formdata_class_id) ?? return jsException();
    if (!webidlRequireArgc(ctx, argc, 2, "FormData", "set")) return jsException();
    const data = unsafe { @as(*FormDataData, @ptrCast(ptr)) };
    const name_arg = unsafe { argv[0] };
    const val_arg = unsafe { argv[1] };

    let has_filename = false;
    let fn_arg = jsUndefined();
    if (argc >= 3) {
        const is_blob = ffIsInstanceOfGlobalCtor(ctx, val_arg, "Blob");
        if (!is_blob) {
            return webidlThrowTypeError(ctx, "Failed to execute 'set' on 'FormData': parameter 2 is not of type 'Blob'.");
        }
        has_filename = true;
        fn_arg = unsafe { argv[2] };
    }

    const n = ffToUSVSlice(ctx, name_arg) ?? return jsException();
    let norm_val = jsUndefined();
    if (!fdNormalizeValue(ctx, val_arg, has_filename, fn_arg, &norm_val)) {
        ffFreeSlice(n);
        return jsException();
    }

    let first_idx: usize? = null;
    let write_idx: usize = 0;
    let i: usize = 0;
    while (i < data.entries.items.len) : (i += 1) {
        if (std.mem.eql(u8, data.entries.items[i].name, n)) {
            if (first_idx == null) {
                first_idx = write_idx;
                data.entries.items[write_idx] = data.entries.items[i];
                write_idx += 1;
            } else {
                ffFreeSlice(data.entries.items[i].name);
                JS_FreeValue(ctx, data.entries.items[i].value);
            }
        } else {
            data.entries.items[write_idx] = data.entries.items[i];
            write_idx += 1;
        }
    }
    data.entries.truncate(write_idx);

    if (idx := first_idx) {
        JS_FreeValue(ctx, data.entries.items[idx].value);
        data.entries.items[idx].value = norm_val;
        ffFreeSlice(n);
    } else {
        data.entries.push(FormDataEntry{
            name: n,
            value: norm_val,
        }) catch {
            ffFreeSlice(n);
            JS_FreeValue(ctx, norm_val);
            return jsException();
        };
    }
    return jsUndefined();
}

@c fn qjs_formdata_for_each(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_formdata_class_id) ?? return jsException();
    if (!webidlRequireArgc(ctx, argc, 1, "FormData", "forEach")) return jsException();
    const cb = unsafe { argv[0] };
    if (!JS_IsFunction(ctx, cb)) {
        return webidlThrowTypeError(ctx, "Failed to execute 'forEach' on 'FormData': parameter 1 is not of type 'Function'.");
    }
    const this_arg = if (argc >= 2) unsafe { argv[1] } else jsUndefined();
    const data = unsafe { @as(*FormDataData, @ptrCast(ptr)) };

    let i: usize = 0;
    while (i < data.entries.items.len) : (i += 1) {
        const entry = data.entries.items[i];
        const key_val = ffNewJsStr(ctx, entry.name);
        let args: [3]JSValue = [entry.value, key_val, this_val];
        const res = unsafe { JS_Call(ctx, cb, this_arg, 3, @ptrCast(&args)) };
        JS_FreeValue(ctx, key_val);
        if (jsIsException(res)) return jsException();
        JS_FreeValue(ctx, res);
    }
    return jsUndefined();
}

// FormData Iterator
@c fn qjs_formdata_iter_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_formdata_iter_class_id)) {
        const iter = unsafe { @as(*FormDataIterData, @ptrCast(ptr)) };
        JS_FreeValueRT(rt, iter.fd_obj);
        // QuickJS opaque FormDataIterData destroyed in GC finalizer
        unsafe { std.heap.c_allocator.destroy(iter); }
    }
}

@c fn qjs_formdata_iter_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(*JSRuntime, *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_formdata_iter_class_id)) {
        const iter = unsafe { @as(*FormDataIterData, @ptrCast(ptr)) };
        JS_MarkValue(rt, iter.fd_obj, mark_func);
    }
}

@c fn qjs_formdata_iter_next(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_formdata_iter_class_id) ?? return jsException();
    const iter = unsafe { @as(*FormDataIterData, @ptrCast(ptr)) };
    const res = JS_NewObject(ctx);
    if (jsIsException(res)) return res;

    if (fd_ptr := JS_GetOpaque(iter.fd_obj, g_formdata_class_id)) {
        const data = unsafe { @as(*FormDataData, @ptrCast(fd_ptr)) };
        if (iter.index < data.entries.items.len) {
            const entry = data.entries.items[iter.index];
            iter.index += 1;
            let val = jsUndefined();
            if (iter.kind == 0) {
                val = ffNewJsStr(ctx, entry.name);
            } else if (iter.kind == 1) {
                val = JS_DupValue(ctx, entry.value);
            } else {
                const pair = JS_NewArray(ctx);
                * = JS_SetPropertyUint32(ctx, pair, 0, ffNewJsStr(ctx, entry.name));
                * = JS_SetPropertyUint32(ctx, pair, 1, JS_DupValue(ctx, entry.value));
                val = pair;
            }
            * = unsafe { JS_SetPropertyStr(ctx, res, "value", val) };
            * = unsafe { JS_SetPropertyStr(ctx, res, "done", jsBool(false)) };
            return res;
        }
    }
    * = unsafe { JS_SetPropertyStr(ctx, res, "value", jsUndefined()) };
    * = unsafe { JS_SetPropertyStr(ctx, res, "done", jsBool(true)) };
    return res;
}

@c fn qjs_formdata_iter_self(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = ctx; * = argc; * = argv;
    return JS_DupValue(ctx, this_val);
}

fn makeFormDataIterator(ctx: *JSContext, this_val: JSValue, kind: u8): JSValue {
    * = webidlCheckBrand(ctx, this_val, g_formdata_class_id) ?? return jsException();
    const alloc = std.heap.c_allocator;
    // QuickJS opaque FormDataIterData allocated for GC finalizer lifetime
    let iter = unsafe { alloc.create(FormDataIterData) } catch return jsException();
    iter.* = FormDataIterData{
        fd_obj: JS_DupValue(ctx, this_val),
        index: 0,
        kind: kind,
    };
    const obj = JS_NewObjectClass(ctx, g_formdata_iter_class_id);
    if (jsIsException(obj)) {
        JS_FreeValue(ctx, iter.fd_obj);
        unsafe { alloc.destroy(iter); }
        return obj;
    }
    unsafe { JS_SetOpaque(obj, @ptrCast(iter)); }
    return obj;
}

@c fn qjs_formdata_keys(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    return makeFormDataIterator(ctx, this_val, 0);
}

@c fn qjs_formdata_values(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    return makeFormDataIterator(ctx, this_val, 1);
}

@c fn qjs_formdata_entries(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    return makeFormDataIterator(ctx, this_val, 2);
}

// ============================================================================
// FileReader Implementation
// ============================================================================

@c fn qjs_filereader_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_filereader_class_id)) {
        const data = unsafe { @as(*FileReaderData, @ptrCast(ptr)) };
        JS_FreeValueRT(rt, data.result);
        JS_FreeValueRT(rt, data.fr_error);
        JS_FreeValueRT(rt, data.onloadstart);
        JS_FreeValueRT(rt, data.onprogress);
        JS_FreeValueRT(rt, data.onload);
        JS_FreeValueRT(rt, data.onabort);
        JS_FreeValueRT(rt, data.onerror);
        JS_FreeValueRT(rt, data.onloadend);
        // QuickJS opaque FileReaderData destroyed in GC finalizer
        unsafe { std.heap.c_allocator.destroy(data); }
    }
}

@c fn qjs_filereader_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(*JSRuntime, *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_filereader_class_id)) {
        const data = unsafe { @as(*FileReaderData, @ptrCast(ptr)) };
        JS_MarkValue(rt, data.result, mark_func);
        JS_MarkValue(rt, data.fr_error, mark_func);
        JS_MarkValue(rt, data.onloadstart, mark_func);
        JS_MarkValue(rt, data.onprogress, mark_func);
        JS_MarkValue(rt, data.onload, mark_func);
        JS_MarkValue(rt, data.onabort, mark_func);
        JS_MarkValue(rt, data.onerror, mark_func);
        JS_MarkValue(rt, data.onloadend, mark_func);
    }
}

@c fn qjs_filereader_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'FileReader': Please use the 'new' operator.");
    }
    const alloc = std.heap.c_allocator;
    // QuickJS opaque FileReaderData allocated for GC finalizer lifetime
    let data = unsafe { alloc.create(FileReaderData) } catch return jsException();
    data.* = FileReaderData{
        gen: 0,
        ready_state: 0,
        result: jsNull(),
        fr_error: jsNull(),
        onloadstart: jsNull(),
        onprogress: jsNull(),
        onload: jsNull(),
        onabort: jsNull(),
        onerror: jsNull(),
        onloadend: jsNull(),
    };

    const proto = unsafe { JS_GetPropertyStr(ctx, new_target, "prototype") };
    const obj = JS_NewObjectClass(ctx, g_filereader_class_id);
    if (jsIsException(obj)) {
        JS_FreeValue(ctx, proto);
        unsafe { alloc.destroy(data); }
        return obj;
    }
    if (proto.tag == JS_TAG_OBJECT) {
        * = JS_SetPrototype(ctx, obj, proto);
    }
    JS_FreeValue(ctx, proto);
    unsafe { JS_SetOpaque(obj, @ptrCast(data)); }
    return obj;
}

fn frFireEvent(ctx: *JSContext, target: JSValue, evt_type: []const u8, has_progress: bool, loaded: usize, total: usize) {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    let evt = jsUndefined();
    const evt_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Event") };
    if (JS_IsFunction(ctx, evt_ctor)) {
        const tval = ffNewJsStr(ctx, evt_type);
        const einit = JS_NewObject(ctx);
        * = unsafe { JS_SetPropertyStr(ctx, einit, "bubbles", jsBool(false)) };
        * = unsafe { JS_SetPropertyStr(ctx, einit, "cancelable", jsBool(false)) };
        let args: [2]JSValue = [tval, einit];
        evt = unsafe { JS_CallConstructor(ctx, evt_ctor, 2, @ptrCast(&args)) };
        JS_FreeValue(ctx, tval);
        JS_FreeValue(ctx, einit);
        if (jsIsException(evt)) {
            ffClearPendingException(ctx);
            evt = jsUndefined();
        }
    }
    JS_FreeValue(ctx, evt_ctor);

    if (jsIsUndefined(evt)) {
        evt = JS_NewObject(ctx);
        * = unsafe { JS_SetPropertyStr(ctx, evt, "type", ffNewJsStr(ctx, evt_type)) };
        * = unsafe { JS_SetPropertyStr(ctx, evt, "bubbles", jsBool(false)) };
        * = unsafe { JS_SetPropertyStr(ctx, evt, "cancelable", jsBool(false)) };
    }
    defer JS_FreeValue(ctx, evt);

    if (has_progress) {
        * = unsafe { JS_SetPropertyStr(ctx, evt, "lengthComputable", jsBool(true)) };
        * = unsafe { JS_SetPropertyStr(ctx, evt, "loaded", jsFloat(@as(f64, @floatFromInt(loaded)))) };
        * = unsafe { JS_SetPropertyStr(ctx, evt, "total", jsFloat(@as(f64, @floatFromInt(total)))) };
    }

    // Call on<type> handler stored on FileReaderData
    if (ptr := JS_GetOpaque(target, g_filereader_class_id)) {
        const data = unsafe { @as(*FileReaderData, @ptrCast(ptr)) };
        let handler = jsNull();
        if (std.mem.eql(u8, evt_type, "loadstart")) handler = data.onloadstart
        else if (std.mem.eql(u8, evt_type, "progress")) handler = data.onprogress
        else if (std.mem.eql(u8, evt_type, "load")) handler = data.onload
        else if (std.mem.eql(u8, evt_type, "abort")) handler = data.onabort
        else if (std.mem.eql(u8, evt_type, "error")) handler = data.onerror
        else if (std.mem.eql(u8, evt_type, "loadend")) handler = data.onloadend;

        if (JS_IsFunction(ctx, handler)) {
            let hargs: [1]JSValue = [evt];
            const hres = unsafe { JS_Call(ctx, handler, target, 1, @ptrCast(&hargs)) };
            if (jsIsException(hres)) ffClearPendingException(ctx) else JS_FreeValue(ctx, hres);
        }
    }

    const disp = unsafe { JS_GetPropertyStr(ctx, target, "dispatchEvent") };
    if (JS_IsFunction(ctx, disp)) {
        let dargs: [1]JSValue = [evt];
        const dres = unsafe { JS_Call(ctx, disp, target, 1, @ptrCast(&dargs)) };
        if (jsIsException(dres)) ffClearPendingException(ctx) else JS_FreeValue(ctx, dres);
    }
    JS_FreeValue(ctx, disp);
}

fn frScheduleMicrotask(ctx: *JSContext, cb: JSValue) {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const qm = unsafe { JS_GetPropertyStr(ctx, global, "queueMicrotask") };
    if (JS_IsFunction(ctx, qm)) {
        let args: [1]JSValue = [cb];
        const res = unsafe { JS_Call(ctx, qm, global, 1, @ptrCast(&args)) };
        if (jsIsException(res)) ffClearPendingException(ctx) else JS_FreeValue(ctx, res);
        JS_FreeValue(ctx, qm);
        return;
    }
    JS_FreeValue(ctx, qm);

    const prom_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Promise") };
    defer JS_FreeValue(ctx, prom_ctor);
    if (JS_IsFunction(ctx, prom_ctor)) {
        const res_fn = unsafe { JS_GetPropertyStr(ctx, prom_ctor, "resolve") };
        defer JS_FreeValue(ctx, res_fn);
        if (JS_IsFunction(ctx, res_fn)) {
            let no_args: [0]JSValue = [];
            const p = unsafe { JS_Call(ctx, res_fn, prom_ctor, 0, @ptrCast(&no_args)) };
            if (!jsIsException(p)) {
                const then_fn = unsafe { JS_GetPropertyStr(ctx, p, "then") };
                if (JS_IsFunction(ctx, then_fn)) {
                    let targs: [1]JSValue = [cb];
                    const tres = unsafe { JS_Call(ctx, then_fn, p, 1, @ptrCast(&targs)) };
                    if (jsIsException(tres)) ffClearPendingException(ctx) else JS_FreeValue(ctx, tres);
                }
                JS_FreeValue(ctx, then_fn);
                JS_FreeValue(ctx, p);
            } else {
                ffClearPendingException(ctx);
            }
        }
    }
}

fn frScheduleSetTimeoutZero(ctx: *JSContext, cb: JSValue) {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const st = unsafe { JS_GetPropertyStr(ctx, global, "setTimeout") };
    defer JS_FreeValue(ctx, st);
    if (JS_IsFunction(ctx, st)) {
        let args: [2]JSValue = [cb, jsInt(0)];
        const res = unsafe { JS_Call(ctx, st, global, 2, @ptrCast(&args)) };
        if (jsIsException(res)) ffClearPendingException(ctx) else JS_FreeValue(ctx, res);
    } else {
        frScheduleMicrotask(ctx, cb);
    }
}

@c fn qjs_fr_later_step1_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = argc; * = argv; * = magic;
    const inner_cb = unsafe { func_data[0] };
    frScheduleSetTimeoutZero(ctx, inner_cb);
    return jsUndefined();
}

fn frScheduleLater(ctx: *JSContext, inner_cb: JSValue) {
    let fdata: [1]JSValue = [inner_cb];
    const step1 = unsafe { JS_NewCFunctionData2(ctx, qjs_fr_later_step1_cb, "laterStep1", 0, 0, 1, @ptrCast(&fdata)) };
    frScheduleSetTimeoutZero(ctx, step1);
    JS_FreeValue(ctx, step1);
}

fn frCheckGen(ctx: *JSContext, fr_obj: JSValue, gen_val: JSValue): (*FileReaderData!)? {
    const ptr = JS_GetOpaque(fr_obj, g_filereader_class_id) ?? return null;
    const data = unsafe { @as(*FileReaderData, @ptrCast(ptr)) };
    let expected_f: f64 = 0.0;
    if (JS_ToFloat64(ctx, &expected_f, gen_val) != 0) return null;
    if (data.gen != @as(u64, @intFromFloat(expected_f))) return null;
    return data;
}

@c fn qjs_fr_loadend_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = argc; * = argv; * = magic;
    const fr_obj = unsafe { func_data[0] };
    const gen_val = unsafe { func_data[1] };
    if (frCheckGen(ctx, fr_obj, gen_val) == null) return jsUndefined();
    frFireEvent(ctx, fr_obj, "loadend", false, 0, 0);
    return jsUndefined();
}

fn frScheduleLoadendLater(ctx: *JSContext, fr_obj: JSValue, gen_val: JSValue) {
    let fdata: [2]JSValue = [fr_obj, gen_val];
    const cb = unsafe { JS_NewCFunctionData2(ctx, qjs_fr_loadend_cb, "loadendCb", 0, 0, 2, @ptrCast(&fdata)) };
    frScheduleLater(ctx, cb);
    JS_FreeValue(ctx, cb);
}

@c fn qjs_fr_error_microtask_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = argc; * = argv; * = magic;
    const fr_obj = unsafe { func_data[0] };
    const gen_val = unsafe { func_data[1] };
    if (frCheckGen(ctx, fr_obj, gen_val) == null) return jsUndefined();
    frFireEvent(ctx, fr_obj, "error", false, 0, 0);
    frScheduleLoadendLater(ctx, fr_obj, gen_val);
    return jsUndefined();
}

@c fn qjs_fr_loadstart_microtask_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = argc; * = argv; * = magic;
    const fr_obj = unsafe { func_data[0] };
    const gen_val = unsafe { func_data[1] };
    if (frCheckGen(ctx, fr_obj, gen_val) == null) return jsUndefined();
    frFireEvent(ctx, fr_obj, "loadstart", false, 0, 0);
    return jsUndefined();
}

@c fn qjs_fr_load_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = argc; * = argv; * = magic;
    const fr_obj = unsafe { func_data[0] };
    const gen_val = unsafe { func_data[1] };
    const result_val = unsafe { func_data[2] };
    const data = frCheckGen(ctx, fr_obj, gen_val) ?? return jsUndefined();

    JS_FreeValue(ctx, data.result);
    data.result = JS_DupValue(ctx, result_val);
    data.ready_state = 2;
    frFireEvent(ctx, fr_obj, "load", false, 0, 0);
    frScheduleLoadendLater(ctx, fr_obj, gen_val);
    return jsUndefined();
}

fn frTryTextDecoder(ctx: *JSContext, enc_val: JSValue): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const td_ctor = unsafe { JS_GetPropertyStr(ctx, global, "TextDecoder") };
    defer JS_FreeValue(ctx, td_ctor);
    if (!JS_IsFunction(ctx, td_ctor)) return jsUndefined();
    let args: [1]JSValue = [enc_val];
    const td = unsafe { JS_CallConstructor(ctx, td_ctor, 1, @ptrCast(&args)) };
    if (jsIsException(td)) {
        ffClearPendingException(ctx);
        return jsUndefined();
    }
    return td;
}

fn frExtractCharsetFromMime(mime: []const u8): ([]const u8)? {
    let i: usize = 0;
    while (i < mime.len) : (i += 1) {
        if (mime[i] == ';') {
            let j = i + 1;
            while (j < mime.len && (mime[j] == ' ' || mime[j] == '\t')) : (j += 1) {}
            if (j + 7 <= mime.len && ffEqAsciiIgnoreCase(mime[j..j + 7], "charset")) {
                j += 7;
                while (j < mime.len && (mime[j] == ' ' || mime[j] == '\t')) : (j += 1) {}
                if (j < mime.len && mime[j] == '=') {
                    j += 1;
                    while (j < mime.len && (mime[j] == ' ' || mime[j] == '\t')) : (j += 1) {}
                    if (j < mime.len && mime[j] == '"') {
                        j += 1;
                        let end = j;
                        while (end < mime.len && mime[end] != '"') : (end += 1) {}
                        return mime[j..end];
                    } else {
                        let end = j;
                        while (end < mime.len && mime[end] != ';' && mime[end] != ' ' && mime[end] != '\t') : (end += 1) {}
                        if (end > j) return mime[j..end];
                    }
                }
            }
        }
    }
    return null;
}

fn frDecodeTextBytes(ctx: *JSContext, bytes: []const u8, blob: JSValue, encoding_arg: JSValue): JSValue {
    let td = jsUndefined();
    if (!jsIsUndefined(encoding_arg) && !jsIsNull(encoding_arg)) {
        const enc_str = ffToUSVStringVal(ctx, encoding_arg);
        if (!jsIsException(enc_str)) {
            let elen: usize = 0;
            const eptr = JS_ToCStringLen2(ctx, &elen, enc_str, 0);
            if (eptr != null) JS_FreeCString(ctx, eptr);
            if (elen > 0) {
                td = frTryTextDecoder(ctx, enc_str);
            }
            JS_FreeValue(ctx, enc_str);
        } else {
            ffClearPendingException(ctx);
        }
    }

    if (jsIsUndefined(td)) {
        if (btype := ffGetPropUSVSlice(ctx, blob, "type")) {
            defer ffFreeSlice(btype);
            if (cs := frExtractCharsetFromMime(btype)) {
                const cs_val = ffNewJsStr(ctx, cs);
                td = frTryTextDecoder(ctx, cs_val);
                JS_FreeValue(ctx, cs_val);
            }
        }
    }

    if (jsIsUndefined(td)) {
        let bom_enc: []const u8 = "utf-8";
        if (bytes.len >= 3 && bytes[0] == 0xef && bytes[1] == 0xbb && bytes[2] == 0xbf) {
            bom_enc = "utf-8";
        } else if (bytes.len >= 2 && bytes[0] == 0xfe && bytes[1] == 0xff) {
            bom_enc = "utf-16be";
        } else if (bytes.len >= 2 && bytes[0] == 0xff && bytes[1] == 0xfe) {
            bom_enc = "utf-16le";
        }
        const bval = ffNewJsStr(ctx, bom_enc);
        td = frTryTextDecoder(ctx, bval);
        JS_FreeValue(ctx, bval);
    }

    if (jsIsUndefined(td)) return ffNewJsStr(ctx, "");
    defer JS_FreeValue(ctx, td);

    const dec_fn = unsafe { JS_GetPropertyStr(ctx, td, "decode") };
    defer JS_FreeValue(ctx, dec_fn);
    if (!JS_IsFunction(ctx, dec_fn)) return ffNewJsStr(ctx, "");

    const u8_arr = if (bytes.len > 0) unsafe { JS_NewUint8ArrayCopy(ctx, @ptrCast(bytes.ptr), bytes.len) } else unsafe { JS_NewUint8ArrayCopy(ctx, @ptrCast(""), 0) };
    if (jsIsException(u8_arr)) {
        ffClearPendingException(ctx);
        return ffNewJsStr(ctx, "");
    }
    defer JS_FreeValue(ctx, u8_arr);

    let dargs: [1]JSValue = [u8_arr];
    const out = unsafe { JS_Call(ctx, dec_fn, td, 1, @ptrCast(&dargs)) };
    if (jsIsException(out)) {
        ffClearPendingException(ctx);
        return ffNewJsStr(ctx, "");
    }
    return out;
}

fn frEncodeBinaryString(ctx: *JSContext, bytes: []const u8): JSValue {
    if (bytes.len == 0) return ffNewJsStr(ctx, "");
    const alloc = std.heap.c_allocator;
    let out = OwnedBytes.init(alloc);
    out.reserve(bytes.len * 2) catch return jsException();
    for (b of bytes) {
        if (b < 0x80) {
            out.appendByte(b) catch return jsException();
        } else {
            out.appendByte(0xC0 | (b >> 6)) catch return jsException();
            out.appendByte(0x80 | (b & 0x3F)) catch return jsException();
        }
    }
    return ffNewJsStr(ctx, out.asSlice());
}

fn frEncodeDataURL(ctx: *JSContext, bytes: []const u8, blob: JSValue): JSValue {
    let media_type: []u8 = ffDupSlice("application/octet-stream") orelse return jsException();
    if (btype := ffGetPropUSVSlice(ctx, blob, "type")) {
        if (btype.len > 0) {
            ffFreeSlice(media_type);
            media_type = btype;
        } else {
            ffFreeSlice(btype);
        }
    }
    defer ffFreeSlice(media_type);

    const b64_len = Base64.encodeLen(bytes.len);
    const prefix = "data:";
    const mid = ";base64,";
    const total_len = prefix.len + media_type.len + mid.len + b64_len;
    const alloc = std.heap.c_allocator;
    let out = OwnedBytes.init(alloc);
    out.reserve(total_len) catch return jsException();
    out.len = total_len;
    out.items = out.buf[0..total_len];
    let dst = out.asMutSlice();

    let pos: usize = 0;
    @memcpy(dst[pos..pos + prefix.len], prefix);
    pos += prefix.len;
    @memcpy(dst[pos..pos + media_type.len], media_type);
    pos += media_type.len;
    @memcpy(dst[pos..pos + mid.len], mid);
    pos += mid.len;
    if (bytes.len > 0) {
        const enc_written = standard.Encoder.encode(dst[pos..pos + b64_len], bytes);
        pos += enc_written;
    }
    return ffNewJsStr(ctx, dst[0..pos]);
}

@c fn qjs_fr_progress_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = argc; * = argv; * = magic;
    const fr_obj = unsafe { func_data[0] };
    const gen_val = unsafe { func_data[1] };
    const total_val = unsafe { func_data[2] };
    const result_val = unsafe { func_data[3] };
    if (frCheckGen(ctx, fr_obj, gen_val) == null) return jsUndefined();

    let total_f: f64 = 0.0;
    * = JS_ToFloat64(ctx, &total_f, total_val);
    const total_len = @as(usize, @intFromFloat(total_f));
    frFireEvent(ctx, fr_obj, "progress", true, total_len, total_len);

    if (frCheckGen(ctx, fr_obj, gen_val) == null) return jsUndefined();

    let ldata: [3]JSValue = [fr_obj, gen_val, result_val];
    const load_cb = unsafe { JS_NewCFunctionData2(ctx, qjs_fr_load_cb, "loadCb", 0, 0, 3, @ptrCast(&ldata)) };
    frScheduleSetTimeoutZero(ctx, load_cb);
    JS_FreeValue(ctx, load_cb);
    return jsUndefined();
}

@c fn qjs_fr_then_fulfilled_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    const fr_obj = unsafe { func_data[0] };
    const gen_val = unsafe { func_data[1] };
    const read_type = magic;
    const encoding_arg = unsafe { func_data[2] };
    const blob = unsafe { func_data[3] };
    if (frCheckGen(ctx, fr_obj, gen_val) == null) return jsUndefined();

    const buffer = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    let buf_len: usize = 0;
    const buf_ptr = JS_GetArrayBuffer(ctx, &buf_len, buffer);
    let empty_buf: [0]u8 = [];
    const bytes: []const u8 = if (buf_ptr != null && buf_len > 0) unsafe { buf_ptr.?[0..buf_len] } else empty_buf[0..0];

    let result = jsUndefined();
    if (read_type == 0) {
        result = JS_DupValue(ctx, buffer);
    } else if (read_type == 1) {
        result = frDecodeTextBytes(ctx, bytes, blob, encoding_arg);
    } else if (read_type == 2) {
        result = frEncodeBinaryString(ctx, bytes);
    } else {
        result = frEncodeDataURL(ctx, bytes, blob);
    }
    if (jsIsException(result)) {
        ffClearPendingException(ctx);
        result = jsNull();
    }
    defer JS_FreeValue(ctx, result);

    if (bytes.len > 0) {
        let pdata: [4]JSValue = [fr_obj, gen_val, jsFloat(@as(f64, @floatFromInt(bytes.len))), result];
        const prog_cb = unsafe { JS_NewCFunctionData2(ctx, qjs_fr_progress_cb, "progressCb", 0, 0, 4, @ptrCast(&pdata)) };
        frScheduleSetTimeoutZero(ctx, prog_cb);
        JS_FreeValue(ctx, prog_cb);
    } else {
        let ldata: [3]JSValue = [fr_obj, gen_val, result];
        const load_cb = unsafe { JS_NewCFunctionData2(ctx, qjs_fr_load_cb, "loadCb", 0, 0, 3, @ptrCast(&ldata)) };
        frScheduleLater(ctx, load_cb);
        JS_FreeValue(ctx, load_cb);
    }
    return jsUndefined();
}

@c fn qjs_fr_then_rejected_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = magic;
    const fr_obj = unsafe { func_data[0] };
    const gen_val = unsafe { func_data[1] };
    const data = frCheckGen(ctx, fr_obj, gen_val) ?? return jsUndefined();

    const err_arg = if (argc >= 1) unsafe { argv[0] } else jsNull();
    JS_FreeValue(ctx, data.fr_error);
    data.fr_error = JS_DupValue(ctx, err_arg);
    data.ready_state = 2;
    frFireEvent(ctx, fr_obj, "error", false, 0, 0);
    frScheduleLoadendLater(ctx, fr_obj, gen_val);
    return jsUndefined();
}

fn frStartRead(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, read_type: i32): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_filereader_class_id) ?? return jsException();
    const data = unsafe { @as(*FileReaderData, @ptrCast(ptr)) };
    if (data.ready_state == 1) {
        return webidlThrowDOMException(ctx, "Failed to execute read on 'FileReader': The object is already busy reading Blobs.", "InvalidStateError");
    }

    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to execute read on 'FileReader': 1 argument required, but only 0 present.");
    }

    const blob = unsafe { argv[0] };
    const encoding_arg = if (argc >= 2) unsafe { argv[1] } else jsUndefined();

    let is_valid_blob = false;
    let ab_fn = jsUndefined();
    if (blob.tag == JS_TAG_OBJECT) {
        ab_fn = unsafe { JS_GetPropertyStr(ctx, blob, "arrayBuffer") };
        if (JS_IsFunction(ctx, ab_fn)) {
            is_valid_blob = true;
        }
    }

    if (!is_valid_blob) {
        JS_FreeValue(ctx, ab_fn);
        return webidlThrowTypeError(ctx, "Failed to execute read on 'FileReader': parameter 1 is not of type 'Blob'.");
    }
    defer JS_FreeValue(ctx, ab_fn);

    data.gen += 1;
    const gen_val = jsFloat(@as(f64, @floatFromInt(data.gen)));

    data.ready_state = 1;
    JS_FreeValue(ctx, data.result);
    data.result = jsNull();
    JS_FreeValue(ctx, data.fr_error);
    data.fr_error = jsNull();

    let ls_data: [2]JSValue = [this_val, gen_val];
    const ls_cb = unsafe { JS_NewCFunctionData2(ctx, qjs_fr_loadstart_microtask_cb, "loadstartCb", 0, 0, 2, @ptrCast(&ls_data)) };
    frScheduleMicrotask(ctx, ls_cb);
    JS_FreeValue(ctx, ls_cb);

    let no_args: [0]JSValue = [];
    const ab_promise = unsafe { JS_Call(ctx, ab_fn, blob, 0, @ptrCast(&no_args)) };
    if (jsIsException(ab_promise)) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, data.fr_error);
        data.fr_error = exc;
        data.ready_state = 2;
        let edata: [2]JSValue = [this_val, gen_val];
        const err_cb = unsafe { JS_NewCFunctionData2(ctx, qjs_fr_error_microtask_cb, "errCb", 0, 0, 2, @ptrCast(&edata)) };
        frScheduleMicrotask(ctx, err_cb);
        JS_FreeValue(ctx, err_cb);
        return jsUndefined();
    }
    defer JS_FreeValue(ctx, ab_promise);

    const then_fn = unsafe { JS_GetPropertyStr(ctx, ab_promise, "then") };
    defer JS_FreeValue(ctx, then_fn);
    if (JS_IsFunction(ctx, then_fn)) {
        let fdata_ok: [4]JSValue = [this_val, gen_val, encoding_arg, blob];
        const on_ok = unsafe { JS_NewCFunctionData2(ctx, qjs_fr_then_fulfilled_cb, "onFulfilled", 1, read_type, 4, @ptrCast(&fdata_ok)) };
        let fdata_err: [2]JSValue = [this_val, gen_val];
        const on_err = unsafe { JS_NewCFunctionData2(ctx, qjs_fr_then_rejected_cb, "onRejected", 1, 0, 2, @ptrCast(&fdata_err)) };
        let targs: [2]JSValue = [on_ok, on_err];
        const tres = unsafe { JS_Call(ctx, then_fn, ab_promise, 2, @ptrCast(&targs)) };
        JS_FreeValue(ctx, on_ok);
        JS_FreeValue(ctx, on_err);
        if (jsIsException(tres)) ffClearPendingException(ctx) else JS_FreeValue(ctx, tres);
    }
    return jsUndefined();
}

@c fn qjs_fr_read_as_array_buffer(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    return frStartRead(ctx, this_val, argc, argv, 0);
}

@c fn qjs_fr_read_as_text(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    return frStartRead(ctx, this_val, argc, argv, 1);
}

@c fn qjs_fr_read_as_binary_string(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    return frStartRead(ctx, this_val, argc, argv, 2);
}

@c fn qjs_fr_read_as_data_url(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    return frStartRead(ctx, this_val, argc, argv, 3);
}

@c fn qjs_fr_abort(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_filereader_class_id) ?? return jsException();
    const data = unsafe { @as(*FileReaderData, @ptrCast(ptr)) };
    if (data.ready_state == 0) {
        JS_FreeValue(ctx, data.result);
        data.result = jsNull();
        return jsUndefined();
    }
    if (data.ready_state == 2) return jsUndefined();

    data.gen += 1;
    data.ready_state = 2;
    JS_FreeValue(ctx, data.result);
    data.result = jsNull();
    frFireEvent(ctx, this_val, "abort", false, 0, 0);
    frFireEvent(ctx, this_val, "loadend", false, 0, 0);
    return jsUndefined();
}

@c fn qjs_fr_get_ready_state(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_filereader_class_id) ?? return jsException();
    const data = unsafe { @as(*FileReaderData, @ptrCast(ptr)) };
    return jsInt(data.ready_state);
}

@c fn qjs_fr_get_result(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_filereader_class_id) ?? return jsException();
    const data = unsafe { @as(*FileReaderData, @ptrCast(ptr)) };
    return JS_DupValue(ctx, data.result);
}

@c fn qjs_fr_get_error(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_filereader_class_id) ?? return jsException();
    const data = unsafe { @as(*FileReaderData, @ptrCast(ptr)) };
    return JS_DupValue(ctx, data.fr_error);
}

fn frGetHandler(ctx: *JSContext, this_val: JSValue, slot: i32): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_filereader_class_id) ?? return jsException();
    const data = unsafe { @as(*FileReaderData, @ptrCast(ptr)) };
    if (slot == 0) return JS_DupValue(ctx, data.onloadstart);
    if (slot == 1) return JS_DupValue(ctx, data.onprogress);
    if (slot == 2) return JS_DupValue(ctx, data.onload);
    if (slot == 3) return JS_DupValue(ctx, data.onabort);
    if (slot == 4) return JS_DupValue(ctx, data.onerror);
    return JS_DupValue(ctx, data.onloadend);
}

fn frSetHandler(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, slot: i32): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_filereader_class_id) ?? return jsException();
    const data = unsafe { @as(*FileReaderData, @ptrCast(ptr)) };
    const val = if (argc >= 1) unsafe { argv[0] } else jsNull();
    const is_fn = JS_IsFunction(ctx, val);
    if (slot == 0) {
        JS_FreeValue(ctx, data.onloadstart);
        data.onloadstart = if (is_fn) JS_DupValue(ctx, val) else jsNull();
    } else if (slot == 1) {
        JS_FreeValue(ctx, data.onprogress);
        data.onprogress = if (is_fn) JS_DupValue(ctx, val) else jsNull();
    } else if (slot == 2) {
        JS_FreeValue(ctx, data.onload);
        data.onload = if (is_fn) JS_DupValue(ctx, val) else jsNull();
    } else if (slot == 3) {
        JS_FreeValue(ctx, data.onabort);
        data.onabort = if (is_fn) JS_DupValue(ctx, val) else jsNull();
    } else if (slot == 4) {
        JS_FreeValue(ctx, data.onerror);
        data.onerror = if (is_fn) JS_DupValue(ctx, val) else jsNull();
    } else {
        JS_FreeValue(ctx, data.onloadend);
        data.onloadend = if (is_fn) JS_DupValue(ctx, val) else jsNull();
    }
    return jsUndefined();
}

@c fn qjs_fr_get_onloadstart(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; return frGetHandler(ctx, this_val, 0); }
@c fn qjs_fr_set_onloadstart(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { return frSetHandler(ctx, this_val, argc, argv, 0); }
@c fn qjs_fr_get_onprogress(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; return frGetHandler(ctx, this_val, 1); }
@c fn qjs_fr_set_onprogress(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { return frSetHandler(ctx, this_val, argc, argv, 1); }
@c fn qjs_fr_get_onload(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; return frGetHandler(ctx, this_val, 2); }
@c fn qjs_fr_set_onload(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { return frSetHandler(ctx, this_val, argc, argv, 2); }
@c fn qjs_fr_get_onabort(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; return frGetHandler(ctx, this_val, 3); }
@c fn qjs_fr_set_onabort(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { return frSetHandler(ctx, this_val, argc, argv, 3); }
@c fn qjs_fr_get_onerror(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; return frGetHandler(ctx, this_val, 4); }
@c fn qjs_fr_set_onerror(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { return frSetHandler(ctx, this_val, argc, argv, 4); }
@c fn qjs_fr_get_onloadend(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; return frGetHandler(ctx, this_val, 5); }
@c fn qjs_fr_set_onloadend(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { return frSetHandler(ctx, this_val, argc, argv, 5); }

// ============================================================================
// Registration Entry Point
// ============================================================================

pub fn registerFormDataFileReaderClasses(ctx: *JSContext, rt: *JSRuntime, global_obj: JSValue) {
    // 1. FormData Iterator
    if (g_formdata_iter_class_id == 0) * = JS_NewClassID(rt, &g_formdata_iter_class_id);
    let iter_def = JSClassDef{
        class_name: "FormData Iterator",
        finalizer: qjs_formdata_iter_finalizer,
        gc_mark: qjs_formdata_iter_gc_mark,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_formdata_iter_class_id, &iter_def);
    webidlRegisterDescriptor(g_formdata_iter_class_id, 0, "FormData Iterator");
    const iter_proto = JS_NewObject(ctx);
    webidlDefineMethod(ctx, iter_proto, "next", qjs_formdata_iter_next, 0);
    const iter_atom = ffGetSymbolIteratorAtom(ctx);
    if (iter_atom != 0) {
        const self_fn = unsafe { JS_NewCFunction2(ctx, qjs_formdata_iter_self, "[Symbol.iterator]", 0, JS_CFUNC_generic, 0) };
        * = JS_DefinePropertyValue(ctx, iter_proto, iter_atom, self_fn, JS_PROP_C_W_E);
    }
    webidlDefineToStringTag(ctx, iter_proto, "FormData Iterator");
    JS_SetClassProto(ctx, g_formdata_iter_class_id, iter_proto);

    // 2. FormData
    if (g_formdata_class_id == 0) * = JS_NewClassID(rt, &g_formdata_class_id);
    let fd_def = JSClassDef{
        class_name: "FormData",
        finalizer: qjs_formdata_finalizer,
        gc_mark: qjs_formdata_gc_mark,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_formdata_class_id, &fd_def);
    webidlRegisterDescriptor(g_formdata_class_id, 0, "FormData");
    const fd_proto = JS_NewObject(ctx);
    webidlDefineMethod(ctx, fd_proto, "append", qjs_formdata_append, 2);
    webidlDefineMethod(ctx, fd_proto, "delete", qjs_formdata_delete, 1);
    webidlDefineMethod(ctx, fd_proto, "get", qjs_formdata_get, 1);
    webidlDefineMethod(ctx, fd_proto, "getAll", qjs_formdata_get_all, 1);
    webidlDefineMethod(ctx, fd_proto, "has", qjs_formdata_has, 1);
    webidlDefineMethod(ctx, fd_proto, "set", qjs_formdata_set, 2);
    webidlDefineMethod(ctx, fd_proto, "forEach", qjs_formdata_for_each, 1);
    webidlDefineMethod(ctx, fd_proto, "keys", qjs_formdata_keys, 0);
    webidlDefineMethod(ctx, fd_proto, "values", qjs_formdata_values, 0);
    webidlDefineMethod(ctx, fd_proto, "entries", qjs_formdata_entries, 0);
    if (iter_atom != 0) {
        const entries_fn = unsafe { JS_GetPropertyStr(ctx, fd_proto, "entries") };
        * = JS_DefinePropertyValue(ctx, fd_proto, iter_atom, entries_fn, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        JS_FreeAtom(ctx, iter_atom);
    }
    webidlDefineToStringTag(ctx, fd_proto, "FormData");
    JS_SetClassProto(ctx, g_formdata_class_id, JS_DupValue(ctx, fd_proto));
    const fd_ctor = unsafe { JS_NewCFunction2(ctx, qjs_formdata_ctor, "FormData", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, fd_ctor, fd_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "FormData", fd_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, fd_proto);

    // 3. FileReader (inherits EventTarget.prototype)
    const et_ctor = unsafe { JS_GetPropertyStr(ctx, global_obj, "EventTarget") };
    defer JS_FreeValue(ctx, et_ctor);
    let et_proto = jsUndefined();
    if (!jsIsUndefined(et_ctor) && !jsIsException(et_ctor)) {
        et_proto = unsafe { JS_GetPropertyStr(ctx, et_ctor, "prototype") };
    }
    defer JS_FreeValue(ctx, et_proto);

    if (g_filereader_class_id == 0) * = JS_NewClassID(rt, &g_filereader_class_id);
    let fr_def = JSClassDef{
        class_name: "FileReader",
        finalizer: qjs_filereader_finalizer,
        gc_mark: qjs_filereader_gc_mark,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_filereader_class_id, &fr_def);
    webidlRegisterDescriptor(g_filereader_class_id, 0, "FileReader");
    const fr_proto = JS_NewObject(ctx);
    if (!jsIsUndefined(et_proto) && !jsIsException(et_proto) && et_proto.tag == JS_TAG_OBJECT) {
        * = JS_SetPrototype(ctx, fr_proto, et_proto);
    }
    webidlDefineGetterSetter(ctx, fr_proto, "readyState", qjs_fr_get_ready_state, null);
    webidlDefineGetterSetter(ctx, fr_proto, "result", qjs_fr_get_result, null);
    webidlDefineGetterSetter(ctx, fr_proto, "error", qjs_fr_get_error, null);
    webidlDefineGetterSetter(ctx, fr_proto, "onloadstart", qjs_fr_get_onloadstart, qjs_fr_set_onloadstart);
    webidlDefineGetterSetter(ctx, fr_proto, "onprogress", qjs_fr_get_onprogress, qjs_fr_set_onprogress);
    webidlDefineGetterSetter(ctx, fr_proto, "onload", qjs_fr_get_onload, qjs_fr_set_onload);
    webidlDefineGetterSetter(ctx, fr_proto, "onabort", qjs_fr_get_onabort, qjs_fr_set_onabort);
    webidlDefineGetterSetter(ctx, fr_proto, "onerror", qjs_fr_get_onerror, qjs_fr_set_onerror);
    webidlDefineGetterSetter(ctx, fr_proto, "onloadend", qjs_fr_get_onloadend, qjs_fr_set_onloadend);
    webidlDefineMethod(ctx, fr_proto, "readAsArrayBuffer", qjs_fr_read_as_array_buffer, 1);
    webidlDefineMethod(ctx, fr_proto, "readAsText", qjs_fr_read_as_text, 1);
    webidlDefineMethod(ctx, fr_proto, "readAsBinaryString", qjs_fr_read_as_binary_string, 1);
    webidlDefineMethod(ctx, fr_proto, "readAsDataURL", qjs_fr_read_as_data_url, 1);
    webidlDefineMethod(ctx, fr_proto, "abort", qjs_fr_abort, 0);
    webidlDefineToStringTag(ctx, fr_proto, "FileReader");
    JS_SetClassProto(ctx, g_filereader_class_id, JS_DupValue(ctx, fr_proto));

    const fr_ctor = unsafe { JS_NewCFunction2(ctx, qjs_filereader_ctor, "FileReader", 0, JS_CFUNC_constructor, 0) };
    if (!jsIsUndefined(et_ctor) && !jsIsException(et_ctor)) {
        * = JS_SetPrototype(ctx, fr_ctor, et_ctor);
    }
    * = JS_SetConstructor(ctx, fr_ctor, fr_proto);
    webidlDefineConstant(ctx, fr_ctor, fr_proto, "EMPTY", 0);
    webidlDefineConstant(ctx, fr_ctor, fr_proto, "LOADING", 1);
    webidlDefineConstant(ctx, fr_ctor, fr_proto, "DONE", 2);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "FileReader", fr_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, fr_proto);
}
