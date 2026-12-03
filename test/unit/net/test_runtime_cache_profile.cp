// test/unit/net/test_runtime_cache_profile.cp
// Pure-CP end-to-end unit tests for BrowserProfileRuntime (`src/net/runtime_cache_profile.cp`).

import { BrowserProfileRuntime } from "../../../src/net/runtime_cache_profile.cp";
import { SameSite } from "../../../src/storage/profile_store.cp";

fn check(desc: []const u8, cond: bool) {
    if (!cond) {
        std.debug.print("Assertion failed: {s}\n", .{desc});
        @panic("test_runtime_cache_profile failure");
    }
}

fn testCookieHeaderOrderingAndFiltering()! {
    const alloc = std.heap.page_allocator;
    let rt = BrowserProfileRuntime.openMemory(64 * 1024, 64 * 1024)?;
    defer rt.deinit();

    // Empty cookie store -> empty header
    const empty_hdr = rt.buildCookieHeader(alloc, "app.example.com", "/api/v1", true, 10_000)?;
    defer alloc.free(empty_hdr);
    check("empty cookie header has len 0", empty_hdr.len == 0);

    // Insert cookies with different paths, creation times, secure flag, and expiration:
    // 1. Root path "/", created later (2000)
    rt.profile_store.setCookieFull(
        "example.com",
        "/",
        "root_late",
        "r2",
        99_999,
        false,
        false,
        SameSite.Lax,
        false,
        2000,
        2000,
    )?;
    // 2. Root path "/", created earlier (1000) -> should precede root_late
    rt.profile_store.setCookieFull(
        "example.com",
        "/",
        "root_early",
        "r1",
        99_999,
        false,
        false,
        SameSite.Lax,
        false,
        1000,
        1000,
    )?;
    // 3. Longer path "/api/v1", secure=true -> should come first on HTTPS (longest path first)
    rt.profile_store.setCookieFull(
        "app.example.com",
        "/api/v1",
        "session",
        "tok123",
        99_999,
        true,
        true,
        SameSite.Strict,
        true,
        3000,
        3000,
    )?;
    // 4. Intermediate path "/api", created at 1500
    rt.profile_store.setCookieFull(
        "example.com",
        "/api",
        "scope",
        "v1",
        99_999,
        false,
        false,
        SameSite.Lax,
        false,
        1500,
        1500,
    )?;
    // 5. Expired cookie -> must be filtered out
    rt.profile_store.setCookieFull(
        "example.com",
        "/api/v1",
        "stale",
        "old",
        5000,
        false,
        false,
        SameSite.Lax,
        false,
        500,
        500,
    )?;
    // 6. Unrelated domain -> must be filtered out
    rt.profile_store.setCookieFull(
        "other.org",
        "/",
        "other",
        "nope",
        99_999,
        false,
        false,
        SameSite.Lax,
        false,
        100,
        100,
    )?;

    // HTTPS request to app.example.com/api/v1/users at now_ms = 10_000:
    // RFC 6265 order: longer path first, then earlier creation time.
    // Expected: "Cookie: session=tok123; scope=v1; root_early=r1; root_late=r2"
    const https_hdr = rt.buildCookieHeader(alloc, "app.example.com", "/api/v1/users", true, 10_000)?;
    defer alloc.free(https_hdr);
    check(
        "HTTPS cookie header RFC 6265 order",
        std.mem.eql(u8, https_hdr, "Cookie: session=tok123; scope=v1; root_early=r1; root_late=r2"),
    );

    // Non-HTTPS request omits secure cookie `session`
    const http_hdr = rt.buildCookieHeader(alloc, "app.example.com", "/api/v1/users", false, 10_000)?;
    defer alloc.free(http_hdr);
    check(
        "HTTP cookie header excludes secure cookie",
        std.mem.eql(u8, http_hdr, "Cookie: scope=v1; root_early=r1; root_late=r2"),
    );
}

fn testHttpCacheLifecycle()! {
    let rt = BrowserProfileRuntime.openMemory(64 * 1024, 64 * 1024)?;
    defer rt.deinit();

    const url = "https://cdn.example.com/bundle.js";
    check("initial lookup is miss", rt.lookupCachedResponse(url, 1_000).isMiss());

    const stored = rt.storeHttpResponse(
        url,
        200,
        "application/javascript",
        "public, max-age=30",
        "\"etag-v1\"",
        "Wed, 21 Oct 2015 07:28:00 GMT",
        "Accept-Encoding",
        "export const x = 42;",
        1_000,
    );
    check("storeHttpResponse succeeded", stored);

    // Fresh before 1_000 + 30_000 = 31_000
    const fresh = rt.lookupCachedResponse(url, 30_999);
    check("lookup at 30_999 is fresh", fresh.isFresh());
    check("fresh body matches", std.mem.eql(u8, fresh.entry().?.body, "export const x = 42;"));

    // Stale at 31_000
    const stale = rt.lookupCachedResponse(url, 31_000);
    check("lookup at 31_000 is stale", stale.isStale());
    check("stale etag matches", std.mem.eql(u8, stale.entry().?.etag, "\"etag-v1\""));

    // 304 Not Modified refresh extends lifetime by 60s from 32_000 -> 92_000
    const refreshed = rt.applyNotModified(url, 32_000, "\"etag-v2\"", @as(u64, 60));
    check("applyNotModified succeeded", refreshed);

    const after_304 = rt.lookupCachedResponse(url, 80_000);
    check("lookup at 80_000 is fresh after 304", after_304.isFresh());
    check("304 updated etag", std.mem.eql(u8, after_304.entry().?.etag, "\"etag-v2\""));
    check("304 preserved body", std.mem.eql(u8, after_304.entry().?.body, "export const x = 42;"));

    // Stale again at 92_000
    const stale_again = rt.lookupCachedResponse(url, 92_000);
    check("lookup at 92_000 is stale again", stale_again.isStale());
}

fn testReclaimMemoryUnderPressure()! {
    const alloc = std.heap.page_allocator;
    // Budget = 4096 bytes; we will add two 64x64 RGBA images (16,384 bytes each = 32,768 bytes total).
    let rt = BrowserProfileRuntime.openMemory(64 * 1024, 4096)?;
    defer rt.deinit();

    const w: u32 = 64;
    const h: u32 = 64;
    const raw_len: usize = @as(usize, w) * @as(usize, h) * 4;
    let buf = alloc.alloc(u8, raw_len)?;
    defer alloc.free(buf);

    // Fill with compressible pattern so zlib parking shrinks resident bytes significantly.
    let idx: usize = 0;
    while (idx < raw_len) : (idx += 4) {
        buf[idx] = 0x20;
        buf[idx + 1] = 0x80;
        buf[idx + 2] = 0xC0;
        buf[idx + 3] = 0xFF;
    }

    const img0 = rt.image_pool.addImage(w, h, buf)?;
    const img1 = rt.image_pool.addImage(w, h, buf)?;
    check("two images registered", rt.image_pool.count() == 2);

    const before_bytes = rt.image_pool.totalResidentBytes();
    check("before_bytes == 32768", before_bytes == raw_len * 2);

    // Lock img0 so only img1 is eligible, then reclaim
    check("lock img0", rt.image_pool.lockImage(img0));
    const saved1 = rt.reclaimMemoryUnderPressure();
    check("saved1 > 0 after parking img1", saved1 > 0);
    check("img1 parked while img0 stays unparked", rt.image_pool.parkedCount() == 1);
    const mid_bytes = rt.image_pool.totalResidentBytes();
    check("mid_bytes < before_bytes", mid_bytes < before_bytes);

    // Unlock img0 and reclaim again -> both images parked, resident bytes shrink further
    check("unlock img0", rt.image_pool.unlockImage(img0));
    const saved2 = rt.reclaimMemoryUnderPressure();
    check("saved2 > 0 after parking img0", saved2 > 0);
    check("both images parked", rt.image_pool.parkedCount() == 2);
    const after_bytes = rt.image_pool.totalResidentBytes();
    check("after_bytes < mid_bytes", after_bytes < mid_bytes);
    check("after_bytes <= 4096 budget", after_bytes <= 4096);

    // Verify locked/unparked image pixels are still intact after parking
    check("unpark img1", rt.image_pool.unparkImage(img1));
    const px_opt = rt.image_pool.getImagePixels(img1);
    check("unparked pixels present", px_opt != null);
    check("unparked pixels match original", std.mem.eql(u8, px_opt.?, buf));
}

fn testOpenDirPersistence()! {
    const alloc = std.heap.page_allocator;
    const db_path = "/tmp/capsurf_test_runtime_cache_profile.sqlite";
    const db_path_c: cstr = "/tmp/capsurf_test_runtime_cache_profile.sqlite";
    const db_wal_c: cstr = "/tmp/capsurf_test_runtime_cache_profile.sqlite-wal";
    const db_shm_c: cstr = "/tmp/capsurf_test_runtime_cache_profile.sqlite-shm";

    // Clean any leftover file from previous runs
    * = std.c.unlink(db_path_c);
    * = std.c.unlink(db_wal_c);
    * = std.c.unlink(db_shm_c);
    defer {
        * = std.c.unlink(db_path_c);
        * = std.c.unlink(db_wal_c);
        * = std.c.unlink(db_shm_c);
    }

    {
        let rt1 = BrowserProfileRuntime.openDir(db_path, 32 * 1024, 32 * 1024)?;
        defer rt1.deinit();
        rt1.profile_store.setCookieFull(
            "persist.test",
            "/",
            "k",
            "v",
            99_999,
            true,
            false,
            SameSite.Lax,
            true,
            100,
            100,
        )?;
    }

    {
        let rt2 = BrowserProfileRuntime.openDir(db_path, 32 * 1024, 32 * 1024)?;
        defer rt2.deinit();
        const hdr = rt2.buildCookieHeader(alloc, "persist.test", "/home", true, 500)?;
        defer alloc.free(hdr);
        check("persisted cookie loaded on reopen", std.mem.eql(u8, hdr, "Cookie: k=v"));
    }
}

fn main()! {
    testCookieHeaderOrderingAndFiltering()?;
    testHttpCacheLifecycle()?;
    testReclaimMemoryUnderPressure()?;
    testOpenDirPersistence()?;
    std.debug.print("All runtime_cache_profile tests passed!\n", .{});
}
