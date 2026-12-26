// src/js/impl/encoding_impl.cp
// Native CP implementation for TextDecoder & TextEncoder (Phase 1321B)

import * as BuildProfile from "../../build_profile.cp";
import { OwnedBytes } from "cap:col";
import { lookupEncodingLabel, EncodingLabel } from "cap:encoding";
import { EUC_KR_LUT } from "./euckr_table.cp";
import { jis0208Decode, jis0212Decode, big5Decode } from "./cjk_tables.cp";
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
    JS_NewAtom,
    JS_FreeAtom,
    JS_DefinePropertyGetSet,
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
    JS_GetTypedArrayType,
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
    fn JS_IsArrayBuffer(obj: JSValue): bool;
    fn JS_NewObjectProtoClass(ctx: *JSContext, proto: JSValue, class_id: u32): JSValue;
    fn JS_GetClassProto(ctx: *JSContext, class_id: u32): JSValue;
}

struct CodePair {
    key: u16,
    cp: u16,
}

struct LabelEntry {
    label: []const u8,
    kind: DecoderKind,
    name: []const u8,
}

const TBL_IBM866: [128]u16 = [
    0x0410, 0x0411, 0x0412, 0x0413, 0x0414, 0x0415, 0x0416, 0x0417, 0x0418, 0x0419, 0x041A, 0x041B, 0x041C, 0x041D, 0x041E, 0x041F,
    0x0420, 0x0421, 0x0422, 0x0423, 0x0424, 0x0425, 0x0426, 0x0427, 0x0428, 0x0429, 0x042A, 0x042B, 0x042C, 0x042D, 0x042E, 0x042F,
    0x0430, 0x0431, 0x0432, 0x0433, 0x0434, 0x0435, 0x0436, 0x0437, 0x0438, 0x0439, 0x043A, 0x043B, 0x043C, 0x043D, 0x043E, 0x043F,
    0x2591, 0x2592, 0x2593, 0x2502, 0x2524, 0x2561, 0x2562, 0x2556, 0x2555, 0x2563, 0x2551, 0x2557, 0x255D, 0x255C, 0x255B, 0x2510,
    0x2514, 0x2534, 0x252C, 0x251C, 0x2500, 0x253C, 0x255E, 0x255F, 0x255A, 0x2554, 0x2569, 0x2566, 0x2560, 0x2550, 0x256C, 0x2567,
    0x2568, 0x2564, 0x2565, 0x2559, 0x2558, 0x2552, 0x2553, 0x256B, 0x256A, 0x2518, 0x250C, 0x2588, 0x2584, 0x258C, 0x2590, 0x2580,
    0x0440, 0x0441, 0x0442, 0x0443, 0x0444, 0x0445, 0x0446, 0x0447, 0x0448, 0x0449, 0x044A, 0x044B, 0x044C, 0x044D, 0x044E, 0x044F,
    0x0401, 0x0451, 0x0404, 0x0454, 0x0407, 0x0457, 0x040E, 0x045E, 0x00B0, 0x2219, 0x00B7, 0x221A, 0x2116, 0x00A4, 0x25A0, 0x00A0,
];

const TBL_ISO_8859_10: [128]u16 = [
    0x0080, 0x0081, 0x0082, 0x0083, 0x0084, 0x0085, 0x0086, 0x0087, 0x0088, 0x0089, 0x008A, 0x008B, 0x008C, 0x008D, 0x008E, 0x008F,
    0x0090, 0x0091, 0x0092, 0x0093, 0x0094, 0x0095, 0x0096, 0x0097, 0x0098, 0x0099, 0x009A, 0x009B, 0x009C, 0x009D, 0x009E, 0x009F,
    0x00A0, 0x0104, 0x0112, 0x0122, 0x012A, 0x0128, 0x0136, 0x00A7, 0x013B, 0x0110, 0x0160, 0x0166, 0x017D, 0x00AD, 0x016A, 0x014A,
    0x00B0, 0x0105, 0x0113, 0x0123, 0x012B, 0x0129, 0x0137, 0x00B7, 0x013C, 0x0111, 0x0161, 0x0167, 0x017E, 0x2015, 0x016B, 0x014B,
    0x0100, 0x00C1, 0x00C2, 0x00C3, 0x00C4, 0x00C5, 0x00C6, 0x012E, 0x010C, 0x00C9, 0x0118, 0x00CB, 0x0116, 0x00CD, 0x00CE, 0x00CF,
    0x00D0, 0x0145, 0x014C, 0x00D3, 0x00D4, 0x00D5, 0x00D6, 0x0168, 0x00D8, 0x0172, 0x00DA, 0x00DB, 0x00DC, 0x00DD, 0x00DE, 0x00DF,
    0x0101, 0x00E1, 0x00E2, 0x00E3, 0x00E4, 0x00E5, 0x00E6, 0x012F, 0x010D, 0x00E9, 0x0119, 0x00EB, 0x0117, 0x00ED, 0x00EE, 0x00EF,
    0x00F0, 0x0146, 0x014D, 0x00F3, 0x00F4, 0x00F5, 0x00F6, 0x0169, 0x00F8, 0x0173, 0x00FA, 0x00FB, 0x00FC, 0x00FD, 0x00FE, 0x0138,
];

const TBL_ISO_8859_13: [128]u16 = [
    0x0080, 0x0081, 0x0082, 0x0083, 0x0084, 0x0085, 0x0086, 0x0087, 0x0088, 0x0089, 0x008A, 0x008B, 0x008C, 0x008D, 0x008E, 0x008F,
    0x0090, 0x0091, 0x0092, 0x0093, 0x0094, 0x0095, 0x0096, 0x0097, 0x0098, 0x0099, 0x009A, 0x009B, 0x009C, 0x009D, 0x009E, 0x009F,
    0x00A0, 0x201D, 0x00A2, 0x00A3, 0x00A4, 0x201E, 0x00A6, 0x00A7, 0x00D8, 0x00A9, 0x0156, 0x00AB, 0x00AC, 0x00AD, 0x00AE, 0x00C6,
    0x00B0, 0x00B1, 0x00B2, 0x00B3, 0x201C, 0x00B5, 0x00B6, 0x00B7, 0x00F8, 0x00B9, 0x0157, 0x00BB, 0x00BC, 0x00BD, 0x00BE, 0x00E6,
    0x0104, 0x012E, 0x0100, 0x0106, 0x00C4, 0x00C5, 0x0118, 0x0112, 0x010C, 0x00C9, 0x0179, 0x0116, 0x0122, 0x0136, 0x012A, 0x013B,
    0x0160, 0x0143, 0x0145, 0x00D3, 0x014C, 0x00D5, 0x00D6, 0x00D7, 0x0172, 0x0141, 0x015A, 0x016A, 0x00DC, 0x017B, 0x017D, 0x00DF,
    0x0105, 0x012F, 0x0101, 0x0107, 0x00E4, 0x00E5, 0x0119, 0x0113, 0x010D, 0x00E9, 0x017A, 0x0117, 0x0123, 0x0137, 0x012B, 0x013C,
    0x0161, 0x0144, 0x0146, 0x00F3, 0x014D, 0x00F5, 0x00F6, 0x00F7, 0x0173, 0x0142, 0x015B, 0x016B, 0x00FC, 0x017C, 0x017E, 0x2019,
];

const TBL_ISO_8859_14: [128]u16 = [
    0x0080, 0x0081, 0x0082, 0x0083, 0x0084, 0x0085, 0x0086, 0x0087, 0x0088, 0x0089, 0x008A, 0x008B, 0x008C, 0x008D, 0x008E, 0x008F,
    0x0090, 0x0091, 0x0092, 0x0093, 0x0094, 0x0095, 0x0096, 0x0097, 0x0098, 0x0099, 0x009A, 0x009B, 0x009C, 0x009D, 0x009E, 0x009F,
    0x00A0, 0x1E02, 0x1E03, 0x00A3, 0x010A, 0x010B, 0x1E0A, 0x00A7, 0x1E80, 0x00A9, 0x1E82, 0x1E0B, 0x1EF2, 0x00AD, 0x00AE, 0x0178,
    0x1E1E, 0x1E1F, 0x0120, 0x0121, 0x1E40, 0x1E41, 0x00B6, 0x1E56, 0x1E81, 0x1E57, 0x1E83, 0x1E60, 0x1EF3, 0x1E84, 0x1E85, 0x1E61,
    0x00C0, 0x00C1, 0x00C2, 0x00C3, 0x00C4, 0x00C5, 0x00C6, 0x00C7, 0x00C8, 0x00C9, 0x00CA, 0x00CB, 0x00CC, 0x00CD, 0x00CE, 0x00CF,
    0x0174, 0x00D1, 0x00D2, 0x00D3, 0x00D4, 0x00D5, 0x00D6, 0x1E6A, 0x00D8, 0x00D9, 0x00DA, 0x00DB, 0x00DC, 0x00DD, 0x0176, 0x00DF,
    0x00E0, 0x00E1, 0x00E2, 0x00E3, 0x00E4, 0x00E5, 0x00E6, 0x00E7, 0x00E8, 0x00E9, 0x00EA, 0x00EB, 0x00EC, 0x00ED, 0x00EE, 0x00EF,
    0x0175, 0x00F1, 0x00F2, 0x00F3, 0x00F4, 0x00F5, 0x00F6, 0x1E6B, 0x00F8, 0x00F9, 0x00FA, 0x00FB, 0x00FC, 0x00FD, 0x0177, 0x00FF,
];

const TBL_ISO_8859_15: [128]u16 = [
    0x0080, 0x0081, 0x0082, 0x0083, 0x0084, 0x0085, 0x0086, 0x0087, 0x0088, 0x0089, 0x008A, 0x008B, 0x008C, 0x008D, 0x008E, 0x008F,
    0x0090, 0x0091, 0x0092, 0x0093, 0x0094, 0x0095, 0x0096, 0x0097, 0x0098, 0x0099, 0x009A, 0x009B, 0x009C, 0x009D, 0x009E, 0x009F,
    0x00A0, 0x00A1, 0x00A2, 0x00A3, 0x20AC, 0x00A5, 0x0160, 0x00A7, 0x0161, 0x00A9, 0x00AA, 0x00AB, 0x00AC, 0x00AD, 0x00AE, 0x00AF,
    0x00B0, 0x00B1, 0x00B2, 0x00B3, 0x017D, 0x00B5, 0x00B6, 0x00B7, 0x017E, 0x00B9, 0x00BA, 0x00BB, 0x0152, 0x0153, 0x0178, 0x00BF,
    0x00C0, 0x00C1, 0x00C2, 0x00C3, 0x00C4, 0x00C5, 0x00C6, 0x00C7, 0x00C8, 0x00C9, 0x00CA, 0x00CB, 0x00CC, 0x00CD, 0x00CE, 0x00CF,
    0x00D0, 0x00D1, 0x00D2, 0x00D3, 0x00D4, 0x00D5, 0x00D6, 0x00D7, 0x00D8, 0x00D9, 0x00DA, 0x00DB, 0x00DC, 0x00DD, 0x00DE, 0x00DF,
    0x00E0, 0x00E1, 0x00E2, 0x00E3, 0x00E4, 0x00E5, 0x00E6, 0x00E7, 0x00E8, 0x00E9, 0x00EA, 0x00EB, 0x00EC, 0x00ED, 0x00EE, 0x00EF,
    0x00F0, 0x00F1, 0x00F2, 0x00F3, 0x00F4, 0x00F5, 0x00F6, 0x00F7, 0x00F8, 0x00F9, 0x00FA, 0x00FB, 0x00FC, 0x00FD, 0x00FE, 0x00FF,
];

const TBL_ISO_8859_16: [128]u16 = [
    0x0080, 0x0081, 0x0082, 0x0083, 0x0084, 0x0085, 0x0086, 0x0087, 0x0088, 0x0089, 0x008A, 0x008B, 0x008C, 0x008D, 0x008E, 0x008F,
    0x0090, 0x0091, 0x0092, 0x0093, 0x0094, 0x0095, 0x0096, 0x0097, 0x0098, 0x0099, 0x009A, 0x009B, 0x009C, 0x009D, 0x009E, 0x009F,
    0x00A0, 0x0104, 0x0105, 0x0141, 0x20AC, 0x201E, 0x0160, 0x00A7, 0x0161, 0x00A9, 0x0218, 0x00AB, 0x0179, 0x00AD, 0x017A, 0x017B,
    0x00B0, 0x00B1, 0x010C, 0x0142, 0x017D, 0x201D, 0x00B6, 0x00B7, 0x017E, 0x010D, 0x0219, 0x00BB, 0x0152, 0x0153, 0x0178, 0x017C,
    0x00C0, 0x00C1, 0x00C2, 0x0102, 0x00C4, 0x0106, 0x00C6, 0x00C7, 0x00C8, 0x00C9, 0x00CA, 0x00CB, 0x00CC, 0x00CD, 0x00CE, 0x00CF,
    0x0110, 0x0143, 0x00D2, 0x00D3, 0x00D4, 0x0150, 0x00D6, 0x015A, 0x0170, 0x00D9, 0x00DA, 0x00DB, 0x00DC, 0x0118, 0x021A, 0x00DF,
    0x00E0, 0x00E1, 0x00E2, 0x0103, 0x00E4, 0x0107, 0x00E6, 0x00E7, 0x00E8, 0x00E9, 0x00EA, 0x00EB, 0x00EC, 0x00ED, 0x00EE, 0x00EF,
    0x0111, 0x0144, 0x00F2, 0x00F3, 0x00F4, 0x0151, 0x00F6, 0x015B, 0x0171, 0x00F9, 0x00FA, 0x00FB, 0x00FC, 0x0119, 0x021B, 0x00FF,
];

const TBL_ISO_8859_2: [128]u16 = [
    0x0080, 0x0081, 0x0082, 0x0083, 0x0084, 0x0085, 0x0086, 0x0087, 0x0088, 0x0089, 0x008A, 0x008B, 0x008C, 0x008D, 0x008E, 0x008F,
    0x0090, 0x0091, 0x0092, 0x0093, 0x0094, 0x0095, 0x0096, 0x0097, 0x0098, 0x0099, 0x009A, 0x009B, 0x009C, 0x009D, 0x009E, 0x009F,
    0x00A0, 0x0104, 0x02D8, 0x0141, 0x00A4, 0x013D, 0x015A, 0x00A7, 0x00A8, 0x0160, 0x015E, 0x0164, 0x0179, 0x00AD, 0x017D, 0x017B,
    0x00B0, 0x0105, 0x02DB, 0x0142, 0x00B4, 0x013E, 0x015B, 0x02C7, 0x00B8, 0x0161, 0x015F, 0x0165, 0x017A, 0x02DD, 0x017E, 0x017C,
    0x0154, 0x00C1, 0x00C2, 0x0102, 0x00C4, 0x0139, 0x0106, 0x00C7, 0x010C, 0x00C9, 0x0118, 0x00CB, 0x011A, 0x00CD, 0x00CE, 0x010E,
    0x0110, 0x0143, 0x0147, 0x00D3, 0x00D4, 0x0150, 0x00D6, 0x00D7, 0x0158, 0x016E, 0x00DA, 0x0170, 0x00DC, 0x00DD, 0x0162, 0x00DF,
    0x0155, 0x00E1, 0x00E2, 0x0103, 0x00E4, 0x013A, 0x0107, 0x00E7, 0x010D, 0x00E9, 0x0119, 0x00EB, 0x011B, 0x00ED, 0x00EE, 0x010F,
    0x0111, 0x0144, 0x0148, 0x00F3, 0x00F4, 0x0151, 0x00F6, 0x00F7, 0x0159, 0x016F, 0x00FA, 0x0171, 0x00FC, 0x00FD, 0x0163, 0x02D9,
];

const TBL_ISO_8859_3: [128]u16 = [
    0x0080, 0x0081, 0x0082, 0x0083, 0x0084, 0x0085, 0x0086, 0x0087, 0x0088, 0x0089, 0x008A, 0x008B, 0x008C, 0x008D, 0x008E, 0x008F,
    0x0090, 0x0091, 0x0092, 0x0093, 0x0094, 0x0095, 0x0096, 0x0097, 0x0098, 0x0099, 0x009A, 0x009B, 0x009C, 0x009D, 0x009E, 0x009F,
    0x00A0, 0x0126, 0x02D8, 0x00A3, 0x00A4, 0xFFFD, 0x0124, 0x00A7, 0x00A8, 0x0130, 0x015E, 0x011E, 0x0134, 0x00AD, 0xFFFD, 0x017B,
    0x00B0, 0x0127, 0x00B2, 0x00B3, 0x00B4, 0x00B5, 0x0125, 0x00B7, 0x00B8, 0x0131, 0x015F, 0x011F, 0x0135, 0x00BD, 0xFFFD, 0x017C,
    0x00C0, 0x00C1, 0x00C2, 0xFFFD, 0x00C4, 0x010A, 0x0108, 0x00C7, 0x00C8, 0x00C9, 0x00CA, 0x00CB, 0x00CC, 0x00CD, 0x00CE, 0x00CF,
    0xFFFD, 0x00D1, 0x00D2, 0x00D3, 0x00D4, 0x0120, 0x00D6, 0x00D7, 0x011C, 0x00D9, 0x00DA, 0x00DB, 0x00DC, 0x016C, 0x015C, 0x00DF,
    0x00E0, 0x00E1, 0x00E2, 0xFFFD, 0x00E4, 0x010B, 0x0109, 0x00E7, 0x00E8, 0x00E9, 0x00EA, 0x00EB, 0x00EC, 0x00ED, 0x00EE, 0x00EF,
    0xFFFD, 0x00F1, 0x00F2, 0x00F3, 0x00F4, 0x0121, 0x00F6, 0x00F7, 0x011D, 0x00F9, 0x00FA, 0x00FB, 0x00FC, 0x016D, 0x015D, 0x02D9,
];

const TBL_ISO_8859_4: [128]u16 = [
    0x0080, 0x0081, 0x0082, 0x0083, 0x0084, 0x0085, 0x0086, 0x0087, 0x0088, 0x0089, 0x008A, 0x008B, 0x008C, 0x008D, 0x008E, 0x008F,
    0x0090, 0x0091, 0x0092, 0x0093, 0x0094, 0x0095, 0x0096, 0x0097, 0x0098, 0x0099, 0x009A, 0x009B, 0x009C, 0x009D, 0x009E, 0x009F,
    0x00A0, 0x0104, 0x0138, 0x0156, 0x00A4, 0x0128, 0x013B, 0x00A7, 0x00A8, 0x0160, 0x0112, 0x0122, 0x0166, 0x00AD, 0x017D, 0x00AF,
    0x00B0, 0x0105, 0x02DB, 0x0157, 0x00B4, 0x0129, 0x013C, 0x02C7, 0x00B8, 0x0161, 0x0113, 0x0123, 0x0167, 0x014A, 0x017E, 0x014B,
    0x0100, 0x00C1, 0x00C2, 0x00C3, 0x00C4, 0x00C5, 0x00C6, 0x012E, 0x010C, 0x00C9, 0x0118, 0x00CB, 0x0116, 0x00CD, 0x00CE, 0x012A,
    0x0110, 0x0145, 0x014C, 0x0136, 0x00D4, 0x00D5, 0x00D6, 0x00D7, 0x00D8, 0x0172, 0x00DA, 0x00DB, 0x00DC, 0x0168, 0x016A, 0x00DF,
    0x0101, 0x00E1, 0x00E2, 0x00E3, 0x00E4, 0x00E5, 0x00E6, 0x012F, 0x010D, 0x00E9, 0x0119, 0x00EB, 0x0117, 0x00ED, 0x00EE, 0x012B,
    0x0111, 0x0146, 0x014D, 0x0137, 0x00F4, 0x00F5, 0x00F6, 0x00F7, 0x00F8, 0x0173, 0x00FA, 0x00FB, 0x00FC, 0x0169, 0x016B, 0x02D9,
];

const TBL_ISO_8859_5: [128]u16 = [
    0x0080, 0x0081, 0x0082, 0x0083, 0x0084, 0x0085, 0x0086, 0x0087, 0x0088, 0x0089, 0x008A, 0x008B, 0x008C, 0x008D, 0x008E, 0x008F,
    0x0090, 0x0091, 0x0092, 0x0093, 0x0094, 0x0095, 0x0096, 0x0097, 0x0098, 0x0099, 0x009A, 0x009B, 0x009C, 0x009D, 0x009E, 0x009F,
    0x00A0, 0x0401, 0x0402, 0x0403, 0x0404, 0x0405, 0x0406, 0x0407, 0x0408, 0x0409, 0x040A, 0x040B, 0x040C, 0x00AD, 0x040E, 0x040F,
    0x0410, 0x0411, 0x0412, 0x0413, 0x0414, 0x0415, 0x0416, 0x0417, 0x0418, 0x0419, 0x041A, 0x041B, 0x041C, 0x041D, 0x041E, 0x041F,
    0x0420, 0x0421, 0x0422, 0x0423, 0x0424, 0x0425, 0x0426, 0x0427, 0x0428, 0x0429, 0x042A, 0x042B, 0x042C, 0x042D, 0x042E, 0x042F,
    0x0430, 0x0431, 0x0432, 0x0433, 0x0434, 0x0435, 0x0436, 0x0437, 0x0438, 0x0439, 0x043A, 0x043B, 0x043C, 0x043D, 0x043E, 0x043F,
    0x0440, 0x0441, 0x0442, 0x0443, 0x0444, 0x0445, 0x0446, 0x0447, 0x0448, 0x0449, 0x044A, 0x044B, 0x044C, 0x044D, 0x044E, 0x044F,
    0x2116, 0x0451, 0x0452, 0x0453, 0x0454, 0x0455, 0x0456, 0x0457, 0x0458, 0x0459, 0x045A, 0x045B, 0x045C, 0x00A7, 0x045E, 0x045F,
];

const TBL_ISO_8859_6: [128]u16 = [
    0x0080, 0x0081, 0x0082, 0x0083, 0x0084, 0x0085, 0x0086, 0x0087, 0x0088, 0x0089, 0x008A, 0x008B, 0x008C, 0x008D, 0x008E, 0x008F,
    0x0090, 0x0091, 0x0092, 0x0093, 0x0094, 0x0095, 0x0096, 0x0097, 0x0098, 0x0099, 0x009A, 0x009B, 0x009C, 0x009D, 0x009E, 0x009F,
    0x00A0, 0xFFFD, 0xFFFD, 0xFFFD, 0x00A4, 0xFFFD, 0xFFFD, 0xFFFD, 0xFFFD, 0xFFFD, 0xFFFD, 0xFFFD, 0x060C, 0x00AD, 0xFFFD, 0xFFFD,
    0xFFFD, 0xFFFD, 0xFFFD, 0xFFFD, 0xFFFD, 0xFFFD, 0xFFFD, 0xFFFD, 0xFFFD, 0xFFFD, 0xFFFD, 0x061B, 0xFFFD, 0xFFFD, 0xFFFD, 0x061F,
    0xFFFD, 0x0621, 0x0622, 0x0623, 0x0624, 0x0625, 0x0626, 0x0627, 0x0628, 0x0629, 0x062A, 0x062B, 0x062C, 0x062D, 0x062E, 0x062F,
    0x0630, 0x0631, 0x0632, 0x0633, 0x0634, 0x0635, 0x0636, 0x0637, 0x0638, 0x0639, 0x063A, 0xFFFD, 0xFFFD, 0xFFFD, 0xFFFD, 0xFFFD,
    0x0640, 0x0641, 0x0642, 0x0643, 0x0644, 0x0645, 0x0646, 0x0647, 0x0648, 0x0649, 0x064A, 0x064B, 0x064C, 0x064D, 0x064E, 0x064F,
    0x0650, 0x0651, 0x0652, 0xFFFD, 0xFFFD, 0xFFFD, 0xFFFD, 0xFFFD, 0xFFFD, 0xFFFD, 0xFFFD, 0xFFFD, 0xFFFD, 0xFFFD, 0xFFFD, 0xFFFD,
];

const TBL_ISO_8859_7: [128]u16 = [
    0x0080, 0x0081, 0x0082, 0x0083, 0x0084, 0x0085, 0x0086, 0x0087, 0x0088, 0x0089, 0x008A, 0x008B, 0x008C, 0x008D, 0x008E, 0x008F,
    0x0090, 0x0091, 0x0092, 0x0093, 0x0094, 0x0095, 0x0096, 0x0097, 0x0098, 0x0099, 0x009A, 0x009B, 0x009C, 0x009D, 0x009E, 0x009F,
    0x00A0, 0x2018, 0x2019, 0x00A3, 0x20AC, 0x20AF, 0x00A6, 0x00A7, 0x00A8, 0x00A9, 0x037A, 0x00AB, 0x00AC, 0x00AD, 0xFFFD, 0x2015,
    0x00B0, 0x00B1, 0x00B2, 0x00B3, 0x0384, 0x0385, 0x0386, 0x00B7, 0x0388, 0x0389, 0x038A, 0x00BB, 0x038C, 0x00BD, 0x038E, 0x038F,
    0x0390, 0x0391, 0x0392, 0x0393, 0x0394, 0x0395, 0x0396, 0x0397, 0x0398, 0x0399, 0x039A, 0x039B, 0x039C, 0x039D, 0x039E, 0x039F,
    0x03A0, 0x03A1, 0xFFFD, 0x03A3, 0x03A4, 0x03A5, 0x03A6, 0x03A7, 0x03A8, 0x03A9, 0x03AA, 0x03AB, 0x03AC, 0x03AD, 0x03AE, 0x03AF,
    0x03B0, 0x03B1, 0x03B2, 0x03B3, 0x03B4, 0x03B5, 0x03B6, 0x03B7, 0x03B8, 0x03B9, 0x03BA, 0x03BB, 0x03BC, 0x03BD, 0x03BE, 0x03BF,
    0x03C0, 0x03C1, 0x03C2, 0x03C3, 0x03C4, 0x03C5, 0x03C6, 0x03C7, 0x03C8, 0x03C9, 0x03CA, 0x03CB, 0x03CC, 0x03CD, 0x03CE, 0xFFFD,
];

const TBL_ISO_8859_8: [128]u16 = [
    0x0080, 0x0081, 0x0082, 0x0083, 0x0084, 0x0085, 0x0086, 0x0087, 0x0088, 0x0089, 0x008A, 0x008B, 0x008C, 0x008D, 0x008E, 0x008F,
    0x0090, 0x0091, 0x0092, 0x0093, 0x0094, 0x0095, 0x0096, 0x0097, 0x0098, 0x0099, 0x009A, 0x009B, 0x009C, 0x009D, 0x009E, 0x009F,
    0x00A0, 0xFFFD, 0x00A2, 0x00A3, 0x00A4, 0x00A5, 0x00A6, 0x00A7, 0x00A8, 0x00A9, 0x00D7, 0x00AB, 0x00AC, 0x00AD, 0x00AE, 0x00AF,
    0x00B0, 0x00B1, 0x00B2, 0x00B3, 0x00B4, 0x00B5, 0x00B6, 0x00B7, 0x00B8, 0x00B9, 0x00F7, 0x00BB, 0x00BC, 0x00BD, 0x00BE, 0xFFFD,
    0xFFFD, 0xFFFD, 0xFFFD, 0xFFFD, 0xFFFD, 0xFFFD, 0xFFFD, 0xFFFD, 0xFFFD, 0xFFFD, 0xFFFD, 0xFFFD, 0xFFFD, 0xFFFD, 0xFFFD, 0xFFFD,
    0xFFFD, 0xFFFD, 0xFFFD, 0xFFFD, 0xFFFD, 0xFFFD, 0xFFFD, 0xFFFD, 0xFFFD, 0xFFFD, 0xFFFD, 0xFFFD, 0xFFFD, 0xFFFD, 0xFFFD, 0x2017,
    0x05D0, 0x05D1, 0x05D2, 0x05D3, 0x05D4, 0x05D5, 0x05D6, 0x05D7, 0x05D8, 0x05D9, 0x05DA, 0x05DB, 0x05DC, 0x05DD, 0x05DE, 0x05DF,
    0x05E0, 0x05E1, 0x05E2, 0x05E3, 0x05E4, 0x05E5, 0x05E6, 0x05E7, 0x05E8, 0x05E9, 0x05EA, 0xFFFD, 0xFFFD, 0x200E, 0x200F, 0xFFFD,
];

const TBL_KOI8_R: [128]u16 = [
    0x2500, 0x2502, 0x250C, 0x2510, 0x2514, 0x2518, 0x251C, 0x2524, 0x252C, 0x2534, 0x253C, 0x2580, 0x2584, 0x2588, 0x258C, 0x2590,
    0x2591, 0x2592, 0x2593, 0x2320, 0x25A0, 0x2219, 0x221A, 0x2248, 0x2264, 0x2265, 0x00A0, 0x2321, 0x00B0, 0x00B2, 0x00B7, 0x00F7,
    0x2550, 0x2551, 0x2552, 0x0451, 0x2553, 0x2554, 0x2555, 0x2556, 0x2557, 0x2558, 0x2559, 0x255A, 0x255B, 0x255C, 0x255D, 0x255E,
    0x255F, 0x2560, 0x2561, 0x0401, 0x2562, 0x2563, 0x2564, 0x2565, 0x2566, 0x2567, 0x2568, 0x2569, 0x256A, 0x256B, 0x256C, 0x00A9,
    0x044E, 0x0430, 0x0431, 0x0446, 0x0434, 0x0435, 0x0444, 0x0433, 0x0445, 0x0438, 0x0439, 0x043A, 0x043B, 0x043C, 0x043D, 0x043E,
    0x043F, 0x044F, 0x0440, 0x0441, 0x0442, 0x0443, 0x0436, 0x0432, 0x044C, 0x044B, 0x0437, 0x0448, 0x044D, 0x0449, 0x0447, 0x044A,
    0x042E, 0x0410, 0x0411, 0x0426, 0x0414, 0x0415, 0x0424, 0x0413, 0x0425, 0x0418, 0x0419, 0x041A, 0x041B, 0x041C, 0x041D, 0x041E,
    0x041F, 0x042F, 0x0420, 0x0421, 0x0422, 0x0423, 0x0416, 0x0412, 0x042C, 0x042B, 0x0417, 0x0428, 0x042D, 0x0429, 0x0427, 0x042A,
];

const TBL_KOI8_U: [128]u16 = [
    0x2500, 0x2502, 0x250C, 0x2510, 0x2514, 0x2518, 0x251C, 0x2524, 0x252C, 0x2534, 0x253C, 0x2580, 0x2584, 0x2588, 0x258C, 0x2590,
    0x2591, 0x2592, 0x2593, 0x2320, 0x25A0, 0x2219, 0x221A, 0x2248, 0x2264, 0x2265, 0x00A0, 0x2321, 0x00B0, 0x00B2, 0x00B7, 0x00F7,
    0x2550, 0x2551, 0x2552, 0x0451, 0x0454, 0x2554, 0x0456, 0x0457, 0x2557, 0x2558, 0x2559, 0x255A, 0x255B, 0x0491, 0x045E, 0x255E,
    0x255F, 0x2560, 0x2561, 0x0401, 0x0404, 0x2563, 0x0406, 0x0407, 0x2566, 0x2567, 0x2568, 0x2569, 0x256A, 0x0490, 0x040E, 0x00A9,
    0x044E, 0x0430, 0x0431, 0x0446, 0x0434, 0x0435, 0x0444, 0x0433, 0x0445, 0x0438, 0x0439, 0x043A, 0x043B, 0x043C, 0x043D, 0x043E,
    0x043F, 0x044F, 0x0440, 0x0441, 0x0442, 0x0443, 0x0436, 0x0432, 0x044C, 0x044B, 0x0437, 0x0448, 0x044D, 0x0449, 0x0447, 0x044A,
    0x042E, 0x0410, 0x0411, 0x0426, 0x0414, 0x0415, 0x0424, 0x0413, 0x0425, 0x0418, 0x0419, 0x041A, 0x041B, 0x041C, 0x041D, 0x041E,
    0x041F, 0x042F, 0x0420, 0x0421, 0x0422, 0x0423, 0x0416, 0x0412, 0x042C, 0x042B, 0x0417, 0x0428, 0x042D, 0x0429, 0x0427, 0x042A,
];

const TBL_MACINTOSH: [128]u16 = [
    0x00C4, 0x00C5, 0x00C7, 0x00C9, 0x00D1, 0x00D6, 0x00DC, 0x00E1, 0x00E0, 0x00E2, 0x00E4, 0x00E3, 0x00E5, 0x00E7, 0x00E9, 0x00E8,
    0x00EA, 0x00EB, 0x00ED, 0x00EC, 0x00EE, 0x00EF, 0x00F1, 0x00F3, 0x00F2, 0x00F4, 0x00F6, 0x00F5, 0x00FA, 0x00F9, 0x00FB, 0x00FC,
    0x2020, 0x00B0, 0x00A2, 0x00A3, 0x00A7, 0x2022, 0x00B6, 0x00DF, 0x00AE, 0x00A9, 0x2122, 0x00B4, 0x00A8, 0x2260, 0x00C6, 0x00D8,
    0x221E, 0x00B1, 0x2264, 0x2265, 0x00A5, 0x00B5, 0x2202, 0x2211, 0x220F, 0x03C0, 0x222B, 0x00AA, 0x00BA, 0x03A9, 0x00E6, 0x00F8,
    0x00BF, 0x00A1, 0x00AC, 0x221A, 0x0192, 0x2248, 0x2206, 0x00AB, 0x00BB, 0x2026, 0x00A0, 0x00C0, 0x00C3, 0x00D5, 0x0152, 0x0153,
    0x2013, 0x2014, 0x201C, 0x201D, 0x2018, 0x2019, 0x00F7, 0x25CA, 0x00FF, 0x0178, 0x2044, 0x20AC, 0x2039, 0x203A, 0xFB01, 0xFB02,
    0x2021, 0x00B7, 0x201A, 0x201E, 0x2030, 0x00C2, 0x00CA, 0x00C1, 0x00CB, 0x00C8, 0x00CD, 0x00CE, 0x00CF, 0x00CC, 0x00D3, 0x00D4,
    0xF8FF, 0x00D2, 0x00DA, 0x00DB, 0x00D9, 0x0131, 0x02C6, 0x02DC, 0x00AF, 0x02D8, 0x02D9, 0x02DA, 0x00B8, 0x02DD, 0x02DB, 0x02C7,
];

const TBL_WINDOWS_1250: [128]u16 = [
    0x20AC, 0x0081, 0x201A, 0x0083, 0x201E, 0x2026, 0x2020, 0x2021, 0x0088, 0x2030, 0x0160, 0x2039, 0x015A, 0x0164, 0x017D, 0x0179,
    0x0090, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x0098, 0x2122, 0x0161, 0x203A, 0x015B, 0x0165, 0x017E, 0x017A,
    0x00A0, 0x02C7, 0x02D8, 0x0141, 0x00A4, 0x0104, 0x00A6, 0x00A7, 0x00A8, 0x00A9, 0x015E, 0x00AB, 0x00AC, 0x00AD, 0x00AE, 0x017B,
    0x00B0, 0x00B1, 0x02DB, 0x0142, 0x00B4, 0x00B5, 0x00B6, 0x00B7, 0x00B8, 0x0105, 0x015F, 0x00BB, 0x013D, 0x02DD, 0x013E, 0x017C,
    0x0154, 0x00C1, 0x00C2, 0x0102, 0x00C4, 0x0139, 0x0106, 0x00C7, 0x010C, 0x00C9, 0x0118, 0x00CB, 0x011A, 0x00CD, 0x00CE, 0x010E,
    0x0110, 0x0143, 0x0147, 0x00D3, 0x00D4, 0x0150, 0x00D6, 0x00D7, 0x0158, 0x016E, 0x00DA, 0x0170, 0x00DC, 0x00DD, 0x0162, 0x00DF,
    0x0155, 0x00E1, 0x00E2, 0x0103, 0x00E4, 0x013A, 0x0107, 0x00E7, 0x010D, 0x00E9, 0x0119, 0x00EB, 0x011B, 0x00ED, 0x00EE, 0x010F,
    0x0111, 0x0144, 0x0148, 0x00F3, 0x00F4, 0x0151, 0x00F6, 0x00F7, 0x0159, 0x016F, 0x00FA, 0x0171, 0x00FC, 0x00FD, 0x0163, 0x02D9,
];

const TBL_WINDOWS_1251: [128]u16 = [
    0x0402, 0x0403, 0x201A, 0x0453, 0x201E, 0x2026, 0x2020, 0x2021, 0x20AC, 0x2030, 0x0409, 0x2039, 0x040A, 0x040C, 0x040B, 0x040F,
    0x0452, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x0098, 0x2122, 0x0459, 0x203A, 0x045A, 0x045C, 0x045B, 0x045F,
    0x00A0, 0x040E, 0x045E, 0x0408, 0x00A4, 0x0490, 0x00A6, 0x00A7, 0x0401, 0x00A9, 0x0404, 0x00AB, 0x00AC, 0x00AD, 0x00AE, 0x0407,
    0x00B0, 0x00B1, 0x0406, 0x0456, 0x0491, 0x00B5, 0x00B6, 0x00B7, 0x0451, 0x2116, 0x0454, 0x00BB, 0x0458, 0x0405, 0x0455, 0x0457,
    0x0410, 0x0411, 0x0412, 0x0413, 0x0414, 0x0415, 0x0416, 0x0417, 0x0418, 0x0419, 0x041A, 0x041B, 0x041C, 0x041D, 0x041E, 0x041F,
    0x0420, 0x0421, 0x0422, 0x0423, 0x0424, 0x0425, 0x0426, 0x0427, 0x0428, 0x0429, 0x042A, 0x042B, 0x042C, 0x042D, 0x042E, 0x042F,
    0x0430, 0x0431, 0x0432, 0x0433, 0x0434, 0x0435, 0x0436, 0x0437, 0x0438, 0x0439, 0x043A, 0x043B, 0x043C, 0x043D, 0x043E, 0x043F,
    0x0440, 0x0441, 0x0442, 0x0443, 0x0444, 0x0445, 0x0446, 0x0447, 0x0448, 0x0449, 0x044A, 0x044B, 0x044C, 0x044D, 0x044E, 0x044F,
];

const TBL_WINDOWS_1252: [128]u16 = [
    0x20AC, 0x0081, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0x008D, 0x017D, 0x008F,
    0x0090, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0x009D, 0x017E, 0x0178,
    0x00A0, 0x00A1, 0x00A2, 0x00A3, 0x00A4, 0x00A5, 0x00A6, 0x00A7, 0x00A8, 0x00A9, 0x00AA, 0x00AB, 0x00AC, 0x00AD, 0x00AE, 0x00AF,
    0x00B0, 0x00B1, 0x00B2, 0x00B3, 0x00B4, 0x00B5, 0x00B6, 0x00B7, 0x00B8, 0x00B9, 0x00BA, 0x00BB, 0x00BC, 0x00BD, 0x00BE, 0x00BF,
    0x00C0, 0x00C1, 0x00C2, 0x00C3, 0x00C4, 0x00C5, 0x00C6, 0x00C7, 0x00C8, 0x00C9, 0x00CA, 0x00CB, 0x00CC, 0x00CD, 0x00CE, 0x00CF,
    0x00D0, 0x00D1, 0x00D2, 0x00D3, 0x00D4, 0x00D5, 0x00D6, 0x00D7, 0x00D8, 0x00D9, 0x00DA, 0x00DB, 0x00DC, 0x00DD, 0x00DE, 0x00DF,
    0x00E0, 0x00E1, 0x00E2, 0x00E3, 0x00E4, 0x00E5, 0x00E6, 0x00E7, 0x00E8, 0x00E9, 0x00EA, 0x00EB, 0x00EC, 0x00ED, 0x00EE, 0x00EF,
    0x00F0, 0x00F1, 0x00F2, 0x00F3, 0x00F4, 0x00F5, 0x00F6, 0x00F7, 0x00F8, 0x00F9, 0x00FA, 0x00FB, 0x00FC, 0x00FD, 0x00FE, 0x00FF,
];

const TBL_WINDOWS_1253: [128]u16 = [
    0x20AC, 0x0081, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x0088, 0x2030, 0x008A, 0x2039, 0x008C, 0x008D, 0x008E, 0x008F,
    0x0090, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x0098, 0x2122, 0x009A, 0x203A, 0x009C, 0x009D, 0x009E, 0x009F,
    0x00A0, 0x0385, 0x0386, 0x00A3, 0x00A4, 0x00A5, 0x00A6, 0x00A7, 0x00A8, 0x00A9, 0xFFFD, 0x00AB, 0x00AC, 0x00AD, 0x00AE, 0x2015,
    0x00B0, 0x00B1, 0x00B2, 0x00B3, 0x0384, 0x00B5, 0x00B6, 0x00B7, 0x0388, 0x0389, 0x038A, 0x00BB, 0x038C, 0x00BD, 0x038E, 0x038F,
    0x0390, 0x0391, 0x0392, 0x0393, 0x0394, 0x0395, 0x0396, 0x0397, 0x0398, 0x0399, 0x039A, 0x039B, 0x039C, 0x039D, 0x039E, 0x039F,
    0x03A0, 0x03A1, 0xFFFD, 0x03A3, 0x03A4, 0x03A5, 0x03A6, 0x03A7, 0x03A8, 0x03A9, 0x03AA, 0x03AB, 0x03AC, 0x03AD, 0x03AE, 0x03AF,
    0x03B0, 0x03B1, 0x03B2, 0x03B3, 0x03B4, 0x03B5, 0x03B6, 0x03B7, 0x03B8, 0x03B9, 0x03BA, 0x03BB, 0x03BC, 0x03BD, 0x03BE, 0x03BF,
    0x03C0, 0x03C1, 0x03C2, 0x03C3, 0x03C4, 0x03C5, 0x03C6, 0x03C7, 0x03C8, 0x03C9, 0x03CA, 0x03CB, 0x03CC, 0x03CD, 0x03CE, 0xFFFD,
];

const TBL_WINDOWS_1254: [128]u16 = [
    0x20AC, 0x0081, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0x008D, 0x008E, 0x008F,
    0x0090, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0x009D, 0x009E, 0x0178,
    0x00A0, 0x00A1, 0x00A2, 0x00A3, 0x00A4, 0x00A5, 0x00A6, 0x00A7, 0x00A8, 0x00A9, 0x00AA, 0x00AB, 0x00AC, 0x00AD, 0x00AE, 0x00AF,
    0x00B0, 0x00B1, 0x00B2, 0x00B3, 0x00B4, 0x00B5, 0x00B6, 0x00B7, 0x00B8, 0x00B9, 0x00BA, 0x00BB, 0x00BC, 0x00BD, 0x00BE, 0x00BF,
    0x00C0, 0x00C1, 0x00C2, 0x00C3, 0x00C4, 0x00C5, 0x00C6, 0x00C7, 0x00C8, 0x00C9, 0x00CA, 0x00CB, 0x00CC, 0x00CD, 0x00CE, 0x00CF,
    0x011E, 0x00D1, 0x00D2, 0x00D3, 0x00D4, 0x00D5, 0x00D6, 0x00D7, 0x00D8, 0x00D9, 0x00DA, 0x00DB, 0x00DC, 0x0130, 0x015E, 0x00DF,
    0x00E0, 0x00E1, 0x00E2, 0x00E3, 0x00E4, 0x00E5, 0x00E6, 0x00E7, 0x00E8, 0x00E9, 0x00EA, 0x00EB, 0x00EC, 0x00ED, 0x00EE, 0x00EF,
    0x011F, 0x00F1, 0x00F2, 0x00F3, 0x00F4, 0x00F5, 0x00F6, 0x00F7, 0x00F8, 0x00F9, 0x00FA, 0x00FB, 0x00FC, 0x0131, 0x015F, 0x00FF,
];

const TBL_WINDOWS_1255: [128]u16 = [
    0x20AC, 0x0081, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x008A, 0x2039, 0x008C, 0x008D, 0x008E, 0x008F,
    0x0090, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x02DC, 0x2122, 0x009A, 0x203A, 0x009C, 0x009D, 0x009E, 0x009F,
    0x00A0, 0x00A1, 0x00A2, 0x00A3, 0x20AA, 0x00A5, 0x00A6, 0x00A7, 0x00A8, 0x00A9, 0x00D7, 0x00AB, 0x00AC, 0x00AD, 0x00AE, 0x00AF,
    0x00B0, 0x00B1, 0x00B2, 0x00B3, 0x00B4, 0x00B5, 0x00B6, 0x00B7, 0x00B8, 0x00B9, 0x00F7, 0x00BB, 0x00BC, 0x00BD, 0x00BE, 0x00BF,
    0x05B0, 0x05B1, 0x05B2, 0x05B3, 0x05B4, 0x05B5, 0x05B6, 0x05B7, 0x05B8, 0x05B9, 0x05BA, 0x05BB, 0x05BC, 0x05BD, 0x05BE, 0x05BF,
    0x05C0, 0x05C1, 0x05C2, 0x05C3, 0x05F0, 0x05F1, 0x05F2, 0x05F3, 0x05F4, 0xFFFD, 0xFFFD, 0xFFFD, 0xFFFD, 0xFFFD, 0xFFFD, 0xFFFD,
    0x05D0, 0x05D1, 0x05D2, 0x05D3, 0x05D4, 0x05D5, 0x05D6, 0x05D7, 0x05D8, 0x05D9, 0x05DA, 0x05DB, 0x05DC, 0x05DD, 0x05DE, 0x05DF,
    0x05E0, 0x05E1, 0x05E2, 0x05E3, 0x05E4, 0x05E5, 0x05E6, 0x05E7, 0x05E8, 0x05E9, 0x05EA, 0xFFFD, 0xFFFD, 0x200E, 0x200F, 0xFFFD,
];

const TBL_WINDOWS_1256: [128]u16 = [
    0x20AC, 0x067E, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0679, 0x2039, 0x0152, 0x0686, 0x0698, 0x0688,
    0x06AF, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x06A9, 0x2122, 0x0691, 0x203A, 0x0153, 0x200C, 0x200D, 0x06BA,
    0x00A0, 0x060C, 0x00A2, 0x00A3, 0x00A4, 0x00A5, 0x00A6, 0x00A7, 0x00A8, 0x00A9, 0x06BE, 0x00AB, 0x00AC, 0x00AD, 0x00AE, 0x00AF,
    0x00B0, 0x00B1, 0x00B2, 0x00B3, 0x00B4, 0x00B5, 0x00B6, 0x00B7, 0x00B8, 0x00B9, 0x061B, 0x00BB, 0x00BC, 0x00BD, 0x00BE, 0x061F,
    0x06C1, 0x0621, 0x0622, 0x0623, 0x0624, 0x0625, 0x0626, 0x0627, 0x0628, 0x0629, 0x062A, 0x062B, 0x062C, 0x062D, 0x062E, 0x062F,
    0x0630, 0x0631, 0x0632, 0x0633, 0x0634, 0x0635, 0x0636, 0x00D7, 0x0637, 0x0638, 0x0639, 0x063A, 0x0640, 0x0641, 0x0642, 0x0643,
    0x00E0, 0x0644, 0x00E2, 0x0645, 0x0646, 0x0647, 0x0648, 0x00E7, 0x00E8, 0x00E9, 0x00EA, 0x00EB, 0x0649, 0x064A, 0x00EE, 0x00EF,
    0x064B, 0x064C, 0x064D, 0x064E, 0x00F4, 0x064F, 0x0650, 0x00F7, 0x0651, 0x00F9, 0x0652, 0x00FB, 0x00FC, 0x200E, 0x200F, 0x06D2,
];

const TBL_WINDOWS_1257: [128]u16 = [
    0x20AC, 0x0081, 0x201A, 0x0083, 0x201E, 0x2026, 0x2020, 0x2021, 0x0088, 0x2030, 0x008A, 0x2039, 0x008C, 0x00A8, 0x02C7, 0x00B8,
    0x0090, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x0098, 0x2122, 0x009A, 0x203A, 0x009C, 0x00AF, 0x02DB, 0x009F,
    0x00A0, 0xFFFD, 0x00A2, 0x00A3, 0x00A4, 0xFFFD, 0x00A6, 0x00A7, 0x00D8, 0x00A9, 0x0156, 0x00AB, 0x00AC, 0x00AD, 0x00AE, 0x00C6,
    0x00B0, 0x00B1, 0x00B2, 0x00B3, 0x00B4, 0x00B5, 0x00B6, 0x00B7, 0x00F8, 0x00B9, 0x0157, 0x00BB, 0x00BC, 0x00BD, 0x00BE, 0x00E6,
    0x0104, 0x012E, 0x0100, 0x0106, 0x00C4, 0x00C5, 0x0118, 0x0112, 0x010C, 0x00C9, 0x0179, 0x0116, 0x0122, 0x0136, 0x012A, 0x013B,
    0x0160, 0x0143, 0x0145, 0x00D3, 0x014C, 0x00D5, 0x00D6, 0x00D7, 0x0172, 0x0141, 0x015A, 0x016A, 0x00DC, 0x017B, 0x017D, 0x00DF,
    0x0105, 0x012F, 0x0101, 0x0107, 0x00E4, 0x00E5, 0x0119, 0x0113, 0x010D, 0x00E9, 0x017A, 0x0117, 0x0123, 0x0137, 0x012B, 0x013C,
    0x0161, 0x0144, 0x0146, 0x00F3, 0x014D, 0x00F5, 0x00F6, 0x00F7, 0x0173, 0x0142, 0x015B, 0x016B, 0x00FC, 0x017C, 0x017E, 0x02D9,
];

const TBL_WINDOWS_1258: [128]u16 = [
    0x20AC, 0x0081, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x008A, 0x2039, 0x0152, 0x008D, 0x008E, 0x008F,
    0x0090, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x02DC, 0x2122, 0x009A, 0x203A, 0x0153, 0x009D, 0x009E, 0x0178,
    0x00A0, 0x00A1, 0x00A2, 0x00A3, 0x00A4, 0x00A5, 0x00A6, 0x00A7, 0x00A8, 0x00A9, 0x00AA, 0x00AB, 0x00AC, 0x00AD, 0x00AE, 0x00AF,
    0x00B0, 0x00B1, 0x00B2, 0x00B3, 0x00B4, 0x00B5, 0x00B6, 0x00B7, 0x00B8, 0x00B9, 0x00BA, 0x00BB, 0x00BC, 0x00BD, 0x00BE, 0x00BF,
    0x00C0, 0x00C1, 0x00C2, 0x0102, 0x00C4, 0x00C5, 0x00C6, 0x00C7, 0x00C8, 0x00C9, 0x00CA, 0x00CB, 0x0300, 0x00CD, 0x00CE, 0x00CF,
    0x0110, 0x00D1, 0x0309, 0x00D3, 0x00D4, 0x01A0, 0x00D6, 0x00D7, 0x00D8, 0x00D9, 0x00DA, 0x00DB, 0x00DC, 0x01AF, 0x0303, 0x00DF,
    0x00E0, 0x00E1, 0x00E2, 0x0103, 0x00E4, 0x00E5, 0x00E6, 0x00E7, 0x00E8, 0x00E9, 0x00EA, 0x00EB, 0x0301, 0x00ED, 0x00EE, 0x00EF,
    0x0111, 0x00F1, 0x0323, 0x00F3, 0x00F4, 0x01A1, 0x00F6, 0x00F7, 0x00F8, 0x00F9, 0x00FA, 0x00FB, 0x00FC, 0x01B0, 0x20AB, 0x00FF,
];

const TBL_WINDOWS_874: [128]u16 = [
    0x20AC, 0x0081, 0x0082, 0x0083, 0x0084, 0x2026, 0x0086, 0x0087, 0x0088, 0x0089, 0x008A, 0x008B, 0x008C, 0x008D, 0x008E, 0x008F,
    0x0090, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x0098, 0x0099, 0x009A, 0x009B, 0x009C, 0x009D, 0x009E, 0x009F,
    0x00A0, 0x0E01, 0x0E02, 0x0E03, 0x0E04, 0x0E05, 0x0E06, 0x0E07, 0x0E08, 0x0E09, 0x0E0A, 0x0E0B, 0x0E0C, 0x0E0D, 0x0E0E, 0x0E0F,
    0x0E10, 0x0E11, 0x0E12, 0x0E13, 0x0E14, 0x0E15, 0x0E16, 0x0E17, 0x0E18, 0x0E19, 0x0E1A, 0x0E1B, 0x0E1C, 0x0E1D, 0x0E1E, 0x0E1F,
    0x0E20, 0x0E21, 0x0E22, 0x0E23, 0x0E24, 0x0E25, 0x0E26, 0x0E27, 0x0E28, 0x0E29, 0x0E2A, 0x0E2B, 0x0E2C, 0x0E2D, 0x0E2E, 0x0E2F,
    0x0E30, 0x0E31, 0x0E32, 0x0E33, 0x0E34, 0x0E35, 0x0E36, 0x0E37, 0x0E38, 0x0E39, 0x0E3A, 0xFFFD, 0xFFFD, 0xFFFD, 0xFFFD, 0x0E3F,
    0x0E40, 0x0E41, 0x0E42, 0x0E43, 0x0E44, 0x0E45, 0x0E46, 0x0E47, 0x0E48, 0x0E49, 0x0E4A, 0x0E4B, 0x0E4C, 0x0E4D, 0x0E4E, 0x0E4F,
    0x0E50, 0x0E51, 0x0E52, 0x0E53, 0x0E54, 0x0E55, 0x0E56, 0x0E57, 0x0E58, 0x0E59, 0x0E5A, 0x0E5B, 0xFFFD, 0xFFFD, 0xFFFD, 0xFFFD,
];

const TBL_X_MAC_CYRILLIC: [128]u16 = [
    0x0410, 0x0411, 0x0412, 0x0413, 0x0414, 0x0415, 0x0416, 0x0417, 0x0418, 0x0419, 0x041A, 0x041B, 0x041C, 0x041D, 0x041E, 0x041F,
    0x0420, 0x0421, 0x0422, 0x0423, 0x0424, 0x0425, 0x0426, 0x0427, 0x0428, 0x0429, 0x042A, 0x042B, 0x042C, 0x042D, 0x042E, 0x042F,
    0x2020, 0x00B0, 0x0490, 0x00A3, 0x00A7, 0x2022, 0x00B6, 0x0406, 0x00AE, 0x00A9, 0x2122, 0x0402, 0x0452, 0x2260, 0x0403, 0x0453,
    0x221E, 0x00B1, 0x2264, 0x2265, 0x0456, 0x00B5, 0x0491, 0x0408, 0x0404, 0x0454, 0x0407, 0x0457, 0x0409, 0x0459, 0x040A, 0x045A,
    0x0458, 0x0405, 0x00AC, 0x221A, 0x0192, 0x2248, 0x2206, 0x00AB, 0x00BB, 0x2026, 0x00A0, 0x040B, 0x045B, 0x040C, 0x045C, 0x0455,
    0x2013, 0x2014, 0x201C, 0x201D, 0x2018, 0x2019, 0x00F7, 0x201E, 0x040E, 0x045E, 0x040F, 0x045F, 0x2116, 0x0401, 0x0451, 0x044F,
    0x0430, 0x0431, 0x0432, 0x0433, 0x0434, 0x0435, 0x0436, 0x0437, 0x0438, 0x0439, 0x043A, 0x043B, 0x043C, 0x043D, 0x043E, 0x043F,
    0x0440, 0x0441, 0x0442, 0x0443, 0x0444, 0x0445, 0x0446, 0x0447, 0x0448, 0x0449, 0x044A, 0x044B, 0x044C, 0x044D, 0x044E, 0x20AC,
];

const EXTRA_LABELS: [102]LabelEntry = [
    LabelEntry{ label: "csisolatin2", kind: DecoderKind.Iso8859_2, name: "iso-8859-2" },
    LabelEntry{ label: "iso-8859-2", kind: DecoderKind.Iso8859_2, name: "iso-8859-2" },
    LabelEntry{ label: "iso-ir-101", kind: DecoderKind.Iso8859_2, name: "iso-8859-2" },
    LabelEntry{ label: "iso8859-2", kind: DecoderKind.Iso8859_2, name: "iso-8859-2" },
    LabelEntry{ label: "iso88592", kind: DecoderKind.Iso8859_2, name: "iso-8859-2" },
    LabelEntry{ label: "iso_8859-2", kind: DecoderKind.Iso8859_2, name: "iso-8859-2" },
    LabelEntry{ label: "iso_8859-2:1987", kind: DecoderKind.Iso8859_2, name: "iso-8859-2" },
    LabelEntry{ label: "l2", kind: DecoderKind.Iso8859_2, name: "iso-8859-2" },
    LabelEntry{ label: "latin2", kind: DecoderKind.Iso8859_2, name: "iso-8859-2" },
    LabelEntry{ label: "iso88593", kind: DecoderKind.Iso8859_3, name: "iso-8859-3" },
    LabelEntry{ label: "iso_8859-3:1988", kind: DecoderKind.Iso8859_3, name: "iso-8859-3" },
    LabelEntry{ label: "csisolatin4", kind: DecoderKind.Iso8859_4, name: "iso-8859-4" },
    LabelEntry{ label: "iso-8859-4", kind: DecoderKind.Iso8859_4, name: "iso-8859-4" },
    LabelEntry{ label: "iso-ir-110", kind: DecoderKind.Iso8859_4, name: "iso-8859-4" },
    LabelEntry{ label: "iso8859-4", kind: DecoderKind.Iso8859_4, name: "iso-8859-4" },
    LabelEntry{ label: "iso88594", kind: DecoderKind.Iso8859_4, name: "iso-8859-4" },
    LabelEntry{ label: "iso_8859-4", kind: DecoderKind.Iso8859_4, name: "iso-8859-4" },
    LabelEntry{ label: "iso_8859-4:1988", kind: DecoderKind.Iso8859_4, name: "iso-8859-4" },
    LabelEntry{ label: "l4", kind: DecoderKind.Iso8859_4, name: "iso-8859-4" },
    LabelEntry{ label: "latin4", kind: DecoderKind.Iso8859_4, name: "iso-8859-4" },
    LabelEntry{ label: "csisolatincyrillic", kind: DecoderKind.Iso8859_5, name: "iso-8859-5" },
    LabelEntry{ label: "cyrillic", kind: DecoderKind.Iso8859_5, name: "iso-8859-5" },
    LabelEntry{ label: "iso-8859-5", kind: DecoderKind.Iso8859_5, name: "iso-8859-5" },
    LabelEntry{ label: "iso-ir-144", kind: DecoderKind.Iso8859_5, name: "iso-8859-5" },
    LabelEntry{ label: "iso8859-5", kind: DecoderKind.Iso8859_5, name: "iso-8859-5" },
    LabelEntry{ label: "iso88595", kind: DecoderKind.Iso8859_5, name: "iso-8859-5" },
    LabelEntry{ label: "iso_8859-5", kind: DecoderKind.Iso8859_5, name: "iso-8859-5" },
    LabelEntry{ label: "iso_8859-5:1988", kind: DecoderKind.Iso8859_5, name: "iso-8859-5" },
    LabelEntry{ label: "csiso88596e", kind: DecoderKind.Iso8859_6, name: "iso-8859-6" },
    LabelEntry{ label: "csiso88596i", kind: DecoderKind.Iso8859_6, name: "iso-8859-6" },
    LabelEntry{ label: "iso-8859-6-e", kind: DecoderKind.Iso8859_6, name: "iso-8859-6" },
    LabelEntry{ label: "iso-8859-6-i", kind: DecoderKind.Iso8859_6, name: "iso-8859-6" },
    LabelEntry{ label: "iso88596", kind: DecoderKind.Iso8859_6, name: "iso-8859-6" },
    LabelEntry{ label: "iso_8859-6:1987", kind: DecoderKind.Iso8859_6, name: "iso-8859-6" },
    LabelEntry{ label: "iso88597", kind: DecoderKind.Iso8859_7, name: "iso-8859-7" },
    LabelEntry{ label: "iso_8859-7:1987", kind: DecoderKind.Iso8859_7, name: "iso-8859-7" },
    LabelEntry{ label: "sun_eu_greek", kind: DecoderKind.Iso8859_7, name: "iso-8859-7" },
    LabelEntry{ label: "csiso88598e", kind: DecoderKind.Iso8859_8, name: "iso-8859-8" },
    LabelEntry{ label: "iso-8859-8-e", kind: DecoderKind.Iso8859_8, name: "iso-8859-8" },
    LabelEntry{ label: "iso88598", kind: DecoderKind.Iso8859_8, name: "iso-8859-8" },
    LabelEntry{ label: "iso_8859-8:1988", kind: DecoderKind.Iso8859_8, name: "iso-8859-8" },
    LabelEntry{ label: "csisolatin6", kind: DecoderKind.Iso8859_10, name: "iso-8859-10" },
    LabelEntry{ label: "iso-8859-10", kind: DecoderKind.Iso8859_10, name: "iso-8859-10" },
    LabelEntry{ label: "iso-ir-157", kind: DecoderKind.Iso8859_10, name: "iso-8859-10" },
    LabelEntry{ label: "iso8859-10", kind: DecoderKind.Iso8859_10, name: "iso-8859-10" },
    LabelEntry{ label: "iso885910", kind: DecoderKind.Iso8859_10, name: "iso-8859-10" },
    LabelEntry{ label: "l6", kind: DecoderKind.Iso8859_10, name: "iso-8859-10" },
    LabelEntry{ label: "latin6", kind: DecoderKind.Iso8859_10, name: "iso-8859-10" },
    LabelEntry{ label: "iso-8859-13", kind: DecoderKind.Iso8859_13, name: "iso-8859-13" },
    LabelEntry{ label: "iso8859-13", kind: DecoderKind.Iso8859_13, name: "iso-8859-13" },
    LabelEntry{ label: "iso885913", kind: DecoderKind.Iso8859_13, name: "iso-8859-13" },
    LabelEntry{ label: "iso-8859-14", kind: DecoderKind.Iso8859_14, name: "iso-8859-14" },
    LabelEntry{ label: "iso8859-14", kind: DecoderKind.Iso8859_14, name: "iso-8859-14" },
    LabelEntry{ label: "iso885914", kind: DecoderKind.Iso8859_14, name: "iso-8859-14" },
    LabelEntry{ label: "csisolatin9", kind: DecoderKind.Iso8859_15, name: "iso-8859-15" },
    LabelEntry{ label: "iso-8859-15", kind: DecoderKind.Iso8859_15, name: "iso-8859-15" },
    LabelEntry{ label: "iso8859-15", kind: DecoderKind.Iso8859_15, name: "iso-8859-15" },
    LabelEntry{ label: "iso885915", kind: DecoderKind.Iso8859_15, name: "iso-8859-15" },
    LabelEntry{ label: "iso_8859-15", kind: DecoderKind.Iso8859_15, name: "iso-8859-15" },
    LabelEntry{ label: "l9", kind: DecoderKind.Iso8859_15, name: "iso-8859-15" },
    LabelEntry{ label: "iso-8859-16", kind: DecoderKind.Iso8859_16, name: "iso-8859-16" },
    LabelEntry{ label: "cskoi8r", kind: DecoderKind.Koi8R, name: "koi8-r" },
    LabelEntry{ label: "koi", kind: DecoderKind.Koi8R, name: "koi8-r" },
    LabelEntry{ label: "koi8", kind: DecoderKind.Koi8R, name: "koi8-r" },
    LabelEntry{ label: "koi8-r", kind: DecoderKind.Koi8R, name: "koi8-r" },
    LabelEntry{ label: "koi8_r", kind: DecoderKind.Koi8R, name: "koi8-r" },
    LabelEntry{ label: "csmacintosh", kind: DecoderKind.Macintosh, name: "macintosh" },
    LabelEntry{ label: "mac", kind: DecoderKind.Macintosh, name: "macintosh" },
    LabelEntry{ label: "macintosh", kind: DecoderKind.Macintosh, name: "macintosh" },
    LabelEntry{ label: "x-mac-roman", kind: DecoderKind.Macintosh, name: "macintosh" },
    LabelEntry{ label: "cp1250", kind: DecoderKind.Windows1250, name: "windows-1250" },
    LabelEntry{ label: "windows-1250", kind: DecoderKind.Windows1250, name: "windows-1250" },
    LabelEntry{ label: "x-cp1250", kind: DecoderKind.Windows1250, name: "windows-1250" },
    LabelEntry{ label: "cp1251", kind: DecoderKind.Windows1251, name: "windows-1251" },
    LabelEntry{ label: "windows-1251", kind: DecoderKind.Windows1251, name: "windows-1251" },
    LabelEntry{ label: "x-cp1251", kind: DecoderKind.Windows1251, name: "windows-1251" },
    LabelEntry{ label: "cp1254", kind: DecoderKind.Windows1254, name: "windows-1254" },
    LabelEntry{ label: "csisolatin5", kind: DecoderKind.Windows1254, name: "windows-1254" },
    LabelEntry{ label: "iso-8859-9", kind: DecoderKind.Windows1254, name: "windows-1254" },
    LabelEntry{ label: "iso-ir-148", kind: DecoderKind.Windows1254, name: "windows-1254" },
    LabelEntry{ label: "iso8859-9", kind: DecoderKind.Windows1254, name: "windows-1254" },
    LabelEntry{ label: "iso88599", kind: DecoderKind.Windows1254, name: "windows-1254" },
    LabelEntry{ label: "iso_8859-9", kind: DecoderKind.Windows1254, name: "windows-1254" },
    LabelEntry{ label: "iso_8859-9:1989", kind: DecoderKind.Windows1254, name: "windows-1254" },
    LabelEntry{ label: "l5", kind: DecoderKind.Windows1254, name: "windows-1254" },
    LabelEntry{ label: "latin5", kind: DecoderKind.Windows1254, name: "windows-1254" },
    LabelEntry{ label: "windows-1254", kind: DecoderKind.Windows1254, name: "windows-1254" },
    LabelEntry{ label: "x-cp1254", kind: DecoderKind.Windows1254, name: "windows-1254" },
    LabelEntry{ label: "cp1256", kind: DecoderKind.Windows1256, name: "windows-1256" },
    LabelEntry{ label: "windows-1256", kind: DecoderKind.Windows1256, name: "windows-1256" },
    LabelEntry{ label: "x-cp1256", kind: DecoderKind.Windows1256, name: "windows-1256" },
    LabelEntry{ label: "cp1258", kind: DecoderKind.Windows1258, name: "windows-1258" },
    LabelEntry{ label: "windows-1258", kind: DecoderKind.Windows1258, name: "windows-1258" },
    LabelEntry{ label: "x-cp1258", kind: DecoderKind.Windows1258, name: "windows-1258" },
    LabelEntry{ label: "x-mac-cyrillic", kind: DecoderKind.XMacCyrillic, name: "x-mac-cyrillic" },
    LabelEntry{ label: "x-mac-ukrainian", kind: DecoderKind.XMacCyrillic, name: "x-mac-cyrillic" },
    LabelEntry{ label: "csiso2022kr", kind: DecoderKind.Replacement, name: "replacement" },
    LabelEntry{ label: "hz-gb-2312", kind: DecoderKind.Replacement, name: "replacement" },
    LabelEntry{ label: "iso-2022-cn", kind: DecoderKind.Replacement, name: "replacement" },
    LabelEntry{ label: "iso-2022-cn-ext", kind: DecoderKind.Replacement, name: "replacement" },
    LabelEntry{ label: "iso-2022-kr", kind: DecoderKind.Replacement, name: "replacement" },
    LabelEntry{ label: "unicodefffe", kind: DecoderKind.Utf16Be, name: "utf-16be" },
];

const SJIS_MAP: [4]CodePair = [
    CodePair{ key: 0x93FA, cp: 0x65E5 },
    CodePair{ key: 0x967B, cp: 0x672C },
    CodePair{ key: 0x8CEA, cp: 0x8A9E },
    CodePair{ key: 0x9085, cp: 0x6C34 },
];

const GBK_MAP: [114]CodePair = [
    CodePair{ key: 0x8140, cp: 0x4E02 }, CodePair{ key: 0x817E, cp: 0x4E8A }, CodePair{ key: 0x8180, cp: 0x4E90 }, CodePair{ key: 0x8182, cp: 0x4E97 },
    CodePair{ key: 0x81FE, cp: 0x4FA2 }, CodePair{ key: 0xA1AB, cp: 0xFF5E }, CodePair{ key: 0xA1AD, cp: 0x2026 }, CodePair{ key: 0xA2E3, cp: 0x20AC },
    CodePair{ key: 0xA3A0, cp: 0x3000 }, CodePair{ key: 0xA6D9, cp: 0xFE10 }, CodePair{ key: 0xA6DA, cp: 0xFE12 }, CodePair{ key: 0xA6DB, cp: 0xFE11 },
    CodePair{ key: 0xA6DC, cp: 0xFE13 }, CodePair{ key: 0xA6DD, cp: 0xFE14 }, CodePair{ key: 0xA6DE, cp: 0xFE15 }, CodePair{ key: 0xA6DF, cp: 0xFE16 },
    CodePair{ key: 0xA6EC, cp: 0xFE17 }, CodePair{ key: 0xA6ED, cp: 0xFE18 }, CodePair{ key: 0xA6F3, cp: 0xFE19 }, CodePair{ key: 0xA8BB, cp: 0x0251 },
    CodePair{ key: 0xA8BC, cp: 0x1E3F }, CodePair{ key: 0xA8BD, cp: 0x0144 }, CodePair{ key: 0xA8BF, cp: 0x01F9 }, CodePair{ key: 0xA989, cp: 0x303E },
    CodePair{ key: 0xA98A, cp: 0x2FF0 }, CodePair{ key: 0xA98B, cp: 0x2FF1 }, CodePair{ key: 0xA98C, cp: 0x2FF2 }, CodePair{ key: 0xA98D, cp: 0x2FF3 },
    CodePair{ key: 0xA98E, cp: 0x2FF4 }, CodePair{ key: 0xA98F, cp: 0x2FF5 }, CodePair{ key: 0xA990, cp: 0x2FF6 }, CodePair{ key: 0xA991, cp: 0x2FF7 },
    CodePair{ key: 0xA992, cp: 0x2FF8 }, CodePair{ key: 0xA993, cp: 0x2FF9 }, CodePair{ key: 0xA994, cp: 0x2FFA }, CodePair{ key: 0xA995, cp: 0x2FFB },
    CodePair{ key: 0xCEC4, cp: 0x6587 }, CodePair{ key: 0xD6D0, cp: 0x4E2D }, CodePair{ key: 0xFE40, cp: 0xFA0C }, CodePair{ key: 0xFE50, cp: 0x2E81 },
    CodePair{ key: 0xFE54, cp: 0x2E84 }, CodePair{ key: 0xFE55, cp: 0x3473 }, CodePair{ key: 0xFE56, cp: 0x3447 }, CodePair{ key: 0xFE57, cp: 0x2E88 },
    CodePair{ key: 0xFE58, cp: 0x2E8B }, CodePair{ key: 0xFE59, cp: 0x9FB4 }, CodePair{ key: 0xFE5A, cp: 0x359E }, CodePair{ key: 0xFE5B, cp: 0x361A },
    CodePair{ key: 0xFE5C, cp: 0x360E }, CodePair{ key: 0xFE5D, cp: 0x2E8C }, CodePair{ key: 0xFE5E, cp: 0x2E97 }, CodePair{ key: 0xFE5F, cp: 0x396E },
    CodePair{ key: 0xFE60, cp: 0x3918 }, CodePair{ key: 0xFE61, cp: 0x9FB5 }, CodePair{ key: 0xFE62, cp: 0x39CF }, CodePair{ key: 0xFE63, cp: 0x39DF },
    CodePair{ key: 0xFE64, cp: 0x3A73 }, CodePair{ key: 0xFE65, cp: 0x39D0 }, CodePair{ key: 0xFE66, cp: 0x9FB6 }, CodePair{ key: 0xFE67, cp: 0x9FB7 },
    CodePair{ key: 0xFE68, cp: 0x3B4E }, CodePair{ key: 0xFE69, cp: 0x3C6E }, CodePair{ key: 0xFE6A, cp: 0x3CE0 }, CodePair{ key: 0xFE6B, cp: 0x2EA7 },
    CodePair{ key: 0xFE6D, cp: 0x9FB8 }, CodePair{ key: 0xFE6E, cp: 0x2EAA }, CodePair{ key: 0xFE6F, cp: 0x4056 }, CodePair{ key: 0xFE70, cp: 0x415F },
    CodePair{ key: 0xFE71, cp: 0x2EAE }, CodePair{ key: 0xFE72, cp: 0x4337 }, CodePair{ key: 0xFE73, cp: 0x2EB3 }, CodePair{ key: 0xFE74, cp: 0x2EB6 },
    CodePair{ key: 0xFE75, cp: 0x2EB7 }, CodePair{ key: 0xFE77, cp: 0x43B1 }, CodePair{ key: 0xFE78, cp: 0x43AC }, CodePair{ key: 0xFE79, cp: 0x2EBB },
    CodePair{ key: 0xFE7A, cp: 0x43DD }, CodePair{ key: 0xFE7B, cp: 0x44D6 }, CodePair{ key: 0xFE7C, cp: 0x4661 }, CodePair{ key: 0xFE7D, cp: 0x464C },
    CodePair{ key: 0xFE7E, cp: 0x9FB9 }, CodePair{ key: 0xFE80, cp: 0x4723 }, CodePair{ key: 0xFE81, cp: 0x4729 }, CodePair{ key: 0xFE82, cp: 0x477C },
    CodePair{ key: 0xFE83, cp: 0x478D }, CodePair{ key: 0xFE84, cp: 0x2ECA }, CodePair{ key: 0xFE85, cp: 0x4947 }, CodePair{ key: 0xFE86, cp: 0x497A },
    CodePair{ key: 0xFE87, cp: 0x497D }, CodePair{ key: 0xFE88, cp: 0x4982 }, CodePair{ key: 0xFE89, cp: 0x4983 }, CodePair{ key: 0xFE8A, cp: 0x4985 },
    CodePair{ key: 0xFE8B, cp: 0x4986 }, CodePair{ key: 0xFE8C, cp: 0x499F }, CodePair{ key: 0xFE8D, cp: 0x499B }, CodePair{ key: 0xFE8E, cp: 0x49B7 },
    CodePair{ key: 0xFE8F, cp: 0x49B6 }, CodePair{ key: 0xFE90, cp: 0x9FBA }, CodePair{ key: 0xFE92, cp: 0x4CA3 }, CodePair{ key: 0xFE93, cp: 0x4C9F },
    CodePair{ key: 0xFE94, cp: 0x4CA0 }, CodePair{ key: 0xFE95, cp: 0x4CA1 }, CodePair{ key: 0xFE96, cp: 0x4C77 }, CodePair{ key: 0xFE97, cp: 0x4CA2 },
    CodePair{ key: 0xFE98, cp: 0x4D13 }, CodePair{ key: 0xFE99, cp: 0x4D14 }, CodePair{ key: 0xFE9A, cp: 0x4D15 }, CodePair{ key: 0xFE9B, cp: 0x4D16 },
    CodePair{ key: 0xFE9C, cp: 0x4D17 }, CodePair{ key: 0xFE9D, cp: 0x4D18 }, CodePair{ key: 0xFE9E, cp: 0x4D19 }, CodePair{ key: 0xFE9F, cp: 0x4DAE },
    CodePair{ key: 0xFEA0, cp: 0x9FBB }, CodePair{ key: 0xFEFE, cp: 0xE4C5 },
];

struct Gb18030Range {
    ptr: u32,
    cp: u32,
}

const GB18030_RANGES: [207]Gb18030Range = [
    Gb18030Range{ ptr: 0, cp: 0x0080 }, Gb18030Range{ ptr: 36, cp: 0x00A5 }, Gb18030Range{ ptr: 38, cp: 0x00A9 }, Gb18030Range{ ptr: 45, cp: 0x00B2 },
    Gb18030Range{ ptr: 50, cp: 0x00B8 }, Gb18030Range{ ptr: 81, cp: 0x00D8 }, Gb18030Range{ ptr: 89, cp: 0x00E2 }, Gb18030Range{ ptr: 95, cp: 0x00EB },
    Gb18030Range{ ptr: 96, cp: 0x00EE }, Gb18030Range{ ptr: 100, cp: 0x00F4 }, Gb18030Range{ ptr: 103, cp: 0x00F8 }, Gb18030Range{ ptr: 104, cp: 0x00FB },
    Gb18030Range{ ptr: 105, cp: 0x00FD }, Gb18030Range{ ptr: 109, cp: 0x0102 }, Gb18030Range{ ptr: 126, cp: 0x0114 }, Gb18030Range{ ptr: 133, cp: 0x011C },
    Gb18030Range{ ptr: 148, cp: 0x012C }, Gb18030Range{ ptr: 172, cp: 0x0145 }, Gb18030Range{ ptr: 175, cp: 0x0149 }, Gb18030Range{ ptr: 179, cp: 0x014E },
    Gb18030Range{ ptr: 208, cp: 0x016C }, Gb18030Range{ ptr: 306, cp: 0x01CF }, Gb18030Range{ ptr: 307, cp: 0x01D1 }, Gb18030Range{ ptr: 308, cp: 0x01D3 },
    Gb18030Range{ ptr: 309, cp: 0x01D5 }, Gb18030Range{ ptr: 310, cp: 0x01D7 }, Gb18030Range{ ptr: 311, cp: 0x01D9 }, Gb18030Range{ ptr: 312, cp: 0x01DB },
    Gb18030Range{ ptr: 313, cp: 0x01DD }, Gb18030Range{ ptr: 341, cp: 0x01FA }, Gb18030Range{ ptr: 428, cp: 0x0252 }, Gb18030Range{ ptr: 443, cp: 0x0262 },
    Gb18030Range{ ptr: 544, cp: 0x02C8 }, Gb18030Range{ ptr: 545, cp: 0x02CC }, Gb18030Range{ ptr: 558, cp: 0x02DA }, Gb18030Range{ ptr: 741, cp: 0x03A2 },
    Gb18030Range{ ptr: 742, cp: 0x03AA }, Gb18030Range{ ptr: 749, cp: 0x03C2 }, Gb18030Range{ ptr: 750, cp: 0x03CA }, Gb18030Range{ ptr: 805, cp: 0x0402 },
    Gb18030Range{ ptr: 819, cp: 0x0450 }, Gb18030Range{ ptr: 820, cp: 0x0452 }, Gb18030Range{ ptr: 7922, cp: 0x2011 }, Gb18030Range{ ptr: 7924, cp: 0x2017 },
    Gb18030Range{ ptr: 7925, cp: 0x201A }, Gb18030Range{ ptr: 7927, cp: 0x201E }, Gb18030Range{ ptr: 7934, cp: 0x2027 }, Gb18030Range{ ptr: 7943, cp: 0x2031 },
    Gb18030Range{ ptr: 7944, cp: 0x2034 }, Gb18030Range{ ptr: 7945, cp: 0x2036 }, Gb18030Range{ ptr: 7950, cp: 0x203C }, Gb18030Range{ ptr: 8062, cp: 0x20AD },
    Gb18030Range{ ptr: 8148, cp: 0x2104 }, Gb18030Range{ ptr: 8149, cp: 0x2106 }, Gb18030Range{ ptr: 8152, cp: 0x210A }, Gb18030Range{ ptr: 8164, cp: 0x2117 },
    Gb18030Range{ ptr: 8174, cp: 0x2122 }, Gb18030Range{ ptr: 8236, cp: 0x216C }, Gb18030Range{ ptr: 8240, cp: 0x217A }, Gb18030Range{ ptr: 8262, cp: 0x2194 },
    Gb18030Range{ ptr: 8264, cp: 0x219A }, Gb18030Range{ ptr: 8374, cp: 0x2209 }, Gb18030Range{ ptr: 8380, cp: 0x2210 }, Gb18030Range{ ptr: 8381, cp: 0x2212 },
    Gb18030Range{ ptr: 8384, cp: 0x2216 }, Gb18030Range{ ptr: 8388, cp: 0x221B }, Gb18030Range{ ptr: 8390, cp: 0x2221 }, Gb18030Range{ ptr: 8392, cp: 0x2224 },
    Gb18030Range{ ptr: 8393, cp: 0x2226 }, Gb18030Range{ ptr: 8394, cp: 0x222C }, Gb18030Range{ ptr: 8396, cp: 0x222F }, Gb18030Range{ ptr: 8401, cp: 0x2238 },
    Gb18030Range{ ptr: 8406, cp: 0x223E }, Gb18030Range{ ptr: 8416, cp: 0x2249 }, Gb18030Range{ ptr: 8419, cp: 0x224D }, Gb18030Range{ ptr: 8424, cp: 0x2253 },
    Gb18030Range{ ptr: 8437, cp: 0x2262 }, Gb18030Range{ ptr: 8439, cp: 0x2268 }, Gb18030Range{ ptr: 8445, cp: 0x2270 }, Gb18030Range{ ptr: 8482, cp: 0x2296 },
    Gb18030Range{ ptr: 8485, cp: 0x229A }, Gb18030Range{ ptr: 8496, cp: 0x22A6 }, Gb18030Range{ ptr: 8521, cp: 0x22C0 }, Gb18030Range{ ptr: 8603, cp: 0x2313 },
    Gb18030Range{ ptr: 8936, cp: 0x246A }, Gb18030Range{ ptr: 8946, cp: 0x249C }, Gb18030Range{ ptr: 9046, cp: 0x254C }, Gb18030Range{ ptr: 9050, cp: 0x2574 },
    Gb18030Range{ ptr: 9063, cp: 0x2590 }, Gb18030Range{ ptr: 9066, cp: 0x2596 }, Gb18030Range{ ptr: 9076, cp: 0x25A2 }, Gb18030Range{ ptr: 9092, cp: 0x25B4 },
    Gb18030Range{ ptr: 9100, cp: 0x25BE }, Gb18030Range{ ptr: 9108, cp: 0x25C8 }, Gb18030Range{ ptr: 9111, cp: 0x25CC }, Gb18030Range{ ptr: 9113, cp: 0x25D0 },
    Gb18030Range{ ptr: 9131, cp: 0x25E6 }, Gb18030Range{ ptr: 9162, cp: 0x2607 }, Gb18030Range{ ptr: 9164, cp: 0x260A }, Gb18030Range{ ptr: 9218, cp: 0x2641 },
    Gb18030Range{ ptr: 9219, cp: 0x2643 }, Gb18030Range{ ptr: 11329, cp: 0x2E82 }, Gb18030Range{ ptr: 11331, cp: 0x2E85 }, Gb18030Range{ ptr: 11334, cp: 0x2E89 },
    Gb18030Range{ ptr: 11336, cp: 0x2E8D }, Gb18030Range{ ptr: 11346, cp: 0x2E98 }, Gb18030Range{ ptr: 11361, cp: 0x2EA8 }, Gb18030Range{ ptr: 11363, cp: 0x2EAB },
    Gb18030Range{ ptr: 11366, cp: 0x2EAF }, Gb18030Range{ ptr: 11370, cp: 0x2EB4 }, Gb18030Range{ ptr: 11372, cp: 0x2EB8 }, Gb18030Range{ ptr: 11375, cp: 0x2EBC },
    Gb18030Range{ ptr: 11389, cp: 0x2ECB }, Gb18030Range{ ptr: 11682, cp: 0x2FFC }, Gb18030Range{ ptr: 11686, cp: 0x3004 }, Gb18030Range{ ptr: 11687, cp: 0x3018 },
    Gb18030Range{ ptr: 11692, cp: 0x301F }, Gb18030Range{ ptr: 11694, cp: 0x302A }, Gb18030Range{ ptr: 11714, cp: 0x303F }, Gb18030Range{ ptr: 11716, cp: 0x3094 },
    Gb18030Range{ ptr: 11723, cp: 0x309F }, Gb18030Range{ ptr: 11725, cp: 0x30F7 }, Gb18030Range{ ptr: 11730, cp: 0x30FF }, Gb18030Range{ ptr: 11736, cp: 0x312A },
    Gb18030Range{ ptr: 11982, cp: 0x322A }, Gb18030Range{ ptr: 11989, cp: 0x3232 }, Gb18030Range{ ptr: 12102, cp: 0x32A4 }, Gb18030Range{ ptr: 12336, cp: 0x3390 },
    Gb18030Range{ ptr: 12348, cp: 0x339F }, Gb18030Range{ ptr: 12350, cp: 0x33A2 }, Gb18030Range{ ptr: 12384, cp: 0x33C5 }, Gb18030Range{ ptr: 12393, cp: 0x33CF },
    Gb18030Range{ ptr: 12395, cp: 0x33D3 }, Gb18030Range{ ptr: 12397, cp: 0x33D6 }, Gb18030Range{ ptr: 12510, cp: 0x3448 }, Gb18030Range{ ptr: 12553, cp: 0x3474 },
    Gb18030Range{ ptr: 12851, cp: 0x359F }, Gb18030Range{ ptr: 12962, cp: 0x360F }, Gb18030Range{ ptr: 12973, cp: 0x361B }, Gb18030Range{ ptr: 13738, cp: 0x3919 },
    Gb18030Range{ ptr: 13823, cp: 0x396F }, Gb18030Range{ ptr: 13919, cp: 0x39D1 }, Gb18030Range{ ptr: 13933, cp: 0x39E0 }, Gb18030Range{ ptr: 14080, cp: 0x3A74 },
    Gb18030Range{ ptr: 14298, cp: 0x3B4F }, Gb18030Range{ ptr: 14585, cp: 0x3C6F }, Gb18030Range{ ptr: 14698, cp: 0x3CE1 }, Gb18030Range{ ptr: 15583, cp: 0x4057 },
    Gb18030Range{ ptr: 15847, cp: 0x4160 }, Gb18030Range{ ptr: 16318, cp: 0x4338 }, Gb18030Range{ ptr: 16434, cp: 0x43AD }, Gb18030Range{ ptr: 16438, cp: 0x43B2 },
    Gb18030Range{ ptr: 16481, cp: 0x43DE }, Gb18030Range{ ptr: 16729, cp: 0x44D7 }, Gb18030Range{ ptr: 17102, cp: 0x464D }, Gb18030Range{ ptr: 17122, cp: 0x4662 },
    Gb18030Range{ ptr: 17315, cp: 0x4724 }, Gb18030Range{ ptr: 17320, cp: 0x472A }, Gb18030Range{ ptr: 17402, cp: 0x477D }, Gb18030Range{ ptr: 17418, cp: 0x478E },
    Gb18030Range{ ptr: 17859, cp: 0x4948 }, Gb18030Range{ ptr: 17909, cp: 0x497B }, Gb18030Range{ ptr: 17911, cp: 0x497E }, Gb18030Range{ ptr: 17915, cp: 0x4984 },
    Gb18030Range{ ptr: 17916, cp: 0x4987 }, Gb18030Range{ ptr: 17936, cp: 0x499C }, Gb18030Range{ ptr: 17939, cp: 0x49A0 }, Gb18030Range{ ptr: 17961, cp: 0x49B8 },
    Gb18030Range{ ptr: 18664, cp: 0x4C78 }, Gb18030Range{ ptr: 18703, cp: 0x4CA4 }, Gb18030Range{ ptr: 18814, cp: 0x4D1A }, Gb18030Range{ ptr: 18962, cp: 0x4DAF },
    Gb18030Range{ ptr: 19043, cp: 0x9FA6 }, Gb18030Range{ ptr: 33469, cp: 0xE76C }, Gb18030Range{ ptr: 33470, cp: 0xE7C8 }, Gb18030Range{ ptr: 33471, cp: 0xE7E7 },
    Gb18030Range{ ptr: 33484, cp: 0xE815 }, Gb18030Range{ ptr: 33485, cp: 0xE819 }, Gb18030Range{ ptr: 33490, cp: 0xE81F }, Gb18030Range{ ptr: 33497, cp: 0xE827 },
    Gb18030Range{ ptr: 33501, cp: 0xE82D }, Gb18030Range{ ptr: 33505, cp: 0xE833 }, Gb18030Range{ ptr: 33513, cp: 0xE83C }, Gb18030Range{ ptr: 33520, cp: 0xE844 },
    Gb18030Range{ ptr: 33536, cp: 0xE856 }, Gb18030Range{ ptr: 33550, cp: 0xE865 }, Gb18030Range{ ptr: 37845, cp: 0xF92D }, Gb18030Range{ ptr: 37921, cp: 0xF97A },
    Gb18030Range{ ptr: 37948, cp: 0xF996 }, Gb18030Range{ ptr: 38029, cp: 0xF9E8 }, Gb18030Range{ ptr: 38038, cp: 0xF9F2 }, Gb18030Range{ ptr: 38064, cp: 0xFA10 },
    Gb18030Range{ ptr: 38065, cp: 0xFA12 }, Gb18030Range{ ptr: 38066, cp: 0xFA15 }, Gb18030Range{ ptr: 38069, cp: 0xFA19 }, Gb18030Range{ ptr: 38075, cp: 0xFA22 },
    Gb18030Range{ ptr: 38076, cp: 0xFA25 }, Gb18030Range{ ptr: 38078, cp: 0xFA2A }, Gb18030Range{ ptr: 39108, cp: 0xFE32 }, Gb18030Range{ ptr: 39109, cp: 0xFE45 },
    Gb18030Range{ ptr: 39113, cp: 0xFE53 }, Gb18030Range{ ptr: 39114, cp: 0xFE58 }, Gb18030Range{ ptr: 39115, cp: 0xFE67 }, Gb18030Range{ ptr: 39116, cp: 0xFE6C },
    Gb18030Range{ ptr: 39265, cp: 0xFF5F }, Gb18030Range{ ptr: 39394, cp: 0xFFE6 }, Gb18030Range{ ptr: 189000, cp: 0x10000 },
];

fn cjkJis0208Decode(ptr_v: usize): u32 {
    comptime if (BuildProfile.ENABLE_CJK_LEGACY_TABLES) {
        return jis0208Decode(ptr_v);
    } else {
        * = ptr_v;
        return 0;
    }
}

fn cjkJis0212Decode(ptr_v: usize): u32 {
    comptime if (BuildProfile.ENABLE_CJK_LEGACY_TABLES) {
        return jis0212Decode(ptr_v);
    } else {
        * = ptr_v;
        return 0;
    }
}

fn cjkBig5Decode(ptr_v: usize): u32 {
    comptime if (BuildProfile.ENABLE_CJK_LEGACY_TABLES) {
        return big5Decode(ptr_v);
    } else {
        * = ptr_v;
        return 0;
    }
}

fn cjkEucKrDecode(idx: usize): u32 {
    comptime if (BuildProfile.ENABLE_CJK_LEGACY_TABLES) {
        return @as(u32, EUC_KR_LUT[idx]) | (@as(u32, EUC_KR_LUT[idx + 1]) << 8);
    } else {
        * = idx;
        return 0;
    }
}

fn gb18030RangesDecode(ptr_v: u32): u32? {
    comptime if (BuildProfile.ENABLE_CJK_LEGACY_TABLES) {
        if ((ptr_v > 39419 && ptr_v < 189000) || ptr_v > 1237575) return null;
        if (ptr_v == 7457) return 0xE7C7;
        let offset: u32 = 0;
        let cp_offset: u32 = 0;
        for (r of GB18030_RANGES) {
            if (r.ptr <= ptr_v) {
                offset = r.ptr;
                cp_offset = r.cp;
            } else {
                break;
            }
        }
        return cp_offset + (ptr_v - offset);
    } else {
        * = ptr_v;
        return null;
    }
}

enum DecoderKind {
    Utf8,
    Utf16Le,
    Utf16Be,
    Ibm866,
    Iso8859_2,
    Iso8859_3,
    Iso8859_4,
    Iso8859_5,
    Iso8859_6,
    Iso8859_7,
    Iso8859_8,
    Iso8859_8I,
    Iso8859_10,
    Iso8859_13,
    Iso8859_14,
    Iso8859_15,
    Iso8859_16,
    Koi8R,
    Koi8U,
    Macintosh,
    Windows874,
    Windows1250,
    Windows1251,
    Windows1252,
    Windows1253,
    Windows1254,
    Windows1255,
    Windows1256,
    Windows1257,
    Windows1258,
    XMacCyrillic,
    XUserDefined,
    Replacement,
    ShiftJis,
    Gbk,
    Gb18030,
    Iso2022Jp,
    EucKr,
    EucJp,
    Big5,
    FallbackAscii,
}

struct TextDecoderData {
    kind: DecoderKind,
    encoding_name: []const u8,
    fatal: bool,
    ignore_bom: bool,
    bom_seen: bool,
    replacement_error_returned: bool,
    iso_state: u8,
    iso_out_state: u8,
    iso_out_flag: bool,
    iso_lead: u8,
    eucjp_jis0212: bool,
    pending: [4]u8,
    pending_len: u8,
}

struct TextEncoderData {
    dummy: u8,
}

fn appendUtf8Cp(alloc: std.mem.Allocator, out: *OwnedBytes, cp: u32) {
    * = alloc;
    if (cp < 0x80) {
        out.appendByte(@as(u8, @intCast(cp))) catch {};
    } else if (cp < 0x800) {
        out.appendByte(@as(u8, @intCast(0xC0 | (cp >> 6)))) catch {};
        out.appendByte(@as(u8, @intCast(0x80 | (cp & 0x3F)))) catch {};
    } else if (cp < 0x10000) {
        out.appendByte(@as(u8, @intCast(0xE0 | (cp >> 12)))) catch {};
        out.appendByte(@as(u8, @intCast(0x80 | ((cp >> 6) & 0x3F)))) catch {};
        out.appendByte(@as(u8, @intCast(0x80 | (cp & 0x3F)))) catch {};
    } else {
        out.appendByte(@as(u8, @intCast(0xF0 | (cp >> 18)))) catch {};
        out.appendByte(@as(u8, @intCast(0x80 | ((cp >> 12) & 0x3F)))) catch {};
        out.appendByte(@as(u8, @intCast(0x80 | ((cp >> 6) & 0x3F)))) catch {};
        out.appendByte(@as(u8, @intCast(0x80 | (cp & 0x3F)))) catch {};
    }
}

fn appendReplacement(alloc: std.mem.Allocator, out: *OwnedBytes) {
    * = alloc;
    out.appendSlice("\xEF\xBF\xBD") catch {};
}

fn getSingleByteTable(kind: DecoderKind): (*const [128]u16!)? {
    return switch (kind) {
        .Ibm866 => &TBL_IBM866,
        .Iso8859_2 => &TBL_ISO_8859_2,
        .Iso8859_3 => &TBL_ISO_8859_3,
        .Iso8859_4 => &TBL_ISO_8859_4,
        .Iso8859_5 => &TBL_ISO_8859_5,
        .Iso8859_6 => &TBL_ISO_8859_6,
        .Iso8859_7 => &TBL_ISO_8859_7,
        .Iso8859_8 => &TBL_ISO_8859_8,
        .Iso8859_8I => &TBL_ISO_8859_8,
        .Iso8859_10 => &TBL_ISO_8859_10,
        .Iso8859_13 => &TBL_ISO_8859_13,
        .Iso8859_14 => &TBL_ISO_8859_14,
        .Iso8859_15 => &TBL_ISO_8859_15,
        .Iso8859_16 => &TBL_ISO_8859_16,
        .Koi8R => &TBL_KOI8_R,
        .Koi8U => &TBL_KOI8_U,
        .Macintosh => &TBL_MACINTOSH,
        .Windows874 => &TBL_WINDOWS_874,
        .Windows1250 => &TBL_WINDOWS_1250,
        .Windows1251 => &TBL_WINDOWS_1251,
        .Windows1252 => &TBL_WINDOWS_1252,
        .Windows1253 => &TBL_WINDOWS_1253,
        .Windows1254 => &TBL_WINDOWS_1254,
        .Windows1255 => &TBL_WINDOWS_1255,
        .Windows1256 => &TBL_WINDOWS_1256,
        .Windows1257 => &TBL_WINDOWS_1257,
        .Windows1258 => &TBL_WINDOWS_1258,
        .XMacCyrillic => &TBL_X_MAC_CYRILLIC,
        * => null,
    };
}

fn decodeSingleByte(ctx: *JSContext, alloc: std.mem.Allocator, out: *OwnedBytes, buf: []const u8, tbl: *const [128]u16!, fatal: bool): bool {
    for (b of buf) {
        if (b < 0x80) {
            out.appendByte(b) catch {};
        } else {
            const cp = unsafe { tbl[b - 0x80] };
            if (cp == 0xFFFD) {
                if (fatal) {
                    * = webidlThrowTypeError(ctx, "The encoded data was not valid.");
                    return false;
                }
                appendReplacement(alloc, out);
            } else {
                appendUtf8Cp(alloc, out, @as(u32, cp));
            }
        }
    }
    return true;
}

fn resolveDecoderKind(raw: []const u8): struct { kind: DecoderKind, name: []const u8 }? {
    const t = std.mem.trim(u8, raw, " \t\n\r\x0c");
    if (std.ascii.eqlIgnoreCase(t, "replacement")) {
        return .{ kind: DecoderKind.Replacement, name: "replacement" };
    }
    for (entry of EXTRA_LABELS) {
        if (std.ascii.eqlIgnoreCase(t, entry.label)) {
            return .{ kind: entry.kind, name: entry.name };
        }
    }
    if (lbl := lookupEncodingLabel(t)) {
        return switch (lbl) {
            .Utf8 => .{ kind: DecoderKind.Utf8, name: "utf-8" },
            .Utf16Le => .{ kind: DecoderKind.Utf16Le, name: "utf-16le" },
            .Utf16Be => .{ kind: DecoderKind.Utf16Be, name: "utf-16be" },
            .Ibm866 => .{ kind: DecoderKind.Ibm866, name: "ibm866" },
            .Iso8859_3 => .{ kind: DecoderKind.Iso8859_3, name: "iso-8859-3" },
            .Iso8859_6 => .{ kind: DecoderKind.Iso8859_6, name: "iso-8859-6" },
            .Iso8859_7 => .{ kind: DecoderKind.Iso8859_7, name: "iso-8859-7" },
            .Iso8859_8 => .{ kind: DecoderKind.Iso8859_8, name: "iso-8859-8" },
            .Iso8859_8I => .{ kind: DecoderKind.Iso8859_8I, name: "iso-8859-8-i" },
            .Koi8U => .{ kind: DecoderKind.Koi8U, name: "koi8-u" },
            .Windows874 => .{ kind: DecoderKind.Windows874, name: "windows-874" },
            .Windows1252 => .{ kind: DecoderKind.Windows1252, name: "windows-1252" },
            .Windows1253 => .{ kind: DecoderKind.Windows1253, name: "windows-1253" },
            .Windows1255 => .{ kind: DecoderKind.Windows1255, name: "windows-1255" },
            .Windows1257 => .{ kind: DecoderKind.Windows1257, name: "windows-1257" },
            .XUserDefined => .{ kind: DecoderKind.XUserDefined, name: "x-user-defined" },
            .Replacement => .{ kind: DecoderKind.Replacement, name: "replacement" },
            .ShiftJis => .{ kind: DecoderKind.ShiftJis, name: "shift_jis" },
            .Gbk => .{ kind: DecoderKind.Gbk, name: "gbk" },
            .Gb18030 => .{ kind: DecoderKind.Gb18030, name: "gb18030" },
            .Iso2022Jp => .{ kind: DecoderKind.Iso2022Jp, name: "iso-2022-jp" },
            .EucKr => .{ kind: DecoderKind.EucKr, name: "euc-kr" },
            .EucJp => .{ kind: DecoderKind.EucJp, name: "euc-jp" },
            .Big5 => .{ kind: DecoderKind.Big5, name: "big5" },
        };
    }
    return null;
}

@c fn qjs_textdecoder_finalizer(rt: *JSRuntime, val: JSValue) {
    * = rt;
    if (ptr := JS_GetOpaque(val, g_textdecoder_class_id)) {
        let data = unsafe { @as(*TextDecoderData, @ptrCast(ptr)) };
        // QuickJS opaque TextDecoderData freed by GC finalizer.
        unsafe { std.heap.c_allocator.destroy(data); }
    }
}

@c fn qjs_textencoder_finalizer(rt: *JSRuntime, val: JSValue) {
    * = rt;
    if (ptr := JS_GetOpaque(val, g_textencoder_class_id)) {
        let data = unsafe { @as(*TextEncoderData, @ptrCast(ptr)) };
        // QuickJS opaque TextEncoderData freed by GC finalizer.
        unsafe { std.heap.c_allocator.destroy(data); }
    }
}

fn textDecoderCreateCore(ctx: *JSContext, proto_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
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
    if (resolved.kind == DecoderKind.Replacement) {
        return webidlThrowRangeError(ctx, "Failed to construct 'TextDecoder': The encoding label provided is invalid.");
    }

    let fatal = false;
    let ignore_bom = false;
    if (argc >= 2 && !jsIsUndefined(unsafe { argv[1] }) && !jsIsNull(unsafe { argv[1] })) {
        if (unsafe { argv[1] }.tag != JS_TAG_OBJECT) {
            return webidlThrowTypeError(ctx, "Failed to construct 'TextDecoder': parameter 2 ('options') is not an object.");
        }
        const f_v = JS_GetPropertyStr(ctx, unsafe { argv[1] }, "fatal");
        if (jsIsException(f_v)) return jsException();
        fatal = jsToBool(ctx, f_v);
        JS_FreeValue(ctx, f_v);
        const b_v = JS_GetPropertyStr(ctx, unsafe { argv[1] }, "ignoreBOM");
        if (jsIsException(b_v)) return jsException();
        ignore_bom = jsToBool(ctx, b_v);
        JS_FreeValue(ctx, b_v);
    }

    const obj = JS_NewObjectClass(ctx, g_textdecoder_class_id);
    if (jsIsException(obj)) return obj;

    if (!jsIsUndefined(proto_target)) {
        const nt_proto = JS_GetPropertyStr(ctx, proto_target, "prototype");
        if (!jsIsUndefined(nt_proto) && !jsIsException(nt_proto)) {
            * = JS_SetPrototype(ctx, obj, nt_proto);
        }
        JS_FreeValue(ctx, nt_proto);
    }

    // QuickJS opaque TextDecoderData owned by JS GC finalizer.
    let data = unsafe { std.heap.c_allocator.create(TextDecoderData) } catch {
        JS_FreeValue(ctx, obj);
        return jsException();
    };
    data.* = TextDecoderData{
        kind: resolved.kind,
        encoding_name: resolved.name,
        fatal: fatal,
        ignore_bom: ignore_bom,
        bom_seen: false,
        replacement_error_returned: false,
        iso_state: 0,
        iso_out_state: 0,
        iso_out_flag: false,
        iso_lead: 0,
        eucjp_jis0212: false,
        pending: [0; 4],
        pending_len: 0,
    };
    * = JS_SetOpaque(obj, unsafe { @ptrCast(data) });
    return obj;
}

@c fn qjs_textdecoder_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'TextDecoder': Please use the 'new' operator.");
    }
    return textDecoderCreateCore(ctx, new_target, argc, argv);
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

    let stream = false;
    if (argc >= 2 && !jsIsUndefined(unsafe { argv[1] }) && !jsIsNull(unsafe { argv[1] })) {
        if (unsafe { argv[1] }.tag != JS_TAG_OBJECT) {
            return webidlThrowTypeError(ctx, "Failed to execute 'decode' on 'TextDecoder': parameter 2 ('options') is not an object.");
        }
        const st_v = JS_GetPropertyStr(ctx, unsafe { argv[1] }, "stream");
        if (jsIsException(st_v)) return jsException();
        stream = jsToBool(ctx, st_v);
        JS_FreeValue(ctx, st_v);
    }

    const alloc = std.heap.c_allocator;
    let input_vec = OwnedBytes.init(alloc);

    if (argc >= 1 && !jsIsUndefined(unsafe { argv[0] })) {
        const arg0 = unsafe { argv[0] };
        let ab_len: usize = 0;
        if (JS_IsArrayBuffer(arg0)) {
            if (ab_ptr := JS_GetArrayBuffer(ctx, &ab_len, arg0)) {
                if (ab_len > 0) {
                    input_vec.appendSlice(unsafe { ab_ptr[0..ab_len] }) catch return jsException();
                }
            } else {
                const ab_exc = JS_GetException(ctx);
                JS_FreeValue(ctx, ab_exc);
            }
        } else if (JS_GetTypedArrayType(arg0) >= 0) {
            let off: usize = 0;
            let blen: usize = 0;
            let bpe: usize = 0;
            const view_ab = JS_GetTypedArrayBuffer(ctx, arg0, &off, &blen, &bpe);
            if (!jsIsException(view_ab)) {
                defer JS_FreeValue(ctx, view_ab);
                let full_len: usize = 0;
                if (full_ptr := JS_GetArrayBuffer(ctx, &full_len, view_ab)) {
                    if (off + blen <= full_len && blen > 0) {
                        input_vec.appendSlice(unsafe { full_ptr[off .. off + blen] }) catch return jsException();
                    }
                } else {
                    const ab_exc = JS_GetException(ctx);
                    JS_FreeValue(ctx, ab_exc);
                }
            } else {
                const exc = JS_GetException(ctx);
                JS_FreeValue(ctx, exc);
            }
        } else if (JS_IsDataView(arg0)) {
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
                    input_vec.appendSlice(unsafe { full_ptr[uoff .. uoff + ulen] }) catch return jsException();
                }
            } else {
                const ab_exc = JS_GetException(ctx);
                JS_FreeValue(ctx, ab_exc);
            }
        } else {
            // Support SharedArrayBuffer (JS_IsArrayBuffer returns false for SAB,
            // while JS_GetArrayBuffer supports both ArrayBuffer and SharedArrayBuffer).
            if (sab_ptr := JS_GetArrayBuffer(ctx, &ab_len, arg0)) {
                if (ab_len > 0) {
                    input_vec.appendSlice(unsafe { sab_ptr[0..ab_len] }) catch return jsException();
                }
            } else {
                const ab_exc = JS_GetException(ctx);
                JS_FreeValue(ctx, ab_exc);
                return webidlThrowTypeError(ctx, "Failed to execute 'decode' on 'TextDecoder': The provided value is not of type '(ArrayBufferView or ArrayBuffer)'");
            }
        }
    }

    const input_bytes = input_vec.asSlice();
    const p_len = @as(usize, data.pending_len);
    let buf_vec = OwnedBytes.init(alloc);
    let buf: []const u8 = input_bytes;
    if (p_len > 0) {
        buf_vec.reserve(p_len + input_bytes.len) catch return jsException();
        buf_vec.appendSlice(data.pending[0..p_len]) catch return jsException();
        if (input_bytes.len > 0) {
            buf_vec.appendSlice(input_bytes) catch return jsException();
        }
        buf = buf_vec.asSlice();
    }
    data.pending_len = 0;

    let out = OwnedBytes.init(alloc);

    if (data.kind == DecoderKind.Utf8) {
        let i: usize = 0;
        while (i < buf.len) {
            const b1 = buf[i];
            if (b1 < 0x80) {
                data.bom_seen = true;
                out.appendByte(b1) catch {};
                i += 1;
            } else if (b1 >= 0xC2 && b1 <= 0xDF) {
                if (i + 1 >= buf.len) {
                    if (stream) {
                        data.pending[0] = b1;
                        data.pending_len = 1;
                        break;
                    }
                    data.bom_seen = true;
                    if (data.fatal) {
                        data.pending_len = 0;
                        data.bom_seen = false;
                        return webidlThrowTypeError(ctx, "The encoded data was not valid.");
                    }
                    appendReplacement(alloc, &out);
                    i += 1;
                } else {
                    const b2 = buf[i + 1];
                    data.bom_seen = true;
                    if ((b2 & 0xC0) != 0x80) {
                        if (data.fatal) {
                            data.pending_len = 0;
                            data.bom_seen = false;
                            return webidlThrowTypeError(ctx, "The encoded data was not valid.");
                        }
                        appendReplacement(alloc, &out);
                        i += 1;
                    } else {
                        out.appendByte(b1) catch {};
                        out.appendByte(b2) catch {};
                        i += 2;
                    }
                }
            } else if (b1 >= 0xE0 && b1 <= 0xEF) {
                if (i + 1 < buf.len) {
                    const b2 = buf[i + 1];
                    const lo2: u8 = if (b1 == 0xE0) 0xA0 else 0x80;
                    const hi2: u8 = if (b1 == 0xED) 0x9F else 0xBF;
                    if (b2 < lo2 || b2 > hi2) {
                        data.bom_seen = true;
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
                    data.bom_seen = true;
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
                        data.bom_seen = true;
                        if (data.fatal) {
                            data.pending_len = 0;
                            data.bom_seen = false;
                            return webidlThrowTypeError(ctx, "The encoded data was not valid.");
                        }
                        appendReplacement(alloc, &out);
                        i += 2;
                    } else {
                        if (!data.bom_seen) {
                            data.bom_seen = true;
                            if (!data.ignore_bom && b1 == 0xEF && b2 == 0xBB && b3 == 0xBF) {
                                i += 3;
                                continue;
                            }
                        }
                        out.appendByte(b1) catch {};
                        out.appendByte(b2) catch {};
                        out.appendByte(b3) catch {};
                        i += 3;
                    }
                }
            } else if (b1 >= 0xF0 && b1 <= 0xF4) {
                if (i + 1 < buf.len) {
                    const b2 = buf[i + 1];
                    const lo2: u8 = if (b1 == 0xF0) 0x90 else 0x80;
                    const hi2: u8 = if (b1 == 0xF4) 0x8F else 0xBF;
                    if (b2 < lo2 || b2 > hi2) {
                        data.bom_seen = true;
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
                    data.bom_seen = true;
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
                    data.bom_seen = true;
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
                    data.bom_seen = true;
                    if ((b4 & 0xC0) != 0x80) {
                        if (data.fatal) {
                            data.pending_len = 0;
                            data.bom_seen = false;
                            return webidlThrowTypeError(ctx, "The encoded data was not valid.");
                        }
                        appendReplacement(alloc, &out);
                        i += 3;
                    } else {
                        out.appendByte(b1) catch {};
                        out.appendByte(b2) catch {};
                        out.appendByte(b3) catch {};
                        out.appendByte(b4) catch {};
                        i += 4;
                    }
                }
            } else {
                data.bom_seen = true;
                if (data.fatal) {
                    data.pending_len = 0;
                    data.bom_seen = false;
                    return webidlThrowTypeError(ctx, "The encoded data was not valid.");
                }
                appendReplacement(alloc, &out);
                i += 1;
            }
        }
        if (!stream) {
            data.bom_seen = false;
            data.pending_len = 0;
        }
        return jsNewString(ctx, out.items);
    }

    if (data.kind == DecoderKind.Utf16Le || data.kind == DecoderKind.Utf16Be) {
        const be = data.kind == DecoderKind.Utf16Be;
        let i: usize = 0;
        while (i + 1 < buf.len) {
            const cu: u16 = if (be)
                ((@as(u16, buf[i]) << 8) | @as(u16, buf[i + 1]))
            else
                (@as(u16, buf[i]) | (@as(u16, buf[i + 1]) << 8));
            if (!data.bom_seen) {
                data.bom_seen = true;
                if (!data.ignore_bom && cu == 0xFEFF) {
                    i += 2;
                    continue;
                }
            }
            if (cu >= 0xD800 && cu <= 0xDBFF) {
                if (i + 3 >= buf.len) {
                    if (stream) break;
                    if (data.fatal) {
                        data.pending_len = 0;
                        data.bom_seen = false;
                        return webidlThrowTypeError(ctx, "The encoded data was not valid.");
                    }
                    appendReplacement(alloc, &out);
                    i = buf.len;
                    break;
                }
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
        if (!stream) {
            data.bom_seen = false;
            data.pending_len = 0;
        }
        return jsNewString(ctx, out.items);
    }

    if (data.kind == DecoderKind.Iso2022Jp) {
        // WHATWG ISO-2022-JP decoder states:
        // 0=ascii, 1=roman, 2=katakana, 3=leadbyte, 4=trailbyte, 5=escStart, 6=escape
        let st = data.iso_state;
        let out_st = data.iso_out_state;
        let out_flag = data.iso_out_flag;
        let iso_lead = data.iso_lead;
        let pushback: [4]u8 = [0, 0, 0, 0];
        let pb_len: usize = 0;
        let i: usize = 0;
        while (pb_len > 0 || i < buf.len) {
            let b: u8 = 0;
            if (pb_len > 0) {
                pb_len -= 1;
                b = pushback[pb_len];
            } else {
                b = buf[i];
                i += 1;
            }
            if (st == 0) {
                if (b == 0x1B) {
                    st = 5;
                } else if (b <= 0x7F && b != 0x0E && b != 0x0F && b != 0x1B) {
                    out_flag = false;
                    appendUtf8Cp(alloc, &out, @as(u32, b));
                } else {
                    out_flag = false;
                    if (data.fatal) {
                        if (stream) {
                            data.iso_state = st; data.iso_out_state = out_st; data.iso_out_flag = out_flag; data.iso_lead = iso_lead;
                        } else {
                            data.iso_state = 0; data.iso_out_state = 0; data.iso_out_flag = false; data.iso_lead = 0;
                        }
                        return webidlThrowTypeError(ctx, "The encoded data was not valid.");
                    }
                    appendReplacement(alloc, &out);
                }
            } else if (st == 1) {
                if (b == 0x1B) {
                    st = 5;
                } else if (b == 0x5C) {
                    out_flag = false;
                    appendUtf8Cp(alloc, &out, 0x00A5);
                } else if (b == 0x7E) {
                    out_flag = false;
                    appendUtf8Cp(alloc, &out, 0x203E);
                } else if (b <= 0x7F && b != 0x0E && b != 0x0F && b != 0x1B) {
                    out_flag = false;
                    appendUtf8Cp(alloc, &out, @as(u32, b));
                } else {
                    out_flag = false;
                    if (data.fatal) {
                        if (stream) {
                            data.iso_state = st; data.iso_out_state = out_st; data.iso_out_flag = out_flag; data.iso_lead = iso_lead;
                        } else {
                            data.iso_state = 0; data.iso_out_state = 0; data.iso_out_flag = false; data.iso_lead = 0;
                        }
                        return webidlThrowTypeError(ctx, "The encoded data was not valid.");
                    }
                    appendReplacement(alloc, &out);
                }
            } else if (st == 2) {
                if (b == 0x1B) {
                    st = 5;
                } else if (b >= 0x21 && b <= 0x5F) {
                    out_flag = false;
                    appendUtf8Cp(alloc, &out, 0xFF61 + @as(u32, b - 0x21));
                } else {
                    out_flag = false;
                    if (data.fatal) {
                        if (stream) {
                            data.iso_state = st; data.iso_out_state = out_st; data.iso_out_flag = out_flag; data.iso_lead = iso_lead;
                        } else {
                            data.iso_state = 0; data.iso_out_state = 0; data.iso_out_flag = false; data.iso_lead = 0;
                        }
                        return webidlThrowTypeError(ctx, "The encoded data was not valid.");
                    }
                    appendReplacement(alloc, &out);
                }
            } else if (st == 3) {
                if (b == 0x1B) {
                    st = 5;
                } else if (b >= 0x21 && b <= 0x7E) {
                    out_flag = false;
                    iso_lead = b;
                    st = 4;
                } else {
                    out_flag = false;
                    if (data.fatal) {
                        if (stream) {
                            data.iso_state = st; data.iso_out_state = out_st; data.iso_out_flag = out_flag; data.iso_lead = iso_lead;
                        } else {
                            data.iso_state = 0; data.iso_out_state = 0; data.iso_out_flag = false; data.iso_lead = 0;
                        }
                        return webidlThrowTypeError(ctx, "The encoded data was not valid.");
                    }
                    appendReplacement(alloc, &out);
                }
            } else if (st == 4) {
                if (b == 0x1B) {
                    st = 5;
                    if (data.fatal) {
                        if (stream) {
                            data.iso_state = st; data.iso_out_state = out_st; data.iso_out_flag = out_flag; data.iso_lead = iso_lead;
                        } else {
                            data.iso_state = 0; data.iso_out_state = 0; data.iso_out_flag = false; data.iso_lead = 0;
                        }
                        return webidlThrowTypeError(ctx, "The encoded data was not valid.");
                    }
                    appendReplacement(alloc, &out);
                } else if (b >= 0x21 && b <= 0x7E) {
                    st = 3;
                    const ptr_v: usize = @as(usize, iso_lead - 0x21) * 94 + @as(usize, b - 0x21);
                    const cp_v = cjkJis0208Decode(ptr_v);
                    if (cp_v != 0) {
                        appendUtf8Cp(alloc, &out, cp_v);
                    } else {
                        if (data.fatal) {
                            if (stream) {
                                data.iso_state = st; data.iso_out_state = out_st; data.iso_out_flag = out_flag; data.iso_lead = iso_lead;
                            } else {
                                data.iso_state = 0; data.iso_out_state = 0; data.iso_out_flag = false; data.iso_lead = 0;
                            }
                            return webidlThrowTypeError(ctx, "The encoded data was not valid.");
                        }
                        appendReplacement(alloc, &out);
                    }
                } else {
                    st = 3;
                    if (data.fatal) {
                        if (stream) {
                            data.iso_state = st; data.iso_out_state = out_st; data.iso_out_flag = out_flag; data.iso_lead = iso_lead;
                        } else {
                            data.iso_state = 0; data.iso_out_state = 0; data.iso_out_flag = false; data.iso_lead = 0;
                        }
                        return webidlThrowTypeError(ctx, "The encoded data was not valid.");
                    }
                    appendReplacement(alloc, &out);
                }
            } else if (st == 5) {
                if (b == 0x24 || b == 0x28) {
                    iso_lead = b;
                    st = 6;
                } else {
                    if (pb_len < 4) { pushback[pb_len] = b; pb_len += 1; }
                    out_flag = false;
                    st = out_st;
                    if (data.fatal) {
                        if (stream) {
                            data.iso_state = st; data.iso_out_state = out_st; data.iso_out_flag = out_flag; data.iso_lead = iso_lead;
                        } else {
                            data.iso_state = 0; data.iso_out_state = 0; data.iso_out_flag = false; data.iso_lead = 0;
                        }
                        return webidlThrowTypeError(ctx, "The encoded data was not valid.");
                    }
                    appendReplacement(alloc, &out);
                }
            } else {
                // st == 6 (escape)
                const lead_b = iso_lead;
                iso_lead = 0;
                let new_st: u8 = 255;
                if (lead_b == 0x28 && b == 0x42) new_st = 0;
                else if (lead_b == 0x28 && b == 0x4A) new_st = 1;
                else if (lead_b == 0x28 && b == 0x49) new_st = 2;
                else if (lead_b == 0x24 && (b == 0x40 || b == 0x42)) new_st = 3;
                if (new_st != 255) {
                    st = new_st;
                    out_st = new_st;
                    const prev_flag = out_flag;
                    out_flag = true;
                    if (prev_flag) {
                        if (data.fatal) {
                            if (stream) {
                                data.iso_state = st; data.iso_out_state = out_st; data.iso_out_flag = out_flag; data.iso_lead = iso_lead;
                            } else {
                                data.iso_state = 0; data.iso_out_state = 0; data.iso_out_flag = false; data.iso_lead = 0;
                            }
                            return webidlThrowTypeError(ctx, "The encoded data was not valid.");
                        }
                        appendReplacement(alloc, &out);
                    }
                } else {
                    if (pb_len + 2 <= 4) {
                        pushback[pb_len] = b; pb_len += 1;
                        pushback[pb_len] = lead_b; pb_len += 1;
                    }
                    out_flag = false;
                    st = out_st;
                    if (data.fatal) {
                        if (stream) {
                            data.iso_state = st; data.iso_out_state = out_st; data.iso_out_flag = out_flag; data.iso_lead = iso_lead;
                        } else {
                            data.iso_state = 0; data.iso_out_state = 0; data.iso_out_flag = false; data.iso_lead = 0;
                        }
                        return webidlThrowTypeError(ctx, "The encoded data was not valid.");
                    }
                    appendReplacement(alloc, &out);
                }
            }
        }
        if (!stream) {
            if (st == 4 || st == 5) {
                if (data.fatal) {
                    data.iso_state = 0; data.iso_out_state = 0; data.iso_out_flag = false; data.iso_lead = 0;
                    return webidlThrowTypeError(ctx, "The encoded data was not valid.");
                }
                appendReplacement(alloc, &out);
            } else if (st == 6) {
                if (data.fatal) {
                    data.iso_state = 0; data.iso_out_state = 0; data.iso_out_flag = false; data.iso_lead = 0;
                    return webidlThrowTypeError(ctx, "The encoded data was not valid.");
                }
                appendReplacement(alloc, &out);
                if (out_st == 0 || out_st == 1) {
                    appendUtf8Cp(alloc, &out, @as(u32, iso_lead));
                } else if (out_st == 2) {
                    if (iso_lead >= 0x21 && iso_lead <= 0x5F) {
                        appendUtf8Cp(alloc, &out, 0xFF61 + @as(u32, iso_lead - 0x21));
                    } else {
                        appendReplacement(alloc, &out);
                    }
                } else {
                    appendReplacement(alloc, &out);
                }
            }
            data.iso_state = 0;
            data.iso_out_state = 0;
            data.iso_out_flag = false;
            data.iso_lead = 0;
        } else {
            data.iso_state = st;
            data.iso_out_state = out_st;
            data.iso_out_flag = out_flag;
            data.iso_lead = iso_lead;
        }
        return jsNewString(ctx, out.items);
    }

    if (data.kind == DecoderKind.Replacement) {
        if (buf.len > 0 && !data.replacement_error_returned) {
            data.replacement_error_returned = true;
            if (data.fatal) {
                data.pending_len = 0;
                data.bom_seen = false;
                data.replacement_error_returned = false;
                return webidlThrowTypeError(ctx, "The encoded data was not valid.");
            }
            appendReplacement(alloc, &out);
        }
        if (!stream) {
            data.bom_seen = false;
            data.pending_len = 0;
            data.replacement_error_returned = false;
        }
        return jsNewString(ctx, out.items);
    }

    if (data.kind == DecoderKind.XUserDefined) {
        for (b of buf) {
            if (b < 0x80) {
                out.appendByte(b) catch {};
            } else {
                appendUtf8Cp(alloc, &out, 0xF780 + @as(u32, b - 0x80));
            }
        }
        return jsNewString(ctx, out.items);
    }

    if (tbl := getSingleByteTable(data.kind)) {
        if (!decodeSingleByte(ctx, alloc, &out, buf, tbl, data.fatal)) {
            return jsException();
        }
        return jsNewString(ctx, out.items);
    }

    if (data.kind == DecoderKind.ShiftJis) {
        let i: usize = 0;
        while (i < buf.len) {
            const b1 = buf[i];
            if (b1 <= 0x80) {
                appendUtf8Cp(alloc, &out, @as(u32, b1));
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
                    let mapped: u32 = 0;
                    if ((b2 >= 0x40 && b2 <= 0x7E) || (b2 >= 0x80 && b2 <= 0xFC)) {
                        const offset: usize = if (b2 < 0x7F) 0x40 else 0x41;
                        const lead_offset: usize = if (b1 < 0xA0) 0x81 else 0xC1;
                        const ptr_v: usize = (@as(usize, b1) - lead_offset) * 188 + (@as(usize, b2) - offset);
                        if (ptr_v >= 8836 && ptr_v <= 10715) {
                            mapped = 0xE000 + @as(u32, @intCast(ptr_v - 8836));
                        } else {
                            mapped = cjkJis0208Decode(ptr_v);
                        }
                    }
                    if (mapped != 0) {
                        appendUtf8Cp(alloc, &out, mapped);
                        i += 2;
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
        if (!stream) {
            data.bom_seen = false;
            data.pending_len = 0;
        }
        return jsNewString(ctx, out.items);
    }

    if (data.kind == DecoderKind.EucJp) {
        let i: usize = 0;
        while (i < buf.len) {
            const b1 = buf[i];
            if (b1 < 0x80) {
                out.appendByte(b1) catch {};
                i += 1;
            } else if (b1 == 0x8E) {
                if (i + 1 >= buf.len) {
                    if (stream) { data.pending[0] = b1; data.pending_len = 1; break; }
                    if (data.fatal) return webidlThrowTypeError(ctx, "The encoded data was not valid.");
                    appendReplacement(alloc, &out);
                    i += 1;
                } else {
                    const b2 = buf[i + 1];
                    if (b2 >= 0xA1 && b2 <= 0xDF) {
                        appendUtf8Cp(alloc, &out, 0xFF61 + @as(u32, b2 - 0xA1));
                        i += 2;
                    } else {
                        if (b2 < 0x80) { i += 1; } else { i += 2; }
                        if (data.fatal) return webidlThrowTypeError(ctx, "The encoded data was not valid.");
                        appendReplacement(alloc, &out);
                    }
                }
            } else if (b1 == 0x8F) {
                if (i + 1 >= buf.len) {
                    if (stream) { data.pending[0] = b1; data.pending_len = 1; break; }
                    if (data.fatal) return webidlThrowTypeError(ctx, "The encoded data was not valid.");
                    appendReplacement(alloc, &out);
                    i += 1;
                } else {
                    const b2 = buf[i + 1];
                    if (b2 >= 0xA1 && b2 <= 0xFE) {
                        if (i + 2 >= buf.len) {
                            if (stream) {
                                data.pending[0] = b1;
                                data.pending[1] = b2;
                                data.pending_len = 2;
                                break;
                            }
                            if (data.fatal) return webidlThrowTypeError(ctx, "The encoded data was not valid.");
                            appendReplacement(alloc, &out);
                            i += 2;
                        } else {
                            const b3 = buf[i + 2];
                            let cp_v: u32 = 0;
                            if (b3 >= 0xA1 && b3 <= 0xFE) {
                                const ptr_v: usize = @as(usize, b2 - 0xA1) * 94 + @as(usize, b3 - 0xA1);
                                cp_v = cjkJis0212Decode(ptr_v);
                            }
                            if (cp_v != 0) {
                                appendUtf8Cp(alloc, &out, cp_v);
                                i += 3;
                            } else {
                                if (b3 < 0x80) { i += 2; } else { i += 3; }
                                if (data.fatal) return webidlThrowTypeError(ctx, "The encoded data was not valid.");
                                appendReplacement(alloc, &out);
                            }
                        }
                    } else {
                        if (b2 < 0x80) { i += 1; } else { i += 2; }
                        if (data.fatal) return webidlThrowTypeError(ctx, "The encoded data was not valid.");
                        appendReplacement(alloc, &out);
                    }
                }
            } else if (b1 >= 0xA1 && b1 <= 0xFE) {
                if (i + 1 >= buf.len) {
                    if (stream) { data.pending[0] = b1; data.pending_len = 1; break; }
                    if (data.fatal) return webidlThrowTypeError(ctx, "The encoded data was not valid.");
                    appendReplacement(alloc, &out);
                    i += 1;
                } else {
                    const b2 = buf[i + 1];
                    let cp_v: u32 = 0;
                    if (b2 >= 0xA1 && b2 <= 0xFE) {
                        const ptr_v: usize = @as(usize, b1 - 0xA1) * 94 + @as(usize, b2 - 0xA1);
                        cp_v = cjkJis0208Decode(ptr_v);
                    }
                    if (cp_v != 0) {
                        appendUtf8Cp(alloc, &out, cp_v);
                        i += 2;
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
        if (!stream) {
            data.bom_seen = false;
            data.pending_len = 0;
        }
        return jsNewString(ctx, out.items);
    }

    if (data.kind == DecoderKind.Gbk || data.kind == DecoderKind.Gb18030) {
        // Per WHATWG Encoding Standard, gbk decoder IS the gb18030 decoder.
        let i: usize = 0;
        while (i < buf.len) {
            const b1 = buf[i];
            if (b1 < 0x80) {
                out.appendByte(b1) catch {};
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
                    if (b2 >= 0x30 && b2 <= 0x39) {
                        if (i + 2 >= buf.len) {
                            if (stream) {
                                const rem = buf.len - i;
                                @memcpy(data.pending[0..rem], buf[i..]);
                                data.pending_len = @as(u8, @intCast(rem));
                                break;
                            }
                            if (data.fatal) return webidlThrowTypeError(ctx, "The encoded data was not valid.");
                            appendReplacement(alloc, &out);
                            i = buf.len;
                            break;
                        }
                        const b3 = buf[i + 2];
                        if (b3 < 0x81 || b3 > 0xFE) {
                            if (data.fatal) return webidlThrowTypeError(ctx, "The encoded data was not valid.");
                            appendReplacement(alloc, &out);
                            i += 1;
                            continue;
                        }
                        if (i + 3 >= buf.len) {
                            if (stream) {
                                const rem = buf.len - i;
                                @memcpy(data.pending[0..rem], buf[i..]);
                                data.pending_len = @as(u8, @intCast(rem));
                                break;
                            }
                            if (data.fatal) return webidlThrowTypeError(ctx, "The encoded data was not valid.");
                            appendReplacement(alloc, &out);
                            i = buf.len;
                            break;
                        }
                        const b4 = buf[i + 3];
                        if (b4 < 0x30 || b4 > 0x39) {
                            if (data.fatal) return webidlThrowTypeError(ctx, "The encoded data was not valid.");
                            appendReplacement(alloc, &out);
                            i += 1;
                            continue;
                        }
                        const ptr_v: u32 = (((@as(u32, b1) - 0x81) * 10 + (@as(u32, b2) - 0x30)) * 126 + (@as(u32, b3) - 0x81)) * 10 + (@as(u32, b4) - 0x30);
                        if (cp4 := gb18030RangesDecode(ptr_v)) {
                            appendUtf8Cp(alloc, &out, cp4);
                            i += 4;
                        } else {
                            if (data.fatal) return webidlThrowTypeError(ctx, "The encoded data was not valid.");
                            appendReplacement(alloc, &out);
                            i += 4;
                        }
                    } else if ((b2 >= 0x40 && b2 <= 0x7E) || (b2 >= 0x80 && b2 <= 0xFE)) {
                        const key: u16 = (@as(u16, b1) << 8) | @as(u16, b2);
                        let mapped: u32 = 0;
                        for (p of GBK_MAP) {
                            if (p.key == key) { mapped = @as(u32, p.cp); break; }
                        }
                        if (mapped != 0) {
                            appendUtf8Cp(alloc, &out, mapped);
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
        if (!stream) {
            data.bom_seen = false;
            data.pending_len = 0;
        }
        return jsNewString(ctx, out.items);
    }

    if (data.kind == DecoderKind.EucKr) {
        let i: usize = 0;
        while (i < buf.len) {
            const b1 = buf[i];
            if (b1 < 0x80) {
                out.appendByte(b1) catch {};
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
                        const cp: u32 = cjkEucKrDecode(idx);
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

    if (data.kind == DecoderKind.Big5) {
        let i: usize = 0;
        while (i < buf.len) {
            const b1 = buf[i];
            if (b1 < 0x80) {
                out.appendByte(b1) catch {};
                i += 1;
            } else if (b1 >= 0x81 && b1 <= 0xFE) {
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
                    let handled = false;
                    if ((b2 >= 0x40 && b2 <= 0x7E) || (b2 >= 0xA1 && b2 <= 0xFE)) {
                        const offset: usize = if (b2 < 0x7F) 0x40 else 0x62;
                        const ptr_v: usize = @as(usize, b1 - 0x81) * 157 + (@as(usize, b2) - offset);
                        if (ptr_v == 1133) {
                            appendUtf8Cp(alloc, &out, 0x00CA);
                            appendUtf8Cp(alloc, &out, 0x0304);
                            handled = true;
                        } else if (ptr_v == 1135) {
                            appendUtf8Cp(alloc, &out, 0x00CA);
                            appendUtf8Cp(alloc, &out, 0x030C);
                            handled = true;
                        } else if (ptr_v == 1164) {
                            appendUtf8Cp(alloc, &out, 0x00EA);
                            appendUtf8Cp(alloc, &out, 0x0304);
                            handled = true;
                        } else if (ptr_v == 1166) {
                            appendUtf8Cp(alloc, &out, 0x00EA);
                            appendUtf8Cp(alloc, &out, 0x030C);
                            handled = true;
                        } else {
                            const cp_v = cjkBig5Decode(ptr_v);
                            if (cp_v != 0) {
                                appendUtf8Cp(alloc, &out, cp_v);
                                handled = true;
                            }
                        }
                    }
                    if (handled) {
                        i += 2;
                    } else {
                        if (b2 < 0x80) { i += 1; } else { i += 2; }
                        if (data.fatal) {
                            data.pending_len = 0;
                            data.bom_seen = false;
                            return webidlThrowTypeError(ctx, "The encoded data was not valid.");
                        }
                        appendReplacement(alloc, &out);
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
        if (!stream) {
            data.bom_seen = false;
            data.pending_len = 0;
        }
        return jsNewString(ctx, out.items);
    }

    for (b of buf) {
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
    // QuickJS opaque TextEncoderData owned by JS GC finalizer.
    let data = unsafe { std.heap.c_allocator.create(TextEncoderData) } catch {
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
    if (len == 0) {
        let empty: [0]u8 = [];
        return unsafe { JS_NewUint8ArrayCopy(ctx, @ptrCast(&empty), 0) };
    }
    const s = unsafe { ptr.?[0..len] };
    const alloc = std.heap.c_allocator;
    let out_vec = OwnedBytes.init(alloc);
    out_vec.reserve(len) catch return jsException();
    let out = out_vec.buf[0..len];
    let pos: usize = 0;
    while (pos < len) {
        const b = s[pos];
        let seq_len: usize = 1;
        if (b < 0x80) seq_len = 1
        else if (b < 0xE0) seq_len = 2
        else if (b < 0xF0) seq_len = 3
        else seq_len = 4;
        if (pos + seq_len > len) seq_len = len - pos;
        if (seq_len == 3 && b == 0xED && s[pos + 1] >= 0xA0 && s[pos + 1] <= 0xBF && s[pos + 2] >= 0x80 && s[pos + 2] <= 0xBF) {
            out[pos] = 0xEF;
            out[pos + 1] = 0xBF;
            out[pos + 2] = 0xBD;
        } else {
            @memcpy(out[pos .. pos + seq_len], s[pos .. pos + seq_len]);
        }
        pos += seq_len;
    }
    return unsafe { JS_NewUint8ArrayCopy(ctx, @ptrCast(out.ptr), len) };
}

@c fn qjs_textencoder_encode_into(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = webidlCheckBrand(ctx, this_val, g_textencoder_class_id) ?? return jsException();
    if (argc < 2) {
        return webidlThrowTypeError(ctx, "Failed to execute 'encodeInto' on 'TextEncoder': 2 arguments required.");
    }
    const dst_arg = unsafe { argv[1] };
    if (JS_GetTypedArrayType(dst_arg) != 2) {
        return webidlThrowTypeError(ctx, "Failed to execute 'encodeInto' on 'TextEncoder': parameter 2 is not of type 'Uint8Array'.");
    }
    let dst_len: usize = 0;
    const dst_ptr = JS_GetUint8Array(ctx, &dst_len, dst_arg);
    let empty_dst: [0]u8 = [];
    let dst: []u8 = empty_dst[0..0];
    if (dst_ptr != null) {
        dst = unsafe { dst_ptr.?[0..dst_len] };
    } else {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
    }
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
        if (seq_len == 3 && b == 0xED && src[i + 1] >= 0xA0 && src[i + 1] <= 0xBF && src[i + 2] >= 0x80 && src[i + 2] <= 0xBF) {
            dst[written] = 0xEF;
            dst[written + 1] = 0xBF;
            dst[written + 2] = 0xBD;
        } else {
            @memcpy(dst[written .. written + seq_len], src[i .. i + seq_len]);
        }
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
        // QuickJS opaque QueuingStrategyData freed by GC finalizer.
        unsafe { std.heap.c_allocator.destroy(@as(*QueuingStrategyData, @ptrCast(ptr))); }
        return;
    }
    if (ptr := JS_GetOpaque(val, g_bytelength_qs_class_id)) {
        unsafe { std.heap.c_allocator.destroy(@as(*QueuingStrategyData, @ptrCast(ptr))); }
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
    if (jsIsException(hwm_v)) return hwm_v;
    defer JS_FreeValue(ctx, hwm_v);
    if (jsIsUndefined(hwm_v)) {
        return webidlThrowTypeError(ctx, "QueuingStrategy requires an options object with highWaterMark");
    }
    let hwm: f64 = 0.0;
    if (JS_ToFloat64(ctx, &hwm, hwm_v) < 0) return jsException();
    * = name;

    const alloc = std.heap.c_allocator;
    // QuickJS opaque QueuingStrategyData owned by JS GC finalizer.
    let data = unsafe { alloc.create(QueuingStrategyData) } catch return jsException();
    data.* = QueuingStrategyData { hwm: hwm };
    let proto = unsafe { JS_GetPropertyStr(ctx, new_target, "prototype") };
    if (jsIsException(proto)) {
        unsafe { alloc.destroy(data); }
        return proto;
    }
    if (proto.tag != JS_TAG_OBJECT) {
        JS_FreeValue(ctx, proto);
        proto = JS_GetClassProto(ctx, cid);
    }
    const obj = JS_NewObjectProtoClass(ctx, proto, cid);
    JS_FreeValue(ctx, proto);
    if (jsIsException(obj)) {
        unsafe { alloc.destroy(data); }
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

@c fn qjs_count_qs_get_size(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = argc; * = argv; * = magic;
    if (webidlCheckBrand(ctx, this_val, g_count_qs_class_id) == null) return jsException();
    return JS_DupValue(ctx, unsafe { func_data[0] });
}

@c fn qjs_bytelength_qs_get_size(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = argc; * = argv; * = magic;
    if (webidlCheckBrand(ctx, this_val, g_bytelength_qs_class_id) == null) return jsException();
    return JS_DupValue(ctx, unsafe { func_data[0] });
}

// ==================== TextEncoderStream & TextDecoderStream ====================

struct TextEncoderStreamData {
    pending_high_surrogate: u16;
    readable: JSValue;
    writable: JSValue;
}

@c fn qjs_tes_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_textencoderstream_class_id)) {
        const data = unsafe { @as(*TextEncoderStreamData, @ptrCast(ptr)) };
        JS_FreeValueRT(rt, data.readable);
        JS_FreeValueRT(rt, data.writable);
        // QuickJS opaque TextEncoderStreamData freed by GC finalizer.
        unsafe { std.heap.c_allocator.destroy(data); }
    }
}

@c fn qjs_tes_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_textencoderstream_class_id)) {
        const data = unsafe { @as(*TextEncoderStreamData, @ptrCast(ptr)) };
        JS_MarkValue(rt, data.readable, mark_func);
        JS_MarkValue(rt, data.writable, mark_func);
    }
}

fn applyTesRealmU8Proto(ctx: *JSContext, tes_obj: JSValue, u8arr: JSValue) {
    if (jsIsException(u8arr)) return;
    const proto = unsafe { JS_GetPropertyStr(ctx, tes_obj, "__capsurf_realm_u8_proto") };
    if (proto.tag == JS_TAG_OBJECT) {
        * = JS_SetPrototype(ctx, u8arr, proto);
    }
    JS_FreeValue(ctx, proto);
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
    let out_vec = OwnedBytes.init(alloc);
    out_vec.reserve(len + 6) catch return jsException();
    let out = out_vec.buf[0 .. len + 6];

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
        applyTesRealmU8Proto(ctx, unsafe { func_data[0] }, u8arr);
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
        applyTesRealmU8Proto(ctx, unsafe { func_data[0] }, u8arr);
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
    * = argc; * = argv;
    const alloc = std.heap.c_allocator;
    // QuickJS opaque TextEncoderStreamData owned by JS GC finalizer.
    let data = unsafe { alloc.create(TextEncoderStreamData) } catch return jsException();
    data.* = TextEncoderStreamData {
        pending_high_surrogate: 0,
        readable: jsUndefined(),
        writable: jsUndefined(),
    };
    const obj = JS_NewObjectClass(ctx, g_textencoderstream_class_id);
    if (jsIsException(obj)) {
        unsafe { alloc.destroy(data); }
        return obj;
    }
    const nt_proto = JS_GetPropertyStr(ctx, new_target, "prototype");
    if (!jsIsUndefined(nt_proto) && !jsIsException(nt_proto)) {
        * = JS_SetPrototype(ctx, obj, nt_proto);
    }
    JS_FreeValue(ctx, nt_proto);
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
    data.readable = unsafe { JS_GetPropertyStr(ctx, ts, "readable") };
    data.writable = unsafe { JS_GetPropertyStr(ctx, ts, "writable") };
    JS_FreeValue(ctx, ts);
    return obj;
}

@c fn qjs_tes_get_encoding(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_textencoderstream_class_id);
    if (ptr == null) return jsException();
    return jsNewString(ctx, "utf-8");
}

@c fn qjs_tes_get_readable(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_textencoderstream_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*TextEncoderStreamData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, data.readable);
}

@c fn qjs_tes_get_writable(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_textencoderstream_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*TextEncoderStreamData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, data.writable);
}

// TextDecoderStream
struct TextDecoderStreamData {
    decoder_val: JSValue;
    readable: JSValue;
    writable: JSValue;
    encoding_norm: []u8;
    fatal: bool;
    ignore_bom: bool;
}

@c fn qjs_tds_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_textdecoderstream_class_id)) {
        const data = unsafe { @as(*TextDecoderStreamData, @ptrCast(ptr)) };
        JS_FreeValueRT(rt, data.decoder_val);
        JS_FreeValueRT(rt, data.readable);
        JS_FreeValueRT(rt, data.writable);
        // QuickJS opaque TextDecoderStreamData freed by GC finalizer.
        unsafe {
            if (data.encoding_norm.len > 0) std.heap.c_allocator.free(data.encoding_norm);
            std.heap.c_allocator.destroy(data);
        }
    }
}

@c fn qjs_tds_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_textdecoderstream_class_id)) {
        const data = unsafe { @as(*TextDecoderStreamData, @ptrCast(ptr)) };
        JS_MarkValue(rt, data.decoder_val, mark_func);
        JS_MarkValue(rt, data.readable, mark_func);
        JS_MarkValue(rt, data.writable, mark_func);
    }
}

@c fn qjs_tds_transform(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = magic;
    if (argc < 2) return jsUndefined();
    const ptr = JS_GetOpaque(unsafe { func_data[0] }, g_textdecoderstream_class_id);
    if (ptr == null) return jsUndefined();
    const data = unsafe { @as(*TextDecoderStreamData, @ptrCast(ptr.?)) };
    const chunk = unsafe { argv[0] };

    // Validate AllowSharedBufferSource (including detached ArrayBuffer / SharedArrayBuffer / TypedArray / DataView)
    let is_buf = false;
    if (chunk.tag == JS_TAG_OBJECT) {
        if (JS_IsArrayBuffer(chunk) || JS_GetTypedArrayType(chunk) >= 0 || JS_IsDataView(chunk)) {
            is_buf = true;
        } else {
            let sab_len: usize = 0;
            if (JS_GetArrayBuffer(ctx, &sab_len, chunk) != null) {
                is_buf = true;
            } else {
                const exc = JS_GetException(ctx);
                JS_FreeValue(ctx, exc);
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
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'TextDecoderStream': Please use the 'new' operator.");
    }

    const decoder_val = textDecoderCreateCore(ctx, jsUndefined(), argc, argv);
    if (jsIsException(decoder_val)) return decoder_val;

    const enc_v = qjs_textdecoder_get_encoding(ctx, decoder_val, 0, argv);
    let e_len: usize = 0;
    const e_ptr = JS_ToCStringLen2(ctx, &e_len, enc_v, 0);
    let enc_norm: []u8 = [];
    if (e_ptr != null) {
        const norm = normalizeTdsEncoding(unsafe { e_ptr.?[0..e_len] });
        // QuickJS opaque TextDecoderStreamData owned by JS GC finalizer.
        enc_norm = unsafe { std.heap.c_allocator.alloc(u8, norm.len) } catch {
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
    let data = unsafe { alloc.create(TextDecoderStreamData) } catch {
        unsafe { if (enc_norm.len > 0) alloc.free(enc_norm); }
        JS_FreeValue(ctx, decoder_val);
        return jsException();
    };
    data.* = TextDecoderStreamData {
        decoder_val: decoder_val,
        readable: jsUndefined(),
        writable: jsUndefined(),
        encoding_norm: enc_norm,
        fatal: fatal_b,
        ignore_bom: bom_b,
    };

    const obj = JS_NewObjectClass(ctx, g_textdecoderstream_class_id);
    if (jsIsException(obj)) {
        JS_FreeValue(ctx, decoder_val);
        unsafe {
            if (enc_norm.len > 0) alloc.free(enc_norm);
            alloc.destroy(data);
        }
        return obj;
    }
    const nt_proto = JS_GetPropertyStr(ctx, new_target, "prototype");
    if (!jsIsUndefined(nt_proto) && !jsIsException(nt_proto)) {
        * = JS_SetPrototype(ctx, obj, nt_proto);
    }
    JS_FreeValue(ctx, nt_proto);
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
    data.readable = unsafe { JS_GetPropertyStr(ctx, ts, "readable") };
    data.writable = unsafe { JS_GetPropertyStr(ctx, ts, "writable") };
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

@c fn qjs_tds_get_readable(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_textdecoderstream_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*TextDecoderStreamData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, data.readable);
}

@c fn qjs_tds_get_writable(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_textdecoderstream_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*TextDecoderStreamData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, data.writable);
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
    {
        const cqs_size_fn = unsafe { JS_NewCFunction2(ctx, qjs_count_qs_size, "size", 0, 0, 0) };
        let cqs_size_data: [1]JSValue = [cqs_size_fn];
        const cqs_size_getter = unsafe { JS_NewCFunctionData2(ctx, qjs_count_qs_get_size, "size", 0, 0, 1, @ptrCast(&cqs_size_data[0])) };
        JS_FreeValue(ctx, cqs_size_fn);
        const cqs_size_atom = unsafe { JS_NewAtom(ctx, "size") };
        * = JS_DefinePropertyGetSet(ctx, cqs_proto, cqs_size_atom, cqs_size_getter, jsUndefined(), JS_PROP_C_W_E);
        JS_FreeAtom(ctx, cqs_size_atom);
    }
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
    {
        const bqs_size_fn = unsafe { JS_NewCFunction2(ctx, qjs_bytelength_qs_size, "size", 1, 0, 0) };
        let bqs_size_data: [1]JSValue = [bqs_size_fn];
        const bqs_size_getter = unsafe { JS_NewCFunctionData2(ctx, qjs_bytelength_qs_get_size, "size", 0, 0, 1, @ptrCast(&bqs_size_data[0])) };
        JS_FreeValue(ctx, bqs_size_fn);
        const bqs_size_atom = unsafe { JS_NewAtom(ctx, "size") };
        * = JS_DefinePropertyGetSet(ctx, bqs_proto, bqs_size_atom, bqs_size_getter, jsUndefined(), JS_PROP_C_W_E);
        JS_FreeAtom(ctx, bqs_size_atom);
    }
    webidlDefineToStringTag(ctx, bqs_proto, "ByteLengthQueuingStrategy");
    JS_SetClassProto(ctx, g_bytelength_qs_class_id, JS_DupValue(ctx, bqs_proto));
    const bqs_ctor = unsafe { JS_NewCFunction2(ctx, qjs_bytelength_qs_ctor, "ByteLengthQueuingStrategy", 1, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, bqs_ctor, bqs_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "ByteLengthQueuingStrategy", bqs_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, bqs_proto);

    if (g_textencoderstream_class_id == 0) * = JS_NewClassID(rt, &g_textencoderstream_class_id);
    let tes_def = JSClassDef{ class_name: "TextEncoderStream", finalizer: qjs_tes_finalizer, gc_mark: qjs_tes_gc_mark, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_textencoderstream_class_id, &tes_def);
    webidlRegisterDescriptor(g_textencoderstream_class_id, 0, "TextEncoderStream");
    const tes_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, tes_proto, "encoding", qjs_tes_get_encoding, null);
    webidlDefineGetterSetter(ctx, tes_proto, "readable", qjs_tes_get_readable, null);
    webidlDefineGetterSetter(ctx, tes_proto, "writable", qjs_tes_get_writable, null);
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
    webidlDefineGetterSetter(ctx, tds_proto, "readable", qjs_tds_get_readable, null);
    webidlDefineGetterSetter(ctx, tds_proto, "writable", qjs_tds_get_writable, null);
    webidlDefineToStringTag(ctx, tds_proto, "TextDecoderStream");
    JS_SetClassProto(ctx, g_textdecoderstream_class_id, JS_DupValue(ctx, tds_proto));
    const tds_ctor = unsafe { JS_NewCFunction2(ctx, qjs_tds_ctor, "TextDecoderStream", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, tds_ctor, tds_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "TextDecoderStream", tds_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, tds_proto);
}
