// test/unit/net/test_http_cache.cp
// Pure-CP unit tests for CapSurf RFC 9111 HttpCache (`src/net/http_cache.cp`).

import {
    CacheControl,
    CacheEntry,
    CacheLookupResult,
    ConditionalHeaders,
    HttpCache,
    isCacheableStatus,
    isVaryWildcard,
} from "../../../src/net/http_cache.cp";

fn check(desc: []const u8, cond: bool) {
    if (!cond) {
        std.debug.print("Assertion failed: {s}\n", .{desc});
        @panic("test_http_cache failure");
    }
}

fn testCacheControlParsing() {
    // 1. Standard directives (case-insensitive)
    const cc1 = CacheControl.parse("public, MAX-AGE=3600, s-maxage=7200, must-revalidate, Immutable");
    check("cc1 is_public", cc1.is_public);
    check("cc1 not is_private", !cc1.is_private);
    check("cc1 max_age present", cc1.max_age != null && cc1.max_age.? == 3600);
    check("cc1 s_maxage present", cc1.s_maxage != null && cc1.s_maxage.? == 7200);
    check("cc1 must_revalidate", cc1.must_revalidate);
    check("cc1 immutable", cc1.immutable);
    check("cc1 allowsStorage", cc1.allowsStorage());
    check("cc1 !requiresValidation", !cc1.requiresValidation());
    check("cc1 sharedEffectiveMaxAge", cc1.sharedEffectiveMaxAge().? == 7200);

    // 2. no-store and no-cache
    const cc2 = CacheControl.parse("no-cache, no-store, private");
    check("cc2 no_store", cc2.no_store);
    check("cc2 no_cache", cc2.no_cache);
    check("cc2 is_private", cc2.is_private);
    check("cc2 !allowsStorage", !cc2.allowsStorage());
    check("cc2 requiresValidation", cc2.requiresValidation());

    // 3. Quoted directive arguments must not leak comma-separated directives
    const cc3 = CacheControl.parse("max-age=600, community=\"x, no-store, no-cache, y\"");
    check("cc3 max_age 600", cc3.max_age != null && cc3.max_age.? == 600);
    check("cc3 quoted no-store ignored", !cc3.no_store);
    check("cc3 quoted no-cache ignored", !cc3.no_cache);

    // 4. Quoted valid max-age vs malformed trailing backslash
    const cc4 = CacheControl.parse("max-age=\"120\"");
    check("cc4 quoted max-age parsed", cc4.max_age != null && cc4.max_age.? == 120);

    const cc5 = CacheControl.parse("max-age=\"31536000\\");
    check("cc5 malformed trailing backslash rejected", cc5.max_age == null);

    // 5. Status and Vary helpers
    check("200 cacheable", isCacheableStatus(200));
    check("301 cacheable", isCacheableStatus(301));
    check("500 not cacheable", !isCacheableStatus(500));
    check("Vary: * wildcard", isVaryWildcard("Accept-Encoding, *"));
    check("Vary: Accept-Encoding not wildcard", !isVaryWildcard("Accept-Encoding, Accept-Language"));
}

fn testFreshHitAndStaleRevalidation() {
    let cache = HttpCache.init(std.heap.page_allocator, 64 * 1024);
    defer cache.deinit();

    const url = "https://example.com/app.js";
    const stored = cache.put(
        url,
        200,
        "application/javascript",
        "max-age=60, must-revalidate",
        "\"v1\"",
        "Wed, 21 Oct 2015 07:28:00 GMT",
        "Accept-Encoding",
        "console.log('v1');",
        10_000,
    );
    check("put succeeded", stored);
    check("entryCount == 1", cache.entryCount() == 1);
    check("totalBytes > 0", cache.totalBytes() > 0);

    // Miss on unknown URL
    const miss_res = cache.lookup("https://example.com/missing.js", 10_000);
    check("unknown url is miss", miss_res.isMiss());
    check("miss entry is null", miss_res.entry() == null);

    // Fresh hit strictly before expiration (10_000 + 60_000 = 70_000)
    const fresh_res = cache.lookup(url, 69_999);
    check("69_999 is fresh", fresh_res.isFresh());
    const fresh_entry = fresh_res.entry().?;
    check("fresh body matches", std.mem.eql(u8, fresh_entry.body, "console.log('v1');"));
    check("fresh status 200", fresh_entry.status == 200);
    check("fresh must_revalidate", fresh_entry.must_revalidate);
    check("fresh etag matches", std.mem.eql(u8, fresh_entry.etag, "\"v1\""));

    // Stale at exact expiration boundary (now_ms == expires_at_ms)
    const stale_res = cache.lookup(url, 70_000);
    check("70_000 is stale_needs_revalidation", stale_res.isStale());
    const stale_entry = stale_res.entry().?;
    const cond = stale_entry.conditionalHeaders();
    check("conditional hasValidators", cond.hasValidators());
    check("If-None-Match matches", std.mem.eql(u8, cond.if_none_match, "\"v1\""));
    check("If-Modified-Since matches", std.mem.eql(u8, cond.if_modified_since, "Wed, 21 Oct 2015 07:28:00 GMT"));

    // 304 Not Modified refresh updates stored_at_ms, etag, and max_age
    const refreshed = cache.applyNotModified(url, 70_500, "\"v2\"", @as(u64, 120));
    check("applyNotModified succeeded", refreshed);

    const after_304 = cache.lookup(url, 150_000);
    check("fresh after 304 refresh", after_304.isFresh());
    const refreshed_entry = after_304.entry().?;
    check("304 updated etag", std.mem.eql(u8, refreshed_entry.etag, "\"v2\""));
    check("304 preserved body", std.mem.eql(u8, refreshed_entry.body, "console.log('v1');"));
    check("304 updated max_age_secs", refreshed_entry.max_age_secs == 120);

    // Stale again after 70_500 + 120_000 = 190_500
    const stale_again = cache.lookup(url, 190_500);
    check("stale again after refreshed lifetime", stale_again.isStale());
}

fn testNoStoreAndNoCacheBehavior() {
    let cache = HttpCache.init(std.heap.page_allocator, 64 * 1024);
    defer cache.deinit();

    // no-store must not be cached
    const url_secret = "https://example.com/secret";
    const stored_secret = cache.put(
        url_secret,
        200,
        "application/json",
        "no-store, max-age=600",
        "\"s1\"",
        "",
        "",
        "{\"token\":\"abc\"}",
        1000,
    );
    check("no-store rejected", !stored_secret);
    check("no-store lookup miss", cache.lookup(url_secret, 1000).isMiss());

    // Vary: * must not be cached
    const stored_vary = cache.put(
        "https://example.com/vary-star",
        200,
        "text/plain",
        "max-age=600",
        "\"v*\"",
        "",
        "*",
        "hello",
        1000,
    );
    check("Vary: * rejected", !stored_vary);

    // no-cache IS stored, but immediately requires revalidation
    const url_nc = "https://example.com/dynamic";
    const stored_nc = cache.put(
        url_nc,
        200,
        "text/html",
        "no-cache, max-age=600",
        "\"nc1\"",
        "",
        "",
        "<h1>hi</h1>",
        1000,
    );
    check("no-cache stored", stored_nc);
    const nc_res = cache.lookup(url_nc, 1000);
    check("no-cache requires revalidation immediately", nc_res.isStale());
    check("no-cache exposes etag for validation", std.mem.eql(u8, nc_res.entry().?.etag, "\"nc1\""));
}

fn testLruByteBudgetEviction() {
    // Each entry size:
    // url ("https://a/1" = 11) + ct ("text/plain" = 10) + body (20 bytes) = 41 bytes.
    // Budget of 100 bytes holds at most 2 entries (82 bytes), evicting LRU on 3rd.
    let cache = HttpCache.init(std.heap.page_allocator, 100);
    defer cache.deinit();

    const body20 = "01234567890123456789";
    check("put /1", cache.put("https://a/1", 200, "text/plain", "max-age=60", "", "", "", body20, 100));
    check("put /2", cache.put("https://a/2", 200, "text/plain", "max-age=60", "", "", "", body20, 200));
    check("count 2", cache.entryCount() == 2);
    check("bytes 82", cache.totalBytes() == 82);

    // Touch /1 at t=300 so /2 becomes the least-recently-used entry.
    check("touch /1 fresh", cache.lookup("https://a/1", 300).isFresh());

    // Insert /3 at t=400 -> must evict /2, keeping /1 and /3.
    check("put /3", cache.put("https://a/3", 200, "text/plain", "max-age=60", "", "", "", body20, 400));
    check("count still 2", cache.entryCount() == 2);
    check("totalBytes <= 100", cache.totalBytes() <= 100);
    check("/2 evicted", cache.lookup("https://a/2", 400).isMiss());
    check("/1 retained", cache.lookup("https://a/1", 400).isFresh());
    check("/3 retained", cache.lookup("https://a/3", 400).isFresh());

    // Entry larger than max_bytes is rejected without clearing existing entries.
    const big_body = "0123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789";
    check("oversized entry rejected", !cache.put("https://a/big", 200, "text/plain", "max-age=60", "", "", "", big_body, 500));
    check("existing entries preserved after oversized put", cache.entryCount() == 2);

    // Clear resets count and totalBytes
    cache.clear();
    check("clear entryCount == 0", cache.entryCount() == 0);
    check("clear totalBytes == 0", cache.totalBytes() == 0);
}

fn main() {
    testCacheControlParsing();
    testFreshHitAndStaleRevalidation();
    testNoStoreAndNoCacheBehavior();
    testLruByteBudgetEviction();
    std.debug.print("All http_cache tests passed!\n", .{});
}
