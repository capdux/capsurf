// src/net/http_cache.cp
// Clean-room pure-CP RFC 9111 HTTP Cache ported from Moli (`moli-http-cache`).
// Implements Cache-Control parsing (with quoted-string safety), freshness
// calculation, ETag / Last-Modified conditional revalidation, Vary wildcard
// rejection, 304 Not Modified refresh, and bounded byte-budget LRU eviction.

pub const DEFAULT_CACHE_MAX_BYTES: usize = 8 * 1024 * 1024;

/// Parsed RFC 9111 Cache-Control directives.
pub struct CacheControl {
    max_age: u64? = null,
    s_maxage: u64? = null,
    no_store: bool = false,
    no_cache: bool = false,
    must_revalidate: bool = false,
    immutable: bool = false,
    is_private: bool = false,
    is_public: bool = false,

    /// Parses a `Cache-Control` header field value according to RFC 9111.
    /// Commas inside quoted directive arguments (e.g. `private="Set-Cookie, X-Auth"`
    /// or `community="x, no-store, y"`) are not treated as directive separators.
    static fn parse(raw: []const u8): CacheControl {
        let cc = CacheControl{};
        let pos: usize = 0;
        while (pos < raw.len) {
            const seg_start = pos;
            let in_quotes = false;
            let escaped = false;
            while (pos < raw.len) : (pos += 1) {
                const ch = raw[pos];
                if (in_quotes) {
                    if (escaped) {
                        escaped = false;
                    } else if (ch == '\\') {
                        escaped = true;
                    } else if (ch == '"') {
                        in_quotes = false;
                    }
                } else {
                    if (ch == '"') {
                        in_quotes = true;
                    } else if (ch == ',') {
                        break;
                    }
                }
            }
            const seg = std.mem.trim(u8, raw[seg_start..pos], " \t\r\n");
            if (pos < raw.len && raw[pos] == ',') {
                pos += 1;
            }
            if (seg.len == 0) continue;

            let name = seg;
            let raw_val: ([]const u8)? = null;
            if (eq_idx := std.mem.indexOfScalar(u8, seg, '=')) {
                name = std.mem.trim(u8, seg[0..eq_idx], " \t\r\n");
                raw_val = std.mem.trim(u8, seg[eq_idx + 1..], " \t\r\n");
            }
            if (name.len == 0) continue;

            if (std.ascii.eqlIgnoreCase(name, "no-store")) {
                cc.no_store = true;
            } else if (std.ascii.eqlIgnoreCase(name, "no-cache")) {
                cc.no_cache = true;
            } else if (std.ascii.eqlIgnoreCase(name, "must-revalidate")) {
                cc.must_revalidate = true;
            } else if (std.ascii.eqlIgnoreCase(name, "immutable")) {
                cc.immutable = true;
            } else if (std.ascii.eqlIgnoreCase(name, "private")) {
                cc.is_private = true;
            } else if (std.ascii.eqlIgnoreCase(name, "public")) {
                cc.is_public = true;
            } else if (std.ascii.eqlIgnoreCase(name, "max-age")) {
                if (v := raw_val) {
                    if (secs := hcParseDeltaSeconds(v)) {
                        cc.max_age = secs;
                    }
                }
            } else if (std.ascii.eqlIgnoreCase(name, "s-maxage")) {
                if (v := raw_val) {
                    if (secs := hcParseDeltaSeconds(v)) {
                        cc.s_maxage = secs;
                    }
                }
            }
        }
        return cc;
    }

    fn allowsStorage(): bool {
        return !_.no_store;
    }

    fn requiresValidation(): bool {
        if (_.no_cache) return true;
        if (ma := _.max_age) {
            if (ma == 0) return true;
        }
        return false;
    }

    fn effectiveMaxAge(): u64? {
        return _.max_age;
    }

    fn sharedEffectiveMaxAge(): u64? {
        if (_.s_maxage != null) return _.s_maxage;
        return _.max_age;
    }
}

/// Conditional request headers derived from a cached entry's validators.
pub struct ConditionalHeaders {
    if_none_match: []const u8 = "",
    if_modified_since: []const u8 = "",

    fn hasValidators(): bool {
        return _.if_none_match.len > 0 || _.if_modified_since.len > 0;
    }
}

/// Stored HTTP cache representation and metadata.
pub struct CacheEntry {
    url: []const u8 = "",
    status: u16 = 200,
    content_type: []const u8 = "",
    etag: []const u8 = "",
    last_modified: []const u8 = "",
    vary: []const u8 = "",
    body: []const u8 = "",
    stored_at_ms: u64 = 0,
    max_age_secs: u64 = 0,
    has_max_age: bool = false,
    must_revalidate: bool = false,
    no_cache: bool = false,
    immutable: bool = false,
    last_used_at_ms: u64 = 0,
    last_used_seq: u64 = 0,
    entry_bytes: usize = 0,

    fn expiresAtMs(): u64? {
        if (_.no_cache || !_.has_max_age) return null;
        const delta_ms = hcMulSatU64(_.max_age_secs, 1000);
        return hcAddSatU64(_.stored_at_ms, delta_ms);
    }

    /// RFC 9111 freshness check: fresh strictly while `now_ms < expires_at_ms`.
    fn isFreshAt(now_ms: u64): bool {
        const exp_opt = _.expiresAtMs();
        if (exp := exp_opt) {
            return now_ms < exp;
        }
        return false;
    }

    fn isFreshImmutableAt(now_ms: u64): bool {
        return _.immutable && _.isFreshAt(now_ms);
    }

    fn hasValidators(): bool {
        return _.etag.len > 0 || _.last_modified.len > 0;
    }

    fn conditionalHeaders(): ConditionalHeaders {
        return ConditionalHeaders{
            if_none_match: _.etag,
            if_modified_since: _.last_modified,
        };
    }
}

/// Result of looking up a URL in `HttpCache`.
pub union(enum) CacheLookupResult {
    miss: void,
    fresh: CacheEntry,
    stale_needs_revalidation: CacheEntry,

    fn isMiss(): bool {
        switch (_) {
            .miss => return true,
            else => return false,
        }
    }

    fn isFresh(): bool {
        switch (_) {
            .fresh => return true,
            else => return false,
        }
    }

    fn isStale(): bool {
        switch (_) {
            .stale_needs_revalidation => return true,
            else => return false,
        }
    }

    fn entry(): CacheEntry? {
        switch (_) {
            .fresh => return _.fresh,
            .stale_needs_revalidation => return _.stale_needs_revalidation,
            .miss => return null,
        }
    }
}

/// Returns true for HTTP status codes permitted in cache storage per RFC 9111 / Moli.
pub fn isCacheableStatus(status: u16): bool {
    if (status >= 200 && status < 300) return true;
    return status == 301 || status == 302 || status == 303 || status == 307 || status == 308;
}

/// Returns true if a `Vary` header value contains `*`, which cannot be safely matched.
pub fn isVaryWildcard(vary_header: []const u8): bool {
    if (vary_header.len == 0) return false;
    let it = std.mem.splitScalar(u8, vary_header, ',');
    while (tok := it.next()) {
        const trimmed = std.mem.trim(u8, tok, " \t\r\n");
        if (std.mem.eql(u8, trimmed, "*")) return true;
    }
    return false;
}

/// Bounded in-memory HTTP cache with RFC 9111 freshness, 304 revalidation,
/// and deterministic byte-budget LRU eviction.
pub struct HttpCache {
    allocator: std.mem.Allocator = std.heap.page_allocator,
    max_bytes: usize = DEFAULT_CACHE_MAX_BYTES,
    entries: std.ArrayListUnmanaged(CacheEntry) = std.ArrayListUnmanaged(CacheEntry).empty,
    total_bytes: usize = 0,
    lru_seq: u64 = 0,

    static fn init(allocator: std.mem.Allocator, max_bytes: usize): HttpCache {
        return HttpCache{
            allocator: allocator,
            max_bytes: max_bytes,
            entries: std.ArrayListUnmanaged(CacheEntry).empty,
            total_bytes: 0,
            lru_seq: 0,
        };
    }

    fn deinit(*_) {
        _.clear();
        _.entries.deinit(_.allocator);
    }

    fn entryCount(): usize {
        return _.entries.items.len;
    }

    fn totalBytes(): usize {
        return _.total_bytes;
    }

    fn clear(*_) {
        for (item of _.entries.items) {
            _.freeEntrySlices(item);
        }
        _.entries.clearRetainingCapacity();
        _.total_bytes = 0;
    }

    fn remove(*_, url: []const u8): bool {
        const idx_opt = _.findIndex(url);
        if (idx := idx_opt) {
            _.removeAt(idx);
            return true;
        }
        return false;
    }

    /// Stores a response in the cache if allowed by RFC 9111 policy and byte budget.
    /// Returns `true` if stored, `false` if bypassed (e.g. `no-store`, `Vary: *`,
    /// non-cacheable status, or entry larger than `max_bytes`).
    fn put(
        *_,
        url: []const u8,
        status: u16,
        content_type: []const u8,
        cache_control_header: []const u8,
        etag: []const u8,
        last_modified: []const u8,
        vary: []const u8,
        body: []const u8,
        now_ms: u64,
    ): bool {
        if (url.len == 0) return false;
        if (!isCacheableStatus(status)) return false;

        const cc = CacheControl.parse(cache_control_header);
        if (cc.no_store) {
            * = _.remove(url);
            return false;
        }
        if (isVaryWildcard(vary)) return false;

        const needed = hcEntryByteSize(url, content_type, etag, last_modified, vary, body);
        if (_.max_bytes == 0 || needed > _.max_bytes) {
            return false;
        }

        // Remove any prior representation for the same URL before computing eviction budget.
        * = _.remove(url);

        // Evict least-recently-used entries until `needed` fits within `max_bytes`.
        _.evictUntilBudget(needed, null);

        const dup_url = hcDupeSlice(_.allocator, url) catch return false;
        const dup_ct = hcDupeSlice(_.allocator, content_type) catch {
            hcFreeSlice(_.allocator, dup_url);
            return false;
        };
        const dup_etag = hcDupeSlice(_.allocator, etag) catch {
            hcFreeSlice(_.allocator, dup_url);
            hcFreeSlice(_.allocator, dup_ct);
            return false;
        };
        const dup_lm = hcDupeSlice(_.allocator, last_modified) catch {
            hcFreeSlice(_.allocator, dup_url);
            hcFreeSlice(_.allocator, dup_ct);
            hcFreeSlice(_.allocator, dup_etag);
            return false;
        };
        const dup_vary = hcDupeSlice(_.allocator, vary) catch {
            hcFreeSlice(_.allocator, dup_url);
            hcFreeSlice(_.allocator, dup_ct);
            hcFreeSlice(_.allocator, dup_etag);
            hcFreeSlice(_.allocator, dup_lm);
            return false;
        };
        const dup_body = hcDupeSlice(_.allocator, body) catch {
            hcFreeSlice(_.allocator, dup_url);
            hcFreeSlice(_.allocator, dup_ct);
            hcFreeSlice(_.allocator, dup_etag);
            hcFreeSlice(_.allocator, dup_lm);
            hcFreeSlice(_.allocator, dup_vary);
            return false;
        };

        _.lru_seq += 1;
        let max_age_secs: u64 = 0;
        let has_max_age = false;
        if (ma := cc.max_age) {
            max_age_secs = ma;
            has_max_age = true;
        }

        const entry = CacheEntry{
            url: dup_url,
            status: status,
            content_type: dup_ct,
            etag: dup_etag,
            last_modified: dup_lm,
            vary: dup_vary,
            body: dup_body,
            stored_at_ms: now_ms,
            max_age_secs: max_age_secs,
            has_max_age: has_max_age,
            must_revalidate: cc.must_revalidate,
            no_cache: cc.no_cache,
            immutable: cc.immutable,
            last_used_at_ms: now_ms,
            last_used_seq: _.lru_seq,
            entry_bytes: needed,
        };

        _.entries.append(_.allocator, entry) catch {
            _.freeEntrySlices(entry);
            return false;
        };
        _.total_bytes += needed;
        return true;
    }

    /// Looks up `url` at `now_ms`, updating LRU recency on hit.
    fn lookup(*_, url: []const u8, now_ms: u64): CacheLookupResult {
        const idx_opt = _.findIndex(url);
        if (idx_opt == null) {
            return CacheLookupResult.miss;
        }
        const idx = idx_opt.?;
        _.lru_seq += 1;
        _.entries.items[idx].last_used_at_ms = now_ms;
        _.entries.items[idx].last_used_seq = _.lru_seq;

        const entry = _.entries.items[idx];
        if (entry.isFreshAt(now_ms)) {
            return CacheLookupResult{ fresh: entry };
        }
        return CacheLookupResult{ stale_needs_revalidation: entry };
    }

    /// Applies a 304 Not Modified revalidation response to a cached entry,
    /// refreshing its `stored_at_ms`, optional `etag`, and optional `max_age`.
    fn applyNotModified(
        *_,
        url: []const u8,
        now_ms: u64,
        new_etag: ([]const u8)?,
        new_max_age: u64?,
    ): bool {
        const idx_opt = _.findIndex(url);
        if (idx_opt == null) return false;
        const idx = idx_opt.?;

        if (etag_val := new_etag) {
            if (etag_val.len > 0) {
                const old_etag_len = _.entries.items[idx].etag.len;
                const new_entry_bytes = _.entries.items[idx].entry_bytes - old_etag_len + etag_val.len;
                if (new_entry_bytes > _.max_bytes) return false;
                const dup_etag = hcDupeSlice(_.allocator, etag_val) catch return false;
                hcFreeSlice(_.allocator, _.entries.items[idx].etag);
                _.entries.items[idx].etag = dup_etag;
                _.total_bytes = _.total_bytes - old_etag_len + etag_val.len;
                _.entries.items[idx].entry_bytes = new_entry_bytes;
                if (_.total_bytes > _.max_bytes) {
                    _.evictUntilBudget(0, url);
                }
            }
        }

        // Re-find index in case eviction shifted items.
        const cur_idx_opt = _.findIndex(url);
        if (cur_idx_opt == null) return false;
        const cur_idx = cur_idx_opt.?;

        _.lru_seq += 1;
        _.entries.items[cur_idx].stored_at_ms = now_ms;
        _.entries.items[cur_idx].last_used_at_ms = now_ms;
        _.entries.items[cur_idx].last_used_seq = _.lru_seq;

        if (ma := new_max_age) {
            _.entries.items[cur_idx].max_age_secs = ma;
            _.entries.items[cur_idx].has_max_age = true;
            _.entries.items[cur_idx].no_cache = false;
        }
        return true;
    }

    fn findIndex(url: []const u8): usize? {
        let i: usize = 0;
        while (i < _.entries.items.len) : (i += 1) {
            if (std.mem.eql(u8, _.entries.items[i].url, url)) {
                return i;
            }
        }
        return null;
    }

    fn freeEntrySlices(*_, entry: CacheEntry) {
        hcFreeSlice(_.allocator, entry.url);
        hcFreeSlice(_.allocator, entry.content_type);
        hcFreeSlice(_.allocator, entry.etag);
        hcFreeSlice(_.allocator, entry.last_modified);
        hcFreeSlice(_.allocator, entry.vary);
        hcFreeSlice(_.allocator, entry.body);
    }

    fn removeAt(*_, idx: usize) {
        const removed = _.entries.swapRemove(idx);
        if (_.total_bytes >= removed.entry_bytes) {
            _.total_bytes -= removed.entry_bytes;
        } else {
            _.total_bytes = 0;
        }
        _.freeEntrySlices(removed);
    }

    fn evictUntilBudget(*_, incoming_bytes: usize, protected_url: ([]const u8)?) {
        while (_.total_bytes + incoming_bytes > _.max_bytes && _.entries.items.len > 0) {
            let victim_opt: usize? = null;
            let i: usize = 0;
            while (i < _.entries.items.len) : (i += 1) {
                const cand = _.entries.items[i];
                if (prot := protected_url) {
                    if (std.mem.eql(u8, cand.url, prot)) continue;
                }
                if (v_idx := victim_opt) {
                    const cur = _.entries.items[v_idx];
                    if (cand.last_used_at_ms < cur.last_used_at_ms ||
                        (cand.last_used_at_ms == cur.last_used_at_ms && cand.last_used_seq < cur.last_used_seq)) {
                        victim_opt = i;
                    }
                } else {
                    victim_opt = i;
                }
            }
            if (victim := victim_opt) {
                _.removeAt(victim);
            } else {
                break;
            }
        }
    }
}

// --- Internal helpers (prefixed with `hc` to prevent module-flattening collisions) ---

fn hcAddSatU64(a: u64, b: u64): u64 {
    const res = @addWithOverflow(a, b);
    if (res[1] != 0) return std.math.maxInt(u64);
    return res[0];
}

fn hcMulSatU64(a: u64, b: u64): u64 {
    const res = @mulWithOverflow(a, b);
    if (res[1] != 0) return std.math.maxInt(u64);
    return res[0];
}

fn hcEntryByteSize(
    url: []const u8,
    content_type: []const u8,
    etag: []const u8,
    last_modified: []const u8,
    vary: []const u8,
    body: []const u8,
): usize {
    return url.len + content_type.len + etag.len + last_modified.len + vary.len + body.len;
}

fn hcDupeSlice(allocator: std.mem.Allocator, s: []const u8): ([]const u8)! {
    if (s.len == 0) return "";
    const buf = allocator.dupe(u8, s)?;
    return buf;
}

fn hcFreeSlice(allocator: std.mem.Allocator, s: []const u8) {
    if (s.len > 0) {
        allocator.free(s);
    }
}

/// Parses an RFC 9111 delta-seconds directive value (token or quoted-string).
/// Rejects malformed quoted strings (unterminated quote or trailing backslash)
/// and non-digit characters.
fn hcParseDeltaSeconds(raw: []const u8): u64? {
    if (raw.len == 0) return null;
    if (raw[0] == '"') {
        if (raw.len < 2 || raw[raw.len - 1] != '"') return null;
        let val: u64 = 0;
        let digits: usize = 0;
        let i: usize = 1;
        const end = raw.len - 1;
        while (i < end) : (i += 1) {
            let ch = raw[i];
            if (ch == '\\') {
                if (i + 1 >= end) return null;
                i += 1;
                ch = raw[i];
            }
            if (ch < '0' || ch > '9') return null;
            const d: u64 = @as(u64, ch - '0');
            const m = @mulWithOverflow(val, @as(u64, 10));
            if (m[1] != 0) return std.math.maxInt(u64);
            const a = @addWithOverflow(m[0], d);
            if (a[1] != 0) return std.math.maxInt(u64);
            val = a[0];
            digits += 1;
        }
        if (digits == 0) return null;
        return val;
    }

    let val: u64 = 0;
    for (ch of raw) {
        if (ch < '0' || ch > '9') return null;
        const d: u64 = @as(u64, ch - '0');
        const m = @mulWithOverflow(val, @as(u64, 10));
        if (m[1] != 0) return std.math.maxInt(u64);
        const a = @addWithOverflow(m[0], d);
        if (a[1] != 0) return std.math.maxInt(u64);
        val = a[0];
    }
    return val;
}
