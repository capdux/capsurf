// src/css/webfont_metrics.cp
// Thread-local registry of loaded non-Ahem webfont vertical metrics (ascent/descent/lineGap ratios)
// populated by `src/js/impl/fonts_impl.cp` and queried by CSS cascade and inline layout.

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
