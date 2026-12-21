// src/js/impl/crypto_impl.cp
// Native CP implementation for WebCrypto API: Crypto, SubtleCrypto, CryptoKey, CryptoKeyPair (Phase 1323B)

import { fillRandom, randomUUIDInto } from "cap:crypto";
import {
    JSRuntime,
    JSContext,
    JSClassDef,
    JSValue,
    JS_TAG_OBJECT,
    JS_TAG_STRING,
    JS_NewClassID,
    JS_NewClass,
    JS_NewObject,
    JS_NewObjectClass,
    JS_SetClassProto,
    JS_SetConstructor,
    JS_NewArray,
    JS_GetPropertyUint32,
    JS_SetPropertyUint32,
    JS_NewAtom,
    JS_FreeAtom,
    JS_GetGlobalObject,
    JS_GetPropertyStr,
    JS_SetPropertyStr,
    JS_DefinePropertyValueStr,
    JS_DefinePropertyGetSet,
    JS_NewCFunction2,
    JS_NewCFunctionData2,
    JS_CFUNC_generic,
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
    JS_FreeValueRT,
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
import {
    rsaGenerateKeyPair,
    rsaInspectDer,
    rsaPublicFromPkcs8,
    rsaFromJwkParams,
    rsaExportJwkFields,
    rsaOaepEncrypt,
    rsaOaepDecrypt,
    rsaSign,
    rsaVerify,
    ecP521Generate,
    ecP521DecompressPoint,
    ecP521PublicToSpki,
    ecP521PublicFromSpki,
    ecP521PrivateToPkcs8,
    ecP521PrivateInfo,
    ecP521Sign,
    ecP521Verify,
    ecP521DeriveBits,
    ed448PubFromPriv,
    ed448PublicToSpki,
    ed448PrivateToPkcs8,
    ed448Sign,
    ed448Verify,
    x448PubFromPriv,
    x448DeriveBits,
    mldsaVariantFromName,
    mldsaPubLen,
    mldsaPrivLen,
    mldsaGenerate,
    mldsaPubFromPriv,
    mldsaPrivFromSeed,
    mldsaSign,
    mldsaVerify,
    mldsaPublicToSpki,
    mldsaPrivateToPkcs8,
    mldsaExtractRawFromSpki,
    mldsaExtractRawFromPkcs8,
    mlkemVariantFromName,
    mlkemPubLen,
    mlkemPrivLen,
    mlkemGenerate,
    mlkemPubFromPriv,
    mlkemPrivFromSeed,
    mlkemValidatePub,
    mlkemPublicToSpki,
    mlkemPrivateToPkcs8,
    mlkemExtractRawFromSpki,
    mlkemExtractRawFromPkcs8,
    mlkemEncapsulate,
    mlkemDecapsulate,
    kmacSign,
    kmacVerify,
    aes192EncryptBlock,
    aes192DecryptBlock,
    opensslAesOcbCrypt,
    opensslPbkdf2Hmac,
    opensslArgon2Derive,
} from "./crypto_ext.cp";

@c {
    fn JS_DeleteProperty(ctx: *JSContext, obj: JSValue, prop: u32, flags: i32): i32;
    fn JS_GetClassProto(ctx: *JSContext, class_id: u32): JSValue;
}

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

fn normalizeDigestOnlyName(raw_name: []const u8): ([]const u8)? {
    if (norm := normalizeDigestName(raw_name)) return norm;
    if (std.ascii.eqlIgnoreCase(raw_name, "SHA3-256")) return "SHA3-256";
    if (std.ascii.eqlIgnoreCase(raw_name, "SHA3-384")) return "SHA3-384";
    if (std.ascii.eqlIgnoreCase(raw_name, "SHA3-512")) return "SHA3-512";
    if (std.ascii.eqlIgnoreCase(raw_name, "cSHAKE128")) return "cSHAKE128";
    if (std.ascii.eqlIgnoreCase(raw_name, "cSHAKE256")) return "cSHAKE256";
    if (std.ascii.eqlIgnoreCase(raw_name, "TurboSHAKE128")) return "TurboSHAKE128";
    if (std.ascii.eqlIgnoreCase(raw_name, "TurboSHAKE256")) return "TurboSHAKE256";
    if (std.ascii.eqlIgnoreCase(raw_name, "KT128")) return "KT128";
    if (std.ascii.eqlIgnoreCase(raw_name, "KT256")) return "KT256";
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
    cached_alg: JSValue;
    cached_usages: JSValue;
}

struct CryptoData {
    subtle: JSValue;
}

@c fn qjs_crypto_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_crypto_class_id)) {
        const data = unsafe { @as(*CryptoData, @ptrCast(ptr)) };
        if (!jsIsUndefined(data.subtle)) JS_FreeValueRT(rt, data.subtle);
        unsafe { std.heap.c_allocator.destroy(data); }
    }
}

fn isCryptoSecureContext(ctx: *JSContext, global_obj: JSValue): bool {
    const sec_val = unsafe { JS_GetPropertyStr(ctx, global_obj, "isSecureContext") };
    defer JS_FreeValue(ctx, sec_val);
    if (jsIsException(sec_val)) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
        return true;
    }
    if (jsIsUndefined(sec_val)) return true;
    return jsToBool(ctx, sec_val);
}

fn deleteCryptoPropStr(ctx: *JSContext, obj: JSValue, name: [*:0]const u8) {
    const atom = JS_NewAtom(ctx, name);
    * = JS_DeleteProperty(ctx, obj, atom, 0);
    JS_FreeAtom(ctx, atom);
}

fn defineCryptoSecureApis(ctx: *JSContext, global_obj: JSValue) {
    // CryptoKey ctor
    const cur_key = unsafe { JS_GetPropertyStr(ctx, global_obj, "CryptoKey") };
    const need_key = jsIsUndefined(cur_key);
    JS_FreeValue(ctx, cur_key);
    if (need_key && g_crypto_key_class_id != 0) {
        const key_proto = JS_GetClassProto(ctx, g_crypto_key_class_id);
        const key_ctor = unsafe { JS_NewCFunction2(ctx, qjs_cryptokey_ctor, "CryptoKey", 0, JS_CFUNC_constructor, 0) };
        * = JS_SetConstructor(ctx, key_ctor, key_proto);
        unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "CryptoKey", key_ctor, JS_PROP_C_W_E); }
        JS_FreeValue(ctx, key_proto);
    }

    // CryptoKeyPair ctor
    const cur_pair = unsafe { JS_GetPropertyStr(ctx, global_obj, "CryptoKeyPair") };
    const need_pair = jsIsUndefined(cur_pair);
    JS_FreeValue(ctx, cur_pair);
    if (need_pair && g_crypto_key_pair_class_id != 0) {
        const pair_proto = JS_GetClassProto(ctx, g_crypto_key_pair_class_id);
        const pair_ctor = unsafe { JS_NewCFunction2(ctx, qjs_cryptokeypair_ctor, "CryptoKeyPair", 0, JS_CFUNC_constructor, 0) };
        * = JS_SetConstructor(ctx, pair_ctor, pair_proto);
        unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "CryptoKeyPair", pair_ctor, JS_PROP_C_W_E); }
        JS_FreeValue(ctx, pair_proto);
    }

    // SubtleCrypto ctor
    const cur_subtle_ctor = unsafe { JS_GetPropertyStr(ctx, global_obj, "SubtleCrypto") };
    const need_subtle_ctor = jsIsUndefined(cur_subtle_ctor);
    JS_FreeValue(ctx, cur_subtle_ctor);
    if (need_subtle_ctor && g_subtle_crypto_class_id != 0) {
        const subtle_proto = JS_GetClassProto(ctx, g_subtle_crypto_class_id);
        const subtle_ctor = unsafe { JS_NewCFunction2(ctx, qjs_subtle_ctor, "SubtleCrypto", 0, JS_CFUNC_constructor, 0) };
        webidlDefineMethod(ctx, subtle_ctor, "supports", qjs_subtle_supports, 2);
        * = JS_SetConstructor(ctx, subtle_ctor, subtle_proto);
        unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "SubtleCrypto", subtle_ctor, JS_PROP_C_W_E); }
        JS_FreeValue(ctx, subtle_proto);
    }

    // Crypto.prototype.subtle getter
    if (g_crypto_class_id != 0) {
        const crypto_proto = JS_GetClassProto(ctx, g_crypto_class_id);
        const cur_subtle = unsafe { JS_GetPropertyStr(ctx, crypto_proto, "subtle") };
        const need_subtle = jsIsUndefined(cur_subtle);
        JS_FreeValue(ctx, cur_subtle);
        if (need_subtle) {
            webidlDefineGetterSetter(ctx, crypto_proto, "subtle", qjs_crypto_get_subtle, null);
        }
        JS_FreeValue(ctx, crypto_proto);
    }
}

pub fn syncCryptoSecureContext(ctx: *JSContext, global_obj: JSValue) {
    if (isCryptoSecureContext(ctx, global_obj)) {
        defineCryptoSecureApis(ctx, global_obj);
        return;
    }
    deleteCryptoPropStr(ctx, global_obj, "CryptoKey");
    deleteCryptoPropStr(ctx, global_obj, "CryptoKeyPair");
    deleteCryptoPropStr(ctx, global_obj, "SubtleCrypto");
    if (g_crypto_class_id != 0) {
        const crypto_proto = JS_GetClassProto(ctx, g_crypto_class_id);
        deleteCryptoPropStr(ctx, crypto_proto, "subtle");
        JS_FreeValue(ctx, crypto_proto);
    }
}

@c fn qjs_capsurf_sync_crypto_secure_ctx(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    syncCryptoSecureContext(ctx, global);
    return jsUndefined();
}

@c fn qjs_crypto_get_subtle(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_crypto_class_id);
    if (ptr == null) return jsException();
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    if (!isCryptoSecureContext(ctx, global)) return jsUndefined();
    const data = unsafe { @as(*CryptoData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, data.subtle);
}

fn cryptoCheckGlobalThis(ctx: *JSContext, this_val: JSValue): bool {
    if (jsIsUndefined(this_val) || jsIsNull(this_val)) return true;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    if (this_val.u.uint64 == global.u.uint64 && this_val.tag == global.tag) return true;
    const gt = JS_GetPropertyStr(ctx, global, "globalThis");
    defer JS_FreeValue(ctx, gt);
    if (!jsIsUndefined(gt) && !jsIsNull(gt) && !jsIsException(gt)) {
        if (this_val.u.uint64 == gt.u.uint64 && this_val.tag == gt.tag) return true;
    }
    const win = JS_GetPropertyStr(ctx, global, "window");
    defer JS_FreeValue(ctx, win);
    if (!jsIsUndefined(win) && !jsIsNull(win) && !jsIsException(win)) {
        if (this_val.u.uint64 == win.u.uint64 && this_val.tag == win.tag) return true;
    }
    * = webidlThrowTypeError(ctx, "Illegal invocation");
    return false;
}

@c fn qjs_window_get_crypto(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = argc;
    * = argv;
    * = magic;
    if (!cryptoCheckGlobalThis(ctx, this_val)) return jsException();
    return JS_DupValue(ctx, unsafe { func_data[0] });
}

fn dupeSliceC(s: []const u8): []u8 {
    if (s.len == 0) {
        let empty: [0]u8 = [];
        return empty[0..0];
    }
    const alloc = std.heap.c_allocator;
    let buf = unsafe { alloc.alloc(u8, s.len + 1) } catch {
        let empty: [0]u8 = [];
        return empty[0..0];
    };
    @memcpy(buf[0..s.len], s);
    buf[s.len] = 0;
    return buf[0..s.len];
}

fn freeCryptoKeyData(data: *CryptoKeyData) {
    const alloc = std.heap.c_allocator;
    if (data.alg_name.len > 0) unsafe { alloc.free(data.alg_name); }
    if (data.hash_name.len > 0) unsafe { alloc.free(data.hash_name); }
    if (data.named_curve.len > 0) unsafe { alloc.free(data.named_curve); }
    if (data.public_exponent.len > 0) unsafe { alloc.free(data.public_exponent); }
    if (data.raw_bytes.len > 0) unsafe { alloc.free(data.raw_bytes); }
    if (data.jwk_json.len > 0) unsafe { alloc.free(data.jwk_json); }
    unsafe { alloc.destroy(data); }
}

@c fn qjs_cryptokey_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_crypto_key_class_id)) {
        const data = unsafe { @as(*CryptoKeyData, @ptrCast(ptr)) };
        if (!jsIsUndefined(data.cached_alg)) JS_FreeValueRT(rt, data.cached_alg);
        if (!jsIsUndefined(data.cached_usages)) JS_FreeValueRT(rt, data.cached_usages);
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
                unsafe { std.heap.c_allocator.free(s); }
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

fn buildOrderedUsagesJsArray(ctx: *JSContext, val: JSValue, freeze: bool): JSValue {
    if (jsIsUndefined(val) || jsIsNull(val)) return jsUndefined();
    if (!JS_IsArray(val)) {
        const g = JS_GetGlobalObject(ctx);
        const arr_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Array") };
        const from_fn = unsafe { JS_GetPropertyStr(ctx, arr_ctor, "from") };
        let fargs: [1]JSValue = [val];
        const conv = JS_Call(ctx, from_fn, arr_ctor, 1, unsafe { @ptrCast(&fargs[0]) });
        JS_FreeValue(ctx, from_fn);
        JS_FreeValue(ctx, arr_ctor);
        JS_FreeValue(ctx, g);
        if (jsIsException(conv)) {
            * = JS_GetException(ctx);
            return jsUndefined();
        }
        defer JS_FreeValue(ctx, conv);
        if (!JS_IsArray(conv)) return jsUndefined();
        return buildOrderedUsagesJsArray(ctx, conv, freeze);
    }
    const arr = JS_NewArray(ctx);
    let idx: u32 = 0;
    let seen: u16 = 0;
    const len_v = unsafe { JS_GetPropertyStr(ctx, val, "length") };
    let len_i: i64 = 0;
    * = JS_ToInt64(ctx, &len_i, len_v);
    JS_FreeValue(ctx, len_v);
    let i: u32 = 0;
    while (@as(i64, i) < len_i) : (i += 1) {
        const elem = JS_GetPropertyUint32(ctx, val, i);
        if (s := jsValToAllocString(ctx, elem)) {
            const bit = usageNameToBit(s);
            if (bit != 0 && (seen & bit) == 0) {
                seen |= bit;
                * = JS_SetPropertyUint32(ctx, arr, idx, jsNewString(ctx, s));
                idx += 1;
            }
            unsafe { std.heap.c_allocator.free(s); }
        }
        JS_FreeValue(ctx, elem);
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
    let data = unsafe { alloc.create(CryptoKeyData) } catch return jsException();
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
        cached_alg: jsUndefined(),
        cached_usages: jsUndefined(),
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
    if (!jsIsUndefined(data.cached_alg)) {
        return JS_DupValue(ctx, data.cached_alg);
    }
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
    data.cached_alg = JS_DupValue(ctx, obj);
    return obj;
}

@c fn qjs_cryptokey_get_usages(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_crypto_key_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*CryptoKeyData, @ptrCast(ptr.?)) };
    if (!jsIsUndefined(data.cached_usages)) {
        return JS_DupValue(ctx, data.cached_usages);
    }
    const arr = buildUsagesJsArray(ctx, data.usages_mask, true);
    data.cached_usages = JS_DupValue(ctx, arr);
    return arr;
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
            unsafe { std.heap.c_allocator.free(s); }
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
    defer if (raw_hash.len > 0) unsafe { std.heap.c_allocator.free(raw_hash); }
    if (norm := normalizeDigestName(raw_hash)) {
        return norm;
    }
    * = webidlThrowDOMException(ctx, "Unrecognized hash algorithm.", "NotSupportedError");
    return null;
}

fn b64UrlEncodeAlloc(raw: []const u8): []u8 {
    const alloc = std.heap.c_allocator;
    const enc_len = std.base64.url_safe_no_pad.Encoder.calcSize(raw.len);
    let out = unsafe { alloc.alloc(u8, enc_len) } catch {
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
    const out = unsafe { alloc.alloc(u8, dec_len) } catch return null;
    std.base64.url_safe_no_pad.Decoder.decode(out, trimmed) catch {
        unsafe { alloc.free(out); }
        return null;
    };
    return out;
}

// Crypto.prototype.getRandomValues(typedArray)
@c fn qjs_crypto_get_random_values(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (webidlCheckBrand(ctx, this_val, g_crypto_class_id) == null) return jsException();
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
        // Check if target is a DataView (ArrayBuffer.isView(target) === true) -> TypeMismatchError per WebCrypto spec
        const global = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, global);
        const ab_ctor = unsafe { JS_GetPropertyStr(ctx, global, "ArrayBuffer") };
        defer JS_FreeValue(ctx, ab_ctor);
        const is_view_fn = unsafe { JS_GetPropertyStr(ctx, ab_ctor, "isView") };
        defer JS_FreeValue(ctx, is_view_fn);
        if (is_view_fn.tag == JS_TAG_OBJECT) {
            let call_args: [1]JSValue = [ target ];
            const r = unsafe { JS_Call(ctx, is_view_fn, ab_ctor, 1, @ptrCast(&call_args[0])) };
            const is_v = !jsIsException(r) && jsToBool(ctx, r);
            if (jsIsException(r)) {
                const ex2 = JS_GetException(ctx);
                JS_FreeValue(ctx, ex2);
            }
            JS_FreeValue(ctx, r);
            if (is_v) {
                return webidlThrowDOMException(ctx, "The provided ArrayBufferView is not an integer type.", "TypeMismatchError");
            }
        }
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
    if (webidlCheckBrand(ctx, this_val, g_crypto_class_id) == null) return jsException();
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
    const alg_val = unsafe { argv[0] };
    const raw_name = extractAlgName(ctx, alg_val) orelse return rejectFromPendingException(ctx);
    const alloc = std.heap.c_allocator;
    defer unsafe { alloc.free(raw_name); }
    const norm_digest = normalizeDigestOnlyName(raw_name) orelse {
        return rejectDOMException(ctx, "Unrecognized or unsupported digest algorithm.", "NotSupportedError");
    };

    const is_cshake = std.mem.eql(u8, norm_digest, "cSHAKE128") || std.mem.eql(u8, norm_digest, "cSHAKE256");
    const is_turboshake = std.mem.eql(u8, norm_digest, "TurboSHAKE128") || std.mem.eql(u8, norm_digest, "TurboSHAKE256");
    const is_kt = std.mem.eql(u8, norm_digest, "KT128") || std.mem.eql(u8, norm_digest, "KT256");
    const is_xof = is_cshake || is_turboshake || is_kt;

    let out_bytes: usize = 0;
    let delim: u8 = 0x1f;
    let cust_buf: ([]u8)? = null;
    defer if (cb := cust_buf) unsafe { alloc.free(cb); }

    if (is_xof) {
        if (alg_val.tag != JS_TAG_OBJECT) {
            return rejectDOMException(ctx, "XOF digest algorithm must be an object with 'outputLength'.", "OperationError");
        }
        const len_v = unsafe { JS_GetPropertyStr(ctx, alg_val, "outputLength") };
        defer JS_FreeValue(ctx, len_v);
        if (jsIsException(len_v)) return rejectFromPendingException(ctx);
        if (jsIsUndefined(len_v)) {
            return rejectDOMException(ctx, "XOF digest requires 'outputLength'.", "OperationError");
        }
        let len_f: f64 = 0;
        if (JS_ToFloat64(ctx, &len_f, len_v) != 0) return rejectFromPendingException(ctx);
        if (!std.math.isFinite(len_f) || len_f < 0.0 || len_f > 4294967295.0 || @floor(len_f) != len_f) {
            return rejectDOMException(ctx, "XOF 'outputLength' must be a non-negative integer.", "OperationError");
        }
        const out_bits: u64 = @as(u64, @intFromFloat(len_f));
        if (out_bits % 8 != 0) {
            return rejectDOMException(ctx, "XOF 'outputLength' must be a multiple of 8 bits.", "OperationError");
        }
        out_bytes = @as(usize, @intCast(out_bits / 8));

        if (is_turboshake) {
            const ds_v = unsafe { JS_GetPropertyStr(ctx, alg_val, "domainSeparation") };
            defer JS_FreeValue(ctx, ds_v);
            if (jsIsException(ds_v)) return rejectFromPendingException(ctx);
            if (!jsIsUndefined(ds_v)) {
                let ds_f: f64 = 0;
                if (JS_ToFloat64(ctx, &ds_f, ds_v) != 0) return rejectFromPendingException(ctx);
                if (!std.math.isFinite(ds_f) || @floor(ds_f) != ds_f || ds_f < 1.0 || ds_f > 127.0) {
                    return rejectDOMException(ctx, "TurboSHAKE 'domainSeparation' must be an integer in [0x01, 0x7f].", "OperationError");
                }
                delim = @as(u8, @intFromFloat(ds_f));
            }
        } else if (is_cshake || is_kt) {
            const cust_v = unsafe { JS_GetPropertyStr(ctx, alg_val, "customization") };
            defer JS_FreeValue(ctx, cust_v);
            if (jsIsException(cust_v)) return rejectFromPendingException(ctx);
            if (!jsIsUndefined(cust_v)) {
                cust_buf = webidlExtractBytes(ctx, cust_v, alloc) orelse return rejectFromPendingException(ctx);
            }
        }
    }

    const raw = webidlExtractBytes(ctx, unsafe { argv[1] }, alloc) orelse (unsafe { alloc.alloc(u8, 0) } catch return rejectTypeError(ctx, "Out of memory"));
    defer unsafe { alloc.free(raw); }

    let ab = jsUndefined();
    if (is_xof) {
        if (out_bytes == 0) {
            let dummy: [1]u8 = [0];
            ab = unsafe { JS_NewArrayBufferCopy(ctx, @ptrCast(&dummy[0]), 0) };
            return makeResolvedPromise(ctx, ab);
        }
        const out = unsafe { alloc.alloc(u8, out_bytes) } catch return rejectTypeError(ctx, "Out of memory");
        defer unsafe { alloc.free(out); }
        let cust_opt: ([]const u8)? = null;
        if (cb := cust_buf) {
            if (cb.len > 0) cust_opt = cb;
        }
        if (std.mem.eql(u8, norm_digest, "cSHAKE128")) {
            std.crypto.hash.sha3.CShake128.hash(raw, out, { context: cust_opt });
        } else if (std.mem.eql(u8, norm_digest, "cSHAKE256")) {
            std.crypto.hash.sha3.CShake256.hash(raw, out, { context: cust_opt });
        } else if (std.mem.eql(u8, norm_digest, "TurboSHAKE128")) {
            const TS128 = std.crypto.hash.sha3.TurboShake128(null);
            TS128.hash(raw, out, { delim: delim });
        } else if (std.mem.eql(u8, norm_digest, "TurboSHAKE256")) {
            const TS256 = std.crypto.hash.sha3.TurboShake256(null);
            TS256.hash(raw, out, { delim: delim });
        } else if (std.mem.eql(u8, norm_digest, "KT128")) {
            std.crypto.hash.sha3.KT128.hash(raw, out, { customization: cust_opt }) catch {
                return rejectDOMException(ctx, "KT128 digest failed.", "OperationError");
            };
        } else {
            std.crypto.hash.sha3.KT256.hash(raw, out, { customization: cust_opt }) catch {
                return rejectDOMException(ctx, "KT256 digest failed.", "OperationError");
            };
        }
        ab = unsafe { JS_NewArrayBufferCopy(ctx, @ptrCast(&out[0]), out.len) };
    } else if (std.mem.eql(u8, norm_digest, "SHA-256")) {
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
    } else if (std.mem.eql(u8, norm_digest, "SHA3-256")) {
        let h: [32]u8 = [0; 32];
        std.crypto.hash.sha3.Sha3_256.hash(raw, &h, .{});
        ab = unsafe { JS_NewArrayBufferCopy(ctx, @ptrCast(&h), 32) };
    } else if (std.mem.eql(u8, norm_digest, "SHA3-384")) {
        let h: [48]u8 = [0; 48];
        std.crypto.hash.sha3.Sha3_384.hash(raw, &h, .{});
        ab = unsafe { JS_NewArrayBufferCopy(ctx, @ptrCast(&h), 48) };
    } else if (std.mem.eql(u8, norm_digest, "SHA3-512")) {
        let h: [64]u8 = [0; 64];
        std.crypto.hash.sha3.Sha3_512.hash(raw, &h, .{});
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
    defer unsafe { std.heap.c_allocator.free(raw_name); }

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
    defer if (pub_exp_slice.len > 0) unsafe { std.heap.c_allocator.free(pub_exp_slice); }
    let named_curve: []u8 = [];
    defer if (named_curve.len > 0) unsafe { std.heap.c_allocator.free(named_curve); }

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
            unsafe { std.heap.c_allocator.free(nc); }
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

        const seed = unsafe { std.heap.c_allocator.alloc(u8, seed_len) } catch return rejectTypeError(ctx, "Out of memory");
        defer unsafe { std.heap.c_allocator.free(seed); }
        fillRandom(seed);

        let pub_raw: []const u8 = seed;
        let priv_raw: []const u8 = seed;
        let alloc_pub: []u8 = [];
        let alloc_priv: []u8 = [];
        defer if (alloc_pub.len > 0) unsafe { std.heap.c_allocator.free(alloc_pub); }
        defer if (alloc_priv.len > 0) unsafe { std.heap.c_allocator.free(alloc_priv); }
        let ed_pub_buf: [32]u8 = [0; 32];
        let ed448_pub_buf: [57]u8 = [0; 57];
        let x448_pub_buf: [56]u8 = [0; 56];
        let p256_pub_buf: [65]u8 = [0; 65];
        let p384_pub_buf: [97]u8 = [0; 97];
        let p521_pub_buf: [133]u8 = [0; 133];
        let p521_priv_buf: [66]u8 = [0; 66];
        if (std.mem.startsWith(u8, entry.upper_name, "RSA")) {
            const rsa_kp = rsaGenerateKeyPair(mod_len, pub_exp_slice) orelse {
                return rejectDOMException(ctx, "RSA key generation failed.", "OperationError");
            };
            alloc_pub = rsa_kp.spki;
            alloc_priv = rsa_kp.pkcs8;
            pub_raw = alloc_pub;
            priv_raw = alloc_priv;
        } else if (std.mem.eql(u8, entry.upper_name, "ED25519") && seed.len == 32) {
            let s32: [32]u8 = [0; 32];
            @memcpy(&s32, seed);
            if (kp := std.crypto.sign.Ed25519.KeyPair.generateDeterministic(s32) catch null) {
                ed_pub_buf = kp.public_key.toBytes();
                pub_raw = ed_pub_buf[0..32];
            }
        } else if (std.mem.eql(u8, entry.upper_name, "ED448") && seed.len == 57) {
            if (pk448 := ed448PubFromPriv(seed)) {
                ed448_pub_buf = pk448;
                pub_raw = ed448_pub_buf[0..57];
            }
        } else if (std.mem.eql(u8, entry.upper_name, "X25519") && seed.len == 32) {
            let s32: [32]u8 = [0; 32];
            @memcpy(&s32, seed);
            ed_pub_buf = std.crypto.dh.X25519.recoverPublicKey(s32);
            pub_raw = ed_pub_buf[0..32];
        } else if (std.mem.eql(u8, entry.upper_name, "X448") && seed.len == 56) {
            if (pk_x448 := x448PubFromPriv(seed)) {
                x448_pub_buf = pk_x448;
                pub_raw = x448_pub_buf[0..56];
            }
        } else if (std.mem.eql(u8, entry.upper_name, "ECDSA") || std.mem.eql(u8, entry.upper_name, "ECDH")) {
            if (std.mem.eql(u8, named_curve, "P-256") && seed.len == 32) {
                let s32: [32]u8 = [0; 32];
                @memcpy(&s32, seed);
                if (pt := std.crypto.ecc.P256.basePoint.mul(s32, .big) catch null) {
                    p256_pub_buf = pt.toUncompressedSec1();
                    pub_raw = p256_pub_buf[0..65];
                }
            } else if (std.mem.eql(u8, named_curve, "P-384") && seed.len == 48) {
                let s48: [48]u8 = [0; 48];
                @memcpy(&s48, seed);
                if (pt := std.crypto.ecc.P384.basePoint.mul(s48, .big) catch null) {
                    p384_pub_buf = pt.toUncompressedSec1();
                    pub_raw = p384_pub_buf[0..97];
                }
            } else if (std.mem.eql(u8, named_curve, "P-521")) {
                const kp521 = ecP521Generate() orelse {
                    return rejectDOMException(ctx, "EC P-521 key generation failed.", "OperationError");
                };
                p521_pub_buf = kp521.pub_sec1;
                p521_priv_buf = kp521.priv_scalar;
                pub_raw = p521_pub_buf[0..133];
                priv_raw = p521_priv_buf[0..66];
            }
        } else if (mldsaVariantFromName(entry.upper_name) != 0) {
            const mv = mldsaVariantFromName(entry.upper_name);
            const mkp = mldsaGenerate(mv) orelse {
                return rejectDOMException(ctx, "ML-DSA key generation failed.", "OperationError");
            };
            alloc_pub = mkp.pub_bytes;
            alloc_priv = mkp.priv_bytes;
            pub_raw = alloc_pub;
            priv_raw = alloc_priv;
        } else if (mlkemVariantFromName(entry.upper_name) != 0) {
            const kv = mlkemVariantFromName(entry.upper_name);
            const kkp = mlkemGenerate(kv) orelse {
                return rejectDOMException(ctx, "ML-KEM key generation failed.", "OperationError");
            };
            alloc_pub = kkp.pub_bytes;
            alloc_priv = kkp.priv_bytes;
            pub_raw = alloc_pub;
            priv_raw = alloc_priv;
        }

        const pub_key = createCryptoKeyObj(ctx, 0, true, entry.norm_name, norm_hash, named_curve, key_length, mod_len, pub_exp_slice, pub_usages, pub_raw, "");
        const priv_key = createCryptoKeyObj(ctx, 1, extractable, entry.norm_name, norm_hash, named_curve, key_length, mod_len, pub_exp_slice, priv_usages, priv_raw, "");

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
    const raw_buf = unsafe { std.heap.c_allocator.alloc(u8, raw_len) } catch return rejectTypeError(ctx, "Out of memory");
    defer unsafe { std.heap.c_allocator.free(raw_buf); }
    fillRandom(raw_buf);

    const sk = createCryptoKeyObj(ctx, 2, extractable, entry.norm_name, norm_hash, named_curve, key_length, mod_len, pub_exp_slice, usages_mask, raw_buf, "");
    return makeResolvedPromise(ctx, sk);
}

fn digestByteLen(hash_name: []const u8): usize {
    if (std.mem.eql(u8, hash_name, "SHA-1")) return 20;
    if (std.mem.eql(u8, hash_name, "SHA-384")) return 48;
    if (std.mem.eql(u8, hash_name, "SHA-512")) return 64;
    return 32;
}

fn freeAllocSlice(s: []u8) {
    if (s.len > 0) unsafe { std.heap.c_allocator.free(s); }
}

fn extractPropBytesOpt(ctx: *JSContext, obj: JSValue, prop: [*:0]const u8): (([]u8)?) {
    const v = unsafe { JS_GetPropertyStr(ctx, obj, prop) };
    defer JS_FreeValue(ctx, v);
    if (jsIsUndefined(v) || jsIsNull(v)) return null;
    return webidlExtractBytes(ctx, v, std.heap.c_allocator);
}

fn deriveBitsCore(
    ctx: *JSContext,
    alg_val: JSValue,
    kdata: *CryptoKeyData,
    upper_name: []const u8,
    byte_len: usize,
): ([]u8)? {
    if (alg_val.tag != JS_TAG_OBJECT) {
        * = webidlThrowTypeError(ctx, "Algorithm must be an object.");
        return null;
    }
    const alloc = std.heap.c_allocator;

    if (std.mem.eql(u8, upper_name, "PBKDF2")) {
        const hash_name = extractHashName(ctx, alg_val) orelse return null;
        const salt = extractPropBytesOpt(ctx, alg_val, "salt") orelse {
            * = webidlThrowTypeError(ctx, "PBKDF2 requires a valid 'salt' BufferSource.");
            return null;
        };
        defer freeAllocSlice(salt);

        const iter_v = unsafe { JS_GetPropertyStr(ctx, alg_val, "iterations") };
        defer JS_FreeValue(ctx, iter_v);
        let iter_f: f64 = 0;
        if (JS_ToFloat64(ctx, &iter_f, iter_v) != 0 || !std.math.isFinite(iter_f) || std.math.isNan(iter_f) || iter_f < 1.0) {
            * = webidlThrowDOMException(ctx, "PBKDF2 'iterations' must be a positive integer.", "OperationError");
            return null;
        }
        const iters: u64 = @as(u64, @intFromFloat(@floor(iter_f)));
        if (iters < 1) {
            * = webidlThrowDOMException(ctx, "PBKDF2 'iterations' must be at least 1.", "OperationError");
            return null;
        }
        if (byte_len == 0) return dupeSliceC("");

        const out = unsafe { alloc.alloc(u8, byte_len) } catch {
            * = webidlThrowTypeError(ctx, "Out of memory");
            return null;
        };
        if (!opensslPbkdf2Hmac(hash_name, kdata.raw_bytes, salt, iters, out)) {
            unsafe { alloc.free(out); }
            * = webidlThrowDOMException(ctx, "PBKDF2 key derivation failed.", "OperationError");
            return null;
        }
        return out;
    } else if (std.mem.eql(u8, upper_name, "ARGON2D") ||
        std.mem.eql(u8, upper_name, "ARGON2I") ||
        std.mem.eql(u8, upper_name, "ARGON2ID"))
    {
        const nonce = extractPropBytesOpt(ctx, alg_val, "nonce") orelse {
            * = webidlThrowTypeError(ctx, "Argon2 requires a valid 'nonce' BufferSource.");
            return null;
        };
        defer freeAllocSlice(nonce);

        const par_v = unsafe { JS_GetPropertyStr(ctx, alg_val, "parallelism") };
        defer JS_FreeValue(ctx, par_v);
        let par_f: f64 = 0;
        if (jsIsUndefined(par_v) || JS_ToFloat64(ctx, &par_f, par_v) != 0 || !std.math.isFinite(par_f) || std.math.isNan(par_f) || par_f < 0.0 || par_f > 4294967295.0) {
            * = webidlThrowTypeError(ctx, "Argon2 'parallelism' must be a valid unsigned long.");
            return null;
        }
        const parallelism: u32 = @as(u32, @intFromFloat(@floor(par_f)));
        if (parallelism < 1 || parallelism > 16777215) {
            * = webidlThrowDOMException(ctx, "Argon2 'parallelism' must be between 1 and 16777215.", "OperationError");
            return null;
        }

        const mem_v = unsafe { JS_GetPropertyStr(ctx, alg_val, "memory") };
        defer JS_FreeValue(ctx, mem_v);
        let mem_f: f64 = 0;
        if (jsIsUndefined(mem_v) || JS_ToFloat64(ctx, &mem_f, mem_v) != 0 || !std.math.isFinite(mem_f) || std.math.isNan(mem_f) || mem_f < 0.0 || mem_f > 4294967295.0) {
            * = webidlThrowTypeError(ctx, "Argon2 'memory' must be a valid unsigned long.");
            return null;
        }
        const memory: u32 = @as(u32, @intFromFloat(@floor(mem_f)));
        if (@as(u64, memory) < @as(u64, parallelism) * 8) {
            * = webidlThrowDOMException(ctx, "Argon2 'memory' must be at least 8 * parallelism.", "OperationError");
            return null;
        }

        const pass_v = unsafe { JS_GetPropertyStr(ctx, alg_val, "passes") };
        defer JS_FreeValue(ctx, pass_v);
        let pass_f: f64 = 0;
        if (jsIsUndefined(pass_v) || JS_ToFloat64(ctx, &pass_f, pass_v) != 0 || !std.math.isFinite(pass_f) || std.math.isNan(pass_f) || pass_f < 0.0 || pass_f > 4294967295.0) {
            * = webidlThrowTypeError(ctx, "Argon2 'passes' must be a valid unsigned long.");
            return null;
        }
        const passes: u32 = @as(u32, @intFromFloat(@floor(pass_f)));
        if (passes < 1) {
            * = webidlThrowDOMException(ctx, "Argon2 'passes' must be at least 1.", "OperationError");
            return null;
        }

        let version: u32 = 0x13;
        const ver_v = unsafe { JS_GetPropertyStr(ctx, alg_val, "version") };
        defer JS_FreeValue(ctx, ver_v);
        if (!jsIsUndefined(ver_v)) {
            let ver_f: f64 = 0;
            if (JS_ToFloat64(ctx, &ver_f, ver_v) != 0 || !std.math.isFinite(ver_f) || std.math.isNan(ver_f) || ver_f < 0.0 || ver_f > 255.0) {
                * = webidlThrowTypeError(ctx, "Argon2 'version' must be a valid octet.");
                return null;
            }
            version = @as(u32, @intFromFloat(@floor(ver_f)));
            if (version != 0x13) {
                * = webidlThrowDOMException(ctx, "Unsupported Argon2 version.", "OperationError");
                return null;
            }
        }

        let secret_opt: ([]u8)? = null;
        const sec_v = unsafe { JS_GetPropertyStr(ctx, alg_val, "secretValue") };
        defer JS_FreeValue(ctx, sec_v);
        if (!jsIsUndefined(sec_v)) {
            if (sb := webidlExtractBytes(ctx, sec_v, alloc)) {
                secret_opt = sb;
            } else {
                * = webidlThrowTypeError(ctx, "Argon2 'secretValue' must be a valid BufferSource.");
                return null;
            }
        }
        defer if (s := secret_opt) freeAllocSlice(s);

        let ad_opt: ([]u8)? = null;
        const ad_v = unsafe { JS_GetPropertyStr(ctx, alg_val, "associatedData") };
        defer JS_FreeValue(ctx, ad_v);
        if (!jsIsUndefined(ad_v)) {
            if (ab := webidlExtractBytes(ctx, ad_v, alloc)) {
                ad_opt = ab;
            } else {
                * = webidlThrowTypeError(ctx, "Argon2 'associatedData' must be a valid BufferSource.");
                return null;
            }
        }
        defer if (a := ad_opt) freeAllocSlice(a);

        if (byte_len == 0) return dupeSliceC("");

        const out = unsafe { alloc.alloc(u8, byte_len) } catch {
            * = webidlThrowTypeError(ctx, "Out of memory");
            return null;
        };
        const variant_id: u8 = if (std.mem.eql(u8, upper_name, "ARGON2D"))
            0
        else if (std.mem.eql(u8, upper_name, "ARGON2I"))
            1
        else
            2;
        let empty_u8: [0]u8 = [];
        let secret_slice: []const u8 = empty_u8[0..0];
        if (s := secret_opt) {
            secret_slice = s;
        }
        let ad_slice: []const u8 = empty_u8[0..0];
        if (a := ad_opt) {
            ad_slice = a;
        }

        if (!opensslArgon2Derive(variant_id, kdata.raw_bytes, nonce, parallelism, memory, passes, secret_slice, ad_slice, secret_opt != null, ad_opt != null, version, out)) {
            unsafe { alloc.free(out); }
            * = webidlThrowDOMException(ctx, "Argon2 key derivation failed.", "OperationError");
            return null;
        }
        return out;
    } else if (std.mem.eql(u8, upper_name, "HKDF")) {
        const hash_name = extractHashName(ctx, alg_val) orelse return null;
        const salt = extractPropBytesOpt(ctx, alg_val, "salt") orelse {
            * = webidlThrowTypeError(ctx, "HKDF requires a valid 'salt' BufferSource.");
            return null;
        };
        defer freeAllocSlice(salt);
        const info = extractPropBytesOpt(ctx, alg_val, "info") orelse {
            * = webidlThrowTypeError(ctx, "HKDF requires a valid 'info' BufferSource.");
            return null;
        };
        defer freeAllocSlice(info);

        const hlen = digestByteLen(hash_name);
        if (byte_len > 255 * hlen) {
            * = webidlThrowDOMException(ctx, "HKDF requested length exceeds 255 * HashLen.", "OperationError");
            return null;
        }
        if (byte_len == 0) return dupeSliceC("");

        let prk: [64]u8 = [0; 64];
        const prk_len = hmacSignBytes(hash_name, salt, kdata.raw_bytes, &prk);

        const out = unsafe { alloc.alloc(u8, byte_len) } catch {
            * = webidlThrowTypeError(ctx, "Out of memory");
            return null;
        };
        let expand_buf = unsafe { alloc.alloc(u8, hlen + info.len + 1) } catch {
            unsafe { alloc.free(out); }
            * = webidlThrowTypeError(ctx, "Out of memory");
            return null;
        };
        defer unsafe { alloc.free(expand_buf); }

        let t_prev: [64]u8 = [0; 64];
        let t_len: usize = 0;
        let offset: usize = 0;
        let counter: u8 = 1;
        while (offset < byte_len) : (counter += 1) {
            if (t_len > 0) @memcpy(expand_buf[0..t_len], t_prev[0..t_len]);
            if (info.len > 0) @memcpy(expand_buf[t_len .. t_len + info.len], info);
            expand_buf[t_len + info.len] = counter;
            t_len = hmacSignBytes(hash_name, prk[0..prk_len], expand_buf[0 .. t_len + info.len + 1], &t_prev);
            const take = @min(t_len, byte_len - offset);
            @memcpy(out[offset .. offset + take], t_prev[0..take]);
            offset += take;
        }
        return out;
    } else if (std.mem.eql(u8, upper_name, "X25519") || std.mem.eql(u8, upper_name, "X448") || std.mem.eql(u8, upper_name, "ECDH")) {
        if (kdata.key_type != 1) {
            * = webidlThrowDOMException(ctx, "Base key must be a private key.", "InvalidAccessError");
            return null;
        }
        const pub_v = unsafe { JS_GetPropertyStr(ctx, alg_val, "public") };
        defer JS_FreeValue(ctx, pub_v);
        const pub_ptr = JS_GetOpaque(pub_v, g_crypto_key_class_id);
        if (pub_ptr == null) {
            * = webidlThrowTypeError(ctx, "Algorithm 'public' member must be a CryptoKey.");
            return null;
        }
        const pub_data = unsafe { @as(*CryptoKeyData, @ptrCast(pub_ptr.?)) };
        if (pub_data.key_type != 0) {
            * = webidlThrowDOMException(ctx, "Public key must have type 'public'.", "InvalidAccessError");
            return null;
        }
        if (!std.ascii.eqlIgnoreCase(pub_data.alg_name, kdata.alg_name)) {
            * = webidlThrowDOMException(ctx, "Public key algorithm does not match baseKey algorithm.", "InvalidAccessError");
            return null;
        }
        if (std.mem.eql(u8, upper_name, "X25519")) {
            if (byte_len > 32) {
                * = webidlThrowDOMException(ctx, "Requested X25519 length exceeds 256 bits.", "OperationError");
                return null;
            }
            let priv_slice: []const u8 = kdata.raw_bytes;
            if (priv_slice.len > 32) priv_slice = priv_slice[priv_slice.len - 32 .. priv_slice.len];
            if (priv_slice.len != 32) {
                * = webidlThrowDOMException(ctx, "Invalid X25519 private key.", "OperationError");
                return null;
            }
            let pub_slice: []const u8 = pub_data.raw_bytes;
            if (pub_slice.len == 44) pub_slice = pub_slice[12..44];
            if (pub_slice.len != 32) {
                * = webidlThrowDOMException(ctx, "Invalid X25519 public key.", "OperationError");
                return null;
            }
            let priv32: [32]u8 = [0; 32];
            let pub32: [32]u8 = [0; 32];
            @memcpy(&priv32, priv_slice);
            @memcpy(&pub32, pub_slice);
            const shared = std.crypto.dh.X25519.scalarmult(priv32, pub32) catch {
                * = webidlThrowDOMException(ctx, "X25519 key derivation failed.", "OperationError");
                return null;
            };
            if (byte_len == 0) return dupeSliceC("");
            const out = unsafe { alloc.alloc(u8, byte_len) } catch {
                * = webidlThrowTypeError(ctx, "Out of memory");
                return null;
            };
            @memcpy(out, shared[0..byte_len]);
            return out;
        } else if (std.mem.eql(u8, upper_name, "X448")) {
            if (byte_len > 56) {
                * = webidlThrowDOMException(ctx, "Requested X448 length exceeds 448 bits.", "OperationError");
                return null;
            }
            const shared = x448DeriveBits(kdata.raw_bytes, pub_data.raw_bytes) orelse {
                * = webidlThrowDOMException(ctx, "X448 key derivation failed.", "OperationError");
                return null;
            };
            if (byte_len == 0) return dupeSliceC("");
            const out = unsafe { alloc.alloc(u8, byte_len) } catch {
                * = webidlThrowTypeError(ctx, "Out of memory");
                return null;
            };
            @memcpy(out, shared[0..byte_len]);
            return out;
        } else {
            if (!std.mem.eql(u8, pub_data.named_curve, kdata.named_curve)) {
                * = webidlThrowDOMException(ctx, "ECDH public key curve does not match baseKey curve.", "InvalidAccessError");
                return null;
            }
            if (std.mem.eql(u8, kdata.named_curve, "P-256")) {
                if (byte_len > 32) {
                    * = webidlThrowDOMException(ctx, "Requested P-256 ECDH length exceeds 256 bits.", "OperationError");
                    return null;
                }
                let priv_slice: []const u8 = kdata.raw_bytes;
                if (priv_slice.len != 32) {
                    priv_slice = findEcPkcs8PrivKey(kdata.raw_bytes, 32) orelse {
                        * = webidlThrowDOMException(ctx, "Invalid P-256 private key.", "OperationError");
                        return null;
                    };
                }
                let sec1: []const u8 = pub_data.raw_bytes;
                if (sec1.len == 91) sec1 = sec1[26..91];
                let priv32: [32]u8 = [0; 32];
                @memcpy(&priv32, priv_slice);
                const pt = std.crypto.ecc.P256.fromSec1(sec1) catch {
                    * = webidlThrowDOMException(ctx, "Invalid P-256 public key.", "OperationError");
                    return null;
                };
                const shared_pt = pt.mul(priv32, .big) catch {
                    * = webidlThrowDOMException(ctx, "ECDH P-256 key derivation failed.", "OperationError");
                    return null;
                };
                const uncomp = shared_pt.toUncompressedSec1();
                if (byte_len == 0) return dupeSliceC("");
                const out = unsafe { alloc.alloc(u8, byte_len) } catch {
                    * = webidlThrowTypeError(ctx, "Out of memory");
                    return null;
                };
                @memcpy(out, uncomp[1 .. 1 + byte_len]);
                return out;
            } else if (std.mem.eql(u8, kdata.named_curve, "P-384")) {
                if (byte_len > 48) {
                    * = webidlThrowDOMException(ctx, "Requested P-384 ECDH length exceeds 384 bits.", "OperationError");
                    return null;
                }
                let priv_slice: []const u8 = kdata.raw_bytes;
                if (priv_slice.len != 48) {
                    priv_slice = findEcPkcs8PrivKey(kdata.raw_bytes, 48) orelse {
                        * = webidlThrowDOMException(ctx, "Invalid P-384 private key.", "OperationError");
                        return null;
                    };
                }
                let sec1: []const u8 = pub_data.raw_bytes;
                if (sec1.len == 120) sec1 = sec1[23..120];
                let priv48: [48]u8 = [0; 48];
                @memcpy(&priv48, priv_slice);
                const pt = std.crypto.ecc.P384.fromSec1(sec1) catch {
                    * = webidlThrowDOMException(ctx, "Invalid P-384 public key.", "OperationError");
                    return null;
                };
                const shared_pt = pt.mul(priv48, .big) catch {
                    * = webidlThrowDOMException(ctx, "ECDH P-384 key derivation failed.", "OperationError");
                    return null;
                };
                const uncomp = shared_pt.toUncompressedSec1();
                if (byte_len == 0) return dupeSliceC("");
                const out = unsafe { alloc.alloc(u8, byte_len) } catch {
                    * = webidlThrowTypeError(ctx, "Out of memory");
                    return null;
                };
                @memcpy(out, uncomp[1 .. 1 + byte_len]);
                return out;
            } else if (std.mem.eql(u8, kdata.named_curve, "P-521")) {
                if (byte_len > 66) {
                    * = webidlThrowDOMException(ctx, "Requested P-521 ECDH length exceeds 528 bits.", "OperationError");
                    return null;
                }
                const shared = ecP521DeriveBits(kdata.raw_bytes, pub_data.raw_bytes) orelse {
                    * = webidlThrowDOMException(ctx, "ECDH P-521 key derivation failed.", "OperationError");
                    return null;
                };
                if (byte_len == 0) return dupeSliceC("");
                const out = unsafe { alloc.alloc(u8, byte_len) } catch {
                    * = webidlThrowTypeError(ctx, "Out of memory");
                    return null;
                };
                @memcpy(out, shared[0..byte_len]);
                return out;
            }
            * = webidlThrowDOMException(ctx, "Unsupported ECDH namedCurve.", "NotSupportedError");
            return null;
        }
    }

    * = webidlThrowDOMException(ctx, "Unrecognized or unsupported deriveBits algorithm.", "NotSupportedError");
    return null;
}

// SubtleCrypto.prototype.deriveBits(algorithm, baseKey, optional unsigned long? length = null)
@c fn qjs_subtle_derive_bits(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) {
        return rejectTypeError(ctx, "Failed to execute 'deriveBits' on 'SubtleCrypto': 2 arguments required.");
    }
    const alg_val = unsafe { argv[0] };
    const key_val = unsafe { argv[1] };
    const has_len_arg = argc >= 3;

    const raw_name = extractAlgName(ctx, alg_val) orelse return rejectFromPendingException(ctx);
    defer unsafe { std.heap.c_allocator.free(raw_name); }
    const entry_idx = lookupAlgEntry(raw_name) orelse {
        return rejectDOMException(ctx, "Unrecognized or unsupported deriveBits algorithm.", "NotSupportedError");
    };
    const entry = CRYPTO_GEN_SUPPORTED[entry_idx];

    const kptr = JS_GetOpaque(key_val, g_crypto_key_class_id);
    if (kptr == null) {
        return rejectTypeError(ctx, "Failed to execute 'deriveBits' on 'SubtleCrypto': parameter 2 is not of type 'CryptoKey'.");
    }
    const kdata = unsafe { @as(*CryptoKeyData, @ptrCast(kptr.?)) };
    if ((kdata.usages_mask & USAGE_DERIVE_BITS) == 0) {
        return rejectDOMException(ctx, "Key does not support the 'deriveBits' operation.", "InvalidAccessError");
    }
    if (!std.ascii.eqlIgnoreCase(kdata.alg_name, entry.norm_name)) {
        return rejectDOMException(ctx, "Key algorithm does not match.", "InvalidAccessError");
    }

    const is_dh = std.mem.eql(u8, entry.upper_name, "ECDH") || std.mem.eql(u8, entry.upper_name, "X25519") || std.mem.eql(u8, entry.upper_name, "X448");
    let bit_len: u32 = 0;
    let byte_len: usize = 0;
    let is_len_null_or_undef = !has_len_arg;
    if (has_len_arg) {
        const len_v = unsafe { argv[2] };
        is_len_null_or_undef = jsIsNull(len_v) || jsIsUndefined(len_v);
    }
    if (is_len_null_or_undef) {
        if (!is_dh) {
            return rejectDOMException(ctx, "Failed to execute 'deriveBits' on 'SubtleCrypto': length is required.", "OperationError");
        }
        if (std.mem.eql(u8, entry.upper_name, "X25519")) {
            byte_len = 32;
        } else if (std.mem.eql(u8, entry.upper_name, "X448")) {
            byte_len = 56;
        } else if (std.mem.eql(u8, kdata.named_curve, "P-384")) {
            byte_len = 48;
        } else if (std.mem.eql(u8, kdata.named_curve, "P-521")) {
            byte_len = 66;
        } else {
            byte_len = 32;
        }
    } else {
        const len_v = unsafe { argv[2] };
        // JS_TAG_BIG_INT == -9, JS_TAG_SHORT_BIG_INT == -8 (check < -7)
        if (len_v.tag == -9 || len_v.tag == -8) {
            return rejectTypeError(ctx, "Failed to execute 'deriveBits' on 'SubtleCrypto': length cannot be a BigInt");
        }
        let len_num: f64 = 0;
        if (JS_ToFloat64(ctx, &len_num, len_v) != 0 || !std.math.isFinite(len_num) || std.math.isNan(len_num)) {
            return rejectTypeError(ctx, "Failed to execute 'deriveBits' on 'SubtleCrypto': length must be a finite number");
        }
        // WebIDL [EnforceRange] unsigned long: truncate toward zero, then require 0 <= x <= 2^32 - 1
        const trunc_len = @trunc(len_num);
        if (trunc_len < 0.0 || trunc_len > 4294967295.0) {
            return rejectTypeError(ctx, "Failed to execute 'deriveBits' on 'SubtleCrypto': length is outside the range of an unsigned long.");
        }
        bit_len = @as(u32, @intFromFloat(trunc_len));
        if (!is_dh && (bit_len % 8) != 0) {
            return rejectDOMException(ctx, "Failed to execute 'deriveBits' on 'SubtleCrypto': length must be a multiple of 8.", "OperationError");
        }
        byte_len = if (bit_len == 0) 0 else @as(usize, (bit_len + 7) / 8);
    }

    let derived = deriveBitsCore(ctx, alg_val, kdata, entry.upper_name, byte_len) orelse {
        return rejectFromPendingException(ctx);
    };
    defer freeAllocSlice(derived);
    if (bit_len != 0 && (bit_len % 8) != 0 && derived.len > 0) {
        const rem = bit_len % 8;
        const shift = @as(u3, @intCast(8 - rem));
        const mask = @as(u8, 0xFF) << shift;
        derived[derived.len - 1] &= mask;
    }
    const ab = unsafe { JS_NewArrayBufferCopy(ctx, @ptrCast(derived.ptr), derived.len) };
    return makeResolvedPromise(ctx, ab);
}

fn isValidKeyFormat(fmt: []const u8): bool {
    return std.mem.eql(u8, fmt, "raw") ||
        std.mem.eql(u8, fmt, "pkcs8") ||
        std.mem.eql(u8, fmt, "spki") ||
        std.mem.eql(u8, fmt, "jwk") ||
        std.mem.eql(u8, fmt, "raw-public") ||
        std.mem.eql(u8, fmt, "raw-private") ||
        std.mem.eql(u8, fmt, "raw-seed") ||
        std.mem.eql(u8, fmt, "raw-secret");
}

fn isFormatSupportedForAlg(fmt: []const u8, entry: CryptoAlgEntry): bool {
    if (std.mem.eql(u8, fmt, "jwk")) return true;
    if (!entry.asymmetric) {
        return std.mem.eql(u8, fmt, "raw") || std.mem.eql(u8, fmt, "raw-secret");
    }
    if (std.mem.eql(u8, fmt, "raw-secret")) return false;
    if (std.mem.eql(u8, fmt, "raw")) {
        return std.mem.eql(u8, entry.upper_name, "ECDSA") ||
            std.mem.eql(u8, entry.upper_name, "ECDH") ||
            std.mem.eql(u8, entry.upper_name, "ED25519") ||
            std.mem.eql(u8, entry.upper_name, "X25519") ||
            std.mem.eql(u8, entry.upper_name, "ED448") ||
            std.mem.eql(u8, entry.upper_name, "X448");
    }
    return true;
}

fn validateJwkAlg(jwk_alg: []const u8, entry: CryptoAlgEntry, norm_hash: []const u8, named_curve: []const u8, raw_len: usize): bool {
    if (std.mem.eql(u8, entry.upper_name, "HMAC")) {
        if (std.mem.eql(u8, norm_hash, "SHA-256")) return std.mem.eql(u8, jwk_alg, "HS256");
        if (std.mem.eql(u8, norm_hash, "SHA-384")) return std.mem.eql(u8, jwk_alg, "HS384");
        if (std.mem.eql(u8, norm_hash, "SHA-512")) return std.mem.eql(u8, jwk_alg, "HS512");
        if (std.mem.eql(u8, norm_hash, "SHA-1")) return std.mem.eql(u8, jwk_alg, "HS1");
        return false;
    } else if (std.mem.eql(u8, entry.upper_name, "RSASSA-PKCS1-V1_5")) {
        if (std.mem.eql(u8, norm_hash, "SHA-256")) return std.mem.eql(u8, jwk_alg, "RS256");
        if (std.mem.eql(u8, norm_hash, "SHA-384")) return std.mem.eql(u8, jwk_alg, "RS384");
        if (std.mem.eql(u8, norm_hash, "SHA-512")) return std.mem.eql(u8, jwk_alg, "RS512");
        if (std.mem.eql(u8, norm_hash, "SHA-1")) return std.mem.eql(u8, jwk_alg, "RS1");
        return false;
    } else if (std.mem.eql(u8, entry.upper_name, "RSA-PSS")) {
        if (std.mem.eql(u8, norm_hash, "SHA-256")) return std.mem.eql(u8, jwk_alg, "PS256");
        if (std.mem.eql(u8, norm_hash, "SHA-384")) return std.mem.eql(u8, jwk_alg, "PS384");
        if (std.mem.eql(u8, norm_hash, "SHA-512")) return std.mem.eql(u8, jwk_alg, "PS512");
        if (std.mem.eql(u8, norm_hash, "SHA-1")) return std.mem.eql(u8, jwk_alg, "PS1");
        return false;
    } else if (std.mem.eql(u8, entry.upper_name, "RSA-OAEP")) {
        if (std.mem.eql(u8, norm_hash, "SHA-1")) return std.mem.eql(u8, jwk_alg, "RSA-OAEP");
        if (std.mem.eql(u8, norm_hash, "SHA-256")) return std.mem.eql(u8, jwk_alg, "RSA-OAEP-256");
        if (std.mem.eql(u8, norm_hash, "SHA-384")) return std.mem.eql(u8, jwk_alg, "RSA-OAEP-384");
        if (std.mem.eql(u8, norm_hash, "SHA-512")) return std.mem.eql(u8, jwk_alg, "RSA-OAEP-512");
        return false;
    } else if (std.mem.eql(u8, entry.upper_name, "ECDSA")) {
        if (std.mem.eql(u8, named_curve, "P-256")) return std.mem.eql(u8, jwk_alg, "ES256");
        if (std.mem.eql(u8, named_curve, "P-384")) return std.mem.eql(u8, jwk_alg, "ES384");
        if (std.mem.eql(u8, named_curve, "P-521")) return std.mem.eql(u8, jwk_alg, "ES512");
        return false;
    } else if (std.mem.eql(u8, entry.upper_name, "ED25519") || std.mem.eql(u8, entry.upper_name, "ED448")) {
        return std.mem.eql(u8, jwk_alg, "EdDSA") || std.mem.eql(u8, jwk_alg, entry.norm_name);
    } else if (mldsaVariantFromName(entry.upper_name) != 0 || mlkemVariantFromName(entry.upper_name) != 0) {
        return std.mem.eql(u8, jwk_alg, entry.norm_name);
    } else if (std.mem.eql(u8, entry.upper_name, "AES-GCM")) {
        if (raw_len == 16) return std.mem.eql(u8, jwk_alg, "A128GCM");
        if (raw_len == 24) return std.mem.eql(u8, jwk_alg, "A192GCM");
        if (raw_len == 32) return std.mem.eql(u8, jwk_alg, "A256GCM");
        return false;
    } else if (std.mem.eql(u8, entry.upper_name, "AES-CBC")) {
        if (raw_len == 16) return std.mem.eql(u8, jwk_alg, "A128CBC");
        if (raw_len == 24) return std.mem.eql(u8, jwk_alg, "A192CBC");
        if (raw_len == 32) return std.mem.eql(u8, jwk_alg, "A256CBC");
        return false;
    } else if (std.mem.eql(u8, entry.upper_name, "AES-CTR")) {
        if (raw_len == 16) return std.mem.eql(u8, jwk_alg, "A128CTR");
        if (raw_len == 24) return std.mem.eql(u8, jwk_alg, "A192CTR");
        if (raw_len == 32) return std.mem.eql(u8, jwk_alg, "A256CTR");
        return false;
    } else if (std.mem.eql(u8, entry.upper_name, "AES-KW")) {
        if (raw_len == 16) return std.mem.eql(u8, jwk_alg, "A128KW");
        if (raw_len == 24) return std.mem.eql(u8, jwk_alg, "A192KW");
        if (raw_len == 32) return std.mem.eql(u8, jwk_alg, "A256KW");
        return false;
    }
    return true;
}

fn validateImportJwk(
    ctx: *JSContext,
    key_data: JSValue,
    entry: CryptoAlgEntry,
    norm_hash: []const u8,
    named_curve: []const u8,
    usages_mask: u16,
    raw_len: usize,
): bool {
    const kty_v = unsafe { JS_GetPropertyStr(ctx, key_data, "kty") };
    defer JS_FreeValue(ctx, kty_v);
    if (kty_v.tag != JS_TAG_STRING) {
        * = webidlThrowDOMException(ctx, "Missing or invalid JWK 'kty'.", "DataError");
        return false;
    }
    const kty_s = jsValToAllocString(ctx, kty_v) orelse {
        * = webidlThrowDOMException(ctx, "Invalid JWK 'kty'.", "DataError");
        return false;
    };
    defer unsafe { std.heap.c_allocator.free(kty_s); }

    if (!entry.asymmetric) {
        if (!std.mem.eql(u8, kty_s, "oct")) {
            * = webidlThrowDOMException(ctx, "JWK 'kty' must be 'oct'.", "DataError");
            return false;
        }
    } else if (std.mem.eql(u8, entry.upper_name, "ECDSA") || std.mem.eql(u8, entry.upper_name, "ECDH")) {
        if (!std.mem.eql(u8, kty_s, "EC")) {
            * = webidlThrowDOMException(ctx, "JWK 'kty' must be 'EC'.", "DataError");
            return false;
        }
        const crv_v = unsafe { JS_GetPropertyStr(ctx, key_data, "crv") };
        defer JS_FreeValue(ctx, crv_v);
        if (crv_v.tag != JS_TAG_STRING) {
            * = webidlThrowDOMException(ctx, "Missing JWK 'crv'.", "DataError");
            return false;
        }
        const crv_s = jsValToAllocString(ctx, crv_v) orelse {
            * = webidlThrowDOMException(ctx, "Invalid JWK 'crv'.", "DataError");
            return false;
        };
        defer unsafe { std.heap.c_allocator.free(crv_s); }
        if (!std.mem.eql(u8, crv_s, named_curve)) {
            * = webidlThrowDOMException(ctx, "JWK 'crv' does not match algorithm namedCurve.", "DataError");
            return false;
        }
    } else if (std.mem.eql(u8, entry.upper_name, "ED25519") || std.mem.eql(u8, entry.upper_name, "X25519") ||
               std.mem.eql(u8, entry.upper_name, "ED448") || std.mem.eql(u8, entry.upper_name, "X448")) {
        if (!std.mem.eql(u8, kty_s, "OKP")) {
            * = webidlThrowDOMException(ctx, "JWK 'kty' must be 'OKP'.", "DataError");
            return false;
        }
        const crv_v = unsafe { JS_GetPropertyStr(ctx, key_data, "crv") };
        defer JS_FreeValue(ctx, crv_v);
        if (crv_v.tag != JS_TAG_STRING) {
            * = webidlThrowDOMException(ctx, "Missing JWK 'crv'.", "DataError");
            return false;
        }
        const crv_s = jsValToAllocString(ctx, crv_v) orelse {
            * = webidlThrowDOMException(ctx, "Invalid JWK 'crv'.", "DataError");
            return false;
        };
        defer unsafe { std.heap.c_allocator.free(crv_s); }
        if (!std.mem.eql(u8, crv_s, entry.norm_name)) {
            * = webidlThrowDOMException(ctx, "JWK 'crv' does not match algorithm.", "DataError");
            return false;
        }
    } else if (std.mem.startsWith(u8, entry.upper_name, "RSA")) {
        if (!std.mem.eql(u8, kty_s, "RSA")) {
            * = webidlThrowDOMException(ctx, "JWK 'kty' must be 'RSA'.", "DataError");
            return false;
        }
    } else if (mldsaVariantFromName(entry.upper_name) != 0 || mlkemVariantFromName(entry.upper_name) != 0) {
        if (!std.mem.eql(u8, kty_s, "AKP")) {
            * = webidlThrowDOMException(ctx, "JWK 'kty' must be 'AKP'.", "DataError");
            return false;
        }
    }

    const use_v = unsafe { JS_GetPropertyStr(ctx, key_data, "use") };
    defer JS_FreeValue(ctx, use_v);
    if (!jsIsUndefined(use_v)) {
        if (use_v.tag != JS_TAG_STRING) {
            * = webidlThrowDOMException(ctx, "Invalid JWK 'use'.", "DataError");
            return false;
        }
        const use_s = jsValToAllocString(ctx, use_v) orelse {
            * = webidlThrowDOMException(ctx, "Invalid JWK 'use'.", "DataError");
            return false;
        };
        defer unsafe { std.heap.c_allocator.free(use_s); }
        if (std.mem.eql(u8, use_s, "sig")) {
            if ((usages_mask & ~(USAGE_SIGN | USAGE_VERIFY)) != 0) {
                * = webidlThrowDOMException(ctx, "JWK 'use' is 'sig' but requested usages are incompatible.", "DataError");
                return false;
            }
        } else if (std.mem.eql(u8, use_s, "enc")) {
            const enc_allowed: u16 = USAGE_ENCRYPT | USAGE_DECRYPT | USAGE_WRAP_KEY | USAGE_UNWRAP_KEY | USAGE_DERIVE_KEY | USAGE_DERIVE_BITS;
            if ((usages_mask & ~enc_allowed) != 0) {
                * = webidlThrowDOMException(ctx, "JWK 'use' is 'enc' but requested usages are incompatible.", "DataError");
                return false;
            }
        } else {
            * = webidlThrowDOMException(ctx, "Unrecognized JWK 'use' value.", "DataError");
            return false;
        }
    }

    const ops_v = unsafe { JS_GetPropertyStr(ctx, key_data, "key_ops") };
    defer JS_FreeValue(ctx, ops_v);
    if (!jsIsUndefined(ops_v)) {
        if (!JS_IsArray(ops_v)) {
            * = webidlThrowDOMException(ctx, "JWK 'key_ops' must be an array.", "DataError");
            return false;
        }
        const len_v = unsafe { JS_GetPropertyStr(ctx, ops_v, "length") };
        let len_i: i64 = 0;
        * = JS_ToInt64(ctx, &len_i, len_v);
        JS_FreeValue(ctx, len_v);
        let ops_mask: u16 = 0;
        let i: u32 = 0;
        while (@as(i64, i) < len_i) : (i += 1) {
            const elem = JS_GetPropertyUint32(ctx, ops_v, i);
            defer JS_FreeValue(ctx, elem);
            if (elem.tag != JS_TAG_STRING) {
                * = webidlThrowDOMException(ctx, "JWK 'key_ops' elements must be strings.", "DataError");
                return false;
            }
            const op_s = jsValToAllocString(ctx, elem) orelse {
                * = webidlThrowDOMException(ctx, "Invalid JWK 'key_ops' element.", "DataError");
                return false;
            };
            defer unsafe { std.heap.c_allocator.free(op_s); }
            const bit = usageNameToBit(op_s);
            if (bit == 0) {
                * = webidlThrowDOMException(ctx, "Unrecognized usage in JWK 'key_ops'.", "DataError");
                return false;
            }
            ops_mask |= bit;
        }
        if ((usages_mask & ~ops_mask) != 0) {
            * = webidlThrowDOMException(ctx, "Requested usages are not permitted by JWK 'key_ops'.", "DataError");
            return false;
        }
    }

    if (!std.mem.eql(u8, entry.upper_name, "X25519") && !std.mem.eql(u8, entry.upper_name, "X448")) {
        const alg_v = unsafe { JS_GetPropertyStr(ctx, key_data, "alg") };
        defer JS_FreeValue(ctx, alg_v);
        if (!jsIsUndefined(alg_v)) {
            if (alg_v.tag != JS_TAG_STRING) {
                * = webidlThrowDOMException(ctx, "Invalid JWK 'alg'.", "DataError");
                return false;
            }
            const alg_s = jsValToAllocString(ctx, alg_v) orelse {
                * = webidlThrowDOMException(ctx, "Invalid JWK 'alg'.", "DataError");
                return false;
            };
            defer unsafe { std.heap.c_allocator.free(alg_s); }
            if (!validateJwkAlg(alg_s, entry, norm_hash, named_curve, raw_len)) {
                * = webidlThrowDOMException(ctx, "JWK 'alg' does not match algorithm parameters.", "DataError");
                return false;
            }
        }
    }

    return true;
}

// SubtleCrypto.prototype.importKey(format, keyData, algorithm, extractable, keyUsages)
@c fn qjs_subtle_import_key(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 5) {
        return rejectTypeError(ctx, "Failed to execute 'importKey' on 'SubtleCrypto': 5 arguments required.");
    }
    const fmt = jsValToAllocString(ctx, unsafe { argv[0] }) orelse return rejectTypeError(ctx, "Invalid format.");
    defer unsafe { std.heap.c_allocator.free(fmt); }
    if (!isValidKeyFormat(fmt)) {
        return rejectTypeError(ctx, "Invalid key format.");
    }
    const key_data = unsafe { argv[1] };
    const alg_val = unsafe { argv[2] };
    const extractable = jsToBool(ctx, unsafe { argv[3] });
    const usages_mask = parseUsagesMask(ctx, unsafe { argv[4] });

    const raw_name = extractAlgName(ctx, alg_val) orelse return rejectFromPendingException(ctx);
    defer unsafe { std.heap.c_allocator.free(raw_name); }
    const entry_idx = lookupAlgEntry(raw_name) orelse {
        return rejectDOMException(ctx, "Unrecognized or unsupported importKey algorithm.", "NotSupportedError");
    };
    const entry = CRYPTO_GEN_SUPPORTED[entry_idx];
    if (!isFormatSupportedForAlg(fmt, entry)) {
        return rejectDOMException(ctx, "Key format is not supported for this algorithm.", "NotSupportedError");
    }

    let key_type: u8 = 2; // secret
    if (std.mem.eql(u8, fmt, "spki") || std.mem.eql(u8, fmt, "raw-public") || (std.mem.eql(u8, fmt, "raw") && entry.asymmetric)) {
        key_type = 0;
    } else if (std.mem.eql(u8, fmt, "pkcs8") || std.mem.eql(u8, fmt, "raw-private") || std.mem.eql(u8, fmt, "raw-seed")) {
        key_type = 1;
    } else if (std.mem.eql(u8, fmt, "jwk")) {
        if (key_data.tag != JS_TAG_OBJECT || JS_IsArray(key_data)) {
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
            defer if (rhn.len > 0) unsafe { std.heap.c_allocator.free(rhn); }
            if (nh := normalizeDigestName(rhn)) {
                norm_hash = nh;
            }
        }
    }

    let named_curve: []u8 = [];
    defer if (named_curve.len > 0) unsafe { std.heap.c_allocator.free(named_curve); }
    if (alg_val.tag == JS_TAG_OBJECT) {
        const ncv = unsafe { JS_GetPropertyStr(ctx, alg_val, "namedCurve") };
        if (!jsIsUndefined(ncv) && !jsIsNull(ncv)) {
            named_curve = jsValToAllocString(ctx, ncv) orelse dupeSliceC("");
        }
        JS_FreeValue(ctx, ncv);
    }
    if (std.mem.eql(u8, entry.upper_name, "ECDSA") || std.mem.eql(u8, entry.upper_name, "ECDH")) {
        if (named_curve.len == 0) {
            return rejectTypeError(ctx, "EC algorithm requires 'namedCurve'.");
        }
        if (!std.mem.eql(u8, named_curve, "P-256") && !std.mem.eql(u8, named_curve, "P-384") && !std.mem.eql(u8, named_curve, "P-521")) {
            return rejectDOMException(ctx, "Unsupported namedCurve.", "NotSupportedError");
        }
    }

    let raw_bytes: []u8 = [];
    defer if (raw_bytes.len > 0) unsafe { std.heap.c_allocator.free(raw_bytes); }
    let jwk_json: []u8 = [];
    defer if (jwk_json.len > 0) unsafe { std.heap.c_allocator.free(jwk_json); }
    let mod_len: i64 = -1;
    let pub_exp_slice: []u8 = [];
    defer if (pub_exp_slice.len > 0) unsafe { std.heap.c_allocator.free(pub_exp_slice); }

    if (std.mem.eql(u8, fmt, "jwk")) {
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

        let ks_opt: ([]u8)? = null;
        if (!jsIsUndefined(kv) && !jsIsNull(kv)) {
            ks_opt = jsValToAllocString(ctx, kv);
        } else if (key_type == 1 && !jsIsUndefined(dv) && !jsIsNull(dv)) {
            ks_opt = jsValToAllocString(ctx, dv);
        } else if (key_type == 1 && !jsIsUndefined(privv) && !jsIsNull(privv)) {
            ks_opt = jsValToAllocString(ctx, privv);
        } else if (!jsIsUndefined(xv) && !jsIsNull(xv)) {
            ks_opt = jsValToAllocString(ctx, xv);
        } else if (!jsIsUndefined(pubv) && !jsIsNull(pubv)) {
            ks_opt = jsValToAllocString(ctx, pubv);
        } else if (!jsIsUndefined(dv) && !jsIsNull(dv)) {
            ks_opt = jsValToAllocString(ctx, dv);
        } else if (!jsIsUndefined(privv) && !jsIsNull(privv)) {
            ks_opt = jsValToAllocString(ctx, privv);
        }
        if (ks := ks_opt) {
            defer unsafe { std.heap.c_allocator.free(ks); }
            if (dec_buf := b64UrlDecodeAlloc(ks)) {
                raw_bytes = dec_buf;
            }
        }
        if (!entry.asymmetric) {
            if (kv.tag != JS_TAG_STRING || raw_bytes.len == 0) {
                return rejectDOMException(ctx, "Missing or invalid JWK 'k'.", "DataError");
            }
        }
        if (!validateImportJwk(ctx, key_data, entry, norm_hash, named_curve, usages_mask, raw_bytes.len)) {
            return rejectFromPendingException(ctx);
        }
        if (std.mem.eql(u8, entry.upper_name, "ED25519") || std.mem.eql(u8, entry.upper_name, "X25519") ||
            std.mem.eql(u8, entry.upper_name, "ED448") || std.mem.eql(u8, entry.upper_name, "X448")) {
            const exp_len: usize = if (std.mem.eql(u8, entry.upper_name, "ED448")) 57 else (if (std.mem.eql(u8, entry.upper_name, "X448")) 56 else 32);
            if (xv.tag != JS_TAG_STRING) {
                return rejectDOMException(ctx, "Missing or invalid OKP JWK x.", "DataError");
            }
            const xs = jsValToAllocString(ctx, xv) orelse return rejectDOMException(ctx, "Missing or invalid OKP JWK x.", "DataError");
            defer unsafe { std.heap.c_allocator.free(xs); }
            const xdec = b64UrlDecodeAlloc(xs) orelse return rejectDOMException(ctx, "Missing or invalid OKP JWK x.", "DataError");
            defer unsafe { std.heap.c_allocator.free(xdec); }
            if (xdec.len != exp_len) {
                return rejectDOMException(ctx, "Missing or invalid OKP JWK x.", "DataError");
            }
            if (key_type == 1 && dv.tag != JS_TAG_STRING) {
                return rejectDOMException(ctx, "Invalid OKP JWK d.", "DataError");
            }
            if (dv.tag == JS_TAG_STRING) {
                const ds = jsValToAllocString(ctx, dv) orelse return rejectDOMException(ctx, "Invalid OKP JWK d length.", "DataError");
                defer unsafe { std.heap.c_allocator.free(ds); }
                const ddec = b64UrlDecodeAlloc(ds) orelse return rejectDOMException(ctx, "Invalid OKP JWK d length.", "DataError");
                defer unsafe { std.heap.c_allocator.free(ddec); }
                if (ddec.len != exp_len) {
                    return rejectDOMException(ctx, "Invalid OKP JWK d length.", "DataError");
                }
                if (std.mem.eql(u8, entry.upper_name, "ED25519")) {
                    let s32: [32]u8 = [0; 32];
                    @memcpy(&s32, ddec);
                    const kp = std.crypto.sign.Ed25519.KeyPair.generateDeterministic(s32) catch {
                        return rejectDOMException(ctx, "Invalid Ed25519 private key.", "DataError");
                    };
                    const pk32 = kp.public_key.toBytes();
                    if (!std.mem.eql(u8, &pk32, xdec)) {
                        return rejectDOMException(ctx, "OKP JWK x does not match d.", "DataError");
                    }
                } else if (std.mem.eql(u8, entry.upper_name, "X25519")) {
                    let s32: [32]u8 = [0; 32];
                    @memcpy(&s32, ddec);
                    const pk32 = std.crypto.dh.X25519.recoverPublicKey(s32);
                    if (!std.mem.eql(u8, &pk32, xdec)) {
                        return rejectDOMException(ctx, "OKP JWK x does not match d.", "DataError");
                    }
                } else if (std.mem.eql(u8, entry.upper_name, "ED448")) {
                    const pk448 = ed448PubFromPriv(ddec) orelse {
                        return rejectDOMException(ctx, "Invalid Ed448 private key.", "DataError");
                    };
                    if (!std.mem.eql(u8, &pk448, xdec)) {
                        return rejectDOMException(ctx, "OKP JWK x does not match d.", "DataError");
                    }
                } else if (std.mem.eql(u8, entry.upper_name, "X448")) {
                    const pk56 = x448PubFromPriv(ddec) orelse {
                        return rejectDOMException(ctx, "Invalid X448 private key.", "DataError");
                    };
                    if (!std.mem.eql(u8, &pk56, xdec)) {
                        return rejectDOMException(ctx, "OKP JWK x does not match d.", "DataError");
                    }
                }
            }
        } else if (std.mem.startsWith(u8, entry.upper_name, "RSA")) {
            const j_n = extractJwkB64Prop(ctx, key_data, "n") orelse return rejectDOMException(ctx, "Missing RSA JWK 'n'.", "DataError");
            defer unsafe { std.heap.c_allocator.free(j_n); }
            const j_e = extractJwkB64Prop(ctx, key_data, "e") orelse return rejectDOMException(ctx, "Missing RSA JWK 'e'.", "DataError");
            defer unsafe { std.heap.c_allocator.free(j_e); }
            const j_d = extractJwkB64Prop(ctx, key_data, "d") orelse dupeSliceC("");
            defer if (j_d.len > 0) unsafe { std.heap.c_allocator.free(j_d); }
            const j_p = extractJwkB64Prop(ctx, key_data, "p") orelse dupeSliceC("");
            defer if (j_p.len > 0) unsafe { std.heap.c_allocator.free(j_p); }
            const j_q = extractJwkB64Prop(ctx, key_data, "q") orelse dupeSliceC("");
            defer if (j_q.len > 0) unsafe { std.heap.c_allocator.free(j_q); }
            const j_dp = extractJwkB64Prop(ctx, key_data, "dp") orelse dupeSliceC("");
            defer if (j_dp.len > 0) unsafe { std.heap.c_allocator.free(j_dp); }
            const j_dq = extractJwkB64Prop(ctx, key_data, "dq") orelse dupeSliceC("");
            defer if (j_dq.len > 0) unsafe { std.heap.c_allocator.free(j_dq); }
            const j_qi = extractJwkB64Prop(ctx, key_data, "qi") orelse dupeSliceC("");
            defer if (j_qi.len > 0) unsafe { std.heap.c_allocator.free(j_qi); }
            const rsa_der_opt = rsaFromJwkParams(j_n, j_e, j_d, j_p, j_q, j_dp, j_dq, j_qi);
            if (rsa_der_opt == null) {
                return rejectDOMException(ctx, "Invalid RSA JWK parameters.", "DataError");
            }
            const rsa_der = rsa_der_opt.?;
            if (raw_bytes.len > 0) unsafe { std.heap.c_allocator.free(raw_bytes); }
            raw_bytes = rsa_der;
            if (info := rsaInspectDer(raw_bytes, key_type == 1)) {
                mod_len = info.mod_bits;
                pub_exp_slice = info.pub_exp;
            }
        } else if (std.mem.eql(u8, entry.upper_name, "ECDSA") || std.mem.eql(u8, entry.upper_name, "ECDH")) {
            const clen: usize = if (std.mem.eql(u8, named_curve, "P-521")) 66 else (if (std.mem.eql(u8, named_curve, "P-384")) 48 else 32);
            if (key_type == 0) {
                const j_x = extractJwkB64Prop(ctx, key_data, "x") orelse return rejectDOMException(ctx, "Missing EC JWK 'x'.", "DataError");
                defer unsafe { std.heap.c_allocator.free(j_x); }
                const j_y = extractJwkB64Prop(ctx, key_data, "y") orelse return rejectDOMException(ctx, "Missing EC JWK 'y'.", "DataError");
                defer unsafe { std.heap.c_allocator.free(j_y); }
                if (j_x.len > clen || j_y.len > clen) {
                    return rejectDOMException(ctx, "Invalid EC JWK coordinate length.", "DataError");
                }
                const sec1_len = 1 + 2 * clen;
                let sec1 = unsafe { std.heap.c_allocator.alloc(u8, sec1_len) } catch return rejectTypeError(ctx, "Out of memory");
                @memset(sec1, 0);
                sec1[0] = 0x04;
                @memcpy(sec1[1 + (clen - j_x.len) .. 1 + clen], j_x);
                @memcpy(sec1[1 + clen + (clen - j_y.len) .. sec1_len], j_y);
                if (raw_bytes.len > 0) unsafe { std.heap.c_allocator.free(raw_bytes); }
                raw_bytes = sec1;
            } else {
                const j_d = extractJwkB64Prop(ctx, key_data, "d") orelse return rejectDOMException(ctx, "Missing EC JWK 'd'.", "DataError");
                defer unsafe { std.heap.c_allocator.free(j_d); }
                const j_x = extractJwkB64Prop(ctx, key_data, "x") orelse return rejectDOMException(ctx, "Missing EC JWK 'x'.", "DataError");
                defer unsafe { std.heap.c_allocator.free(j_x); }
                const j_y = extractJwkB64Prop(ctx, key_data, "y") orelse return rejectDOMException(ctx, "Missing EC JWK 'y'.", "DataError");
                defer unsafe { std.heap.c_allocator.free(j_y); }
                if (j_d.len != clen || j_x.len != clen || j_y.len != clen) {
                    return rejectDOMException(ctx, "Invalid EC JWK coordinate or scalar length.", "DataError");
                }
                if (std.mem.eql(u8, named_curve, "P-256")) {
                    let s32: [32]u8 = [0; 32];
                    @memcpy(&s32, j_d[0..32]);
                    const pt = std.crypto.ecc.P256.basePoint.mul(s32, .big) catch {
                        return rejectDOMException(ctx, "Invalid EC JWK 'd'.", "DataError");
                    };
                    const sec1 = pt.toUncompressedSec1();
                    if (!std.mem.eql(u8, sec1[1..33], j_x) || !std.mem.eql(u8, sec1[33..65], j_y)) {
                        return rejectDOMException(ctx, "EC JWK 'x'/'y' do not match 'd'.", "DataError");
                    }
                } else if (std.mem.eql(u8, named_curve, "P-384")) {
                    let s48: [48]u8 = [0; 48];
                    @memcpy(&s48, j_d[0..48]);
                    const pt = std.crypto.ecc.P384.basePoint.mul(s48, .big) catch {
                        return rejectDOMException(ctx, "Invalid EC JWK 'd'.", "DataError");
                    };
                    const sec1 = pt.toUncompressedSec1();
                    if (!std.mem.eql(u8, sec1[1..49], j_x) || !std.mem.eql(u8, sec1[49..97], j_y)) {
                        return rejectDOMException(ctx, "EC JWK 'x'/'y' do not match 'd'.", "DataError");
                    }
                } else if (std.mem.eql(u8, named_curve, "P-521")) {
                    const info = ecP521PrivateInfo(j_d) orelse {
                        return rejectDOMException(ctx, "Invalid EC JWK 'd'.", "DataError");
                    };
                    if (!std.mem.eql(u8, info.pub_sec1[1..67], j_x) || !std.mem.eql(u8, info.pub_sec1[67..133], j_y)) {
                        return rejectDOMException(ctx, "EC JWK 'x'/'y' do not match 'd'.", "DataError");
                    }
                }
                const dup_d = dupeSliceC(j_d);
                if (raw_bytes.len > 0) unsafe { std.heap.c_allocator.free(raw_bytes); }
                raw_bytes = dup_d;
            }
        }
    } else {
        const extracted = webidlExtractBytes(ctx, key_data, std.heap.c_allocator);
        if (extracted == null) {
            return rejectTypeError(ctx, "Invalid keyData: expected BufferSource.");
        }
        raw_bytes = extracted.?;
    }

    if ((std.mem.eql(u8, fmt, "raw") || std.mem.eql(u8, fmt, "raw-public") || std.mem.eql(u8, fmt, "raw-private") || std.mem.eql(u8, fmt, "raw-seed")) && raw_bytes.len > 0) {
        const rlen = raw_bytes.len;
        if (std.mem.eql(u8, entry.upper_name, "ECDSA") || std.mem.eql(u8, entry.upper_name, "ECDH")) {
            if (std.mem.eql(u8, fmt, "raw")) {
                const ok = if (std.mem.eql(u8, named_curve, "P-521")) (rlen == 133 || rlen == 67)
                    else if (std.mem.eql(u8, named_curve, "P-384")) (rlen == 97 || rlen == 49)
                    else (rlen == 65 || rlen == 33);
                if (!ok) return rejectDOMException(ctx, "Invalid EC raw key length.", "DataError");
                if (std.mem.eql(u8, named_curve, "P-256")) {
                    const uncomp = ecDecompressP256(raw_bytes) orelse return rejectDOMException(ctx, "Invalid EC P-256 point.", "DataError");
                    if (rlen == 33) {
                        const dup = dupeSliceC(&uncomp);
                        unsafe { std.heap.c_allocator.free(raw_bytes); }
                        raw_bytes = dup;
                    }
                } else if (std.mem.eql(u8, named_curve, "P-384")) {
                    const uncomp = ecDecompressP384(raw_bytes) orelse return rejectDOMException(ctx, "Invalid EC P-384 point.", "DataError");
                    if (rlen == 49) {
                        const dup = dupeSliceC(&uncomp);
                        unsafe { std.heap.c_allocator.free(raw_bytes); }
                        raw_bytes = dup;
                    }
                } else if (std.mem.eql(u8, named_curve, "P-521")) {
                    const uncomp = ecP521DecompressPoint(raw_bytes) orelse return rejectDOMException(ctx, "Invalid EC P-521 point.", "DataError");
                    if (rlen == 67) {
                        const dup = dupeSliceC(&uncomp);
                        unsafe { std.heap.c_allocator.free(raw_bytes); }
                        raw_bytes = dup;
                    }
                }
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
                const ok = if (std.mem.eql(u8, named_curve, "P-521")) (rlen == 158 || rlen == 90)
                    else if (std.mem.eql(u8, named_curve, "P-384")) (rlen == 120 || rlen == 72)
                    else (rlen == 91 || rlen == 59);
                if (!ok) return rejectDOMException(ctx, "Invalid EC SPKI key length.", "DataError");
                if (std.mem.eql(u8, named_curve, "P-256") && rlen == 59) {
                    const uncomp = ecDecompressP256(raw_bytes[26..59]) orelse return rejectDOMException(ctx, "Invalid EC P-256 SPKI point.", "DataError");
                    const dup = dupeSliceC(&uncomp);
                    unsafe { std.heap.c_allocator.free(raw_bytes); }
                    raw_bytes = dup;
                } else if (std.mem.eql(u8, named_curve, "P-384") && rlen == 72) {
                    const uncomp = ecDecompressP384(raw_bytes[23..72]) orelse return rejectDOMException(ctx, "Invalid EC P-384 SPKI point.", "DataError");
                    const dup = dupeSliceC(&uncomp);
                    unsafe { std.heap.c_allocator.free(raw_bytes); }
                    raw_bytes = dup;
                } else if (std.mem.eql(u8, named_curve, "P-521") && (rlen == 158 || rlen == 90)) {
                    const uncomp = ecP521PublicFromSpki(raw_bytes) orelse return rejectDOMException(ctx, "Invalid EC P-521 SPKI point.", "DataError");
                    const dup = dupeSliceC(&uncomp);
                    unsafe { std.heap.c_allocator.free(raw_bytes); }
                    raw_bytes = dup;
                }
            } else if (std.mem.eql(u8, fmt, "pkcs8")) {
                if (!validateEcPkcs8Der(raw_bytes, named_curve)) {
                    return rejectDOMException(ctx, "Invalid EC PKCS8 key.", "DataError");
                }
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
        } else if (std.mem.startsWith(u8, entry.upper_name, "RSA")) {
            const is_priv = std.mem.eql(u8, fmt, "pkcs8");
            const info = rsaInspectDer(raw_bytes, is_priv) orelse {
                return rejectDOMException(ctx, "Invalid RSA key data.", "DataError");
            };
            mod_len = info.mod_bits;
            pub_exp_slice = info.pub_exp;
        }
    }

    if (mldsaVariantFromName(entry.upper_name) != 0 && raw_bytes.len > 0) {
        const mv = mldsaVariantFromName(entry.upper_name);
        if (std.mem.eql(u8, fmt, "raw-public") && raw_bytes.len != mldsaPubLen(mv)) {
            return rejectDOMException(ctx, "Invalid ML-DSA public key length.", "DataError");
        } else if (std.mem.eql(u8, fmt, "raw-private") && raw_bytes.len != mldsaPrivLen(mv)) {
            return rejectDOMException(ctx, "Invalid ML-DSA private key length.", "DataError");
        } else if (std.mem.eql(u8, fmt, "raw-seed") && raw_bytes.len != 32) {
            return rejectDOMException(ctx, "Invalid ML-DSA seed length.", "DataError");
        } else if (std.mem.eql(u8, fmt, "spki")) {
            const pk = mldsaExtractRawFromSpki(mv, raw_bytes) orelse return rejectDOMException(ctx, "Invalid ML-DSA SPKI key.", "DataError");
            const dup = dupeSliceC(pk);
            unsafe { std.heap.c_allocator.free(raw_bytes); }
            raw_bytes = dup;
        } else if (std.mem.eql(u8, fmt, "pkcs8")) {
            const sk = mldsaExtractRawFromPkcs8(mv, raw_bytes) orelse return rejectDOMException(ctx, "Invalid ML-DSA PKCS8 key.", "DataError");
            const dup = dupeSliceC(sk);
            unsafe { std.heap.c_allocator.free(raw_bytes); }
            raw_bytes = dup;
        }
    } else if (mlkemVariantFromName(entry.upper_name) != 0 && raw_bytes.len > 0) {
        const kv = mlkemVariantFromName(entry.upper_name);
        if (std.mem.eql(u8, fmt, "raw-public")) {
            if (raw_bytes.len != mlkemPubLen(kv) || !mlkemValidatePub(kv, raw_bytes)) {
                return rejectDOMException(ctx, "Invalid ML-KEM public key.", "DataError");
            }
        } else if (std.mem.eql(u8, fmt, "raw-private") && raw_bytes.len != mlkemPrivLen(kv)) {
            return rejectDOMException(ctx, "Invalid ML-KEM private key length.", "DataError");
        } else if (std.mem.eql(u8, fmt, "raw-seed") && raw_bytes.len != 64) {
            return rejectDOMException(ctx, "Invalid ML-KEM seed length.", "DataError");
        } else if (std.mem.eql(u8, fmt, "spki")) {
            const pk = mlkemExtractRawFromSpki(kv, raw_bytes) orelse return rejectDOMException(ctx, "Invalid ML-KEM SPKI key.", "DataError");
            if (!mlkemValidatePub(kv, pk)) {
                return rejectDOMException(ctx, "Invalid ML-KEM SPKI public key.", "DataError");
            }
            const dup = dupeSliceC(pk);
            unsafe { std.heap.c_allocator.free(raw_bytes); }
            raw_bytes = dup;
        } else if (std.mem.eql(u8, fmt, "pkcs8")) {
            const sk = mlkemExtractRawFromPkcs8(kv, raw_bytes) orelse return rejectDOMException(ctx, "Invalid ML-KEM PKCS8 key.", "DataError");
            const dup = dupeSliceC(sk);
            unsafe { std.heap.c_allocator.free(raw_bytes); }
            raw_bytes = dup;
        } else if (std.mem.eql(u8, fmt, "jwk")) {
            if (key_type == 0) {
                if (raw_bytes.len != mlkemPubLen(kv) || !mlkemValidatePub(kv, raw_bytes)) {
                    return rejectDOMException(ctx, "Invalid ML-KEM JWK 'pub'.", "DataError");
                }
            } else if (raw_bytes.len != 64 && raw_bytes.len != mlkemPrivLen(kv)) {
                return rejectDOMException(ctx, "Invalid ML-KEM JWK 'priv'.", "DataError");
            }
        }
    }

    let key_length: i64 = -1;
    if (raw_bytes.len > 0 && (std.mem.startsWith(u8, entry.upper_name, "AES-") || std.mem.eql(u8, entry.upper_name, "HMAC") || std.mem.startsWith(u8, entry.upper_name, "KMAC"))) {
        if (!std.mem.eql(u8, entry.upper_name, "AES-OCB") || std.mem.eql(u8, fmt, "raw-secret") || std.mem.eql(u8, fmt, "raw") || std.mem.eql(u8, fmt, "jwk")) {
            key_length = @as(i64, @intCast(raw_bytes.len * 8));
        }
    }

    const key_obj = createCryptoKeyObj(ctx, key_type, extractable, entry.norm_name, norm_hash, named_curve, key_length, mod_len, pub_exp_slice, usages_mask, raw_bytes, jwk_json);
    return makeResolvedPromise(ctx, key_obj);
}

fn extractJwkB64Prop(ctx: *JSContext, obj: JSValue, prop: [*:0]const u8!): ([]u8)? {
    const v = unsafe { JS_GetPropertyStr(ctx, obj, prop) };
    defer JS_FreeValue(ctx, v);
    if (v.tag != JS_TAG_STRING) return null;
    const s = jsValToAllocString(ctx, v) orelse return null;
    defer unsafe { std.heap.c_allocator.free(s); }
    return b64UrlDecodeAlloc(s);
}

fn exportKeyCore(ctx: *JSContext, fmt: []const u8, data: *CryptoKeyData): JSValue {
    if (!isValidKeyFormat(fmt)) {
        * = webidlThrowTypeError(ctx, "Invalid key format.");
        return jsException();
    }
    if (std.mem.eql(u8, fmt, "spki") || std.mem.eql(u8, fmt, "raw-public")) {
        if (data.key_type != 0) {
            * = webidlThrowDOMException(ctx, "Key type does not match export format.", "InvalidAccessError");
            return jsException();
        }
    } else if (std.mem.eql(u8, fmt, "raw")) {
        if (data.key_type == 1) {
            * = webidlThrowDOMException(ctx, "Private keys cannot be exported in 'raw' format.", "InvalidAccessError");
            return jsException();
        }
        if (std.mem.startsWith(u8, data.alg_name, "RSA")) {
            * = webidlThrowDOMException(ctx, "RSA keys cannot be exported in 'raw' format.", "NotSupportedError");
            return jsException();
        }
    } else if (std.mem.eql(u8, fmt, "pkcs8") || std.mem.eql(u8, fmt, "raw-private") || std.mem.eql(u8, fmt, "raw-seed")) {
        if (data.key_type != 1) {
            * = webidlThrowDOMException(ctx, "Key type does not match export format.", "InvalidAccessError");
            return jsException();
        }
    } else if (std.mem.eql(u8, fmt, "raw-secret")) {
        if (data.key_type != 2) {
            * = webidlThrowDOMException(ctx, "Key type does not match export format.", "InvalidAccessError");
            return jsException();
        }
    }

    let fallback_buf: [32]u8 = [0; 32];
    const u8_slice: []const u8 = if (data.raw_bytes.len > 0) data.raw_bytes else fallback_buf[0..32];

    if (std.mem.eql(u8, fmt, "jwk")) {
        if (data.jwk_json.len > 0) {
            const alloc = std.heap.c_allocator;
            let zbuf = unsafe { alloc.alloc(u8, data.jwk_json.len + 1) } catch return jsException();
            @memcpy(zbuf[0..data.jwk_json.len], data.jwk_json);
            zbuf[data.jwk_json.len] = 0;
            const jwk = unsafe { JS_ParseJSON(ctx, @ptrCast(zbuf.ptr), data.jwk_json.len, "jwk") };
            unsafe { alloc.free(zbuf); }
            if (!jsIsException(jwk) && jwk.tag == JS_TAG_OBJECT) {
                unsafe { * = JS_SetPropertyStr(ctx, jwk, "ext", jsBool(true)); }
                unsafe { * = JS_SetPropertyStr(ctx, jwk, "key_ops", buildUsagesJsArray(ctx, data.usages_mask, false)); }
                if (std.ascii.eqlIgnoreCase(data.alg_name, "X25519") || std.ascii.eqlIgnoreCase(data.alg_name, "X448")) {
                    const alg_atom = JS_NewAtom(ctx, "alg");
                    unsafe { * = JS_DeleteProperty(ctx, jwk, alg_atom, 0); }
                    JS_FreeAtom(ctx, alg_atom);
                } else if (std.ascii.eqlIgnoreCase(data.alg_name, "Ed25519") || std.ascii.eqlIgnoreCase(data.alg_name, "Ed448") ||
                           mldsaVariantFromName(data.alg_name) != 0 || mlkemVariantFromName(data.alg_name) != 0) {
                    unsafe { * = JS_SetPropertyStr(ctx, jwk, "alg", jsNewString(ctx, data.alg_name)); }
                } else {
                    const alg_v = unsafe { JS_GetPropertyStr(ctx, jwk, "alg") };
                    if (alg_s := jsValToAllocString(ctx, alg_v)) {
                        if (std.mem.eql(u8, alg_s, "EdDSA")) {
                            unsafe { * = JS_SetPropertyStr(ctx, jwk, "alg", jsNewString(ctx, data.alg_name)); }
                        }
                        unsafe { std.heap.c_allocator.free(alg_s); }
                    }
                    JS_FreeValue(ctx, alg_v);
                }
                return jwk;
            }
            JS_FreeValue(ctx, jwk);
        }
        const jwk = JS_NewObject(ctx);
        unsafe { * = JS_SetPropertyStr(ctx, jwk, "ext", jsBool(true)); }
        unsafe { * = JS_SetPropertyStr(ctx, jwk, "key_ops", buildUsagesJsArray(ctx, data.usages_mask, false)); }

        if (std.ascii.eqlIgnoreCase(data.alg_name, "ECDSA") || std.ascii.eqlIgnoreCase(data.alg_name, "ECDH")) {
            const crv: []const u8 = if (data.named_curve.len > 0) data.named_curve else "P-256";
            if (std.mem.eql(u8, crv, "P-521")) {
                unsafe { * = JS_SetPropertyStr(ctx, jwk, "kty", jsNewString(ctx, "EC")); }
                unsafe { * = JS_SetPropertyStr(ctx, jwk, "crv", jsNewString(ctx, "P-521")); }
                if (data.key_type == 1) {
                    if (info := ecP521PrivateInfo(data.raw_bytes)) {
                        const bx = b64UrlEncodeAlloc(info.pub_sec1[1..67]);
                        const by = b64UrlEncodeAlloc(info.pub_sec1[67..133]);
                        const bd = b64UrlEncodeAlloc(&info.priv_scalar);
                        defer unsafe { std.heap.c_allocator.free(bx); }
                        defer unsafe { std.heap.c_allocator.free(by); }
                        defer unsafe { std.heap.c_allocator.free(bd); }
                        unsafe { * = JS_SetPropertyStr(ctx, jwk, "x", jsNewString(ctx, bx)); }
                        unsafe { * = JS_SetPropertyStr(ctx, jwk, "y", jsNewString(ctx, by)); }
                        unsafe { * = JS_SetPropertyStr(ctx, jwk, "d", jsNewString(ctx, bd)); }
                        return jwk;
                    }
                } else {
                    if (data.raw_bytes.len == 133) {
                        const bx = b64UrlEncodeAlloc(data.raw_bytes[1..67]);
                        const by = b64UrlEncodeAlloc(data.raw_bytes[67..133]);
                        defer unsafe { std.heap.c_allocator.free(bx); }
                        defer unsafe { std.heap.c_allocator.free(by); }
                        unsafe { * = JS_SetPropertyStr(ctx, jwk, "x", jsNewString(ctx, bx)); }
                        unsafe { * = JS_SetPropertyStr(ctx, jwk, "y", jsNewString(ctx, by)); }
                        return jwk;
                    } else if (sec1 := ecP521PublicFromSpki(data.raw_bytes)) {
                        const bx = b64UrlEncodeAlloc(sec1[1..67]);
                        const by = b64UrlEncodeAlloc(sec1[67..133]);
                        defer unsafe { std.heap.c_allocator.free(bx); }
                        defer unsafe { std.heap.c_allocator.free(by); }
                        unsafe { * = JS_SetPropertyStr(ctx, jwk, "x", jsNewString(ctx, bx)); }
                        unsafe { * = JS_SetPropertyStr(ctx, jwk, "y", jsNewString(ctx, by)); }
                        return jwk;
                    }
                }
            }
            const clen: usize = if (std.mem.eql(u8, crv, "P-384")) 48 else 32;
            unsafe { * = JS_SetPropertyStr(ctx, jwk, "kty", jsNewString(ctx, "EC")); }
            unsafe { * = JS_SetPropertyStr(ctx, jwk, "crv", jsNewString(ctx, crv)); }
            let sec1_buf: [97]u8 = [0; 97];
            let has_sec1 = false;
            let d_buf: [48]u8 = [0; 48];
            let has_d = false;
            if (data.key_type == 1) {
                const d_opt: ([]const u8)? = if (u8_slice.len == clen) u8_slice else findEcPkcs8PrivKey(u8_slice, clen);
                if (d_slice := d_opt) {
                    @memcpy(d_buf[0..clen], d_slice[0..clen]);
                    has_d = true;
                    if (clen == 48) {
                        let s48: [48]u8 = [0; 48];
                        @memcpy(&s48, d_slice[0..48]);
                        if (pt := std.crypto.ecc.P384.basePoint.mul(s48, .big) catch null) {
                            const uncomp = pt.toUncompressedSec1();
                            @memcpy(sec1_buf[0..97], &uncomp);
                            has_sec1 = true;
                        }
                    } else {
                        let s32: [32]u8 = [0; 32];
                        @memcpy(&s32, d_slice[0..32]);
                        if (pt := std.crypto.ecc.P256.basePoint.mul(s32, .big) catch null) {
                            const uncomp = pt.toUncompressedSec1();
                            @memcpy(sec1_buf[0..65], &uncomp);
                            has_sec1 = true;
                        }
                    }
                }
            } else {
                const sec1_len = 1 + 2 * clen;
                if (u8_slice.len == sec1_len) {
                    @memcpy(sec1_buf[0..sec1_len], u8_slice);
                    has_sec1 = true;
                } else if (clen == 32 && u8_slice.len == 33) {
                    if (uncomp := ecDecompressP256(u8_slice)) {
                        @memcpy(sec1_buf[0..65], &uncomp);
                        has_sec1 = true;
                    }
                } else if (clen == 48 && u8_slice.len == 49) {
                    if (uncomp := ecDecompressP384(u8_slice)) {
                        @memcpy(sec1_buf[0..97], &uncomp);
                        has_sec1 = true;
                    }
                } else if (clen == 32 && u8_slice.len == 91) {
                    @memcpy(sec1_buf[0..65], u8_slice[26..91]);
                    has_sec1 = true;
                } else if (clen == 32 && u8_slice.len == 59) {
                    if (uncomp := ecDecompressP256(u8_slice[26..59])) {
                        @memcpy(sec1_buf[0..65], &uncomp);
                        has_sec1 = true;
                    }
                } else if (clen == 48 && u8_slice.len == 120) {
                    @memcpy(sec1_buf[0..97], u8_slice[23..120]);
                    has_sec1 = true;
                } else if (clen == 48 && u8_slice.len == 72) {
                    if (uncomp := ecDecompressP384(u8_slice[23..72])) {
                        @memcpy(sec1_buf[0..97], &uncomp);
                        has_sec1 = true;
                    }
                }
            }
            if (has_sec1) {
                const bx = b64UrlEncodeAlloc(sec1_buf[1 .. 1 + clen]);
                const by = b64UrlEncodeAlloc(sec1_buf[1 + clen .. 1 + 2 * clen]);
                defer unsafe { std.heap.c_allocator.free(bx); }
                defer unsafe { std.heap.c_allocator.free(by); }
                unsafe { * = JS_SetPropertyStr(ctx, jwk, "x", jsNewString(ctx, bx)); }
                unsafe { * = JS_SetPropertyStr(ctx, jwk, "y", jsNewString(ctx, by)); }
                if (has_d) {
                    const bd = b64UrlEncodeAlloc(d_buf[0..clen]);
                    defer unsafe { std.heap.c_allocator.free(bd); }
                    unsafe { * = JS_SetPropertyStr(ctx, jwk, "d", jsNewString(ctx, bd)); }
                }
            } else {
                const slice = if (u8_slice.len >= clen) u8_slice[0..clen] else u8_slice;
                const b64 = b64UrlEncodeAlloc(slice);
                defer unsafe { std.heap.c_allocator.free(b64); }
                unsafe { * = JS_SetPropertyStr(ctx, jwk, "x", jsNewString(ctx, b64)); }
                unsafe { * = JS_SetPropertyStr(ctx, jwk, "y", jsNewString(ctx, b64)); }
                if (data.key_type == 1) {
                    unsafe { * = JS_SetPropertyStr(ctx, jwk, "d", jsNewString(ctx, b64)); }
                }
            }
        } else if (std.ascii.eqlIgnoreCase(data.alg_name, "Ed448")) {
            unsafe { * = JS_SetPropertyStr(ctx, jwk, "kty", jsNewString(ctx, "OKP")); }
            unsafe { * = JS_SetPropertyStr(ctx, jwk, "crv", jsNewString(ctx, "Ed448")); }
            unsafe { * = JS_SetPropertyStr(ctx, jwk, "alg", jsNewString(ctx, data.alg_name)); }
            if (data.key_type == 1) {
                const d_slice = if (u8_slice.len == 73) u8_slice[16..73] else (if (u8_slice.len >= 57) u8_slice[0..57] else u8_slice);
                const bd = b64UrlEncodeAlloc(d_slice);
                defer unsafe { std.heap.c_allocator.free(bd); }
                if (pk448 := ed448PubFromPriv(d_slice)) {
                    const bx = b64UrlEncodeAlloc(&pk448);
                    defer unsafe { std.heap.c_allocator.free(bx); }
                    unsafe { * = JS_SetPropertyStr(ctx, jwk, "x", jsNewString(ctx, bx)); }
                } else {
                    unsafe { * = JS_SetPropertyStr(ctx, jwk, "x", jsNewString(ctx, bd)); }
                }
                unsafe { * = JS_SetPropertyStr(ctx, jwk, "d", jsNewString(ctx, bd)); }
            } else {
                const x_slice = if (u8_slice.len == 69) u8_slice[12..69] else (if (u8_slice.len >= 57) u8_slice[0..57] else u8_slice);
                const bx = b64UrlEncodeAlloc(x_slice);
                defer unsafe { std.heap.c_allocator.free(bx); }
                unsafe { * = JS_SetPropertyStr(ctx, jwk, "x", jsNewString(ctx, bx)); }
            }
        } else if (std.ascii.eqlIgnoreCase(data.alg_name, "Ed25519") ||
                   std.ascii.eqlIgnoreCase(data.alg_name, "X25519") || std.ascii.eqlIgnoreCase(data.alg_name, "X448")) {
            const olen: usize = if (std.ascii.eqlIgnoreCase(data.alg_name, "X448")) 56 else 32;
            unsafe { * = JS_SetPropertyStr(ctx, jwk, "kty", jsNewString(ctx, "OKP")); }
            unsafe { * = JS_SetPropertyStr(ctx, jwk, "crv", jsNewString(ctx, data.alg_name)); }
            if (std.ascii.eqlIgnoreCase(data.alg_name, "Ed25519")) {
                unsafe { * = JS_SetPropertyStr(ctx, jwk, "alg", jsNewString(ctx, data.alg_name)); }
            }
            if (data.key_type == 1) {
                const d_slice = if (u8_slice.len == olen + 16) u8_slice[16 .. 16 + olen] else (if (u8_slice.len >= olen) u8_slice[0..olen] else u8_slice);
                const bd = b64UrlEncodeAlloc(d_slice);
                defer unsafe { std.heap.c_allocator.free(bd); }
                let has_pub = false;
                if (std.ascii.eqlIgnoreCase(data.alg_name, "Ed25519") && d_slice.len == 32) {
                    let s32: [32]u8 = [0; 32];
                    @memcpy(&s32, d_slice);
                    if (kp := std.crypto.sign.Ed25519.KeyPair.generateDeterministic(s32) catch null) {
                        const pk32 = kp.public_key.toBytes();
                        const bx = b64UrlEncodeAlloc(&pk32);
                        defer unsafe { std.heap.c_allocator.free(bx); }
                        unsafe { * = JS_SetPropertyStr(ctx, jwk, "x", jsNewString(ctx, bx)); }
                        has_pub = true;
                    }
                } else if (std.ascii.eqlIgnoreCase(data.alg_name, "X25519") && d_slice.len == 32) {
                    let s32: [32]u8 = [0; 32];
                    @memcpy(&s32, d_slice);
                    const pk32 = std.crypto.dh.X25519.recoverPublicKey(s32);
                    const bx = b64UrlEncodeAlloc(&pk32);
                    defer unsafe { std.heap.c_allocator.free(bx); }
                    unsafe { * = JS_SetPropertyStr(ctx, jwk, "x", jsNewString(ctx, bx)); }
                    has_pub = true;
                } else if (std.ascii.eqlIgnoreCase(data.alg_name, "X448") && d_slice.len == 56) {
                    if (pk56 := x448PubFromPriv(d_slice)) {
                        const bx = b64UrlEncodeAlloc(&pk56);
                        defer unsafe { std.heap.c_allocator.free(bx); }
                        unsafe { * = JS_SetPropertyStr(ctx, jwk, "x", jsNewString(ctx, bx)); }
                        has_pub = true;
                    }
                }
                if (!has_pub) {
                    unsafe { * = JS_SetPropertyStr(ctx, jwk, "x", jsNewString(ctx, bd)); }
                }
                unsafe { * = JS_SetPropertyStr(ctx, jwk, "d", jsNewString(ctx, bd)); }
            } else {
                const x_slice = if (u8_slice.len == olen + 12) u8_slice[12 .. 12 + olen] else (if (u8_slice.len >= olen) u8_slice[0..olen] else u8_slice);
                const bx = b64UrlEncodeAlloc(x_slice);
                defer unsafe { std.heap.c_allocator.free(bx); }
                unsafe { * = JS_SetPropertyStr(ctx, jwk, "x", jsNewString(ctx, bx)); }
            }
        } else if (std.mem.startsWith(u8, data.alg_name, "RSA")) {
            unsafe { * = JS_SetPropertyStr(ctx, jwk, "kty", jsNewString(ctx, "RSA")); }
            if (fields := rsaExportJwkFields(data.raw_bytes, data.key_type == 1)) {
                let f = fields;
                defer f.freeAll();
                const bn = b64UrlEncodeAlloc(f.n);
                const be = b64UrlEncodeAlloc(f.e);
                defer unsafe { std.heap.c_allocator.free(bn); }
                defer unsafe { std.heap.c_allocator.free(be); }
                unsafe { * = JS_SetPropertyStr(ctx, jwk, "n", jsNewString(ctx, bn)); }
                unsafe { * = JS_SetPropertyStr(ctx, jwk, "e", jsNewString(ctx, be)); }
                if (f.d.len > 0) {
                    const bd = b64UrlEncodeAlloc(f.d);
                    defer unsafe { std.heap.c_allocator.free(bd); }
                    unsafe { * = JS_SetPropertyStr(ctx, jwk, "d", jsNewString(ctx, bd)); }
                }
                if (f.p.len > 0) {
                    const bp = b64UrlEncodeAlloc(f.p);
                    defer unsafe { std.heap.c_allocator.free(bp); }
                    unsafe { * = JS_SetPropertyStr(ctx, jwk, "p", jsNewString(ctx, bp)); }
                }
                if (f.q.len > 0) {
                    const bq = b64UrlEncodeAlloc(f.q);
                    defer unsafe { std.heap.c_allocator.free(bq); }
                    unsafe { * = JS_SetPropertyStr(ctx, jwk, "q", jsNewString(ctx, bq)); }
                }
                if (f.dp.len > 0) {
                    const bdp = b64UrlEncodeAlloc(f.dp);
                    defer unsafe { std.heap.c_allocator.free(bdp); }
                    unsafe { * = JS_SetPropertyStr(ctx, jwk, "dp", jsNewString(ctx, bdp)); }
                }
                if (f.dq.len > 0) {
                    const bdq = b64UrlEncodeAlloc(f.dq);
                    defer unsafe { std.heap.c_allocator.free(bdq); }
                    unsafe { * = JS_SetPropertyStr(ctx, jwk, "dq", jsNewString(ctx, bdq)); }
                }
                if (f.qi.len > 0) {
                    const bqi = b64UrlEncodeAlloc(f.qi);
                    defer unsafe { std.heap.c_allocator.free(bqi); }
                    unsafe { * = JS_SetPropertyStr(ctx, jwk, "qi", jsNewString(ctx, bqi)); }
                }
            } else {
                const b64 = b64UrlEncodeAlloc(u8_slice);
                defer unsafe { std.heap.c_allocator.free(b64); }
                unsafe { * = JS_SetPropertyStr(ctx, jwk, "n", jsNewString(ctx, b64)); }
                unsafe { * = JS_SetPropertyStr(ctx, jwk, "e", jsNewString(ctx, "AQAB")); }
                if (data.key_type == 1) {
                    unsafe { * = JS_SetPropertyStr(ctx, jwk, "d", jsNewString(ctx, b64)); }
                }
            }
        } else if (mldsaVariantFromName(data.alg_name) != 0) {
            const mv = mldsaVariantFromName(data.alg_name);
            const b64 = b64UrlEncodeAlloc(u8_slice);
            defer unsafe { std.heap.c_allocator.free(b64); }
            unsafe { * = JS_SetPropertyStr(ctx, jwk, "kty", jsNewString(ctx, "AKP")); }
            unsafe { * = JS_SetPropertyStr(ctx, jwk, "alg", jsNewString(ctx, data.alg_name)); }
            if (data.key_type == 1) {
                unsafe { * = JS_SetPropertyStr(ctx, jwk, "priv", jsNewString(ctx, b64)); }
                if (pub_bytes := mldsaPubFromPriv(mv, u8_slice)) {
                    defer unsafe { std.heap.c_allocator.free(pub_bytes); }
                    const pub_b64 = b64UrlEncodeAlloc(pub_bytes);
                    defer unsafe { std.heap.c_allocator.free(pub_b64); }
                    unsafe { * = JS_SetPropertyStr(ctx, jwk, "pub", jsNewString(ctx, pub_b64)); }
                }
            } else {
                unsafe { * = JS_SetPropertyStr(ctx, jwk, "pub", jsNewString(ctx, b64)); }
            }
        } else if (mlkemVariantFromName(data.alg_name) != 0) {
            const kv = mlkemVariantFromName(data.alg_name);
            const b64 = b64UrlEncodeAlloc(u8_slice);
            defer unsafe { std.heap.c_allocator.free(b64); }
            unsafe { * = JS_SetPropertyStr(ctx, jwk, "kty", jsNewString(ctx, "AKP")); }
            unsafe { * = JS_SetPropertyStr(ctx, jwk, "alg", jsNewString(ctx, data.alg_name)); }
            if (data.key_type == 1) {
                unsafe { * = JS_SetPropertyStr(ctx, jwk, "priv", jsNewString(ctx, b64)); }
                if (pub_bytes := mlkemPubFromPriv(kv, u8_slice)) {
                    defer unsafe { std.heap.c_allocator.free(pub_bytes); }
                    const pub_b64 = b64UrlEncodeAlloc(pub_bytes);
                    defer unsafe { std.heap.c_allocator.free(pub_b64); }
                    unsafe { * = JS_SetPropertyStr(ctx, jwk, "pub", jsNewString(ctx, pub_b64)); }
                }
            } else {
                unsafe { * = JS_SetPropertyStr(ctx, jwk, "pub", jsNewString(ctx, b64)); }
            }
        } else {
            const b64 = b64UrlEncodeAlloc(u8_slice);
            defer unsafe { std.heap.c_allocator.free(b64); }
            unsafe { * = JS_SetPropertyStr(ctx, jwk, "kty", jsNewString(ctx, "oct")); }
            unsafe { * = JS_SetPropertyStr(ctx, jwk, "k", jsNewString(ctx, b64)); }
        }
        return jwk;
    }

    if (std.ascii.eqlIgnoreCase(data.alg_name, "ECDSA") || std.ascii.eqlIgnoreCase(data.alg_name, "ECDH")) {
        if (std.mem.eql(u8, data.named_curve, "P-521")) {
            if (std.mem.eql(u8, fmt, "spki") && (u8_slice.len == 133 || u8_slice.len == 67)) {
                if (der := ecP521PublicToSpki(u8_slice)) {
                    defer unsafe { std.heap.c_allocator.free(der); }
                    return unsafe { JS_NewArrayBufferCopy(ctx, @ptrCast(der.ptr), der.len) };
                }
            } else if ((std.mem.eql(u8, fmt, "raw") || std.mem.eql(u8, fmt, "raw-public")) && (u8_slice.len > 133 || u8_slice.len == 67 || u8_slice.len == 90)) {
                if (sec1 := ecP521PublicFromSpki(u8_slice)) {
                    return unsafe { JS_NewArrayBufferCopy(ctx, @ptrCast(&sec1[0]), 133) };
                }
            } else if (std.mem.eql(u8, fmt, "pkcs8") && u8_slice.len == 66) {
                if (der := ecP521PrivateToPkcs8(u8_slice)) {
                    defer unsafe { std.heap.c_allocator.free(der); }
                    return unsafe { JS_NewArrayBufferCopy(ctx, @ptrCast(der.ptr), der.len) };
                }
            }
        } else if (std.mem.eql(u8, data.named_curve, "P-256")) {
            if (std.mem.eql(u8, fmt, "spki")) {
                if (u8_slice.len == 65 || u8_slice.len == 33 || u8_slice.len == 59) {
                    const pt_slice = if (u8_slice.len == 59) u8_slice[26..59] else u8_slice;
                    if (uncomp := ecDecompressP256(pt_slice)) {
                        const der = ecP256PublicToSpki(&uncomp);
                        return unsafe { JS_NewArrayBufferCopy(ctx, @ptrCast(&der[0]), 91) };
                    }
                }
            } else if (std.mem.eql(u8, fmt, "raw") || std.mem.eql(u8, fmt, "raw-public")) {
                if (u8_slice.len == 33 || u8_slice.len == 59 || u8_slice.len == 91) {
                    const pt_slice = if (u8_slice.len == 33) u8_slice else u8_slice[26..u8_slice.len];
                    if (uncomp := ecDecompressP256(pt_slice)) {
                        return unsafe { JS_NewArrayBufferCopy(ctx, @ptrCast(&uncomp[0]), 65) };
                    }
                }
            } else if (std.mem.eql(u8, fmt, "pkcs8") && u8_slice.len == 32) {
                const der = ecP256PrivateToPkcs8(u8_slice);
                return unsafe { JS_NewArrayBufferCopy(ctx, @ptrCast(&der[0]), 67) };
            } else if (std.mem.eql(u8, fmt, "raw-private") && u8_slice.len != 32) {
                if (sk := findEcPkcs8PrivKey(u8_slice, 32)) {
                    return unsafe { JS_NewArrayBufferCopy(ctx, @ptrCast(sk.ptr), 32) };
                }
            }
        } else if (std.mem.eql(u8, data.named_curve, "P-384")) {
            if (std.mem.eql(u8, fmt, "spki")) {
                if (u8_slice.len == 97 || u8_slice.len == 49 || u8_slice.len == 72) {
                    const pt_slice = if (u8_slice.len == 72) u8_slice[23..72] else u8_slice;
                    if (uncomp := ecDecompressP384(pt_slice)) {
                        const der = ecP384PublicToSpki(&uncomp);
                        return unsafe { JS_NewArrayBufferCopy(ctx, @ptrCast(&der[0]), 120) };
                    }
                }
            } else if (std.mem.eql(u8, fmt, "raw") || std.mem.eql(u8, fmt, "raw-public")) {
                if (u8_slice.len == 49 || u8_slice.len == 72 || u8_slice.len == 120) {
                    const pt_slice = if (u8_slice.len == 49) u8_slice else u8_slice[23..u8_slice.len];
                    if (uncomp := ecDecompressP384(pt_slice)) {
                        return unsafe { JS_NewArrayBufferCopy(ctx, @ptrCast(&uncomp[0]), 97) };
                    }
                }
            } else if (std.mem.eql(u8, fmt, "pkcs8") && u8_slice.len == 48) {
                const der = ecP384PrivateToPkcs8(u8_slice);
                return unsafe { JS_NewArrayBufferCopy(ctx, @ptrCast(&der[0]), 80) };
            } else if (std.mem.eql(u8, fmt, "raw-private") && u8_slice.len != 48) {
                if (sk := findEcPkcs8PrivKey(u8_slice, 48)) {
                    return unsafe { JS_NewArrayBufferCopy(ctx, @ptrCast(sk.ptr), 48) };
                }
            }
        }
    } else if (mldsaVariantFromName(data.alg_name) != 0) {
        const mv = mldsaVariantFromName(data.alg_name);
        if (std.mem.eql(u8, fmt, "spki")) {
            if (der := mldsaPublicToSpki(mv, u8_slice)) {
                defer unsafe { std.heap.c_allocator.free(der); }
                return unsafe { JS_NewArrayBufferCopy(ctx, @ptrCast(der.ptr), der.len) };
            }
        } else if (std.mem.eql(u8, fmt, "pkcs8")) {
            if (der := mldsaPrivateToPkcs8(mv, u8_slice)) {
                defer unsafe { std.heap.c_allocator.free(der); }
                return unsafe { JS_NewArrayBufferCopy(ctx, @ptrCast(der.ptr), der.len) };
            }
        } else if (std.mem.eql(u8, fmt, "raw-private") && u8_slice.len == 32) {
            if (sk := mldsaPrivFromSeed(mv, u8_slice)) {
                defer unsafe { std.heap.c_allocator.free(sk); }
                return unsafe { JS_NewArrayBufferCopy(ctx, @ptrCast(sk.ptr), sk.len) };
            }
        }
    } else if (mlkemVariantFromName(data.alg_name) != 0) {
        const kv = mlkemVariantFromName(data.alg_name);
        if (std.mem.eql(u8, fmt, "spki")) {
            if (der := mlkemPublicToSpki(kv, u8_slice)) {
                defer unsafe { std.heap.c_allocator.free(der); }
                return unsafe { JS_NewArrayBufferCopy(ctx, @ptrCast(der.ptr), der.len) };
            }
        } else if (std.mem.eql(u8, fmt, "pkcs8")) {
            if (der := mlkemPrivateToPkcs8(kv, u8_slice)) {
                defer unsafe { std.heap.c_allocator.free(der); }
                return unsafe { JS_NewArrayBufferCopy(ctx, @ptrCast(der.ptr), der.len) };
            }
        } else if (std.mem.eql(u8, fmt, "raw-private") && u8_slice.len == 64) {
            if (sk := mlkemPrivFromSeed(kv, u8_slice)) {
                defer unsafe { std.heap.c_allocator.free(sk); }
                return unsafe { JS_NewArrayBufferCopy(ctx, @ptrCast(sk.ptr), sk.len) };
            }
        }
    } else if (std.ascii.eqlIgnoreCase(data.alg_name, "Ed448")) {
        if (std.mem.eql(u8, fmt, "spki") && u8_slice.len == 57) {
            if (der := ed448PublicToSpki(u8_slice)) {
                defer unsafe { std.heap.c_allocator.free(der); }
                return unsafe { JS_NewArrayBufferCopy(ctx, @ptrCast(der.ptr), der.len) };
            }
        } else if (std.mem.eql(u8, fmt, "pkcs8") && u8_slice.len == 57) {
            if (der := ed448PrivateToPkcs8(u8_slice)) {
                defer unsafe { std.heap.c_allocator.free(der); }
                return unsafe { JS_NewArrayBufferCopy(ctx, @ptrCast(der.ptr), der.len) };
            }
        } else if ((std.mem.eql(u8, fmt, "raw") || std.mem.eql(u8, fmt, "raw-public")) && u8_slice.len == 69) {
            return unsafe { JS_NewArrayBufferCopy(ctx, @ptrCast(&u8_slice[12]), 57) };
        } else if ((std.mem.eql(u8, fmt, "raw-private") || std.mem.eql(u8, fmt, "raw-seed")) && u8_slice.len == 73) {
            return unsafe { JS_NewArrayBufferCopy(ctx, @ptrCast(&u8_slice[16]), 57) };
        }
    } else if (std.ascii.eqlIgnoreCase(data.alg_name, "Ed25519") ||
               std.ascii.eqlIgnoreCase(data.alg_name, "X25519") || std.ascii.eqlIgnoreCase(data.alg_name, "X448")) {
        const is_x448 = std.ascii.eqlIgnoreCase(data.alg_name, "X448");
        const is_x25519 = std.ascii.eqlIgnoreCase(data.alg_name, "X25519");
        const olen: usize = if (is_x448) 56 else 32;
        if (std.mem.eql(u8, fmt, "spki") && u8_slice.len == olen) {
            const oid_last: u8 = if (is_x448) 0x6f else (if (is_x25519) 0x6e else 0x70);
            const hdr: [12]u8 = [
                0x30, @as(u8, @intCast(olen + 10)),
                0x30, 0x05, 0x06, 0x03, 0x2b, 0x65, oid_last,
                0x03, @as(u8, @intCast(olen + 1)), 0x00,
            ];
            const out_buf = unsafe { std.heap.c_allocator.alloc(u8, 12 + olen) } catch return jsException();
            defer unsafe { std.heap.c_allocator.free(out_buf); }
            @memcpy(out_buf[0..12], &hdr);
            @memcpy(out_buf[12 .. 12 + olen], u8_slice);
            return unsafe { JS_NewArrayBufferCopy(ctx, @ptrCast(out_buf.ptr), 12 + olen) };
        } else if (std.mem.eql(u8, fmt, "pkcs8") && u8_slice.len == olen) {
            const oid_last: u8 = if (is_x448) 0x6f else (if (is_x25519) 0x6e else 0x70);
            const hdr: [16]u8 = [
                0x30, @as(u8, @intCast(olen + 14)),
                0x02, 0x01, 0x00,
                0x30, 0x05, 0x06, 0x03, 0x2b, 0x65, oid_last,
                0x04, @as(u8, @intCast(olen + 2)),
                0x04, @as(u8, @intCast(olen)),
            ];
            const out_buf = unsafe { std.heap.c_allocator.alloc(u8, 16 + olen) } catch return jsException();
            defer unsafe { std.heap.c_allocator.free(out_buf); }
            @memcpy(out_buf[0..16], &hdr);
            @memcpy(out_buf[16 .. 16 + olen], u8_slice);
            return unsafe { JS_NewArrayBufferCopy(ctx, @ptrCast(out_buf.ptr), 16 + olen) };
        } else if ((std.mem.eql(u8, fmt, "raw") || std.mem.eql(u8, fmt, "raw-public")) && u8_slice.len == olen + 12) {
            return unsafe { JS_NewArrayBufferCopy(ctx, @ptrCast(&u8_slice[12]), olen) };
        } else if ((std.mem.eql(u8, fmt, "raw-private") || std.mem.eql(u8, fmt, "raw-seed")) && u8_slice.len == olen + 16) {
            return unsafe { JS_NewArrayBufferCopy(ctx, @ptrCast(&u8_slice[16]), olen) };
        }
    }

    return unsafe { JS_NewArrayBufferCopy(ctx, @ptrCast(u8_slice.ptr), u8_slice.len) };
}

// SubtleCrypto.prototype.exportKey(format, key)
@c fn qjs_subtle_export_key(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) {
        return rejectTypeError(ctx, "Failed to execute 'exportKey' on 'SubtleCrypto': 2 arguments required.");
    }
    const fmt = jsValToAllocString(ctx, unsafe { argv[0] }) orelse return rejectTypeError(ctx, "Invalid format.");
    defer unsafe { std.heap.c_allocator.free(fmt); }
    const key_val = unsafe { argv[1] };
    const ptr = JS_GetOpaque(key_val, g_crypto_key_class_id);
    if (ptr == null) {
        return rejectTypeError(ctx, "Failed to execute 'exportKey' on 'SubtleCrypto': parameter 2 is not of type 'CryptoKey'.");
    }
    const data = unsafe { @as(*CryptoKeyData, @ptrCast(ptr.?)) };
    if (!data.extractable) {
        return rejectDOMException(ctx, "Key is not extractable", "InvalidAccessError");
    }

    const res = exportKeyCore(ctx, fmt, data);
    if (jsIsException(res)) {
        return rejectFromPendingException(ctx);
    }
    return makeResolvedPromise(ctx, res);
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

struct EcDerTlv {
    tag: u8;
    val: []const u8;
    rest: []const u8;
}

fn ecDerReadTlv(buf: []const u8): EcDerTlv? {
    if (buf.len < 2) return null;
    const tag = buf[0];
    const b1 = buf[1];
    let hdr_len: usize = 2;
    let vlen: usize = 0;
    if ((b1 & 0x80) == 0) {
        vlen = @as(usize, b1);
    } else {
        const nbytes = @as(usize, b1 & 0x7f);
        if (nbytes == 0 || nbytes > 4 || 2 + nbytes > buf.len) return null;
        hdr_len = 2 + nbytes;
        let i: usize = 0;
        while (i < nbytes) : (i += 1) {
            vlen = (vlen << 8) | @as(usize, buf[2 + i]);
        }
        if (vlen < 128) return null;
    }
    if (hdr_len + vlen > buf.len) return null;
    return EcDerTlv{
        tag: tag,
        val: buf[hdr_len .. hdr_len + vlen],
        rest: buf[hdr_len + vlen .. buf.len],
    };
}

fn ecCurveOidMatches(oid_bytes: []const u8, named_curve: []const u8): bool {
    const p256_oid: [8]u8 = [0x2a, 0x86, 0x48, 0xce, 0x3d, 0x03, 0x01, 0x07];
    const p384_oid: [5]u8 = [0x2b, 0x81, 0x04, 0x00, 0x22];
    const p521_oid: [5]u8 = [0x2b, 0x81, 0x04, 0x00, 0x23];
    if (std.mem.eql(u8, named_curve, "P-256")) return std.mem.eql(u8, oid_bytes, &p256_oid);
    if (std.mem.eql(u8, named_curve, "P-384")) return std.mem.eql(u8, oid_bytes, &p384_oid);
    if (std.mem.eql(u8, named_curve, "P-521")) return std.mem.eql(u8, oid_bytes, &p521_oid);
    return false;
}

fn validateEcPkcs8Der(der: []const u8, named_curve: []const u8): bool {
    const clen: usize = if (std.mem.eql(u8, named_curve, "P-521")) 66 else (if (std.mem.eql(u8, named_curve, "P-384")) 48 else 32);
    const outer = ecDerReadTlv(der) orelse return false;
    if (outer.tag != 0x30 || outer.rest.len != 0) return false;
    const ver = ecDerReadTlv(outer.val) orelse return false;
    if (ver.tag != 0x02 || ver.val.len != 1 || ver.val[0] != 0x00) return false;
    const alg_seq = ecDerReadTlv(ver.rest) orelse return false;
    if (alg_seq.tag != 0x30) return false;
    const alg_oid = ecDerReadTlv(alg_seq.val) orelse return false;
    const ec_pub_oid: [7]u8 = [0x2a, 0x86, 0x48, 0xce, 0x3d, 0x02, 0x01];
    if (alg_oid.tag != 0x06 || !std.mem.eql(u8, alg_oid.val, &ec_pub_oid)) return false;
    const param_oid = ecDerReadTlv(alg_oid.rest) orelse return false;
    if (param_oid.tag != 0x06 || param_oid.rest.len != 0) return false;
    if (!ecCurveOidMatches(param_oid.val, named_curve)) return false;
    const pk_oct = ecDerReadTlv(alg_seq.rest) orelse return false;
    if (pk_oct.tag != 0x04) return false;
    const ec_priv = ecDerReadTlv(pk_oct.val) orelse return false;
    if (ec_priv.tag != 0x30 || ec_priv.rest.len != 0) return false;
    const ec_ver = ecDerReadTlv(ec_priv.val) orelse return false;
    if (ec_ver.tag != 0x02 || ec_ver.val.len != 1 || ec_ver.val[0] != 0x01) return false;
    const scalar = ecDerReadTlv(ec_ver.rest) orelse return false;
    if (scalar.tag != 0x04 || scalar.val.len != clen) return false;
    if (std.mem.eql(u8, named_curve, "P-256")) {
        let s32: [32]u8 = [0; 32];
        @memcpy(&s32, scalar.val);
        * = std.crypto.ecc.P256.basePoint.mul(s32, .big) catch return false;
    } else if (std.mem.eql(u8, named_curve, "P-384")) {
        let s48: [48]u8 = [0; 48];
        @memcpy(&s48, scalar.val);
        * = std.crypto.ecc.P384.basePoint.mul(s48, .big) catch return false;
    } else if (std.mem.eql(u8, named_curve, "P-521")) {
        if (ecP521PrivateInfo(der) == null) return false;
    }
    return true;
}

fn ecDecompressP256(sec1: []const u8): ([65]u8)? {
    const pt = std.crypto.ecc.P256.fromSec1(sec1) catch return null;
    return pt.toUncompressedSec1();
}

fn ecDecompressP384(sec1: []const u8): ([97]u8)? {
    const pt = std.crypto.ecc.P384.fromSec1(sec1) catch return null;
    return pt.toUncompressedSec1();
}

fn ecP256PublicToSpki(uncomp: []const u8): [91]u8 {
    const hdr: [26]u8 = [
        0x30, 0x59, 0x30, 0x13,
        0x06, 0x07, 0x2a, 0x86, 0x48, 0xce, 0x3d, 0x02, 0x01,
        0x06, 0x08, 0x2a, 0x86, 0x48, 0xce, 0x3d, 0x03, 0x01, 0x07,
        0x03, 0x42, 0x00,
    ];
    let out: [91]u8 = [0; 91];
    @memcpy(out[0..26], &hdr);
    @memcpy(out[26..91], uncomp[0..65]);
    return out;
}

fn ecP384PublicToSpki(uncomp: []const u8): [120]u8 {
    const hdr: [23]u8 = [
        0x30, 0x76, 0x30, 0x10,
        0x06, 0x07, 0x2a, 0x86, 0x48, 0xce, 0x3d, 0x02, 0x01,
        0x06, 0x05, 0x2b, 0x81, 0x04, 0x00, 0x22,
        0x03, 0x62, 0x00,
    ];
    let out: [120]u8 = [0; 120];
    @memcpy(out[0..23], &hdr);
    @memcpy(out[23..120], uncomp[0..97]);
    return out;
}

fn ecP256PrivateToPkcs8(scalar: []const u8): [67]u8 {
    const hdr: [35]u8 = [
        0x30, 0x41,
        0x02, 0x01, 0x00,
        0x30, 0x13,
        0x06, 0x07, 0x2a, 0x86, 0x48, 0xce, 0x3d, 0x02, 0x01,
        0x06, 0x08, 0x2a, 0x86, 0x48, 0xce, 0x3d, 0x03, 0x01, 0x07,
        0x04, 0x27,
        0x30, 0x25,
        0x02, 0x01, 0x01,
        0x04, 0x20,
    ];
    let out: [67]u8 = [0; 67];
    @memcpy(out[0..35], &hdr);
    @memcpy(out[35..67], scalar[0..32]);
    return out;
}

fn ecP384PrivateToPkcs8(scalar: []const u8): [80]u8 {
    const hdr: [32]u8 = [
        0x30, 0x4e,
        0x02, 0x01, 0x00,
        0x30, 0x10,
        0x06, 0x07, 0x2a, 0x86, 0x48, 0xce, 0x3d, 0x02, 0x01,
        0x06, 0x05, 0x2b, 0x81, 0x04, 0x00, 0x22,
        0x04, 0x37,
        0x30, 0x35,
        0x02, 0x01, 0x01,
        0x04, 0x30,
    ];
    let out: [80]u8 = [0; 80];
    @memcpy(out[0..32], &hdr);
    @memcpy(out[32..80], scalar[0..48]);
    return out;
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

fn extractKmacOutBits(ctx: *JSContext, alg_val: JSValue, default_bits: usize): usize? {
    if (alg_val.tag != JS_TAG_OBJECT) return default_bits;
    let lv = unsafe { JS_GetPropertyStr(ctx, alg_val, "outputLength") };
    if (jsIsUndefined(lv)) {
        JS_FreeValue(ctx, lv);
        lv = unsafe { JS_GetPropertyStr(ctx, alg_val, "length") };
    }
    defer JS_FreeValue(ctx, lv);
    if (jsIsUndefined(lv)) return default_bits;
    let lf: f64 = 0;
    if (JS_ToFloat64(ctx, &lf, lv) != 0 || !std.math.isFinite(lf) || lf < 0 || lf > 4294967295.0 || @floor(lf) != lf) {
        * = webidlThrowTypeError(ctx, "KMAC outputLength must be a valid unsigned long.");
        return null;
    }
    return @as(usize, @intFromFloat(lf));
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
    defer unsafe { std.heap.c_allocator.free(raw_name); }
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
    defer unsafe { alloc.free(data_bytes); }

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
        } else if (std.mem.eql(u8, kdata.named_curve, "P-521")) {
            const sig521 = ecP521Sign(kdata.raw_bytes, hash_name, data_bytes) orelse {
                return rejectDOMException(ctx, "ECDSA P-521 sign failed.", "OperationError");
            };
            const ab = unsafe { JS_NewArrayBufferCopy(ctx, @ptrCast(&sig521[0]), 132) };
            return makeResolvedPromise(ctx, ab);
        }
    } else if (std.mem.eql(u8, entry.upper_name, "RSASSA-PKCS1-V1_5")) {
        const sig = rsaSign(kdata.raw_bytes, hash_name, false, 0, data_bytes) orelse {
            return rejectDOMException(ctx, "RSASSA-PKCS1-v1_5 sign failed.", "OperationError");
        };
        defer unsafe { alloc.free(sig); }
        const ab = unsafe { JS_NewArrayBufferCopy(ctx, @ptrCast(sig.ptr), sig.len) };
        return makeResolvedPromise(ctx, ab);
    } else if (std.mem.eql(u8, entry.upper_name, "RSA-PSS")) {
        let salt_len: c_int = @as(c_int, @intCast(digestByteLen(hash_name)));
        if (alg_val.tag == JS_TAG_OBJECT) {
            const sl_v = unsafe { JS_GetPropertyStr(ctx, alg_val, "saltLength") };
            defer JS_FreeValue(ctx, sl_v);
            if (!jsIsUndefined(sl_v)) {
                let sl_f: f64 = 0;
                if (JS_ToFloat64(ctx, &sl_f, sl_v) != 0 || !std.math.isFinite(sl_f) || sl_f < 0 || sl_f > 2147483647.0 || @floor(sl_f) != sl_f) {
                    return rejectTypeError(ctx, "RSA-PSS saltLength must be a valid unsigned long.");
                }
                salt_len = @as(c_int, @intFromFloat(sl_f));
            }
        }
        const sig = rsaSign(kdata.raw_bytes, hash_name, true, salt_len, data_bytes) orelse {
            return rejectDOMException(ctx, "RSA-PSS sign failed.", "OperationError");
        };
        defer unsafe { alloc.free(sig); }
        const ab = unsafe { JS_NewArrayBufferCopy(ctx, @ptrCast(sig.ptr), sig.len) };
        return makeResolvedPromise(ctx, ab);
    } else if (std.mem.eql(u8, entry.upper_name, "ED448")) {
        const sig = ed448Sign(kdata.raw_bytes, data_bytes) orelse {
            return rejectDOMException(ctx, "Ed448 sign failed.", "OperationError");
        };
        const ab = unsafe { JS_NewArrayBufferCopy(ctx, @ptrCast(&sig[0]), 114) };
        return makeResolvedPromise(ctx, ab);
    } else if (mldsaVariantFromName(entry.upper_name) != 0) {
        const mv = mldsaVariantFromName(entry.upper_name);
        let ctx_bytes: []u8 = [];
        defer if (ctx_bytes.len > 0) unsafe { alloc.free(ctx_bytes); }
        if (alg_val.tag == JS_TAG_OBJECT) {
            if (cb := extractPropBytesOpt(ctx, alg_val, "context")) {
                ctx_bytes = cb;
            }
        }
        if (ctx_bytes.len > 255) {
            return rejectDOMException(ctx, "ML-DSA context length exceeds 255 bytes.", "OperationError");
        }
        const sig = mldsaSign(mv, kdata.raw_bytes, data_bytes, ctx_bytes) orelse {
            return rejectDOMException(ctx, "ML-DSA sign failed.", "OperationError");
        };
        defer unsafe { alloc.free(sig); }
        const ab = unsafe { JS_NewArrayBufferCopy(ctx, @ptrCast(sig.ptr), sig.len) };
        return makeResolvedPromise(ctx, ab);
    } else if (std.mem.eql(u8, entry.upper_name, "KMAC128") || std.mem.eql(u8, entry.upper_name, "KMAC256")) {
        const is_256 = std.mem.eql(u8, entry.upper_name, "KMAC256");
        const default_bits: usize = if (is_256) 512 else 256;
        const out_bits = extractKmacOutBits(ctx, alg_val, default_bits) orelse return rejectFromPendingException(ctx);
        const out_bytes = (out_bits + 7) / 8;
        let cust_bytes: []u8 = [];
        defer if (cust_bytes.len > 0) unsafe { alloc.free(cust_bytes); }
        if (alg_val.tag == JS_TAG_OBJECT) {
            if (cb := extractPropBytesOpt(ctx, alg_val, "customization")) {
                cust_bytes = cb;
            }
        }
        const mac = kmacSign(is_256, kdata.raw_bytes, data_bytes, cust_bytes, out_bytes) orelse {
            return rejectDOMException(ctx, "KMAC sign failed.", "OperationError");
        };
        defer if (mac.len > 0) unsafe { alloc.free(mac); }
        const ab = unsafe { JS_NewArrayBufferCopy(ctx, @ptrCast(mac.ptr), mac.len) };
        return makeResolvedPromise(ctx, ab);
    }

    return rejectDOMException(ctx, "Unsupported sign algorithm.", "NotSupportedError");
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
    defer unsafe { std.heap.c_allocator.free(raw_name); }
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
        if (s := sig_opt) unsafe { alloc.free(s); }
        if (d := data_opt) unsafe { alloc.free(d); }
        return makeResolvedPromise(ctx, jsBool(false));
    }
    const sig_bytes = sig_opt.?;
    const data_bytes = data_opt.?;
    defer unsafe { alloc.free(sig_bytes); }
    defer unsafe { alloc.free(data_bytes); }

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
        } else if (std.mem.eql(u8, kdata.named_curve, "P-521")) {
            const ok = ecP521Verify(kdata.raw_bytes, hash_name, sig_bytes, data_bytes);
            return makeResolvedPromise(ctx, jsBool(ok));
        }
    } else if (std.mem.eql(u8, entry.upper_name, "RSASSA-PKCS1-V1_5")) {
        const ok = rsaVerify(kdata.raw_bytes, hash_name, false, 0, sig_bytes, data_bytes);
        return makeResolvedPromise(ctx, jsBool(ok));
    } else if (std.mem.eql(u8, entry.upper_name, "RSA-PSS")) {
        let salt_len: c_int = @as(c_int, @intCast(digestByteLen(hash_name)));
        if (alg_val.tag == JS_TAG_OBJECT) {
            const sl_v = unsafe { JS_GetPropertyStr(ctx, alg_val, "saltLength") };
            defer JS_FreeValue(ctx, sl_v);
            if (!jsIsUndefined(sl_v)) {
                let sl_f: f64 = 0;
                if (JS_ToFloat64(ctx, &sl_f, sl_v) != 0 || !std.math.isFinite(sl_f) || sl_f < 0 || sl_f > 2147483647.0 || @floor(sl_f) != sl_f) {
                    return rejectTypeError(ctx, "RSA-PSS saltLength must be a valid unsigned long.");
                }
                salt_len = @as(c_int, @intFromFloat(sl_f));
            }
        }
        const ok = rsaVerify(kdata.raw_bytes, hash_name, true, salt_len, sig_bytes, data_bytes);
        return makeResolvedPromise(ctx, jsBool(ok));
    } else if (std.mem.eql(u8, entry.upper_name, "ED448")) {
        const ok = ed448Verify(kdata.raw_bytes, sig_bytes, data_bytes);
        return makeResolvedPromise(ctx, jsBool(ok));
    } else if (mldsaVariantFromName(entry.upper_name) != 0) {
        const mv = mldsaVariantFromName(entry.upper_name);
        let ctx_bytes: []u8 = [];
        defer if (ctx_bytes.len > 0) unsafe { alloc.free(ctx_bytes); }
        if (alg_val.tag == JS_TAG_OBJECT) {
            if (cb := extractPropBytesOpt(ctx, alg_val, "context")) {
                ctx_bytes = cb;
            }
        }
        if (ctx_bytes.len > 255) {
            return rejectDOMException(ctx, "ML-DSA context length exceeds 255 bytes.", "OperationError");
        }
        const ok = mldsaVerify(mv, kdata.raw_bytes, sig_bytes, data_bytes, ctx_bytes);
        return makeResolvedPromise(ctx, jsBool(ok));
    } else if (std.mem.eql(u8, entry.upper_name, "KMAC128") || std.mem.eql(u8, entry.upper_name, "KMAC256")) {
        const is_256 = std.mem.eql(u8, entry.upper_name, "KMAC256");
        const default_bits: usize = if (is_256) 512 else 256;
        const out_bits = extractKmacOutBits(ctx, alg_val, default_bits) orelse return rejectFromPendingException(ctx);
        if (sig_bytes.len * 8 != out_bits) {
            return makeResolvedPromise(ctx, jsBool(false));
        }
        const out_bytes = (out_bits + 7) / 8;
        let cust_bytes: []u8 = [];
        defer if (cust_bytes.len > 0) unsafe { alloc.free(cust_bytes); }
        if (alg_val.tag == JS_TAG_OBJECT) {
            if (cb := extractPropBytesOpt(ctx, alg_val, "customization")) {
                cust_bytes = cb;
            }
        }
        const ok = kmacVerify(is_256, kdata.raw_bytes, data_bytes, cust_bytes, sig_bytes, out_bytes);
        return makeResolvedPromise(ctx, jsBool(ok));
    }

    return rejectDOMException(ctx, "Unsupported verify algorithm.", "NotSupportedError");
}

@c fn qjs_subtle_derive_key(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 5) {
        return rejectTypeError(ctx, "Failed to execute 'deriveKey' on 'SubtleCrypto': 5 arguments required.");
    }
    const alg_val = unsafe { argv[0] };
    const key_val = unsafe { argv[1] };
    const derived_alg = unsafe { argv[2] };
    const extractable = jsToBool(ctx, unsafe { argv[3] });
    const usages_mask = parseUsagesMask(ctx, unsafe { argv[4] });

    const raw_name = extractAlgName(ctx, alg_val) orelse return rejectFromPendingException(ctx);
    defer unsafe { std.heap.c_allocator.free(raw_name); }
    const base_idx = lookupAlgEntry(raw_name) orelse {
        return rejectDOMException(ctx, "Unrecognized or unsupported deriveKey algorithm.", "NotSupportedError");
    };
    const base_entry = CRYPTO_GEN_SUPPORTED[base_idx];

    const kptr = JS_GetOpaque(key_val, g_crypto_key_class_id);
    if (kptr == null) {
        return rejectTypeError(ctx, "Failed to execute 'deriveKey' on 'SubtleCrypto': parameter 2 is not of type 'CryptoKey'.");
    }
    const kdata = unsafe { @as(*CryptoKeyData, @ptrCast(kptr.?)) };
    if ((kdata.usages_mask & USAGE_DERIVE_KEY) == 0) {
        return rejectDOMException(ctx, "Key does not support the 'deriveKey' operation.", "InvalidAccessError");
    }
    if (!std.ascii.eqlIgnoreCase(kdata.alg_name, base_entry.norm_name)) {
        return rejectDOMException(ctx, "Key algorithm does not match.", "InvalidAccessError");
    }

    const derived_raw_name = extractAlgName(ctx, derived_alg) orelse return rejectFromPendingException(ctx);
    defer unsafe { std.heap.c_allocator.free(derived_raw_name); }
    const derived_idx = lookupAlgEntry(derived_raw_name) orelse {
        return rejectDOMException(ctx, "Unrecognized or unsupported derivedKeyType algorithm.", "NotSupportedError");
    };
    const derived_entry = CRYPTO_GEN_SUPPORTED[derived_idx];

    let key_length: i64 = -1;
    let derived_byte_len: usize = 0;
    let norm_hash: []const u8 = "";

    if (std.mem.eql(u8, derived_entry.upper_name, "AES-GCM") ||
        std.mem.eql(u8, derived_entry.upper_name, "AES-CBC") ||
        std.mem.eql(u8, derived_entry.upper_name, "AES-CTR") ||
        std.mem.eql(u8, derived_entry.upper_name, "AES-KW") ||
        std.mem.eql(u8, derived_entry.upper_name, "AES-OCB"))
    {
        if (derived_alg.tag != JS_TAG_OBJECT) {
            return rejectTypeError(ctx, "derivedKeyType must be an object with 'length'.");
        }
        const len_v = unsafe { JS_GetPropertyStr(ctx, derived_alg, "length") };
        defer JS_FreeValue(ctx, len_v);
        let len_i: i64 = 0;
        if (jsIsUndefined(len_v) || JS_ToInt64(ctx, &len_i, len_v) != 0 || (len_i != 128 && len_i != 192 && len_i != 256)) {
            return rejectDOMException(ctx, "Invalid AES key length (must be 128, 192, or 256).", "OperationError");
        }
        key_length = len_i;
        derived_byte_len = @as(usize, @intCast(@divTrunc(len_i, 8)));
    } else if (std.mem.eql(u8, derived_entry.upper_name, "CHACHA20-POLY1305")) {
        key_length = 256;
        derived_byte_len = 32;
    } else if (std.mem.eql(u8, derived_entry.upper_name, "HMAC")) {
        norm_hash = extractHashName(ctx, derived_alg) orelse return rejectFromPendingException(ctx);
        const len_v = unsafe { JS_GetPropertyStr(ctx, derived_alg, "length") };
        defer JS_FreeValue(ctx, len_v);
        if (!jsIsUndefined(len_v) && !jsIsNull(len_v)) {
            let len_i: i64 = 0;
            if (JS_ToInt64(ctx, &len_i, len_v) != 0 || len_i <= 0) {
                return rejectDOMException(ctx, "Invalid HMAC key length.", "OperationError");
            }
            key_length = len_i;
            derived_byte_len = @as(usize, @intCast(@divTrunc(len_i + 7, 8)));
        } else {
            derived_byte_len = if (std.mem.eql(u8, norm_hash, "SHA-384") || std.mem.eql(u8, norm_hash, "SHA-512")) 128 else 64;
            key_length = @as(i64, @intCast(derived_byte_len * 8));
        }
    } else if (std.mem.eql(u8, derived_entry.upper_name, "HKDF") ||
        std.mem.eql(u8, derived_entry.upper_name, "PBKDF2") ||
        std.mem.eql(u8, derived_entry.upper_name, "ARGON2D") ||
        std.mem.eql(u8, derived_entry.upper_name, "ARGON2I") ||
        std.mem.eql(u8, derived_entry.upper_name, "ARGON2ID"))
    {
        if (std.mem.eql(u8, base_entry.upper_name, "X25519")) {
            derived_byte_len = 32;
        } else if (std.mem.eql(u8, base_entry.upper_name, "X448")) {
            derived_byte_len = 56;
        } else if (std.mem.eql(u8, base_entry.upper_name, "ECDH")) {
            if (std.mem.eql(u8, kdata.named_curve, "P-384")) {
                derived_byte_len = 48;
            } else if (std.mem.eql(u8, kdata.named_curve, "P-521")) {
                derived_byte_len = 66;
            } else {
                derived_byte_len = 32;
            }
        } else {
            return rejectDOMException(ctx, "Base algorithm does not define a default derived key length.", "OperationError");
        }
    } else {
        return rejectDOMException(ctx, "Unsupported derivedKeyType algorithm.", "NotSupportedError");
    }

    const derived = deriveBitsCore(ctx, alg_val, kdata, base_entry.upper_name, derived_byte_len) orelse {
        return rejectFromPendingException(ctx);
    };
    defer freeAllocSlice(derived);

    if ((usages_mask & ~derived_entry.allowed_mask) != 0 || usages_mask == 0) {
        return rejectDOMException(ctx, "Cannot create a key using the specified key usages.", "SyntaxError");
    }

    const sk = createCryptoKeyObj(ctx, 2, extractable, derived_entry.norm_name, norm_hash, "", key_length, -1, "", usages_mask, derived, "");
    return makeResolvedPromise(ctx, sk);
}

fn ctrXorBlock(ct_out: []u8, pt_in: []const u8, counter_init: [16]u8, ctr_bits: u32, key: []const u8) {
    let ctr_blk: [16]u8 = [0; 16];
    @memcpy(&ctr_blk, &counter_init);
    let enc128 = if (key.len == 16) blk128: {
        let k16: [16]u8 = [0; 16];
        @memcpy(&k16, key[0..16]);
        break :blk128 std.crypto.core.aes.Aes128.initEnc(k16);
    } else undefined;
    let enc256 = if (key.len == 32) blk256: {
        let k32: [32]u8 = [0; 32];
        @memcpy(&k32, key[0..32]);
        break :blk256 std.crypto.core.aes.Aes256.initEnc(k32);
    } else undefined;

    let offset: usize = 0;
    while (offset < pt_in.len) {
        let ks: [16]u8 = [0; 16];
        if (key.len == 32) {
            enc256.encrypt(&ks, &ctr_blk);
        } else if (key.len == 24) {
            aes192EncryptBlock(key, &ctr_blk, &ks);
        } else {
            enc128.encrypt(&ks, &ctr_blk);
        }
        const take = @min(@as(usize, 16), pt_in.len - offset);
        let j: usize = 0;
        while (j < take) : (j += 1) {
            ct_out[offset + j] = pt_in[offset + j] ^ ks[j];
        }
        offset += take;

        // Increment rightmost ctr_bits of ctr_blk in big-endian
        let rem_bits: u32 = ctr_bits;
        let idx: usize = 16;
        let carry: u16 = 1;
        while (idx > 0 && rem_bits > 0 && carry > 0) {
            idx -= 1;
            const bits_here: u32 = if (rem_bits >= 8) 8 else rem_bits;
            const mask: u8 = if (bits_here == 8) 0xff else @as(u8, @intCast((@as(u16, 1) << @as(u4, @intCast(bits_here))) - 1));
            const low = ctr_blk[idx] & mask;
            const sum: u16 = @as(u16, low) + carry;
            ctr_blk[idx] = (ctr_blk[idx] & ~mask) | (@as(u8, @intCast(sum)) & mask);
            carry = sum >> @as(u4, @intCast(bits_here));
            rem_bits -= bits_here;
        }
    }
}

fn aesEncryptBlock(key: []const u8, blk_in: *const [16]u8, blk_out: *[16]u8) {
    if (key.len == 32) {
        let k32: [32]u8 = [0; 32];
        @memcpy(&k32, key[0..32]);
        const enc = std.crypto.core.aes.Aes256.initEnc(k32);
        enc.encrypt(blk_out, blk_in);
    } else if (key.len == 24) {
        aes192EncryptBlock(key, blk_in, blk_out);
    } else {
        let k16: [16]u8 = [0; 16];
        @memcpy(&k16, key[0..16]);
        const enc = std.crypto.core.aes.Aes128.initEnc(k16);
        enc.encrypt(blk_out, blk_in);
    }
}

fn aesDecryptBlock(key: []const u8, blk_in: *const [16]u8, blk_out: *[16]u8) {
    if (key.len == 32) {
        let k32: [32]u8 = [0; 32];
        @memcpy(&k32, key[0..32]);
        const aes_dec = std.crypto.core.aes.Aes256.initDec(k32);
        aes_dec.decrypt(blk_out, blk_in);
    } else if (key.len == 24) {
        aes192DecryptBlock(key, blk_in, blk_out);
    } else {
        let k16: [16]u8 = [0; 16];
        @memcpy(&k16, key[0..16]);
        const aes_dec = std.crypto.core.aes.Aes128.initDec(k16);
        aes_dec.decrypt(blk_out, blk_in);
    }
}

fn ghashMul(x: [16]u8, y: [16]u8): [16]u8 {
    let z: [16]u8 = [0; 16];
    let vv: [16]u8 = [0; 16];
    let yi: usize = 0;
    while (yi < 16) : (yi += 1) vv[yi] = y[yi];
    let i: usize = 0;
    while (i < 16) : (i += 1) {
        let b: usize = 0;
        while (b < 8) : (b += 1) {
            const bit = (x[i] >> @as(u3, @intCast(7 - b))) & 1;
            if (bit != 0) {
                let k: usize = 0;
                while (k < 16) : (k += 1) z[k] ^= vv[k];
            }
            const lsb = vv[15] & 1;
            let k: usize = 15;
            while (k > 0) {
                vv[k] = (vv[k] >> 1) | ((vv[k - 1] & 1) << 7);
                k -= 1;
            }
            vv[0] >>= 1;
            if (lsb != 0) {
                vv[0] ^= 0xE1;
            }
        }
    }
    return z;
}

fn ghashUpdateBytes(h: [16]u8, state: *[16]u8, data: []const u8) {
    let offset: usize = 0;
    while (offset < data.len) : (offset += 16) {
        let blk: [16]u8 = [0; 16];
        const take = if (data.len - offset >= 16) 16 else (data.len - offset);
        @memcpy(blk[0..take], data[offset .. offset + take]);
        let i: usize = 0;
        while (i < 16) : (i += 1) state[i] ^= blk[i];
        state.* = ghashMul(state.*, h);
    }
}

fn gcmWriteBe64(out: *[8]u8, v: u64) {
    out[0] = @as(u8, @intCast((v >> 56) & 0xFF));
    out[1] = @as(u8, @intCast((v >> 48) & 0xFF));
    out[2] = @as(u8, @intCast((v >> 40) & 0xFF));
    out[3] = @as(u8, @intCast((v >> 32) & 0xFF));
    out[4] = @as(u8, @intCast((v >> 24) & 0xFF));
    out[5] = @as(u8, @intCast((v >> 16) & 0xFF));
    out[6] = @as(u8, @intCast((v >> 8) & 0xFF));
    out[7] = @as(u8, @intCast(v & 0xFF));
}

fn gcmInc32(cb: *[16]u8) {
    let c: u32 = (@as(u32, cb[12]) << 24) | (@as(u32, cb[13]) << 16) | (@as(u32, cb[14]) << 8) | @as(u32, cb[15]);
    c +%= 1;
    cb[12] = @as(u8, @intCast((c >> 24) & 0xFF));
    cb[13] = @as(u8, @intCast((c >> 16) & 0xFF));
    cb[14] = @as(u8, @intCast((c >> 8) & 0xFF));
    cb[15] = @as(u8, @intCast(c & 0xFF));
}

fn gcmGctr(key: []const u8, icb: [16]u8, input: []const u8, output: []u8) {
    let cb = icb;
    let offset: usize = 0;
    while (offset < input.len) : (offset += 16) {
        let keystream: [16]u8 = [0; 16];
        aesEncryptBlock(key, &cb, &keystream);
        const take = if (input.len - offset >= 16) 16 else (input.len - offset);
        let i: usize = 0;
        while (i < take) : (i += 1) {
            output[offset + i] = input[offset + i] ^ keystream[i];
        }
        gcmInc32(&cb);
    }
}

fn gcmDeriveJ0(h: [16]u8, iv: []const u8): [16]u8 {
    if (iv.len == 12) {
        let j0: [16]u8 = [0; 16];
        @memcpy(j0[0..12], iv);
        j0[15] = 1;
        return j0;
    }
    let s: [16]u8 = [0; 16];
    ghashUpdateBytes(h, &s, iv);
    let len_blk: [16]u8 = [0; 16];
    let iv_bits_be: [8]u8 = [0; 8];
    gcmWriteBe64(&iv_bits_be, @as(u64, @intCast(iv.len)) * 8);
    @memcpy(len_blk[8..16], &iv_bits_be);
    ghashUpdateBytes(h, &s, &len_blk);
    return s;
}

fn gcmComputeTag(key: []const u8, h: [16]u8, j0: [16]u8, aad: []const u8, ct: []const u8, tag_out: *[16]u8) {
    let s: [16]u8 = [0; 16];
    ghashUpdateBytes(h, &s, aad);
    ghashUpdateBytes(h, &s, ct);
    let len_blk: [16]u8 = [0; 16];
    let aad_be: [8]u8 = [0; 8];
    let ct_be: [8]u8 = [0; 8];
    gcmWriteBe64(&aad_be, @as(u64, @intCast(aad.len)) * 8);
    gcmWriteBe64(&ct_be, @as(u64, @intCast(ct.len)) * 8);
    @memcpy(len_blk[0..8], &aad_be);
    @memcpy(len_blk[8..16], &ct_be);
    ghashUpdateBytes(h, &s, &len_blk);

    let ej0: [16]u8 = [0; 16];
    aesEncryptBlock(key, &j0, &ej0);
    let i: usize = 0;
    while (i < 16) : (i += 1) {
        tag_out[i] = s[i] ^ ej0[i];
    }
}

struct ResolvedCipherData {
    bytes: []const u8,
    owned: []u8,
}

fn resolveCipherData(
    ctx: *JSContext,
    use_data_val: bool,
    data_val: JSValue,
    pre_bytes: []const u8,
): ResolvedCipherData? {
    if (!use_data_val) return ResolvedCipherData{ bytes: pre_bytes, owned: "" };
    if (data_val.tag != JS_TAG_OBJECT) {
        * = webidlThrowTypeError(ctx, "Invalid data buffer.");
        return null;
    }
    const b = webidlExtractBytes(ctx, data_val, std.heap.c_allocator) orelse dupeSliceC("");
    return ResolvedCipherData{ bytes: b, owned: b };
}

fn subtleCipherBytesWithUsage(
    ctx: *JSContext,
    alg_val: JSValue,
    key_val: JSValue,
    data_bytes: []const u8,
    is_encrypt: bool,
    req_usage: u32,
): ([]u8)? {
    const raw_name = extractAlgName(ctx, alg_val) orelse return null;
    defer unsafe { std.heap.c_allocator.free(raw_name); }
    return subtleCipherBytesWithAlg(ctx, raw_name, alg_val, key_val, jsUndefined(), data_bytes, false, is_encrypt, req_usage);
}

fn subtleCipherBytesWithAlg(
    ctx: *JSContext,
    raw_name: []const u8,
    alg_val: JSValue,
    key_val: JSValue,
    data_val: JSValue,
    pre_data_bytes: []const u8,
    use_data_val: bool,
    is_encrypt: bool,
    req_usage: u32,
): ([]u8)? {
    const entry_idx = lookupAlgEntry(raw_name) orelse {
        * = webidlThrowDOMException(ctx, "Unrecognized or unsupported cipher algorithm.", "NotSupportedError");
        return null;
    };
    const entry = CRYPTO_GEN_SUPPORTED[entry_idx];

    const kptr = JS_GetOpaque(key_val, g_crypto_key_class_id);
    if (kptr == null) {
        * = webidlThrowTypeError(ctx, "Parameter is not of type 'CryptoKey'.");
        return null;
    }
    const kdata = unsafe { @as(*CryptoKeyData, @ptrCast(kptr.?)) };
    if ((@as(u32, kdata.usages_mask) & req_usage) == 0) {
        * = webidlThrowDOMException(ctx, "Key does not support the requested operation.", "InvalidAccessError");
        return null;
    }
    if (!std.ascii.eqlIgnoreCase(kdata.alg_name, entry.norm_name)) {
        * = webidlThrowDOMException(ctx, "Key algorithm does not match.", "InvalidAccessError");
        return null;
    }

    const alloc = std.heap.c_allocator;
    let owned_data: []u8 = [];
    defer freeAllocSlice(owned_data);

    if (std.mem.eql(u8, entry.upper_name, "RSA-OAEP")) {
        let label_bytes: []u8 = [];
        defer if (label_bytes.len > 0) unsafe { alloc.free(label_bytes); }
        if (alg_val.tag == JS_TAG_OBJECT) {
            if (lb := extractPropBytesOpt(ctx, alg_val, "label")) {
                label_bytes = lb;
            }
        }
        const rd = resolveCipherData(ctx, use_data_val, data_val, pre_data_bytes) orelse return null;
        owned_data = rd.owned;
        const data_bytes = rd.bytes;
        if (is_encrypt) {
            if (kdata.key_type != 0) {
                * = webidlThrowDOMException(ctx, "RSA-OAEP encrypt/wrapKey requires a public key.", "InvalidAccessError");
                return null;
            }
            const out = rsaOaepEncrypt(kdata.raw_bytes, kdata.hash_name, label_bytes, data_bytes) orelse {
                * = webidlThrowDOMException(ctx, "RSA-OAEP encryption failed.", "OperationError");
                return null;
            };
            return out;
        } else {
            if (kdata.key_type != 1) {
                * = webidlThrowDOMException(ctx, "RSA-OAEP decrypt/unwrapKey requires a private key.", "InvalidAccessError");
                return null;
            }
            const out = rsaOaepDecrypt(kdata.raw_bytes, kdata.hash_name, label_bytes, data_bytes) orelse {
                * = webidlThrowDOMException(ctx, "RSA-OAEP decryption failed.", "OperationError");
                return null;
            };
            return out;
        }
    }

    if (std.mem.eql(u8, entry.upper_name, "AES-KW")) {
        if (kdata.raw_bytes.len != 16 && kdata.raw_bytes.len != 24 && kdata.raw_bytes.len != 32) {
            * = webidlThrowDOMException(ctx, "AES-KW key must be 128, 192, or 256 bits.", "OperationError");
            return null;
        }
        const rd = resolveCipherData(ctx, use_data_val, data_val, pre_data_bytes) orelse return null;
        owned_data = rd.owned;
        const data_bytes = rd.bytes;
        if (is_encrypt) {
            if (data_bytes.len < 16 || (data_bytes.len % 8) != 0) {
                * = webidlThrowDOMException(ctx, "AES-KW plaintext must be a multiple of 8 bytes and at least 16 bytes.", "OperationError");
                return null;
            }
            const n: usize = data_bytes.len / 8;
            const out = unsafe { alloc.alloc(u8, data_bytes.len + 8) } catch {
                * = webidlThrowTypeError(ctx, "Out of memory");
                return null;
            };
            let a_reg: [8]u8 = [0xA6, 0xA6, 0xA6, 0xA6, 0xA6, 0xA6, 0xA6, 0xA6];
            @memcpy(out[8 .. 8 + data_bytes.len], data_bytes);
            let j: usize = 0;
            while (j < 6) : (j += 1) {
                let i: usize = 0;
                while (i < n) : (i += 1) {
                    let b_in: [16]u8 = [0; 16];
                    @memcpy(b_in[0..8], &a_reg);
                    @memcpy(b_in[8..16], out[8 + i * 8 .. 16 + i * 8]);
                    let b_out: [16]u8 = [0; 16];
                    aesEncryptBlock(kdata.raw_bytes, &b_in, &b_out);
                    const t: u64 = @as(u64, @intCast(n * j + i + 1));
                    let t_be: [8]u8 = [0; 8];
                    gcmWriteBe64(&t_be, t);
                    let k: usize = 0;
                    while (k < 8) : (k += 1) {
                        a_reg[k] = b_out[k] ^ t_be[k];
                    }
                    @memcpy(out[8 + i * 8 .. 16 + i * 8], b_out[8..16]);
                }
            }
            @memcpy(out[0..8], &a_reg);
            return out;
        } else {
            if (data_bytes.len < 24 || (data_bytes.len % 8) != 0) {
                * = webidlThrowDOMException(ctx, "AES-KW ciphertext must be a multiple of 8 bytes and at least 24 bytes.", "OperationError");
                return null;
            }
            const n: usize = (data_bytes.len / 8) - 1;
            const out = unsafe { alloc.alloc(u8, n * 8) } catch {
                * = webidlThrowTypeError(ctx, "Out of memory");
                return null;
            };
            let a_reg: [8]u8 = [0; 8];
            @memcpy(&a_reg, data_bytes[0..8]);
            @memcpy(out, data_bytes[8..data_bytes.len]);
            let j: usize = 6;
            while (j > 0) {
                j -= 1;
                let i: usize = n;
                while (i > 0) {
                    i -= 1;
                    const t: u64 = @as(u64, @intCast(n * j + i + 1));
                    let t_be: [8]u8 = [0; 8];
                    gcmWriteBe64(&t_be, t);
                    let b_in: [16]u8 = [0; 16];
                    let k: usize = 0;
                    while (k < 8) : (k += 1) {
                        b_in[k] = a_reg[k] ^ t_be[k];
                    }
                    @memcpy(b_in[8..16], out[i * 8 .. (i + 1) * 8]);
                    let b_out: [16]u8 = [0; 16];
                    aesDecryptBlock(kdata.raw_bytes, &b_in, &b_out);
                    @memcpy(&a_reg, b_out[0..8]);
                    @memcpy(out[i * 8 .. (i + 1) * 8], b_out[8..16]);
                }
            }
            let diff: u8 = 0;
            let k: usize = 0;
            while (k < 8) : (k += 1) {
                diff |= a_reg[k] ^ 0xA6;
            }
            if (diff != 0) {
                unsafe { alloc.free(out); }
                * = webidlThrowDOMException(ctx, "AES-KW integrity check failed.", "OperationError");
                return null;
            }
            return out;
        }
    }

    if (alg_val.tag != JS_TAG_OBJECT) {
        * = webidlThrowTypeError(ctx, "Algorithm must be an object.");
        return null;
    }

    if (std.mem.eql(u8, entry.upper_name, "AES-GCM")) {
        const iv = extractPropBytesOpt(ctx, alg_val, "iv") orelse {
            * = webidlThrowTypeError(ctx, "AES-GCM requires an 'iv' BufferSource.");
            return null;
        };
        defer freeAllocSlice(iv);
        if (iv.len == 0) {
            * = webidlThrowDOMException(ctx, "AES-GCM 'iv' must not be empty.", "OperationError");
            return null;
        }
        let aad: []u8 = dupeSliceC("");
        if (a_opt := extractPropBytesOpt(ctx, alg_val, "additionalData")) {
            aad = a_opt;
        }
        defer freeAllocSlice(aad);

        const tag_v = unsafe { JS_GetPropertyStr(ctx, alg_val, "tagLength") };
        defer JS_FreeValue(ctx, tag_v);
        let tag_bits: usize = 128;
        if (!jsIsUndefined(tag_v)) {
            let tag_i: i64 = 0;
            if (JS_ToInt64(ctx, &tag_i, tag_v) != 0 ||
                (tag_i != 32 && tag_i != 64 && tag_i != 96 && tag_i != 104 && tag_i != 112 && tag_i != 120 && tag_i != 128)) {
                * = webidlThrowDOMException(ctx, "AES-GCM tagLength must be 32, 64, 96, 104, 112, 120, or 128.", "OperationError");
                return null;
            }
            tag_bits = @as(usize, @intCast(tag_i));
        }
        const tag_bytes: usize = tag_bits / 8;

        if (kdata.raw_bytes.len != 16 && kdata.raw_bytes.len != 24 && kdata.raw_bytes.len != 32) {
            * = webidlThrowDOMException(ctx, "AES-GCM key must be 128, 192, or 256 bits.", "OperationError");
            return null;
        }
        const is_aes256 = (kdata.raw_bytes.len == 32);
        const rd = resolveCipherData(ctx, use_data_val, data_val, pre_data_bytes) orelse return null;
        owned_data = rd.owned;
        const data_bytes = rd.bytes;

        if (iv.len == 12 && tag_bytes == 16 && kdata.raw_bytes.len != 24) {
            let iv12: [12]u8 = [0; 12];
            @memcpy(&iv12, iv);
            if (is_encrypt) {
                const out = unsafe { alloc.alloc(u8, data_bytes.len + 16) } catch {
                    * = webidlThrowTypeError(ctx, "Out of memory");
                    return null;
                };
                let tag: [16]u8 = [0; 16];
                if (!is_aes256) {
                    let k16: [16]u8 = [0; 16];
                    @memcpy(&k16, kdata.raw_bytes);
                    std.crypto.aead.aes_gcm.Aes128Gcm.encrypt(out[0..data_bytes.len], &tag, data_bytes, aad, iv12, k16);
                } else {
                    let k32: [32]u8 = [0; 32];
                    @memcpy(&k32, kdata.raw_bytes);
                    std.crypto.aead.aes_gcm.Aes256Gcm.encrypt(out[0..data_bytes.len], &tag, data_bytes, aad, iv12, k32);
                }
                @memcpy(out[data_bytes.len .. data_bytes.len + 16], &tag);
                return out;
            } else {
                if (data_bytes.len < 16) {
                    * = webidlThrowDOMException(ctx, "AES-GCM ciphertext too short.", "OperationError");
                    return null;
                }
                const pt_len = data_bytes.len - 16;
                const ct = data_bytes[0..pt_len];
                let tag: [16]u8 = [0; 16];
                @memcpy(&tag, data_bytes[pt_len .. pt_len + 16]);
                const out = unsafe { alloc.alloc(u8, pt_len) } catch {
                    * = webidlThrowTypeError(ctx, "Out of memory");
                    return null;
                };
                if (!is_aes256) {
                    let k16: [16]u8 = [0; 16];
                    @memcpy(&k16, kdata.raw_bytes);
                    std.crypto.aead.aes_gcm.Aes128Gcm.decrypt(out, ct, tag, aad, iv12, k16) catch {
                        unsafe { alloc.free(out); }
                        * = webidlThrowDOMException(ctx, "AES-GCM authentication failed.", "OperationError");
                        return null;
                    };
                } else {
                    let k32: [32]u8 = [0; 32];
                    @memcpy(&k32, kdata.raw_bytes);
                    std.crypto.aead.aes_gcm.Aes256Gcm.decrypt(out, ct, tag, aad, iv12, k32) catch {
                        unsafe { alloc.free(out); }
                        * = webidlThrowDOMException(ctx, "AES-GCM authentication failed.", "OperationError");
                        return null;
                    };
                }
                return out;
            }
        }

        // General NIST SP 800-38D AES-GCM for non-12-byte IV, 192-bit key, or custom tagLength
        let zero_blk: [16]u8 = [0; 16];
        let h_sub: [16]u8 = [0; 16];
        aesEncryptBlock(kdata.raw_bytes, &zero_blk, &h_sub);
        const j0 = gcmDeriveJ0(h_sub, iv);

        if (is_encrypt) {
            const out = unsafe { alloc.alloc(u8, data_bytes.len + tag_bytes) } catch {
                * = webidlThrowTypeError(ctx, "Out of memory");
                return null;
            };
            let icb = j0;
            gcmInc32(&icb);
            if (data_bytes.len > 0) {
                gcmGctr(kdata.raw_bytes, icb, data_bytes, out[0..data_bytes.len]);
            }
            let full_tag: [16]u8 = [0; 16];
            gcmComputeTag(kdata.raw_bytes, h_sub, j0, aad, out[0..data_bytes.len], &full_tag);
            @memcpy(out[data_bytes.len .. data_bytes.len + tag_bytes], full_tag[0..tag_bytes]);
            return out;
        } else {
            if (data_bytes.len < tag_bytes) {
                * = webidlThrowDOMException(ctx, "AES-GCM ciphertext too short.", "OperationError");
                return null;
            }
            const pt_len = data_bytes.len - tag_bytes;
            const ct = data_bytes[0..pt_len];
            const in_tag = data_bytes[pt_len..data_bytes.len];
            let exp_tag: [16]u8 = [0; 16];
            gcmComputeTag(kdata.raw_bytes, h_sub, j0, aad, ct, &exp_tag);
            let diff: u8 = 0;
            let ti: usize = 0;
            while (ti < tag_bytes) : (ti += 1) {
                diff |= exp_tag[ti] ^ in_tag[ti];
            }
            if (diff != 0) {
                * = webidlThrowDOMException(ctx, "AES-GCM authentication failed.", "OperationError");
                return null;
            }
            const out = unsafe { alloc.alloc(u8, pt_len) } catch {
                * = webidlThrowTypeError(ctx, "Out of memory");
                return null;
            };
            let icb = j0;
            gcmInc32(&icb);
            if (pt_len > 0) {
                gcmGctr(kdata.raw_bytes, icb, ct, out);
            }
            return out;
        }
    } else if (std.mem.eql(u8, entry.upper_name, "CHACHA20-POLY1305")) {
        const iv = extractPropBytesOpt(ctx, alg_val, "iv") orelse {
            * = webidlThrowTypeError(ctx, "ChaCha20-Poly1305 requires an 'iv' BufferSource.");
            return null;
        };
        defer freeAllocSlice(iv);
        if (iv.len != 12) {
            * = webidlThrowDOMException(ctx, "ChaCha20-Poly1305 'iv' must be 12 bytes.", "OperationError");
            return null;
        }
        let aad: []u8 = dupeSliceC("");
        if (a_opt := extractPropBytesOpt(ctx, alg_val, "additionalData")) {
            aad = a_opt;
        }
        defer freeAllocSlice(aad);
        if (kdata.raw_bytes.len != 32) {
            * = webidlThrowDOMException(ctx, "ChaCha20-Poly1305 key must be 256 bits.", "OperationError");
            return null;
        }
        let iv12: [12]u8 = [0; 12];
        @memcpy(&iv12, iv);
        let k32: [32]u8 = [0; 32];
        @memcpy(&k32, kdata.raw_bytes);
        const rd = resolveCipherData(ctx, use_data_val, data_val, pre_data_bytes) orelse return null;
        owned_data = rd.owned;
        const data_bytes = rd.bytes;

        if (is_encrypt) {
            const out = unsafe { alloc.alloc(u8, data_bytes.len + 16) } catch {
                * = webidlThrowTypeError(ctx, "Out of memory");
                return null;
            };
            let tag: [16]u8 = [0; 16];
            std.crypto.aead.chacha_poly.ChaCha20Poly1305.encrypt(out[0..data_bytes.len], &tag, data_bytes, aad, iv12, k32);
            @memcpy(out[data_bytes.len .. data_bytes.len + 16], &tag);
            return out;
        } else {
            if (data_bytes.len < 16) {
                * = webidlThrowDOMException(ctx, "ChaCha20-Poly1305 ciphertext too short.", "OperationError");
                return null;
            }
            const pt_len = data_bytes.len - 16;
            const ct = data_bytes[0..pt_len];
            let tag: [16]u8 = [0; 16];
            @memcpy(&tag, data_bytes[pt_len .. pt_len + 16]);
            const out = unsafe { alloc.alloc(u8, pt_len) } catch {
                * = webidlThrowTypeError(ctx, "Out of memory");
                return null;
            };
            std.crypto.aead.chacha_poly.ChaCha20Poly1305.decrypt(out, ct, tag, aad, iv12, k32) catch {
                unsafe { alloc.free(out); }
                * = webidlThrowDOMException(ctx, "ChaCha20-Poly1305 authentication failed.", "OperationError");
                return null;
            };
            return out;
        }
    } else if (std.mem.eql(u8, entry.upper_name, "AES-CBC")) {
        const iv = extractPropBytesOpt(ctx, alg_val, "iv") orelse {
            * = webidlThrowTypeError(ctx, "AES-CBC requires an 'iv' BufferSource.");
            return null;
        };
        defer freeAllocSlice(iv);
        if (iv.len != 16) {
            * = webidlThrowDOMException(ctx, "AES-CBC 'iv' must be 16 bytes.", "OperationError");
            return null;
        }
        if (kdata.raw_bytes.len != 16 && kdata.raw_bytes.len != 24 && kdata.raw_bytes.len != 32) {
            * = webidlThrowDOMException(ctx, "AES-CBC key must be 128, 192, or 256 bits.", "OperationError");
            return null;
        }
        let prev_blk: [16]u8 = [0; 16];
        @memcpy(&prev_blk, iv);
        const rd = resolveCipherData(ctx, use_data_val, data_val, pre_data_bytes) orelse return null;
        owned_data = rd.owned;
        const data_bytes = rd.bytes;

        if (is_encrypt) {
            const pad_len: usize = @as(usize, 16) - (data_bytes.len % 16);
            const total_len: usize = data_bytes.len + pad_len;
            const out = unsafe { alloc.alloc(u8, total_len) } catch {
                * = webidlThrowTypeError(ctx, "Out of memory");
                return null;
            };
            if (data_bytes.len > 0) @memcpy(out[0..data_bytes.len], data_bytes);
            @memset(out[data_bytes.len..total_len], @as(u8, @intCast(pad_len)));

            let offset: usize = 0;
            while (offset < total_len) : (offset += 16) {
                let blk_in: [16]u8 = [0; 16];
                let j: usize = 0;
                while (j < 16) : (j += 1) {
                    blk_in[j] = out[offset + j] ^ prev_blk[j];
                }
                let blk_out: [16]u8 = [0; 16];
                aesEncryptBlock(kdata.raw_bytes, &blk_in, &blk_out);
                @memcpy(out[offset .. offset + 16], &blk_out);
                prev_blk = blk_out;
            }
            return out;
        } else {
            if (data_bytes.len == 0 || (data_bytes.len % 16) != 0) {
                * = webidlThrowDOMException(ctx, "AES-CBC ciphertext must be a non-empty multiple of 16 bytes.", "OperationError");
                return null;
            }
            let tmp = unsafe { alloc.alloc(u8, data_bytes.len) } catch {
                * = webidlThrowTypeError(ctx, "Out of memory");
                return null;
            };
            defer unsafe { alloc.free(tmp); }

            let offset: usize = 0;
            while (offset < data_bytes.len) : (offset += 16) {
                let ct_blk: [16]u8 = [0; 16];
                @memcpy(&ct_blk, data_bytes[offset .. offset + 16]);
                let pt_blk: [16]u8 = [0; 16];
                aesDecryptBlock(kdata.raw_bytes, &ct_blk, &pt_blk);
                let j: usize = 0;
                while (j < 16) : (j += 1) {
                    tmp[offset + j] = pt_blk[j] ^ prev_blk[j];
                }
                prev_blk = ct_blk;
            }
            const pad_val = tmp[tmp.len - 1];
            if (pad_val == 0 || pad_val > 16) {
                * = webidlThrowDOMException(ctx, "Invalid PKCS#7 padding.", "OperationError");
                return null;
            }
            const pad_usize: usize = @as(usize, pad_val);
            let p_idx: usize = tmp.len - pad_usize;
            while (p_idx < tmp.len) : (p_idx += 1) {
                if (tmp[p_idx] != pad_val) {
                    * = webidlThrowDOMException(ctx, "Invalid PKCS#7 padding.", "OperationError");
                    return null;
                }
            }
            const unpadded_len = tmp.len - pad_usize;
            const out = unsafe { alloc.alloc(u8, unpadded_len) } catch {
                * = webidlThrowTypeError(ctx, "Out of memory");
                return null;
            };
            if (unpadded_len > 0) @memcpy(out, tmp[0..unpadded_len]);
            return out;
        }
    } else if (std.mem.eql(u8, entry.upper_name, "AES-CTR")) {
        const counter = extractPropBytesOpt(ctx, alg_val, "counter") orelse {
            * = webidlThrowTypeError(ctx, "AES-CTR requires a 'counter' BufferSource.");
            return null;
        };
        defer freeAllocSlice(counter);
        if (counter.len != 16) {
            * = webidlThrowDOMException(ctx, "AES-CTR 'counter' must be 16 bytes.", "OperationError");
            return null;
        }
        const len_v = unsafe { JS_GetPropertyStr(ctx, alg_val, "length") };
        defer JS_FreeValue(ctx, len_v);
        let ctr_bits: u32 = 64;
        if (!jsIsUndefined(len_v) && !jsIsNull(len_v)) {
            let len_i: i64 = 0;
            if (JS_ToInt64(ctx, &len_i, len_v) != 0 || len_i < 1 || len_i > 128) {
                * = webidlThrowDOMException(ctx, "AES-CTR 'length' must be between 1 and 128.", "OperationError");
                return null;
            }
            ctr_bits = @as(u32, @intCast(len_i));
        }
        if (kdata.raw_bytes.len != 16 && kdata.raw_bytes.len != 24 && kdata.raw_bytes.len != 32) {
            * = webidlThrowDOMException(ctx, "AES-CTR key must be 128, 192, or 256 bits.", "OperationError");
            return null;
        }
        const rd = resolveCipherData(ctx, use_data_val, data_val, pre_data_bytes) orelse return null;
        owned_data = rd.owned;
        const data_bytes = rd.bytes;
        let ctr16: [16]u8 = [0; 16];
        @memcpy(&ctr16, counter);
        const out = unsafe { alloc.alloc(u8, data_bytes.len) } catch {
            * = webidlThrowTypeError(ctx, "Out of memory");
            return null;
        };
        if (data_bytes.len > 0) {
            ctrXorBlock(out, data_bytes, ctr16, ctr_bits, kdata.raw_bytes);
        }
        return out;
    } else if (std.mem.eql(u8, entry.upper_name, "AES-OCB")) {
        const iv = extractPropBytesOpt(ctx, alg_val, "iv") orelse {
            * = webidlThrowTypeError(ctx, "AES-OCB requires an 'iv' BufferSource.");
            return null;
        };
        defer freeAllocSlice(iv);
        if (iv.len < 1 || iv.len > 15) {
            * = webidlThrowDOMException(ctx, "AES-OCB 'iv' must be between 1 and 15 bytes.", "OperationError");
            return null;
        }
        let aad: []u8 = dupeSliceC("");
        if (a_opt := extractPropBytesOpt(ctx, alg_val, "additionalData")) {
            aad = a_opt;
        }
        defer freeAllocSlice(aad);

        const tag_v = unsafe { JS_GetPropertyStr(ctx, alg_val, "tagLength") };
        defer JS_FreeValue(ctx, tag_v);
        let tag_bits: usize = 128;
        if (!jsIsUndefined(tag_v)) {
            let tag_i: i64 = 0;
            if (JS_ToInt64(ctx, &tag_i, tag_v) != 0 ||
                (tag_i != 64 && tag_i != 96 && tag_i != 128)) {
                * = webidlThrowDOMException(ctx, "AES-OCB tagLength must be 64, 96, or 128.", "OperationError");
                return null;
            }
            tag_bits = @as(usize, @intCast(tag_i));
        }
        const tag_bytes: usize = tag_bits / 8;

        if (kdata.raw_bytes.len != 16 && kdata.raw_bytes.len != 24 && kdata.raw_bytes.len != 32) {
            * = webidlThrowDOMException(ctx, "AES-OCB key must be 128, 192, or 256 bits.", "OperationError");
            return null;
        }
        const rd = resolveCipherData(ctx, use_data_val, data_val, pre_data_bytes) orelse return null;
        owned_data = rd.owned;
        const data_bytes = rd.bytes;

        const out_opt = opensslAesOcbCrypt(is_encrypt, kdata.raw_bytes, iv, aad, data_bytes, tag_bytes);
        if (out_opt == null) {
            * = webidlThrowDOMException(ctx, if (is_encrypt) "AES-OCB encryption failed." else "AES-OCB authentication failed.", "OperationError");
            return null;
        }
        return out_opt.?;
    }

    * = webidlThrowDOMException(ctx, "Unsupported cipher algorithm.", "NotSupportedError");
    return null;
}

fn subtleCipherCoreWithUsage(ctx: *JSContext, argc: i32, argv: [*]const JSValue!, is_encrypt: bool, req_usage: u32): JSValue {
    if (argc < 3) {
        return rejectTypeError(ctx, if (is_encrypt) "Failed to execute 'encrypt' on 'SubtleCrypto': 3 arguments required." else "Failed to execute 'decrypt' on 'SubtleCrypto': 3 arguments required.");
    }
    const alg_val = unsafe { argv[0] };
    const key_val = unsafe { argv[1] };
    const data_val = unsafe { argv[2] };

    const raw_name = extractAlgName(ctx, alg_val) orelse return rejectFromPendingException(ctx);
    defer unsafe { std.heap.c_allocator.free(raw_name); }

    const out_opt = subtleCipherBytesWithAlg(ctx, raw_name, alg_val, key_val, data_val, "", true, is_encrypt, req_usage);
    if (out_opt == null) {
        return rejectFromPendingException(ctx);
    }
    const out = out_opt.?;
    defer freeAllocSlice(out);
    const ab = unsafe { JS_NewArrayBufferCopy(ctx, @ptrCast(out.ptr), out.len) };
    return makeResolvedPromise(ctx, ab);
}

@c fn qjs_subtle_encrypt(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    return subtleCipherCoreWithUsage(ctx, argc, argv, true, @as(u32, USAGE_ENCRYPT));
}

@c fn qjs_subtle_decrypt(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    return subtleCipherCoreWithUsage(ctx, argc, argv, false, @as(u32, USAGE_DECRYPT));
}

@c fn qjs_subtle_wrap_key(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 4) {
        return rejectTypeError(ctx, "Failed to execute 'wrapKey' on 'SubtleCrypto': 4 arguments required.");
    }
    const fmt = jsValToAllocString(ctx, unsafe { argv[0] }) orelse return rejectTypeError(ctx, "Invalid format.");
    defer unsafe { std.heap.c_allocator.free(fmt); }
    const key_val = unsafe { argv[1] };
    const wrapping_key_val = unsafe { argv[2] };
    const wrap_alg_val = unsafe { argv[3] };

    const kptr = JS_GetOpaque(key_val, g_crypto_key_class_id);
    if (kptr == null) {
        return rejectTypeError(ctx, "Failed to execute 'wrapKey' on 'SubtleCrypto': parameter 2 is not of type 'CryptoKey'.");
    }
    const key_data = unsafe { @as(*CryptoKeyData, @ptrCast(kptr.?)) };
    if (!key_data.extractable) {
        return rejectDOMException(ctx, "Key is not extractable.", "InvalidAccessError");
    }

    const wkptr = JS_GetOpaque(wrapping_key_val, g_crypto_key_class_id);
    if (wkptr == null) {
        return rejectTypeError(ctx, "Failed to execute 'wrapKey' on 'SubtleCrypto': parameter 3 is not of type 'CryptoKey'.");
    }
    const wk_data = unsafe { @as(*CryptoKeyData, @ptrCast(wkptr.?)) };
    if ((wk_data.usages_mask & USAGE_WRAP_KEY) == 0) {
        return rejectDOMException(ctx, "Wrapping key does not support 'wrapKey'.", "InvalidAccessError");
    }

    const exported = exportKeyCore(ctx, fmt, key_data);
    if (jsIsException(exported)) {
        return rejectFromPendingException(ctx);
    }

    const alloc = std.heap.c_allocator;
    let pt_bytes: []u8 = [];
    if (std.mem.eql(u8, fmt, "jwk")) {
        const js_str = JS_JSONStringify(ctx, exported, jsUndefined(), jsUndefined());
        JS_FreeValue(ctx, exported);
        if (jsIsException(js_str)) {
            return rejectFromPendingException(ctx);
        }
        const s_opt = jsValToAllocString(ctx, js_str);
        JS_FreeValue(ctx, js_str);
        if (s_opt == null) {
            return rejectTypeError(ctx, "Failed to stringify JWK.");
        }
        pt_bytes = s_opt.?;
    } else {
        const b_opt = webidlExtractBytes(ctx, exported, alloc);
        JS_FreeValue(ctx, exported);
        if (b_opt == null) {
            return rejectTypeError(ctx, "Failed to extract exported key bytes.");
        }
        pt_bytes = b_opt.?;
    }
    defer freeAllocSlice(pt_bytes);

    const wrapped_opt = subtleCipherBytesWithUsage(ctx, wrap_alg_val, wrapping_key_val, pt_bytes, true, @as(u32, USAGE_WRAP_KEY));
    if (wrapped_opt == null) {
        return rejectFromPendingException(ctx);
    }
    const wrapped = wrapped_opt.?;
    defer freeAllocSlice(wrapped);
    const ab = unsafe { JS_NewArrayBufferCopy(ctx, @ptrCast(wrapped.ptr), wrapped.len) };
    return makeResolvedPromise(ctx, ab);
}

@c fn qjs_subtle_unwrap_key(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 7) {
        return rejectTypeError(ctx, "Failed to execute 'unwrapKey' on 'SubtleCrypto': 7 arguments required.");
    }
    const fmt = jsValToAllocString(ctx, unsafe { argv[0] }) orelse return rejectTypeError(ctx, "Invalid format.");
    defer unsafe { std.heap.c_allocator.free(fmt); }
    if (!isValidKeyFormat(fmt)) {
        return rejectTypeError(ctx, "Invalid key format.");
    }

    const alloc = std.heap.c_allocator;
    const wrapped_opt = webidlExtractBytes(ctx, unsafe { argv[1] }, alloc);
    if (wrapped_opt == null) {
        return rejectTypeError(ctx, "Detached or invalid wrappedKey buffer.");
    }
    const wrapped_bytes = wrapped_opt.?;
    defer freeAllocSlice(wrapped_bytes);

    const unwrapped_opt = subtleCipherBytesWithUsage(ctx, unsafe { argv[3] }, unsafe { argv[2] }, wrapped_bytes, false, @as(u32, USAGE_UNWRAP_KEY));
    if (unwrapped_opt == null) {
        return rejectFromPendingException(ctx);
    }
    const unwrapped = unwrapped_opt.?;
    defer freeAllocSlice(unwrapped);

    let key_data_val = jsUndefined();
    if (std.mem.eql(u8, fmt, "jwk")) {
        let zbuf = unsafe { alloc.alloc(u8, unwrapped.len + 1) } catch return rejectTypeError(ctx, "Out of memory");
        defer unsafe { alloc.free(zbuf); }
        if (unwrapped.len > 0) @memcpy(zbuf[0..unwrapped.len], unwrapped);
        zbuf[unwrapped.len] = 0;
        const parsed = unsafe { JS_ParseJSON(ctx, @ptrCast(zbuf.ptr), unwrapped.len, "jwk") };
        if (jsIsException(parsed)) {
            const ex = JS_GetException(ctx);
            JS_FreeValue(ctx, ex);
            return rejectDOMException(ctx, "Failed to parse unwrapped JWK.", "DataError");
        }
        if (parsed.tag != JS_TAG_OBJECT || JS_IsArray(parsed)) {
            JS_FreeValue(ctx, parsed);
            return rejectDOMException(ctx, "Unwrapped JWK is not an object.", "DataError");
        }
        key_data_val = parsed;
    } else {
        key_data_val = unsafe { JS_NewArrayBufferCopy(ctx, @ptrCast(unwrapped.ptr), unwrapped.len) };
    }
    defer JS_FreeValue(ctx, key_data_val);

    let import_args: [5]JSValue = [
        unsafe { argv[0] },
        key_data_val,
        unsafe { argv[4] },
        unsafe { argv[5] },
        unsafe { argv[6] },
    ];
    return qjs_subtle_import_key(ctx, this_val, 5, unsafe { @ptrCast(&import_args[0]) });
}

// ============================================================================
// SubtleCrypto.prototype.getPublicKey(key, keyUsages)
// ============================================================================

@c fn qjs_subtle_get_public_key(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) {
        return rejectTypeError(ctx, "Failed to execute 'getPublicKey' on 'SubtleCrypto': 2 arguments required.");
    }
    const kptr = webidlCheckBrand(ctx, unsafe { argv[0] }, g_crypto_key_class_id);
    if (kptr == null) {
        const ex = JS_GetException(ctx);
        JS_FreeValue(ctx, ex);
        return rejectTypeError(ctx, "Failed to execute 'getPublicKey' on 'SubtleCrypto': parameter 1 is not of type 'CryptoKey'.");
    }
    const kdata = unsafe { @as(*CryptoKeyData, @ptrCast(kptr.?)) };
    const entry_idx = lookupAlgEntry(kdata.alg_name) orelse {
        return rejectDOMException(ctx, "Unrecognized or unsupported algorithm.", "NotSupportedError");
    };
    const entry = CRYPTO_GEN_SUPPORTED[entry_idx];
    if (!entry.asymmetric || kdata.key_type == 2) {
        return rejectDOMException(ctx, "The key's algorithm does not support getPublicKey.", "NotSupportedError");
    }
    if (kdata.key_type != 1) {
        return rejectDOMException(ctx, "The provided key is not a private key.", "InvalidAccessError");
    }
    const usages_mask = parseUsagesMask(ctx, unsafe { argv[1] });
    if (usages_mask == 0xFFFF) {
        return rejectFromPendingException(ctx);
    }
    if ((usages_mask & ~entry.pub_mask) != 0) {
        return rejectDOMException(ctx, "Cannot create a key using the specified key usages.", "SyntaxError");
    }

    let pub_raw: []const u8 = "";
    let alloc_pub: []u8 = [];
    defer if (alloc_pub.len > 0) unsafe { std.heap.c_allocator.free(alloc_pub); }
    let ed_pub_buf: [32]u8 = [0; 32];
    let ed448_pub_buf: [57]u8 = [0; 57];
    let x448_pub_buf: [56]u8 = [0; 56];
    let p256_pub_buf: [65]u8 = [0; 65];
    let p384_pub_buf: [97]u8 = [0; 97];
    let p521_pub_buf: [133]u8 = [0; 133];

    if (std.mem.startsWith(u8, entry.upper_name, "RSA")) {
        if (spki := rsaPublicFromPkcs8(kdata.raw_bytes)) {
            alloc_pub = spki;
        } else {
            return rejectDOMException(ctx, "Failed to derive RSA public key.", "OperationError");
        }
        pub_raw = alloc_pub;
    } else if (std.mem.eql(u8, entry.upper_name, "ED25519") && kdata.raw_bytes.len == 32) {
        let s32: [32]u8 = [0; 32];
        @memcpy(&s32, kdata.raw_bytes);
        const kp = std.crypto.sign.Ed25519.KeyPair.generateDeterministic(s32) catch {
            return rejectDOMException(ctx, "Failed to derive Ed25519 public key.", "OperationError");
        };
        ed_pub_buf = kp.public_key.toBytes();
        pub_raw = ed_pub_buf[0..32];
    } else if (std.mem.eql(u8, entry.upper_name, "ED448")) {
        if (pk448 := ed448PubFromPriv(kdata.raw_bytes)) {
            ed448_pub_buf = pk448;
        } else {
            return rejectDOMException(ctx, "Failed to derive Ed448 public key.", "OperationError");
        }
        pub_raw = ed448_pub_buf[0..57];
    } else if (std.mem.eql(u8, entry.upper_name, "X25519") && kdata.raw_bytes.len == 32) {
        let s32: [32]u8 = [0; 32];
        @memcpy(&s32, kdata.raw_bytes);
        ed_pub_buf = std.crypto.dh.X25519.recoverPublicKey(s32);
        pub_raw = ed_pub_buf[0..32];
    } else if (std.mem.eql(u8, entry.upper_name, "X448")) {
        if (pk_x448 := x448PubFromPriv(kdata.raw_bytes)) {
            x448_pub_buf = pk_x448;
        } else {
            return rejectDOMException(ctx, "Failed to derive X448 public key.", "OperationError");
        }
        pub_raw = x448_pub_buf[0..56];
    } else if (std.mem.eql(u8, entry.upper_name, "ECDSA") || std.mem.eql(u8, entry.upper_name, "ECDH")) {
        if (std.mem.eql(u8, kdata.named_curve, "P-256") && kdata.raw_bytes.len == 32) {
            let s32: [32]u8 = [0; 32];
            @memcpy(&s32, kdata.raw_bytes);
            const pt = std.crypto.ecc.P256.basePoint.mul(s32, .big) catch {
                return rejectDOMException(ctx, "Failed to derive P-256 public key.", "OperationError");
            };
            p256_pub_buf = pt.toUncompressedSec1();
            pub_raw = p256_pub_buf[0..65];
        } else if (std.mem.eql(u8, kdata.named_curve, "P-384") && kdata.raw_bytes.len == 48) {
            let s48: [48]u8 = [0; 48];
            @memcpy(&s48, kdata.raw_bytes);
            const pt = std.crypto.ecc.P384.basePoint.mul(s48, .big) catch {
                return rejectDOMException(ctx, "Failed to derive P-384 public key.", "OperationError");
            };
            p384_pub_buf = pt.toUncompressedSec1();
            pub_raw = p384_pub_buf[0..97];
        } else if (std.mem.eql(u8, kdata.named_curve, "P-521")) {
            const info = ecP521PrivateInfo(kdata.raw_bytes) orelse {
                return rejectDOMException(ctx, "Failed to derive P-521 public key.", "OperationError");
            };
            p521_pub_buf = info.pub_sec1;
            pub_raw = p521_pub_buf[0..133];
        } else {
            return rejectDOMException(ctx, "Unsupported EC curve for getPublicKey.", "NotSupportedError");
        }
    } else if (mldsaVariantFromName(entry.upper_name) != 0) {
        const mv = mldsaVariantFromName(entry.upper_name);
        if (mpk := mldsaPubFromPriv(mv, kdata.raw_bytes)) {
            alloc_pub = mpk;
        } else {
            return rejectDOMException(ctx, "Failed to derive ML-DSA public key.", "OperationError");
        }
        pub_raw = alloc_pub;
    } else if (mlkemVariantFromName(entry.upper_name) != 0) {
        const kv = mlkemVariantFromName(entry.upper_name);
        if (kpk := mlkemPubFromPriv(kv, kdata.raw_bytes)) {
            alloc_pub = kpk;
        } else {
            return rejectDOMException(ctx, "Failed to derive ML-KEM public key.", "OperationError");
        }
        pub_raw = alloc_pub;
    } else {
        return rejectDOMException(ctx, "Algorithm does not support getPublicKey.", "NotSupportedError");
    }

    const pub_key = createCryptoKeyObj(
        ctx,
        0,
        true,
        kdata.alg_name,
        kdata.hash_name,
        kdata.named_curve,
        kdata.length,
        kdata.modulus_length,
        kdata.public_exponent,
        usages_mask,
        pub_raw,
        "",
    );
    return makeResolvedPromise(ctx, pub_key);
}

// ============================================================================
// ML-KEM encapsulateBits / decapsulateBits / encapsulateKey / decapsulateKey
// ============================================================================

fn importSharedSecretKey(
    ctx: *JSContext,
    shared_secret: []const u8,
    alg_val: JSValue,
    extractable: bool,
    usages_val: JSValue,
): JSValue {
    const alg_name_raw = extractAlgName(ctx, alg_val) orelse return jsException();
    defer unsafe { std.heap.c_allocator.free(alg_name_raw); }
    const entry_idx = lookupAlgEntry(alg_name_raw) orelse {
        * = webidlThrowDOMException(ctx, "Unrecognized or unsupported sharedKeyAlgorithm.", "NotSupportedError");
        return jsException();
    };
    const entry = CRYPTO_GEN_SUPPORTED[entry_idx];
    if (entry.asymmetric) {
        * = webidlThrowDOMException(ctx, "sharedKeyAlgorithm must be a symmetric algorithm.", "NotSupportedError");
        return jsException();
    }
    const usages_mask = parseUsagesMask(ctx, usages_val);
    if (usages_mask == 0xFFFF) return jsException();
    if (usages_mask == 0 || (usages_mask & ~entry.allowed_mask) != 0) {
        * = webidlThrowDOMException(ctx, "Cannot create a key using the specified key usages.", "SyntaxError");
        return jsException();
    }

    let norm_hash: []const u8 = "";
    let key_length: i64 = -1;
    const ss_bits: i64 = @as(i64, @intCast(shared_secret.len * 8));

    if (std.mem.eql(u8, entry.upper_name, "HMAC")) {
        norm_hash = extractHashName(ctx, alg_val) orelse return jsException();
        key_length = ss_bits;
        if (alg_val.tag == JS_TAG_OBJECT) {
            const lv = unsafe { JS_GetPropertyStr(ctx, alg_val, "length") };
            defer JS_FreeValue(ctx, lv);
            if (!jsIsUndefined(lv)) {
                let lf: f64 = 0.0;
                if (JS_ToFloat64(ctx, &lf, lv) != 0 || !std.math.isFinite(lf) || lf <= 0.0 || @as(i64, @intFromFloat(lf)) != ss_bits) {
                    * = webidlThrowDOMException(ctx, "HMAC length does not match shared secret length.", "DataError");
                    return jsException();
                }
            }
        }
    } else if (std.mem.startsWith(u8, entry.upper_name, "AES-")) {
        key_length = ss_bits;
        if (alg_val.tag == JS_TAG_OBJECT) {
            const lv = unsafe { JS_GetPropertyStr(ctx, alg_val, "length") };
            defer JS_FreeValue(ctx, lv);
            if (!jsIsUndefined(lv)) {
                let lf: f64 = 0.0;
                if (JS_ToFloat64(ctx, &lf, lv) != 0 || !std.math.isFinite(lf) || @as(i64, @intFromFloat(lf)) != ss_bits) {
                    * = webidlThrowDOMException(ctx, "AES key length does not match shared secret length.", "DataError");
                    return jsException();
                }
            }
        }
    } else if (std.mem.eql(u8, entry.upper_name, "CHACHA20-POLY1305")) {
        if (shared_secret.len != 32) {
            * = webidlThrowDOMException(ctx, "ChaCha20-Poly1305 requires a 256-bit key.", "DataError");
            return jsException();
        }
    } else if (std.mem.eql(u8, entry.upper_name, "HKDF") || std.mem.eql(u8, entry.upper_name, "PBKDF2") ||
        std.mem.eql(u8, entry.upper_name, "KMAC128") || std.mem.eql(u8, entry.upper_name, "KMAC256")) {
        // Variable length secret accepted
    } else {
        * = webidlThrowDOMException(ctx, "Unsupported sharedKeyAlgorithm for encapsulation.", "NotSupportedError");
        return jsException();
    }

    const key_obj = createCryptoKeyObj(ctx, 2, extractable, entry.norm_name, norm_hash, "", key_length, -1, "", usages_mask, shared_secret, "");
    if (!jsIsException(key_obj)) {
        const ptr = JS_GetOpaque(key_obj, g_crypto_key_class_id);
        if (ptr != null) {
            const data = unsafe { @as(*CryptoKeyData, @ptrCast(ptr.?)) };
            const ordered = buildOrderedUsagesJsArray(ctx, usages_val, true);
            if (!jsIsException(ordered) && !jsIsUndefined(ordered)) {
                data.cached_usages = ordered;
            }
        }
    }
    return key_obj;
}

@c fn qjs_subtle_encapsulate_bits(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) {
        return rejectTypeError(ctx, "Failed to execute 'encapsulateBits' on 'SubtleCrypto': 2 arguments required.");
    }
    const alg_name_raw = extractAlgName(ctx, unsafe { argv[0] }) orelse return rejectFromPendingException(ctx);
    defer unsafe { std.heap.c_allocator.free(alg_name_raw); }
    const entry_idx = lookupAlgEntry(alg_name_raw) orelse {
        return rejectDOMException(ctx, "Unrecognized or unsupported encapsulation algorithm.", "NotSupportedError");
    };
    const entry = CRYPTO_GEN_SUPPORTED[entry_idx];
    const kv = mlkemVariantFromName(entry.upper_name);
    if (kv == 0) {
        return rejectDOMException(ctx, "Algorithm does not support encapsulateBits.", "NotSupportedError");
    }
    const kptr = webidlCheckBrand(ctx, unsafe { argv[1] }, g_crypto_key_class_id);
    if (kptr == null) {
        const ex = JS_GetException(ctx);
        JS_FreeValue(ctx, ex);
        return rejectTypeError(ctx, "Failed to execute 'encapsulateBits' on 'SubtleCrypto': parameter 2 is not of type 'CryptoKey'.");
    }
    const kdata = unsafe { @as(*CryptoKeyData, @ptrCast(kptr.?)) };
    if (kdata.key_type != 0 || !std.mem.eql(u8, kdata.alg_name, entry.norm_name) || (kdata.usages_mask & USAGE_ENCAPSULATE_BITS) == 0) {
        return rejectDOMException(ctx, "Key does not support encapsulateBits for this algorithm.", "InvalidAccessError");
    }
    const enc = mlkemEncapsulate(kv, kdata.raw_bytes) orelse {
        return rejectDOMException(ctx, "ML-KEM encapsulation failed.", "OperationError");
    };
    defer unsafe { std.heap.c_allocator.free(enc.shared_secret); }
    defer unsafe { std.heap.c_allocator.free(enc.ciphertext); }

    const out = JS_NewObject(ctx);
    const ss_ab = unsafe { JS_NewArrayBufferCopy(ctx, @ptrCast(enc.shared_secret.ptr), enc.shared_secret.len) };
    const ct_ab = unsafe { JS_NewArrayBufferCopy(ctx, @ptrCast(enc.ciphertext.ptr), enc.ciphertext.len) };
    unsafe {
        * = JS_SetPropertyStr(ctx, out, "sharedKey", ss_ab);
        * = JS_SetPropertyStr(ctx, out, "ciphertext", ct_ab);
    }
    return makeResolvedPromise(ctx, out);
}

@c fn qjs_subtle_decapsulate_bits(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 3) {
        return rejectTypeError(ctx, "Failed to execute 'decapsulateBits' on 'SubtleCrypto': 3 arguments required.");
    }
    const alg_name_raw = extractAlgName(ctx, unsafe { argv[0] }) orelse return rejectFromPendingException(ctx);
    defer unsafe { std.heap.c_allocator.free(alg_name_raw); }
    const entry_idx = lookupAlgEntry(alg_name_raw) orelse {
        return rejectDOMException(ctx, "Unrecognized or unsupported decapsulation algorithm.", "NotSupportedError");
    };
    const entry = CRYPTO_GEN_SUPPORTED[entry_idx];
    const kv = mlkemVariantFromName(entry.upper_name);
    if (kv == 0) {
        return rejectDOMException(ctx, "Algorithm does not support decapsulateBits.", "NotSupportedError");
    }
    const kptr = webidlCheckBrand(ctx, unsafe { argv[1] }, g_crypto_key_class_id);
    if (kptr == null) {
        const ex = JS_GetException(ctx);
        JS_FreeValue(ctx, ex);
        return rejectTypeError(ctx, "Failed to execute 'decapsulateBits' on 'SubtleCrypto': parameter 2 is not of type 'CryptoKey'.");
    }
    const kdata = unsafe { @as(*CryptoKeyData, @ptrCast(kptr.?)) };
    if (kdata.key_type != 1 || !std.mem.eql(u8, kdata.alg_name, entry.norm_name) || (kdata.usages_mask & USAGE_DECAPSULATE_BITS) == 0) {
        return rejectDOMException(ctx, "Key does not support decapsulateBits for this algorithm.", "InvalidAccessError");
    }
    const ct = webidlExtractBytes(ctx, unsafe { argv[2] }, std.heap.c_allocator) orelse {
        return rejectTypeError(ctx, "Failed to execute 'decapsulateBits' on 'SubtleCrypto': parameter 3 is not a BufferSource.");
    };
    defer unsafe { std.heap.c_allocator.free(ct); }
    const ss = mlkemDecapsulate(kv, kdata.raw_bytes, ct) orelse {
        return rejectDOMException(ctx, "ML-KEM decapsulation failed.", "OperationError");
    };
    defer unsafe { std.heap.c_allocator.free(ss); }
    const ss_ab = unsafe { JS_NewArrayBufferCopy(ctx, @ptrCast(ss.ptr), ss.len) };
    return makeResolvedPromise(ctx, ss_ab);
}

@c fn qjs_subtle_encapsulate_key(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 5) {
        return rejectTypeError(ctx, "Failed to execute 'encapsulateKey' on 'SubtleCrypto': 5 arguments required.");
    }
    const alg_name_raw = extractAlgName(ctx, unsafe { argv[0] }) orelse return rejectFromPendingException(ctx);
    defer unsafe { std.heap.c_allocator.free(alg_name_raw); }
    const entry_idx = lookupAlgEntry(alg_name_raw) orelse {
        return rejectDOMException(ctx, "Unrecognized or unsupported encapsulation algorithm.", "NotSupportedError");
    };
    const entry = CRYPTO_GEN_SUPPORTED[entry_idx];
    const kv = mlkemVariantFromName(entry.upper_name);
    if (kv == 0) {
        return rejectDOMException(ctx, "Algorithm does not support encapsulateKey.", "NotSupportedError");
    }
    const kptr = webidlCheckBrand(ctx, unsafe { argv[1] }, g_crypto_key_class_id);
    if (kptr == null) {
        const ex = JS_GetException(ctx);
        JS_FreeValue(ctx, ex);
        return rejectTypeError(ctx, "Failed to execute 'encapsulateKey' on 'SubtleCrypto': parameter 2 is not of type 'CryptoKey'.");
    }
    const kdata = unsafe { @as(*CryptoKeyData, @ptrCast(kptr.?)) };
    if (kdata.key_type != 0 || !std.mem.eql(u8, kdata.alg_name, entry.norm_name) || (kdata.usages_mask & USAGE_ENCAPSULATE_KEY) == 0) {
        return rejectDOMException(ctx, "Key does not support encapsulateKey for this algorithm.", "InvalidAccessError");
    }
    const enc = mlkemEncapsulate(kv, kdata.raw_bytes) orelse {
        return rejectDOMException(ctx, "ML-KEM encapsulation failed.", "OperationError");
    };
    defer unsafe { std.heap.c_allocator.free(enc.shared_secret); }
    defer unsafe { std.heap.c_allocator.free(enc.ciphertext); }

    const extractable = jsToBool(ctx, unsafe { argv[3] });
    const sk_obj = importSharedSecretKey(ctx, enc.shared_secret, unsafe { argv[2] }, extractable, unsafe { argv[4] });
    if (jsIsException(sk_obj)) return rejectFromPendingException(ctx);

    const out = JS_NewObject(ctx);
    const ct_ab = unsafe { JS_NewArrayBufferCopy(ctx, @ptrCast(enc.ciphertext.ptr), enc.ciphertext.len) };
    unsafe {
        * = JS_SetPropertyStr(ctx, out, "sharedKey", sk_obj);
        * = JS_SetPropertyStr(ctx, out, "ciphertext", ct_ab);
    }
    return makeResolvedPromise(ctx, out);
}

@c fn qjs_subtle_decapsulate_key(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 6) {
        return rejectTypeError(ctx, "Failed to execute 'decapsulateKey' on 'SubtleCrypto': 6 arguments required.");
    }
    const alg_name_raw = extractAlgName(ctx, unsafe { argv[0] }) orelse return rejectFromPendingException(ctx);
    defer unsafe { std.heap.c_allocator.free(alg_name_raw); }
    const entry_idx = lookupAlgEntry(alg_name_raw) orelse {
        return rejectDOMException(ctx, "Unrecognized or unsupported decapsulation algorithm.", "NotSupportedError");
    };
    const entry = CRYPTO_GEN_SUPPORTED[entry_idx];
    const kv = mlkemVariantFromName(entry.upper_name);
    if (kv == 0) {
        return rejectDOMException(ctx, "Algorithm does not support decapsulateKey.", "NotSupportedError");
    }
    const kptr = webidlCheckBrand(ctx, unsafe { argv[1] }, g_crypto_key_class_id);
    if (kptr == null) {
        const ex = JS_GetException(ctx);
        JS_FreeValue(ctx, ex);
        return rejectTypeError(ctx, "Failed to execute 'decapsulateKey' on 'SubtleCrypto': parameter 2 is not of type 'CryptoKey'.");
    }
    const kdata = unsafe { @as(*CryptoKeyData, @ptrCast(kptr.?)) };
    if (kdata.key_type != 1 || !std.mem.eql(u8, kdata.alg_name, entry.norm_name) || (kdata.usages_mask & USAGE_DECAPSULATE_KEY) == 0) {
        return rejectDOMException(ctx, "Key does not support decapsulateKey for this algorithm.", "InvalidAccessError");
    }
    const ct = webidlExtractBytes(ctx, unsafe { argv[2] }, std.heap.c_allocator) orelse {
        return rejectTypeError(ctx, "Failed to execute 'decapsulateKey' on 'SubtleCrypto': parameter 3 is not a BufferSource.");
    };
    defer unsafe { std.heap.c_allocator.free(ct); }
    const ss = mlkemDecapsulate(kv, kdata.raw_bytes, ct) orelse {
        return rejectDOMException(ctx, "ML-KEM decapsulation failed.", "OperationError");
    };
    defer unsafe { std.heap.c_allocator.free(ss); }

    const extractable = jsToBool(ctx, unsafe { argv[4] });
    const sk_obj = importSharedSecretKey(ctx, ss, unsafe { argv[3] }, extractable, unsafe { argv[5] });
    if (jsIsException(sk_obj)) return rejectFromPendingException(ctx);
    return makeResolvedPromise(ctx, sk_obj);
}

// ============================================================================
// SubtleCrypto.supports(operation, algorithm, lengthOrAdditionalAlgorithm)
// ============================================================================

fn supportsAlgUpper(ctx: *JSContext, alg: JSValue, buf: []u8): ([]const u8)? {
    let name_val = jsUndefined();
    if (alg.tag == JS_TAG_STRING) {
        name_val = JS_DupValue(ctx, alg);
    } else if (alg.tag == JS_TAG_OBJECT) {
        name_val = unsafe { JS_GetPropertyStr(ctx, alg, "name") };
        if (jsIsException(name_val)) {
            const ex = JS_GetException(ctx);
            JS_FreeValue(ctx, ex);
            return null;
        }
    } else {
        return null;
    }
    defer JS_FreeValue(ctx, name_val);
    if (jsIsUndefined(name_val) || jsIsNull(name_val)) return null;
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, name_val, 0);
    if (ptr == null) {
        const ex = JS_GetException(ctx);
        JS_FreeValue(ctx, ex);
        return null;
    }
    defer JS_FreeCString(ctx, ptr);
    if (len == 0 || len > buf.len) return null;
    const src = unsafe { ptr.?[0..len] };
    let i: usize = 0;
    while (i < len) : (i += 1) {
        buf[i] = std.ascii.toUpper(src[i]);
    }
    return buf[0..len];
}

fn supportsHashBits(ctx: *JSContext, alg_obj: JSValue): i64 {
    const hv = unsafe { JS_GetPropertyStr(ctx, alg_obj, "hash") };
    defer JS_FreeValue(ctx, hv);
    if (jsIsException(hv)) {
        const ex = JS_GetException(ctx);
        JS_FreeValue(ctx, ex);
        return -1;
    }
    if (jsIsUndefined(hv)) return 0; // omitted
    let hbuf: [64]u8 = [0; 64];
    const hup = supportsAlgUpper(ctx, hv, &hbuf) orelse return -1;
    if (std.mem.eql(u8, hup, "SHA-1")) return 160;
    if (std.mem.eql(u8, hup, "SHA-256")) return 256;
    if (std.mem.eql(u8, hup, "SHA-384")) return 384;
    if (std.mem.eql(u8, hup, "SHA-512")) return 512;
    return -1;
}

fn supportsIsValidCurve(ctx: *JSContext, alg_obj: JSValue): i64 {
    const cv = unsafe { JS_GetPropertyStr(ctx, alg_obj, "namedCurve") };
    defer JS_FreeValue(ctx, cv);
    if (jsIsException(cv)) {
        const ex = JS_GetException(ctx);
        JS_FreeValue(ctx, ex);
        return -1;
    }
    if (jsIsUndefined(cv)) return 0; // omitted
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, cv, 0);
    if (ptr == null) {
        const ex = JS_GetException(ctx);
        JS_FreeValue(ctx, ex);
        return -1;
    }
    defer JS_FreeCString(ctx, ptr);
    const s = unsafe { ptr.?[0..len] };
    if (std.mem.eql(u8, s, "P-256")) return 256;
    if (std.mem.eql(u8, s, "P-384")) return 384;
    if (std.mem.eql(u8, s, "P-521")) return 528;
    return -1;
}

fn supportsReadOptU32(ctx: *JSContext, obj: JSValue, prop: [*:0]const u8!): i64 {
    // Returns -2 if omitted/undefined, -1 if invalid, >=0 if valid integer
    const v = unsafe { JS_GetPropertyStr(ctx, obj, prop) };
    defer JS_FreeValue(ctx, v);
    if (jsIsException(v)) {
        const ex = JS_GetException(ctx);
        JS_FreeValue(ctx, ex);
        return -1;
    }
    if (jsIsUndefined(v)) return -2;
    let f: f64 = 0.0;
    if (JS_ToFloat64(ctx, &f, v) != 0) {
        const ex = JS_GetException(ctx);
        JS_FreeValue(ctx, ex);
        return -1;
    }
    if (!std.math.isFinite(f) || f < 0.0 || f > 4294967295.0 || @floor(f) != f) return -1;
    return @as(i64, @intFromFloat(f));
}

fn supportsPropByteLen(ctx: *JSContext, obj: JSValue, prop: [*:0]const u8!): i64 {
    // Returns -2 if omitted/undefined, -1 if not BufferSource, >=0 byte length
    const v = unsafe { JS_GetPropertyStr(ctx, obj, prop) };
    defer JS_FreeValue(ctx, v);
    if (jsIsException(v)) {
        const ex = JS_GetException(ctx);
        JS_FreeValue(ctx, ex);
        return -1;
    }
    if (jsIsUndefined(v)) return -2;
    const bytes = webidlExtractBytes(ctx, v, std.heap.c_allocator) orelse {
        const ex = JS_GetException(ctx);
        JS_FreeValue(ctx, ex);
        return -1;
    };
    const blen: i64 = @as(i64, @intCast(bytes.len));
    unsafe { std.heap.c_allocator.free(bytes); }
    return blen;
}

fn supportsCheckRsaGenParams(ctx: *JSContext, alg_obj: JSValue): bool {
    const hb = supportsHashBits(ctx, alg_obj);
    if (hb < 0) return false;
    const ml = supportsReadOptU32(ctx, alg_obj, "modulusLength");
    if (ml == -1) return false;
    if (ml >= 0 && ml < 4) return false;

    const pe_v = unsafe { JS_GetPropertyStr(ctx, alg_obj, "publicExponent") };
    defer JS_FreeValue(ctx, pe_v);
    if (jsIsException(pe_v)) {
        const ex = JS_GetException(ctx);
        JS_FreeValue(ctx, ex);
        return false;
    }
    if (!jsIsUndefined(pe_v)) {
        if (JS_GetTypedArrayType(pe_v) != 2) return false;
        let pe_len: usize = 0;
        const pe_ptr = JS_GetUint8Array(ctx, &pe_len, pe_v);
        if (pe_ptr == null || pe_len == 0) return false;
        const raw = unsafe { pe_ptr.?[0..pe_len] };
        // Strip leading zeros
        let start: usize = 0;
        while (start < raw.len && raw[start] == 0) : (start += 1) {}
        if (start == raw.len) return false; // 0
        const trimmed = raw[start..];
        // Must be odd and >= 3
        if ((trimmed[trimmed.len - 1] & 1) == 0) return false;
        if (trimmed.len == 1 && trimmed[0] < 3) return false;
        // Must be < 2^modulusLength - 1 if modulusLength is specified
        if (ml > 0) {
            const first_byte = trimmed[0];
            let top_bits: i64 = 0;
            let b: u8 = first_byte;
            while (b > 0) : (b >>= 1) {
                top_bits += 1;
            }
            const bit_len: i64 = @as(i64, @intCast(trimmed.len - 1)) * 8 + top_bits;
            if (bit_len > ml) return false;
            if (bit_len == ml) {
                // Check if equal to 2^ml - 1 (all ml bits are 1)
                const expected_top: u8 = @as(u8, @intCast((@as(u16, 1) << @as(u4, @intCast(top_bits))) - 1));
                let all_ones = (first_byte == expected_top);
                if (all_ones) {
                    let j: usize = 1;
                    while (j < trimmed.len) : (j += 1) {
                        if (trimmed[j] != 0xff) {
                            all_ones = false;
                            break;
                        }
                    }
                }
                if (all_ones) return false;
            }
        }
    }
    return true;
}

fn supportsDerivedKeyReqBits(ctx: *JSContext, alg_val: JSValue): i64 {
    // Returns -1 if unsupported/invalid, 0 if variable length, >0 if fixed/required bits
    let buf: [64]u8 = [0; 64];
    const up = supportsAlgUpper(ctx, alg_val, &buf) orelse return -1;
    if (std.mem.eql(u8, up, "AES-CBC") || std.mem.eql(u8, up, "AES-CTR") ||
        std.mem.eql(u8, up, "AES-GCM") || std.mem.eql(u8, up, "AES-KW") ||
        std.mem.eql(u8, up, "AES-OCB")) {
        if (alg_val.tag != JS_TAG_OBJECT) return 256;
        const lv = supportsReadOptU32(ctx, alg_val, "length");
        if (lv == -2) return 256;
        if (lv == 128 || lv == 192 || lv == 256) return lv;
        return -1;
    }
    if (std.mem.eql(u8, up, "CHACHA20-POLY1305")) return 256;
    if (std.mem.eql(u8, up, "HMAC")) {
        let hb: i64 = 256;
        if (alg_val.tag == JS_TAG_OBJECT) {
            hb = supportsHashBits(ctx, alg_val);
            if (hb <= 0) return -1;
            const lv = supportsReadOptU32(ctx, alg_val, "length");
            if (lv == -1 || lv == 0) return -1;
            if (lv > 0) return lv;
        }
        // Default HMAC key length is the hash block size: 512 for SHA-1/SHA-256, 1024 for SHA-384/SHA-512
        if (hb == 160 || hb == 256) return 512;
        return 1024;
    }
    if (std.mem.eql(u8, up, "HKDF") || std.mem.eql(u8, up, "PBKDF2") ||
        std.mem.eql(u8, up, "KMAC128") || std.mem.eql(u8, up, "KMAC256")) {
        return 0;
    }
    return -1;
}

@c fn qjs_subtle_supports(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) {
        return webidlThrowTypeError(ctx, "Failed to execute 'supports' on 'SubtleCrypto': 2 arguments required.");
    }
    let op_len: usize = 0;
    const op_ptr = JS_ToCStringLen2(ctx, &op_len, unsafe { argv[0] }, 0);
    if (op_ptr == null) return jsException();
    defer JS_FreeCString(ctx, op_ptr);
    const op = unsafe { op_ptr.?[0..op_len] };

    const alg_val = unsafe { argv[1] };
    let alg_buf: [64]u8 = [0; 64];
    const up = supportsAlgUpper(ctx, alg_val, &alg_buf) orelse return jsBool(false);
    const is_obj = (alg_val.tag == JS_TAG_OBJECT);

    const is_rsa = std.mem.eql(u8, up, "RSASSA-PKCS1-V1_5") || std.mem.eql(u8, up, "RSA-PSS") || std.mem.eql(u8, up, "RSA-OAEP");
    const is_ec = std.mem.eql(u8, up, "ECDSA") || std.mem.eql(u8, up, "ECDH");
    const is_okp_sign = std.mem.eql(u8, up, "ED25519") || std.mem.eql(u8, up, "ED448");
    const is_okp_dh = std.mem.eql(u8, up, "X25519") || std.mem.eql(u8, up, "X448");
    const is_mldsa = std.mem.eql(u8, up, "ML-DSA-44") || std.mem.eql(u8, up, "ML-DSA-65") || std.mem.eql(u8, up, "ML-DSA-87");
    const is_mlkem = std.mem.eql(u8, up, "ML-KEM-512") || std.mem.eql(u8, up, "ML-KEM-768") || std.mem.eql(u8, up, "ML-KEM-1024");
    const is_aes = std.mem.eql(u8, up, "AES-CBC") || std.mem.eql(u8, up, "AES-CTR") || std.mem.eql(u8, up, "AES-GCM") || std.mem.eql(u8, up, "AES-KW") || std.mem.eql(u8, up, "AES-OCB");
    const is_chacha = std.mem.eql(u8, up, "CHACHA20-POLY1305");
    const is_hmac = std.mem.eql(u8, up, "HMAC");
    const is_kmac = std.mem.eql(u8, up, "KMAC128") || std.mem.eql(u8, up, "KMAC256");
    const is_hash = std.mem.eql(u8, up, "SHA-1") || std.mem.eql(u8, up, "SHA-256") || std.mem.eql(u8, up, "SHA-384") || std.mem.eql(u8, up, "SHA-512") ||
        std.mem.eql(u8, up, "SHA3-256") || std.mem.eql(u8, up, "SHA3-384") || std.mem.eql(u8, up, "SHA3-512") ||
        std.mem.eql(u8, up, "CSHAKE128") || std.mem.eql(u8, up, "CSHAKE256");
    const is_kdf = std.mem.eql(u8, up, "HKDF") || std.mem.eql(u8, up, "PBKDF2");

    if (std.mem.eql(u8, op, "digest")) {
        return jsBool(is_hash);
    }

    if (std.mem.eql(u8, op, "getPublicKey")) {
        return jsBool(is_rsa || is_ec || is_okp_sign || is_okp_dh || is_mldsa || is_mlkem);
    }

    if (std.mem.eql(u8, op, "generateKey")) {
        if (is_rsa) {
            if (is_obj) return jsBool(supportsCheckRsaGenParams(ctx, alg_val));
            return jsBool(true);
        }
        if (is_ec) {
            if (is_obj) return jsBool(supportsIsValidCurve(ctx, alg_val) >= 0);
            return jsBool(true);
        }
        if (is_okp_sign || is_okp_dh || is_mldsa || is_mlkem || is_chacha) {
            return jsBool(true);
        }
        if (is_aes) {
            if (is_obj) {
                const lv = supportsReadOptU32(ctx, alg_val, "length");
                if (lv == -2) return jsBool(true);
                return jsBool(lv == 128 || lv == 192 || lv == 256);
            }
            return jsBool(true);
        }
        if (is_hmac) {
            if (is_obj) {
                if (supportsHashBits(ctx, alg_val) < 0) return jsBool(false);
                const lv = supportsReadOptU32(ctx, alg_val, "length");
                if (lv == -1 || lv == 0) return jsBool(false);
            }
            return jsBool(true);
        }
        if (is_kmac) {
            if (is_obj) {
                const lv = supportsReadOptU32(ctx, alg_val, "length");
                if (lv == -1 || lv == 0) return jsBool(false);
            }
            return jsBool(true);
        }
        return jsBool(false);
    }

    if (std.mem.eql(u8, op, "importKey")) {
        if (is_rsa) {
            if (is_obj && supportsHashBits(ctx, alg_val) < 0) return jsBool(false);
            return jsBool(true);
        }
        if (is_ec) {
            if (is_obj && supportsIsValidCurve(ctx, alg_val) < 0) return jsBool(false);
            return jsBool(true);
        }
        if (is_hmac) {
            if (is_obj) {
                if (supportsHashBits(ctx, alg_val) < 0) return jsBool(false);
                const lv = supportsReadOptU32(ctx, alg_val, "length");
                if (lv == -1 || lv == 0) return jsBool(false);
            }
            return jsBool(true);
        }
        if (is_okp_sign || is_okp_dh || is_mldsa || is_mlkem || is_aes || is_chacha || is_kmac || is_kdf) {
            return jsBool(true);
        }
        return jsBool(false);
    }

    if (std.mem.eql(u8, op, "exportKey")) {
        return jsBool(is_rsa || is_ec || is_okp_sign || is_okp_dh || is_mldsa || is_mlkem || is_aes || is_chacha || is_hmac || is_kmac);
    }

    if (std.mem.eql(u8, op, "encrypt") || std.mem.eql(u8, op, "decrypt")) {
        if (std.mem.eql(u8, up, "RSA-OAEP")) return jsBool(true);
        if (std.mem.eql(u8, up, "AES-CBC")) {
            if (is_obj) {
                const iv_len = supportsPropByteLen(ctx, alg_val, "iv");
                if (iv_len == -1 || (iv_len >= 0 && iv_len != 16)) return jsBool(false);
            }
            return jsBool(true);
        }
        if (std.mem.eql(u8, up, "AES-CTR")) {
            if (is_obj) {
                const ctr_len = supportsPropByteLen(ctx, alg_val, "counter");
                if (ctr_len == -1 || (ctr_len >= 0 && ctr_len != 16)) return jsBool(false);
                const lv = supportsReadOptU32(ctx, alg_val, "length");
                if (lv == -1 || (lv >= 0 && (lv == 0 || lv > 128))) return jsBool(false);
            }
            return jsBool(true);
        }
        if (std.mem.eql(u8, up, "AES-GCM")) {
            if (is_obj) {
                const iv_len = supportsPropByteLen(ctx, alg_val, "iv");
                if (iv_len == -1 || iv_len == 0) return jsBool(false);
                const tl = supportsReadOptU32(ctx, alg_val, "tagLength");
                if (tl == -1) return jsBool(false);
                if (tl >= 0 && tl != 32 && tl != 64 && tl != 96 && tl != 104 && tl != 112 && tl != 120 && tl != 128) return jsBool(false);
            }
            return jsBool(true);
        }
        if (std.mem.eql(u8, up, "AES-OCB")) return jsBool(true);
        if (is_chacha) {
            if (is_obj) {
                const iv_len = supportsPropByteLen(ctx, alg_val, "iv");
                if (iv_len == -1 || (iv_len >= 0 && iv_len != 12)) return jsBool(false);
                const tl = supportsReadOptU32(ctx, alg_val, "tagLength");
                if (tl == -1 || (tl >= 0 && tl != 128)) return jsBool(false);
            }
            return jsBool(true);
        }
        return jsBool(false);
    }

    if (std.mem.eql(u8, op, "sign") || std.mem.eql(u8, op, "verify")) {
        if (std.mem.eql(u8, up, "RSASSA-PKCS1-V1_5") || std.mem.eql(u8, up, "RSA-PSS") || is_hmac || is_okp_sign || is_kmac) {
            return jsBool(true);
        }
        if (std.mem.eql(u8, up, "ECDSA")) {
            if (is_obj && supportsHashBits(ctx, alg_val) < 0) return jsBool(false);
            return jsBool(true);
        }
        if (is_mldsa) {
            if (is_obj) {
                const clen = supportsPropByteLen(ctx, alg_val, "context");
                if (clen == -1 || clen > 255) return jsBool(false);
            }
            return jsBool(true);
        }
        return jsBool(false);
    }

    if (std.mem.eql(u8, op, "wrapKey") || std.mem.eql(u8, op, "unwrapKey")) {
        return jsBool(is_aes || is_chacha || std.mem.eql(u8, up, "RSA-OAEP"));
    }

    if (std.mem.eql(u8, op, "deriveBits") || std.mem.eql(u8, op, "deriveKey")) {
        let max_bits: i64 = 0; // 0 = unbounded
        let require_mult8 = false;
        let allow_null_len = true;

        if (std.mem.eql(u8, up, "HKDF")) {
            require_mult8 = true;
            allow_null_len = false;
            if (is_obj) {
                const hb = supportsHashBits(ctx, alg_val);
                if (hb < 0) return jsBool(false);
                if (hb > 0) max_bits = 255 * hb;
            }
        } else if (std.mem.eql(u8, up, "PBKDF2")) {
            require_mult8 = true;
            allow_null_len = false;
            if (is_obj) {
                if (supportsHashBits(ctx, alg_val) < 0) return jsBool(false);
                const iters = supportsReadOptU32(ctx, alg_val, "iterations");
                if (iters == -1 || iters == 0) return jsBool(false);
            }
        } else if (std.mem.eql(u8, up, "ECDH") || std.mem.eql(u8, up, "X25519") || std.mem.eql(u8, up, "X448")) {
            if (std.mem.eql(u8, up, "X25519")) max_bits = 256
            else if (std.mem.eql(u8, up, "X448")) max_bits = 448;
            if (is_obj) {
                const pub_v = unsafe { JS_GetPropertyStr(ctx, alg_val, "public") };
                defer JS_FreeValue(ctx, pub_v);
                if (jsIsException(pub_v)) {
                    const ex = JS_GetException(ctx);
                    JS_FreeValue(ctx, ex);
                    return jsBool(false);
                }
                if (!jsIsUndefined(pub_v)) {
                    const pptr = JS_GetOpaque(pub_v, g_crypto_key_class_id);
                    if (pptr == null) return jsBool(false);
                    const pdata = unsafe { @as(*CryptoKeyData, @ptrCast(pptr.?)) };
                    if (pdata.key_type != 0) return jsBool(false);
                    if (std.mem.eql(u8, up, "ECDH")) {
                        if (!std.mem.eql(u8, pdata.alg_name, "ECDH")) return jsBool(false);
                        if (std.mem.eql(u8, pdata.named_curve, "P-256")) max_bits = 256
                        else if (std.mem.eql(u8, pdata.named_curve, "P-384")) max_bits = 384
                        else if (std.mem.eql(u8, pdata.named_curve, "P-521")) max_bits = 528
                        else return jsBool(false);
                    } else if (std.mem.eql(u8, up, "X25519")) {
                        if (!std.mem.eql(u8, pdata.alg_name, "X25519")) return jsBool(false);
                    } else if (std.mem.eql(u8, up, "X448")) {
                        if (!std.mem.eql(u8, pdata.alg_name, "X448")) return jsBool(false);
                    }
                }
            }
        } else {
            return jsBool(false);
        }

        if (std.mem.eql(u8, op, "deriveBits")) {
            if (argc < 3 || jsIsUndefined(unsafe { argv[2] }) || jsIsNull(unsafe { argv[2] })) {
                return jsBool(allow_null_len);
            }
            let lf: f64 = 0.0;
            if (JS_ToFloat64(ctx, &lf, unsafe { argv[2] }) != 0) {
                const ex = JS_GetException(ctx);
                JS_FreeValue(ctx, ex);
                return jsBool(false);
            }
            if (!std.math.isFinite(lf) || lf < 0.0 || lf > 4294967295.0 || @floor(lf) != lf) return jsBool(false);
            const lbits: i64 = @as(i64, @intFromFloat(lf));
            if (require_mult8 && @mod(lbits, 8) != 0) return jsBool(false);
            if (max_bits > 0 && lbits > max_bits) return jsBool(false);
            return jsBool(true);
        } else {
            // deriveKey
            if (argc < 3 || jsIsUndefined(unsafe { argv[2] }) || jsIsNull(unsafe { argv[2] })) return jsBool(false);
            const req_bits = supportsDerivedKeyReqBits(ctx, unsafe { argv[2] });
            if (req_bits < 0) return jsBool(false);
            if (req_bits > 0) {
                if (require_mult8 && @mod(req_bits, 8) != 0) return jsBool(false);
                if (max_bits > 0 && req_bits > max_bits) return jsBool(false);
            }
            return jsBool(true);
        }
    }

    if (std.mem.eql(u8, op, "encapsulateBits") || std.mem.eql(u8, op, "decapsulateBits")) {
        return jsBool(is_mlkem);
    }

    if (std.mem.eql(u8, op, "encapsulateKey") || std.mem.eql(u8, op, "decapsulateKey")) {
        if (!is_mlkem) return jsBool(false);
        if (argc < 3 || jsIsUndefined(unsafe { argv[2] }) || jsIsNull(unsafe { argv[2] })) return jsBool(false);
        const add_alg = unsafe { argv[2] };
        let abuf: [64]u8 = [0; 64];
        const aup = supportsAlgUpper(ctx, add_alg, &abuf) orelse return jsBool(false);
        if (std.mem.eql(u8, aup, "AES-CBC") || std.mem.eql(u8, aup, "AES-CTR") ||
            std.mem.eql(u8, aup, "AES-GCM") || std.mem.eql(u8, aup, "AES-KW") ||
            std.mem.eql(u8, aup, "AES-OCB")) {
            if (add_alg.tag == JS_TAG_OBJECT) {
                const lv = supportsReadOptU32(ctx, add_alg, "length");
                if (lv != -2 && lv != 256) return jsBool(false);
            }
            return jsBool(true);
        }
        if (std.mem.eql(u8, aup, "CHACHA20-POLY1305") || std.mem.eql(u8, aup, "HKDF") ||
            std.mem.eql(u8, aup, "PBKDF2") || std.mem.eql(u8, aup, "KMAC128") || std.mem.eql(u8, aup, "KMAC256")) {
            return jsBool(true);
        }
        if (std.mem.eql(u8, aup, "HMAC")) {
            if (add_alg.tag == JS_TAG_OBJECT) {
                if (supportsHashBits(ctx, add_alg) <= 0) return jsBool(false);
                const lv = supportsReadOptU32(ctx, add_alg, "length");
                if (lv != -2 && lv != 256) return jsBool(false);
            }
            return jsBool(true);
        }
        return jsBool(false);
    }

    return jsBool(false);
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

    let crypto_def = JSClassDef { class_name: "Crypto", finalizer: qjs_crypto_finalizer, gc_mark: null, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_crypto_class_id, &crypto_def);
    webidlRegisterDescriptor(g_crypto_class_id, 0, "Crypto");

    // CryptoKey prototype (always registered for internal class proto; ctor exposed only in secure contexts)
    const is_secure = isCryptoSecureContext(ctx, global_obj);

    const key_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, key_proto, "type", qjs_cryptokey_get_type, null);
    webidlDefineGetterSetter(ctx, key_proto, "extractable", qjs_cryptokey_get_extractable, null);
    webidlDefineGetterSetter(ctx, key_proto, "algorithm", qjs_cryptokey_get_algorithm, null);
    webidlDefineGetterSetter(ctx, key_proto, "usages", qjs_cryptokey_get_usages, null);
    webidlDefineToStringTag(ctx, key_proto, "CryptoKey");
    JS_SetClassProto(ctx, g_crypto_key_class_id, JS_DupValue(ctx, key_proto));
    if (is_secure) {
        const key_ctor = unsafe { JS_NewCFunction2(ctx, qjs_cryptokey_ctor, "CryptoKey", 0, JS_CFUNC_constructor, 0) };
        * = JS_SetConstructor(ctx, key_ctor, key_proto);
        unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "CryptoKey", key_ctor, JS_PROP_C_W_E); }
    }
    JS_FreeValue(ctx, key_proto);

    // CryptoKeyPair prototype & ctor
    const pair_proto = JS_NewObject(ctx);
    webidlDefineToStringTag(ctx, pair_proto, "CryptoKeyPair");
    JS_SetClassProto(ctx, g_crypto_key_pair_class_id, JS_DupValue(ctx, pair_proto));
    if (is_secure) {
        const pair_ctor = unsafe { JS_NewCFunction2(ctx, qjs_cryptokeypair_ctor, "CryptoKeyPair", 0, JS_CFUNC_constructor, 0) };
        * = JS_SetConstructor(ctx, pair_ctor, pair_proto);
        unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "CryptoKeyPair", pair_ctor, JS_PROP_C_W_E); }
    }
    JS_FreeValue(ctx, pair_proto);

    // SubtleCrypto prototype & ctor
    const subtle_proto = JS_NewObject(ctx);
    webidlDefineMethod(ctx, subtle_proto, "digest", qjs_subtle_digest, 2);
    webidlDefineMethod(ctx, subtle_proto, "generateKey", qjs_subtle_generate_key, 3);
    webidlDefineMethod(ctx, subtle_proto, "importKey", qjs_subtle_import_key, 5);
    webidlDefineMethod(ctx, subtle_proto, "exportKey", qjs_subtle_export_key, 2);
    webidlDefineMethod(ctx, subtle_proto, "deriveBits", qjs_subtle_derive_bits, 2);
    webidlDefineMethod(ctx, subtle_proto, "deriveKey", qjs_subtle_derive_key, 5);
    webidlDefineMethod(ctx, subtle_proto, "encrypt", qjs_subtle_encrypt, 3);
    webidlDefineMethod(ctx, subtle_proto, "decrypt", qjs_subtle_decrypt, 3);
    webidlDefineMethod(ctx, subtle_proto, "sign", qjs_subtle_sign, 3);
    webidlDefineMethod(ctx, subtle_proto, "verify", qjs_subtle_verify, 4);
    webidlDefineMethod(ctx, subtle_proto, "wrapKey", qjs_subtle_wrap_key, 4);
    webidlDefineMethod(ctx, subtle_proto, "unwrapKey", qjs_subtle_unwrap_key, 7);
    webidlDefineMethod(ctx, subtle_proto, "getPublicKey", qjs_subtle_get_public_key, 2);
    webidlDefineMethod(ctx, subtle_proto, "encapsulateBits", qjs_subtle_encapsulate_bits, 2);
    webidlDefineMethod(ctx, subtle_proto, "decapsulateBits", qjs_subtle_decapsulate_bits, 3);
    webidlDefineMethod(ctx, subtle_proto, "encapsulateKey", qjs_subtle_encapsulate_key, 5);
    webidlDefineMethod(ctx, subtle_proto, "decapsulateKey", qjs_subtle_decapsulate_key, 6);
    webidlDefineToStringTag(ctx, subtle_proto, "SubtleCrypto");
    JS_SetClassProto(ctx, g_subtle_crypto_class_id, JS_DupValue(ctx, subtle_proto));
    if (is_secure) {
        const subtle_ctor = unsafe { JS_NewCFunction2(ctx, qjs_subtle_ctor, "SubtleCrypto", 0, JS_CFUNC_constructor, 0) };
        webidlDefineMethod(ctx, subtle_ctor, "supports", qjs_subtle_supports, 2);
        * = JS_SetConstructor(ctx, subtle_ctor, subtle_proto);
        unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "SubtleCrypto", subtle_ctor, JS_PROP_C_W_E); }
    }
    JS_FreeValue(ctx, subtle_proto);

    // Crypto prototype & ctor
    const crypto_proto = JS_NewObject(ctx);
    if (is_secure) {
        webidlDefineGetterSetter(ctx, crypto_proto, "subtle", qjs_crypto_get_subtle, null);
    }
    webidlDefineMethod(ctx, crypto_proto, "getRandomValues", qjs_crypto_get_random_values, 1);
    webidlDefineMethod(ctx, crypto_proto, "randomUUID", qjs_crypto_random_uuid, 0);
    webidlDefineToStringTag(ctx, crypto_proto, "Crypto");
    JS_SetClassProto(ctx, g_crypto_class_id, JS_DupValue(ctx, crypto_proto));
    const crypto_ctor = unsafe { JS_NewCFunction2(ctx, qjs_crypto_ctor, "Crypto", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, crypto_ctor, crypto_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "Crypto", crypto_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, crypto_proto);

    const sync_fn = unsafe { JS_NewCFunction2(ctx, qjs_capsurf_sync_crypto_secure_ctx, "__capsurf_sync_crypto_secure_ctx", 0, JS_CFUNC_generic, 0) };
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "__capsurf_sync_crypto_secure_ctx", sync_fn, JS_PROP_CONFIGURABLE); }

    // Instantiate global crypto + subtle (crypto exposed as readonly getter on global)
    const subtle_inst = JS_NewObjectClass(ctx, g_subtle_crypto_class_id);
    const crypto_inst = JS_NewObjectClass(ctx, g_crypto_class_id);
    if (cdata := unsafe { std.heap.c_allocator.create(CryptoData) } catch null) {
        cdata.* = CryptoData { subtle: subtle_inst };
        * = JS_SetOpaque(crypto_inst, cdata);
    } else {
        JS_FreeValue(ctx, subtle_inst);
    }
    let crypto_data_arr: [1]JSValue = [ crypto_inst ];
    const crypto_getter = unsafe { JS_NewCFunctionData2(ctx, qjs_window_get_crypto, "get crypto", 0, 0, 1, @ptrCast(&crypto_data_arr[0])) };
    JS_FreeValue(ctx, crypto_inst);
    const crypto_atom = JS_NewAtom(ctx, "crypto");
    * = JS_DefinePropertyGetSet(ctx, global_obj, crypto_atom, crypto_getter, jsUndefined(), JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    JS_FreeAtom(ctx, crypto_atom);
}
