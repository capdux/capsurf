// src/net/runtime_cache_profile.cp
// CapSurf Unified Runtime Storage & Cache Facade
// Integrates RFC 9111 HttpCache, SQLite ProfileStore, and ParkableImageManager.

import {
    CacheLookupResult,
    HttpCache,
} from "./http_cache.cp";
import {
    ProfileStore,
    freeCookies,
} from "../storage/profile_store.cp";
import {
    ParkableImageManager,
} from "../render/parkable_image.cp";

pub struct BrowserProfileRuntime {
    http_cache: HttpCache,
    profile_store: ProfileStore,
    image_pool: ParkableImageManager,

    /// Opens an in-memory runtime profile (ephemeral SQLite store + HTTP cache + parkable image pool).
    static fn openMemory(cache_budget_bytes: usize, image_budget_bytes: usize): BrowserProfileRuntime! {
        let mem_store = ProfileStore.openMemory()?;
        const alloc = std.heap.page_allocator;
        return BrowserProfileRuntime{
            http_cache: HttpCache.init(alloc, cache_budget_bytes),
            profile_store: move mem_store,
            image_pool: ParkableImageManager.init(alloc, image_budget_bytes),
        };
    }

    /// Opens a persistent runtime profile backed by SQLite at `db_path`.
    static fn openDir(
        db_path: []const u8,
        cache_budget_bytes: usize,
        image_budget_bytes: usize,
    ): BrowserProfileRuntime! {
        let dir_store = ProfileStore.openFile(db_path)?;
        const alloc = std.heap.page_allocator;
        return BrowserProfileRuntime{
            http_cache: HttpCache.init(alloc, cache_budget_bytes),
            profile_store: move dir_store,
            image_pool: ParkableImageManager.init(alloc, image_budget_bytes),
        };
    }

    /// Queries matching cookies from `profile_store` and formats an RFC 6265
    /// `Cookie: k1=v1; k2=v2` header line (or an empty owned slice if no cookies match).
    /// Caller owns the returned slice and must free it with `allocator.free(...)`.
    fn buildCookieHeader(
        *_,
        allocator: std.mem.Allocator,
        host: []const u8,
        path: []const u8,
        is_https: bool,
        now_ms: i64,
    ): ([]u8)! {
        const cookies = _.profile_store.getMatchingCookies(allocator, host, path, is_https, now_ms)?;
        defer freeCookies(allocator, cookies);

        if (cookies.len == 0) {
            return allocator.alloc(u8, 0);
        }

        const prefix = "Cookie: ";
        let total_len: usize = prefix.len;
        let i: usize = 0;
        while (i < cookies.len) : (i += 1) {
            if (i > 0) {
                total_len += 2; // "; "
            }
            total_len += cookies[i].name.len + 1 + cookies[i].value.len;
        }

        let out = allocator.alloc(u8, total_len)?;
        let pos: usize = 0;
        @memcpy(out[pos .. pos + prefix.len], prefix);
        pos += prefix.len;

        i = 0;
        while (i < cookies.len) : (i += 1) {
            if (i > 0) {
                out[pos] = ';';
                out[pos + 1] = ' ';
                pos += 2;
            }
            const c = cookies[i];
            if (c.name.len > 0) {
                @memcpy(out[pos .. pos + c.name.len], c.name);
                pos += c.name.len;
            }
            out[pos] = '=';
            pos += 1;
            if (c.value.len > 0) {
                @memcpy(out[pos .. pos + c.value.len], c.value);
                pos += c.value.len;
            }
        }
        return out;
    }

    /// Looks up a URL in the HTTP cache at `now_ms`.
    fn lookupCachedResponse(*_, url: []const u8, now_ms: u64): CacheLookupResult {
        return _.http_cache.lookup(url, now_ms);
    }

    /// Stores an HTTP response in the HTTP cache if permitted by RFC 9111 policy and budget.
    fn storeHttpResponse(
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
        return _.http_cache.put(
            url,
            status,
            content_type,
            cache_control_header,
            etag,
            last_modified,
            vary,
            body,
            now_ms,
        );
    }

    /// Applies a 304 Not Modified revalidation response to a cached entry.
    fn applyNotModified(
        *_,
        url: []const u8,
        now_ms: u64,
        new_etag: ([]const u8)?,
        new_max_age: u64?,
    ): bool {
        return _.http_cache.applyNotModified(url, now_ms, new_etag, new_max_age);
    }

    /// Reclaims memory under pressure by parking eligible unlocked RGBA images.
    /// Returns total bytes saved.
    fn reclaimMemoryUnderPressure(*_): usize {
        return _.image_pool.parkEligible();
    }

    /// Releases all runtime resources (HTTP cache, SQLite profile store, and image pool).
    fn deinit(*_) {
        _.http_cache.deinit();
        _.profile_store.deinit();
        _.image_pool.deinit();
    }
}
