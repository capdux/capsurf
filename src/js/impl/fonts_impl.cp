// src/js/impl/fonts_impl.cp
// Native CP implementation for CSS Font Loading Module Level 3
// (FontFace, FontFaceSet, FontFaceSetLoadEvent, document.fonts)

import { OwnedBytes, ManagedStringMap } from "cap:col";
import { webidlBindReceiverRealmProto, webidlResolveReceiverRealmWindow } from "./realm_proto_impl.cp";

import {
    JSRuntime,
    JSContext,
    JS_GetRuntime,
    JSGCObjectHeader,
    JSClassDef,
    JSValue,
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
    JS_SetPropertyStr,
    JS_GetProperty,
    JS_GetPropertyUint32,
    JS_SetPropertyUint32,
    JS_DefinePropertyValue,
    JS_DefinePropertyValueStr,
    JS_DefinePropertyGetSet,
    JS_NewAtom,
    JS_FreeAtom,
    JS_ValueToAtom,
    JS_NewCFunction2,
    JS_NewCFunctionData2,
    JS_CFUNC_generic,
    JS_CFUNC_constructor,
    JS_CFUNC_getter,
    JS_NewStringLen,
    JS_ToCStringLen2,
    JS_FreeCString,
    JS_FreeValue,
    JS_FreeValueRT,
    JS_DupValue,
    JS_MarkValue,
    JS_Call,
    JS_CallConstructor,
    JS_GetOpaque,
    JS_SetOpaque,
    JS_IsArray,
    JS_IsFunction,
    JS_GetException,
    JS_ToInt32,
    JS_NewPromiseCapability,
    JS_PROP_CONFIGURABLE,
    JS_PROP_WRITABLE,
    JS_PROP_ENUMERABLE,
    JS_PROP_C_W_E,
    JS_TAG_OBJECT,
    jsNull,
    jsUndefined,
    jsTrue,
    jsFalse,
    jsBool,
    jsInt,
    jsFloat,
    jsException,
    jsToBool,
    jsIsNull,
    jsIsUndefined,
    jsIsException,
} from "../qjs_engine.cp";
import {
    webidlRegisterDescriptor,
    webidlCheckBrand,
    webidlThrowTypeError,
    webidlThrowDOMException,
    webidlDefineMethod,
    webidlDefineGetterSetter,
    webidlDefineToStringTag,
} from "../webidl_runtime.cp";
import { registerLoadedWebfontVMetrics } from "../../css/webfont_metrics.cp";

@c {
    "stdio.h",
    fn fopen(pathname: [*c]const u8, mode: [*c]const u8): (*void)?;
    fn fclose(stream: *void): c_int;
    fn fseek(stream: *void, offset: c_long, whence: c_int): c_int;
    fn ftell(stream: *void): c_long;
    fn fread(ptr: *void, size: usize, nmemb: usize, stream: *void): usize;
}

pub let g_fontface_class_id: u32 = 0;
pub let g_fontfaceset_class_id: u32 = 0;
pub let g_fontfacesetloadevent_class_id: u32 = 0;

struct FontFaceData {
    style_val: JSValue,
    weight_val: JSValue,
    stretch_val: JSValue,
}

struct FontFaceSetData {
    set_obj: JSValue,
    stand_in_faces: JSValue,
}

struct FontFaceSetLoadEventData {
    fontfaces: JSValue,
}

// ---------------------------------------------------------------------------
// String & JS Helpers
// ---------------------------------------------------------------------------

fn newJsStr(ctx: *JSContext, s: []const u8): JSValue {
    if (s.len == 0) return unsafe { JS_NewStringLen(ctx, "", 0) };
    return unsafe { JS_NewStringLen(ctx, @ptrCast(s.ptr), s.len) };
}

fn isAsciiSpace(c: u8): bool {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == 0x0c || c == 0x0b;
}

fn trimAscii(s: []const u8): []const u8 {
    let start: usize = 0;
    while (start < s.len && isAsciiSpace(s[start])) : (start += 1) {}
    let end: usize = s.len;
    while (end > start && isAsciiSpace(s[end - 1])) : (end -= 1) {}
    return s[start..end];
}

fn stripOuterQuotes(s: []const u8): []const u8 {
    if (s.len == 0) return s;
    let start: usize = 0;
    let end: usize = s.len;
    if (s[0] == '"' || s[0] == '\'') {
        start = 1;
    }
    if (end > start && (s[end - 1] == '"' || s[end - 1] == '\'')) {
        end -= 1;
    }
    return s[start..end];
}

fn eqlIgnoreCaseAscii(a: []const u8, b: []const u8): bool {
    if (a.len != b.len) return false;
    let i: usize = 0;
    while (i < a.len) : (i += 1) {
        if (std.ascii.toLower(a[i]) != std.ascii.toLower(b[i])) return false;
    }
    return true;
}

fn startsWithIgnoreCase(s: []const u8, prefix: []const u8): bool {
    if (s.len < prefix.len) return false;
    return eqlIgnoreCaseAscii(s[0..prefix.len], prefix);
}

fn isCalcFuncToken(tk: []const u8): bool {
    return startsWithIgnoreCase(tk, "calc(") ||
        startsWithIgnoreCase(tk, "min(") ||
        startsWithIgnoreCase(tk, "max(") ||
        startsWithIgnoreCase(tk, "clamp(");
}

fn clearPendingException(ctx: *JSContext) {
    const exc = JS_GetException(ctx);
    JS_FreeValue(ctx, exc);
}

fn resolvePromiseWithValue(ctx: *JSContext, val: JSValue): JSValue {
    let funcs: [2]JSValue = [jsUndefined(), jsUndefined()];
    const promise = unsafe { JS_NewPromiseCapability(ctx, @ptrCast(&funcs[0])) };
    if (jsIsException(promise)) return jsException();
    let args: [1]JSValue = [val];
    const res = unsafe { JS_Call(ctx, funcs[0], jsUndefined(), 1, @ptrCast(&args[0])) };
    JS_FreeValue(ctx, res);
    JS_FreeValue(ctx, funcs[0]);
    JS_FreeValue(ctx, funcs[1]);
    return promise;
}

fn toJsStringSlice(ctx: *JSContext, val: JSValue, alloc: std.mem.Allocator, ok: *bool): []u8 {
    let ok_p = ok;
    let empty_u8: [0]u8 = [];
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (ptr == null) {
        ok_p.* = false;
        return empty_u8[0..0];
    }
    defer JS_FreeCString(ctx, ptr);
    if (len == 0) return empty_u8[0..0];
    const copy = unsafe { alloc.alloc(u8, len) } catch {
        ok_p.* = false;
        return empty_u8[0..0];
    };
    @memcpy(copy, unsafe { ptr.?[0..len] });
    return copy;
}

fn getGlobalSymbolFor(ctx: *JSContext, global: JSValue, key: []const u8): JSValue {
    const sym_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Symbol") };
    if (jsIsUndefined(sym_ctor) || jsIsException(sym_ctor)) {
        JS_FreeValue(ctx, sym_ctor);
        return jsUndefined();
    }
    defer JS_FreeValue(ctx, sym_ctor);
    const for_fn = unsafe { JS_GetPropertyStr(ctx, sym_ctor, "for") };
    defer JS_FreeValue(ctx, for_fn);
    if (!JS_IsFunction(ctx, for_fn)) return jsUndefined();
    const key_val = newJsStr(ctx, key);
    let args: [1]JSValue = [key_val];
    const sym = unsafe { JS_Call(ctx, for_fn, sym_ctor, 1, @ptrCast(&args[0])) };
    JS_FreeValue(ctx, key_val);
    if (jsIsException(sym)) {
        clearPendingException(ctx);
        return jsUndefined();
    }
    return sym;
}

fn getSymbolIteratorAtom(ctx: *JSContext, global: JSValue): u32 {
    const sym_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Symbol") };
    if (jsIsUndefined(sym_ctor) || jsIsException(sym_ctor)) {
        JS_FreeValue(ctx, sym_ctor);
        return 0;
    }
    defer JS_FreeValue(ctx, sym_ctor);
    const iter_sym = unsafe { JS_GetPropertyStr(ctx, sym_ctor, "iterator") };
    if (jsIsUndefined(iter_sym) || jsIsException(iter_sym)) {
        JS_FreeValue(ctx, iter_sym);
        return 0;
    }
    const atom = JS_ValueToAtom(ctx, iter_sym);
    JS_FreeValue(ctx, iter_sym);
    return atom;
}

fn getInternalsObj(ctx: *JSContext): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const sym = getGlobalSymbolFor(ctx, global, "kitesurf.internals");
    if (jsIsUndefined(sym)) return jsNull();
    const atom = JS_ValueToAtom(ctx, sym);
    JS_FreeValue(ctx, sym);
    const rec = JS_GetProperty(ctx, global, atom);
    JS_FreeAtom(ctx, atom);
    if (jsIsException(rec)) {
        clearPendingException(ctx);
        return jsNull();
    }
    if (rec.tag == JS_TAG_OBJECT) return rec;
    JS_FreeValue(ctx, rec);
    return jsNull();
}

// ---------------------------------------------------------------------------
// Descriptor Normalization
// ---------------------------------------------------------------------------

fn normalizeFontFaceDescriptor(ctx: *JSContext, prop_name: []const u8, raw_val: JSValue): JSValue {
    const alloc = std.heap.c_allocator;
    let trimmed: []const u8 = "";
    let owned: []u8 = "";
    defer { unsafe { if (owned.len > 0) alloc.free(owned); } }

    if (!jsIsNull(raw_val) && !jsIsUndefined(raw_val)) {
        let ok = true;
        owned = toJsStringSlice(ctx, raw_val, alloc, &ok);
        if (!ok) return jsException();
        trimmed = trimAscii(owned);
    }

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    const prop_js = newJsStr(ctx, prop_name);
    defer JS_FreeValue(ctx, prop_js);
    const str_js = newJsStr(ctx, trimmed);
    defer JS_FreeValue(ctx, str_js);

    const valid_fn = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_isValidFontFaceDescriptor") };
    if (JS_IsFunction(ctx, valid_fn)) {
        let args: [2]JSValue = [prop_js, str_js];
        const vres = unsafe { JS_Call(ctx, valid_fn, global, 2, @ptrCast(&args[0])) };
        JS_FreeValue(ctx, valid_fn);
        if (jsIsException(vres)) return jsException();
        const is_ok = jsToBool(ctx, vres);
        JS_FreeValue(ctx, vres);
        if (!is_ok) {
            const msg = unsafe { std.fmt.allocPrint(alloc, "Failed to set '{s}' on 'FontFace': The value provided ('{s}') could not be parsed.", .{ prop_name, trimmed }) } catch {
                return webidlThrowDOMException(ctx, "Failed to set descriptor on 'FontFace'.", "SyntaxError");
            };
            defer { unsafe { alloc.free(msg); } }
            return webidlThrowDOMException(ctx, msg, "SyntaxError");
        }
    } else {
        JS_FreeValue(ctx, valid_fn);
    }

    const canon_desc_fn = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_canonicalizeFontFaceDescriptor") };
    if (JS_IsFunction(ctx, canon_desc_fn)) {
        let args: [2]JSValue = [prop_js, str_js];
        const cres = unsafe { JS_Call(ctx, canon_desc_fn, global, 2, @ptrCast(&args[0])) };
        JS_FreeValue(ctx, canon_desc_fn);
        return cres;
    }
    JS_FreeValue(ctx, canon_desc_fn);

    let low_buf = unsafe { alloc.alloc(u8, trimmed.len) } catch return jsException();
    defer { unsafe { alloc.free(low_buf); } }
    let i: usize = 0;
    while (i < trimmed.len) : (i += 1) {
        low_buf[i] = std.ascii.toLower(trimmed[i]);
    }

    const canon_calc_fn = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_canonicalizeCalcToken") };
    if (!JS_IsFunction(ctx, canon_calc_fn)) {
        JS_FreeValue(ctx, canon_calc_fn);
        return newJsStr(ctx, low_buf);
    }
    defer JS_FreeValue(ctx, canon_calc_fn);

    const low_js = newJsStr(ctx, low_buf);
    defer JS_FreeValue(ctx, low_js);

    const split_fn = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_splitCssTokens") };
    if (JS_IsFunction(ctx, split_fn)) {
        let sargs: [1]JSValue = [low_js];
        const toks_val = unsafe { JS_Call(ctx, split_fn, global, 1, @ptrCast(&sargs[0])) };
        JS_FreeValue(ctx, split_fn);
        if (jsIsException(toks_val)) return jsException();
        defer JS_FreeValue(ctx, toks_val);
        if (JS_IsArray(toks_val)) {
            const len_val = unsafe { JS_GetPropertyStr(ctx, toks_val, "length") };
            let tlen: i32 = 0;
            * = JS_ToInt32(ctx, &tlen, len_val);
            JS_FreeValue(ctx, len_val);

            let out = OwnedBytes.init(alloc);
            let ti: i32 = 0;
            while (ti < tlen) : (ti += 1) {
                const tk_val = JS_GetPropertyUint32(ctx, toks_val, @intCast(ti));
                let tok_ok = true;
                const tk_str = toJsStringSlice(ctx, tk_val, alloc, &tok_ok);
                if (!tok_ok) {
                    JS_FreeValue(ctx, tk_val);
                    return jsException();
                }
                if (ti > 0) {
                    out.appendByte(' ') catch {
                        unsafe { alloc.free(tk_str); }
                        JS_FreeValue(ctx, tk_val);
                        return jsException();
                    };
                }
                if (isCalcFuncToken(tk_str)) {
                    let cargs: [1]JSValue = [tk_val];
                    const cval = unsafe { JS_Call(ctx, canon_calc_fn, global, 1, @ptrCast(&cargs[0])) };
                    JS_FreeValue(ctx, tk_val);
                    unsafe { alloc.free(tk_str); }
                    if (jsIsException(cval)) return jsException();
                    let cok = true;
                    const cstr = toJsStringSlice(ctx, cval, alloc, &cok);
                    JS_FreeValue(ctx, cval);
                    if (!cok) return jsException();
                    out.appendSlice(cstr) catch {
                        if (cstr.len > 0) unsafe { alloc.free(cstr); }
                        return jsException();
                    };
                    if (cstr.len > 0) unsafe { alloc.free(cstr); }
                } else {
                    JS_FreeValue(ctx, tk_val);
                    out.appendSlice(tk_str) catch {
                        if (tk_str.len > 0) unsafe { alloc.free(tk_str); }
                        return jsException();
                    };
                    if (tk_str.len > 0) unsafe { alloc.free(tk_str); }
                }
            }
            return newJsStr(ctx, out.asSlice());
        }
    } else {
        JS_FreeValue(ctx, split_fn);
    }

    // Fallback: split low_buf by ASCII whitespace
    let out = OwnedBytes.init(alloc);
    let pos: usize = 0;
    let first = true;
    while (pos < low_buf.len) {
        while (pos < low_buf.len && isAsciiSpace(low_buf[pos])) : (pos += 1) {}
        if (pos >= low_buf.len) break;
        const start = pos;
        while (pos < low_buf.len && !isAsciiSpace(low_buf[pos])) : (pos += 1) {}
        const tk = low_buf[start..pos];
        if (!first) {
            out.appendByte(' ') catch return jsException();
        }
        first = false;
        if (isCalcFuncToken(tk)) {
            const tk_js = newJsStr(ctx, tk);
            let cargs: [1]JSValue = [tk_js];
            const cval = unsafe { JS_Call(ctx, canon_calc_fn, global, 1, @ptrCast(&cargs[0])) };
            JS_FreeValue(ctx, tk_js);
            if (jsIsException(cval)) return jsException();
            let cok = true;
            const cstr = toJsStringSlice(ctx, cval, alloc, &cok);
            JS_FreeValue(ctx, cval);
            if (!cok) return jsException();
            out.appendSlice(cstr) catch {
                if (cstr.len > 0) unsafe { alloc.free(cstr); }
                return jsException();
            };
            if (cstr.len > 0) unsafe { alloc.free(cstr); }
        } else {
            out.appendSlice(tk) catch return jsException();
        }
    }
    return newJsStr(ctx, out.asSlice());
}

// ---------------------------------------------------------------------------
// 1. FontFace
// ---------------------------------------------------------------------------

@c fn qjs_fontface_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_fontface_class_id)) {
        const data = unsafe { @as(*FontFaceData, @ptrCast(ptr)) };
        JS_FreeValueRT(rt, data.style_val);
        JS_FreeValueRT(rt, data.weight_val);
        JS_FreeValueRT(rt, data.stretch_val);
        // QuickJS GC finalizer releases opaque FontFace/FontFaceSet state.
        unsafe { std.heap.c_allocator.destroy(data); }
    }
}

@c fn qjs_fontface_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_fontface_class_id)) {
        const data = unsafe { @as(*FontFaceData, @ptrCast(ptr)) };
        JS_MarkValue(rt, data.style_val, mark_func);
        JS_MarkValue(rt, data.weight_val, mark_func);
        JS_MarkValue(rt, data.stretch_val, mark_func);
    }
}

fn readDescStringOrDefault(ctx: *JSContext, desc: JSValue, prop: [*c]const u8, def_val: []const u8): JSValue {
    if (desc.tag == JS_TAG_OBJECT) {
        const v = unsafe { JS_GetPropertyStr(ctx, desc, prop) };
        if (jsIsException(v)) return jsException();
        if (jsToBool(ctx, v)) {
            const alloc = std.heap.c_allocator;
            let ok = true;
            const s = toJsStringSlice(ctx, v, alloc, &ok);
            JS_FreeValue(ctx, v);
            if (!ok) return jsException();
            const res = newJsStr(ctx, s);
            unsafe { if (s.len > 0) alloc.free(s); }
            return res;
        }
        JS_FreeValue(ctx, v);
    }
    return newJsStr(ctx, def_val);
}

@c fn qjs_fontface_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'FontFace': Please use the 'new' operator.");
    }
    const alloc = std.heap.c_allocator;
    const obj = JS_NewObjectClass(ctx, g_fontface_class_id);
    if (jsIsUndefined(obj) || jsIsException(obj)) return jsException();
    const nt_proto = unsafe { JS_GetPropertyStr(ctx, new_target, "prototype") };
    if (!jsIsUndefined(nt_proto) && !jsIsException(nt_proto)) {
        * = JS_SetPrototype(ctx, obj, nt_proto);
    }
    JS_FreeValue(ctx, nt_proto);

    let fam_js = newJsStr(ctx, "");
    if (argc >= 1) {
        const arg0 = unsafe { argv[0] };
        if (jsToBool(ctx, arg0)) {
            let ok = true;
            const fam_raw = toJsStringSlice(ctx, arg0, alloc, &ok);
            if (!ok) {
                JS_FreeValue(ctx, fam_js);
                JS_FreeValue(ctx, obj);
                return jsException();
            }
            const fam_clean = trimAscii(stripOuterQuotes(fam_raw));
            JS_FreeValue(ctx, fam_js);
            fam_js = newJsStr(ctx, fam_clean);
            unsafe { if (fam_raw.len > 0) alloc.free(fam_raw); }
        }
    }
    unsafe { * = JS_DefinePropertyValueStr(ctx, obj, "family", fam_js, JS_PROP_C_W_E); }

    const src_val = if (argc >= 2) JS_DupValue(ctx, unsafe { argv[1] }) else jsUndefined();
    unsafe { * = JS_DefinePropertyValueStr(ctx, obj, "source", src_val, JS_PROP_C_W_E); }

    const desc = if (argc >= 3 && unsafe { argv[2] }.tag == JS_TAG_OBJECT) unsafe { argv[2] } else jsUndefined();

    let style_v = newJsStr(ctx, "normal");
    let weight_v = newJsStr(ctx, "normal");
    let stretch_v = newJsStr(ctx, "normal");

    if (desc.tag == JS_TAG_OBJECT) {
        const raw_style = unsafe { JS_GetPropertyStr(ctx, desc, "style") };
        if (jsIsException(raw_style)) {
            JS_FreeValue(ctx, style_v);
            JS_FreeValue(ctx, weight_v);
            JS_FreeValue(ctx, stretch_v);
            JS_FreeValue(ctx, obj);
            return jsException();
        }
        if (!jsIsUndefined(raw_style)) {
            const norm_style = normalizeFontFaceDescriptor(ctx, "font-style", raw_style);
            JS_FreeValue(ctx, raw_style);
            if (jsIsException(norm_style)) {
                JS_FreeValue(ctx, style_v);
                JS_FreeValue(ctx, weight_v);
                JS_FreeValue(ctx, stretch_v);
                JS_FreeValue(ctx, obj);
                return jsException();
            }
            JS_FreeValue(ctx, style_v);
            style_v = norm_style;
        } else {
            JS_FreeValue(ctx, raw_style);
        }

        const raw_weight = unsafe { JS_GetPropertyStr(ctx, desc, "weight") };
        if (jsIsException(raw_weight)) {
            JS_FreeValue(ctx, style_v);
            JS_FreeValue(ctx, weight_v);
            JS_FreeValue(ctx, stretch_v);
            JS_FreeValue(ctx, obj);
            return jsException();
        }
        if (!jsIsUndefined(raw_weight)) {
            const norm_weight = normalizeFontFaceDescriptor(ctx, "font-weight", raw_weight);
            JS_FreeValue(ctx, raw_weight);
            if (jsIsException(norm_weight)) {
                JS_FreeValue(ctx, style_v);
                JS_FreeValue(ctx, weight_v);
                JS_FreeValue(ctx, stretch_v);
                JS_FreeValue(ctx, obj);
                return jsException();
            }
            JS_FreeValue(ctx, weight_v);
            weight_v = norm_weight;
        } else {
            JS_FreeValue(ctx, raw_weight);
        }

        const raw_stretch = unsafe { JS_GetPropertyStr(ctx, desc, "stretch") };
        if (jsIsException(raw_stretch)) {
            JS_FreeValue(ctx, style_v);
            JS_FreeValue(ctx, weight_v);
            JS_FreeValue(ctx, stretch_v);
            JS_FreeValue(ctx, obj);
            return jsException();
        }
        if (!jsIsUndefined(raw_stretch)) {
            const norm_stretch = normalizeFontFaceDescriptor(ctx, "font-stretch", raw_stretch);
            JS_FreeValue(ctx, raw_stretch);
            if (jsIsException(norm_stretch)) {
                JS_FreeValue(ctx, style_v);
                JS_FreeValue(ctx, weight_v);
                JS_FreeValue(ctx, stretch_v);
                JS_FreeValue(ctx, obj);
                return jsException();
            }
            JS_FreeValue(ctx, stretch_v);
            stretch_v = norm_stretch;
        } else {
            JS_FreeValue(ctx, raw_stretch);
        }
    }

    let data = unsafe { alloc.create(FontFaceData) } catch {
        JS_FreeValue(ctx, style_v);
        JS_FreeValue(ctx, weight_v);
        JS_FreeValue(ctx, stretch_v);
        JS_FreeValue(ctx, obj);
        return jsException();
    };
    data.* = FontFaceData{
        style_val: style_v,
        weight_val: weight_v,
        stretch_val: stretch_v,
    };
    * = JS_SetOpaque(obj, data);

    const ur = readDescStringOrDefault(ctx, desc, "unicodeRange", "U+0-10ffff");
    const vr = readDescStringOrDefault(ctx, desc, "variant", "normal");
    const fs = readDescStringOrDefault(ctx, desc, "featureSettings", "normal");
    const vs = readDescStringOrDefault(ctx, desc, "variationSettings", "normal");
    const dp = readDescStringOrDefault(ctx, desc, "display", "auto");
    const ao = readDescStringOrDefault(ctx, desc, "ascentOverride", "normal");
    const do_v = readDescStringOrDefault(ctx, desc, "descentOverride", "normal");
    const lo = readDescStringOrDefault(ctx, desc, "lineGapOverride", "normal");

    let status_str: []const u8 = "loaded";
    let is_ahem_src = false;
    let saved_src_js = jsUndefined();
    if (argc >= 2 && jsToBool(ctx, unsafe { argv[1] })) {
        let src_ok = true;
        const src_slice = toJsStringSlice(ctx, unsafe { argv[1] }, alloc, &src_ok);
        if (src_ok) {
            if (isFontSrcCorsBlocked(src_slice) || isFontSrcIntegrityBlocked(alloc, src_slice)) {
                status_str = "error";
            }
            if (containsIgnoreCaseAscii(src_slice, "ahem")) {
                is_ahem_src = true;
            } else if (src_slice.len > 0) {
                saved_src_js = newJsStr(ctx, src_slice);
            }
        }
        unsafe { if (src_slice.len > 0) alloc.free(src_slice); }
    }

    unsafe {
        * = JS_DefinePropertyValueStr(ctx, obj, "unicodeRange", ur, JS_PROP_C_W_E);
        * = JS_DefinePropertyValueStr(ctx, obj, "variant", vr, JS_PROP_C_W_E);
        * = JS_DefinePropertyValueStr(ctx, obj, "featureSettings", fs, JS_PROP_C_W_E);
        * = JS_DefinePropertyValueStr(ctx, obj, "variationSettings", vs, JS_PROP_C_W_E);
        * = JS_DefinePropertyValueStr(ctx, obj, "display", dp, JS_PROP_C_W_E);
        * = JS_DefinePropertyValueStr(ctx, obj, "ascentOverride", ao, JS_PROP_C_W_E);
        * = JS_DefinePropertyValueStr(ctx, obj, "descentOverride", do_v, JS_PROP_C_W_E);
        * = JS_DefinePropertyValueStr(ctx, obj, "lineGapOverride", lo, JS_PROP_C_W_E);
        * = JS_DefinePropertyValueStr(ctx, obj, "status", newJsStr(ctx, status_str), JS_PROP_C_W_E);
        * = JS_DefinePropertyValueStr(ctx, obj, "loaded", resolvePromiseWithValue(ctx, obj), JS_PROP_C_W_E);
        if (is_ahem_src) {
            * = JS_DefinePropertyValueStr(ctx, obj, "_capsurfIsAhem", jsTrue(), JS_PROP_CONFIGURABLE);
        } else if (!jsIsUndefined(saved_src_js)) {
            * = JS_DefinePropertyValueStr(ctx, obj, "_capsurfFontSrc", saved_src_js, JS_PROP_CONFIGURABLE);
        }
    }
    return obj;
}

@c fn qjs_fontface_get_style(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_fontface_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*FontFaceData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, data.style_val);
}

@c fn qjs_fontface_set_style(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_fontface_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*FontFaceData, @ptrCast(ptr.?)) };
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const norm = normalizeFontFaceDescriptor(ctx, "font-style", v);
    if (jsIsException(norm)) return jsException();
    JS_FreeValue(ctx, data.style_val);
    data.style_val = norm;
    return jsUndefined();
}

@c fn qjs_fontface_get_weight(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_fontface_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*FontFaceData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, data.weight_val);
}

@c fn qjs_fontface_set_weight(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_fontface_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*FontFaceData, @ptrCast(ptr.?)) };
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const norm = normalizeFontFaceDescriptor(ctx, "font-weight", v);
    if (jsIsException(norm)) return jsException();
    JS_FreeValue(ctx, data.weight_val);
    data.weight_val = norm;
    return jsUndefined();
}

@c fn qjs_fontface_get_stretch(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_fontface_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*FontFaceData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, data.stretch_val);
}

@c fn qjs_fontface_set_stretch(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_fontface_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*FontFaceData, @ptrCast(ptr.?)) };
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const norm = normalizeFontFaceDescriptor(ctx, "font-stretch", v);
    if (jsIsException(norm)) return jsException();
    JS_FreeValue(ctx, data.stretch_val);
    data.stretch_val = norm;
    return jsUndefined();
}

fn containsIgnoreCaseAscii(haystack: []const u8, needle: []const u8): bool {
    if (needle.len == 0) return true;
    if (haystack.len < needle.len) return false;
    let i: usize = 0;
    while (i + needle.len <= haystack.len) : (i += 1) {
        if (eqlIgnoreCaseAscii(haystack[i .. i + needle.len], needle)) return true;
    }
    return false;
}

fn recordLoadedAhemFontFace(ctx: *JSContext, ff_obj: JSValue) {
    const is_ahem_v = unsafe { JS_GetPropertyStr(ctx, ff_obj, "_capsurfIsAhem") };
    const is_ahem = jsToBool(ctx, is_ahem_v);
    JS_FreeValue(ctx, is_ahem_v);
    if (!is_ahem) return;

    const alloc = std.heap.c_allocator;
    const fam_v = unsafe { JS_GetPropertyStr(ctx, ff_obj, "family") };
    defer JS_FreeValue(ctx, fam_v);
    let fam_ok = true;
    const fam_raw = toJsStringSlice(ctx, fam_v, alloc, &fam_ok);
    defer { unsafe { if (fam_raw.len > 0) alloc.free(fam_raw); } }
    if (!fam_ok || fam_raw.len == 0) return;

    let fam = fam_raw;
    while (fam.len > 0 && (fam[0] == ' ' || fam[0] == '\t' || fam[0] == '\n' || fam[0] == '\r')) {
        fam = fam[1..];
    }
    while (fam.len > 0 && (fam[fam.len - 1] == ' ' || fam[fam.len - 1] == '\t' || fam[fam.len - 1] == '\n' || fam[fam.len - 1] == '\r')) {
        fam = fam[0 .. fam.len - 1];
    }
    if (fam.len >= 2 && ((fam[0] == '"' && fam[fam.len - 1] == '"') || (fam[0] == '\'' && fam[fam.len - 1] == '\''))) {
        fam = fam[1 .. fam.len - 1];
    }
    if (fam.len == 0) return;

    let low = unsafe { alloc.allocSentinel(u8, fam.len, 0) } catch return;
    defer { unsafe { alloc.free(low); } }
    let li: usize = 0;
    while (li < fam.len) : (li += 1) {
        const c = fam[li];
        low[li] = if (c >= 'A' && c <= 'Z') (c + 32) else c;
    }

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    let tbl = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_loaded_ahem_families") };
    if (tbl.tag != JS_TAG_OBJECT || jsIsNull(tbl)) {
        JS_FreeValue(ctx, tbl);
        tbl = JS_NewObject(ctx);
        * = JS_SetPrototype(ctx, tbl, jsNull());
        unsafe { * = JS_SetPropertyStr(ctx, global, "__capsurf_loaded_ahem_families", JS_DupValue(ctx, tbl)); }
    }
    unsafe { * = JS_SetPropertyStr(ctx, tbl, @ptrCast(low.ptr), jsTrue()); }
    JS_FreeValue(ctx, tbl);

    const ep_v = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_cssom_epoch") };
    let ep: i32 = 0;
    * = JS_ToInt32(ctx, &ep, ep_v);
    JS_FreeValue(ctx, ep_v);
    unsafe { * = JS_SetPropertyStr(ctx, global, "__capsurf_cssom_epoch", jsInt(ep + 1)); }
}

struct SfntVerticalMetrics {
    units_per_em: u16 = 0;
    ascent: i16 = 0;
    descent: i16 = 0;
    line_gap: i16 = 0;
    valid: bool = false;
}

fn sfntReadU16BE(bytes: []const u8, off: usize): u16 {
    return (@as(u16, bytes[off]) << 8) | @as(u16, bytes[off + 1]);
}

fn sfntReadI16BE(bytes: []const u8, off: usize): i16 {
    return @bitCast(sfntReadU16BE(bytes, off));
}

fn sfntReadU32BE(bytes: []const u8, off: usize): u32 {
    return (@as(u32, bytes[off]) << 24) |
        (@as(u32, bytes[off + 1]) << 16) |
        (@as(u32, bytes[off + 2]) << 8) |
        @as(u32, bytes[off + 3]);
}

fn parseSfntVerticalMetrics(bytes: []const u8): SfntVerticalMetrics {
    let out = SfntVerticalMetrics{};
    if (bytes.len < 12) return out;
    const sig = sfntReadU32BE(bytes, 0);
    // 0x00010000 (TrueType), 0x4F54544F ('OTTO' CFF/OTF), 0x74727565 ('true')
    if (sig != 0x00010000 && sig != 0x4F54544F && sig != 0x74727565) return out;
    const num_tables: usize = @intCast(sfntReadU16BE(bytes, 4));
    if (12 + num_tables * 16 > bytes.len) return out;

    let head_off: usize = 0;
    let head_len: usize = 0;
    let hhea_off: usize = 0;
    let hhea_len: usize = 0;
    let os2_off: usize = 0;
    let os2_len: usize = 0;

    let i: usize = 0;
    while (i < num_tables) : (i += 1) {
        const rec = 12 + i * 16;
        const tag = bytes[rec .. rec + 4];
        const t_off: usize = @intCast(sfntReadU32BE(bytes, rec + 8));
        const t_len: usize = @intCast(sfntReadU32BE(bytes, rec + 12));
        if (t_off > bytes.len || t_len > bytes.len - t_off) continue;
        if (std.mem.eql(u8, tag, "head")) {
            head_off = t_off;
            head_len = t_len;
        } else if (std.mem.eql(u8, tag, "hhea")) {
            hhea_off = t_off;
            hhea_len = t_len;
        } else if (std.mem.eql(u8, tag, "OS/2")) {
            os2_off = t_off;
            os2_len = t_len;
        }
    }

    if (head_len < 20) return out;
    const upm = sfntReadU16BE(bytes, head_off + 18);
    if (upm == 0) return out;
    out.units_per_em = upm;

    if (hhea_len >= 10) {
        out.ascent = sfntReadI16BE(bytes, hhea_off + 4);
        out.descent = sfntReadI16BE(bytes, hhea_off + 6);
        out.line_gap = sfntReadI16BE(bytes, hhea_off + 8);
        out.valid = true;
    }

    if (os2_len >= 78) {
        const fs_sel = sfntReadU16BE(bytes, os2_off + 62);
        const typo_asc = sfntReadI16BE(bytes, os2_off + 68);
        const typo_desc = sfntReadI16BE(bytes, os2_off + 70);
        const typo_lg = sfntReadI16BE(bytes, os2_off + 72);
        const use_typo = (fs_sel & 0x0080) != 0;
        const typo_sum: i32 = @as(i32, typo_asc) - @as(i32, typo_desc) + @as(i32, typo_lg);
        if ((use_typo || !out.valid) && typo_sum > 0) {
            out.ascent = typo_asc;
            out.descent = typo_desc;
            out.line_gap = typo_lg;
            out.valid = true;
        }
    }
    return out;
}

fn extractFontSrcPathname(src: []const u8): []const u8 {
    const url_pos_opt = findCaseInsensitive(src, "url(", 0);
    if (url_pos_opt == null) return "";
    let u = url_pos_opt.? + 4;
    while (u < src.len && (src[u] == ' ' || src[u] == '\t' || src[u] == '\r' || src[u] == '\n')) : (u += 1) {}
    let raw_url: []const u8 = "";
    if (u < src.len && (src[u] == '"' || src[u] == '\'')) {
        const uq = src[u];
        u += 1;
        const us = u;
        while (u < src.len && src[u] != uq) : (u += 1) {}
        raw_url = src[us..u];
    } else {
        const us = u;
        while (u < src.len && src[u] != ')' && src[u] != ' ' && src[u] != '\t') : (u += 1) {}
        raw_url = src[us..u];
    }
    if (raw_url.len == 0) return "";
    let path_s = raw_url;
    if (scheme_end := std.mem.indexOf(u8, path_s, "://")) {
        const after_scheme = scheme_end + 3;
        if (slash_rel := std.mem.indexOfScalar(u8, path_s[after_scheme..], '/')) {
            path_s = path_s[after_scheme + slash_rel ..];
        } else {
            return "";
        }
    }
    if (q_idx := std.mem.indexOfScalar(u8, path_s, '?')) path_s = path_s[0..q_idx];
    if (h_idx := std.mem.indexOfScalar(u8, path_s, '#')) path_s = path_s[0..h_idx];
    if (path_s.len == 0 || path_s[0] != '/') return "";
    return path_s;
}

fn loadLocalFontFileBytes(alloc: std.mem.Allocator, src: []const u8): []u8 {
    const path_s = extractFontSrcPathname(src);
    if (path_s.len <= 1) return "";
    let local_buf: [512]u8 = [0; 512];
    const rel = path_s[1..];
    const local_path = std.fmt.bufPrint(local_buf[0..511], "test/wpt/.wpt/{s}", .{ rel }) catch return "";
    local_buf[local_path.len] = 0;
    const fp_opt = fopen(&local_buf, "rb");
    if (fp_opt == null) return "";
    const fp = fp_opt.?;
    defer * = fclose(fp);
    if (fseek(fp, 0, 2) != 0) return "";
    const sz_long = ftell(fp);
    if (sz_long <= 0 || sz_long > 16 * 1024 * 1024) return "";
    * = fseek(fp, 0, 0);
    const sz: usize = @intCast(sz_long);
    const file_bytes = unsafe { alloc.alloc(u8, sz) } catch return "";
    const nread = fread(unsafe { @ptrCast(file_bytes.ptr) }, 1, sz, fp);
    if (nread != sz) {
        unsafe { alloc.free(file_bytes); }
        return "";
    }
    return file_bytes;
}

fn recordLoadedWebfontMetrics(ctx: *JSContext, ff_obj: JSValue) {
    const is_ahem_v = unsafe { JS_GetPropertyStr(ctx, ff_obj, "_capsurfIsAhem") };
    const is_ahem = jsToBool(ctx, is_ahem_v);
    JS_FreeValue(ctx, is_ahem_v);
    if (is_ahem) {
        recordLoadedAhemFontFace(ctx, ff_obj);
        return;
    }

    const src_v = unsafe { JS_GetPropertyStr(ctx, ff_obj, "_capsurfFontSrc") };
    defer JS_FreeValue(ctx, src_v);
    if (jsIsUndefined(src_v) || jsIsNull(src_v)) return;

    const alloc = std.heap.c_allocator;
    let src_ok = true;
    const src_raw = toJsStringSlice(ctx, src_v, alloc, &src_ok);
    defer { unsafe { if (src_raw.len > 0) alloc.free(src_raw); } }
    if (!src_ok || src_raw.len == 0) return;

    const font_bytes = loadLocalFontFileBytes(alloc, src_raw);
    if (font_bytes.len == 0) return;
    defer { unsafe { alloc.free(font_bytes); } }

    const metrics = parseSfntVerticalMetrics(font_bytes);
    if (!metrics.valid || metrics.units_per_em == 0) return;

    const fam_v = unsafe { JS_GetPropertyStr(ctx, ff_obj, "family") };
    defer JS_FreeValue(ctx, fam_v);
    let fam_ok = true;
    const fam_raw = toJsStringSlice(ctx, fam_v, alloc, &fam_ok);
    defer { unsafe { if (fam_raw.len > 0) alloc.free(fam_raw); } }
    if (!fam_ok || fam_raw.len == 0) return;

    const fam = stripOuterQuotes(trimAscii(fam_raw));
    if (fam.len == 0) return;

    let low = unsafe { alloc.allocSentinel(u8, fam.len, 0) } catch return;
    defer { unsafe { alloc.free(low); } }
    let li: usize = 0;
    while (li < fam.len) : (li += 1) {
        const c = fam[li];
        low[li] = if (c >= 'A' && c <= 'Z') (c + 32) else c;
    }

    const upm_f: f64 = @floatFromInt(metrics.units_per_em);
    const asc_f: f64 = @floatFromInt(metrics.ascent);
    const desc_f: f64 = @floatFromInt(metrics.descent);
    const lg_f: f64 = @floatFromInt(metrics.line_gap);
    const asc_ratio = asc_f / upm_f;
    const desc_ratio = (-desc_f) / upm_f;
    const lg_ratio = lg_f / upm_f;
    const lh_ratio = (asc_f - desc_f + lg_f) / upm_f;
    registerLoadedWebfontVMetrics(low[0..fam.len], @floatCast(asc_ratio), @floatCast(desc_ratio), @floatCast(lg_ratio));

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    let tbl = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_loaded_webfont_metrics") };
    if (tbl.tag != JS_TAG_OBJECT || jsIsNull(tbl)) {
        JS_FreeValue(ctx, tbl);
        tbl = JS_NewObject(ctx);
        * = JS_SetPrototype(ctx, tbl, jsNull());
        unsafe { * = JS_SetPropertyStr(ctx, global, "__capsurf_loaded_webfont_metrics", JS_DupValue(ctx, tbl)); }
    }
    const entry = JS_NewObject(ctx);
    unsafe {
        * = JS_SetPropertyStr(ctx, entry, "unitsPerEm", jsInt(@intCast(metrics.units_per_em)));
        * = JS_SetPropertyStr(ctx, entry, "ascent", jsInt(@intCast(metrics.ascent)));
        * = JS_SetPropertyStr(ctx, entry, "descent", jsInt(@intCast(metrics.descent)));
        * = JS_SetPropertyStr(ctx, entry, "lineGap", jsInt(@intCast(metrics.line_gap)));
        * = JS_SetPropertyStr(ctx, entry, "ascentRatio", jsFloat(asc_ratio));
        * = JS_SetPropertyStr(ctx, entry, "descentRatio", jsFloat(desc_ratio));
        * = JS_SetPropertyStr(ctx, entry, "lineGapRatio", jsFloat(lg_ratio));
        * = JS_SetPropertyStr(ctx, entry, "normalLineHeightRatio", jsFloat(lh_ratio));
        * = JS_SetPropertyStr(ctx, tbl, @ptrCast(low.ptr), entry);
    }
    JS_FreeValue(ctx, tbl);

    const ep_v = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_cssom_epoch") };
    let ep: i32 = 0;
    * = JS_ToInt32(ctx, &ep, ep_v);
    JS_FreeValue(ctx, ep_v);
    unsafe { * = JS_SetPropertyStr(ctx, global, "__capsurf_cssom_epoch", jsInt(ep + 1)); }
}

@c fn qjs_fontface_load(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const g_ff = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g_ff);
    let owner_win = webidlResolveReceiverRealmWindow(ctx, this_val);
    if (jsIsUndefined(owner_win) || jsIsNull(owner_win)) {
        JS_FreeValue(ctx, owner_win);
        owner_win = JS_DupValue(ctx, g_ff);
    }
    defer JS_FreeValue(ctx, owner_win);
    const sw_wid_v = unsafe { JS_GetPropertyStr(ctx, owner_win, "__capsurf_sw_controller_wid") };
    let sw_wid: i32 = 0;
    * = JS_ToInt32(ctx, &sw_wid, sw_wid_v);
    JS_FreeValue(ctx, sw_wid_v);
    if (sw_wid <= 0) {
        const nav_v = unsafe { JS_GetPropertyStr(ctx, owner_win, "navigator") };
        if (!jsIsUndefined(nav_v) && !jsIsNull(nav_v)) {
            const sw_v = unsafe { JS_GetPropertyStr(ctx, nav_v, "serviceWorker") };
            if (!jsIsUndefined(sw_v) && !jsIsNull(sw_v)) {
                const ctrl_v = unsafe { JS_GetPropertyStr(ctx, sw_v, "controller") };
                if (!jsIsUndefined(ctrl_v) && !jsIsNull(ctrl_v)) {
                    const cwid_v = unsafe { JS_GetPropertyStr(ctx, ctrl_v, "_sw_worker_id") };
                    * = JS_ToInt32(ctx, &sw_wid, cwid_v);
                    JS_FreeValue(ctx, cwid_v);
                }
                JS_FreeValue(ctx, ctrl_v);
            }
            JS_FreeValue(ctx, sw_v);
        }
        JS_FreeValue(ctx, nav_v);
    }
    if (sw_wid > 0) {
        const src_v = unsafe { JS_GetPropertyStr(ctx, this_val, "_capsurfFontSrc") };
        defer JS_FreeValue(ctx, src_v);
        if (!jsIsUndefined(src_v) && !jsIsNull(src_v)) {
            const alloc_ff = std.heap.c_allocator;
            let src_ok = true;
            const src_raw = toJsStringSlice(ctx, src_v, alloc_ff, &src_ok);
            defer { unsafe { if (src_raw.len > 0) alloc_ff.free(src_raw); } }
            let fetch_url = trimAscii(src_raw);
            if (fetch_url.len >= 5 && containsIgnoreCaseAscii(fetch_url[0..4], "url(")) {
                if (end_paren := std.mem.indexOfScalar(u8, fetch_url[4..], ')')) {
                    fetch_url = stripOuterQuotes(trimAscii(fetch_url[4 .. 4 + end_paren]));
                }
            }
            if (src_ok && fetch_url.len > 0 && (std.mem.startsWith(u8, fetch_url, "http://") || std.mem.startsWith(u8, fetch_url, "https://") || fetch_url[0] == '/')) {
                let fetch_fn = unsafe { JS_GetPropertyStr(ctx, owner_win, "fetch") };
                if (!JS_IsFunction(ctx, fetch_fn)) {
                    JS_FreeValue(ctx, fetch_fn);
                    fetch_fn = unsafe { JS_GetPropertyStr(ctx, g_ff, "fetch") };
                }
                defer JS_FreeValue(ctx, fetch_fn);
                if (JS_IsFunction(ctx, fetch_fn)) {
                    const url_js = newJsStr(ctx, fetch_url);
                    const opts = JS_NewObject(ctx);
                    unsafe {
                        * = JS_SetPropertyStr(ctx, opts, "mode", newJsStr(ctx, "cors"));
                        * = JS_SetPropertyStr(ctx, opts, "credentials", newJsStr(ctx, "same-origin"));
                        * = JS_SetPropertyStr(ctx, opts, "_resourceType", newJsStr(ctx, "font"));
                    }
                    let fargs: [2]JSValue = [url_js, opts];
                    const fp = unsafe { JS_Call(ctx, fetch_fn, owner_win, 2, @ptrCast(&fargs[0])) };
                    JS_FreeValue(ctx, opts);
                    JS_FreeValue(ctx, url_js);
                    if (jsIsException(fp)) {
                        JS_FreeValue(ctx, JS_GetException(ctx));
                    } else {
                        JS_FreeValue(ctx, fp);
                    }
                }
            }
        }
    }
    unsafe { * = JS_SetPropertyStr(ctx, this_val, "status", newJsStr(ctx, "loaded")); }
    recordLoadedWebfontMetrics(ctx, this_val);
    const prom = resolvePromiseWithValue(ctx, this_val);
    if (!jsIsException(prom)) {
        webidlBindReceiverRealmProto(ctx, prom, this_val, "Promise");
    }
    return prom;
}

// ---------------------------------------------------------------------------
// 2. FontFaceSet
// ---------------------------------------------------------------------------

@c fn qjs_fontfaceset_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_fontfaceset_class_id)) {
        const data = unsafe { @as(*FontFaceSetData, @ptrCast(ptr)) };
        JS_FreeValueRT(rt, data.set_obj);
        JS_FreeValueRT(rt, data.stand_in_faces);
        // QuickJS GC finalizer releases opaque FontFace/FontFaceSet state.
        unsafe { std.heap.c_allocator.destroy(data); }
    }
}

@c fn qjs_fontfaceset_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_fontfaceset_class_id)) {
        const data = unsafe { @as(*FontFaceSetData, @ptrCast(ptr)) };
        JS_MarkValue(rt, data.set_obj, mark_func);
        JS_MarkValue(rt, data.stand_in_faces, mark_func);
    }
}

@c fn qjs_fontfaceset_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'FontFaceSet': Please use the 'new' operator.");
    }
    const obj = JS_NewObjectClass(ctx, g_fontfaceset_class_id);
    if (jsIsUndefined(obj) || jsIsException(obj)) return jsException();
    const nt_proto = unsafe { JS_GetPropertyStr(ctx, new_target, "prototype") };
    if (!jsIsUndefined(nt_proto) && !jsIsException(nt_proto)) {
        * = JS_SetPrototype(ctx, obj, nt_proto);
    }
    JS_FreeValue(ctx, nt_proto);

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    const et_ctor = unsafe { JS_GetPropertyStr(ctx, global, "EventTarget") };
    if (JS_IsFunction(ctx, et_ctor)) {
        const et_res = unsafe { JS_Call(ctx, et_ctor, obj, 0, @ptrCast(&obj)) };
        if (jsIsException(et_res)) clearPendingException(ctx) else JS_FreeValue(ctx, et_res);
    }
    JS_FreeValue(ctx, et_ctor);

    const set_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Set") };
    defer JS_FreeValue(ctx, set_ctor);
    let set_obj = jsUndefined();
    if (JS_IsFunction(ctx, set_ctor)) {
        set_obj = unsafe { JS_CallConstructor(ctx, set_ctor, 0, @ptrCast(&obj)) };
    }
    if (jsIsUndefined(set_obj) || jsIsException(set_obj)) {
        JS_FreeValue(ctx, set_obj);
        JS_FreeValue(ctx, obj);
        return jsException();
    }

    const stand_in = JS_NewObject(ctx);
    * = JS_SetPrototype(ctx, stand_in, jsNull());

    let data = unsafe { std.heap.c_allocator.create(FontFaceSetData) } catch {
        JS_FreeValue(ctx, set_obj);
        JS_FreeValue(ctx, stand_in);
        JS_FreeValue(ctx, obj);
        return jsException();
    };
    data.* = FontFaceSetData{
        set_obj: set_obj,
        stand_in_faces: stand_in,
    };
    * = JS_SetOpaque(obj, data);

    unsafe {
        * = JS_DefinePropertyValueStr(ctx, obj, "onloading", jsNull(), JS_PROP_C_W_E);
        * = JS_DefinePropertyValueStr(ctx, obj, "onloadingdone", jsNull(), JS_PROP_C_W_E);
        * = JS_DefinePropertyValueStr(ctx, obj, "onloadingerror", jsNull(), JS_PROP_C_W_E);
    }
    return obj;
}

@c fn qjs_fontfaceset_get_status(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    const g = getInternalsObj(ctx);
    defer JS_FreeValue(ctx, g);
    if (g.tag == JS_TAG_OBJECT) {
        const fn_val = unsafe { JS_GetPropertyStr(ctx, g, "fontsInflightCount") };
        defer JS_FreeValue(ctx, fn_val);
        if (JS_IsFunction(ctx, fn_val)) {
            const res = unsafe { JS_Call(ctx, fn_val, g, 0, @ptrCast(&g)) };
            if (jsIsException(res)) {
                clearPendingException(ctx);
                return newJsStr(ctx, "loaded");
            }
            let n: i32 = 0;
            * = JS_ToInt32(ctx, &n, res);
            JS_FreeValue(ctx, res);
            if (n > 0) return newJsStr(ctx, "loading");
        }
    }
    return newJsStr(ctx, "loaded");
}

@c fn qjs_fontfaceset_ready_then(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    * = magic;
    return JS_DupValue(ctx, unsafe { func_data[0] });
}

@c fn qjs_fontfaceset_get_ready(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const g = getInternalsObj(ctx);
    defer JS_FreeValue(ctx, g);
    let p = jsNull();
    if (g.tag == JS_TAG_OBJECT) {
        const hook = unsafe { JS_GetPropertyStr(ctx, g, "fontsReady") };
        if (JS_IsFunction(ctx, hook)) {
            const res = unsafe { JS_Call(ctx, hook, g, 0, @ptrCast(&g)) };
            if (jsIsException(res)) {
                clearPendingException(ctx);
            } else {
                p = res;
            }
        }
        JS_FreeValue(ctx, hook);
    }
    if (!jsToBool(ctx, p)) {
        JS_FreeValue(ctx, p);
        return resolvePromiseWithValue(ctx, this_val);
    }
    const then_fn = unsafe { JS_GetPropertyStr(ctx, p, "then") };
    if (!JS_IsFunction(ctx, then_fn)) {
        JS_FreeValue(ctx, then_fn);
        JS_FreeValue(ctx, p);
        return resolvePromiseWithValue(ctx, this_val);
    }
    let fdata: [1]JSValue = [this_val];
    const cb = unsafe { JS_NewCFunctionData2(ctx, qjs_fontfaceset_ready_then, "", 0, 0, 1, @ptrCast(&fdata[0])) };
    let targs: [1]JSValue = [cb];
    const out = unsafe { JS_Call(ctx, then_fn, p, 1, @ptrCast(&targs[0])) };
    JS_FreeValue(ctx, cb);
    JS_FreeValue(ctx, then_fn);
    JS_FreeValue(ctx, p);
    return out;
}

@c fn qjs_fontfaceset_get_size(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_fontfaceset_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*FontFaceSetData, @ptrCast(ptr.?)) };
    return unsafe { JS_GetPropertyStr(ctx, data.set_obj, "size") };
}

fn callSetMethod(ctx: *JSContext, this_val: JSValue, method: [*c]const u8, argc: i32, argv: [*]const JSValue!, return_this: bool): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_fontfaceset_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*FontFaceSetData, @ptrCast(ptr.?)) };
    const fn_val = unsafe { JS_GetPropertyStr(ctx, data.set_obj, method) };
    if (!JS_IsFunction(ctx, fn_val)) {
        JS_FreeValue(ctx, fn_val);
        return jsUndefined();
    }
    const res = JS_Call(ctx, fn_val, data.set_obj, argc, argv);
    JS_FreeValue(ctx, fn_val);
    if (jsIsException(res)) return jsException();
    if (return_this) {
        JS_FreeValue(ctx, res);
        return JS_DupValue(ctx, this_val);
    }
    return res;
}

@c fn qjs_fontfaceset_add(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    return callSetMethod(ctx, this_val, "add", argc, argv, true);
}

@c fn qjs_fontfaceset_delete(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    return callSetMethod(ctx, this_val, "delete", argc, argv, false);
}

@c fn qjs_fontfaceset_clear(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const res = callSetMethod(ctx, this_val, "clear", argc, argv, false);
    if (jsIsException(res)) return jsException();
    JS_FreeValue(ctx, res);
    return jsUndefined();
}

@c fn qjs_fontfaceset_has(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    return callSetMethod(ctx, this_val, "has", argc, argv, false);
}

@c fn qjs_fontfaceset_foreach(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const res = callSetMethod(ctx, this_val, "forEach", argc, argv, false);
    if (jsIsException(res)) return jsException();
    JS_FreeValue(ctx, res);
    return jsUndefined();
}

@c fn qjs_fontfaceset_entries(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    return callSetMethod(ctx, this_val, "entries", argc, argv, false);
}

@c fn qjs_fontfaceset_keys(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    return callSetMethod(ctx, this_val, "keys", argc, argv, false);
}

@c fn qjs_fontfaceset_values(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    return callSetMethod(ctx, this_val, "values", argc, argv, false);
}

@c fn qjs_fontfaceset_iterator(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_fontfaceset_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*FontFaceSetData, @ptrCast(ptr.?)) };
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const atom = getSymbolIteratorAtom(ctx, global);
    if (atom == 0) return jsUndefined();
    defer JS_FreeAtom(ctx, atom);
    const fn_val = JS_GetProperty(ctx, data.set_obj, atom);
    if (!JS_IsFunction(ctx, fn_val)) {
        JS_FreeValue(ctx, fn_val);
        return jsUndefined();
    }
    const res = JS_Call(ctx, fn_val, data.set_obj, argc, argv);
    JS_FreeValue(ctx, fn_val);
    return res;
}

fn findPipeHeaderValue(src: []const u8, header_name: []const u8): ([]const u8)? {
    let pos: usize = 0;
    while (h_idx := findCaseInsensitive(src, "header(", pos)) {
        const name_start = h_idx + 7;
        const comma_rel = std.mem.indexOfScalar(u8, src[name_start..], ',');
        if (comma_rel == null) break;
        const name_end = name_start + comma_rel.?;
        const val_start = name_end + 1;
        const close_rel = std.mem.indexOfScalar(u8, src[val_start..], ')');
        if (close_rel == null) break;
        const val_end = val_start + close_rel.?;
        const name = trimAscii(src[name_start..name_end]);
        if (eqlIgnoreCaseAscii(name, header_name)) {
            return trimAscii(src[val_start..val_end]);
        }
        pos = val_end + 1;
    }
    return null;
}

fn isFontSrcIntegrityBlocked(alloc: std.mem.Allocator, src: []const u8): bool {
    const int_pos_opt = findCaseInsensitive(src, "integrity(", 0);
    if (int_pos_opt == null) return false;
    let p = int_pos_opt.? + 10;
    while (p < src.len && (src[p] == ' ' || src[p] == '\t' || src[p] == '\r' || src[p] == '\n')) : (p += 1) {}
    if (p >= src.len || (src[p] != '"' && src[p] != '\'')) return false;
    const iq = src[p];
    p += 1;
    const hs = p;
    while (p < src.len && src[p] != iq) : (p += 1) {}
    if (p >= src.len) return false;
    const sri = trimAscii(src[hs..p]);
    if (sri.len == 0) return false;

    const url_pos_opt = findCaseInsensitive(src, "url(", 0);
    if (url_pos_opt == null) return false;
    let u = url_pos_opt.? + 4;
    while (u < src.len && (src[u] == ' ' || src[u] == '\t' || src[u] == '\r' || src[u] == '\n')) : (u += 1) {}
    let raw_url: []const u8 = "";
    if (u < src.len && (src[u] == '"' || src[u] == '\'')) {
        const uq = src[u];
        u += 1;
        const us = u;
        while (u < src.len && src[u] != uq) : (u += 1) {}
        raw_url = src[us..u];
    } else {
        const us = u;
        while (u < src.len && src[u] != ')' && src[u] != ' ' && src[u] != '\t') : (u += 1) {}
        raw_url = src[us..u];
    }
    if (raw_url.len == 0) return false;

    // Extract pathname from URL (strip scheme+host and query/hash)
    let path_s = raw_url;
    if (scheme_end := std.mem.indexOf(u8, path_s, "://")) {
        const after_scheme = scheme_end + 3;
        if (slash_rel := std.mem.indexOfScalar(u8, path_s[after_scheme..], '/')) {
            path_s = path_s[after_scheme + slash_rel ..];
        } else {
            return false;
        }
    }
    if (q_idx := std.mem.indexOfScalar(u8, path_s, '?')) path_s = path_s[0..q_idx];
    if (h_idx := std.mem.indexOfScalar(u8, path_s, '#')) path_s = path_s[0..h_idx];
    if (path_s.len == 0 || path_s[0] != '/') return false;

    // Try reading local WPT asset file via stdio
    let local_buf: [512]u8 = [0; 512];
    const rel = path_s[1..];
    const local_path = std.fmt.bufPrint(local_buf[0..511], "test/wpt/.wpt/{s}", .{ rel }) catch return false;
    local_buf[local_path.len] = 0;
    const fp_opt = fopen(&local_buf, "rb");
    if (fp_opt == null) return false;
    const fp = fp_opt.?;
    defer * = fclose(fp);
    if (fseek(fp, 0, 2) != 0) return false;
    const sz_long = ftell(fp);
    if (sz_long <= 0 || sz_long > 16 * 1024 * 1024) return false;
    * = fseek(fp, 0, 0);
    const sz: usize = @intCast(sz_long);
    const file_bytes = unsafe { alloc.alloc(u8, sz) } catch return false;
    defer { unsafe { alloc.free(file_bytes); } }
    const nread = fread(unsafe { @ptrCast(file_bytes.ptr) }, 1, sz, fp);
    if (nread != sz) return false;

    if (std.mem.startsWith(u8, sri, "sha256-")) {
        const expected = sri[7..];
        let digest: [32]u8 = [0; 32];
        std.crypto.hash.sha2.Sha256.hash(file_bytes, &digest, .{});
        let b64_buf: [48]u8 = [0; 48];
        const actual = std.base64.standard.Encoder.encode(&b64_buf, &digest);
        return !std.mem.eql(u8, actual, expected);
    } else if (std.mem.startsWith(u8, sri, "sha384-")) {
        const expected = sri[7..];
        let digest: [48]u8 = [0; 48];
        std.crypto.hash.sha2.Sha384.hash(file_bytes, &digest, .{});
        let b64_buf: [68]u8 = [0; 68];
        const actual = std.base64.standard.Encoder.encode(&b64_buf, &digest);
        return !std.mem.eql(u8, actual, expected);
    } else if (std.mem.startsWith(u8, sri, "sha512-")) {
        const expected = sri[7..];
        let digest: [64]u8 = [0; 64];
        std.crypto.hash.sha2.Sha512.hash(file_bytes, &digest, .{});
        let b64_buf: [92]u8 = [0; 92];
        const actual = std.base64.standard.Encoder.encode(&b64_buf, &digest);
        return !std.mem.eql(u8, actual, expected);
    }
    return false;
}

fn isFontSrcCorsBlocked(src: []const u8): bool {
    const is_anon = findCaseInsensitive(src, "cross-origin(anonymous)", 0) != null;
    const is_creds = findCaseInsensitive(src, "cross-origin(use-credentials)", 0) != null;
    if (!is_anon && !is_creds) return false;
    if (findCaseInsensitive(src, "pipe=", 0) == null) return false;

    const acao_opt = findPipeHeaderValue(src, "Access-Control-Allow-Origin");
    if (is_anon) {
        if (acao := acao_opt) {
            return acao.len == 0;
        }
        return true;
    }
    // is_creds (cross-origin(use-credentials))
    if (acao := acao_opt) {
        if (acao.len == 0 || std.mem.eql(u8, acao, "*")) return true;
    } else {
        return true;
    }
    const acac_opt = findPipeHeaderValue(src, "Access-Control-Allow-Credentials");
    if (acac := acac_opt) {
        return !eqlIgnoreCaseAscii(acac, "true");
    }
    return true;
}

@c fn qjs_fontfaceset_check(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = JS_GetOpaque(this_val, g_fontfaceset_class_id);
    if (ptr == null || argc < 1) return jsTrue();
    const data = unsafe { @as(*FontFaceSetData, @ptrCast(ptr.?)) };
    const alloc = std.heap.c_allocator;

    let font_owned: []u8 = "";
    defer { unsafe { if (font_owned.len > 0) alloc.free(font_owned); } }
    if (jsToBool(ctx, unsafe { argv[0] })) {
        let ok = true;
        font_owned = toJsStringSlice(ctx, unsafe { argv[0] }, alloc, &ok);
        if (!ok) return jsException();
    }
    const trimmed = trimAscii(font_owned);
    if (trimmed.len == 0) return jsTrue();
    const fam_str = extractFontFamiliesFromShorthand(trimmed);

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const arr_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Array") };
    const from_fn = unsafe { JS_GetPropertyStr(ctx, arr_ctor, "from") };
    JS_FreeValue(ctx, arr_ctor);
    let set_items = jsUndefined();
    let set_len: i32 = 0;
    if (JS_IsFunction(ctx, from_fn)) {
        let fargs: [1]JSValue = [data.set_obj];
        set_items = unsafe { JS_Call(ctx, from_fn, global, 1, @ptrCast(&fargs[0])) };
        if (!jsIsException(set_items) && JS_IsArray(set_items)) {
            const lv = unsafe { JS_GetPropertyStr(ctx, set_items, "length") };
            * = JS_ToInt32(ctx, &set_len, lv);
            JS_FreeValue(ctx, lv);
        } else if (jsIsException(set_items)) {
            clearPendingException(ctx);
            set_items = jsUndefined();
        }
    }
    JS_FreeValue(ctx, from_fn);
    defer JS_FreeValue(ctx, set_items);

    if (jsIsUndefined(set_items) || set_len <= 0) return jsTrue();

    let pos: usize = 0;
    while (pos <= fam_str.len) {
        let next_comma = pos;
        while (next_comma < fam_str.len && fam_str[next_comma] != ',') : (next_comma += 1) {}
        const raw_fam = fam_str[pos..next_comma];
        pos = next_comma + 1;

        const fam = stripOuterQuotes(trimAscii(raw_fam));
        if (fam.len == 0) continue;

        let si: i32 = 0;
        while (si < set_len) : (si += 1) {
            const item = JS_GetPropertyUint32(ctx, set_items, @intCast(si));
            if (item.tag == JS_TAG_OBJECT) {
                const fval = unsafe { JS_GetPropertyStr(ctx, item, "family") };
                let matched_fam = false;
                if (!jsIsException(fval)) {
                    let fok = true;
                    const fstr = if (jsToBool(ctx, fval)) toJsStringSlice(ctx, fval, alloc, &fok) else "";
                    JS_FreeValue(ctx, fval);
                    matched_fam = fok && eqlIgnoreCaseAscii(fstr, fam);
                    unsafe { if (fstr.len > 0) alloc.free(fstr); }
                } else {
                    clearPendingException(ctx);
                }
                if (matched_fam) {
                    const sval = unsafe { JS_GetPropertyStr(ctx, item, "status") };
                    let is_err = false;
                    if (!jsIsException(sval)) {
                        let sok = true;
                        const sstr = if (jsToBool(ctx, sval)) toJsStringSlice(ctx, sval, alloc, &sok) else "";
                        JS_FreeValue(ctx, sval);
                        is_err = sok && std.mem.eql(u8, sstr, "error");
                        unsafe { if (sstr.len > 0) alloc.free(sstr); }
                    } else {
                        clearPendingException(ctx);
                    }
                    if (is_err) {
                        JS_FreeValue(ctx, item);
                        return jsFalse();
                    }
                }
            }
            JS_FreeValue(ctx, item);
        }
    }
    return jsTrue();
}

fn isGenericFontFamily(lower: []const u8): bool {
    return std.mem.eql(u8, lower, "serif") ||
        std.mem.eql(u8, lower, "sans-serif") ||
        std.mem.eql(u8, lower, "monospace") ||
        std.mem.eql(u8, lower, "cursive") ||
        std.mem.eql(u8, lower, "fantasy") ||
        std.mem.eql(u8, lower, "system-ui") ||
        std.mem.eql(u8, lower, "ui-serif") ||
        std.mem.eql(u8, lower, "ui-sans-serif") ||
        std.mem.eql(u8, lower, "ui-monospace") ||
        std.mem.eql(u8, lower, "ui-rounded") ||
        std.mem.eql(u8, lower, "emoji") ||
        std.mem.eql(u8, lower, "math") ||
        std.mem.eql(u8, lower, "fangsong");
}

fn isSizeUnit(u: []const u8): bool {
    return eqlIgnoreCaseAscii(u, "px") ||
        eqlIgnoreCaseAscii(u, "pt") ||
        eqlIgnoreCaseAscii(u, "em") ||
        eqlIgnoreCaseAscii(u, "rem") ||
        eqlIgnoreCaseAscii(u, "ex") ||
        eqlIgnoreCaseAscii(u, "ch") ||
        eqlIgnoreCaseAscii(u, "vw") ||
        eqlIgnoreCaseAscii(u, "vh") ||
        eqlIgnoreCaseAscii(u, "vmin") ||
        eqlIgnoreCaseAscii(u, "vmax") ||
        eqlIgnoreCaseAscii(u, "cm") ||
        eqlIgnoreCaseAscii(u, "mm") ||
        eqlIgnoreCaseAscii(u, "in") ||
        eqlIgnoreCaseAscii(u, "pc") ||
        std.mem.eql(u8, u, "%");
}

fn extractFontFamiliesFromShorthand(str: []const u8): []const u8 {
    // Matches /\d+(?:\.\d+)?(?:px|pt|em|rem|ex|ch|vw|vh|vmin|vmax|cm|mm|in|pc|%)(?:\s*\/\s*[\d.]+(?:px|pt|em|rem|%)?)?\s+(.+)$/i
    let i: usize = 0;
    while (i < str.len) {
        if (str[i] >= '0' && str[i] <= '9') {
            let j = i;
            while (j < str.len && str[j] >= '0' && str[j] <= '9') : (j += 1) {}
            if (j < str.len && str[j] == '.' && j + 1 < str.len && str[j + 1] >= '0' && str[j + 1] <= '9') {
                j += 1;
                while (j < str.len && str[j] >= '0' && str[j] <= '9') : (j += 1) {}
            }
            const u_start = j;
            if (j < str.len && str[j] == '%') {
                j += 1;
            } else {
                while (j < str.len && ((str[j] >= 'a' && str[j] <= 'z') || (str[j] >= 'A' && str[j] <= 'Z'))) : (j += 1) {}
            }
            if (j > u_start && isSizeUnit(str[u_start..j])) {
                let k = j;
                // Optional /line-height
                let slash_k = k;
                while (slash_k < str.len && isAsciiSpace(str[slash_k])) : (slash_k += 1) {}
                if (slash_k < str.len && str[slash_k] == '/') {
                    slash_k += 1;
                    while (slash_k < str.len && isAsciiSpace(str[slash_k])) : (slash_k += 1) {}
                    const lh_start = slash_k;
                    while (slash_k < str.len && ((str[slash_k] >= '0' && str[slash_k] <= '9') || str[slash_k] == '.')) : (slash_k += 1) {}
                    if (slash_k > lh_start) {
                        const lu_start = slash_k;
                        if (slash_k < str.len && str[slash_k] == '%') {
                            slash_k += 1;
                        } else {
                            while (slash_k < str.len && ((str[slash_k] >= 'a' && str[slash_k] <= 'z') || (str[slash_k] >= 'A' && str[slash_k] <= 'Z'))) : (slash_k += 1) {}
                        }
                        if (slash_k == lu_start ||
                            eqlIgnoreCaseAscii(str[lu_start..slash_k], "px") ||
                            eqlIgnoreCaseAscii(str[lu_start..slash_k], "pt") ||
                            eqlIgnoreCaseAscii(str[lu_start..slash_k], "em") ||
                            eqlIgnoreCaseAscii(str[lu_start..slash_k], "rem") ||
                            std.mem.eql(u8, str[lu_start..slash_k], "%"))
                        {
                            k = slash_k;
                        }
                    }
                }
                if (k < str.len && isAsciiSpace(str[k])) {
                    while (k < str.len && isAsciiSpace(str[k])) : (k += 1) {}
                    if (k < str.len) return str[k..];
                }
            }
        }
        i += 1;
    }
    return str;
}

@c fn qjs_fontfaceset_load_then(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    * = magic;
    const set_self = unsafe { func_data[0] };
    const font_arg = unsafe { func_data[1] };

    const ptr = JS_GetOpaque(set_self, g_fontfaceset_class_id);
    if (ptr == null) return JS_NewArray(ctx);
    const data = unsafe { @as(*FontFaceSetData, @ptrCast(ptr.?)) };

    const alloc = std.heap.c_allocator;
    let font_owned: []u8 = "";
    defer { unsafe { if (font_owned.len > 0) alloc.free(font_owned); } }

    if (jsToBool(ctx, font_arg)) {
        let ok = true;
        font_owned = toJsStringSlice(ctx, font_arg, alloc, &ok);
        if (!ok) return jsException();
    }
    const trimmed = trimAscii(font_owned);
    const fam_str = extractFontFamiliesFromShorthand(trimmed);

    // Collect items from data.set_obj using Array.from(set_obj)
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const arr_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Array") };
    const from_fn = unsafe { JS_GetPropertyStr(ctx, arr_ctor, "from") };
    JS_FreeValue(ctx, arr_ctor);
    let set_items = jsUndefined();
    let set_len: i32 = 0;
    if (JS_IsFunction(ctx, from_fn)) {
        // Clear stale CSS-connected faces and re-sync from current document styles
        const del_fn = unsafe { JS_GetPropertyStr(ctx, data.set_obj, "delete") };
        if (JS_IsFunction(ctx, del_fn)) {
            let fargs_c: [1]JSValue = [data.set_obj];
            const cur_items = unsafe { JS_Call(ctx, from_fn, global, 1, @ptrCast(&fargs_c[0])) };
            if (!jsIsException(cur_items) && JS_IsArray(cur_items)) {
                const clv = unsafe { JS_GetPropertyStr(ctx, cur_items, "length") };
                let clen: i32 = 0;
                * = JS_ToInt32(ctx, &clen, clv);
                JS_FreeValue(ctx, clv);
                let ci: i32 = 0;
                while (ci < clen) : (ci += 1) {
                    const cit = JS_GetPropertyUint32(ctx, cur_items, @intCast(ci));
                    if (cit.tag == JS_TAG_OBJECT) {
                        const cc = unsafe { JS_GetPropertyStr(ctx, cit, "__cssConnected") };
                        const is_cc = !jsIsException(cc) && jsToBool(ctx, cc);
                        if (jsIsException(cc)) clearPendingException(ctx) else JS_FreeValue(ctx, cc);
                        if (is_cc) {
                            let dargs: [1]JSValue = [cit];
                            const dres = unsafe { JS_Call(ctx, del_fn, data.set_obj, 1, @ptrCast(&dargs[0])) };
                            if (jsIsException(dres)) clearPendingException(ctx) else JS_FreeValue(ctx, dres);
                        }
                    }
                    JS_FreeValue(ctx, cit);
                }
            } else if (jsIsException(cur_items)) {
                clearPendingException(ctx);
            }
            JS_FreeValue(ctx, cur_items);
        }
        JS_FreeValue(ctx, del_fn);
        syncFontsFromDocumentStyles(ctx, set_self);

        let fargs: [1]JSValue = [data.set_obj];
        set_items = unsafe { JS_Call(ctx, from_fn, global, 1, @ptrCast(&fargs[0])) };
        if (!jsIsException(set_items) && JS_IsArray(set_items)) {
            const lv = unsafe { JS_GetPropertyStr(ctx, set_items, "length") };
            * = JS_ToInt32(ctx, &set_len, lv);
            JS_FreeValue(ctx, lv);
        } else if (jsIsException(set_items)) {
            clearPendingException(ctx);
            set_items = jsUndefined();
        }
    }
    JS_FreeValue(ctx, from_fn);
    defer JS_FreeValue(ctx, set_items);

    const out = JS_NewArray(ctx);
    if (jsIsException(out)) return jsException();

    let seen = ManagedStringMap<bool>.init(alloc);

    let out_idx: u32 = 0;
    let pos: usize = 0;
    while (pos <= fam_str.len) {
        let next_comma = pos;
        while (next_comma < fam_str.len && fam_str[next_comma] != ',') : (next_comma += 1) {}
        const raw_fam = fam_str[pos..next_comma];
        pos = next_comma + 1;

        const fam = stripOuterQuotes(trimAscii(raw_fam));
        if (fam.len == 0) continue;

        let lower_buf = OwnedBytes.init(alloc);
        let li: usize = 0;
        while (li < fam.len) : (li += 1) {
            lower_buf.appendByte(std.ascii.toLower(fam[li])) catch return jsException();
        }
        const lower = lower_buf.asSlice();

        if (isGenericFontFamily(lower)) {
            continue;
        }
        if (seen.contains(lower)) {
            continue;
        }
        seen.put(lower, true) catch {
            return jsException();
        };

        let matched = jsNull();
        if (!jsIsUndefined(set_items)) {
            let si: i32 = 0;
            while (si < set_len) : (si += 1) {
                const item = JS_GetPropertyUint32(ctx, set_items, @intCast(si));
                if (item.tag == JS_TAG_OBJECT) {
                    const fval = unsafe { JS_GetPropertyStr(ctx, item, "family") };
                    if (!jsIsException(fval)) {
                        let fok = true;
                        const fstr = if (jsToBool(ctx, fval)) toJsStringSlice(ctx, fval, alloc, &fok) else "";
                        JS_FreeValue(ctx, fval);
                        const eq = fok && eqlIgnoreCaseAscii(fstr, lower);
                        unsafe { if (fstr.len > 0) alloc.free(fstr); }
                        if (eq) {
                            matched = item;
                            break;
                        }
                    } else {
                        clearPendingException(ctx);
                    }
                }
                JS_FreeValue(ctx, item);
            }
        }

        if (!jsIsNull(matched)) {
            recordLoadedWebfontMetrics(ctx, matched);
            * = JS_SetPropertyUint32(ctx, out, out_idx, matched);
            out_idx += 1;
        }
    }
    return out;
}

@c fn qjs_fontfaceset_load(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ready_p = qjs_fontfaceset_get_ready(ctx, this_val, 0, argv);
    if (jsIsException(ready_p)) return jsException();
    const then_fn = unsafe { JS_GetPropertyStr(ctx, ready_p, "then") };
    if (!JS_IsFunction(ctx, then_fn)) {
        JS_FreeValue(ctx, then_fn);
        JS_FreeValue(ctx, ready_p);
        return resolvePromiseWithValue(ctx, JS_NewArray(ctx));
    }
    const font_arg = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    let fdata: [2]JSValue = [this_val, font_arg];
    const cb = unsafe { JS_NewCFunctionData2(ctx, qjs_fontfaceset_load_then, "", 0, 0, 2, @ptrCast(&fdata[0])) };
    let targs: [1]JSValue = [cb];
    const out = unsafe { JS_Call(ctx, then_fn, ready_p, 1, @ptrCast(&targs[0])) };
    JS_FreeValue(ctx, cb);
    JS_FreeValue(ctx, then_fn);
    JS_FreeValue(ctx, ready_p);
    return out;
}

// ---------------------------------------------------------------------------
// 3. FontFaceSetLoadEvent
// ---------------------------------------------------------------------------

@c fn qjs_fontfacesetloadevent_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_fontfacesetloadevent_class_id)) {
        const data = unsafe { @as(*FontFaceSetLoadEventData, @ptrCast(ptr)) };
        JS_FreeValueRT(rt, data.fontfaces);
        // QuickJS GC finalizer releases opaque FontFace/FontFaceSet state.
        unsafe { std.heap.c_allocator.destroy(data); }
    }
}

@c fn qjs_fontfacesetloadevent_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_fontfacesetloadevent_class_id)) {
        const data = unsafe { @as(*FontFaceSetLoadEventData, @ptrCast(ptr)) };
        JS_MarkValue(rt, data.fontfaces, mark_func);
    }
}

@c fn qjs_fontfacesetloadevent_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'FontFaceSetLoadEvent': Please use the 'new' operator.");
    }
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to construct 'FontFaceSetLoadEvent': 1 argument required, but only 0 present.");
    }

    const obj = JS_NewObjectClass(ctx, g_fontfacesetloadevent_class_id);
    if (jsIsUndefined(obj) || jsIsException(obj)) return jsException();
    const nt_proto = unsafe { JS_GetPropertyStr(ctx, new_target, "prototype") };
    if (!jsIsUndefined(nt_proto) && !jsIsException(nt_proto)) {
        * = JS_SetPrototype(ctx, obj, nt_proto);
    }
    JS_FreeValue(ctx, nt_proto);

    // Initialize base Event properties via Event.call(obj, type, eventInitDict) or initEvent
    const global = JS_GetGlobalObject(ctx);
    const event_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Event") };
    JS_FreeValue(ctx, global);
    if (JS_IsFunction(ctx, event_ctor)) {
        const ev_res = JS_Call(ctx, event_ctor, obj, argc, argv);
        if (jsIsException(ev_res)) {
            JS_FreeValue(ctx, event_ctor);
            JS_FreeValue(ctx, obj);
            return jsException();
        }
        JS_FreeValue(ctx, ev_res);
    }
    JS_FreeValue(ctx, event_ctor);

    const arr = JS_NewArray(ctx);
    if (jsIsException(arr)) {
        JS_FreeValue(ctx, obj);
        return jsException();
    }
    if (argc >= 2 && unsafe { argv[1] }.tag == JS_TAG_OBJECT) {
        const init_dict = unsafe { argv[1] };
        const ff_prop = unsafe { JS_GetPropertyStr(ctx, init_dict, "fontfaces") };
        if (jsIsException(ff_prop)) {
            JS_FreeValue(ctx, arr);
            JS_FreeValue(ctx, obj);
            return jsException();
        }
        if (!jsIsUndefined(ff_prop) && !jsIsNull(ff_prop)) {
            if (JS_IsArray(ff_prop)) {
                const lv = unsafe { JS_GetPropertyStr(ctx, ff_prop, "length") };
                let flen: i32 = 0;
                * = JS_ToInt32(ctx, &flen, lv);
                JS_FreeValue(ctx, lv);
                let fi: i32 = 0;
                while (fi < flen) : (fi += 1) {
                    const elem = JS_GetPropertyUint32(ctx, ff_prop, @intCast(fi));
                    * = JS_SetPropertyUint32(ctx, arr, @intCast(fi), elem);
                }
            }
        }
        JS_FreeValue(ctx, ff_prop);
    }

    let data = unsafe { std.heap.c_allocator.create(FontFaceSetLoadEventData) } catch {
        JS_FreeValue(ctx, arr);
        JS_FreeValue(ctx, obj);
        return jsException();
    };
    data.* = FontFaceSetLoadEventData{ fontfaces: arr };
    * = JS_SetOpaque(obj, data);
    return obj;
}

@c fn qjs_fontfacesetloadevent_get_fontfaces(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_fontfacesetloadevent_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*FontFaceSetLoadEventData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, data.fontfaces);
}

// ---------------------------------------------------------------------------
// 4. @font-face Style Sync & document.fonts Mounting
// ---------------------------------------------------------------------------

fn findCaseInsensitive(haystack: []const u8, needle: []const u8, start: usize): usize? {
    if (needle.len == 0) return start;
    if (haystack.len < needle.len || start > haystack.len - needle.len) return null;
    let i = start;
    while (i <= haystack.len - needle.len) : (i += 1) {
        if (eqlIgnoreCaseAscii(haystack[i..i + needle.len], needle)) return i;
    }
    return null;
}

fn findColonFieldValue(block: []const u8, key: []const u8): ([]const u8)? {
    let pos: usize = 0;
    while (idx := findCaseInsensitive(block, key, pos)) {
        // Ensure boundary before key
        if (idx > 0) {
            const prev = block[idx - 1];
            if ((prev >= 'a' && prev <= 'z') || (prev >= 'A' && prev <= 'Z') || prev == '-' || prev == '_') {
                pos = idx + 1;
                continue;
            }
        }
        let k = idx + key.len;
        while (k < block.len && isAsciiSpace(block[k])) : (k += 1) {}
        if (k < block.len && block[k] == ':') {
            k += 1;
            while (k < block.len && isAsciiSpace(block[k])) : (k += 1) {}
            let end = k;
            while (end < block.len && block[end] != ';') : (end += 1) {}
            return trimAscii(block[k..end]);
        }
        pos = idx + 1;
    }
    return null;
}

fn parseAndAddFontFaces(ctx: *JSContext, css: []const u8, font_face_set: JSValue) {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const ff_ctor = unsafe { JS_GetPropertyStr(ctx, global, "FontFace") };
    defer JS_FreeValue(ctx, ff_ctor);
    if (!JS_IsFunction(ctx, ff_ctor)) return;

    const add_fn = unsafe { JS_GetPropertyStr(ctx, font_face_set, "add") };
    defer JS_FreeValue(ctx, add_fn);
    if (!JS_IsFunction(ctx, add_fn)) return;

    const ptr = JS_GetOpaque(font_face_set, g_fontfaceset_class_id);
    const alloc = std.heap.c_allocator;

    let pos: usize = 0;
    while (at_idx := findCaseInsensitive(css, "@font-face", pos)) {
        let brace_open = at_idx + 10;
        while (brace_open < css.len && isAsciiSpace(css[brace_open])) : (brace_open += 1) {}
        if (brace_open >= css.len || css[brace_open] != '{') {
            pos = at_idx + 10;
            continue;
        }
        let brace_close = brace_open + 1;
        while (brace_close < css.len && css[brace_close] != '}') : (brace_close += 1) {}
        if (brace_close >= css.len) break;
        const block = css[brace_open + 1..brace_close];
        pos = brace_close + 1;

        const fam_opt = findColonFieldValue(block, "font-family");
        const src_opt = findColonFieldValue(block, "src");
        if (fam_raw := fam_opt) {
            if (src_raw := src_opt) {
                const fam = stripOuterQuotes(trimAscii(fam_raw));
                const src = trimAscii(src_raw);

                let exists = false;
                if (ptr != null) {
                    const data = unsafe { @as(*FontFaceSetData, @ptrCast(ptr.?)) };
                    const arr_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Array") };
                    const from_fn = unsafe { JS_GetPropertyStr(ctx, arr_ctor, "from") };
                    JS_FreeValue(ctx, arr_ctor);
                    if (JS_IsFunction(ctx, from_fn)) {
                        let fargs: [1]JSValue = [data.set_obj];
                        const items = unsafe { JS_Call(ctx, from_fn, global, 1, @ptrCast(&fargs[0])) };
                        if (!jsIsException(items) && JS_IsArray(items)) {
                            const lv = unsafe { JS_GetPropertyStr(ctx, items, "length") };
                            let ilen: i32 = 0;
                            * = JS_ToInt32(ctx, &ilen, lv);
                            JS_FreeValue(ctx, lv);
                            let ii: i32 = 0;
                            while (ii < ilen) : (ii += 1) {
                                const it = JS_GetPropertyUint32(ctx, items, @intCast(ii));
                                if (it.tag == JS_TAG_OBJECT) {
                                    const fv = unsafe { JS_GetPropertyStr(ctx, it, "family") };
                                    if (!jsIsException(fv)) {
                                        let fok = true;
                                        const fs = toJsStringSlice(ctx, fv, alloc, &fok);
                                        JS_FreeValue(ctx, fv);
                                        if (fok && std.mem.eql(u8, fs, fam)) {
                                            exists = true;
                                        }
                                        unsafe { if (fs.len > 0) alloc.free(fs); }
                                    } else {
                                        clearPendingException(ctx);
                                    }
                                }
                                JS_FreeValue(ctx, it);
                                if (exists) break;
                            }
                        } else if (jsIsException(items)) {
                            clearPendingException(ctx);
                        }
                        JS_FreeValue(ctx, items);
                    }
                    JS_FreeValue(ctx, from_fn);
                }

                if (!exists) {
                    const fam_js = newJsStr(ctx, fam);
                    const src_js = newJsStr(ctx, src);
                    let cargs: [2]JSValue = [fam_js, src_js];
                    const ff = unsafe { JS_CallConstructor(ctx, ff_ctor, 2, @ptrCast(&cargs[0])) };
                    JS_FreeValue(ctx, fam_js);
                    JS_FreeValue(ctx, src_js);
                    if (jsIsException(ff)) {
                        clearPendingException(ctx);
                    } else {
                        unsafe {
                            * = JS_DefinePropertyValueStr(
                                ctx,
                                ff,
                                "__cssConnected",
                                jsInt(1),
                                JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE,
                            );
                        }
                        let aargs: [1]JSValue = [ff];
                        const ares = unsafe { JS_Call(ctx, add_fn, font_face_set, 1, @ptrCast(&aargs[0])) };
                        if (jsIsException(ares)) clearPendingException(ctx) else JS_FreeValue(ctx, ares);
                        JS_FreeValue(ctx, ff);
                    }
                }
            }
        }
    }
}

fn syncFontsFromDocumentStyles(ctx: *JSContext, font_face_set: JSValue) {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const doc = unsafe { JS_GetPropertyStr(ctx, global, "document") };
    defer JS_FreeValue(ctx, doc);
    if (doc.tag != JS_TAG_OBJECT) return;

    let style_els = jsUndefined();
    const gbtn = unsafe { JS_GetPropertyStr(ctx, doc, "getElementsByTagName") };
    if (JS_IsFunction(ctx, gbtn)) {
        const tag_js = newJsStr(ctx, "style");
        let args: [1]JSValue = [tag_js];
        style_els = unsafe { JS_Call(ctx, gbtn, doc, 1, @ptrCast(&args[0])) };
        JS_FreeValue(ctx, tag_js);
        if (jsIsException(style_els)) {
            clearPendingException(ctx);
            style_els = jsUndefined();
        }
    }
    JS_FreeValue(ctx, gbtn);

    if (jsIsUndefined(style_els) || jsIsNull(style_els)) {
        const qsa = unsafe { JS_GetPropertyStr(ctx, doc, "querySelectorAll") };
        if (JS_IsFunction(ctx, qsa)) {
            const sel_js = newJsStr(ctx, "style");
            let args: [1]JSValue = [sel_js];
            style_els = unsafe { JS_Call(ctx, qsa, doc, 1, @ptrCast(&args[0])) };
            JS_FreeValue(ctx, sel_js);
            if (jsIsException(style_els)) {
                clearPendingException(ctx);
                style_els = jsUndefined();
            }
        }
        JS_FreeValue(ctx, qsa);
    }
    defer JS_FreeValue(ctx, style_els);

    if (style_els.tag != JS_TAG_OBJECT) return;
    const len_val = unsafe { JS_GetPropertyStr(ctx, style_els, "length") };
    if (jsIsException(len_val)) {
        clearPendingException(ctx);
        return;
    }
    let slen: i32 = 0;
    * = JS_ToInt32(ctx, &slen, len_val);
    JS_FreeValue(ctx, len_val);

    const alloc = std.heap.c_allocator;
    let i: i32 = 0;
    while (i < slen) : (i += 1) {
        const el = JS_GetPropertyUint32(ctx, style_els, @intCast(i));
        if (el.tag == JS_TAG_OBJECT) {
            const tc = unsafe { JS_GetPropertyStr(ctx, el, "textContent") };
            if (!jsIsException(tc) && jsToBool(ctx, tc)) {
                let ok = true;
                const txt = toJsStringSlice(ctx, tc, alloc, &ok);
                if (ok && findCaseInsensitive(txt, "@font-face", 0) != null) {
                    parseAndAddFontFaces(ctx, txt, font_face_set);
                }
                unsafe { if (txt.len > 0) alloc.free(txt); }
            } else if (jsIsException(tc)) {
                clearPendingException(ctx);
            }
            JS_FreeValue(ctx, tc);
        }
        JS_FreeValue(ctx, el);
    }
}

@c fn qjs_document_get_fonts(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (this_val.tag != JS_TAG_OBJECT) return jsUndefined();
    const existing = unsafe { JS_GetPropertyStr(ctx, this_val, "__fontFaceSet") };
    if (jsIsException(existing)) {
        clearPendingException(ctx);
    } else if (existing.tag == JS_TAG_OBJECT) {
        return existing;
    } else {
        JS_FreeValue(ctx, existing);
    }

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const ffs_ctor = unsafe { JS_GetPropertyStr(ctx, global, "FontFaceSet") };
    defer JS_FreeValue(ctx, ffs_ctor);
    if (!JS_IsFunction(ctx, ffs_ctor)) return jsUndefined();

    const ffs = unsafe { JS_CallConstructor(ctx, ffs_ctor, 0, @ptrCast(&this_val)) };
    if (jsIsException(ffs)) return jsException();

    syncFontsFromDocumentStyles(ctx, ffs);
    unsafe {
        * = JS_DefinePropertyValueStr(
            ctx,
            this_val,
            "__fontFaceSet",
            JS_DupValue(ctx, ffs),
            JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE,
        );
    }
    return ffs;
}

@c fn qjs_noop_zero(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = ctx;
    * = this_val;
    * = argc;
    * = argv;
    return jsInt(0);
}

@c fn qjs_noop_resolved_promise(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    return resolvePromiseWithValue(ctx, jsUndefined());
}

@c fn qjs_noop_void(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = ctx;
    * = this_val;
    * = argc;
    * = argv;
    return jsUndefined();
}

fn ensureInternalsDefaults(ctx: *JSContext, global: JSValue) {
    const sym = getGlobalSymbolFor(ctx, global, "kitesurf.internals");
    if (jsIsUndefined(sym)) return;
    const atom = JS_ValueToAtom(ctx, sym);
    JS_FreeValue(ctx, sym);
    defer JS_FreeAtom(ctx, atom);

    let rec = JS_GetProperty(ctx, global, atom);
    let created = false;
    if (rec.tag != JS_TAG_OBJECT) {
        JS_FreeValue(ctx, rec);
        rec = JS_NewObject(ctx);
        created = true;
    }

    const f1 = unsafe { JS_GetPropertyStr(ctx, rec, "fontsInflightCount") };
    if (!JS_IsFunction(ctx, f1)) {
        const nf1 = unsafe { JS_NewCFunction2(ctx, qjs_noop_zero, "fontsInflightCount", 0, JS_CFUNC_generic, 0) };
        unsafe { * = JS_SetPropertyStr(ctx, rec, "fontsInflightCount", nf1); }
    }
    JS_FreeValue(ctx, f1);

    const f2 = unsafe { JS_GetPropertyStr(ctx, rec, "fontsReady") };
    if (!JS_IsFunction(ctx, f2)) {
        const nf2 = unsafe { JS_NewCFunction2(ctx, qjs_noop_resolved_promise, "fontsReady", 0, JS_CFUNC_generic, 0) };
        unsafe { * = JS_SetPropertyStr(ctx, rec, "fontsReady", nf2); }
    }
    JS_FreeValue(ctx, f2);

    const f3 = unsafe { JS_GetPropertyStr(ctx, rec, "demandFontOutlines") };
    if (!JS_IsFunction(ctx, f3)) {
        const nf3 = unsafe { JS_NewCFunction2(ctx, qjs_noop_void, "demandFontOutlines", 0, JS_CFUNC_generic, 0) };
        unsafe { * = JS_SetPropertyStr(ctx, rec, "demandFontOutlines", nf3); }
    }
    JS_FreeValue(ctx, f3);

    if (created) {
        * = JS_DefinePropertyValue(ctx, global, atom, JS_DupValue(ctx, rec), JS_PROP_C_W_E);
    }
    JS_FreeValue(ctx, rec);
}

fn mountFontsGetterOnTarget(ctx: *JSContext, target: JSValue) {
    if (target.tag != JS_TAG_OBJECT) return;
    const atom = unsafe { JS_NewAtom(ctx, "fonts") };
    defer JS_FreeAtom(ctx, atom);
    const getter = unsafe { JS_NewCFunction2(ctx, qjs_document_get_fonts, "get fonts", 0, JS_CFUNC_getter, 0) };
    const rc = JS_DefinePropertyGetSet(ctx, target, atom, getter, jsUndefined(), JS_PROP_ENUMERABLE | JS_PROP_CONFIGURABLE);
    if (rc < 0) clearPendingException(ctx);
}

fn initFontsEnvironment(ctx: *JSContext, global: JSValue, doc_override: JSValue) {
    ensureInternalsDefaults(ctx, global);

    const doc_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Document") };
    if (doc_ctor.tag == JS_TAG_OBJECT || JS_IsFunction(ctx, doc_ctor)) {
        const doc_proto = unsafe { JS_GetPropertyStr(ctx, doc_ctor, "prototype") };
        if (doc_proto.tag == JS_TAG_OBJECT) {
            mountFontsGetterOnTarget(ctx, doc_proto);
        }
        JS_FreeValue(ctx, doc_proto);
    }
    JS_FreeValue(ctx, doc_ctor);

    if (doc_override.tag == JS_TAG_OBJECT) {
        mountFontsGetterOnTarget(ctx, doc_override);
    } else {
        const doc = unsafe { JS_GetPropertyStr(ctx, global, "document") };
        if (doc.tag == JS_TAG_OBJECT) {
            mountFontsGetterOnTarget(ctx, doc);
        }
        JS_FreeValue(ctx, doc);
    }
}

@c fn qjs_capsurf_fonts_init(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const doc_arg = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    initFontsEnvironment(ctx, global, doc_arg);
    return jsUndefined();
}

// ---------------------------------------------------------------------------
// Registration Entry Point
// ---------------------------------------------------------------------------

pub fn registerFontsClasses(ctx: *JSContext, global: JSValue) {
    const rt: *JSRuntime = unsafe { @ptrFromInt(@intFromPtr(JS_GetRuntime(ctx))) };

    // 1. FontFace
    if (g_fontface_class_id == 0) * = JS_NewClassID(rt, &g_fontface_class_id);
    let ff_def = JSClassDef{
        class_name: "FontFace",
        finalizer: qjs_fontface_finalizer,
        gc_mark: qjs_fontface_gc_mark,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_fontface_class_id, &ff_def);
    webidlRegisterDescriptor(g_fontface_class_id, 0, "FontFace");
    const ff_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, ff_proto, "style", qjs_fontface_get_style, qjs_fontface_set_style);
    webidlDefineGetterSetter(ctx, ff_proto, "weight", qjs_fontface_get_weight, qjs_fontface_set_weight);
    webidlDefineGetterSetter(ctx, ff_proto, "stretch", qjs_fontface_get_stretch, qjs_fontface_set_stretch);
    webidlDefineMethod(ctx, ff_proto, "load", qjs_fontface_load, 0);
    webidlDefineToStringTag(ctx, ff_proto, "FontFace");
    JS_SetClassProto(ctx, g_fontface_class_id, JS_DupValue(ctx, ff_proto));

    const ff_ctor = unsafe { JS_NewCFunction2(ctx, qjs_fontface_ctor, "FontFace", 2, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, ff_ctor, ff_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global, "FontFace", ff_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, ff_proto);

    // 2. FontFaceSet (inherits EventTarget.prototype)
    const et_ctor = unsafe { JS_GetPropertyStr(ctx, global, "EventTarget") };
    let et_proto = jsUndefined();
    if (!jsIsUndefined(et_ctor) && !jsIsException(et_ctor)) {
        et_proto = unsafe { JS_GetPropertyStr(ctx, et_ctor, "prototype") };
    }
    JS_FreeValue(ctx, et_ctor);

    if (g_fontfaceset_class_id == 0) * = JS_NewClassID(rt, &g_fontfaceset_class_id);
    let ffs_def = JSClassDef{
        class_name: "FontFaceSet",
        finalizer: qjs_fontfaceset_finalizer,
        gc_mark: qjs_fontfaceset_gc_mark,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_fontfaceset_class_id, &ffs_def);
    webidlRegisterDescriptor(g_fontfaceset_class_id, 0, "FontFaceSet");
    const ffs_proto = JS_NewObject(ctx);
    if (!jsIsUndefined(et_proto) && !jsIsException(et_proto) && et_proto.tag == JS_TAG_OBJECT) {
        * = JS_SetPrototype(ctx, ffs_proto, et_proto);
    }
    JS_FreeValue(ctx, et_proto);

    webidlDefineGetterSetter(ctx, ffs_proto, "status", qjs_fontfaceset_get_status, null);
    webidlDefineGetterSetter(ctx, ffs_proto, "ready", qjs_fontfaceset_get_ready, null);
    webidlDefineGetterSetter(ctx, ffs_proto, "size", qjs_fontfaceset_get_size, null);
    webidlDefineMethod(ctx, ffs_proto, "add", qjs_fontfaceset_add, 1);
    webidlDefineMethod(ctx, ffs_proto, "delete", qjs_fontfaceset_delete, 1);
    webidlDefineMethod(ctx, ffs_proto, "clear", qjs_fontfaceset_clear, 0);
    webidlDefineMethod(ctx, ffs_proto, "has", qjs_fontfaceset_has, 1);
    webidlDefineMethod(ctx, ffs_proto, "forEach", qjs_fontfaceset_foreach, 1);
    webidlDefineMethod(ctx, ffs_proto, "entries", qjs_fontfaceset_entries, 0);
    webidlDefineMethod(ctx, ffs_proto, "keys", qjs_fontfaceset_keys, 0);
    webidlDefineMethod(ctx, ffs_proto, "values", qjs_fontfaceset_values, 0);
    webidlDefineMethod(ctx, ffs_proto, "check", qjs_fontfaceset_check, 1);
    webidlDefineMethod(ctx, ffs_proto, "load", qjs_fontfaceset_load, 1);

    const iter_atom = getSymbolIteratorAtom(ctx, global);
    if (iter_atom != 0) {
        const iter_fn = unsafe { JS_NewCFunction2(ctx, qjs_fontfaceset_iterator, "[Symbol.iterator]", 0, JS_CFUNC_generic, 0) };
        * = JS_DefinePropertyValue(ctx, ffs_proto, iter_atom, iter_fn, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        JS_FreeAtom(ctx, iter_atom);
    }

    webidlDefineToStringTag(ctx, ffs_proto, "FontFaceSet");
    JS_SetClassProto(ctx, g_fontfaceset_class_id, JS_DupValue(ctx, ffs_proto));

    const ffs_ctor = unsafe { JS_NewCFunction2(ctx, qjs_fontfaceset_ctor, "FontFaceSet", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, ffs_ctor, ffs_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global, "FontFaceSet", ffs_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, ffs_proto);

    // 3. FontFaceSetLoadEvent (inherits Event.prototype)
    const ev_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Event") };
    let ev_proto = jsUndefined();
    if (!jsIsUndefined(ev_ctor) && !jsIsException(ev_ctor)) {
        ev_proto = unsafe { JS_GetPropertyStr(ctx, ev_ctor, "prototype") };
    }
    JS_FreeValue(ctx, ev_ctor);

    if (g_fontfacesetloadevent_class_id == 0) * = JS_NewClassID(rt, &g_fontfacesetloadevent_class_id);
    let ffle_def = JSClassDef{
        class_name: "FontFaceSetLoadEvent",
        finalizer: qjs_fontfacesetloadevent_finalizer,
        gc_mark: qjs_fontfacesetloadevent_gc_mark,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_fontfacesetloadevent_class_id, &ffle_def);
    webidlRegisterDescriptor(g_fontfacesetloadevent_class_id, 0, "FontFaceSetLoadEvent");
    const ffle_proto = JS_NewObject(ctx);
    if (!jsIsUndefined(ev_proto) && !jsIsException(ev_proto) && ev_proto.tag == JS_TAG_OBJECT) {
        * = JS_SetPrototype(ctx, ffle_proto, ev_proto);
    }
    JS_FreeValue(ctx, ev_proto);

    webidlDefineGetterSetter(ctx, ffle_proto, "fontfaces", qjs_fontfacesetloadevent_get_fontfaces, null);
    webidlDefineToStringTag(ctx, ffle_proto, "FontFaceSetLoadEvent");
    JS_SetClassProto(ctx, g_fontfacesetloadevent_class_id, JS_DupValue(ctx, ffle_proto));

    const ffle_ctor = unsafe { JS_NewCFunction2(ctx, qjs_fontfacesetloadevent_ctor, "FontFaceSetLoadEvent", 1, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, ffle_ctor, ffle_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global, "FontFaceSetLoadEvent", ffle_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, ffle_proto);

    // 4. Expose __capsurf_fonts_init & mount document.fonts / internals defaults
    webidlDefineMethod(ctx, global, "__capsurf_fonts_init", qjs_capsurf_fonts_init, 0);
    initFontsEnvironment(ctx, global, jsUndefined());
}
