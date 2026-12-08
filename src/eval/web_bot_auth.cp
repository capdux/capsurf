// Migrated from vendor/kitesurf/packages/engine/src/eval/web-bot-auth.ts
// Creates cached Web Bot Auth signature headers for outbound request authorities.

import { getSystemMilliTimestamp } from "./host_clock.cp";

pub const SIGNATURE_TTL_MS: i64 = 5 * 60 * 1000; // 5 minutes
pub const REFRESH_SKEW_MS: i64 = 30 * 1000;       // 30 seconds
pub const MAX_CACHED_AUTHORITIES: usize = 256;

pub const WBA_HEADER_NAMES: [3][]const u8 = [
    "signature",
    "signature-input",
    "signature-agent",
];

pub struct WbaEnv {
    jwk: []const u8 = "",
    signature_agent: []const u8 = "",
}

pub struct WbaHeaders {
    signature: []const u8 = "",
    signature_input: []const u8 = "",
    signature_agent: []const u8 = "",
}

pub struct WbaCacheEntry {
    authority: [128]u8 = [0; 128],
    authority_len: usize = 0,
    sig_buf: [256]u8 = [0; 256],
    sig_len: usize = 0,
    sig_in_buf: [256]u8 = [0; 256],
    sig_in_len: usize = 0,
    agent_buf: [128]u8 = [0; 128],
    agent_len: usize = 0,
    expires_at: i64 = 0,
    valid: bool = false,

    fn set(*_, authority: []const u8, sig: []const u8, sig_in: []const u8, agent: []const u8, expires_at: i64) {
        let auth_len = if (authority.len > 128) 128 else authority.len;
        @memcpy(_.authority[0..auth_len], authority[0..auth_len]);
        _.authority_len = auth_len;

        let s_len = if (sig.len > 256) 256 else sig.len;
        @memcpy(_.sig_buf[0..s_len], sig[0..s_len]);
        _.sig_len = s_len;

        let in_len = if (sig_in.len > 256) 256 else sig_in.len;
        @memcpy(_.sig_in_buf[0..in_len], sig_in[0..in_len]);
        _.sig_in_len = in_len;

        let a_len = if (agent.len > 128) 128 else agent.len;
        @memcpy(_.agent_buf[0..a_len], agent[0..a_len]);
        _.agent_len = a_len;

        _.expires_at = expires_at;
        _.valid = true;
    }
}

pub struct WbaCache {
    slots: [MAX_CACHED_AUTHORITIES]WbaCacheEntry = [WbaCacheEntry{}; 256],
    count: usize = 0,
    next_evict: usize = 0,

    fn get(*_, authority: []const u8, now_ms: i64): (*WbaCacheEntry)? {
        for (i in 0.._.count) {
            let slot = &_.slots[i];
            if (slot.valid && slot.authority_len == authority.len) {
                if (std.mem.eql(u8, slot.authority[0..slot.authority_len], authority)) {
                    if (slot.expires_at > now_ms) {
                        return slot;
                    }
                }
            }
        }
        return null;
    }

    fn put(*_, authority: []const u8, sig: []const u8, sig_in: []const u8, agent: []const u8, expires_at: i64): *WbaCacheEntry {
        for (i in 0.._.count) {
            let slot = &_.slots[i];
            if (slot.valid && slot.authority_len == authority.len) {
                if (std.mem.eql(u8, slot.authority[0..slot.authority_len], authority)) {
                    slot.set(authority, sig, sig_in, agent, expires_at);
                    return slot;
                }
            }
        }

        let slot_idx: usize = 0;
        if (_.count < MAX_CACHED_AUTHORITIES) {
            slot_idx = _.count;
            _.count += 1;
        } else {
            slot_idx = _.next_evict;
            _.next_evict = (_.next_evict + 1) % MAX_CACHED_AUTHORITIES;
        }

        let target_slot = &_.slots[slot_idx];
        target_slot.set(authority, sig, sig_in, agent, expires_at);
        return target_slot;
    }

    fn clear(*_) {
        _.count = 0;
        _.next_evict = 0;
        for (i in 0..MAX_CACHED_AUTHORITIES) {
            _.slots[i].valid = false;
        }
    }
}

let g_wba_lock: std.atomic.Value(u32) = std.atomic.Value(u32).init(0);

fn wbaLock() {
    while (g_wba_lock.cmpxchgWeak(0, 1, .acquire, .monotonic) != null) {
        std.atomic.spinLoopHint();
    }
}

fn wbaUnlock() {
    g_wba_lock.store(0, .release);
}

let g_wba_jwk_buf: [1024]u8 = [0; 1024];
let g_wba_jwk_len: usize = 0;
let g_wba_agent_buf: [256]u8 = [0; 256];
let g_wba_agent_len: usize = 0;
let g_wba_cache: WbaCache = WbaCache{};

pub fn setGlobalWbaConfig(jwk: []const u8, agent: []const u8) {
    wbaLock();
    defer wbaUnlock();
    const jlen = @min(jwk.len, g_wba_jwk_buf.len);
    if (jlen > 0) @memcpy(g_wba_jwk_buf[0..jlen], jwk[0..jlen]);
    g_wba_jwk_len = jlen;

    const alen = @min(agent.len, g_wba_agent_buf.len);
    if (alen > 0) @memcpy(g_wba_agent_buf[0..alen], agent[0..alen]);
    g_wba_agent_len = alen;

    g_wba_cache.clear();
}

pub fn getGlobalWbaEnv(): WbaEnv {
    let jwk: []const u8 = if (g_wba_jwk_len > 0) g_wba_jwk_buf[0..g_wba_jwk_len] else "";
    let agent: []const u8 = if (g_wba_agent_len > 0) g_wba_agent_buf[0..g_wba_agent_len] else "";
    if (jwk.len == 0) {
        if (ev := std.c.getenv("WEB_BOT_AUTH_JWK")) {
            jwk = std.mem.span(ev);
        }
    }
    if (agent.len == 0) {
        if (ev := std.c.getenv("WEB_BOT_AUTH_SIGNATURE_AGENT")) {
            agent = std.mem.span(ev);
        }
    }
    return WbaEnv{ jwk: jwk, signature_agent: agent };
}

pub fn extractAuthorityFromUrl(url: []const u8): []const u8 {
    let rest = url;
    if (scheme_end := std.mem.indexOf(u8, url, "://")) {
        rest = url[scheme_end + 3 ..];
    } else {
        return "";
    }
    let end_idx = rest.len;
    if (slash := std.mem.indexOfScalar(u8, rest, '/')) {
        if (slash < end_idx) end_idx = slash;
    }
    if (q := std.mem.indexOfScalar(u8, rest, '?')) {
        if (q < end_idx) end_idx = q;
    }
    if (h := std.mem.indexOfScalar(u8, rest, '#')) {
        if (h < end_idx) end_idx = h;
    }
    let auth = rest[0..end_idx];
    if (at := std.mem.lastIndexOfScalar(u8, auth, '@')) {
        auth = auth[at + 1 ..];
    }
    return auth;
}

pub fn formatSignatureAgent(agent: []const u8, out_buf: []u8): []const u8 {
    if (out_buf.len < agent.len + 2) return "";
    out_buf[0] = '"';
    @memcpy(out_buf[1 .. 1 + agent.len], agent);
    out_buf[1 + agent.len] = '"';
    return out_buf[0 .. 2 + agent.len];
}

pub fn formatSignatureInput(created_sec: i64, expires_sec: i64, out_buf: []u8): []const u8 {
    return std.fmt.bufPrint(
        out_buf,
        "sig1=(\"@authority\" \"signature-agent\");created={d};expires={d};keyid=\"kitesurf\";alg=\"ed25519\";tag=\"web-bot-auth\"",
        .{ created_sec, expires_sec },
    ) catch "";
}

fn extractJwkField(jwk_json: []const u8, key: []const u8): ([]const u8)? {
    let pat_buf: [32]u8 = [0; 32];
    const pat = std.fmt.bufPrint(&pat_buf, "\"{s}\"", .{key}) catch return null;
    const kpos = std.mem.indexOf(u8, jwk_json, pat) orelse return null;
    let p = kpos + pat.len;
    while (p < jwk_json.len && (jwk_json[p] == ' ' || jwk_json[p] == '\t' || jwk_json[p] == ':')) : (p += 1) {}
    if (p >= jwk_json.len || jwk_json[p] != '"') return null;
    p += 1;
    const v_start = p;
    while (p < jwk_json.len && jwk_json[p] != '"') : (p += 1) {}
    if (p >= jwk_json.len) return null;
    return jwk_json[v_start..p];
}

pub fn isEd25519PrivateJwk(jwk_json: []const u8): bool {
    const kty = extractJwkField(jwk_json, "kty") orelse return false;
    const crv = extractJwkField(jwk_json, "crv") orelse return false;
    const x = extractJwkField(jwk_json, "x") orelse return false;
    const d = extractJwkField(jwk_json, "d") orelse return false;
    return std.mem.eql(u8, kty, "OKP") && std.mem.eql(u8, crv, "Ed25519") && x.len > 0 && d.len > 0;
}

fn computeJwkThumbprint(x_b64: []const u8, out_buf: *[64]u8): []const u8 {
    let canon_buf: [256]u8 = [0; 256];
    const canon = std.fmt.bufPrint(&canon_buf, "{{\"crv\":\"Ed25519\",\"kty\":\"OKP\",\"x\":\"{s}\"}}", .{x_b64}) catch return "";
    let digest: [32]u8 = undefined;
    std.crypto.hash.sha2.Sha256.hash(canon, &digest, .{});
    return std.base64.url_safe_no_pad.Encoder.encode(out_buf, &digest);
}

pub fn wbaHeadersFor(
    env: WbaEnv,
    authority: []const u8,
    now_ms: i64,
    cache: *WbaCache,
    out: *WbaHeaders,
): bool {
    if (env.jwk.len == 0 || env.signature_agent.len == 0 || authority.len == 0) {
        return false;
    }

    const kty = extractJwkField(env.jwk, "kty") orelse return false;
    const crv = extractJwkField(env.jwk, "crv") orelse return false;
    const x_b64 = extractJwkField(env.jwk, "x") orelse return false;
    const d_b64 = extractJwkField(env.jwk, "d") orelse return false;
    if (!std.mem.eql(u8, kty, "OKP") || !std.mem.eql(u8, crv, "Ed25519") || x_b64.len == 0 || d_b64.len == 0) {
        return false;
    }

    if (*entry := cache.get(authority, now_ms)) {
        out.signature = entry.sig_buf[0..entry.sig_len];
        out.signature_input = entry.sig_in_buf[0..entry.sig_in_len];
        out.signature_agent = entry.agent_buf[0..entry.agent_len];
        return true;
    }

    let seed: [32]u8 = undefined;
    let pub_key: [32]u8 = undefined;
    std.base64.url_safe_no_pad.Decoder.decode(&seed, d_b64) catch return false;
    std.base64.url_safe_no_pad.Decoder.decode(&pub_key, x_b64) catch return false;

    let sk_bytes: [64]u8 = undefined;
    @memcpy(sk_bytes[0..32], &seed);
    @memcpy(sk_bytes[32..64], &pub_key);
    const sk = std.crypto.sign.Ed25519.SecretKey.fromBytes(sk_bytes) catch return false;
    const kp = std.crypto.sign.Ed25519.KeyPair.fromSecretKey(sk) catch return false;

    let keyid_buf: [64]u8 = [0; 64];
    const keyid = computeJwkThumbprint(x_b64, &keyid_buf);
    if (keyid.len == 0) return false;

    let agent_buf: [128]u8 = [0; 128];
    const agent_hdr = formatSignatureAgent(env.signature_agent, &agent_buf);
    if (agent_hdr.len == 0) return false;

    const created_sec = @divTrunc(now_ms, 1000);
    const expires_sec = @divTrunc(now_ms + SIGNATURE_TTL_MS, 1000);

    let sig_params_buf: [256]u8 = [0; 256];
    const sig_params = std.fmt.bufPrint(
        &sig_params_buf,
        "(\"@authority\" \"signature-agent\");created={d};expires={d};keyid=\"{s}\";alg=\"ed25519\";tag=\"web-bot-auth\"",
        .{ created_sec, expires_sec, keyid },
    ) catch return false;

    let sig_in_buf: [256]u8 = [0; 256];
    const sig_in = std.fmt.bufPrint(&sig_in_buf, "sig1={s}", .{sig_params}) catch return false;

    let sig_base_buf: [1024]u8 = [0; 1024];
    const sig_base = std.fmt.bufPrint(
        &sig_base_buf,
        "\"@authority\": {s}\n\"signature-agent\": {s}\n\"@signature-params\": {s}",
        .{ authority, agent_hdr, sig_params },
    ) catch return false;

    const ed_sig = kp.sign(sig_base, null) catch return false;
    const raw_sig = ed_sig.toBytes();
    let b64_buf: [128]u8 = undefined;
    const b64_sig = std.base64.standard.Encoder.encode(&b64_buf, &raw_sig);

    let sig_buf: [256]u8 = [0; 256];
    const sig = std.fmt.bufPrint(&sig_buf, "sig1=:{s}:", .{b64_sig}) catch return false;

    const expires_at = now_ms + SIGNATURE_TTL_MS - REFRESH_SKEW_MS;
    const slot = cache.put(authority, sig, sig_in, agent_hdr, expires_at);

    out.signature = slot.sig_buf[0..slot.sig_len];
    out.signature_input = slot.sig_in_buf[0..slot.sig_in_len];
    out.signature_agent = slot.agent_buf[0..slot.agent_len];
    return true;
}

pub fn wbaHeadersForUrl(url: []const u8, out: *WbaHeaders): bool {
    wbaLock();
    defer wbaUnlock();
    const env = getGlobalWbaEnv();
    if (env.jwk.len == 0 || env.signature_agent.len == 0) return false;
    const auth = extractAuthorityFromUrl(url);
    if (auth.len == 0) return false;
    const now_ms: i64 = @intFromFloat(getSystemMilliTimestamp());
    return wbaHeadersFor(env, auth, now_ms, &g_wba_cache, out);
}

fn appendJsonEscapedStr(src: []const u8, dst: []u8, pos: *usize): bool {
    for (c of src) {
        if (c == '"' || c == '\\') {
            if (pos.* + 2 > dst.len) return false;
            dst[pos.*] = '\\';
            dst[pos.* + 1] = c;
            pos.* += 2;
        } else {
            if (pos.* + 1 > dst.len) return false;
            dst[pos.*] = c;
            pos.* += 1;
        }
    }
    return true;
}

pub fn wbaHeadersJsonForUrl(url: []const u8, out_buf: []u8): []const u8 {
    let hdrs = WbaHeaders{};
    if (!wbaHeadersForUrl(url, &hdrs)) return "";
    let pos: usize = 0;
    const p1 = "{\"signature\":\"";
    if (pos + p1.len > out_buf.len) return "";
    @memcpy(out_buf[pos .. pos + p1.len], p1);
    pos += p1.len;
    if (!appendJsonEscapedStr(hdrs.signature, out_buf, &pos)) return "";
    const p2 = "\",\"signature-input\":\"";
    if (pos + p2.len > out_buf.len) return "";
    @memcpy(out_buf[pos .. pos + p2.len], p2);
    pos += p2.len;
    if (!appendJsonEscapedStr(hdrs.signature_input, out_buf, &pos)) return "";
    const p3 = "\",\"signature-agent\":\"";
    if (pos + p3.len > out_buf.len) return "";
    @memcpy(out_buf[pos .. pos + p3.len], p3);
    pos += p3.len;
    if (!appendJsonEscapedStr(hdrs.signature_agent, out_buf, &pos)) return "";
    const p4 = "\"}";
    if (pos + p4.len > out_buf.len) return "";
    @memcpy(out_buf[pos .. pos + p4.len], p4);
    pos += p4.len;
    return out_buf[0..pos];
}

pub fn resetWbaCaches(cache: *WbaCache) {
    cache.clear();
}
