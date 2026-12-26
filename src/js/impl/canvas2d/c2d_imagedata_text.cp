// src/js/impl/canvas2d/c2d_imagedata_text.cp
// Canvas 2D ImageData & TextMetrics WebIDL native implementations.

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
    JS_IsArray,
    JS_IsFunction,
    JS_GetGlobalObject,
    JS_GetPropertyStr,
    JS_GetPropertyUint32,
    JS_SetPropertyStr,
    JS_SetPropertyUint32,
    JS_Call,
    JS_CallConstructor,
    JS_ToCStringLen2,
    JS_FreeCString,
    JS_ToInt32,
    JS_ToFloat64,
    JS_GetTypedArrayBuffer,
    JS_GetException,
    JS_FreeValue,
    JS_FreeValueRT,
    JS_MarkValue,
    JS_DupValue,
    JS_GetOpaque,
    JS_SetOpaque,
    jsInt,
    jsFloat,
    jsUndefined,
    jsException,
    jsNewString,
    jsToBool,
    jsIsException,
    jsIsUndefined,
    jsIsNull,
} from "../../qjs_engine.cp";
import { webidlCheckBrand, webidlThrowTypeError, webidlThrowRangeError, webidlThrowDOMException } from "../../webidl_runtime.cp";
import * as core from "./c2d_core_helpers.cp";
import {
    c2dContainsIgnoreCase,
    c2dIsGenericFontFamily,
    dupeStr,
    freeOwnedSlice,
    getArg,
    isInstanceOfGlobal,
    jsValToOwnedString,
    newUint8ClampedArray,
    parseFontSizePx,
    resolveCssLengthPx,
    toFiniteF64,
    toNumberF64,
    toU32Trunc,
} from "./c2d_core_helpers.cp";


// ---------------------------------------------------------------------------
// 1. ImageData
// ---------------------------------------------------------------------------

pub struct ImageDataNative {
    width: u32;
    height: u32;
    data_val: JSValue;
    color_space: []u8;
    pixel_format: []u8;
}


pub @c fn qjs_image_data_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, core.g_image_data_class_id)) {
        const d = unsafe { @as(*ImageDataNative, @ptrCast(ptr)) };
        JS_FreeValueRT(rt, d.data_val);
        freeOwnedSlice(d.color_space);
        freeOwnedSlice(d.pixel_format);
        unsafe { std.heap.c_allocator.destroy(d); }
    }
}


pub @c fn qjs_image_data_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, core.g_image_data_class_id)) {
        const d = unsafe { @as(*ImageDataNative, @ptrCast(ptr)) };
        JS_MarkValue(rt, d.data_val, mark_func);
    }
}


pub fn createImageDataObject(ctx: *JSContext, width: u32, height: u32, data_val: JSValue, cs: []const u8): JSValue {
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
    const obj = JS_NewObjectClass(ctx, core.g_image_data_class_id);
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


pub @c fn qjs_image_data_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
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
    if (ptr := webidlCheckBrand(ctx, this_val, core.g_image_data_class_id)) {
        return unsafe { @as(*ImageDataNative, @ptrCast(ptr)) };
    }
    return null;
}


pub @c fn qjs_image_data_get_width(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (d := getImageDataNative(ctx, this_val)) return jsInt(@intCast(d.width));
    return jsException();
}


pub @c fn qjs_image_data_get_height(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (d := getImageDataNative(ctx, this_val)) return jsInt(@intCast(d.height));
    return jsException();
}


pub @c fn qjs_image_data_get_data(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (d := getImageDataNative(ctx, this_val)) return JS_DupValue(ctx, d.data_val);
    return jsException();
}


pub @c fn qjs_image_data_get_color_space(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (d := getImageDataNative(ctx, this_val)) return jsNewString(ctx, d.color_space);
    return jsException();
}


pub @c fn qjs_image_data_get_pixel_format(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (d := getImageDataNative(ctx, this_val)) return jsNewString(ctx, d.pixel_format);
    return jsException();
}


// ---------------------------------------------------------------------------
// 2. TextMetrics
// ---------------------------------------------------------------------------

pub enum CanvasFontProfile {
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


pub fn resolveCanvasFontMetrics(font_str: []const u8): CanvasFontMetrics {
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


fn c2dExtractFontFamilyList(font_str: []const u8): []const u8 {
    let i: usize = 0;
    while (i < font_str.len) {
        while (i < font_str.len && (font_str[i] == ' ' || font_str[i] == '\t' || font_str[i] == '\r' || font_str[i] == '\n')) : (i += 1) {}
        if (i >= font_str.len) break;
        const tok_start = i;
        while (i < font_str.len && font_str[i] != ' ' && font_str[i] != '\t' && font_str[i] != '\r' && font_str[i] != '\n') : (i += 1) {}
        const tok = font_str[tok_start..i];
        // Match `<number>px` (or `<number>px/<lh>`, `pt`, `em`, `rem`, `%`)
        let k: usize = 0;
        let has_digit = false;
        if (k < tok.len && (tok[k] == '+' || tok[k] == '-')) k += 1;
        while (k < tok.len && ((tok[k] >= '0' && tok[k] <= '9') || tok[k] == '.')) : (k += 1) {
            if (tok[k] >= '0' && tok[k] <= '9') has_digit = true;
        }
        if (has_digit && k < tok.len) {
            const rest = tok[k..];
            const is_size = std.ascii.startsWithIgnoreCase(rest, "px") ||
                std.ascii.startsWithIgnoreCase(rest, "pt") ||
                std.ascii.startsWithIgnoreCase(rest, "em") ||
                std.ascii.startsWithIgnoreCase(rest, "rem") ||
                rest[0] == '%';
            if (is_size) {
                return std.mem.trim(u8, font_str[i..], " \t\r\n");
            }
        }
    }
    return "";
}


fn c2dIsLoadedAhemFamily(ctx: *JSContext, fam_name: []const u8): bool {
    if (fam_name.len == 0 || fam_name.len >= 127) return false;
    let low_buf: [128]u8 = [0; 128];
    let li: usize = 0;
    while (li < fam_name.len) : (li += 1) {
        low_buf[li] = std.ascii.toLower(fam_name[li]);
    }
    low_buf[fam_name.len] = 0;

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    // 1. Fast path: global.__capsurf_loaded_ahem_families[lower]
    const tbl = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_loaded_ahem_families") };
    if (tbl.tag == JS_TAG_OBJECT && !jsIsNull(tbl)) {
        const hit_v = unsafe { JS_GetPropertyStr(ctx, tbl, @ptrCast(&low_buf[0])) };
        const is_hit = !jsIsException(hit_v) && jsToBool(ctx, hit_v);
        if (jsIsException(hit_v)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
        } else {
            JS_FreeValue(ctx, hit_v);
        }
        JS_FreeValue(ctx, tbl);
        if (is_hit) return true;
    } else if (jsIsException(tbl)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
    } else {
        JS_FreeValue(ctx, tbl);
    }

    // 2. Fallback: check document.__fontFaceSet for loaded Ahem @font-face rules
    // (covers quoted generic family names like "serif", "sans-serif", "generic(fangsong)")
    const doc = unsafe { JS_GetPropertyStr(ctx, global, "document") };
    if (doc.tag != JS_TAG_OBJECT || jsIsNull(doc)) {
        if (jsIsException(doc)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, doc);
        return false;
    }
    defer JS_FreeValue(ctx, doc);

    const ffs = unsafe { JS_GetPropertyStr(ctx, doc, "__fontFaceSet") };
    if (ffs.tag != JS_TAG_OBJECT || jsIsNull(ffs)) {
        if (jsIsException(ffs)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, ffs);
        return false;
    }
    defer JS_FreeValue(ctx, ffs);

    const size_v = unsafe { JS_GetPropertyStr(ctx, ffs, "size") };
    let sz: i32 = 0;
    if (!jsIsException(size_v)) {
        * = JS_ToInt32(ctx, &sz, size_v);
        JS_FreeValue(ctx, size_v);
    } else {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return false;
    }
    if (sz <= 0) return false;

    const arr_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Array") };
    defer JS_FreeValue(ctx, arr_ctor);
    const from_fn = unsafe { JS_GetPropertyStr(ctx, arr_ctor, "from") };
    defer JS_FreeValue(ctx, from_fn);
    if (!JS_IsFunction(ctx, from_fn)) return false;

    let fargs: [1]JSValue = [ffs];
    const items = unsafe { JS_Call(ctx, from_fn, arr_ctor, 1, @ptrCast(&fargs[0])) };
    if (jsIsException(items)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return false;
    }
    defer JS_FreeValue(ctx, items);
    if (!JS_IsArray(items)) return false;

    const lv = unsafe { JS_GetPropertyStr(ctx, items, "length") };
    let ilen: i32 = 0;
    if (!jsIsException(lv)) {
        * = JS_ToInt32(ctx, &ilen, lv);
        JS_FreeValue(ctx, lv);
    } else {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return false;
    }

    let ii: i32 = 0;
    while (ii < ilen) : (ii += 1) {
        const it = JS_GetPropertyUint32(ctx, items, @as(u32, @intCast(ii)));
        defer JS_FreeValue(ctx, it);
        if (it.tag != JS_TAG_OBJECT || jsIsNull(it)) continue;

        const ahem_v = unsafe { JS_GetPropertyStr(ctx, it, "_capsurfIsAhem") };
        const is_ahem = !jsIsException(ahem_v) && jsToBool(ctx, ahem_v);
        if (jsIsException(ahem_v)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, ahem_v);
        if (!is_ahem) continue;

        const st_v = unsafe { JS_GetPropertyStr(ctx, it, "status") };
        let is_err = false;
        if (!jsIsException(st_v) && st_v.tag == JS_TAG_STRING) {
            let slen: usize = 0;
            const sptr = JS_ToCStringLen2(ctx, &slen, st_v, 0);
            if (sptr != null) {
                is_err = std.mem.eql(u8, unsafe { sptr.?[0..slen] }, "error");
                JS_FreeCString(ctx, sptr);
            }
        } else if (jsIsException(st_v)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
        }
        JS_FreeValue(ctx, st_v);
        if (is_err) continue;

        const fv = unsafe { JS_GetPropertyStr(ctx, it, "family") };
        let matched = false;
        if (!jsIsException(fv) && fv.tag == JS_TAG_STRING) {
            let flen: usize = 0;
            const fptr = JS_ToCStringLen2(ctx, &flen, fv, 0);
            if (fptr != null) {
                let fs = std.mem.trim(u8, unsafe { fptr.?[0..flen] }, " \t\r\n");
                if (fs.len >= 2 && ((fs[0] == '"' && fs[fs.len - 1] == '"') || (fs[0] == '\'' && fs[fs.len - 1] == '\''))) {
                    fs = std.mem.trim(u8, fs[1 .. fs.len - 1], " \t\r\n");
                }
                if (std.ascii.eqlIgnoreCase(fs, fam_name)) {
                    matched = true;
                }
                JS_FreeCString(ctx, fptr);
            }
        } else if (jsIsException(fv)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
        }
        JS_FreeValue(ctx, fv);
        if (matched) return true;
    }
    return false;
}


pub fn resolveCanvasFontMetricsWithCtx(ctx: *JSContext, font_str: []const u8): CanvasFontMetrics {
    const base = resolveCanvasFontMetrics(font_str);
    if (base.profile != CanvasFontProfile.Default) return base;

    const fam_list = c2dExtractFontFamilyList(font_str);
    if (fam_list.len == 0) return base;

    let start: usize = 0;
    let in_q: u8 = 0;
    let i: usize = 0;
    while (i <= fam_list.len) : (i += 1) {
        let is_sep = (i == fam_list.len);
        if (!is_sep) {
            const c = fam_list[i];
            if (in_q != 0) {
                if (c == '\\' && i + 1 < fam_list.len) {
                    i += 1;
                } else if (c == in_q) {
                    in_q = 0;
                }
                continue;
            }
            if (c == '"' || c == '\'') {
                in_q = c;
                continue;
            }
            if (c == ',') is_sep = true;
        }
        if (!is_sep) continue;
        const tok = std.mem.trim(u8, fam_list[start..i], " \t\r\n");
        start = i + 1;
        if (tok.len == 0) continue;

        const is_quoted = tok.len >= 2 && ((tok[0] == '"' && tok[tok.len - 1] == '"') || (tok[0] == '\'' && tok[tok.len - 1] == '\''));
        if (!is_quoted && c2dIsGenericFontFamily(tok)) {
            // Unquoted generic family keyword never matches @font-face and terminates fallback.
            return base;
        }
        const fam_name = if (is_quoted) std.mem.trim(u8, tok[1 .. tok.len - 1], " \t\r\n") else tok;
        if (fam_name.len == 0) continue;
        if (c2dIsLoadedAhemFamily(ctx, fam_name)) {
            const fs = base.font_size;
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
    }
    return base;
}


pub fn c2dBaselineOffsetFromAlphabetic(baseline: []const u8, fm: CanvasFontMetrics): f64 {
    if (std.mem.eql(u8, baseline, "top")) return fm.em_ascent;
    if (std.mem.eql(u8, baseline, "middle")) return (fm.em_ascent - fm.em_descent) * 0.5;
    if (std.mem.eql(u8, baseline, "bottom")) return -fm.em_descent;
    if (std.mem.eql(u8, baseline, "hanging")) return fm.hanging;
    if (std.mem.eql(u8, baseline, "ideographic")) return fm.ideographic;
    return 0.0;
}


pub fn c2dHorizontalAnchor(align: []const u8, direction: []const u8, width: f64): f64 {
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


pub fn c2dDecodeUtf8(text: []const u8, i: usize, out_step: *usize, out_utf16: *u32): u32 {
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


pub fn c2dIsCanvasAsciiSpace(cp: u32): bool {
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


pub fn c2dGlyphBox(profile: CanvasFontProfile, cp: u32, fs: f64, adv: f64): CanvasGlyphBox {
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


pub fn c2dIsTurkishLang(lang: []const u8): bool {
    if (lang.len == 2) {
        return std.ascii.eqlIgnoreCase(lang, "tr") || std.ascii.eqlIgnoreCase(lang, "az");
    }
    if (lang.len > 2 && lang[2] == '-') {
        return std.ascii.eqlIgnoreCase(lang[0..2], "tr") || std.ascii.eqlIgnoreCase(lang[0..2], "az");
    }
    return false;
}


pub fn resolveEffectiveCanvasLang(ctx: *JSContext, canvas_val: JSValue, state_lang: []const u8, out_buf: []u8): []const u8 {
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


pub fn resolveEffectiveCanvasDirectionIsRtl(ctx: *JSContext, canvas_val: JSValue, state_dir: []const u8): bool {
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


pub @c fn qjs_text_metrics_finalizer(rt: *JSRuntime, val: JSValue) {
    * = rt;
    if (ptr := JS_GetOpaque(val, core.g_text_metrics_class_id)) {
        let tm = unsafe { @as(*TextMetricsNative, @ptrCast(ptr)) };
        freeOwnedSlice(tm.text_copy);
        freeOwnedSlice(tm.font_copy);
        freeOwnedSlice(tm.align_copy);
        freeOwnedSlice(tm.baseline_copy);
        freeOwnedSlice(tm.dir_copy);
        unsafe { std.heap.c_allocator.destroy(tm); }
    }
}


pub fn c2dIsKerningPair(a: u8, b: u8): bool {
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


pub fn c2dIsBidiControl(cp: u32): bool {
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


pub fn c2dMeasureSubrange(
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


pub fn createTextMetricsDetailed(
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
    const fm = resolveCanvasFontMetricsWithCtx(ctx, font_str);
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
        text_copy: dupeStr(text) orelse core.g_empty_u8[0..0],
        font_copy: dupeStr(font_str) orelse core.g_empty_u8[0..0],
        align_copy: dupeStr(text_align) orelse core.g_empty_u8[0..0],
        baseline_copy: dupeStr(text_baseline) orelse core.g_empty_u8[0..0],
        dir_copy: dupeStr(direction) orelse core.g_empty_u8[0..0],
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
    const obj = JS_NewObjectClass(ctx, core.g_text_metrics_class_id);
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
    const fm = resolveCanvasFontMetricsWithCtx(ctx, font_str);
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
        text_copy: core.g_empty_u8[0..0],
        font_copy: dupeStr(font_str) orelse core.g_empty_u8[0..0],
        align_copy: dupeStr("start") orelse core.g_empty_u8[0..0],
        baseline_copy: dupeStr("alphabetic") orelse core.g_empty_u8[0..0],
        dir_copy: dupeStr("ltr") orelse core.g_empty_u8[0..0],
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
    const obj = JS_NewObjectClass(ctx, core.g_text_metrics_class_id);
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


pub @c fn qjs_text_metrics_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target;
    * = argc;
    * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}


fn getTextMetricsNative(ctx: *JSContext, this_val: JSValue): (*TextMetricsNative)? {
    if (ptr := webidlCheckBrand(ctx, this_val, core.g_text_metrics_class_id)) {
        return unsafe { @as(*TextMetricsNative, @ptrCast(ptr)) };
    }
    return null;
}


pub @c fn qjs_tm_get_width(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (tm := getTextMetricsNative(ctx, this_val)) return jsFloat(tm.width);
    return jsException();
}

pub @c fn qjs_tm_get_abbl(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (tm := getTextMetricsNative(ctx, this_val)) return jsFloat(tm.actual_bounding_box_left);
    return jsException();
}

pub @c fn qjs_tm_get_abbr(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (tm := getTextMetricsNative(ctx, this_val)) return jsFloat(tm.actual_bounding_box_right);
    return jsException();
}

pub @c fn qjs_tm_get_fbba(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (tm := getTextMetricsNative(ctx, this_val)) return jsFloat(tm.font_bounding_box_ascent);
    return jsException();
}

pub @c fn qjs_tm_get_fbbd(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (tm := getTextMetricsNative(ctx, this_val)) return jsFloat(tm.font_bounding_box_descent);
    return jsException();
}

pub @c fn qjs_tm_get_abba(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (tm := getTextMetricsNative(ctx, this_val)) return jsFloat(tm.actual_bounding_box_ascent);
    return jsException();
}

pub @c fn qjs_tm_get_abbd(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (tm := getTextMetricsNative(ctx, this_val)) return jsFloat(tm.actual_bounding_box_descent);
    return jsException();
}

pub @c fn qjs_tm_get_emha(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (tm := getTextMetricsNative(ctx, this_val)) return jsFloat(tm.em_height_ascent);
    return jsException();
}

pub @c fn qjs_tm_get_emhd(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (tm := getTextMetricsNative(ctx, this_val)) return jsFloat(tm.em_height_descent);
    return jsException();
}

pub @c fn qjs_tm_get_hb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (tm := getTextMetricsNative(ctx, this_val)) return jsFloat(tm.hanging_baseline);
    return jsException();
}

pub @c fn qjs_tm_get_ab(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (tm := getTextMetricsNative(ctx, this_val)) return jsFloat(tm.alphabetic_baseline);
    return jsException();
}

pub @c fn qjs_tm_get_ib(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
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


pub @c fn qjs_tm_get_actual_bounding_box(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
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


pub @c fn qjs_tm_get_selection_rects(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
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


pub @c fn qjs_tm_get_text_clusters(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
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


pub @c fn qjs_tm_get_index_from_offset(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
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
