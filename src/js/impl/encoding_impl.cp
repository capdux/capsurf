// src/js/impl/encoding_impl.cp
// Native CP implementation for TextDecoder & TextEncoder (Phase 1321B)

import { lookupEncodingLabel, EncodingLabel } from "cap:encoding";
import { EUC_KR_LUT } from "./euckr_table.cp";
import {
    JSRuntime,
    JSContext,
    JSClassDef,
    JSGCObjectHeader,
    JSValue,
    JS_TAG_OBJECT,
    JS_NewClassID,
    JS_NewClass,
    JS_NewObject,
    JS_NewObjectClass,
    JS_SetClassProto,
    JS_SetPrototype,
    JS_SetConstructor,
    JS_GetGlobalObject,
    JS_GetPropertyStr,
    JS_DefinePropertyValueStr,
    JS_NewCFunction2,
    JS_NewCFunctionData2,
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
    JS_GetTypedArrayBuffer,
    JS_GetException,
    JS_GetUint8Array,
    JS_SetPropertyStr,
    JS_PROP_C_W_E,
    jsInt,
    jsFloat,
    jsBool,
    jsToBool,
    jsNewString,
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
    webidlThrowRangeError,
    webidlDefineMethod,
    webidlDefineGetterSetter,
    webidlDefineToStringTag,
} from "../webidl_runtime.cp";

pub let g_textdecoder_class_id: u32 = 0;
pub let g_textencoder_class_id: u32 = 0;
pub let g_count_qs_class_id: u32 = 0;
pub let g_bytelength_qs_class_id: u32 = 0;
pub let g_textencoderstream_class_id: u32 = 0;
pub let g_textdecoderstream_class_id: u32 = 0;

@c {
    fn JS_IsDataView(val: JSValue): bool;
}

struct CodePair {
    key: u16,
    cp: u16,
}

const W1252_TABLE: [32]u16 = [
    0x20AC, 0x0081, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021,
    0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0x008D, 0x017D, 0x008F,
    0x0090, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014,
    0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0x009D, 0x017E, 0x0178,
];

const ISO_8859_2_TABLE: [96]u16 = [
    0x00A0, 0x0104, 0x02D8, 0x0141, 0x00A4, 0x013D, 0x015A, 0x00A7, 0x00A8, 0x0160, 0x015E, 0x0164, 0x0179, 0x00AD, 0x017D, 0x017B,
    0x00B0, 0x0105, 0x02DB, 0x0142, 0x00B4, 0x013E, 0x015B, 0x02C7, 0x00B8, 0x0161, 0x015F, 0x0165, 0x017A, 0x02DD, 0x017E, 0x017C,
    0x0154, 0x00C1, 0x00C2, 0x0102, 0x00C4, 0x0139, 0x0106, 0x00C7, 0x010C, 0x00C9, 0x0118, 0x00CB, 0x011A, 0x00CD, 0x00CE, 0x010E,
    0x0110, 0x0143, 0x0147, 0x00D3, 0x00D4, 0x0150, 0x00D6, 0x00D7, 0x0158, 0x016E, 0x00DA, 0x0170, 0x00DC, 0x00DD, 0x0162, 0x00DF,
    0x0155, 0x00E1, 0x00E2, 0x0103, 0x00E4, 0x013A, 0x0107, 0x00E7, 0x010D, 0x00E9, 0x0119, 0x00EB, 0x011B, 0x00ED, 0x00EE, 0x010F,
    0x0111, 0x0144, 0x0148, 0x00F3, 0x00F4, 0x0151, 0x00F6, 0x00F7, 0x0159, 0x016F, 0x00FA, 0x0171, 0x00FC, 0x00FD, 0x0163, 0x02D9,
];

const ISO_8859_14_TABLE: [96]u16 = [
    0x00A0, 0x1E02, 0x1E03, 0x00A3, 0x010A, 0x010B, 0x1E0A, 0x00A7, 0x1E80, 0x00A9, 0x1E82, 0x1E0B, 0x1EF2, 0x00AD, 0x00AE, 0x0178,
    0x1E1E, 0x1E1F, 0x0120, 0x0121, 0x1E40, 0x1E41, 0x00B6, 0x1E56, 0x1E81, 0x1E57, 0x1E83, 0x1E60, 0x1EF3, 0x1E84, 0x1E85, 0x1E61,
    0x00C0, 0x00C1, 0x00C2, 0x00C3, 0x00C4, 0x00C5, 0x00C6, 0x00C7, 0x00C8, 0x00C9, 0x00CA, 0x00CB, 0x00CC, 0x00CD, 0x00CE, 0x00CF,
    0x0174, 0x00D1, 0x00D2, 0x00D3, 0x00D4, 0x00D5, 0x00D6, 0x1E6A, 0x00D8, 0x00D9, 0x00DA, 0x00DB, 0x00DC, 0x00DD, 0x0176, 0x00DF,
    0x00E0, 0x00E1, 0x00E2, 0x00E3, 0x00E4, 0x00E5, 0x00E6, 0x00E7, 0x00E8, 0x00E9, 0x00EA, 0x00EB, 0x00EC, 0x00ED, 0x00EE, 0x00EF,
    0x0175, 0x00F1, 0x00F2, 0x00F3, 0x00F4, 0x00F5, 0x00F6, 0x1E6B, 0x00F8, 0x00F9, 0x00FA, 0x00FB, 0x00FC, 0x00FD, 0x0177, 0x00FF,
];

const SJIS_MAP: [4]CodePair = [
    CodePair{ key: 0x93FA, cp: 0x65E5 },
    CodePair{ key: 0x967B, cp: 0x672C },
    CodePair{ key: 0x8CEA, cp: 0x8A9E },
    CodePair{ key: 0x9085, cp: 0x6C34 },
];

const GBK_MAP: [2]CodePair = [
    CodePair{ key: 0xD6D0, cp: 0x4E2D },
    CodePair{ key: 0xCEC4, cp: 0x6587 },
];

enum DecoderKind {
    Utf8,
    Utf16Le,
    Utf16Be,
    Windows1252,
    Iso8859_2,
    Iso8859_14,
    ShiftJis,
    Gbk,
    Gb18030,
    Iso2022Jp,
    EucKr,
    FallbackAscii,
}

struct TextDecoderData {
    kind: DecoderKind,
    encoding_name: []const u8,
    fatal: bool,
    ignore_bom: bool,
    bom_seen: bool,
    iso_state: u8,
    pending: [4]u8,
    pending_len: u8,
}

struct TextEncoderData {
    dummy: u8,
}

fn appendUtf8Cp(alloc: std.mem.Allocator, out: *std.ArrayListUnmanaged(u8), cp: u32) {
    if (cp < 0x80) {
        out.append(alloc, @as(u8, @intCast(cp))) catch {};
    } else if (cp < 0x800) {
        out.append(alloc, @as(u8, @intCast(0xC0 | (cp >> 6)))) catch {};
        out.append(alloc, @as(u8, @intCast(0x80 | (cp & 0x3F)))) catch {};
    } else if (cp < 0x10000) {
        out.append(alloc, @as(u8, @intCast(0xE0 | (cp >> 12)))) catch {};
        out.append(alloc, @as(u8, @intCast(0x80 | ((cp >> 6) & 0x3F)))) catch {};
        out.append(alloc, @as(u8, @intCast(0x80 | (cp & 0x3F)))) catch {};
    } else {
        out.append(alloc, @as(u8, @intCast(0xF0 | (cp >> 18)))) catch {};
        out.append(alloc, @as(u8, @intCast(0x80 | ((cp >> 12) & 0x3F)))) catch {};
        out.append(alloc, @as(u8, @intCast(0x80 | ((cp >> 6) & 0x3F)))) catch {};
        out.append(alloc, @as(u8, @intCast(0x80 | (cp & 0x3F)))) catch {};
    }
}

fn appendReplacement(alloc: std.mem.Allocator, out: *std.ArrayListUnmanaged(u8)) {
    out.appendSlice(alloc, "\xEF\xBF\xBD") catch {};
}

fn resolveDecoderKind(raw: []const u8): struct { kind: DecoderKind, name: []const u8 }? {
    const t = std.mem.trim(u8, raw, " \t\n\r\x0c");
    if (std.ascii.eqlIgnoreCase(t, "iso-8859-2") || std.ascii.eqlIgnoreCase(t, "iso_8859-2") ||
        std.ascii.eqlIgnoreCase(t, "iso8859-2") || std.ascii.eqlIgnoreCase(t, "iso88592") ||
        std.ascii.eqlIgnoreCase(t, "latin2") || std.ascii.eqlIgnoreCase(t, "l2") ||
        std.ascii.eqlIgnoreCase(t, "csisolatin2") || std.ascii.eqlIgnoreCase(t, "iso-ir-101"))
    {
        return .{ kind: DecoderKind.Iso8859_2, name: "iso-8859-2" };
    }
    if (std.ascii.eqlIgnoreCase(t, "iso-8859-14") || std.ascii.eqlIgnoreCase(t, "iso8859-14") ||
        std.ascii.eqlIgnoreCase(t, "iso885914") || std.ascii.eqlIgnoreCase(t, "iso_8859-14") ||
        std.ascii.eqlIgnoreCase(t, "iso-ir-199") || std.ascii.eqlIgnoreCase(t, "latin8") ||
        std.ascii.eqlIgnoreCase(t, "l8") || std.ascii.eqlIgnoreCase(t, "iso-celtic"))
    {
        return .{ kind: DecoderKind.Iso8859_14, name: "iso-8859-14" };
    }
    if (lbl := lookupEncodingLabel(t)) {
        return switch (lbl) {
            .Utf8 => .{ kind: DecoderKind.Utf8, name: "utf-8" },
            .Utf16Le => .{ kind: DecoderKind.Utf16Le, name: "utf-16le" },
            .Utf16Be => .{ kind: DecoderKind.Utf16Be, name: "utf-16be" },
            .Windows1252 => .{ kind: DecoderKind.Windows1252, name: "windows-1252" },
            .ShiftJis => .{ kind: DecoderKind.ShiftJis, name: "shift_jis" },
            .Gbk => .{ kind: DecoderKind.Gbk, name: "gbk" },
            .Gb18030 => .{ kind: DecoderKind.Gb18030, name: "gb18030" },
            .Iso2022Jp => .{ kind: DecoderKind.Iso2022Jp, name: "iso-2022-jp" },
            .EucKr => .{ kind: DecoderKind.EucKr, name: "euc-kr" },
            .EucJp => .{ kind: DecoderKind.FallbackAscii, name: "euc-jp" },
            .Big5 => .{ kind: DecoderKind.FallbackAscii, name: "big5" },
            * => null,
        };
    }
    return null;
}

@c fn qjs_textdecoder_finalizer(rt: *JSRuntime, val: JSValue) {
    * = rt;
    if (ptr := JS_GetOpaque(val, g_textdecoder_class_id)) {
        let data = unsafe { @as(*TextDecoderData, @ptrCast(ptr)) };
        std.heap.c_allocator.destroy(data);
    }
}

@c fn qjs_textencoder_finalizer(rt: *JSRuntime, val: JSValue) {
    * = rt;
    if (ptr := JS_GetOpaque(val, g_textencoder_class_id)) {
        let data = unsafe { @as(*TextEncoderData, @ptrCast(ptr)) };
        std.heap.c_allocator.destroy(data);
    }
}

@c fn qjs_textdecoder_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'TextDecoder': Please use the 'new' operator.");
    }
    let label_str: []const u8 = "utf-8";
    let label_ptr: ([*]const u8)? = null;
    if (argc >= 1 && !jsIsUndefined(unsafe { argv[0] })) {
        let len: usize = 0;
        label_ptr = JS_ToCStringLen2(ctx, &len, unsafe { argv[0] }, 0);
        if (label_ptr == null) return jsException();
        label_str = unsafe { label_ptr.?[0..len] };
    }
    defer {
        if (label_ptr != null) JS_FreeCString(ctx, label_ptr);
    }

    const resolved = resolveDecoderKind(label_str) ?? {
        return webidlThrowRangeError(ctx, "Failed to construct 'TextDecoder': The encoding label provided is invalid.");
    };

    let fatal = false;
    let ignore_bom = false;
    if (argc >= 2 && !jsIsUndefined(unsafe { argv[1] }) && !jsIsNull(unsafe { argv[1] })) {
        if (unsafe { argv[1] }.tag != JS_TAG_OBJECT) {
            return webidlThrowTypeError(ctx, "Failed to construct 'TextDecoder': parameter 2 ('options') is not an object.");
        }
        const f_v = JS_GetPropertyStr(ctx, unsafe { argv[1] }, "fatal");
        fatal = jsToBool(ctx, f_v);
        JS_FreeValue(ctx, f_v);
        const b_v = JS_GetPropertyStr(ctx, unsafe { argv[1] }, "ignoreBOM");
        ignore_bom = jsToBool(ctx, b_v);
        JS_FreeValue(ctx, b_v);
    }

    const obj = JS_NewObjectClass(ctx, g_textdecoder_class_id);
    if (jsIsException(obj)) return obj;

    const nt_proto = JS_GetPropertyStr(ctx, new_target, "prototype");
    if (!jsIsUndefined(nt_proto) && !jsIsException(nt_proto)) {
        * = JS_SetPrototype(ctx, obj, nt_proto);
    }
    JS_FreeValue(ctx, nt_proto);

    let data = std.heap.c_allocator.create(TextDecoderData) catch {
        JS_FreeValue(ctx, obj);
        return jsException();
    };
    data.* = TextDecoderData{
        kind: resolved.kind,
        encoding_name: resolved.name,
        fatal: fatal,
        ignore_bom: ignore_bom,
        bom_seen: false,
        iso_state: 0,
        pending: [0; 4],
        pending_len: 0,
    };
    * = JS_SetOpaque(obj, unsafe { @ptrCast(data) });
    return obj;
}

@c fn qjs_textdecoder_get_encoding(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_textdecoder_class_id) ?? return jsException();
    let data = unsafe { @as(*TextDecoderData, @ptrCast(ptr)) };
    return jsNewString(ctx, data.encoding_name);
}

@c fn qjs_textdecoder_get_fatal(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_textdecoder_class_id) ?? return jsException();
    let data = unsafe { @as(*TextDecoderData, @ptrCast(ptr)) };
    return jsBool(data.fatal);
}

@c fn qjs_textdecoder_get_ignore_bom(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_textdecoder_class_id) ?? return jsException();
    let data = unsafe { @as(*TextDecoderData, @ptrCast(ptr)) };
    return jsBool(data.ignore_bom);
}

@c fn qjs_textdecoder_decode(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_textdecoder_class_id) ?? return jsException();
    let data = unsafe { @as(*TextDecoderData, @ptrCast(ptr)) };

    const alloc = std.heap.c_allocator;
    let empty_in: [0]u8 = [];
    let input_bytes: []u8 = empty_in[0..0];
    let free_input = false;
    defer {
        if (free_input) alloc.free(input_bytes);
    }

    if (argc >= 1 && !jsIsUndefined(unsafe { argv[0] })) {
        const arg0 = unsafe { argv[0] };
        let ab_len: usize = 0;
        if (ab_ptr := JS_GetArrayBuffer(ctx, &ab_len, arg0)) {
            if (ab_len > 0) {
                input_bytes = alloc.alloc(u8, ab_len) catch return jsException();
                free_input = true;
                @memcpy(input_bytes, unsafe { ab_ptr[0..ab_len] });
            }
        } else {
            const ab_exc = JS_GetException(ctx);
            JS_FreeValue(ctx, ab_exc);
            let off: usize = 0;
            let blen: usize = 0;
            let bpe: usize = 0;
            const view_ab = JS_GetTypedArrayBuffer(ctx, arg0, &off, &blen, &bpe);
            if (!jsIsException(view_ab)) {
                defer JS_FreeValue(ctx, view_ab);
                let full_len: usize = 0;
                if (full_ptr := JS_GetArrayBuffer(ctx, &full_len, view_ab)) {
                    if (off + blen <= full_len && blen > 0) {
                        input_bytes = alloc.alloc(u8, blen) catch return jsException();
                        free_input = true;
                        @memcpy(input_bytes, unsafe { full_ptr[off .. off + blen] });
                    }
                }
            } else {
                const exc = JS_GetException(ctx);
                JS_FreeValue(ctx, exc);
                if (JS_IsDataView(arg0)) {
                    const buf_prop = unsafe { JS_GetPropertyStr(ctx, arg0, "buffer") };
                    defer JS_FreeValue(ctx, buf_prop);
                    const off_prop = unsafe { JS_GetPropertyStr(ctx, arg0, "byteOffset") };
                    defer JS_FreeValue(ctx, off_prop);
                    const len_prop = unsafe { JS_GetPropertyStr(ctx, arg0, "byteLength") };
                    defer JS_FreeValue(ctx, len_prop);
                    let boff: f64 = 0.0;
                    let blen2: f64 = 0.0;
                    * = JS_ToFloat64(ctx, &boff, off_prop);
                    * = JS_ToFloat64(ctx, &blen2, len_prop);
                    let full_len: usize = 0;
                    if (full_ptr := JS_GetArrayBuffer(ctx, &full_len, buf_prop)) {
                        const uoff = if (boff >= 0.0) @as(usize, @intFromFloat(boff)) else @as(usize, 0);
                        const ulen = if (blen2 >= 0.0) @as(usize, @intFromFloat(blen2)) else @as(usize, 0);
                        if (uoff + ulen <= full_len && ulen > 0) {
                            input_bytes = alloc.alloc(u8, ulen) catch return jsException();
                            free_input = true;
                            @memcpy(input_bytes, unsafe { full_ptr[uoff .. uoff + ulen] });
                        }
                    }
                } else {
                    return webidlThrowTypeError(ctx, "Failed to execute 'decode' on 'TextDecoder': The provided value is not of type '(ArrayBufferView or ArrayBuffer)'");
                }
            }
        }
    }

    let stream = false;
    if (argc >= 2 && !jsIsUndefined(unsafe { argv[1] }) && !jsIsNull(unsafe { argv[1] })) {
        const st_v = JS_GetPropertyStr(ctx, unsafe { argv[1] }, "stream");
        stream = jsToBool(ctx, st_v);
        JS_FreeValue(ctx, st_v);
    }

    const p_len = @as(usize, data.pending_len);
    let buf = input_bytes;
    let free_buf = false;
    if (p_len > 0) {
        buf = alloc.alloc(u8, p_len + input_bytes.len) catch return jsException();
        free_buf = true;
        @memcpy(buf[0..p_len], data.pending[0..p_len]);
        if (input_bytes.len > 0) {
            @memcpy(buf[p_len..], input_bytes);
        }
    }
    defer {
        if (free_buf) alloc.free(buf);
    }
    data.pending_len = 0;

    let out = std.ArrayListUnmanaged(u8).empty;
    defer out.deinit(alloc);

    if (data.kind == DecoderKind.Utf8) {
        let i: usize = 0;
        while (i < buf.len) {
            const b1 = buf[i];
            if (b1 < 0x80) {
                out.append(alloc, b1) catch {};
                i += 1;
            } else if (b1 >= 0xC2 && b1 <= 0xDF) {
                if (i + 1 >= buf.len) {
                    if (stream) {
                        data.pending[0] = b1;
                        data.pending_len = 1;
                        break;
                    }
                    if (data.fatal) {
                        data.pending_len = 0;
                        data.bom_seen = false;
                        return webidlThrowTypeError(ctx, "The encoded data was not valid.");
                    }
                    appendReplacement(alloc, &out);
                    i += 1;
                } else {
                    const b2 = buf[i + 1];
                    if ((b2 & 0xC0) != 0x80) {
                        if (data.fatal) {
                            data.pending_len = 0;
                            data.bom_seen = false;
                            return webidlThrowTypeError(ctx, "The encoded data was not valid.");
                        }
                        appendReplacement(alloc, &out);
                        i += 1;
                    } else {
                        out.append(alloc, b1) catch {};
                        out.append(alloc, b2) catch {};
                        i += 2;
                    }
                }
            } else if (b1 >= 0xE0 && b1 <= 0xEF) {
                if (i + 1 < buf.len) {
                    const b2 = buf[i + 1];
                    const lo2: u8 = if (b1 == 0xE0) 0xA0 else 0x80;
                    const hi2: u8 = if (b1 == 0xED) 0x9F else 0xBF;
                    if (b2 < lo2 || b2 > hi2) {
                        if (data.fatal) {
                            data.pending_len = 0;
                            data.bom_seen = false;
                            return webidlThrowTypeError(ctx, "The encoded data was not valid.");
                        }
                        appendReplacement(alloc, &out);
                        i += 1;
                        continue;
                    }
                }
                if (i + 2 >= buf.len) {
                    if (stream) {
                        const rem = buf.len - i;
                        @memcpy(data.pending[0..rem], buf[i..]);
                        data.pending_len = @as(u8, @intCast(rem));
                        break;
                    }
                    if (data.fatal) {
                        data.pending_len = 0;
                        data.bom_seen = false;
                        return webidlThrowTypeError(ctx, "The encoded data was not valid.");
                    }
                    appendReplacement(alloc, &out);
                    if (i + 1 < buf.len && (buf[i + 1] & 0xC0) == 0x80) i += 2 else i += 1;
                } else {
                    const b2 = buf[i + 1];
                    const b3 = buf[i + 2];
                    if ((b3 & 0xC0) != 0x80) {
                        if (data.fatal) {
                            data.pending_len = 0;
                            data.bom_seen = false;
                            return webidlThrowTypeError(ctx, "The encoded data was not valid.");
                        }
                        appendReplacement(alloc, &out);
                        i += 2;
                    } else {
                        out.append(alloc, b1) catch {};
                        out.append(alloc, b2) catch {};
                        out.append(alloc, b3) catch {};
                        i += 3;
                    }
                }
            } else if (b1 >= 0xF0 && b1 <= 0xF4) {
                if (i + 1 < buf.len) {
                    const b2 = buf[i + 1];
                    const lo2: u8 = if (b1 == 0xF0) 0x90 else 0x80;
                    const hi2: u8 = if (b1 == 0xF4) 0x8F else 0xBF;
                    if (b2 < lo2 || b2 > hi2) {
                        if (data.fatal) {
                            data.pending_len = 0;
                            data.bom_seen = false;
                            return webidlThrowTypeError(ctx, "The encoded data was not valid.");
                        }
                        appendReplacement(alloc, &out);
                        i += 1;
                        continue;
                    }
                }
                if (i + 2 < buf.len && (buf[i + 2] & 0xC0) != 0x80) {
                    if (data.fatal) {
                        data.pending_len = 0;
                        data.bom_seen = false;
                        return webidlThrowTypeError(ctx, "The encoded data was not valid.");
                    }
                    appendReplacement(alloc, &out);
                    i += 2;
                    continue;
                }
                if (i + 3 >= buf.len) {
                    if (stream) {
                        const rem = buf.len - i;
                        @memcpy(data.pending[0..rem], buf[i..]);
                        data.pending_len = @as(u8, @intCast(rem));
                        break;
                    }
                    if (data.fatal) {
                        data.pending_len = 0;
                        data.bom_seen = false;
                        return webidlThrowTypeError(ctx, "The encoded data was not valid.");
                    }
                    appendReplacement(alloc, &out);
                    if (i + 2 < buf.len && (buf[i + 2] & 0xC0) == 0x80) i += 3
                    else if (i + 1 < buf.len && (buf[i + 1] & 0xC0) == 0x80) i += 2
                    else i += 1;
                } else {
                    const b2 = buf[i + 1];
                    const b3 = buf[i + 2];
                    const b4 = buf[i + 3];
                    if ((b4 & 0xC0) != 0x80) {
                        if (data.fatal) {
                            data.pending_len = 0;
                            data.bom_seen = false;
                            return webidlThrowTypeError(ctx, "The encoded data was not valid.");
                        }
                        appendReplacement(alloc, &out);
                        i += 3;
                    } else {
                        out.append(alloc, b1) catch {};
                        out.append(alloc, b2) catch {};
                        out.append(alloc, b3) catch {};
                        out.append(alloc, b4) catch {};
                        i += 4;
                    }
                }
            } else {
                if (data.fatal) {
                    data.pending_len = 0;
                    data.bom_seen = false;
                    return webidlThrowTypeError(ctx, "The encoded data was not valid.");
                }
                appendReplacement(alloc, &out);
                i += 1;
            }
        }
        let res_slice = out.items;
        if (!data.ignore_bom && !data.bom_seen && res_slice.len > 0) {
            data.bom_seen = true;
            if (res_slice.len >= 3 && res_slice[0] == 0xEF && res_slice[1] == 0xBB && res_slice[2] == 0xBF) {
                res_slice = res_slice[3..];
            }
        }
        if (!stream) {
            data.bom_seen = false;
            data.pending_len = 0;
        }
        return jsNewString(ctx, res_slice);
    }

    if (data.kind == DecoderKind.Utf16Le || data.kind == DecoderKind.Utf16Be) {
        const be = data.kind == DecoderKind.Utf16Be;
        let i: usize = 0;
        while (i + 1 < buf.len) {
            const cu: u16 = if (be)
                ((@as(u16, buf[i]) << 8) | @as(u16, buf[i + 1]))
            else
                (@as(u16, buf[i]) | (@as(u16, buf[i + 1]) << 8));
            if (cu >= 0xD800 && cu <= 0xDBFF) {
                if (i + 3 >= buf.len) break;
                const cu2: u16 = if (be)
                    ((@as(u16, buf[i + 2]) << 8) | @as(u16, buf[i + 3]))
                else
                    (@as(u16, buf[i + 2]) | (@as(u16, buf[i + 3]) << 8));
                if (cu2 >= 0xDC00 && cu2 <= 0xDFFF) {
                    const cp = ((@as(u32, cu) - 0xD800) << 10) + (@as(u32, cu2) - 0xDC00) + 0x10000;
                    appendUtf8Cp(alloc, &out, cp);
                    i += 4;
                } else if (data.fatal) {
                    data.pending_len = 0;
                    data.bom_seen = false;
                    return webidlThrowTypeError(ctx, "The encoded data was not valid.");
                } else {
                    appendReplacement(alloc, &out);
                    i += 2;
                }
            } else if (cu >= 0xDC00 && cu <= 0xDFFF) {
                if (data.fatal) {
                    data.pending_len = 0;
                    data.bom_seen = false;
                    return webidlThrowTypeError(ctx, "The encoded data was not valid.");
                }
                appendReplacement(alloc, &out);
                i += 2;
            } else {
                appendUtf8Cp(alloc, &out, @as(u32, cu));
                i += 2;
            }
        }
        if (i < buf.len) {
            if (stream) {
                const rem = buf.len - i;
                @memcpy(data.pending[0..rem], buf[i..]);
                data.pending_len = @as(u8, @intCast(rem));
            } else if (data.fatal) {
                data.pending_len = 0;
                data.bom_seen = false;
                return webidlThrowTypeError(ctx, "The encoded data was not valid.");
            } else {
                appendReplacement(alloc, &out);
            }
        }
        let res_slice = out.items;
        if (!data.ignore_bom && !data.bom_seen && res_slice.len > 0) {
            data.bom_seen = true;
            if (res_slice.len >= 3 && res_slice[0] == 0xEF && res_slice[1] == 0xBB && res_slice[2] == 0xBF) {
                res_slice = res_slice[3..];
            }
        }
        if (!stream) {
            data.bom_seen = false;
            data.pending_len = 0;
        }
        return jsNewString(ctx, res_slice);
    }

    if (data.kind == DecoderKind.Iso2022Jp) {
        let st = data.iso_state;
        let i: usize = 0;
        while (i < buf.len) : (i += 1) {
            const b = buf[i];
            if (st == 4) {
                if (b == 0x24) { st = 5; continue; }
                if (b == 0x28) { st = 6; continue; }
                if (data.fatal) { data.iso_state = 0; return webidlThrowTypeError(ctx, "The encoded data was not valid."); }
                appendReplacement(alloc, &out);
                st = 0;
                if (b == 0x1B) { st = 4; continue; }
                if (b == 0x0E || b == 0x0F || b > 0x7F) { appendReplacement(alloc, &out); continue; }
                appendUtf8Cp(alloc, &out, @as(u32, b));
                continue;
            }
            if (st == 5) {
                if (b == 0x40 || b == 0x42) { st = 3; continue; }
                if (data.fatal) { data.iso_state = 0; return webidlThrowTypeError(ctx, "The encoded data was not valid."); }
                appendReplacement(alloc, &out);
                st = 0;
                continue;
            }
            if (st == 6) {
                if (b == 0x42 || b == 0x4A) { st = if (b == 0x4A) 1 else 0; continue; }
                if (b == 0x49) { st = 2; continue; }
                if (data.fatal) { data.iso_state = 0; return webidlThrowTypeError(ctx, "The encoded data was not valid."); }
                appendReplacement(alloc, &out);
                st = 0;
                continue;
            }
            if (b == 0x1B) { st = 4; continue; }
            if (b == 0x0E || b == 0x0F || b > 0x7F) {
                if (data.fatal) { data.iso_state = 0; return webidlThrowTypeError(ctx, "The encoded data was not valid."); }
                appendReplacement(alloc, &out);
                continue;
            }
            if (st == 2 && b >= 0x21 && b <= 0x5F) {
                appendUtf8Cp(alloc, &out, 0xFF61 + @as(u32, b - 0x21));
            } else if (st == 1 && b == 0x5C) {
                appendUtf8Cp(alloc, &out, 0x00A5);
            } else if (st == 1 && b == 0x7E) {
                appendUtf8Cp(alloc, &out, 0x203E);
            } else {
                appendUtf8Cp(alloc, &out, @as(u32, b));
            }
        }
        if (!stream && (st == 4 || st == 5 || st == 6)) {
            if (data.fatal) { data.iso_state = 0; return webidlThrowTypeError(ctx, "The encoded data was not valid."); }
            appendReplacement(alloc, &out);
            st = 0;
        }
        data.iso_state = if (stream) st else 0;
        return jsNewString(ctx, out.items);
    }

    if (data.kind == DecoderKind.Windows1252) {
        if (data.kind == DecoderKind.EucKr) {
        let i: usize = 0;
        while (i < buf.len) {
            const b1 = buf[i];
            if (b1 < 0x80) {
                out.append(alloc, b1) catch {};
                i += 1;
            } else if (b1 >= 0x81 && b1 <= 0xFE) {
                if (i + 1 >= buf.len) {
                    if (stream) {
                        data.pending[0] = b1;
                        data.pending_len = 1;
                        break;
                    }
                    if (data.fatal) return webidlThrowTypeError(ctx, "The encoded data was not valid.");
                    appendReplacement(alloc, &out);
                    i += 1;
                } else {
                    const b2 = buf[i + 1];
                    if (b2 >= 0x41 && b2 <= 0xFE) {
                        const idx: usize = (@as(usize, b1 - 0x81) * 190 + @as(usize, b2 - 0x41)) * 2;
                        const cp: u32 = @as(u32, EUC_KR_LUT[idx]) | (@as(u32, EUC_KR_LUT[idx + 1]) << 8);
                        if (cp != 0) {
                            appendUtf8Cp(alloc, &out, cp);
                            i += 2;
                        } else {
                            if (b2 < 0x80) { i += 1; } else { i += 2; }
                            if (data.fatal) return webidlThrowTypeError(ctx, "The encoded data was not valid.");
                            appendReplacement(alloc, &out);
                        }
                    } else {
                        if (b2 < 0x80) { i += 1; } else { i += 2; }
                        if (data.fatal) return webidlThrowTypeError(ctx, "The encoded data was not valid.");
                        appendReplacement(alloc, &out);
                    }
                }
            } else {
                if (data.fatal) return webidlThrowTypeError(ctx, "The encoded data was not valid.");
                appendReplacement(alloc, &out);
                i += 1;
            }
        }
        return jsNewString(ctx, out.items);
    }

    for (b of input_bytes) {
            const cp: u32 = if (b >= 0x80 && b <= 0x9F) @as(u32, W1252_TABLE[b - 0x80]) else @as(u32, b);
            appendUtf8Cp(alloc, &out, cp);
        }
        return jsNewString(ctx, out.items);
    }
    if (data.kind == DecoderKind.Iso8859_2) {
        if (data.kind == DecoderKind.EucKr) {
        let i: usize = 0;
        while (i < buf.len) {
            const b1 = buf[i];
            if (b1 < 0x80) {
                out.append(alloc, b1) catch {};
                i += 1;
            } else if (b1 >= 0x81 && b1 <= 0xFE) {
                if (i + 1 >= buf.len) {
                    if (stream) {
                        data.pending[0] = b1;
                        data.pending_len = 1;
                        break;
                    }
                    if (data.fatal) return webidlThrowTypeError(ctx, "The encoded data was not valid.");
                    appendReplacement(alloc, &out);
                    i += 1;
                } else {
                    const b2 = buf[i + 1];
                    if (b2 >= 0x41 && b2 <= 0xFE) {
                        const idx: usize = (@as(usize, b1 - 0x81) * 190 + @as(usize, b2 - 0x41)) * 2;
                        const cp: u32 = @as(u32, EUC_KR_LUT[idx]) | (@as(u32, EUC_KR_LUT[idx + 1]) << 8);
                        if (cp != 0) {
                            appendUtf8Cp(alloc, &out, cp);
                            i += 2;
                        } else {
                            if (b2 < 0x80) { i += 1; } else { i += 2; }
                            if (data.fatal) return webidlThrowTypeError(ctx, "The encoded data was not valid.");
                            appendReplacement(alloc, &out);
                        }
                    } else {
                        if (b2 < 0x80) { i += 1; } else { i += 2; }
                        if (data.fatal) return webidlThrowTypeError(ctx, "The encoded data was not valid.");
                        appendReplacement(alloc, &out);
                    }
                }
            } else {
                if (data.fatal) return webidlThrowTypeError(ctx, "The encoded data was not valid.");
                appendReplacement(alloc, &out);
                i += 1;
            }
        }
        return jsNewString(ctx, out.items);
    }

    for (b of input_bytes) {
            const cp: u32 = if (b < 0xA0) @as(u32, b) else @as(u32, ISO_8859_2_TABLE[b - 0xA0]);
            appendUtf8Cp(alloc, &out, cp);
        }
        return jsNewString(ctx, out.items);
    }
    if (data.kind == DecoderKind.Iso8859_14) {
        if (data.kind == DecoderKind.EucKr) {
        let i: usize = 0;
        while (i < buf.len) {
            const b1 = buf[i];
            if (b1 < 0x80) {
                out.append(alloc, b1) catch {};
                i += 1;
            } else if (b1 >= 0x81 && b1 <= 0xFE) {
                if (i + 1 >= buf.len) {
                    if (stream) {
                        data.pending[0] = b1;
                        data.pending_len = 1;
                        break;
                    }
                    if (data.fatal) return webidlThrowTypeError(ctx, "The encoded data was not valid.");
                    appendReplacement(alloc, &out);
                    i += 1;
                } else {
                    const b2 = buf[i + 1];
                    if (b2 >= 0x41 && b2 <= 0xFE) {
                        const idx: usize = (@as(usize, b1 - 0x81) * 190 + @as(usize, b2 - 0x41)) * 2;
                        const cp: u32 = @as(u32, EUC_KR_LUT[idx]) | (@as(u32, EUC_KR_LUT[idx + 1]) << 8);
                        if (cp != 0) {
                            appendUtf8Cp(alloc, &out, cp);
                            i += 2;
                        } else {
                            if (b2 < 0x80) { i += 1; } else { i += 2; }
                            if (data.fatal) return webidlThrowTypeError(ctx, "The encoded data was not valid.");
                            appendReplacement(alloc, &out);
                        }
                    } else {
                        if (b2 < 0x80) { i += 1; } else { i += 2; }
                        if (data.fatal) return webidlThrowTypeError(ctx, "The encoded data was not valid.");
                        appendReplacement(alloc, &out);
                    }
                }
            } else {
                if (data.fatal) return webidlThrowTypeError(ctx, "The encoded data was not valid.");
                appendReplacement(alloc, &out);
                i += 1;
            }
        }
        return jsNewString(ctx, out.items);
    }

    for (b of input_bytes) {
            const cp: u32 = if (b < 0xA0) @as(u32, b) else @as(u32, ISO_8859_14_TABLE[b - 0xA0]);
            appendUtf8Cp(alloc, &out, cp);
        }
        return jsNewString(ctx, out.items);
    }

    if (data.kind == DecoderKind.ShiftJis) {
        let i: usize = 0;
        while (i < buf.len) {
            const b1 = buf[i];
            if (b1 < 0x80) {
                out.append(alloc, b1) catch {};
                i += 1;
            } else if (b1 >= 0xA1 && b1 <= 0xDF) {
                appendUtf8Cp(alloc, &out, 0xFF61 + @as(u32, b1 - 0xA1));
                i += 1;
            } else if ((b1 >= 0x81 && b1 <= 0x9F) || (b1 >= 0xE0 && b1 <= 0xFC)) {
                if (i + 1 >= buf.len) {
                    if (stream) { data.pending[0] = b1; data.pending_len = 1; break; }
                    if (data.fatal) return webidlThrowTypeError(ctx, "The encoded data was not valid.");
                    appendReplacement(alloc, &out);
                    i += 1;
                } else {
                    const b2 = buf[i + 1];
                    if ((b2 >= 0x40 && b2 <= 0x7E) || (b2 >= 0x80 && b2 <= 0xFC)) {
                        const key: u16 = (@as(u16, b1) << 8) | @as(u16, b2);
                        if (b1 == 0x82 && b2 >= 0x9F && b2 <= 0xF1) {
                            appendUtf8Cp(alloc, &out, 0x3041 + @as(u32, b2 - 0x9F));
                        } else if (b1 == 0x83 && b2 >= 0x40 && b2 <= 0x96 && b2 != 0x7F) {
                            const adj: u32 = if (b2 > 0x7F) 1 else 0;
                            appendUtf8Cp(alloc, &out, 0x30A1 + @as(u32, b2 - 0x40) - adj);
                        } else {
                            let mapped: u32 = 0xFFFD;
                            for (p of SJIS_MAP) {
                                if (p.key == key) { mapped = @as(u32, p.cp); break; }
                            }
                            appendUtf8Cp(alloc, &out, mapped);
                        }
                        i += 2;
                    } else {
                        if (data.fatal) return webidlThrowTypeError(ctx, "The encoded data was not valid.");
                        appendReplacement(alloc, &out);
                        i += 1;
                    }
                }
            } else {
                if (data.fatal) return webidlThrowTypeError(ctx, "The encoded data was not valid.");
                appendReplacement(alloc, &out);
                i += 1;
            }
        }
        return jsNewString(ctx, out.items);
    }

    if (data.kind == DecoderKind.Gbk || data.kind == DecoderKind.Gb18030) {
        const is_18030 = data.kind == DecoderKind.Gb18030;
        let i: usize = 0;
        while (i < buf.len) {
            const b1 = buf[i];
            if (b1 < 0x80) {
                out.append(alloc, b1) catch {};
                i += 1;
            } else if (b1 == 0x80) {
                appendUtf8Cp(alloc, &out, 0x20AC);
                i += 1;
            } else if (b1 >= 0x81 && b1 <= 0xFE) {
                if (i + 1 >= buf.len) {
                    if (stream) { data.pending[0] = b1; data.pending_len = 1; break; }
                    if (data.fatal) return webidlThrowTypeError(ctx, "The encoded data was not valid.");
                    appendReplacement(alloc, &out);
                    i += 1;
                } else {
                    const b2 = buf[i + 1];
                    if (is_18030 && b2 >= 0x30 && b2 <= 0x39) {
                        if (i + 3 >= buf.len) {
                            if (stream) {
                                const rem = buf.len - i;
                                @memcpy(data.pending[0..rem], buf[i..]);
                                data.pending_len = @as(u8, @intCast(rem));
                                break;
                            }
                            if (data.fatal) return webidlThrowTypeError(ctx, "The encoded data was not valid.");
                            appendReplacement(alloc, &out);
                            i += 1;
                        } else {
                            const b3 = buf[i + 2];
                            const b4 = buf[i + 3];
                            if (b3 >= 0x81 && b3 <= 0xFE && b4 >= 0x30 && b4 <= 0x39) {
                                const ptr_v: u32 = (((@as(u32, b1) - 0x81) * 10 + (@as(u32, b2) - 0x30)) * 126 + (@as(u32, b3) - 0x81)) * 10 + (@as(u32, b4) - 0x30);
                                if (ptr_v == 39263) {
                                    appendUtf8Cp(alloc, &out, 0xFEFF);
                                } else if (ptr_v >= 189000 && ptr_v <= 1237575) {
                                    appendUtf8Cp(alloc, &out, ptr_v - 189000 + 0x10000);
                                } else {
                                    appendReplacement(alloc, &out);
                                }
                                i += 4;
                            } else {
                                if (data.fatal) return webidlThrowTypeError(ctx, "The encoded data was not valid.");
                                appendReplacement(alloc, &out);
                                i += 1;
                            }
                        }
                    } else if ((b2 >= 0x40 && b2 <= 0x7E) || (b2 >= 0x80 && b2 <= 0xFE)) {
                        const key: u16 = (@as(u16, b1) << 8) | @as(u16, b2);
                        let mapped: u32 = 0xFFFD;
                        for (p of GBK_MAP) {
                            if (p.key == key) { mapped = @as(u32, p.cp); break; }
                        }
                        appendUtf8Cp(alloc, &out, mapped);
                        i += 2;
                    } else {
                        if (data.fatal) return webidlThrowTypeError(ctx, "The encoded data was not valid.");
                        appendReplacement(alloc, &out);
                        i += 1;
                    }
                }
            } else {
                if (data.fatal) return webidlThrowTypeError(ctx, "The encoded data was not valid.");
                appendReplacement(alloc, &out);
                i += 1;
            }
        }
        return jsNewString(ctx, out.items);
    }

    if (data.kind == DecoderKind.EucKr) {
        let i: usize = 0;
        while (i < buf.len) {
            const b1 = buf[i];
            if (b1 < 0x80) {
                out.append(alloc, b1) catch {};
                i += 1;
            } else if (b1 >= 0x81 && b1 <= 0xFE) {
                if (i + 1 >= buf.len) {
                    if (stream) {
                        data.pending[0] = b1;
                        data.pending_len = 1;
                        break;
                    }
                    if (data.fatal) return webidlThrowTypeError(ctx, "The encoded data was not valid.");
                    appendReplacement(alloc, &out);
                    i += 1;
                } else {
                    const b2 = buf[i + 1];
                    if (b2 >= 0x41 && b2 <= 0xFE) {
                        const idx: usize = (@as(usize, b1 - 0x81) * 190 + @as(usize, b2 - 0x41)) * 2;
                        const cp: u32 = @as(u32, EUC_KR_LUT[idx]) | (@as(u32, EUC_KR_LUT[idx + 1]) << 8);
                        if (cp != 0) {
                            appendUtf8Cp(alloc, &out, cp);
                            i += 2;
                        } else {
                            if (b2 < 0x80) { i += 1; } else { i += 2; }
                            if (data.fatal) return webidlThrowTypeError(ctx, "The encoded data was not valid.");
                            appendReplacement(alloc, &out);
                        }
                    } else {
                        if (b2 < 0x80) { i += 1; } else { i += 2; }
                        if (data.fatal) return webidlThrowTypeError(ctx, "The encoded data was not valid.");
                        appendReplacement(alloc, &out);
                    }
                }
            } else {
                if (data.fatal) return webidlThrowTypeError(ctx, "The encoded data was not valid.");
                appendReplacement(alloc, &out);
                i += 1;
            }
        }
        return jsNewString(ctx, out.items);
    }

    for (b of input_bytes) {
        appendUtf8Cp(alloc, &out, @as(u32, b));
    }
    return jsNewString(ctx, out.items);
}

@c fn qjs_textencoder_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'TextEncoder': Please use the 'new' operator.");
    }
    const obj = JS_NewObjectClass(ctx, g_textencoder_class_id);
    if (jsIsException(obj)) return obj;
    const nt_proto = JS_GetPropertyStr(ctx, new_target, "prototype");
    if (!jsIsUndefined(nt_proto) && !jsIsException(nt_proto)) {
        * = JS_SetPrototype(ctx, obj, nt_proto);
    }
    JS_FreeValue(ctx, nt_proto);
    let data = std.heap.c_allocator.create(TextEncoderData) catch {
        JS_FreeValue(ctx, obj);
        return jsException();
    };
    data.* = TextEncoderData{ dummy: 0 };
    * = JS_SetOpaque(obj, unsafe { @ptrCast(data) });
    return obj;
}

@c fn qjs_textencoder_get_encoding(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    * = webidlCheckBrand(ctx, this_val, g_textencoder_class_id) ?? return jsException();
    return jsNewString(ctx, "utf-8");
}

@c fn qjs_textencoder_encode(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = webidlCheckBrand(ctx, this_val, g_textencoder_class_id) ?? return jsException();
    if (argc < 1 || jsIsUndefined(unsafe { argv[0] })) {
        let empty: [0]u8 = [];
        return unsafe { JS_NewUint8ArrayCopy(ctx, @ptrCast(&empty), 0) };
    }
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, unsafe { argv[0] }, 0);
    if (ptr == null) return jsException();
    defer JS_FreeCString(ctx, ptr);
    return JS_NewUint8ArrayCopy(ctx, ptr.?, len);
}

@c fn qjs_textencoder_encode_into(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = webidlCheckBrand(ctx, this_val, g_textencoder_class_id) ?? return jsException();
    if (argc < 2) {
        return webidlThrowTypeError(ctx, "Failed to execute 'encodeInto' on 'TextEncoder': 2 arguments required.");
    }
    let dst_len: usize = 0;
    const dst_ptr = JS_GetUint8Array(ctx, &dst_len, unsafe { argv[1] });
    if (dst_ptr == null) {
        return webidlThrowTypeError(ctx, "Failed to execute 'encodeInto' on 'TextEncoder': parameter 2 is not of type 'Uint8Array'.");
    }
    const dst = unsafe { dst_ptr.?[0..dst_len] };
    let src_len: usize = 0;
    const src_ptr = JS_ToCStringLen2(ctx, &src_len, unsafe { argv[0] }, 0);
    if (src_ptr == null) return jsException();
    defer JS_FreeCString(ctx, src_ptr);
    const src = unsafe { src_ptr.?[0..src_len] };

    let i: usize = 0;
    let written: usize = 0;
    let read: usize = 0;
    while (i < src.len) {
        const b = src[i];
        let seq_len: usize = 1;
        let utf16_units: usize = 1;
        if (b < 0x80) seq_len = 1
        else if (b < 0xE0) seq_len = 2
        else if (b < 0xF0) seq_len = 3
        else { seq_len = 4; utf16_units = 2; }
        if (i + seq_len > src.len) seq_len = src.len - i;
        if (written + seq_len > dst.len) break;
        @memcpy(dst[written .. written + seq_len], src[i .. i + seq_len]);
        i += seq_len;
        written += seq_len;
        read += utf16_units;
    }
    const obj = JS_NewObject(ctx);
    * = JS_SetPropertyStr(ctx, obj, "read", jsInt(@as(i32, @intCast(read))));
    * = JS_SetPropertyStr(ctx, obj, "written", jsInt(@as(i32, @intCast(written))));
    return obj;
}

// ==================== CountQueuingStrategy & ByteLengthQueuingStrategy ====================

struct QueuingStrategyData {
    hwm: f64;
}

@c fn qjs_qs_finalizer(rt: *JSRuntime, val: JSValue) {
    * = rt;
    if (ptr := JS_GetOpaque(val, g_count_qs_class_id)) {
        std.heap.c_allocator.destroy(unsafe { @as(*QueuingStrategyData, @ptrCast(ptr)) });
        return;
    }
    if (ptr := JS_GetOpaque(val, g_bytelength_qs_class_id)) {
        std.heap.c_allocator.destroy(unsafe { @as(*QueuingStrategyData, @ptrCast(ptr)) });
    }
}

@c fn qjs_count_qs_size(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = ctx; * = this_val; * = argc; * = argv;
    return jsInt(1);
}

@c fn qjs_bytelength_qs_size(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return unsafe { JS_GetPropertyStr(ctx, jsUndefined(), "byteLength") };
    return unsafe { JS_GetPropertyStr(ctx, argv[0], "byteLength") };
}

fn qsCtorImpl(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!, cid: u32, name: []const u8): JSValue {
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Failed to construct QueuingStrategy: Please use the 'new' operator.");
    }
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "QueuingStrategy requires an options object with highWaterMark");
    }
    const init_val = unsafe { argv[0] };
    if (init_val.tag != JS_TAG_OBJECT) {
        return webidlThrowTypeError(ctx, "QueuingStrategy requires an options object with highWaterMark");
    }
    const hwm_v = unsafe { JS_GetPropertyStr(ctx, init_val, "highWaterMark") };
    defer JS_FreeValue(ctx, hwm_v);
    if (jsIsUndefined(hwm_v)) {
        return webidlThrowTypeError(ctx, "QueuingStrategy requires an options object with highWaterMark");
    }
    let hwm: f64 = 0.0;
    * = JS_ToFloat64(ctx, &hwm, hwm_v);
    * = name;

    const alloc = std.heap.c_allocator;
    let data = alloc.create(QueuingStrategyData) catch return jsException();
    data.* = QueuingStrategyData { hwm: hwm };
    const obj = JS_NewObjectClass(ctx, cid);
    if (jsIsException(obj)) {
        alloc.destroy(data);
        return obj;
    }
    * = JS_SetOpaque(obj, data);
    return obj;
}

@c fn qjs_count_qs_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    return qsCtorImpl(ctx, new_target, argc, argv, g_count_qs_class_id, "CountQueuingStrategy");
}

@c fn qjs_bytelength_qs_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    return qsCtorImpl(ctx, new_target, argc, argv, g_bytelength_qs_class_id, "ByteLengthQueuingStrategy");
}

@c fn qjs_count_qs_get_hwm(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_count_qs_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*QueuingStrategyData, @ptrCast(ptr.?)) };
    return jsFloat(data.hwm);
}

@c fn qjs_bytelength_qs_get_hwm(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_bytelength_qs_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*QueuingStrategyData, @ptrCast(ptr.?)) };
    return jsFloat(data.hwm);
}

@c fn qjs_count_qs_get_size(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (webidlCheckBrand(ctx, this_val, g_count_qs_class_id) == null) return jsException();
    return unsafe { JS_NewCFunction2(ctx, qjs_count_qs_size, "size", 0, 0, 0) };
}

@c fn qjs_bytelength_qs_get_size(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (webidlCheckBrand(ctx, this_val, g_bytelength_qs_class_id) == null) return jsException();
    return unsafe { JS_NewCFunction2(ctx, qjs_bytelength_qs_size, "size", 1, 0, 0) };
}

// ==================== TextEncoderStream & TextDecoderStream ====================

struct TextEncoderStreamData {
    pending_high_surrogate: u16;
}

@c fn qjs_tes_finalizer(rt: *JSRuntime, val: JSValue) {
    * = rt;
    if (ptr := JS_GetOpaque(val, g_textencoderstream_class_id)) {
        std.heap.c_allocator.destroy(unsafe { @as(*TextEncoderStreamData, @ptrCast(ptr)) });
    }
}

fn emitUtf8Codepoint(out: [*]u8, pos: usize, cp: u32): usize {
    if (cp <= 0x7F) {
        unsafe { out[pos] = @as(u8, @intCast(cp)); }
        return 1;
    } else if (cp <= 0x7FF) {
        unsafe {
            out[pos] = @as(u8, @intCast(0xC0 | (cp >> 6)));
            out[pos + 1] = @as(u8, @intCast(0x80 | (cp & 0x3F)));
        }
        return 2;
    } else if (cp <= 0xFFFF) {
        unsafe {
            out[pos] = @as(u8, @intCast(0xE0 | (cp >> 12)));
            out[pos + 1] = @as(u8, @intCast(0x80 | ((cp >> 6) & 0x3F)));
            out[pos + 2] = @as(u8, @intCast(0x80 | (cp & 0x3F)));
        }
        return 3;
    } else {
        unsafe {
            out[pos] = @as(u8, @intCast(0xF0 | (cp >> 18)));
            out[pos + 1] = @as(u8, @intCast(0x80 | ((cp >> 12) & 0x3F)));
            out[pos + 2] = @as(u8, @intCast(0x80 | ((cp >> 6) & 0x3F)));
            out[pos + 3] = @as(u8, @intCast(0x80 | (cp & 0x3F)));
        }
        return 4;
    }
}

fn callControllerEnqueue(ctx: *JSContext, controller: JSValue, chunk: JSValue) {
    const enq = unsafe { JS_GetPropertyStr(ctx, controller, "enqueue") };
    if (!jsIsUndefined(enq)) {
        let args: [1]JSValue = [chunk];
        const r = JS_Call(ctx, enq, controller, 1, unsafe { @ptrCast(&args[0]) });
        JS_FreeValue(ctx, r);
    }
    JS_FreeValue(ctx, enq);
    JS_FreeValue(ctx, chunk);
}

@c fn qjs_tes_transform(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = magic;
    if (argc < 2) return jsUndefined();
    const ptr = JS_GetOpaque(unsafe { func_data[0] }, g_textencoderstream_class_id);
    if (ptr == null) return jsUndefined();
    let data = unsafe { @as(*TextEncoderStreamData, @ptrCast(ptr.?)) };

    let len: usize = 0;
    const cstr = JS_ToCStringLen2(ctx, &len, unsafe { argv[0] }, 1);
    if (cstr == null) return jsException();
    defer JS_FreeCString(ctx, cstr);
    if (len == 0) return jsUndefined();

    const s = unsafe { cstr.?[0..len] };
    const alloc = std.heap.c_allocator;
    let out = alloc.alloc(u8, len + 6) catch return jsException();
    defer alloc.free(out);

    let out_len: usize = 0;
    let pos: usize = 0;

    if (data.pending_high_surrogate != 0) {
        if (s.len >= 3 && s[0] == 0xED && s[1] >= 0xB0 && s[1] <= 0xBF && s[2] >= 0x80 && s[2] <= 0xBF) {
            const hi: u32 = @as(u32, data.pending_high_surrogate);
            const lo: u32 = 0xDC00 | (@as(u32, @intCast(s[1] & 0x0F)) << 6) | @as(u32, @intCast(s[2] & 0x3F));
            const cp: u32 = 0x10000 + (((hi - 0xD800) << 10) | (lo - 0xDC00));
            out_len += emitUtf8Codepoint(out.ptr, out_len, cp);
            pos = 3;
        } else {
            out[out_len] = 0xEF;
            out[out_len + 1] = 0xBF;
            out[out_len + 2] = 0xBD;
            out_len += 3;
        }
        data.pending_high_surrogate = 0;
    }

    while (pos < s.len) {
        const b = s[pos];
        if (b < 0x80) {
            out[out_len] = b;
            out_len += 1;
            pos += 1;
        } else if (b < 0xE0) {
            const n = if (pos + 2 <= s.len) 2 else (s.len - pos);
            @memcpy(out[out_len .. out_len + n], s[pos .. pos + n]);
            out_len += n;
            pos += n;
        } else if (b < 0xF0) {
            if (pos + 3 <= s.len && b == 0xED && s[pos + 1] >= 0xA0 && s[pos + 1] <= 0xAF && s[pos + 2] >= 0x80 && s[pos + 2] <= 0xBF) {
                const hi: u16 = 0xD800 | (@as(u16, @intCast(s[pos + 1] & 0x0F)) << 6) | @as(u16, @intCast(s[pos + 2] & 0x3F));
                if (pos + 3 == s.len) {
                    data.pending_high_surrogate = hi;
                    pos += 3;
                    break;
                } else if (pos + 6 <= s.len && s[pos + 3] == 0xED && s[pos + 4] >= 0xB0 && s[pos + 4] <= 0xBF && s[pos + 5] >= 0x80 && s[pos + 5] <= 0xBF) {
                    const lo: u32 = 0xDC00 | (@as(u32, @intCast(s[pos + 4] & 0x0F)) << 6) | @as(u32, @intCast(s[pos + 5] & 0x3F));
                    const cp: u32 = 0x10000 + (((@as(u32, hi) - 0xD800) << 10) | (lo - 0xDC00));
                    out_len += emitUtf8Codepoint(out.ptr, out_len, cp);
                    pos += 6;
                } else {
                    out[out_len] = 0xEF;
                    out[out_len + 1] = 0xBF;
                    out[out_len + 2] = 0xBD;
                    out_len += 3;
                    pos += 3;
                }
            } else if (pos + 3 <= s.len && b == 0xED && s[pos + 1] >= 0xB0 && s[pos + 1] <= 0xBF) {
                out[out_len] = 0xEF;
                out[out_len + 1] = 0xBF;
                out[out_len + 2] = 0xBD;
                out_len += 3;
                pos += 3;
            } else {
                const n = if (pos + 3 <= s.len) 3 else (s.len - pos);
                @memcpy(out[out_len .. out_len + n], s[pos .. pos + n]);
                out_len += n;
                pos += n;
            }
        } else {
            const n = if (pos + 4 <= s.len) 4 else (s.len - pos);
            @memcpy(out[out_len .. out_len + n], s[pos .. pos + n]);
            out_len += n;
            pos += n;
        }
    }

    if (out_len > 0) {
        const u8arr = unsafe { JS_NewUint8ArrayCopy(ctx, @ptrCast(out.ptr), out_len) };
        callControllerEnqueue(ctx, unsafe { argv[1] }, u8arr);
    }
    return jsUndefined();
}

@c fn qjs_tes_flush(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = magic;
    if (argc < 1) return jsUndefined();
    const ptr = JS_GetOpaque(unsafe { func_data[0] }, g_textencoderstream_class_id);
    if (ptr == null) return jsUndefined();
    let data = unsafe { @as(*TextEncoderStreamData, @ptrCast(ptr.?)) };
    if (data.pending_high_surrogate != 0) {
        data.pending_high_surrogate = 0;
        const rep: [3]u8 = [0xEF, 0xBF, 0xBD];
        const u8arr = unsafe { JS_NewUint8ArrayCopy(ctx, @ptrCast(&rep[0]), 3) };
        callControllerEnqueue(ctx, unsafe { argv[0] }, u8arr);
    }
    return jsUndefined();
}

fn createTransformStreamPair(ctx: *JSContext, transformer: JSValue): JSValue {
    const g = JS_GetGlobalObject(ctx);
    const ts_ctor = unsafe { JS_GetPropertyStr(ctx, g, "TransformStream") };
    JS_FreeValue(ctx, g);
    if (jsIsUndefined(ts_ctor)) {
        JS_FreeValue(ctx, ts_ctor);
        return webidlThrowTypeError(ctx, "TransformStream is not available");
    }
    let args: [1]JSValue = [transformer];
    const ts = JS_CallConstructor(ctx, ts_ctor, 1, unsafe { @ptrCast(&args[0]) });
    JS_FreeValue(ctx, ts_ctor);
    return ts;
}

@c fn qjs_tes_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target; * = argc; * = argv;
    const alloc = std.heap.c_allocator;
    let data = alloc.create(TextEncoderStreamData) catch return jsException();
    data.* = TextEncoderStreamData { pending_high_surrogate: 0 };
    const obj = JS_NewObjectClass(ctx, g_textencoderstream_class_id);
    if (jsIsException(obj)) {
        alloc.destroy(data);
        return obj;
    }
    * = JS_SetOpaque(obj, data);

    let fdata: [1]JSValue = [obj];
    const tf_fn = unsafe { JS_NewCFunctionData2(ctx, qjs_tes_transform, "transform", 2, 0, 1, @ptrCast(&fdata[0])) };
    const fl_fn = unsafe { JS_NewCFunctionData2(ctx, qjs_tes_flush, "flush", 1, 0, 1, @ptrCast(&fdata[0])) };
    const transformer = JS_NewObject(ctx);
    unsafe { * = JS_SetPropertyStr(ctx, transformer, "transform", tf_fn); }
    unsafe { * = JS_SetPropertyStr(ctx, transformer, "flush", fl_fn); }

    const ts = createTransformStreamPair(ctx, transformer);
    JS_FreeValue(ctx, transformer);
    if (jsIsException(ts)) {
        JS_FreeValue(ctx, obj);
        return ts;
    }
    unsafe { * = JS_SetPropertyStr(ctx, obj, "readable", JS_GetPropertyStr(ctx, ts, "readable")); }
    unsafe { * = JS_SetPropertyStr(ctx, obj, "writable", JS_GetPropertyStr(ctx, ts, "writable")); }
    JS_FreeValue(ctx, ts);
    return obj;
}

@c fn qjs_tes_get_encoding(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val; * = argc; * = argv;
    return jsNewString(ctx, "utf-8");
}

// TextDecoderStream
struct TextDecoderStreamData {
    decoder_val: JSValue;
    encoding_norm: []u8;
    fatal: bool;
    ignore_bom: bool;
}

@c fn qjs_tds_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_textdecoderstream_class_id)) {
        const data = unsafe { @as(*TextDecoderStreamData, @ptrCast(ptr)) };
        JS_FreeValueRT(rt, data.decoder_val);
        if (data.encoding_norm.len > 0) std.heap.c_allocator.free(data.encoding_norm);
        std.heap.c_allocator.destroy(data);
    }
}

@c fn qjs_tds_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_textdecoderstream_class_id)) {
        const data = unsafe { @as(*TextDecoderStreamData, @ptrCast(ptr)) };
        JS_MarkValue(rt, data.decoder_val, mark_func);
    }
}

@c fn qjs_tds_transform(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = magic;
    if (argc < 2) return jsUndefined();
    const ptr = JS_GetOpaque(unsafe { func_data[0] }, g_textdecoderstream_class_id);
    if (ptr == null) return jsUndefined();
    const data = unsafe { @as(*TextDecoderStreamData, @ptrCast(ptr.?)) };
    const chunk = unsafe { argv[0] };

    // Validate BufferSource
    let is_buf = false;
    if (chunk.tag == JS_TAG_OBJECT) {
        let ab_sz: usize = 0;
        if (JS_GetArrayBuffer(ctx, &ab_sz, chunk) != null) {
            is_buf = true;
        } else {
            const ab_exc = JS_GetException(ctx);
            JS_FreeValue(ctx, ab_exc);
            let bo: usize = 0; let bl: usize = 0; let bpe: usize = 0;
            const ab = JS_GetTypedArrayBuffer(ctx, chunk, &bo, &bl, &bpe);
            if (!jsIsException(ab)) {
                JS_FreeValue(ctx, ab);
                is_buf = true;
            } else {
                const ex = JS_GetException(ctx);
                JS_FreeValue(ctx, ex);
                if (JS_IsDataView(chunk)) {
                    is_buf = true;
                }
            }
        }
    }
    if (!is_buf) {
        return webidlThrowTypeError(ctx, "Failed to execute 'transform' on 'TextDecoderStream': parameter 1 is not of type 'BufferSource'.");
    }

    const opts = JS_NewObject(ctx);
    unsafe { * = JS_SetPropertyStr(ctx, opts, "stream", jsBool(true)); }
    let d_args: [2]JSValue = [chunk, opts];
    const out = qjs_textdecoder_decode(ctx, data.decoder_val, 2, unsafe { @ptrCast(&d_args[0]) });
    JS_FreeValue(ctx, opts);
    if (jsIsException(out)) return out;

    let out_len: usize = 0;
    const ostr = JS_ToCStringLen2(ctx, &out_len, out, 0);
    if (ostr != null) JS_FreeCString(ctx, ostr);
    if (out_len > 0) {
        callControllerEnqueue(ctx, unsafe { argv[1] }, out);
    } else {
        JS_FreeValue(ctx, out);
    }
    return jsUndefined();
}

@c fn qjs_tds_flush(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = magic;
    if (argc < 1) return jsUndefined();
    const ptr = JS_GetOpaque(unsafe { func_data[0] }, g_textdecoderstream_class_id);
    if (ptr == null) return jsUndefined();
    const data = unsafe { @as(*TextDecoderStreamData, @ptrCast(ptr.?)) };
    let dummy: [1]JSValue = [jsUndefined()];
    const out = qjs_textdecoder_decode(ctx, data.decoder_val, 0, unsafe { @ptrCast(&dummy[0]) });
    if (jsIsException(out)) return out;
    let out_len: usize = 0;
    const ostr = JS_ToCStringLen2(ctx, &out_len, out, 0);
    if (ostr != null) JS_FreeCString(ctx, ostr);
    if (out_len > 0) {
        callControllerEnqueue(ctx, unsafe { argv[0] }, out);
    } else {
        JS_FreeValue(ctx, out);
    }
    return jsUndefined();
}

fn normalizeTdsEncoding(raw: []const u8): []const u8 {
    if (std.ascii.eqlIgnoreCase(raw, "latin1") || std.ascii.eqlIgnoreCase(raw, "iso-8859-1") ||
        std.ascii.eqlIgnoreCase(raw, "ascii") || std.ascii.eqlIgnoreCase(raw, "us-ascii")) return "windows-1252";
    if (std.ascii.eqlIgnoreCase(raw, "utf-16")) return "utf-16le";
    if (std.ascii.eqlIgnoreCase(raw, "sjis")) return "shift_jis";
    if (std.ascii.eqlIgnoreCase(raw, "gb2312")) return "gbk";
    return raw;
}

@c fn qjs_tds_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target;
    if (argc >= 1 && !jsIsUndefined(unsafe { argv[0] })) {
        let l_len: usize = 0;
        const l_ptr = JS_ToCStringLen2(ctx, &l_len, unsafe { argv[0] }, 0);
        if (l_ptr == null) return jsException();
        const l_slice = unsafe { l_ptr.?[0..l_len] };
        const trimmed = std.mem.trim(u8, l_slice, " \t\n\r\x0c");
        const is_kr = std.ascii.eqlIgnoreCase(trimmed, "iso-2022-kr");
        JS_FreeCString(ctx, l_ptr);
        if (is_kr) {
            return webidlThrowRangeError(ctx, "Failed to construct 'TextDecoderStream': The encoding label provided ('iso-2022-kr') is invalid.");
        }
    }

    const decoder_val = qjs_textdecoder_ctor(ctx, jsUndefined(), argc, argv);
    if (jsIsException(decoder_val)) return decoder_val;

    const enc_v = qjs_textdecoder_get_encoding(ctx, decoder_val, 0, argv);
    let e_len: usize = 0;
    const e_ptr = JS_ToCStringLen2(ctx, &e_len, enc_v, 0);
    let enc_norm: []u8 = [];
    if (e_ptr != null) {
        const norm = normalizeTdsEncoding(unsafe { e_ptr.?[0..e_len] });
        enc_norm = std.heap.c_allocator.alloc(u8, norm.len) catch {
            JS_FreeCString(ctx, e_ptr);
            JS_FreeValue(ctx, enc_v);
            JS_FreeValue(ctx, decoder_val);
            return jsException();
        };
        @memcpy(enc_norm, norm);
        JS_FreeCString(ctx, e_ptr);
    }
    JS_FreeValue(ctx, enc_v);

    const fatal_v = qjs_textdecoder_get_fatal(ctx, decoder_val, 0, argv);
    const fatal_b = jsToBool(ctx, fatal_v);
    JS_FreeValue(ctx, fatal_v);

    const bom_v = qjs_textdecoder_get_ignore_bom(ctx, decoder_val, 0, argv);
    const bom_b = jsToBool(ctx, bom_v);
    JS_FreeValue(ctx, bom_v);

    const alloc = std.heap.c_allocator;
    let data = alloc.create(TextDecoderStreamData) catch {
        if (enc_norm.len > 0) alloc.free(enc_norm);
        JS_FreeValue(ctx, decoder_val);
        return jsException();
    };
    data.* = TextDecoderStreamData {
        decoder_val: decoder_val,
        encoding_norm: enc_norm,
        fatal: fatal_b,
        ignore_bom: bom_b,
    };

    const obj = JS_NewObjectClass(ctx, g_textdecoderstream_class_id);
    if (jsIsException(obj)) {
        JS_FreeValue(ctx, decoder_val);
        if (enc_norm.len > 0) alloc.free(enc_norm);
        alloc.destroy(data);
        return obj;
    }
    * = JS_SetOpaque(obj, data);

    let fdata: [1]JSValue = [obj];
    const tf_fn = unsafe { JS_NewCFunctionData2(ctx, qjs_tds_transform, "transform", 2, 0, 1, @ptrCast(&fdata[0])) };
    const fl_fn = unsafe { JS_NewCFunctionData2(ctx, qjs_tds_flush, "flush", 1, 0, 1, @ptrCast(&fdata[0])) };
    const transformer = JS_NewObject(ctx);
    unsafe { * = JS_SetPropertyStr(ctx, transformer, "transform", tf_fn); }
    unsafe { * = JS_SetPropertyStr(ctx, transformer, "flush", fl_fn); }

    const ts = createTransformStreamPair(ctx, transformer);
    JS_FreeValue(ctx, transformer);
    if (jsIsException(ts)) {
        JS_FreeValue(ctx, obj);
        return ts;
    }
    unsafe { * = JS_SetPropertyStr(ctx, obj, "readable", JS_GetPropertyStr(ctx, ts, "readable")); }
    unsafe { * = JS_SetPropertyStr(ctx, obj, "writable", JS_GetPropertyStr(ctx, ts, "writable")); }
    JS_FreeValue(ctx, ts);
    return obj;
}

@c fn qjs_tds_get_encoding(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_textdecoderstream_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*TextDecoderStreamData, @ptrCast(ptr.?)) };
    return jsNewString(ctx, data.encoding_norm);
}

@c fn qjs_tds_get_fatal(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_textdecoderstream_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*TextDecoderStreamData, @ptrCast(ptr.?)) };
    return jsBool(data.fatal);
}

@c fn qjs_tds_get_ignore_bom(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_textdecoderstream_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*TextDecoderStreamData, @ptrCast(ptr.?)) };
    return jsBool(data.ignore_bom);
}

pub fn registerEncodingClasses(ctx: *JSContext, rt: *JSRuntime, global_obj: JSValue) {
    if (g_textdecoder_class_id == 0) * = JS_NewClassID(rt, &g_textdecoder_class_id);
    let td_def = JSClassDef{ class_name: "TextDecoder", finalizer: qjs_textdecoder_finalizer, gc_mark: null, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_textdecoder_class_id, &td_def);
    webidlRegisterDescriptor(g_textdecoder_class_id, 0, "TextDecoder");
    const td_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, td_proto, "encoding", qjs_textdecoder_get_encoding, null);
    webidlDefineGetterSetter(ctx, td_proto, "fatal", qjs_textdecoder_get_fatal, null);
    webidlDefineGetterSetter(ctx, td_proto, "ignoreBOM", qjs_textdecoder_get_ignore_bom, null);
    webidlDefineMethod(ctx, td_proto, "decode", qjs_textdecoder_decode, 0);
    webidlDefineToStringTag(ctx, td_proto, "TextDecoder");
    JS_SetClassProto(ctx, g_textdecoder_class_id, JS_DupValue(ctx, td_proto));
    const td_ctor = unsafe { JS_NewCFunction2(ctx, qjs_textdecoder_ctor, "TextDecoder", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, td_ctor, td_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "TextDecoder", td_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, td_proto);

    if (g_textencoder_class_id == 0) * = JS_NewClassID(rt, &g_textencoder_class_id);
    let te_def = JSClassDef{ class_name: "TextEncoder", finalizer: qjs_textencoder_finalizer, gc_mark: null, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_textencoder_class_id, &te_def);
    webidlRegisterDescriptor(g_textencoder_class_id, 0, "TextEncoder");
    const te_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, te_proto, "encoding", qjs_textencoder_get_encoding, null);
    webidlDefineMethod(ctx, te_proto, "encode", qjs_textencoder_encode, 0);
    webidlDefineMethod(ctx, te_proto, "encodeInto", qjs_textencoder_encode_into, 2);
    webidlDefineToStringTag(ctx, te_proto, "TextEncoder");
    JS_SetClassProto(ctx, g_textencoder_class_id, JS_DupValue(ctx, te_proto));
    const te_ctor = unsafe { JS_NewCFunction2(ctx, qjs_textencoder_ctor, "TextEncoder", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, te_ctor, te_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "TextEncoder", te_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, te_proto);

    if (g_count_qs_class_id == 0) * = JS_NewClassID(rt, &g_count_qs_class_id);
    let cqs_def = JSClassDef{ class_name: "CountQueuingStrategy", finalizer: qjs_qs_finalizer, gc_mark: null, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_count_qs_class_id, &cqs_def);
    webidlRegisterDescriptor(g_count_qs_class_id, 0, "CountQueuingStrategy");
    const cqs_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, cqs_proto, "highWaterMark", qjs_count_qs_get_hwm, null);
    webidlDefineGetterSetter(ctx, cqs_proto, "size", qjs_count_qs_get_size, null);
    webidlDefineToStringTag(ctx, cqs_proto, "CountQueuingStrategy");
    JS_SetClassProto(ctx, g_count_qs_class_id, JS_DupValue(ctx, cqs_proto));
    const cqs_ctor = unsafe { JS_NewCFunction2(ctx, qjs_count_qs_ctor, "CountQueuingStrategy", 1, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, cqs_ctor, cqs_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "CountQueuingStrategy", cqs_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, cqs_proto);

    if (g_bytelength_qs_class_id == 0) * = JS_NewClassID(rt, &g_bytelength_qs_class_id);
    let bqs_def = JSClassDef{ class_name: "ByteLengthQueuingStrategy", finalizer: qjs_qs_finalizer, gc_mark: null, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_bytelength_qs_class_id, &bqs_def);
    webidlRegisterDescriptor(g_bytelength_qs_class_id, 0, "ByteLengthQueuingStrategy");
    const bqs_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, bqs_proto, "highWaterMark", qjs_bytelength_qs_get_hwm, null);
    webidlDefineGetterSetter(ctx, bqs_proto, "size", qjs_bytelength_qs_get_size, null);
    webidlDefineToStringTag(ctx, bqs_proto, "ByteLengthQueuingStrategy");
    JS_SetClassProto(ctx, g_bytelength_qs_class_id, JS_DupValue(ctx, bqs_proto));
    const bqs_ctor = unsafe { JS_NewCFunction2(ctx, qjs_bytelength_qs_ctor, "ByteLengthQueuingStrategy", 1, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, bqs_ctor, bqs_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "ByteLengthQueuingStrategy", bqs_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, bqs_proto);

    if (g_textencoderstream_class_id == 0) * = JS_NewClassID(rt, &g_textencoderstream_class_id);
    let tes_def = JSClassDef{ class_name: "TextEncoderStream", finalizer: qjs_tes_finalizer, gc_mark: null, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_textencoderstream_class_id, &tes_def);
    webidlRegisterDescriptor(g_textencoderstream_class_id, 0, "TextEncoderStream");
    const tes_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, tes_proto, "encoding", qjs_tes_get_encoding, null);
    webidlDefineToStringTag(ctx, tes_proto, "TextEncoderStream");
    JS_SetClassProto(ctx, g_textencoderstream_class_id, JS_DupValue(ctx, tes_proto));
    const tes_ctor = unsafe { JS_NewCFunction2(ctx, qjs_tes_ctor, "TextEncoderStream", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, tes_ctor, tes_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "TextEncoderStream", tes_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, tes_proto);

    if (g_textdecoderstream_class_id == 0) * = JS_NewClassID(rt, &g_textdecoderstream_class_id);
    let tds_def = JSClassDef{ class_name: "TextDecoderStream", finalizer: qjs_tds_finalizer, gc_mark: qjs_tds_gc_mark, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_textdecoderstream_class_id, &tds_def);
    webidlRegisterDescriptor(g_textdecoderstream_class_id, 0, "TextDecoderStream");
    const tds_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, tds_proto, "encoding", qjs_tds_get_encoding, null);
    webidlDefineGetterSetter(ctx, tds_proto, "fatal", qjs_tds_get_fatal, null);
    webidlDefineGetterSetter(ctx, tds_proto, "ignoreBOM", qjs_tds_get_ignore_bom, null);
    webidlDefineToStringTag(ctx, tds_proto, "TextDecoderStream");
    JS_SetClassProto(ctx, g_textdecoderstream_class_id, JS_DupValue(ctx, tds_proto));
    const tds_ctor = unsafe { JS_NewCFunction2(ctx, qjs_tds_ctor, "TextDecoderStream", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, tds_ctor, tds_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "TextDecoderStream", tds_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, tds_proto);
}
