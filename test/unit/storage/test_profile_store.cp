// test/unit/storage/test_profile_store.cp
// Unit tests for CapSurf SQLite-backed Persistent Browser Profile Store

import {
    ProfileStore,
    SameSite,
    StoredCookie,
    freeCookies,
    freeKeys,
} from "../../../src/storage/profile_store.cp";

pub fn main()! {
    const allocator = std.heap.page_allocator;
    let store = ProfileStore.openMemory()?;
    defer store.deinit();

    // ---- 1. localStorage (kv_storage) CRUD & origin isolation ----

    // Missing key returns null
    const missing = store.getItem(allocator, "https://a.example", "token")?;
    if (missing != null) return error.ExpectedNullForMissingKey;

    // Set & get across two isolated origins
    store.setItem("https://a.example", "token", "alpha-123")?;
    store.setItem("https://a.example", "theme", "dark")?;
    store.setItem("https://b.example", "token", "beta-999")?;

    const a_tok_opt = store.getItem(allocator, "https://a.example", "token")?;
    if (v := a_tok_opt) {
        defer allocator.free(v);
        if (!std.mem.eql(u8, v, "alpha-123")) return error.UnexpectedOriginAToken;
    } else {
        return error.MissingOriginAToken;
    }

    const b_tok_opt = store.getItem(allocator, "https://b.example", "token")?;
    if (v := b_tok_opt) {
        defer allocator.free(v);
        if (!std.mem.eql(u8, v, "beta-999")) return error.UnexpectedOriginBToken;
    } else {
        return error.MissingOriginBToken;
    }

    // Overwrite existing key
    store.setItem("https://a.example", "token", "alpha-updated")?;
    const a_upd_opt = store.getItem(allocator, "https://a.example", "token")?;
    if (v := a_upd_opt) {
        defer allocator.free(v);
        if (!std.mem.eql(u8, v, "alpha-updated")) return error.UnexpectedOverwrittenToken;
    } else {
        return error.MissingOverwrittenToken;
    }

    // Remove single key
    store.removeItem("https://a.example", "theme")?;
    const a_theme_opt = store.getItem(allocator, "https://a.example", "theme")?;
    if (a_theme_opt != null) return error.ExpectedRemovedKeyToBeNull;

    // Origin A still has "token", Origin B untouched
    const a_still_opt = store.getItem(allocator, "https://a.example", "token")?;
    if (v := a_still_opt) {
        defer allocator.free(v);
        if (!std.mem.eql(u8, v, "alpha-updated")) return error.TokenCorruptedAfterRemove;
    } else {
        return error.TokenLostAfterRemove;
    }

    // clearOrigin removes only Origin A's keys
    store.clearOrigin("https://a.example")?;
    const a_cleared_opt = store.getItem(allocator, "https://a.example", "token")?;
    if (a_cleared_opt != null) return error.OriginANotCleared;

    const b_after_clear_opt = store.getItem(allocator, "https://b.example", "token")?;
    if (v := b_after_clear_opt) {
        defer allocator.free(v);
        if (!std.mem.eql(u8, v, "beta-999")) return error.OriginBCorruptedAfterClearA;
    } else {
        return error.OriginBLostAfterClearA;
    }

    // ---- 2. localStorage multi-origin key listing, counting & byte quota ----

    const empty_count = store.countItems("https://empty.example")?;
    if (empty_count != 0) return error.ExpectedZeroItemsForEmptyOrigin;
    const empty_bytes = store.originBytesUsed(allocator, "https://empty.example")?;
    if (empty_bytes != 0) return error.ExpectedZeroBytesForEmptyOrigin;
    const empty_keys = store.listOriginKeys(allocator, "https://empty.example")?;
    defer freeKeys(allocator, empty_keys);
    if (empty_keys.len != 0) return error.ExpectedZeroKeysForEmptyOrigin;

    store.setItem("https://q.example", "zebra", "12345")?;     // 5 + 5 = 10 bytes
    store.setItem("https://q.example", "alpha", "hello")?;     // 5 + 5 = 10 bytes
    store.setItem("https://q.example", "mid", "世界")?;        // 3 + 6 = 9 bytes (UTF-8)
    store.setItem("https://other-q.example", "k", "value")?;   // isolated origin

    const q_count = store.countItems("https://q.example")?;
    if (q_count != 3) return error.UnexpectedOriginQCount;
    const other_q_count = store.countItems("https://other-q.example")?;
    if (other_q_count != 1) return error.UnexpectedOtherOriginQCount;

    const q_keys = store.listOriginKeys(allocator, "https://q.example")?;
    defer freeKeys(allocator, q_keys);
    if (q_keys.len != 3) return error.UnexpectedOriginQKeysLen;
    if (!std.mem.eql(u8, q_keys[0], "alpha")) return error.UnexpectedKey0;
    if (!std.mem.eql(u8, q_keys[1], "mid")) return error.UnexpectedKey1;
    if (!std.mem.eql(u8, q_keys[2], "zebra")) return error.UnexpectedKey2;

    const q_bytes = store.originBytesUsed(allocator, "https://q.example")?;
    if (q_bytes != 29) return error.UnexpectedOriginQBytes;
    const other_q_bytes = store.originBytesUsed(allocator, "https://other-q.example")?;
    if (other_q_bytes != 6) return error.UnexpectedOtherOriginQBytes;

    // Overwrite shrinks quota, remove reduces count & quota
    store.setItem("https://q.example", "zebra", "1")?;         // 5 + 1 = 6 bytes (-4)
    const q_bytes_after_upd = store.originBytesUsed(allocator, "https://q.example")?;
    if (q_bytes_after_upd != 25) return error.UnexpectedOriginQBytesAfterUpdate;

    store.removeItem("https://q.example", "mid")?;
    if (store.countItems("https://q.example")? != 2) return error.UnexpectedCountAfterRemove;
    if (store.originBytesUsed(allocator, "https://q.example")? != 16) return error.UnexpectedBytesAfterRemove;

    // ---- 3. Backwards-compatible Cookies CRUD ----

    const no_cookie = store.getCookieValue(allocator, "example.com", "/", "sid")?;
    if (no_cookie != null) return error.ExpectedNullForMissingCookie;

    store.setCookie("example.com", "/", "sid", "sess-001", 1900000000000, true, true)?;
    store.setCookie("example.com", "/admin", "sid", "admin-001", 1900000000000, true, true)?;
    store.setCookie("other.com", "/", "sid", "other-001", 0, false, false)?;

    const c_root_opt = store.getCookieValue(allocator, "example.com", "/", "sid")?;
    if (v := c_root_opt) {
        defer allocator.free(v);
        if (!std.mem.eql(u8, v, "sess-001")) return error.UnexpectedRootCookie;
    } else {
        return error.MissingRootCookie;
    }

    const c_admin_opt = store.getCookieValue(allocator, "example.com", "/admin", "sid")?;
    if (v := c_admin_opt) {
        defer allocator.free(v);
        if (!std.mem.eql(u8, v, "admin-001")) return error.UnexpectedAdminCookie;
    } else {
        return error.MissingAdminCookie;
    }

    // Overwrite cookie value
    store.setCookie("example.com", "/", "sid", "sess-002", 1950000000000, true, false)?;
    const c_upd_opt = store.getCookieValue(allocator, "example.com", "/", "sid")?;
    if (v := c_upd_opt) {
        defer allocator.free(v);
        if (!std.mem.eql(u8, v, "sess-002")) return error.UnexpectedOverwrittenCookie;
    } else {
        return error.MissingOverwrittenCookie;
    }

    // Delete root cookie without affecting /admin or other.com
    store.deleteCookie("example.com", "/", "sid")?;
    const c_del_opt = store.getCookieValue(allocator, "example.com", "/", "sid")?;
    if (c_del_opt != null) return error.ExpectedDeletedCookieToBeNull;

    const c_admin_after_opt = store.getCookieValue(allocator, "example.com", "/admin", "sid")?;
    if (v := c_admin_after_opt) {
        defer allocator.free(v);
        if (!std.mem.eql(u8, v, "admin-001")) return error.AdminCookieCorruptedAfterDelete;
    } else {
        return error.AdminCookieLostAfterDelete;
    }

    const c_other_after_opt = store.getCookieValue(allocator, "other.com", "/", "sid")?;
    if (v := c_other_after_opt) {
        defer allocator.free(v);
        if (!std.mem.eql(u8, v, "other-001")) return error.OtherCookieCorruptedAfterDelete;
    } else {
        return error.OtherCookieLostAfterDelete;
    }

    // ---- 4. RFC 6265 Cookie Attributes, Matching & Pruning ----

    const now_ms: i64 = 1700000000000;

    // Clean out previous cookies on example.com to test RFC 6265 cleanly
    store.deleteCookie("example.com", "/admin", "sid")?;

    // Non-host-only domain cookie (matches example.com and *.example.com)
    store.setCookieFull(
        ".example.com",
        "/",
        "dom_root",
        "rval",
        now_ms + 60000,
        false,
        false,
        SameSite.Lax,
        false,
        100,
        100,
    )?;

    // Non-host-only cookie on /admin (should match /admin and /admin/panel, NOT /administrator)
    store.setCookieFull(
        "example.com",
        "/admin",
        "dom_admin",
        "aval",
        0, // session cookie (never expires by timestamp)
        false,
        true,
        SameSite.Strict,
        false,
        200,
        200,
    )?;

    // Host-only cookie on app.example.com (matches ONLY app.example.com, NOT sub.app.example.com)
    store.setCookieFull(
        "app.example.com",
        "/",
        "host_only_c",
        "hval",
        now_ms + 60000,
        false,
        false,
        SameSite.None,
        true,
        50,
        50,
    )?;

    // Secure-only cookie on example.com (excluded on HTTP, included on HTTPS)
    store.setCookieFull(
        "example.com",
        "/",
        "sec_only",
        "sval",
        now_ms + 60000,
        true,
        true,
        SameSite.Strict,
        false,
        150,
        150,
    )?;

    // Expired cookie (expires_ms <= now_ms)
    store.setCookieFull(
        "example.com",
        "/",
        "old_cookie",
        "stale",
        now_ms - 1,
        false,
        false,
        SameSite.Lax,
        false,
        10,
        10,
    )?;

    // 4a. Direct StoredCookie.expired(now_ms) checks
    const session_c = StoredCookie{
        domain: allocator.dupe(u8, "a.test")?,
        path: allocator.dupe(u8, "/")?,
        name: allocator.dupe(u8, "s")?,
        value: allocator.dupe(u8, "1")?,
        expires_ms: 0,
        secure: false,
        http_only: false,
        same_site: SameSite.Lax,
        host_only: true,
        created_ms: 0,
        last_accessed_ms: 0,
    };
    let mut_session_c = session_c;
    defer mut_session_c.deinit(allocator);
    if (mut_session_c.expired(now_ms)) return error.SessionCookieMustNotExpire;

    let exp_c = StoredCookie{
        domain: allocator.dupe(u8, "a.test")?,
        path: allocator.dupe(u8, "/")?,
        name: allocator.dupe(u8, "e")?,
        value: allocator.dupe(u8, "1")?,
        expires_ms: now_ms,
        secure: false,
        http_only: false,
        same_site: SameSite.Lax,
        host_only: true,
        created_ms: 0,
        last_accessed_ms: 0,
    };
    defer exp_c.deinit(allocator);
    if (!exp_c.expired(now_ms)) return error.BoundaryCookieMustExpire;
    if (exp_c.expired(now_ms - 1)) return error.FutureCookieMustNotExpire;

    // 4b. HTTPS match on app.example.com/admin/panel (case-insensitive host)
    // Expect: dom_admin (/admin, len 6), host_only_c (/, created 50), dom_root (/, created 100), sec_only (/, created 150)
    // old_cookie must be pruned!
    const m_https = store.getMatchingCookies(allocator, "APP.EXAMPLE.COM", "/admin/panel", true, now_ms)?;
    defer freeCookies(allocator, m_https);
    if (m_https.len != 4) return error.UnexpectedHttpsMatchCount;
    if (!std.mem.eql(u8, m_https[0].name, "dom_admin")) return error.UnexpectedMatchOrder0;
    if (!std.mem.eql(u8, m_https[1].name, "host_only_c")) return error.UnexpectedMatchOrder1;
    if (!std.mem.eql(u8, m_https[2].name, "dom_root")) return error.UnexpectedMatchOrder2;
    if (!std.mem.eql(u8, m_https[3].name, "sec_only")) return error.UnexpectedMatchOrder3;

    // Verify attributes & last_accessed_ms update
    if (m_https[0].same_site != SameSite.Strict) return error.UnexpectedSameSiteStrict;
    if (m_https[1].same_site != SameSite.None) return error.UnexpectedSameSiteNone;
    if (m_https[2].same_site != SameSite.Lax) return error.UnexpectedSameSiteLax;
    if (!m_https[1].host_only) return error.ExpectedHostOnlyTrue;
    if (m_https[2].host_only) return error.ExpectedHostOnlyFalse;
    if (m_https[0].last_accessed_ms != now_ms) return error.ExpectedLastAccessedUpdated;

    // Verify old_cookie was pruned from DB
    const stale_check = store.getCookieValue(allocator, "example.com", "/", "old_cookie")?;
    if (stale_check != null) return error.ExpiredCookieNotPruned;

    // 4c. HTTP match on app.example.com/administrator (secure excluded, /admin NOT matched)
    const m_http = store.getMatchingCookies(allocator, "app.example.com", "/administrator", false, now_ms)?;
    defer freeCookies(allocator, m_http);
    if (m_http.len != 2) return error.UnexpectedHttpAdminPrefixMatchCount;
    if (!std.mem.eql(u8, m_http[0].name, "host_only_c")) return error.UnexpectedHttpMatch0;
    if (!std.mem.eql(u8, m_http[1].name, "dom_root")) return error.UnexpectedHttpMatch1;

    // 4d. Subdomain of host-only cookie: sub.app.example.com must NOT get host_only_c
    const m_sub = store.getMatchingCookies(allocator, "sub.app.example.com", "/admin", false, now_ms)?;
    defer freeCookies(allocator, m_sub);
    if (m_sub.len != 2) return error.UnexpectedSubdomainMatchCount;
    if (!std.mem.eql(u8, m_sub[0].name, "dom_admin")) return error.UnexpectedSubMatch0;
    if (!std.mem.eql(u8, m_sub[1].name, "dom_root")) return error.UnexpectedSubMatch1;

    // 4e. Evil suffix host evil-example.com must NOT match .example.com
    const m_evil = store.getMatchingCookies(allocator, "evil-example.com", "/", true, now_ms)?;
    defer freeCookies(allocator, m_evil);
    if (m_evil.len != 0) return error.EvilSuffixMustNotMatch;

    // 4f. Explicit pruneExpiredCookies(future_ms) removes all 3 timed cookies, keeps session cookies
    const pruned = store.pruneExpiredCookies(now_ms + 120000)?;
    if (pruned != 3) return error.UnexpectedPrunedCount;

    const m_after_prune = store.getMatchingCookies(allocator, "app.example.com", "/admin", true, now_ms + 120000)?;
    defer freeCookies(allocator, m_after_prune);
    if (m_after_prune.len != 1) return error.ExpectedOnlySessionCookieRemaining;
    if (!std.mem.eql(u8, m_after_prune[0].name, "dom_admin")) return error.ExpectedDomAdminSessionCookie;

    // ---- 5. session_state metadata save/restore ----

    const missing_meta = store.getMeta(allocator, "last_url")?;
    if (missing_meta != null) return error.ExpectedNullForMissingMeta;

    store.setMeta("last_url", "https://capsurf.dev/dashboard")?;
    store.setMeta("viewport", "1440x900@2")?;
    store.setMeta("profile_name", "agent-007")?;

    const url_opt = store.getMeta(allocator, "last_url")?;
    if (v := url_opt) {
        defer allocator.free(v);
        if (!std.mem.eql(u8, v, "https://capsurf.dev/dashboard")) return error.UnexpectedLastUrl;
    } else {
        return error.MissingLastUrl;
    }

    const vp_opt = store.getMeta(allocator, "viewport")?;
    if (v := vp_opt) {
        defer allocator.free(v);
        if (!std.mem.eql(u8, v, "1440x900@2")) return error.UnexpectedViewport;
    } else {
        return error.MissingViewport;
    }

    // Overwrite metadata
    store.setMeta("last_url", "https://capsurf.dev/settings")?;
    const url2_opt = store.getMeta(allocator, "last_url")?;
    if (v := url2_opt) {
        defer allocator.free(v);
        if (!std.mem.eql(u8, v, "https://capsurf.dev/settings")) return error.UnexpectedUpdatedLastUrl;
    } else {
        return error.MissingUpdatedLastUrl;
    }

    // Delete metadata
    store.deleteMeta("viewport")?;
    if (store.getMeta(allocator, "viewport")? != null) return error.ExpectedDeletedMetaToBeNull;

    // Other metadata remains intact
    const pname_opt = store.getMeta(allocator, "profile_name")?;
    if (v := pname_opt) {
        defer allocator.free(v);
        if (!std.mem.eql(u8, v, "agent-007")) return error.ProfileNameCorrupted;
    } else {
        return error.ProfileNameLost;
    }

    std.debug.print("PASS: test_profile_store\n", .{});
}
