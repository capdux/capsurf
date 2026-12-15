// src/js/impl/crypto_ext.cp
// Native OpenSSL 3 (libcrypto.so.3 via std.DynLib) & Zig std.crypto extensions for WebCrypto:
// - RSA-OAEP / RSASSA-PKCS1-v1_5 / RSA-PSS (keygen, SPKI/PKCS8/JWK, encrypt/decrypt, sign/verify)
// - ECDSA P-521 (keygen, SPKI/PKCS8/raw/JWK, DER <-> 132B P1363 sign/verify)
// - Ed448 (keygen, SPKI/PKCS8/raw/JWK, sign/verify)
// - ML-DSA-44 / ML-DSA-65 / ML-DSA-87 (Zig std.crypto.sign.mldsa)
// - KMAC128 / KMAC256 (Zig std.crypto.hash.sha3.KMac128 / KMac256)

import { fillRandom } from "cap:crypto";

const EVP_PKEY_RSA: c_int = 6;
const EVP_PKEY_EC: c_int = 408;
const EVP_PKEY_X448: c_int = 1035;
const EVP_PKEY_ED448: c_int = 1088;

const NID_secp521r1: c_int = 716;
const POINT_CONVERSION_UNCOMPRESSED: c_int = 4;

const RSA_PKCS1_PADDING: c_int = 1;
const RSA_NO_PADDING: c_int = 3;
const RSA_PKCS1_OAEP_PADDING: c_int = 4;
const RSA_PKCS1_PSS_PADDING: c_int = 6;

const EVP_PKEY_PUBLIC_KEY: c_int = 0x86;
const EVP_PKEY_KEYPAIR: c_int = 0x87;

type FnEvpMd = *const fn () callconv(.c) *!?;
type FnEvpPkeyFree = *const fn (*!?) callconv(.c) void;
type FnEvpPkeyCtxNewId = *const fn (c_int, *!?) callconv(.c) *!?;
type FnEvpPkeyCtxNew = *const fn (*!?, *!?) callconv(.c) *!?;
type FnEvpPkeyCtxFree = *const fn (*!?) callconv(.c) void;
type FnEvpPkeyKeygenInit = *const fn (*!?) callconv(.c) c_int;
type FnEvpPkeyKeygen = *const fn (*!?, **u8!) callconv(.c) c_int;
type FnEvpPkeyCtxCtrlStr = *const fn (*!?, [*:0]const u8!, [*:0]const u8!) callconv(.c) c_int;
type FnEvpPkeyCtxSetInt = *const fn (*!?, c_int) callconv(.c) c_int;
type FnEvpPkeyCtxSetPtr = *const fn (*!?, *!?) callconv(.c) c_int;
type FnEvpPkeyCtxSetLabel = *const fn (*!?, *!?, c_int) callconv(.c) c_int;

type FnEvpPkeyEncryptInit = *const fn (*!?) callconv(.c) c_int;
type FnEvpPkeyEncrypt = *const fn (*!?, [*]u8!?, *usize!, [*]const u8!?, usize) callconv(.c) c_int;
type FnEvpPkeyDecryptInit = *const fn (*!?) callconv(.c) c_int;
type FnEvpPkeyDecrypt = *const fn (*!?, [*]u8!?, *usize!, [*]const u8!?, usize) callconv(.c) c_int;

type FnEvpMdCtxNew = *const fn () callconv(.c) *!?;
type FnEvpMdCtxFree = *const fn (*!?) callconv(.c) void;
type FnEvpDigestSignInit = *const fn (*!?, **u8!?, *!?, *!?, *!?) callconv(.c) c_int;
type FnEvpDigestSign = *const fn (*!?, [*]u8!?, *usize!, [*]const u8!?, usize) callconv(.c) c_int;
type FnEvpDigestVerifyInit = *const fn (*!?, **u8!?, *!?, *!?, *!?) callconv(.c) c_int;
type FnEvpDigestVerify = *const fn (*!?, [*]const u8!?, usize, [*]const u8!?, usize) callconv(.c) c_int;

type FnI2dPubkey = *const fn (*!?, **u8!?) callconv(.c) c_int;
type FnD2iPubkey = *const fn (**u8!?, **const u8!, c_long) callconv(.c) *!?;
type FnEvpPkey2Pkcs8 = *const fn (*!?) callconv(.c) *!?;
type FnEvpPkcs82Pkey = *const fn (*!?) callconv(.c) *!?;
type FnPkcs8Free = *const fn (*!?) callconv(.c) void;
type FnI2dPkcs8 = *const fn (*!?, **u8!?) callconv(.c) c_int;
type FnD2iPkcs8 = *const fn (**u8!?, **const u8!, c_long) callconv(.c) *!?;

type FnEvpPkeyNewRaw = *const fn (c_int, *!?, [*]const u8!, usize) callconv(.c) *!?;
type FnEvpPkeyGetRaw = *const fn (*!?, [*]u8!?, *usize!) callconv(.c) c_int;

type FnBnBin2Bn = *const fn ([*]const u8!, c_int, *!?) callconv(.c) *!?;
type FnBnFree = *const fn (*!?) callconv(.c) void;
type FnBnNumBits = *const fn (*!?) callconv(.c) c_int;
type FnBnBn2BinPad = *const fn (*!?, [*]u8!, c_int) callconv(.c) c_int;

type FnEvpPkeyGetBnParam = *const fn (*!?, [*:0]const u8!, **u8!) callconv(.c) c_int;
type FnEvpPkeyGetOctetParam = *const fn (*!?, [*:0]const u8!, [*]u8!?, usize, *usize!) callconv(.c) c_int;

type FnEcdsaSigNew = *const fn () callconv(.c) *!?;
type FnEcdsaSigFree = *const fn (*!?) callconv(.c) void;
type FnD2iEcdsaSig = *const fn (**u8!?, **const u8!, c_long) callconv(.c) *!?;
type FnI2dEcdsaSig = *const fn (*!?, **u8!?) callconv(.c) c_int;
type FnEcdsaSigGet0 = *const fn (*!?, **u8!?, **u8!?) callconv(.c) void;
type FnEcdsaSigSet0 = *const fn (*!?, *!?, *!?) callconv(.c) c_int;

type FnOsslParamBldNew = *const fn () callconv(.c) *!?;
type FnOsslParamBldFree = *const fn (*!?) callconv(.c) void;
type FnOsslParamBldToParam = *const fn (*!?) callconv(.c) *!?;
type FnOsslParamFree = *const fn (*!?) callconv(.c) void;
type FnOsslParamBldPushBn = *const fn (*!?, [*:0]const u8!, *!?) callconv(.c) c_int;
type FnOsslParamBldPushUtf8 = *const fn (*!?, [*:0]const u8!, [*:0]const u8!, usize) callconv(.c) c_int;
type FnOsslParamBldPushOctet = *const fn (*!?, [*:0]const u8!, [*]const u8!, usize) callconv(.c) c_int;
type FnEvpPkeyFromdataInit = *const fn (*!?) callconv(.c) c_int;
type FnEvpPkeyFromdata = *const fn (*!?, **u8!, c_int, *!?) callconv(.c) c_int;

type FnCryptoMalloc = *const fn (usize, [*:0]const u8!, c_int) callconv(.c) *!?;
type FnCryptoFree = *const fn (*!?, [*:0]const u8!, c_int) callconv(.c) void;

type FnEvpPkeyDeriveInit = *const fn (*!?) callconv(.c) c_int;
type FnEvpPkeyDeriveSetPeer = *const fn (*!?, *!?) callconv(.c) c_int;
type FnEvpPkeyDerive = *const fn (*!?, [*]u8!?, *usize!) callconv(.c) c_int;

type FnEcKeyNewByCurveName = *const fn (c_int) callconv(.c) *!?;
type FnEcKeyFree = *const fn (*!?) callconv(.c) void;
type FnEcKeyGet0Group = *const fn (*!?) callconv(.c) *!?;
type FnEcPointNew = *const fn (*!?) callconv(.c) *!?;
type FnEcPointFree = *const fn (*!?) callconv(.c) void;
type FnEcPointMul = *const fn (*!?, *!?, *!?, *!?, *!?, *!?) callconv(.c) c_int;
type FnEcPointPoint2Oct = *const fn (*!?, *!?, c_int, [*]u8!, usize, *!?) callconv(.c) usize;
type FnEcPointOct2Point = *const fn (*!?, *!?, [*]const u8!, usize, *!?) callconv(.c) c_int;
type FnEvpCipherCtxNew = *const fn () callconv(.c) *!?;
type FnEvpCipherCtxFree = *const fn (*!?) callconv(.c) void;
type FnEvpCipher = *const fn () callconv(.c) *!?;
type FnEvpCipherCtxSetPadding = *const fn (*!?, c_int) callconv(.c) c_int;
type FnEvpCipherInitEx = *const fn (*!?, *!?, *!?, [*]const u8!?, [*]const u8!?) callconv(.c) c_int;
type FnEvpCipherUpdate = *const fn (*!?, [*]u8!?, *c_int!, [*]const u8!?, c_int) callconv(.c) c_int;
type FnEvpCipherFinalEx = *const fn (*!?, [*]u8!, *c_int!) callconv(.c) c_int;
type FnEvpCipherCtxCtrl = *const fn (*!?, c_int, c_int, *!?) callconv(.c) c_int;

@c struct OsslParam {
    key: [*:0]const u8!?;
    data_type: c_uint;
    data: *!?;
    data_size: usize;
    return_size: usize;
}

type FnPkcs5Pbkdf2Hmac = *const fn ([*]const u8!?, c_int, [*]const u8!?, c_int, c_int, *!?, c_int, [*]u8!) callconv(.c) c_int;
type FnEvpKdfFetch = *const fn (*!?, [*:0]const u8!, [*:0]const u8!?) callconv(.c) *!?;
type FnEvpKdfFree = *const fn (*!?) callconv(.c) void;
type FnEvpKdfCtxNew = *const fn (*!?) callconv(.c) *!?;
type FnEvpKdfCtxFree = *const fn (*!?) callconv(.c) void;
type FnEvpKdfCtxSetParams = *const fn (*!?, [*]const OsslParam!) callconv(.c) c_int;
type FnEvpKdfDerive = *const fn (*!?, [*]u8!, usize, [*]const OsslParam!?) callconv(.c) c_int;

struct LibCryptoApi {
    evp_sha1: FnEvpMd;
    evp_sha256: FnEvpMd;
    evp_sha384: FnEvpMd;
    evp_sha512: FnEvpMd;
    pkey_free: FnEvpPkeyFree;
    pkey_ctx_new_id: FnEvpPkeyCtxNewId;
    pkey_ctx_new: FnEvpPkeyCtxNew;
    pkey_ctx_free: FnEvpPkeyCtxFree;
    pkey_keygen_init: FnEvpPkeyKeygenInit;
    pkey_keygen: FnEvpPkeyKeygen;
    pkey_ctx_ctrl_str: FnEvpPkeyCtxCtrlStr;
    set_rsa_keygen_bits: FnEvpPkeyCtxSetInt;
    set_rsa_keygen_pubexp: FnEvpPkeyCtxSetPtr;
    set_rsa_padding: FnEvpPkeyCtxSetInt;
    set_rsa_oaep_md: FnEvpPkeyCtxSetPtr;
    set_rsa_mgf1_md: FnEvpPkeyCtxSetPtr;
    set0_rsa_oaep_label: FnEvpPkeyCtxSetLabel;
    set_rsa_pss_saltlen: FnEvpPkeyCtxSetInt;
    encrypt_init: FnEvpPkeyEncryptInit;
    encrypt: FnEvpPkeyEncrypt;
    decrypt_init: FnEvpPkeyDecryptInit;
    decrypt: FnEvpPkeyDecrypt;
    md_ctx_new: FnEvpMdCtxNew;
    md_ctx_free: FnEvpMdCtxFree;
    digest_sign_init: FnEvpDigestSignInit;
    digest_sign: FnEvpDigestSign;
    digest_verify_init: FnEvpDigestVerifyInit;
    digest_verify: FnEvpDigestVerify;
    pkey_sign_init: FnEvpPkeyEncryptInit;
    pkey_sign: FnEvpPkeyEncrypt;
    pkey_verify_init: FnEvpPkeyEncryptInit;
    pkey_verify: FnEvpDigestVerify;
    i2d_pubkey: FnI2dPubkey;
    d2i_pubkey: FnD2iPubkey;
    pkey2pkcs8: FnEvpPkey2Pkcs8;
    pkcs82pkey: FnEvpPkcs82Pkey;
    pkcs8_free: FnPkcs8Free;
    i2d_pkcs8: FnI2dPkcs8;
    d2i_pkcs8: FnD2iPkcs8;
    new_raw_priv: FnEvpPkeyNewRaw;
    new_raw_pub: FnEvpPkeyNewRaw;
    get_raw_priv: FnEvpPkeyGetRaw;
    get_raw_pub: FnEvpPkeyGetRaw;
    bn_bin2bn: FnBnBin2Bn;
    bn_free: FnBnFree;
    bn_num_bits: FnBnNumBits;
    bn_bn2binpad: FnBnBn2BinPad;
    get_bn_param: FnEvpPkeyGetBnParam;
    get_octet_param: FnEvpPkeyGetOctetParam;
    ecdsa_sig_new: FnEcdsaSigNew;
    ecdsa_sig_free: FnEcdsaSigFree;
    d2i_ecdsa_sig: FnD2iEcdsaSig;
    i2d_ecdsa_sig: FnI2dEcdsaSig;
    ecdsa_sig_get0: FnEcdsaSigGet0;
    ecdsa_sig_set0: FnEcdsaSigSet0;
    param_bld_new: FnOsslParamBldNew;
    param_bld_free: FnOsslParamBldFree;
    param_bld_to_param: FnOsslParamBldToParam;
    param_free: FnOsslParamFree;
    param_bld_push_bn: FnOsslParamBldPushBn;
    param_bld_push_utf8: FnOsslParamBldPushUtf8;
    param_bld_push_octet: FnOsslParamBldPushOctet;
    fromdata_init: FnEvpPkeyFromdataInit;
    fromdata: FnEvpPkeyFromdata;
    crypto_malloc: FnCryptoMalloc;
    crypto_free: FnCryptoFree;
    derive_init: FnEvpPkeyDeriveInit;
    derive_set_peer: FnEvpPkeyDeriveSetPeer;
    derive: FnEvpPkeyDerive;
    ec_key_new_by_curve_name: FnEcKeyNewByCurveName;
    ec_key_free: FnEcKeyFree;
    ec_key_get0_group: FnEcKeyGet0Group;
    ec_point_new: FnEcPointNew;
    ec_point_free: FnEcPointFree;
    ec_point_mul: FnEcPointMul;
    ec_point_point2oct: FnEcPointPoint2Oct;
    ec_point_oct2point: FnEcPointOct2Point;
    cipher_ctx_new: FnEvpCipherCtxNew;
    cipher_ctx_free: FnEvpCipherCtxFree;
    aes_192_ecb: FnEvpCipher;
    aes_128_ocb: FnEvpCipher;
    aes_192_ocb: FnEvpCipher;
    aes_256_ocb: FnEvpCipher;
    cipher_ctx_set_padding: FnEvpCipherCtxSetPadding;
    cipher_ctx_ctrl: FnEvpCipherCtxCtrl;
    encrypt_init_ex: FnEvpCipherInitEx;
    encrypt_update: FnEvpCipherUpdate;
    encrypt_final_ex: FnEvpCipherFinalEx;
    decrypt_init_ex: FnEvpCipherInitEx;
    decrypt_update: FnEvpCipherUpdate;
    decrypt_final_ex: FnEvpCipherFinalEx;
    pkcs5_pbkdf2_hmac: FnPkcs5Pbkdf2Hmac;
    evp_kdf_fetch: FnEvpKdfFetch;
    evp_kdf_free: FnEvpKdfFree;
    evp_kdf_ctx_new: FnEvpKdfCtxNew;
    evp_kdf_ctx_free: FnEvpKdfCtxFree;
    evp_kdf_ctx_set_params: FnEvpKdfCtxSetParams;
    evp_kdf_derive: FnEvpKdfDerive;
}

let g_lc_state: std.atomic.Value(u8) = std.atomic.Value(u8).init(0);
let g_lc_api: LibCryptoApi? = null;

fn openLibCrypto(): std.DynLib? {
    const names: [5][]const u8 = [
        "libcrypto.so.3",
        "libcrypto.so",
        "libcrypto.3.dylib",
        "/opt/homebrew/opt/openssl@3/lib/libcrypto.3.dylib",
        "libcrypto-3-x64.dll",
    ];
    for (name of names) {
        if (lib := std.DynLib.open(name) catch null) {
            return lib;
        }
    }
    return null;
}

fn getApi(): LibCryptoApi? {
    const st = g_lc_state.load(.acquire);
    if (st == 2) return g_lc_api;
    if (st == 3) return null;

    while (true) {
        const prev = g_lc_state.cmpxchgWeak(0, 1, .acq_rel, .acquire);
        if (prev == null) break;
        const cur = prev.?;
        if (cur == 2) return g_lc_api;
        if (cur == 3) return null;
        std.atomic.spinLoopHint();
    }

    let lib = openLibCrypto() orelse {
        g_lc_state.store(3, .release);
        return null;
    };

    const api = LibCryptoApi {
        evp_sha1: lib.lookup(FnEvpMd, "EVP_sha1") orelse { g_lc_state.store(3, .release); return null; },
        evp_sha256: lib.lookup(FnEvpMd, "EVP_sha256") orelse { g_lc_state.store(3, .release); return null; },
        evp_sha384: lib.lookup(FnEvpMd, "EVP_sha384") orelse { g_lc_state.store(3, .release); return null; },
        evp_sha512: lib.lookup(FnEvpMd, "EVP_sha512") orelse { g_lc_state.store(3, .release); return null; },
        pkey_free: lib.lookup(FnEvpPkeyFree, "EVP_PKEY_free") orelse { g_lc_state.store(3, .release); return null; },
        pkey_ctx_new_id: lib.lookup(FnEvpPkeyCtxNewId, "EVP_PKEY_CTX_new_id") orelse { g_lc_state.store(3, .release); return null; },
        pkey_ctx_new: lib.lookup(FnEvpPkeyCtxNew, "EVP_PKEY_CTX_new") orelse { g_lc_state.store(3, .release); return null; },
        pkey_ctx_free: lib.lookup(FnEvpPkeyCtxFree, "EVP_PKEY_CTX_free") orelse { g_lc_state.store(3, .release); return null; },
        pkey_keygen_init: lib.lookup(FnEvpPkeyKeygenInit, "EVP_PKEY_keygen_init") orelse { g_lc_state.store(3, .release); return null; },
        pkey_keygen: lib.lookup(FnEvpPkeyKeygen, "EVP_PKEY_keygen") orelse { g_lc_state.store(3, .release); return null; },
        pkey_ctx_ctrl_str: lib.lookup(FnEvpPkeyCtxCtrlStr, "EVP_PKEY_CTX_ctrl_str") orelse { g_lc_state.store(3, .release); return null; },
        set_rsa_keygen_bits: lib.lookup(FnEvpPkeyCtxSetInt, "EVP_PKEY_CTX_set_rsa_keygen_bits") orelse { g_lc_state.store(3, .release); return null; },
        set_rsa_keygen_pubexp: lib.lookup(FnEvpPkeyCtxSetPtr, "EVP_PKEY_CTX_set_rsa_keygen_pubexp") orelse { g_lc_state.store(3, .release); return null; },
        set_rsa_padding: lib.lookup(FnEvpPkeyCtxSetInt, "EVP_PKEY_CTX_set_rsa_padding") orelse { g_lc_state.store(3, .release); return null; },
        set_rsa_oaep_md: lib.lookup(FnEvpPkeyCtxSetPtr, "EVP_PKEY_CTX_set_rsa_oaep_md") orelse { g_lc_state.store(3, .release); return null; },
        set_rsa_mgf1_md: lib.lookup(FnEvpPkeyCtxSetPtr, "EVP_PKEY_CTX_set_rsa_mgf1_md") orelse { g_lc_state.store(3, .release); return null; },
        set0_rsa_oaep_label: lib.lookup(FnEvpPkeyCtxSetLabel, "EVP_PKEY_CTX_set0_rsa_oaep_label") orelse { g_lc_state.store(3, .release); return null; },
        set_rsa_pss_saltlen: lib.lookup(FnEvpPkeyCtxSetInt, "EVP_PKEY_CTX_set_rsa_pss_saltlen") orelse { g_lc_state.store(3, .release); return null; },
        encrypt_init: lib.lookup(FnEvpPkeyEncryptInit, "EVP_PKEY_encrypt_init") orelse { g_lc_state.store(3, .release); return null; },
        encrypt: lib.lookup(FnEvpPkeyEncrypt, "EVP_PKEY_encrypt") orelse { g_lc_state.store(3, .release); return null; },
        decrypt_init: lib.lookup(FnEvpPkeyDecryptInit, "EVP_PKEY_decrypt_init") orelse { g_lc_state.store(3, .release); return null; },
        decrypt: lib.lookup(FnEvpPkeyDecrypt, "EVP_PKEY_decrypt") orelse { g_lc_state.store(3, .release); return null; },
        md_ctx_new: lib.lookup(FnEvpMdCtxNew, "EVP_MD_CTX_new") orelse { g_lc_state.store(3, .release); return null; },
        md_ctx_free: lib.lookup(FnEvpMdCtxFree, "EVP_MD_CTX_free") orelse { g_lc_state.store(3, .release); return null; },
        digest_sign_init: lib.lookup(FnEvpDigestSignInit, "EVP_DigestSignInit") orelse { g_lc_state.store(3, .release); return null; },
        digest_sign: lib.lookup(FnEvpDigestSign, "EVP_DigestSign") orelse { g_lc_state.store(3, .release); return null; },
        digest_verify_init: lib.lookup(FnEvpDigestVerifyInit, "EVP_DigestVerifyInit") orelse { g_lc_state.store(3, .release); return null; },
        digest_verify: lib.lookup(FnEvpDigestVerify, "EVP_DigestVerify") orelse { g_lc_state.store(3, .release); return null; },
        pkey_sign_init: lib.lookup(FnEvpPkeyEncryptInit, "EVP_PKEY_sign_init") orelse { g_lc_state.store(3, .release); return null; },
        pkey_sign: lib.lookup(FnEvpPkeyEncrypt, "EVP_PKEY_sign") orelse { g_lc_state.store(3, .release); return null; },
        pkey_verify_init: lib.lookup(FnEvpPkeyEncryptInit, "EVP_PKEY_verify_init") orelse { g_lc_state.store(3, .release); return null; },
        pkey_verify: lib.lookup(FnEvpDigestVerify, "EVP_PKEY_verify") orelse { g_lc_state.store(3, .release); return null; },
        i2d_pubkey: lib.lookup(FnI2dPubkey, "i2d_PUBKEY") orelse { g_lc_state.store(3, .release); return null; },
        d2i_pubkey: lib.lookup(FnD2iPubkey, "d2i_PUBKEY") orelse { g_lc_state.store(3, .release); return null; },
        pkey2pkcs8: lib.lookup(FnEvpPkey2Pkcs8, "EVP_PKEY2PKCS8") orelse { g_lc_state.store(3, .release); return null; },
        pkcs82pkey: lib.lookup(FnEvpPkcs82Pkey, "EVP_PKCS82PKEY") orelse { g_lc_state.store(3, .release); return null; },
        pkcs8_free: lib.lookup(FnPkcs8Free, "PKCS8_PRIV_KEY_INFO_free") orelse { g_lc_state.store(3, .release); return null; },
        i2d_pkcs8: lib.lookup(FnI2dPkcs8, "i2d_PKCS8_PRIV_KEY_INFO") orelse { g_lc_state.store(3, .release); return null; },
        d2i_pkcs8: lib.lookup(FnD2iPkcs8, "d2i_PKCS8_PRIV_KEY_INFO") orelse { g_lc_state.store(3, .release); return null; },
        new_raw_priv: lib.lookup(FnEvpPkeyNewRaw, "EVP_PKEY_new_raw_private_key") orelse { g_lc_state.store(3, .release); return null; },
        new_raw_pub: lib.lookup(FnEvpPkeyNewRaw, "EVP_PKEY_new_raw_public_key") orelse { g_lc_state.store(3, .release); return null; },
        get_raw_priv: lib.lookup(FnEvpPkeyGetRaw, "EVP_PKEY_get_raw_private_key") orelse { g_lc_state.store(3, .release); return null; },
        get_raw_pub: lib.lookup(FnEvpPkeyGetRaw, "EVP_PKEY_get_raw_public_key") orelse { g_lc_state.store(3, .release); return null; },
        bn_bin2bn: lib.lookup(FnBnBin2Bn, "BN_bin2bn") orelse { g_lc_state.store(3, .release); return null; },
        bn_free: lib.lookup(FnBnFree, "BN_free") orelse { g_lc_state.store(3, .release); return null; },
        bn_num_bits: lib.lookup(FnBnNumBits, "BN_num_bits") orelse { g_lc_state.store(3, .release); return null; },
        bn_bn2binpad: lib.lookup(FnBnBn2BinPad, "BN_bn2binpad") orelse { g_lc_state.store(3, .release); return null; },
        get_bn_param: lib.lookup(FnEvpPkeyGetBnParam, "EVP_PKEY_get_bn_param") orelse { g_lc_state.store(3, .release); return null; },
        get_octet_param: lib.lookup(FnEvpPkeyGetOctetParam, "EVP_PKEY_get_octet_string_param") orelse { g_lc_state.store(3, .release); return null; },
        ecdsa_sig_new: lib.lookup(FnEcdsaSigNew, "ECDSA_SIG_new") orelse { g_lc_state.store(3, .release); return null; },
        ecdsa_sig_free: lib.lookup(FnEcdsaSigFree, "ECDSA_SIG_free") orelse { g_lc_state.store(3, .release); return null; },
        d2i_ecdsa_sig: lib.lookup(FnD2iEcdsaSig, "d2i_ECDSA_SIG") orelse { g_lc_state.store(3, .release); return null; },
        i2d_ecdsa_sig: lib.lookup(FnI2dEcdsaSig, "i2d_ECDSA_SIG") orelse { g_lc_state.store(3, .release); return null; },
        ecdsa_sig_get0: lib.lookup(FnEcdsaSigGet0, "ECDSA_SIG_get0") orelse { g_lc_state.store(3, .release); return null; },
        ecdsa_sig_set0: lib.lookup(FnEcdsaSigSet0, "ECDSA_SIG_set0") orelse { g_lc_state.store(3, .release); return null; },
        param_bld_new: lib.lookup(FnOsslParamBldNew, "OSSL_PARAM_BLD_new") orelse { g_lc_state.store(3, .release); return null; },
        param_bld_free: lib.lookup(FnOsslParamBldFree, "OSSL_PARAM_BLD_free") orelse { g_lc_state.store(3, .release); return null; },
        param_bld_to_param: lib.lookup(FnOsslParamBldToParam, "OSSL_PARAM_BLD_to_param") orelse { g_lc_state.store(3, .release); return null; },
        param_free: lib.lookup(FnOsslParamFree, "OSSL_PARAM_free") orelse { g_lc_state.store(3, .release); return null; },
        param_bld_push_bn: lib.lookup(FnOsslParamBldPushBn, "OSSL_PARAM_BLD_push_BN") orelse { g_lc_state.store(3, .release); return null; },
        param_bld_push_utf8: lib.lookup(FnOsslParamBldPushUtf8, "OSSL_PARAM_BLD_push_utf8_string") orelse { g_lc_state.store(3, .release); return null; },
        param_bld_push_octet: lib.lookup(FnOsslParamBldPushOctet, "OSSL_PARAM_BLD_push_octet_string") orelse { g_lc_state.store(3, .release); return null; },
        fromdata_init: lib.lookup(FnEvpPkeyFromdataInit, "EVP_PKEY_fromdata_init") orelse { g_lc_state.store(3, .release); return null; },
        fromdata: lib.lookup(FnEvpPkeyFromdata, "EVP_PKEY_fromdata") orelse { g_lc_state.store(3, .release); return null; },
        crypto_malloc: lib.lookup(FnCryptoMalloc, "CRYPTO_malloc") orelse { g_lc_state.store(3, .release); return null; },
        crypto_free: lib.lookup(FnCryptoFree, "CRYPTO_free") orelse { g_lc_state.store(3, .release); return null; },
        derive_init: lib.lookup(FnEvpPkeyDeriveInit, "EVP_PKEY_derive_init") orelse { g_lc_state.store(3, .release); return null; },
        derive_set_peer: lib.lookup(FnEvpPkeyDeriveSetPeer, "EVP_PKEY_derive_set_peer") orelse { g_lc_state.store(3, .release); return null; },
        derive: lib.lookup(FnEvpPkeyDerive, "EVP_PKEY_derive") orelse { g_lc_state.store(3, .release); return null; },
        ec_key_new_by_curve_name: lib.lookup(FnEcKeyNewByCurveName, "EC_KEY_new_by_curve_name") orelse { g_lc_state.store(3, .release); return null; },
        ec_key_free: lib.lookup(FnEcKeyFree, "EC_KEY_free") orelse { g_lc_state.store(3, .release); return null; },
        ec_key_get0_group: lib.lookup(FnEcKeyGet0Group, "EC_KEY_get0_group") orelse { g_lc_state.store(3, .release); return null; },
        ec_point_new: lib.lookup(FnEcPointNew, "EC_POINT_new") orelse { g_lc_state.store(3, .release); return null; },
        ec_point_free: lib.lookup(FnEcPointFree, "EC_POINT_free") orelse { g_lc_state.store(3, .release); return null; },
        ec_point_mul: lib.lookup(FnEcPointMul, "EC_POINT_mul") orelse { g_lc_state.store(3, .release); return null; },
        ec_point_point2oct: lib.lookup(FnEcPointPoint2Oct, "EC_POINT_point2oct") orelse { g_lc_state.store(3, .release); return null; },
        ec_point_oct2point: lib.lookup(FnEcPointOct2Point, "EC_POINT_oct2point") orelse { g_lc_state.store(3, .release); return null; },
        cipher_ctx_new: lib.lookup(FnEvpCipherCtxNew, "EVP_CIPHER_CTX_new") orelse { g_lc_state.store(3, .release); return null; },
        cipher_ctx_free: lib.lookup(FnEvpCipherCtxFree, "EVP_CIPHER_CTX_free") orelse { g_lc_state.store(3, .release); return null; },
        aes_192_ecb: lib.lookup(FnEvpCipher, "EVP_aes_192_ecb") orelse { g_lc_state.store(3, .release); return null; },
        aes_128_ocb: lib.lookup(FnEvpCipher, "EVP_aes_128_ocb") orelse { g_lc_state.store(3, .release); return null; },
        aes_192_ocb: lib.lookup(FnEvpCipher, "EVP_aes_192_ocb") orelse { g_lc_state.store(3, .release); return null; },
        aes_256_ocb: lib.lookup(FnEvpCipher, "EVP_aes_256_ocb") orelse { g_lc_state.store(3, .release); return null; },
        cipher_ctx_set_padding: lib.lookup(FnEvpCipherCtxSetPadding, "EVP_CIPHER_CTX_set_padding") orelse { g_lc_state.store(3, .release); return null; },
        cipher_ctx_ctrl: lib.lookup(FnEvpCipherCtxCtrl, "EVP_CIPHER_CTX_ctrl") orelse { g_lc_state.store(3, .release); return null; },
        encrypt_init_ex: lib.lookup(FnEvpCipherInitEx, "EVP_EncryptInit_ex") orelse { g_lc_state.store(3, .release); return null; },
        encrypt_update: lib.lookup(FnEvpCipherUpdate, "EVP_EncryptUpdate") orelse { g_lc_state.store(3, .release); return null; },
        encrypt_final_ex: lib.lookup(FnEvpCipherFinalEx, "EVP_EncryptFinal_ex") orelse { g_lc_state.store(3, .release); return null; },
        decrypt_init_ex: lib.lookup(FnEvpCipherInitEx, "EVP_DecryptInit_ex") orelse { g_lc_state.store(3, .release); return null; },
        decrypt_update: lib.lookup(FnEvpCipherUpdate, "EVP_DecryptUpdate") orelse { g_lc_state.store(3, .release); return null; },
        decrypt_final_ex: lib.lookup(FnEvpCipherFinalEx, "EVP_DecryptFinal_ex") orelse { g_lc_state.store(3, .release); return null; },
        pkcs5_pbkdf2_hmac: lib.lookup(FnPkcs5Pbkdf2Hmac, "PKCS5_PBKDF2_HMAC") orelse { g_lc_state.store(3, .release); return null; },
        evp_kdf_fetch: lib.lookup(FnEvpKdfFetch, "EVP_KDF_fetch") orelse { g_lc_state.store(3, .release); return null; },
        evp_kdf_free: lib.lookup(FnEvpKdfFree, "EVP_KDF_free") orelse { g_lc_state.store(3, .release); return null; },
        evp_kdf_ctx_new: lib.lookup(FnEvpKdfCtxNew, "EVP_KDF_CTX_new") orelse { g_lc_state.store(3, .release); return null; },
        evp_kdf_ctx_free: lib.lookup(FnEvpKdfCtxFree, "EVP_KDF_CTX_free") orelse { g_lc_state.store(3, .release); return null; },
        evp_kdf_ctx_set_params: lib.lookup(FnEvpKdfCtxSetParams, "EVP_KDF_CTX_set_params") orelse { g_lc_state.store(3, .release); return null; },
        evp_kdf_derive: lib.lookup(FnEvpKdfDerive, "EVP_KDF_derive") orelse { g_lc_state.store(3, .release); return null; },
    };

    g_lc_api = api;
    g_lc_state.store(2, .release);
    return g_lc_api;
}

fn getMdPtr(api: LibCryptoApi, hash_name: []const u8): *!? {
    if (std.mem.eql(u8, hash_name, "SHA-1")) return api.evp_sha1();
    if (std.mem.eql(u8, hash_name, "SHA-256")) return api.evp_sha256();
    if (std.mem.eql(u8, hash_name, "SHA-384")) return api.evp_sha384();
    if (std.mem.eql(u8, hash_name, "SHA-512")) return api.evp_sha512();
    return null;
}

fn pkeyToSpki(api: LibCryptoApi, pkey: *!): ([]u8)? {
    const len = api.i2d_pubkey(pkey, null);
    if (len <= 0) return null;
    const ulen = @as(usize, @intCast(len));
    const buf = std.heap.c_allocator.alloc(u8, ulen) catch return null;
    let p: *u8!? = unsafe { @ptrCast(buf.ptr) };
    const n = api.i2d_pubkey(pkey, unsafe { @ptrCast(&p) });
    if (n <= 0) {
        std.heap.c_allocator.free(buf);
        return null;
    }
    return buf[0..@as(usize, @intCast(n))];
}

fn spkiToPkey(api: LibCryptoApi, der: []const u8): *!? {
    if (der.len == 0) return null;
    let p: *const u8! = unsafe { @ptrCast(der.ptr) };
    return api.d2i_pubkey(null, unsafe { @ptrCast(&p) }, @as(c_long, @intCast(der.len)));
}

fn pkeyToPkcs8(api: LibCryptoApi, pkey: *!): ([]u8)? {
    const p8 = api.pkey2pkcs8(pkey) orelse return null;
    defer api.pkcs8_free(p8);
    const len = api.i2d_pkcs8(p8, null);
    if (len <= 0) return null;
    const ulen = @as(usize, @intCast(len));
    const buf = std.heap.c_allocator.alloc(u8, ulen) catch return null;
    let p: *u8!? = unsafe { @ptrCast(buf.ptr) };
    const n = api.i2d_pkcs8(p8, unsafe { @ptrCast(&p) });
    if (n <= 0) {
        std.heap.c_allocator.free(buf);
        return null;
    }
    return buf[0..@as(usize, @intCast(n))];
}

fn pkcs8ToPkey(api: LibCryptoApi, der: []const u8): *!? {
    if (der.len == 0) return null;
    let p: *const u8! = unsafe { @ptrCast(der.ptr) };
    const p8 = api.d2i_pkcs8(null, unsafe { @ptrCast(&p) }, @as(c_long, @intCast(der.len))) orelse return null;
    defer api.pkcs8_free(p8);
    return api.pkcs82pkey(p8);
}

fn bnToAllocBytes(api: LibCryptoApi, bn: *!): ([]u8)? {
    const bits = api.bn_num_bits(bn);
    let nbytes: usize = @as(usize, @intCast(@divTrunc(bits + 7, 8)));
    if (nbytes == 0) nbytes = 1;
    const buf = std.heap.c_allocator.alloc(u8, nbytes) catch return null;
    const r = api.bn_bn2binpad(bn, unsafe { @ptrCast(buf.ptr) }, @as(c_int, @intCast(nbytes)));
    if (r < 0) {
        std.heap.c_allocator.free(buf);
        return null;
    }
    return buf;
}

fn getPkeyBnAlloc(api: LibCryptoApi, pkey: *!, param_name: [*:0]const u8!): ([]u8)? {
    let bn_ptr: *u8! = unsafe { @ptrFromInt(1) };
    let bn_opt: *!? = null;
    if (api.get_bn_param(pkey, param_name, unsafe { @ptrCast(&bn_opt) }) != 1) {
        return null;
    }
    * = bn_ptr;
    const bn = bn_opt orelse return null;
    defer api.bn_free(bn);
    return bnToAllocBytes(api, bn);
}

// ============================================================================
// RSA-OAEP / RSASSA-PKCS1-v1_5 / RSA-PSS
// ============================================================================

pub struct RsaKeyPairBytes {
    spki: []u8;
    pkcs8: []u8;
}

pub fn rsaGenerateKeyPair(mod_bits: i64, pub_exp: []const u8): RsaKeyPairBytes? {
    const api = getApi() orelse return null;
    if (pub_exp.len == 0) return null;
    const ctx = api.pkey_ctx_new_id(EVP_PKEY_RSA, null) orelse return null;
    defer api.pkey_ctx_free(ctx);
    if (api.pkey_keygen_init(ctx) <= 0) return null;
    if (api.set_rsa_keygen_bits(ctx, @as(c_int, @intCast(mod_bits))) <= 0) return null;
    const e_bn = api.bn_bin2bn(unsafe { @ptrCast(pub_exp.ptr) }, @as(c_int, @intCast(pub_exp.len)), null) orelse return null;
    if (api.set_rsa_keygen_pubexp(ctx, e_bn) <= 0) {
        api.bn_free(e_bn);
        return null;
    }
    let pkey_opt: *!? = null;
    if (api.pkey_keygen(ctx, unsafe { @ptrCast(&pkey_opt) }) <= 0) return null;
    const pkey = pkey_opt orelse return null;
    defer api.pkey_free(pkey);

    const spki = pkeyToSpki(api, pkey) orelse return null;
    const pkcs8 = pkeyToPkcs8(api, pkey) orelse {
        std.heap.c_allocator.free(spki);
        return null;
    };
    return RsaKeyPairBytes{ spki: spki, pkcs8: pkcs8 };
}

pub struct RsaInfo {
    mod_bits: i64;
    pub_exp: []u8;
}

pub fn rsaInspectDer(der: []const u8, is_private: bool): RsaInfo? {
    const api = getApi() orelse return null;
    const pkey = (if (is_private) pkcs8ToPkey(api, der) else spkiToPkey(api, der)) orelse return null;
    defer api.pkey_free(pkey);

    let n_opt: *!? = null;
    if (api.get_bn_param(pkey, "n", unsafe { @ptrCast(&n_opt) }) != 1) return null;
    const n_bn = n_opt orelse return null;
    const n_bits = api.bn_num_bits(n_bn);
    api.bn_free(n_bn);

    const e_bytes = getPkeyBnAlloc(api, pkey, "e") orelse return null;
    return RsaInfo{ mod_bits: @as(i64, n_bits), pub_exp: e_bytes };
}

pub fn rsaPublicFromPkcs8(pkcs8_der: []const u8): ([]u8)? {
    const api = getApi() orelse return null;
    const pkey = pkcs8ToPkey(api, pkcs8_der) orelse return null;
    defer api.pkey_free(pkey);
    return pkeyToSpki(api, pkey);
}

pub fn rsaFromJwkParams(
    n: []const u8,
    e: []const u8,
    d: []const u8,
    p: []const u8,
    q: []const u8,
    dp: []const u8,
    dq: []const u8,
    qi: []const u8,
): ([]u8)? {
    const api = getApi() orelse return null;
    if (n.len == 0 || e.len == 0) return null;
    const bld = api.param_bld_new() orelse return null;
    defer api.param_bld_free(bld);

    const bn_n = api.bn_bin2bn(unsafe { @ptrCast(n.ptr) }, @as(c_int, @intCast(n.len)), null) orelse return null;
    defer api.bn_free(bn_n);
    if (api.param_bld_push_bn(bld, "n", bn_n) != 1) return null;

    const bn_e = api.bn_bin2bn(unsafe { @ptrCast(e.ptr) }, @as(c_int, @intCast(e.len)), null) orelse return null;
    defer api.bn_free(bn_e);
    if (api.param_bld_push_bn(bld, "e", bn_e) != 1) return null;

    let bn_d: *!? = null;
    let bn_p: *!? = null;
    let bn_q: *!? = null;
    let bn_dp: *!? = null;
    let bn_dq: *!? = null;
    let bn_qi: *!? = null;
    defer {
        if (x := bn_d) api.bn_free(x);
        if (x := bn_p) api.bn_free(x);
        if (x := bn_q) api.bn_free(x);
        if (x := bn_dp) api.bn_free(x);
        if (x := bn_dq) api.bn_free(x);
        if (x := bn_qi) api.bn_free(x);
    }

    if (d.len > 0) {
        bn_d = api.bn_bin2bn(unsafe { @ptrCast(d.ptr) }, @as(c_int, @intCast(d.len)), null);
        if (bn_d == null || api.param_bld_push_bn(bld, "d", bn_d.?) != 1) return null;
        if (p.len > 0 && q.len > 0 && dp.len > 0 && dq.len > 0 && qi.len > 0) {
            bn_p = api.bn_bin2bn(unsafe { @ptrCast(p.ptr) }, @as(c_int, @intCast(p.len)), null);
            bn_q = api.bn_bin2bn(unsafe { @ptrCast(q.ptr) }, @as(c_int, @intCast(q.len)), null);
            bn_dp = api.bn_bin2bn(unsafe { @ptrCast(dp.ptr) }, @as(c_int, @intCast(dp.len)), null);
            bn_dq = api.bn_bin2bn(unsafe { @ptrCast(dq.ptr) }, @as(c_int, @intCast(dq.len)), null);
            bn_qi = api.bn_bin2bn(unsafe { @ptrCast(qi.ptr) }, @as(c_int, @intCast(qi.len)), null);
            if (bn_p == null || bn_q == null || bn_dp == null || bn_dq == null || bn_qi == null) return null;
            if (api.param_bld_push_bn(bld, "rsa-factor1", bn_p.?) != 1) return null;
            if (api.param_bld_push_bn(bld, "rsa-factor2", bn_q.?) != 1) return null;
            if (api.param_bld_push_bn(bld, "rsa-exponent1", bn_dp.?) != 1) return null;
            if (api.param_bld_push_bn(bld, "rsa-exponent2", bn_dq.?) != 1) return null;
            if (api.param_bld_push_bn(bld, "rsa-coefficient1", bn_qi.?) != 1) return null;
        }
    }

    const params = api.param_bld_to_param(bld) orelse return null;
    defer api.param_free(params);

    const ctx = api.pkey_ctx_new_id(EVP_PKEY_RSA, null) orelse return null;
    defer api.pkey_ctx_free(ctx);
    if (api.fromdata_init(ctx) <= 0) return null;
    const sel: c_int = if (d.len > 0) EVP_PKEY_KEYPAIR else EVP_PKEY_PUBLIC_KEY;
    let pkey_opt: *!? = null;
    if (api.fromdata(ctx, unsafe { @ptrCast(&pkey_opt) }, sel, params) <= 0) return null;
    const pkey = pkey_opt orelse return null;
    defer api.pkey_free(pkey);

    if (d.len > 0) return pkeyToPkcs8(api, pkey);
    return pkeyToSpki(api, pkey);
}

pub struct RsaJwkFields {
    n: []u8;
    e: []u8;
    d: []u8;
    p: []u8;
    q: []u8;
    dp: []u8;
    dq: []u8;
    qi: []u8;

    fn freeAll(*_) {
        const alloc = std.heap.c_allocator;
        if (_.n.len > 0) alloc.free(_.n);
        if (_.e.len > 0) alloc.free(_.e);
        if (_.d.len > 0) alloc.free(_.d);
        if (_.p.len > 0) alloc.free(_.p);
        if (_.q.len > 0) alloc.free(_.q);
        if (_.dp.len > 0) alloc.free(_.dp);
        if (_.dq.len > 0) alloc.free(_.dq);
        if (_.qi.len > 0) alloc.free(_.qi);
    }
}

pub fn rsaExportJwkFields(der: []const u8, is_private: bool): RsaJwkFields? {
    const api = getApi() orelse return null;
    const pkey = (if (is_private) pkcs8ToPkey(api, der) else spkiToPkey(api, der)) orelse return null;
    defer api.pkey_free(pkey);

    const n = getPkeyBnAlloc(api, pkey, "n") orelse return null;
    const e = getPkeyBnAlloc(api, pkey, "e") orelse {
        std.heap.c_allocator.free(n);
        return null;
    };
    let empty: [0]u8 = [];
    let res = RsaJwkFields{
        n: n,
        e: e,
        d: empty[0..0],
        p: empty[0..0],
        q: empty[0..0],
        dp: empty[0..0],
        dq: empty[0..0],
        qi: empty[0..0],
    };
    if (is_private) {
        res.d = getPkeyBnAlloc(api, pkey, "d") orelse empty[0..0];
        res.p = getPkeyBnAlloc(api, pkey, "rsa-factor1") orelse empty[0..0];
        res.q = getPkeyBnAlloc(api, pkey, "rsa-factor2") orelse empty[0..0];
        res.dp = getPkeyBnAlloc(api, pkey, "rsa-exponent1") orelse empty[0..0];
        res.dq = getPkeyBnAlloc(api, pkey, "rsa-exponent2") orelse empty[0..0];
        res.qi = getPkeyBnAlloc(api, pkey, "rsa-coefficient1") orelse empty[0..0];
    }
    return res;
}

fn setupOaepCtx(api: LibCryptoApi, ctx: *!, hash_name: []const u8, label: []const u8): bool {
    const md = getMdPtr(api, hash_name) orelse return false;
    if (api.set_rsa_padding(ctx, RSA_PKCS1_OAEP_PADDING) <= 0) return false;
    if (api.set_rsa_oaep_md(ctx, md) <= 0) return false;
    if (api.set_rsa_mgf1_md(ctx, md) <= 0) return false;
    if (label.len > 0) {
        const lbl_buf = api.crypto_malloc(label.len, "crypto_ext.cp", 0) orelse return false;
        const dst: [*]u8! = unsafe { @ptrCast(lbl_buf) };
        @memcpy(unsafe { dst[0..label.len] }, label);
        if (api.set0_rsa_oaep_label(ctx, lbl_buf, @as(c_int, @intCast(label.len))) <= 0) {
            api.crypto_free(lbl_buf, "crypto_ext.cp", 0);
            return false;
        }
    }
    return true;
}

pub fn rsaOaepEncrypt(spki_der: []const u8, hash_name: []const u8, label: []const u8, pt: []const u8): ([]u8)? {
    const api = getApi() orelse return null;
    const pkey = spkiToPkey(api, spki_der) orelse return null;
    defer api.pkey_free(pkey);
    const ctx = api.pkey_ctx_new(pkey, null) orelse return null;
    defer api.pkey_ctx_free(ctx);

    if (api.encrypt_init(ctx) <= 0) return null;
    if (!setupOaepCtx(api, ctx, hash_name, label)) return null;

    let out_len: usize = 0;
    const in_ptr: [*]const u8!? = if (pt.len > 0) unsafe { @ptrCast(pt.ptr) } else null;
    if (api.encrypt(ctx, null, &out_len, in_ptr, pt.len) <= 0) return null;
    const out = std.heap.c_allocator.alloc(u8, out_len) catch return null;
    if (api.encrypt(ctx, unsafe { @ptrCast(out.ptr) }, &out_len, in_ptr, pt.len) <= 0) {
        std.heap.c_allocator.free(out);
        return null;
    }
    if (out_len < out.len) {
        const shrunk = std.heap.c_allocator.realloc(out, out_len) catch return out[0..out_len];
        return shrunk;
    }
    return out;
}

pub fn rsaOaepDecrypt(pkcs8_der: []const u8, hash_name: []const u8, label: []const u8, ct: []const u8): ([]u8)? {
    const api = getApi() orelse return null;
    if (ct.len == 0) return null;
    const pkey = pkcs8ToPkey(api, pkcs8_der) orelse return null;
    defer api.pkey_free(pkey);
    const ctx = api.pkey_ctx_new(pkey, null) orelse return null;
    defer api.pkey_ctx_free(ctx);

    if (api.decrypt_init(ctx) <= 0) return null;
    if (!setupOaepCtx(api, ctx, hash_name, label)) return null;

    let out_len: usize = 0;
    if (api.decrypt(ctx, null, &out_len, unsafe { @ptrCast(ct.ptr) }, ct.len) <= 0) return null;
    const alloc_len: usize = if (out_len > 0) out_len else 1;
    const out = std.heap.c_allocator.alloc(u8, alloc_len) catch return null;
    if (api.decrypt(ctx, unsafe { @ptrCast(out.ptr) }, &out_len, unsafe { @ptrCast(ct.ptr) }, ct.len) <= 0) {
        std.heap.c_allocator.free(out);
        return null;
    }
    if (out_len == 0) {
        std.heap.c_allocator.free(out);
        let empty: [0]u8 = [];
        return empty[0..0];
    }
    if (out_len < out.len) {
        const shrunk = std.heap.c_allocator.realloc(out, out_len) catch return out[0..out_len];
        return shrunk;
    }
    return out;
}

fn rsaModBits(api: LibCryptoApi, pkey: *!): usize {
    let bn_opt: *!? = null;
    if (api.get_bn_param(pkey, "n", unsafe { @ptrCast(&bn_opt) }) != 1) return 0;
    const bn = bn_opt orelse return 0;
    defer api.bn_free(bn);
    const bits = api.bn_num_bits(bn);
    if (bits <= 0) return 0;
    return @as(usize, @intCast(bits));
}

fn rsaRawOp(api: LibCryptoApi, pkey: *!, is_private: bool, input: []const u8): ([]u8)? {
    const pctx = api.pkey_ctx_new(pkey, null) orelse return null;
    defer api.pkey_ctx_free(pctx);
    if (is_private) {
        if (api.decrypt_init(pctx) <= 0) return null;
    } else {
        if (api.encrypt_init(pctx) <= 0) return null;
    }
    if (api.set_rsa_padding(pctx, RSA_NO_PADDING) <= 0) return null;
    let out_len: usize = 0;
    if (is_private) {
        if (api.decrypt(pctx, null, &out_len, unsafe { @ptrCast(input.ptr) }, input.len) <= 0) return null;
    } else {
        if (api.encrypt(pctx, null, &out_len, unsafe { @ptrCast(input.ptr) }, input.len) <= 0) return null;
    }
    if (out_len == 0) return null;
    const out = std.heap.c_allocator.alloc(u8, out_len) catch return null;
    const rc = if (is_private)
        api.decrypt(pctx, unsafe { @ptrCast(out.ptr) }, &out_len, unsafe { @ptrCast(input.ptr) }, input.len)
    else
        api.encrypt(pctx, unsafe { @ptrCast(out.ptr) }, &out_len, unsafe { @ptrCast(input.ptr) }, input.len);
    if (rc <= 0) {
        std.heap.c_allocator.free(out);
        return null;
    }
    return out[0..out_len];
}

fn mgf1Sha1(seed: []const u8, mask: []u8) {
    let counter: u32 = 0;
    let offset: usize = 0;
    while (offset < mask.len) {
        let ctr_be: [4]u8 = [
            @as(u8, @intCast((counter >> 24) & 0xff)),
            @as(u8, @intCast((counter >> 16) & 0xff)),
            @as(u8, @intCast((counter >> 8) & 0xff)),
            @as(u8, @intCast(counter & 0xff)),
        ];
        let h = std.crypto.hash.Sha1.init(.{});
        h.update(seed);
        h.update(&ctr_be);
        let dig: [20]u8 = [0; 20];
        h.final(&dig);
        const rem = mask.len - offset;
        const take = if (rem < 20) rem else 20;
        @memcpy(mask[offset .. offset + take], dig[0..take]);
        offset += take;
        counter += 1;
    }
}

const SHA1_DIGEST_INFO: [15]u8 = [
    0x30, 0x21, 0x30, 0x09, 0x06, 0x05, 0x2b, 0x0e,
    0x03, 0x02, 0x1a, 0x05, 0x00, 0x04, 0x14,
];

fn rsaBuildPkcs1Sha1Em(em: []u8, data: []const u8): bool {
    // EM = 0x00 || 0x01 || PS (0xff...) || 0x00 || DigestInfo(15) || Sha1(20)
    if (em.len < 3 + 15 + 20 + 8) return false;
    let dig: [20]u8 = [0; 20];
    std.crypto.hash.Sha1.hash(data, &dig, .{});
    const ps_len = em.len - 3 - 15 - 20;
    em[0] = 0x00;
    em[1] = 0x01;
    @memset(em[2 .. 2 + ps_len], 0xff);
    em[2 + ps_len] = 0x00;
    @memcpy(em[3 + ps_len .. 3 + ps_len + 15], &SHA1_DIGEST_INFO);
    @memcpy(em[3 + ps_len + 15 .. em.len], &dig);
    return true;
}

fn rsaSignSha1(api: LibCryptoApi, pkey: *!, is_pss: bool, salt_len: c_int, data: []const u8): ([]u8)? {
    const mod_bits = rsaModBits(api, pkey);
    if (mod_bits < 16) return null;
    const mod_bytes = (mod_bits + 7) / 8;
    let em = std.heap.c_allocator.alloc(u8, mod_bytes) catch return null;
    defer std.heap.c_allocator.free(em);
    @memset(em, 0);

    if (!is_pss) {
        if (!rsaBuildPkcs1Sha1Em(em, data)) return null;
        return rsaRawOp(api, pkey, true, em);
    }

    if (salt_len < 0) return null;
    const slen = @as(usize, @intCast(salt_len));
    let em_bits = mod_bits - 1;
    let em_len = (em_bits + 7) / 8;
    if (em_len < 20 + slen + 2) return null;

    let m_hash: [20]u8 = [0; 20];
    std.crypto.hash.Sha1.hash(data, &m_hash, .{});

    const salt = std.heap.c_allocator.alloc(u8, slen) catch return null;
    defer std.heap.c_allocator.free(salt);
    if (slen > 0) fillRandom(salt);

    let h = std.crypto.hash.Sha1.init(.{});
    let zeros8: [8]u8 = [0; 8];
    h.update(&zeros8);
    h.update(&m_hash);
    if (slen > 0) h.update(salt);
    let h_dig: [20]u8 = [0; 20];
    h.final(&h_dig);

    const db_len = em_len - 20 - 1;
    let db = std.heap.c_allocator.alloc(u8, db_len) catch return null;
    defer std.heap.c_allocator.free(db);
    @memset(db, 0);
    db[em_len - slen - 20 - 2] = 0x01;
    if (slen > 0) @memcpy(db[db_len - slen .. db_len], salt);

    const db_mask = std.heap.c_allocator.alloc(u8, db_len) catch return null;
    defer std.heap.c_allocator.free(db_mask);
    mgf1Sha1(&h_dig, db_mask);

    const pad_offset = mod_bytes - em_len;
    let i: usize = 0;
    while (i < db_len) : (i += 1) {
        em[pad_offset + i] = db[i] ^ db_mask[i];
    }
    const unused_bits: u3 = @as(u3, @intCast(8 * em_len - em_bits));
    if (unused_bits > 0) {
        em[pad_offset] &= (@as(u8, 0xff) >> unused_bits);
    }
    @memcpy(em[pad_offset + db_len .. pad_offset + db_len + 20], &h_dig);
    em[pad_offset + em_len - 1] = 0xbc;
    return rsaRawOp(api, pkey, true, em);
}

fn rsaVerifySha1(api: LibCryptoApi, pkey: *!, is_pss: bool, salt_len: c_int, sig: []const u8, data: []const u8): bool {
    const mod_bits = rsaModBits(api, pkey);
    if (mod_bits < 16) return false;
    const mod_bytes = (mod_bits + 7) / 8;
    if (sig.len != mod_bytes) return false;

    const rec = rsaRawOp(api, pkey, false, sig) orelse return false;
    defer std.heap.c_allocator.free(rec);
    if (rec.len != mod_bytes) return false;

    if (!is_pss) {
        const expected = std.heap.c_allocator.alloc(u8, mod_bytes) catch return false;
        defer std.heap.c_allocator.free(expected);
        if (!rsaBuildPkcs1Sha1Em(expected, data)) return false;
        return std.mem.eql(u8, rec, expected);
    }

    if (salt_len < 0) return false;
    const slen = @as(usize, @intCast(salt_len));
    const em_bits = mod_bits - 1;
    const em_len = (em_bits + 7) / 8;
    if (em_len < 20 + slen + 2) return false;

    const pad_offset = mod_bytes - em_len;
    if (pad_offset > 0 && rec[0] != 0x00) return false;
    const em = rec[pad_offset..mod_bytes];
    if (em[em_len - 1] != 0xbc) return false;
    const unused_bits: u3 = @as(u3, @intCast(8 * em_len - em_bits));
    if (unused_bits > 0) {
        const top_mask: u8 = ~(@as(u8, 0xff) >> unused_bits);
        if ((em[0] & top_mask) != 0) return false;
    }

    const db_len = em_len - 20 - 1;
    const masked_db = em[0..db_len];
    const h_slice = em[db_len .. db_len + 20];

    let db = std.heap.c_allocator.alloc(u8, db_len) catch return false;
    defer std.heap.c_allocator.free(db);
    mgf1Sha1(h_slice, db);
    let i: usize = 0;
    while (i < db_len) : (i += 1) {
        db[i] ^= masked_db[i];
    }
    if (unused_bits > 0) {
        db[0] &= (@as(u8, 0xff) >> unused_bits);
    }

    const ps_zero_len = em_len - 20 - slen - 2;
    let j: usize = 0;
    while (j < ps_zero_len) : (j += 1) {
        if (db[j] != 0x00) return false;
    }
    if (db[ps_zero_len] != 0x01) return false;

    let m_hash: [20]u8 = [0; 20];
    std.crypto.hash.Sha1.hash(data, &m_hash, .{});
    let h = std.crypto.hash.Sha1.init(.{});
    let zeros8: [8]u8 = [0; 8];
    h.update(&zeros8);
    h.update(&m_hash);
    if (slen > 0) h.update(db[db_len - slen .. db_len]);
    let h_prime: [20]u8 = [0; 20];
    h.final(&h_prime);
    return std.mem.eql(u8, h_slice, &h_prime);
}

pub fn rsaSign(pkcs8_der: []const u8, hash_name: []const u8, is_pss: bool, salt_len: c_int, data: []const u8): ([]u8)? {
    const api = getApi() orelse return null;
    const pkey = pkcs8ToPkey(api, pkcs8_der) orelse return null;
    defer api.pkey_free(pkey);

    if (std.mem.eql(u8, hash_name, "SHA-1")) {
        return rsaSignSha1(api, pkey, is_pss, salt_len, data);
    }

    const md = getMdPtr(api, hash_name) orelse return null;

    const mctx = api.md_ctx_new() orelse return null;
    defer api.md_ctx_free(mctx);

    let pctx_opt: *!? = null;
    if (api.digest_sign_init(mctx, unsafe { @ptrCast(&pctx_opt) }, md, null, pkey) <= 0) return null;
    const pctx = pctx_opt orelse return null;

    if (is_pss) {
        if (api.set_rsa_padding(pctx, RSA_PKCS1_PSS_PADDING) <= 0) return null;
        if (api.set_rsa_pss_saltlen(pctx, salt_len) <= 0) return null;
        if (api.set_rsa_mgf1_md(pctx, md) <= 0) return null;
    } else {
        if (api.set_rsa_padding(pctx, RSA_PKCS1_PADDING) <= 0) return null;
    }

    let sig_len: usize = 0;
    const d_ptr: [*]const u8!? = if (data.len > 0) unsafe { @ptrCast(data.ptr) } else null;
    if (api.digest_sign(mctx, null, &sig_len, d_ptr, data.len) <= 0) return null;
    const sig = std.heap.c_allocator.alloc(u8, sig_len) catch return null;
    if (api.digest_sign(mctx, unsafe { @ptrCast(sig.ptr) }, &sig_len, d_ptr, data.len) <= 0) {
        std.heap.c_allocator.free(sig);
        return null;
    }
    return sig[0..sig_len];
}

pub fn rsaVerify(spki_der: []const u8, hash_name: []const u8, is_pss: bool, salt_len: c_int, sig: []const u8, data: []const u8): bool {
    const api = getApi() orelse return false;
    if (sig.len == 0) return false;
    const pkey = spkiToPkey(api, spki_der) orelse return false;
    defer api.pkey_free(pkey);

    if (std.mem.eql(u8, hash_name, "SHA-1")) {
        return rsaVerifySha1(api, pkey, is_pss, salt_len, sig, data);
    }

    const md = getMdPtr(api, hash_name) orelse return false;

    const mctx = api.md_ctx_new() orelse return false;
    defer api.md_ctx_free(mctx);

    let pctx_opt: *!? = null;
    if (api.digest_verify_init(mctx, unsafe { @ptrCast(&pctx_opt) }, md, null, pkey) <= 0) return false;
    const pctx = pctx_opt orelse return false;

    if (is_pss) {
        if (api.set_rsa_padding(pctx, RSA_PKCS1_PSS_PADDING) <= 0) return false;
        if (api.set_rsa_pss_saltlen(pctx, salt_len) <= 0) return false;
        if (api.set_rsa_mgf1_md(pctx, md) <= 0) return false;
    } else {
        if (api.set_rsa_padding(pctx, RSA_PKCS1_PADDING) <= 0) return false;
    }

    const d_ptr: [*]const u8!? = if (data.len > 0) unsafe { @ptrCast(data.ptr) } else null;
    return api.digest_verify(mctx, unsafe { @ptrCast(sig.ptr) }, sig.len, d_ptr, data.len) == 1;
}

// ============================================================================
// ECDSA P-521
// ============================================================================

pub struct EcP521KeyPair {
    pub_sec1: [133]u8;
    priv_scalar: [66]u8;
}

fn pkeyExtractP521(api: LibCryptoApi, pkey: *!): EcP521KeyPair? {
    let res = EcP521KeyPair{
        pub_sec1: [0; 133],
        priv_scalar: [0; 66],
    };
    let pub_len: usize = 0;
    if (api.get_octet_param(pkey, "pub", unsafe { @ptrCast(&res.pub_sec1[0]) }, 133, &pub_len) != 1 || pub_len != 133) {
        return null;
    }
    let bn_opt: *!? = null;
    if (api.get_bn_param(pkey, "priv", unsafe { @ptrCast(&bn_opt) }) != 1) return null;
    const bn = bn_opt orelse return null;
    defer api.bn_free(bn);
    if (api.bn_bn2binpad(bn, unsafe { @ptrCast(&res.priv_scalar[0]) }, 66) != 66) return null;
    return res;
}

pub fn ecP521Generate(): EcP521KeyPair? {
    const api = getApi() orelse return null;
    const ctx = api.pkey_ctx_new_id(EVP_PKEY_EC, null) orelse return null;
    defer api.pkey_ctx_free(ctx);
    if (api.pkey_keygen_init(ctx) <= 0) return null;
    if (api.pkey_ctx_ctrl_str(ctx, "ec_paramgen_curve", "P-521") <= 0) return null;
    let pkey_opt: *!? = null;
    if (api.pkey_keygen(ctx, unsafe { @ptrCast(&pkey_opt) }) <= 0) return null;
    const pkey = pkey_opt orelse return null;
    defer api.pkey_free(pkey);
    return pkeyExtractP521(api, pkey);
}

fn ecP521PkeyFromPub(api: LibCryptoApi, sec1_or_spki: []const u8): *!? {
    if (sec1_or_spki.len > 0 && sec1_or_spki[0] == 0x30) {
        return spkiToPkey(api, sec1_or_spki);
    }
    if (sec1_or_spki.len != 133 && sec1_or_spki.len != 67) return null;
    const bld = api.param_bld_new() orelse return null;
    defer api.param_bld_free(bld);
    if (api.param_bld_push_utf8(bld, "group", "P-521", 5) != 1) return null;
    if (api.param_bld_push_octet(bld, "pub", unsafe { @ptrCast(sec1_or_spki.ptr) }, sec1_or_spki.len) != 1) return null;
    const params = api.param_bld_to_param(bld) orelse return null;
    defer api.param_free(params);
    const ctx = api.pkey_ctx_new_id(EVP_PKEY_EC, null) orelse return null;
    defer api.pkey_ctx_free(ctx);
    if (api.fromdata_init(ctx) <= 0) return null;
    let pkey_opt: *!? = null;
    if (api.fromdata(ctx, unsafe { @ptrCast(&pkey_opt) }, EVP_PKEY_PUBLIC_KEY, params) <= 0) return null;
    return pkey_opt;
}

fn ecP521PkeyFromPriv(api: LibCryptoApi, raw_or_pkcs8: []const u8): *!? {
    if (raw_or_pkcs8.len != 66 && raw_or_pkcs8.len > 0 && raw_or_pkcs8[0] == 0x30) {
        return pkcs8ToPkey(api, raw_or_pkcs8);
    }
    if (raw_or_pkcs8.len != 66) return null;
    const bld = api.param_bld_new() orelse return null;
    defer api.param_bld_free(bld);
    if (api.param_bld_push_utf8(bld, "group", "P-521", 5) != 1) return null;
    const bn = api.bn_bin2bn(unsafe { @ptrCast(raw_or_pkcs8.ptr) }, 66, null) orelse return null;
    defer api.bn_free(bn);
    if (api.param_bld_push_bn(bld, "priv", bn) != 1) return null;

    const eck = api.ec_key_new_by_curve_name(NID_secp521r1) orelse return null;
    defer api.ec_key_free(eck);
    const grp = api.ec_key_get0_group(eck) orelse return null;
    const pt = api.ec_point_new(grp) orelse return null;
    defer api.ec_point_free(pt);
    if (api.ec_point_mul(grp, pt, bn, null, null, null) != 1) return null;
    let pub_sec1: [133]u8 = [0; 133];
    if (api.ec_point_point2oct(grp, pt, POINT_CONVERSION_UNCOMPRESSED, unsafe { @ptrCast(&pub_sec1[0]) }, 133, null) != 133) return null;
    if (api.param_bld_push_octet(bld, "pub", unsafe { @ptrCast(&pub_sec1[0]) }, 133) != 1) return null;

    const params = api.param_bld_to_param(bld) orelse return null;
    defer api.param_free(params);
    const ctx = api.pkey_ctx_new_id(EVP_PKEY_EC, null) orelse return null;
    defer api.pkey_ctx_free(ctx);
    if (api.fromdata_init(ctx) <= 0) return null;
    let pkey_opt: *!? = null;
    if (api.fromdata(ctx, unsafe { @ptrCast(&pkey_opt) }, EVP_PKEY_KEYPAIR, params) <= 0) return null;
    return pkey_opt;
}

pub fn ecP521PublicToSpki(sec1: []const u8): ([]u8)? {
    const api = getApi() orelse return null;
    const pkey = ecP521PkeyFromPub(api, sec1) orelse return null;
    defer api.pkey_free(pkey);
    return pkeyToSpki(api, pkey);
}

pub fn ecP521DecompressPoint(sec1: []const u8): ([133]u8)? {
    if (sec1.len != 133 && sec1.len != 67) return null;
    const api = getApi() orelse return null;
    const eck = api.ec_key_new_by_curve_name(NID_secp521r1) orelse return null;
    defer api.ec_key_free(eck);
    const grp = api.ec_key_get0_group(eck) orelse return null;
    const pt = api.ec_point_new(grp) orelse return null;
    defer api.ec_point_free(pt);
    if (api.ec_point_oct2point(grp, pt, unsafe { @ptrCast(sec1.ptr) }, sec1.len, null) != 1) return null;
    let out: [133]u8 = [0; 133];
    if (api.ec_point_point2oct(grp, pt, POINT_CONVERSION_UNCOMPRESSED, unsafe { @ptrCast(&out[0]) }, 133, null) != 133) return null;
    return out;
}

pub fn ecP521PublicFromSpki(der: []const u8): ([133]u8)? {
    const api = getApi() orelse return null;
    const pkey = ecP521PkeyFromPub(api, der) orelse return null;
    defer api.pkey_free(pkey);
    let out: [133]u8 = [0; 133];
    let pub_len: usize = 0;
    if (api.get_octet_param(pkey, "pub", unsafe { @ptrCast(&out[0]) }, 133, &pub_len) != 1) {
        return null;
    }
    if (pub_len == 133) return out;
    if (pub_len == 67) return ecP521DecompressPoint(out[0..67]);
    return null;
}

pub fn ecP521PrivateToPkcs8(raw_scalar: []const u8): ([]u8)? {
    const api = getApi() orelse return null;
    const pkey = ecP521PkeyFromPriv(api, raw_scalar) orelse return null;
    defer api.pkey_free(pkey);
    return pkeyToPkcs8(api, pkey);
}

pub fn ecP521PrivateInfo(raw_or_pkcs8: []const u8): EcP521KeyPair? {
    const api = getApi() orelse return null;
    const pkey = ecP521PkeyFromPriv(api, raw_or_pkcs8) orelse return null;
    defer api.pkey_free(pkey);
    return pkeyExtractP521(api, pkey);
}

pub fn ecP521Sign(raw_or_pkcs8: []const u8, hash_name: []const u8, data: []const u8): ([132]u8)? {
    const api = getApi() orelse return null;
    const pkey = ecP521PkeyFromPriv(api, raw_or_pkcs8) orelse return null;
    defer api.pkey_free(pkey);

    let der_len: usize = 0;
    let der_buf: []u8 = [];
    defer if (der_buf.len > 0) std.heap.c_allocator.free(der_buf);

    if (std.mem.eql(u8, hash_name, "SHA-1")) {
        let dig: [20]u8 = [0; 20];
        std.crypto.hash.Sha1.hash(data, &dig, .{});
        const pctx = api.pkey_ctx_new(pkey, null) orelse return null;
        defer api.pkey_ctx_free(pctx);
        if (api.pkey_sign_init(pctx) <= 0) return null;
        if (api.pkey_sign(pctx, null, &der_len, unsafe { @ptrCast(&dig[0]) }, 20) <= 0) return null;
        der_buf = std.heap.c_allocator.alloc(u8, der_len) catch return null;
        if (api.pkey_sign(pctx, unsafe { @ptrCast(der_buf.ptr) }, &der_len, unsafe { @ptrCast(&dig[0]) }, 20) <= 0) return null;
    } else {
        const md = getMdPtr(api, hash_name) orelse return null;
        const mctx = api.md_ctx_new() orelse return null;
        defer api.md_ctx_free(mctx);
        if (api.digest_sign_init(mctx, null, md, null, pkey) <= 0) return null;

        const d_ptr: [*]const u8!? = if (data.len > 0) unsafe { @ptrCast(data.ptr) } else null;
        if (api.digest_sign(mctx, null, &der_len, d_ptr, data.len) <= 0) return null;
        der_buf = std.heap.c_allocator.alloc(u8, der_len) catch return null;
        if (api.digest_sign(mctx, unsafe { @ptrCast(der_buf.ptr) }, &der_len, d_ptr, data.len) <= 0) return null;
    }

    let p: *const u8! = unsafe { @ptrCast(der_buf.ptr) };
    const esig = api.d2i_ecdsa_sig(null, unsafe { @ptrCast(&p) }, @as(c_long, @intCast(der_len))) orelse return null;
    defer api.ecdsa_sig_free(esig);

    let r_opt: *!? = null;
    let s_opt: *!? = null;
    api.ecdsa_sig_get0(esig, unsafe { @ptrCast(&r_opt) }, unsafe { @ptrCast(&s_opt) });
    const r_bn = r_opt orelse return null;
    const s_bn = s_opt orelse return null;

    let out: [132]u8 = [0; 132];
    if (api.bn_bn2binpad(r_bn, unsafe { @ptrCast(&out[0]) }, 66) != 66) return null;
    if (api.bn_bn2binpad(s_bn, unsafe { @ptrCast(&out[66]) }, 66) != 66) return null;
    return out;
}

pub fn ecP521Verify(sec1_or_spki: []const u8, hash_name: []const u8, sig_p1363: []const u8, data: []const u8): bool {
    const api = getApi() orelse return false;
    if (sig_p1363.len != 132) return false;
    const md = getMdPtr(api, hash_name) orelse return false;
    const pkey = ecP521PkeyFromPub(api, sec1_or_spki) orelse return false;
    defer api.pkey_free(pkey);

    const esig = api.ecdsa_sig_new() orelse return false;
    defer api.ecdsa_sig_free(esig);
    const r_bn = api.bn_bin2bn(unsafe { @ptrCast(&sig_p1363[0]) }, 66, null) orelse return false;
    const s_bn = api.bn_bin2bn(unsafe { @ptrCast(&sig_p1363[66]) }, 66, null) orelse {
        api.bn_free(r_bn);
        return false;
    };
    if (api.ecdsa_sig_set0(esig, r_bn, s_bn) != 1) {
        api.bn_free(r_bn);
        api.bn_free(s_bn);
        return false;
    }

    const der_len = api.i2d_ecdsa_sig(esig, null);
    if (der_len <= 0) return false;
    const der_buf = std.heap.c_allocator.alloc(u8, @as(usize, @intCast(der_len))) catch return false;
    defer std.heap.c_allocator.free(der_buf);
    let p: *u8!? = unsafe { @ptrCast(der_buf.ptr) };
    const actual_len = api.i2d_ecdsa_sig(esig, unsafe { @ptrCast(&p) });
    if (actual_len <= 0) return false;

    if (std.mem.eql(u8, hash_name, "SHA-1")) {
        let dig: [20]u8 = [0; 20];
        std.crypto.hash.Sha1.hash(data, &dig, .{});
        const pctx = api.pkey_ctx_new(pkey, null) orelse return false;
        defer api.pkey_ctx_free(pctx);
        if (api.pkey_verify_init(pctx) <= 0) return false;
        return api.pkey_verify(pctx, unsafe { @ptrCast(der_buf.ptr) }, @as(usize, @intCast(actual_len)), unsafe { @ptrCast(&dig[0]) }, 20) == 1;
    }

    const mctx = api.md_ctx_new() orelse return false;
    defer api.md_ctx_free(mctx);
    if (api.digest_verify_init(mctx, null, md, null, pkey) <= 0) return false;
    const d_ptr: [*]const u8!? = if (data.len > 0) unsafe { @ptrCast(data.ptr) } else null;
    return api.digest_verify(mctx, unsafe { @ptrCast(der_buf.ptr) }, @as(usize, @intCast(actual_len)), d_ptr, data.len) == 1;
}

pub fn ecP521DeriveBits(priv_raw_or_pkcs8: []const u8, pub_sec1_or_spki: []const u8): ([66]u8)? {
    const api = getApi() orelse return null;
    const priv_pkey = ecP521PkeyFromPriv(api, priv_raw_or_pkcs8) orelse return null;
    defer api.pkey_free(priv_pkey);
    const pub_pkey = ecP521PkeyFromPub(api, pub_sec1_or_spki) orelse return null;
    defer api.pkey_free(pub_pkey);
    const ctx = api.pkey_ctx_new(priv_pkey, null) orelse return null;
    defer api.pkey_ctx_free(ctx);
    if (api.derive_init(ctx) <= 0) return null;
    if (api.derive_set_peer(ctx, pub_pkey) <= 0) return null;
    let out: [66]u8 = [0; 66];
    let out_len: usize = 66;
    if (api.derive(ctx, unsafe { @ptrCast(&out[0]) }, &out_len) <= 0 || out_len != 66) return null;
    return out;
}

// ============================================================================
// Ed448
// ============================================================================

pub fn ed448PubFromPriv(raw_or_pkcs8: []const u8): ([57]u8)? {
    const api = getApi() orelse return null;
    let seed: []const u8 = raw_or_pkcs8;
    if (seed.len == 73) seed = seed[16..73];
    if (seed.len != 57) return null;
    const pkey = api.new_raw_priv(EVP_PKEY_ED448, null, unsafe { @ptrCast(seed.ptr) }, 57) orelse return null;
    defer api.pkey_free(pkey);
    let out: [57]u8 = [0; 57];
    let len: usize = 57;
    if (api.get_raw_pub(pkey, unsafe { @ptrCast(&out[0]) }, &len) != 1 || len != 57) return null;
    return out;
}

pub fn ed448PublicToSpki(pk57: []const u8): ([]u8)? {
    if (pk57.len != 57) return null;
    const hdr: [12]u8 = [0x30, 0x43, 0x30, 0x05, 0x06, 0x03, 0x2b, 0x65, 0x71, 0x03, 0x3a, 0x00];
    const buf = std.heap.c_allocator.alloc(u8, 69) catch return null;
    @memcpy(buf[0..12], &hdr);
    @memcpy(buf[12..69], pk57);
    return buf;
}

pub fn ed448PrivateToPkcs8(sk57: []const u8): ([]u8)? {
    if (sk57.len != 57) return null;
    const hdr: [16]u8 = [0x30, 0x47, 0x02, 0x01, 0x00, 0x30, 0x05, 0x06, 0x03, 0x2b, 0x65, 0x71, 0x04, 0x3b, 0x04, 0x39];
    const buf = std.heap.c_allocator.alloc(u8, 73) catch return null;
    @memcpy(buf[0..16], &hdr);
    @memcpy(buf[16..73], sk57);
    return buf;
}

pub fn ed448Sign(raw_or_pkcs8: []const u8, data: []const u8): ([114]u8)? {
    const api = getApi() orelse return null;
    let seed: []const u8 = raw_or_pkcs8;
    if (seed.len == 73) seed = seed[16..73];
    if (seed.len != 57) return null;
    const pkey = api.new_raw_priv(EVP_PKEY_ED448, null, unsafe { @ptrCast(seed.ptr) }, 57) orelse return null;
    defer api.pkey_free(pkey);

    const mctx = api.md_ctx_new() orelse return null;
    defer api.md_ctx_free(mctx);
    if (api.digest_sign_init(mctx, null, null, null, pkey) <= 0) return null;

    let out: [114]u8 = [0; 114];
    let sig_len: usize = 114;
    const d_ptr: [*]const u8!? = if (data.len > 0) unsafe { @ptrCast(data.ptr) } else null;
    if (api.digest_sign(mctx, unsafe { @ptrCast(&out[0]) }, &sig_len, d_ptr, data.len) <= 0 || sig_len != 114) {
        return null;
    }
    return out;
}

pub fn ed448Verify(raw_or_spki: []const u8, sig: []const u8, data: []const u8): bool {
    const api = getApi() orelse return false;
    if (sig.len != 114) return false;
    let pk: []const u8 = raw_or_spki;
    if (pk.len == 69) pk = pk[12..69];
    if (pk.len != 57) return false;

    const pkey = api.new_raw_pub(EVP_PKEY_ED448, null, unsafe { @ptrCast(pk.ptr) }, 57) orelse return false;
    defer api.pkey_free(pkey);

    const mctx = api.md_ctx_new() orelse return false;
    defer api.md_ctx_free(mctx);
    if (api.digest_verify_init(mctx, null, null, null, pkey) <= 0) return false;
    const d_ptr: [*]const u8!? = if (data.len > 0) unsafe { @ptrCast(data.ptr) } else null;
    return api.digest_verify(mctx, unsafe { @ptrCast(sig.ptr) }, 114, d_ptr, data.len) == 1;
}

// ============================================================================
// X448
// ============================================================================

pub fn x448PubFromPriv(raw_or_pkcs8: []const u8): ([56]u8)? {
    const api = getApi() orelse return null;
    let seed: []const u8 = raw_or_pkcs8;
    if (seed.len == 72) seed = seed[16..72];
    if (seed.len != 56) return null;
    const pkey = api.new_raw_priv(EVP_PKEY_X448, null, unsafe { @ptrCast(seed.ptr) }, 56) orelse return null;
    defer api.pkey_free(pkey);
    let out: [56]u8 = [0; 56];
    let len: usize = 56;
    if (api.get_raw_pub(pkey, unsafe { @ptrCast(&out[0]) }, &len) != 1 || len != 56) return null;
    return out;
}

pub fn x448DeriveBits(priv_raw_or_pkcs8: []const u8, pub_raw_or_spki: []const u8): ([56]u8)? {
    const api = getApi() orelse return null;
    let priv_slice: []const u8 = priv_raw_or_pkcs8;
    if (priv_slice.len == 72) priv_slice = priv_slice[16..72];
    if (priv_slice.len != 56) return null;
    let pub_slice: []const u8 = pub_raw_or_spki;
    if (pub_slice.len == 68) pub_slice = pub_slice[12..68];
    if (pub_slice.len != 56) return null;

    const priv_pkey = api.new_raw_priv(EVP_PKEY_X448, null, unsafe { @ptrCast(priv_slice.ptr) }, 56) orelse return null;
    defer api.pkey_free(priv_pkey);
    const pub_pkey = api.new_raw_pub(EVP_PKEY_X448, null, unsafe { @ptrCast(pub_slice.ptr) }, 56) orelse return null;
    defer api.pkey_free(pub_pkey);
    const ctx = api.pkey_ctx_new(priv_pkey, null) orelse return null;
    defer api.pkey_ctx_free(ctx);
    if (api.derive_init(ctx) <= 0) return null;
    if (api.derive_set_peer(ctx, pub_pkey) <= 0) return null;
    let out: [56]u8 = [0; 56];
    let out_len: usize = 56;
    if (api.derive(ctx, unsafe { @ptrCast(&out[0]) }, &out_len) <= 0 || out_len != 56) return null;
    let all_zero = true;
    for (b of out) {
        if (b != 0) {
            all_zero = false;
            break;
        }
    }
    if (all_zero) return null;
    return out;
}

// ============================================================================
// ML-DSA-44 / ML-DSA-65 / ML-DSA-87 (Zig std.crypto.sign.mldsa)
// ============================================================================

pub struct MlDsaKeyPairBytes {
    pub_bytes: []u8;
    priv_bytes: []u8;
}

pub fn mldsaVariantFromName(name: []const u8): u8 {
    if (std.ascii.eqlIgnoreCase(name, "ML-DSA-44")) return 44;
    if (std.ascii.eqlIgnoreCase(name, "ML-DSA-65")) return 65;
    if (std.ascii.eqlIgnoreCase(name, "ML-DSA-87")) return 87;
    return 0;
}

pub fn mldsaPubLen(variant: u8): usize {
    if (variant == 44) return std.crypto.sign.mldsa.MLDSA44.PublicKey.encoded_length;
    if (variant == 65) return std.crypto.sign.mldsa.MLDSA65.PublicKey.encoded_length;
    if (variant == 87) return std.crypto.sign.mldsa.MLDSA87.PublicKey.encoded_length;
    return 0;
}

pub fn mldsaPrivLen(variant: u8): usize {
    if (variant == 44) return std.crypto.sign.mldsa.MLDSA44.SecretKey.encoded_length;
    if (variant == 65) return std.crypto.sign.mldsa.MLDSA65.SecretKey.encoded_length;
    if (variant == 87) return std.crypto.sign.mldsa.MLDSA87.SecretKey.encoded_length;
    return 0;
}

fn mldsaGenerateImpl(comptime M: type): MlDsaKeyPairBytes? {
    let seed: [32]u8 = [0; 32];
    fillRandom(&seed);
    const kp = M.KeyPair.generateDeterministic(seed) catch return null;
    const pk_arr = kp.public_key.toBytes();
    const sk_arr = kp.secret_key.toBytes();
    const alloc = std.heap.c_allocator;
    const pub_buf = alloc.alloc(u8, pk_arr.len) catch return null;
    const priv_buf = alloc.alloc(u8, sk_arr.len) catch {
        alloc.free(pub_buf);
        return null;
    };
    @memcpy(pub_buf, &pk_arr);
    @memcpy(priv_buf, &sk_arr);
    return MlDsaKeyPairBytes{ pub_bytes: pub_buf, priv_bytes: priv_buf };
}

pub fn mldsaGenerate(variant: u8): MlDsaKeyPairBytes? {
    if (variant == 44) return mldsaGenerateImpl(std.crypto.sign.mldsa.MLDSA44);
    if (variant == 65) return mldsaGenerateImpl(std.crypto.sign.mldsa.MLDSA65);
    if (variant == 87) return mldsaGenerateImpl(std.crypto.sign.mldsa.MLDSA87);
    return null;
}

fn mldsaPubFromPrivImpl(comptime M: type, key_bytes: []const u8): ([]u8)? {
    let kp_opt: (M.KeyPair)? = null;
    if (key_bytes.len == 32) {
        let seed: [32]u8 = [0; 32];
        @memcpy(&seed, key_bytes);
        kp_opt = M.KeyPair.generateDeterministic(seed) catch null;
    } else if (key_bytes.len == M.SecretKey.encoded_length) {
        let sk_arr: [M.SecretKey.encoded_length]u8 = [0; M.SecretKey.encoded_length];
        @memcpy(&sk_arr, key_bytes);
        const sk = M.SecretKey.fromBytes(sk_arr) catch return null;
        kp_opt = M.KeyPair.fromSecretKey(sk) catch null;
    }
    const kp = kp_opt orelse return null;
    const pk_arr = kp.public_key.toBytes();
    const out = std.heap.c_allocator.alloc(u8, pk_arr.len) catch return null;
    @memcpy(out, &pk_arr);
    return out;
}

pub fn mldsaPubFromPriv(variant: u8, key_bytes: []const u8): ([]u8)? {
    if (variant == 44) return mldsaPubFromPrivImpl(std.crypto.sign.mldsa.MLDSA44, key_bytes);
    if (variant == 65) return mldsaPubFromPrivImpl(std.crypto.sign.mldsa.MLDSA65, key_bytes);
    if (variant == 87) return mldsaPubFromPrivImpl(std.crypto.sign.mldsa.MLDSA87, key_bytes);
    return null;
}

fn mldsaSignImpl(comptime M: type, key_bytes: []const u8, data: []const u8, context: []const u8): ([]u8)? {
    if (context.len > 255) return null;
    let kp_opt: (M.KeyPair)? = null;
    if (key_bytes.len == 32) {
        let seed: [32]u8 = [0; 32];
        @memcpy(&seed, key_bytes);
        kp_opt = M.KeyPair.generateDeterministic(seed) catch null;
    } else if (key_bytes.len == M.SecretKey.encoded_length) {
        let sk_arr: [M.SecretKey.encoded_length]u8 = [0; M.SecretKey.encoded_length];
        @memcpy(&sk_arr, key_bytes);
        const sk = M.SecretKey.fromBytes(sk_arr) catch return null;
        kp_opt = M.KeyPair.fromSecretKey(sk) catch null;
    }
    const kp = kp_opt orelse return null;
    const sig = kp.signWithContext(data, null, context) catch return null;
    const sig_arr = sig.toBytes();
    const out = std.heap.c_allocator.alloc(u8, sig_arr.len) catch return null;
    @memcpy(out, &sig_arr);
    return out;
}

pub fn mldsaSign(variant: u8, key_bytes: []const u8, data: []const u8, context: []const u8): ([]u8)? {
    if (variant == 44) return mldsaSignImpl(std.crypto.sign.mldsa.MLDSA44, key_bytes, data, context);
    if (variant == 65) return mldsaSignImpl(std.crypto.sign.mldsa.MLDSA65, key_bytes, data, context);
    if (variant == 87) return mldsaSignImpl(std.crypto.sign.mldsa.MLDSA87, key_bytes, data, context);
    return null;
}

fn mldsaVerifyImpl(comptime M: type, pk_bytes: []const u8, sig_bytes: []const u8, data: []const u8, context: []const u8): bool {
    if (context.len > 255) return false;
    if (pk_bytes.len != M.PublicKey.encoded_length) return false;
    if (sig_bytes.len != M.Signature.encoded_length) return false;
    let pk_arr: [M.PublicKey.encoded_length]u8 = [0; M.PublicKey.encoded_length];
    @memcpy(&pk_arr, pk_bytes);
    const pk = M.PublicKey.fromBytes(pk_arr) catch return false;
    let sig_arr: [M.Signature.encoded_length]u8 = [0; M.Signature.encoded_length];
    @memcpy(&sig_arr, sig_bytes);
    const sig = M.Signature.fromBytes(sig_arr) catch return false;
    sig.verifyWithContext(data, pk, context) catch return false;
    return true;
}

pub fn mldsaVerify(variant: u8, pk_bytes: []const u8, sig_bytes: []const u8, data: []const u8, context: []const u8): bool {
    if (variant == 44) return mldsaVerifyImpl(std.crypto.sign.mldsa.MLDSA44, pk_bytes, sig_bytes, data, context);
    if (variant == 65) return mldsaVerifyImpl(std.crypto.sign.mldsa.MLDSA65, pk_bytes, sig_bytes, data, context);
    if (variant == 87) return mldsaVerifyImpl(std.crypto.sign.mldsa.MLDSA87, pk_bytes, sig_bytes, data, context);
    return false;
}

struct PqDerTlv {
    tag: u8;
    val: []const u8;
    rest: []const u8;
}

fn pqDerReadTlv(buf: []const u8): PqDerTlv? {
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
    return PqDerTlv{
        tag: tag,
        val: buf[hdr_len .. hdr_len + vlen],
        rest: buf[hdr_len + vlen .. buf.len],
    };
}

fn pqDerLenSize(len: usize): usize {
    if (len < 128) return 1;
    if (len <= 0xff) return 2;
    if (len <= 0xffff) return 3;
    return 4;
}

fn pqDerWriteLen(buf: []u8, pos: usize, len: usize): usize {
    if (len < 128) {
        buf[pos] = @as(u8, @intCast(len));
        return pos + 1;
    } else if (len <= 0xff) {
        buf[pos] = 0x81;
        buf[pos + 1] = @as(u8, @intCast(len));
        return pos + 2;
    } else if (len <= 0xffff) {
        buf[pos] = 0x82;
        buf[pos + 1] = @as(u8, @intCast((len >> 8) & 0xff));
        buf[pos + 2] = @as(u8, @intCast(len & 0xff));
        return pos + 3;
    }
    buf[pos] = 0x83;
    buf[pos + 1] = @as(u8, @intCast((len >> 16) & 0xff));
    buf[pos + 2] = @as(u8, @intCast((len >> 8) & 0xff));
    buf[pos + 3] = @as(u8, @intCast(len & 0xff));
    return pos + 4;
}

fn pqSpkiEncode(oid: [9]u8, pk: []const u8): ([]u8)? {
    const bs_val_len = 1 + pk.len;
    const bs_total = 1 + pqDerLenSize(bs_val_len) + bs_val_len;
    const alg_total: usize = 13; // 30 0B 06 09 <9-byte oid>
    const seq_val_len = alg_total + bs_total;
    const total_len = 1 + pqDerLenSize(seq_val_len) + seq_val_len;
    let out = std.heap.c_allocator.alloc(u8, total_len) catch return null;
    let p: usize = 0;
    out[p] = 0x30;
    p += 1;
    p = pqDerWriteLen(out, p, seq_val_len);
    out[p] = 0x30;
    out[p + 1] = 0x0b;
    out[p + 2] = 0x06;
    out[p + 3] = 0x09;
    @memcpy(out[p + 4 .. p + 13], &oid);
    p += 13;
    out[p] = 0x03;
    p += 1;
    p = pqDerWriteLen(out, p, bs_val_len);
    out[p] = 0x00;
    p += 1;
    @memcpy(out[p .. p + pk.len], pk);
    return out;
}

fn pqPkcs8Encode(oid: [9]u8, sk_or_seed: []const u8, seed_len: usize, sk_len: usize): ([]u8)? {
    let inner_tag: u8 = 0x04;
    if (sk_or_seed.len == seed_len) {
        inner_tag = 0x80;
    } else if (sk_or_seed.len != sk_len) {
        return null;
    }
    const inner_total = 1 + pqDerLenSize(sk_or_seed.len) + sk_or_seed.len;
    const oct_total = 1 + pqDerLenSize(inner_total) + inner_total;
    const ver_total: usize = 3; // 02 01 00
    const alg_total: usize = 13; // 30 0B 06 09 <9-byte oid>
    const seq_val_len = ver_total + alg_total + oct_total;
    const total_len = 1 + pqDerLenSize(seq_val_len) + seq_val_len;
    let out = std.heap.c_allocator.alloc(u8, total_len) catch return null;
    let p: usize = 0;
    out[p] = 0x30;
    p += 1;
    p = pqDerWriteLen(out, p, seq_val_len);
    out[p] = 0x02;
    out[p + 1] = 0x01;
    out[p + 2] = 0x00;
    p += 3;
    out[p] = 0x30;
    out[p + 1] = 0x0b;
    out[p + 2] = 0x06;
    out[p + 3] = 0x09;
    @memcpy(out[p + 4 .. p + 13], &oid);
    p += 13;
    out[p] = 0x04;
    p += 1;
    p = pqDerWriteLen(out, p, inner_total);
    out[p] = inner_tag;
    p += 1;
    p = pqDerWriteLen(out, p, sk_or_seed.len);
    @memcpy(out[p .. p + sk_or_seed.len], sk_or_seed);
    return out;
}

fn pqExtractRawFromSpki(oid: [9]u8, pk_len: usize, der: []const u8): ([]const u8)? {
    const outer = pqDerReadTlv(der) orelse return null;
    if (outer.tag != 0x30 || outer.rest.len != 0) return null;
    const alg_seq = pqDerReadTlv(outer.val) orelse return null;
    if (alg_seq.tag != 0x30) return null;
    const alg_oid = pqDerReadTlv(alg_seq.val) orelse return null;
    if (alg_oid.tag != 0x06 || alg_oid.rest.len != 0) return null;
    if (!std.mem.eql(u8, alg_oid.val, &oid)) return null;
    const bs = pqDerReadTlv(alg_seq.rest) orelse return null;
    if (bs.tag != 0x03 || bs.rest.len != 0 || bs.val.len != 1 + pk_len || bs.val[0] != 0x00) return null;
    return bs.val[1 .. 1 + pk_len];
}

fn pqExtractRawFromPkcs8(oid: [9]u8, seed_len: usize, sk_len: usize, der: []const u8): ([]const u8)? {
    const outer = pqDerReadTlv(der) orelse return null;
    if (outer.tag != 0x30 || outer.rest.len != 0) return null;
    const ver = pqDerReadTlv(outer.val) orelse return null;
    if (ver.tag != 0x02 || ver.val.len != 1 || ver.val[0] != 0x00) return null;
    const alg_seq = pqDerReadTlv(ver.rest) orelse return null;
    if (alg_seq.tag != 0x30) return null;
    const alg_oid = pqDerReadTlv(alg_seq.val) orelse return null;
    if (alg_oid.tag != 0x06 || alg_oid.rest.len != 0) return null;
    if (!std.mem.eql(u8, alg_oid.val, &oid)) return null;
    const pk_oct = pqDerReadTlv(alg_seq.rest) orelse return null;
    if (pk_oct.tag != 0x04) return null;
    if (pk_oct.val.len == seed_len || pk_oct.val.len == sk_len) {
        return pk_oct.val;
    }
    const inner = pqDerReadTlv(pk_oct.val) orelse return null;
    if (inner.rest.len != 0) return null;
    if (inner.tag == 0x80 && inner.val.len == seed_len) return inner.val;
    if (inner.tag == 0x04 && inner.val.len == sk_len) return inner.val;
    if (inner.tag == 0x30) {
        const s_tlv = pqDerReadTlv(inner.val) orelse return null;
        if (s_tlv.tag != 0x04 || s_tlv.val.len != seed_len) return null;
        const k_tlv = pqDerReadTlv(s_tlv.rest) orelse return null;
        if (k_tlv.tag != 0x04 || k_tlv.val.len != sk_len || k_tlv.rest.len != 0) return null;
        return k_tlv.val;
    }
    return null;
}

fn mldsaOid(variant: u8): ([9]u8)? {
    if (variant == 44) { const o: [9]u8 = [0x60, 0x86, 0x48, 0x01, 0x65, 0x03, 0x04, 0x03, 0x11]; return o; }
    if (variant == 65) { const o: [9]u8 = [0x60, 0x86, 0x48, 0x01, 0x65, 0x03, 0x04, 0x03, 0x12]; return o; }
    if (variant == 87) { const o: [9]u8 = [0x60, 0x86, 0x48, 0x01, 0x65, 0x03, 0x04, 0x03, 0x13]; return o; }
    return null;
}

pub fn mldsaPublicToSpki(variant: u8, pk: []const u8): ([]u8)? {
    const oid = mldsaOid(variant) orelse return null;
    if (pk.len != mldsaPubLen(variant)) return null;
    return pqSpkiEncode(oid, pk);
}

pub fn mldsaPrivateToPkcs8(variant: u8, sk_or_seed: []const u8): ([]u8)? {
    const oid = mldsaOid(variant) orelse return null;
    const sk_len = mldsaPrivLen(variant);
    return pqPkcs8Encode(oid, sk_or_seed, 32, sk_len);
}

fn mldsaPrivFromSeedImpl(comptime M: type, seed_bytes: []const u8): ([]u8)? {
    if (seed_bytes.len != 32) return null;
    let seed: [32]u8 = [0; 32];
    @memcpy(&seed, seed_bytes);
    const kp = M.KeyPair.generateDeterministic(seed) catch return null;
    const sk_arr = kp.secret_key.toBytes();
    const out = std.heap.c_allocator.alloc(u8, sk_arr.len) catch return null;
    @memcpy(out, &sk_arr);
    return out;
}

pub fn mldsaPrivFromSeed(variant: u8, seed_bytes: []const u8): ([]u8)? {
    if (variant == 44) return mldsaPrivFromSeedImpl(std.crypto.sign.mldsa.MLDSA44, seed_bytes);
    if (variant == 65) return mldsaPrivFromSeedImpl(std.crypto.sign.mldsa.MLDSA65, seed_bytes);
    if (variant == 87) return mldsaPrivFromSeedImpl(std.crypto.sign.mldsa.MLDSA87, seed_bytes);
    return null;
}

pub fn mldsaExtractRawFromSpki(variant: u8, der: []const u8): ([]const u8)? {
    const oid = mldsaOid(variant) orelse return null;
    const pk_len = mldsaPubLen(variant);
    return pqExtractRawFromSpki(oid, pk_len, der);
}

pub fn mldsaExtractRawFromPkcs8(variant: u8, der: []const u8): ([]const u8)? {
    const oid = mldsaOid(variant) orelse return null;
    const sk_len = mldsaPrivLen(variant);
    return pqExtractRawFromPkcs8(oid, 32, sk_len, der);
}

// ============================================================================
// ML-KEM-512 / ML-KEM-768 / ML-KEM-1024 (Zig std.crypto.kem.ml_kem)
// ============================================================================

pub fn mlkemVariantFromName(name: []const u8): u8 {
    if (std.ascii.eqlIgnoreCase(name, "ML-KEM-512")) return 1;
    if (std.ascii.eqlIgnoreCase(name, "ML-KEM-768")) return 2;
    if (std.ascii.eqlIgnoreCase(name, "ML-KEM-1024")) return 3;
    return 0;
}

pub fn mlkemPubLen(variant: u8): usize {
    if (variant == 1) return std.crypto.kem.ml_kem.MLKem512.PublicKey.encoded_length;
    if (variant == 2) return std.crypto.kem.ml_kem.MLKem768.PublicKey.encoded_length;
    if (variant == 3) return std.crypto.kem.ml_kem.MLKem1024.PublicKey.encoded_length;
    return 0;
}

pub fn mlkemPrivLen(variant: u8): usize {
    if (variant == 1) return std.crypto.kem.ml_kem.MLKem512.SecretKey.encoded_length;
    if (variant == 2) return std.crypto.kem.ml_kem.MLKem768.SecretKey.encoded_length;
    if (variant == 3) return std.crypto.kem.ml_kem.MLKem1024.SecretKey.encoded_length;
    return 0;
}

fn mlkemOid(variant: u8): ([9]u8)? {
    if (variant == 1) { const o: [9]u8 = [0x60, 0x86, 0x48, 0x01, 0x65, 0x03, 0x04, 0x04, 0x01]; return o; }
    if (variant == 2) { const o: [9]u8 = [0x60, 0x86, 0x48, 0x01, 0x65, 0x03, 0x04, 0x04, 0x02]; return o; }
    if (variant == 3) { const o: [9]u8 = [0x60, 0x86, 0x48, 0x01, 0x65, 0x03, 0x04, 0x04, 0x03]; return o; }
    return null;
}

fn mlkemGenerateImpl(comptime M: type): MlDsaKeyPairBytes? {
    let seed: [64]u8 = [0; 64];
    fillRandom(&seed);
    const kp = M.KeyPair.generateDeterministic(seed) catch return null;
    const pk_arr = kp.public_key.toBytes();
    const sk_arr = kp.secret_key.toBytes();
    const alloc = std.heap.c_allocator;
    const pub_buf = alloc.alloc(u8, pk_arr.len) catch return null;
    const priv_buf = alloc.alloc(u8, sk_arr.len) catch {
        alloc.free(pub_buf);
        return null;
    };
    @memcpy(pub_buf, &pk_arr);
    @memcpy(priv_buf, &sk_arr);
    return MlDsaKeyPairBytes{ pub_bytes: pub_buf, priv_bytes: priv_buf };
}

pub fn mlkemGenerate(variant: u8): MlDsaKeyPairBytes? {
    if (variant == 1) return mlkemGenerateImpl(std.crypto.kem.ml_kem.MLKem512);
    if (variant == 2) return mlkemGenerateImpl(std.crypto.kem.ml_kem.MLKem768);
    if (variant == 3) return mlkemGenerateImpl(std.crypto.kem.ml_kem.MLKem1024);
    return null;
}

fn mlkemPubFromPrivImpl(comptime M: type, key_bytes: []const u8): ([]u8)? {
    if (key_bytes.len == 64) {
        let seed: [64]u8 = [0; 64];
        @memcpy(&seed, key_bytes);
        const kp = M.KeyPair.generateDeterministic(seed) catch return null;
        const pk_arr = kp.public_key.toBytes();
        const out = std.heap.c_allocator.alloc(u8, pk_arr.len) catch return null;
        @memcpy(out, &pk_arr);
        return out;
    } else if (key_bytes.len == M.SecretKey.encoded_length) {
        let sk_arr: [M.SecretKey.encoded_length]u8 = [0; M.SecretKey.encoded_length];
        @memcpy(&sk_arr, key_bytes);
        const sk = M.SecretKey.fromBytes(&sk_arr) catch return null;
        const pk_wrap = M.PublicKey{ pk: sk.pk, hpk: sk.hpk };
        const pk_arr = pk_wrap.toBytes();
        const out = std.heap.c_allocator.alloc(u8, pk_arr.len) catch return null;
        @memcpy(out, &pk_arr);
        return out;
    }
    return null;
}

pub fn mlkemPubFromPriv(variant: u8, key_bytes: []const u8): ([]u8)? {
    if (variant == 1) return mlkemPubFromPrivImpl(std.crypto.kem.ml_kem.MLKem512, key_bytes);
    if (variant == 2) return mlkemPubFromPrivImpl(std.crypto.kem.ml_kem.MLKem768, key_bytes);
    if (variant == 3) return mlkemPubFromPrivImpl(std.crypto.kem.ml_kem.MLKem1024, key_bytes);
    return null;
}

fn mlkemPrivFromSeedImpl(comptime M: type, seed_bytes: []const u8): ([]u8)? {
    if (seed_bytes.len != 64) return null;
    let seed: [64]u8 = [0; 64];
    @memcpy(&seed, seed_bytes);
    const kp = M.KeyPair.generateDeterministic(seed) catch return null;
    const sk_arr = kp.secret_key.toBytes();
    const out = std.heap.c_allocator.alloc(u8, sk_arr.len) catch return null;
    @memcpy(out, &sk_arr);
    return out;
}

pub fn mlkemPrivFromSeed(variant: u8, seed_bytes: []const u8): ([]u8)? {
    if (variant == 1) return mlkemPrivFromSeedImpl(std.crypto.kem.ml_kem.MLKem512, seed_bytes);
    if (variant == 2) return mlkemPrivFromSeedImpl(std.crypto.kem.ml_kem.MLKem768, seed_bytes);
    if (variant == 3) return mlkemPrivFromSeedImpl(std.crypto.kem.ml_kem.MLKem1024, seed_bytes);
    return null;
}

fn mlkemCheckPubImpl(comptime M: type, pk_bytes: []const u8): bool {
    if (pk_bytes.len != M.PublicKey.encoded_length) return false;
    let pk_arr: [M.PublicKey.encoded_length]u8 = [0; M.PublicKey.encoded_length];
    @memcpy(&pk_arr, pk_bytes);
    * = M.PublicKey.fromBytes(&pk_arr) catch return false;
    return true;
}

pub fn mlkemValidatePub(variant: u8, pk_bytes: []const u8): bool {
    if (variant == 1) return mlkemCheckPubImpl(std.crypto.kem.ml_kem.MLKem512, pk_bytes);
    if (variant == 2) return mlkemCheckPubImpl(std.crypto.kem.ml_kem.MLKem768, pk_bytes);
    if (variant == 3) return mlkemCheckPubImpl(std.crypto.kem.ml_kem.MLKem1024, pk_bytes);
    return false;
}

pub fn mlkemPublicToSpki(variant: u8, pk: []const u8): ([]u8)? {
    const oid = mlkemOid(variant) orelse return null;
    if (pk.len != mlkemPubLen(variant)) return null;
    return pqSpkiEncode(oid, pk);
}

pub fn mlkemPrivateToPkcs8(variant: u8, sk_or_seed: []const u8): ([]u8)? {
    const oid = mlkemOid(variant) orelse return null;
    const sk_len = mlkemPrivLen(variant);
    return pqPkcs8Encode(oid, sk_or_seed, 64, sk_len);
}

pub fn mlkemExtractRawFromSpki(variant: u8, der: []const u8): ([]const u8)? {
    const oid = mlkemOid(variant) orelse return null;
    const pk_len = mlkemPubLen(variant);
    return pqExtractRawFromSpki(oid, pk_len, der);
}

pub fn mlkemExtractRawFromPkcs8(variant: u8, der: []const u8): ([]const u8)? {
    const oid = mlkemOid(variant) orelse return null;
    const sk_len = mlkemPrivLen(variant);
    return pqExtractRawFromPkcs8(oid, 64, sk_len, der);
}

pub struct MlKemEncapResult {
    shared_secret: []u8;
    ciphertext: []u8;
}

fn mlkemEncapImpl(comptime M: type, pk_bytes: []const u8): MlKemEncapResult? {
    if (pk_bytes.len != M.PublicKey.encoded_length) return null;
    let pk_arr: [M.PublicKey.encoded_length]u8 = [0; M.PublicKey.encoded_length];
    @memcpy(&pk_arr, pk_bytes);
    const pk = M.PublicKey.fromBytes(&pk_arr) catch return null;
    let seed: [M.encaps_seed_length]u8 = [0; M.encaps_seed_length];
    fillRandom(&seed);
    const enc = pk.encapsDeterministic(&seed);
    const alloc = std.heap.c_allocator;
    const ss_buf = alloc.alloc(u8, enc.shared_secret.len) catch return null;
    const ct_buf = alloc.alloc(u8, enc.ciphertext.len) catch {
        alloc.free(ss_buf);
        return null;
    };
    @memcpy(ss_buf, &enc.shared_secret);
    @memcpy(ct_buf, &enc.ciphertext);
    return MlKemEncapResult{ shared_secret: ss_buf, ciphertext: ct_buf };
}

pub fn mlkemEncapsulate(variant: u8, pk_bytes: []const u8): MlKemEncapResult? {
    if (variant == 1) return mlkemEncapImpl(std.crypto.kem.ml_kem.MLKem512, pk_bytes);
    if (variant == 2) return mlkemEncapImpl(std.crypto.kem.ml_kem.MLKem768, pk_bytes);
    if (variant == 3) return mlkemEncapImpl(std.crypto.kem.ml_kem.MLKem1024, pk_bytes);
    return null;
}

fn mlkemDecapImpl(comptime M: type, key_bytes: []const u8, ct_bytes: []const u8): ([]u8)? {
    if (ct_bytes.len != M.ciphertext_length) return null;
    let ct_arr: [M.ciphertext_length]u8 = [0; M.ciphertext_length];
    @memcpy(&ct_arr, ct_bytes);
    let sk: M.SecretKey = undefined;
    if (key_bytes.len == 64) {
        let seed: [64]u8 = [0; 64];
        @memcpy(&seed, key_bytes);
        const kp = M.KeyPair.generateDeterministic(seed) catch return null;
        sk = kp.secret_key;
    } else if (key_bytes.len == M.SecretKey.encoded_length) {
        let sk_arr: [M.SecretKey.encoded_length]u8 = [0; M.SecretKey.encoded_length];
        @memcpy(&sk_arr, key_bytes);
        sk = M.SecretKey.fromBytes(&sk_arr) catch return null;
    } else {
        return null;
    }
    const ss = sk.decaps(&ct_arr) catch return null;
    const alloc = std.heap.c_allocator;
    const out = alloc.alloc(u8, ss.len) catch return null;
    @memcpy(out, &ss);
    return out;
}

pub fn mlkemDecapsulate(variant: u8, key_bytes: []const u8, ct_bytes: []const u8): ([]u8)? {
    if (variant == 1) return mlkemDecapImpl(std.crypto.kem.ml_kem.MLKem512, key_bytes, ct_bytes);
    if (variant == 2) return mlkemDecapImpl(std.crypto.kem.ml_kem.MLKem768, key_bytes, ct_bytes);
    if (variant == 3) return mlkemDecapImpl(std.crypto.kem.ml_kem.MLKem1024, key_bytes, ct_bytes);
    return null;
}

// ============================================================================
// KMAC128 / KMAC256 (Zig std.crypto.hash.sha3)
// ============================================================================

pub fn kmacSign(is_256: bool, key: []const u8, data: []const u8, custom: []const u8, out_len: usize): ([]u8)? {
    if (out_len == 0) {
        let empty: [0]u8 = [];
        return empty[0..0];
    }
    const out = std.heap.c_allocator.alloc(u8, out_len) catch return null;
    if (is_256) {
        std.crypto.hash.sha3.KMac256.createWithOptions(out, data, key, .{ context: custom });
    } else {
        std.crypto.hash.sha3.KMac128.createWithOptions(out, data, key, .{ context: custom });
    }
    return out;
}

pub fn kmacVerify(is_256: bool, key: []const u8, data: []const u8, custom: []const u8, sig: []const u8, expected_len: usize): bool {
    if (sig.len != expected_len) return false;
    if (expected_len == 0) return true;
    const expected = kmacSign(is_256, key, data, custom, expected_len) orelse return false;
    defer std.heap.c_allocator.free(expected);
    return std.mem.eql(u8, sig, expected);
}


pub fn aes192EncryptBlock(key24: []const u8, blk_in: *const [16]u8, blk_out: *[16]u8) {
    if (key24.len != 24) return;
    const api = getApi() orelse return;
    const ctx = api.cipher_ctx_new() orelse return;
    defer api.cipher_ctx_free(ctx);
    const cipher = api.aes_192_ecb() orelse return;
    if (api.encrypt_init_ex(ctx, cipher, null, unsafe { key24.ptr }, null) != 1) return;
    * = api.cipher_ctx_set_padding(ctx, 0);
    let out_len: c_int = 0;
    * = api.encrypt_update(ctx, unsafe { @ptrCast(blk_out) }, &out_len, unsafe { @ptrCast(blk_in) }, 16);
}

pub fn aes192DecryptBlock(key24: []const u8, blk_in: *const [16]u8, blk_out: *[16]u8) {
    if (key24.len != 24) return;
    const api = getApi() orelse return;
    const ctx = api.cipher_ctx_new() orelse return;
    defer api.cipher_ctx_free(ctx);
    const cipher = api.aes_192_ecb() orelse return;
    if (api.decrypt_init_ex(ctx, cipher, null, unsafe { key24.ptr }, null) != 1) return;
    * = api.cipher_ctx_set_padding(ctx, 0);
    let out_len: c_int = 0;
    * = api.decrypt_update(ctx, unsafe { @ptrCast(blk_out) }, &out_len, unsafe { @ptrCast(blk_in) }, 16);
}

const EVP_CTRL_AEAD_SET_IVLEN: c_int = 0x9;
const EVP_CTRL_AEAD_GET_TAG: c_int = 0x10;
const EVP_CTRL_AEAD_SET_TAG: c_int = 0x11;

pub fn opensslAesOcbCrypt(
    is_encrypt: bool,
    key: []const u8,
    iv: []const u8,
    aad: []const u8,
    data: []const u8,
    tag_bytes: usize,
): ([]u8)? {
    if (iv.len < 1 || iv.len > 15) return null;
    if (tag_bytes != 8 && tag_bytes != 12 && tag_bytes != 16) return null;
    const api = getApi() orelse return null;
    let cipher: *!? = null;
    if (key.len == 16) {
        cipher = api.aes_128_ocb();
    } else if (key.len == 24) {
        cipher = api.aes_192_ocb();
    } else if (key.len == 32) {
        cipher = api.aes_256_ocb();
    } else {
        return null;
    }
    if (cipher == null) return null;

    const ctx = api.cipher_ctx_new() orelse return null;
    defer api.cipher_ctx_free(ctx);

    if (is_encrypt) {
        const out = std.heap.c_allocator.alloc(u8, data.len + tag_bytes) catch return null;
        if (api.encrypt_init_ex(ctx, cipher, null, null, null) != 1) {
            std.heap.c_allocator.free(out);
            return null;
        }
        if (api.cipher_ctx_ctrl(ctx, EVP_CTRL_AEAD_SET_IVLEN, @as(c_int, @intCast(iv.len)), null) != 1) {
            std.heap.c_allocator.free(out);
            return null;
        }
        if (api.cipher_ctx_ctrl(ctx, EVP_CTRL_AEAD_SET_TAG, @as(c_int, @intCast(tag_bytes)), null) != 1) {
            std.heap.c_allocator.free(out);
            return null;
        }
        if (api.encrypt_init_ex(ctx, null, null, unsafe { key.ptr }, unsafe { iv.ptr }) != 1) {
            std.heap.c_allocator.free(out);
            return null;
        }
        if (aad.len > 0) {
            let aad_out: c_int = 0;
            if (api.encrypt_update(ctx, null, &aad_out, unsafe { aad.ptr }, @as(c_int, @intCast(aad.len))) != 1) {
                std.heap.c_allocator.free(out);
                return null;
            }
        }
        let total_out: usize = 0;
        if (data.len > 0) {
            let upd_len: c_int = 0;
            if (api.encrypt_update(ctx, unsafe { out.ptr }, &upd_len, unsafe { data.ptr }, @as(c_int, @intCast(data.len))) != 1) {
                std.heap.c_allocator.free(out);
                return null;
            }
            total_out += @as(usize, @intCast(upd_len));
        }
        let fin_len: c_int = 0;
        if (api.encrypt_final_ex(ctx, unsafe { out.ptr + total_out }, &fin_len) != 1) {
            std.heap.c_allocator.free(out);
            return null;
        }
        total_out += @as(usize, @intCast(fin_len));
        if (total_out != data.len) {
            std.heap.c_allocator.free(out);
            return null;
        }
        if (api.cipher_ctx_ctrl(ctx, EVP_CTRL_AEAD_GET_TAG, @as(c_int, @intCast(tag_bytes)), unsafe { @ptrCast(out.ptr + data.len) }) != 1) {
            std.heap.c_allocator.free(out);
            return null;
        }
        return out;
    } else {
        if (data.len < tag_bytes) return null;
        const ct_len = data.len - tag_bytes;
        const ct = data[0..ct_len];
        const in_tag = data[ct_len..data.len];
        const out = std.heap.c_allocator.alloc(u8, ct_len) catch return null;
        if (api.decrypt_init_ex(ctx, cipher, null, null, null) != 1) {
            std.heap.c_allocator.free(out);
            return null;
        }
        if (api.cipher_ctx_ctrl(ctx, EVP_CTRL_AEAD_SET_IVLEN, @as(c_int, @intCast(iv.len)), null) != 1) {
            std.heap.c_allocator.free(out);
            return null;
        }
        if (api.cipher_ctx_ctrl(ctx, EVP_CTRL_AEAD_SET_TAG, @as(c_int, @intCast(tag_bytes)), null) != 1) {
            std.heap.c_allocator.free(out);
            return null;
        }
        if (api.decrypt_init_ex(ctx, null, null, unsafe { key.ptr }, unsafe { iv.ptr }) != 1) {
            std.heap.c_allocator.free(out);
            return null;
        }
        if (aad.len > 0) {
            let aad_out: c_int = 0;
            if (api.decrypt_update(ctx, null, &aad_out, unsafe { aad.ptr }, @as(c_int, @intCast(aad.len))) != 1) {
                std.heap.c_allocator.free(out);
                return null;
            }
        }
        let total_out: usize = 0;
        if (ct_len > 0) {
            let upd_len: c_int = 0;
            if (api.decrypt_update(ctx, unsafe { out.ptr }, &upd_len, unsafe { ct.ptr }, @as(c_int, @intCast(ct_len))) != 1) {
                std.heap.c_allocator.free(out);
                return null;
            }
            total_out += @as(usize, @intCast(upd_len));
        }
        if (api.cipher_ctx_ctrl(ctx, EVP_CTRL_AEAD_SET_TAG, @as(c_int, @intCast(tag_bytes)), unsafe { @ptrCast(@constCast(in_tag.ptr)) }) != 1) {
            std.heap.c_allocator.free(out);
            return null;
        }
        let fin_len: c_int = 0;
        if (api.decrypt_final_ex(ctx, unsafe { out.ptr + total_out }, &fin_len) != 1) {
            std.heap.c_allocator.free(out);
            return null;
        }
        total_out += @as(usize, @intCast(fin_len));
        if (total_out != ct_len) {
            std.heap.c_allocator.free(out);
            return null;
        }
        return out;
    }
}

pub fn opensslPbkdf2Hmac(
    hash_name: []const u8,
    pass: []const u8,
    salt: []const u8,
    iters: u64,
    out: []u8,
): bool {
    if (out.len == 0) return true;
    const api = getApi() orelse return false;
    const md = getMdPtr(api, hash_name) orelse return false;
    const max_c_int = @as(u64, @intCast(std.math.maxInt(c_int)));
    if (iters == 0 || iters > max_c_int) return false;
    if (pass.len > @as(usize, @intCast(std.math.maxInt(c_int))) ||
        salt.len > @as(usize, @intCast(std.math.maxInt(c_int))) ||
        out.len > @as(usize, @intCast(std.math.maxInt(c_int))))
    {
        return false;
    }
    const pass_ptr: [*]const u8!? = if (pass.len > 0) unsafe { pass.ptr } else null;
    const salt_ptr: [*]const u8!? = if (salt.len > 0) unsafe { salt.ptr } else null;
    const rc = api.pkcs5_pbkdf2_hmac(
        pass_ptr,
        @as(c_int, @intCast(pass.len)),
        salt_ptr,
        @as(c_int, @intCast(salt.len)),
        @as(c_int, @intCast(iters)),
        md,
        @as(c_int, @intCast(out.len)),
        unsafe { out.ptr },
    );
    return rc == 1;
}

pub fn opensslArgon2Derive(
    variant_id: u8,
    pass: []const u8,
    salt: []const u8,
    lanes: u32,
    memcost: u32,
    iters: u32,
    secret: []const u8,
    ad: []const u8,
    has_secret: bool,
    has_ad: bool,
    version: u32,
    out: []u8,
): bool {
    if (out.len == 0) return true;
    const api = getApi() orelse return false;
    let kdf_opt: *!? = null;
    if (variant_id == 0) {
        kdf_opt = api.evp_kdf_fetch(null, "ARGON2D", null);
    } else if (variant_id == 1) {
        kdf_opt = api.evp_kdf_fetch(null, "ARGON2I", null);
    } else {
        kdf_opt = api.evp_kdf_fetch(null, "ARGON2ID", null);
    }
    const kdf = kdf_opt orelse return false;
    defer api.evp_kdf_free(kdf);
    const kctx = api.evp_kdf_ctx_new(kdf) orelse return false;
    defer api.evp_kdf_ctx_free(kctx);

    let dummy_byte: u8 = 0;
    let threads_val: u32 = 1;
    let lanes_val: u32 = lanes;
    let memcost_val: u32 = memcost;
    let iters_val: u32 = iters;
    let ver_val: u32 = version;

    const OSSL_PARAM_UINT: c_uint = 2;
    const OSSL_PARAM_OCTET: c_uint = 5;

    let params: [10]OsslParam = [
        OsslParam { key: null, data_type: 0, data: null, data_size: 0, return_size: 0 },
        OsslParam { key: null, data_type: 0, data: null, data_size: 0, return_size: 0 },
        OsslParam { key: null, data_type: 0, data: null, data_size: 0, return_size: 0 },
        OsslParam { key: null, data_type: 0, data: null, data_size: 0, return_size: 0 },
        OsslParam { key: null, data_type: 0, data: null, data_size: 0, return_size: 0 },
        OsslParam { key: null, data_type: 0, data: null, data_size: 0, return_size: 0 },
        OsslParam { key: null, data_type: 0, data: null, data_size: 0, return_size: 0 },
        OsslParam { key: null, data_type: 0, data: null, data_size: 0, return_size: 0 },
        OsslParam { key: null, data_type: 0, data: null, data_size: 0, return_size: 0 },
        OsslParam { key: null, data_type: 0, data: null, data_size: 0, return_size: 0 },
    ];

    let idx: usize = 0;
    params[idx] = OsslParam {
        key: "pass",
        data_type: OSSL_PARAM_OCTET,
        data: if (pass.len > 0) unsafe { @ptrCast(@constCast(pass.ptr)) } else unsafe { @ptrCast(&dummy_byte) },
        data_size: pass.len,
        return_size: 0,
    };
    idx += 1;
    params[idx] = OsslParam {
        key: "salt",
        data_type: OSSL_PARAM_OCTET,
        data: if (salt.len > 0) unsafe { @ptrCast(@constCast(salt.ptr)) } else unsafe { @ptrCast(&dummy_byte) },
        data_size: salt.len,
        return_size: 0,
    };
    idx += 1;
    params[idx] = OsslParam {
        key: "threads",
        data_type: OSSL_PARAM_UINT,
        data: unsafe { @ptrCast(&threads_val) },
        data_size: 4,
        return_size: 0,
    };
    idx += 1;
    params[idx] = OsslParam {
        key: "lanes",
        data_type: OSSL_PARAM_UINT,
        data: unsafe { @ptrCast(&lanes_val) },
        data_size: 4,
        return_size: 0,
    };
    idx += 1;
    params[idx] = OsslParam {
        key: "memcost",
        data_type: OSSL_PARAM_UINT,
        data: unsafe { @ptrCast(&memcost_val) },
        data_size: 4,
        return_size: 0,
    };
    idx += 1;
    params[idx] = OsslParam {
        key: "iter",
        data_type: OSSL_PARAM_UINT,
        data: unsafe { @ptrCast(&iters_val) },
        data_size: 4,
        return_size: 0,
    };
    idx += 1;
    params[idx] = OsslParam {
        key: "version",
        data_type: OSSL_PARAM_UINT,
        data: unsafe { @ptrCast(&ver_val) },
        data_size: 4,
        return_size: 0,
    };
    idx += 1;
    if (has_secret) {
        params[idx] = OsslParam {
            key: "secret",
            data_type: OSSL_PARAM_OCTET,
            data: if (secret.len > 0) unsafe { @ptrCast(@constCast(secret.ptr)) } else unsafe { @ptrCast(&dummy_byte) },
            data_size: secret.len,
            return_size: 0,
        };
        idx += 1;
    }
    if (has_ad) {
        params[idx] = OsslParam {
            key: "ad",
            data_type: OSSL_PARAM_OCTET,
            data: if (ad.len > 0) unsafe { @ptrCast(@constCast(ad.ptr)) } else unsafe { @ptrCast(&dummy_byte) },
            data_size: ad.len,
            return_size: 0,
        };
        idx += 1;
    }

    const rc = api.evp_kdf_derive(kctx, unsafe { out.ptr }, out.len, unsafe { @ptrCast(&params[0]) });
    return rc == 1;
}
