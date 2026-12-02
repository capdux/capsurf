// src/cdp/permission_store.cp
// BrowserContext permission overrides store for CapSurf

pub const MAX_PERM_ENTRIES: usize = 32;

pub struct PermissionEntry {
    active: bool = false,
    ctx_buf: [64]u8 = [0; 64],
    ctx_len: usize = 0,
    origin_buf: [256]u8 = [0; 256],
    origin_len: usize = 0,
    perm_buf: [64]u8 = [0; 64],
    perm_len: usize = 0,
}

fn normalizePermCtxId(raw: []const u8): []const u8 {
    if (raw.len == 0) return "default";
    return raw;
}

fn normalizePermOrigin(raw: []const u8): []const u8 {
    if (raw.len == 0) return "*";
    if (sep := std.mem.indexOf(u8, raw, "://")) {
        const after_scheme = sep + 3;
        if (slash := std.mem.indexOfScalarPos(u8, raw, after_scheme, '/')) {
            return raw[0..slash];
        }
    }
    return raw;
}

pub struct PermissionStore {
    entries: [MAX_PERM_ENTRIES]PermissionEntry = [PermissionEntry{}; MAX_PERM_ENTRIES],

    fn grant(*_, raw_ctx_id: []const u8, raw_origin: []const u8, perms_json: []const u8) {
        const ctx_id = normalizePermCtxId(raw_ctx_id);
        const origin = normalizePermOrigin(raw_origin);
        let i: usize = 0;
        while (i < perms_json.len) : (i += 1) {
            if (perms_json[i] == '"') {
                const start = i + 1;
                let end = start;
                while (end < perms_json.len && perms_json[end] != '"') : (end += 1) {}
                if (end > start && end < perms_json.len) {
                    const perm = perms_json[start..end];
                    _.addEntry(ctx_id, origin, perm);
                }
                i = end;
            }
        }
    }

    fn addEntry(*_, ctx_id: []const u8, origin: []const u8, perm: []const u8) {
        let free_idx: usize = MAX_PERM_ENTRIES;
        let i: usize = 0;
        while (i < MAX_PERM_ENTRIES) : (i += 1) {
            if (_.entries[i].active) {
                const ec = _.entries[i].ctx_buf[0.._.entries[i].ctx_len];
                const eo = _.entries[i].origin_buf[0.._.entries[i].origin_len];
                const ep = _.entries[i].perm_buf[0.._.entries[i].perm_len];
                if (std.mem.eql(u8, ec, ctx_id) && std.mem.eql(u8, eo, origin) && std.mem.eql(u8, ep, perm)) {
                    return;
                }
            } else if (free_idx == MAX_PERM_ENTRIES) {
                free_idx = i;
            }
        }
        if (free_idx < MAX_PERM_ENTRIES) {
            const cl = @min(ctx_id.len, _.entries[free_idx].ctx_buf.len);
            const ol = @min(origin.len, _.entries[free_idx].origin_buf.len);
            const pl = @min(perm.len, _.entries[free_idx].perm_buf.len);
            @memcpy(_.entries[free_idx].ctx_buf[0..cl], ctx_id[0..cl]);
            @memcpy(_.entries[free_idx].origin_buf[0..ol], origin[0..ol]);
            @memcpy(_.entries[free_idx].perm_buf[0..pl], perm[0..pl]);
            _.entries[free_idx].ctx_len = cl;
            _.entries[free_idx].origin_len = ol;
            _.entries[free_idx].perm_len = pl;
            _.entries[free_idx].active = true;
        }
    }

    fn clear(*_, raw_ctx_id: []const u8) {
        const ctx_id = normalizePermCtxId(raw_ctx_id);
        let i: usize = 0;
        while (i < MAX_PERM_ENTRIES) : (i += 1) {
            if (_.entries[i].active) {
                const ec = _.entries[i].ctx_buf[0.._.entries[i].ctx_len];
                if (std.mem.eql(u8, ec, ctx_id)) {
                    _.entries[i].active = false;
                }
            }
        }
    }

    pub fn buildJsSnippet(raw_ctx_id: []const u8, out_buf: []u8): []const u8 {
        const ctx_id = normalizePermCtxId(raw_ctx_id);
        let pos: usize = 0;
        const prefix = "(function(){var g=typeof globalThis!=='undefined'?globalThis:(typeof window!=='undefined'?window:this);var m={};";
        if (prefix.len >= out_buf.len) return "";
        @memcpy(out_buf[0..prefix.len], prefix);
        pos = prefix.len;

        let i: usize = 0;
        while (i < MAX_PERM_ENTRIES) : (i += 1) {
            if (_.entries[i].active) {
                const ec = _.entries[i].ctx_buf[0.._.entries[i].ctx_len];
                if (std.mem.eql(u8, ec, ctx_id)) {
                    const eo = _.entries[i].origin_buf[0.._.entries[i].origin_len];
                    const ep = _.entries[i].perm_buf[0.._.entries[i].perm_len];
                    const part = std.fmt.bufPrint(
                        out_buf[pos..],
                        "m[\"{s}\"]=m[\"{s}\"]||{{}};m[\"{s}\"][\"{s}\"]=true;",
                        .{ eo, eo, eo, ep },
                    ) catch break;
                    pos += part.len;
                }
            }
        }
        const suffix = "g.__capsurf_permissions=m;})()";
        if (pos + suffix.len <= out_buf.len) {
            @memcpy(out_buf[pos..pos + suffix.len], suffix);
            pos += suffix.len;
        }
        return out_buf[0..pos];
    }
}

pub let global_permission_store: PermissionStore = PermissionStore{};

pub fn getPermissionStore(): *PermissionStore {
    return &global_permission_store;
}
