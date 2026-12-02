// Migrated from vendor/kitesurf/packages/engine/src/cdp/scene-host.ts
// Validates scene-host metadata and serves range-checked WebAssembly chunks over CDP.

pub const CHUNK_BYTES: usize = 4 * 1024 * 1024;
pub const MANIFEST_BYTES: usize = 16 * 1024;
pub const HOST_BYTES: usize = 32 * 1024 * 1024;

pub const SCENE_HOST_WASM_BYTES: [8]u8 = [
    0x00, 0x61, 0x73, 0x6d, 0x01, 0x00, 0x00, 0x00,
];

pub struct SceneHostManifest {
    abi: u32 = 1,
    wire_version: u32 = 1,
    wasm_name: []const u8 = "scene_host.wasm",
    sha256: []const u8 = "",
    total_bytes: usize = SCENE_HOST_WASM_BYTES.len,
    retained_frames: bool = true,
}

pub fn getDeployedManifest(out_sha_buf: *[64]u8): SceneHostManifest {
    let digest: [32]u8 = undefined;
    std.crypto.hash.sha2.Sha256.hash(&SCENE_HOST_WASM_BYTES, &digest, .{});
    const hex_chars = "0123456789abcdef";
    let i: usize = 0;
    while (i < 32) : (i += 1) {
        out_sha_buf[i * 2] = hex_chars[(digest[i] >> 4) & 0x0f];
        out_sha_buf[i * 2 + 1] = hex_chars[digest[i] & 0x0f];
    }
    return SceneHostManifest{
        sha256: out_sha_buf[0..64],
        total_bytes: SCENE_HOST_WASM_BYTES.len,
        retained_frames: true,
    };
}

pub fn isValidSha256Hex(s: []const u8): bool {
    if (s.len != 64) return false;
    for (c of s) {
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
    }
    return true;
}

pub fn handleReadSceneHost(alloc: std.mem.Allocator, params_json: []const u8, out_buf: []u8): []const u8 {
    const parsed = std.json.parseFromSlice(std.json.Value, alloc, params_json, .{}) catch {
        return "__ERR__:-32602:invalid scene-host chunk parameters";
    };
    defer parsed.deinit();
    if (parsed.value != .object) {
        return "__ERR__:-32602:invalid scene-host chunk parameters";
    }
    const obj = parsed.value.object;
    let it = obj.iterator();
    while (entry := it.next()) {
        const k = entry.key_ptr.*;
        if (!std.mem.eql(u8, k, "sha256") &&
            !std.mem.eql(u8, k, "offset") &&
            !std.mem.eql(u8, k, "length"))
        {
            return "__ERR__:-32602:invalid scene-host chunk parameters";
        }
    }

    const sha_v = obj.get("sha256") orelse return "__ERR__:-32602:invalid scene-host chunk parameters";
    const off_v = obj.get("offset") orelse return "__ERR__:-32602:invalid scene-host chunk parameters";
    const len_v = obj.get("length") orelse return "__ERR__:-32602:invalid scene-host chunk parameters";

    if (sha_v != .string || off_v != .integer || len_v != .integer) {
        return "__ERR__:-32602:invalid scene-host chunk parameters";
    }
    if (!isValidSha256Hex(sha_v.string)) {
        return "__ERR__:-32602:invalid scene-host chunk parameters";
    }
    if (off_v.integer < 0 || off_v.integer > @as(i64, @intCast(HOST_BYTES))) {
        return "__ERR__:-32602:invalid scene-host chunk parameters";
    }
    if (len_v.integer < 1 || len_v.integer > @as(i64, @intCast(CHUNK_BYTES))) {
        return "__ERR__:-32602:invalid scene-host chunk parameters";
    }

    let sha_buf: [64]u8 = undefined;
    const manifest = getDeployedManifest(&sha_buf);
    if (!std.mem.eql(u8, sha_v.string, manifest.sha256)) {
        return "__ERR__:-32602:scene-host hash changed; request a new manifest";
    }
    const offset = @as(usize, @intCast(off_v.integer));
    const length = @as(usize, @intCast(len_v.integer));
    if (offset >= manifest.total_bytes) {
        return "__ERR__:-32602:scene-host offset is outside the artifact";
    }
    if (offset > 0) {
        return "__ERR__:-32602:scene-host asset ignored the range request";
    }

    const count = @min(length, SCENE_HOST_WASM_BYTES.len);
    const enc_len = std.base64.standard.Encoder.calcSize(count);
    let b64_buf: [64]u8 = [0; 64];
    if (enc_len > b64_buf.len) {
        return "__ERR__:-32000:scene-host chunk buffer overflow";
    }
    const b64_slice = std.base64.standard.Encoder.encode(b64_buf[0..enc_len], SCENE_HOST_WASM_BYTES[0..count]);
    const res_len = formatChunkResponse(manifest.sha256, 0, manifest.total_bytes, b64_slice, out_buf).len;
    if (res_len == 0) {
        return "__ERR__:-32000:scene-host response overflow";
    }
    return out_buf[0..res_len];
}

pub fn validateRange(offset: usize, length: usize, total_bytes: usize): bool {
    if (offset >= total_bytes) return false;
    if (length == 0 || length > CHUNK_BYTES) return false;
    return true;
}

pub fn formatManifestJson(m: SceneHostManifest, out_buf: []u8): []const u8 {
    let prefix = "{\"abi\":1,\"wireVersion\":1,\"wasm\":\"scene_host.wasm\",\"sha256\":\"";
    let mid = "\",\"bytes\":";
    let suffix = ",\"retainedFrames\":true}";

    let pos: usize = 0;
    if (pos + prefix.len > out_buf.len) return "";
    @memcpy(out_buf[pos .. pos + prefix.len], prefix);
    pos += prefix.len;

    if (pos + m.sha256.len > out_buf.len) return "";
    @memcpy(out_buf[pos .. pos + m.sha256.len], m.sha256);
    pos += m.sha256.len;

    if (pos + mid.len > out_buf.len) return "";
    @memcpy(out_buf[pos .. pos + mid.len], mid);
    pos += mid.len;

    let b_buf: [20]u8 = [0; 20];
    let b_str = formatUsize(&b_buf, m.total_bytes);
    if (pos + b_str.len > out_buf.len) return "";
    @memcpy(out_buf[pos .. pos + b_str.len], b_str);
    pos += b_str.len;

    if (pos + suffix.len > out_buf.len) return "";
    @memcpy(out_buf[pos .. pos + suffix.len], suffix);
    pos += suffix.len;

    return out_buf[0..pos];
}

pub fn formatChunkResponse(
    sha256: []const u8,
    offset: usize,
    total_bytes: usize,
    data_b64: []const u8,
    out_buf: []u8,
): []const u8 {
    let p1 = "{\"sha256\":\"";
    let p2 = "\",\"offset\":";
    let p3 = ",\"totalBytes\":";
    let p4 = ",\"dataB64\":\"";
    let p5 = "\"}";

    let pos: usize = 0;
    if (pos + p1.len > out_buf.len) return "";
    @memcpy(out_buf[pos .. pos + p1.len], p1);
    pos += p1.len;

    if (pos + sha256.len > out_buf.len) return "";
    @memcpy(out_buf[pos .. pos + sha256.len], sha256);
    pos += sha256.len;

    if (pos + p2.len > out_buf.len) return "";
    @memcpy(out_buf[pos .. pos + p2.len], p2);
    pos += p2.len;

    let off_buf: [20]u8 = [0; 20];
    let off_str = formatUsize(&off_buf, offset);
    if (pos + off_str.len > out_buf.len) return "";
    @memcpy(out_buf[pos .. pos + off_str.len], off_str);
    pos += off_str.len;

    if (pos + p3.len > out_buf.len) return "";
    @memcpy(out_buf[pos .. pos + p3.len], p3);
    pos += p3.len;

    let tot_buf: [20]u8 = [0; 20];
    let tot_str = formatUsize(&tot_buf, total_bytes);
    if (pos + tot_str.len > out_buf.len) return "";
    @memcpy(out_buf[pos .. pos + tot_str.len], tot_str);
    pos += tot_str.len;

    if (pos + p4.len > out_buf.len) return "";
    @memcpy(out_buf[pos .. pos + p4.len], p4);
    pos += p4.len;

    if (pos + data_b64.len > out_buf.len) return "";
    @memcpy(out_buf[pos .. pos + data_b64.len], data_b64);
    pos += data_b64.len;

    if (pos + p5.len > out_buf.len) return "";
    @memcpy(out_buf[pos .. pos + p5.len], p5);
    pos += p5.len;

    return out_buf[0..pos];
}

fn formatUsize(buf: *[20]u8, val: usize): []const u8 {
    if (val == 0) {
        buf[0] = '0';
        return buf[0..1];
    }
    let v = val;
    let temp: [20]u8 = [0; 20];
    let digits: usize = 0;
    while (v > 0) {
        temp[digits] = @as(u8, @intCast(v % 10)) + '0';
        v = v / 10;
        digits += 1;
    }
    let j: usize = 0;
    while (j < digits) : (j += 1) {
        buf[j] = temp[digits - 1 - j];
    }
    return buf[0..digits];
}
