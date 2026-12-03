// test/unit/storage/test_profile_store.cp
// Unit tests for CapSurf SQLite-backed Persistent Browser Profile Store

import { ProfileStore } from "../../../src/storage/profile_store.cp";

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

    // ---- 2. Cookies CRUD (set, get, overwrite, path/domain isolation, delete) ----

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

    std.debug.print("PASS: test_profile_store\n", .{});
}
