// src/css/webfont_metrics.cp
// Thread-local registry of loaded non-Ahem webfont vertical metrics (ascent/descent/lineGap ratios)
// and OpenType/TrueType raw font bytes parsed via `read-fonts`, queried by CSS cascade, inline layout,
// and the `skrifa` vector glyph rasterizer.

import * as BuildProfile from "../build_profile.cp";
import { ManagedVec, OwnedBytes } from "cap:col";
import * as read_fonts from "read-fonts";

pub struct LoadedWebfontVMetrics {
    family_buf: [64]u8 = [0; 64];
    family_len: usize = 0;
    ascent_ratio: f32 = 0.0;
    descent_ratio: f32 = 0.0;
    line_gap_ratio: f32 = 0.0;
    valid: bool = false;
}

@tls let g_loaded_wf_vmetrics: [32]LoadedWebfontVMetrics = [LoadedWebfontVMetrics{}; 32];
@tls let g_loaded_wf_vmetrics_count: usize = 0;

fn wfvm_asciiLower(c: u8): u8 {
    return if (c >= 'A' && c <= 'Z') (c + 32) else c;
}

fn wfvm_eqlIgnoreCase(a: []const u8, b: []const u8): bool {
    if (a.len != b.len) return false;
    let i: usize = 0;
    while (i < a.len) : (i += 1) {
        if (wfvm_asciiLower(a[i]) != wfvm_asciiLower(b[i])) return false;
    }
    return true;
}

fn wfvm_trimFamilyToken(s: []const u8): []const u8 {
    let start: usize = 0;
    let end: usize = s.len;
    while (start < end) {
        const c = s[start];
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\'' || c == '"') {
            start += 1;
        } else {
            break;
        }
    }
    while (end > start) {
        const c = s[end - 1];
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\'' || c == '"') {
            end -= 1;
        } else {
            break;
        }
    }
    return s[start..end];
}

pub fn registerLoadedWebfontVMetrics(
    family_lower: []const u8,
    ascent_ratio: f32,
    descent_ratio: f32,
    line_gap_ratio: f32,
) {
    if (family_lower.len == 0) return;
    const copy_len = if (family_lower.len <= 64) family_lower.len else 64;
    let i: usize = 0;
    while (i < g_loaded_wf_vmetrics_count) : (i += 1) {
        const existing_len = g_loaded_wf_vmetrics[i].family_len;
        if (existing_len == copy_len && wfvm_eqlIgnoreCase(g_loaded_wf_vmetrics[i].family_buf[0..existing_len], family_lower[0..copy_len])) {
            g_loaded_wf_vmetrics[i].ascent_ratio = ascent_ratio;
            g_loaded_wf_vmetrics[i].descent_ratio = descent_ratio;
            g_loaded_wf_vmetrics[i].line_gap_ratio = line_gap_ratio;
            g_loaded_wf_vmetrics[i].valid = true;
            return;
        }
    }
    if (g_loaded_wf_vmetrics_count >= 32) return;
    const slot = g_loaded_wf_vmetrics_count;
    let j: usize = 0;
    while (j < copy_len) : (j += 1) {
        g_loaded_wf_vmetrics[slot].family_buf[j] = wfvm_asciiLower(family_lower[j]);
    }
    g_loaded_wf_vmetrics[slot].family_len = copy_len;
    g_loaded_wf_vmetrics[slot].ascent_ratio = ascent_ratio;
    g_loaded_wf_vmetrics[slot].descent_ratio = descent_ratio;
    g_loaded_wf_vmetrics[slot].line_gap_ratio = line_gap_ratio;
    g_loaded_wf_vmetrics[slot].valid = true;
    g_loaded_wf_vmetrics_count += 1;
}

pub fn lookupLoadedWebfontVMetrics(font_family_list: []const u8): LoadedWebfontVMetrics? {
    if (g_loaded_wf_vmetrics_count == 0 || font_family_list.len == 0) return null;
    let start: usize = 0;
    let i: usize = 0;
    while (i <= font_family_list.len) : (i += 1) {
        if (i < font_family_list.len && font_family_list[i] != ',') continue;
        const tok = wfvm_trimFamilyToken(font_family_list[start..i]);
        start = i + 1;
        if (tok.len == 0) continue;
        let k: usize = 0;
        while (k < g_loaded_wf_vmetrics_count) : (k += 1) {
            const entry = g_loaded_wf_vmetrics[k];
            if (!entry.valid) continue;
            if (wfvm_eqlIgnoreCase(entry.family_buf[0..entry.family_len], tok)) {
                return entry;
            }
        }
    }
    return null;
}

struct LoadedWebfontBytesEntry {
    family_buf: [64]u8 = [0; 64];
    family_len: usize = 0;
    byte_len: usize = 0;
    simple_hash: u64 = 0;
    advance_ratio: f32 = 0.0;
    active: bool = false;
    bytes: OwnedBytes;
}

@tls let g_loaded_wf_bytes: ManagedVec<LoadedWebfontBytesEntry> = ManagedVec<LoadedWebfontBytesEntry>.init(std.heap.c_allocator);

fn wfvm_hashBytes(bytes: []const u8): u64 {
    const fnv_offset: u64 = (@as(u64, 0xcbf29ce4) << 32) | @as(u64, 0x84222325);
    const fnv_prime: u64 = (@as(u64, 0x00000100) << 32) | @as(u64, 0x000001b3);
    let h: u64 = fnv_offset;
    for (b of bytes) {
        h ^= @as(u64, b);
        h *%= fnv_prime;
    }
    return h;
}

fn wfvm_deactivateFamily(family_lower: []const u8) {
    let i: usize = 0;
    while (i < g_loaded_wf_bytes.length()) : (i += 1) {
        let entry = &g_loaded_wf_bytes.items[i];
        if (entry.active && entry.family_len == family_lower.len && wfvm_eqlIgnoreCase(entry.family_buf[0..entry.family_len], family_lower)) {
            entry.active = false;
        }
    }
}

pub fn clearActiveLoadedWebfontFamilies() {
    let i: usize = 0;
    while (i < g_loaded_wf_bytes.length()) : (i += 1) {
        g_loaded_wf_bytes.items[i].active = false;
    }
}

pub fn registerLoadedWebfontBytes(family: []const u8, bytes: []const u8): u32 {
    comptime if (BuildProfile.ENABLE_PAINTER_ADVANCED) {
        const trimmed = wfvm_trimFamilyToken(family);
        if (trimmed.len == 0 || bytes.len == 0) return 0;

        let fam_buf: [64]u8 = [0; 64];
        const copy_len = @min(trimmed.len, 64);
        let fi: usize = 0;
        while (fi < copy_len) : (fi += 1) {
            fam_buf[fi] = wfvm_asciiLower(trimmed[fi]);
        }
        const fam_lower = fam_buf[0..copy_len];
        const h = wfvm_hashBytes(bytes);

        let i: usize = 0;
        while (i < g_loaded_wf_bytes.length()) : (i += 1) {
            const entry = &g_loaded_wf_bytes.items[i];
            if (entry.family_len == copy_len &&
                entry.byte_len == bytes.len &&
                entry.simple_hash == h &&
                wfvm_eqlIgnoreCase(entry.family_buf[0..entry.family_len], fam_lower))
            {
                wfvm_deactivateFamily(fam_lower);
                g_loaded_wf_bytes.items[i].active = true;
                return @as(u32, @intCast(i + 1));
            }
        }

        const font_ref = read_fonts.FontRef.new(bytes) catch return 0;

        let upem: u16 = 0;
        if (head := font_ref.head() catch null) {
            upem = head.unitsPerEm();
        }
        if (upem == 0) {
            upem = font_ref.unitsPerEm();
        }

        let adv_ratio: f32 = 0.0;
        if (upem > 0) {
            let asc_i: i16 = 0;
            let desc_i: i16 = 0;
            let lg_i: i16 = 0;
            let has_vm = false;
            if (hhea := font_ref.hhea() catch null) {
                asc_i = hhea.ascender().toI16();
                desc_i = hhea.descender().toI16();
                lg_i = hhea.lineGap().toI16();
                if (asc_i != 0 || desc_i != 0) has_vm = true;
            }
            if (!has_vm) {
                if (os2 := font_ref.os2() catch null) {
                    asc_i = os2.sTypoAscender();
                    desc_i = os2.sTypoDescender();
                    lg_i = os2.sTypoLineGap();
                    if (asc_i != 0 || desc_i != 0) has_vm = true;
                }
            }
            const upm_f: f32 = @floatFromInt(upem);
            if (has_vm) {
                const asc_f: f32 = @floatFromInt(asc_i);
                const desc_f: f32 = @floatFromInt(desc_i);
                const lg_f: f32 = @floatFromInt(lg_i);
                const asc_r = asc_f / upm_f;
                const desc_r = (if (desc_f < 0.0) (-desc_f) else desc_f) / upm_f;
                const lg_r = lg_f / upm_f;
                registerLoadedWebfontVMetrics(fam_lower, asc_r, desc_r, lg_r);
            }

            if (hmtx := font_ref.hmtx() catch null) {
                let sample_gid = read_fonts.GlyphId.new(0);
                if (cmap := font_ref.cmap() catch null) {
                    if (g := cmap.mapCodepoint('M')) {
                        sample_gid = g;
                    } else if (g := cmap.mapCodepoint('A')) {
                        sample_gid = g;
                    } else if (g := cmap.mapCodepoint('0')) {
                        sample_gid = g;
                    } else if (g := cmap.mapCodepoint(' ')) {
                        sample_gid = g;
                    }
                }
                if (sample_gid.toU32() == 0) {
                    sample_gid = read_fonts.GlyphId.new(1);
                }
                if (adv := hmtx.advance(sample_gid)) {
                    if (adv > 0) {
                        adv_ratio = @as(f32, @floatFromInt(adv)) / upm_f;
                    }
                }
            }
        }

        wfvm_deactivateFamily(fam_lower);
        g_loaded_wf_bytes.push(LoadedWebfontBytesEntry{
            family_buf: fam_buf,
            family_len: copy_len,
            byte_len: bytes.len,
            simple_hash: h,
            advance_ratio: adv_ratio,
            active: true,
            bytes: OwnedBytes.init(std.heap.c_allocator),
        }) catch return 0;
        const slot_idx = g_loaded_wf_bytes.length() - 1;
        g_loaded_wf_bytes.items[slot_idx].bytes.appendSlice(bytes) catch {
            * = g_loaded_wf_bytes.pop();
            return 0;
        };
        return @as(u32, @intCast(slot_idx + 1));
    } else {
        * = family;
        * = bytes;
        return 0;
    }
}

pub fn lookupLoadedWebfontId(family: []const u8): u32 {
    if (g_loaded_wf_bytes.length() == 0 || family.len == 0) return 0;
    let start: usize = 0;
    let i: usize = 0;
    while (i <= family.len) : (i += 1) {
        if (i < family.len && family[i] != ',') continue;
        const tok = wfvm_trimFamilyToken(family[start..i]);
        start = i + 1;
        if (tok.len == 0) continue;
        let k: usize = g_loaded_wf_bytes.length();
        while (k > 0) {
            k -= 1;
            const entry = &g_loaded_wf_bytes.items[k];
            if (!entry.active) continue;
            if (wfvm_eqlIgnoreCase(entry.family_buf[0..entry.family_len], tok)) {
                return @as(u32, @intCast(k + 1));
            }
        }
    }
    return 0;
}

pub fn lookupLoadedWebfontAdvanceRatio(font_id: u32): f32 {
    if (font_id == 0) return 0.0;
    const idx = @as(usize, font_id - 1);
    if (idx >= g_loaded_wf_bytes.length()) return 0.0;
    return g_loaded_wf_bytes.items[idx].advance_ratio;
}

pub fn getLoadedWebfontBytes(font_id: u32): ([]const u8)? {
    if (font_id == 0) return null;
    const idx = @as(usize, font_id - 1);
    if (idx >= g_loaded_wf_bytes.length()) return null;
    const slice = g_loaded_wf_bytes.items[idx].bytes.asSlice();
    if (slice.len == 0) return null;
    return slice;
}
