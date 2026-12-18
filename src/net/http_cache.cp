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

// ============================================================================
// Rich RFC 9111 Browser HTTP Cache (headers, Vary, No-Vary-Search, 304 merge,
// Expires/Age/Heuristic freshness, Request Cache-Control, Range/206, invalidation)
// ============================================================================

pub struct RichHeaderKV {
    name: []const u8 = "",
    value: []const u8 = "",
}

pub struct Rich304Out {
    status: u16 = 200,
    status_text: []const u8 = "",
    headers_inner_json: []const u8 = "",
    body: []const u8 = "",
}

pub struct RequestCacheControl {
    max_age: u64? = null,
    max_stale: bool = false,
    max_stale_secs: u64? = null,
    min_fresh: u64? = null,
    no_cache: bool = false,
    no_store: bool = false,
    only_if_cached: bool = false,
}

pub fn parseRequestCacheControl(raw: []const u8): RequestCacheControl {
    let rc = RequestCacheControl{};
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
        if (pos < raw.len && raw[pos] == ',') pos += 1;
        if (seg.len == 0) continue;

        let name = seg;
        let raw_val: ([]const u8)? = null;
        if (eq_idx := std.mem.indexOfScalar(u8, seg, '=')) {
            name = std.mem.trim(u8, seg[0..eq_idx], " \t\r\n");
            raw_val = std.mem.trim(u8, seg[eq_idx + 1 ..], " \t\r\n");
        }
        if (name.len == 0) continue;

        if (std.ascii.eqlIgnoreCase(name, "no-cache")) {
            rc.no_cache = true;
        } else if (std.ascii.eqlIgnoreCase(name, "no-store")) {
            rc.no_store = true;
        } else if (std.ascii.eqlIgnoreCase(name, "only-if-cached")) {
            rc.only_if_cached = true;
        } else if (std.ascii.eqlIgnoreCase(name, "max-age")) {
            if (v := raw_val) {
                if (secs := hcParseDeltaSeconds(v)) rc.max_age = secs;
            }
        } else if (std.ascii.eqlIgnoreCase(name, "min-fresh")) {
            if (v := raw_val) {
                if (secs := hcParseDeltaSeconds(v)) rc.min_fresh = secs;
            }
        } else if (std.ascii.eqlIgnoreCase(name, "max-stale")) {
            rc.max_stale = true;
            if (v := raw_val) {
                if (secs := hcParseDeltaSeconds(v)) rc.max_stale_secs = secs;
            }
        }
    }
    return rc;
}

fn hcMonthFromName(s: []const u8): u8? {
    if (s.len < 3) return null;
    const m = s[0..3];
    if (std.ascii.eqlIgnoreCase(m, "Jan")) return 1;
    if (std.ascii.eqlIgnoreCase(m, "Feb")) return 2;
    if (std.ascii.eqlIgnoreCase(m, "Mar")) return 3;
    if (std.ascii.eqlIgnoreCase(m, "Apr")) return 4;
    if (std.ascii.eqlIgnoreCase(m, "May")) return 5;
    if (std.ascii.eqlIgnoreCase(m, "Jun")) return 6;
    if (std.ascii.eqlIgnoreCase(m, "Jul")) return 7;
    if (std.ascii.eqlIgnoreCase(m, "Aug")) return 8;
    if (std.ascii.eqlIgnoreCase(m, "Sep")) return 9;
    if (std.ascii.eqlIgnoreCase(m, "Oct")) return 10;
    if (std.ascii.eqlIgnoreCase(m, "Nov")) return 11;
    if (std.ascii.eqlIgnoreCase(m, "Dec")) return 12;
    return null;
}

fn hcDaysFromCivil(y_in: i64, m_in: i64, d_in: i64): i64 {
    const y = if (m_in <= 2) y_in - 1 else y_in;
    const era = @divFloor(y, 400);
    const yoe = y - era * 400;
    const m_adj = if (m_in > 2) m_in - 3 else m_in + 9;
    const doy = @divFloor(153 * m_adj + 2, 5) + d_in - 1;
    const doe = yoe * 365 + @divFloor(yoe, 4) - @divFloor(yoe, 100) + doy;
    return era * 146097 + doe - 719468;
}

struct HcHms {
    h: i64 = 0,
    m: i64 = 0,
    s: i64 = 0,
}

fn hcParseHms(s: []const u8): HcHms? {
    if (s.len < 8 || s[2] != ':' || s[5] != ':') return null;
    const hh = std.fmt.parseInt(i64, s[0..2], 10) catch return null;
    const mm = std.fmt.parseInt(i64, s[3..5], 10) catch return null;
    const ss = std.fmt.parseInt(i64, s[6..8], 10) catch return null;
    if (hh < 0 || hh > 23 || mm < 0 || mm > 59 || ss < 0 || ss > 60) return null;
    return HcHms{ h: hh, m: mm, s: ss };
}

/// Parses HTTP-date (IMF-fixdate / RFC 850 / asctime) into Unix epoch seconds.
pub fn parseHttpDateSec(raw: []const u8): i64? {
    const s = std.mem.trim(u8, raw, " \t\r\n");
    if (s.len < 16) return null;

    // IMF-fixdate: "Sun, 06 Nov 1994 08:49:37 GMT"
    if (comma := std.mem.indexOfScalar(u8, s, ',')) {
        const rest = std.mem.trimStart(u8, s[comma + 1 ..], " \t");
        // Check RFC 850 "06-Nov-94 08:49:37 GMT"
        if (rest.len >= 18 && rest[2] == '-' && rest[6] == '-') {
            const day = std.fmt.parseInt(i64, rest[0..2], 10) catch return null;
            const mon_opt = hcMonthFromName(rest[3..6]);
            if (mon_opt == null) return null;
            let yr = std.fmt.parseInt(i64, rest[7..9], 10) catch return null;
            yr = if (yr >= 70) 1900 + yr else 2000 + yr;
            const after_d = std.mem.trimStart(u8, rest[9..], " \t");
            const hms_opt = hcParseHms(after_d);
            if (hms_opt == null) return null;
            const hms = hms_opt.?;
            const days = hcDaysFromCivil(yr, @as(i64, mon_opt.?), day);
            return days * 86400 + hms.h * 3600 + hms.m * 60 + hms.s;
        }
        // IMF-fixdate tokens: DD Mon YYYY HH:MM:SS GMT
        let toks: [6][]const u8 = ["", "", "", "", "", ""];
        let tc: usize = 0;
        let it = std.mem.tokenizeAny(u8, rest, " \t");
        while (tok := it.next()) {
            if (tc < 6) {
                toks[tc] = tok;
                tc += 1;
            }
        }
        if (tc < 4) return null;
        const day = std.fmt.parseInt(i64, toks[0], 10) catch return null;
        const mon_opt = hcMonthFromName(toks[1]);
        if (mon_opt == null) return null;
        const yr = std.fmt.parseInt(i64, toks[2], 10) catch return null;
        const hms_opt = hcParseHms(toks[3]);
        if (hms_opt == null) return null;
        const hms = hms_opt.?;
        if (day < 1 || day > 31 || yr < 1900 || yr > 9999) return null;
        const days = hcDaysFromCivil(yr, @as(i64, mon_opt.?), day);
        return days * 86400 + hms.h * 3600 + hms.m * 60 + hms.s;
    }

    // asctime: "Sun Nov  6 08:49:37 1994"
    let toks: [6][]const u8 = ["", "", "", "", "", ""];
    let tc: usize = 0;
    let it = std.mem.tokenizeAny(u8, s, " \t");
    while (tok := it.next()) {
        if (tc < 6) {
            toks[tc] = tok;
            tc += 1;
        }
    }
    if (tc < 5) return null;
    const mon_opt = hcMonthFromName(toks[1]);
    if (mon_opt == null) return null;
    const day = std.fmt.parseInt(i64, toks[2], 10) catch return null;
    const hms_opt = hcParseHms(toks[3]);
    if (hms_opt == null) return null;
    const hms = hms_opt.?;
    const yr = std.fmt.parseInt(i64, toks[4], 10) catch return null;
    if (day < 1 || day > 31 || yr < 1900 || yr > 9999) return null;
    const days = hcDaysFromCivil(yr, @as(i64, mon_opt.?), day);
    return days * 86400 + hms.h * 3600 + hms.m * 60 + hms.s;
}

pub fn isHeuristicallyCacheableStatus(status: u16): bool {
    return status == 200 || status == 203 || status == 204 || status == 206 ||
        status == 300 || status == 301 || status == 404 || status == 405 ||
        status == 410 || status == 414 || status == 501;
}

pub fn isSafeHttpMethod(method: []const u8): bool {
    return std.ascii.eqlIgnoreCase(method, "GET") ||
        std.ascii.eqlIgnoreCase(method, "HEAD") ||
        std.ascii.eqlIgnoreCase(method, "OPTIONS") ||
        std.ascii.eqlIgnoreCase(method, "TRACE");
}

pub struct ByteRangeSpec {
    start: usize = 0,
    end: usize = 0,
    has_end: bool = false,
    is_suffix: bool = false,
    suffix_len: usize = 0,
}

pub fn parseByteRangeHeader(raw: []const u8): ByteRangeSpec? {
    const s = std.mem.trim(u8, raw, " \t\r\n");
    if (!std.mem.startsWith(u8, s, "bytes=")) return null;
    const spec = std.mem.trim(u8, s[6..], " \t");
    if (spec.len == 0) return null;
    if (std.mem.indexOfScalar(u8, spec, ',') != null) return null;
    const dash = std.mem.indexOfScalar(u8, spec, '-') orelse return null;
    const left = spec[0..dash];
    const right = spec[dash + 1 ..];
    if (left.len == 0) {
        if (right.len == 0) return null;
        const slen = std.fmt.parseInt(usize, right, 10) catch return null;
        if (slen == 0) return null;
        return ByteRangeSpec{ is_suffix: true, suffix_len: slen };
    }
    const st = std.fmt.parseInt(usize, left, 10) catch return null;
    if (right.len == 0) {
        return ByteRangeSpec{ start: st, has_end: false };
    }
    const en = std.fmt.parseInt(usize, right, 10) catch return null;
    if (st > en) return null;
    return ByteRangeSpec{ start: st, end: en, has_end: true };
}

pub struct ContentRangeInfo {
    start: usize = 0,
    end: usize = 0,
    total: usize = 0,
    has_total: bool = false,
}

pub fn parseContentRangeHeader(raw: []const u8): ContentRangeInfo? {
    const s = std.mem.trim(u8, raw, " \t\r\n");
    if (!std.mem.startsWith(u8, s, "bytes ")) return null;
    const rest = std.mem.trim(u8, s[6..], " \t");
    const slash = std.mem.indexOfScalar(u8, rest, '/') orelse return null;
    const range_part = rest[0..slash];
    const total_part = rest[slash + 1 ..];
    const dash = std.mem.indexOfScalar(u8, range_part, '-') orelse return null;
    const st = std.fmt.parseInt(usize, range_part[0..dash], 10) catch return null;
    const en = std.fmt.parseInt(usize, range_part[dash + 1 ..], 10) catch return null;
    if (st > en) return null;
    if (std.mem.eql(u8, total_part, "*")) {
        return ContentRangeInfo{ start: st, end: en, total: 0, has_total: false };
    }
    const tot = std.fmt.parseInt(usize, total_part, 10) catch return null;
    return ContentRangeInfo{ start: st, end: en, total: tot, has_total: true };
}

// --- No-Vary-Search parsing & URL matching ---

pub struct NoVarySearchRule {
    valid: bool = false,
    key_order: bool = false,
    params_all: bool = false,
    has_params_list: bool = false,
    has_except_list: bool = false,
    params_list: [16][]const u8 = [""; 16],
    params_len: usize = 0,
    except_list: [16][]const u8 = [""; 16],
    except_len: usize = 0,
}

fn hcParseSfStringList(raw: []const u8, out: *[16][]const u8): usize? {
    const s = std.mem.trim(u8, raw, " \t");
    if (s.len < 2 || s[0] != '(' || s[s.len - 1] != ')') return null;
    const inner = s[1 .. s.len - 1];
    let pos: usize = 0;
    let count: usize = 0;
    while (pos < inner.len) {
        while (pos < inner.len && (inner[pos] == ' ' || inner[pos] == '\t')) : (pos += 1) {}
        if (pos >= inner.len) break;
        if (inner[pos] != '"') return null;
        pos += 1;
        const start = pos;
        while (pos < inner.len && inner[pos] != '"') : (pos += 1) {}
        if (pos >= inner.len) return null;
        if (count < 16) {
            out[count] = inner[start..pos];
            count += 1;
        }
        pos += 1;
    }
    return count;
}

pub fn parseNoVarySearch(raw: []const u8): NoVarySearchRule {
    let rule = NoVarySearchRule{};
    const s = std.mem.trim(u8, raw, " \t\r\n");
    if (s.len == 0) return rule;
    let pos: usize = 0;
    let saw_any = false;
    while (pos < s.len) {
        const seg_start = pos;
        let in_paren = false;
        let in_quote = false;
        while (pos < s.len) : (pos += 1) {
            const c = s[pos];
            if (in_quote) {
                if (c == '"') in_quote = false;
            } else {
                if (c == '"') in_quote = true
                else if (c == '(') in_paren = true
                else if (c == ')') in_paren = false
                else if (c == ',' && !in_paren) break;
            }
        }
        const seg = std.mem.trim(u8, s[seg_start..pos], " \t\r\n");
        if (pos < s.len && s[pos] == ',') pos += 1;
        if (seg.len == 0) continue;
        saw_any = true;

        let key = seg;
        let val_opt: ([]const u8)? = null;
        if (eq := std.mem.indexOfScalar(u8, seg, '=')) {
            key = std.mem.trim(u8, seg[0..eq], " \t");
            val_opt = std.mem.trim(u8, seg[eq + 1 ..], " \t");
        }

        if (std.mem.eql(u8, key, "key-order")) {
            if (val_opt == null || std.mem.eql(u8, val_opt.?, "?1")) {
                rule.key_order = true;
            } else if (std.mem.eql(u8, val_opt.?, "?0")) {
                rule.key_order = false;
            } else {
                return NoVarySearchRule{};
            }
        } else if (std.mem.eql(u8, key, "params")) {
            if (val_opt == null || std.mem.eql(u8, val_opt.?, "?1")) {
                rule.params_all = true;
                rule.has_params_list = false;
            } else if (std.mem.eql(u8, val_opt.?, "?0")) {
                rule.params_all = false;
                rule.has_params_list = false;
            } else {
                const cnt_opt = hcParseSfStringList(val_opt.?, &rule.params_list);
                if (cnt_opt == null) return NoVarySearchRule{};
                rule.params_len = cnt_opt.?;
                rule.has_params_list = true;
                rule.params_all = false;
            }
        } else if (std.mem.eql(u8, key, "except")) {
            if (val_opt == null) return NoVarySearchRule{};
            const cnt_opt = hcParseSfStringList(val_opt.?, &rule.except_list);
            if (cnt_opt == null) return NoVarySearchRule{};
            rule.except_len = cnt_opt.?;
            rule.has_except_list = true;
        }
    }
    if (!saw_any) return NoVarySearchRule{};
    // Per No-Vary-Search spec: `except` is only valid when `params` is boolean true.
    if (rule.has_except_list && !rule.params_all) return NoVarySearchRule{};
    rule.valid = true;
    return rule;
}

fn hcSliceListContains(list: []const []const u8, needle: []const u8): bool {
    for (item of list) {
        if (std.mem.eql(u8, item, needle)) return true;
    }
    return false;
}

fn hcSplitUrlBaseQuery(url: []const u8): [2][]const u8 {
    let no_hash = url;
    if (h := std.mem.indexOfScalar(u8, url, '#')) no_hash = url[0..h];
    if (q := std.mem.indexOfScalar(u8, no_hash, '?')) {
        let res: [2][]const u8 = [no_hash[0..q], no_hash[q + 1 ..]];
        return res;
    }
    let res2: [2][]const u8 = [no_hash, ""];
    return res2;
}

fn hcCollectFilteredQuery(
    alloc: std.mem.Allocator,
    query: []const u8,
    rule: NoVarySearchRule,
    out: *std.ArrayListUnmanaged([]const u8),
) {
    if (query.len == 0) return;
    let it = std.mem.splitScalar(u8, query, '&');
    while (pair := it.next()) {
        if (pair.len == 0) continue;
        const k = if (eq := std.mem.indexOfScalar(u8, pair, '=')) pair[0..eq] else pair;
        let keep = true;
        if (rule.params_all) {
            keep = rule.has_except_list && hcSliceListContains(rule.except_list[0..rule.except_len], k);
        } else if (rule.has_params_list) {
            keep = !hcSliceListContains(rule.params_list[0..rule.params_len], k);
        }
        if (keep) {
            out.append(alloc, pair) catch {};
        }
    }
}

fn hcSortStrings(items: [][]const u8) {
    let i: usize = 1;
    while (i < items.len) : (i += 1) {
        const key = items[i];
        let j: usize = i;
        while (j > 0 && std.mem.order(u8, items[j - 1], key) == .gt) : (j -= 1) {
            items[j] = items[j - 1];
        }
        items[j] = key;
    }
}

pub fn urlsMatchNoVarySearch(alloc: std.mem.Allocator, stored_url: []const u8, req_url: []const u8, nvs_raw: []const u8): bool {
    if (std.mem.eql(u8, stored_url, req_url)) return true;
    if (nvs_raw.len == 0) return false;
    const rule = parseNoVarySearch(nvs_raw);
    if (!rule.valid) return false;

    const p1 = hcSplitUrlBaseQuery(stored_url);
    const p2 = hcSplitUrlBaseQuery(req_url);
    if (!std.mem.eql(u8, p1[0], p2[0])) return false;

    let q1 = std.ArrayListUnmanaged([]const u8).empty;
    defer q1.deinit(alloc);
    let q2 = std.ArrayListUnmanaged([]const u8).empty;
    defer q2.deinit(alloc);

    hcCollectFilteredQuery(alloc, p1[1], rule, &q1);
    hcCollectFilteredQuery(alloc, p2[1], rule, &q2);

    if (q1.items.len != q2.items.len) return false;
    if (rule.key_order) {
        hcSortStrings(q1.items);
        hcSortStrings(q2.items);
    }
    let idx: usize = 0;
    while (idx < q1.items.len) : (idx += 1) {
        if (!std.mem.eql(u8, q1.items[idx], q2.items[idx])) return false;
    }
    return true;
}

// --- JSON headers object parser / serializer for RichHttpCache ---

fn hcParseHeadersJson(alloc: std.mem.Allocator, json_str: []const u8, out: *std.ArrayListUnmanaged(RichHeaderKV)) {
    let pos: usize = 0;
    while (pos < json_str.len) {
        while (pos < json_str.len && json_str[pos] != '"') : (pos += 1) {}
        if (pos >= json_str.len) break;
        pos += 1;
        let kbuf = std.ArrayListUnmanaged(u8).empty;
        while (pos < json_str.len && json_str[pos] != '"') {
            if (json_str[pos] == '\\' && pos + 1 < json_str.len) {
                pos += 1;
                kbuf.append(alloc, json_str[pos]) catch {};
                pos += 1;
            } else {
                kbuf.append(alloc, std.ascii.toLower(json_str[pos])) catch {};
                pos += 1;
            }
        }
        if (pos < json_str.len) pos += 1;
        while (pos < json_str.len && (json_str[pos] == ' ' || json_str[pos] == '\t' || json_str[pos] == ':')) : (pos += 1) {}
        if (pos >= json_str.len || json_str[pos] != '"') {
            kbuf.deinit(alloc);
            break;
        }
        pos += 1;
        let vbuf = std.ArrayListUnmanaged(u8).empty;
        while (pos < json_str.len && json_str[pos] != '"') {
            if (json_str[pos] == '\\' && pos + 1 < json_str.len) {
                pos += 1;
                const esc = json_str[pos];
                if (esc == 'n') {
                    vbuf.append(alloc, '\n') catch {};
                } else if (esc == 'r') {
                    vbuf.append(alloc, '\r') catch {};
                } else if (esc == 't') {
                    vbuf.append(alloc, '\t') catch {};
                } else if (esc == 'u' && pos + 4 < json_str.len) {
                    const hex_s = json_str[pos + 1 .. pos + 5];
                    const cp = std.fmt.parseInt(u16, hex_s, 16) catch 0;
                    if (cp < 256) {
                        vbuf.append(alloc, @as(u8, @intCast(cp))) catch {};
                    }
                    pos += 4;
                } else {
                    vbuf.append(alloc, esc) catch {};
                }
                pos += 1;
            } else {
                vbuf.append(alloc, json_str[pos]) catch {};
                pos += 1;
            }
        }
        if (pos < json_str.len) pos += 1;
        const k_slice = kbuf.toOwnedSlice(alloc) catch "";
        const v_slice = vbuf.toOwnedSlice(alloc) catch "";
        out.append(alloc, RichHeaderKV{ name: k_slice, value: v_slice }) catch {
            if (k_slice.len > 0) alloc.free(k_slice);
            if (v_slice.len > 0) alloc.free(v_slice);
        };
    }
}

fn hcFreeHeaderKVList(alloc: std.mem.Allocator, list: *std.ArrayListUnmanaged(RichHeaderKV)) {
    for (kv of list.items) {
        if (kv.name.len > 0) alloc.free(kv.name);
        if (kv.value.len > 0) alloc.free(kv.value);
    }
    list.deinit(alloc);
}

fn hcFindHeaderKV(items: []const RichHeaderKV, name: []const u8): ([]const u8)? {
    for (kv of items) {
        if (std.ascii.eqlIgnoreCase(kv.name, name)) return kv.value;
    }
    return null;
}

fn hcParseHasCredentials(req_hdrs: []const RichHeaderKV): bool {
    if (v := hcFindHeaderKV(req_hdrs, "__capsurf_credentials")) {
        const trimmed = std.mem.trim(u8, v, " \t\r\n");
        if (std.mem.eql(u8, trimmed, "0")) return false;
        if (std.mem.eql(u8, trimmed, "1")) return true;
    }
    return true;
}

fn hcSetHeaderKV(alloc: std.mem.Allocator, list: *std.ArrayListUnmanaged(RichHeaderKV), name: []const u8, value: []const u8) {
    let i: usize = 0;
    while (i < list.items.len) : (i += 1) {
        if (std.ascii.eqlIgnoreCase(list.items[i].name, name)) {
            const new_v = alloc.dupe(u8, value) catch return;
            if (list.items[i].value.len > 0) alloc.free(list.items[i].value);
            list.items[i].value = new_v;
            return;
        }
    }
    let lower_n = alloc.alloc(u8, name.len) catch return;
    let j: usize = 0;
    while (j < name.len) : (j += 1) lower_n[j] = std.ascii.toLower(name[j]);
    const new_v = alloc.dupe(u8, value) catch {
        alloc.free(lower_n);
        return;
    };
    list.append(alloc, RichHeaderKV{ name: lower_n, value: new_v }) catch {
        alloc.free(lower_n);
        alloc.free(new_v);
    };
}

fn hcSerializeHeadersInnerJson(alloc: std.mem.Allocator, items: []const RichHeaderKV): []u8 {
    let out = std.ArrayListUnmanaged(u8).empty;
    const hex = "0123456789abcdef";
    let first = true;
    for (kv of items) {
        if (!first) out.append(alloc, ',') catch {};
        first = false;
        out.append(alloc, '"') catch {};
        for (c of kv.name) {
            if (c == '"' || c == '\\') {
                out.append(alloc, '\\') catch {};
                out.append(alloc, c) catch {};
            } else {
                out.append(alloc, std.ascii.toLower(c)) catch {};
            }
        }
        out.appendSlice(alloc, "\":\"") catch {};
        for (c of kv.value) {
            if (c == '"' || c == '\\') {
                out.append(alloc, '\\') catch {};
                out.append(alloc, c) catch {};
            } else if (c == '\n') {
                out.appendSlice(alloc, "\\n") catch {};
            } else if (c == '\r') {
                out.appendSlice(alloc, "\\r") catch {};
            } else if (c == '\t') {
                out.appendSlice(alloc, "\\t") catch {};
            } else if (c < 0x20 || c >= 0x80) {
                out.appendSlice(alloc, "\\u00") catch {};
                out.append(alloc, hex[(c >> 4) & 0x0f]) catch {};
                out.append(alloc, hex[c & 0x0f]) catch {};
            } else {
                out.append(alloc, c) catch {};
            }
        }
        out.append(alloc, '"') catch {};
    }
    return out.toOwnedSlice(alloc) catch "";
}

pub struct RichCacheEntry {
    url: []u8 = "",
    status: u16 = 200,
    status_text: []u8 = "",
    headers: std.ArrayListUnmanaged(RichHeaderKV) = std.ArrayListUnmanaged(RichHeaderKV).empty,
    req_headers: std.ArrayListUnmanaged(RichHeaderKV) = std.ArrayListUnmanaged(RichHeaderKV).empty,
    body: []u8 = "",
    etag: []u8 = "",
    last_modified: []u8 = "",
    vary: []u8 = "",
    no_vary_search: []u8 = "",
    stored_at_ms: u64 = 0,
    freshness_secs: u64 = 0,
    has_explicit_freshness: bool = false,
    initial_age_secs: u64 = 0,
    no_cache: bool = false,
    must_revalidate: bool = false,
    is_partial: bool = false,
    range_start: usize = 0,
    range_end: usize = 0,
    range_total: usize = 0,
    has_range_total: bool = false,
    has_credentials: bool = true,

    fn currentAgeSecs(now_ms: u64): u64 {
        const elapsed_secs: u64 = if (now_ms > _.stored_at_ms) (now_ms - _.stored_at_ms) / 1000 else 0;
        return hcAddSatU64(_.initial_age_secs, elapsed_secs);
    }

    fn isFreshAt(now_ms: u64): bool {
        if (_.no_cache) return false;
        if (_.freshness_secs == 0) return false;
        return _.currentAgeSecs(now_ms) < _.freshness_secs;
    }

    fn matchesVary(req_hdrs: []const RichHeaderKV): bool {
        if (_.vary.len == 0) return true;
        if (isVaryWildcard(_.vary)) return false;
        let it = std.mem.splitScalar(u8, _.vary, ',');
        while (raw_tok := it.next()) {
            const hname = std.mem.trim(u8, raw_tok, " \t\r\n");
            if (hname.len == 0) continue;
            const stored_v = hcFindHeaderKV(_.req_headers.items, hname);
            const cur_v = hcFindHeaderKV(req_hdrs, hname);
            if (stored_v == null && cur_v == null) continue;
            if (stored_v == null || cur_v == null) return false;
            if (!std.mem.eql(u8, std.mem.trim(u8, stored_v.?, " \t"), std.mem.trim(u8, cur_v.?, " \t"))) {
                return false;
            }
        }
        return true;
    }
}

pub enum RichLookupKind {
    miss,
    fresh,
    stale_validate,
    partial_complete,
    only_if_cached_504,
}

pub struct RichLookupOutcome {
    kind: RichLookupKind = RichLookupKind.miss,
    entry_idx: usize = 0,
    status: u16 = 0,
    status_text: []u8 = "",
    headers_inner_json: []u8 = "",
    body: []u8 = "",
    if_none_match: []u8 = "",
    if_modified_since: []u8 = "",
    next_range_start: usize = 0,

    fn deinit(*_, alloc: std.mem.Allocator) {
        if (_.status_text.len > 0) alloc.free(_.status_text);
        if (_.headers_inner_json.len > 0) alloc.free(_.headers_inner_json);
        if (_.body.len > 0) alloc.free(_.body);
        if (_.if_none_match.len > 0) alloc.free(_.if_none_match);
        if (_.if_modified_since.len > 0) alloc.free(_.if_modified_since);
        _.status_text = "";
        _.headers_inner_json = "";
        _.body = "";
        _.if_none_match = "";
        _.if_modified_since = "";
    }
}

fn hcComputeFreshness(
    status: u16,
    cc: CacheControl,
    headers: []const RichHeaderKV,
    now_ms: u64,
): [2]u64 {
    // Returns [freshness_secs, has_explicit (1 or 0)]
    const now_sec: i64 = @as(i64, @intCast(now_ms / 1000));
    let date_sec: i64 = now_sec;
    if (d_hdr := hcFindHeaderKV(headers, "date")) {
        if (parsed_d := parseHttpDateSec(d_hdr)) {
            date_sec = parsed_d;
        }
    }

    // 1. Cache-Control: max-age takes precedence over Expires (private cache ignores s-maxage)
    if (ma := cc.max_age) {
        let r1: [2]u64 = [ma, 1];
        return r1;
    }

    // 2. Expires header (invalid Expires like "0" means explicitly expired, do NOT fall back to heuristic)
    if (exp_hdr := hcFindHeaderKV(headers, "expires")) {
        if (exp_sec := parseHttpDateSec(exp_hdr)) {
            if (exp_sec > date_sec) {
                let r2: [2]u64 = [@as(u64, @intCast(exp_sec - date_sec)), 1];
                return r2;
            }
        }
        let r3: [2]u64 = [0, 1];
        return r3;
    }

    // 3. Heuristic freshness via Last-Modified (RFC 9111 Section 4.2.2)
    if (lm_hdr := hcFindHeaderKV(headers, "last-modified")) {
        if (isHeuristicallyCacheableStatus(status) || cc.is_public) {
            if (lm_sec := parseHttpDateSec(lm_hdr)) {
                if (date_sec > lm_sec) {
                    const diff: u64 = @as(u64, @intCast(date_sec - lm_sec));
                    const heur = diff / 10;
                    if (heur > 0) {
                        let r4: [2]u64 = [heur, 0];
                        return r4;
                    }
                }
            }
        }
    }
    let r5: [2]u64 = [0, 0];
    return r5;
}

fn hcConcat3(allocator: std.mem.Allocator, a: []const u8, b: []const u8, c: []const u8): ([]const u8)? {
    const buf = allocator.alloc(u8, a.len + b.len + c.len) catch return null;
    if (a.len > 0) @memcpy(buf[0..a.len], a);
    if (b.len > 0) @memcpy(buf[a.len .. a.len + b.len], b);
    if (c.len > 0) @memcpy(buf[a.len + b.len ..], c);
    return buf;
}

fn hcStripFragment(url: []const u8): []const u8 {
    if (frag_idx := std.mem.indexOfScalar(u8, url, '#')) {
        return url[0..frag_idx];
    }
    return url;
}

fn hcExtractOrigin(url: []const u8): []const u8 {
    const sep = std.mem.indexOf(u8, url, "://") orelse return "";
    const auth_start = sep + 3;
    const rest = url[auth_start..];
    const auth_end_rel = std.mem.indexOfAny(u8, rest, "/?#") orelse rest.len;
    if (auth_end_rel == 0) return "";
    return url[0 .. auth_start + auth_end_rel];
}

fn hcSameOrigin(a: []const u8, b: []const u8): bool {
    const oa = hcExtractOrigin(a);
    const ob = hcExtractOrigin(b);
    if (oa.len == 0 || ob.len == 0) return false;
    return std.ascii.eqlIgnoreCase(oa, ob);
}

fn hcResolveRelativeUrl(allocator: std.mem.Allocator, base_url: []const u8, ref_raw: []const u8): ([]const u8)? {
    const ref_url = std.mem.trim(u8, ref_raw, " \t\r\n");
    const base_no_frag = hcStripFragment(base_url);

    if (ref_url.len == 0 || ref_url[0] == '#') {
        return allocator.dupe(u8, base_no_frag) catch null;
    }

    // Check for scheme:// (absolute URL)
    if (sep := std.mem.indexOf(u8, ref_url, "://")) {
        const prefix = ref_url[0..sep];
        if (prefix.len > 0 && std.mem.indexOfAny(u8, prefix, "/?#") == null) {
            return allocator.dupe(u8, hcStripFragment(ref_url)) catch null;
        }
    }

    const ref_no_frag = hcStripFragment(ref_url);
    if (ref_no_frag.len == 0) {
        return allocator.dupe(u8, base_no_frag) catch null;
    }

    // Protocol-relative //host/path
    if (std.mem.startsWith(u8, ref_no_frag, "//")) {
        if (scheme_end := std.mem.indexOf(u8, base_no_frag, "://")) {
            return hcConcat3(allocator, base_no_frag[0..scheme_end], ":", ref_no_frag);
        }
        return null;
    }

    // Query-only ?...
    if (ref_no_frag[0] == '?') {
        let base_no_query = base_no_frag;
        if (q_idx := std.mem.indexOfScalar(u8, base_no_frag, '?')) {
            base_no_query = base_no_frag[0..q_idx];
        }
        return hcConcat3(allocator, base_no_query, ref_no_frag, "");
    }

    // Root-relative /...
    if (ref_no_frag[0] == '/') {
        const origin = hcExtractOrigin(base_no_frag);
        if (origin.len == 0) return null;
        return hcConcat3(allocator, origin, ref_no_frag, "");
    }

    // Path-relative
    let base_no_query = base_no_frag;
    if (q_idx := std.mem.indexOfScalar(u8, base_no_frag, '?')) {
        base_no_query = base_no_frag[0..q_idx];
    }
    const origin = hcExtractOrigin(base_no_query);
    if (origin.len == 0) return null;
    if (last_slash := std.mem.lastIndexOfScalar(u8, base_no_query, '/')) {
        if (last_slash >= origin.len) {
            return hcConcat3(allocator, base_no_query[0 .. last_slash + 1], ref_no_frag, "");
        }
    }
    return hcConcat3(allocator, origin, "/", ref_no_frag);
}

pub struct RichHttpCache {
    allocator: std.mem.Allocator = std.heap.c_allocator,
    entries: std.ArrayListUnmanaged(RichCacheEntry) = std.ArrayListUnmanaged(RichCacheEntry).empty,

    static fn init(allocator: std.mem.Allocator): RichHttpCache {
        return RichHttpCache{
            allocator: allocator,
            entries: std.ArrayListUnmanaged(RichCacheEntry).empty,
        };
    }

    fn clear(*_) {
        for (*e of _.entries.items) {
            _.freeEntry(&e);
        }
        _.entries.clearRetainingCapacity();
    }

    fn deinit(*_) {
        _.clear();
        _.entries.deinit(_.allocator);
    }

    fn freeEntry(*_, e: *RichCacheEntry) {
        if (e.url.len > 0) _.allocator.free(e.url);
        if (e.status_text.len > 0) _.allocator.free(e.status_text);
        hcFreeHeaderKVList(_.allocator, &e.headers);
        hcFreeHeaderKVList(_.allocator, &e.req_headers);
        if (e.body.len > 0) _.allocator.free(e.body);
        if (e.etag.len > 0) _.allocator.free(e.etag);
        if (e.last_modified.len > 0) _.allocator.free(e.last_modified);
        if (e.vary.len > 0) _.allocator.free(e.vary);
        if (e.no_vary_search.len > 0) _.allocator.free(e.no_vary_search);
    }

    fn invalidateUrl(*_, target_url: []const u8) {
        let i: usize = 0;
        while (i < _.entries.items.len) {
            if (std.mem.eql(u8, _.entries.items[i].url, target_url)) {
                let removed = _.entries.orderedRemove(i);
                _.freeEntry(&removed);
            } else {
                i += 1;
            }
        }
    }

    fn invalidateUnsafeResponse(*_, req_url: []const u8, status: u16, resp_headers_json: []const u8) {
        // RFC 9111 Section 4.4: Only non-error responses (2xx / 3xx) invalidate cache.
        if (status < 200 || status >= 400) return;
        _.invalidateUrl(req_url);

        let hdrs = std.ArrayListUnmanaged(RichHeaderKV).empty;
        defer hcFreeHeaderKVList(_.allocator, &hdrs);
        hcParseHeadersJson(_.allocator, resp_headers_json, &hdrs);

        if (loc := hcFindHeaderKV(hdrs.items, "location")) {
            if (resolved := hcResolveRelativeUrl(_.allocator, req_url, loc)) {
                defer _.allocator.free(resolved);
                if (hcSameOrigin(req_url, resolved)) {
                    _.invalidateUrl(resolved);
                }
            }
        }
        if (cloc := hcFindHeaderKV(hdrs.items, "content-location")) {
            if (resolved := hcResolveRelativeUrl(_.allocator, req_url, cloc)) {
                defer _.allocator.free(resolved);
                if (hcSameOrigin(req_url, resolved)) {
                    _.invalidateUrl(resolved);
                }
            }
        }
    }

    fn lookup(*_, method: []const u8, url: []const u8, req_headers_json: []const u8, now_ms: u64): RichLookupOutcome {
        let out = RichLookupOutcome{};
        if (!std.ascii.eqlIgnoreCase(method, "GET") && !std.ascii.eqlIgnoreCase(method, "HEAD")) {
            return out;
        }

        let req_hdrs = std.ArrayListUnmanaged(RichHeaderKV).empty;
        defer hcFreeHeaderKVList(_.allocator, &req_hdrs);
        hcParseHeadersJson(_.allocator, req_headers_json, &req_hdrs);

        let req_cc = RequestCacheControl{};
        if (cc_raw := hcFindHeaderKV(req_hdrs.items, "cache-control")) {
            req_cc = parseRequestCacheControl(cc_raw);
        }
        if (req_cc.no_store) {
            return out;
        }

        const range_hdr = hcFindHeaderKV(req_hdrs.items, "range");
        const range_spec_opt = if (range_hdr != null) parseByteRangeHeader(range_hdr.?) else null;

        const has_creds = hcParseHasCredentials(req_hdrs.items);

        // Search most-recent matching entry first (credentials partition + URL exact or No-Vary-Search + Vary match)
        let found_idx: usize? = null;
        let idx = _.entries.items.len;
        while (idx > 0) {
            idx -= 1;
            let e = &_.entries.items[idx];
            if (e.has_credentials != has_creds) continue;
            if (!urlsMatchNoVarySearch(_.allocator, e.url, url, e.no_vary_search)) continue;
            if (!e.matchesVary(req_hdrs.items)) continue;
            found_idx = idx;
            break;
        }

        if (found_idx == null) {
            if (req_cc.only_if_cached) {
                out.kind = RichLookupKind.only_if_cached_504;
                out.status = 504;
                out.status_text = _.allocator.dupe(u8, "Gateway Timeout") catch "";
            }
            return out;
        }

        const ei = found_idx.?;
        const entry = &_.entries.items[ei];
        const age = entry.currentAgeSecs(now_ms);
        let usable = entry.isFreshAt(now_ms);

        // Apply request Cache-Control directives
        if (req_cc.no_cache) {
            usable = false;
        } else {
            if (req_ma := req_cc.max_age) {
                if (req_ma == 0 || age >= req_ma) {
                    usable = false;
                }
            }
            if (req_mf := req_cc.min_fresh) {
                if (entry.freshness_secs < hcAddSatU64(age, req_mf)) {
                    usable = false;
                }
            }
            if (!usable && req_cc.max_stale && !entry.must_revalidate && !entry.no_cache) {
                if (req_cc.max_age == null && req_cc.min_fresh == null) {
                    const stale_by = if (age > entry.freshness_secs) age - entry.freshness_secs else 0;
                    if (ms_limit := req_cc.max_stale_secs) {
                        if (stale_by < ms_limit) usable = true;
                    } else {
                        usable = true;
                    }
                }
            }
        }

        if (usable) {
            // Handle Range request against cached complete (200) or partial (206) response
            if (rspec := range_spec_opt) {
                if (entry.is_partial) {
                    // Partial entry covers [entry.range_start .. entry.range_end] of entry.range_total
                    let req_s: usize = 0;
                    let req_e: usize = 0;
                    if (rspec.is_suffix) {
                        if (!entry.has_range_total || entry.range_total == 0) return out;
                        req_s = if (rspec.suffix_len >= entry.range_total) 0 else entry.range_total - rspec.suffix_len;
                        req_e = entry.range_total - 1;
                    } else if (!rspec.has_end) {
                        if (!entry.has_range_total || entry.range_total == 0) return out;
                        req_s = rspec.start;
                        req_e = entry.range_total - 1;
                    } else {
                        req_s = rspec.start;
                        req_e = rspec.end;
                    }
                    // Also check if request matches the stored Range header verbatim
                    let exact_range_hit = false;
                    if (stored_rng := hcFindHeaderKV(entry.req_headers.items, "range")) {
                        if (range_hdr != null && std.mem.eql(u8, stored_rng, range_hdr.?)) {
                            exact_range_hit = true;
                        }
                    }
                    if (exact_range_hit) {
                        out.kind = RichLookupKind.fresh;
                        out.entry_idx = ei;
                        out.status = 206;
                        out.status_text = _.allocator.dupe(u8, "Partial Content") catch "";
                        out.headers_inner_json = hcSerializeHeadersInnerJson(_.allocator, entry.headers.items);
                        out.body = _.allocator.dupe(u8, entry.body) catch "";
                        return out;
                    }
                    if (req_s >= entry.range_start && req_e <= entry.range_end && req_s <= req_e) {
                        if (rspec.is_suffix && entry.has_range_total && entry.range_end + 1 == entry.range_total && rspec.suffix_len <= entry.body.len && rspec.suffix_len > 0) {
                            const start_idx = entry.body.len - rspec.suffix_len;
                            out.kind = RichLookupKind.fresh;
                            out.entry_idx = ei;
                            out.status = 206;
                            out.status_text = _.allocator.dupe(u8, "Partial Content") catch "";
                            out.headers_inner_json = hcSerializeHeadersInnerJson(_.allocator, entry.headers.items);
                            out.body = _.allocator.dupe(u8, entry.body[start_idx..entry.body.len]) catch "";
                            return out;
                        }
                        const off_s = req_s - entry.range_start;
                        const slice_len = req_e - req_s + 1;
                        if (off_s < entry.body.len) {
                            const actual_end = @min(off_s + slice_len, entry.body.len);
                            out.kind = RichLookupKind.fresh;
                            out.entry_idx = ei;
                            out.status = 206;
                            out.status_text = _.allocator.dupe(u8, "Partial Content") catch "";
                            out.headers_inner_json = hcSerializeHeadersInnerJson(_.allocator, entry.headers.items);
                            out.body = _.allocator.dupe(u8, entry.body[off_s..actual_end]) catch "";
                            return out;
                        }
                    }
                    return out;
                } else {
                    // Complete entry: serve sub-range as 206 Partial Content
                    const total = entry.body.len;
                    if (total == 0) return out;
                    let req_s: usize = 0;
                    let req_e: usize = total - 1;
                    if (rspec.is_suffix) {
                        req_s = if (rspec.suffix_len >= total) 0 else total - rspec.suffix_len;
                        req_e = total - 1;
                    } else if (!rspec.has_end) {
                        req_s = rspec.start;
                        req_e = total - 1;
                    } else {
                        req_s = rspec.start;
                        req_e = @min(rspec.end, total - 1);
                    }
                    if (req_s <= req_e && req_s < total) {
                        out.kind = RichLookupKind.fresh;
                        out.entry_idx = ei;
                        out.status = 206;
                        out.status_text = _.allocator.dupe(u8, "Partial Content") catch "";
                        out.headers_inner_json = hcSerializeHeadersInnerJson(_.allocator, entry.headers.items);
                        out.body = _.allocator.dupe(u8, entry.body[req_s .. req_e + 1]) catch "";
                        return out;
                    }
                    return out;
                }
            }

            // Non-range request against a partial entry starting at 0: request remainder!
            if (entry.is_partial) {
                if (entry.range_start == 0 && entry.has_range_total && entry.range_end + 1 < entry.range_total) {
                    out.kind = RichLookupKind.partial_complete;
                    out.entry_idx = ei;
                    out.next_range_start = entry.range_end + 1;
                    return out;
                }
                return out;
            }

            out.kind = RichLookupKind.fresh;
            out.entry_idx = ei;
            out.status = entry.status;
            out.status_text = _.allocator.dupe(u8, entry.status_text) catch "";
            out.headers_inner_json = hcSerializeHeadersInnerJson(_.allocator, entry.headers.items);
            out.body = if (std.ascii.eqlIgnoreCase(method, "HEAD")) "" else (_.allocator.dupe(u8, entry.body) catch "");
            return out;
        }

        // Not fresh: check only-if-cached first
        if (req_cc.only_if_cached) {
            out.kind = RichLookupKind.only_if_cached_504;
            out.status = 504;
            out.status_text = _.allocator.dupe(u8, "Gateway Timeout") catch "";
            return out;
        }

        // If entry has ETag or Last-Modified, return stale_validate so caller sends conditional request
        if (entry.etag.len > 0 || entry.last_modified.len > 0) {
            out.kind = RichLookupKind.stale_validate;
            out.entry_idx = ei;
            if (entry.etag.len > 0) out.if_none_match = _.allocator.dupe(u8, entry.etag) catch "";
            if (entry.last_modified.len > 0) out.if_modified_since = _.allocator.dupe(u8, entry.last_modified) catch "";
        }
        return out;
    }

    fn apply304(
        *_,
        entry_idx: usize,
        resp_headers_json: []const u8,
        now_ms: u64,
    ): Rich304Out? {
        if (entry_idx >= _.entries.items.len) return null;
        let e = &_.entries.items[entry_idx];

        let new_hdrs = std.ArrayListUnmanaged(RichHeaderKV).empty;
        defer hcFreeHeaderKVList(_.allocator, &new_hdrs);
        hcParseHeadersJson(_.allocator, resp_headers_json, &new_hdrs);

        // Merge all headers from the 304 response into the stored entry
        for (kv of new_hdrs.items) {
            hcSetHeaderKV(_.allocator, &e.headers, kv.name, kv.value);
        }

        // Refresh validators and freshness metadata
        if (et := hcFindHeaderKV(new_hdrs.items, "etag")) {
            if (e.etag.len > 0) _.allocator.free(e.etag);
            e.etag = _.allocator.dupe(u8, et) catch "";
        }
        if (lm := hcFindHeaderKV(new_hdrs.items, "last-modified")) {
            if (e.last_modified.len > 0) _.allocator.free(e.last_modified);
            e.last_modified = _.allocator.dupe(u8, lm) catch "";
        }
        if (v := hcFindHeaderKV(new_hdrs.items, "vary")) {
            if (e.vary.len > 0) _.allocator.free(e.vary);
            e.vary = _.allocator.dupe(u8, v) catch "";
        }
        if (nvs := hcFindHeaderKV(new_hdrs.items, "no-vary-search")) {
            if (e.no_vary_search.len > 0) _.allocator.free(e.no_vary_search);
            e.no_vary_search = _.allocator.dupe(u8, nvs) catch "";
        }

        let cc = CacheControl{};
        if (cc_raw := hcFindHeaderKV(e.headers.items, "cache-control")) {
            cc = CacheControl.parse(cc_raw);
        }
        const fr = hcComputeFreshness(e.status, cc, e.headers.items, now_ms);
        e.freshness_secs = fr[0];
        e.has_explicit_freshness = fr[1] != 0;
        e.no_cache = cc.no_cache;
        e.must_revalidate = cc.must_revalidate;
        e.stored_at_ms = now_ms;
        e.initial_age_secs = 0;
        if (age_s := hcFindHeaderKV(new_hdrs.items, "age")) {
            if (age_v := hcParseDeltaSeconds(std.mem.trim(u8, age_s, " \t"))) {
                e.initial_age_secs = age_v;
            }
        }

        return Rich304Out{
            status: e.status,
            status_text: _.allocator.dupe(u8, e.status_text) catch "",
            headers_inner_json: hcSerializeHeadersInnerJson(_.allocator, e.headers.items),
            body: _.allocator.dupe(u8, e.body) catch "",
        };
    }

    fn store(
        *_,
        method: []const u8,
        url: []const u8,
        req_headers_json: []const u8,
        status: u16,
        status_text: []const u8,
        resp_headers_json: []const u8,
        body: []const u8,
        now_ms: u64,
    ) {
        if (url.len == 0) return;

        let req_hdrs = std.ArrayListUnmanaged(RichHeaderKV).empty;
        hcParseHeadersJson(_.allocator, req_headers_json, &req_hdrs);

        let resp_hdrs = std.ArrayListUnmanaged(RichHeaderKV).empty;
        hcParseHeadersJson(_.allocator, resp_headers_json, &resp_hdrs);

        // Check request Cache-Control: no-store
        if (rcc_raw := hcFindHeaderKV(req_hdrs.items, "cache-control")) {
            const rcc = parseRequestCacheControl(rcc_raw);
            if (rcc.no_store) {
                hcFreeHeaderKVList(_.allocator, &req_hdrs);
                hcFreeHeaderKVList(_.allocator, &resp_hdrs);
                return;
            }
        }

        // Check response Cache-Control
        let cc = CacheControl{};
        if (cc_raw := hcFindHeaderKV(resp_hdrs.items, "cache-control")) {
            cc = CacheControl.parse(cc_raw);
        }
        if (cc.no_store) {
            hcFreeHeaderKVList(_.allocator, &req_hdrs);
            hcFreeHeaderKVList(_.allocator, &resp_hdrs);
            return;
        }

        const is_get = std.ascii.eqlIgnoreCase(method, "GET");
        let allow_post_patch = false;
        if (std.ascii.eqlIgnoreCase(method, "POST") || std.ascii.eqlIgnoreCase(method, "PATCH")) {
            // RFC 9111 Section 3: POST/PATCH responses with Content-Location & explicit freshness can be stored
            if (status == 200) {
                if (cloc := hcFindHeaderKV(resp_hdrs.items, "content-location")) {
                    if (resolved := hcResolveRelativeUrl(_.allocator, url, cloc)) {
                        defer _.allocator.free(resolved);
                        if (std.mem.eql(u8, resolved, url)) {
                            allow_post_patch = true;
                        }
                    }
                }
            }
        }
        if (!is_get && !allow_post_patch) {
            hcFreeHeaderKVList(_.allocator, &req_hdrs);
            hcFreeHeaderKVList(_.allocator, &resp_hdrs);
            return;
        }

        const vary_raw = hcFindHeaderKV(resp_hdrs.items, "vary") ?? "";
        if (isVaryWildcard(vary_raw)) {
            hcFreeHeaderKVList(_.allocator, &req_hdrs);
            hcFreeHeaderKVList(_.allocator, &resp_hdrs);
            return;
        }

        const fr = hcComputeFreshness(status, cc, resp_hdrs.items, now_ms);
        const freshness_secs = fr[0];
        const has_explicit = fr[1] != 0;
        const etag_raw = hcFindHeaderKV(resp_hdrs.items, "etag") ?? "";
        const lm_raw = hcFindHeaderKV(resp_hdrs.items, "last-modified") ?? "";
        const nvs_raw = hcFindHeaderKV(resp_hdrs.items, "no-vary-search") ?? "";

        // Must have either explicit freshness, heuristic freshness, validators, or cacheable status
        const can_store = has_explicit || freshness_secs > 0 || etag_raw.len > 0 || lm_raw.len > 0;
        if (!can_store) {
            hcFreeHeaderKVList(_.allocator, &req_hdrs);
            hcFreeHeaderKVList(_.allocator, &resp_hdrs);
            return;
        }

        let is_partial = false;
        let range_start: usize = 0;
        let range_end: usize = 0;
        let range_total: usize = 0;
        let has_range_total = false;
        if (status == 206) {
            is_partial = true;
            if (cr_raw := hcFindHeaderKV(resp_hdrs.items, "content-range")) {
                if (cr := parseContentRangeHeader(cr_raw)) {
                    range_start = cr.start;
                    range_end = cr.end;
                    range_total = cr.total;
                    has_range_total = cr.has_total;
                }
            }
        }

        let initial_age: u64 = 0;
        if (age_raw := hcFindHeaderKV(resp_hdrs.items, "age")) {
            if (av := hcParseDeltaSeconds(std.mem.trim(u8, age_raw, " \t"))) {
                initial_age = av;
            }
        }

        const has_creds = hcParseHasCredentials(req_hdrs.items);

        // Remove an existing entry ONLY if same credentials partition AND exact same URL AND same Vary variant
        let i: usize = 0;
        while (i < _.entries.items.len) {
            const existing = &_.entries.items[i];
            if (existing.has_credentials == has_creds && std.mem.eql(u8, existing.url, url) && existing.matchesVary(req_hdrs.items)) {
                let removed = _.entries.orderedRemove(i);
                _.freeEntry(&removed);
            } else {
                i += 1;
            }
        }

        // Cap total entries to keep memory bounded
        if (_.entries.items.len >= 256) {
            let oldest = _.entries.orderedRemove(0);
            _.freeEntry(&oldest);
        }

        const entry = RichCacheEntry{
            url: _.allocator.dupe(u8, url) catch "",
            status: status,
            status_text: _.allocator.dupe(u8, status_text) catch "",
            headers: resp_hdrs,
            req_headers: req_hdrs,
            body: _.allocator.dupe(u8, body) catch "",
            etag: _.allocator.dupe(u8, etag_raw) catch "",
            last_modified: _.allocator.dupe(u8, lm_raw) catch "",
            vary: _.allocator.dupe(u8, vary_raw) catch "",
            no_vary_search: _.allocator.dupe(u8, nvs_raw) catch "",
            stored_at_ms: now_ms,
            freshness_secs: freshness_secs,
            has_explicit_freshness: has_explicit,
            initial_age_secs: initial_age,
            no_cache: cc.no_cache,
            must_revalidate: cc.must_revalidate,
            is_partial: is_partial,
            range_start: range_start,
            range_end: range_end,
            range_total: range_total,
            has_range_total: has_range_total,
            has_credentials: has_creds,
        };
        _.entries.append(_.allocator, entry) catch {};
    }
}
