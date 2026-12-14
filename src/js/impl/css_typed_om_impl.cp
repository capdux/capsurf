// src/js/impl/css_typed_om_impl.cp
// Native CP implementation for CSS Typed OM & DOMMatrix

import {
    JSRuntime,
    JSContext,
    JSClassDef,
    JSGCObjectHeader,
    JSValue,
    JS_TAG_OBJECT,
    JS_TAG_STRING,
    JS_TAG_INT,
    JS_TAG_FLOAT64,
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
    JS_GetProperty,
    JS_GetPropertyUint32,
    JS_SetPropertyStr,
    JS_SetPropertyUint32,
    JS_DefinePropertyValue,
    JS_DefinePropertyValueStr,
    JS_NewCFunction2,
    JS_CFUNC_constructor,
    JS_CFUNC_generic,
    JS_Call,
    JS_CallConstructor,
    JS_IsArray,
    JS_IsFunction,
    JS_ToBool,
    JS_ToFloat64,
    JS_ToInt32,
    JS_ToCStringLen2,
    JS_FreeCString,
    JS_ValueToAtom,
    JS_FreeAtom,
    JS_FreeValue,
    JS_FreeValueRT,
    JS_MarkValue,
    JS_DupValue,
    JS_GetOpaque,
    JS_SetOpaque,
    JS_GetException,
    JS_GetArrayBuffer,
    JS_GetTypedArrayBuffer,
    JS_NewArrayBufferCopy,
    JS_PROP_C_W_E,
    JS_PROP_ENUMERABLE,
    JS_PROP_CONFIGURABLE,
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
    jsNewString,
} from "../qjs_engine.cp";
import {
    webidlRegisterDescriptor,
    webidlCheckBrand,
    webidlThrowTypeError,
    webidlThrowRangeError,
    webidlThrowDOMException,
    webidlDefineMethod,
    webidlDefineGetterSetter,
    webidlDefineToStringTag,
} from "../webidl_runtime.cp";

// ==================== Class IDs ====================

pub let g_dommatrixro_class_id: u32 = 0;
pub let g_dommatrix_class_id: u32 = 0;

pub let g_css_style_value_class_id: u32 = 0;
pub let g_css_image_value_class_id: u32 = 0;
pub let g_css_keyword_value_class_id: u32 = 0;
pub let g_css_numeric_value_class_id: u32 = 0;
pub let g_css_unit_value_class_id: u32 = 0;
pub let g_css_numeric_array_class_id: u32 = 0;
pub let g_css_math_value_class_id: u32 = 0;
pub let g_css_math_sum_class_id: u32 = 0;
pub let g_css_math_product_class_id: u32 = 0;
pub let g_css_math_negate_class_id: u32 = 0;
pub let g_css_math_invert_class_id: u32 = 0;
pub let g_css_math_min_class_id: u32 = 0;
pub let g_css_math_max_class_id: u32 = 0;
pub let g_css_math_clamp_class_id: u32 = 0;

pub let g_css_color_value_class_id: u32 = 0;
pub let g_css_rgb_class_id: u32 = 0;
pub let g_css_hsl_class_id: u32 = 0;
pub let g_css_hwb_class_id: u32 = 0;
pub let g_css_lab_class_id: u32 = 0;
pub let g_css_lch_class_id: u32 = 0;
pub let g_css_oklab_class_id: u32 = 0;
pub let g_css_oklch_class_id: u32 = 0;
pub let g_css_color_class_id: u32 = 0;

pub let g_css_var_ref_class_id: u32 = 0;
pub let g_css_unparsed_value_class_id: u32 = 0;

pub let g_css_transform_comp_class_id: u32 = 0;
pub let g_css_translate_class_id: u32 = 0;
pub let g_css_rotate_class_id: u32 = 0;
pub let g_css_scale_class_id: u32 = 0;
pub let g_css_skew_class_id: u32 = 0;
pub let g_css_skew_x_class_id: u32 = 0;
pub let g_css_skew_y_class_id: u32 = 0;
pub let g_css_perspective_class_id: u32 = 0;
pub let g_css_matrix_comp_class_id: u32 = 0;
pub let g_css_transform_value_class_id: u32 = 0;

pub let g_style_prop_map_ro_class_id: u32 = 0;
pub let g_style_prop_map_class_id: u32 = 0;

// ==================== String & Memory Helpers ====================

fn dupStr(s: []const u8): []u8 {
    if (s.len == 0) {
        let empty: [0]u8 = [];
        return empty[0..0];
    }
    const out = std.heap.c_allocator.alloc(u8, s.len) catch {
        let empty: [0]u8 = [];
        return empty[0..0];
    };
    @memcpy(out, s);
    return out;
}

fn freeStr(s: []u8) {
    if (s.len > 0) {
        std.heap.c_allocator.free(s);
    }
}

fn jsValToOwnedStr(ctx: *JSContext, val: JSValue): ([]u8)? {
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (ptr == null) return null;
    defer JS_FreeCString(ctx, ptr);
    const s = unsafe { ptr.?[0..len] };
    if (s.len == 0) {
        let empty: [0]u8 = [];
        return empty[0..0];
    }
    const out = std.heap.c_allocator.alloc(u8, s.len) catch return null;
    @memcpy(out, s);
    return out;
}

fn trimAscii(s: []const u8): []const u8 {
    return std.mem.trim(u8, s, " \t\r\n");
}

fn toLowerBuf(s: []const u8, buf: []u8): []const u8 {
    const n = @min(s.len, buf.len);
    let i: usize = 0;
    while (i < n) : (i += 1) {
        buf[i] = std.ascii.toLower(s[i]);
    }
    return buf[0..n];
}

fn isNumberTag(val: JSValue): bool {
    return val.tag == JS_TAG_INT || val.tag == JS_TAG_FLOAT64;
}

fn toFloatDefault(ctx: *JSContext, val: JSValue, def_val: f64): f64 {
    if (jsIsUndefined(val)) return def_val;
    let out: f64 = 0.0;
    * = JS_ToFloat64(ctx, &out, val);
    return out;
}

fn formatJsNumber(val: f64, buf: []u8): []const u8 {
    if (val == 0.0) return "0";
    if (std.math.isNan(val)) return "NaN";
    if (std.math.isInf(val)) {
        return if (val < 0.0) "-Infinity" else "Infinity";
    }
    const res = std.fmt.bufPrint(buf, "{d}", .{val}) catch return "0";
    return res;
}

fn defineIndexProp(ctx: *JSContext, obj: JSValue, idx: u32, val: JSValue, flags: i32): i32 {
    const atom = JS_ValueToAtom(ctx, jsInt(@as(i32, @intCast(idx))));
    defer JS_FreeAtom(ctx, atom);
    return unsafe { JS_DefinePropertyValue(ctx, obj, atom, val, flags) };
}

fn callToString(ctx: *JSContext, val: JSValue): ([]u8)? {
    if (val.tag == JS_TAG_STRING) {
        return jsValToOwnedStr(ctx, val);
    }
    const to_str = unsafe { JS_GetPropertyStr(ctx, val, "toString") };
    if (JS_IsFunction(ctx, to_str)) {
        let dummy: [1]JSValue = [jsUndefined()];
        const res = unsafe { JS_Call(ctx, to_str, val, 0, @ptrCast(&dummy[0])) };
        JS_FreeValue(ctx, to_str);
        if (jsIsException(res)) return null;
        defer JS_FreeValue(ctx, res);
        return jsValToOwnedStr(ctx, res);
    }
    JS_FreeValue(ctx, to_str);
    return jsValToOwnedStr(ctx, val);
}

fn attachArrayIterator(ctx: *JSContext, proto: JSValue) {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const arr_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Array") };
    defer JS_FreeValue(ctx, arr_ctor);
    const arr_proto = unsafe { JS_GetPropertyStr(ctx, arr_ctor, "prototype") };
    defer JS_FreeValue(ctx, arr_proto);
    if (!jsIsUndefined(arr_proto)) {
        const sym_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Symbol") };
        defer JS_FreeValue(ctx, sym_ctor);
        const sym_iter = unsafe { JS_GetPropertyStr(ctx, sym_ctor, "iterator") };
        defer JS_FreeValue(ctx, sym_iter);
        const sym_atom = JS_ValueToAtom(ctx, sym_iter);
        defer JS_FreeAtom(ctx, sym_atom);
        const arr_iter = unsafe { JS_GetProperty(ctx, arr_proto, sym_atom) };
        * = unsafe { JS_DefinePropertyValue(ctx, proto, sym_atom, arr_iter, JS_PROP_C_W_E) };

        const method_names: [4][]const u8 = ["entries", "keys", "values", "forEach"];
        for (mname of method_names) {
            const mfn = unsafe { JS_GetPropertyStr(ctx, arr_proto, @ptrCast(mname.ptr)) };
            if (!jsIsUndefined(mfn)) {
                * = unsafe { JS_DefinePropertyValueStr(ctx, proto, @ptrCast(mname.ptr), mfn, JS_PROP_C_W_E) };
            } else {
                JS_FreeValue(ctx, mfn);
            }
        }
    }
}

fn preventExtensionsObj(ctx: *JSContext, obj: JSValue) {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const obj_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Object") };
    defer JS_FreeValue(ctx, obj_ctor);
    const pe_fn = unsafe { JS_GetPropertyStr(ctx, obj_ctor, "preventExtensions") };
    defer JS_FreeValue(ctx, pe_fn);
    if (JS_IsFunction(ctx, pe_fn)) {
        let args: [1]JSValue = [obj];
        const res = unsafe { JS_Call(ctx, pe_fn, obj_ctor, 1, @ptrCast(&args[0])) };
        if (jsIsException(res)) {
            const exc = JS_GetException(ctx);
            JS_FreeValue(ctx, exc);
        } else {
            JS_FreeValue(ctx, res);
        }
    }
}

fn newProxyObj(ctx: *JSContext, target: JSValue, handler: JSValue): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const proxy_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Proxy") };
    defer JS_FreeValue(ctx, proxy_ctor);
    let args: [2]JSValue = [target, handler];
    return unsafe { JS_CallConstructor(ctx, proxy_ctor, 2, @ptrCast(&args[0])) };
}

fn defineSymbolIterator(ctx: *JSContext, proto: JSValue, func: (@c fn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue)) {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const sym_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Symbol") };
    defer JS_FreeValue(ctx, sym_ctor);
    if (jsIsUndefined(sym_ctor) || jsIsException(sym_ctor)) return;
    const sym_iter = unsafe { JS_GetPropertyStr(ctx, sym_ctor, "iterator") };
    defer JS_FreeValue(ctx, sym_iter);
    if (jsIsUndefined(sym_iter) || jsIsException(sym_iter)) return;
    const sym_atom = JS_ValueToAtom(ctx, sym_iter);
    defer JS_FreeAtom(ctx, sym_atom);
    const f = unsafe { JS_NewCFunction2(ctx, func, "[Symbol.iterator]", 0, JS_CFUNC_generic, 0) };
    * = unsafe { JS_DefinePropertyValue(ctx, proto, sym_atom, f, JS_PROP_C_W_E) };
}

fn newFloat32ArrayFromSlice(ctx: *JSContext, values: []const f64): JSValue {
    let f32_buf: [16]f32 = [0.0; 16];
    let i: usize = 0;
    while (i < values.len && i < 16) : (i += 1) {
        f32_buf[i] = @floatCast(values[i]);
    }
    const byte_len = values.len * 4;
    const ab = unsafe { JS_NewArrayBufferCopy(ctx, @ptrCast(&f32_buf[0]), byte_len) };
    if (jsIsException(ab)) return ab;
    defer JS_FreeValue(ctx, ab);
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const ctor = unsafe { JS_GetPropertyStr(ctx, g, "Float32Array") };
    defer JS_FreeValue(ctx, ctor);
    let args: [1]JSValue = [ab];
    return unsafe { JS_CallConstructor(ctx, ctor, 1, @ptrCast(&args[0])) };
}

fn newFloat64ArrayFromSlice(ctx: *JSContext, values: []const f64): JSValue {
    const byte_len = values.len * 8;
    const ab = unsafe { JS_NewArrayBufferCopy(ctx, @ptrCast(values.ptr), byte_len) };
    if (jsIsException(ab)) return ab;
    defer JS_FreeValue(ctx, ab);
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const ctor = unsafe { JS_GetPropertyStr(ctx, g, "Float64Array") };
    defer JS_FreeValue(ctx, ctor);
    let args: [1]JSValue = [ab];
    return unsafe { JS_CallConstructor(ctx, ctor, 1, @ptrCast(&args[0])) };
}

// ==================== DOMMatrixReadOnly & DOMMatrix ====================

struct DomMatrixData {
    values: [16]f64;
    is2D: bool;
}

@c fn qjs_dommatrix_finalizer(rt: *JSRuntime, val: JSValue) {
    * = rt;
    if (ptr := JS_GetOpaque(val, g_dommatrixro_class_id)) {
        std.heap.c_allocator.destroy(unsafe { @as(*DomMatrixData, @ptrCast(ptr)) });
        return;
    }
    if (ptr := JS_GetOpaque(val, g_dommatrix_class_id)) {
        std.heap.c_allocator.destroy(unsafe { @as(*DomMatrixData, @ptrCast(ptr)) });
    }
}

fn getMatrixPtr(ctx: *JSContext, val: JSValue, require_mutable: bool): (*DomMatrixData)? {
    if (!require_mutable) {
        if (ptr := JS_GetOpaque(val, g_dommatrixro_class_id)) {
            return unsafe { @as(*DomMatrixData, @ptrCast(ptr)) };
        }
    }
    if (ptr := JS_GetOpaque(val, g_dommatrix_class_id)) {
        return unsafe { @as(*DomMatrixData, @ptrCast(ptr)) };
    }
    * = webidlThrowTypeError(ctx, "Illegal invocation");
    return null;
}

fn tryGetMatrixPtr(val: JSValue): (*DomMatrixData)? {
    if (ptr := JS_GetOpaque(val, g_dommatrixro_class_id)) {
        return unsafe { @as(*DomMatrixData, @ptrCast(ptr)) };
    }
    if (ptr := JS_GetOpaque(val, g_dommatrix_class_id)) {
        return unsafe { @as(*DomMatrixData, @ptrCast(ptr)) };
    }
    return null;
}

fn identity4x4(): [16]f64 {
    const res: [16]f64 = [1.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0];
    return res;
}

fn makeMatrixInstance(ctx: *JSContext, cid: u32, values: [16]f64, is2D: bool): JSValue {
    const alloc = std.heap.c_allocator;
    let data = alloc.create(DomMatrixData) catch return jsException();
    data.* = DomMatrixData { values: values, is2D: is2D };
    const obj = JS_NewObjectClass(ctx, cid);
    if (jsIsException(obj)) {
        alloc.destroy(data);
        return obj;
    }
    * = JS_SetOpaque(obj, data);
    return obj;
}

fn mulMatrices4x4(left: [16]f64, right: [16]f64): [16]f64 {
    let result: [16]f64 = [0.0; 16];
    let col: usize = 0;
    while (col < 4) : (col += 1) {
        let row: usize = 0;
        while (row < 4) : (row += 1) {
            let sum: f64 = 0.0;
            let k: usize = 0;
            while (k < 4) : (k += 1) {
                sum += left[k * 4 + row] * right[col * 4 + k];
            }
            result[col * 4 + row] = sum;
        }
    }
    return result;
}

fn invertMatrix4x4(m: [16]f64): [16]f64 {
    const a00 = m[0]; const a01 = m[1]; const a02 = m[2]; const a03 = m[3];
    const a10 = m[4]; const a11 = m[5]; const a12 = m[6]; const a13 = m[7];
    const a20 = m[8]; const a21 = m[9]; const a22 = m[10]; const a23 = m[11];
    const a30 = m[12]; const a31 = m[13]; const a32 = m[14]; const a33 = m[15];

    const b00 = a00 * a11 - a01 * a10;
    const b01 = a00 * a12 - a02 * a10;
    const b02 = a00 * a13 - a03 * a10;
    const b03 = a01 * a12 - a02 * a11;
    const b04 = a01 * a13 - a03 * a11;
    const b05 = a02 * a13 - a03 * a12;
    const b06 = a20 * a31 - a21 * a30;
    const b07 = a20 * a32 - a22 * a30;
    const b08 = a20 * a33 - a23 * a30;
    const b09 = a21 * a32 - a22 * a31;
    const b10 = a21 * a33 - a23 * a31;
    const b11 = a22 * a33 - a23 * a32;

    const det = b00 * b11 - b01 * b10 + b02 * b09 + b03 * b08 - b04 * b07 + b05 * b06;
    if (det == 0.0 || !std.math.isFinite(det)) {
        const nan_v = std.math.nan(f64);
        const res_nan: [16]f64 = [nan_v, nan_v, nan_v, nan_v, nan_v, nan_v, nan_v, nan_v, nan_v, nan_v, nan_v, nan_v, nan_v, nan_v, nan_v, nan_v];
        return res_nan;
    }
    const invDet = 1.0 / det;
    const res_inv: [16]f64 = [
        (a11 * b11 - a12 * b10 + a13 * b09) * invDet,
        (a02 * b10 - a01 * b11 - a03 * b09) * invDet,
        (a31 * b05 - a32 * b04 + a33 * b03) * invDet,
        (a22 * b04 - a21 * b05 - a23 * b03) * invDet,
        (a12 * b08 - a10 * b11 - a13 * b07) * invDet,
        (a00 * b11 - a02 * b08 + a03 * b07) * invDet,
        (a32 * b02 - a30 * b05 - a33 * b01) * invDet,
        (a20 * b05 - a22 * b02 + a23 * b01) * invDet,
        (a10 * b10 - a11 * b08 + a13 * b06) * invDet,
        (a01 * b08 - a00 * b10 - a03 * b06) * invDet,
        (a30 * b04 - a31 * b02 + a33 * b00) * invDet,
        (a21 * b02 - a20 * b04 - a23 * b00) * invDet,
        (a11 * b07 - a10 * b09 - a12 * b06) * invDet,
        (a00 * b09 - a01 * b07 + a02 * b06) * invDet,
        (a31 * b01 - a30 * b03 - a32 * b00) * invDet,
        (a20 * b03 - a21 * b01 + a22 * b00) * invDet,
    ];
    return res_inv;
}

fn parseFloatToken(s: []const u8): f64? {
    const t = trimAscii(s);
    if (t.len == 0) return null;
    return std.fmt.parseFloat(f64, t) catch null;
}

fn parseAbsLengthPx(s: []const u8): f64? {
    const t = trimAscii(s);
    if (std.mem.eql(u8, t, "0") || std.mem.eql(u8, t, "+0") || std.mem.eql(u8, t, "-0")) return 0.0;
    let split_idx: usize = t.len;
    let i: usize = 0;
    while (i < t.len) : (i += 1) {
        const c = t[i];
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')) {
            if (c == 'e' || c == 'E') {
                if (i + 1 < t.len && (t[i + 1] == '+' || t[i + 1] == '-' || (t[i + 1] >= '0' && t[i + 1] <= '9'))) {
                    continue;
                }
            }
            split_idx = i;
            break;
        }
    }
    if (split_idx == t.len || split_idx == 0) return null;
    const num_part = t[0..split_idx];
    const unit_part = t[split_idx..];
    const v = std.fmt.parseFloat(f64, num_part) catch return null;
    if (!std.math.isFinite(v)) return null;
    let lbuf: [16]u8 = undefined;
    const u = toLowerBuf(unit_part, &lbuf);
    if (std.mem.eql(u8, u, "px")) return v;
    if (std.mem.eql(u8, u, "in")) return v * 96.0;
    if (std.mem.eql(u8, u, "cm")) return v * 96.0 / 2.54;
    if (std.mem.eql(u8, u, "mm")) return v * 96.0 / 25.4;
    if (std.mem.eql(u8, u, "q")) return v * 96.0 / 101.6;
    if (std.mem.eql(u8, u, "pt")) return v * 96.0 / 72.0;
    if (std.mem.eql(u8, u, "pc")) return v * 16.0;
    return null;
}

fn parseAngleDeg(s: []const u8): f64? {
    const t = trimAscii(s);
    if (std.mem.eql(u8, t, "0") || std.mem.eql(u8, t, "+0") || std.mem.eql(u8, t, "-0")) return 0.0;
    let split_idx: usize = t.len;
    let i: usize = 0;
    while (i < t.len) : (i += 1) {
        const c = t[i];
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')) {
            if (c == 'e' || c == 'E') {
                if (i + 1 < t.len && (t[i + 1] == '+' || t[i + 1] == '-' || (t[i + 1] >= '0' && t[i + 1] <= '9'))) {
                    continue;
                }
            }
            split_idx = i;
            break;
        }
    }
    if (split_idx == t.len || split_idx == 0) return null;
    const num_part = t[0..split_idx];
    const unit_part = t[split_idx..];
    const v = std.fmt.parseFloat(f64, num_part) catch return null;
    if (!std.math.isFinite(v)) return null;
    let lbuf: [16]u8 = undefined;
    const u = toLowerBuf(unit_part, &lbuf);
    if (std.mem.eql(u8, u, "deg")) return v;
    if (std.mem.eql(u8, u, "turn")) return v * 360.0;
    if (std.mem.eql(u8, u, "grad")) return v * 0.9;
    if (std.mem.eql(u8, u, "rad")) return v * 180.0 / std.math.pi;
    return null;
}

fn stripCssComments(raw: []const u8, alloc: std.mem.Allocator): ([]u8)? {
    let out = std.ArrayListUnmanaged(u8).empty;
    let i: usize = 0;
    while (i < raw.len) {
        if (i + 1 < raw.len && raw[i] == '/' && raw[i + 1] == '*') {
            i += 2;
            while (i + 1 < raw.len && !(raw[i] == '*' && raw[i + 1] == '/')) : (i += 1) {}
            if (i + 1 < raw.len) i += 2 else i = raw.len;
        } else {
            out.append(alloc, raw[i]) catch {
                out.deinit(alloc);
                return null;
            };
            i += 1;
        }
    }
    return out.toOwnedSlice(alloc) catch {
        out.deinit(alloc);
        return null;
    };
}

struct CommaArgsOut {
    items: [16][]const u8;
}

fn splitCommaArgs(inner: []const u8, out_s: *CommaArgsOut): usize {
    const t = trimAscii(inner);
    if (t.len == 0) return 0;
    let count: usize = 0;
    let start: usize = 0;
    let i: usize = 0;
    while (i <= t.len) : (i += 1) {
        if (i == t.len || t[i] == ',') {
            if (count >= 16) return 99;
            out_s.items[count] = trimAscii(t[start..i]);
            count += 1;
            start = i + 1;
        }
    }
    return count;
}

fn parseMatrixString(raw: []const u8): DomMatrixData? {
    if (raw.len == 0) {
        return DomMatrixData { values: identity4x4(), is2D: true };
    }
    const stripped = stripCssComments(raw, std.heap.c_allocator) orelse return null;
    defer std.heap.c_allocator.free(stripped);
    const text = trimAscii(stripped);
    if (text.len == 0) return null;
    if (std.ascii.eqlIgnoreCase(text, "none")) {
        return DomMatrixData { values: identity4x4(), is2D: true };
    }

    let cur = identity4x4();
    let is2d = true;
    let pos: usize = 0;
    let parsed_any = false;

    while (pos < text.len) {
        while (pos < text.len && std.ascii.isWhitespace(text[pos])) : (pos += 1) {}
        if (pos >= text.len) break;
        const name_start = pos;
        while (pos < text.len && (std.ascii.isAlphanumeric(text[pos]) || text[pos] == '_' || text[pos] == '-')) : (pos += 1) {}
        if (pos == name_start || pos >= text.len || text[pos] != '(') return null;
        const fn_name = text[name_start..pos];
        pos += 1;
        const arg_start = pos;
        while (pos < text.len && text[pos] != ')') : (pos += 1) {
            if (text[pos] == '(') return null;
        }
        if (pos >= text.len) return null;
        const arg_body = text[arg_start..pos];
        pos += 1;
        parsed_any = true;

        let lbuf: [32]u8 = undefined;
        const fn_lower = toLowerBuf(fn_name, &lbuf);
        let args_out = CommaArgsOut{ items: [""; 16] };
        const argc = splitCommaArgs(arg_body, &args_out);
        if (argc > 16) return null;
        const args = args_out.items;

        let next = identity4x4();
        let next2d = true;

        if (std.mem.eql(u8, fn_lower, "matrix") && argc == 6) {
            let nums: [6]f64 = [0.0; 6];
            let k: usize = 0;
            while (k < 6) : (k += 1) {
                const v = parseFloatToken(args[k]) orelse return null;
                if (!std.math.isFinite(v)) return null;
                nums[k] = v;
            }
            const m2d: [16]f64 = [nums[0], nums[1], 0.0, 0.0, nums[2], nums[3], 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, nums[4], nums[5], 0.0, 1.0];
            next = m2d;
        } else if (std.mem.eql(u8, fn_lower, "matrix3d") && argc == 16) {
            let k: usize = 0;
            while (k < 16) : (k += 1) {
                const v = parseFloatToken(args[k]) orelse return null;
                if (!std.math.isFinite(v)) return null;
                next[k] = v;
            }
            next2d = false;
        } else {
            return null;
        }

        cur = mulMatrices4x4(cur, next);
        if (!next2d) is2d = false;
    }

    if (!parsed_any) return null;
    return DomMatrixData { values: cur, is2D: is2d };
}

fn initMatrixFromArg(ctx: *JSContext, arg: JSValue): DomMatrixData? {
    if (jsIsUndefined(arg)) {
        return DomMatrixData { values: identity4x4(), is2D: true };
    }
    if (m := tryGetMatrixPtr(arg)) {
        return m.*;
    }
    if (arg.tag == JS_TAG_STRING) {
        const s = jsValToOwnedStr(ctx, arg) orelse return null;
        defer freeStr(s);
        if (parsed := parseMatrixString(s)) {
            return parsed;
        }
        * = webidlThrowDOMException(ctx, "Failed to construct 'DOMMatrix': The provided value is not a valid matrix.", "SyntaxError");
        return null;
    }
    // Sequence / array-like
    const len_val = unsafe { JS_GetPropertyStr(ctx, arg, "length") };
    defer JS_FreeValue(ctx, len_val);
    let len_i: i32 = -1;
    if (!jsIsUndefined(len_val)) {
        * = JS_ToInt32(ctx, &len_i, len_val);
    }
    if (len_i == 6) {
        let v: [6]f64 = [0.0; 6];
        let i: u32 = 0;
        while (i < 6) : (i += 1) {
            const elem = JS_GetPropertyUint32(ctx, arg, i);
            defer JS_FreeValue(ctx, elem);
            let f: f64 = 0.0;
            * = JS_ToFloat64(ctx, &f, elem);
            v[i] = f;
        }
        return DomMatrixData {
            values: [v[0], v[1], 0.0, 0.0, v[2], v[3], 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, v[4], v[5], 0.0, 1.0],
            is2D: true,
        };
    }
    if (len_i == 16) {
        let v: [16]f64 = [0.0; 16];
        let i: u32 = 0;
        while (i < 16) : (i += 1) {
            const elem = JS_GetPropertyUint32(ctx, arg, i);
            defer JS_FreeValue(ctx, elem);
            let f: f64 = 0.0;
            * = JS_ToFloat64(ctx, &f, elem);
            v[i] = f;
        }
        return DomMatrixData { values: v, is2D: false };
    }
    * = webidlThrowTypeError(ctx, "Matrix needs 6 or 16 values");
    return null;
}

@c fn qjs_dommatrixro_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) return webidlThrowTypeError(ctx, "Failed to construct 'DOMMatrixReadOnly': Please use the 'new' operator.");
    const arg = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const data = initMatrixFromArg(ctx, arg) orelse return jsException();
    return makeMatrixInstance(ctx, g_dommatrixro_class_id, data.values, data.is2D);
}

@c fn qjs_dommatrix_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) return webidlThrowTypeError(ctx, "Failed to construct 'DOMMatrix': Please use the 'new' operator.");
    const arg = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const data = initMatrixFromArg(ctx, arg) orelse return jsException();
    return makeMatrixInstance(ctx, g_dommatrix_class_id, data.values, data.is2D);
}

fn pickMatrix2D(ctx: *JSContext, other: JSValue, p_name: [*:0]const u8, a_name: [*:0]const u8, fb: f64): f64? {
    const pv = unsafe { JS_GetPropertyStr(ctx, other, p_name) };
    defer JS_FreeValue(ctx, pv);
    const av = unsafe { JS_GetPropertyStr(ctx, other, a_name) };
    defer JS_FreeValue(ctx, av);
    const has_p = !jsIsUndefined(pv);
    const has_a = !jsIsUndefined(av);
    let pn: f64 = 0.0;
    let an: f64 = 0.0;
    if (has_p) { * = JS_ToFloat64(ctx, &pn, pv); }
    if (has_a) { * = JS_ToFloat64(ctx, &an, av); }
    if (has_p && has_a && pn != an) {
        * = webidlThrowTypeError(ctx, "Failed to execute 'fromMatrix': Conflicting 2D matrix properties.");
        return null;
    }
    if (has_p) return pn;
    if (has_a) return an;
    return fb;
}

fn matrixNumOr(ctx: *JSContext, other: JSValue, name: [*:0]const u8, fb: f64): f64 {
    const v = unsafe { JS_GetPropertyStr(ctx, other, name) };
    defer JS_FreeValue(ctx, v);
    return toFloatDefault(ctx, v, fb);
}

fn fromMatrixHelper(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, default_cid: u32): JSValue {
    * = this_val;
    if (argc < 1 || jsIsUndefined(unsafe { argv[0] }) || jsIsNull(unsafe { argv[0] })) {
        return makeMatrixInstance(ctx, default_cid, identity4x4(), true);
    }
    const other = unsafe { argv[0] };
    if (m := tryGetMatrixPtr(other)) {
        return makeMatrixInstance(ctx, default_cid, m.values, m.is2D);
    }
    if (other.tag != JS_TAG_OBJECT) {
        return webidlThrowTypeError(ctx, "Failed to execute 'fromMatrix': parameter 1 is not of type 'DOMMatrixInit'.");
    }

    const m11 = pickMatrix2D(ctx, other, "m11", "a", 1.0) orelse return jsException();
    const m12 = pickMatrix2D(ctx, other, "m12", "b", 0.0) orelse return jsException();
    const m21 = pickMatrix2D(ctx, other, "m21", "c", 0.0) orelse return jsException();
    const m22 = pickMatrix2D(ctx, other, "m22", "d", 1.0) orelse return jsException();
    const m41 = pickMatrix2D(ctx, other, "m41", "e", 0.0) orelse return jsException();
    const m42 = pickMatrix2D(ctx, other, "m42", "f", 0.0) orelse return jsException();

    const m13 = matrixNumOr(ctx, other, "m13", 0.0);
    const m14 = matrixNumOr(ctx, other, "m14", 0.0);
    const m23 = matrixNumOr(ctx, other, "m23", 0.0);
    const m24 = matrixNumOr(ctx, other, "m24", 0.0);
    const m31 = matrixNumOr(ctx, other, "m31", 0.0);
    const m32 = matrixNumOr(ctx, other, "m32", 0.0);
    const m33 = matrixNumOr(ctx, other, "m33", 1.0);
    const m34 = matrixNumOr(ctx, other, "m34", 0.0);
    const m43 = matrixNumOr(ctx, other, "m43", 0.0);
    const m44 = matrixNumOr(ctx, other, "m44", 1.0);

    const has3D = m13 != 0.0 || m14 != 0.0 || m23 != 0.0 || m24 != 0.0 ||
        m31 != 0.0 || m32 != 0.0 || m33 != 1.0 || m34 != 0.0 || m43 != 0.0 || m44 != 1.0;

    const is2d_val = unsafe { JS_GetPropertyStr(ctx, other, "is2D") };
    defer JS_FreeValue(ctx, is2d_val);
    let is2D = !has3D;
    if (!jsIsUndefined(is2d_val)) {
        const b = jsToBool(ctx, is2d_val);
        if (b && has3D) {
            return webidlThrowTypeError(ctx, "Failed to execute 'fromMatrix': 3D matrix cannot have is2D set to true.");
        }
        is2D = b;
    }

    const vals: [16]f64 = if (is2D)
        [m11, m12, 0.0, 0.0, m21, m22, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, m41, m42, 0.0, 1.0]
    else
        [m11, m12, m13, m14, m21, m22, m23, m24, m31, m32, m33, m34, m41, m42, m43, m44];

    return makeMatrixInstance(ctx, default_cid, vals, is2D);
}

@c fn qjs_dommatrixro_from_matrix(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    return fromMatrixHelper(ctx, this_val, argc, argv, g_dommatrixro_class_id);
}

@c fn qjs_dommatrix_from_matrix(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    return fromMatrixHelper(ctx, this_val, argc, argv, g_dommatrix_class_id);
}

fn fromFloatArrayHelper(ctx: *JSContext, argc: i32, argv: [*]const JSValue!, default_cid: u32, expected_bpe: usize): JSValue {
    if (argc < 1) return webidlThrowTypeError(ctx, "The array must have 6 or 16 elements.");
    const arr = unsafe { argv[0] };
    let offset: usize = 0;
    let byte_len: usize = 0;
    let bpe: usize = 0;
    const ab = JS_GetTypedArrayBuffer(ctx, arr, &offset, &byte_len, &bpe);
    if (jsIsException(ab)) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
        return webidlThrowTypeError(ctx, "The array must have 6 or 16 elements.");
    }
    defer JS_FreeValue(ctx, ab);
    if (bpe != expected_bpe) {
        return webidlThrowTypeError(ctx, "The array must have 6 or 16 elements.");
    }
    const count = byte_len / bpe;
    if (count != 6 && count != 16) {
        return webidlThrowTypeError(ctx, "The array must have 6 or 16 elements.");
    }
    let full_len: usize = 0;
    const raw_ptr = JS_GetArrayBuffer(ctx, &full_len, ab) orelse return webidlThrowTypeError(ctx, "Invalid buffer");
    if (offset + byte_len > full_len) return webidlThrowTypeError(ctx, "Invalid buffer");

    let vals = identity4x4();
    if (expected_bpe == 4) {
        const f32_ptr = unsafe { @as([*]const f32, @ptrCast(&raw_ptr[offset])) };
        if (count == 6) {
            vals[0] = @floatCast(unsafe { f32_ptr[0] });
            vals[1] = @floatCast(unsafe { f32_ptr[1] });
            vals[4] = @floatCast(unsafe { f32_ptr[2] });
            vals[5] = @floatCast(unsafe { f32_ptr[3] });
            vals[12] = @floatCast(unsafe { f32_ptr[4] });
            vals[13] = @floatCast(unsafe { f32_ptr[5] });
            return makeMatrixInstance(ctx, default_cid, vals, true);
        }
        let i: usize = 0;
        while (i < 16) : (i += 1) { vals[i] = @floatCast(unsafe { f32_ptr[i] }); }
        return makeMatrixInstance(ctx, default_cid, vals, false);
    } else {
        const f64_ptr = unsafe { @as([*]const f64, @ptrCast(&raw_ptr[offset])) };
        if (count == 6) {
            vals[0] = unsafe { f64_ptr[0] };
            vals[1] = unsafe { f64_ptr[1] };
            vals[4] = unsafe { f64_ptr[2] };
            vals[5] = unsafe { f64_ptr[3] };
            vals[12] = unsafe { f64_ptr[4] };
            vals[13] = unsafe { f64_ptr[5] };
            return makeMatrixInstance(ctx, default_cid, vals, true);
        }
        let i: usize = 0;
        while (i < 16) : (i += 1) { vals[i] = unsafe { f64_ptr[i] }; }
        return makeMatrixInstance(ctx, default_cid, vals, false);
    }
}

@c fn qjs_dommatrixro_from_f32(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    return fromFloatArrayHelper(ctx, argc, argv, g_dommatrixro_class_id, 4);
}
@c fn qjs_dommatrix_from_f32(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    return fromFloatArrayHelper(ctx, argc, argv, g_dommatrix_class_id, 4);
}
@c fn qjs_dommatrixro_from_f64(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    return fromFloatArrayHelper(ctx, argc, argv, g_dommatrixro_class_id, 8);
}
@c fn qjs_dommatrix_from_f64(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    return fromFloatArrayHelper(ctx, argc, argv, g_dommatrix_class_id, 8);
}

fn matGetIdx(ctx: *JSContext, this_val: JSValue, idx: usize): JSValue {
    const m = getMatrixPtr(ctx, this_val, false) orelse return jsException();
    return jsFloat(m.values[idx]);
}

fn matSetIdx(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, idx: usize, has_2d: bool, val_2d: f64): JSValue {
    const m = getMatrixPtr(ctx, this_val, true) orelse return jsException();
    const v = if (argc >= 1) toFloatDefault(ctx, unsafe { argv[0] }, 0.0) else 0.0;
    m.values[idx] = v;
    if (has_2d && v != val_2d) m.is2D = false;
    return jsUndefined();
}

@c fn qjs_mat_get_m11(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; return matGetIdx(ctx, this_val, 0); }
@c fn qjs_mat_get_m12(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; return matGetIdx(ctx, this_val, 1); }
@c fn qjs_mat_get_m13(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; return matGetIdx(ctx, this_val, 2); }
@c fn qjs_mat_get_m14(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; return matGetIdx(ctx, this_val, 3); }
@c fn qjs_mat_get_m21(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; return matGetIdx(ctx, this_val, 4); }
@c fn qjs_mat_get_m22(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; return matGetIdx(ctx, this_val, 5); }
@c fn qjs_mat_get_m23(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; return matGetIdx(ctx, this_val, 6); }
@c fn qjs_mat_get_m24(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; return matGetIdx(ctx, this_val, 7); }
@c fn qjs_mat_get_m31(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; return matGetIdx(ctx, this_val, 8); }
@c fn qjs_mat_get_m32(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; return matGetIdx(ctx, this_val, 9); }
@c fn qjs_mat_get_m33(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; return matGetIdx(ctx, this_val, 10); }
@c fn qjs_mat_get_m34(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; return matGetIdx(ctx, this_val, 11); }
@c fn qjs_mat_get_m41(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; return matGetIdx(ctx, this_val, 12); }
@c fn qjs_mat_get_m42(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; return matGetIdx(ctx, this_val, 13); }
@c fn qjs_mat_get_m43(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; return matGetIdx(ctx, this_val, 14); }
@c fn qjs_mat_get_m44(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; return matGetIdx(ctx, this_val, 15); }

@c fn qjs_mat_set_m11(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { return matSetIdx(ctx, this_val, argc, argv, 0, false, 0.0); }
@c fn qjs_mat_set_m12(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { return matSetIdx(ctx, this_val, argc, argv, 1, false, 0.0); }
@c fn qjs_mat_set_m13(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { return matSetIdx(ctx, this_val, argc, argv, 2, true, 0.0); }
@c fn qjs_mat_set_m14(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { return matSetIdx(ctx, this_val, argc, argv, 3, true, 0.0); }
@c fn qjs_mat_set_m21(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { return matSetIdx(ctx, this_val, argc, argv, 4, false, 0.0); }
@c fn qjs_mat_set_m22(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { return matSetIdx(ctx, this_val, argc, argv, 5, false, 0.0); }
@c fn qjs_mat_set_m23(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { return matSetIdx(ctx, this_val, argc, argv, 6, true, 0.0); }
@c fn qjs_mat_set_m24(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { return matSetIdx(ctx, this_val, argc, argv, 7, true, 0.0); }
@c fn qjs_mat_set_m31(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { return matSetIdx(ctx, this_val, argc, argv, 8, true, 0.0); }
@c fn qjs_mat_set_m32(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { return matSetIdx(ctx, this_val, argc, argv, 9, true, 0.0); }
@c fn qjs_mat_set_m33(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { return matSetIdx(ctx, this_val, argc, argv, 10, true, 1.0); }
@c fn qjs_mat_set_m34(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { return matSetIdx(ctx, this_val, argc, argv, 11, true, 0.0); }
@c fn qjs_mat_set_m41(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { return matSetIdx(ctx, this_val, argc, argv, 12, false, 0.0); }
@c fn qjs_mat_set_m42(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { return matSetIdx(ctx, this_val, argc, argv, 13, false, 0.0); }
@c fn qjs_mat_set_m43(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { return matSetIdx(ctx, this_val, argc, argv, 14, true, 0.0); }
@c fn qjs_mat_set_m44(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { return matSetIdx(ctx, this_val, argc, argv, 15, true, 1.0); }

@c fn qjs_mat_get_is2d(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const m = getMatrixPtr(ctx, this_val, false) orelse return jsException();
    return jsBool(m.is2D);
}

@c fn qjs_mat_get_is_identity(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const m = getMatrixPtr(ctx, this_val, false) orelse return jsException();
    const v = m.values;
    const is_id = v[0] == 1.0 && v[1] == 0.0 && v[2] == 0.0 && v[3] == 0.0 &&
        v[4] == 0.0 && v[5] == 1.0 && v[6] == 0.0 && v[7] == 0.0 &&
        v[8] == 0.0 && v[9] == 0.0 && v[10] == 1.0 && v[11] == 0.0 &&
        v[12] == 0.0 && v[13] == 0.0 && v[14] == 0.0 && v[15] == 1.0;
    return jsBool(is_id);
}

fn matComputeInverse(m: DomMatrixData): DomMatrixData {
    if (m.is2D) {
        const v = m.values;
        const a = v[0]; const b = v[1]; const c = v[4]; const d = v[5]; const e = v[12]; const f = v[13];
        const det = a * d - b * c;
        if (det == 0.0 || !std.math.isFinite(det)) {
            const nan_v = std.math.nan(f64);
            const res_nan2: [16]f64 = [nan_v, nan_v, nan_v, nan_v, nan_v, nan_v, nan_v, nan_v, nan_v, nan_v, nan_v, nan_v, nan_v, nan_v, nan_v, nan_v];
            return DomMatrixData { values: res_nan2, is2D: false };
        }
        const invDet = 1.0 / det;
        return DomMatrixData {
            values: [
                d * invDet, -b * invDet, 0.0, 0.0,
                -c * invDet, a * invDet, 0.0, 0.0,
                0.0, 0.0, 1.0, 0.0,
                (c * f - d * e) * invDet, (b * e - a * f) * invDet, 0.0, 1.0,
            ],
            is2D: true,
        };
    }
    return DomMatrixData { values: invertMatrix4x4(m.values), is2D: false };
}

@c fn qjs_mat_inverse(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const m = getMatrixPtr(ctx, this_val, false) orelse return jsException();
    const res = matComputeInverse(m.*);
    return makeMatrixInstance(ctx, g_dommatrix_class_id, res.values, res.is2D);
}

@c fn qjs_mat_invert_self(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const m = getMatrixPtr(ctx, this_val, true) orelse return jsException();
    m.* = matComputeInverse(m.*);
    return JS_DupValue(ctx, this_val);
}

fn resolveOtherMatrix(ctx: *JSContext, arg: JSValue): DomMatrixData? {
    if (jsIsUndefined(arg)) return DomMatrixData { values: identity4x4(), is2D: true };
    if (o := tryGetMatrixPtr(arg)) return o.*;
    if (arg.tag == JS_TAG_OBJECT && !jsIsNull(arg)) {
        const tmp = fromMatrixHelper(ctx, jsUndefined(), 1, unsafe { @as([*]const JSValue!, @ptrCast(&arg)) }, g_dommatrixro_class_id);
        if (jsIsException(tmp)) return null;
        defer JS_FreeValue(ctx, tmp);
        if (o := tryGetMatrixPtr(tmp)) return o.*;
    }
    * = webidlThrowTypeError(ctx, "Matrix required");
    return null;
}

@c fn qjs_mat_multiply(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const m = getMatrixPtr(ctx, this_val, false) orelse return jsException();
    const other = if (argc >= 1) (resolveOtherMatrix(ctx, unsafe { argv[0] }) orelse return jsException()) else DomMatrixData { values: identity4x4(), is2D: true };
    return makeMatrixInstance(ctx, g_dommatrix_class_id, mulMatrices4x4(m.values, other.values), m.is2D && other.is2D);
}

@c fn qjs_mat_multiply_self(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const m = getMatrixPtr(ctx, this_val, true) orelse return jsException();
    const other = if (argc >= 1) (resolveOtherMatrix(ctx, unsafe { argv[0] }) orelse return jsException()) else DomMatrixData { values: identity4x4(), is2D: true };
    m.values = mulMatrices4x4(m.values, other.values);
    m.is2D = m.is2D && other.is2D;
    return JS_DupValue(ctx, this_val);
}

@c fn qjs_mat_pre_multiply_self(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const m = getMatrixPtr(ctx, this_val, true) orelse return jsException();
    if (argc < 1 || jsIsUndefined(unsafe { argv[0] })) return JS_DupValue(ctx, this_val);
    const other = resolveOtherMatrix(ctx, unsafe { argv[0] }) orelse return jsException();
    m.values = mulMatrices4x4(other.values, m.values);
    m.is2D = m.is2D && other.is2D;
    return JS_DupValue(ctx, this_val);
}

fn matComputeTranslate(m: DomMatrixData, tx: f64, ty: f64, tz: f64): DomMatrixData {
    const t: [16]f64 = [1.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, tx, ty, tz, 1.0];
    return DomMatrixData { values: mulMatrices4x4(m.values, t), is2D: m.is2D && (tz == 0.0) };
}

@c fn qjs_mat_translate(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const m = getMatrixPtr(ctx, this_val, false) orelse return jsException();
    const tx = if (argc >= 1) toFloatDefault(ctx, unsafe { argv[0] }, 0.0) else 0.0;
    const ty = if (argc >= 2) toFloatDefault(ctx, unsafe { argv[1] }, 0.0) else 0.0;
    const tz = if (argc >= 3) toFloatDefault(ctx, unsafe { argv[2] }, 0.0) else 0.0;
    const res = matComputeTranslate(m.*, tx, ty, tz);
    return makeMatrixInstance(ctx, g_dommatrix_class_id, res.values, res.is2D);
}

@c fn qjs_mat_translate_self(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const m = getMatrixPtr(ctx, this_val, true) orelse return jsException();
    const tx = if (argc >= 1) toFloatDefault(ctx, unsafe { argv[0] }, 0.0) else 0.0;
    const ty = if (argc >= 2) toFloatDefault(ctx, unsafe { argv[1] }, 0.0) else 0.0;
    const tz = if (argc >= 3) toFloatDefault(ctx, unsafe { argv[2] }, 0.0) else 0.0;
    m.* = matComputeTranslate(m.*, tx, ty, tz);
    return JS_DupValue(ctx, this_val);
}

fn matComputeScale(m: DomMatrixData, sx: f64, sy: f64, sz: f64, ox: f64, oy: f64, oz: f64): DomMatrixData {
    let r = m;
    if (ox != 0.0 || oy != 0.0 || oz != 0.0) r = matComputeTranslate(r, ox, oy, oz);
    const s: [16]f64 = [sx, 0.0, 0.0, 0.0, 0.0, sy, 0.0, 0.0, 0.0, 0.0, sz, 0.0, 0.0, 0.0, 0.0, 1.0];
    r = DomMatrixData { values: mulMatrices4x4(r.values, s), is2D: r.is2D && (sz == 1.0) };
    if (ox != 0.0 || oy != 0.0 || oz != 0.0) r = matComputeTranslate(r, -ox, -oy, -oz);
    return r;
}

@c fn qjs_mat_scale(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const m = getMatrixPtr(ctx, this_val, false) orelse return jsException();
    const sx = if (argc >= 1) toFloatDefault(ctx, unsafe { argv[0] }, 1.0) else 1.0;
    const sy = if (argc >= 2 && !jsIsUndefined(unsafe { argv[1] })) toFloatDefault(ctx, unsafe { argv[1] }, sx) else sx;
    const sz = if (argc >= 3) toFloatDefault(ctx, unsafe { argv[2] }, 1.0) else 1.0;
    const ox = if (argc >= 4) toFloatDefault(ctx, unsafe { argv[3] }, 0.0) else 0.0;
    const oy = if (argc >= 5) toFloatDefault(ctx, unsafe { argv[4] }, 0.0) else 0.0;
    const oz = if (argc >= 6) toFloatDefault(ctx, unsafe { argv[5] }, 0.0) else 0.0;
    const res = matComputeScale(m.*, sx, sy, sz, ox, oy, oz);
    return makeMatrixInstance(ctx, g_dommatrix_class_id, res.values, res.is2D);
}

@c fn qjs_mat_scale_self(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const m = getMatrixPtr(ctx, this_val, true) orelse return jsException();
    const sx = if (argc >= 1) toFloatDefault(ctx, unsafe { argv[0] }, 1.0) else 1.0;
    const sy = if (argc >= 2 && !jsIsUndefined(unsafe { argv[1] })) toFloatDefault(ctx, unsafe { argv[1] }, sx) else sx;
    const sz = if (argc >= 3) toFloatDefault(ctx, unsafe { argv[2] }, 1.0) else 1.0;
    const ox = if (argc >= 4) toFloatDefault(ctx, unsafe { argv[3] }, 0.0) else 0.0;
    const oy = if (argc >= 5) toFloatDefault(ctx, unsafe { argv[4] }, 0.0) else 0.0;
    const oz = if (argc >= 6) toFloatDefault(ctx, unsafe { argv[5] }, 0.0) else 0.0;
    m.* = matComputeScale(m.*, sx, sy, sz, ox, oy, oz);
    return JS_DupValue(ctx, this_val);
}

@c fn qjs_mat_scale_non_uniform(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const m = getMatrixPtr(ctx, this_val, false) orelse return jsException();
    const sx = if (argc >= 1) toFloatDefault(ctx, unsafe { argv[0] }, 1.0) else 1.0;
    const sy = if (argc >= 2) toFloatDefault(ctx, unsafe { argv[1] }, 1.0) else 1.0;
    const res = matComputeScale(m.*, sx, sy, 1.0, 0.0, 0.0, 0.0);
    return makeMatrixInstance(ctx, g_dommatrix_class_id, res.values, res.is2D);
}

@c fn qjs_mat_scale3d(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const m = getMatrixPtr(ctx, this_val, false) orelse return jsException();
    const s = if (argc >= 1) toFloatDefault(ctx, unsafe { argv[0] }, 1.0) else 1.0;
    const ox = if (argc >= 2) toFloatDefault(ctx, unsafe { argv[1] }, 0.0) else 0.0;
    const oy = if (argc >= 3) toFloatDefault(ctx, unsafe { argv[2] }, 0.0) else 0.0;
    const oz = if (argc >= 4) toFloatDefault(ctx, unsafe { argv[3] }, 0.0) else 0.0;
    const res = matComputeScale(m.*, s, s, s, ox, oy, oz);
    return makeMatrixInstance(ctx, g_dommatrix_class_id, res.values, res.is2D);
}

@c fn qjs_mat_scale3d_self(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const m = getMatrixPtr(ctx, this_val, true) orelse return jsException();
    const s = if (argc >= 1) toFloatDefault(ctx, unsafe { argv[0] }, 1.0) else 1.0;
    const ox = if (argc >= 2) toFloatDefault(ctx, unsafe { argv[1] }, 0.0) else 0.0;
    const oy = if (argc >= 3) toFloatDefault(ctx, unsafe { argv[2] }, 0.0) else 0.0;
    const oz = if (argc >= 4) toFloatDefault(ctx, unsafe { argv[3] }, 0.0) else 0.0;
    m.* = matComputeScale(m.*, s, s, s, ox, oy, oz);
    return JS_DupValue(ctx, this_val);
}

fn matComputeRotateAxisAngle(m: DomMatrixData, x: f64, y: f64, z: f64, deg: f64): DomMatrixData {
    let nx = x;
    let ny = y;
    let nz = z;
    const len = std.math.hypot(nx, std.math.hypot(ny, nz));
    if (len == 0.0) return m;
    nx /= len;
    ny /= len;
    nz /= len;
    const radians = deg * std.math.pi / 180.0;
    let c = @cos(radians);
    let s = @sin(radians);
    if (std.math.isFinite(deg) && @mod(deg, 90.0) == 0.0) {
        const q = @mod(@mod(deg, 360.0) + 360.0, 360.0);
        if (q == 0.0) { c = 1.0; s = 0.0; }
        else if (q == 90.0) { c = 0.0; s = 1.0; }
        else if (q == 180.0) { c = -1.0; s = 0.0; }
        else if (q == 270.0) { c = 0.0; s = -1.0; }
    }
    const t = 1.0 - c;
    const rot: [16]f64 = [
        t * nx * nx + c,
        t * nx * ny + s * nz,
        t * nx * nz - s * ny,
        0.0,
        t * nx * ny - s * nz,
        t * ny * ny + c,
        t * ny * nz + s * nx,
        0.0,
        t * nx * nz + s * ny,
        t * ny * nz - s * nx,
        t * nz * nz + c,
        0.0,
        0.0,
        0.0,
        0.0,
        1.0,
    ];
    return DomMatrixData { values: mulMatrices4x4(m.values, rot), is2D: m.is2D && (nx == 0.0 && ny == 0.0) };
}

@c fn qjs_mat_rotate(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const m = getMatrixPtr(ctx, this_val, false) orelse return jsException();
    const angle = if (argc >= 1) toFloatDefault(ctx, unsafe { argv[0] }, 0.0) else 0.0;
    const res = matComputeRotateAxisAngle(m.*, 0.0, 0.0, 1.0, angle);
    return makeMatrixInstance(ctx, g_dommatrix_class_id, res.values, res.is2D);
}

@c fn qjs_mat_rotate_self(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const m = getMatrixPtr(ctx, this_val, true) orelse return jsException();
    const angle = if (argc >= 1) toFloatDefault(ctx, unsafe { argv[0] }, 0.0) else 0.0;
    m.* = matComputeRotateAxisAngle(m.*, 0.0, 0.0, 1.0, angle);
    return JS_DupValue(ctx, this_val);
}

@c fn qjs_mat_rotate_axis_angle(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const m = getMatrixPtr(ctx, this_val, false) orelse return jsException();
    const x = if (argc >= 1) toFloatDefault(ctx, unsafe { argv[0] }, 0.0) else 0.0;
    const y = if (argc >= 2) toFloatDefault(ctx, unsafe { argv[1] }, 0.0) else 0.0;
    const z = if (argc >= 3) toFloatDefault(ctx, unsafe { argv[2] }, 0.0) else 0.0;
    const angle = if (argc >= 4) toFloatDefault(ctx, unsafe { argv[3] }, 0.0) else 0.0;
    const res = matComputeRotateAxisAngle(m.*, x, y, z, angle);
    return makeMatrixInstance(ctx, g_dommatrix_class_id, res.values, res.is2D);
}

@c fn qjs_mat_rotate_axis_angle_self(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const m = getMatrixPtr(ctx, this_val, true) orelse return jsException();
    const x = if (argc >= 1) toFloatDefault(ctx, unsafe { argv[0] }, 0.0) else 0.0;
    const y = if (argc >= 2) toFloatDefault(ctx, unsafe { argv[1] }, 0.0) else 0.0;
    const z = if (argc >= 3) toFloatDefault(ctx, unsafe { argv[2] }, 0.0) else 0.0;
    const angle = if (argc >= 4) toFloatDefault(ctx, unsafe { argv[3] }, 0.0) else 0.0;
    m.* = matComputeRotateAxisAngle(m.*, x, y, z, angle);
    return JS_DupValue(ctx, this_val);
}

@c fn qjs_mat_rotate_from_vec(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const m = getMatrixPtr(ctx, this_val, false) orelse return jsException();
    const nx = if (argc >= 1) toFloatDefault(ctx, unsafe { argv[0] }, 0.0) else 0.0;
    const ny = if (argc >= 2) toFloatDefault(ctx, unsafe { argv[1] }, 0.0) else 0.0;
    if (nx == 0.0 && ny == 0.0) return makeMatrixInstance(ctx, g_dommatrix_class_id, m.values, m.is2D);
    const angle = std.math.atan2(ny, nx) * 180.0 / std.math.pi;
    const res = matComputeRotateAxisAngle(m.*, 0.0, 0.0, 1.0, angle);
    return makeMatrixInstance(ctx, g_dommatrix_class_id, res.values, res.is2D);
}

@c fn qjs_mat_rotate_from_vec_self(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const m = getMatrixPtr(ctx, this_val, true) orelse return jsException();
    const nx = if (argc >= 1) toFloatDefault(ctx, unsafe { argv[0] }, 0.0) else 0.0;
    const ny = if (argc >= 2) toFloatDefault(ctx, unsafe { argv[1] }, 0.0) else 0.0;
    if (nx == 0.0 && ny == 0.0) return JS_DupValue(ctx, this_val);
    const angle = std.math.atan2(ny, nx) * 180.0 / std.math.pi;
    m.* = matComputeRotateAxisAngle(m.*, 0.0, 0.0, 1.0, angle);
    return JS_DupValue(ctx, this_val);
}

@c fn qjs_mat_skew_x(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const m = getMatrixPtr(ctx, this_val, false) orelse return jsException();
    const angle = if (argc >= 1) toFloatDefault(ctx, unsafe { argv[0] }, 0.0) else 0.0;
    const t = @tan(angle * std.math.pi / 180.0);
    const sk: [16]f64 = [1.0, 0.0, 0.0, 0.0, t, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0];
    return makeMatrixInstance(ctx, g_dommatrix_class_id, mulMatrices4x4(m.values, sk), m.is2D);
}

@c fn qjs_mat_skew_x_self(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const m = getMatrixPtr(ctx, this_val, true) orelse return jsException();
    const angle = if (argc >= 1) toFloatDefault(ctx, unsafe { argv[0] }, 0.0) else 0.0;
    const t = @tan(angle * std.math.pi / 180.0);
    const sk: [16]f64 = [1.0, 0.0, 0.0, 0.0, t, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0];
    m.values = mulMatrices4x4(m.values, sk);
    return JS_DupValue(ctx, this_val);
}

@c fn qjs_mat_skew_y(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const m = getMatrixPtr(ctx, this_val, false) orelse return jsException();
    const angle = if (argc >= 1) toFloatDefault(ctx, unsafe { argv[0] }, 0.0) else 0.0;
    const t = @tan(angle * std.math.pi / 180.0);
    const sk: [16]f64 = [1.0, t, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0];
    return makeMatrixInstance(ctx, g_dommatrix_class_id, mulMatrices4x4(m.values, sk), m.is2D);
}

@c fn qjs_mat_skew_y_self(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const m = getMatrixPtr(ctx, this_val, true) orelse return jsException();
    const angle = if (argc >= 1) toFloatDefault(ctx, unsafe { argv[0] }, 0.0) else 0.0;
    const t = @tan(angle * std.math.pi / 180.0);
    const sk: [16]f64 = [1.0, t, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0];
    m.values = mulMatrices4x4(m.values, sk);
    return JS_DupValue(ctx, this_val);
}

@c fn qjs_mat_flip_x(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const m = getMatrixPtr(ctx, this_val, false) orelse return jsException();
    const fl: [16]f64 = [-1.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0];
    return makeMatrixInstance(ctx, g_dommatrix_class_id, mulMatrices4x4(m.values, fl), m.is2D);
}

@c fn qjs_mat_flip_y(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const m = getMatrixPtr(ctx, this_val, false) orelse return jsException();
    const fl: [16]f64 = [1.0, 0.0, 0.0, 0.0, 0.0, -1.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0];
    return makeMatrixInstance(ctx, g_dommatrix_class_id, mulMatrices4x4(m.values, fl), m.is2D);
}

@c fn qjs_mat_set_matrix_value(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const m = getMatrixPtr(ctx, this_val, true) orelse return jsException();
    const arg = if (argc >= 1) unsafe { argv[0] } else jsNewString(ctx, "");
    const s = jsValToOwnedStr(ctx, arg) orelse return jsException();
    defer freeStr(s);
    if (argc < 1) JS_FreeValue(ctx, arg);
    if (parsed := parseMatrixString(s)) {
        m.* = parsed;
        return JS_DupValue(ctx, this_val);
    }
    return webidlThrowDOMException(ctx, "Failed to execute 'setMatrixValue' on 'DOMMatrix': Invalid matrix string.", "SyntaxError");
}

@c fn qjs_mat_transform_point(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = getMatrixPtr(ctx, this_val, false) orelse return jsException();
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const dpro = unsafe { JS_GetPropertyStr(ctx, g, "DOMPointReadOnly") };
    defer JS_FreeValue(ctx, dpro);
    const from_pt = unsafe { JS_GetPropertyStr(ctx, dpro, "fromPoint") };
    defer JS_FreeValue(ctx, from_pt);
    let pt_arg = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    let fargs: [1]JSValue = [pt_arg];
    const pt = unsafe { JS_Call(ctx, from_pt, dpro, 1, @ptrCast(&fargs[0])) };
    if (jsIsException(pt)) return pt;
    defer JS_FreeValue(ctx, pt);
    const mt = unsafe { JS_GetPropertyStr(ctx, pt, "matrixTransform") };
    defer JS_FreeValue(ctx, mt);
    let margs: [1]JSValue = [this_val];
    return unsafe { JS_Call(ctx, mt, pt, 1, @ptrCast(&margs[0])) };
}

@c fn qjs_mat_to_f32(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const m = getMatrixPtr(ctx, this_val, false) orelse return jsException();
    return newFloat32ArrayFromSlice(ctx, m.values[0..16]);
}

@c fn qjs_mat_to_f64(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const m = getMatrixPtr(ctx, this_val, false) orelse return jsException();
    return newFloat64ArrayFromSlice(ctx, m.values[0..16]);
}

@c fn qjs_mat_to_json(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const m = getMatrixPtr(ctx, this_val, false) orelse return jsException();
    const obj = JS_NewObject(ctx);
    const v = m.values;
    unsafe {
        * = JS_SetPropertyStr(ctx, obj, "a", jsFloat(v[0]));
        * = JS_SetPropertyStr(ctx, obj, "b", jsFloat(v[1]));
        * = JS_SetPropertyStr(ctx, obj, "c", jsFloat(v[4]));
        * = JS_SetPropertyStr(ctx, obj, "d", jsFloat(v[5]));
        * = JS_SetPropertyStr(ctx, obj, "e", jsFloat(v[12]));
        * = JS_SetPropertyStr(ctx, obj, "f", jsFloat(v[13]));
        * = JS_SetPropertyStr(ctx, obj, "m11", jsFloat(v[0]));
        * = JS_SetPropertyStr(ctx, obj, "m12", jsFloat(v[1]));
        * = JS_SetPropertyStr(ctx, obj, "m13", jsFloat(v[2]));
        * = JS_SetPropertyStr(ctx, obj, "m14", jsFloat(v[3]));
        * = JS_SetPropertyStr(ctx, obj, "m21", jsFloat(v[4]));
        * = JS_SetPropertyStr(ctx, obj, "m22", jsFloat(v[5]));
        * = JS_SetPropertyStr(ctx, obj, "m23", jsFloat(v[6]));
        * = JS_SetPropertyStr(ctx, obj, "m24", jsFloat(v[7]));
        * = JS_SetPropertyStr(ctx, obj, "m31", jsFloat(v[8]));
        * = JS_SetPropertyStr(ctx, obj, "m32", jsFloat(v[9]));
        * = JS_SetPropertyStr(ctx, obj, "m33", jsFloat(v[10]));
        * = JS_SetPropertyStr(ctx, obj, "m34", jsFloat(v[11]));
        * = JS_SetPropertyStr(ctx, obj, "m41", jsFloat(v[12]));
        * = JS_SetPropertyStr(ctx, obj, "m42", jsFloat(v[13]));
        * = JS_SetPropertyStr(ctx, obj, "m43", jsFloat(v[14]));
        * = JS_SetPropertyStr(ctx, obj, "m44", jsFloat(v[15]));
        * = JS_SetPropertyStr(ctx, obj, "is2D", jsBool(m.is2D));
        * = JS_SetPropertyStr(ctx, obj, "isIdentity", jsBool(
            v[0] == 1.0 && v[1] == 0.0 && v[2] == 0.0 && v[3] == 0.0 &&
            v[4] == 0.0 && v[5] == 1.0 && v[6] == 0.0 && v[7] == 0.0 &&
            v[8] == 0.0 && v[9] == 0.0 && v[10] == 1.0 && v[11] == 0.0 &&
            v[12] == 0.0 && v[13] == 0.0 && v[14] == 0.0 && v[15] == 1.0
        ));
    }
    return obj;
}

@c fn qjs_mat_to_string(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const m = getMatrixPtr(ctx, this_val, false) orelse return jsException();
    const v = m.values;
    let out = std.ArrayListUnmanaged(u8).empty;
    const alloc = std.heap.c_allocator;
    defer out.deinit(alloc);
    let nb: [64]u8 = undefined;
    if (m.is2D) {
        const vals2d: [6]f64 = [v[0], v[1], v[4], v[5], v[12], v[13]];
        for (x of vals2d) {
            if (!std.math.isFinite(x)) return webidlThrowDOMException(ctx, "Failed to execute 'toString' on 'DOMMatrixReadOnly': Matrix contains non-finite values.", "InvalidStateError");
        }
        out.appendSlice(alloc, "matrix(") catch return jsException();
        let i: usize = 0;
        while (i < 6) : (i += 1) {
            if (i > 0) out.appendSlice(alloc, ", ") catch return jsException();
            out.appendSlice(alloc, formatJsNumber(vals2d[i], &nb)) catch return jsException();
        }
        out.appendSlice(alloc, ")") catch return jsException();
    } else {
        for (x of v) {
            if (!std.math.isFinite(x)) return webidlThrowDOMException(ctx, "Failed to execute 'toString' on 'DOMMatrixReadOnly': Matrix contains non-finite values.", "InvalidStateError");
        }
        out.appendSlice(alloc, "matrix3d(") catch return jsException();
        let i: usize = 0;
        while (i < 16) : (i += 1) {
            if (i > 0) out.appendSlice(alloc, ", ") catch return jsException();
            out.appendSlice(alloc, formatJsNumber(v[i], &nb)) catch return jsException();
        }
        out.appendSlice(alloc, ")") catch return jsException();
    }
    return jsNewString(ctx, out.items);
}

// ==================== Unit & NumericType Algebra ====================

const UnitKind = enum(u8) {
    number,
    percent,
    length,
    angle,
    time,
    frequency,
    resolution,
    flex,
};

struct UnitInfo {
    name: []const u8;
    kind: UnitKind;
    factor: f64;
    has_factor: bool;
}

const UNIT_TABLE: [64]UnitInfo = [
    UnitInfo { name: "number", kind: .number, factor: 1.0, has_factor: true },
    UnitInfo { name: "percent", kind: .percent, factor: 1.0, has_factor: true },
    UnitInfo { name: "px", kind: .length, factor: 1.0, has_factor: true },
    UnitInfo { name: "cm", kind: .length, factor: 96.0 / 2.54, has_factor: true },
    UnitInfo { name: "mm", kind: .length, factor: 96.0 / 25.4, has_factor: true },
    UnitInfo { name: "q", kind: .length, factor: 96.0 / 101.6, has_factor: true },
    UnitInfo { name: "in", kind: .length, factor: 96.0, has_factor: true },
    UnitInfo { name: "pt", kind: .length, factor: 96.0 / 72.0, has_factor: true },
    UnitInfo { name: "pc", kind: .length, factor: 16.0, has_factor: true },
    UnitInfo { name: "em", kind: .length, factor: 1.0, has_factor: false },
    UnitInfo { name: "rem", kind: .length, factor: 1.0, has_factor: false },
    UnitInfo { name: "ex", kind: .length, factor: 1.0, has_factor: false },
    UnitInfo { name: "rex", kind: .length, factor: 1.0, has_factor: false },
    UnitInfo { name: "cap", kind: .length, factor: 1.0, has_factor: false },
    UnitInfo { name: "rcap", kind: .length, factor: 1.0, has_factor: false },
    UnitInfo { name: "ch", kind: .length, factor: 1.0, has_factor: false },
    UnitInfo { name: "rch", kind: .length, factor: 1.0, has_factor: false },
    UnitInfo { name: "ic", kind: .length, factor: 1.0, has_factor: false },
    UnitInfo { name: "ric", kind: .length, factor: 1.0, has_factor: false },
    UnitInfo { name: "lh", kind: .length, factor: 1.0, has_factor: false },
    UnitInfo { name: "rlh", kind: .length, factor: 1.0, has_factor: false },
    UnitInfo { name: "vw", kind: .length, factor: 1.0, has_factor: false },
    UnitInfo { name: "vh", kind: .length, factor: 1.0, has_factor: false },
    UnitInfo { name: "vi", kind: .length, factor: 1.0, has_factor: false },
    UnitInfo { name: "vb", kind: .length, factor: 1.0, has_factor: false },
    UnitInfo { name: "vmin", kind: .length, factor: 1.0, has_factor: false },
    UnitInfo { name: "vmax", kind: .length, factor: 1.0, has_factor: false },
    UnitInfo { name: "svw", kind: .length, factor: 1.0, has_factor: false },
    UnitInfo { name: "svh", kind: .length, factor: 1.0, has_factor: false },
    UnitInfo { name: "svi", kind: .length, factor: 1.0, has_factor: false },
    UnitInfo { name: "svb", kind: .length, factor: 1.0, has_factor: false },
    UnitInfo { name: "svmin", kind: .length, factor: 1.0, has_factor: false },
    UnitInfo { name: "svmax", kind: .length, factor: 1.0, has_factor: false },
    UnitInfo { name: "lvw", kind: .length, factor: 1.0, has_factor: false },
    UnitInfo { name: "lvh", kind: .length, factor: 1.0, has_factor: false },
    UnitInfo { name: "lvi", kind: .length, factor: 1.0, has_factor: false },
    UnitInfo { name: "lvb", kind: .length, factor: 1.0, has_factor: false },
    UnitInfo { name: "lvmin", kind: .length, factor: 1.0, has_factor: false },
    UnitInfo { name: "lvmax", kind: .length, factor: 1.0, has_factor: false },
    UnitInfo { name: "dvw", kind: .length, factor: 1.0, has_factor: false },
    UnitInfo { name: "dvh", kind: .length, factor: 1.0, has_factor: false },
    UnitInfo { name: "dvi", kind: .length, factor: 1.0, has_factor: false },
    UnitInfo { name: "dvb", kind: .length, factor: 1.0, has_factor: false },
    UnitInfo { name: "dvmin", kind: .length, factor: 1.0, has_factor: false },
    UnitInfo { name: "dvmax", kind: .length, factor: 1.0, has_factor: false },
    UnitInfo { name: "cqw", kind: .length, factor: 1.0, has_factor: false },
    UnitInfo { name: "cqh", kind: .length, factor: 1.0, has_factor: false },
    UnitInfo { name: "cqi", kind: .length, factor: 1.0, has_factor: false },
    UnitInfo { name: "cqb", kind: .length, factor: 1.0, has_factor: false },
    UnitInfo { name: "cqmin", kind: .length, factor: 1.0, has_factor: false },
    UnitInfo { name: "cqmax", kind: .length, factor: 1.0, has_factor: false },
    UnitInfo { name: "deg", kind: .angle, factor: 1.0, has_factor: true },
    UnitInfo { name: "grad", kind: .angle, factor: 0.9, has_factor: true },
    UnitInfo { name: "rad", kind: .angle, factor: 180.0 / std.math.pi, has_factor: true },
    UnitInfo { name: "turn", kind: .angle, factor: 360.0, has_factor: true },
    UnitInfo { name: "s", kind: .time, factor: 1.0, has_factor: true },
    UnitInfo { name: "ms", kind: .time, factor: 0.001, has_factor: true },
    UnitInfo { name: "hz", kind: .frequency, factor: 1.0, has_factor: true },
    UnitInfo { name: "khz", kind: .frequency, factor: 1000.0, has_factor: true },
    UnitInfo { name: "dppx", kind: .resolution, factor: 1.0, has_factor: true },
    UnitInfo { name: "dpi", kind: .resolution, factor: 1.0 / 96.0, has_factor: true },
    UnitInfo { name: "dpcm", kind: .resolution, factor: 2.54 / 96.0, has_factor: true },
    UnitInfo { name: "x", kind: .resolution, factor: 1.0, has_factor: true },
    UnitInfo { name: "fr", kind: .flex, factor: 1.0, has_factor: true },
];

fn lookupUnit(raw: []const u8): UnitInfo? {
    let lbuf: [32]u8 = undefined;
    if (raw.len > lbuf.len) return null;
    const lower = toLowerBuf(raw, &lbuf);
    for (u of UNIT_TABLE) {
        if (std.mem.eql(u8, u.name, lower)) return u;
    }
    return null;
}

fn canonicalUnitName(unit: []const u8): []const u8 {
    const info = lookupUnit(unit) orelse return unit;
    if (!info.has_factor) return info.name;
    return switch (info.kind) {
        .length => "px",
        .angle => "deg",
        .time => "s",
        .frequency => "hz",
        .resolution => "dppx",
        else => info.name,
    };
}

struct NumericType {
    length: i32;
    angle: i32;
    time: i32;
    frequency: i32;
    resolution: i32;
    flex: i32;
    percent: i32;
    percent_hint: i8; // -1 = none, 0..5 = base index
}

fn emptyNumericType(): NumericType {
    return NumericType { length: 0, angle: 0, time: 0, frequency: 0, resolution: 0, flex: 0, percent: 0, percent_hint: -1 };
}

fn numericTypeForUnit(unit: []const u8): NumericType {
    let t = emptyNumericType();
    const info = lookupUnit(unit) orelse return t;
    switch (info.kind) {
        .length => t.length = 1,
        .angle => t.angle = 1,
        .time => t.time = 1,
        .frequency => t.frequency = 1,
        .resolution => t.resolution = 1,
        .flex => t.flex = 1,
        .percent => t.percent = 1,
        .number => {},
    }
    return t;
}

fn numTypeEq(a: NumericType, b: NumericType): bool {
    return a.length == b.length && a.angle == b.angle && a.time == b.time &&
        a.frequency == b.frequency && a.resolution == b.resolution &&
        a.flex == b.flex && a.percent == b.percent && a.percent_hint == b.percent_hint;
}

fn applyPercentHint(t: NumericType, hint: i8): NumericType {
    const p = t.percent;
    let res_t = NumericType{
        length: t.length,
        angle: t.angle,
        time: t.time,
        frequency: t.frequency,
        resolution: t.resolution,
        flex: t.flex,
        percent: 0,
        percent_hint: hint,
    };
    if (p != 0) {
        if (hint == 0) res_t.length += p
        else if (hint == 1) res_t.angle += p
        else if (hint == 2) res_t.time += p
        else if (hint == 3) res_t.frequency += p
        else if (hint == 4) res_t.resolution += p
        else if (hint == 5) res_t.flex += p;
    }
    return res_t;
}

fn addNumericTypes(a: NumericType, b: NumericType): NumericType? {
    if (a.percent_hint >= 0 && b.percent_hint >= 0 && a.percent_hint != b.percent_hint) return null;
    const hint: i8 = if (a.percent_hint >= 0) a.percent_hint else b.percent_hint;
    if (hint >= 0) {
        const left = applyPercentHint(a, hint);
        const right = applyPercentHint(b, hint);
        if (numTypeEq(left, right)) return left;
        return null;
    }
    if (numTypeEq(a, b)) return a;
    let h: i8 = 0;
    while (h < 6) : (h += 1) {
        const left = applyPercentHint(a, h);
        const right = applyPercentHint(b, h);
        if (numTypeEq(left, right)) return left;
    }
    return null;
}

fn multiplyNumericTypes(a: NumericType, b: NumericType): NumericType? {
    if (a.percent_hint >= 0 && b.percent_hint >= 0 && a.percent_hint != b.percent_hint) return null;
    const hint: i8 = if (a.percent_hint >= 0) a.percent_hint else b.percent_hint;
    const left = if (hint >= 0) applyPercentHint(a, hint) else a;
    const right = if (hint >= 0) applyPercentHint(b, hint) else b;
    return NumericType {
        length: left.length + right.length,
        angle: left.angle + right.angle,
        time: left.time + right.time,
        frequency: left.frequency + right.frequency,
        resolution: left.resolution + right.resolution,
        flex: left.flex + right.flex,
        percent: left.percent + right.percent,
        percent_hint: hint,
    };
}

fn invertNumericType(t: NumericType): NumericType {
    return NumericType {
        length: -t.length,
        angle: -t.angle,
        time: -t.time,
        frequency: -t.frequency,
        resolution: -t.resolution,
        flex: -t.flex,
        percent: -t.percent,
        percent_hint: t.percent_hint,
    };
}

fn hintIndexToName(hint: i8): []const u8 {
    return switch (hint) {
        0 => "length",
        1 => "angle",
        2 => "time",
        3 => "frequency",
        4 => "resolution",
        5 => "flex",
        else => "percent",
    };
}

fn numericTypeToJsObj(ctx: *JSContext, t: NumericType): JSValue {
    const obj = JS_NewObject(ctx);
    unsafe {
        if (t.length != 0) * = JS_SetPropertyStr(ctx, obj, "length", jsInt(t.length));
        if (t.angle != 0) * = JS_SetPropertyStr(ctx, obj, "angle", jsInt(t.angle));
        if (t.time != 0) * = JS_SetPropertyStr(ctx, obj, "time", jsInt(t.time));
        if (t.frequency != 0) * = JS_SetPropertyStr(ctx, obj, "frequency", jsInt(t.frequency));
        if (t.resolution != 0) * = JS_SetPropertyStr(ctx, obj, "resolution", jsInt(t.resolution));
        if (t.flex != 0) * = JS_SetPropertyStr(ctx, obj, "flex", jsInt(t.flex));
        if (t.percent != 0) * = JS_SetPropertyStr(ctx, obj, "percent", jsInt(t.percent));
        if (t.percent_hint >= 0) {
            const hn = hintIndexToName(t.percent_hint);
            * = JS_SetPropertyStr(ctx, obj, "percentHint", jsNewString(ctx, hn));
        }
    }
    return obj;
}

// ==================== CSSStyleValue & Subclasses Data ====================

struct CssStyleValueData {
    css_text: []u8;
    associated_property: []u8;
    has_assoc: bool;
}

struct CssUnitValueData {
    value: f64;
    unit: []u8;
    associated_property: []u8;
    has_assoc: bool;
}

struct CssNumericArrayData {
    items: []JSValue;
}

struct CssMathVariadicData {
    operator: []const u8;
    values_obj: JSValue;
    associated_property: []u8;
    has_assoc: bool;
}

struct CssMathUnaryData {
    operator: []const u8;
    value_obj: JSValue;
    associated_property: []u8;
    has_assoc: bool;
}

struct CssMathClampData {
    lower_obj: JSValue;
    value_obj: JSValue;
    upper_obj: JSValue;
    associated_property: []u8;
    has_assoc: bool;
}

// Finalizers & GC Marks

@c fn qjs_style_val_finalizer(rt: *JSRuntime, val: JSValue) {
    * = rt;
    let ptr: *!? = JS_GetOpaque(val, g_css_style_value_class_id);
    if (ptr == null) ptr = JS_GetOpaque(val, g_css_image_value_class_id);
    if (ptr == null) ptr = JS_GetOpaque(val, g_css_keyword_value_class_id);
    if (ptr == null) ptr = JS_GetOpaque(val, g_css_numeric_value_class_id);
    if (ptr == null) ptr = JS_GetOpaque(val, g_css_color_value_class_id);
    if (ptr != null) {
        const d = unsafe { @as(*CssStyleValueData, @ptrCast(ptr.?)) };
        freeStr(d.css_text);
        freeStr(d.associated_property);
        std.heap.c_allocator.destroy(d);
    }
}

@c fn qjs_unit_val_finalizer(rt: *JSRuntime, val: JSValue) {
    * = rt;
    if (ptr := JS_GetOpaque(val, g_css_unit_value_class_id)) {
        const d = unsafe { @as(*CssUnitValueData, @ptrCast(ptr)) };
        freeStr(d.unit);
        freeStr(d.associated_property);
        std.heap.c_allocator.destroy(d);
    }
}

@c fn qjs_num_array_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_css_numeric_array_class_id)) {
        const d = unsafe { @as(*CssNumericArrayData, @ptrCast(ptr)) };
        for (it of d.items) JS_FreeValueRT(rt, it);
        if (d.items.len > 0) std.heap.c_allocator.free(d.items);
        std.heap.c_allocator.destroy(d);
    }
}

@c fn qjs_num_array_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_css_numeric_array_class_id)) {
        const d = unsafe { @as(*CssNumericArrayData, @ptrCast(ptr)) };
        for (it of d.items) JS_MarkValue(rt, it, mark_func);
    }
}

@c fn qjs_math_variadic_finalizer(rt: *JSRuntime, val: JSValue) {
    let ptr: *!? = JS_GetOpaque(val, g_css_math_sum_class_id);
    if (ptr == null) ptr = JS_GetOpaque(val, g_css_math_product_class_id);
    if (ptr == null) ptr = JS_GetOpaque(val, g_css_math_min_class_id);
    if (ptr == null) ptr = JS_GetOpaque(val, g_css_math_max_class_id);
    if (ptr != null) {
        const d = unsafe { @as(*CssMathVariadicData, @ptrCast(ptr.?)) };
        JS_FreeValueRT(rt, d.values_obj);
        freeStr(d.associated_property);
        std.heap.c_allocator.destroy(d);
    }
}

@c fn qjs_math_variadic_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    let ptr: *!? = JS_GetOpaque(val, g_css_math_sum_class_id);
    if (ptr == null) ptr = JS_GetOpaque(val, g_css_math_product_class_id);
    if (ptr == null) ptr = JS_GetOpaque(val, g_css_math_min_class_id);
    if (ptr == null) ptr = JS_GetOpaque(val, g_css_math_max_class_id);
    if (ptr != null) {
        const d = unsafe { @as(*CssMathVariadicData, @ptrCast(ptr.?)) };
        JS_MarkValue(rt, d.values_obj, mark_func);
    }
}

@c fn qjs_math_unary_finalizer(rt: *JSRuntime, val: JSValue) {
    let ptr: *!? = JS_GetOpaque(val, g_css_math_negate_class_id);
    if (ptr == null) ptr = JS_GetOpaque(val, g_css_math_invert_class_id);
    if (ptr != null) {
        const d = unsafe { @as(*CssMathUnaryData, @ptrCast(ptr.?)) };
        JS_FreeValueRT(rt, d.value_obj);
        freeStr(d.associated_property);
        std.heap.c_allocator.destroy(d);
    }
}

@c fn qjs_math_unary_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    let ptr: *!? = JS_GetOpaque(val, g_css_math_negate_class_id);
    if (ptr == null) ptr = JS_GetOpaque(val, g_css_math_invert_class_id);
    if (ptr != null) {
        const d = unsafe { @as(*CssMathUnaryData, @ptrCast(ptr.?)) };
        JS_MarkValue(rt, d.value_obj, mark_func);
    }
}

@c fn qjs_math_clamp_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_css_math_clamp_class_id)) {
        const d = unsafe { @as(*CssMathClampData, @ptrCast(ptr)) };
        JS_FreeValueRT(rt, d.lower_obj);
        JS_FreeValueRT(rt, d.value_obj);
        JS_FreeValueRT(rt, d.upper_obj);
        freeStr(d.associated_property);
        std.heap.c_allocator.destroy(d);
    }
}

@c fn qjs_math_clamp_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_css_math_clamp_class_id)) {
        const d = unsafe { @as(*CssMathClampData, @ptrCast(ptr)) };
        JS_MarkValue(rt, d.lower_obj, mark_func);
        JS_MarkValue(rt, d.value_obj, mark_func);
        JS_MarkValue(rt, d.upper_obj, mark_func);
    }
}

// Creation helpers

fn makeStyleValueInstance(ctx: *JSContext, cid: u32, css_text: []const u8, assoc_prop: ([]const u8)?): JSValue {
    const alloc = std.heap.c_allocator;
    let d = alloc.create(CssStyleValueData) catch return jsException();
    d.* = CssStyleValueData {
        css_text: dupStr(css_text),
        associated_property: if (ap := assoc_prop) dupStr(ap) else dupStr(""),
        has_assoc: assoc_prop != null,
    };
    const obj = JS_NewObjectClass(ctx, cid);
    if (jsIsException(obj)) {
        freeStr(d.css_text);
        freeStr(d.associated_property);
        alloc.destroy(d);
        return obj;
    }
    * = JS_SetOpaque(obj, d);
    return obj;
}

fn makeUnitValueInstance(ctx: *JSContext, value: f64, unit: []const u8): JSValue {
    const alloc = std.heap.c_allocator;
    let d = alloc.create(CssUnitValueData) catch return jsException();
    d.* = CssUnitValueData {
        value: value,
        unit: dupStr(unit),
        associated_property: dupStr(""),
        has_assoc: false,
    };
    const obj = JS_NewObjectClass(ctx, g_css_unit_value_class_id);
    if (jsIsException(obj)) {
        freeStr(d.unit);
        freeStr(d.associated_property);
        alloc.destroy(d);
        return obj;
    }
    * = JS_SetOpaque(obj, d);
    return obj;
}

fn makeNumericArrayInstance(ctx: *JSContext, items: []const JSValue): JSValue {
    const alloc = std.heap.c_allocator;
    let d = alloc.create(CssNumericArrayData) catch return jsException();
    let arr: []JSValue = undefined;
    if (items.len == 0) {
        let empty: [0]JSValue = [];
        arr = empty[0..0];
    } else {
        arr = alloc.alloc(JSValue, items.len) catch {
            alloc.destroy(d);
            return jsException();
        };
        let i: usize = 0;
        while (i < items.len) : (i += 1) {
            arr[i] = JS_DupValue(ctx, items[i]);
        }
    }
    d.* = CssNumericArrayData { items: arr };
    const obj = JS_NewObjectClass(ctx, g_css_numeric_array_class_id);
    if (jsIsException(obj)) {
        for (it of arr) JS_FreeValue(ctx, it);
        if (arr.len > 0) alloc.free(arr);
        alloc.destroy(d);
        return obj;
    }
    * = JS_SetOpaque(obj, d);
    let i: u32 = 0;
    while (i < items.len) : (i += 1) {
        * = defineIndexProp(ctx, obj, i, JS_DupValue(ctx, items[i]), JS_PROP_ENUMERABLE);
    }
    preventExtensionsObj(ctx, obj);
    return obj;
}

fn isNumericValueObj(val: JSValue): bool {
    if (val.tag != JS_TAG_OBJECT) return false;
    return JS_GetOpaque(val, g_css_unit_value_class_id) != null ||
        JS_GetOpaque(val, g_css_math_sum_class_id) != null ||
        JS_GetOpaque(val, g_css_math_product_class_id) != null ||
        JS_GetOpaque(val, g_css_math_negate_class_id) != null ||
        JS_GetOpaque(val, g_css_math_invert_class_id) != null ||
        JS_GetOpaque(val, g_css_math_min_class_id) != null ||
        JS_GetOpaque(val, g_css_math_max_class_id) != null ||
        JS_GetOpaque(val, g_css_math_clamp_class_id) != null ||
        JS_GetOpaque(val, g_css_numeric_value_class_id) != null;
}

fn computeNumericType(val: JSValue): NumericType? {
    if (ptr := JS_GetOpaque(val, g_css_unit_value_class_id)) {
        const d = unsafe { @as(*CssUnitValueData, @ptrCast(ptr)) };
        return numericTypeForUnit(d.unit);
    }
    if (ptr := JS_GetOpaque(val, g_css_math_negate_class_id)) {
        const d = unsafe { @as(*CssMathUnaryData, @ptrCast(ptr)) };
        return computeNumericType(d.value_obj);
    }
    if (ptr := JS_GetOpaque(val, g_css_math_invert_class_id)) {
        const d = unsafe { @as(*CssMathUnaryData, @ptrCast(ptr)) };
        const inner = computeNumericType(d.value_obj) orelse return null;
        return invertNumericType(inner);
    }
    let var_ptr: *!? = JS_GetOpaque(val, g_css_math_sum_class_id);
    if (var_ptr == null) var_ptr = JS_GetOpaque(val, g_css_math_min_class_id);
    if (var_ptr == null) var_ptr = JS_GetOpaque(val, g_css_math_max_class_id);
    if (var_ptr != null) {
        const d = unsafe { @as(*CssMathVariadicData, @ptrCast(var_ptr.?)) };
        const arr_ptr = JS_GetOpaque(d.values_obj, g_css_numeric_array_class_id) orelse return null;
        const arr = unsafe { @as(*CssNumericArrayData, @ptrCast(arr_ptr)) };
        if (arr.items.len == 0) return null;
        let acc = computeNumericType(arr.items[0]) orelse return null;
        let i: usize = 1;
        while (i < arr.items.len) : (i += 1) {
            const nt = computeNumericType(arr.items[i]) orelse return null;
            acc = addNumericTypes(acc, nt) orelse return null;
        }
        return acc;
    }
    if (ptr := JS_GetOpaque(val, g_css_math_product_class_id)) {
        const d = unsafe { @as(*CssMathVariadicData, @ptrCast(ptr)) };
        const arr_ptr = JS_GetOpaque(d.values_obj, g_css_numeric_array_class_id) orelse return null;
        const arr = unsafe { @as(*CssNumericArrayData, @ptrCast(arr_ptr)) };
        if (arr.items.len == 0) return null;
        let acc = computeNumericType(arr.items[0]) orelse return null;
        let i: usize = 1;
        while (i < arr.items.len) : (i += 1) {
            const nt = computeNumericType(arr.items[i]) orelse return null;
            acc = multiplyNumericTypes(acc, nt) orelse return null;
        }
        return acc;
    }
    if (ptr := JS_GetOpaque(val, g_css_math_clamp_class_id)) {
        const d = unsafe { @as(*CssMathClampData, @ptrCast(ptr)) };
        const lt = computeNumericType(d.lower_obj) orelse return null;
        const vt = computeNumericType(d.value_obj) orelse return null;
        const ut = computeNumericType(d.upper_obj) orelse return null;
        const lv = addNumericTypes(lt, vt) orelse return null;
        return addNumericTypes(lv, ut);
    }
    if (JS_GetOpaque(val, g_css_numeric_value_class_id) != null) {
        return emptyNumericType();
    }
    return null;
}

fn toNumericValueObj(ctx: *JSContext, val: JSValue): JSValue {
    if (isNumericValueObj(val)) return JS_DupValue(ctx, val);
    let f: f64 = 0.0;
    if (JS_ToFloat64(ctx, &f, val) < 0 || !std.math.isFinite(f)) {
        return webidlThrowTypeError(ctx, "CSS unit value must be finite");
    }
    return makeUnitValueInstance(ctx, f, "number");
}

fn makeMathVariadicInstance(ctx: *JSContext, cid: u32, op: []const u8, items: []const JSValue, is_product: bool): JSValue {
    if (items.len == 0) {
        return webidlThrowDOMException(ctx, "At least one value is required", "SyntaxError");
    }
    const alloc = std.heap.c_allocator;
    let num_list = std.ArrayListUnmanaged(JSValue).empty;
    defer {
        for (it of num_list.items) JS_FreeValue(ctx, it);
        num_list.deinit(alloc);
    }
    for (it of items) {
        const nv = toNumericValueObj(ctx, it);
        if (jsIsException(nv)) return nv;
        num_list.append(alloc, nv) catch return jsException();
    }
    // Validate types
    let acc = computeNumericType(num_list.items[0]) orelse return webidlThrowTypeError(ctx, "Incompatible numeric types");
    let i: usize = 1;
    while (i < num_list.items.len) : (i += 1) {
        const nt = computeNumericType(num_list.items[i]) orelse return webidlThrowTypeError(ctx, "Incompatible numeric types");
        if (is_product) {
            acc = multiplyNumericTypes(acc, nt) orelse return webidlThrowTypeError(ctx, "Incompatible numeric types");
        } else {
            acc = addNumericTypes(acc, nt) orelse return webidlThrowTypeError(ctx, "Incompatible numeric types");
        }
    }
    const arr_obj = makeNumericArrayInstance(ctx, num_list.items);
    if (jsIsException(arr_obj)) return arr_obj;

    let d = alloc.create(CssMathVariadicData) catch {
        JS_FreeValue(ctx, arr_obj);
        return jsException();
    };
    d.* = CssMathVariadicData {
        operator: op,
        values_obj: arr_obj,
        associated_property: dupStr(""),
        has_assoc: false,
    };
    const obj = JS_NewObjectClass(ctx, cid);
    if (jsIsException(obj)) {
        JS_FreeValue(ctx, arr_obj);
        freeStr(d.associated_property);
        alloc.destroy(d);
        return obj;
    }
    * = JS_SetOpaque(obj, d);
    preventExtensionsObj(ctx, obj);
    return obj;
}

fn makeMathUnaryInstance(ctx: *JSContext, cid: u32, op: []const u8, val: JSValue): JSValue {
    const nv = toNumericValueObj(ctx, val);
    if (jsIsException(nv)) return nv;
    const alloc = std.heap.c_allocator;
    let d = alloc.create(CssMathUnaryData) catch {
        JS_FreeValue(ctx, nv);
        return jsException();
    };
    d.* = CssMathUnaryData {
        operator: op,
        value_obj: nv,
        associated_property: dupStr(""),
        has_assoc: false,
    };
    const obj = JS_NewObjectClass(ctx, cid);
    if (jsIsException(obj)) {
        JS_FreeValue(ctx, nv);
        freeStr(d.associated_property);
        alloc.destroy(d);
        return obj;
    }
    * = JS_SetOpaque(obj, d);
    preventExtensionsObj(ctx, obj);
    return obj;
}

fn makeMathClampInstance(ctx: *JSContext, lower: JSValue, val: JSValue, upper: JSValue): JSValue {
    const lo = toNumericValueObj(ctx, lower);
    if (jsIsException(lo)) return lo;
    const mi = toNumericValueObj(ctx, val);
    if (jsIsException(mi)) { JS_FreeValue(ctx, lo); return mi; }
    const up = toNumericValueObj(ctx, upper);
    if (jsIsException(up)) { JS_FreeValue(ctx, lo); JS_FreeValue(ctx, mi); return up; }

    const lt = computeNumericType(lo);
    const vt = computeNumericType(mi);
    const ut = computeNumericType(up);
    if (lt == null || vt == null || ut == null) {
        JS_FreeValue(ctx, lo); JS_FreeValue(ctx, mi); JS_FreeValue(ctx, up);
        return webidlThrowTypeError(ctx, "Incompatible numeric types");
    }
    const lv = addNumericTypes(lt.?, vt.?);
    if (lv == null || addNumericTypes(lv.?, ut.?) == null) {
        JS_FreeValue(ctx, lo); JS_FreeValue(ctx, mi); JS_FreeValue(ctx, up);
        return webidlThrowTypeError(ctx, "Incompatible numeric types");
    }

    const alloc = std.heap.c_allocator;
    let d = alloc.create(CssMathClampData) catch {
        JS_FreeValue(ctx, lo); JS_FreeValue(ctx, mi); JS_FreeValue(ctx, up);
        return jsException();
    };
    d.* = CssMathClampData {
        lower_obj: lo,
        value_obj: mi,
        upper_obj: up,
        associated_property: dupStr(""),
        has_assoc: false,
    };
    const obj = JS_NewObjectClass(ctx, g_css_math_clamp_class_id);
    if (jsIsException(obj)) {
        JS_FreeValue(ctx, lo); JS_FreeValue(ctx, mi); JS_FreeValue(ctx, up);
        freeStr(d.associated_property);
        alloc.destroy(d);
        return obj;
    }
    * = JS_SetOpaque(obj, d);
    return obj;
}

// CSSStyleValue methods

@c fn qjs_css_style_value_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target; * = argc; * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

@c fn qjs_css_style_value_to_string(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (ptr := JS_GetOpaque(this_val, g_css_style_value_class_id)) {
        const d = unsafe { @as(*CssStyleValueData, @ptrCast(ptr)) };
        return jsNewString(ctx, d.css_text);
    }
    if (ptr := JS_GetOpaque(this_val, g_css_image_value_class_id)) {
        const d = unsafe { @as(*CssStyleValueData, @ptrCast(ptr)) };
        return jsNewString(ctx, d.css_text);
    }
    if (ptr := JS_GetOpaque(this_val, g_css_keyword_value_class_id)) {
        const d = unsafe { @as(*CssStyleValueData, @ptrCast(ptr)) };
        return jsNewString(ctx, d.css_text);
    }
    if (ptr := JS_GetOpaque(this_val, g_css_numeric_value_class_id)) {
        const d = unsafe { @as(*CssStyleValueData, @ptrCast(ptr)) };
        return jsNewString(ctx, d.css_text);
    }
    if (ptr := JS_GetOpaque(this_val, g_css_color_value_class_id)) {
        const d = unsafe { @as(*CssStyleValueData, @ptrCast(ptr)) };
        return jsNewString(ctx, d.css_text);
    }
    return jsNewString(ctx, "");
}

// CSSImageValue
@c fn qjs_css_image_value_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target;
    let css_text: []u8 = dupStr("");
    if (argc >= 1 && !jsIsUndefined(unsafe { argv[0] })) {
        freeStr(css_text);
        css_text = jsValToOwnedStr(ctx, unsafe { argv[0] }) orelse return jsException();
    }
    defer freeStr(css_text);
    let assoc: ([]u8)? = null;
    if (argc >= 2 && !jsIsUndefined(unsafe { argv[1] }) && !jsIsNull(unsafe { argv[1] })) {
        assoc = jsValToOwnedStr(ctx, unsafe { argv[1] });
    }
    defer if (a := assoc) freeStr(a);
    return makeStyleValueInstance(ctx, g_css_image_value_class_id, css_text, assoc);
}

// CSSKeywordValue
@c fn qjs_css_keyword_value_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) return webidlThrowTypeError(ctx, "Failed to construct 'CSSKeywordValue': Please use the 'new' operator.");
    if (argc < 1) return webidlThrowTypeError(ctx, "CSS keyword must not be empty");
    const s = jsValToOwnedStr(ctx, unsafe { argv[0] }) orelse return jsException();
    defer freeStr(s);
    if (s.len == 0) return webidlThrowTypeError(ctx, "CSS keyword must not be empty");
    return makeStyleValueInstance(ctx, g_css_keyword_value_class_id, s, null);
}

@c fn qjs_css_keyword_value_get_value(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = JS_GetOpaque(this_val, g_css_keyword_value_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation");
    const d = unsafe { @as(*CssStyleValueData, @ptrCast(ptr)) };
    return jsNewString(ctx, d.css_text);
}

@c fn qjs_css_keyword_value_set_value(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = JS_GetOpaque(this_val, g_css_keyword_value_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation");
    const d = unsafe { @as(*CssStyleValueData, @ptrCast(ptr)) };
    if (argc < 1) return webidlThrowTypeError(ctx, "CSS keyword must not be empty");
    const s = jsValToOwnedStr(ctx, unsafe { argv[0] }) orelse return jsException();
    if (s.len == 0) {
        freeStr(s);
        return webidlThrowTypeError(ctx, "CSS keyword must not be empty");
    }
    freeStr(d.css_text);
    d.css_text = s;
    return jsUndefined();
}

// CSSUnitValue
@c fn qjs_css_unit_value_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) return webidlThrowTypeError(ctx, "Failed to construct 'CSSUnitValue': Please use the 'new' operator.");
    if (argc < 2) return webidlThrowTypeError(ctx, "CSSUnitValue requires value and unit");
    let f: f64 = 0.0;
    if (JS_ToFloat64(ctx, &f, unsafe { argv[0] }) < 0 || !std.math.isFinite(f)) {
        return webidlThrowTypeError(ctx, "CSS unit value must be finite");
    }
    const u_raw = jsValToOwnedStr(ctx, unsafe { argv[1] }) orelse return jsException();
    defer freeStr(u_raw);
    const info = lookupUnit(u_raw) orelse return webidlThrowTypeError(ctx, "Invalid unit");
    return makeUnitValueInstance(ctx, f, info.name);
}

@c fn qjs_css_unit_value_get_value(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = JS_GetOpaque(this_val, g_css_unit_value_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation");
    const d = unsafe { @as(*CssUnitValueData, @ptrCast(ptr)) };
    return jsFloat(d.value);
}

@c fn qjs_css_unit_value_set_value(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = JS_GetOpaque(this_val, g_css_unit_value_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation");
    const d = unsafe { @as(*CssUnitValueData, @ptrCast(ptr)) };
    if (argc < 1) return webidlThrowTypeError(ctx, "CSS unit value must be finite");
    let f: f64 = 0.0;
    if (JS_ToFloat64(ctx, &f, unsafe { argv[0] }) < 0 || !std.math.isFinite(f)) {
        return webidlThrowTypeError(ctx, "CSS unit value must be finite");
    }
    d.value = f;
    return jsUndefined();
}

@c fn qjs_css_unit_value_get_unit(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = JS_GetOpaque(this_val, g_css_unit_value_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation");
    const d = unsafe { @as(*CssUnitValueData, @ptrCast(ptr)) };
    return jsNewString(ctx, d.unit);
}

@c fn qjs_css_unit_value_to_string(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = JS_GetOpaque(this_val, g_css_unit_value_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation");
    const d = unsafe { @as(*CssUnitValueData, @ptrCast(ptr)) };
    let nb: [64]u8 = undefined;
    const nstr = formatJsNumber(d.value, &nb);
    const suffix: []const u8 = if (std.mem.eql(u8, d.unit, "number")) "" else if (std.mem.eql(u8, d.unit, "percent")) "%" else d.unit;
    let out = std.ArrayListUnmanaged(u8).empty;
    const alloc = std.heap.c_allocator;
    defer out.deinit(alloc);
    out.appendSlice(alloc, nstr) catch return jsException();
    out.appendSlice(alloc, suffix) catch return jsException();
    return jsNewString(ctx, out.items);
}

// CSSNumericArray methods

@c fn qjs_css_num_array_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) return webidlThrowTypeError(ctx, "Illegal constructor");
    if (argc < 1) return makeNumericArrayInstance(ctx, (&jsUndefined())[0..0]);
    const arg = unsafe { argv[0] };
    const len_val = unsafe { JS_GetPropertyStr(ctx, arg, "length") };
    defer JS_FreeValue(ctx, len_val);
    let len_i: i32 = 0;
    * = JS_ToInt32(ctx, &len_i, len_val);
    if (len_i <= 0) {
        let empty: [0]JSValue = [];
        return makeNumericArrayInstance(ctx, empty[0..0]);
    }
    const alloc = std.heap.c_allocator;
    let list = std.ArrayListUnmanaged(JSValue).empty;
    defer {
        for (it of list.items) JS_FreeValue(ctx, it);
        list.deinit(alloc);
    }
    let i: u32 = 0;
    while (i < @as(u32, @intCast(len_i))) : (i += 1) {
        const el = JS_GetPropertyUint32(ctx, arg, i);
        list.append(alloc, el) catch return jsException();
    }
    return makeNumericArrayInstance(ctx, list.items);
}

@c fn qjs_css_num_array_get_length(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = JS_GetOpaque(this_val, g_css_numeric_array_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation");
    const d = unsafe { @as(*CssNumericArrayData, @ptrCast(ptr)) };
    return jsInt(@intCast(d.items.len));
}

@c fn qjs_css_num_array_values(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = JS_GetOpaque(this_val, g_css_numeric_array_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation");
    const d = unsafe { @as(*CssNumericArrayData, @ptrCast(ptr)) };
    const arr = JS_NewArray(ctx);
    let i: u32 = 0;
    while (i < d.items.len) : (i += 1) {
        * = JS_SetPropertyUint32(ctx, arr, i, JS_DupValue(ctx, d.items[i]));
    }
    defer JS_FreeValue(ctx, arr);
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const sym_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Symbol") };
    defer JS_FreeValue(ctx, sym_ctor);
    const sym_iter = unsafe { JS_GetPropertyStr(ctx, sym_ctor, "iterator") };
    defer JS_FreeValue(ctx, sym_iter);
    const sym_atom = JS_ValueToAtom(ctx, sym_iter);
    defer JS_FreeAtom(ctx, sym_atom);
    const iter_fn = unsafe { JS_GetProperty(ctx, arr, sym_atom) };
    defer JS_FreeValue(ctx, iter_fn);
    let dummy: [1]JSValue = [jsUndefined()];
    return unsafe { JS_Call(ctx, iter_fn, arr, 0, @ptrCast(&dummy[0])) };
}

@c fn qjs_css_num_array_entries(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = JS_GetOpaque(this_val, g_css_numeric_array_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation");
    const d = unsafe { @as(*CssNumericArrayData, @ptrCast(ptr)) };
    const arr = JS_NewArray(ctx);
    let i: u32 = 0;
    while (i < d.items.len) : (i += 1) {
        const pair = JS_NewArray(ctx);
        * = JS_SetPropertyUint32(ctx, pair, 0, jsInt(@intCast(i)));
        * = JS_SetPropertyUint32(ctx, pair, 1, JS_DupValue(ctx, d.items[i]));
        * = JS_SetPropertyUint32(ctx, arr, i, pair);
    }
    defer JS_FreeValue(ctx, arr);
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const sym_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Symbol") };
    defer JS_FreeValue(ctx, sym_ctor);
    const sym_iter = unsafe { JS_GetPropertyStr(ctx, sym_ctor, "iterator") };
    defer JS_FreeValue(ctx, sym_iter);
    const sym_atom = JS_ValueToAtom(ctx, sym_iter);
    defer JS_FreeAtom(ctx, sym_atom);
    const iter_fn = unsafe { JS_GetProperty(ctx, arr, sym_atom) };
    defer JS_FreeValue(ctx, iter_fn);
    let dummy: [1]JSValue = [jsUndefined()];
    return unsafe { JS_Call(ctx, iter_fn, arr, 0, @ptrCast(&dummy[0])) };
}

@c fn qjs_css_num_array_keys(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = JS_GetOpaque(this_val, g_css_numeric_array_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation");
    const d = unsafe { @as(*CssNumericArrayData, @ptrCast(ptr)) };
    const arr = JS_NewArray(ctx);
    let i: u32 = 0;
    while (i < d.items.len) : (i += 1) {
        * = JS_SetPropertyUint32(ctx, arr, i, jsInt(@intCast(i)));
    }
    defer JS_FreeValue(ctx, arr);
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const sym_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Symbol") };
    defer JS_FreeValue(ctx, sym_ctor);
    const sym_iter = unsafe { JS_GetPropertyStr(ctx, sym_ctor, "iterator") };
    defer JS_FreeValue(ctx, sym_iter);
    const sym_atom = JS_ValueToAtom(ctx, sym_iter);
    defer JS_FreeAtom(ctx, sym_atom);
    const iter_fn = unsafe { JS_GetProperty(ctx, arr, sym_atom) };
    defer JS_FreeValue(ctx, iter_fn);
    let dummy: [1]JSValue = [jsUndefined()];
    return unsafe { JS_Call(ctx, iter_fn, arr, 0, @ptrCast(&dummy[0])) };
}

@c fn qjs_css_num_array_for_each(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = JS_GetOpaque(this_val, g_css_numeric_array_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation");
    const d = unsafe { @as(*CssNumericArrayData, @ptrCast(ptr)) };
    if (argc < 1 || !JS_IsFunction(ctx, unsafe { argv[0] })) return webidlThrowTypeError(ctx, "Callback is not a function");
    const cb = unsafe { argv[0] };
    const this_arg = if (argc >= 2) unsafe { argv[1] } else jsUndefined();
    let i: usize = 0;
    while (i < d.items.len) : (i += 1) {
        let cargs: [3]JSValue = [d.items[i], jsInt(@intCast(i)), this_val];
        const res = unsafe { JS_Call(ctx, cb, this_arg, 3, @ptrCast(&cargs[0])) };
        if (jsIsException(res)) return res;
        JS_FreeValue(ctx, res);
    }
    return jsUndefined();
}

// CSSMathValue & Subclasses

@c fn qjs_css_math_get_operator(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    let var_ptr: *!? = JS_GetOpaque(this_val, g_css_math_sum_class_id);
    if (var_ptr == null) var_ptr = JS_GetOpaque(this_val, g_css_math_product_class_id);
    if (var_ptr == null) var_ptr = JS_GetOpaque(this_val, g_css_math_min_class_id);
    if (var_ptr == null) var_ptr = JS_GetOpaque(this_val, g_css_math_max_class_id);
    if (var_ptr != null) {
        const d = unsafe { @as(*CssMathVariadicData, @ptrCast(var_ptr.?)) };
        return jsNewString(ctx, d.operator);
    }
    let un_ptr: *!? = JS_GetOpaque(this_val, g_css_math_negate_class_id);
    if (un_ptr == null) un_ptr = JS_GetOpaque(this_val, g_css_math_invert_class_id);
    if (un_ptr != null) {
        const d = unsafe { @as(*CssMathUnaryData, @ptrCast(un_ptr.?)) };
        return jsNewString(ctx, d.operator);
    }
    if (JS_GetOpaque(this_val, g_css_math_clamp_class_id) != null) {
        return jsNewString(ctx, "clamp");
    }
    if (JS_GetOpaque(this_val, g_css_math_value_class_id) != null) {
        return jsNewString(ctx, "sum");
    }
    return webidlThrowTypeError(ctx, "Illegal invocation");
}

@c fn qjs_css_math_variadic_get_values(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    let ptr: *!? = JS_GetOpaque(this_val, g_css_math_sum_class_id);
    if (ptr == null) ptr = JS_GetOpaque(this_val, g_css_math_product_class_id);
    if (ptr == null) ptr = JS_GetOpaque(this_val, g_css_math_min_class_id);
    if (ptr == null) ptr = JS_GetOpaque(this_val, g_css_math_max_class_id);
    if (ptr == null) return webidlThrowTypeError(ctx, "Illegal invocation");
    const d = unsafe { @as(*CssMathVariadicData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, d.values_obj);
}

@c fn qjs_css_math_unary_get_value(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    let ptr: *!? = JS_GetOpaque(this_val, g_css_math_negate_class_id);
    if (ptr == null) ptr = JS_GetOpaque(this_val, g_css_math_invert_class_id);
    if (ptr == null) return webidlThrowTypeError(ctx, "Illegal invocation");
    const d = unsafe { @as(*CssMathUnaryData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, d.value_obj);
}

@c fn qjs_css_math_clamp_get_lower(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = JS_GetOpaque(this_val, g_css_math_clamp_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation");
    const d = unsafe { @as(*CssMathClampData, @ptrCast(ptr)) };
    return JS_DupValue(ctx, d.lower_obj);
}

@c fn qjs_css_math_clamp_get_value(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = JS_GetOpaque(this_val, g_css_math_clamp_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation");
    const d = unsafe { @as(*CssMathClampData, @ptrCast(ptr)) };
    return JS_DupValue(ctx, d.value_obj);
}

@c fn qjs_css_math_clamp_get_upper(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = JS_GetOpaque(this_val, g_css_math_clamp_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation");
    const d = unsafe { @as(*CssMathClampData, @ptrCast(ptr)) };
    return JS_DupValue(ctx, d.upper_obj);
}

@c fn qjs_css_math_sum_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) return webidlThrowTypeError(ctx, "Illegal constructor");
    const slice = if (argc > 0) unsafe { argv[0..@as(usize, @intCast(argc))] } else (&jsUndefined())[0..0];
    return makeMathVariadicInstance(ctx, g_css_math_sum_class_id, "sum", slice, false);
}

@c fn qjs_css_math_product_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) return webidlThrowTypeError(ctx, "Illegal constructor");
    const slice = if (argc > 0) unsafe { argv[0..@as(usize, @intCast(argc))] } else (&jsUndefined())[0..0];
    return makeMathVariadicInstance(ctx, g_css_math_product_class_id, "product", slice, true);
}

@c fn qjs_css_math_min_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) return webidlThrowTypeError(ctx, "Illegal constructor");
    const slice = if (argc > 0) unsafe { argv[0..@as(usize, @intCast(argc))] } else (&jsUndefined())[0..0];
    return makeMathVariadicInstance(ctx, g_css_math_min_class_id, "min", slice, false);
}

@c fn qjs_css_math_max_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) return webidlThrowTypeError(ctx, "Illegal constructor");
    const slice = if (argc > 0) unsafe { argv[0..@as(usize, @intCast(argc))] } else (&jsUndefined())[0..0];
    return makeMathVariadicInstance(ctx, g_css_math_max_class_id, "max", slice, false);
}

@c fn qjs_css_math_negate_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) return webidlThrowTypeError(ctx, "Illegal constructor");
    if (argc < 1) return webidlThrowTypeError(ctx, "CSSMathNegate requires 1 argument");
    return makeMathUnaryInstance(ctx, g_css_math_negate_class_id, "negate", unsafe { argv[0] });
}

@c fn qjs_css_math_invert_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) return webidlThrowTypeError(ctx, "Illegal constructor");
    if (argc < 1) return webidlThrowTypeError(ctx, "CSSMathInvert requires 1 argument");
    return makeMathUnaryInstance(ctx, g_css_math_invert_class_id, "invert", unsafe { argv[0] });
}

@c fn qjs_css_math_clamp_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) return webidlThrowTypeError(ctx, "Illegal constructor");
    if (argc < 3) return webidlThrowTypeError(ctx, "CSSMathClamp requires 3 arguments");
    return makeMathClampInstance(ctx, unsafe { argv[0] }, unsafe { argv[1] }, unsafe { argv[2] });
}

// toString for CSSMath*

@c fn qjs_css_math_sum_to_string(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = JS_GetOpaque(this_val, g_css_math_sum_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation");
    const d = unsafe { @as(*CssMathVariadicData, @ptrCast(ptr)) };
    const arr_ptr = JS_GetOpaque(d.values_obj, g_css_numeric_array_class_id) orelse return jsNewString(ctx, "calc(0)");
    const arr = unsafe { @as(*CssNumericArrayData, @ptrCast(arr_ptr)) };
    const alloc = std.heap.c_allocator;
    let out = std.ArrayListUnmanaged(u8).empty;
    defer out.deinit(alloc);
    out.appendSlice(alloc, "calc(") catch return jsException();
    let i: usize = 0;
    while (i < arr.items.len) : (i += 1) {
        const item = arr.items[i];
        if (i == 0) {
            const s = callToString(ctx, item) orelse return jsException();
            defer freeStr(s);
            out.appendSlice(alloc, s) catch return jsException();
        } else {
            if (nptr := JS_GetOpaque(item, g_css_math_negate_class_id)) {
                const nd = unsafe { @as(*CssMathUnaryData, @ptrCast(nptr)) };
                const s = callToString(ctx, nd.value_obj) orelse return jsException();
                defer freeStr(s);
                out.appendSlice(alloc, " - ") catch return jsException();
                out.appendSlice(alloc, s) catch return jsException();
            } else {
                const s = callToString(ctx, item) orelse return jsException();
                defer freeStr(s);
                out.appendSlice(alloc, " + ") catch return jsException();
                out.appendSlice(alloc, s) catch return jsException();
            }
        }
    }
    out.appendSlice(alloc, ")") catch return jsException();
    return jsNewString(ctx, out.items);
}

@c fn qjs_css_math_product_to_string(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = JS_GetOpaque(this_val, g_css_math_product_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation");
    const d = unsafe { @as(*CssMathVariadicData, @ptrCast(ptr)) };
    const arr_ptr = JS_GetOpaque(d.values_obj, g_css_numeric_array_class_id) orelse return jsNewString(ctx, "calc(1)");
    const arr = unsafe { @as(*CssNumericArrayData, @ptrCast(arr_ptr)) };
    const alloc = std.heap.c_allocator;
    let out = std.ArrayListUnmanaged(u8).empty;
    defer out.deinit(alloc);
    out.appendSlice(alloc, "calc(") catch return jsException();
    let i: usize = 0;
    while (i < arr.items.len) : (i += 1) {
        if (i > 0) out.appendSlice(alloc, " * ") catch return jsException();
        const s = callToString(ctx, arr.items[i]) orelse return jsException();
        defer freeStr(s);
        out.appendSlice(alloc, s) catch return jsException();
    }
    out.appendSlice(alloc, ")") catch return jsException();
    return jsNewString(ctx, out.items);
}

@c fn qjs_css_math_min_max_to_string(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    let ptr: *!? = JS_GetOpaque(this_val, g_css_math_min_class_id);
    if (ptr == null) ptr = JS_GetOpaque(this_val, g_css_math_max_class_id);
    if (ptr == null) return webidlThrowTypeError(ctx, "Illegal invocation");
    const d = unsafe { @as(*CssMathVariadicData, @ptrCast(ptr.?)) };
    const arr_ptr = JS_GetOpaque(d.values_obj, g_css_numeric_array_class_id) orelse return jsNewString(ctx, "");
    const arr = unsafe { @as(*CssNumericArrayData, @ptrCast(arr_ptr)) };
    const alloc = std.heap.c_allocator;
    let out = std.ArrayListUnmanaged(u8).empty;
    defer out.deinit(alloc);
    out.appendSlice(alloc, d.operator) catch return jsException();
    out.appendSlice(alloc, "(") catch return jsException();
    let i: usize = 0;
    while (i < arr.items.len) : (i += 1) {
        if (i > 0) out.appendSlice(alloc, ", ") catch return jsException();
        const s = callToString(ctx, arr.items[i]) orelse return jsException();
        defer freeStr(s);
        out.appendSlice(alloc, s) catch return jsException();
    }
    out.appendSlice(alloc, ")") catch return jsException();
    return jsNewString(ctx, out.items);
}

@c fn qjs_css_math_negate_to_string(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = JS_GetOpaque(this_val, g_css_math_negate_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation");
    const d = unsafe { @as(*CssMathUnaryData, @ptrCast(ptr)) };
    const s = callToString(ctx, d.value_obj) orelse return jsException();
    defer freeStr(s);
    const alloc = std.heap.c_allocator;
    let out = std.ArrayListUnmanaged(u8).empty;
    defer out.deinit(alloc);
    out.appendSlice(alloc, "calc(-1 * ") catch return jsException();
    out.appendSlice(alloc, s) catch return jsException();
    out.appendSlice(alloc, ")") catch return jsException();
    return jsNewString(ctx, out.items);
}

@c fn qjs_css_math_invert_to_string(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = JS_GetOpaque(this_val, g_css_math_invert_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation");
    const d = unsafe { @as(*CssMathUnaryData, @ptrCast(ptr)) };
    const s = callToString(ctx, d.value_obj) orelse return jsException();
    defer freeStr(s);
    const alloc = std.heap.c_allocator;
    let out = std.ArrayListUnmanaged(u8).empty;
    defer out.deinit(alloc);
    out.appendSlice(alloc, "calc(1 / ") catch return jsException();
    out.appendSlice(alloc, s) catch return jsException();
    out.appendSlice(alloc, ")") catch return jsException();
    return jsNewString(ctx, out.items);
}

@c fn qjs_css_math_clamp_to_string(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = JS_GetOpaque(this_val, g_css_math_clamp_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation");
    const d = unsafe { @as(*CssMathClampData, @ptrCast(ptr)) };
    const ls = callToString(ctx, d.lower_obj) orelse return jsException();
    defer freeStr(ls);
    const vs = callToString(ctx, d.value_obj) orelse return jsException();
    defer freeStr(vs);
    const us = callToString(ctx, d.upper_obj) orelse return jsException();
    defer freeStr(us);
    const alloc = std.heap.c_allocator;
    let out = std.ArrayListUnmanaged(u8).empty;
    defer out.deinit(alloc);
    out.appendSlice(alloc, "clamp(") catch return jsException();
    out.appendSlice(alloc, ls) catch return jsException();
    out.appendSlice(alloc, ", ") catch return jsException();
    out.appendSlice(alloc, vs) catch return jsException();
    out.appendSlice(alloc, ", ") catch return jsException();
    out.appendSlice(alloc, us) catch return jsException();
    out.appendSlice(alloc, ")") catch return jsException();
    return jsNewString(ctx, out.items);
}

// CSSNumericValue arithmetic & methods

@c fn qjs_css_numeric_type(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const nt = computeNumericType(this_val) orelse return webidlThrowTypeError(ctx, "Incompatible numeric types");
    return numericTypeToJsObj(ctx, nt);
}

fn negateForArithmetic(ctx: *JSContext, val: JSValue): JSValue {
    if (ptr := JS_GetOpaque(val, g_css_unit_value_class_id)) {
        const d = unsafe { @as(*CssUnitValueData, @ptrCast(ptr)) };
        return makeUnitValueInstance(ctx, -d.value, d.unit);
    }
    if (ptr := JS_GetOpaque(val, g_css_math_negate_class_id)) {
        const d = unsafe { @as(*CssMathUnaryData, @ptrCast(ptr)) };
        return JS_DupValue(ctx, d.value_obj);
    }
    return makeMathUnaryInstance(ctx, g_css_math_negate_class_id, "negate", val);
}

fn invertForArithmetic(ctx: *JSContext, val: JSValue): JSValue {
    if (ptr := JS_GetOpaque(val, g_css_unit_value_class_id)) {
        const d = unsafe { @as(*CssUnitValueData, @ptrCast(ptr)) };
        if (std.mem.eql(u8, d.unit, "number")) {
            if (d.value == 0.0) return webidlThrowRangeError(ctx, "Division by zero");
            return makeUnitValueInstance(ctx, 1.0 / d.value, "number");
        }
    }
    if (ptr := JS_GetOpaque(val, g_css_math_invert_class_id)) {
        const d = unsafe { @as(*CssMathUnaryData, @ptrCast(ptr)) };
        return JS_DupValue(ctx, d.value_obj);
    }
    return makeMathUnaryInstance(ctx, g_css_math_invert_class_id, "invert", val);
}

fn simplifyAddLike(ctx: *JSContext, inputs: []const JSValue, op: []const u8): JSValue {
    const alloc = std.heap.c_allocator;
    let flat = std.ArrayListUnmanaged(JSValue).empty;
    defer {
        for (it of flat.items) JS_FreeValue(ctx, it);
        flat.deinit(alloc);
    }
    const target_cid: u32 = if (std.mem.eql(u8, op, "sum")) g_css_math_sum_class_id
        else if (std.mem.eql(u8, op, "min")) g_css_math_min_class_id
        else g_css_math_max_class_id;

    for (v of inputs) {
        if (ptr := JS_GetOpaque(v, target_cid)) {
            const d = unsafe { @as(*CssMathVariadicData, @ptrCast(ptr)) };
            if (ap := JS_GetOpaque(d.values_obj, g_css_numeric_array_class_id)) {
                const arr = unsafe { @as(*CssNumericArrayData, @ptrCast(ap)) };
                for (sub_v of arr.items) {
                    flat.append(alloc, JS_DupValue(ctx, sub_v)) catch return jsException();
                }
                continue;
            }
        }
        flat.append(alloc, JS_DupValue(ctx, v)) catch return jsException();
    }

    const res_obj = makeMathVariadicInstance(ctx, target_cid, op, flat.items, false);
    if (jsIsException(res_obj)) return res_obj;

    if (flat.items.len == 0) return res_obj;
    let first_unit: []const u8 = "";
    let all_same_unit = true;
    let acc_val: f64 = 0.0;
    let idx: usize = 0;
    for (it of flat.items) {
        const uptr = JS_GetOpaque(it, g_css_unit_value_class_id);
        if (uptr == null) {
            all_same_unit = false;
            break;
        }
        const ud = unsafe { @as(*CssUnitValueData, @ptrCast(uptr.?)) };
        if (idx == 0) {
            first_unit = ud.unit;
            acc_val = ud.value;
        } else {
            if (!std.mem.eql(u8, ud.unit, first_unit)) {
                all_same_unit = false;
                break;
            }
            if (std.mem.eql(u8, op, "sum")) acc_val += ud.value
            else if (std.mem.eql(u8, op, "min")) { if (ud.value < acc_val) acc_val = ud.value; }
            else { if (ud.value > acc_val) acc_val = ud.value; }
        }
        idx += 1;
    }
    if (all_same_unit) {
        JS_FreeValue(ctx, res_obj);
        return makeUnitValueInstance(ctx, acc_val, first_unit);
    }
    return res_obj;
}

fn simplifyProduct(ctx: *JSContext, inputs: []const JSValue): JSValue {
    const alloc = std.heap.c_allocator;
    let flat = std.ArrayListUnmanaged(JSValue).empty;
    defer {
        for (it of flat.items) JS_FreeValue(ctx, it);
        flat.deinit(alloc);
    }
    for (v of inputs) {
        if (ptr := JS_GetOpaque(v, g_css_math_product_class_id)) {
            const d = unsafe { @as(*CssMathVariadicData, @ptrCast(ptr)) };
            if (ap := JS_GetOpaque(d.values_obj, g_css_numeric_array_class_id)) {
                const arr = unsafe { @as(*CssNumericArrayData, @ptrCast(ap)) };
                for (sub_v of arr.items) {
                    flat.append(alloc, JS_DupValue(ctx, sub_v)) catch return jsException();
                }
                continue;
            }
        }
        flat.append(alloc, JS_DupValue(ctx, v)) catch return jsException();
    }

    const res_obj = makeMathVariadicInstance(ctx, g_css_math_product_class_id, "product", flat.items, true);
    if (jsIsException(res_obj)) return res_obj;

    let all_unit = true;
    let dim_count: usize = 0;
    let dim_unit: []const u8 = "number";
    let prod: f64 = 1.0;
    for (it of flat.items) {
        const uptr = JS_GetOpaque(it, g_css_unit_value_class_id);
        if (uptr == null) {
            all_unit = false;
            break;
        }
        const ud = unsafe { @as(*CssUnitValueData, @ptrCast(uptr.?)) };
        prod *= ud.value;
        if (!std.mem.eql(u8, ud.unit, "number")) {
            dim_count += 1;
            dim_unit = ud.unit;
        }
    }
    if (all_unit && dim_count <= 1) {
        JS_FreeValue(ctx, res_obj);
        return makeUnitValueInstance(ctx, prod, dim_unit);
    }
    return res_obj;
}

@c fn qjs_css_numeric_add(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc == 0) return JS_DupValue(ctx, this_val);
    const alloc = std.heap.c_allocator;
    let list = std.ArrayListUnmanaged(JSValue).empty;
    defer {
        for (it of list.items) JS_FreeValue(ctx, it);
        list.deinit(alloc);
    }
    list.append(alloc, JS_DupValue(ctx, this_val)) catch return jsException();
    let i: usize = 0;
    while (i < @as(usize, @intCast(argc))) : (i += 1) {
        const nv = toNumericValueObj(ctx, unsafe { argv[i] });
        if (jsIsException(nv)) return nv;
        list.append(alloc, nv) catch return jsException();
    }
    return simplifyAddLike(ctx, list.items, "sum");
}

@c fn qjs_css_numeric_sub(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc == 0) return JS_DupValue(ctx, this_val);
    const alloc = std.heap.c_allocator;
    let list = std.ArrayListUnmanaged(JSValue).empty;
    defer {
        for (it of list.items) JS_FreeValue(ctx, it);
        list.deinit(alloc);
    }
    list.append(alloc, JS_DupValue(ctx, this_val)) catch return jsException();
    let i: usize = 0;
    while (i < @as(usize, @intCast(argc))) : (i += 1) {
        const nv = toNumericValueObj(ctx, unsafe { argv[i] });
        if (jsIsException(nv)) return nv;
        const neg = negateForArithmetic(ctx, nv);
        JS_FreeValue(ctx, nv);
        if (jsIsException(neg)) return neg;
        list.append(alloc, neg) catch return jsException();
    }
    return simplifyAddLike(ctx, list.items, "sum");
}

@c fn qjs_css_numeric_mul(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc == 0) return JS_DupValue(ctx, this_val);
    const alloc = std.heap.c_allocator;
    let list = std.ArrayListUnmanaged(JSValue).empty;
    defer {
        for (it of list.items) JS_FreeValue(ctx, it);
        list.deinit(alloc);
    }
    list.append(alloc, JS_DupValue(ctx, this_val)) catch return jsException();
    let i: usize = 0;
    while (i < @as(usize, @intCast(argc))) : (i += 1) {
        const nv = toNumericValueObj(ctx, unsafe { argv[i] });
        if (jsIsException(nv)) return nv;
        list.append(alloc, nv) catch return jsException();
    }
    return simplifyProduct(ctx, list.items);
}

@c fn qjs_css_numeric_div(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc == 0) return JS_DupValue(ctx, this_val);
    const alloc = std.heap.c_allocator;
    let list = std.ArrayListUnmanaged(JSValue).empty;
    defer {
        for (it of list.items) JS_FreeValue(ctx, it);
        list.deinit(alloc);
    }
    list.append(alloc, JS_DupValue(ctx, this_val)) catch return jsException();
    let i: usize = 0;
    while (i < @as(usize, @intCast(argc))) : (i += 1) {
        const nv = toNumericValueObj(ctx, unsafe { argv[i] });
        if (jsIsException(nv)) return nv;
        const inv = invertForArithmetic(ctx, nv);
        JS_FreeValue(ctx, nv);
        if (jsIsException(inv)) return inv;
        list.append(alloc, inv) catch return jsException();
    }
    return simplifyProduct(ctx, list.items);
}

@c fn qjs_css_numeric_min(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc == 0) return JS_DupValue(ctx, this_val);
    const alloc = std.heap.c_allocator;
    let list = std.ArrayListUnmanaged(JSValue).empty;
    defer {
        for (it of list.items) JS_FreeValue(ctx, it);
        list.deinit(alloc);
    }
    list.append(alloc, JS_DupValue(ctx, this_val)) catch return jsException();
    let i: usize = 0;
    while (i < @as(usize, @intCast(argc))) : (i += 1) {
        const nv = toNumericValueObj(ctx, unsafe { argv[i] });
        if (jsIsException(nv)) return nv;
        list.append(alloc, nv) catch return jsException();
    }
    return simplifyAddLike(ctx, list.items, "min");
}

@c fn qjs_css_numeric_max(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc == 0) return JS_DupValue(ctx, this_val);
    const alloc = std.heap.c_allocator;
    let list = std.ArrayListUnmanaged(JSValue).empty;
    defer {
        for (it of list.items) JS_FreeValue(ctx, it);
        list.deinit(alloc);
    }
    list.append(alloc, JS_DupValue(ctx, this_val)) catch return jsException();
    let i: usize = 0;
    while (i < @as(usize, @intCast(argc))) : (i += 1) {
        const nv = toNumericValueObj(ctx, unsafe { argv[i] });
        if (jsIsException(nv)) return nv;
        list.append(alloc, nv) catch return jsException();
    }
    return simplifyAddLike(ctx, list.items, "max");
}

fn numericEqualsPair(a: JSValue, b: JSValue): bool {
    if (ap := JS_GetOpaque(a, g_css_unit_value_class_id)) {
        if (bp := JS_GetOpaque(b, g_css_unit_value_class_id)) {
            const ad = unsafe { @as(*CssUnitValueData, @ptrCast(ap)) };
            const bd = unsafe { @as(*CssUnitValueData, @ptrCast(bp)) };
            return ad.value == bd.value && std.mem.eql(u8, ad.unit, bd.unit);
        }
        return false;
    }
    if (ap := JS_GetOpaque(a, g_css_math_negate_class_id)) {
        if (bp := JS_GetOpaque(b, g_css_math_negate_class_id)) {
            const ad = unsafe { @as(*CssMathUnaryData, @ptrCast(ap)) };
            const bd = unsafe { @as(*CssMathUnaryData, @ptrCast(bp)) };
            return numericEqualsPair(ad.value_obj, bd.value_obj);
        }
        return false;
    }
    if (ap := JS_GetOpaque(a, g_css_math_invert_class_id)) {
        if (bp := JS_GetOpaque(b, g_css_math_invert_class_id)) {
            const ad = unsafe { @as(*CssMathUnaryData, @ptrCast(ap)) };
            const bd = unsafe { @as(*CssMathUnaryData, @ptrCast(bp)) };
            return numericEqualsPair(ad.value_obj, bd.value_obj);
        }
        return false;
    }
    if (ap := JS_GetOpaque(a, g_css_math_clamp_class_id)) {
        if (bp := JS_GetOpaque(b, g_css_math_clamp_class_id)) {
            const ad = unsafe { @as(*CssMathClampData, @ptrCast(ap)) };
            const bd = unsafe { @as(*CssMathClampData, @ptrCast(bp)) };
            return numericEqualsPair(ad.lower_obj, bd.lower_obj) &&
                numericEqualsPair(ad.value_obj, bd.value_obj) &&
                numericEqualsPair(ad.upper_obj, bd.upper_obj);
        }
        return false;
    }
    const cids: [4]u32 = [g_css_math_sum_class_id, g_css_math_product_class_id, g_css_math_min_class_id, g_css_math_max_class_id];
    for (cid of cids) {
        if (ap := JS_GetOpaque(a, cid)) {
            if (bp := JS_GetOpaque(b, cid)) {
                const ad = unsafe { @as(*CssMathVariadicData, @ptrCast(ap)) };
                const bd = unsafe { @as(*CssMathVariadicData, @ptrCast(bp)) };
                const aa_p = JS_GetOpaque(ad.values_obj, g_css_numeric_array_class_id) orelse return false;
                const ba_p = JS_GetOpaque(bd.values_obj, g_css_numeric_array_class_id) orelse return false;
                const aa = unsafe { @as(*CssNumericArrayData, @ptrCast(aa_p)) };
                const ba = unsafe { @as(*CssNumericArrayData, @ptrCast(ba_p)) };
                if (aa.items.len != ba.items.len) return false;
                let i: usize = 0;
                while (i < aa.items.len) : (i += 1) {
                    if (!numericEqualsPair(aa.items[i], ba.items[i])) return false;
                }
                return true;
            }
            return false;
        }
    }
    return false;
}

@c fn qjs_css_numeric_equals(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let i: usize = 0;
    while (i < @as(usize, @intCast(argc))) : (i += 1) {
        const nv = toNumericValueObj(ctx, unsafe { argv[i] });
        if (jsIsException(nv)) return nv;
        const eq = numericEqualsPair(this_val, nv);
        JS_FreeValue(ctx, nv);
        if (!eq) return jsBool(false);
    }
    return jsBool(true);
}

struct EvalNumericResult {
    value: f64;
    nt: NumericType;
    atom_unit: []const u8;
    atom_exp: i32;
}

fn evaluateNumericVal(val: JSValue): EvalNumericResult? {
    if (ptr := JS_GetOpaque(val, g_css_unit_value_class_id)) {
        const d = unsafe { @as(*CssUnitValueData, @ptrCast(ptr)) };
        const info = lookupUnit(d.unit) orelse return null;
        if (info.has_factor) {
            return EvalNumericResult {
                value: d.value * info.factor,
                nt: numericTypeForUnit(d.unit),
                atom_unit: "",
                atom_exp: 0,
            };
        }
        return EvalNumericResult {
            value: d.value,
            nt: numericTypeForUnit(d.unit),
            atom_unit: info.name,
            atom_exp: 1,
        };
    }
    if (ptr := JS_GetOpaque(val, g_css_math_negate_class_id)) {
        const d = unsafe { @as(*CssMathUnaryData, @ptrCast(ptr)) };
        let inner = evaluateNumericVal(d.value_obj) orelse return null;
        inner.value = -inner.value;
        return inner;
    }
    if (ptr := JS_GetOpaque(val, g_css_math_invert_class_id)) {
        const d = unsafe { @as(*CssMathUnaryData, @ptrCast(ptr)) };
        const inner = evaluateNumericVal(d.value_obj) orelse return null;
        return EvalNumericResult {
            value: 1.0 / inner.value,
            nt: invertNumericType(inner.nt),
            atom_unit: inner.atom_unit,
            atom_exp: -inner.atom_exp,
        };
    }
    if (ptr := JS_GetOpaque(val, g_css_math_clamp_class_id)) {
        const d = unsafe { @as(*CssMathClampData, @ptrCast(ptr)) };
        const lo = evaluateNumericVal(d.lower_obj) orelse return null;
        const mi = evaluateNumericVal(d.value_obj) orelse return null;
        const up = evaluateNumericVal(d.upper_obj) orelse return null;
        if (!numTypeEq(lo.nt, mi.nt) || !numTypeEq(lo.nt, up.nt)) return null;
        if (lo.atom_exp != mi.atom_exp || lo.atom_exp != up.atom_exp) return null;
        if (lo.atom_exp != 0 && (!std.mem.eql(u8, lo.atom_unit, mi.atom_unit) || !std.mem.eql(u8, lo.atom_unit, up.atom_unit))) return null;
        const clamped = @max(lo.value, @min(mi.value, up.value));
        return EvalNumericResult { value: clamped, nt: mi.nt, atom_unit: mi.atom_unit, atom_exp: mi.atom_exp };
    }
    if (ptr := JS_GetOpaque(val, g_css_math_product_class_id)) {
        const d = unsafe { @as(*CssMathVariadicData, @ptrCast(ptr)) };
        const ap = JS_GetOpaque(d.values_obj, g_css_numeric_array_class_id) orelse return null;
        const arr = unsafe { @as(*CssNumericArrayData, @ptrCast(ap)) };
        if (arr.items.len == 0) return null;
        let acc = evaluateNumericVal(arr.items[0]) orelse return null;
        let i: usize = 1;
        while (i < arr.items.len) : (i += 1) {
            const rhs = evaluateNumericVal(arr.items[i]) orelse return null;
            const mt = multiplyNumericTypes(acc.nt, rhs.nt) orelse return null;
            acc.value *= rhs.value;
            acc.nt = mt;
            if (rhs.atom_exp != 0) {
                if (acc.atom_exp == 0) {
                    acc.atom_unit = rhs.atom_unit;
                    acc.atom_exp = rhs.atom_exp;
                } else if (std.mem.eql(u8, acc.atom_unit, rhs.atom_unit)) {
                    acc.atom_exp += rhs.atom_exp;
                    if (acc.atom_exp == 0) acc.atom_unit = "";
                } else {
                    return null;
                }
            }
        }
        return acc;
    }
    let var_ptr: *!? = JS_GetOpaque(val, g_css_math_sum_class_id);
    let mode: u8 = 0;
    if (var_ptr == null) { var_ptr = JS_GetOpaque(val, g_css_math_min_class_id); mode = 1; }
    if (var_ptr == null) { var_ptr = JS_GetOpaque(val, g_css_math_max_class_id); mode = 2; }
    if (var_ptr != null) {
        const d = unsafe { @as(*CssMathVariadicData, @ptrCast(var_ptr.?)) };
        const ap = JS_GetOpaque(d.values_obj, g_css_numeric_array_class_id) orelse return null;
        const arr = unsafe { @as(*CssNumericArrayData, @ptrCast(ap)) };
        if (arr.items.len == 0) return null;
        let acc = evaluateNumericVal(arr.items[0]) orelse return null;
        let i: usize = 1;
        while (i < arr.items.len) : (i += 1) {
            const rhs = evaluateNumericVal(arr.items[i]) orelse return null;
            if (!numTypeEq(acc.nt, rhs.nt) || acc.atom_exp != rhs.atom_exp) return null;
            if (acc.atom_exp != 0 && !std.mem.eql(u8, acc.atom_unit, rhs.atom_unit)) return null;
            if (mode == 0) acc.value += rhs.value
            else if (mode == 1) { if (rhs.value < acc.value) acc.value = rhs.value; }
            else { if (rhs.value > acc.value) acc.value = rhs.value; }
        }
        return acc;
    }
    return null;
}

@c fn qjs_css_numeric_to(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 1) return webidlThrowDOMException(ctx, "Invalid unit", "SyntaxError");
    const u_raw = jsValToOwnedStr(ctx, unsafe { argv[0] }) orelse return jsException();
    defer freeStr(u_raw);
    const info = lookupUnit(u_raw) orelse return webidlThrowDOMException(ctx, "Invalid unit", "SyntaxError");
    const ev = evaluateNumericVal(this_val) orelse return webidlThrowTypeError(ctx, "Incompatible units");
    const target_nt = numericTypeForUnit(info.name);
    if (!numTypeEq(ev.nt, target_nt)) return webidlThrowTypeError(ctx, "Incompatible units");
    if (info.has_factor) {
        if (ev.atom_exp != 0) return webidlThrowTypeError(ctx, "Incompatible units");
        return makeUnitValueInstance(ctx, ev.value / info.factor, info.name);
    } else {
        if (ev.atom_exp != 1 || !std.mem.eql(u8, ev.atom_unit, info.name)) return webidlThrowTypeError(ctx, "Incompatible units");
        return makeUnitValueInstance(ctx, ev.value, info.name);
    }
}

fn collectSumTerms(val: JSValue, out: *std.ArrayListUnmanaged(CssUnitValueData), alloc: std.mem.Allocator): bool {
    if (ptr := JS_GetOpaque(val, g_css_unit_value_class_id)) {
        const d = unsafe { @as(*CssUnitValueData, @ptrCast(ptr)) };
        out.append(alloc, CssUnitValueData { value: d.value, unit: dupStr(d.unit), associated_property: dupStr(""), has_assoc: false }) catch return false;
        return true;
    }
    if (ptr := JS_GetOpaque(val, g_css_math_sum_class_id)) {
        const d = unsafe { @as(*CssMathVariadicData, @ptrCast(ptr)) };
        const ap = JS_GetOpaque(d.values_obj, g_css_numeric_array_class_id) orelse return false;
        const arr = unsafe { @as(*CssNumericArrayData, @ptrCast(ap)) };
        for (it of arr.items) {
            if (!collectSumTerms(it, out, alloc)) return false;
        }
        return true;
    }
    if (ptr := JS_GetOpaque(val, g_css_math_negate_class_id)) {
        const d = unsafe { @as(*CssMathUnaryData, @ptrCast(ptr)) };
        const start = out.items.len;
        if (!collectSumTerms(d.value_obj, out, alloc)) return false;
        let i = start;
        while (i < out.items.len) : (i += 1) {
            out.items[i].value = -out.items[i].value;
        }
        return true;
    }
    // Evaluate to single unit
    const ev = evaluateNumericVal(val) orelse return false;
    if (ev.atom_exp == 1 && ev.atom_unit.len > 0) {
        out.append(alloc, CssUnitValueData { value: ev.value, unit: dupStr(ev.atom_unit), associated_property: dupStr(""), has_assoc: false }) catch return false;
        return true;
    }
    if (ev.atom_exp == 0) {
        // Pick canonical unit matching ev.nt
        let unit_name: []const u8 = "";
        if (numTypeEq(ev.nt, numericTypeForUnit("number"))) unit_name = "number"
        else if (numTypeEq(ev.nt, numericTypeForUnit("percent"))) unit_name = "percent"
        else if (numTypeEq(ev.nt, numericTypeForUnit("px"))) unit_name = "px"
        else if (numTypeEq(ev.nt, numericTypeForUnit("deg"))) unit_name = "deg"
        else if (numTypeEq(ev.nt, numericTypeForUnit("s"))) unit_name = "s"
        else if (numTypeEq(ev.nt, numericTypeForUnit("hz"))) unit_name = "hz"
        else if (numTypeEq(ev.nt, numericTypeForUnit("dppx"))) unit_name = "dppx"
        else if (numTypeEq(ev.nt, numericTypeForUnit("fr"))) unit_name = "fr"
        else return false;
        out.append(alloc, CssUnitValueData { value: ev.value, unit: dupStr(unit_name), associated_property: dupStr(""), has_assoc: false }) catch return false;
        return true;
    }
    return false;
}

@c fn qjs_css_numeric_to_sum(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const alloc = std.heap.c_allocator;
    let units = std.ArrayListUnmanaged([]const u8).empty;
    defer units.deinit(alloc);
    let owned_units = std.ArrayListUnmanaged([]u8).empty;
    defer {
        for (u of owned_units.items) freeStr(u);
        owned_units.deinit(alloc);
    }

    let i: usize = 0;
    while (i < @as(usize, @intCast(argc))) : (i += 1) {
        const u_raw = jsValToOwnedStr(ctx, unsafe { argv[i] }) orelse return jsException();
        owned_units.append(alloc, u_raw) catch { freeStr(u_raw); return jsException(); };
        const info = lookupUnit(u_raw) orelse return webidlThrowDOMException(ctx, "Invalid unit", "SyntaxError");
        for (prev of units.items) {
            if (std.mem.eql(u8, prev, info.name)) {
                return webidlThrowDOMException(ctx, "Duplicate units", "SyntaxError");
            }
        }
        units.append(alloc, info.name) catch return jsException();
    }

    let terms = std.ArrayListUnmanaged(CssUnitValueData).empty;
    defer {
        for (t of terms.items) freeStr(t.unit);
        terms.deinit(alloc);
    }
    if (!collectSumTerms(this_val, &terms, alloc)) {
        return webidlThrowTypeError(ctx, "Value cannot be represented as a sum");
    }

    let js_items = std.ArrayListUnmanaged(JSValue).empty;
    defer {
        for (it of js_items.items) JS_FreeValue(ctx, it);
        js_items.deinit(alloc);
    }

    if (units.items.len == 0) {
        let grouped_units = std.ArrayListUnmanaged([]const u8).empty;
        let grouped_vals = std.ArrayListUnmanaged(f64).empty;
        defer grouped_units.deinit(alloc);
        defer grouped_vals.deinit(alloc);
        for (t of terms.items) {
            const cu = canonicalUnitName(t.unit);
            const info = lookupUnit(t.unit) orelse return webidlThrowTypeError(ctx, "Incompatible units");
            const cinfo = lookupUnit(cu) orelse return webidlThrowTypeError(ctx, "Incompatible units");
            const conv = if (std.mem.eql(u8, cu, t.unit)) t.value else (t.value * info.factor / cinfo.factor);
            let found = false;
            let k: usize = 0;
            while (k < grouped_units.items.len) : (k += 1) {
                if (std.mem.eql(u8, grouped_units.items[k], cu)) {
                    grouped_vals.items[k] += conv;
                    found = true;
                    break;
                }
            }
            if (!found) {
                grouped_units.append(alloc, cu) catch return jsException();
                grouped_vals.append(alloc, conv) catch return jsException();
            }
        }
        // Sort alphabetically by unit name
        let a: usize = 0;
        while (a < grouped_units.items.len) : (a += 1) {
            let b = a + 1;
            while (b < grouped_units.items.len) : (b += 1) {
                if (std.mem.order(u8, grouped_units.items[b], grouped_units.items[a]) == .lt) {
                    const tu = grouped_units.items[a];
                    grouped_units.items[a] = grouped_units.items[b];
                    grouped_units.items[b] = tu;
                    const tv = grouped_vals.items[a];
                    grouped_vals.items[a] = grouped_vals.items[b];
                    grouped_vals.items[b] = tv;
                }
            }
        }
        let k: usize = 0;
        while (k < grouped_units.items.len) : (k += 1) {
            const uv = makeUnitValueInstance(ctx, grouped_vals.items[k], grouped_units.items[k]);
            if (jsIsException(uv)) return uv;
            js_items.append(alloc, uv) catch return jsException();
        }
        return makeMathVariadicInstance(ctx, g_css_math_sum_class_id, "sum", js_items.items, false);
    }

    // Check target units compatibility
    let acc_t = numericTypeForUnit(units.items[0]);
    let ui: usize = 1;
    while (ui < units.items.len) : (ui += 1) {
        acc_t = addNumericTypes(acc_t, numericTypeForUnit(units.items[ui])) orelse return webidlThrowTypeError(ctx, "Incompatible units");
    }

    let totals = alloc.alloc(f64, units.items.len) catch return jsException();
    defer alloc.free(totals);
    @memset(totals, 0.0);

    for (t of terms.items) {
        const tinfo = lookupUnit(t.unit) orelse return webidlThrowTypeError(ctx, "Incompatible units");
        const tnt = numericTypeForUnit(t.unit);
        let converted = false;
        let k: usize = 0;
        while (k < units.items.len) : (k += 1) {
            const target_u = units.items[k];
            const uinfo = lookupUnit(target_u) orelse continue;
            const unt = numericTypeForUnit(target_u);
            if (!numTypeEq(tnt, unt)) continue;
            if (uinfo.has_factor && tinfo.has_factor) {
                totals[k] += (t.value * tinfo.factor) / uinfo.factor;
                converted = true;
                break;
            } else if (!uinfo.has_factor && !tinfo.has_factor && std.mem.eql(u8, uinfo.name, tinfo.name)) {
                totals[k] += t.value;
                converted = true;
                break;
            }
        }
        if (!converted) return webidlThrowTypeError(ctx, "Value has units not present in the sum");
    }

    let k: usize = 0;
    while (k < units.items.len) : (k += 1) {
        const uv = makeUnitValueInstance(ctx, totals[k], units.items[k]);
        if (jsIsException(uv)) return uv;
        js_items.append(alloc, uv) catch return jsException();
    }
    return makeMathVariadicInstance(ctx, g_css_math_sum_class_id, "sum", js_items.items, false);
}

struct ParsedNumericLiteral {
    val: f64;
    unit: []const u8;
}

fn parseNumericLiteral(s: []const u8): ParsedNumericLiteral? {
    const t = trimAscii(s);
    if (t.len == 0) return null;
    if (v := std.fmt.parseFloat(f64, t) catch null) {
        if (!std.math.isFinite(v)) return null;
        return ParsedNumericLiteral { val: v, unit: "number" };
    }
    let split_idx: usize = t.len;
    let i: usize = 0;
    while (i < t.len) : (i += 1) {
        const c = t[i];
        if (c == '%') { split_idx = i; break; }
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')) {
            if (c == 'e' || c == 'E') {
                if (i + 1 < t.len && (t[i + 1] == '+' || t[i + 1] == '-' || (t[i + 1] >= '0' && t[i + 1] <= '9'))) {
                    continue;
                }
            }
            split_idx = i;
            break;
        }
    }
    if (split_idx == 0 || split_idx == t.len) return null;
    const num_s = t[0..split_idx];
    const unit_s = t[split_idx..];
    const v = std.fmt.parseFloat(f64, num_s) catch return null;
    if (!std.math.isFinite(v)) return null;
    if (std.mem.eql(u8, unit_s, "%")) {
        return ParsedNumericLiteral { val: v, unit: "percent" };
    }
    const info = lookupUnit(unit_s) orelse return null;
    return ParsedNumericLiteral { val: v, unit: info.name };
}

fn isMathWs(c: u8): bool {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\x0c';
}

fn isMathFuncStart(s: []const u8): bool {
    if (s.len < 5 || s[s.len - 1] != ')') return false;
    let lbuf: [6]u8 = undefined;
    if (s.len >= 5 && std.mem.eql(u8, toLowerBuf(s[0..5], &lbuf), "calc(")) return true;
    if (s.len >= 4 && std.mem.eql(u8, toLowerBuf(s[0..4], &lbuf), "min(")) return true;
    if (s.len >= 4 && std.mem.eql(u8, toLowerBuf(s[0..4], &lbuf), "max(")) return true;
    if (s.len >= 6 && std.mem.eql(u8, toLowerBuf(s[0..6], &lbuf), "clamp(")) return true;
    return false;
}

struct SumSlot {
    is_unit: bool;
    val: f64;
    unit: []const u8;
    js_val: JSValue;
}

struct MathExprParser {
    ctx: *JSContext;
    src: []const u8;
    pos: usize;

    fn skipWs(*_) {
        while (_.pos < _.src.len && isMathWs(_.src[_.pos])) {
            _.pos += 1;
        }
    }

    fn eof(): bool {
        return _.pos >= _.src.len;
    }

    fn parseSum(*_): JSValue {
        const first = _.parseProduct();
        if (jsIsException(first)) return first;

        const alloc = std.heap.c_allocator;
        let raw_items = std.ArrayListUnmanaged(JSValue).empty;
        let raw_neg = std.ArrayListUnmanaged(bool).empty;
        defer {
            for (it of raw_items.items) JS_FreeValue(_.ctx, it);
            raw_items.deinit(alloc);
            raw_neg.deinit(alloc);
        }
        raw_items.append(alloc, first) catch return jsException();
        raw_neg.append(alloc, false) catch return jsException();

        while (true) {
            const p_before = _.pos;
            _.skipWs();
            if (_.pos >= _.src.len) break;
            const op = _.src[_.pos];
            if (op != '+' && op != '-') {
                _.pos = p_before;
                break;
            }
            const had_ws_before = _.pos > p_before;
            const has_ws_after = (_.pos + 1 < _.src.len) && isMathWs(_.src[_.pos + 1]);
            if (!had_ws_before && !has_ws_after) {
                _.pos = p_before;
                break;
            }
            if (!has_ws_after) return webidlThrowDOMException(_.ctx, "Invalid CSS numeric value", "SyntaxError");
            _.pos += 1;
            _.skipWs();
            const rhs = _.parseProduct();
            if (jsIsException(rhs)) return rhs;
            raw_items.append(alloc, rhs) catch return jsException();
            raw_neg.append(alloc, op == '-') catch return jsException();
        }

        if (raw_items.items.len == 1) {
            const out = JS_DupValue(_.ctx, raw_items.items[0]);
            return out;
        }

        let slots = std.ArrayListUnmanaged(SumSlot).empty;
        defer {
            for (sl of slots.items) {
                if (!sl.is_unit) JS_FreeValue(_.ctx, sl.js_val);
            }
            slots.deinit(alloc);
        }

        let i: usize = 0;
        while (i < raw_items.items.len) : (i += 1) {
            const it = raw_items.items[i];
            const neg = raw_neg.items[i];
            if (uptr := JS_GetOpaque(it, g_css_unit_value_class_id)) {
                const ud = unsafe { @as(*CssUnitValueData, @ptrCast(uptr)) };
                const eff_val = if (neg) -ud.value else ud.value;
                const uinfo = lookupUnit(ud.unit);
                let merged = false;
                let si: usize = 0;
                while (si < slots.items.len) : (si += 1) {
                    if (!slots.items[si].is_unit) continue;
                    const su = slots.items[si].unit;
                    if (std.mem.eql(u8, su, ud.unit)) {
                        slots.items[si].val += eff_val;
                        merged = true;
                        break;
                    }
                    if (uinfo != null && uinfo.?.has_factor) {
                        if (sinfo := lookupUnit(su)) {
                            if (sinfo.has_factor && sinfo.kind == uinfo.?.kind) {
                                const canon = canonicalUnitName(su);
                                slots.items[si].val = slots.items[si].val * sinfo.factor + eff_val * uinfo.?.factor;
                                slots.items[si].unit = canon;
                                merged = true;
                                break;
                            }
                        }
                    }
                }
                if (!merged) {
                    if (neg) {
                        const neg_obj = makeMathUnaryInstance(_.ctx, g_css_math_negate_class_id, "negate", it);
                        if (jsIsException(neg_obj)) return neg_obj;
                        slots.append(alloc, SumSlot { is_unit: false, val: 0.0, unit: "", js_val: neg_obj }) catch return jsException();
                    } else {
                        slots.append(alloc, SumSlot { is_unit: true, val: ud.value, unit: ud.unit, js_val: jsUndefined() }) catch return jsException();
                    }
                }
            } else {
                const elem = if (neg) makeMathUnaryInstance(_.ctx, g_css_math_negate_class_id, "negate", it) else JS_DupValue(_.ctx, it);
                if (jsIsException(elem)) return elem;
                slots.append(alloc, SumSlot { is_unit: false, val: 0.0, unit: "", js_val: elem }) catch return jsException();
            }
        }

        let final_items = std.ArrayListUnmanaged(JSValue).empty;
        defer {
            for (fi of final_items.items) JS_FreeValue(_.ctx, fi);
            final_items.deinit(alloc);
        }
        for (sl of slots.items) {
            if (sl.is_unit) {
                const uv = makeUnitValueInstance(_.ctx, sl.val, sl.unit);
                if (jsIsException(uv)) return uv;
                final_items.append(alloc, uv) catch return jsException();
            } else {
                final_items.append(alloc, JS_DupValue(_.ctx, sl.js_val)) catch return jsException();
            }
        }
        if (final_items.items.len == 1) {
            return JS_DupValue(_.ctx, final_items.items[0]);
        }
        return makeMathVariadicInstance(_.ctx, g_css_math_sum_class_id, "sum", final_items.items, false);
    }

    fn parseProduct(*_): JSValue {
        let cur = _.parseFactor();
        if (jsIsException(cur)) return cur;

        const alloc = std.heap.c_allocator;
        let items = std.ArrayListUnmanaged(JSValue).empty;
        defer {
            for (it of items.items) JS_FreeValue(_.ctx, it);
            items.deinit(alloc);
        }
        items.append(alloc, cur) catch return jsException();

        while (true) {
            const p_before = _.pos;
            _.skipWs();
            if (_.pos >= _.src.len) {
                _.pos = p_before;
                break;
            }
            const op = _.src[_.pos];
            if (op != '*' && op != '/') {
                _.pos = p_before;
                break;
            }
            _.pos += 1;
            _.skipWs();
            const rhs = _.parseFactor();
            if (jsIsException(rhs)) return rhs;

            if (op == '/') {
                if (rptr := JS_GetOpaque(rhs, g_css_unit_value_class_id)) {
                    const rd = unsafe { @as(*CssUnitValueData, @ptrCast(rptr)) };
                    if (std.mem.eql(u8, rd.unit, "number") && rd.value == 0.0) {
                        JS_FreeValue(_.ctx, rhs);
                        return webidlThrowDOMException(_.ctx, "Division by zero", "SyntaxError");
                    }
                }
            }

            // Try folding adjacent CSSUnitValue when one side is "number"
            let folded = false;
            const last_idx = items.items.len - 1;
            if (lptr := JS_GetOpaque(items.items[last_idx], g_css_unit_value_class_id)) {
                if (rptr := JS_GetOpaque(rhs, g_css_unit_value_class_id)) {
                    const ld = unsafe { @as(*CssUnitValueData, @ptrCast(lptr)) };
                    const rd = unsafe { @as(*CssUnitValueData, @ptrCast(rptr)) };
                    if (op == '*') {
                        if (std.mem.eql(u8, ld.unit, "number")) {
                            const nv = makeUnitValueInstance(_.ctx, ld.value * rd.value, rd.unit);
                            if (jsIsException(nv)) { JS_FreeValue(_.ctx, rhs); return nv; }
                            JS_FreeValue(_.ctx, items.items[last_idx]);
                            items.items[last_idx] = nv;
                            JS_FreeValue(_.ctx, rhs);
                            folded = true;
                        } else if (std.mem.eql(u8, rd.unit, "number")) {
                            const nv = makeUnitValueInstance(_.ctx, ld.value * rd.value, ld.unit);
                            if (jsIsException(nv)) { JS_FreeValue(_.ctx, rhs); return nv; }
                            JS_FreeValue(_.ctx, items.items[last_idx]);
                            items.items[last_idx] = nv;
                            JS_FreeValue(_.ctx, rhs);
                            folded = true;
                        }
                    } else {
                        if (std.mem.eql(u8, rd.unit, "number")) {
                            const nv = makeUnitValueInstance(_.ctx, ld.value / rd.value, ld.unit);
                            if (jsIsException(nv)) { JS_FreeValue(_.ctx, rhs); return nv; }
                            JS_FreeValue(_.ctx, items.items[last_idx]);
                            items.items[last_idx] = nv;
                            JS_FreeValue(_.ctx, rhs);
                            folded = true;
                        }
                    }
                }
            }
            if (!folded) {
                if (op == '/') {
                    const inv = makeMathUnaryInstance(_.ctx, g_css_math_invert_class_id, "invert", rhs);
                    JS_FreeValue(_.ctx, rhs);
                    if (jsIsException(inv)) return inv;
                    items.append(alloc, inv) catch return jsException();
                } else {
                    items.append(alloc, rhs) catch return jsException();
                }
            }
        }

        if (items.items.len == 1) {
            return JS_DupValue(_.ctx, items.items[0]);
        }
        return makeMathVariadicInstance(_.ctx, g_css_math_product_class_id, "product", items.items, true);
    }

    fn parseFactor(*_): JSValue {
        _.skipWs();
        if (_.pos >= _.src.len) {
            return webidlThrowDOMException(_.ctx, "Unexpected end of CSS numeric expression", "SyntaxError");
        }
        const c = _.src[_.pos];
        if (c == '(') {
            _.pos += 1;
            _.skipWs();
            const inner = _.parseSum();
            if (jsIsException(inner)) return inner;
            _.skipWs();
            if (_.pos >= _.src.len || _.src[_.pos] != ')') {
                JS_FreeValue(_.ctx, inner);
                return webidlThrowDOMException(_.ctx, "Expected ')'", "SyntaxError");
            }
            _.pos += 1;
            return inner;
        }
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')) {
            const name_start = _.pos;
            while (_.pos < _.src.len) {
                const nc = _.src[_.pos];
                if ((nc >= 'a' && nc <= 'z') || (nc >= 'A' && nc <= 'Z') || (nc >= '0' && nc <= '9') || nc == '-') {
                    _.pos += 1;
                } else break;
            }
            const fname = _.src[name_start.._.pos];
            if (_.pos >= _.src.len || _.src[_.pos] != '(') {
                return webidlThrowDOMException(_.ctx, "Invalid CSS numeric function", "SyntaxError");
            }
            _.pos += 1;
            let lbuf: [16]u8 = undefined;
            if (fname.len > lbuf.len) {
                return webidlThrowDOMException(_.ctx, "Unsupported CSS numeric function", "SyntaxError");
            }
            const lower = toLowerBuf(fname, &lbuf);
            if (std.mem.eql(u8, lower, "calc")) {
                _.skipWs();
                const inner = _.parseSum();
                if (jsIsException(inner)) return inner;
                _.skipWs();
                if (_.pos >= _.src.len || _.src[_.pos] != ')') {
                    JS_FreeValue(_.ctx, inner);
                    return webidlThrowDOMException(_.ctx, "Expected ')'", "SyntaxError");
                }
                _.pos += 1;
                return inner;
            } else if (std.mem.eql(u8, lower, "min") || std.mem.eql(u8, lower, "max") || std.mem.eql(u8, lower, "clamp")) {
                const alloc = std.heap.c_allocator;
                let args = std.ArrayListUnmanaged(JSValue).empty;
                defer {
                    for (a of args.items) JS_FreeValue(_.ctx, a);
                    args.deinit(alloc);
                }
                while (true) {
                    _.skipWs();
                    const arg = _.parseSum();
                    if (jsIsException(arg)) return arg;
                    args.append(alloc, arg) catch return jsException();
                    _.skipWs();
                    if (_.pos >= _.src.len) {
                        return webidlThrowDOMException(_.ctx, "Expected ')'", "SyntaxError");
                    }
                    if (_.src[_.pos] == ',') {
                        _.pos += 1;
                        continue;
                    }
                    if (_.src[_.pos] == ')') {
                        _.pos += 1;
                        break;
                    }
                    return webidlThrowDOMException(_.ctx, "Expected ',' or ')'", "SyntaxError");
                }
                if (std.mem.eql(u8, lower, "clamp")) {
                    if (args.items.len != 3) return webidlThrowDOMException(_.ctx, "clamp() requires 3 arguments", "SyntaxError");
                    return makeMathClampInstance(_.ctx, args.items[0], args.items[1], args.items[2]);
                }
                const cid = if (std.mem.eql(u8, lower, "min")) g_css_math_min_class_id else g_css_math_max_class_id;
                const op = if (std.mem.eql(u8, lower, "min")) "min" else "max";
                return makeMathVariadicInstance(_.ctx, cid, op, args.items, false);
            }
            return webidlThrowDOMException(_.ctx, "Unsupported CSS numeric function", "SyntaxError");
        }

        // Parse numeric literal / dimension / percentage
        const tok_start = _.pos;
        if (_.src[_.pos] == '+' || _.src[_.pos] == '-') _.pos += 1;
        while (_.pos < _.src.len) {
            const tc = _.src[_.pos];
            if (isMathWs(tc) || tc == ')' || tc == ',' || tc == '*' || tc == '/') break;
            if ((tc == '+' || tc == '-') && _.pos > tok_start) {
                const prev = _.src[_.pos - 1];
                if (prev != 'e' && prev != 'E') break;
            }
            _.pos += 1;
        }
        const tok = _.src[tok_start.._.pos];
        if (lit := parseNumericLiteral(tok)) {
            return makeUnitValueInstance(_.ctx, lit.val, lit.unit);
        }
        return webidlThrowDOMException(_.ctx, "Invalid CSS numeric literal", "SyntaxError");
    }
}

fn parseCssNumericExpr(ctx: *JSContext, text: []const u8): JSValue {
    const t = trimAscii(text);
    if (!isMathFuncStart(t)) return webidlThrowDOMException(ctx, "Invalid CSS numeric value", "SyntaxError");
    let lbuf: [5]u8 = undefined;
    const is_top_calc = t.len >= 5 && std.mem.eql(u8, toLowerBuf(t[0..5], &lbuf), "calc(");
    let parser = MathExprParser { ctx: ctx, src: t, pos: 0 };
    const res = parser.parseFactor();
    if (jsIsException(res)) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
        return webidlThrowDOMException(ctx, "Invalid CSS numeric value", "SyntaxError");
    }
    parser.skipWs();
    if (!parser.eof()) {
        JS_FreeValue(ctx, res);
        return webidlThrowDOMException(ctx, "Unexpected trailing tokens", "SyntaxError");
    }
    if (is_top_calc && JS_GetOpaque(res, g_css_unit_value_class_id) != null) {
        let items: [1]JSValue = [res];
        const sum_obj = makeMathVariadicInstance(ctx, g_css_math_sum_class_id, "sum", items[0..1], false);
        JS_FreeValue(ctx, res);
        if (jsIsException(sum_obj)) {
            const exc = JS_GetException(ctx);
            JS_FreeValue(ctx, exc);
            return webidlThrowDOMException(ctx, "Invalid CSS numeric value", "SyntaxError");
        }
        return sum_obj;
    }
    return res;
}

@c fn qjs_css_numeric_parse(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return webidlThrowDOMException(ctx, "Invalid CSS numeric value", "SyntaxError");
    const s = jsValToOwnedStr(ctx, unsafe { argv[0] }) orelse return jsException();
    defer freeStr(s);
    const t = trimAscii(s);
    if (lit := parseNumericLiteral(t)) {
        return makeUnitValueInstance(ctx, lit.val, lit.unit);
    }
    if (isMathFuncStart(t)) {
        return parseCssNumericExpr(ctx, t);
    }
    // Delegate to global opts.parseTypedNumericValue if present
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const parser_fn = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_parseTypedNumericValue") };
    defer JS_FreeValue(ctx, parser_fn);
    if (JS_IsFunction(ctx, parser_fn)) {
        const s_val = jsNewString(ctx, t);
        defer JS_FreeValue(ctx, s_val);
        let pargs: [1]JSValue = [s_val];
        const res = unsafe { JS_Call(ctx, parser_fn, g, 1, @ptrCast(&pargs[0])) };
        if (!jsIsException(res) && !jsIsNull(res) && !jsIsUndefined(res)) {
            return res;
        }
        if (jsIsException(res)) {
            const exc = JS_GetException(ctx);
            JS_FreeValue(ctx, exc);
        } else {
            JS_FreeValue(ctx, res);
        }
    }
    return webidlThrowDOMException(ctx, "Invalid CSS numeric value", "SyntaxError");
}

// ==================== CSSColorValue & Color Subclasses ====================

struct CssRgbData { r: JSValue; g: JSValue; b: JSValue; alpha: JSValue; }
struct CssHslData { h: JSValue; s: JSValue; l: JSValue; alpha: JSValue; }
struct CssHwbData { h: JSValue; w: JSValue; b: JSValue; alpha: JSValue; }
struct CssLabData { l: JSValue; a: JSValue; b: JSValue; alpha: JSValue; is_ok: bool; }
struct CssLchData { l: JSValue; c: JSValue; h: JSValue; alpha: JSValue; is_ok: bool; }
struct CssColorData { color_space: JSValue; channels: JSValue; alpha: JSValue; }

@c fn qjs_rgb_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_css_rgb_class_id)) {
        const d = unsafe { @as(*CssRgbData, @ptrCast(ptr)) };
        JS_FreeValueRT(rt, d.r); JS_FreeValueRT(rt, d.g); JS_FreeValueRT(rt, d.b); JS_FreeValueRT(rt, d.alpha);
        std.heap.c_allocator.destroy(d);
    }
}
@c fn qjs_rgb_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_css_rgb_class_id)) {
        const d = unsafe { @as(*CssRgbData, @ptrCast(ptr)) };
        JS_MarkValue(rt, d.r, mark_func); JS_MarkValue(rt, d.g, mark_func);
        JS_MarkValue(rt, d.b, mark_func); JS_MarkValue(rt, d.alpha, mark_func);
    }
}

@c fn qjs_hsl_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_css_hsl_class_id)) {
        const d = unsafe { @as(*CssHslData, @ptrCast(ptr)) };
        JS_FreeValueRT(rt, d.h); JS_FreeValueRT(rt, d.s); JS_FreeValueRT(rt, d.l); JS_FreeValueRT(rt, d.alpha);
        std.heap.c_allocator.destroy(d);
    }
}
@c fn qjs_hsl_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_css_hsl_class_id)) {
        const d = unsafe { @as(*CssHslData, @ptrCast(ptr)) };
        JS_MarkValue(rt, d.h, mark_func); JS_MarkValue(rt, d.s, mark_func);
        JS_MarkValue(rt, d.l, mark_func); JS_MarkValue(rt, d.alpha, mark_func);
    }
}

@c fn qjs_hwb_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_css_hwb_class_id)) {
        const d = unsafe { @as(*CssHwbData, @ptrCast(ptr)) };
        JS_FreeValueRT(rt, d.h); JS_FreeValueRT(rt, d.w); JS_FreeValueRT(rt, d.b); JS_FreeValueRT(rt, d.alpha);
        std.heap.c_allocator.destroy(d);
    }
}
@c fn qjs_hwb_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_css_hwb_class_id)) {
        const d = unsafe { @as(*CssHwbData, @ptrCast(ptr)) };
        JS_MarkValue(rt, d.h, mark_func); JS_MarkValue(rt, d.w, mark_func);
        JS_MarkValue(rt, d.b, mark_func); JS_MarkValue(rt, d.alpha, mark_func);
    }
}

@c fn qjs_lab_finalizer(rt: *JSRuntime, val: JSValue) {
    let ptr: *!? = JS_GetOpaque(val, g_css_lab_class_id);
    if (ptr == null) ptr = JS_GetOpaque(val, g_css_oklab_class_id);
    if (ptr != null) {
        const d = unsafe { @as(*CssLabData, @ptrCast(ptr.?)) };
        JS_FreeValueRT(rt, d.l); JS_FreeValueRT(rt, d.a); JS_FreeValueRT(rt, d.b); JS_FreeValueRT(rt, d.alpha);
        std.heap.c_allocator.destroy(d);
    }
}
@c fn qjs_lab_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    let ptr: *!? = JS_GetOpaque(val, g_css_lab_class_id);
    if (ptr == null) ptr = JS_GetOpaque(val, g_css_oklab_class_id);
    if (ptr != null) {
        const d = unsafe { @as(*CssLabData, @ptrCast(ptr.?)) };
        JS_MarkValue(rt, d.l, mark_func); JS_MarkValue(rt, d.a, mark_func);
        JS_MarkValue(rt, d.b, mark_func); JS_MarkValue(rt, d.alpha, mark_func);
    }
}

@c fn qjs_lch_finalizer(rt: *JSRuntime, val: JSValue) {
    let ptr: *!? = JS_GetOpaque(val, g_css_lch_class_id);
    if (ptr == null) ptr = JS_GetOpaque(val, g_css_oklch_class_id);
    if (ptr != null) {
        const d = unsafe { @as(*CssLchData, @ptrCast(ptr.?)) };
        JS_FreeValueRT(rt, d.l); JS_FreeValueRT(rt, d.c); JS_FreeValueRT(rt, d.h); JS_FreeValueRT(rt, d.alpha);
        std.heap.c_allocator.destroy(d);
    }
}
@c fn qjs_lch_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    let ptr: *!? = JS_GetOpaque(val, g_css_lch_class_id);
    if (ptr == null) ptr = JS_GetOpaque(val, g_css_oklch_class_id);
    if (ptr != null) {
        const d = unsafe { @as(*CssLchData, @ptrCast(ptr.?)) };
        JS_MarkValue(rt, d.l, mark_func); JS_MarkValue(rt, d.c, mark_func);
        JS_MarkValue(rt, d.h, mark_func); JS_MarkValue(rt, d.alpha, mark_func);
    }
}

@c fn qjs_color_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_css_color_class_id)) {
        const d = unsafe { @as(*CssColorData, @ptrCast(ptr)) };
        JS_FreeValueRT(rt, d.color_space);
        JS_FreeValueRT(rt, d.channels);
        JS_FreeValueRT(rt, d.alpha);
        std.heap.c_allocator.destroy(d);
    }
}
@c fn qjs_color_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_css_color_class_id)) {
        const d = unsafe { @as(*CssColorData, @ptrCast(ptr)) };
        JS_MarkValue(rt, d.color_space, mark_func);
        JS_MarkValue(rt, d.channels, mark_func);
        JS_MarkValue(rt, d.alpha, mark_func);
    }
}

fn colorNoneKeyword(ctx: *JSContext, val: JSValue): JSValue {
    if (ptr := JS_GetOpaque(val, g_css_keyword_value_class_id)) {
        const d = unsafe { @as(*CssStyleValueData, @ptrCast(ptr)) };
        if (std.ascii.eqlIgnoreCase(d.css_text, "none")) return JS_DupValue(ctx, val);
    }
    if (val.tag == JS_TAG_STRING) {
        const s = jsValToOwnedStr(ctx, val) orelse return jsUndefined();
        defer freeStr(s);
        if (std.ascii.eqlIgnoreCase(s, "none")) {
            return makeStyleValueInstance(ctx, g_css_keyword_value_class_id, s, null);
        }
    }
    return jsUndefined();
}

fn colorPercent(ctx: *JSContext, val: JSValue, desc: []const u8): JSValue {
    const kw = colorNoneKeyword(ctx, val);
    if (!jsIsUndefined(kw)) return kw;
    if (isNumberTag(val)) {
        let f: f64 = 0.0;
        * = JS_ToFloat64(ctx, &f, val);
        return makeUnitValueInstance(ctx, f * 100.0, "percent");
    }
    if (isNumericValueObj(val)) {
        if (nt := computeNumericType(val)) {
            if (numTypeEq(nt, numericTypeForUnit("percent"))) return JS_DupValue(ctx, val);
        }
    }
    * = desc;
    return webidlThrowDOMException(ctx, "Color component must be a percentage or none", "SyntaxError");
}

fn colorNumber(ctx: *JSContext, val: JSValue, desc: []const u8): JSValue {
    const kw = colorNoneKeyword(ctx, val);
    if (!jsIsUndefined(kw)) return kw;
    if (isNumberTag(val)) {
        let f: f64 = 0.0;
        * = JS_ToFloat64(ctx, &f, val);
        return makeUnitValueInstance(ctx, f, "number");
    }
    if (isNumericValueObj(val)) {
        if (nt := computeNumericType(val)) {
            if (numTypeEq(nt, emptyNumericType())) return JS_DupValue(ctx, val);
        }
    }
    * = desc;
    return webidlThrowDOMException(ctx, "Color component must be a number or none", "SyntaxError");
}

fn colorRgbComponent(ctx: *JSContext, val: JSValue, desc: []const u8): JSValue {
    const kw = colorNoneKeyword(ctx, val);
    if (!jsIsUndefined(kw)) return kw;
    if (isNumberTag(val)) {
        let f: f64 = 0.0;
        * = JS_ToFloat64(ctx, &f, val);
        return makeUnitValueInstance(ctx, f * 100.0, "percent");
    }
    if (isNumericValueObj(val)) {
        if (nt := computeNumericType(val)) {
            if (numTypeEq(nt, emptyNumericType()) || numTypeEq(nt, numericTypeForUnit("percent"))) {
                return JS_DupValue(ctx, val);
            }
        }
    }
    * = desc;
    return webidlThrowDOMException(ctx, "RGB component must be a number, percentage, or none", "SyntaxError");
}

fn colorAngle(ctx: *JSContext, val: JSValue, allow_undef: bool): JSValue {
    const kw = colorNoneKeyword(ctx, val);
    if (!jsIsUndefined(kw)) return kw;
    if (allow_undef && jsIsUndefined(val)) {
        return makeStyleValueInstance(ctx, g_css_keyword_value_class_id, "undefined", null);
    }
    if (isNumberTag(val)) {
        let f: f64 = 0.0;
        * = JS_ToFloat64(ctx, &f, val);
        return makeUnitValueInstance(ctx, f, "deg");
    }
    if (isNumericValueObj(val)) {
        if (nt := computeNumericType(val)) {
            if (numTypeEq(nt, numericTypeForUnit("deg"))) return JS_DupValue(ctx, val);
        }
    }
    return webidlThrowDOMException(ctx, "Hue must be an angle or none", "SyntaxError");
}

fn serializeColorFn(ctx: *JSContext, name: []const u8, c0: JSValue, c1: JSValue, c2: JSValue, alpha: JSValue): JSValue {
    const alloc = std.heap.c_allocator;
    let out = std.ArrayListUnmanaged(u8).empty;
    defer out.deinit(alloc);
    out.appendSlice(alloc, name) catch return jsException();
    out.appendSlice(alloc, "(") catch return jsException();
    const s0 = callToString(ctx, c0) orelse return jsException();
    defer freeStr(s0);
    const s1 = callToString(ctx, c1) orelse return jsException();
    defer freeStr(s1);
    const s2 = callToString(ctx, c2) orelse return jsException();
    defer freeStr(s2);
    out.appendSlice(alloc, s0) catch return jsException();
    out.appendSlice(alloc, " ") catch return jsException();
    out.appendSlice(alloc, s1) catch return jsException();
    out.appendSlice(alloc, " ") catch return jsException();
    out.appendSlice(alloc, s2) catch return jsException();

    let is_opaque_100 = false;
    if (aptr := JS_GetOpaque(alpha, g_css_unit_value_class_id)) {
        const ad = unsafe { @as(*CssUnitValueData, @ptrCast(aptr)) };
        if (std.mem.eql(u8, ad.unit, "percent") && ad.value == 100.0) is_opaque_100 = true;
    }
    if (!is_opaque_100) {
        const sa = callToString(ctx, alpha) orelse return jsException();
        defer freeStr(sa);
        out.appendSlice(alloc, " / ") catch return jsException();
        out.appendSlice(alloc, sa) catch return jsException();
    }
    out.appendSlice(alloc, ")") catch return jsException();
    return jsNewString(ctx, out.items);
}

fn makeRgbInstance(ctx: *JSContext, r: JSValue, g: JSValue, b: JSValue, alpha: JSValue): JSValue {
    const alloc = std.heap.c_allocator;
    let d = alloc.create(CssRgbData) catch return jsException();
    d.* = CssRgbData { r: r, g: g, b: b, alpha: alpha };
    const obj = JS_NewObjectClass(ctx, g_css_rgb_class_id);
    if (jsIsException(obj)) {
        JS_FreeValue(ctx, r); JS_FreeValue(ctx, g); JS_FreeValue(ctx, b); JS_FreeValue(ctx, alpha);
        alloc.destroy(d);
        return obj;
    }
    * = JS_SetOpaque(obj, d);
    return obj;
}

@c fn qjs_css_rgb_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) return webidlThrowTypeError(ctx, "Illegal constructor");
    if (argc < 3) return webidlThrowDOMException(ctx, "CSSRGB requires 3 arguments", "SyntaxError");
    const r = colorRgbComponent(ctx, unsafe { argv[0] }, "r");
    if (jsIsException(r)) return r;
    const g = colorRgbComponent(ctx, unsafe { argv[1] }, "g");
    if (jsIsException(g)) { JS_FreeValue(ctx, r); return g; }
    const b = colorRgbComponent(ctx, unsafe { argv[2] }, "b");
    if (jsIsException(b)) { JS_FreeValue(ctx, r); JS_FreeValue(ctx, g); return b; }
    const alpha_arg = if (argc >= 4 && !jsIsUndefined(unsafe { argv[3] })) unsafe { argv[3] } else jsInt(1);
    const alpha = colorPercent(ctx, alpha_arg, "alpha");
    if (jsIsException(alpha)) { JS_FreeValue(ctx, r); JS_FreeValue(ctx, g); JS_FreeValue(ctx, b); return alpha; }
    return makeRgbInstance(ctx, r, g, b, alpha);
}

@c fn qjs_css_rgb_get_r(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; const d = unsafe { @as(*CssRgbData, @ptrCast(JS_GetOpaque(this_val, g_css_rgb_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) }; return JS_DupValue(ctx, d.r); }
@c fn qjs_css_rgb_get_g(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; const d = unsafe { @as(*CssRgbData, @ptrCast(JS_GetOpaque(this_val, g_css_rgb_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) }; return JS_DupValue(ctx, d.g); }
@c fn qjs_css_rgb_get_b(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; const d = unsafe { @as(*CssRgbData, @ptrCast(JS_GetOpaque(this_val, g_css_rgb_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) }; return JS_DupValue(ctx, d.b); }
@c fn qjs_css_rgb_get_alpha(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; const d = unsafe { @as(*CssRgbData, @ptrCast(JS_GetOpaque(this_val, g_css_rgb_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) }; return JS_DupValue(ctx, d.alpha); }

@c fn qjs_css_rgb_set_r(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const d = unsafe { @as(*CssRgbData, @ptrCast(JS_GetOpaque(this_val, g_css_rgb_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) };
    const v = colorRgbComponent(ctx, if (argc >= 1) unsafe { argv[0] } else jsUndefined(), "r");
    if (jsIsException(v)) return v;
    JS_FreeValue(ctx, d.r); d.r = v; return jsUndefined();
}
@c fn qjs_css_rgb_set_g(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const d = unsafe { @as(*CssRgbData, @ptrCast(JS_GetOpaque(this_val, g_css_rgb_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) };
    const v = colorRgbComponent(ctx, if (argc >= 1) unsafe { argv[0] } else jsUndefined(), "g");
    if (jsIsException(v)) return v;
    JS_FreeValue(ctx, d.g); d.g = v; return jsUndefined();
}
@c fn qjs_css_rgb_set_b(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const d = unsafe { @as(*CssRgbData, @ptrCast(JS_GetOpaque(this_val, g_css_rgb_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) };
    const v = colorRgbComponent(ctx, if (argc >= 1) unsafe { argv[0] } else jsUndefined(), "b");
    if (jsIsException(v)) return v;
    JS_FreeValue(ctx, d.b); d.b = v; return jsUndefined();
}
@c fn qjs_css_rgb_set_alpha(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const d = unsafe { @as(*CssRgbData, @ptrCast(JS_GetOpaque(this_val, g_css_rgb_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) };
    const v = colorPercent(ctx, if (argc >= 1) unsafe { argv[0] } else jsUndefined(), "alpha");
    if (jsIsException(v)) return v;
    JS_FreeValue(ctx, d.alpha); d.alpha = v; return jsUndefined();
}
@c fn qjs_css_rgb_to_string(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const d = unsafe { @as(*CssRgbData, @ptrCast(JS_GetOpaque(this_val, g_css_rgb_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) };
    return serializeColorFn(ctx, "rgb", d.r, d.g, d.b, d.alpha);
}

// CSSHSL
fn makeHslInstance(ctx: *JSContext, h: JSValue, s: JSValue, l: JSValue, alpha: JSValue): JSValue {
    const alloc = std.heap.c_allocator;
    let d = alloc.create(CssHslData) catch return jsException();
    d.* = CssHslData { h: h, s: s, l: l, alpha: alpha };
    const obj = JS_NewObjectClass(ctx, g_css_hsl_class_id);
    if (jsIsException(obj)) {
        JS_FreeValue(ctx, h); JS_FreeValue(ctx, s); JS_FreeValue(ctx, l); JS_FreeValue(ctx, alpha);
        alloc.destroy(d);
        return obj;
    }
    * = JS_SetOpaque(obj, d);
    return obj;
}

@c fn qjs_css_hsl_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) return webidlThrowTypeError(ctx, "Illegal constructor");
    const h = colorAngle(ctx, if (argc >= 1) unsafe { argv[0] } else jsUndefined(), true);
    if (jsIsException(h)) return h;
    const s = colorPercent(ctx, if (argc >= 2) unsafe { argv[1] } else jsUndefined(), "s");
    if (jsIsException(s)) { JS_FreeValue(ctx, h); return s; }
    const l = colorPercent(ctx, if (argc >= 3) unsafe { argv[2] } else jsUndefined(), "l");
    if (jsIsException(l)) { JS_FreeValue(ctx, h); JS_FreeValue(ctx, s); return l; }
    const alpha_arg = if (argc >= 4 && !jsIsUndefined(unsafe { argv[3] })) unsafe { argv[3] } else jsInt(1);
    const alpha = colorPercent(ctx, alpha_arg, "alpha");
    if (jsIsException(alpha)) { JS_FreeValue(ctx, h); JS_FreeValue(ctx, s); JS_FreeValue(ctx, l); return alpha; }
    return makeHslInstance(ctx, h, s, l, alpha);
}

@c fn qjs_css_hsl_get_h(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; const d = unsafe { @as(*CssHslData, @ptrCast(JS_GetOpaque(this_val, g_css_hsl_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) }; return JS_DupValue(ctx, d.h); }
@c fn qjs_css_hsl_get_s(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; const d = unsafe { @as(*CssHslData, @ptrCast(JS_GetOpaque(this_val, g_css_hsl_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) }; return JS_DupValue(ctx, d.s); }
@c fn qjs_css_hsl_get_l(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; const d = unsafe { @as(*CssHslData, @ptrCast(JS_GetOpaque(this_val, g_css_hsl_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) }; return JS_DupValue(ctx, d.l); }
@c fn qjs_css_hsl_get_alpha(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; const d = unsafe { @as(*CssHslData, @ptrCast(JS_GetOpaque(this_val, g_css_hsl_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) }; return JS_DupValue(ctx, d.alpha); }

@c fn qjs_css_hsl_set_h(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const d = unsafe { @as(*CssHslData, @ptrCast(JS_GetOpaque(this_val, g_css_hsl_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) };
    const v = colorAngle(ctx, if (argc >= 1) unsafe { argv[0] } else jsUndefined(), true);
    if (jsIsException(v)) return v;
    JS_FreeValue(ctx, d.h); d.h = v; return jsUndefined();
}
@c fn qjs_css_hsl_set_s(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const d = unsafe { @as(*CssHslData, @ptrCast(JS_GetOpaque(this_val, g_css_hsl_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) };
    const v = colorPercent(ctx, if (argc >= 1) unsafe { argv[0] } else jsUndefined(), "s");
    if (jsIsException(v)) return v;
    JS_FreeValue(ctx, d.s); d.s = v; return jsUndefined();
}
@c fn qjs_css_hsl_set_l(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const d = unsafe { @as(*CssHslData, @ptrCast(JS_GetOpaque(this_val, g_css_hsl_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) };
    const v = colorPercent(ctx, if (argc >= 1) unsafe { argv[0] } else jsUndefined(), "l");
    if (jsIsException(v)) return v;
    JS_FreeValue(ctx, d.l); d.l = v; return jsUndefined();
}
@c fn qjs_css_hsl_set_alpha(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const d = unsafe { @as(*CssHslData, @ptrCast(JS_GetOpaque(this_val, g_css_hsl_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) };
    const v = colorPercent(ctx, if (argc >= 1) unsafe { argv[0] } else jsUndefined(), "alpha");
    if (jsIsException(v)) return v;
    JS_FreeValue(ctx, d.alpha); d.alpha = v; return jsUndefined();
}
@c fn qjs_css_hsl_to_string(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const d = unsafe { @as(*CssHslData, @ptrCast(JS_GetOpaque(this_val, g_css_hsl_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) };
    return serializeColorFn(ctx, "hsl", d.h, d.s, d.l, d.alpha);
}

// CSSHWB
fn makeHwbInstance(ctx: *JSContext, h: JSValue, w: JSValue, b: JSValue, alpha: JSValue): JSValue {
    const alloc = std.heap.c_allocator;
    let d = alloc.create(CssHwbData) catch return jsException();
    d.* = CssHwbData { h: h, w: w, b: b, alpha: alpha };
    const obj = JS_NewObjectClass(ctx, g_css_hwb_class_id);
    if (jsIsException(obj)) {
        JS_FreeValue(ctx, h); JS_FreeValue(ctx, w); JS_FreeValue(ctx, b); JS_FreeValue(ctx, alpha);
        alloc.destroy(d);
        return obj;
    }
    * = JS_SetOpaque(obj, d);
    return obj;
}

@c fn qjs_css_hwb_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) return webidlThrowTypeError(ctx, "Illegal constructor");
    if (argc < 3) return webidlThrowTypeError(ctx, "CSSHWB requires 3 arguments");
    const h_arg = unsafe { argv[0] };
    if (!isNumericValueObj(h_arg)) return webidlThrowTypeError(ctx, "h must be a CSSNumericValue");
    const h = colorAngle(ctx, h_arg, false);
    if (jsIsException(h)) return h;
    const w = colorPercent(ctx, unsafe { argv[1] }, "w");
    if (jsIsException(w)) { JS_FreeValue(ctx, h); return w; }
    const b = colorPercent(ctx, unsafe { argv[2] }, "b");
    if (jsIsException(b)) { JS_FreeValue(ctx, h); JS_FreeValue(ctx, w); return b; }
    const alpha_arg = if (argc >= 4 && !jsIsUndefined(unsafe { argv[3] })) unsafe { argv[3] } else jsInt(1);
    const alpha = colorPercent(ctx, alpha_arg, "alpha");
    if (jsIsException(alpha)) { JS_FreeValue(ctx, h); JS_FreeValue(ctx, w); JS_FreeValue(ctx, b); return alpha; }
    return makeHwbInstance(ctx, h, w, b, alpha);
}

@c fn qjs_css_hwb_get_h(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; const d = unsafe { @as(*CssHwbData, @ptrCast(JS_GetOpaque(this_val, g_css_hwb_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) }; return JS_DupValue(ctx, d.h); }
@c fn qjs_css_hwb_get_w(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; const d = unsafe { @as(*CssHwbData, @ptrCast(JS_GetOpaque(this_val, g_css_hwb_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) }; return JS_DupValue(ctx, d.w); }
@c fn qjs_css_hwb_get_b(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; const d = unsafe { @as(*CssHwbData, @ptrCast(JS_GetOpaque(this_val, g_css_hwb_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) }; return JS_DupValue(ctx, d.b); }
@c fn qjs_css_hwb_get_alpha(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; const d = unsafe { @as(*CssHwbData, @ptrCast(JS_GetOpaque(this_val, g_css_hwb_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) }; return JS_DupValue(ctx, d.alpha); }

@c fn qjs_css_hwb_set_h(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const d = unsafe { @as(*CssHwbData, @ptrCast(JS_GetOpaque(this_val, g_css_hwb_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) };
    const h_arg = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    if (!isNumericValueObj(h_arg)) return webidlThrowTypeError(ctx, "h must be a CSSNumericValue");
    const v = colorAngle(ctx, h_arg, false);
    if (jsIsException(v)) return v;
    JS_FreeValue(ctx, d.h); d.h = v; return jsUndefined();
}
@c fn qjs_css_hwb_set_w(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const d = unsafe { @as(*CssHwbData, @ptrCast(JS_GetOpaque(this_val, g_css_hwb_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) };
    const v = colorPercent(ctx, if (argc >= 1) unsafe { argv[0] } else jsUndefined(), "w");
    if (jsIsException(v)) return v;
    JS_FreeValue(ctx, d.w); d.w = v; return jsUndefined();
}
@c fn qjs_css_hwb_set_b(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const d = unsafe { @as(*CssHwbData, @ptrCast(JS_GetOpaque(this_val, g_css_hwb_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) };
    const v = colorPercent(ctx, if (argc >= 1) unsafe { argv[0] } else jsUndefined(), "b");
    if (jsIsException(v)) return v;
    JS_FreeValue(ctx, d.b); d.b = v; return jsUndefined();
}
@c fn qjs_css_hwb_set_alpha(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const d = unsafe { @as(*CssHwbData, @ptrCast(JS_GetOpaque(this_val, g_css_hwb_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) };
    const v = colorPercent(ctx, if (argc >= 1) unsafe { argv[0] } else jsUndefined(), "alpha");
    if (jsIsException(v)) return v;
    JS_FreeValue(ctx, d.alpha); d.alpha = v; return jsUndefined();
}
@c fn qjs_css_hwb_to_string(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const d = unsafe { @as(*CssHwbData, @ptrCast(JS_GetOpaque(this_val, g_css_hwb_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) };
    return serializeColorFn(ctx, "hwb", d.h, d.w, d.b, d.alpha);
}

// CSSLab / CSSOKLab
fn makeLabInstance(ctx: *JSContext, cid: u32, is_ok: bool, l: JSValue, a: JSValue, b: JSValue, alpha: JSValue): JSValue {
    const alloc = std.heap.c_allocator;
    let d = alloc.create(CssLabData) catch return jsException();
    d.* = CssLabData { l: l, a: a, b: b, alpha: alpha, is_ok: is_ok };
    const obj = JS_NewObjectClass(ctx, cid);
    if (jsIsException(obj)) {
        JS_FreeValue(ctx, l); JS_FreeValue(ctx, a); JS_FreeValue(ctx, b); JS_FreeValue(ctx, alpha);
        alloc.destroy(d);
        return obj;
    }
    * = JS_SetOpaque(obj, d);
    return obj;
}

fn labCtorHelper(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!, cid: u32, is_ok: bool): JSValue {
    if (jsIsUndefined(new_target)) return webidlThrowTypeError(ctx, "Illegal constructor");
    if (argc < 3) return webidlThrowDOMException(ctx, "Requires 3 arguments", "SyntaxError");
    const l = colorPercent(ctx, unsafe { argv[0] }, "l");
    if (jsIsException(l)) return l;
    const a = colorNumber(ctx, unsafe { argv[1] }, "a");
    if (jsIsException(a)) { JS_FreeValue(ctx, l); return a; }
    const b = colorNumber(ctx, unsafe { argv[2] }, "b");
    if (jsIsException(b)) { JS_FreeValue(ctx, l); JS_FreeValue(ctx, a); return b; }
    const alpha_arg = if (argc >= 4 && !jsIsUndefined(unsafe { argv[3] })) unsafe { argv[3] } else jsInt(1);
    const alpha = colorPercent(ctx, alpha_arg, "alpha");
    if (jsIsException(alpha)) { JS_FreeValue(ctx, l); JS_FreeValue(ctx, a); JS_FreeValue(ctx, b); return alpha; }
    return makeLabInstance(ctx, cid, is_ok, l, a, b, alpha);
}

@c fn qjs_css_lab_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { return labCtorHelper(ctx, new_target, argc, argv, g_css_lab_class_id, false); }
@c fn qjs_css_oklab_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { return labCtorHelper(ctx, new_target, argc, argv, g_css_oklab_class_id, true); }

fn getLabPtr(ctx: *JSContext, val: JSValue): (*CssLabData)? {
    if (ptr := JS_GetOpaque(val, g_css_lab_class_id)) return unsafe { @as(*CssLabData, @ptrCast(ptr)) };
    if (ptr := JS_GetOpaque(val, g_css_oklab_class_id)) return unsafe { @as(*CssLabData, @ptrCast(ptr)) };
    * = webidlThrowTypeError(ctx, "Illegal invocation");
    return null;
}

@c fn qjs_css_lab_get_l(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; const d = getLabPtr(ctx, this_val) orelse return jsException(); return JS_DupValue(ctx, d.l); }
@c fn qjs_css_lab_get_a(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; const d = getLabPtr(ctx, this_val) orelse return jsException(); return JS_DupValue(ctx, d.a); }
@c fn qjs_css_lab_get_b(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; const d = getLabPtr(ctx, this_val) orelse return jsException(); return JS_DupValue(ctx, d.b); }
@c fn qjs_css_lab_get_alpha(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; const d = getLabPtr(ctx, this_val) orelse return jsException(); return JS_DupValue(ctx, d.alpha); }

@c fn qjs_css_lab_set_l(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const d = getLabPtr(ctx, this_val) orelse return jsException();
    const v = colorPercent(ctx, if (argc >= 1) unsafe { argv[0] } else jsUndefined(), "l");
    if (jsIsException(v)) return v;
    JS_FreeValue(ctx, d.l); d.l = v; return jsUndefined();
}
@c fn qjs_css_lab_set_a(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const d = getLabPtr(ctx, this_val) orelse return jsException();
    const v = colorNumber(ctx, if (argc >= 1) unsafe { argv[0] } else jsUndefined(), "a");
    if (jsIsException(v)) return v;
    JS_FreeValue(ctx, d.a); d.a = v; return jsUndefined();
}
@c fn qjs_css_lab_set_b(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const d = getLabPtr(ctx, this_val) orelse return jsException();
    const v = colorNumber(ctx, if (argc >= 1) unsafe { argv[0] } else jsUndefined(), "b");
    if (jsIsException(v)) return v;
    JS_FreeValue(ctx, d.b); d.b = v; return jsUndefined();
}
@c fn qjs_css_lab_set_alpha(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const d = getLabPtr(ctx, this_val) orelse return jsException();
    const v = colorPercent(ctx, if (argc >= 1) unsafe { argv[0] } else jsUndefined(), "alpha");
    if (jsIsException(v)) return v;
    JS_FreeValue(ctx, d.alpha); d.alpha = v; return jsUndefined();
}
@c fn qjs_css_lab_to_string(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const d = getLabPtr(ctx, this_val) orelse return jsException();
    return serializeColorFn(ctx, if (d.is_ok) "oklab" else "lab", d.l, d.a, d.b, d.alpha);
}

// CSSLCH / CSSOKLCH
fn makeLchInstance(ctx: *JSContext, cid: u32, is_ok: bool, l: JSValue, c: JSValue, h: JSValue, alpha: JSValue): JSValue {
    const alloc = std.heap.c_allocator;
    let d = alloc.create(CssLchData) catch return jsException();
    d.* = CssLchData { l: l, c: c, h: h, alpha: alpha, is_ok: is_ok };
    const obj = JS_NewObjectClass(ctx, cid);
    if (jsIsException(obj)) {
        JS_FreeValue(ctx, l); JS_FreeValue(ctx, c); JS_FreeValue(ctx, h); JS_FreeValue(ctx, alpha);
        alloc.destroy(d);
        return obj;
    }
    * = JS_SetOpaque(obj, d);
    return obj;
}

fn lchCtorHelper(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!, cid: u32, is_ok: bool): JSValue {
    if (jsIsUndefined(new_target)) return webidlThrowTypeError(ctx, "Illegal constructor");
    if (argc < 3) return webidlThrowDOMException(ctx, "Requires 3 arguments", "SyntaxError");
    const l = colorPercent(ctx, unsafe { argv[0] }, "l");
    if (jsIsException(l)) return l;
    const c = colorPercent(ctx, unsafe { argv[1] }, "c");
    if (jsIsException(c)) { JS_FreeValue(ctx, l); return c; }
    const h = colorAngle(ctx, unsafe { argv[2] }, false);
    if (jsIsException(h)) { JS_FreeValue(ctx, l); JS_FreeValue(ctx, c); return h; }
    const alpha_arg = if (argc >= 4 && !jsIsUndefined(unsafe { argv[3] })) unsafe { argv[3] } else jsInt(1);
    const alpha = colorPercent(ctx, alpha_arg, "alpha");
    if (jsIsException(alpha)) { JS_FreeValue(ctx, l); JS_FreeValue(ctx, c); JS_FreeValue(ctx, h); return alpha; }
    return makeLchInstance(ctx, cid, is_ok, l, c, h, alpha);
}

@c fn qjs_css_lch_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { return lchCtorHelper(ctx, new_target, argc, argv, g_css_lch_class_id, false); }
@c fn qjs_css_oklch_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { return lchCtorHelper(ctx, new_target, argc, argv, g_css_oklch_class_id, true); }

fn getLchPtr(ctx: *JSContext, val: JSValue): (*CssLchData)? {
    if (ptr := JS_GetOpaque(val, g_css_lch_class_id)) return unsafe { @as(*CssLchData, @ptrCast(ptr)) };
    if (ptr := JS_GetOpaque(val, g_css_oklch_class_id)) return unsafe { @as(*CssLchData, @ptrCast(ptr)) };
    * = webidlThrowTypeError(ctx, "Illegal invocation");
    return null;
}

@c fn qjs_css_lch_get_l(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; const d = getLchPtr(ctx, this_val) orelse return jsException(); return JS_DupValue(ctx, d.l); }
@c fn qjs_css_lch_get_c(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; const d = getLchPtr(ctx, this_val) orelse return jsException(); return JS_DupValue(ctx, d.c); }
@c fn qjs_css_lch_get_h(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; const d = getLchPtr(ctx, this_val) orelse return jsException(); return JS_DupValue(ctx, d.h); }
@c fn qjs_css_lch_get_alpha(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; const d = getLchPtr(ctx, this_val) orelse return jsException(); return JS_DupValue(ctx, d.alpha); }

@c fn qjs_css_lch_set_l(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const d = getLchPtr(ctx, this_val) orelse return jsException();
    const v = colorPercent(ctx, if (argc >= 1) unsafe { argv[0] } else jsUndefined(), "l");
    if (jsIsException(v)) return v;
    JS_FreeValue(ctx, d.l); d.l = v; return jsUndefined();
}
@c fn qjs_css_lch_set_c(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const d = getLchPtr(ctx, this_val) orelse return jsException();
    const v = colorPercent(ctx, if (argc >= 1) unsafe { argv[0] } else jsUndefined(), "c");
    if (jsIsException(v)) return v;
    JS_FreeValue(ctx, d.c); d.c = v; return jsUndefined();
}
@c fn qjs_css_lch_set_h(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const d = getLchPtr(ctx, this_val) orelse return jsException();
    const v = colorAngle(ctx, if (argc >= 1) unsafe { argv[0] } else jsUndefined(), false);
    if (jsIsException(v)) return v;
    JS_FreeValue(ctx, d.h); d.h = v; return jsUndefined();
}
@c fn qjs_css_lch_set_alpha(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const d = getLchPtr(ctx, this_val) orelse return jsException();
    const v = colorPercent(ctx, if (argc >= 1) unsafe { argv[0] } else jsUndefined(), "alpha");
    if (jsIsException(v)) return v;
    JS_FreeValue(ctx, d.alpha); d.alpha = v; return jsUndefined();
}
@c fn qjs_css_lch_to_string(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const d = getLchPtr(ctx, this_val) orelse return jsException();
    return serializeColorFn(ctx, if (d.is_ok) "oklch" else "lch", d.l, d.c, d.h, d.alpha);
}

// CSSColor
fn colorKeywordish(ctx: *JSContext, val: JSValue): JSValue {
    if (JS_GetOpaque(val, g_css_keyword_value_class_id) != null) return JS_DupValue(ctx, val);
    const s = jsValToOwnedStr(ctx, val) orelse return jsException();
    defer freeStr(s);
    if (s.len == 0) return webidlThrowTypeError(ctx, "CSS keyword must not be empty");
    return makeStyleValueInstance(ctx, g_css_keyword_value_class_id, s, null);
}

fn colorAlphaNumber(ctx: *JSContext, val: JSValue): JSValue {
    if (isNumericValueObj(val)) {
        if (nt := computeNumericType(val)) {
            if (numTypeEq(nt, emptyNumericType())) return JS_DupValue(ctx, val);
        }
        return webidlThrowTypeError(ctx, "alpha must be a number");
    }
    let f: f64 = 0.0;
    if (JS_ToFloat64(ctx, &f, val) < 0 || !std.math.isFinite(f)) {
        return webidlThrowTypeError(ctx, "alpha must be a number");
    }
    return makeUnitValueInstance(ctx, f, "number");
}

@c fn qjs_color_channels_proxy_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 3) return jsBool(false);
    const target = unsafe { argv[0] };
    const prop = unsafe { argv[1] };
    const value = unsafe { argv[2] };
    if (prop.tag == JS_TAG_INT) {
        let idx: i32 = 0;
        * = JS_ToInt32(ctx, &idx, prop);
        if (idx >= 0) {
            const cp = colorPercent(ctx, value, "channel");
            if (jsIsException(cp)) return cp;
            * = JS_SetPropertyUint32(ctx, target, @intCast(idx), cp);
            return jsBool(true);
        }
    } else if (prop.tag == JS_TAG_STRING) {
        const ps = jsValToOwnedStr(ctx, prop) orelse return jsException();
        defer freeStr(ps);
        let all_digits = ps.len > 0;
        for (c of ps) {
            if (c < '0' || c > '9') { all_digits = false; break; }
        }
        if (all_digits) {
            const idx = std.fmt.parseInt(u32, ps, 10) catch 0;
            const cp = colorPercent(ctx, value, "channel");
            if (jsIsException(cp)) return cp;
            * = JS_SetPropertyUint32(ctx, target, idx, cp);
            return jsBool(true);
        }
    }
    const g = JS_GetGlobalObject(ctx); defer JS_FreeValue(ctx, g);
    const refl = unsafe { JS_GetPropertyStr(ctx, g, "Reflect") }; defer JS_FreeValue(ctx, refl);
    const set_fn = unsafe { JS_GetPropertyStr(ctx, refl, "set") }; defer JS_FreeValue(ctx, set_fn);
    let rargs: [3]JSValue = [target, prop, value];
    return unsafe { JS_Call(ctx, set_fn, refl, 3, @ptrCast(&rargs[0])) };
}

fn wrapColorChannelsProxy(ctx: *JSContext, arr: JSValue): JSValue {
    const handler = JS_NewObject(ctx);
    defer JS_FreeValue(ctx, handler);
    webidlDefineMethod(ctx, handler, "set", qjs_color_channels_proxy_set, 4);
    return newProxyObj(ctx, arr, handler);
}

@c fn qjs_css_color_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) return webidlThrowTypeError(ctx, "Illegal constructor");
    if (argc < 2) return webidlThrowTypeError(ctx, "CSSColor requires colorSpace and channels");
    const cs = colorKeywordish(ctx, unsafe { argv[0] });
    if (jsIsException(cs)) return cs;

    const ch_arg = unsafe { argv[1] };
    if (ch_arg.tag != JS_TAG_OBJECT && !JS_IsArray(ch_arg)) {
        JS_FreeValue(ctx, cs);
        return webidlThrowTypeError(ctx, "channels must be a sequence");
    }
    const len_v = unsafe { JS_GetPropertyStr(ctx, ch_arg, "length") };
    defer JS_FreeValue(ctx, len_v);
    let len_i: i32 = -1;
    * = JS_ToInt32(ctx, &len_i, len_v);
    if (len_i < 0) {
        JS_FreeValue(ctx, cs);
        return webidlThrowTypeError(ctx, "channels must be a sequence");
    }
    const ch_raw = JS_NewArray(ctx);
    let i: u32 = 0;
    while (i < @as(u32, @intCast(len_i))) : (i += 1) {
        const el = JS_GetPropertyUint32(ctx, ch_arg, i);
        const cp = colorPercent(ctx, el, "channel");
        JS_FreeValue(ctx, el);
        if (jsIsException(cp)) {
            JS_FreeValue(ctx, ch_raw);
            JS_FreeValue(ctx, cs);
            return cp;
        }
        * = JS_SetPropertyUint32(ctx, ch_raw, i, cp);
    }
    const ch_arr = wrapColorChannelsProxy(ctx, ch_raw);
    JS_FreeValue(ctx, ch_raw);
    if (jsIsException(ch_arr)) {
        JS_FreeValue(ctx, cs);
        return ch_arr;
    }
    const alpha_arg = if (argc >= 3 && !jsIsUndefined(unsafe { argv[2] })) unsafe { argv[2] } else jsInt(1);
    const alpha = colorAlphaNumber(ctx, alpha_arg);
    if (jsIsException(alpha)) {
        JS_FreeValue(ctx, ch_arr);
        JS_FreeValue(ctx, cs);
        return alpha;
    }
    const alloc = std.heap.c_allocator;
    let d = alloc.create(CssColorData) catch {
        JS_FreeValue(ctx, cs); JS_FreeValue(ctx, ch_arr); JS_FreeValue(ctx, alpha);
        return jsException();
    };
    d.* = CssColorData { color_space: cs, channels: ch_arr, alpha: alpha };
    const obj = JS_NewObjectClass(ctx, g_css_color_class_id);
    if (jsIsException(obj)) {
        JS_FreeValue(ctx, cs); JS_FreeValue(ctx, ch_arr); JS_FreeValue(ctx, alpha);
        alloc.destroy(d);
        return obj;
    }
    * = JS_SetOpaque(obj, d);
    preventExtensionsObj(ctx, obj);
    return obj;
}

@c fn qjs_css_color_get_space(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; const d = unsafe { @as(*CssColorData, @ptrCast(JS_GetOpaque(this_val, g_css_color_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) }; return JS_DupValue(ctx, d.color_space); }
@c fn qjs_css_color_set_space(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const d = unsafe { @as(*CssColorData, @ptrCast(JS_GetOpaque(this_val, g_css_color_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) };
    const cs = colorKeywordish(ctx, if (argc >= 1) unsafe { argv[0] } else jsUndefined());
    if (jsIsException(cs)) return cs;
    JS_FreeValue(ctx, d.color_space); d.color_space = cs; return jsUndefined();
}
@c fn qjs_css_color_get_channels(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; const d = unsafe { @as(*CssColorData, @ptrCast(JS_GetOpaque(this_val, g_css_color_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) }; return JS_DupValue(ctx, d.channels); }
@c fn qjs_css_color_set_channels(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const d = unsafe { @as(*CssColorData, @ptrCast(JS_GetOpaque(this_val, g_css_color_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) };
    if (argc < 1) return webidlThrowTypeError(ctx, "channels must be a sequence");
    const ch_arg = unsafe { argv[0] };
    const len_v = unsafe { JS_GetPropertyStr(ctx, ch_arg, "length") };
    defer JS_FreeValue(ctx, len_v);
    let len_i: i32 = -1;
    * = JS_ToInt32(ctx, &len_i, len_v);
    if (len_i < 0) return webidlThrowTypeError(ctx, "channels must be a sequence");
    const alloc = std.heap.c_allocator;
    let list = std.ArrayListUnmanaged(JSValue).empty;
    defer { for (it of list.items) JS_FreeValue(ctx, it); list.deinit(alloc); }
    let i: u32 = 0;
    while (i < @as(u32, @intCast(len_i))) : (i += 1) {
        const el = JS_GetPropertyUint32(ctx, ch_arg, i);
        const cp = colorPercent(ctx, el, "channel");
        JS_FreeValue(ctx, el);
        if (jsIsException(cp)) return cp;
        list.append(alloc, cp) catch return jsException();
    }
    * = unsafe { JS_SetPropertyStr(ctx, d.channels, "length", jsInt(len_i)) };
    i = 0;
    while (i < @as(u32, @intCast(len_i))) : (i += 1) {
        * = JS_SetPropertyUint32(ctx, d.channels, i, JS_DupValue(ctx, list.items[i]));
    }
    return jsUndefined();
}
@c fn qjs_css_color_get_alpha(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; const d = unsafe { @as(*CssColorData, @ptrCast(JS_GetOpaque(this_val, g_css_color_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) }; return JS_DupValue(ctx, d.alpha); }
@c fn qjs_css_color_set_alpha(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const d = unsafe { @as(*CssColorData, @ptrCast(JS_GetOpaque(this_val, g_css_color_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) };
    const a = colorAlphaNumber(ctx, if (argc >= 1) unsafe { argv[0] } else jsUndefined());
    if (jsIsException(a)) return a;
    JS_FreeValue(ctx, d.alpha); d.alpha = a; return jsUndefined();
}
@c fn qjs_css_color_to_string(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const d = unsafe { @as(*CssColorData, @ptrCast(JS_GetOpaque(this_val, g_css_color_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) };
    const alloc = std.heap.c_allocator;
    let out = std.ArrayListUnmanaged(u8).empty;
    defer out.deinit(alloc);
    out.appendSlice(alloc, "color(") catch return jsException();
    const cs_s = callToString(ctx, d.color_space) orelse return jsException();
    defer freeStr(cs_s);
    out.appendSlice(alloc, cs_s) catch return jsException();
    const len_v = unsafe { JS_GetPropertyStr(ctx, d.channels, "length") };
    defer JS_FreeValue(ctx, len_v);
    let len_i: i32 = 0;
    * = JS_ToInt32(ctx, &len_i, len_v);
    let i: u32 = 0;
    while (i < @as(u32, @intCast(len_i))) : (i += 1) {
        const el = JS_GetPropertyUint32(ctx, d.channels, i);
        defer JS_FreeValue(ctx, el);
        const es = callToString(ctx, el) orelse return jsException();
        defer freeStr(es);
        out.appendSlice(alloc, " ") catch return jsException();
        out.appendSlice(alloc, es) catch return jsException();
    }
    let is_one = false;
    if (aptr := JS_GetOpaque(d.alpha, g_css_unit_value_class_id)) {
        const ad = unsafe { @as(*CssUnitValueData, @ptrCast(aptr)) };
        if (std.mem.eql(u8, ad.unit, "number") && ad.value == 1.0) is_one = true;
    }
    if (!is_one) {
        const as_s = callToString(ctx, d.alpha) orelse return jsException();
        defer freeStr(as_s);
        out.appendSlice(alloc, " / ") catch return jsException();
        out.appendSlice(alloc, as_s) catch return jsException();
    }
    out.appendSlice(alloc, ")") catch return jsException();
    return jsNewString(ctx, out.items);
}

// CSSColorValue.parse

const CSS_SYSTEM_COLORS: [18][]const u8 = [
    "accentcolor", "accentcolortext", "activetext", "buttonborder", "buttonface", "buttontext",
    "canvas", "canvastext", "field", "fieldtext", "graytext", "highlight", "highlighttext",
    "linktext", "mark", "marktext", "selecteditem", "selecteditemtext",
];

const CSS_NAMED_COLORS: [144][]const u8 = [
    "aliceblue", "antiquewhite", "aqua", "aquamarine", "azure", "beige", "bisque", "blanchedalmond", "blueviolet", "brown",
    "burlywood", "cadetblue", "chartreuse", "chocolate", "coral", "cornflowerblue", "cornsilk", "crimson", "cyan", "darkblue",
    "darkcyan", "darkgoldenrod", "darkgray", "darkgreen", "darkgrey", "darkkhaki", "darkmagenta", "darkolivegreen",
    "darkorange", "darkorchid", "darkred", "darksalmon", "darkseagreen", "darkslateblue", "darkslategray", "darkslategrey",
    "darkturquoise", "darkviolet", "deeppink", "deepskyblue", "dimgray", "dimgrey", "dodgerblue", "firebrick", "floralwhite",
    "forestgreen", "fuchsia", "gainsboro", "ghostwhite", "gold", "goldenrod", "gray", "green", "greenyellow", "grey", "honeydew",
    "hotpink", "indianred", "indigo", "ivory", "khaki", "lavender", "lavenderblush", "lawngreen", "lemonchiffon", "lightblue",
    "lightcoral", "lightcyan", "lightgoldenrodyellow", "lightgray", "lightgreen", "lightgrey", "lightpink", "lightsalmon",
    "lightseagreen", "lightskyblue", "lightslategray", "lightslategrey", "lightsteelblue", "lightyellow", "lime", "limegreen",
    "linen", "magenta", "maroon", "mediumaquamarine", "mediumblue", "mediumorchid", "mediumpurple", "mediumseagreen",
    "mediumslateblue", "mediumspringgreen", "mediumturquoise", "mediumvioletred", "midnightblue", "mintcream",
    "mistyrose", "moccasin", "navajowhite", "navy", "oldlace", "olive", "olivedrab", "orange", "orangered", "orchid", "palegoldenrod",
    "palegreen", "paleturquoise", "palevioletred", "papayawhip", "peachpuff", "peru", "pink", "plum", "powderblue", "purple",
    "rebeccapurple", "rosybrown", "royalblue", "saddlebrown", "salmon", "sandybrown", "seagreen", "seashell", "sienna", "silver",
    "skyblue", "slateblue", "slategray", "slategrey", "snow", "springgreen", "steelblue", "tan", "teal", "thistle", "tomato", "turquoise",
    "violet", "wheat", "whitesmoke", "yellow", "yellowgreen",
];

fn hexVal(c: u8): u8? {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return null;
}

fn simpleColorNumeric(ctx: *JSContext, tok: []const u8, kind: u8): JSValue {
    const t = trimAscii(tok);
    if (std.ascii.eqlIgnoreCase(t, "none")) {
        return makeStyleValueInstance(ctx, g_css_keyword_value_class_id, "none", null);
    }
    const lit = parseNumericLiteral(t) orelse return jsUndefined();
    if (std.mem.eql(u8, lit.unit, "percent")) {
        return makeUnitValueInstance(ctx, lit.val, "percent");
    }
    if (std.mem.eql(u8, lit.unit, "number")) {
        if (kind == 1) return makeUnitValueInstance(ctx, lit.val * 100.0, "percent"); // percent kind
        if (kind == 2) return makeUnitValueInstance(ctx, lit.val, "deg"); // angle kind
        return makeUnitValueInstance(ctx, lit.val, "number");
    }
    if (kind == 2 && (std.mem.eql(u8, lit.unit, "deg") || std.mem.eql(u8, lit.unit, "grad") || std.mem.eql(u8, lit.unit, "rad") || std.mem.eql(u8, lit.unit, "turn"))) {
        return makeUnitValueInstance(ctx, lit.val, lit.unit);
    }
    return jsUndefined();
}

@c fn qjs_css_color_value_parse(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return webidlThrowDOMException(ctx, "Invalid color", "SyntaxError");
    const raw = jsValToOwnedStr(ctx, unsafe { argv[0] }) orelse return jsException();
    defer freeStr(raw);
    const text = trimAscii(raw);
    if (text.len == 0) return webidlThrowDOMException(ctx, "Invalid color", "SyntaxError");

    let lbuf: [64]u8 = undefined;
    if (text.len <= lbuf.len) {
        const lower = toLowerBuf(text, &lbuf);
        if (std.mem.eql(u8, lower, "visitedtext")) return makeStyleValueInstance(ctx, g_css_keyword_value_class_id, lower, null);
        for (sc of CSS_SYSTEM_COLORS) {
            if (std.mem.eql(u8, sc, lower)) return makeStyleValueInstance(ctx, g_css_keyword_value_class_id, lower, null);
        }
        if (std.mem.eql(u8, lower, "black")) return makeRgbInstance(ctx, makeUnitValueInstance(ctx, 0.0, "number"), makeUnitValueInstance(ctx, 0.0, "number"), makeUnitValueInstance(ctx, 0.0, "number"), makeUnitValueInstance(ctx, 100.0, "percent"));
        if (std.mem.eql(u8, lower, "blue")) return makeRgbInstance(ctx, makeUnitValueInstance(ctx, 0.0, "number"), makeUnitValueInstance(ctx, 0.0, "number"), makeUnitValueInstance(ctx, 255.0, "number"), makeUnitValueInstance(ctx, 100.0, "percent"));
        if (std.mem.eql(u8, lower, "red")) return makeRgbInstance(ctx, makeUnitValueInstance(ctx, 255.0, "number"), makeUnitValueInstance(ctx, 0.0, "number"), makeUnitValueInstance(ctx, 0.0, "number"), makeUnitValueInstance(ctx, 100.0, "percent"));
        if (std.mem.eql(u8, lower, "white")) return makeRgbInstance(ctx, makeUnitValueInstance(ctx, 255.0, "number"), makeUnitValueInstance(ctx, 255.0, "number"), makeUnitValueInstance(ctx, 255.0, "number"), makeUnitValueInstance(ctx, 100.0, "percent"));
        if (std.mem.eql(u8, lower, "transparent")) return makeRgbInstance(ctx, makeUnitValueInstance(ctx, 0.0, "number"), makeUnitValueInstance(ctx, 0.0, "number"), makeUnitValueInstance(ctx, 0.0, "number"), makeUnitValueInstance(ctx, 0.0, "percent"));
        for (nc of CSS_NAMED_COLORS) {
            if (std.mem.eql(u8, nc, lower)) return makeStyleValueInstance(ctx, g_css_keyword_value_class_id, lower, null);
        }
    }

    if (text[0] == '#') {
        const hex = text[1..];
        if (hex.len == 3 || hex.len == 4 || hex.len == 6 || hex.len == 8) {
            let digits: [8]u8 = [0; 8];
            let i: usize = 0;
            while (i < hex.len) : (i += 1) {
                digits[i] = hexVal(hex[i]) orelse return webidlThrowDOMException(ctx, "Invalid color", "SyntaxError");
            }
            let r: f64 = 0.0;
            let g: f64 = 0.0;
            let b: f64 = 0.0;
            let a: f64 = 100.0;
            if (hex.len <= 4) {
                r = @floatFromInt(digits[0] * 17);
                g = @floatFromInt(digits[1] * 17);
                b = @floatFromInt(digits[2] * 17);
                if (hex.len == 4) a = @as(f64, @floatFromInt(digits[3] * 17)) / 255.0 * 100.0;
            } else {
                r = @floatFromInt(digits[0] * 16 + digits[1]);
                g = @floatFromInt(digits[2] * 16 + digits[3]);
                b = @floatFromInt(digits[4] * 16 + digits[5]);
                if (hex.len == 8) a = @as(f64, @floatFromInt(digits[6] * 16 + digits[7])) / 255.0 * 100.0;
            }
            return makeRgbInstance(ctx, makeUnitValueInstance(ctx, r, "number"), makeUnitValueInstance(ctx, g, "number"), makeUnitValueInstance(ctx, b, "number"), makeUnitValueInstance(ctx, a, "percent"));
        }
        return webidlThrowDOMException(ctx, "Invalid color", "SyntaxError");
    }

    const lp = std.mem.indexOfScalar(u8, text, '(') orelse return webidlThrowDOMException(ctx, "Invalid color", "SyntaxError");
    if (text[text.len - 1] != ')') return webidlThrowDOMException(ctx, "Invalid color", "SyntaxError");
    const fn_raw = text[0..lp];
    if (fn_raw.len == 0 || fn_raw.len > 16) return webidlThrowDOMException(ctx, "Invalid color", "SyntaxError");
    let fn_buf: [16]u8 = undefined;
    const fn_name = toLowerBuf(fn_raw, &fn_buf);
    const body = text[lp + 1 .. text.len - 1];

    // Split by '/'
    let left_part = body;
    let alpha_part: ([]const u8)? = null;
    if (slash_idx := std.mem.indexOfScalar(u8, body, '/')) {
        left_part = body[0..slash_idx];
        if (std.mem.indexOfScalar(u8, body[slash_idx + 1 ..], '/') != null) return webidlThrowDOMException(ctx, "Invalid color", "SyntaxError");
        alpha_part = trimAscii(body[slash_idx + 1 ..]);
    }

    let ch_tokens: [4][]const u8 = [""; 4];
    let ch_count: usize = 0;
    if (std.mem.indexOfScalar(u8, left_part, ',') != null) {
        let it = std.mem.splitScalar(u8, left_part, ',');
        while (tok := it.next()) {
            const tt = trimAscii(tok);
            if (tt.len == 0) continue;
            if (ch_count >= 4) return webidlThrowDOMException(ctx, "Invalid color", "SyntaxError");
            ch_tokens[ch_count] = tt;
            ch_count += 1;
        }
        if (alpha_part == null && ch_count == 4) {
            alpha_part = ch_tokens[3];
            ch_count = 3;
        }
    } else {
        let it = std.mem.tokenizeAny(u8, left_part, " \t\r\n");
        while (tok := it.next()) {
            if (ch_count >= 4) return webidlThrowDOMException(ctx, "Invalid color", "SyntaxError");
            ch_tokens[ch_count] = tok;
            ch_count += 1;
        }
    }

    if (ch_count != 3) return webidlThrowDOMException(ctx, "Invalid color", "SyntaxError");

    const alpha_val = if (ap := alpha_part) simpleColorNumeric(ctx, ap, 1) else makeUnitValueInstance(ctx, 100.0, "percent");
    if (jsIsUndefined(alpha_val) || jsIsException(alpha_val)) return webidlThrowDOMException(ctx, "Invalid color", "SyntaxError");

    // kinds: 0=number/rgb, 1=percent, 2=angle
    let k0: u8 = 0; let k1: u8 = 0; let k2: u8 = 0;
    if (std.mem.eql(u8, fn_name, "rgb") || std.mem.eql(u8, fn_name, "rgba")) { k0 = 0; k1 = 0; k2 = 0; }
    else if (std.mem.eql(u8, fn_name, "hsl") || std.mem.eql(u8, fn_name, "hsla")) { k0 = 2; k1 = 1; k2 = 1; }
    else if (std.mem.eql(u8, fn_name, "hwb")) { k0 = 2; k1 = 1; k2 = 1; }
    else if (std.mem.eql(u8, fn_name, "lab") || std.mem.eql(u8, fn_name, "oklab")) { k0 = 1; k1 = 0; k2 = 0; }
    else if (std.mem.eql(u8, fn_name, "lch") || std.mem.eql(u8, fn_name, "oklch")) { k0 = 1; k1 = 1; k2 = 2; }
    else { JS_FreeValue(ctx, alpha_val); return webidlThrowDOMException(ctx, "Invalid color", "SyntaxError"); }

    const c0 = simpleColorNumeric(ctx, ch_tokens[0], k0);
    const c1 = simpleColorNumeric(ctx, ch_tokens[1], k1);
    const c2 = simpleColorNumeric(ctx, ch_tokens[2], k2);
    if (jsIsUndefined(c0) || jsIsUndefined(c1) || jsIsUndefined(c2)) {
        JS_FreeValue(ctx, c0); JS_FreeValue(ctx, c1); JS_FreeValue(ctx, c2); JS_FreeValue(ctx, alpha_val);
        return webidlThrowDOMException(ctx, "Invalid color", "SyntaxError");
    }

    if (std.mem.eql(u8, fn_name, "rgb") || std.mem.eql(u8, fn_name, "rgba")) return makeRgbInstance(ctx, c0, c1, c2, alpha_val);
    if (std.mem.eql(u8, fn_name, "hsl") || std.mem.eql(u8, fn_name, "hsla")) return makeHslInstance(ctx, c0, c1, c2, alpha_val);
    if (std.mem.eql(u8, fn_name, "hwb")) return makeHwbInstance(ctx, c0, c1, c2, alpha_val);
    if (std.mem.eql(u8, fn_name, "lab")) return makeLabInstance(ctx, g_css_lab_class_id, false, c0, c1, c2, alpha_val);
    if (std.mem.eql(u8, fn_name, "oklab")) return makeLabInstance(ctx, g_css_oklab_class_id, true, c0, c1, c2, alpha_val);
    if (std.mem.eql(u8, fn_name, "lch")) return makeLchInstance(ctx, g_css_lch_class_id, false, c0, c1, c2, alpha_val);
    return makeLchInstance(ctx, g_css_oklch_class_id, true, c0, c1, c2, alpha_val);
}

// ==================== CSSVariableReferenceValue & CSSUnparsedValue ====================

struct CssVarRefData {
    variable: []u8;
    fallback: JSValue;
}

struct CssUnparsedData {
    items: []JSValue;
    associated_property: []u8;
    has_assoc: bool;
}

@c fn qjs_var_ref_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_css_var_ref_class_id)) {
        const d = unsafe { @as(*CssVarRefData, @ptrCast(ptr)) };
        freeStr(d.variable);
        JS_FreeValueRT(rt, d.fallback);
        std.heap.c_allocator.destroy(d);
    }
}
@c fn qjs_var_ref_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_css_var_ref_class_id)) {
        const d = unsafe { @as(*CssVarRefData, @ptrCast(ptr)) };
        JS_MarkValue(rt, d.fallback, mark_func);
    }
}

@c fn qjs_unparsed_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_css_unparsed_value_class_id)) {
        const d = unsafe { @as(*CssUnparsedData, @ptrCast(ptr)) };
        for (it of d.items) JS_FreeValueRT(rt, it);
        if (d.items.len > 0) std.heap.c_allocator.free(d.items);
        freeStr(d.associated_property);
        std.heap.c_allocator.destroy(d);
    }
}
@c fn qjs_unparsed_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_css_unparsed_value_class_id)) {
        const d = unsafe { @as(*CssUnparsedData, @ptrCast(ptr)) };
        for (it of d.items) JS_MarkValue(rt, it, mark_func);
    }
}

fn isValidCustomPropName(s: []const u8): bool {
    if (s.len < 3 || s[0] != '-' || s[1] != '-') return false;
    for (c of s) {
        if (std.ascii.isWhitespace(c)) return false;
    }
    return true;
}

@c fn qjs_css_var_ref_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) return webidlThrowTypeError(ctx, "Illegal constructor");
    if (argc < 1) return webidlThrowTypeError(ctx, "Invalid custom property name");
    const name = jsValToOwnedStr(ctx, unsafe { argv[0] }) orelse return jsException();
    if (!isValidCustomPropName(name)) {
        freeStr(name);
        return webidlThrowTypeError(ctx, "Invalid custom property name");
    }
    let fb = jsNull();
    if (argc >= 2 && !jsIsUndefined(unsafe { argv[1] }) && !jsIsNull(unsafe { argv[1] })) {
        const fb_arg = unsafe { argv[1] };
        if (JS_GetOpaque(fb_arg, g_css_unparsed_value_class_id) == null) {
            freeStr(name);
            return webidlThrowTypeError(ctx, "Fallback must be a CSSUnparsedValue");
        }
        fb = JS_DupValue(ctx, fb_arg);
    }
    const alloc = std.heap.c_allocator;
    let d = alloc.create(CssVarRefData) catch {
        freeStr(name); JS_FreeValue(ctx, fb); return jsException();
    };
    d.* = CssVarRefData { variable: name, fallback: fb };
    const obj = JS_NewObjectClass(ctx, g_css_var_ref_class_id);
    if (jsIsException(obj)) {
        freeStr(name); JS_FreeValue(ctx, fb); alloc.destroy(d); return obj;
    }
    * = JS_SetOpaque(obj, d);
    return obj;
}

@c fn qjs_css_var_ref_get_var(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const d = unsafe { @as(*CssVarRefData, @ptrCast(JS_GetOpaque(this_val, g_css_var_ref_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) };
    return jsNewString(ctx, d.variable);
}
@c fn qjs_css_var_ref_set_var(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const d = unsafe { @as(*CssVarRefData, @ptrCast(JS_GetOpaque(this_val, g_css_var_ref_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) };
    if (argc < 1) return webidlThrowTypeError(ctx, "Invalid custom property name");
    const name = jsValToOwnedStr(ctx, unsafe { argv[0] }) orelse return jsException();
    if (!isValidCustomPropName(name)) {
        freeStr(name);
        return webidlThrowTypeError(ctx, "Invalid custom property name");
    }
    freeStr(d.variable);
    d.variable = name;
    return jsUndefined();
}
@c fn qjs_css_var_ref_get_fallback(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const d = unsafe { @as(*CssVarRefData, @ptrCast(JS_GetOpaque(this_val, g_css_var_ref_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) };
    return JS_DupValue(ctx, d.fallback);
}
@c fn qjs_css_var_ref_to_string(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const d = unsafe { @as(*CssVarRefData, @ptrCast(JS_GetOpaque(this_val, g_css_var_ref_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) };
    const alloc = std.heap.c_allocator;
    let out = std.ArrayListUnmanaged(u8).empty;
    defer out.deinit(alloc);
    out.appendSlice(alloc, "var(") catch return jsException();
    out.appendSlice(alloc, d.variable) catch return jsException();
    if (!jsIsNull(d.fallback)) {
        const fs = callToString(ctx, d.fallback) orelse return jsException();
        defer freeStr(fs);
        out.appendSlice(alloc, ", ") catch return jsException();
        out.appendSlice(alloc, fs) catch return jsException();
    }
    out.appendSlice(alloc, ")") catch return jsException();
    return jsNewString(ctx, out.items);
}

fn makeUnparsedInstance(ctx: *JSContext, items: []const JSValue): JSValue {
    const alloc = std.heap.c_allocator;
    let d = alloc.create(CssUnparsedData) catch return jsException();
    let arr: []JSValue = undefined;
    if (items.len == 0) {
        let empty: [0]JSValue = [];
        arr = empty[0..0];
    } else {
        arr = alloc.alloc(JSValue, items.len) catch {
            alloc.destroy(d);
            return jsException();
        };
        let i: usize = 0;
        while (i < items.len) : (i += 1) arr[i] = JS_DupValue(ctx, items[i]);
    }
    d.* = CssUnparsedData { items: arr, associated_property: dupStr(""), has_assoc: false };
    const obj = JS_NewObjectClass(ctx, g_css_unparsed_value_class_id);
    if (jsIsException(obj)) {
        for (it of arr) JS_FreeValue(ctx, it);
        if (arr.len > 0) alloc.free(arr);
        freeStr(d.associated_property);
        alloc.destroy(d);
        return obj;
    }
    * = JS_SetOpaque(obj, d);
    let i: u32 = 0;
    while (i < items.len) : (i += 1) {
        * = defineIndexProp(ctx, obj, i, JS_DupValue(ctx, items[i]), JS_PROP_C_W_E);
    }
    return obj;
}

@c fn qjs_css_unparsed_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) return webidlThrowTypeError(ctx, "Illegal constructor");
    if (argc < 1) return webidlThrowTypeError(ctx, "CSSUnparsedValue requires members");
    const arg = unsafe { argv[0] };
    const len_v = unsafe { JS_GetPropertyStr(ctx, arg, "length") };
    defer JS_FreeValue(ctx, len_v);
    let len_i: i32 = -1;
    * = JS_ToInt32(ctx, &len_i, len_v);
    if (len_i < 0) return webidlThrowTypeError(ctx, "CSSUnparsedValue requires sequence");
    const alloc = std.heap.c_allocator;
    let list = std.ArrayListUnmanaged(JSValue).empty;
    defer {
        for (it of list.items) JS_FreeValue(ctx, it);
        list.deinit(alloc);
    }
    let i: u32 = 0;
    while (i < @as(u32, @intCast(len_i))) : (i += 1) {
        const el = JS_GetPropertyUint32(ctx, arg, i);
        if (el.tag != JS_TAG_STRING && JS_GetOpaque(el, g_css_var_ref_class_id) == null) {
            JS_FreeValue(ctx, el);
            return webidlThrowTypeError(ctx, "Invalid CSSUnparsedValue member");
        }
        list.append(alloc, el) catch return jsException();
    }
    return makeUnparsedInstance(ctx, list.items);
}

@c fn qjs_css_unparsed_get_length(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const d = unsafe { @as(*CssUnparsedData, @ptrCast(JS_GetOpaque(this_val, g_css_unparsed_value_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) };
    return jsInt(@intCast(d.items.len));
}

@c fn qjs_css_unparsed_to_string(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const d = unsafe { @as(*CssUnparsedData, @ptrCast(JS_GetOpaque(this_val, g_css_unparsed_value_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) };
    const alloc = std.heap.c_allocator;
    let out = std.ArrayListUnmanaged(u8).empty;
    defer out.deinit(alloc);
    for (it of d.items) {
        const s = callToString(ctx, it) orelse return jsException();
        defer freeStr(s);
        out.appendSlice(alloc, s) catch return jsException();
    }
    return jsNewString(ctx, out.items);
}

// ==================== CSSTransformComponent & Subclasses ====================

struct CssTransformBaseData {
    is2D: bool;
}

struct CssTranslateData {
    is2D: bool;
    x: JSValue;
    y: JSValue;
    z: JSValue;
}

struct CssRotateData {
    is2D: bool;
    x: JSValue;
    y: JSValue;
    z: JSValue;
    angle: JSValue;
}

struct CssScaleData {
    is2D: bool;
    x: JSValue;
    y: JSValue;
    z: JSValue;
}

struct CssSkewData {
    ax: JSValue;
    ay: JSValue;
}

struct CssSkew1Data {
    a: JSValue;
}

struct CssPerspectiveData {
    length: JSValue;
}

struct CssMatrixCompData {
    is2D: bool;
    matrix: JSValue;
}

struct CssTransformValueData {
    items: []JSValue;
    associated_property: []u8;
    has_assoc: bool;
}

@c fn qjs_transform_base_finalizer(rt: *JSRuntime, val: JSValue) {
    * = rt;
    if (ptr := JS_GetOpaque(val, g_css_transform_comp_class_id)) {
        std.heap.c_allocator.destroy(unsafe { @as(*CssTransformBaseData, @ptrCast(ptr)) });
    }
}

@c fn qjs_translate_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_css_translate_class_id)) {
        const d = unsafe { @as(*CssTranslateData, @ptrCast(ptr)) };
        JS_FreeValueRT(rt, d.x); JS_FreeValueRT(rt, d.y); JS_FreeValueRT(rt, d.z);
        std.heap.c_allocator.destroy(d);
    }
}
@c fn qjs_translate_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_css_translate_class_id)) {
        const d = unsafe { @as(*CssTranslateData, @ptrCast(ptr)) };
        JS_MarkValue(rt, d.x, mark_func); JS_MarkValue(rt, d.y, mark_func); JS_MarkValue(rt, d.z, mark_func);
    }
}

@c fn qjs_rotate_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_css_rotate_class_id)) {
        const d = unsafe { @as(*CssRotateData, @ptrCast(ptr)) };
        JS_FreeValueRT(rt, d.x); JS_FreeValueRT(rt, d.y); JS_FreeValueRT(rt, d.z); JS_FreeValueRT(rt, d.angle);
        std.heap.c_allocator.destroy(d);
    }
}
@c fn qjs_rotate_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_css_rotate_class_id)) {
        const d = unsafe { @as(*CssRotateData, @ptrCast(ptr)) };
        JS_MarkValue(rt, d.x, mark_func); JS_MarkValue(rt, d.y, mark_func);
        JS_MarkValue(rt, d.z, mark_func); JS_MarkValue(rt, d.angle, mark_func);
    }
}

@c fn qjs_scale_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_css_scale_class_id)) {
        const d = unsafe { @as(*CssScaleData, @ptrCast(ptr)) };
        JS_FreeValueRT(rt, d.x); JS_FreeValueRT(rt, d.y); JS_FreeValueRT(rt, d.z);
        std.heap.c_allocator.destroy(d);
    }
}
@c fn qjs_scale_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_css_scale_class_id)) {
        const d = unsafe { @as(*CssScaleData, @ptrCast(ptr)) };
        JS_MarkValue(rt, d.x, mark_func); JS_MarkValue(rt, d.y, mark_func); JS_MarkValue(rt, d.z, mark_func);
    }
}

@c fn qjs_skew_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_css_skew_class_id)) {
        const d = unsafe { @as(*CssSkewData, @ptrCast(ptr)) };
        JS_FreeValueRT(rt, d.ax); JS_FreeValueRT(rt, d.ay);
        std.heap.c_allocator.destroy(d);
    }
}
@c fn qjs_skew_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_css_skew_class_id)) {
        const d = unsafe { @as(*CssSkewData, @ptrCast(ptr)) };
        JS_MarkValue(rt, d.ax, mark_func); JS_MarkValue(rt, d.ay, mark_func);
    }
}

@c fn qjs_skew1_finalizer(rt: *JSRuntime, val: JSValue) {
    let ptr: *!? = JS_GetOpaque(val, g_css_skew_x_class_id);
    if (ptr == null) ptr = JS_GetOpaque(val, g_css_skew_y_class_id);
    if (ptr != null) {
        const d = unsafe { @as(*CssSkew1Data, @ptrCast(ptr.?)) };
        JS_FreeValueRT(rt, d.a);
        std.heap.c_allocator.destroy(d);
    }
}
@c fn qjs_skew1_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    let ptr: *!? = JS_GetOpaque(val, g_css_skew_x_class_id);
    if (ptr == null) ptr = JS_GetOpaque(val, g_css_skew_y_class_id);
    if (ptr != null) {
        const d = unsafe { @as(*CssSkew1Data, @ptrCast(ptr.?)) };
        JS_MarkValue(rt, d.a, mark_func);
    }
}

@c fn qjs_perspective_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_css_perspective_class_id)) {
        const d = unsafe { @as(*CssPerspectiveData, @ptrCast(ptr)) };
        JS_FreeValueRT(rt, d.length);
        std.heap.c_allocator.destroy(d);
    }
}
@c fn qjs_perspective_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_css_perspective_class_id)) {
        const d = unsafe { @as(*CssPerspectiveData, @ptrCast(ptr)) };
        JS_MarkValue(rt, d.length, mark_func);
    }
}

@c fn qjs_matrix_comp_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_css_matrix_comp_class_id)) {
        const d = unsafe { @as(*CssMatrixCompData, @ptrCast(ptr)) };
        JS_FreeValueRT(rt, d.matrix);
        std.heap.c_allocator.destroy(d);
    }
}
@c fn qjs_matrix_comp_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_css_matrix_comp_class_id)) {
        const d = unsafe { @as(*CssMatrixCompData, @ptrCast(ptr)) };
        JS_MarkValue(rt, d.matrix, mark_func);
    }
}

@c fn qjs_transform_value_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_css_transform_value_class_id)) {
        const d = unsafe { @as(*CssTransformValueData, @ptrCast(ptr)) };
        for (it of d.items) JS_FreeValueRT(rt, it);
        if (d.items.len > 0) std.heap.c_allocator.free(d.items);
        freeStr(d.associated_property);
        std.heap.c_allocator.destroy(d);
    }
}
@c fn qjs_transform_value_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_css_transform_value_class_id)) {
        const d = unsafe { @as(*CssTransformValueData, @ptrCast(ptr)) };
        for (it of d.items) JS_MarkValue(rt, it, mark_func);
    }
}

// Validation helpers for transform components

fn asNumberish(ctx: *JSContext, val: JSValue): JSValue {
    if (isNumberTag(val)) {
        let f: f64 = 0.0;
        * = JS_ToFloat64(ctx, &f, val);
        if (!std.math.isFinite(f)) return webidlThrowTypeError(ctx, "Value must be finite");
        return makeUnitValueInstance(ctx, f, "number");
    }
    if (isNumericValueObj(val)) {
        if (nt := computeNumericType(val)) {
            if (numTypeEq(nt, emptyNumericType())) return JS_DupValue(ctx, val);
        }
    }
    return webidlThrowTypeError(ctx, "Value must be a number");
}

fn asAngle(ctx: *JSContext, val: JSValue): JSValue {
    if (isNumericValueObj(val)) {
        if (nt := computeNumericType(val)) {
            if (numTypeEq(nt, numericTypeForUnit("deg"))) return JS_DupValue(ctx, val);
        }
    }
    return webidlThrowTypeError(ctx, "Value must be an angle");
}

fn asLength(ctx: *JSContext, val: JSValue): JSValue {
    if (isNumericValueObj(val)) {
        if (nt := computeNumericType(val)) {
            if (numTypeEq(nt, numericTypeForUnit("px"))) return JS_DupValue(ctx, val);
        }
    }
    return webidlThrowTypeError(ctx, "Value must be a length");
}

fn asLengthPercentage(ctx: *JSContext, val: JSValue): JSValue {
    if (isNumericValueObj(val)) {
        if (nt := computeNumericType(val)) {
            let lp_hint = emptyNumericType();
            lp_hint.length = 1;
            lp_hint.percent_hint = 0;
            if (numTypeEq(nt, numericTypeForUnit("px")) || numTypeEq(nt, numericTypeForUnit("percent")) || numTypeEq(nt, lp_hint)) {
                return JS_DupValue(ctx, val);
            }
        }
    }
    return webidlThrowTypeError(ctx, "Value must be a length or percentage");
}

fn numericInUnit(ctx: *JSContext, val: JSValue, unit: []const u8): f64? {
    const info = lookupUnit(unit) orelse return null;
    const ev = evaluateNumericVal(val) orelse {
        * = webidlThrowTypeError(ctx, "Incompatible units");
        return null;
    };
    const target_nt = numericTypeForUnit(info.name);
    if (!numTypeEq(ev.nt, target_nt) || ev.atom_exp != 0) {
        * = webidlThrowTypeError(ctx, "Incompatible units");
        return null;
    }
    return ev.value / info.factor;
}

struct TransformTerm {
    str: []u8;
    unit: []const u8;
    is_invert: bool;
}

fn transformTermUnitKey(val: JSValue): []const u8 {
    if (ptr := JS_GetOpaque(val, g_css_unit_value_class_id)) {
        const d = unsafe { @as(*CssUnitValueData, @ptrCast(ptr)) };
        const cu = canonicalUnitName(d.unit);
        if (std.mem.eql(u8, cu, "number")) return "";
        if (std.mem.eql(u8, cu, "percent")) return "%";
        return cu;
    }
    return "~";
}

fn serializeTransformNumeric(ctx: *JSContext, val: JSValue): ([]u8)? {
    if (ptr := JS_GetOpaque(val, g_css_unit_value_class_id)) {
        const d = unsafe { @as(*CssUnitValueData, @ptrCast(ptr)) };
        const cu = canonicalUnitName(d.unit);
        const info = lookupUnit(d.unit) orelse return callToString(ctx, val);
        const cinfo = lookupUnit(cu) orelse return callToString(ctx, val);
        const conv = if (std.mem.eql(u8, cu, d.unit) || !info.has_factor || !cinfo.has_factor) d.value else (d.value * info.factor / cinfo.factor);
        let nb: [64]u8 = undefined;
        const nstr = formatJsNumber(conv, &nb);
        const suffix: []const u8 = if (std.mem.eql(u8, cu, "number")) "" else if (std.mem.eql(u8, cu, "percent")) "%" else cu;
        const alloc = std.heap.c_allocator;
        let out = std.ArrayListUnmanaged(u8).empty;
        out.appendSlice(alloc, nstr) catch return null;
        out.appendSlice(alloc, suffix) catch return null;
        return out.toOwnedSlice(alloc) catch null;
    }
    const is_sum = JS_GetOpaque(val, g_css_math_sum_class_id) != null;
    const is_prod = JS_GetOpaque(val, g_css_math_product_class_id) != null;
    if (is_sum || is_prod) {
        const ptr = if (is_sum) JS_GetOpaque(val, g_css_math_sum_class_id).? else JS_GetOpaque(val, g_css_math_product_class_id).?;
        const d = unsafe { @as(*CssMathVariadicData, @ptrCast(ptr)) };
        if (arr_ptr := JS_GetOpaque(d.values_obj, g_css_numeric_array_class_id)) {
            const arr = unsafe { @as(*CssNumericArrayData, @ptrCast(arr_ptr)) };
            const alloc = std.heap.c_allocator;
            let terms = std.ArrayListUnmanaged(TransformTerm).empty;
            defer {
                for (t of terms.items) freeStr(t.str);
                terms.deinit(alloc);
            }
            for (item of arr.items) {
                let is_inv = false;
                let s: []u8 = undefined;
                if (is_prod) {
                    if (inv_ptr := JS_GetOpaque(item, g_css_math_invert_class_id)) {
                        const inv_d = unsafe { @as(*CssMathUnaryData, @ptrCast(inv_ptr)) };
                        s = serializeTransformNumeric(ctx, inv_d.value_obj) orelse return null;
                        is_inv = true;
                    } else {
                        s = serializeTransformNumeric(ctx, item) orelse return null;
                    }
                } else {
                    s = serializeTransformNumeric(ctx, item) orelse return null;
                }
                const uk = transformTermUnitKey(item);
                terms.append(alloc, TransformTerm{ str: s, unit: uk, is_invert: is_inv }) catch {
                    freeStr(s);
                    return null;
                };
            }
            // Stable insertion sort by canonical unit key ("" < "em" < "px" < "~")
            let i: usize = 1;
            while (i < terms.items.len) : (i += 1) {
                const key = terms.items[i];
                let j: usize = i;
                while (j > 0 && std.mem.order(u8, terms.items[j - 1].unit, key.unit) == .gt) : (j -= 1) {
                    terms.items[j] = terms.items[j - 1];
                }
                terms.items[j] = key;
            }
            let out = std.ArrayListUnmanaged(u8).empty;
            defer out.deinit(alloc);
            out.appendSlice(alloc, "calc(") catch return null;
            const sep: []const u8 = if (is_sum) " + " else " * ";
            let k: usize = 0;
            while (k < terms.items.len) : (k += 1) {
                if (is_prod && terms.items[k].is_invert) {
                    if (k == 0) {
                        out.appendSlice(alloc, "1 / ") catch return null;
                    } else {
                        out.appendSlice(alloc, " / ") catch return null;
                    }
                    out.appendSlice(alloc, terms.items[k].str) catch return null;
                } else {
                    if (k > 0) out.appendSlice(alloc, sep) catch return null;
                    out.appendSlice(alloc, terms.items[k].str) catch return null;
                }
            }
            out.appendSlice(alloc, ")") catch return null;
            return out.toOwnedSlice(alloc) catch null;
        }
    }
    return callToString(ctx, val);
}

// CSSTransformComponent base
@c fn qjs_transform_comp_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (jsIsUndefined(new_target)) return webidlThrowTypeError(ctx, "Illegal constructor");
    const alloc = std.heap.c_allocator;
    let d = alloc.create(CssTransformBaseData) catch return jsException();
    d.* = CssTransformBaseData { is2D: true };
    const obj = JS_NewObjectClass(ctx, g_css_transform_comp_class_id);
    if (jsIsException(obj)) { alloc.destroy(d); return obj; }
    * = JS_SetOpaque(obj, d);
    return obj;
}

@c fn qjs_transform_comp_get_is2d(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (ptr := JS_GetOpaque(this_val, g_css_translate_class_id)) return jsBool(unsafe { @as(*CssTranslateData, @ptrCast(ptr)) }.is2D);
    if (ptr := JS_GetOpaque(this_val, g_css_rotate_class_id)) return jsBool(unsafe { @as(*CssRotateData, @ptrCast(ptr)) }.is2D);
    if (ptr := JS_GetOpaque(this_val, g_css_scale_class_id)) return jsBool(unsafe { @as(*CssScaleData, @ptrCast(ptr)) }.is2D);
    if (JS_GetOpaque(this_val, g_css_skew_class_id) != null) return jsBool(true);
    if (JS_GetOpaque(this_val, g_css_skew_x_class_id) != null) return jsBool(true);
    if (JS_GetOpaque(this_val, g_css_skew_y_class_id) != null) return jsBool(true);
    if (JS_GetOpaque(this_val, g_css_perspective_class_id) != null) return jsBool(false);
    if (ptr := JS_GetOpaque(this_val, g_css_matrix_comp_class_id)) return jsBool(unsafe { @as(*CssMatrixCompData, @ptrCast(ptr)) }.is2D);
    if (ptr := JS_GetOpaque(this_val, g_css_transform_comp_class_id)) return jsBool(unsafe { @as(*CssTransformBaseData, @ptrCast(ptr)) }.is2D);
    return webidlThrowTypeError(ctx, "Illegal invocation");
}

@c fn qjs_transform_comp_set_is2d(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const b = if (argc >= 1) jsToBool(ctx, unsafe { argv[0] }) else false;
    if (ptr := JS_GetOpaque(this_val, g_css_translate_class_id)) { const d = unsafe { @as(*CssTranslateData, @ptrCast(ptr)) }; d.is2D = b; return jsUndefined(); }
    if (ptr := JS_GetOpaque(this_val, g_css_rotate_class_id)) { const d = unsafe { @as(*CssRotateData, @ptrCast(ptr)) }; d.is2D = b; return jsUndefined(); }
    if (ptr := JS_GetOpaque(this_val, g_css_scale_class_id)) { const d = unsafe { @as(*CssScaleData, @ptrCast(ptr)) }; d.is2D = b; return jsUndefined(); }
    if (JS_GetOpaque(this_val, g_css_skew_class_id) != null) return jsUndefined();
    if (JS_GetOpaque(this_val, g_css_skew_x_class_id) != null) return jsUndefined();
    if (JS_GetOpaque(this_val, g_css_skew_y_class_id) != null) return jsUndefined();
    if (JS_GetOpaque(this_val, g_css_perspective_class_id) != null) return jsUndefined();
    if (ptr := JS_GetOpaque(this_val, g_css_matrix_comp_class_id)) { const d = unsafe { @as(*CssMatrixCompData, @ptrCast(ptr)) }; d.is2D = b; return jsUndefined(); }
    if (ptr := JS_GetOpaque(this_val, g_css_transform_comp_class_id)) { const d = unsafe { @as(*CssTransformBaseData, @ptrCast(ptr)) }; d.is2D = b; return jsUndefined(); }
    return webidlThrowTypeError(ctx, "Illegal invocation");
}

@c fn qjs_transform_comp_to_matrix(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val; * = argc; * = argv;
    return makeMatrixInstance(ctx, g_dommatrix_class_id, identity4x4(), true);
}

@c fn qjs_transform_comp_to_string(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const to_m = unsafe { JS_GetPropertyStr(ctx, this_val, "toMatrix") };
    defer JS_FreeValue(ctx, to_m);
    let dummy: [1]JSValue = [jsUndefined()];
    const m = unsafe { JS_Call(ctx, to_m, this_val, 0, @ptrCast(&dummy[0])) };
    if (jsIsException(m)) return m;
    defer JS_FreeValue(ctx, m);
    const s = callToString(ctx, m) orelse return jsException();
    defer freeStr(s);
    return jsNewString(ctx, s);
}

// CSSTranslate
@c fn qjs_translate_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) return webidlThrowTypeError(ctx, "Illegal constructor");
    if (argc < 2) return webidlThrowTypeError(ctx, "CSSTranslate requires x and y");
    const x = asLengthPercentage(ctx, unsafe { argv[0] });
    if (jsIsException(x)) return x;
    const y = asLengthPercentage(ctx, unsafe { argv[1] });
    if (jsIsException(y)) { JS_FreeValue(ctx, x); return y; }
    let z = jsUndefined();
    if (argc >= 3) {
        z = asLength(ctx, unsafe { argv[2] });
        if (jsIsException(z)) { JS_FreeValue(ctx, x); JS_FreeValue(ctx, y); return z; }
    } else {
        z = makeUnitValueInstance(ctx, 0.0, "px");
        if (jsIsException(z)) { JS_FreeValue(ctx, x); JS_FreeValue(ctx, y); return z; }
    }
    const alloc = std.heap.c_allocator;
    let d = alloc.create(CssTranslateData) catch {
        JS_FreeValue(ctx, x); JS_FreeValue(ctx, y); JS_FreeValue(ctx, z); return jsException();
    };
    d.* = CssTranslateData { is2D: argc < 3, x: x, y: y, z: z };
    const obj = JS_NewObjectClass(ctx, g_css_translate_class_id);
    if (jsIsException(obj)) {
        JS_FreeValue(ctx, x); JS_FreeValue(ctx, y); JS_FreeValue(ctx, z); alloc.destroy(d); return obj;
    }
    * = JS_SetOpaque(obj, d);
    return obj;
}

@c fn qjs_translate_get_x(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; const d = unsafe { @as(*CssTranslateData, @ptrCast(JS_GetOpaque(this_val, g_css_translate_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) }; return JS_DupValue(ctx, d.x); }
@c fn qjs_translate_get_y(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; const d = unsafe { @as(*CssTranslateData, @ptrCast(JS_GetOpaque(this_val, g_css_translate_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) }; return JS_DupValue(ctx, d.y); }
@c fn qjs_translate_get_z(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; const d = unsafe { @as(*CssTranslateData, @ptrCast(JS_GetOpaque(this_val, g_css_translate_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) }; return JS_DupValue(ctx, d.z); }

@c fn qjs_translate_set_x(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const d = unsafe { @as(*CssTranslateData, @ptrCast(JS_GetOpaque(this_val, g_css_translate_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) };
    const v = asLengthPercentage(ctx, if (argc >= 1) unsafe { argv[0] } else jsUndefined());
    if (jsIsException(v)) return v;
    JS_FreeValue(ctx, d.x); d.x = v; return jsUndefined();
}
@c fn qjs_translate_set_y(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const d = unsafe { @as(*CssTranslateData, @ptrCast(JS_GetOpaque(this_val, g_css_translate_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) };
    const v = asLengthPercentage(ctx, if (argc >= 1) unsafe { argv[0] } else jsUndefined());
    if (jsIsException(v)) return v;
    JS_FreeValue(ctx, d.y); d.y = v; return jsUndefined();
}
@c fn qjs_translate_set_z(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const d = unsafe { @as(*CssTranslateData, @ptrCast(JS_GetOpaque(this_val, g_css_translate_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) };
    const v = asLength(ctx, if (argc >= 1) unsafe { argv[0] } else jsUndefined());
    if (jsIsException(v)) return v;
    JS_FreeValue(ctx, d.z); d.z = v; return jsUndefined();
}

@c fn qjs_translate_to_matrix(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const d = unsafe { @as(*CssTranslateData, @ptrCast(JS_GetOpaque(this_val, g_css_translate_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) };
    const tx = numericInUnit(ctx, d.x, "px") orelse return jsException();
    const ty = numericInUnit(ctx, d.y, "px") orelse return jsException();
    const tz = if (d.is2D) 0.0 else (numericInUnit(ctx, d.z, "px") orelse return jsException());
    const m = matComputeTranslate(DomMatrixData { values: identity4x4(), is2D: true }, tx, ty, tz);
    return makeMatrixInstance(ctx, g_dommatrix_class_id, m.values, m.is2D);
}

@c fn qjs_translate_to_string(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const d = unsafe { @as(*CssTranslateData, @ptrCast(JS_GetOpaque(this_val, g_css_translate_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) };
    const sx = serializeTransformNumeric(ctx, d.x) orelse return jsException();
    defer freeStr(sx);
    const sy = serializeTransformNumeric(ctx, d.y) orelse return jsException();
    defer freeStr(sy);
    const alloc = std.heap.c_allocator;
    let out = std.ArrayListUnmanaged(u8).empty;
    defer out.deinit(alloc);
    if (d.is2D) {
        out.appendSlice(alloc, "translate(") catch return jsException();
        out.appendSlice(alloc, sx) catch return jsException();
        out.appendSlice(alloc, ", ") catch return jsException();
        out.appendSlice(alloc, sy) catch return jsException();
        out.appendSlice(alloc, ")") catch return jsException();
    } else {
        const sz = serializeTransformNumeric(ctx, d.z) orelse return jsException();
        defer freeStr(sz);
        out.appendSlice(alloc, "translate3d(") catch return jsException();
        out.appendSlice(alloc, sx) catch return jsException();
        out.appendSlice(alloc, ", ") catch return jsException();
        out.appendSlice(alloc, sy) catch return jsException();
        out.appendSlice(alloc, ", ") catch return jsException();
        out.appendSlice(alloc, sz) catch return jsException();
        out.appendSlice(alloc, ")") catch return jsException();
    }
    return jsNewString(ctx, out.items);
}

// CSSRotate
@c fn qjs_rotate_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) return webidlThrowTypeError(ctx, "Illegal constructor");
    if (argc == 1) {
        const angle = asAngle(ctx, unsafe { argv[0] });
        if (jsIsException(angle)) return angle;
        const x = makeUnitValueInstance(ctx, 0.0, "number");
        const y = makeUnitValueInstance(ctx, 0.0, "number");
        const z = makeUnitValueInstance(ctx, 1.0, "number");
        const alloc = std.heap.c_allocator;
        let d = alloc.create(CssRotateData) catch return jsException();
        d.* = CssRotateData { is2D: true, x: x, y: y, z: z, angle: angle };
        const obj = JS_NewObjectClass(ctx, g_css_rotate_class_id);
        if (jsIsException(obj)) {
            JS_FreeValue(ctx, x); JS_FreeValue(ctx, y); JS_FreeValue(ctx, z); JS_FreeValue(ctx, angle);
            alloc.destroy(d); return obj;
        }
        * = JS_SetOpaque(obj, d);
        return obj;
    }
    if (argc < 4) return webidlThrowTypeError(ctx, "CSSRotate requires 1 or 4 arguments");
    const x = asNumberish(ctx, unsafe { argv[0] }); if (jsIsException(x)) return x;
    const y = asNumberish(ctx, unsafe { argv[1] }); if (jsIsException(y)) { JS_FreeValue(ctx, x); return y; }
    const z = asNumberish(ctx, unsafe { argv[2] }); if (jsIsException(z)) { JS_FreeValue(ctx, x); JS_FreeValue(ctx, y); return z; }
    const angle = asAngle(ctx, unsafe { argv[3] }); if (jsIsException(angle)) { JS_FreeValue(ctx, x); JS_FreeValue(ctx, y); JS_FreeValue(ctx, z); return angle; }
    const alloc = std.heap.c_allocator;
    let d = alloc.create(CssRotateData) catch return jsException();
    d.* = CssRotateData { is2D: false, x: x, y: y, z: z, angle: angle };
    const obj = JS_NewObjectClass(ctx, g_css_rotate_class_id);
    if (jsIsException(obj)) {
        JS_FreeValue(ctx, x); JS_FreeValue(ctx, y); JS_FreeValue(ctx, z); JS_FreeValue(ctx, angle);
        alloc.destroy(d); return obj;
    }
    * = JS_SetOpaque(obj, d);
    return obj;
}

@c fn qjs_rotate_get_x(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; const d = unsafe { @as(*CssRotateData, @ptrCast(JS_GetOpaque(this_val, g_css_rotate_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) }; return JS_DupValue(ctx, d.x); }
@c fn qjs_rotate_get_y(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; const d = unsafe { @as(*CssRotateData, @ptrCast(JS_GetOpaque(this_val, g_css_rotate_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) }; return JS_DupValue(ctx, d.y); }
@c fn qjs_rotate_get_z(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; const d = unsafe { @as(*CssRotateData, @ptrCast(JS_GetOpaque(this_val, g_css_rotate_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) }; return JS_DupValue(ctx, d.z); }
@c fn qjs_rotate_get_angle(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; const d = unsafe { @as(*CssRotateData, @ptrCast(JS_GetOpaque(this_val, g_css_rotate_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) }; return JS_DupValue(ctx, d.angle); }

@c fn qjs_rotate_set_x(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const d = unsafe { @as(*CssRotateData, @ptrCast(JS_GetOpaque(this_val, g_css_rotate_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) };
    const v = asNumberish(ctx, if (argc >= 1) unsafe { argv[0] } else jsUndefined());
    if (jsIsException(v)) return v;
    JS_FreeValue(ctx, d.x); d.x = v; return jsUndefined();
}
@c fn qjs_rotate_set_y(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const d = unsafe { @as(*CssRotateData, @ptrCast(JS_GetOpaque(this_val, g_css_rotate_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) };
    const v = asNumberish(ctx, if (argc >= 1) unsafe { argv[0] } else jsUndefined());
    if (jsIsException(v)) return v;
    JS_FreeValue(ctx, d.y); d.y = v; return jsUndefined();
}
@c fn qjs_rotate_set_z(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const d = unsafe { @as(*CssRotateData, @ptrCast(JS_GetOpaque(this_val, g_css_rotate_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) };
    const v = asNumberish(ctx, if (argc >= 1) unsafe { argv[0] } else jsUndefined());
    if (jsIsException(v)) return v;
    JS_FreeValue(ctx, d.z); d.z = v; return jsUndefined();
}
@c fn qjs_rotate_set_angle(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const d = unsafe { @as(*CssRotateData, @ptrCast(JS_GetOpaque(this_val, g_css_rotate_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) };
    const v = asAngle(ctx, if (argc >= 1) unsafe { argv[0] } else jsUndefined());
    if (jsIsException(v)) return v;
    JS_FreeValue(ctx, d.angle); d.angle = v; return jsUndefined();
}

@c fn qjs_rotate_to_matrix(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const d = unsafe { @as(*CssRotateData, @ptrCast(JS_GetOpaque(this_val, g_css_rotate_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) };
    const deg = numericInUnit(ctx, d.angle, "deg") orelse return jsException();
    if (d.is2D) {
        const m = matComputeRotateAxisAngle(DomMatrixData { values: identity4x4(), is2D: true }, 0.0, 0.0, 1.0, deg);
        return makeMatrixInstance(ctx, g_dommatrix_class_id, m.values, m.is2D);
    }
    const rx = numericInUnit(ctx, d.x, "number") orelse return jsException();
    const ry = numericInUnit(ctx, d.y, "number") orelse return jsException();
    const rz = numericInUnit(ctx, d.z, "number") orelse return jsException();
    const m = matComputeRotateAxisAngle(DomMatrixData { values: identity4x4(), is2D: true }, rx, ry, rz, deg);
    return makeMatrixInstance(ctx, g_dommatrix_class_id, m.values, m.is2D);
}

@c fn qjs_rotate_to_string(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const d = unsafe { @as(*CssRotateData, @ptrCast(JS_GetOpaque(this_val, g_css_rotate_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) };
    const sa = serializeTransformNumeric(ctx, d.angle) orelse return jsException();
    defer freeStr(sa);
    const alloc = std.heap.c_allocator;
    let out = std.ArrayListUnmanaged(u8).empty;
    defer out.deinit(alloc);
    if (d.is2D) {
        out.appendSlice(alloc, "rotate(") catch return jsException();
        out.appendSlice(alloc, sa) catch return jsException();
        out.appendSlice(alloc, ")") catch return jsException();
    } else {
        const sx = serializeTransformNumeric(ctx, d.x) orelse return jsException(); defer freeStr(sx);
        const sy = serializeTransformNumeric(ctx, d.y) orelse return jsException(); defer freeStr(sy);
        const sz = serializeTransformNumeric(ctx, d.z) orelse return jsException(); defer freeStr(sz);
        out.appendSlice(alloc, "rotate3d(") catch return jsException();
        out.appendSlice(alloc, sx) catch return jsException();
        out.appendSlice(alloc, ", ") catch return jsException();
        out.appendSlice(alloc, sy) catch return jsException();
        out.appendSlice(alloc, ", ") catch return jsException();
        out.appendSlice(alloc, sz) catch return jsException();
        out.appendSlice(alloc, ", ") catch return jsException();
        out.appendSlice(alloc, sa) catch return jsException();
        out.appendSlice(alloc, ")") catch return jsException();
    }
    return jsNewString(ctx, out.items);
}

// CSSScale
@c fn qjs_scale_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) return webidlThrowTypeError(ctx, "Illegal constructor");
    if (argc < 2) return webidlThrowTypeError(ctx, "CSSScale requires x and y");
    const x = asNumberish(ctx, unsafe { argv[0] }); if (jsIsException(x)) return x;
    const y = asNumberish(ctx, unsafe { argv[1] }); if (jsIsException(y)) { JS_FreeValue(ctx, x); return y; }
    let z = jsUndefined();
    if (argc >= 3) {
        z = asNumberish(ctx, unsafe { argv[2] });
        if (jsIsException(z)) { JS_FreeValue(ctx, x); JS_FreeValue(ctx, y); return z; }
    } else {
        z = makeUnitValueInstance(ctx, 1.0, "number");
    }
    const alloc = std.heap.c_allocator;
    let d = alloc.create(CssScaleData) catch return jsException();
    d.* = CssScaleData { is2D: argc < 3, x: x, y: y, z: z };
    const obj = JS_NewObjectClass(ctx, g_css_scale_class_id);
    if (jsIsException(obj)) {
        JS_FreeValue(ctx, x); JS_FreeValue(ctx, y); JS_FreeValue(ctx, z); alloc.destroy(d); return obj;
    }
    * = JS_SetOpaque(obj, d);
    return obj;
}

@c fn qjs_scale_get_x(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; const d = unsafe { @as(*CssScaleData, @ptrCast(JS_GetOpaque(this_val, g_css_scale_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) }; return JS_DupValue(ctx, d.x); }
@c fn qjs_scale_get_y(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; const d = unsafe { @as(*CssScaleData, @ptrCast(JS_GetOpaque(this_val, g_css_scale_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) }; return JS_DupValue(ctx, d.y); }
@c fn qjs_scale_get_z(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; const d = unsafe { @as(*CssScaleData, @ptrCast(JS_GetOpaque(this_val, g_css_scale_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) }; return JS_DupValue(ctx, d.z); }

@c fn qjs_scale_set_x(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const d = unsafe { @as(*CssScaleData, @ptrCast(JS_GetOpaque(this_val, g_css_scale_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) };
    const v = asNumberish(ctx, if (argc >= 1) unsafe { argv[0] } else jsUndefined());
    if (jsIsException(v)) return v;
    JS_FreeValue(ctx, d.x); d.x = v; return jsUndefined();
}
@c fn qjs_scale_set_y(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const d = unsafe { @as(*CssScaleData, @ptrCast(JS_GetOpaque(this_val, g_css_scale_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) };
    const v = asNumberish(ctx, if (argc >= 1) unsafe { argv[0] } else jsUndefined());
    if (jsIsException(v)) return v;
    JS_FreeValue(ctx, d.y); d.y = v; return jsUndefined();
}
@c fn qjs_scale_set_z(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const d = unsafe { @as(*CssScaleData, @ptrCast(JS_GetOpaque(this_val, g_css_scale_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) };
    const v = asNumberish(ctx, if (argc >= 1) unsafe { argv[0] } else jsUndefined());
    if (jsIsException(v)) return v;
    JS_FreeValue(ctx, d.z); d.z = v; return jsUndefined();
}

@c fn qjs_scale_to_matrix(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const d = unsafe { @as(*CssScaleData, @ptrCast(JS_GetOpaque(this_val, g_css_scale_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) };
    const sx = numericInUnit(ctx, d.x, "number") orelse return jsException();
    const sy = numericInUnit(ctx, d.y, "number") orelse return jsException();
    const sz = if (d.is2D) 1.0 else (numericInUnit(ctx, d.z, "number") orelse return jsException());
    const m = matComputeScale(DomMatrixData { values: identity4x4(), is2D: true }, sx, sy, sz, 0.0, 0.0, 0.0);
    return makeMatrixInstance(ctx, g_dommatrix_class_id, m.values, m.is2D);
}

@c fn qjs_scale_to_string(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const d = unsafe { @as(*CssScaleData, @ptrCast(JS_GetOpaque(this_val, g_css_scale_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) };
    const sx = serializeTransformNumeric(ctx, d.x) orelse return jsException(); defer freeStr(sx);
    const sy = serializeTransformNumeric(ctx, d.y) orelse return jsException(); defer freeStr(sy);
    const alloc = std.heap.c_allocator;
    let out = std.ArrayListUnmanaged(u8).empty;
    defer out.deinit(alloc);
    if (d.is2D) {
        out.appendSlice(alloc, "scale(") catch return jsException();
        out.appendSlice(alloc, sx) catch return jsException();
        out.appendSlice(alloc, ", ") catch return jsException();
        out.appendSlice(alloc, sy) catch return jsException();
        out.appendSlice(alloc, ")") catch return jsException();
    } else {
        const sz = serializeTransformNumeric(ctx, d.z) orelse return jsException(); defer freeStr(sz);
        out.appendSlice(alloc, "scale3d(") catch return jsException();
        out.appendSlice(alloc, sx) catch return jsException();
        out.appendSlice(alloc, ", ") catch return jsException();
        out.appendSlice(alloc, sy) catch return jsException();
        out.appendSlice(alloc, ", ") catch return jsException();
        out.appendSlice(alloc, sz) catch return jsException();
        out.appendSlice(alloc, ")") catch return jsException();
    }
    return jsNewString(ctx, out.items);
}

// CSSSkew, CSSSkewX, CSSSkewY
@c fn qjs_skew_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) return webidlThrowTypeError(ctx, "Illegal constructor");
    if (argc < 2) return webidlThrowTypeError(ctx, "CSSSkew requires ax and ay");
    const ax = asAngle(ctx, unsafe { argv[0] }); if (jsIsException(ax)) return ax;
    const ay = asAngle(ctx, unsafe { argv[1] }); if (jsIsException(ay)) { JS_FreeValue(ctx, ax); return ay; }
    const alloc = std.heap.c_allocator;
    let d = alloc.create(CssSkewData) catch return jsException();
    d.* = CssSkewData { ax: ax, ay: ay };
    const obj = JS_NewObjectClass(ctx, g_css_skew_class_id);
    if (jsIsException(obj)) { JS_FreeValue(ctx, ax); JS_FreeValue(ctx, ay); alloc.destroy(d); return obj; }
    * = JS_SetOpaque(obj, d);
    return obj;
}

@c fn qjs_skew_get_ax(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; const d = unsafe { @as(*CssSkewData, @ptrCast(JS_GetOpaque(this_val, g_css_skew_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) }; return JS_DupValue(ctx, d.ax); }
@c fn qjs_skew_get_ay(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; const d = unsafe { @as(*CssSkewData, @ptrCast(JS_GetOpaque(this_val, g_css_skew_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) }; return JS_DupValue(ctx, d.ay); }
@c fn qjs_skew_set_ax(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const d = unsafe { @as(*CssSkewData, @ptrCast(JS_GetOpaque(this_val, g_css_skew_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) };
    const v = asAngle(ctx, if (argc >= 1) unsafe { argv[0] } else jsUndefined());
    if (jsIsException(v)) return v;
    JS_FreeValue(ctx, d.ax); d.ax = v; return jsUndefined();
}
@c fn qjs_skew_set_ay(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const d = unsafe { @as(*CssSkewData, @ptrCast(JS_GetOpaque(this_val, g_css_skew_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) };
    const v = asAngle(ctx, if (argc >= 1) unsafe { argv[0] } else jsUndefined());
    if (jsIsException(v)) return v;
    JS_FreeValue(ctx, d.ay); d.ay = v; return jsUndefined();
}
@c fn qjs_skew_to_matrix(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const d = unsafe { @as(*CssSkewData, @ptrCast(JS_GetOpaque(this_val, g_css_skew_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) };
    const rx = numericInUnit(ctx, d.ax, "rad") orelse return jsException();
    const ry = numericInUnit(ctx, d.ay, "rad") orelse return jsException();
    return makeMatrixInstance(ctx, g_dommatrix_class_id, [1.0, @tan(ry), 0.0, 0.0, @tan(rx), 1.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0], true);
}
@c fn qjs_skew_to_string(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const d = unsafe { @as(*CssSkewData, @ptrCast(JS_GetOpaque(this_val, g_css_skew_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) };
    const sx = serializeTransformNumeric(ctx, d.ax) orelse return jsException(); defer freeStr(sx);
    const deg_y = numericInUnit(ctx, d.ay, "deg") orelse return jsException();
    const alloc = std.heap.c_allocator;
    let out = std.ArrayListUnmanaged(u8).empty;
    defer out.deinit(alloc);
    out.appendSlice(alloc, "skew(") catch return jsException();
    out.appendSlice(alloc, sx) catch return jsException();
    if (deg_y != 0.0) {
        const sy = serializeTransformNumeric(ctx, d.ay) orelse return jsException(); defer freeStr(sy);
        out.appendSlice(alloc, ", ") catch return jsException();
        out.appendSlice(alloc, sy) catch return jsException();
    }
    out.appendSlice(alloc, ")") catch return jsException();
    return jsNewString(ctx, out.items);
}

fn skew1Ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!, cid: u32): JSValue {
    if (jsIsUndefined(new_target)) return webidlThrowTypeError(ctx, "Illegal constructor");
    if (argc < 1) return webidlThrowTypeError(ctx, "Requires angle argument");
    const a = asAngle(ctx, unsafe { argv[0] }); if (jsIsException(a)) return a;
    const alloc = std.heap.c_allocator;
    let d = alloc.create(CssSkew1Data) catch return jsException();
    d.* = CssSkew1Data { a: a };
    const obj = JS_NewObjectClass(ctx, cid);
    if (jsIsException(obj)) { JS_FreeValue(ctx, a); alloc.destroy(d); return obj; }
    * = JS_SetOpaque(obj, d);
    return obj;
}
@c fn qjs_skew_x_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { return skew1Ctor(ctx, new_target, argc, argv, g_css_skew_x_class_id); }
@c fn qjs_skew_y_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { return skew1Ctor(ctx, new_target, argc, argv, g_css_skew_y_class_id); }

@c fn qjs_skew_x_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; const d = unsafe { @as(*CssSkew1Data, @ptrCast(JS_GetOpaque(this_val, g_css_skew_x_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) }; return JS_DupValue(ctx, d.a); }
@c fn qjs_skew_y_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; const d = unsafe { @as(*CssSkew1Data, @ptrCast(JS_GetOpaque(this_val, g_css_skew_y_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) }; return JS_DupValue(ctx, d.a); }
@c fn qjs_skew_x_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const d = unsafe { @as(*CssSkew1Data, @ptrCast(JS_GetOpaque(this_val, g_css_skew_x_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) };
    const v = asAngle(ctx, if (argc >= 1) unsafe { argv[0] } else jsUndefined()); if (jsIsException(v)) return v;
    JS_FreeValue(ctx, d.a); d.a = v; return jsUndefined();
}
@c fn qjs_skew_y_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const d = unsafe { @as(*CssSkew1Data, @ptrCast(JS_GetOpaque(this_val, g_css_skew_y_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) };
    const v = asAngle(ctx, if (argc >= 1) unsafe { argv[0] } else jsUndefined()); if (jsIsException(v)) return v;
    JS_FreeValue(ctx, d.a); d.a = v; return jsUndefined();
}
@c fn qjs_skew_x_to_matrix(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const d = unsafe { @as(*CssSkew1Data, @ptrCast(JS_GetOpaque(this_val, g_css_skew_x_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) };
    const rad = numericInUnit(ctx, d.a, "rad") orelse return jsException();
    return makeMatrixInstance(ctx, g_dommatrix_class_id, [1.0, 0.0, 0.0, 0.0, @tan(rad), 1.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0], true);
}
@c fn qjs_skew_y_to_matrix(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const d = unsafe { @as(*CssSkew1Data, @ptrCast(JS_GetOpaque(this_val, g_css_skew_y_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) };
    const rad = numericInUnit(ctx, d.a, "rad") orelse return jsException();
    return makeMatrixInstance(ctx, g_dommatrix_class_id, [1.0, @tan(rad), 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0], true);
}
@c fn qjs_skew_x_to_string(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const d = unsafe { @as(*CssSkew1Data, @ptrCast(JS_GetOpaque(this_val, g_css_skew_x_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) };
    const s = serializeTransformNumeric(ctx, d.a) orelse return jsException(); defer freeStr(s);
    const alloc = std.heap.c_allocator;
    let out = std.ArrayListUnmanaged(u8).empty; defer out.deinit(alloc);
    out.appendSlice(alloc, "skewX(") catch return jsException(); out.appendSlice(alloc, s) catch return jsException(); out.appendSlice(alloc, ")") catch return jsException();
    return jsNewString(ctx, out.items);
}
@c fn qjs_skew_y_to_string(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const d = unsafe { @as(*CssSkew1Data, @ptrCast(JS_GetOpaque(this_val, g_css_skew_y_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) };
    const s = serializeTransformNumeric(ctx, d.a) orelse return jsException(); defer freeStr(s);
    const alloc = std.heap.c_allocator;
    let out = std.ArrayListUnmanaged(u8).empty; defer out.deinit(alloc);
    out.appendSlice(alloc, "skewY(") catch return jsException(); out.appendSlice(alloc, s) catch return jsException(); out.appendSlice(alloc, ")") catch return jsException();
    return jsNewString(ctx, out.items);
}

// CSSPerspective
fn validatePerspectiveLen(ctx: *JSContext, val: JSValue): JSValue {
    if (val.tag == JS_TAG_STRING) {
        const s = jsValToOwnedStr(ctx, val) orelse return jsException();
        defer freeStr(s);
        if (std.mem.eql(u8, s, "none")) return makeStyleValueInstance(ctx, g_css_keyword_value_class_id, "none", null);
    }
    if (ptr := JS_GetOpaque(val, g_css_keyword_value_class_id)) {
        const d = unsafe { @as(*CssStyleValueData, @ptrCast(ptr)) };
        if (std.mem.eql(u8, d.css_text, "none")) return JS_DupValue(ctx, val);
    }
    return asLength(ctx, val);
}

@c fn qjs_perspective_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) return webidlThrowTypeError(ctx, "Illegal constructor");
    if (argc < 1) return webidlThrowTypeError(ctx, "CSSPerspective requires length");
    const len = validatePerspectiveLen(ctx, unsafe { argv[0] }); if (jsIsException(len)) return len;
    const alloc = std.heap.c_allocator;
    let d = alloc.create(CssPerspectiveData) catch return jsException();
    d.* = CssPerspectiveData { length: len };
    const obj = JS_NewObjectClass(ctx, g_css_perspective_class_id);
    if (jsIsException(obj)) { JS_FreeValue(ctx, len); alloc.destroy(d); return obj; }
    * = JS_SetOpaque(obj, d);
    return obj;
}
@c fn qjs_perspective_get_len(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; const d = unsafe { @as(*CssPerspectiveData, @ptrCast(JS_GetOpaque(this_val, g_css_perspective_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) }; return JS_DupValue(ctx, d.length); }
@c fn qjs_perspective_set_len(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const d = unsafe { @as(*CssPerspectiveData, @ptrCast(JS_GetOpaque(this_val, g_css_perspective_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) };
    const v = validatePerspectiveLen(ctx, if (argc >= 1) unsafe { argv[0] } else jsUndefined()); if (jsIsException(v)) return v;
    JS_FreeValue(ctx, d.length); d.length = v; return jsUndefined();
}
@c fn qjs_perspective_to_matrix(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const d = unsafe { @as(*CssPerspectiveData, @ptrCast(JS_GetOpaque(this_val, g_css_perspective_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) };
    if (JS_GetOpaque(d.length, g_css_keyword_value_class_id) != null) {
        return makeMatrixInstance(ctx, g_dommatrix_class_id, identity4x4(), true);
    }
    const px = numericInUnit(ctx, d.length, "px") orelse return jsException();
    const l = @max(1.0, px);
    return makeMatrixInstance(ctx, g_dommatrix_class_id, [1.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0, -1.0 / l, 0.0, 0.0, 0.0, 1.0], false);
}
@c fn qjs_perspective_to_string(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const d = unsafe { @as(*CssPerspectiveData, @ptrCast(JS_GetOpaque(this_val, g_css_perspective_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) };
    const s = serializeTransformNumeric(ctx, d.length) orelse return jsException(); defer freeStr(s);
    let is_neg_unit = false;
    if (uptr := JS_GetOpaque(d.length, g_css_unit_value_class_id)) {
        if (unsafe { @as(*CssUnitValueData, @ptrCast(uptr)) }.value < 0.0) is_neg_unit = true;
    }
    const alloc = std.heap.c_allocator;
    let out = std.ArrayListUnmanaged(u8).empty; defer out.deinit(alloc);
    out.appendSlice(alloc, "perspective(") catch return jsException();
    if (is_neg_unit) { out.appendSlice(alloc, "calc(") catch return jsException(); out.appendSlice(alloc, s) catch return jsException(); out.appendSlice(alloc, ")") catch return jsException(); }
    else { out.appendSlice(alloc, s) catch return jsException(); }
    out.appendSlice(alloc, ")") catch return jsException();
    return jsNewString(ctx, out.items);
}

// CSSMatrixComponent
@c fn qjs_matrix_comp_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) return webidlThrowTypeError(ctx, "Illegal constructor");
    if (argc < 1) return webidlThrowTypeError(ctx, "matrix must be a DOMMatrixReadOnly");
    const m = tryGetMatrixPtr(unsafe { argv[0] }) orelse return webidlThrowTypeError(ctx, "matrix must be a DOMMatrixReadOnly");
    const mat_copy = makeMatrixInstance(ctx, g_dommatrix_class_id, m.values, m.is2D);
    if (jsIsException(mat_copy)) return mat_copy;
    let is2D = m.is2D;
    if (argc >= 2 && unsafe { argv[1] }.tag == JS_TAG_OBJECT && !jsIsNull(unsafe { argv[1] })) {
        const opt_val = unsafe { JS_GetPropertyStr(ctx, argv[1], "is2D") };
        defer JS_FreeValue(ctx, opt_val);
        if (!jsIsUndefined(opt_val)) is2D = jsToBool(ctx, opt_val);
    }
    const alloc = std.heap.c_allocator;
    let d = alloc.create(CssMatrixCompData) catch { JS_FreeValue(ctx, mat_copy); return jsException(); };
    d.* = CssMatrixCompData { is2D: is2D, matrix: mat_copy };
    const obj = JS_NewObjectClass(ctx, g_css_matrix_comp_class_id);
    if (jsIsException(obj)) { JS_FreeValue(ctx, mat_copy); alloc.destroy(d); return obj; }
    * = JS_SetOpaque(obj, d);
    return obj;
}
@c fn qjs_matrix_comp_get_matrix(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; const d = unsafe { @as(*CssMatrixCompData, @ptrCast(JS_GetOpaque(this_val, g_css_matrix_comp_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) }; return JS_DupValue(ctx, d.matrix); }
@c fn qjs_matrix_comp_set_matrix(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const d = unsafe { @as(*CssMatrixCompData, @ptrCast(JS_GetOpaque(this_val, g_css_matrix_comp_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) };
    if (argc < 1 || JS_GetOpaque(unsafe { argv[0] }, g_dommatrix_class_id) == null) return webidlThrowTypeError(ctx, "matrix must be a DOMMatrix");
    JS_FreeValue(ctx, d.matrix); d.matrix = JS_DupValue(ctx, unsafe { argv[0] }); return jsUndefined();
}
@c fn qjs_matrix_comp_to_matrix(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const d = unsafe { @as(*CssMatrixCompData, @ptrCast(JS_GetOpaque(this_val, g_css_matrix_comp_class_id) orelse return webidlThrowTypeError(ctx, "Illegal invocation"))) };
    const m = tryGetMatrixPtr(d.matrix) orelse return webidlThrowTypeError(ctx, "Illegal invocation");
    if (d.is2D) {
        const v = m.values;
        return makeMatrixInstance(ctx, g_dommatrix_class_id, [v[0], v[1], 0.0, 0.0, v[4], v[5], 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, v[12], v[13], 0.0, 1.0], true);
    }
    return makeMatrixInstance(ctx, g_dommatrix_class_id, m.values, false);
}

// CSSTransformValue
fn isTransformCompObj(val: JSValue): bool {
    if (val.tag != JS_TAG_OBJECT) return false;
    return JS_GetOpaque(val, g_css_translate_class_id) != null ||
        JS_GetOpaque(val, g_css_rotate_class_id) != null ||
        JS_GetOpaque(val, g_css_scale_class_id) != null ||
        JS_GetOpaque(val, g_css_skew_class_id) != null ||
        JS_GetOpaque(val, g_css_skew_x_class_id) != null ||
        JS_GetOpaque(val, g_css_skew_y_class_id) != null ||
        JS_GetOpaque(val, g_css_perspective_class_id) != null ||
        JS_GetOpaque(val, g_css_matrix_comp_class_id) != null ||
        JS_GetOpaque(val, g_css_transform_comp_class_id) != null;
}

fn unwrapTransformTarget(ctx: *JSContext, val: JSValue): JSValue {
    if (val.tag != JS_TAG_OBJECT) return jsUndefined();
    if (JS_GetOpaque(val, g_css_transform_value_class_id) != null) return val;
    const raw = unsafe { JS_GetPropertyStr(ctx, val, "__capsurf_tv_raw") };
    if (!jsIsUndefined(raw) && !jsIsException(raw) && JS_GetOpaque(raw, g_css_transform_value_class_id) != null) {
        return raw;
    }
    JS_FreeValue(ctx, raw);
    return jsUndefined();
}

fn getTransformValuePtr(ctx: *JSContext, val: JSValue): (*CssTransformValueData)? {
    if (val.tag != JS_TAG_OBJECT) return null;
    if (ptr := JS_GetOpaque(val, g_css_transform_value_class_id)) {
        return unsafe { @as(*CssTransformValueData, @ptrCast(ptr)) };
    }
    const raw = unsafe { JS_GetPropertyStr(ctx, val, "__capsurf_tv_raw") };
    defer JS_FreeValue(ctx, raw);
    if (!jsIsUndefined(raw) && !jsIsException(raw)) {
        if (ptr := JS_GetOpaque(raw, g_css_transform_value_class_id)) {
            return unsafe { @as(*CssTransformValueData, @ptrCast(ptr)) };
        }
    }
    return null;
}

@c fn qjs_tv_proxy_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsUndefined();
    const target = unsafe { argv[0] };
    const prop = unsafe { argv[1] };
    if (prop.tag == JS_TAG_STRING) {
        const ps = jsValToOwnedStr(ctx, prop) orelse return jsException();
        defer freeStr(ps);
        if (std.mem.eql(u8, ps, "__capsurf_tv_raw")) return JS_DupValue(ctx, target);
        if (std.mem.eql(u8, ps, "_components")) return jsUndefined();
    }
    const g = JS_GetGlobalObject(ctx); defer JS_FreeValue(ctx, g);
    const refl = unsafe { JS_GetPropertyStr(ctx, g, "Reflect") }; defer JS_FreeValue(ctx, refl);
    const get_fn = unsafe { JS_GetPropertyStr(ctx, refl, "get") }; defer JS_FreeValue(ctx, get_fn);
    let rargs: [3]JSValue = [target, prop, target];
    return unsafe { JS_Call(ctx, get_fn, refl, 3, @ptrCast(&rargs[0])) };
}

@c fn qjs_tv_proxy_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 3) return jsBool(false);
    const target = unsafe { argv[0] };
    const prop = unsafe { argv[1] };
    const value = unsafe { argv[2] };
    const ptr = JS_GetOpaque(target, g_css_transform_value_class_id) orelse return jsBool(false);
    const d = unsafe { @as(*CssTransformValueData, @ptrCast(ptr)) };
    let idx_opt: u32? = null;
    if (prop.tag == JS_TAG_INT) {
        let pidx: i32 = 0;
        * = JS_ToInt32(ctx, &pidx, prop);
        if (pidx >= 0) idx_opt = @intCast(pidx);
    } else if (prop.tag == JS_TAG_STRING) {
        const ps = jsValToOwnedStr(ctx, prop) orelse return jsException();
        defer freeStr(ps);
        let all_digits = ps.len > 0;
        for (c of ps) {
            if (c < '0' || c > '9') { all_digits = false; break; }
        }
        if (all_digits) {
            idx_opt = std.fmt.parseInt(u32, ps, 10) catch null;
        }
    }
    if (idx := idx_opt) {
        if (!isTransformCompObj(value)) return webidlThrowTypeError(ctx, "Value must be a CSSTransformComponent");
        if (idx < d.items.len) {
            JS_FreeValue(ctx, d.items[idx]);
            d.items[idx] = JS_DupValue(ctx, value);
            * = defineIndexProp(ctx, target, idx, JS_DupValue(ctx, value), JS_PROP_C_W_E);
            return jsBool(true);
        } else if (idx == d.items.len) {
            const alloc = std.heap.c_allocator;
            let new_arr = alloc.alloc(JSValue, d.items.len + 1) catch return jsException();
            let i: usize = 0;
            while (i < d.items.len) : (i += 1) new_arr[i] = d.items[i];
            new_arr[d.items.len] = JS_DupValue(ctx, value);
            if (d.items.len > 0) alloc.free(d.items);
            d.items = new_arr;
            * = defineIndexProp(ctx, target, idx, JS_DupValue(ctx, value), JS_PROP_C_W_E);
            return jsBool(true);
        }
        return webidlThrowTypeError(ctx, "Index out of range");
    }
    return jsBool(false);
}

@c fn qjs_tv_proxy_has(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsBool(false);
    const target = unsafe { argv[0] };
    const prop = unsafe { argv[1] };
    if (prop.tag == JS_TAG_STRING) {
        const ps = jsValToOwnedStr(ctx, prop) orelse return jsException();
        defer freeStr(ps);
        if (std.mem.eql(u8, ps, "__capsurf_tv_raw") || std.mem.eql(u8, ps, "_components")) return jsBool(false);
    }
    const g = JS_GetGlobalObject(ctx); defer JS_FreeValue(ctx, g);
    const refl = unsafe { JS_GetPropertyStr(ctx, g, "Reflect") }; defer JS_FreeValue(ctx, refl);
    const has_fn = unsafe { JS_GetPropertyStr(ctx, refl, "has") }; defer JS_FreeValue(ctx, has_fn);
    let rargs: [2]JSValue = [target, prop];
    return unsafe { JS_Call(ctx, has_fn, refl, 2, @ptrCast(&rargs[0])) };
}

@c fn qjs_tv_proxy_own_keys(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return JS_NewArray(ctx);
    const target = unsafe { argv[0] };
    const ptr = JS_GetOpaque(target, g_css_transform_value_class_id) orelse return JS_NewArray(ctx);
    const d = unsafe { @as(*CssTransformValueData, @ptrCast(ptr)) };
    const arr = JS_NewArray(ctx);
    let i: u32 = 0;
    while (i < d.items.len) : (i += 1) {
        let ibuf: [16]u8 = undefined;
        const istr = std.fmt.bufPrint(&ibuf, "{d}", .{i}) catch "0";
        * = JS_SetPropertyUint32(ctx, arr, i, jsNewString(ctx, istr));
    }
    return arr;
}

fn makeTransformValueInstance(ctx: *JSContext, items: []const JSValue): JSValue {
    const alloc = std.heap.c_allocator;
    let d = alloc.create(CssTransformValueData) catch return jsException();
    let arr = alloc.alloc(JSValue, items.len) catch { alloc.destroy(d); return jsException(); };
    let i: usize = 0;
    while (i < items.len) : (i += 1) arr[i] = JS_DupValue(ctx, items[i]);
    d.* = CssTransformValueData { items: arr, associated_property: dupStr(""), has_assoc: false };
    const obj = JS_NewObjectClass(ctx, g_css_transform_value_class_id);
    if (jsIsException(obj)) {
        for (it of arr) JS_FreeValue(ctx, it);
        alloc.free(arr); freeStr(d.associated_property); alloc.destroy(d); return obj;
    }
    * = JS_SetOpaque(obj, d);
    let idx: u32 = 0;
    while (idx < items.len) : (idx += 1) {
        * = defineIndexProp(ctx, obj, idx, JS_DupValue(ctx, items[idx]), JS_PROP_C_W_E);
    }
    const handler = JS_NewObject(ctx);
    defer JS_FreeValue(ctx, handler);
    webidlDefineMethod(ctx, handler, "get", qjs_tv_proxy_get, 3);
    webidlDefineMethod(ctx, handler, "set", qjs_tv_proxy_set, 4);
    webidlDefineMethod(ctx, handler, "has", qjs_tv_proxy_has, 2);
    webidlDefineMethod(ctx, handler, "ownKeys", qjs_tv_proxy_own_keys, 1);
    const proxy = newProxyObj(ctx, obj, handler);
    JS_FreeValue(ctx, obj);
    return proxy;
}

@c fn qjs_transform_value_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) return webidlThrowTypeError(ctx, "Illegal constructor");
    if (argc < 1 || jsIsNull(unsafe { argv[0] }) || jsIsUndefined(unsafe { argv[0] })) return webidlThrowTypeError(ctx, "Transform components are required");
    const arg = unsafe { argv[0] };
    const len_v = unsafe { JS_GetPropertyStr(ctx, arg, "length") };
    defer JS_FreeValue(ctx, len_v);
    let len_i: i32 = -1;
    * = JS_ToInt32(ctx, &len_i, len_v);
    if (len_i <= 0) return webidlThrowTypeError(ctx, "CSSTransformValue requires transform components");
    const alloc = std.heap.c_allocator;
    let list = std.ArrayListUnmanaged(JSValue).empty;
    defer { for (it of list.items) JS_FreeValue(ctx, it); list.deinit(alloc); }
    let i: u32 = 0;
    while (i < @as(u32, @intCast(len_i))) : (i += 1) {
        const el = JS_GetPropertyUint32(ctx, arg, i);
        if (!isTransformCompObj(el)) { JS_FreeValue(ctx, el); return webidlThrowTypeError(ctx, "CSSTransformValue requires transform components"); }
        list.append(alloc, el) catch return jsException();
    }
    return makeTransformValueInstance(ctx, list.items);
}

@c fn qjs_transform_value_get_length(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const d = getTransformValuePtr(ctx, this_val) orelse return webidlThrowTypeError(ctx, "Illegal invocation");
    return jsInt(@intCast(d.items.len));
}

@c fn qjs_transform_value_get_is2d(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const d = getTransformValuePtr(ctx, this_val) orelse return webidlThrowTypeError(ctx, "Illegal invocation");
    for (it of d.items) {
        const v = unsafe { JS_GetPropertyStr(ctx, it, "is2D") };
        const b = jsToBool(ctx, v);
        JS_FreeValue(ctx, v);
        if (!b) return jsBool(false);
    }
    return jsBool(true);
}

@c fn qjs_transform_value_to_matrix(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const d = getTransformValuePtr(ctx, this_val) orelse return webidlThrowTypeError(ctx, "Illegal invocation");
    let cur = DomMatrixData { values: identity4x4(), is2D: true };
    for (it of d.items) {
        const to_m = unsafe { JS_GetPropertyStr(ctx, it, "toMatrix") };
        let dummy: [1]JSValue = [jsUndefined()];
        const m_val = unsafe { JS_Call(ctx, to_m, it, 0, @ptrCast(&dummy[0])) };
        JS_FreeValue(ctx, to_m);
        if (jsIsException(m_val)) return m_val;
        defer JS_FreeValue(ctx, m_val);
        if (mp := tryGetMatrixPtr(m_val)) {
            cur.values = mulMatrices4x4(cur.values, mp.values);
            cur.is2D = cur.is2D && mp.is2D;
        }
    }
    return makeMatrixInstance(ctx, g_dommatrix_class_id, cur.values, cur.is2D);
}

@c fn qjs_transform_value_to_string(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const d = getTransformValuePtr(ctx, this_val) orelse return webidlThrowTypeError(ctx, "Illegal invocation");
    const alloc = std.heap.c_allocator;
    let out = std.ArrayListUnmanaged(u8).empty; defer out.deinit(alloc);
    let i: usize = 0;
    while (i < d.items.len) : (i += 1) {
        if (i > 0) out.appendSlice(alloc, " ") catch return jsException();
        const s = callToString(ctx, d.items[i]) orelse return jsException(); defer freeStr(s);
        out.appendSlice(alloc, s) catch return jsException();
    }
    return jsNewString(ctx, out.items);
}

@c fn qjs_transform_value_values(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const d = getTransformValuePtr(ctx, this_val) orelse return webidlThrowTypeError(ctx, "Illegal invocation");
    const arr = JS_NewArray(ctx);
    let i: u32 = 0;
    while (i < d.items.len) : (i += 1) * = JS_SetPropertyUint32(ctx, arr, i, JS_DupValue(ctx, d.items[i]));
    defer JS_FreeValue(ctx, arr);
    const g = JS_GetGlobalObject(ctx); defer JS_FreeValue(ctx, g);
    const sym_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Symbol") }; defer JS_FreeValue(ctx, sym_ctor);
    const sym_iter = unsafe { JS_GetPropertyStr(ctx, sym_ctor, "iterator") }; defer JS_FreeValue(ctx, sym_iter);
    const sym_atom = JS_ValueToAtom(ctx, sym_iter); defer JS_FreeAtom(ctx, sym_atom);
    const iter_fn = unsafe { JS_GetProperty(ctx, arr, sym_atom) }; defer JS_FreeValue(ctx, iter_fn);
    let dummy: [1]JSValue = [jsUndefined()];
    return unsafe { JS_Call(ctx, iter_fn, arr, 0, @ptrCast(&dummy[0])) };
}

@c fn qjs_transform_value_entries(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const d = getTransformValuePtr(ctx, this_val) orelse return webidlThrowTypeError(ctx, "Illegal invocation");
    const arr = JS_NewArray(ctx);
    let i: u32 = 0;
    while (i < d.items.len) : (i += 1) {
        const pair = JS_NewArray(ctx);
        * = JS_SetPropertyUint32(ctx, pair, 0, jsInt(@intCast(i)));
        * = JS_SetPropertyUint32(ctx, pair, 1, JS_DupValue(ctx, d.items[i]));
        * = JS_SetPropertyUint32(ctx, arr, i, pair);
    }
    defer JS_FreeValue(ctx, arr);
    const g = JS_GetGlobalObject(ctx); defer JS_FreeValue(ctx, g);
    const sym_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Symbol") }; defer JS_FreeValue(ctx, sym_ctor);
    const sym_iter = unsafe { JS_GetPropertyStr(ctx, sym_ctor, "iterator") }; defer JS_FreeValue(ctx, sym_iter);
    const sym_atom = JS_ValueToAtom(ctx, sym_iter); defer JS_FreeAtom(ctx, sym_atom);
    const iter_fn = unsafe { JS_GetProperty(ctx, arr, sym_atom) }; defer JS_FreeValue(ctx, iter_fn);
    let dummy: [1]JSValue = [jsUndefined()];
    return unsafe { JS_Call(ctx, iter_fn, arr, 0, @ptrCast(&dummy[0])) };
}

@c fn qjs_transform_value_keys(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const d = getTransformValuePtr(ctx, this_val) orelse return webidlThrowTypeError(ctx, "Illegal invocation");
    const arr = JS_NewArray(ctx);
    let i: u32 = 0;
    while (i < d.items.len) : (i += 1) * = JS_SetPropertyUint32(ctx, arr, i, jsInt(@intCast(i)));
    defer JS_FreeValue(ctx, arr);
    const g = JS_GetGlobalObject(ctx); defer JS_FreeValue(ctx, g);
    const sym_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Symbol") }; defer JS_FreeValue(ctx, sym_ctor);
    const sym_iter = unsafe { JS_GetPropertyStr(ctx, sym_ctor, "iterator") }; defer JS_FreeValue(ctx, sym_iter);
    const sym_atom = JS_ValueToAtom(ctx, sym_iter); defer JS_FreeAtom(ctx, sym_atom);
    const iter_fn = unsafe { JS_GetProperty(ctx, arr, sym_atom) }; defer JS_FreeValue(ctx, iter_fn);
    let dummy: [1]JSValue = [jsUndefined()];
    return unsafe { JS_Call(ctx, iter_fn, arr, 0, @ptrCast(&dummy[0])) };
}

@c fn qjs_transform_value_for_each(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const d = getTransformValuePtr(ctx, this_val) orelse return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 1 || !JS_IsFunction(ctx, unsafe { argv[0] })) return webidlThrowTypeError(ctx, "Callback is not a function");
    const cb = unsafe { argv[0] };
    const this_arg = if (argc >= 2) unsafe { argv[1] } else jsUndefined();
    let i: usize = 0;
    while (i < d.items.len) : (i += 1) {
        let cargs: [3]JSValue = [d.items[i], jsInt(@intCast(i)), this_val];
        const res = unsafe { JS_Call(ctx, cb, this_arg, 3, @ptrCast(&cargs[0])) };
        if (jsIsException(res)) return res;
        JS_FreeValue(ctx, res);
    }
    return jsUndefined();
}

// ==================== Property Reification & StylePropertyMap ====================

const LIST_VALUED_PROPS: [32][]const u8 = [
    "animation-composition", "animation-delay", "animation-direction", "animation-duration",
    "animation-fill-mode", "animation-iteration-count", "animation-name", "animation-play-state",
    "animation-range-end", "animation-range-start", "animation-timeline", "animation-timing-function",
    "background-attachment", "background-clip", "background-image", "background-origin",
    "background-position", "background-repeat", "background-size",
    "mask-clip", "mask-composite", "mask-image", "mask-mode",
    "mask-origin", "mask-position", "mask-repeat", "mask-size",
    "transition-behavior", "transition-delay", "transition-duration", "transition-property",
    "transition-timing-function",
];

fn isListValuedProperty(prop: []const u8): bool {
    for (p of LIST_VALUED_PROPS) {
        if (std.mem.eql(u8, p, prop)) return true;
    }
    return false;
}

fn isImageProperty(prop: []const u8): bool {
    return std.mem.eql(u8, prop, "background-image") ||
        std.mem.eql(u8, prop, "border-image-source") ||
        std.mem.eql(u8, prop, "list-style-image") ||
        std.mem.eql(u8, prop, "mask-image") ||
        std.mem.eql(u8, prop, "shape-outside");
}

fn isColorProperty(prop: []const u8): bool {
    return std.mem.eql(u8, prop, "color") ||
        std.mem.eql(u8, prop, "accent-color") ||
        std.mem.eql(u8, prop, "caret-color") ||
        std.mem.eql(u8, prop, "fill") ||
        std.mem.eql(u8, prop, "stroke") ||
        std.mem.endsWith(u8, prop, "-color");
}

fn isCssWideKeyword(text: []const u8): bool {
    return std.ascii.eqlIgnoreCase(text, "initial") ||
        std.ascii.eqlIgnoreCase(text, "inherit") ||
        std.ascii.eqlIgnoreCase(text, "unset") ||
        std.ascii.eqlIgnoreCase(text, "revert") ||
        std.ascii.eqlIgnoreCase(text, "revert-layer");
}

const SHORTHAND_PROPS: [74][]const u8 = [
    "all", "animation", "animation-range", "background", "background-position",
    "border", "border-block", "border-block-color", "border-block-end", "border-block-start",
    "border-block-style", "border-block-width", "border-bottom", "border-color", "border-image",
    "border-inline", "border-inline-color", "border-inline-end", "border-inline-start", "border-inline-style",
    "border-inline-width", "border-left", "border-radius", "border-right", "border-style",
    "border-top", "border-width", "column-rule", "columns", "contain-intrinsic-size",
    "container", "flex", "flex-flow", "font", "font-synthesis",
    "font-variant", "gap", "grid", "grid-area", "grid-column",
    "grid-gap", "grid-row", "grid-template", "inset", "inset-block",
    "inset-inline", "list-style", "margin", "margin-block", "margin-inline",
    "mask", "mask-border", "offset", "outline", "overflow",
    "overscroll-behavior", "padding", "padding-block", "padding-inline", "place-content",
    "place-items", "place-self", "scroll-margin", "scroll-margin-block", "scroll-margin-inline",
    "scroll-padding", "scroll-padding-block", "scroll-padding-inline", "text-decoration", "text-emphasis",
    "transition", "marker", "white-space", "text-wrap",
];

fn isShorthandProperty(prop: []const u8): bool {
    for (p of SHORTHAND_PROPS) {
        if (std.mem.eql(u8, p, prop)) return true;
    }
    return false;
}

const NON_NEGATIVE_PROPS: [83][]const u8 = [
    "width", "height", "min-width", "min-height", "max-width", "max-height",
    "inline-size", "block-size", "min-inline-size", "min-block-size", "max-inline-size", "max-block-size",
    "column-width", "column-height", "column-count", "column-gap", "row-gap", "column-rule-width",
    "background-size", "flex-grow", "flex-shrink", "flex-basis",
    "animation-iteration-count", "animation-duration", "transition-duration",
    "border-image-width", "border-image-outset", "border-image-slice",
    "border-top-width", "border-right-width", "border-bottom-width", "border-left-width",
    "border-block-start-width", "border-block-end-width", "border-inline-start-width", "border-inline-end-width",
    "border-top-left-radius", "border-top-right-radius", "border-bottom-right-radius", "border-bottom-left-radius",
    "border-start-start-radius", "border-start-end-radius", "border-end-start-radius", "border-end-end-radius",
    "padding-top", "padding-right", "padding-bottom", "padding-left",
    "padding-block-start", "padding-block-end", "padding-inline-start", "padding-inline-end",
    "scroll-padding-top", "scroll-padding-right", "scroll-padding-bottom", "scroll-padding-left",
    "scroll-padding-block-start", "scroll-padding-block-end", "scroll-padding-inline-start", "scroll-padding-inline-end",
    "font-size", "font-size-adjust", "font-stretch", "line-height",
    "grid-auto-columns", "grid-auto-rows", "grid-template-columns", "grid-template-rows",
    "shape-margin", "stroke-dasharray", "stroke-miterlimit", "stroke-width",
    "tab-size", "outline-width", "overflow-clip-margin", "perspective",
    "orphans", "widows", "zoom", "aspect-ratio", "r", "rx", "ry",
];

fn isNonNegativeProperty(prop: []const u8): bool {
    for (p of NON_NEGATIVE_PROPS) {
        if (std.mem.eql(u8, p, prop)) return true;
    }
    return false;
}

fn needsCalcWrapForProperty(prop: []const u8, val: f64, unit: []const u8): bool {
    if (isNonNegativeProperty(prop) && val < 0.0) return true;
    if (std.mem.eql(u8, unit, "number")) {
        if (std.mem.eql(u8, prop, "column-count")) {
            return val < 1.0 || @floor(val) != val;
        }
        if (std.mem.eql(u8, prop, "font-weight")) {
            return val < 1.0 || val > 1000.0;
        }
        if (std.mem.eql(u8, prop, "order") || std.mem.eql(u8, prop, "z-index")) {
            return @floor(val) != val;
        }
    }
    return false;
}

const LENGTH_OR_PERCENT_ONLY_PROPS: [63][]const u8 = [
    "width", "height", "min-width", "min-height", "max-width", "max-height",
    "inline-size", "block-size", "min-inline-size", "min-block-size", "max-inline-size", "max-block-size",
    "column-width", "column-gap", "row-gap", "gap", "column-rule-width",
    "perspective", "text-underline-offset", "text-decoration-thickness", "text-indent",
    "letter-spacing", "word-spacing", "font-size", "flex-basis", "shape-margin", "overflow-clip-margin",
    "margin-top", "margin-right", "margin-bottom", "margin-left",
    "margin-block-start", "margin-block-end", "margin-inline-start", "margin-inline-end",
    "padding-top", "padding-right", "padding-bottom", "padding-left",
    "padding-block-start", "padding-block-end", "padding-inline-start", "padding-inline-end",
    "top", "right", "bottom", "left",
    "inset-block-start", "inset-block-end", "inset-inline-start", "inset-inline-end",
    "border-top-width", "border-right-width", "border-bottom-width", "border-left-width",
    "border-block-start-width", "border-block-end-width", "border-inline-start-width", "border-inline-end-width",
    "outline-width", "outline-offset",
    "border-top-left-radius", "border-top-right-radius",
];

fn isLengthOrPercentOnlyProperty(prop: []const u8): bool {
    for (p of LENGTH_OR_PERCENT_ONLY_PROPS) {
        if (std.mem.eql(u8, p, prop)) return true;
    }
    return std.mem.eql(u8, prop, "cx") ||
        std.mem.eql(u8, prop, "cy") ||
        std.mem.eql(u8, prop, "x") ||
        std.mem.eql(u8, prop, "y") ||
        std.mem.eql(u8, prop, "r") ||
        std.mem.eql(u8, prop, "rx") ||
        std.mem.eql(u8, prop, "ry") ||
        std.mem.eql(u8, prop, "baseline-shift") ||
        std.mem.eql(u8, prop, "border-bottom-right-radius") ||
        std.mem.eql(u8, prop, "border-bottom-left-radius") ||
        std.mem.eql(u8, prop, "border-start-start-radius") ||
        std.mem.eql(u8, prop, "border-start-end-radius") ||
        std.mem.eql(u8, prop, "border-end-start-radius") ||
        std.mem.eql(u8, prop, "border-end-end-radius") ||
        std.mem.eql(u8, prop, "background-size");
}

fn isNumberOnlyProperty(prop: []const u8): bool {
    return std.mem.eql(u8, prop, "stroke-miterlimit") ||
        std.mem.eql(u8, prop, "font-size-adjust") ||
        std.mem.eql(u8, prop, "column-count");
}

fn isNumberOrPercentOnlyProperty(prop: []const u8): bool {
    return std.mem.eql(u8, prop, "stroke-opacity") ||
        std.mem.eql(u8, prop, "fill-opacity") ||
        std.mem.eql(u8, prop, "opacity");
}

fn isNumberOrLengthOnlyProperty(prop: []const u8): bool {
    return std.mem.eql(u8, prop, "tab-size");
}

fn isGridTrackProperty(prop: []const u8): bool {
    return std.mem.eql(u8, prop, "grid-auto-columns") ||
        std.mem.eql(u8, prop, "grid-auto-rows") ||
        std.mem.eql(u8, prop, "grid-template-columns") ||
        std.mem.eql(u8, prop, "grid-template-rows");
}

fn isTimeOnlyProperty(prop: []const u8): bool {
    return std.mem.eql(u8, prop, "transition-duration") ||
        std.mem.eql(u8, prop, "transition-delay") ||
        std.mem.eql(u8, prop, "animation-duration") ||
        std.mem.eql(u8, prop, "animation-delay");
}

fn isInvalidNumericForMode(nt: NumericType, mode: u8): bool {
    // mode: 1 = number-only, 2 = number-or-percent, 3 = number-or-length, 4 = grid-track, 5 = time-only
    if (mode == 1) return !isPureNumberType(nt);
    if (mode == 2) return nt.length != 0 || nt.angle != 0 || nt.time != 0 || nt.frequency != 0 || nt.resolution != 0 || nt.flex != 0;
    if (mode == 3) return nt.angle != 0 || nt.time != 0 || nt.frequency != 0 || nt.resolution != 0 || nt.flex != 0 || nt.percent != 0 || nt.percent_hint != -1;
    if (mode == 4) return isPureNumberType(nt) || nt.angle != 0 || nt.time != 0 || nt.frequency != 0 || nt.resolution != 0;
    if (mode == 5) return nt.time != 1 || nt.length != 0 || nt.angle != 0 || nt.frequency != 0 || nt.resolution != 0 || nt.flex != 0 || nt.percent != 0 || nt.percent_hint != -1;
    return false;
}

fn isInvalidMathStrForMode(ctx: *JSContext, s: []const u8, mode: u8): bool {
    const t = trimAscii(s);
    if (!isMathFuncStart(t)) return false;
    const mv = parseCssNumericExpr(ctx, t);
    if (jsIsException(mv)) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
        return false;
    }
    defer JS_FreeValue(ctx, mv);
    if (nt := computeNumericType(mv)) {
        return isInvalidNumericForMode(nt, mode);
    }
    return false;
}

fn isPureNumberType(t: NumericType): bool {
    return t.length == 0 && t.angle == 0 && t.time == 0 &&
        t.frequency == 0 && t.resolution == 0 && t.flex == 0 &&
        t.percent == 0 && t.percent_hint == -1;
}

fn isInvalidLengthMathStr(ctx: *JSContext, s: []const u8): bool {
    const t = trimAscii(s);
    if (!isMathFuncStart(t)) return false;
    const mv = parseCssNumericExpr(ctx, t);
    if (jsIsException(mv)) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
        return false;
    }
    defer JS_FreeValue(ctx, mv);
    if (nt := computeNumericType(mv)) {
        return isPureNumberType(nt) || nt.angle != 0 || nt.time != 0 || nt.frequency != 0 || nt.resolution != 0 || nt.flex != 0;
    }
    return false;
}

fn isPureNumberMathStr(ctx: *JSContext, s: []const u8): bool {
    const t = trimAscii(s);
    if (!isMathFuncStart(t)) return false;
    const mv = parseCssNumericExpr(ctx, t);
    if (jsIsException(mv)) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
        return false;
    }
    defer JS_FreeValue(ctx, mv);
    if (nt := computeNumericType(mv)) {
        return isPureNumberType(nt);
    }
    return false;
}

fn containsVarRef(s: []const u8): bool {
    if (s.len < 4) return false;
    let i: usize = 0;
    while (i + 4 <= s.len) : (i += 1) {
        if ((s[i] == 'v' || s[i] == 'V') &&
            (s[i + 1] == 'a' || s[i + 1] == 'A') &&
            (s[i + 2] == 'r' || s[i + 2] == 'R') &&
            s[i + 3] == '(')
        {
            if (i == 0) return true;
            const prev = s[i - 1];
            const is_ident = (prev >= 'a' && prev <= 'z') || (prev >= 'A' && prev <= 'Z') ||
                (prev >= '0' && prev <= '9') || prev == '-' || prev == '_';
            if (!is_ident) return true;
        }
    }
    return false;
}

fn listPropShorthand(prop: []const u8): ([]const u8)? {
    if (std.mem.startsWith(u8, prop, "transition-")) return "transition";
    if (std.mem.startsWith(u8, prop, "animation-")) return "animation";
    if (std.mem.startsWith(u8, prop, "background-")) return "background";
    if (std.mem.startsWith(u8, prop, "mask-")) return "mask";
    return null;
}

fn checkCssSupportsValue(ctx: *JSContext, prop: []const u8, val_text: []const u8): bool {
    if (std.mem.startsWith(u8, prop, "--")) return true;
    if (!isValidPropIdent(prop)) return false;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const valid_fn = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_isValidCssValue") };
    defer JS_FreeValue(ctx, valid_fn);
    if (JS_IsFunction(ctx, valid_fn)) {
        const pval = jsNewString(ctx, prop);
        const vval = jsNewString(ctx, val_text);
        defer JS_FreeValue(ctx, pval);
        defer JS_FreeValue(ctx, vval);
        let sargs: [2]JSValue = [pval, vval];
        const res = unsafe { JS_Call(ctx, valid_fn, g, 2, @ptrCast(&sargs[0])) };
        if (jsIsException(res)) {
            const exc = JS_GetException(ctx);
            JS_FreeValue(ctx, exc);
            return false;
        }
        const ok = jsToBool(ctx, res);
        JS_FreeValue(ctx, res);
        return ok;
    }
    const css_obj = unsafe { JS_GetPropertyStr(ctx, g, "CSS") };
    defer JS_FreeValue(ctx, css_obj);
    if (!jsIsUndefined(css_obj)) {
        const sup_fn = unsafe { JS_GetPropertyStr(ctx, css_obj, "supports") };
        defer JS_FreeValue(ctx, sup_fn);
        if (JS_IsFunction(ctx, sup_fn)) {
            const pval = jsNewString(ctx, prop);
            const vval = jsNewString(ctx, val_text);
            defer JS_FreeValue(ctx, pval);
            defer JS_FreeValue(ctx, vval);
            let sargs: [2]JSValue = [pval, vval];
            const res = unsafe { JS_Call(ctx, sup_fn, css_obj, 2, @ptrCast(&sargs[0])) };
            if (jsIsException(res)) {
                const exc = JS_GetException(ctx);
                JS_FreeValue(ctx, exc);
                return false;
            }
            const ok = jsToBool(ctx, res);
            JS_FreeValue(ctx, res);
            return ok;
        }
    }
    return true;
}

fn normalizePropertyName(raw: []const u8, alloc: std.mem.Allocator): []u8 {
    let out = dupStr(raw);
    if (!std.mem.startsWith(u8, out, "--")) {
        let ci: usize = 0;
        while (ci < out.len) : (ci += 1) {
            out[ci] = std.ascii.toLower(out[ci]);
        }
    }
    * = alloc;
    return out;
}

fn isValidPropIdent(prop: []const u8): bool {
    if (prop.len == 0) return false;
    if (std.mem.startsWith(u8, prop, "--")) return true;
    const c0 = prop[0];
    if (!((c0 >= 'a' && c0 <= 'z') || (c0 >= 'A' && c0 <= 'Z') || c0 == '-')) return false;
    for (c of prop) {
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-')) return false;
    }
    return true;
}

fn hasTopLevelSemicolon(text: []const u8): bool {
    let depth: i32 = 0;
    let quote: u8 = 0;
    let i: usize = 0;
    while (i < text.len) : (i += 1) {
        const c = text[i];
        if (quote != 0) {
            if (c == '\\') i += 1
            else if (c == quote) quote = 0;
        } else if (c == '"' || c == '\'') {
            quote = c;
        } else if (c == '(') {
            depth += 1;
        } else if (c == ')') {
            depth -= 1;
        } else if (c == ';' && depth == 0) {
            return true;
        }
    }
    return false;
}

fn hasTopLevelImportant(text: []const u8): bool {
    let depth: i32 = 0;
    let quote: u8 = 0;
    let bang: isize = -1;
    let i: usize = 0;
    while (i < text.len) : (i += 1) {
        const c = text[i];
        if (quote != 0) {
            if (c == '\\') i += 1
            else if (c == quote) quote = 0;
        } else if (c == '"' || c == '\'') {
            quote = c;
        } else if (c == '(') {
            depth += 1;
        } else if (c == ')') {
            depth -= 1;
        } else if (c == '!' && depth == 0) {
            bang = @intCast(i);
        }
    }
    if (bang < 0) return false;
    const tail = trimAscii(text[@as(usize, @intCast(bang + 1))..]);
    return std.ascii.eqlIgnoreCase(tail, "important");
}

fn splitTopLevelCommas(text: []const u8, alloc: std.mem.Allocator): std.ArrayListUnmanaged([]const u8) {
    let out = std.ArrayListUnmanaged([]const u8).empty;
    let start: usize = 0;
    let depth: i32 = 0;
    let quote: u8 = 0;
    let i: usize = 0;
    while (i < text.len) : (i += 1) {
        const c = text[i];
        if (quote != 0) {
            if (c == '\\') i += 1
            else if (c == quote) quote = 0;
        } else if (c == '"' || c == '\'') {
            quote = c;
        } else if (c == '(') {
            depth += 1;
        } else if (c == ')') {
            depth -= 1;
        } else if (c == ',' && depth == 0) {
            out.append(alloc, trimAscii(text[start..i])) catch {};
            start = i + 1;
        }
    }
    out.append(alloc, trimAscii(text[start..])) catch {};
    return out;
}

fn setAssociatedProperty(ctx: *JSContext, val: JSValue, prop: []const u8) {
    if (ptr := JS_GetOpaque(val, g_css_style_value_class_id)) {
        const d = unsafe { @as(*CssStyleValueData, @ptrCast(ptr)) };
        freeStr(d.associated_property); d.associated_property = dupStr(prop); d.has_assoc = true; return;
    }
    if (ptr := JS_GetOpaque(val, g_css_image_value_class_id)) {
        const d = unsafe { @as(*CssStyleValueData, @ptrCast(ptr)) };
        freeStr(d.associated_property); d.associated_property = dupStr(prop); d.has_assoc = true; return;
    }
    if (ptr := JS_GetOpaque(val, g_css_keyword_value_class_id)) {
        const d = unsafe { @as(*CssStyleValueData, @ptrCast(ptr)) };
        freeStr(d.associated_property); d.associated_property = dupStr(prop); d.has_assoc = true; return;
    }
    if (ptr := JS_GetOpaque(val, g_css_unit_value_class_id)) {
        const d = unsafe { @as(*CssUnitValueData, @ptrCast(ptr)) };
        freeStr(d.associated_property); d.associated_property = dupStr(prop); d.has_assoc = true; return;
    }
    if (ptr := JS_GetOpaque(val, g_css_unparsed_value_class_id)) {
        const d = unsafe { @as(*CssUnparsedData, @ptrCast(ptr)) };
        freeStr(d.associated_property); d.associated_property = dupStr(prop); d.has_assoc = true; return;
    }
    const tv_raw = unwrapTransformTarget(ctx, val);
    if (!jsIsUndefined(tv_raw)) {
        if (ptr := JS_GetOpaque(tv_raw, g_css_transform_value_class_id)) {
            const d = unsafe { @as(*CssTransformValueData, @ptrCast(ptr)) };
            freeStr(d.associated_property); d.associated_property = dupStr(prop); d.has_assoc = true;
        }
        if (tv_raw.u.uint64 != val.u.uint64) JS_FreeValue(ctx, tv_raw);
        return;
    }
    let vptr: *!? = JS_GetOpaque(val, g_css_math_sum_class_id);
    if (vptr == null) vptr = JS_GetOpaque(val, g_css_math_product_class_id);
    if (vptr == null) vptr = JS_GetOpaque(val, g_css_math_min_class_id);
    if (vptr == null) vptr = JS_GetOpaque(val, g_css_math_max_class_id);
    if (vptr != null) {
        const d = unsafe { @as(*CssMathVariadicData, @ptrCast(vptr.?)) };
        freeStr(d.associated_property); d.associated_property = dupStr(prop); d.has_assoc = true; return;
    }
    let uptr: *!? = JS_GetOpaque(val, g_css_math_negate_class_id);
    if (uptr == null) uptr = JS_GetOpaque(val, g_css_math_invert_class_id);
    if (uptr != null) {
        const d = unsafe { @as(*CssMathUnaryData, @ptrCast(uptr.?)) };
        freeStr(d.associated_property); d.associated_property = dupStr(prop); d.has_assoc = true; return;
    }
    if (ptr := JS_GetOpaque(val, g_css_math_clamp_class_id)) {
        const d = unsafe { @as(*CssMathClampData, @ptrCast(ptr)) };
        freeStr(d.associated_property); d.associated_property = dupStr(prop); d.has_assoc = true;
    }
}

fn getAssociatedProperty(ctx: *JSContext, val: JSValue): ([]const u8)? {
    if (ptr := JS_GetOpaque(val, g_css_style_value_class_id)) { const d = unsafe { @as(*CssStyleValueData, @ptrCast(ptr)) }; return if (d.has_assoc) d.associated_property else null; }
    if (ptr := JS_GetOpaque(val, g_css_image_value_class_id)) { const d = unsafe { @as(*CssStyleValueData, @ptrCast(ptr)) }; return if (d.has_assoc) d.associated_property else null; }
    if (ptr := JS_GetOpaque(val, g_css_keyword_value_class_id)) { const d = unsafe { @as(*CssStyleValueData, @ptrCast(ptr)) }; return if (d.has_assoc) d.associated_property else null; }
    if (ptr := JS_GetOpaque(val, g_css_unit_value_class_id)) { const d = unsafe { @as(*CssUnitValueData, @ptrCast(ptr)) }; return if (d.has_assoc) d.associated_property else null; }
    if (ptr := JS_GetOpaque(val, g_css_unparsed_value_class_id)) { const d = unsafe { @as(*CssUnparsedData, @ptrCast(ptr)) }; return if (d.has_assoc) d.associated_property else null; }
    const tv_raw = unwrapTransformTarget(ctx, val);
    if (!jsIsUndefined(tv_raw)) {
        const res = if (ptr := JS_GetOpaque(tv_raw, g_css_transform_value_class_id)) gap_blk: {
            const d = unsafe { @as(*CssTransformValueData, @ptrCast(ptr)) };
            break :gap_blk if (d.has_assoc) d.associated_property else null;
        } else null;
        if (tv_raw.u.uint64 != val.u.uint64) JS_FreeValue(ctx, tv_raw);
        return res;
    }
    let vptr: *!? = JS_GetOpaque(val, g_css_math_sum_class_id);
    if (vptr == null) vptr = JS_GetOpaque(val, g_css_math_product_class_id);
    if (vptr == null) vptr = JS_GetOpaque(val, g_css_math_min_class_id);
    if (vptr == null) vptr = JS_GetOpaque(val, g_css_math_max_class_id);
    if (vptr != null) { const d = unsafe { @as(*CssMathVariadicData, @ptrCast(vptr.?)) }; return if (d.has_assoc) d.associated_property else null; }
    let uptr: *!? = JS_GetOpaque(val, g_css_math_negate_class_id);
    if (uptr == null) uptr = JS_GetOpaque(val, g_css_math_invert_class_id);
    if (uptr != null) { const d = unsafe { @as(*CssMathUnaryData, @ptrCast(uptr.?)) }; return if (d.has_assoc) d.associated_property else null; }
    if (ptr := JS_GetOpaque(val, g_css_math_clamp_class_id)) { const d = unsafe { @as(*CssMathClampData, @ptrCast(ptr)) }; return if (d.has_assoc) d.associated_property else null; }
    return null;
}

fn isAnyCssStyleValue(ctx: *JSContext, val: JSValue): bool {
    if (val.tag != JS_TAG_OBJECT) return false;
    if (JS_GetOpaque(val, g_css_style_value_class_id) != null ||
        JS_GetOpaque(val, g_css_image_value_class_id) != null ||
        JS_GetOpaque(val, g_css_keyword_value_class_id) != null ||
        JS_GetOpaque(val, g_css_numeric_value_class_id) != null ||
        JS_GetOpaque(val, g_css_unit_value_class_id) != null ||
        JS_GetOpaque(val, g_css_math_value_class_id) != null ||
        JS_GetOpaque(val, g_css_math_sum_class_id) != null ||
        JS_GetOpaque(val, g_css_math_product_class_id) != null ||
        JS_GetOpaque(val, g_css_math_negate_class_id) != null ||
        JS_GetOpaque(val, g_css_math_invert_class_id) != null ||
        JS_GetOpaque(val, g_css_math_min_class_id) != null ||
        JS_GetOpaque(val, g_css_math_max_class_id) != null ||
        JS_GetOpaque(val, g_css_math_clamp_class_id) != null ||
        JS_GetOpaque(val, g_css_color_value_class_id) != null ||
        JS_GetOpaque(val, g_css_rgb_class_id) != null ||
        JS_GetOpaque(val, g_css_hsl_class_id) != null ||
        JS_GetOpaque(val, g_css_hwb_class_id) != null ||
        JS_GetOpaque(val, g_css_lab_class_id) != null ||
        JS_GetOpaque(val, g_css_lch_class_id) != null ||
        JS_GetOpaque(val, g_css_oklab_class_id) != null ||
        JS_GetOpaque(val, g_css_oklch_class_id) != null ||
        JS_GetOpaque(val, g_css_color_class_id) != null ||
        JS_GetOpaque(val, g_css_unparsed_value_class_id) != null ||
        JS_GetOpaque(val, g_css_transform_value_class_id) != null)
    {
        return true;
    }
    const tv_raw = unwrapTransformTarget(ctx, val);
    if (!jsIsUndefined(tv_raw)) {
        if (tv_raw.u.uint64 != val.u.uint64) JS_FreeValue(ctx, tv_raw);
        return true;
    }
    return false;
}

fn cloneTransformComponent(ctx: *JSContext, val: JSValue): JSValue {
    if (ptr := JS_GetOpaque(val, g_css_translate_class_id)) {
        const d = unsafe { @as(*CssTranslateData, @ptrCast(ptr)) };
        const alloc = std.heap.c_allocator;
        let nd = alloc.create(CssTranslateData) catch return jsException();
        nd.* = CssTranslateData { is2D: d.is2D, x: cloneCssStyleValue(ctx, d.x), y: cloneCssStyleValue(ctx, d.y), z: cloneCssStyleValue(ctx, d.z) };
        const obj = JS_NewObjectClass(ctx, g_css_translate_class_id);
        * = JS_SetOpaque(obj, nd);
        return obj;
    }
    if (ptr := JS_GetOpaque(val, g_css_rotate_class_id)) {
        const d = unsafe { @as(*CssRotateData, @ptrCast(ptr)) };
        const alloc = std.heap.c_allocator;
        let nd = alloc.create(CssRotateData) catch return jsException();
        nd.* = CssRotateData { is2D: d.is2D, x: cloneCssStyleValue(ctx, d.x), y: cloneCssStyleValue(ctx, d.y), z: cloneCssStyleValue(ctx, d.z), angle: cloneCssStyleValue(ctx, d.angle) };
        const obj = JS_NewObjectClass(ctx, g_css_rotate_class_id);
        * = JS_SetOpaque(obj, nd);
        return obj;
    }
    if (ptr := JS_GetOpaque(val, g_css_scale_class_id)) {
        const d = unsafe { @as(*CssScaleData, @ptrCast(ptr)) };
        const alloc = std.heap.c_allocator;
        let nd = alloc.create(CssScaleData) catch return jsException();
        nd.* = CssScaleData { is2D: d.is2D, x: cloneCssStyleValue(ctx, d.x), y: cloneCssStyleValue(ctx, d.y), z: cloneCssStyleValue(ctx, d.z) };
        const obj = JS_NewObjectClass(ctx, g_css_scale_class_id);
        * = JS_SetOpaque(obj, nd);
        return obj;
    }
    if (ptr := JS_GetOpaque(val, g_css_skew_class_id)) {
        const d = unsafe { @as(*CssSkewData, @ptrCast(ptr)) };
        const alloc = std.heap.c_allocator;
        let nd = alloc.create(CssSkewData) catch return jsException();
        nd.* = CssSkewData { ax: cloneCssStyleValue(ctx, d.ax), ay: cloneCssStyleValue(ctx, d.ay) };
        const obj = JS_NewObjectClass(ctx, g_css_skew_class_id);
        * = JS_SetOpaque(obj, nd);
        return obj;
    }
    if (ptr := JS_GetOpaque(val, g_css_skew_x_class_id)) {
        const d = unsafe { @as(*CssSkew1Data, @ptrCast(ptr)) };
        const alloc = std.heap.c_allocator;
        let nd = alloc.create(CssSkew1Data) catch return jsException();
        nd.* = CssSkew1Data { a: cloneCssStyleValue(ctx, d.a) };
        const obj = JS_NewObjectClass(ctx, g_css_skew_x_class_id);
        * = JS_SetOpaque(obj, nd);
        return obj;
    }
    if (ptr := JS_GetOpaque(val, g_css_skew_y_class_id)) {
        const d = unsafe { @as(*CssSkew1Data, @ptrCast(ptr)) };
        const alloc = std.heap.c_allocator;
        let nd = alloc.create(CssSkew1Data) catch return jsException();
        nd.* = CssSkew1Data { a: cloneCssStyleValue(ctx, d.a) };
        const obj = JS_NewObjectClass(ctx, g_css_skew_y_class_id);
        * = JS_SetOpaque(obj, nd);
        return obj;
    }
    if (ptr := JS_GetOpaque(val, g_css_perspective_class_id)) {
        const d = unsafe { @as(*CssPerspectiveData, @ptrCast(ptr)) };
        const alloc = std.heap.c_allocator;
        let nd = alloc.create(CssPerspectiveData) catch return jsException();
        nd.* = CssPerspectiveData { length: cloneCssStyleValue(ctx, d.length) };
        const obj = JS_NewObjectClass(ctx, g_css_perspective_class_id);
        * = JS_SetOpaque(obj, nd);
        return obj;
    }
    if (ptr := JS_GetOpaque(val, g_css_matrix_comp_class_id)) {
        const d = unsafe { @as(*CssMatrixCompData, @ptrCast(ptr)) };
        const alloc = std.heap.c_allocator;
        const m_clone = if (mp := tryGetMatrixPtr(d.matrix)) makeMatrixInstance(ctx, g_dommatrix_class_id, mp.values, mp.is2D) else JS_DupValue(ctx, d.matrix);
        let nd = alloc.create(CssMatrixCompData) catch return jsException();
        nd.* = CssMatrixCompData { is2D: d.is2D, matrix: m_clone };
        const obj = JS_NewObjectClass(ctx, g_css_matrix_comp_class_id);
        * = JS_SetOpaque(obj, nd);
        return obj;
    }
    return JS_DupValue(ctx, val);
}

fn cloneCssStyleValue(ctx: *JSContext, val: JSValue): JSValue {
    if (val.tag != JS_TAG_OBJECT) return JS_DupValue(ctx, val);
    if (ptr := JS_GetOpaque(val, g_css_unit_value_class_id)) {
        const d = unsafe { @as(*CssUnitValueData, @ptrCast(ptr)) };
        return makeUnitValueInstance(ctx, d.value, d.unit);
    }
    if (ptr := JS_GetOpaque(val, g_css_keyword_value_class_id)) {
        const d = unsafe { @as(*CssStyleValueData, @ptrCast(ptr)) };
        return makeStyleValueInstance(ctx, g_css_keyword_value_class_id, d.css_text, null);
    }
    if (ptr := JS_GetOpaque(val, g_css_style_value_class_id)) {
        const d = unsafe { @as(*CssStyleValueData, @ptrCast(ptr)) };
        return makeStyleValueInstance(ctx, g_css_style_value_class_id, d.css_text, null);
    }
    if (ptr := JS_GetOpaque(val, g_css_image_value_class_id)) {
        const d = unsafe { @as(*CssStyleValueData, @ptrCast(ptr)) };
        return makeStyleValueInstance(ctx, g_css_image_value_class_id, d.css_text, null);
    }
    const var_cids: [4]u32 = [g_css_math_sum_class_id, g_css_math_product_class_id, g_css_math_min_class_id, g_css_math_max_class_id];
    for (vcid of var_cids) {
        if (ptr := JS_GetOpaque(val, vcid)) {
            const d = unsafe { @as(*CssMathVariadicData, @ptrCast(ptr)) };
            if (aptr := JS_GetOpaque(d.values_obj, g_css_numeric_array_class_id)) {
                const ad = unsafe { @as(*CssNumericArrayData, @ptrCast(aptr)) };
                const alloc = std.heap.c_allocator;
                let list = std.ArrayListUnmanaged(JSValue).empty;
                defer { for (it of list.items) JS_FreeValue(ctx, it); list.deinit(alloc); }
                for (it of ad.items) list.append(alloc, cloneCssStyleValue(ctx, it)) catch return jsException();
                return makeMathVariadicInstance(ctx, vcid, d.operator, list.items, vcid == g_css_math_product_class_id);
            }
        }
    }
    const un_cids: [2]u32 = [g_css_math_negate_class_id, g_css_math_invert_class_id];
    for (ucid of un_cids) {
        if (ptr := JS_GetOpaque(val, ucid)) {
            const d = unsafe { @as(*CssMathUnaryData, @ptrCast(ptr)) };
            const cv = cloneCssStyleValue(ctx, d.value_obj);
            defer JS_FreeValue(ctx, cv);
            return makeMathUnaryInstance(ctx, ucid, d.operator, cv);
        }
    }
    if (ptr := JS_GetOpaque(val, g_css_math_clamp_class_id)) {
        const d = unsafe { @as(*CssMathClampData, @ptrCast(ptr)) };
        const lo = cloneCssStyleValue(ctx, d.lower_obj); defer JS_FreeValue(ctx, lo);
        const mi = cloneCssStyleValue(ctx, d.value_obj); defer JS_FreeValue(ctx, mi);
        const up = cloneCssStyleValue(ctx, d.upper_obj); defer JS_FreeValue(ctx, up);
        return makeMathClampInstance(ctx, lo, mi, up);
    }
    if (ptr := JS_GetOpaque(val, g_css_unparsed_value_class_id)) {
        const d = unsafe { @as(*CssUnparsedData, @ptrCast(ptr)) };
        const alloc = std.heap.c_allocator;
        let list = std.ArrayListUnmanaged(JSValue).empty;
        defer { for (it of list.items) JS_FreeValue(ctx, it); list.deinit(alloc); }
        for (it of d.items) list.append(alloc, cloneCssStyleValue(ctx, it)) catch return jsException();
        return makeUnparsedInstance(ctx, list.items);
    }
    if (ptr := JS_GetOpaque(val, g_css_color_class_id)) {
        const d = unsafe { @as(*CssColorData, @ptrCast(ptr)) };
        const alloc = std.heap.c_allocator;
        const len_v = unsafe { JS_GetPropertyStr(ctx, d.channels, "length") };
        defer JS_FreeValue(ctx, len_v);
        let len_i: i32 = 0;
        * = JS_ToInt32(ctx, &len_i, len_v);
        const ch_raw = JS_NewArray(ctx);
        let i: u32 = 0;
        while (i < @as(u32, @intCast(len_i))) : (i += 1) {
            const el = JS_GetPropertyUint32(ctx, d.channels, i);
            const cel = cloneCssStyleValue(ctx, el);
            JS_FreeValue(ctx, el);
            * = JS_SetPropertyUint32(ctx, ch_raw, i, cel);
        }
        const ch_arr = wrapColorChannelsProxy(ctx, ch_raw);
        JS_FreeValue(ctx, ch_raw);
        let nd = alloc.create(CssColorData) catch return jsException();
        nd.* = CssColorData {
            color_space: cloneCssStyleValue(ctx, d.color_space),
            channels: ch_arr,
            alpha: cloneCssStyleValue(ctx, d.alpha),
        };
        const obj = JS_NewObjectClass(ctx, g_css_color_class_id);
        * = JS_SetOpaque(obj, nd);
        preventExtensionsObj(ctx, obj);
        return obj;
    }
    const tv_raw = unwrapTransformTarget(ctx, val);
    if (!jsIsUndefined(tv_raw)) {
        const res = if (ptr := JS_GetOpaque(tv_raw, g_css_transform_value_class_id)) ctv_blk: {
            const d = unsafe { @as(*CssTransformValueData, @ptrCast(ptr)) };
            const alloc = std.heap.c_allocator;
            let list = std.ArrayListUnmanaged(JSValue).empty;
            defer { for (it of list.items) JS_FreeValue(ctx, it); list.deinit(alloc); }
            for (it of d.items) list.append(alloc, cloneTransformComponent(ctx, it)) catch break :ctv_blk JS_DupValue(ctx, val);
            break :ctv_blk makeTransformValueInstance(ctx, list.items);
        } else JS_DupValue(ctx, val);
        if (tv_raw.u.uint64 != val.u.uint64) JS_FreeValue(ctx, tv_raw);
        return res;
    }
    return JS_DupValue(ctx, val);
}

fn isKeywordIdent(s: []const u8): bool {
    if (s.len == 0) return false;
    const c0 = s[0];
    if (!((c0 >= 'a' && c0 <= 'z') || (c0 >= 'A' && c0 <= 'Z') || c0 == '_' || c0 == '-')) return false;
    for (c of s) {
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-')) return false;
    }
    return true;
}

fn parseTransformArgVal(ctx: *JSContext, s: []const u8): JSValue {
    const t = trimAscii(s);
    if (lit := parseNumericLiteral(t)) {
        return makeUnitValueInstance(ctx, lit.val, lit.unit);
    }
    if (isMathFuncStart(t)) {
        const mv = parseCssNumericExpr(ctx, t);
        if (jsIsException(mv)) {
            const exc = JS_GetException(ctx);
            JS_FreeValue(ctx, exc);
            return jsUndefined();
        }
        return mv;
    }
    if (isKeywordIdent(t)) {
        return makeStyleValueInstance(ctx, g_css_keyword_value_class_id, t, null);
    }
    return jsUndefined();
}

fn callGlobalCtor(ctx: *JSContext, g: JSValue, name: [*:0]const u8, args: []JSValue): JSValue {
    const ctor = unsafe { JS_GetPropertyStr(ctx, g, name) };
    defer JS_FreeValue(ctx, ctor);
    if (!JS_IsFunction(ctx, ctor)) return jsUndefined();
    const res = unsafe { JS_CallConstructor(ctx, ctor, @intCast(args.len), @ptrCast(args.ptr)) };
    if (jsIsException(res)) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
        return jsUndefined();
    }
    return res;
}

fn parseTransformCssValue(ctx: *JSContext, prop: []const u8, text: []const u8): JSValue {
    const alloc = std.heap.c_allocator;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);

    let comps = std.ArrayListUnmanaged(JSValue).empty;
    defer {
        for (c of comps.items) JS_FreeValue(ctx, c);
        comps.deinit(alloc);
    }

    let pos: usize = 0;
    while (pos < text.len) {
        while (pos < text.len && std.ascii.isWhitespace(text[pos])) : (pos += 1) {}
        if (pos >= text.len) break;

        const fn_start = pos;
        while (pos < text.len && text[pos] != '(' && !std.ascii.isWhitespace(text[pos])) : (pos += 1) {}
        if (pos == fn_start || pos >= text.len || text[pos] != '(') return jsUndefined();
        const fn_name = text[fn_start..pos];
        pos += 1; // skip '('

        const args_start = pos;
        let depth: i32 = 1;
        while (pos < text.len && depth > 0) : (pos += 1) {
            if (text[pos] == '(') depth += 1
            else if (text[pos] == ')') depth -= 1;
        }
        if (depth != 0) return jsUndefined();
        const args_str = text[args_start .. pos - 1];

        let raw_parts = splitTopLevelCommas(args_str, alloc);
        defer raw_parts.deinit(alloc);

        let args_js = std.ArrayListUnmanaged(JSValue).empty;
        defer {
            for (a of args_js.items) JS_FreeValue(ctx, a);
            args_js.deinit(alloc);
        }
        for (p of raw_parts.items) {
            const av = parseTransformArgVal(ctx, p);
            if (jsIsUndefined(av)) return jsUndefined();
            args_js.append(alloc, av) catch return jsUndefined();
        }

        let name_buf: [32]u8 = undefined;
        if (fn_name.len > name_buf.len) return jsUndefined();
        const lower_fn = toLowerBuf(fn_name, &name_buf);

        let comp = jsUndefined();
        if (std.mem.eql(u8, lower_fn, "translate")) {
            if (args_js.items.len == 1) {
                const z = makeUnitValueInstance(ctx, 0.0, "px");
                defer JS_FreeValue(ctx, z);
                let call_args: [2]JSValue = [args_js.items[0], z];
                comp = callGlobalCtor(ctx, g, "CSSTranslate", call_args[0..2]);
            } else if (args_js.items.len == 2) {
                comp = callGlobalCtor(ctx, g, "CSSTranslate", args_js.items);
            }
        } else if (std.mem.eql(u8, lower_fn, "translatex") && args_js.items.len == 1) {
            const z = makeUnitValueInstance(ctx, 0.0, "px");
            defer JS_FreeValue(ctx, z);
            let call_args: [2]JSValue = [args_js.items[0], z];
            comp = callGlobalCtor(ctx, g, "CSSTranslate", call_args[0..2]);
        } else if (std.mem.eql(u8, lower_fn, "translatey") && args_js.items.len == 1) {
            const z = makeUnitValueInstance(ctx, 0.0, "px");
            defer JS_FreeValue(ctx, z);
            let call_args: [2]JSValue = [z, args_js.items[0]];
            comp = callGlobalCtor(ctx, g, "CSSTranslate", call_args[0..2]);
        } else if (std.mem.eql(u8, lower_fn, "translatez") && args_js.items.len == 1) {
            const z = makeUnitValueInstance(ctx, 0.0, "px");
            defer JS_FreeValue(ctx, z);
            let call_args: [3]JSValue = [z, z, args_js.items[0]];
            comp = callGlobalCtor(ctx, g, "CSSTranslate", call_args[0..3]);
        } else if (std.mem.eql(u8, lower_fn, "translate3d") && args_js.items.len == 3) {
            comp = callGlobalCtor(ctx, g, "CSSTranslate", args_js.items);
        } else if (std.mem.eql(u8, lower_fn, "rotate") && args_js.items.len == 1) {
            comp = callGlobalCtor(ctx, g, "CSSRotate", args_js.items);
        } else if (std.mem.eql(u8, lower_fn, "rotatex") && args_js.items.len == 1) {
            const one = jsInt(1);
            const zero = jsInt(0);
            let call_args: [4]JSValue = [one, zero, zero, args_js.items[0]];
            comp = callGlobalCtor(ctx, g, "CSSRotate", call_args[0..4]);
        } else if (std.mem.eql(u8, lower_fn, "rotatey") && args_js.items.len == 1) {
            const one = jsInt(1);
            const zero = jsInt(0);
            let call_args: [4]JSValue = [zero, one, zero, args_js.items[0]];
            comp = callGlobalCtor(ctx, g, "CSSRotate", call_args[0..4]);
        } else if (std.mem.eql(u8, lower_fn, "rotatez") && args_js.items.len == 1) {
            const one = jsInt(1);
            const zero = jsInt(0);
            let call_args: [4]JSValue = [zero, zero, one, args_js.items[0]];
            comp = callGlobalCtor(ctx, g, "CSSRotate", call_args[0..4]);
        } else if (std.mem.eql(u8, lower_fn, "rotate3d") && args_js.items.len == 4) {
            comp = callGlobalCtor(ctx, g, "CSSRotate", args_js.items);
        } else if (std.mem.eql(u8, lower_fn, "scale")) {
            if (args_js.items.len == 1) {
                let call_args: [2]JSValue = [args_js.items[0], args_js.items[0]];
                comp = callGlobalCtor(ctx, g, "CSSScale", call_args[0..2]);
            } else if (args_js.items.len == 2) {
                comp = callGlobalCtor(ctx, g, "CSSScale", args_js.items);
            }
        } else if (std.mem.eql(u8, lower_fn, "scalex") && args_js.items.len == 1) {
            const one = jsInt(1);
            let call_args: [2]JSValue = [args_js.items[0], one];
            comp = callGlobalCtor(ctx, g, "CSSScale", call_args[0..2]);
        } else if (std.mem.eql(u8, lower_fn, "scaley") && args_js.items.len == 1) {
            const one = jsInt(1);
            let call_args: [2]JSValue = [one, args_js.items[0]];
            comp = callGlobalCtor(ctx, g, "CSSScale", call_args[0..2]);
        } else if (std.mem.eql(u8, lower_fn, "scalez") && args_js.items.len == 1) {
            const one = jsInt(1);
            let call_args: [3]JSValue = [one, one, args_js.items[0]];
            comp = callGlobalCtor(ctx, g, "CSSScale", call_args[0..3]);
        } else if (std.mem.eql(u8, lower_fn, "scale3d") && args_js.items.len == 3) {
            comp = callGlobalCtor(ctx, g, "CSSScale", args_js.items);
        } else if (std.mem.eql(u8, lower_fn, "skew")) {
            if (args_js.items.len == 1) {
                const z = makeUnitValueInstance(ctx, 0.0, "deg");
                defer JS_FreeValue(ctx, z);
                let call_args: [2]JSValue = [args_js.items[0], z];
                comp = callGlobalCtor(ctx, g, "CSSSkew", call_args[0..2]);
            } else if (args_js.items.len == 2) {
                comp = callGlobalCtor(ctx, g, "CSSSkew", args_js.items);
            }
        } else if (std.mem.eql(u8, lower_fn, "skewx") && args_js.items.len == 1) {
            comp = callGlobalCtor(ctx, g, "CSSSkewX", args_js.items);
        } else if (std.mem.eql(u8, lower_fn, "skewy") && args_js.items.len == 1) {
            comp = callGlobalCtor(ctx, g, "CSSSkewY", args_js.items);
        } else if (std.mem.eql(u8, lower_fn, "perspective") && args_js.items.len == 1) {
            comp = callGlobalCtor(ctx, g, "CSSPerspective", args_js.items);
        } else if ((std.mem.eql(u8, lower_fn, "matrix") && args_js.items.len == 6) ||
                   (std.mem.eql(u8, lower_fn, "matrix3d") && args_js.items.len == 16)) {
            const jarr = JS_NewArray(ctx);
            let mi: u32 = 0;
            for (av of args_js.items) {
                const v_prop = unsafe { JS_GetPropertyStr(ctx, av, "value") };
                * = JS_SetPropertyUint32(ctx, jarr, mi, v_prop);
                mi += 1;
            }
            let mat_args: [1]JSValue = [jarr];
            const mat = callGlobalCtor(ctx, g, "DOMMatrix", mat_args[0..1]);
            JS_FreeValue(ctx, jarr);
            if (!jsIsUndefined(mat)) {
                let mc_args: [1]JSValue = [mat];
                comp = callGlobalCtor(ctx, g, "CSSMatrixComponent", mc_args[0..1]);
                JS_FreeValue(ctx, mat);
            }
        }

        if (jsIsUndefined(comp)) return jsUndefined();
        comps.append(alloc, comp) catch {
            JS_FreeValue(ctx, comp);
            return jsUndefined();
        };
    }

    if (comps.items.len == 0) return jsUndefined();
    const tv = makeTransformValueInstance(ctx, comps.items);
    if (!jsIsException(tv)) setAssociatedProperty(ctx, tv, prop);
    return tv;
}

fn stripBgSizeSingleAuto(s: []const u8): []const u8 {
    if (s.len <= 5) return s;
    const tail = s[s.len - 5 ..];
    if (!std.ascii.eqlIgnoreCase(tail, " auto")) return s;
    const first = trimAscii(s[0 .. s.len - 5]);
    if (first.len == 0) return s;
    let depth: i32 = 0;
    for (c of first) {
        if (c == '(') {
            depth += 1;
        } else if (c == ')') {
            if (depth == 0) return s;
            depth -= 1;
        } else if (depth == 0 && (c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == ',')) {
            return s;
        }
    }
    if (depth != 0) return s;
    return first;
}

fn reifyValue(ctx: *JSContext, prop: []const u8, css_text: []const u8, is_computed: bool): JSValue {
    let text = trimAscii(css_text);
    if (text.len == 0) return jsUndefined();
    if (std.mem.eql(u8, prop, "background-size")) {
        text = stripBgSizeSingleAuto(text);
    }

    if (std.mem.eql(u8, prop, "transform") && !std.ascii.eqlIgnoreCase(text, "none")) {
        const tv = parseTransformCssValue(ctx, prop, text);
        if (!jsIsUndefined(tv)) return tv;
    }

    if (std.mem.startsWith(u8, prop, "--")) {
        const sv = jsNewString(ctx, text);
        defer JS_FreeValue(ctx, sv);
        let items: [1]JSValue = [sv];
        const u = makeUnparsedInstance(ctx, items[0..1]);
        setAssociatedProperty(ctx, u, prop);
        return u;
    }

    if (isImageProperty(prop) && text.len >= 4) {
        let pbuf: [4]u8 = undefined;
        if (std.mem.eql(u8, toLowerBuf(text[0..4], &pbuf), "url(")) {
            return makeStyleValueInstance(ctx, g_css_image_value_class_id, text, prop);
        }
    }

    if (text.len >= 5) {
        let vbuf: [4]u8 = undefined;
        if (std.mem.eql(u8, toLowerBuf(text[0..4], &vbuf), "var(") && text[text.len - 1] == ')') {
            const inner = trimAscii(text[4 .. text.len - 1]);
            let vname = inner;
            let fb_val = jsNull();
            if (comma := std.mem.indexOfScalar(u8, inner, ',')) {
                vname = trimAscii(inner[0..comma]);
                const fb_str = trimAscii(inner[comma + 1 ..]);
                const fbs = jsNewString(ctx, fb_str);
                defer JS_FreeValue(ctx, fbs);
                let fitems: [1]JSValue = [fbs];
                fb_val = makeUnparsedInstance(ctx, fitems[0..1]);
            }
            if (isValidCustomPropName(vname)) {
                const alloc = std.heap.c_allocator;
                let vd = alloc.create(CssVarRefData) catch { JS_FreeValue(ctx, fb_val); return jsException(); };
                vd.* = CssVarRefData { variable: dupStr(vname), fallback: fb_val };
                const vobj = JS_NewObjectClass(ctx, g_css_var_ref_class_id);
                if (!jsIsException(vobj)) {
                    * = JS_SetOpaque(vobj, vd);
                    defer JS_FreeValue(ctx, vobj);
                    let uitems: [1]JSValue = [vobj];
                    const u = makeUnparsedInstance(ctx, uitems[0..1]);
                    setAssociatedProperty(ctx, u, prop);
                    return u;
                }
                freeStr(vd.variable); JS_FreeValue(ctx, vd.fallback); alloc.destroy(vd);
            } else {
                JS_FreeValue(ctx, fb_val);
            }
        }
    }

    if (isShorthandProperty(prop) || std.mem.eql(u8, prop, "vertical-align")) {
        if (isCssWideKeyword(text) ||
            (isColorProperty(prop) && std.ascii.eqlIgnoreCase(text, "currentcolor")))
        {
            return makeStyleValueInstance(ctx, g_css_keyword_value_class_id, text, prop);
        }
        return makeStyleValueInstance(ctx, g_css_style_value_class_id, text, prop);
    }

    if (lit := parseNumericLiteral(text)) {
        const uv_val = if (is_computed && isNonNegativeProperty(prop) && lit.val < 0.0) 0.0 else lit.val;
        const uv = makeUnitValueInstance(ctx, uv_val, lit.unit);
        if (!is_computed && needsCalcWrapForProperty(prop, lit.val, lit.unit) && !jsIsException(uv)) {
            let items: [1]JSValue = [uv];
            const sum_obj = makeMathVariadicInstance(ctx, g_css_math_sum_class_id, "sum", items[0..1], false);
            JS_FreeValue(ctx, uv);
            if (!jsIsException(sum_obj)) {
                setAssociatedProperty(ctx, sum_obj, prop);
                return sum_obj;
            }
        }
        setAssociatedProperty(ctx, uv, prop);
        return uv;
    }

    if (isMathFuncStart(text)) {
        const mv = parseCssNumericExpr(ctx, text);
        if (!jsIsException(mv)) {
            setAssociatedProperty(ctx, mv, prop);
            return mv;
        }
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
    }

    if (comma := std.mem.indexOfScalar(u8, text, ',')) {
        const first = trimAscii(text[0..comma]);
        if (lit := parseNumericLiteral(first)) {
            const uv = makeUnitValueInstance(ctx, lit.val, lit.unit);
            setAssociatedProperty(ctx, uv, prop);
            return uv;
        }
    }

    if (isKeywordIdent(text)) {
        if (isCssWideKeyword(text)) {
            return makeStyleValueInstance(ctx, g_css_keyword_value_class_id, text, prop);
        }
        if (isColorProperty(prop)) {
            if (std.ascii.eqlIgnoreCase(text, "currentcolor") ||
                (std.ascii.eqlIgnoreCase(text, "auto") && (std.mem.eql(u8, prop, "accent-color") || std.mem.eql(u8, prop, "caret-color") || std.mem.eql(u8, prop, "outline-color"))) ||
                (std.ascii.eqlIgnoreCase(text, "invert") && std.mem.eql(u8, prop, "outline-color"))) {
                return makeStyleValueInstance(ctx, g_css_keyword_value_class_id, text, prop);
            }
            return makeStyleValueInstance(ctx, g_css_style_value_class_id, text, prop);
        }
        if (std.mem.eql(u8, prop, "font-family") || std.mem.eql(u8, prop, "vertical-align")) {
            return makeStyleValueInstance(ctx, g_css_style_value_class_id, text, prop);
        }
        if (std.mem.eql(u8, prop, "transition-property") && !std.ascii.eqlIgnoreCase(text, "none")) {
            return makeStyleValueInstance(ctx, g_css_style_value_class_id, text, prop);
        }
        if (std.mem.eql(u8, prop, "will-change") && !std.ascii.eqlIgnoreCase(text, "auto")) {
            return makeStyleValueInstance(ctx, g_css_style_value_class_id, text, prop);
        }
        return makeStyleValueInstance(ctx, g_css_keyword_value_class_id, text, prop);
    }

    return makeStyleValueInstance(ctx, g_css_style_value_class_id, text, prop);
}

fn checkCssSupports(ctx: *JSContext, prop: []const u8): bool {
    if (std.mem.startsWith(u8, prop, "--")) return true;
    if (!isValidPropIdent(prop)) return false;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const css_obj = unsafe { JS_GetPropertyStr(ctx, g, "CSS") };
    defer JS_FreeValue(ctx, css_obj);
    if (!jsIsUndefined(css_obj)) {
        const sup_fn = unsafe { JS_GetPropertyStr(ctx, css_obj, "supports") };
        defer JS_FreeValue(ctx, sup_fn);
        if (JS_IsFunction(ctx, sup_fn)) {
            const pval = jsNewString(ctx, prop);
            const ival = jsNewString(ctx, "initial");
            defer JS_FreeValue(ctx, pval);
            defer JS_FreeValue(ctx, ival);
            let sargs: [2]JSValue = [pval, ival];
            const res = unsafe { JS_Call(ctx, sup_fn, css_obj, 2, @ptrCast(&sargs[0])) };
            if (jsIsException(res)) {
                const exc = JS_GetException(ctx);
                JS_FreeValue(ctx, exc);
                return false;
            }
            const ok = jsToBool(ctx, res);
            JS_FreeValue(ctx, res);
            return ok;
        }
    }
    return true;
}

@c fn qjs_css_style_value_parse_all(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return webidlThrowTypeError(ctx, "CSSStyleValue.parseAll requires property and value");
    const prop_raw = jsValToOwnedStr(ctx, unsafe { argv[0] }) orelse return jsException();
    defer freeStr(prop_raw);
    const alloc = std.heap.c_allocator;
    const prop = normalizePropertyName(prop_raw, alloc);
    defer freeStr(prop);
    if (!checkCssSupports(ctx, prop)) return webidlThrowTypeError(ctx, "Unsupported property");
    const text = jsValToOwnedStr(ctx, unsafe { argv[1] }) orelse return jsException();
    defer freeStr(text);
    if (text.len == 0 || hasTopLevelSemicolon(text) || hasTopLevelImportant(text)) {
        return webidlThrowTypeError(ctx, "Invalid property value");
    }
    if (!std.mem.startsWith(u8, prop, "--")) {
        const ttext = trimAscii(text);
        if (ttext.len == 0 || !checkCssSupportsValue(ctx, prop, text)) {
            return webidlThrowTypeError(ctx, "Invalid property value");
        }
        if (isLengthOrPercentOnlyProperty(prop)) {
            if (lit := parseNumericLiteral(ttext)) {
                if (std.mem.eql(u8, lit.unit, "number") && lit.val != 0.0) {
                    return webidlThrowTypeError(ctx, "Invalid unitless number for length/percentage property");
                }
            } else if (isInvalidLengthMathStr(ctx, ttext)) {
                return webidlThrowTypeError(ctx, "Invalid unitless calc for length/percentage property");
            }
        }
        if (isTimeOnlyProperty(prop)) {
            if (lit := parseNumericLiteral(ttext)) {
                if (isInvalidNumericForMode(numericTypeForUnit(lit.unit), 5)) {
                    return webidlThrowTypeError(ctx, "Invalid numeric unit for time property");
                }
            } else if (isInvalidMathStrForMode(ctx, ttext, 5)) {
                return webidlThrowTypeError(ctx, "Invalid math type for time property");
            }
        }
    }

    const arr = JS_NewArray(ctx);
    if (isListValuedProperty(prop) && !std.mem.eql(u8, prop, "transition-property")) {
        let parts = splitTopLevelCommas(text, alloc);
        defer parts.deinit(alloc);
        let i: u32 = 0;
        for (p of parts.items) {
            const rv = reifyValue(ctx, prop, p, false);
            * = JS_SetPropertyUint32(ctx, arr, i, rv);
            i += 1;
        }
    } else {
        const rv = reifyValue(ctx, prop, text, false);
        * = JS_SetPropertyUint32(ctx, arr, 0, rv);
    }
    return arr;
}

@c fn qjs_css_style_value_parse(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const arr = qjs_css_style_value_parse_all(ctx, this_val, argc, argv);
    if (jsIsException(arr)) return arr;
    defer JS_FreeValue(ctx, arr);
    return JS_GetPropertyUint32(ctx, arr, 0);
}

// ==================== StylePropertyMapReadOnly & StylePropertyMap ====================

struct AssocEntry {
    prop: []u8;
    decl_val: []u8;
    val: JSValue;
}

struct StylePropMapData {
    decl_fn: JSValue;
    assoc: std.ArrayListUnmanaged(AssocEntry);
}

@c fn qjs_style_prop_map_finalizer(rt: *JSRuntime, val: JSValue) {
    let ptr: *!? = JS_GetOpaque(val, g_style_prop_map_ro_class_id);
    if (ptr == null) ptr = JS_GetOpaque(val, g_style_prop_map_class_id);
    if (ptr != null) {
        const d = unsafe { @as(*StylePropMapData, @ptrCast(ptr.?)) };
        JS_FreeValueRT(rt, d.decl_fn);
        for (e of d.assoc.items) {
            freeStr(e.prop);
            freeStr(e.decl_val);
            JS_FreeValueRT(rt, e.val);
        }
        d.assoc.deinit(std.heap.c_allocator);
        std.heap.c_allocator.destroy(d);
    }
}

@c fn qjs_style_prop_map_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    let ptr: *!? = JS_GetOpaque(val, g_style_prop_map_ro_class_id);
    if (ptr == null) ptr = JS_GetOpaque(val, g_style_prop_map_class_id);
    if (ptr != null) {
        const d = unsafe { @as(*StylePropMapData, @ptrCast(ptr.?)) };
        JS_MarkValue(rt, d.decl_fn, mark_func);
        for (e of d.assoc.items) JS_MarkValue(rt, e.val, mark_func);
    }
}

fn getStylePropMapPtr(ctx: *JSContext, val: JSValue, require_mutable: bool): (*StylePropMapData)? {
    if (!require_mutable) {
        if (ptr := JS_GetOpaque(val, g_style_prop_map_ro_class_id)) return unsafe { @as(*StylePropMapData, @ptrCast(ptr)) };
    }
    if (ptr := JS_GetOpaque(val, g_style_prop_map_class_id)) return unsafe { @as(*StylePropMapData, @ptrCast(ptr)) };
    * = webidlThrowTypeError(ctx, "Illegal invocation");
    return null;
}

fn callGetDeclaration(ctx: *JSContext, d: *StylePropMapData): JSValue {
    let dummy: [1]JSValue = [jsUndefined()];
    return unsafe { JS_Call(ctx, d.decl_fn, jsUndefined(), 0, @ptrCast(&dummy[0])) };
}

fn declGetPropertyValue(ctx: *JSContext, decl: JSValue, prop: []const u8): ([]u8)? {
    const fn_val = unsafe { JS_GetPropertyStr(ctx, decl, "getPropertyValue") };
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return dupStr("");
    const pval = jsNewString(ctx, prop);
    defer JS_FreeValue(ctx, pval);
    let args: [1]JSValue = [pval];
    const res = unsafe { JS_Call(ctx, fn_val, decl, 1, @ptrCast(&args[0])) };
    if (jsIsException(res)) return null;
    defer JS_FreeValue(ctx, res);
    return jsValToOwnedStr(ctx, res);
}

fn spmCtorHelper(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!, cid: u32): JSValue {
    if (jsIsUndefined(new_target)) return webidlThrowTypeError(ctx, "Illegal constructor");
    const decl_fn = if (argc >= 1) JS_DupValue(ctx, unsafe { argv[0] }) else jsUndefined();
    const alloc = std.heap.c_allocator;
    let d = alloc.create(StylePropMapData) catch { JS_FreeValue(ctx, decl_fn); return jsException(); };
    d.* = StylePropMapData { decl_fn: decl_fn, assoc: std.ArrayListUnmanaged(AssocEntry).empty };
    const obj = JS_NewObjectClass(ctx, cid);
    if (jsIsException(obj)) { JS_FreeValue(ctx, decl_fn); alloc.destroy(d); return obj; }
    * = JS_SetOpaque(obj, d);
    return obj;
}

@c fn qjs_spm_ro_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { return spmCtorHelper(ctx, new_target, argc, argv, g_style_prop_map_ro_class_id); }
@c fn qjs_spm_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { return spmCtorHelper(ctx, new_target, argc, argv, g_style_prop_map_class_id); }

@c fn qjs_spm_get_all(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const d = getStylePropMapPtr(ctx, this_val, false) orelse return jsException();
    if (argc < 1) return webidlThrowTypeError(ctx, "Property name required");
    const prop_raw = jsValToOwnedStr(ctx, unsafe { argv[0] }) orelse return jsException();
    defer freeStr(prop_raw);
    const alloc = std.heap.c_allocator;
    const prop = normalizePropertyName(prop_raw, alloc);
    defer freeStr(prop);
    if (!checkCssSupports(ctx, prop)) return webidlThrowTypeError(ctx, "Unsupported property");

    const decl = callGetDeclaration(ctx, d);
    if (jsIsException(decl)) return decl;
    defer JS_FreeValue(ctx, decl);
    const text = declGetPropertyValue(ctx, decl, prop) orelse return jsException();
    defer freeStr(text);

    const is_computed = JS_GetOpaque(this_val, g_style_prop_map_class_id) == null;
    const arr = JS_NewArray(ctx);
    if (text.len == 0) return arr;
    if (isListValuedProperty(prop) && !std.mem.eql(u8, prop, "transition-property")) {
        let parts = splitTopLevelCommas(text, alloc);
        defer parts.deinit(alloc);
        let i: u32 = 0;
        for (p of parts.items) {
            const rv = reifyValue(ctx, prop, p, is_computed);
            if (!jsIsUndefined(rv)) {
                setAssociatedProperty(ctx, rv, prop);
                * = JS_SetPropertyUint32(ctx, arr, i, rv);
                i += 1;
            }
        }
    } else {
        const rv = reifyValue(ctx, prop, text, is_computed);
        if (!jsIsUndefined(rv)) {
            setAssociatedProperty(ctx, rv, prop);
            * = JS_SetPropertyUint32(ctx, arr, 0, rv);
        }
    }
    return arr;
}

@c fn qjs_spm_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const d = getStylePropMapPtr(ctx, this_val, false) orelse return jsException();
    if (argc < 1) return webidlThrowTypeError(ctx, "Property name required");
    const prop_raw = jsValToOwnedStr(ctx, unsafe { argv[0] }) orelse return jsException();
    defer freeStr(prop_raw);
    const alloc = std.heap.c_allocator;
    const prop = normalizePropertyName(prop_raw, alloc);
    defer freeStr(prop);
    if (!checkCssSupports(ctx, prop)) return webidlThrowTypeError(ctx, "Unsupported property");

    // Check associated cache for mutable StylePropertyMap
    if (JS_GetOpaque(this_val, g_style_prop_map_class_id) != null && d.assoc.items.len > 0) {
        const decl = callGetDeclaration(ctx, d);
        if (jsIsException(decl)) return decl;
        defer JS_FreeValue(ctx, decl);
        const cur_text = declGetPropertyValue(ctx, decl, prop) orelse return jsException();
        defer freeStr(cur_text);
        let idx: usize = 0;
        while (idx < d.assoc.items.len) : (idx += 1) {
            if (std.mem.eql(u8, d.assoc.items[idx].prop, prop)) {
                if (std.mem.eql(u8, d.assoc.items[idx].decl_val, cur_text)) {
                    const out_clone = cloneCssStyleValue(ctx, d.assoc.items[idx].val);
                    setAssociatedProperty(ctx, out_clone, prop);
                    return out_clone;
                }
                freeStr(d.assoc.items[idx].prop);
                freeStr(d.assoc.items[idx].decl_val);
                JS_FreeValue(ctx, d.assoc.items[idx].val);
                * = d.assoc.orderedRemove(idx);
                break;
            }
        }
    }

    const all = qjs_spm_get_all(ctx, this_val, argc, argv);
    if (jsIsException(all)) return all;
    defer JS_FreeValue(ctx, all);
    return JS_GetPropertyUint32(ctx, all, 0);
}

@c fn qjs_spm_has(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const v = qjs_spm_get(ctx, this_val, argc, argv);
    if (jsIsException(v)) return v;
    const ok = !jsIsUndefined(v);
    JS_FreeValue(ctx, v);
    return jsBool(ok);
}

fn buildSpmEntriesArray(ctx: *JSContext, this_val: JSValue, d: *StylePropMapData): JSValue {
    const decl = callGetDeclaration(ctx, d);
    if (jsIsException(decl)) return decl;
    defer JS_FreeValue(ctx, decl);

    const arr = JS_NewArray(ctx);
    const len_v = unsafe { JS_GetPropertyStr(ctx, decl, "length") };
    defer JS_FreeValue(ctx, len_v);
    let len_i: i32 = 0;
    * = JS_ToInt32(ctx, &len_i, len_v);
    if (len_i <= 0) return arr;

    const item_fn = unsafe { JS_GetPropertyStr(ctx, decl, "item") };
    defer JS_FreeValue(ctx, item_fn);
    if (!JS_IsFunction(ctx, item_fn)) return arr;

    const alloc = std.heap.c_allocator;
    let seen = std.ArrayListUnmanaged([]u8).empty;
    defer { for (s of seen.items) freeStr(s); seen.deinit(alloc); }

    let out_idx: u32 = 0;
    let i: i32 = 0;
    while (i < len_i) : (i += 1) {
        let iargs: [1]JSValue = [jsInt(i)];
        const pname_v = unsafe { JS_Call(ctx, item_fn, decl, 1, @ptrCast(&iargs[0])) };
        if (jsIsException(pname_v)) continue;
        defer JS_FreeValue(ctx, pname_v);
        const pname = jsValToOwnedStr(ctx, pname_v) orelse continue;
        if (pname.len == 0) { freeStr(pname); continue; }
        let dup = false;
        for (prev of seen.items) { if (std.mem.eql(u8, prev, pname)) { dup = true; break; } }
        if (dup) { freeStr(pname); continue; }
        seen.append(alloc, pname) catch { freeStr(pname); continue; };

        let gargs: [1]JSValue = [pname_v];
        const vals = qjs_spm_get_all(ctx, this_val, 1, unsafe { @ptrCast(&gargs[0]) });
        if (jsIsException(vals)) {
            const exc = JS_GetException(ctx); JS_FreeValue(ctx, exc); continue;
        }
        const vlen_v = unsafe { JS_GetPropertyStr(ctx, vals, "length") };
        let vlen: i32 = 0;
        * = JS_ToInt32(ctx, &vlen, vlen_v);
        JS_FreeValue(ctx, vlen_v);
        if (vlen > 0) {
            const pair = JS_NewArray(ctx);
            * = JS_SetPropertyUint32(ctx, pair, 0, JS_DupValue(ctx, pname_v));
            * = JS_SetPropertyUint32(ctx, pair, 1, vals);
            * = JS_SetPropertyUint32(ctx, arr, out_idx, pair);
            out_idx += 1;
        } else {
            JS_FreeValue(ctx, vals);
        }
    }
    return arr;
}

@c fn qjs_spm_get_size(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const d = getStylePropMapPtr(ctx, this_val, false) orelse return jsException();
    const entries = buildSpmEntriesArray(ctx, this_val, d);
    if (jsIsException(entries)) return entries;
    defer JS_FreeValue(ctx, entries);
    const lv = unsafe { JS_GetPropertyStr(ctx, entries, "length") };
    defer JS_FreeValue(ctx, lv);
    let len_i: i32 = 0;
    * = JS_ToInt32(ctx, &len_i, lv);
    return jsInt(len_i);
}

@c fn qjs_spm_entries(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const d = getStylePropMapPtr(ctx, this_val, false) orelse return jsException();
    const entries = buildSpmEntriesArray(ctx, this_val, d);
    if (jsIsException(entries)) return entries;
    defer JS_FreeValue(ctx, entries);
    const g = JS_GetGlobalObject(ctx); defer JS_FreeValue(ctx, g);
    const sym_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Symbol") }; defer JS_FreeValue(ctx, sym_ctor);
    const sym_iter = unsafe { JS_GetPropertyStr(ctx, sym_ctor, "iterator") }; defer JS_FreeValue(ctx, sym_iter);
    const sym_atom = JS_ValueToAtom(ctx, sym_iter); defer JS_FreeAtom(ctx, sym_atom);
    const iter_fn = unsafe { JS_GetProperty(ctx, entries, sym_atom) }; defer JS_FreeValue(ctx, iter_fn);
    let dummy: [1]JSValue = [jsUndefined()];
    return unsafe { JS_Call(ctx, iter_fn, entries, 0, @ptrCast(&dummy[0])) };
}

@c fn qjs_spm_keys(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const d = getStylePropMapPtr(ctx, this_val, false) orelse return jsException();
    const entries = buildSpmEntriesArray(ctx, this_val, d);
    if (jsIsException(entries)) return entries;
    defer JS_FreeValue(ctx, entries);
    const lv = unsafe { JS_GetPropertyStr(ctx, entries, "length") };
    let len_i: i32 = 0; * = JS_ToInt32(ctx, &len_i, lv); JS_FreeValue(ctx, lv);
    const keys = JS_NewArray(ctx);
    let i: u32 = 0;
    while (i < @as(u32, @intCast(len_i))) : (i += 1) {
        const pair = JS_GetPropertyUint32(ctx, entries, i);
        const k = JS_GetPropertyUint32(ctx, pair, 0);
        * = JS_SetPropertyUint32(ctx, keys, i, k);
        JS_FreeValue(ctx, pair);
    }
    defer JS_FreeValue(ctx, keys);
    const g = JS_GetGlobalObject(ctx); defer JS_FreeValue(ctx, g);
    const sym_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Symbol") }; defer JS_FreeValue(ctx, sym_ctor);
    const sym_iter = unsafe { JS_GetPropertyStr(ctx, sym_ctor, "iterator") }; defer JS_FreeValue(ctx, sym_iter);
    const sym_atom = JS_ValueToAtom(ctx, sym_iter); defer JS_FreeAtom(ctx, sym_atom);
    const iter_fn = unsafe { JS_GetProperty(ctx, keys, sym_atom) }; defer JS_FreeValue(ctx, iter_fn);
    let dummy: [1]JSValue = [jsUndefined()];
    return unsafe { JS_Call(ctx, iter_fn, keys, 0, @ptrCast(&dummy[0])) };
}

@c fn qjs_spm_values(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const d = getStylePropMapPtr(ctx, this_val, false) orelse return jsException();
    const entries = buildSpmEntriesArray(ctx, this_val, d);
    if (jsIsException(entries)) return entries;
    defer JS_FreeValue(ctx, entries);
    const lv = unsafe { JS_GetPropertyStr(ctx, entries, "length") };
    let len_i: i32 = 0; * = JS_ToInt32(ctx, &len_i, lv); JS_FreeValue(ctx, lv);
    const vals = JS_NewArray(ctx);
    let i: u32 = 0;
    while (i < @as(u32, @intCast(len_i))) : (i += 1) {
        const pair = JS_GetPropertyUint32(ctx, entries, i);
        const v = JS_GetPropertyUint32(ctx, pair, 1);
        * = JS_SetPropertyUint32(ctx, vals, i, v);
        JS_FreeValue(ctx, pair);
    }
    defer JS_FreeValue(ctx, vals);
    const g = JS_GetGlobalObject(ctx); defer JS_FreeValue(ctx, g);
    const sym_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Symbol") }; defer JS_FreeValue(ctx, sym_ctor);
    const sym_iter = unsafe { JS_GetPropertyStr(ctx, sym_ctor, "iterator") }; defer JS_FreeValue(ctx, sym_iter);
    const sym_atom = JS_ValueToAtom(ctx, sym_iter); defer JS_FreeAtom(ctx, sym_atom);
    const iter_fn = unsafe { JS_GetProperty(ctx, vals, sym_atom) }; defer JS_FreeValue(ctx, iter_fn);
    let dummy: [1]JSValue = [jsUndefined()];
    return unsafe { JS_Call(ctx, iter_fn, vals, 0, @ptrCast(&dummy[0])) };
}

@c fn qjs_spm_for_each(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const d = getStylePropMapPtr(ctx, this_val, false) orelse return jsException();
    if (argc < 1 || !JS_IsFunction(ctx, unsafe { argv[0] })) return webidlThrowTypeError(ctx, "Callback is not a function");
    const cb = unsafe { argv[0] };
    const this_arg = if (argc >= 2) unsafe { argv[1] } else jsUndefined();
    const entries = buildSpmEntriesArray(ctx, this_val, d);
    if (jsIsException(entries)) return entries;
    defer JS_FreeValue(ctx, entries);
    const lv = unsafe { JS_GetPropertyStr(ctx, entries, "length") };
    let len_i: i32 = 0; * = JS_ToInt32(ctx, &len_i, lv); JS_FreeValue(ctx, lv);
    let i: u32 = 0;
    while (i < @as(u32, @intCast(len_i))) : (i += 1) {
        const pair = JS_GetPropertyUint32(ctx, entries, i);
        const k = JS_GetPropertyUint32(ctx, pair, 0);
        const v = JS_GetPropertyUint32(ctx, pair, 1);
        let cargs: [3]JSValue = [v, k, this_val];
        const res = unsafe { JS_Call(ctx, cb, this_arg, 3, @ptrCast(&cargs[0])) };
        JS_FreeValue(ctx, k); JS_FreeValue(ctx, v); JS_FreeValue(ctx, pair);
        if (jsIsException(res)) return res;
        JS_FreeValue(ctx, res);
    }
    return jsUndefined();
}

@c fn qjs_spm_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const d = getStylePropMapPtr(ctx, this_val, true) orelse return jsException();
    if (argc < 2) return webidlThrowTypeError(ctx, "Expected propertyName and value");
    const prop_raw = jsValToOwnedStr(ctx, unsafe { argv[0] }) orelse return jsException();
    defer freeStr(prop_raw);
    const alloc = std.heap.c_allocator;
    const prop = normalizePropertyName(prop_raw, alloc);
    defer freeStr(prop);
    if (!checkCssSupports(ctx, prop)) return webidlThrowTypeError(ctx, "Unsupported property");
    if (argc > 2 && !isListValuedProperty(prop)) return webidlThrowTypeError(ctx, "Expected one CSSStyleValue or string");

    let text_out = std.ArrayListUnmanaged(u8).empty;
    defer text_out.deinit(alloc);
    const is_custom = std.mem.startsWith(u8, prop, "--");
    const non_neg = !is_custom && isNonNegativeProperty(prop);
    let i: usize = 1;
    while (i < @as(usize, @intCast(argc))) : (i += 1) {
        const v = unsafe { argv[i] };
        if (v.tag != JS_TAG_STRING && !isAnyCssStyleValue(ctx, v)) {
            return webidlThrowTypeError(ctx, "Expected one CSSStyleValue or string");
        }
        if (ap := getAssociatedProperty(ctx, v)) {
            if (!std.mem.eql(u8, ap, prop)) return webidlThrowTypeError(ctx, "CSSStyleValue is associated with another property");
        }
        if (i > 1) text_out.appendSlice(alloc, ", ") catch return jsException();
        const s = callToString(ctx, v) orelse return jsException();
        defer freeStr(s);
        if (!is_custom) {
            if (argc > 2 && (JS_GetOpaque(v, g_css_unparsed_value_class_id) != null || containsVarRef(s))) {
                return webidlThrowTypeError(ctx, "Cannot mix var() or CSSUnparsedValue in list-valued property");
            }
            if (argc == 2 && isListValuedProperty(prop) && containsVarRef(s)) {
                let vparts = splitTopLevelCommas(s, alloc);
                const multi = vparts.items.len > 1;
                vparts.deinit(alloc);
                if (multi) return webidlThrowTypeError(ctx, "Cannot mix var() with other values in list-valued property");
            }
            if (isLengthOrPercentOnlyProperty(prop)) {
                if (v.tag == JS_TAG_OBJECT && isNumericValueObj(v)) {
                    if (nt := computeNumericType(v)) {
                        if (isPureNumberType(nt) || nt.angle != 0 || nt.time != 0 || nt.frequency != 0 || nt.resolution != 0 || nt.flex != 0) {
                            return webidlThrowTypeError(ctx, "Invalid numeric type for length/percentage property");
                        }
                    }
                } else {
                    const ts = trimAscii(s);
                    if (lit := parseNumericLiteral(ts)) {
                        if (std.mem.eql(u8, lit.unit, "number") && lit.val != 0.0) {
                            return webidlThrowTypeError(ctx, "Invalid unitless number for length/percentage property");
                        }
                    } else if (isInvalidLengthMathStr(ctx, ts)) {
                        return webidlThrowTypeError(ctx, "Invalid unitless calc for length/percentage property");
                    }
                }
            }
            const prop_mode: u8 = if (isNumberOnlyProperty(prop)) 1
                else if (isNumberOrPercentOnlyProperty(prop)) 2
                else if (isNumberOrLengthOnlyProperty(prop)) 3
                else if (isGridTrackProperty(prop)) 4
                else if (isTimeOnlyProperty(prop)) 5
                else 0;
            if (prop_mode != 0) {
                if (v.tag == JS_TAG_OBJECT && isNumericValueObj(v)) {
                    if (nt := computeNumericType(v)) {
                        if (isInvalidNumericForMode(nt, prop_mode)) {
                            return webidlThrowTypeError(ctx, "Invalid numeric type for property");
                        }
                    }
                    if (prop_mode == 4) {
                        if (uptr := JS_GetOpaque(v, g_css_unit_value_class_id)) {
                            const ud = unsafe { @as(*CssUnitValueData, @ptrCast(uptr)) };
                            if (std.ascii.eqlIgnoreCase(ud.unit, "fr") && ud.value < 0.0) {
                                return webidlThrowTypeError(ctx, "Negative flex value is invalid");
                            }
                        }
                    }
                } else {
                    const ts = trimAscii(s);
                    if (lit := parseNumericLiteral(ts)) {
                        if (prop_mode == 4 && std.ascii.eqlIgnoreCase(lit.unit, "fr") && lit.val < 0.0) {
                            return webidlThrowTypeError(ctx, "Negative flex value is invalid");
                        }
                        if (isInvalidNumericForMode(numericTypeForUnit(lit.unit), prop_mode)) {
                            return webidlThrowTypeError(ctx, "Invalid numeric unit for property");
                        }
                    } else if (isInvalidMathStrForMode(ctx, ts, prop_mode)) {
                        return webidlThrowTypeError(ctx, "Invalid math type for property");
                    }
                }
            }
        }
        let wrap_calc = false;
        if (!is_custom && v.tag == JS_TAG_OBJECT) {
            if (uptr := JS_GetOpaque(v, g_css_unit_value_class_id)) {
                const ud = unsafe { @as(*CssUnitValueData, @ptrCast(uptr)) };
                if (needsCalcWrapForProperty(prop, ud.value, ud.unit)) wrap_calc = true;
            }
        }
        if (wrap_calc) {
            text_out.appendSlice(alloc, "calc(") catch return jsException();
            text_out.appendSlice(alloc, s) catch return jsException();
            text_out.appendSlice(alloc, ")") catch return jsException();
        } else {
            text_out.appendSlice(alloc, s) catch return jsException();
        }
    }
    if (text_out.items.len == 0 || hasTopLevelSemicolon(text_out.items) || hasTopLevelImportant(text_out.items)) {
        return webidlThrowTypeError(ctx, "Invalid property value");
    }
    if (!is_custom) {
        const first_v = unsafe { argv[1] };
        if (first_v.tag == JS_TAG_OBJECT && isNumericValueObj(first_v) && std.mem.eql(u8, prop, "direction")) {
            return webidlThrowTypeError(ctx, "Invalid property value for direction");
        }
        if (!checkCssSupportsValue(ctx, prop, text_out.items)) {
            return webidlThrowTypeError(ctx, "Invalid property value");
        }
    }

    const decl = callGetDeclaration(ctx, d);
    if (jsIsException(decl)) return decl;
    defer JS_FreeValue(ctx, decl);
    const set_fn = unsafe { JS_GetPropertyStr(ctx, decl, "setProperty") };
    defer JS_FreeValue(ctx, set_fn);
    if (JS_IsFunction(ctx, set_fn)) {
        const pval = jsNewString(ctx, prop);
        const tval = jsNewString(ctx, text_out.items);
        defer JS_FreeValue(ctx, pval);
        defer JS_FreeValue(ctx, tval);
        let sargs: [2]JSValue = [pval, tval];
        const sres = unsafe { JS_Call(ctx, set_fn, decl, 2, @ptrCast(&sargs[0])) };
        if (jsIsException(sres)) return sres;
        JS_FreeValue(ctx, sres);
    }

    // Update associated value cache
    const written = declGetPropertyValue(ctx, decl, prop) orelse return jsException();
    let idx: usize = 0;
    while (idx < d.assoc.items.len) : (idx += 1) {
        if (std.mem.eql(u8, d.assoc.items[idx].prop, prop)) {
            freeStr(d.assoc.items[idx].prop);
            freeStr(d.assoc.items[idx].decl_val);
            JS_FreeValue(ctx, d.assoc.items[idx].val);
            * = d.assoc.orderedRemove(idx);
            break;
        }
    }
    if (argc == 2 && isAnyCssStyleValue(ctx, unsafe { argv[1] })) {
        let cached = cloneCssStyleValue(ctx, unsafe { argv[1] });
        if (!is_custom) {
            if (uptr := JS_GetOpaque(cached, g_css_unit_value_class_id)) {
                const ud = unsafe { @as(*CssUnitValueData, @ptrCast(uptr)) };
                if (needsCalcWrapForProperty(prop, ud.value, ud.unit)) {
                    let sitems: [1]JSValue = [cached];
                    const sum_obj = makeMathVariadicInstance(ctx, g_css_math_sum_class_id, "sum", sitems[0..1], false);
                    JS_FreeValue(ctx, cached);
                    if (!jsIsException(sum_obj)) {
                        cached = sum_obj;
                    } else {
                        const exc = JS_GetException(ctx);
                        JS_FreeValue(ctx, exc);
                        cached = jsUndefined();
                    }
                }
            } else if (isTimeOnlyProperty(prop)) {
                if (sptr := JS_GetOpaque(cached, g_css_math_sum_class_id)) {
                    const sd = unsafe { @as(*CssMathVariadicData, @ptrCast(sptr)) };
                    if (ap := JS_GetOpaque(sd.values_obj, g_css_numeric_array_class_id)) {
                        const arr = unsafe { @as(*CssNumericArrayData, @ptrCast(ap)) };
                        let has_ms = false;
                        for (it of arr.items) {
                            if (iu := JS_GetOpaque(it, g_css_unit_value_class_id)) {
                                const id = unsafe { @as(*CssUnitValueData, @ptrCast(iu)) };
                                if (std.ascii.eqlIgnoreCase(id.unit, "ms")) { has_ms = true; break; }
                            }
                        }
                        if (has_ms) {
                            let citems = std.ArrayListUnmanaged(JSValue).empty;
                            defer { for (it of citems.items) JS_FreeValue(ctx, it); citems.deinit(alloc); }
                            for (it of arr.items) {
                                if (iu := JS_GetOpaque(it, g_css_unit_value_class_id)) {
                                    const id = unsafe { @as(*CssUnitValueData, @ptrCast(iu)) };
                                    if (std.ascii.eqlIgnoreCase(id.unit, "ms")) {
                                        citems.append(alloc, makeUnitValueInstance(ctx, id.value / 1000.0, "s")) catch {};
                                        continue;
                                    }
                                }
                                citems.append(alloc, JS_DupValue(ctx, it)) catch {};
                            }
                            const canon_sum = makeMathVariadicInstance(ctx, g_css_math_sum_class_id, "sum", citems.items, false);
                            if (!jsIsException(canon_sum)) {
                                JS_FreeValue(ctx, cached);
                                cached = canon_sum;
                            } else {
                                const exc = JS_GetException(ctx);
                                JS_FreeValue(ctx, exc);
                            }
                        }
                    }
                }
            }
        }
        * = non_neg;
        if (!jsIsUndefined(cached)) {
            setAssociatedProperty(ctx, cached, prop);
            d.assoc.append(alloc, AssocEntry { prop: dupStr(prop), decl_val: written, val: cached }) catch {
                freeStr(written); JS_FreeValue(ctx, cached);
            };
        } else {
            freeStr(written);
        }
    } else {
        freeStr(written);
    }
    return jsUndefined();
}

@c fn qjs_spm_append(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const d = getStylePropMapPtr(ctx, this_val, true) orelse return jsException();
    if (argc < 2) return webidlThrowTypeError(ctx, "Expected propertyName and value");
    const prop_raw = jsValToOwnedStr(ctx, unsafe { argv[0] }) orelse return jsException();
    defer freeStr(prop_raw);
    const alloc = std.heap.c_allocator;
    const prop = normalizePropertyName(prop_raw, alloc);
    defer freeStr(prop);
    if (!checkCssSupports(ctx, prop)) return webidlThrowTypeError(ctx, "Unsupported property");
    if (!isListValuedProperty(prop)) return webidlThrowTypeError(ctx, "Property does not support list values");

    const decl = callGetDeclaration(ctx, d);
    if (jsIsException(decl)) return decl;
    defer JS_FreeValue(ctx, decl);
    const cur = declGetPropertyValue(ctx, decl, prop) orelse return jsException();
    defer freeStr(cur);

    let text_out = std.ArrayListUnmanaged(u8).empty;
    defer text_out.deinit(alloc);
    if (cur.len > 0) text_out.appendSlice(alloc, cur) catch return jsException();
    const is_custom = std.mem.startsWith(u8, prop, "--");
    if (!is_custom) {
        if (containsVarRef(cur)) {
            return webidlThrowTypeError(ctx, "Cannot append to a property containing var()");
        }
        if (cur.len == 0) {
            if (sh := listPropShorthand(prop)) {
                const sh_val = declGetPropertyValue(ctx, decl, sh) orelse return jsException();
                defer freeStr(sh_val);
                if (containsVarRef(sh_val)) {
                    return webidlThrowTypeError(ctx, "Cannot append to a longhand whose shorthand contains var()");
                }
            }
        }
    }
    let i: usize = 1;
    while (i < @as(usize, @intCast(argc))) : (i += 1) {
        const v = unsafe { argv[i] };
        if (v.tag != JS_TAG_STRING && !isAnyCssStyleValue(ctx, v)) return webidlThrowTypeError(ctx, "Expected CSSStyleValue or string");
        if (ap := getAssociatedProperty(ctx, v)) {
            if (!std.mem.eql(u8, ap, prop)) return webidlThrowTypeError(ctx, "CSSStyleValue is associated with another property");
        }
        if (!is_custom && JS_GetOpaque(v, g_css_unparsed_value_class_id) != null) {
            return webidlThrowTypeError(ctx, "Cannot append CSSUnparsedValue");
        }
        const s = callToString(ctx, v) orelse return jsException(); defer freeStr(s);
        if (s.len == 0 || hasTopLevelSemicolon(s) || hasTopLevelImportant(s)) {
            return webidlThrowTypeError(ctx, "Invalid property value");
        }
        if (!is_custom && (containsVarRef(s) || !checkCssSupportsValue(ctx, prop, s))) {
            return webidlThrowTypeError(ctx, "Invalid property value");
        }
        if (text_out.items.len > 0) text_out.appendSlice(alloc, ", ") catch return jsException();
        text_out.appendSlice(alloc, s) catch return jsException();
    }
    if (!is_custom && !checkCssSupportsValue(ctx, prop, text_out.items)) {
        return webidlThrowTypeError(ctx, "Invalid property value");
    }
    let idx: usize = 0;
    while (idx < d.assoc.items.len) : (idx += 1) {
        if (std.mem.eql(u8, d.assoc.items[idx].prop, prop)) {
            freeStr(d.assoc.items[idx].prop);
            freeStr(d.assoc.items[idx].decl_val);
            JS_FreeValue(ctx, d.assoc.items[idx].val);
            * = d.assoc.orderedRemove(idx);
            break;
        }
    }
    const set_fn = unsafe { JS_GetPropertyStr(ctx, decl, "setProperty") };
    defer JS_FreeValue(ctx, set_fn);
    if (JS_IsFunction(ctx, set_fn)) {
        const pval = jsNewString(ctx, prop);
        const tval = jsNewString(ctx, text_out.items);
        defer JS_FreeValue(ctx, pval); defer JS_FreeValue(ctx, tval);
        let sargs: [2]JSValue = [pval, tval];
        const sres = unsafe { JS_Call(ctx, set_fn, decl, 2, @ptrCast(&sargs[0])) };
        if (jsIsException(sres)) return sres;
        JS_FreeValue(ctx, sres);
    }
    return jsUndefined();
}

@c fn qjs_spm_delete(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const d = getStylePropMapPtr(ctx, this_val, true) orelse return jsException();
    if (argc < 1) return webidlThrowTypeError(ctx, "Property name required");
    const prop_raw = jsValToOwnedStr(ctx, unsafe { argv[0] }) orelse return jsException();
    defer freeStr(prop_raw);
    const alloc = std.heap.c_allocator;
    const prop = normalizePropertyName(prop_raw, alloc);
    defer freeStr(prop);
    if (!checkCssSupports(ctx, prop)) return webidlThrowTypeError(ctx, "Unsupported property");
    let idx: usize = 0;
    while (idx < d.assoc.items.len) : (idx += 1) {
        if (std.mem.eql(u8, d.assoc.items[idx].prop, prop)) {
            freeStr(d.assoc.items[idx].prop); freeStr(d.assoc.items[idx].decl_val); JS_FreeValue(ctx, d.assoc.items[idx].val);
            * = d.assoc.orderedRemove(idx);
            break;
        }
    }
    const decl = callGetDeclaration(ctx, d);
    if (jsIsException(decl)) return decl;
    defer JS_FreeValue(ctx, decl);
    const rem_fn = unsafe { JS_GetPropertyStr(ctx, decl, "removeProperty") };
    defer JS_FreeValue(ctx, rem_fn);
    if (JS_IsFunction(ctx, rem_fn)) {
        const pval = jsNewString(ctx, prop);
        defer JS_FreeValue(ctx, pval);
        let rargs: [1]JSValue = [pval];
        const rres = unsafe { JS_Call(ctx, rem_fn, decl, 1, @ptrCast(&rargs[0])) };
        if (jsIsException(rres)) return rres;
        JS_FreeValue(ctx, rres);
    }
    return jsUndefined();
}

@c fn qjs_spm_clear(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const d = getStylePropMapPtr(ctx, this_val, true) orelse return jsException();
    for (e of d.assoc.items) {
        freeStr(e.prop); freeStr(e.decl_val); JS_FreeValue(ctx, e.val);
    }
    d.assoc.clearRetainingCapacity();
    const decl = callGetDeclaration(ctx, d);
    if (jsIsException(decl)) return decl;
    defer JS_FreeValue(ctx, decl);
    * = unsafe { JS_SetPropertyStr(ctx, decl, "cssText", jsNewString(ctx, "")) };
    return jsUndefined();
}

// ==================== Registration Entry Point ====================

fn regClass(
    rt: *JSRuntime,
    cid: *u32,
    parent_cid: u32,
    name: [*:0]const u8,
    slice_name: []const u8,
    finalizer: (@c fn(rt: *JSRuntime, val: JSValue))?,
    gc_mark: (@c fn(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?))?,
) {
    const assigned_cid = JS_NewClassID(rt, cid);
    let def = JSClassDef { class_name: name, finalizer: finalizer, gc_mark: gc_mark, call_fn: null, exotic: null };
    * = JS_NewClass(rt, assigned_cid, &def);
    webidlRegisterDescriptor(assigned_cid, parent_cid, slice_name);
}

pub fn registerCssTypedOmClasses(ctx: *JSContext, rt: *JSRuntime, global_obj: JSValue) {
    // 1. Register Class IDs
    regClass(rt, &g_dommatrixro_class_id, 0, "DOMMatrixReadOnly", "DOMMatrixReadOnly", qjs_dommatrix_finalizer, null);
    regClass(rt, &g_dommatrix_class_id, g_dommatrixro_class_id, "DOMMatrix", "DOMMatrix", qjs_dommatrix_finalizer, null);

    regClass(rt, &g_css_style_value_class_id, 0, "CSSStyleValue", "CSSStyleValue", qjs_style_val_finalizer, null);
    regClass(rt, &g_css_image_value_class_id, g_css_style_value_class_id, "CSSImageValue", "CSSImageValue", qjs_style_val_finalizer, null);
    regClass(rt, &g_css_keyword_value_class_id, g_css_style_value_class_id, "CSSKeywordValue", "CSSKeywordValue", qjs_style_val_finalizer, null);
    regClass(rt, &g_css_numeric_value_class_id, g_css_style_value_class_id, "CSSNumericValue", "CSSNumericValue", qjs_style_val_finalizer, null);
    regClass(rt, &g_css_unit_value_class_id, g_css_numeric_value_class_id, "CSSUnitValue", "CSSUnitValue", qjs_unit_val_finalizer, null);
    regClass(rt, &g_css_numeric_array_class_id, 0, "CSSNumericArray", "CSSNumericArray", qjs_num_array_finalizer, qjs_num_array_gc_mark);
    regClass(rt, &g_css_math_value_class_id, g_css_numeric_value_class_id, "CSSMathValue", "CSSMathValue", qjs_style_val_finalizer, null);
    regClass(rt, &g_css_math_sum_class_id, g_css_math_value_class_id, "CSSMathSum", "CSSMathSum", qjs_math_variadic_finalizer, qjs_math_variadic_gc_mark);
    regClass(rt, &g_css_math_product_class_id, g_css_math_value_class_id, "CSSMathProduct", "CSSMathProduct", qjs_math_variadic_finalizer, qjs_math_variadic_gc_mark);
    regClass(rt, &g_css_math_min_class_id, g_css_math_value_class_id, "CSSMathMin", "CSSMathMin", qjs_math_variadic_finalizer, qjs_math_variadic_gc_mark);
    regClass(rt, &g_css_math_max_class_id, g_css_math_value_class_id, "CSSMathMax", "CSSMathMax", qjs_math_variadic_finalizer, qjs_math_variadic_gc_mark);
    regClass(rt, &g_css_math_negate_class_id, g_css_math_value_class_id, "CSSMathNegate", "CSSMathNegate", qjs_math_unary_finalizer, qjs_math_unary_gc_mark);
    regClass(rt, &g_css_math_invert_class_id, g_css_math_value_class_id, "CSSMathInvert", "CSSMathInvert", qjs_math_unary_finalizer, qjs_math_unary_gc_mark);
    regClass(rt, &g_css_math_clamp_class_id, g_css_math_value_class_id, "CSSMathClamp", "CSSMathClamp", qjs_math_clamp_finalizer, qjs_math_clamp_gc_mark);

    regClass(rt, &g_css_color_value_class_id, g_css_style_value_class_id, "CSSColorValue", "CSSColorValue", qjs_style_val_finalizer, null);
    regClass(rt, &g_css_rgb_class_id, g_css_color_value_class_id, "CSSRGB", "CSSRGB", qjs_rgb_finalizer, qjs_rgb_gc_mark);
    regClass(rt, &g_css_hsl_class_id, g_css_color_value_class_id, "CSSHSL", "CSSHSL", qjs_hsl_finalizer, qjs_hsl_gc_mark);
    regClass(rt, &g_css_hwb_class_id, g_css_color_value_class_id, "CSSHWB", "CSSHWB", qjs_hwb_finalizer, qjs_hwb_gc_mark);
    regClass(rt, &g_css_lab_class_id, g_css_color_value_class_id, "CSSLab", "CSSLab", qjs_lab_finalizer, qjs_lab_gc_mark);
    regClass(rt, &g_css_oklab_class_id, g_css_color_value_class_id, "CSSOKLab", "CSSOKLab", qjs_lab_finalizer, qjs_lab_gc_mark);
    regClass(rt, &g_css_lch_class_id, g_css_color_value_class_id, "CSSLCH", "CSSLCH", qjs_lch_finalizer, qjs_lch_gc_mark);
    regClass(rt, &g_css_oklch_class_id, g_css_color_value_class_id, "CSSOKLCH", "CSSOKLCH", qjs_lch_finalizer, qjs_lch_gc_mark);
    regClass(rt, &g_css_color_class_id, g_css_color_value_class_id, "CSSColor", "CSSColor", qjs_color_finalizer, qjs_color_gc_mark);

    regClass(rt, &g_css_var_ref_class_id, 0, "CSSVariableReferenceValue", "CSSVariableReferenceValue", qjs_var_ref_finalizer, qjs_var_ref_gc_mark);
    regClass(rt, &g_css_unparsed_value_class_id, g_css_style_value_class_id, "CSSUnparsedValue", "CSSUnparsedValue", qjs_unparsed_finalizer, qjs_unparsed_gc_mark);

    regClass(rt, &g_css_transform_comp_class_id, 0, "CSSTransformComponent", "CSSTransformComponent", qjs_transform_base_finalizer, null);
    regClass(rt, &g_css_translate_class_id, g_css_transform_comp_class_id, "CSSTranslate", "CSSTranslate", qjs_translate_finalizer, qjs_translate_gc_mark);
    regClass(rt, &g_css_rotate_class_id, g_css_transform_comp_class_id, "CSSRotate", "CSSRotate", qjs_rotate_finalizer, qjs_rotate_gc_mark);
    regClass(rt, &g_css_scale_class_id, g_css_transform_comp_class_id, "CSSScale", "CSSScale", qjs_scale_finalizer, qjs_scale_gc_mark);
    regClass(rt, &g_css_skew_class_id, g_css_transform_comp_class_id, "CSSSkew", "CSSSkew", qjs_skew_finalizer, qjs_skew_gc_mark);
    regClass(rt, &g_css_skew_x_class_id, g_css_transform_comp_class_id, "CSSSkewX", "CSSSkewX", qjs_skew1_finalizer, qjs_skew1_gc_mark);
    regClass(rt, &g_css_skew_y_class_id, g_css_transform_comp_class_id, "CSSSkewY", "CSSSkewY", qjs_skew1_finalizer, qjs_skew1_gc_mark);
    regClass(rt, &g_css_perspective_class_id, g_css_transform_comp_class_id, "CSSPerspective", "CSSPerspective", qjs_perspective_finalizer, qjs_perspective_gc_mark);
    regClass(rt, &g_css_matrix_comp_class_id, g_css_transform_comp_class_id, "CSSMatrixComponent", "CSSMatrixComponent", qjs_matrix_comp_finalizer, qjs_matrix_comp_gc_mark);
    regClass(rt, &g_css_transform_value_class_id, g_css_style_value_class_id, "CSSTransformValue", "CSSTransformValue", qjs_transform_value_finalizer, qjs_transform_value_gc_mark);

    regClass(rt, &g_style_prop_map_ro_class_id, 0, "StylePropertyMapReadOnly", "StylePropertyMapReadOnly", qjs_style_prop_map_finalizer, qjs_style_prop_map_gc_mark);
    regClass(rt, &g_style_prop_map_class_id, g_style_prop_map_ro_class_id, "StylePropertyMap", "StylePropertyMap", qjs_style_prop_map_finalizer, qjs_style_prop_map_gc_mark);

    // 2. DOMMatrixReadOnly & DOMMatrix
    const dmro_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, dmro_proto, "a", qjs_mat_get_m11, null);
    webidlDefineGetterSetter(ctx, dmro_proto, "b", qjs_mat_get_m12, null);
    webidlDefineGetterSetter(ctx, dmro_proto, "c", qjs_mat_get_m21, null);
    webidlDefineGetterSetter(ctx, dmro_proto, "d", qjs_mat_get_m22, null);
    webidlDefineGetterSetter(ctx, dmro_proto, "e", qjs_mat_get_m41, null);
    webidlDefineGetterSetter(ctx, dmro_proto, "f", qjs_mat_get_m42, null);
    webidlDefineGetterSetter(ctx, dmro_proto, "m11", qjs_mat_get_m11, null);
    webidlDefineGetterSetter(ctx, dmro_proto, "m12", qjs_mat_get_m12, null);
    webidlDefineGetterSetter(ctx, dmro_proto, "m13", qjs_mat_get_m13, null);
    webidlDefineGetterSetter(ctx, dmro_proto, "m14", qjs_mat_get_m14, null);
    webidlDefineGetterSetter(ctx, dmro_proto, "m21", qjs_mat_get_m21, null);
    webidlDefineGetterSetter(ctx, dmro_proto, "m22", qjs_mat_get_m22, null);
    webidlDefineGetterSetter(ctx, dmro_proto, "m23", qjs_mat_get_m23, null);
    webidlDefineGetterSetter(ctx, dmro_proto, "m24", qjs_mat_get_m24, null);
    webidlDefineGetterSetter(ctx, dmro_proto, "m31", qjs_mat_get_m31, null);
    webidlDefineGetterSetter(ctx, dmro_proto, "m32", qjs_mat_get_m32, null);
    webidlDefineGetterSetter(ctx, dmro_proto, "m33", qjs_mat_get_m33, null);
    webidlDefineGetterSetter(ctx, dmro_proto, "m34", qjs_mat_get_m34, null);
    webidlDefineGetterSetter(ctx, dmro_proto, "m41", qjs_mat_get_m41, null);
    webidlDefineGetterSetter(ctx, dmro_proto, "m42", qjs_mat_get_m42, null);
    webidlDefineGetterSetter(ctx, dmro_proto, "m43", qjs_mat_get_m43, null);
    webidlDefineGetterSetter(ctx, dmro_proto, "m44", qjs_mat_get_m44, null);
    webidlDefineGetterSetter(ctx, dmro_proto, "is2D", qjs_mat_get_is2d, null);
    webidlDefineGetterSetter(ctx, dmro_proto, "isIdentity", qjs_mat_get_is_identity, null);
    webidlDefineMethod(ctx, dmro_proto, "translate", qjs_mat_translate, 0);
    webidlDefineMethod(ctx, dmro_proto, "scale", qjs_mat_scale, 0);
    webidlDefineMethod(ctx, dmro_proto, "scaleNonUniform", qjs_mat_scale_non_uniform, 0);
    webidlDefineMethod(ctx, dmro_proto, "scale3d", qjs_mat_scale3d, 0);
    webidlDefineMethod(ctx, dmro_proto, "rotate", qjs_mat_rotate, 0);
    webidlDefineMethod(ctx, dmro_proto, "rotateFromVector", qjs_mat_rotate_from_vec, 0);
    webidlDefineMethod(ctx, dmro_proto, "rotateAxisAngle", qjs_mat_rotate_axis_angle, 0);
    webidlDefineMethod(ctx, dmro_proto, "skewX", qjs_mat_skew_x, 0);
    webidlDefineMethod(ctx, dmro_proto, "skewY", qjs_mat_skew_y, 0);
    webidlDefineMethod(ctx, dmro_proto, "flipX", qjs_mat_flip_x, 0);
    webidlDefineMethod(ctx, dmro_proto, "flipY", qjs_mat_flip_y, 0);
    webidlDefineMethod(ctx, dmro_proto, "multiply", qjs_mat_multiply, 0);
    webidlDefineMethod(ctx, dmro_proto, "inverse", qjs_mat_inverse, 0);
    webidlDefineMethod(ctx, dmro_proto, "transformPoint", qjs_mat_transform_point, 0);
    webidlDefineMethod(ctx, dmro_proto, "toFloat32Array", qjs_mat_to_f32, 0);
    webidlDefineMethod(ctx, dmro_proto, "toFloat64Array", qjs_mat_to_f64, 0);
    webidlDefineMethod(ctx, dmro_proto, "toJSON", qjs_mat_to_json, 0);
    webidlDefineMethod(ctx, dmro_proto, "toString", qjs_mat_to_string, 0);
    webidlDefineToStringTag(ctx, dmro_proto, "DOMMatrixReadOnly");
    JS_SetClassProto(ctx, g_dommatrixro_class_id, JS_DupValue(ctx, dmro_proto));
    const dmro_ctor = unsafe { JS_NewCFunction2(ctx, qjs_dommatrixro_ctor, "DOMMatrixReadOnly", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, dmro_ctor, dmro_proto);
    webidlDefineMethod(ctx, dmro_ctor, "fromMatrix", qjs_dommatrixro_from_matrix, 0);
    webidlDefineMethod(ctx, dmro_ctor, "fromFloat32Array", qjs_dommatrixro_from_f32, 1);
    webidlDefineMethod(ctx, dmro_ctor, "fromFloat64Array", qjs_dommatrixro_from_f64, 1);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "DOMMatrixReadOnly", dmro_ctor, JS_PROP_C_W_E); }

    const dm_proto = JS_NewObject(ctx);
    * = JS_SetPrototype(ctx, dm_proto, dmro_proto);
    webidlDefineGetterSetter(ctx, dm_proto, "a", qjs_mat_get_m11, qjs_mat_set_m11);
    webidlDefineGetterSetter(ctx, dm_proto, "b", qjs_mat_get_m12, qjs_mat_set_m12);
    webidlDefineGetterSetter(ctx, dm_proto, "c", qjs_mat_get_m21, qjs_mat_set_m21);
    webidlDefineGetterSetter(ctx, dm_proto, "d", qjs_mat_get_m22, qjs_mat_set_m22);
    webidlDefineGetterSetter(ctx, dm_proto, "e", qjs_mat_get_m41, qjs_mat_set_m41);
    webidlDefineGetterSetter(ctx, dm_proto, "f", qjs_mat_get_m42, qjs_mat_set_m42);
    webidlDefineGetterSetter(ctx, dm_proto, "m11", qjs_mat_get_m11, qjs_mat_set_m11);
    webidlDefineGetterSetter(ctx, dm_proto, "m12", qjs_mat_get_m12, qjs_mat_set_m12);
    webidlDefineGetterSetter(ctx, dm_proto, "m13", qjs_mat_get_m13, qjs_mat_set_m13);
    webidlDefineGetterSetter(ctx, dm_proto, "m14", qjs_mat_get_m14, qjs_mat_set_m14);
    webidlDefineGetterSetter(ctx, dm_proto, "m21", qjs_mat_get_m21, qjs_mat_set_m21);
    webidlDefineGetterSetter(ctx, dm_proto, "m22", qjs_mat_get_m22, qjs_mat_set_m22);
    webidlDefineGetterSetter(ctx, dm_proto, "m23", qjs_mat_get_m23, qjs_mat_set_m23);
    webidlDefineGetterSetter(ctx, dm_proto, "m24", qjs_mat_get_m24, qjs_mat_set_m24);
    webidlDefineGetterSetter(ctx, dm_proto, "m31", qjs_mat_get_m31, qjs_mat_set_m31);
    webidlDefineGetterSetter(ctx, dm_proto, "m32", qjs_mat_get_m32, qjs_mat_set_m32);
    webidlDefineGetterSetter(ctx, dm_proto, "m33", qjs_mat_get_m33, qjs_mat_set_m33);
    webidlDefineGetterSetter(ctx, dm_proto, "m34", qjs_mat_get_m34, qjs_mat_set_m34);
    webidlDefineGetterSetter(ctx, dm_proto, "m41", qjs_mat_get_m41, qjs_mat_set_m41);
    webidlDefineGetterSetter(ctx, dm_proto, "m42", qjs_mat_get_m42, qjs_mat_set_m42);
    webidlDefineGetterSetter(ctx, dm_proto, "m43", qjs_mat_get_m43, qjs_mat_set_m43);
    webidlDefineGetterSetter(ctx, dm_proto, "m44", qjs_mat_get_m44, qjs_mat_set_m44);
    webidlDefineMethod(ctx, dm_proto, "multiplySelf", qjs_mat_multiply_self, 0);
    webidlDefineMethod(ctx, dm_proto, "preMultiplySelf", qjs_mat_pre_multiply_self, 0);
    webidlDefineMethod(ctx, dm_proto, "translateSelf", qjs_mat_translate_self, 0);
    webidlDefineMethod(ctx, dm_proto, "scaleSelf", qjs_mat_scale_self, 0);
    webidlDefineMethod(ctx, dm_proto, "scale3dSelf", qjs_mat_scale3d_self, 0);
    webidlDefineMethod(ctx, dm_proto, "rotateSelf", qjs_mat_rotate_self, 0);
    webidlDefineMethod(ctx, dm_proto, "rotateFromVectorSelf", qjs_mat_rotate_from_vec_self, 0);
    webidlDefineMethod(ctx, dm_proto, "rotateAxisAngleSelf", qjs_mat_rotate_axis_angle_self, 0);
    webidlDefineMethod(ctx, dm_proto, "skewXSelf", qjs_mat_skew_x_self, 0);
    webidlDefineMethod(ctx, dm_proto, "skewYSelf", qjs_mat_skew_y_self, 0);
    webidlDefineMethod(ctx, dm_proto, "setMatrixValue", qjs_mat_set_matrix_value, 1);
    webidlDefineMethod(ctx, dm_proto, "invertSelf", qjs_mat_invert_self, 0);
    webidlDefineToStringTag(ctx, dm_proto, "DOMMatrix");
    JS_SetClassProto(ctx, g_dommatrix_class_id, JS_DupValue(ctx, dm_proto));
    const dm_ctor = unsafe { JS_NewCFunction2(ctx, qjs_dommatrix_ctor, "DOMMatrix", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, dm_ctor, dm_proto);
    webidlDefineMethod(ctx, dm_ctor, "fromMatrix", qjs_dommatrix_from_matrix, 0);
    webidlDefineMethod(ctx, dm_ctor, "fromFloat32Array", qjs_dommatrix_from_f32, 1);
    webidlDefineMethod(ctx, dm_ctor, "fromFloat64Array", qjs_dommatrix_from_f64, 1);
    unsafe {
        * = JS_DefinePropertyValueStr(ctx, global_obj, "DOMMatrix", JS_DupValue(ctx, dm_ctor), JS_PROP_C_W_E);
        * = JS_DefinePropertyValueStr(ctx, global_obj, "WebKitCSSMatrix", dm_ctor, JS_PROP_C_W_E);
    }
    JS_FreeValue(ctx, dm_proto);
    JS_FreeValue(ctx, dmro_proto);

    // 3. CSSStyleValue
    const sv_proto = JS_NewObject(ctx);
    webidlDefineMethod(ctx, sv_proto, "toString", qjs_css_style_value_to_string, 0);
    webidlDefineToStringTag(ctx, sv_proto, "CSSStyleValue");
    JS_SetClassProto(ctx, g_css_style_value_class_id, JS_DupValue(ctx, sv_proto));
    const sv_ctor = unsafe { JS_NewCFunction2(ctx, qjs_css_style_value_ctor, "CSSStyleValue", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, sv_ctor, sv_proto);
    webidlDefineMethod(ctx, sv_ctor, "parse", qjs_css_style_value_parse, 2);
    webidlDefineMethod(ctx, sv_ctor, "parseAll", qjs_css_style_value_parse_all, 2);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "CSSStyleValue", sv_ctor, JS_PROP_C_W_E); }

    // CSSImageValue
    const iv_proto = JS_NewObject(ctx);
    * = JS_SetPrototype(ctx, iv_proto, sv_proto);
    webidlDefineToStringTag(ctx, iv_proto, "CSSImageValue");
    JS_SetClassProto(ctx, g_css_image_value_class_id, JS_DupValue(ctx, iv_proto));
    const iv_ctor = unsafe { JS_NewCFunction2(ctx, qjs_css_image_value_ctor, "CSSImageValue", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, iv_ctor, iv_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "CSSImageValue", iv_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, iv_proto);

    // CSSKeywordValue
    const kw_proto = JS_NewObject(ctx);
    * = JS_SetPrototype(ctx, kw_proto, sv_proto);
    webidlDefineGetterSetter(ctx, kw_proto, "value", qjs_css_keyword_value_get_value, qjs_css_keyword_value_set_value);
    webidlDefineToStringTag(ctx, kw_proto, "CSSKeywordValue");
    JS_SetClassProto(ctx, g_css_keyword_value_class_id, JS_DupValue(ctx, kw_proto));
    const kw_ctor = unsafe { JS_NewCFunction2(ctx, qjs_css_keyword_value_ctor, "CSSKeywordValue", 1, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, kw_ctor, kw_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "CSSKeywordValue", kw_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, kw_proto);

    // CSSNumericValue
    const nv_proto = JS_NewObject(ctx);
    * = JS_SetPrototype(ctx, nv_proto, sv_proto);
    webidlDefineMethod(ctx, nv_proto, "type", qjs_css_numeric_type, 0);
    webidlDefineMethod(ctx, nv_proto, "add", qjs_css_numeric_add, 0);
    webidlDefineMethod(ctx, nv_proto, "sub", qjs_css_numeric_sub, 0);
    webidlDefineMethod(ctx, nv_proto, "mul", qjs_css_numeric_mul, 0);
    webidlDefineMethod(ctx, nv_proto, "div", qjs_css_numeric_div, 0);
    webidlDefineMethod(ctx, nv_proto, "min", qjs_css_numeric_min, 0);
    webidlDefineMethod(ctx, nv_proto, "max", qjs_css_numeric_max, 0);
    webidlDefineMethod(ctx, nv_proto, "equals", qjs_css_numeric_equals, 0);
    webidlDefineMethod(ctx, nv_proto, "to", qjs_css_numeric_to, 1);
    webidlDefineMethod(ctx, nv_proto, "toSum", qjs_css_numeric_to_sum, 0);
    webidlDefineToStringTag(ctx, nv_proto, "CSSNumericValue");
    JS_SetClassProto(ctx, g_css_numeric_value_class_id, JS_DupValue(ctx, nv_proto));
    const nv_ctor = unsafe { JS_NewCFunction2(ctx, qjs_css_style_value_ctor, "CSSNumericValue", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, nv_ctor, nv_proto);
    webidlDefineMethod(ctx, nv_ctor, "parse", qjs_css_numeric_parse, 1);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "CSSNumericValue", nv_ctor, JS_PROP_C_W_E); }

    // CSSUnitValue
    const uv_proto = JS_NewObject(ctx);
    * = JS_SetPrototype(ctx, uv_proto, nv_proto);
    webidlDefineGetterSetter(ctx, uv_proto, "value", qjs_css_unit_value_get_value, qjs_css_unit_value_set_value);
    webidlDefineGetterSetter(ctx, uv_proto, "unit", qjs_css_unit_value_get_unit, null);
    webidlDefineMethod(ctx, uv_proto, "toString", qjs_css_unit_value_to_string, 0);
    webidlDefineToStringTag(ctx, uv_proto, "CSSUnitValue");
    JS_SetClassProto(ctx, g_css_unit_value_class_id, JS_DupValue(ctx, uv_proto));
    const uv_ctor = unsafe { JS_NewCFunction2(ctx, qjs_css_unit_value_ctor, "CSSUnitValue", 2, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, uv_ctor, uv_proto);
    webidlDefineMethod(ctx, uv_ctor, "parse", qjs_css_style_value_parse, 2);
    webidlDefineMethod(ctx, uv_ctor, "parseAll", qjs_css_style_value_parse_all, 2);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "CSSUnitValue", uv_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, uv_proto);

    // CSSNumericArray
    const na_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, na_proto, "length", qjs_css_num_array_get_length, null);
    webidlDefineMethod(ctx, na_proto, "values", qjs_css_num_array_values, 0);
    webidlDefineMethod(ctx, na_proto, "entries", qjs_css_num_array_entries, 0);
    webidlDefineMethod(ctx, na_proto, "keys", qjs_css_num_array_keys, 0);
    webidlDefineMethod(ctx, na_proto, "forEach", qjs_css_num_array_for_each, 1);
    defineSymbolIterator(ctx, na_proto, qjs_css_num_array_values);
    webidlDefineToStringTag(ctx, na_proto, "CSSNumericArray");
    JS_SetClassProto(ctx, g_css_numeric_array_class_id, JS_DupValue(ctx, na_proto));
    const na_ctor = unsafe { JS_NewCFunction2(ctx, qjs_css_num_array_ctor, "CSSNumericArray", 1, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, na_ctor, na_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "CSSNumericArray", na_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, na_proto);

    // CSSMathValue
    const mv_proto = JS_NewObject(ctx);
    * = JS_SetPrototype(ctx, mv_proto, nv_proto);
    webidlDefineGetterSetter(ctx, mv_proto, "operator", qjs_css_math_get_operator, null);
    webidlDefineToStringTag(ctx, mv_proto, "CSSMathValue");
    JS_SetClassProto(ctx, g_css_math_value_class_id, JS_DupValue(ctx, mv_proto));
    const mv_ctor = unsafe { JS_NewCFunction2(ctx, qjs_css_style_value_ctor, "CSSMathValue", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, mv_ctor, mv_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "CSSMathValue", mv_ctor, JS_PROP_C_W_E); }

    // CSSMathSum / Product / Min / Max
    const msum_proto = JS_NewObject(ctx); * = JS_SetPrototype(ctx, msum_proto, mv_proto);
    webidlDefineGetterSetter(ctx, msum_proto, "values", qjs_css_math_variadic_get_values, null);
    webidlDefineMethod(ctx, msum_proto, "toString", qjs_css_math_sum_to_string, 0);
    webidlDefineToStringTag(ctx, msum_proto, "CSSMathSum");
    JS_SetClassProto(ctx, g_css_math_sum_class_id, JS_DupValue(ctx, msum_proto));
    const msum_ctor = unsafe { JS_NewCFunction2(ctx, qjs_css_math_sum_ctor, "CSSMathSum", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, msum_ctor, msum_proto);
    webidlDefineMethod(ctx, msum_ctor, "parse", qjs_css_style_value_parse, 2);
    webidlDefineMethod(ctx, msum_ctor, "parseAll", qjs_css_style_value_parse_all, 2);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "CSSMathSum", msum_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, msum_proto);

    const mprod_proto = JS_NewObject(ctx); * = JS_SetPrototype(ctx, mprod_proto, mv_proto);
    webidlDefineGetterSetter(ctx, mprod_proto, "values", qjs_css_math_variadic_get_values, null);
    webidlDefineMethod(ctx, mprod_proto, "toString", qjs_css_math_product_to_string, 0);
    webidlDefineToStringTag(ctx, mprod_proto, "CSSMathProduct");
    JS_SetClassProto(ctx, g_css_math_product_class_id, JS_DupValue(ctx, mprod_proto));
    const mprod_ctor = unsafe { JS_NewCFunction2(ctx, qjs_css_math_product_ctor, "CSSMathProduct", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, mprod_ctor, mprod_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "CSSMathProduct", mprod_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, mprod_proto);

    const mmin_proto = JS_NewObject(ctx); * = JS_SetPrototype(ctx, mmin_proto, mv_proto);
    webidlDefineGetterSetter(ctx, mmin_proto, "values", qjs_css_math_variadic_get_values, null);
    webidlDefineMethod(ctx, mmin_proto, "toString", qjs_css_math_min_max_to_string, 0);
    webidlDefineToStringTag(ctx, mmin_proto, "CSSMathMin");
    JS_SetClassProto(ctx, g_css_math_min_class_id, JS_DupValue(ctx, mmin_proto));
    const mmin_ctor = unsafe { JS_NewCFunction2(ctx, qjs_css_math_min_ctor, "CSSMathMin", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, mmin_ctor, mmin_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "CSSMathMin", mmin_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, mmin_proto);

    const mmax_proto = JS_NewObject(ctx); * = JS_SetPrototype(ctx, mmax_proto, mv_proto);
    webidlDefineGetterSetter(ctx, mmax_proto, "values", qjs_css_math_variadic_get_values, null);
    webidlDefineMethod(ctx, mmax_proto, "toString", qjs_css_math_min_max_to_string, 0);
    webidlDefineToStringTag(ctx, mmax_proto, "CSSMathMax");
    JS_SetClassProto(ctx, g_css_math_max_class_id, JS_DupValue(ctx, mmax_proto));
    const mmax_ctor = unsafe { JS_NewCFunction2(ctx, qjs_css_math_max_ctor, "CSSMathMax", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, mmax_ctor, mmax_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "CSSMathMax", mmax_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, mmax_proto);

    const mneg_proto = JS_NewObject(ctx); * = JS_SetPrototype(ctx, mneg_proto, mv_proto);
    webidlDefineGetterSetter(ctx, mneg_proto, "value", qjs_css_math_unary_get_value, null);
    webidlDefineMethod(ctx, mneg_proto, "toString", qjs_css_math_negate_to_string, 0);
    webidlDefineToStringTag(ctx, mneg_proto, "CSSMathNegate");
    JS_SetClassProto(ctx, g_css_math_negate_class_id, JS_DupValue(ctx, mneg_proto));
    const mneg_ctor = unsafe { JS_NewCFunction2(ctx, qjs_css_math_negate_ctor, "CSSMathNegate", 1, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, mneg_ctor, mneg_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "CSSMathNegate", mneg_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, mneg_proto);

    const minv_proto = JS_NewObject(ctx); * = JS_SetPrototype(ctx, minv_proto, mv_proto);
    webidlDefineGetterSetter(ctx, minv_proto, "value", qjs_css_math_unary_get_value, null);
    webidlDefineMethod(ctx, minv_proto, "toString", qjs_css_math_invert_to_string, 0);
    webidlDefineToStringTag(ctx, minv_proto, "CSSMathInvert");
    JS_SetClassProto(ctx, g_css_math_invert_class_id, JS_DupValue(ctx, minv_proto));
    const minv_ctor = unsafe { JS_NewCFunction2(ctx, qjs_css_math_invert_ctor, "CSSMathInvert", 1, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, minv_ctor, minv_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "CSSMathInvert", minv_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, minv_proto);

    const mclamp_proto = JS_NewObject(ctx); * = JS_SetPrototype(ctx, mclamp_proto, mv_proto);
    webidlDefineGetterSetter(ctx, mclamp_proto, "lower", qjs_css_math_clamp_get_lower, null);
    webidlDefineGetterSetter(ctx, mclamp_proto, "value", qjs_css_math_clamp_get_value, null);
    webidlDefineGetterSetter(ctx, mclamp_proto, "upper", qjs_css_math_clamp_get_upper, null);
    webidlDefineMethod(ctx, mclamp_proto, "toString", qjs_css_math_clamp_to_string, 0);
    webidlDefineToStringTag(ctx, mclamp_proto, "CSSMathClamp");
    JS_SetClassProto(ctx, g_css_math_clamp_class_id, JS_DupValue(ctx, mclamp_proto));
    const mclamp_ctor = unsafe { JS_NewCFunction2(ctx, qjs_css_math_clamp_ctor, "CSSMathClamp", 3, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, mclamp_ctor, mclamp_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "CSSMathClamp", mclamp_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, mclamp_proto);
    JS_FreeValue(ctx, mv_proto);
    JS_FreeValue(ctx, nv_proto);

    // 4. CSSColorValue & Color Subclasses
    const cv_proto = JS_NewObject(ctx);
    * = JS_SetPrototype(ctx, cv_proto, sv_proto);
    webidlDefineToStringTag(ctx, cv_proto, "CSSColorValue");
    JS_SetClassProto(ctx, g_css_color_value_class_id, JS_DupValue(ctx, cv_proto));
    const cv_ctor = unsafe { JS_NewCFunction2(ctx, qjs_css_style_value_ctor, "CSSColorValue", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, cv_ctor, cv_proto);
    webidlDefineMethod(ctx, cv_ctor, "parse", qjs_css_color_value_parse, 1);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "CSSColorValue", cv_ctor, JS_PROP_C_W_E); }

    const rgb_proto = JS_NewObject(ctx); * = JS_SetPrototype(ctx, rgb_proto, cv_proto);
    webidlDefineGetterSetter(ctx, rgb_proto, "r", qjs_css_rgb_get_r, qjs_css_rgb_set_r);
    webidlDefineGetterSetter(ctx, rgb_proto, "g", qjs_css_rgb_get_g, qjs_css_rgb_set_g);
    webidlDefineGetterSetter(ctx, rgb_proto, "b", qjs_css_rgb_get_b, qjs_css_rgb_set_b);
    webidlDefineGetterSetter(ctx, rgb_proto, "alpha", qjs_css_rgb_get_alpha, qjs_css_rgb_set_alpha);
    webidlDefineMethod(ctx, rgb_proto, "toString", qjs_css_rgb_to_string, 0);
    webidlDefineToStringTag(ctx, rgb_proto, "CSSRGB");
    JS_SetClassProto(ctx, g_css_rgb_class_id, JS_DupValue(ctx, rgb_proto));
    const rgb_ctor = unsafe { JS_NewCFunction2(ctx, qjs_css_rgb_ctor, "CSSRGB", 3, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, rgb_ctor, rgb_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "CSSRGB", rgb_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, rgb_proto);

    const hsl_proto = JS_NewObject(ctx); * = JS_SetPrototype(ctx, hsl_proto, cv_proto);
    webidlDefineGetterSetter(ctx, hsl_proto, "h", qjs_css_hsl_get_h, qjs_css_hsl_set_h);
    webidlDefineGetterSetter(ctx, hsl_proto, "s", qjs_css_hsl_get_s, qjs_css_hsl_set_s);
    webidlDefineGetterSetter(ctx, hsl_proto, "l", qjs_css_hsl_get_l, qjs_css_hsl_set_l);
    webidlDefineGetterSetter(ctx, hsl_proto, "alpha", qjs_css_hsl_get_alpha, qjs_css_hsl_set_alpha);
    webidlDefineMethod(ctx, hsl_proto, "toString", qjs_css_hsl_to_string, 0);
    webidlDefineToStringTag(ctx, hsl_proto, "CSSHSL");
    JS_SetClassProto(ctx, g_css_hsl_class_id, JS_DupValue(ctx, hsl_proto));
    const hsl_ctor = unsafe { JS_NewCFunction2(ctx, qjs_css_hsl_ctor, "CSSHSL", 3, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, hsl_ctor, hsl_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "CSSHSL", hsl_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, hsl_proto);

    const hwb_proto = JS_NewObject(ctx); * = JS_SetPrototype(ctx, hwb_proto, cv_proto);
    webidlDefineGetterSetter(ctx, hwb_proto, "h", qjs_css_hwb_get_h, qjs_css_hwb_set_h);
    webidlDefineGetterSetter(ctx, hwb_proto, "w", qjs_css_hwb_get_w, qjs_css_hwb_set_w);
    webidlDefineGetterSetter(ctx, hwb_proto, "b", qjs_css_hwb_get_b, qjs_css_hwb_set_b);
    webidlDefineGetterSetter(ctx, hwb_proto, "alpha", qjs_css_hwb_get_alpha, qjs_css_hwb_set_alpha);
    webidlDefineMethod(ctx, hwb_proto, "toString", qjs_css_hwb_to_string, 0);
    webidlDefineToStringTag(ctx, hwb_proto, "CSSHWB");
    JS_SetClassProto(ctx, g_css_hwb_class_id, JS_DupValue(ctx, hwb_proto));
    const hwb_ctor = unsafe { JS_NewCFunction2(ctx, qjs_css_hwb_ctor, "CSSHWB", 3, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, hwb_ctor, hwb_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "CSSHWB", hwb_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, hwb_proto);

    const lab_proto = JS_NewObject(ctx); * = JS_SetPrototype(ctx, lab_proto, cv_proto);
    webidlDefineGetterSetter(ctx, lab_proto, "l", qjs_css_lab_get_l, qjs_css_lab_set_l);
    webidlDefineGetterSetter(ctx, lab_proto, "a", qjs_css_lab_get_a, qjs_css_lab_set_a);
    webidlDefineGetterSetter(ctx, lab_proto, "b", qjs_css_lab_get_b, qjs_css_lab_set_b);
    webidlDefineGetterSetter(ctx, lab_proto, "alpha", qjs_css_lab_get_alpha, qjs_css_lab_set_alpha);
    webidlDefineMethod(ctx, lab_proto, "toString", qjs_css_lab_to_string, 0);
    webidlDefineToStringTag(ctx, lab_proto, "CSSLab");
    JS_SetClassProto(ctx, g_css_lab_class_id, JS_DupValue(ctx, lab_proto));
    const lab_ctor = unsafe { JS_NewCFunction2(ctx, qjs_css_lab_ctor, "CSSLab", 3, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, lab_ctor, lab_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "CSSLab", lab_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, lab_proto);

    const oklab_proto = JS_NewObject(ctx); * = JS_SetPrototype(ctx, oklab_proto, cv_proto);
    webidlDefineGetterSetter(ctx, oklab_proto, "l", qjs_css_lab_get_l, qjs_css_lab_set_l);
    webidlDefineGetterSetter(ctx, oklab_proto, "a", qjs_css_lab_get_a, qjs_css_lab_set_a);
    webidlDefineGetterSetter(ctx, oklab_proto, "b", qjs_css_lab_get_b, qjs_css_lab_set_b);
    webidlDefineGetterSetter(ctx, oklab_proto, "alpha", qjs_css_lab_get_alpha, qjs_css_lab_set_alpha);
    webidlDefineMethod(ctx, oklab_proto, "toString", qjs_css_lab_to_string, 0);
    webidlDefineToStringTag(ctx, oklab_proto, "CSSOKLab");
    JS_SetClassProto(ctx, g_css_oklab_class_id, JS_DupValue(ctx, oklab_proto));
    const oklab_ctor = unsafe { JS_NewCFunction2(ctx, qjs_css_oklab_ctor, "CSSOKLab", 3, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, oklab_ctor, oklab_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "CSSOKLab", oklab_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, oklab_proto);

    const lch_proto = JS_NewObject(ctx); * = JS_SetPrototype(ctx, lch_proto, cv_proto);
    webidlDefineGetterSetter(ctx, lch_proto, "l", qjs_css_lch_get_l, qjs_css_lch_set_l);
    webidlDefineGetterSetter(ctx, lch_proto, "c", qjs_css_lch_get_c, qjs_css_lch_set_c);
    webidlDefineGetterSetter(ctx, lch_proto, "h", qjs_css_lch_get_h, qjs_css_lch_set_h);
    webidlDefineGetterSetter(ctx, lch_proto, "alpha", qjs_css_lch_get_alpha, qjs_css_lch_set_alpha);
    webidlDefineMethod(ctx, lch_proto, "toString", qjs_css_lch_to_string, 0);
    webidlDefineToStringTag(ctx, lch_proto, "CSSLCH");
    JS_SetClassProto(ctx, g_css_lch_class_id, JS_DupValue(ctx, lch_proto));
    const lch_ctor = unsafe { JS_NewCFunction2(ctx, qjs_css_lch_ctor, "CSSLCH", 3, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, lch_ctor, lch_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "CSSLCH", lch_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, lch_proto);

    const oklch_proto = JS_NewObject(ctx); * = JS_SetPrototype(ctx, oklch_proto, cv_proto);
    webidlDefineGetterSetter(ctx, oklch_proto, "l", qjs_css_lch_get_l, qjs_css_lch_set_l);
    webidlDefineGetterSetter(ctx, oklch_proto, "c", qjs_css_lch_get_c, qjs_css_lch_set_c);
    webidlDefineGetterSetter(ctx, oklch_proto, "h", qjs_css_lch_get_h, qjs_css_lch_set_h);
    webidlDefineGetterSetter(ctx, oklch_proto, "alpha", qjs_css_lch_get_alpha, qjs_css_lch_set_alpha);
    webidlDefineMethod(ctx, oklch_proto, "toString", qjs_css_lch_to_string, 0);
    webidlDefineToStringTag(ctx, oklch_proto, "CSSOKLCH");
    JS_SetClassProto(ctx, g_css_oklch_class_id, JS_DupValue(ctx, oklch_proto));
    const oklch_ctor = unsafe { JS_NewCFunction2(ctx, qjs_css_oklch_ctor, "CSSOKLCH", 3, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, oklch_ctor, oklch_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "CSSOKLCH", oklch_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, oklch_proto);

    const col_proto = JS_NewObject(ctx); * = JS_SetPrototype(ctx, col_proto, cv_proto);
    webidlDefineGetterSetter(ctx, col_proto, "colorSpace", qjs_css_color_get_space, qjs_css_color_set_space);
    webidlDefineGetterSetter(ctx, col_proto, "channels", qjs_css_color_get_channels, qjs_css_color_set_channels);
    webidlDefineGetterSetter(ctx, col_proto, "alpha", qjs_css_color_get_alpha, qjs_css_color_set_alpha);
    webidlDefineMethod(ctx, col_proto, "toString", qjs_css_color_to_string, 0);
    webidlDefineToStringTag(ctx, col_proto, "CSSColor");
    JS_SetClassProto(ctx, g_css_color_class_id, JS_DupValue(ctx, col_proto));
    const col_ctor = unsafe { JS_NewCFunction2(ctx, qjs_css_color_ctor, "CSSColor", 2, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, col_ctor, col_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "CSSColor", col_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, col_proto);
    JS_FreeValue(ctx, cv_proto);

    // 5. CSSVariableReferenceValue & CSSUnparsedValue
    const vr_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, vr_proto, "variable", qjs_css_var_ref_get_var, qjs_css_var_ref_set_var);
    webidlDefineGetterSetter(ctx, vr_proto, "fallback", qjs_css_var_ref_get_fallback, null);
    webidlDefineMethod(ctx, vr_proto, "toString", qjs_css_var_ref_to_string, 0);
    webidlDefineToStringTag(ctx, vr_proto, "CSSVariableReferenceValue");
    JS_SetClassProto(ctx, g_css_var_ref_class_id, JS_DupValue(ctx, vr_proto));
    const vr_ctor = unsafe { JS_NewCFunction2(ctx, qjs_css_var_ref_ctor, "CSSVariableReferenceValue", 1, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, vr_ctor, vr_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "CSSVariableReferenceValue", vr_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, vr_proto);

    const up_proto = JS_NewObject(ctx); * = JS_SetPrototype(ctx, up_proto, sv_proto);
    webidlDefineGetterSetter(ctx, up_proto, "length", qjs_css_unparsed_get_length, null);
    webidlDefineMethod(ctx, up_proto, "toString", qjs_css_unparsed_to_string, 0);
    attachArrayIterator(ctx, up_proto);
    webidlDefineToStringTag(ctx, up_proto, "CSSUnparsedValue");
    JS_SetClassProto(ctx, g_css_unparsed_value_class_id, JS_DupValue(ctx, up_proto));
    const up_ctor = unsafe { JS_NewCFunction2(ctx, qjs_css_unparsed_ctor, "CSSUnparsedValue", 1, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, up_ctor, up_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "CSSUnparsedValue", up_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, up_proto);

    // 6. CSSTransformComponent & Subclasses
    const tc_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, tc_proto, "is2D", qjs_transform_comp_get_is2d, qjs_transform_comp_set_is2d);
    webidlDefineMethod(ctx, tc_proto, "toMatrix", qjs_transform_comp_to_matrix, 0);
    webidlDefineMethod(ctx, tc_proto, "toString", qjs_transform_comp_to_string, 0);
    webidlDefineToStringTag(ctx, tc_proto, "CSSTransformComponent");
    JS_SetClassProto(ctx, g_css_transform_comp_class_id, JS_DupValue(ctx, tc_proto));
    const tc_ctor = unsafe { JS_NewCFunction2(ctx, qjs_transform_comp_ctor, "CSSTransformComponent", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, tc_ctor, tc_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "CSSTransformComponent", tc_ctor, JS_PROP_C_W_E); }

    const tr_proto = JS_NewObject(ctx); * = JS_SetPrototype(ctx, tr_proto, tc_proto);
    webidlDefineGetterSetter(ctx, tr_proto, "x", qjs_translate_get_x, qjs_translate_set_x);
    webidlDefineGetterSetter(ctx, tr_proto, "y", qjs_translate_get_y, qjs_translate_set_y);
    webidlDefineGetterSetter(ctx, tr_proto, "z", qjs_translate_get_z, qjs_translate_set_z);
    webidlDefineMethod(ctx, tr_proto, "toMatrix", qjs_translate_to_matrix, 0);
    webidlDefineMethod(ctx, tr_proto, "toString", qjs_translate_to_string, 0);
    webidlDefineToStringTag(ctx, tr_proto, "CSSTranslate");
    JS_SetClassProto(ctx, g_css_translate_class_id, JS_DupValue(ctx, tr_proto));
    const tr_ctor = unsafe { JS_NewCFunction2(ctx, qjs_translate_ctor, "CSSTranslate", 2, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, tr_ctor, tr_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "CSSTranslate", tr_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, tr_proto);

    const rot_proto = JS_NewObject(ctx); * = JS_SetPrototype(ctx, rot_proto, tc_proto);
    webidlDefineGetterSetter(ctx, rot_proto, "x", qjs_rotate_get_x, qjs_rotate_set_x);
    webidlDefineGetterSetter(ctx, rot_proto, "y", qjs_rotate_get_y, qjs_rotate_set_y);
    webidlDefineGetterSetter(ctx, rot_proto, "z", qjs_rotate_get_z, qjs_rotate_set_z);
    webidlDefineGetterSetter(ctx, rot_proto, "angle", qjs_rotate_get_angle, qjs_rotate_set_angle);
    webidlDefineMethod(ctx, rot_proto, "toMatrix", qjs_rotate_to_matrix, 0);
    webidlDefineMethod(ctx, rot_proto, "toString", qjs_rotate_to_string, 0);
    webidlDefineToStringTag(ctx, rot_proto, "CSSRotate");
    JS_SetClassProto(ctx, g_css_rotate_class_id, JS_DupValue(ctx, rot_proto));
    const rot_ctor = unsafe { JS_NewCFunction2(ctx, qjs_rotate_ctor, "CSSRotate", 1, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, rot_ctor, rot_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "CSSRotate", rot_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, rot_proto);

    const sc_proto = JS_NewObject(ctx); * = JS_SetPrototype(ctx, sc_proto, tc_proto);
    webidlDefineGetterSetter(ctx, sc_proto, "x", qjs_scale_get_x, qjs_scale_set_x);
    webidlDefineGetterSetter(ctx, sc_proto, "y", qjs_scale_get_y, qjs_scale_set_y);
    webidlDefineGetterSetter(ctx, sc_proto, "z", qjs_scale_get_z, qjs_scale_set_z);
    webidlDefineMethod(ctx, sc_proto, "toMatrix", qjs_scale_to_matrix, 0);
    webidlDefineMethod(ctx, sc_proto, "toString", qjs_scale_to_string, 0);
    webidlDefineToStringTag(ctx, sc_proto, "CSSScale");
    JS_SetClassProto(ctx, g_css_scale_class_id, JS_DupValue(ctx, sc_proto));
    const sc_ctor = unsafe { JS_NewCFunction2(ctx, qjs_scale_ctor, "CSSScale", 2, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, sc_ctor, sc_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "CSSScale", sc_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, sc_proto);

    const sk_proto = JS_NewObject(ctx); * = JS_SetPrototype(ctx, sk_proto, tc_proto);
    webidlDefineGetterSetter(ctx, sk_proto, "ax", qjs_skew_get_ax, qjs_skew_set_ax);
    webidlDefineGetterSetter(ctx, sk_proto, "ay", qjs_skew_get_ay, qjs_skew_set_ay);
    webidlDefineMethod(ctx, sk_proto, "toMatrix", qjs_skew_to_matrix, 0);
    webidlDefineMethod(ctx, sk_proto, "toString", qjs_skew_to_string, 0);
    webidlDefineToStringTag(ctx, sk_proto, "CSSSkew");
    JS_SetClassProto(ctx, g_css_skew_class_id, JS_DupValue(ctx, sk_proto));
    const sk_ctor = unsafe { JS_NewCFunction2(ctx, qjs_skew_ctor, "CSSSkew", 2, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, sk_ctor, sk_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "CSSSkew", sk_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, sk_proto);

    const skx_proto = JS_NewObject(ctx); * = JS_SetPrototype(ctx, skx_proto, tc_proto);
    webidlDefineGetterSetter(ctx, skx_proto, "ax", qjs_skew_x_get, qjs_skew_x_set);
    webidlDefineMethod(ctx, skx_proto, "toMatrix", qjs_skew_x_to_matrix, 0);
    webidlDefineMethod(ctx, skx_proto, "toString", qjs_skew_x_to_string, 0);
    webidlDefineToStringTag(ctx, skx_proto, "CSSSkewX");
    JS_SetClassProto(ctx, g_css_skew_x_class_id, JS_DupValue(ctx, skx_proto));
    const skx_ctor = unsafe { JS_NewCFunction2(ctx, qjs_skew_x_ctor, "CSSSkewX", 1, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, skx_ctor, skx_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "CSSSkewX", skx_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, skx_proto);

    const sky_proto = JS_NewObject(ctx); * = JS_SetPrototype(ctx, sky_proto, tc_proto);
    webidlDefineGetterSetter(ctx, sky_proto, "ay", qjs_skew_y_get, qjs_skew_y_set);
    webidlDefineMethod(ctx, sky_proto, "toMatrix", qjs_skew_y_to_matrix, 0);
    webidlDefineMethod(ctx, sky_proto, "toString", qjs_skew_y_to_string, 0);
    webidlDefineToStringTag(ctx, sky_proto, "CSSSkewY");
    JS_SetClassProto(ctx, g_css_skew_y_class_id, JS_DupValue(ctx, sky_proto));
    const sky_ctor = unsafe { JS_NewCFunction2(ctx, qjs_skew_y_ctor, "CSSSkewY", 1, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, sky_ctor, sky_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "CSSSkewY", sky_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, sky_proto);

    const per_proto = JS_NewObject(ctx); * = JS_SetPrototype(ctx, per_proto, tc_proto);
    webidlDefineGetterSetter(ctx, per_proto, "length", qjs_perspective_get_len, qjs_perspective_set_len);
    webidlDefineMethod(ctx, per_proto, "toMatrix", qjs_perspective_to_matrix, 0);
    webidlDefineMethod(ctx, per_proto, "toString", qjs_perspective_to_string, 0);
    webidlDefineToStringTag(ctx, per_proto, "CSSPerspective");
    JS_SetClassProto(ctx, g_css_perspective_class_id, JS_DupValue(ctx, per_proto));
    const per_ctor = unsafe { JS_NewCFunction2(ctx, qjs_perspective_ctor, "CSSPerspective", 1, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, per_ctor, per_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "CSSPerspective", per_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, per_proto);

    const mc_proto = JS_NewObject(ctx); * = JS_SetPrototype(ctx, mc_proto, tc_proto);
    webidlDefineGetterSetter(ctx, mc_proto, "matrix", qjs_matrix_comp_get_matrix, qjs_matrix_comp_set_matrix);
    webidlDefineMethod(ctx, mc_proto, "toMatrix", qjs_matrix_comp_to_matrix, 0);
    webidlDefineToStringTag(ctx, mc_proto, "CSSMatrixComponent");
    JS_SetClassProto(ctx, g_css_matrix_comp_class_id, JS_DupValue(ctx, mc_proto));
    const mc_ctor = unsafe { JS_NewCFunction2(ctx, qjs_matrix_comp_ctor, "CSSMatrixComponent", 1, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, mc_ctor, mc_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "CSSMatrixComponent", mc_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, mc_proto);
    JS_FreeValue(ctx, tc_proto);

    // CSSTransformValue
    const tv_proto = JS_NewObject(ctx); * = JS_SetPrototype(ctx, tv_proto, sv_proto);
    webidlDefineGetterSetter(ctx, tv_proto, "length", qjs_transform_value_get_length, null);
    webidlDefineGetterSetter(ctx, tv_proto, "is2D", qjs_transform_value_get_is2d, null);
    webidlDefineMethod(ctx, tv_proto, "toMatrix", qjs_transform_value_to_matrix, 0);
    webidlDefineMethod(ctx, tv_proto, "toString", qjs_transform_value_to_string, 0);
    attachArrayIterator(ctx, tv_proto);
    webidlDefineToStringTag(ctx, tv_proto, "CSSTransformValue");
    JS_SetClassProto(ctx, g_css_transform_value_class_id, JS_DupValue(ctx, tv_proto));
    const tv_ctor = unsafe { JS_NewCFunction2(ctx, qjs_transform_value_ctor, "CSSTransformValue", 1, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, tv_ctor, tv_proto);
    webidlDefineMethod(ctx, tv_ctor, "parse", qjs_css_style_value_parse, 2);
    webidlDefineMethod(ctx, tv_ctor, "parseAll", qjs_css_style_value_parse_all, 2);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "CSSTransformValue", tv_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, tv_proto);
    JS_FreeValue(ctx, sv_proto);

    // 7. StylePropertyMapReadOnly & StylePropertyMap
    const spmro_proto = JS_NewObject(ctx);
    webidlDefineMethod(ctx, spmro_proto, "get", qjs_spm_get, 1);
    webidlDefineMethod(ctx, spmro_proto, "getAll", qjs_spm_get_all, 1);
    webidlDefineMethod(ctx, spmro_proto, "has", qjs_spm_has, 1);
    webidlDefineGetterSetter(ctx, spmro_proto, "size", qjs_spm_get_size, null);
    webidlDefineMethod(ctx, spmro_proto, "entries", qjs_spm_entries, 0);
    webidlDefineMethod(ctx, spmro_proto, "keys", qjs_spm_keys, 0);
    webidlDefineMethod(ctx, spmro_proto, "values", qjs_spm_values, 0);
    webidlDefineMethod(ctx, spmro_proto, "forEach", qjs_spm_for_each, 1);
    {
        const g = JS_GetGlobalObject(ctx); defer JS_FreeValue(ctx, g);
        const sym_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Symbol") }; defer JS_FreeValue(ctx, sym_ctor);
        const sym_iter = unsafe { JS_GetPropertyStr(ctx, sym_ctor, "iterator") }; defer JS_FreeValue(ctx, sym_iter);
        const sym_atom = JS_ValueToAtom(ctx, sym_iter); defer JS_FreeAtom(ctx, sym_atom);
        const entries_fn = unsafe { JS_GetPropertyStr(ctx, spmro_proto, "entries") };
        * = unsafe { JS_DefinePropertyValue(ctx, spmro_proto, sym_atom, entries_fn, JS_PROP_C_W_E) };
    }
    webidlDefineToStringTag(ctx, spmro_proto, "StylePropertyMapReadOnly");
    JS_SetClassProto(ctx, g_style_prop_map_ro_class_id, JS_DupValue(ctx, spmro_proto));
    const spmro_ctor = unsafe { JS_NewCFunction2(ctx, qjs_spm_ro_ctor, "StylePropertyMapReadOnly", 1, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, spmro_ctor, spmro_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "StylePropertyMapReadOnly", spmro_ctor, JS_PROP_C_W_E); }

    const spm_proto = JS_NewObject(ctx); * = JS_SetPrototype(ctx, spm_proto, spmro_proto);
    webidlDefineMethod(ctx, spm_proto, "set", qjs_spm_set, 2);
    webidlDefineMethod(ctx, spm_proto, "append", qjs_spm_append, 2);
    webidlDefineMethod(ctx, spm_proto, "delete", qjs_spm_delete, 1);
    webidlDefineMethod(ctx, spm_proto, "clear", qjs_spm_clear, 0);
    webidlDefineToStringTag(ctx, spm_proto, "StylePropertyMap");
    JS_SetClassProto(ctx, g_style_prop_map_class_id, JS_DupValue(ctx, spm_proto));
    const spm_ctor = unsafe { JS_NewCFunction2(ctx, qjs_spm_ctor, "StylePropertyMap", 1, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, spm_ctor, spm_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "StylePropertyMap", spm_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, spm_proto);
    JS_FreeValue(ctx, spmro_proto);
}
