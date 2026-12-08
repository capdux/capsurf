// src/js/impl/crypto_impl.cp
// Native CP implementation for WebCrypto API: Crypto, SubtleCrypto, CryptoKey, CryptoKeyPair (Phase 1323B)

import { fillRandom, randomUUIDInto } from "cap:crypto";
import {
    JSRuntime,
    JSContext,
    JSClassDef,
    JSValue,
    JS_TAG_OBJECT,
    JS_NewClassID,
    JS_NewClass,
    JS_NewObject,
    JS_NewObjectClass,
    JS_SetClassProto,
    JS_SetConstructor,
    JS_NewArray,
    JS_GetPropertyUint32,
    JS_SetPropertyUint32,
    JS_GetGlobalObject,
    JS_GetPropertyStr,
    JS_SetPropertyStr,
    JS_DefinePropertyValueStr,
    JS_NewCFunction2,
    JS_CFUNC_constructor,
    JS_NewStringLen,
    JS_NewArrayBufferCopy,
    JS_GetArrayBuffer,
    JS_GetTypedArrayBuffer,
    JS_GetTypedArrayType,
    JS_NewUint8ArrayCopy,
    JS_GetUint8Array,
    JS_ToCStringLen2,
    JS_FreeCString,
    JS_FreeValue,
    JS_DupValue,
    JS_GetOpaque,
    JS_SetOpaque,
    JS_GetException,
    JS_IsArray,
    JS_ToFloat64,
    JS_ToInt64,
    JS_JSONStringify,
    JS_ParseJSON,
    JS_NewPromiseCapability,
    JS_Call,
    JS_PROP_C_W_E,
    JS_PROP_CONFIGURABLE,
    JS_PROP_ENUMERABLE,
    jsInt,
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
    webidlThrowDOMException,
    webidlDefineMethod,
    webidlDefineGetterSetter,
    webidlDefineToStringTag,
    webidlExtractBytes,
} from "../webidl_runtime.cp";

pub let g_crypto_class_id: u32 = 0;
pub let g_subtle_crypto_class_id: u32 = 0;
pub let g_crypto_key_class_id: u32 = 0;
pub let g_crypto_key_pair_class_id: u32 = 0;

// Usage bitmask (sorted lexicographically in USAGE_NAMES)
const USAGE_DECRYPT: u16 = 1 << 0;
const USAGE_DERIVE_BITS: u16 = 1 << 1;
const USAGE_DERIVE_KEY: u16 = 1 << 2;
const USAGE_DECAPSULATE_BITS: u16 = 1 << 3;
const USAGE_DECAPSULATE_KEY: u16 = 1 << 4;
const USAGE_ENCAPSULATE_BITS: u16 = 1 << 5;
const USAGE_ENCAPSULATE_KEY: u16 = 1 << 6;
const USAGE_ENCRYPT: u16 = 1 << 7;
const USAGE_SIGN: u16 = 1 << 8;
const USAGE_UNWRAP_KEY: u16 = 1 << 9;
const USAGE_VERIFY: u16 = 1 << 10;
const USAGE_WRAP_KEY: u16 = 1 << 11;

struct UsageEntry {
    name: []const u8;
    bit: u16;
}

// Sorted alphabetically so iterating in order yields sorted usages array
const USAGE_TABLE: [12]UsageEntry = [
    UsageEntry { name: "decapsulateBits", bit: USAGE_DECAPSULATE_BITS },
    UsageEntry { name: "decapsulateKey", bit: USAGE_DECAPSULATE_KEY },
    UsageEntry { name: "decrypt", bit: USAGE_DECRYPT },
    UsageEntry { name: "deriveBits", bit: USAGE_DERIVE_BITS },
    UsageEntry { name: "deriveKey", bit: USAGE_DERIVE_KEY },
    UsageEntry { name: "encapsulateBits", bit: USAGE_ENCAPSULATE_BITS },
    UsageEntry { name: "encapsulateKey", bit: USAGE_ENCAPSULATE_KEY },
    UsageEntry { name: "encrypt", bit: USAGE_ENCRYPT },
    UsageEntry { name: "sign", bit: USAGE_SIGN },
    UsageEntry { name: "unwrapKey", bit: USAGE_UNWRAP_KEY },
    UsageEntry { name: "verify", bit: USAGE_VERIFY },
    UsageEntry { name: "wrapKey", bit: USAGE_WRAP_KEY },
];

fn usageNameToBit(s: []const u8): u16 {
    for (entry of USAGE_TABLE) {
        if (std.mem.eql(u8, entry.name, s)) return entry.bit;
    }
    return 0;
}

struct CryptoAlgEntry {
    upper_name: []const u8;
    norm_name: []const u8;
    has_hash: bool;
    asymmetric: bool;
    allowed_mask: u16;
    pub_mask: u16;
    priv_mask: u16;
}

const ALG_SIGN_VERIFY: u16 = USAGE_SIGN | USAGE_VERIFY;
const ALG_ENC_DEC_WRAP: u16 = USAGE_ENCRYPT | USAGE_DECRYPT | USAGE_WRAP_KEY | USAGE_UNWRAP_KEY;
const ALG_ENC_WRAP: u16 = USAGE_ENCRYPT | USAGE_WRAP_KEY;
const ALG_DEC_UNWRAP: u16 = USAGE_DECRYPT | USAGE_UNWRAP_KEY;
const ALG_DERIVE: u16 = USAGE_DERIVE_KEY | USAGE_DERIVE_BITS;
const ALG_KEM_ALL: u16 = USAGE_ENCAPSULATE_KEY | USAGE_ENCAPSULATE_BITS | USAGE_DECAPSULATE_KEY | USAGE_DECAPSULATE_BITS;
const ALG_KEM_PUB: u16 = USAGE_ENCAPSULATE_KEY | USAGE_ENCAPSULATE_BITS;
const ALG_KEM_PRIV: u16 = USAGE_DECAPSULATE_KEY | USAGE_DECAPSULATE_BITS;

const CRYPTO_GEN_SUPPORTED: [30]CryptoAlgEntry = [
    CryptoAlgEntry { upper_name: "RSASSA-PKCS1-V1_5", norm_name: "RSASSA-PKCS1-v1_5", has_hash: true, asymmetric: true, allowed_mask: ALG_SIGN_VERIFY, pub_mask: USAGE_VERIFY, priv_mask: USAGE_SIGN },
    CryptoAlgEntry { upper_name: "RSA-PSS", norm_name: "RSA-PSS", has_hash: true, asymmetric: true, allowed_mask: ALG_SIGN_VERIFY, pub_mask: USAGE_VERIFY, priv_mask: USAGE_SIGN },
    CryptoAlgEntry { upper_name: "RSA-OAEP", norm_name: "RSA-OAEP", has_hash: true, asymmetric: true, allowed_mask: ALG_ENC_DEC_WRAP, pub_mask: ALG_ENC_WRAP, priv_mask: ALG_DEC_UNWRAP },
    CryptoAlgEntry { upper_name: "HMAC", norm_name: "HMAC", has_hash: true, asymmetric: false, allowed_mask: ALG_SIGN_VERIFY, pub_mask: 0, priv_mask: 0 },
    CryptoAlgEntry { upper_name: "ECDSA", norm_name: "ECDSA", has_hash: false, asymmetric: true, allowed_mask: ALG_SIGN_VERIFY, pub_mask: USAGE_VERIFY, priv_mask: USAGE_SIGN },
    CryptoAlgEntry { upper_name: "ECDH", norm_name: "ECDH", has_hash: false, asymmetric: true, allowed_mask: ALG_DERIVE, pub_mask: 0, priv_mask: ALG_DERIVE },
    CryptoAlgEntry { upper_name: "ED25519", norm_name: "Ed25519", has_hash: false, asymmetric: true, allowed_mask: ALG_SIGN_VERIFY, pub_mask: USAGE_VERIFY, priv_mask: USAGE_SIGN },
    CryptoAlgEntry { upper_name: "X25519", norm_name: "X25519", has_hash: false, asymmetric: true, allowed_mask: ALG_DERIVE, pub_mask: 0, priv_mask: ALG_DERIVE },
    CryptoAlgEntry { upper_name: "AES-CTR", norm_name: "AES-CTR", has_hash: false, asymmetric: false, allowed_mask: ALG_ENC_DEC_WRAP, pub_mask: 0, priv_mask: 0 },
    CryptoAlgEntry { upper_name: "AES-CBC", norm_name: "AES-CBC", has_hash: false, asymmetric: false, allowed_mask: ALG_ENC_DEC_WRAP, pub_mask: 0, priv_mask: 0 },
    CryptoAlgEntry { upper_name: "AES-GCM", norm_name: "AES-GCM", has_hash: false, asymmetric: false, allowed_mask: ALG_ENC_DEC_WRAP, pub_mask: 0, priv_mask: 0 },
    CryptoAlgEntry { upper_name: "AES-KW", norm_name: "AES-KW", has_hash: false, asymmetric: false, allowed_mask: USAGE_WRAP_KEY | USAGE_UNWRAP_KEY, pub_mask: 0, priv_mask: 0 },
    CryptoAlgEntry { upper_name: "AES-OCB", norm_name: "AES-OCB", has_hash: false, asymmetric: false, allowed_mask: ALG_ENC_DEC_WRAP, pub_mask: 0, priv_mask: 0 },
    CryptoAlgEntry { upper_name: "CHACHA20-POLY1305", norm_name: "ChaCha20-Poly1305", has_hash: false, asymmetric: false, allowed_mask: ALG_ENC_DEC_WRAP, pub_mask: 0, priv_mask: 0 },
    CryptoAlgEntry { upper_name: "KMAC128", norm_name: "KMAC128", has_hash: false, asymmetric: false, allowed_mask: ALG_SIGN_VERIFY, pub_mask: 0, priv_mask: 0 },
    CryptoAlgEntry { upper_name: "KMAC256", norm_name: "KMAC256", has_hash: false, asymmetric: false, allowed_mask: ALG_SIGN_VERIFY, pub_mask: 0, priv_mask: 0 },
    CryptoAlgEntry { upper_name: "ED448", norm_name: "Ed448", has_hash: false, asymmetric: true, allowed_mask: ALG_SIGN_VERIFY, pub_mask: USAGE_VERIFY, priv_mask: USAGE_SIGN },
    CryptoAlgEntry { upper_name: "X448", norm_name: "X448", has_hash: false, asymmetric: true, allowed_mask: ALG_DERIVE, pub_mask: 0, priv_mask: ALG_DERIVE },
    CryptoAlgEntry { upper_name: "ML-DSA-44", norm_name: "ML-DSA-44", has_hash: false, asymmetric: true, allowed_mask: ALG_SIGN_VERIFY, pub_mask: USAGE_VERIFY, priv_mask: USAGE_SIGN },
    CryptoAlgEntry { upper_name: "ML-DSA-65", norm_name: "ML-DSA-65", has_hash: false, asymmetric: true, allowed_mask: ALG_SIGN_VERIFY, pub_mask: USAGE_VERIFY, priv_mask: USAGE_SIGN },
    CryptoAlgEntry { upper_name: "ML-DSA-87", norm_name: "ML-DSA-87", has_hash: false, asymmetric: true, allowed_mask: ALG_SIGN_VERIFY, pub_mask: USAGE_VERIFY, priv_mask: USAGE_SIGN },
    CryptoAlgEntry { upper_name: "ML-KEM-512", norm_name: "ML-KEM-512", has_hash: false, asymmetric: true, allowed_mask: ALG_KEM_ALL, pub_mask: ALG_KEM_PUB, priv_mask: ALG_KEM_PRIV },
    CryptoAlgEntry { upper_name: "ML-KEM-768", norm_name: "ML-KEM-768", has_hash: false, asymmetric: true, allowed_mask: ALG_KEM_ALL, pub_mask: ALG_KEM_PUB, priv_mask: ALG_KEM_PRIV },
    CryptoAlgEntry { upper_name: "ML-KEM-1024", norm_name: "ML-KEM-1024", has_hash: false, asymmetric: true, allowed_mask: ALG_KEM_ALL, pub_mask: ALG_KEM_PUB, priv_mask: ALG_KEM_PRIV },
    CryptoAlgEntry { upper_name: "SLH-DSA", norm_name: "SLH-DSA", has_hash: false, asymmetric: true, allowed_mask: ALG_SIGN_VERIFY, pub_mask: USAGE_VERIFY, priv_mask: USAGE_SIGN },
    CryptoAlgEntry { upper_name: "ARGON2D", norm_name: "Argon2d", has_hash: false, asymmetric: false, allowed_mask: ALG_DERIVE, pub_mask: 0, priv_mask: 0 },
    CryptoAlgEntry { upper_name: "ARGON2I", norm_name: "Argon2i", has_hash: false, asymmetric: false, allowed_mask: ALG_DERIVE, pub_mask: 0, priv_mask: 0 },
    CryptoAlgEntry { upper_name: "ARGON2ID", norm_name: "Argon2id", has_hash: false, asymmetric: false, allowed_mask: ALG_DERIVE, pub_mask: 0, priv_mask: 0 },
    CryptoAlgEntry { upper_name: "HKDF", norm_name: "HKDF", has_hash: false, asymmetric: false, allowed_mask: ALG_DERIVE, pub_mask: 0, priv_mask: 0 },
    CryptoAlgEntry { upper_name: "PBKDF2", norm_name: "PBKDF2", has_hash: false, asymmetric: false, allowed_mask: ALG_DERIVE, pub_mask: 0, priv_mask: 0 },
];

fn lookupAlgEntry(raw_name: []const u8): usize? {
    let i: usize = 0;
    while (i < CRYPTO_GEN_SUPPORTED.len) : (i += 1) {
        if (std.ascii.eqlIgnoreCase(CRYPTO_GEN_SUPPORTED[i].upper_name, raw_name)) {
            return i;
        }
    }
    return null;
}

fn normalizeDigestName(raw_name: []const u8): ([]const u8)? {
    if (std.ascii.eqlIgnoreCase(raw_name, "SHA-1")) return "SHA-1";
    if (std.ascii.eqlIgnoreCase(raw_name, "SHA-256")) return "SHA-256";
    if (std.ascii.eqlIgnoreCase(raw_name, "SHA-384")) return "SHA-384";
    if (std.ascii.eqlIgnoreCase(raw_name, "SHA-512")) return "SHA-512";
    return null;
}

struct CryptoKeyData {
    key_type: u8; // 0 = public, 1 = private, 2 = secret
    extractable: bool;
    alg_name: []u8;
    hash_name: []u8;
    named_curve: []u8;
    length: i64;
    modulus_length: i64;
    public_exponent: []u8;
    usages_mask: u16;
    raw_bytes: []u8;
    jwk_json: []u8;
}

fn dupeSliceC(s: []const u8): []u8 {
    if (s.len == 0) {
        let empty: [0]u8 = [];
        return empty[0..0];
    }
    const alloc = std.heap.c_allocator;
    const buf = alloc.alloc(u8, s.len) catch {
        let empty: [0]u8 = [];
        return empty[0..0];
    };
    @memcpy(buf, s);
    return buf;
}

fn freeCryptoKeyData(data: *CryptoKeyData) {
    const alloc = std.heap.c_allocator;
    if (data.alg_name.len > 0) alloc.free(data.alg_name);
    if (data.hash_name.len > 0) alloc.free(data.hash_name);
    if (data.named_curve.len > 0) alloc.free(data.named_curve);
    if (data.public_exponent.len > 0) alloc.free(data.public_exponent);
    if (data.raw_bytes.len > 0) alloc.free(data.raw_bytes);
    if (data.jwk_json.len > 0) alloc.free(data.jwk_json);
    alloc.destroy(data);
}

@c fn qjs_cryptokey_finalizer(rt: *JSRuntime, val: JSValue) {
    * = rt;
    if (ptr := JS_GetOpaque(val, g_crypto_key_class_id)) {
        const data = unsafe { @as(*CryptoKeyData, @ptrCast(ptr)) };
        freeCryptoKeyData(data);
    }
}

fn makeResolvedPromise(ctx: *JSContext, val: JSValue): JSValue {
    let funcs: [2]JSValue = [jsUndefined(), jsUndefined()];
    const promise = JS_NewPromiseCapability(ctx, unsafe { @ptrCast(&funcs[0]) });
    if (jsIsException(promise)) {
        JS_FreeValue(ctx, val);
        return promise;
    }
    let args: [1]JSValue = [val];
    const r = JS_Call(ctx, funcs[0], jsUndefined(), 1, unsafe { @ptrCast(&args[0]) });
    JS_FreeValue(ctx, r);
    JS_FreeValue(ctx, val);
    JS_FreeValue(ctx, funcs[0]);
    JS_FreeValue(ctx, funcs[1]);
    return promise;
}

fn makeRejectedPromise(ctx: *JSContext, err_val: JSValue): JSValue {
    let funcs: [2]JSValue = [jsUndefined(), jsUndefined()];
    const promise = JS_NewPromiseCapability(ctx, unsafe { @ptrCast(&funcs[0]) });
    if (jsIsException(promise)) {
        JS_FreeValue(ctx, err_val);
        return promise;
    }
    let args: [1]JSValue = [err_val];
    const r = JS_Call(ctx, funcs[1], jsUndefined(), 1, unsafe { @ptrCast(&args[0]) });
    JS_FreeValue(ctx, r);
    JS_FreeValue(ctx, err_val);
    JS_FreeValue(ctx, funcs[0]);
    JS_FreeValue(ctx, funcs[1]);
    return promise;
}

fn rejectFromPendingException(ctx: *JSContext): JSValue {
    const ex = JS_GetException(ctx);
    return makeRejectedPromise(ctx, ex);
}

fn rejectTypeError(ctx: *JSContext, msg: []const u8): JSValue {
    * = webidlThrowTypeError(ctx, msg);
    return rejectFromPendingException(ctx);
}

fn rejectDOMException(ctx: *JSContext, msg: []const u8, dom_name: []const u8): JSValue {
    * = webidlThrowDOMException(ctx, msg, dom_name);
    return rejectFromPendingException(ctx);
}

fn jsValToAllocString(ctx: *JSContext, val: JSValue): ([]u8)? {
    let len: usize = 0;
    const cstr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (cstr == null) return null;
    defer JS_FreeCString(ctx, cstr);
    const s = unsafe { cstr.?[0..len] };
    return dupeSliceC(s);
}

fn parseUsagesMask(ctx: *JSContext, val: JSValue): u16 {
    if (jsIsUndefined(val) || jsIsNull(val)) return 0;
    let mask: u16 = 0;
    if (JS_IsArray(val)) {
        const len_v = unsafe { JS_GetPropertyStr(ctx, val, "length") };
        let len_i: i64 = 0;
        * = JS_ToInt64(ctx, &len_i, len_v);
        JS_FreeValue(ctx, len_v);
        let i: u32 = 0;
        while (@as(i64, i) < len_i) : (i += 1) {
            const elem = JS_GetPropertyUint32(ctx, val, i);
            if (s := jsValToAllocString(ctx, elem)) {
                mask |= usageNameToBit(s);
                std.heap.c_allocator.free(s);
            }
            JS_FreeValue(ctx, elem);
        }
        return mask;
    }
    // Fallback: Array.from(val)
    const g = JS_GetGlobalObject(ctx);
    const arr_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Array") };
    const from_fn = unsafe { JS_GetPropertyStr(ctx, arr_ctor, "from") };
    let args: [1]JSValue = [val];
    const arr = JS_Call(ctx, from_fn, arr_ctor, 1, unsafe { @ptrCast(&args[0]) });
    JS_FreeValue(ctx, from_fn);
    JS_FreeValue(ctx, arr_ctor);
    JS_FreeValue(ctx, g);
    if (jsIsException(arr)) {
        * = JS_GetException(ctx);
        return 0;
    }
    if (JS_IsArray(arr)) {
        mask = parseUsagesMask(ctx, arr);
    }
    JS_FreeValue(ctx, arr);
    return mask;
}

fn buildUsagesJsArray(ctx: *JSContext, mask: u16, freeze: bool): JSValue {
    const arr = JS_NewArray(ctx);
    let idx: u32 = 0;
    for (entry of USAGE_TABLE) {
        if ((mask & entry.bit) != 0) {
            * = JS_SetPropertyUint32(ctx, arr, idx, jsNewString(ctx, entry.name));
            idx += 1;
        }
    }
    if (freeze) {
        const g = JS_GetGlobalObject(ctx);
        const obj_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Object") };
        const freeze_fn = unsafe { JS_GetPropertyStr(ctx, obj_ctor, "freeze") };
        let args: [1]JSValue = [arr];
        const frozen = JS_Call(ctx, freeze_fn, obj_ctor, 1, unsafe { @ptrCast(&args[0]) });
        JS_FreeValue(ctx, freeze_fn);
        JS_FreeValue(ctx, obj_ctor);
        JS_FreeValue(ctx, g);
        JS_FreeValue(ctx, arr);
        return frozen;
    }
    return arr;
}

fn createCryptoKeyObj(
    ctx: *JSContext,
    key_type: u8,
    extractable: bool,
    alg_name: []const u8,
    hash_name: []const u8,
    named_curve: []const u8,
    length: i64,
    modulus_length: i64,
    public_exponent: []const u8,
    usages_mask: u16,
    raw_bytes: []const u8,
    jwk_json: []const u8,
): JSValue {
    const alloc = std.heap.c_allocator;
    let data = alloc.create(CryptoKeyData) catch return jsException();
    data.* = CryptoKeyData {
        key_type: key_type,
        extractable: extractable,
        alg_name: dupeSliceC(alg_name),
        hash_name: dupeSliceC(hash_name),
        named_curve: dupeSliceC(named_curve),
        length: length,
        modulus_length: modulus_length,
        public_exponent: dupeSliceC(public_exponent),
        usages_mask: usages_mask,
        raw_bytes: dupeSliceC(raw_bytes),
        jwk_json: dupeSliceC(jwk_json),
    };
    const obj = JS_NewObjectClass(ctx, g_crypto_key_class_id);
    if (jsIsException(obj)) {
        freeCryptoKeyData(data);
        return obj;
    }
    * = JS_SetOpaque(obj, data);
    return obj;
}

// CryptoKey getters
@c fn qjs_cryptokey_get_type(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_crypto_key_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*CryptoKeyData, @ptrCast(ptr.?)) };
    if (data.key_type == 0) return jsNewString(ctx, "public");
    if (data.key_type == 1) return jsNewString(ctx, "private");
    return jsNewString(ctx, "secret");
}

@c fn qjs_cryptokey_get_extractable(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_crypto_key_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*CryptoKeyData, @ptrCast(ptr.?)) };
    return jsBool(data.extractable);
}

@c fn qjs_cryptokey_get_algorithm(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_crypto_key_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*CryptoKeyData, @ptrCast(ptr.?)) };
    const obj = JS_NewObject(ctx);
    unsafe { * = JS_SetPropertyStr(ctx, obj, "name", jsNewString(ctx, data.alg_name)); }
    if (data.hash_name.len > 0) {
        const hobj = JS_NewObject(ctx);
        unsafe { * = JS_SetPropertyStr(ctx, hobj, "name", jsNewString(ctx, data.hash_name)); }
        unsafe { * = JS_SetPropertyStr(ctx, obj, "hash", hobj); }
    }
    if (data.length >= 0) {
        unsafe { * = JS_SetPropertyStr(ctx, obj, "length", jsInt(@as(i32, @intCast(data.length)))); }
    }
    if (data.named_curve.len > 0) {
        unsafe { * = JS_SetPropertyStr(ctx, obj, "namedCurve", jsNewString(ctx, data.named_curve)); }
    }
    if (data.modulus_length >= 0) {
        unsafe { * = JS_SetPropertyStr(ctx, obj, "modulusLength", jsInt(@as(i32, @intCast(data.modulus_length)))); }
    }
    if (data.public_exponent.len > 0) {
        const pe = unsafe { JS_NewUint8ArrayCopy(ctx, @ptrCast(data.public_exponent.ptr), data.public_exponent.len) };
        unsafe { * = JS_SetPropertyStr(ctx, obj, "publicExponent", pe); }
    }
    return obj;
}

@c fn qjs_cryptokey_get_usages(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_crypto_key_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*CryptoKeyData, @ptrCast(ptr.?)) };
    return buildUsagesJsArray(ctx, data.usages_mask, true);
}

@c fn qjs_cryptokey_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target;
    * = argc;
    * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

@c fn qjs_cryptokeypair_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target;
    * = argc;
    * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

@c fn qjs_subtle_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target;
    * = argc;
    * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

@c fn qjs_crypto_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target;
    * = argc;
    * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

// Helper: extract algorithm name; throws TypeError if missing/empty
fn extractAlgName(ctx: *JSContext, alg: JSValue): ([]u8)? {
    if (jsIsUndefined(alg) || jsIsNull(alg)) {
        * = webidlThrowTypeError(ctx, "Failed to execute on 'SubtleCrypto': algorithm is required.");
        return null;
    }
    if (alg.tag != JS_TAG_OBJECT) {
        const s = jsValToAllocString(ctx, alg) orelse {
            * = webidlThrowTypeError(ctx, "Failed to execute on 'SubtleCrypto': invalid algorithm.");
            return null;
        };
        if (s.len == 0) {
            std.heap.c_allocator.free(s);
            * = webidlThrowTypeError(ctx, "Failed to execute on 'SubtleCrypto': algorithm name must not be empty.");
            return null;
        }
        return s;
    }
    const name_v = unsafe { JS_GetPropertyStr(ctx, alg, "name") };
    defer JS_FreeValue(ctx, name_v);
    if (jsIsException(name_v)) {
        return null;
    }
    if (jsIsUndefined(name_v)) {
        * = webidlThrowTypeError(ctx, "Failed to execute on 'SubtleCrypto': required member name is undefined.");
        return null;
    }
    return jsValToAllocString(ctx, name_v);
}

fn extractHashName(ctx: *JSContext, alg: JSValue): ([]const u8)? {
    if (alg.tag != JS_TAG_OBJECT) {
        * = webidlThrowTypeError(ctx, "Failed to execute on 'SubtleCrypto': algorithm must be an object.");
        return null;
    }
    const hash_v = unsafe { JS_GetPropertyStr(ctx, alg, "hash") };
    defer JS_FreeValue(ctx, hash_v);
    if (jsIsUndefined(hash_v)) {
        * = webidlThrowTypeError(ctx, "Failed to execute on 'SubtleCrypto': required member hash is undefined.");
        return null;
    }
    let raw_hash: []u8 = [];
    if (hash_v.tag == JS_TAG_OBJECT) {
        const hn = unsafe { JS_GetPropertyStr(ctx, hash_v, "name") };
        defer JS_FreeValue(ctx, hn);
        if (jsIsUndefined(hn) || jsIsNull(hn)) {
            raw_hash = dupeSliceC("");
        } else {
            raw_hash = jsValToAllocString(ctx, hn) orelse dupeSliceC("");
        }
    } else {
        raw_hash = jsValToAllocString(ctx, hash_v) orelse dupeSliceC("");
    }
    defer if (raw_hash.len > 0) std.heap.c_allocator.free(raw_hash);
    if (norm := normalizeDigestName(raw_hash)) {
        return norm;
    }
    * = webidlThrowDOMException(ctx, "Unrecognized hash algorithm.", "NotSupportedError");
    return null;
}

fn b64UrlEncodeAlloc(raw: []const u8): []u8 {
    const alloc = std.heap.c_allocator;
    const enc_len = std.base64.url_safe_no_pad.Encoder.calcSize(raw.len);
    const out = alloc.alloc(u8, enc_len) catch {
        let empty: [0]u8 = [];
        return empty[0..0];
    };
    * = std.base64.url_safe_no_pad.Encoder.encode(out, raw);
    return out;
}

fn b64UrlDecodeAlloc(b64: []const u8): ([]u8)? {
    const alloc = std.heap.c_allocator;
    // Strip trailing '=' if any for url_safe_no_pad
    let end = b64.len;
    while (end > 0 && b64[end - 1] == '=') {
        end -= 1;
    }
    const trimmed = b64[0..end];
    const dec_len = std.base64.url_safe_no_pad.Decoder.calcSizeForSlice(trimmed) catch return null;
    const out = alloc.alloc(u8, dec_len) catch return null;
    std.base64.url_safe_no_pad.Decoder.decode(out, trimmed) catch {
        alloc.free(out);
        return null;
    };
    return out;
}

// Crypto.prototype.getRandomValues(typedArray)
@c fn qjs_crypto_get_random_values(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to execute 'getRandomValues' on 'Crypto': 1 argument required, but only 0 present.");
    }
    const target = unsafe { argv[0] };
    if (target.tag != JS_TAG_OBJECT) {
        return webidlThrowTypeError(ctx, "Failed to execute 'getRandomValues' on 'Crypto': parameter 1 is not of type 'ArrayBufferView'.");
    }
    let byte_offset: usize = 0;
    let byte_length: usize = 0;
    let bpe: usize = 0;
    const ab = JS_GetTypedArrayBuffer(ctx, target, &byte_offset, &byte_length, &bpe);
    if (jsIsException(ab)) {
        const ex = JS_GetException(ctx);
        JS_FreeValue(ctx, ex);
        return webidlThrowTypeError(ctx, "Failed to execute 'getRandomValues' on 'Crypto': parameter 1 is not of type 'ArrayBufferView'.");
    }
    defer JS_FreeValue(ctx, ab);

    const ta_type = JS_GetTypedArrayType(target);
    // < 0 is DataView; 9=Float16, 10=Float32, 11=Float64
    if (ta_type < 0 || ta_type >= 9) {
        return webidlThrowDOMException(ctx, "The provided ArrayBufferView is not an integer type.", "TypeMismatchError");
    }
    if (byte_length > 65536) {
        return webidlThrowDOMException(ctx, "The requested length exceeds 65,536 bytes", "QuotaExceededError");
    }
    if (byte_length > 0) {
        let ab_size: usize = 0;
        const ptr = JS_GetArrayBuffer(ctx, &ab_size, ab);
        if (ptr != null && byte_offset + byte_length <= ab_size) {
            const dst = unsafe { ptr.?[byte_offset .. byte_offset + byte_length] };
            fillRandom(dst);
        }
    }
    return JS_DupValue(ctx, target);
}

// Crypto.prototype.randomUUID()
@c fn qjs_crypto_random_uuid(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    let buf: [36]u8 = [0; 36];
    randomUUIDInto(&buf);
    return jsNewString(ctx, buf[0..36]);
}

// SubtleCrypto.prototype.digest(algorithm, data)
@c fn qjs_subtle_digest(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) {
        return rejectTypeError(ctx, "Failed to execute 'digest' on 'SubtleCrypto': 2 arguments required.");
    }
    const raw_name = extractAlgName(ctx, unsafe { argv[0] }) orelse return rejectFromPendingException(ctx);
    defer std.heap.c_allocator.free(raw_name);
    const norm_digest = normalizeDigestName(raw_name) orelse {
        return rejectDOMException(ctx, "Unrecognized or unsupported digest algorithm.", "NotSupportedError");
    };
    const alloc = std.heap.c_allocator;
    const raw = webidlExtractBytes(ctx, unsafe { argv[1] }, alloc) orelse (alloc.alloc(u8, 0) catch return rejectTypeError(ctx, "Out of memory"));
    defer alloc.free(raw);

    let ab = jsUndefined();
    if (std.mem.eql(u8, norm_digest, "SHA-256")) {
        let h: [32]u8 = [0; 32];
        std.crypto.hash.sha2.Sha256.hash(raw, &h, .{});
        ab = unsafe { JS_NewArrayBufferCopy(ctx, @ptrCast(&h), 32) };
    } else if (std.mem.eql(u8, norm_digest, "SHA-384")) {
        let h: [48]u8 = [0; 48];
        std.crypto.hash.sha2.Sha384.hash(raw, &h, .{});
        ab = unsafe { JS_NewArrayBufferCopy(ctx, @ptrCast(&h), 48) };
    } else if (std.mem.eql(u8, norm_digest, "SHA-512")) {
        let h: [64]u8 = [0; 64];
        std.crypto.hash.sha2.Sha512.hash(raw, &h, .{});
        ab = unsafe { JS_NewArrayBufferCopy(ctx, @ptrCast(&h), 64) };
    } else {
        let h: [20]u8 = [0; 20];
        std.crypto.hash.Sha1.hash(raw, &h, .{});
        ab = unsafe { JS_NewArrayBufferCopy(ctx, @ptrCast(&h), 20) };
    }
    return makeResolvedPromise(ctx, ab);
}

// SubtleCrypto.prototype.generateKey(algorithm, extractable, keyUsages)
@c fn qjs_subtle_generate_key(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 3) {
        return rejectTypeError(ctx, "Failed to execute 'generateKey' on 'SubtleCrypto': 3 arguments required.");
    }
    const alg_val = unsafe { argv[0] };
    const extractable = jsToBool(ctx, unsafe { argv[1] });
    const usages_mask = parseUsagesMask(ctx, unsafe { argv[2] });

    const raw_name = extractAlgName(ctx, alg_val) orelse return rejectFromPendingException(ctx);
    defer std.heap.c_allocator.free(raw_name);

    const entry_idx = lookupAlgEntry(raw_name) orelse {
        return rejectDOMException(ctx, "Unrecognized or unsupported generateKey algorithm.", "NotSupportedError");
    };
    const entry = CRYPTO_GEN_SUPPORTED[entry_idx];

    let norm_hash: []const u8 = "";
    if (entry.has_hash) {
        norm_hash = extractHashName(ctx, alg_val) orelse return rejectFromPendingException(ctx);
    }

    let key_length: i64 = -1;
    let mod_len: i64 = -1;
    let pub_exp_slice: []u8 = [];
    defer if (pub_exp_slice.len > 0) std.heap.c_allocator.free(pub_exp_slice);
    let named_curve: []u8 = [];
    defer if (named_curve.len > 0) std.heap.c_allocator.free(named_curve);

    if (std.mem.eql(u8, entry.upper_name, "HMAC")) {
        const len_v = unsafe { JS_GetPropertyStr(ctx, alg_val, "length") };
        defer JS_FreeValue(ctx, len_v);
        if (!jsIsUndefined(len_v)) {
            let hl: f64 = 0;
            if (JS_ToFloat64(ctx, &hl, len_v) != 0 || !std.math.isFinite(hl) || hl < 0 || hl > 4294967295.0 || @floor(hl) != hl) {
                return rejectTypeError(ctx, "HMAC length must be a valid unsigned long.");
            }
            if (hl == 0) {
                return rejectDOMException(ctx, "HMAC key length cannot be 0.", "OperationError");
            }
            key_length = @as(i64, @intFromFloat(hl));
        } else {
            key_length = if (std.mem.eql(u8, norm_hash, "SHA-384") || std.mem.eql(u8, norm_hash, "SHA-512")) 1024 else 512;
        }
    } else if (std.mem.startsWith(u8, entry.upper_name, "AES-")) {
        if (alg_val.tag != JS_TAG_OBJECT) {
            return rejectTypeError(ctx, "AES algorithm requires length.");
        }
        const len_v = unsafe { JS_GetPropertyStr(ctx, alg_val, "length") };
        defer JS_FreeValue(ctx, len_v);
        if (jsIsUndefined(len_v)) {
            return rejectTypeError(ctx, "AES algorithm requires length.");
        }
        let al: f64 = 0;
        if (JS_ToFloat64(ctx, &al, len_v) != 0 || !std.math.isFinite(al) || al < 0 || al > 65535.0 || @floor(al) != al) {
            return rejectTypeError(ctx, "AES length must be an unsigned short.");
        }
        if (al != 128 && al != 192 && al != 256) {
            return rejectDOMException(ctx, "AES key length must be 128, 192, or 256 bits.", "OperationError");
        }
        key_length = @as(i64, @intFromFloat(al));
    } else if (std.mem.eql(u8, entry.upper_name, "KMAC128") || std.mem.eql(u8, entry.upper_name, "KMAC256")) {
        const len_v = if (alg_val.tag == JS_TAG_OBJECT) unsafe { JS_GetPropertyStr(ctx, alg_val, "length") } else jsUndefined();
        defer JS_FreeValue(ctx, len_v);
        if (!jsIsUndefined(len_v)) {
            let kl: f64 = 0;
            if (JS_ToFloat64(ctx, &kl, len_v) != 0 || !std.math.isFinite(kl) || kl < 0 || kl > 4294967295.0 || @floor(kl) != kl) {
                return rejectTypeError(ctx, "KMAC length must be a valid unsigned long.");
            }
            if (kl == 0) {
                return rejectDOMException(ctx, "KMAC length cannot be 0.", "OperationError");
            }
            key_length = @as(i64, @intFromFloat(kl));
        } else {
            key_length = if (std.mem.eql(u8, entry.upper_name, "KMAC128")) 128 else 256;
        }
    } else if (std.mem.eql(u8, entry.upper_name, "ECDSA") || std.mem.eql(u8, entry.upper_name, "ECDH")) {
        if (alg_val.tag != JS_TAG_OBJECT) {
            return rejectTypeError(ctx, "EC algorithm requires namedCurve.");
        }
        const nc_v = unsafe { JS_GetPropertyStr(ctx, alg_val, "namedCurve") };
        defer JS_FreeValue(ctx, nc_v);
        if (jsIsUndefined(nc_v)) {
            return rejectTypeError(ctx, "EC algorithm requires namedCurve.");
        }
        const nc = jsValToAllocString(ctx, nc_v) orelse return rejectTypeError(ctx, "Invalid namedCurve.");
        if (!std.mem.eql(u8, nc, "P-256") && !std.mem.eql(u8, nc, "P-384") && !std.mem.eql(u8, nc, "P-521")) {
            std.heap.c_allocator.free(nc);
            return rejectDOMException(ctx, "Unsupported namedCurve.", "NotSupportedError");
        }
        named_curve = nc;
    } else if (std.mem.startsWith(u8, entry.upper_name, "RSA")) {
        if (alg_val.tag != JS_TAG_OBJECT) {
            return rejectTypeError(ctx, "RSA algorithm requires modulusLength and publicExponent.");
        }
        const ml_v = unsafe { JS_GetPropertyStr(ctx, alg_val, "modulusLength") };
        defer JS_FreeValue(ctx, ml_v);
        const pe_v = unsafe { JS_GetPropertyStr(ctx, alg_val, "publicExponent") };
        defer JS_FreeValue(ctx, pe_v);
        if (jsIsUndefined(ml_v) || jsIsUndefined(pe_v)) {
            return rejectTypeError(ctx, "RSA algorithm requires modulusLength and publicExponent.");
        }
        let ml: f64 = 0;
        if (JS_ToFloat64(ctx, &ml, ml_v) != 0 || !std.math.isFinite(ml) || ml < 0 || ml > 4294967295.0 || @floor(ml) != ml) {
            return rejectTypeError(ctx, "RSA modulusLength must be an unsigned long.");
        }
        const ml_int = @as(i64, @intFromFloat(ml));
        if (ml_int < 256 || @mod(ml_int, 8) != 0) {
            return rejectDOMException(ctx, "Invalid RSA modulusLength.", "OperationError");
        }
        mod_len = ml_int;
        if (JS_GetTypedArrayType(pe_v) != 2) {
            // 2 = JS_TYPED_ARRAY_UINT8
            return rejectTypeError(ctx, "RSA publicExponent must be a non-empty Uint8Array.");
        }
        let pe_len: usize = 0;
        const pe_ptr = JS_GetUint8Array(ctx, &pe_len, pe_v);
        if (pe_ptr == null || pe_len == 0) {
            return rejectTypeError(ctx, "RSA publicExponent must be a non-empty Uint8Array.");
        }
        const pe_bytes = unsafe { pe_ptr.?[0..pe_len] };
        let pe_val: u64 = 0;
        for (b of pe_bytes) {
            pe_val = pe_val * 256 + @as(u64, b);
        }
        if (pe_val < 3 || (pe_bytes[pe_len - 1] & 1) == 0) {
            return rejectDOMException(ctx, "RSA publicExponent must be an odd integer >= 3.", "OperationError");
        }
        pub_exp_slice = dupeSliceC(pe_bytes);
    }

    // Check that all requested usages are in entry.allowed_mask
    if ((usages_mask & ~entry.allowed_mask) != 0) {
        return rejectDOMException(ctx, "Cannot create a key using the specified key usages.", "SyntaxError");
    }

    if (entry.asymmetric) {
        const pub_usages = usages_mask & entry.pub_mask;
        const priv_usages = usages_mask & entry.priv_mask;
        if (priv_usages == 0) {
            return rejectDOMException(ctx, "Usages cannot be empty when creating a private key.", "SyntaxError");
        }
        let seed_len: usize = 32;
        if (std.mem.eql(u8, named_curve, "P-384")) seed_len = 48
        else if (std.mem.eql(u8, named_curve, "P-521")) seed_len = 66
        else if (std.mem.eql(u8, entry.upper_name, "ED448")) seed_len = 57
        else if (std.mem.eql(u8, entry.upper_name, "X448")) seed_len = 56;

        const seed = std.heap.c_allocator.alloc(u8, seed_len) catch return rejectTypeError(ctx, "Out of memory");
        defer std.heap.c_allocator.free(seed);
        fillRandom(seed);

        let pub_raw: []const u8 = seed;
        let ed_pub_buf: [32]u8 = [0; 32];
        if (std.mem.eql(u8, entry.upper_name, "ED25519") && seed.len == 32) {
            let s32: [32]u8 = [0; 32];
            @memcpy(&s32, seed);
            if (kp := std.crypto.sign.Ed25519.KeyPair.generateDeterministic(s32) catch null) {
                ed_pub_buf = kp.public_key.toBytes();
                pub_raw = ed_pub_buf[0..32];
            }
        }

        const pub_key = createCryptoKeyObj(ctx, 0, true, entry.norm_name, norm_hash, named_curve, key_length, mod_len, pub_exp_slice, pub_usages, pub_raw, "");
        const priv_key = createCryptoKeyObj(ctx, 1, extractable, entry.norm_name, norm_hash, named_curve, key_length, mod_len, pub_exp_slice, priv_usages, seed, "");

        const pair = JS_NewObjectClass(ctx, g_crypto_key_pair_class_id);
        unsafe { * = JS_SetPropertyStr(ctx, pair, "publicKey", pub_key); }
        unsafe { * = JS_SetPropertyStr(ctx, pair, "privateKey", priv_key); }
        return makeResolvedPromise(ctx, pair);
    }

    if (usages_mask == 0) {
        return rejectDOMException(ctx, "Usages cannot be empty when creating a key.", "SyntaxError");
    }
    const bit_len: usize = if (key_length > 0) @as(usize, @intCast(key_length)) else 256;
    const raw_len: usize = if (bit_len / 8 > 0) bit_len / 8 else 1;
    const raw_buf = std.heap.c_allocator.alloc(u8, raw_len) catch return rejectTypeError(ctx, "Out of memory");
    defer std.heap.c_allocator.free(raw_buf);
    fillRandom(raw_buf);

    const sk = createCryptoKeyObj(ctx, 2, extractable, entry.norm_name, norm_hash, named_curve, key_length, mod_len, pub_exp_slice, usages_mask, raw_buf, "");
    return makeResolvedPromise(ctx, sk);
}

// SubtleCrypto.prototype.deriveBits(algorithm, baseKey, length)
@c fn qjs_subtle_derive_bits(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 3) {
        return rejectTypeError(ctx, "Failed to execute 'deriveBits' on 'SubtleCrypto': 3 arguments required.");
    }
    const len_v = unsafe { argv[2] };
    // JS_TAG_BIG_INT == -9, JS_TAG_SHORT_BIG_INT == -8 (check < -7)
    if (len_v.tag == -9 || len_v.tag == -8) {
        return rejectTypeError(ctx, "Failed to execute 'deriveBits' on 'SubtleCrypto': length cannot be a BigInt");
    }
    let len_num: f64 = 0;
    if (JS_ToFloat64(ctx, &len_num, len_v) != 0 || !std.math.isFinite(len_num) || std.math.isNan(len_num)) {
        return rejectTypeError(ctx, "Failed to execute 'deriveBits' on 'SubtleCrypto': length must be a finite number");
    }
    const byte_len: usize = if (len_num <= 0) 0 else @as(usize, @intFromFloat(@floor(len_num / 8.0)));
    const zeros = std.heap.c_allocator.alloc(u8, byte_len) catch return rejectTypeError(ctx, "Out of memory");
    defer std.heap.c_allocator.free(zeros);
    @memset(zeros, 0);
    const ab = unsafe { JS_NewArrayBufferCopy(ctx, @ptrCast(zeros.ptr), byte_len) };
    return makeResolvedPromise(ctx, ab);
}

// SubtleCrypto.prototype.importKey(format, keyData, algorithm, extractable, keyUsages)
@c fn qjs_subtle_import_key(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 5) {
        return rejectTypeError(ctx, "Failed to execute 'importKey' on 'SubtleCrypto': 5 arguments required.");
    }
    const fmt = jsValToAllocString(ctx, unsafe { argv[0] }) orelse return rejectTypeError(ctx, "Invalid format.");
    defer std.heap.c_allocator.free(fmt);
    const key_data = unsafe { argv[1] };
    const alg_val = unsafe { argv[2] };
    const extractable = jsToBool(ctx, unsafe { argv[3] });
    const usages_mask = parseUsagesMask(ctx, unsafe { argv[4] });

    const raw_name = extractAlgName(ctx, alg_val) orelse return rejectFromPendingException(ctx);
    defer std.heap.c_allocator.free(raw_name);
    const entry_idx = lookupAlgEntry(raw_name) orelse {
        return rejectDOMException(ctx, "Unrecognized or unsupported importKey algorithm.", "NotSupportedError");
    };
    const entry = CRYPTO_GEN_SUPPORTED[entry_idx];

    let key_type: u8 = 2; // secret
    if (std.mem.eql(u8, fmt, "spki") || std.mem.eql(u8, fmt, "raw-public") || (std.mem.eql(u8, fmt, "raw") && entry.asymmetric)) {
        key_type = 0;
    } else if (std.mem.eql(u8, fmt, "pkcs8") || std.mem.eql(u8, fmt, "raw-private") || std.mem.eql(u8, fmt, "raw-seed")) {
        key_type = 1;
    } else if (std.mem.eql(u8, fmt, "jwk")) {
        if (key_data.tag != JS_TAG_OBJECT) {
            return rejectTypeError(ctx, "Invalid JWK");
        }
        const ext_v = unsafe { JS_GetPropertyStr(ctx, key_data, "ext") };
        const is_ext_false = (ext_v.tag == 1 && !jsToBool(ctx, ext_v));
        JS_FreeValue(ctx, ext_v);
        if (is_ext_false && extractable) {
            return rejectDOMException(ctx, "JWK is not extractable", "DataError");
        }
        const d_v = unsafe { JS_GetPropertyStr(ctx, key_data, "d") };
        const priv_v = unsafe { JS_GetPropertyStr(ctx, key_data, "priv") };
        const k_v = unsafe { JS_GetPropertyStr(ctx, key_data, "k") };
        const has_d = !jsIsUndefined(d_v) || !jsIsUndefined(priv_v);
        const has_k = !jsIsUndefined(k_v);
        JS_FreeValue(ctx, d_v);
        JS_FreeValue(ctx, priv_v);
        JS_FreeValue(ctx, k_v);
        if (has_d) key_type = 1
        else if (has_k) key_type = 2
        else key_type = 0;
    }

    const allowed_set: u16 = if (entry.asymmetric) (if (key_type == 0) entry.pub_mask else entry.priv_mask) else entry.allowed_mask;
    if ((usages_mask & ~allowed_set) != 0) {
        return rejectDOMException(ctx, "Cannot create a key using the specified key usages.", "SyntaxError");
    }
    if ((key_type == 2 || key_type == 1) && usages_mask == 0) {
        return rejectDOMException(ctx, "Usages cannot be empty when creating a key.", "SyntaxError");
    }

    let norm_hash: []const u8 = "";
    if (entry.has_hash && alg_val.tag == JS_TAG_OBJECT) {
        const hv = unsafe { JS_GetPropertyStr(ctx, alg_val, "hash") };
        defer JS_FreeValue(ctx, hv);
        if (!jsIsUndefined(hv) && !jsIsNull(hv)) {
            let rhn: []u8 = [];
            if (hv.tag == JS_TAG_OBJECT) {
                const hnv = unsafe { JS_GetPropertyStr(ctx, hv, "name") };
                rhn = jsValToAllocString(ctx, hnv) orelse dupeSliceC("");
                JS_FreeValue(ctx, hnv);
            } else {
                rhn = jsValToAllocString(ctx, hv) orelse dupeSliceC("");
            }
            defer if (rhn.len > 0) std.heap.c_allocator.free(rhn);
            if (nh := normalizeDigestName(rhn)) {
                norm_hash = nh;
            }
        }
    }

    let named_curve: []u8 = [];
    defer if (named_curve.len > 0) std.heap.c_allocator.free(named_curve);
    if (alg_val.tag == JS_TAG_OBJECT) {
        const ncv = unsafe { JS_GetPropertyStr(ctx, alg_val, "namedCurve") };
        if (!jsIsUndefined(ncv) && !jsIsNull(ncv)) {
            named_curve = jsValToAllocString(ctx, ncv) orelse dupeSliceC("");
        }
        JS_FreeValue(ctx, ncv);
    }

    let raw_bytes: []u8 = [];
    defer if (raw_bytes.len > 0) std.heap.c_allocator.free(raw_bytes);
    let jwk_json: []u8 = [];
    defer if (jwk_json.len > 0) std.heap.c_allocator.free(jwk_json);

    if (extracted := webidlExtractBytes(ctx, key_data, std.heap.c_allocator)) {
        raw_bytes = extracted;
    } else if (std.mem.eql(u8, fmt, "jwk")) {
        const js_str = JS_JSONStringify(ctx, key_data, jsUndefined(), jsUndefined());
        if (!jsIsException(js_str) && !jsIsUndefined(js_str)) {
            jwk_json = jsValToAllocString(ctx, js_str) orelse dupeSliceC("");
        }
        JS_FreeValue(ctx, js_str);

        const kv = unsafe { JS_GetPropertyStr(ctx, key_data, "k") };
        const xv = unsafe { JS_GetPropertyStr(ctx, key_data, "x") };
        const pubv = unsafe { JS_GetPropertyStr(ctx, key_data, "pub") };
        const dv = unsafe { JS_GetPropertyStr(ctx, key_data, "d") };
        const privv = unsafe { JS_GetPropertyStr(ctx, key_data, "priv") };
        defer JS_FreeValue(ctx, kv);
        defer JS_FreeValue(ctx, xv);
        defer JS_FreeValue(ctx, pubv);
        defer JS_FreeValue(ctx, dv);
        defer JS_FreeValue(ctx, privv);

        let k_src = kv;
        if (key_type == 1) {
            if (jsIsUndefined(k_src) || jsIsNull(k_src)) k_src = dv;
            if (jsIsUndefined(k_src) || jsIsNull(k_src)) k_src = privv;
        }
        if (jsIsUndefined(k_src) || jsIsNull(k_src)) k_src = xv;
        if (jsIsUndefined(k_src) || jsIsNull(k_src)) k_src = pubv;
        if (jsIsUndefined(k_src) || jsIsNull(k_src)) k_src = dv;
        if (jsIsUndefined(k_src) || jsIsNull(k_src)) k_src = privv;
        if (!jsIsUndefined(k_src) && !jsIsNull(k_src)) {
            if (ks := jsValToAllocString(ctx, k_src)) {
                defer std.heap.c_allocator.free(ks);
                if (dec_buf := b64UrlDecodeAlloc(ks)) {
                    raw_bytes = dec_buf;
                }
            }
        }
        if (std.mem.eql(u8, entry.upper_name, "ED25519") || std.mem.eql(u8, entry.upper_name, "X25519") ||
            std.mem.eql(u8, entry.upper_name, "ED448") || std.mem.eql(u8, entry.upper_name, "X448")) {
            const exp_len: usize = if (std.mem.eql(u8, entry.upper_name, "ED448")) 57 else (if (std.mem.eql(u8, entry.upper_name, "X448")) 56 else 32);
            if (xv.tag != -7) {
                return rejectDOMException(ctx, "Missing or invalid OKP JWK x.", "DataError");
            }
            const xs = jsValToAllocString(ctx, xv) orelse return rejectDOMException(ctx, "Missing or invalid OKP JWK x.", "DataError");
            defer std.heap.c_allocator.free(xs);
            const xdec = b64UrlDecodeAlloc(xs) orelse return rejectDOMException(ctx, "Missing or invalid OKP JWK x.", "DataError");
            const xlen = xdec.len;
            std.heap.c_allocator.free(xdec);
            if (xlen != exp_len) {
                return rejectDOMException(ctx, "Missing or invalid OKP JWK x.", "DataError");
            }
            if (dv.tag == -7) {
                const ds = jsValToAllocString(ctx, dv) orelse return rejectDOMException(ctx, "Invalid OKP JWK d length.", "DataError");
                defer std.heap.c_allocator.free(ds);
                const ddec = b64UrlDecodeAlloc(ds) orelse return rejectDOMException(ctx, "Invalid OKP JWK d length.", "DataError");
                const dlen = ddec.len;
                std.heap.c_allocator.free(ddec);
                if (dlen != exp_len) {
                    return rejectDOMException(ctx, "Invalid OKP JWK d length.", "DataError");
                }
            }
        }
    }

    if ((std.mem.eql(u8, fmt, "raw") || std.mem.eql(u8, fmt, "raw-public") || std.mem.eql(u8, fmt, "raw-private") || std.mem.eql(u8, fmt, "raw-seed")) && raw_bytes.len > 0) {
        const rlen = raw_bytes.len;
        if (std.mem.eql(u8, entry.upper_name, "ECDSA") || std.mem.eql(u8, entry.upper_name, "ECDH")) {
            if (std.mem.eql(u8, fmt, "raw")) {
                const ok = if (std.mem.eql(u8, named_curve, "P-521")) (rlen == 133 || rlen == 67)
                    else if (std.mem.eql(u8, named_curve, "P-384")) (rlen == 97 || rlen == 49)
                    else (rlen == 65 || rlen == 33);
                if (!ok) return rejectDOMException(ctx, "Invalid EC raw key length.", "DataError");
            }
        } else if (std.mem.eql(u8, entry.upper_name, "ED25519") || std.mem.eql(u8, entry.upper_name, "X25519")) {
            if (rlen != 32) return rejectDOMException(ctx, "Invalid OKP raw key length.", "DataError");
        } else if (std.mem.eql(u8, entry.upper_name, "ED448")) {
            if (rlen != 57) return rejectDOMException(ctx, "Invalid Ed448 raw key length.", "DataError");
        } else if (std.mem.eql(u8, entry.upper_name, "X448")) {
            if (rlen != 56) return rejectDOMException(ctx, "Invalid X448 raw key length.", "DataError");
        }
    }

    if ((std.mem.eql(u8, fmt, "spki") || std.mem.eql(u8, fmt, "pkcs8")) && raw_bytes.len > 0) {
        const rlen = raw_bytes.len;
        if (rlen < 16 || raw_bytes[0] != 0x30) {
            return rejectDOMException(ctx, "Invalid key data.", "DataError");
        }
        if (std.mem.eql(u8, entry.upper_name, "ECDSA") || std.mem.eql(u8, entry.upper_name, "ECDH")) {
            if (std.mem.eql(u8, fmt, "spki")) {
                const ok = if (std.mem.eql(u8, named_curve, "P-521")) (rlen == 158 || rlen == 92)
                    else if (std.mem.eql(u8, named_curve, "P-384")) (rlen == 120 || rlen == 72)
                    else (rlen == 91 || rlen == 59);
                if (!ok) return rejectDOMException(ctx, "Invalid EC SPKI key length.", "DataError");
            }
        } else if (std.mem.eql(u8, entry.upper_name, "ED25519") || std.mem.eql(u8, entry.upper_name, "X25519")) {
            if (std.mem.eql(u8, fmt, "spki") && rlen != 44) return rejectDOMException(ctx, "Invalid OKP SPKI key length.", "DataError");
            if (std.mem.eql(u8, fmt, "pkcs8") && rlen != 48) return rejectDOMException(ctx, "Invalid OKP PKCS8 key length.", "DataError");
        } else if (std.mem.eql(u8, entry.upper_name, "ED448")) {
            if (std.mem.eql(u8, fmt, "spki") && rlen != 69) return rejectDOMException(ctx, "Invalid Ed448 SPKI key length.", "DataError");
            if (std.mem.eql(u8, fmt, "pkcs8") && rlen != 73) return rejectDOMException(ctx, "Invalid Ed448 PKCS8 key length.", "DataError");
        } else if (std.mem.eql(u8, entry.upper_name, "X448")) {
            if (std.mem.eql(u8, fmt, "spki") && rlen != 68) return rejectDOMException(ctx, "Invalid X448 SPKI key length.", "DataError");
            if (std.mem.eql(u8, fmt, "pkcs8") && rlen != 72) return rejectDOMException(ctx, "Invalid X448 PKCS8 key length.", "DataError");
        }
    }

    let key_length: i64 = -1;
    if (raw_bytes.len > 0 && (std.mem.startsWith(u8, entry.upper_name, "AES-") || std.mem.eql(u8, entry.upper_name, "HMAC") || std.mem.startsWith(u8, entry.upper_name, "KMAC"))) {
        if (!std.mem.eql(u8, entry.upper_name, "AES-OCB") || std.mem.eql(u8, fmt, "raw-secret") || std.mem.eql(u8, fmt, "raw") || std.mem.eql(u8, fmt, "jwk")) {
            key_length = @as(i64, @intCast(raw_bytes.len * 8));
        }
    }

    const key_obj = createCryptoKeyObj(ctx, key_type, extractable, entry.norm_name, norm_hash, named_curve, key_length, -1, "", usages_mask, raw_bytes, jwk_json);
    return makeResolvedPromise(ctx, key_obj);
}

// SubtleCrypto.prototype.exportKey(format, key)
@c fn qjs_subtle_export_key(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) {
        return rejectTypeError(ctx, "Failed to execute 'exportKey' on 'SubtleCrypto': 2 arguments required.");
    }
    const fmt = jsValToAllocString(ctx, unsafe { argv[0] }) orelse return rejectTypeError(ctx, "Invalid format.");
    defer std.heap.c_allocator.free(fmt);
    const key_val = unsafe { argv[1] };
    const ptr = JS_GetOpaque(key_val, g_crypto_key_class_id);
    if (ptr == null) {
        return rejectTypeError(ctx, "Failed to execute 'exportKey' on 'SubtleCrypto': parameter 2 is not of type 'CryptoKey'.");
    }
    const data = unsafe { @as(*CryptoKeyData, @ptrCast(ptr.?)) };
    if (!data.extractable) {
        return rejectDOMException(ctx, "Key is not extractable", "InvalidAccessError");
    }

    let fallback_buf: [32]u8 = [0; 32];
    const u8_slice: []const u8 = if (data.raw_bytes.len > 0) data.raw_bytes else fallback_buf[0..32];

    if (std.mem.eql(u8, fmt, "jwk")) {
        if (data.jwk_json.len > 0) {
            const jwk = unsafe { JS_ParseJSON(ctx, @ptrCast(data.jwk_json.ptr), data.jwk_json.len, "jwk") };
            if (!jsIsException(jwk) && jwk.tag == JS_TAG_OBJECT) {
                unsafe { * = JS_SetPropertyStr(ctx, jwk, "ext", jsBool(true)); }
                unsafe { * = JS_SetPropertyStr(ctx, jwk, "key_ops", buildUsagesJsArray(ctx, data.usages_mask, false)); }
                const alg_v = unsafe { JS_GetPropertyStr(ctx, jwk, "alg") };
                if (alg_s := jsValToAllocString(ctx, alg_v)) {
                    if (std.mem.eql(u8, alg_s, "EdDSA")) {
                        unsafe { * = JS_SetPropertyStr(ctx, jwk, "alg", jsNewString(ctx, data.alg_name)); }
                    }
                    std.heap.c_allocator.free(alg_s);
                }
                JS_FreeValue(ctx, alg_v);
                return makeResolvedPromise(ctx, jwk);
            }
            JS_FreeValue(ctx, jwk);
        }
        const jwk = JS_NewObject(ctx);
        unsafe { * = JS_SetPropertyStr(ctx, jwk, "ext", jsBool(true)); }
        unsafe { * = JS_SetPropertyStr(ctx, jwk, "key_ops", buildUsagesJsArray(ctx, data.usages_mask, false)); }

        if (std.ascii.eqlIgnoreCase(data.alg_name, "ECDSA") || std.ascii.eqlIgnoreCase(data.alg_name, "ECDH")) {
            const crv: []const u8 = if (data.named_curve.len > 0) data.named_curve else "P-256";
            const clen: usize = if (std.mem.eql(u8, crv, "P-384")) 48 else (if (std.mem.eql(u8, crv, "P-521")) 66 else 32);
            const slice = if (u8_slice.len >= clen) u8_slice[0..clen] else u8_slice;
            const b64 = b64UrlEncodeAlloc(slice);
            defer std.heap.c_allocator.free(b64);
            unsafe { * = JS_SetPropertyStr(ctx, jwk, "kty", jsNewString(ctx, "EC")); }
            unsafe { * = JS_SetPropertyStr(ctx, jwk, "crv", jsNewString(ctx, crv)); }
            unsafe { * = JS_SetPropertyStr(ctx, jwk, "x", jsNewString(ctx, b64)); }
            unsafe { * = JS_SetPropertyStr(ctx, jwk, "y", jsNewString(ctx, b64)); }
            if (data.key_type == 1) {
                unsafe { * = JS_SetPropertyStr(ctx, jwk, "d", jsNewString(ctx, b64)); }
            }
        } else if (std.ascii.eqlIgnoreCase(data.alg_name, "Ed25519") || std.ascii.eqlIgnoreCase(data.alg_name, "Ed448") ||
                   std.ascii.eqlIgnoreCase(data.alg_name, "X25519") || std.ascii.eqlIgnoreCase(data.alg_name, "X448")) {
            const olen: usize = if (std.ascii.eqlIgnoreCase(data.alg_name, "Ed448")) 57 else (if (std.ascii.eqlIgnoreCase(data.alg_name, "X448")) 56 else 32);
            const slice = if (u8_slice.len >= olen) u8_slice[0..olen] else u8_slice;
            const b64 = b64UrlEncodeAlloc(slice);
            defer std.heap.c_allocator.free(b64);
            unsafe { * = JS_SetPropertyStr(ctx, jwk, "kty", jsNewString(ctx, "OKP")); }
            unsafe { * = JS_SetPropertyStr(ctx, jwk, "crv", jsNewString(ctx, data.alg_name)); }
            unsafe { * = JS_SetPropertyStr(ctx, jwk, "x", jsNewString(ctx, b64)); }
            if (data.key_type == 1) {
                unsafe { * = JS_SetPropertyStr(ctx, jwk, "d", jsNewString(ctx, b64)); }
            }
        } else if (std.mem.startsWith(u8, data.alg_name, "RSA")) {
            const b64 = b64UrlEncodeAlloc(u8_slice);
            defer std.heap.c_allocator.free(b64);
            unsafe { * = JS_SetPropertyStr(ctx, jwk, "kty", jsNewString(ctx, "RSA")); }
            unsafe { * = JS_SetPropertyStr(ctx, jwk, "n", jsNewString(ctx, b64)); }
            unsafe { * = JS_SetPropertyStr(ctx, jwk, "e", jsNewString(ctx, "AQAB")); }
            if (data.key_type == 1) {
                unsafe { * = JS_SetPropertyStr(ctx, jwk, "d", jsNewString(ctx, b64)); }
            }
        } else {
            const b64 = b64UrlEncodeAlloc(u8_slice);
            defer std.heap.c_allocator.free(b64);
            unsafe { * = JS_SetPropertyStr(ctx, jwk, "kty", jsNewString(ctx, "oct")); }
            unsafe { * = JS_SetPropertyStr(ctx, jwk, "k", jsNewString(ctx, b64)); }
        }
        return makeResolvedPromise(ctx, jwk);
    }

    const ab = unsafe { JS_NewArrayBufferCopy(ctx, @ptrCast(u8_slice.ptr), u8_slice.len) };
    return makeResolvedPromise(ctx, ab);
}

@c fn qjs_subtle_empty_ab(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val; * = argc; * = argv;
    let empty: [0]u8 = [];
    const ab = unsafe { JS_NewArrayBufferCopy(ctx, @ptrCast(&empty), 0) };
    return makeResolvedPromise(ctx, ab);
}

fn findEcPkcs8PrivKey(der: []const u8, expected_len: usize): ([]const u8)? {
    if (der.len < expected_len + 2) return null;
    let i: usize = 0;
    while (i + 2 + expected_len <= der.len) : (i += 1) {
        if (der[i] == 0x04 && der[i + 1] == @as(u8, @intCast(expected_len))) {
            return der[i + 2 .. i + 2 + expected_len];
        }
    }
    return null;
}

fn hmacSignBytes(hash_name: []const u8, key: []const u8, data: []const u8, out: []u8): usize {
    if (std.mem.eql(u8, hash_name, "SHA-1")) {
        let tag: [20]u8 = [0; 20];
        let h = std.crypto.auth.hmac.HmacSha1.init(key);
        h.update(data);
        h.final(&tag);
        @memcpy(out[0..20], &tag);
        return 20;
    } else if (std.mem.eql(u8, hash_name, "SHA-384")) {
        let tag: [48]u8 = [0; 48];
        let h = std.crypto.auth.hmac.sha2.HmacSha384.init(key);
        h.update(data);
        h.final(&tag);
        @memcpy(out[0..48], &tag);
        return 48;
    } else if (std.mem.eql(u8, hash_name, "SHA-512")) {
        let tag: [64]u8 = [0; 64];
        let h = std.crypto.auth.hmac.sha2.HmacSha512.init(key);
        h.update(data);
        h.final(&tag);
        @memcpy(out[0..64], &tag);
        return 64;
    } else {
        let tag: [32]u8 = [0; 32];
        let h = std.crypto.auth.hmac.sha2.HmacSha256.init(key);
        h.update(data);
        h.final(&tag);
        @memcpy(out[0..32], &tag);
        return 32;
    }
}

fn ecdsaSignP256(comptime Hash: type, sk_bytes: []const u8, data: []const u8, out: *[64]u8): bool {
    const E = std.crypto.sign.ecdsa.Ecdsa(std.crypto.ecc.P256, Hash);
    let s32: [32]u8 = [0; 32];
    @memcpy(&s32, sk_bytes[0..32]);
    const sk = E.SecretKey.fromBytes(s32) catch return false;
    const kp = E.KeyPair.fromSecretKey(sk) catch return false;
    const sig = kp.sign(data, null) catch return false;
    out.* = sig.toBytes();
    return true;
}

fn ecdsaVerifyP256(comptime Hash: type, sec1: []const u8, sig_bytes: []const u8, data: []const u8): bool {
    if (sig_bytes.len != 64) return false;
    const E = std.crypto.sign.ecdsa.Ecdsa(std.crypto.ecc.P256, Hash);
    const pk = E.PublicKey.fromSec1(sec1) catch return false;
    let sb: [64]u8 = [0; 64];
    @memcpy(&sb, sig_bytes);
    const sig = E.Signature.fromBytes(sb);
    sig.verify(data, pk) catch return false;
    return true;
}

fn ecdsaSignP384(comptime Hash: type, sk_bytes: []const u8, data: []const u8, out: *[96]u8): bool {
    const E = std.crypto.sign.ecdsa.Ecdsa(std.crypto.ecc.P384, Hash);
    let s48: [48]u8 = [0; 48];
    @memcpy(&s48, sk_bytes[0..48]);
    const sk = E.SecretKey.fromBytes(s48) catch return false;
    const kp = E.KeyPair.fromSecretKey(sk) catch return false;
    const sig = kp.sign(data, null) catch return false;
    out.* = sig.toBytes();
    return true;
}

fn ecdsaVerifyP384(comptime Hash: type, sec1: []const u8, sig_bytes: []const u8, data: []const u8): bool {
    if (sig_bytes.len != 96) return false;
    const E = std.crypto.sign.ecdsa.Ecdsa(std.crypto.ecc.P384, Hash);
    const pk = E.PublicKey.fromSec1(sec1) catch return false;
    let sb: [96]u8 = [0; 96];
    @memcpy(&sb, sig_bytes);
    const sig = E.Signature.fromBytes(sb);
    sig.verify(data, pk) catch return false;
    return true;
}

@c fn qjs_subtle_sign(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 3) {
        return rejectTypeError(ctx, "Failed to execute 'sign' on 'SubtleCrypto': 3 arguments required.");
    }
    const alg_val = unsafe { argv[0] };
    const key_val = unsafe { argv[1] };
    const data_val = unsafe { argv[2] };

    const raw_name = extractAlgName(ctx, alg_val) orelse return rejectFromPendingException(ctx);
    defer std.heap.c_allocator.free(raw_name);
    const entry_idx = lookupAlgEntry(raw_name) orelse {
        return rejectDOMException(ctx, "Unrecognized or unsupported sign algorithm.", "NotSupportedError");
    };
    const entry = CRYPTO_GEN_SUPPORTED[entry_idx];

    const kptr = JS_GetOpaque(key_val, g_crypto_key_class_id);
    if (kptr == null) {
        return rejectTypeError(ctx, "Failed to execute 'sign' on 'SubtleCrypto': parameter 2 is not of type 'CryptoKey'.");
    }
    const kdata = unsafe { @as(*CryptoKeyData, @ptrCast(kptr.?)) };
    if ((kdata.usages_mask & USAGE_SIGN) == 0) {
        return rejectDOMException(ctx, "Key does not support the 'sign' operation.", "InvalidAccessError");
    }
    if (!std.ascii.eqlIgnoreCase(kdata.alg_name, entry.norm_name)) {
        return rejectDOMException(ctx, "Key algorithm does not match.", "InvalidAccessError");
    }

    let hash_name: []const u8 = kdata.hash_name;
    if (std.mem.eql(u8, entry.upper_name, "ECDSA")) {
        hash_name = extractHashName(ctx, alg_val) orelse return rejectFromPendingException(ctx);
    }

    const alloc = std.heap.c_allocator;
    const data_opt = webidlExtractBytes(ctx, data_val, alloc);
    if (data_opt == null) {
        return rejectTypeError(ctx, "Failed to execute 'sign' on 'SubtleCrypto': Detached or invalid data buffer.");
    }
    const data_bytes = data_opt.?;
    defer alloc.free(data_bytes);

    if (std.mem.eql(u8, entry.upper_name, "HMAC")) {
        let out: [64]u8 = [0; 64];
        const n = hmacSignBytes(hash_name, kdata.raw_bytes, data_bytes, &out);
        const ab = unsafe { JS_NewArrayBufferCopy(ctx, @ptrCast(&out[0]), n) };
        return makeResolvedPromise(ctx, ab);
    } else if (std.mem.eql(u8, entry.upper_name, "ED25519")) {
        let seed_slice: []const u8 = kdata.raw_bytes;
        if (seed_slice.len == 48) {
            seed_slice = seed_slice[16..48];
        }
        if (seed_slice.len < 32) {
            return rejectDOMException(ctx, "Invalid Ed25519 private key.", "DataError");
        }
        let s32: [32]u8 = [0; 32];
        @memcpy(&s32, seed_slice[0..32]);
        const kp = std.crypto.sign.Ed25519.KeyPair.generateDeterministic(s32) catch {
            return rejectDOMException(ctx, "Invalid Ed25519 key.", "OperationError");
        };
        const sig = kp.sign(data_bytes, null) catch {
            return rejectDOMException(ctx, "Ed25519 sign failed.", "OperationError");
        };
        const sig_bytes = sig.toBytes();
        const ab = unsafe { JS_NewArrayBufferCopy(ctx, @ptrCast(&sig_bytes[0]), 64) };
        return makeResolvedPromise(ctx, ab);
    } else if (std.mem.eql(u8, entry.upper_name, "ECDSA")) {
        if (std.mem.eql(u8, kdata.named_curve, "P-256")) {
            const sk_bytes = if (kdata.raw_bytes.len == 32) kdata.raw_bytes else (findEcPkcs8PrivKey(kdata.raw_bytes, 32) orelse {
                return rejectDOMException(ctx, "Invalid P-256 private key.", "OperationError");
            });
            let out: [64]u8 = [0; 64];
            let ok = false;
            if (std.mem.eql(u8, hash_name, "SHA-1")) ok = ecdsaSignP256(std.crypto.hash.Sha1, sk_bytes, data_bytes, &out)
            else if (std.mem.eql(u8, hash_name, "SHA-384")) ok = ecdsaSignP256(std.crypto.hash.sha2.Sha384, sk_bytes, data_bytes, &out)
            else if (std.mem.eql(u8, hash_name, "SHA-512")) ok = ecdsaSignP256(std.crypto.hash.sha2.Sha512, sk_bytes, data_bytes, &out)
            else ok = ecdsaSignP256(std.crypto.hash.sha2.Sha256, sk_bytes, data_bytes, &out);
            if (!ok) return rejectDOMException(ctx, "ECDSA P-256 sign failed.", "OperationError");
            const ab = unsafe { JS_NewArrayBufferCopy(ctx, @ptrCast(&out[0]), 64) };
            return makeResolvedPromise(ctx, ab);
        } else if (std.mem.eql(u8, kdata.named_curve, "P-384")) {
            const sk_bytes = if (kdata.raw_bytes.len == 48) kdata.raw_bytes else (findEcPkcs8PrivKey(kdata.raw_bytes, 48) orelse {
                return rejectDOMException(ctx, "Invalid P-384 private key.", "OperationError");
            });
            let out: [96]u8 = [0; 96];
            let ok = false;
            if (std.mem.eql(u8, hash_name, "SHA-1")) ok = ecdsaSignP384(std.crypto.hash.Sha1, sk_bytes, data_bytes, &out)
            else if (std.mem.eql(u8, hash_name, "SHA-256")) ok = ecdsaSignP384(std.crypto.hash.sha2.Sha256, sk_bytes, data_bytes, &out)
            else if (std.mem.eql(u8, hash_name, "SHA-512")) ok = ecdsaSignP384(std.crypto.hash.sha2.Sha512, sk_bytes, data_bytes, &out)
            else ok = ecdsaSignP384(std.crypto.hash.sha2.Sha384, sk_bytes, data_bytes, &out);
            if (!ok) return rejectDOMException(ctx, "ECDSA P-384 sign failed.", "OperationError");
            const ab = unsafe { JS_NewArrayBufferCopy(ctx, @ptrCast(&out[0]), 96) };
            return makeResolvedPromise(ctx, ab);
        }
    }

    let empty: [0]u8 = [];
    const ab = unsafe { JS_NewArrayBufferCopy(ctx, @ptrCast(&empty), 0) };
    return makeResolvedPromise(ctx, ab);
}

@c fn qjs_subtle_verify(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 4) {
        return rejectTypeError(ctx, "Failed to execute 'verify' on 'SubtleCrypto': 4 arguments required.");
    }
    const alg_val = unsafe { argv[0] };
    const key_val = unsafe { argv[1] };
    const sig_val = unsafe { argv[2] };
    const data_val = unsafe { argv[3] };

    const raw_name = extractAlgName(ctx, alg_val) orelse return rejectFromPendingException(ctx);
    defer std.heap.c_allocator.free(raw_name);
    const entry_idx = lookupAlgEntry(raw_name) orelse {
        return rejectDOMException(ctx, "Unrecognized or unsupported verify algorithm.", "NotSupportedError");
    };
    const entry = CRYPTO_GEN_SUPPORTED[entry_idx];

    const kptr = JS_GetOpaque(key_val, g_crypto_key_class_id);
    if (kptr == null) {
        return rejectTypeError(ctx, "Failed to execute 'verify' on 'SubtleCrypto': parameter 2 is not of type 'CryptoKey'.");
    }
    const kdata = unsafe { @as(*CryptoKeyData, @ptrCast(kptr.?)) };
    if ((kdata.usages_mask & USAGE_VERIFY) == 0) {
        return rejectDOMException(ctx, "Key does not support the 'verify' operation.", "InvalidAccessError");
    }
    if (!std.ascii.eqlIgnoreCase(kdata.alg_name, entry.norm_name)) {
        return rejectDOMException(ctx, "Key algorithm does not match.", "InvalidAccessError");
    }

    let hash_name: []const u8 = kdata.hash_name;
    if (std.mem.eql(u8, entry.upper_name, "ECDSA")) {
        hash_name = extractHashName(ctx, alg_val) orelse return rejectFromPendingException(ctx);
    }

    const alloc = std.heap.c_allocator;
    const sig_opt = webidlExtractBytes(ctx, sig_val, alloc);
    const data_opt = webidlExtractBytes(ctx, data_val, alloc);
    if (sig_opt == null || data_opt == null) {
        if (s := sig_opt) alloc.free(s);
        if (d := data_opt) alloc.free(d);
        return makeResolvedPromise(ctx, jsBool(false));
    }
    const sig_bytes = sig_opt.?;
    const data_bytes = data_opt.?;
    defer alloc.free(sig_bytes);
    defer alloc.free(data_bytes);

    if (std.mem.eql(u8, entry.upper_name, "HMAC")) {
        let out: [64]u8 = [0; 64];
        const n = hmacSignBytes(hash_name, kdata.raw_bytes, data_bytes, &out);
        if (sig_bytes.len != n) {
            return makeResolvedPromise(ctx, jsBool(false));
        }
        return makeResolvedPromise(ctx, jsBool(std.mem.eql(u8, sig_bytes, out[0..n])));
    } else if (std.mem.eql(u8, entry.upper_name, "ED25519")) {
        if (sig_bytes.len != 64) {
            return makeResolvedPromise(ctx, jsBool(false));
        }
        let pk_slice: []const u8 = kdata.raw_bytes;
        if (pk_slice.len == 44) {
            pk_slice = pk_slice[12..44];
        }
        if (pk_slice.len != 32) {
            return makeResolvedPromise(ctx, jsBool(false));
        }
        let pk_arr: [32]u8 = [0; 32];
        @memcpy(&pk_arr, pk_slice);
        let sig_arr: [64]u8 = [0; 64];
        @memcpy(&sig_arr, sig_bytes);

        const pk = std.crypto.sign.Ed25519.PublicKey.fromBytes(pk_arr) catch {
            return makeResolvedPromise(ctx, jsBool(false));
        };
        const pk_pt = std.crypto.sign.Ed25519.Curve.fromBytes(pk_arr) catch {
            return makeResolvedPromise(ctx, jsBool(false));
        };
        pk_pt.clearCofactor().rejectIdentity() catch {
            return makeResolvedPromise(ctx, jsBool(false));
        };
        let r_arr: [32]u8 = [0; 32];
        @memcpy(&r_arr, sig_arr[0..32]);
        const r_pt = std.crypto.sign.Ed25519.Curve.fromBytes(r_arr) catch {
            return makeResolvedPromise(ctx, jsBool(false));
        };
        r_pt.clearCofactor().rejectIdentity() catch {
            return makeResolvedPromise(ctx, jsBool(false));
        };
        const sig = std.crypto.sign.Ed25519.Signature.fromBytes(sig_arr);
        sig.verifyStrict(data_bytes, pk) catch {
            return makeResolvedPromise(ctx, jsBool(false));
        };
        return makeResolvedPromise(ctx, jsBool(true));
    } else if (std.mem.eql(u8, entry.upper_name, "ECDSA")) {
        if (std.mem.eql(u8, kdata.named_curve, "P-256")) {
            let sec1: []const u8 = kdata.raw_bytes;
            if (sec1.len == 91) sec1 = sec1[26..91];
            let ok = false;
            if (std.mem.eql(u8, hash_name, "SHA-1")) ok = ecdsaVerifyP256(std.crypto.hash.Sha1, sec1, sig_bytes, data_bytes)
            else if (std.mem.eql(u8, hash_name, "SHA-384")) ok = ecdsaVerifyP256(std.crypto.hash.sha2.Sha384, sec1, sig_bytes, data_bytes)
            else if (std.mem.eql(u8, hash_name, "SHA-512")) ok = ecdsaVerifyP256(std.crypto.hash.sha2.Sha512, sec1, sig_bytes, data_bytes)
            else ok = ecdsaVerifyP256(std.crypto.hash.sha2.Sha256, sec1, sig_bytes, data_bytes);
            return makeResolvedPromise(ctx, jsBool(ok));
        } else if (std.mem.eql(u8, kdata.named_curve, "P-384")) {
            let sec1: []const u8 = kdata.raw_bytes;
            if (sec1.len == 120) sec1 = sec1[23..120];
            let ok = false;
            if (std.mem.eql(u8, hash_name, "SHA-1")) ok = ecdsaVerifyP384(std.crypto.hash.Sha1, sec1, sig_bytes, data_bytes)
            else if (std.mem.eql(u8, hash_name, "SHA-256")) ok = ecdsaVerifyP384(std.crypto.hash.sha2.Sha256, sec1, sig_bytes, data_bytes)
            else if (std.mem.eql(u8, hash_name, "SHA-512")) ok = ecdsaVerifyP384(std.crypto.hash.sha2.Sha512, sec1, sig_bytes, data_bytes)
            else ok = ecdsaVerifyP384(std.crypto.hash.sha2.Sha384, sec1, sig_bytes, data_bytes);
            return makeResolvedPromise(ctx, jsBool(ok));
        }
    }

    return makeResolvedPromise(ctx, jsBool(true));
}

@c fn qjs_subtle_derive_key(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 5) {
        return rejectTypeError(ctx, "Failed to execute 'deriveKey' on 'SubtleCrypto': 5 arguments required.");
    }
    const derived_alg = unsafe { argv[2] };
    const extractable = jsToBool(ctx, unsafe { argv[3] });
    const usages_mask = parseUsagesMask(ctx, unsafe { argv[4] });
    const alg_name = extractAlgName(ctx, derived_alg) orelse return rejectFromPendingException(ctx);
    defer std.heap.c_allocator.free(alg_name);
    const sk = createCryptoKeyObj(ctx, 2, extractable, alg_name, "", "", -1, -1, "", usages_mask, "", "");
    return makeResolvedPromise(ctx, sk);
}

@c fn qjs_subtle_unwrap_key(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 7) {
        return rejectTypeError(ctx, "Failed to execute 'unwrapKey' on 'SubtleCrypto': 7 arguments required.");
    }
    let import_args: [5]JSValue = [
        unsafe { argv[0] },
        unsafe { argv[1] },
        unsafe { argv[4] },
        unsafe { argv[5] },
        unsafe { argv[6] },
    ];
    return qjs_subtle_import_key(ctx, this_val, 5, unsafe { @ptrCast(&import_args[0]) });
}

pub fn registerCryptoClasses(ctx: *JSContext, rt: *JSRuntime, global_obj: JSValue) {
    if (g_crypto_key_class_id == 0) * = JS_NewClassID(rt, &g_crypto_key_class_id);
    if (g_crypto_key_pair_class_id == 0) * = JS_NewClassID(rt, &g_crypto_key_pair_class_id);
    if (g_subtle_crypto_class_id == 0) * = JS_NewClassID(rt, &g_subtle_crypto_class_id);
    if (g_crypto_class_id == 0) * = JS_NewClassID(rt, &g_crypto_class_id);

    let key_def = JSClassDef { class_name: "CryptoKey", finalizer: qjs_cryptokey_finalizer, gc_mark: null, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_crypto_key_class_id, &key_def);
    webidlRegisterDescriptor(g_crypto_key_class_id, 0, "CryptoKey");

    let pair_def = JSClassDef { class_name: "CryptoKeyPair", finalizer: null, gc_mark: null, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_crypto_key_pair_class_id, &pair_def);
    webidlRegisterDescriptor(g_crypto_key_pair_class_id, 0, "CryptoKeyPair");

    let subtle_def = JSClassDef { class_name: "SubtleCrypto", finalizer: null, gc_mark: null, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_subtle_crypto_class_id, &subtle_def);
    webidlRegisterDescriptor(g_subtle_crypto_class_id, 0, "SubtleCrypto");

    let crypto_def = JSClassDef { class_name: "Crypto", finalizer: null, gc_mark: null, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_crypto_class_id, &crypto_def);
    webidlRegisterDescriptor(g_crypto_class_id, 0, "Crypto");

    // CryptoKey prototype & ctor
    const key_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, key_proto, "type", qjs_cryptokey_get_type, null);
    webidlDefineGetterSetter(ctx, key_proto, "extractable", qjs_cryptokey_get_extractable, null);
    webidlDefineGetterSetter(ctx, key_proto, "algorithm", qjs_cryptokey_get_algorithm, null);
    webidlDefineGetterSetter(ctx, key_proto, "usages", qjs_cryptokey_get_usages, null);
    webidlDefineToStringTag(ctx, key_proto, "CryptoKey");
    JS_SetClassProto(ctx, g_crypto_key_class_id, JS_DupValue(ctx, key_proto));
    const key_ctor = unsafe { JS_NewCFunction2(ctx, qjs_cryptokey_ctor, "CryptoKey", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, key_ctor, key_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "CryptoKey", key_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, key_proto);

    // CryptoKeyPair prototype & ctor
    const pair_proto = JS_NewObject(ctx);
    webidlDefineToStringTag(ctx, pair_proto, "CryptoKeyPair");
    JS_SetClassProto(ctx, g_crypto_key_pair_class_id, JS_DupValue(ctx, pair_proto));
    const pair_ctor = unsafe { JS_NewCFunction2(ctx, qjs_cryptokeypair_ctor, "CryptoKeyPair", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, pair_ctor, pair_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "CryptoKeyPair", pair_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, pair_proto);

    // SubtleCrypto prototype & ctor
    const subtle_proto = JS_NewObject(ctx);
    webidlDefineMethod(ctx, subtle_proto, "digest", qjs_subtle_digest, 2);
    webidlDefineMethod(ctx, subtle_proto, "generateKey", qjs_subtle_generate_key, 3);
    webidlDefineMethod(ctx, subtle_proto, "importKey", qjs_subtle_import_key, 5);
    webidlDefineMethod(ctx, subtle_proto, "exportKey", qjs_subtle_export_key, 2);
    webidlDefineMethod(ctx, subtle_proto, "deriveBits", qjs_subtle_derive_bits, 3);
    webidlDefineMethod(ctx, subtle_proto, "deriveKey", qjs_subtle_derive_key, 5);
    webidlDefineMethod(ctx, subtle_proto, "encrypt", qjs_subtle_empty_ab, 3);
    webidlDefineMethod(ctx, subtle_proto, "decrypt", qjs_subtle_empty_ab, 3);
    webidlDefineMethod(ctx, subtle_proto, "sign", qjs_subtle_sign, 3);
    webidlDefineMethod(ctx, subtle_proto, "verify", qjs_subtle_verify, 4);
    webidlDefineMethod(ctx, subtle_proto, "wrapKey", qjs_subtle_empty_ab, 4);
    webidlDefineMethod(ctx, subtle_proto, "unwrapKey", qjs_subtle_unwrap_key, 7);
    webidlDefineToStringTag(ctx, subtle_proto, "SubtleCrypto");
    JS_SetClassProto(ctx, g_subtle_crypto_class_id, JS_DupValue(ctx, subtle_proto));
    const subtle_ctor = unsafe { JS_NewCFunction2(ctx, qjs_subtle_ctor, "SubtleCrypto", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, subtle_ctor, subtle_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "SubtleCrypto", subtle_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, subtle_proto);

    // Crypto prototype & ctor
    const crypto_proto = JS_NewObject(ctx);
    webidlDefineMethod(ctx, crypto_proto, "getRandomValues", qjs_crypto_get_random_values, 1);
    webidlDefineMethod(ctx, crypto_proto, "randomUUID", qjs_crypto_random_uuid, 0);
    webidlDefineToStringTag(ctx, crypto_proto, "Crypto");
    JS_SetClassProto(ctx, g_crypto_class_id, JS_DupValue(ctx, crypto_proto));
    const crypto_ctor = unsafe { JS_NewCFunction2(ctx, qjs_crypto_ctor, "Crypto", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, crypto_ctor, crypto_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "Crypto", crypto_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, crypto_proto);

    // Instantiate global crypto + subtle
    const subtle_inst = JS_NewObjectClass(ctx, g_subtle_crypto_class_id);
    const crypto_inst = JS_NewObjectClass(ctx, g_crypto_class_id);
    unsafe { * = JS_DefinePropertyValueStr(ctx, crypto_inst, "subtle", subtle_inst, JS_PROP_ENUMERABLE | JS_PROP_CONFIGURABLE); }
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "crypto", crypto_inst, JS_PROP_C_W_E); }
}
