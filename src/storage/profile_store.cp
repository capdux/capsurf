// src/storage/profile_store.cp
// CapSurf SQLite-backed Persistent Browser Profile Store (localStorage + cookies + session_state)
// Reuses CP built-in `cap:sqlite` with prepared-statement LRU caching and RAII cleanup.

import { Database } from "cap:sqlite";
import { OwnedBytes, ManagedVec } from "cap:col";

pub type OwnedStr = []u8;

pub enum SameSite: u8 {
    None = 0,
    Lax = 1,
    Strict = 2,

    static fn fromInt(v: i64): SameSite {
        if (v == 0) return SameSite.None;
        if (v == 2) return SameSite.Strict;
        return SameSite.Lax;
    }

    fn toInt(): i64 {
        if (_ == SameSite.None) return 0;
        if (_ == SameSite.Strict) return 2;
        return 1;
    }
}

pub struct StoredCookie {
    domain: []u8,
    path: []u8,
    name: []u8,
    value: []u8,
    expires_ms: i64,
    secure: bool,
    http_only: bool,
    same_site: SameSite,
    host_only: bool,
    created_ms: i64,
    last_accessed_ms: i64,

    fn expired(now_ms: i64): bool {
        if (_.expires_ms == 0) return false;
        if (_.expires_ms < 0) return true;
        return _.expires_ms <= now_ms;
    }

    fn deinit(allocator: std.mem.Allocator) {
        // Caller-owned slice cleanup for external StoredCookie ABI.
        unsafe {
            allocator.free(_.domain);
            allocator.free(_.path);
            allocator.free(_.name);
            allocator.free(_.value);
        }
    }
}

pub fn freeCookies(allocator: std.mem.Allocator, cookies: []StoredCookie) {
    for (c of cookies) {
        c.deinit(allocator);
    }
    unsafe {
        allocator.free(cookies);
    }
}

pub fn freeKeys(allocator: std.mem.Allocator, keys: []OwnedStr) {
    unsafe {
        for (k of keys) {
            allocator.free(k);
        }
        allocator.free(keys);
    }
}

const SCHEMA_KV_SQL: []const u8 =
    "CREATE TABLE IF NOT EXISTS kv_storage (" ++
    "origin TEXT NOT NULL, " ++
    "key TEXT NOT NULL, " ++
    "value TEXT NOT NULL, " ++
    "PRIMARY KEY (origin, key)" ++
    ");";

const SCHEMA_COOKIES_SQL: []const u8 =
    "CREATE TABLE IF NOT EXISTS cookies (" ++
    "domain TEXT NOT NULL, " ++
    "path TEXT NOT NULL, " ++
    "name TEXT NOT NULL, " ++
    "value TEXT NOT NULL, " ++
    "expires_ms INTEGER NOT NULL, " ++
    "secure INTEGER NOT NULL, " ++
    "http_only INTEGER NOT NULL, " ++
    "same_site INTEGER NOT NULL DEFAULT 1, " ++
    "host_only INTEGER NOT NULL DEFAULT 1, " ++
    "created_ms INTEGER NOT NULL DEFAULT 0, " ++
    "last_accessed_ms INTEGER NOT NULL DEFAULT 0, " ++
    "PRIMARY KEY (domain, path, name)" ++
    ");";

const SCHEMA_SESSION_STATE_SQL: []const u8 =
    "CREATE TABLE IF NOT EXISTS session_state (" ++
    "key TEXT PRIMARY KEY, " ++
    "value TEXT NOT NULL" ++
    ");";

const SQL_SET_ITEM: []const u8 =
    "INSERT OR REPLACE INTO kv_storage (origin, key, value) VALUES (?1, ?2, ?3);";

const SQL_GET_ITEM: []const u8 =
    "SELECT value FROM kv_storage WHERE origin = ?1 AND key = ?2;";

const SQL_REMOVE_ITEM: []const u8 =
    "DELETE FROM kv_storage WHERE origin = ?1 AND key = ?2;";

const SQL_CLEAR_ORIGIN: []const u8 =
    "DELETE FROM kv_storage WHERE origin = ?1;";

const SQL_LIST_ORIGIN_KEYS: []const u8 =
    "SELECT key FROM kv_storage WHERE origin = ?1 ORDER BY key ASC;";

const SQL_COUNT_ITEMS: []const u8 =
    "SELECT COUNT(*) FROM kv_storage WHERE origin = ?1;";

const SQL_ORIGIN_BYTES_USED: []const u8 =
    "SELECT COALESCE(SUM(LENGTH(CAST(key AS BLOB)) + LENGTH(CAST(value AS BLOB))), 0) " ++
    "FROM kv_storage WHERE origin = ?1;";

const SQL_SET_COOKIE_FULL: []const u8 =
    "INSERT OR REPLACE INTO cookies " ++
    "(domain, path, name, value, expires_ms, secure, http_only, same_site, host_only, created_ms, last_accessed_ms) " ++
    "VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9, ?10, ?11);";

const SQL_GET_COOKIE_VALUE: []const u8 =
    "SELECT value FROM cookies WHERE domain = ?1 AND path = ?2 AND name = ?3;";

const SQL_DELETE_COOKIE: []const u8 =
    "DELETE FROM cookies WHERE domain = ?1 AND path = ?2 AND name = ?3;";

const SQL_SELECT_ALL_COOKIES: []const u8 =
    "SELECT domain, path, name, value, expires_ms, secure, http_only, " ++
    "same_site, host_only, created_ms, last_accessed_ms FROM cookies;";

const SQL_PRUNE_EXPIRED_COOKIES: []const u8 =
    "DELETE FROM cookies WHERE expires_ms != 0 AND expires_ms <= ?1;";

const SQL_TOUCH_COOKIE_ACCESS: []const u8 =
    "UPDATE cookies SET last_accessed_ms = ?1 WHERE domain = ?2 AND path = ?3 AND name = ?4;";

const SQL_SET_META: []const u8 =
    "INSERT OR REPLACE INTO session_state (key, value) VALUES (?1, ?2);";

const SQL_GET_META: []const u8 =
    "SELECT value FROM session_state WHERE key = ?1;";

const SQL_DELETE_META: []const u8 =
    "DELETE FROM session_state WHERE key = ?1;";

fn psMigrateSchema(db: Database)! {
    db.exec(SCHEMA_KV_SQL)?;
    db.exec(SCHEMA_COOKIES_SQL)?;
    db.exec(SCHEMA_SESSION_STATE_SQL)?;
    // Backwards-compatible column migrations for existing profile DBs
    db.exec("ALTER TABLE cookies ADD COLUMN same_site INTEGER NOT NULL DEFAULT 1;") catch {};
    db.exec("ALTER TABLE cookies ADD COLUMN host_only INTEGER NOT NULL DEFAULT 1;") catch {};
    db.exec("ALTER TABLE cookies ADD COLUMN created_ms INTEGER NOT NULL DEFAULT 0;") catch {};
    db.exec("ALTER TABLE cookies ADD COLUMN last_accessed_ms INTEGER NOT NULL DEFAULT 0;") catch {};
}

fn psAsciiLower(b: u8): u8 {
    if (b >= 'A' && b <= 'Z') return b + 32;
    return b;
}

fn psEqlIgnoreCase(a: []const u8, b: []const u8): bool {
    if (a.len != b.len) return false;
    let i: usize = 0;
    while (i < a.len) : (i += 1) {
        if (psAsciiLower(a[i]) != psAsciiLower(b[i])) return false;
    }
    return true;
}

fn psIsIpLiteral(host: []const u8): bool {
    if (host.len == 0) return false;
    let all_ipv4_chars = true;
    let i: usize = 0;
    while (i < host.len) : (i += 1) {
        const ch = host[i];
        if (ch == ':') return true;
        if (!((ch >= '0' && ch <= '9') || ch == '.')) {
            all_ipv4_chars = false;
        }
    }
    return all_ipv4_chars;
}

fn psDomainMatches(cookie_domain: []const u8, request_host: []const u8, host_only: bool): bool {
    if (cookie_domain.len == 0 || request_host.len == 0) return false;
    let norm_domain = cookie_domain;
    if (norm_domain.len > 0 && norm_domain[0] == '.') {
        norm_domain = norm_domain[1..norm_domain.len];
    }
    if (norm_domain.len == 0) return false;

    if (psEqlIgnoreCase(norm_domain, request_host)) return true;
    if (host_only) return false;
    if (psIsIpLiteral(request_host)) return false;

    if (request_host.len <= norm_domain.len) return false;
    const prefix_len = request_host.len - norm_domain.len;
    if (request_host[prefix_len - 1] != '.') return false;
    return psEqlIgnoreCase(request_host[prefix_len..request_host.len], norm_domain);
}

fn psPathMatches(cookie_path: []const u8, request_path: []const u8): bool {
    const c_path = if (cookie_path.len == 0) "/" else cookie_path;
    const r_path = if (request_path.len == 0) "/" else request_path;

    if (std.mem.eql(u8, c_path, r_path)) return true;
    if (r_path.len < c_path.len) return false;
    if (!std.mem.eql(u8, r_path[0..c_path.len], c_path)) return false;
    if (c_path[c_path.len - 1] == '/') return true;
    if (r_path.len > c_path.len && r_path[c_path.len] == '/') return true;
    return false;
}

fn psCookieShouldPrecede(a: StoredCookie, b: StoredCookie): bool {
    if (a.path.len != b.path.len) {
        return a.path.len > b.path.len;
    }
    return a.created_ms < b.created_ms;
}

fn psSortCookies(items: []StoredCookie) {
    if (items.len < 2) return;
    let i: usize = 1;
    while (i < items.len) : (i += 1) {
        const key = items[i];
        let j = i;
        while (j > 0 && psCookieShouldPrecede(key, items[j - 1])) {
            items[j] = items[j - 1];
            j -= 1;
        }
        items[j] = key;
    }
}

pub struct ProfileStore {
    db: Database,

    static fn openMemory(): ProfileStore! {
        let mem_db = Database.openMemory()?;
        psMigrateSchema(mem_db)?;
        return ProfileStore{ db: move mem_db };
    }

    static fn openFile(path: []const u8): ProfileStore! {
        let file_db = Database.openDefault(path)?;
        file_db.exec("PRAGMA journal_mode=WAL;") catch {};
        psMigrateSchema(file_db)?;
        return ProfileStore{ db: move file_db };
    }

    // ---- localStorage (kv_storage) ----

    fn setItem(*_, origin: []const u8, key: []const u8, value: []const u8)! {
        let stmt = _.db.query(SQL_SET_ITEM)?;
        defer stmt.close();
        stmt.bindText(1, origin)?;
        stmt.bindText(2, key)?;
        stmt.bindText(3, value)?;
        stmt.run()?;
    }

    fn getItem(*_, allocator: std.mem.Allocator, origin: []const u8, key: []const u8): (([]u8)?)! {
        let stmt = _.db.query(SQL_GET_ITEM)?;
        defer stmt.close();
        stmt.bindText(1, origin)?;
        stmt.bindText(2, key)?;
        if (stmt.step()?) {
            const raw = stmt.columnText(0);
            let copy = OwnedBytes.fromSlice(allocator, raw)?;
            return copy.toOwnedSlice();
        }
        return null;
    }

    fn removeItem(*_, origin: []const u8, key: []const u8)! {
        let stmt = _.db.query(SQL_REMOVE_ITEM)?;
        defer stmt.close();
        stmt.bindText(1, origin)?;
        stmt.bindText(2, key)?;
        stmt.run()?;
    }

    fn clearOrigin(*_, origin: []const u8)! {
        let stmt = _.db.query(SQL_CLEAR_ORIGIN)?;
        defer stmt.close();
        stmt.bindText(1, origin)?;
        stmt.run()?;
    }

    fn listOriginKeys(*_, allocator: std.mem.Allocator, origin: []const u8): ([]OwnedStr)! {
        let list = ManagedVec<OwnedStr>.init(allocator);
        errdefer {
            unsafe {
                for (k of list.items) {
                    allocator.free(k);
                }
            }
        }
        let stmt = _.db.query(SQL_LIST_ORIGIN_KEYS)?;
        defer stmt.close();
        stmt.bindText(1, origin)?;
        while (stmt.step()?) {
            const raw = stmt.columnText(0);
            let copy_buf = OwnedBytes.fromSlice(allocator, raw)?;
            const copy = copy_buf.toOwnedSlice();
            errdefer unsafe { allocator.free(copy); }
            list.push(copy)?;
        }
        return list.toOwnedSlice();
    }

    fn countItems(*_, origin: []const u8): usize! {
        let stmt = _.db.query(SQL_COUNT_ITEMS)?;
        defer stmt.close();
        stmt.bindText(1, origin)?;
        if (stmt.step()?) {
            const cnt = stmt.columnInt(0);
            if (cnt > 0) return @as(usize, @intCast(cnt));
        }
        return 0;
    }

    fn originBytesUsed(*_, allocator: std.mem.Allocator, origin: []const u8): usize! {
        * = allocator;
        let stmt = _.db.query(SQL_ORIGIN_BYTES_USED)?;
        defer stmt.close();
        stmt.bindText(1, origin)?;
        if (stmt.step()?) {
            const total = stmt.columnInt(0);
            if (total > 0) return @as(usize, @intCast(total));
        }
        return 0;
    }

    // ---- Cookies & RFC 6265 Matching ----

    fn setCookie(
        *_,
        domain: []const u8,
        path: []const u8,
        name: []const u8,
        value: []const u8,
        expires_ms: i64,
        secure: bool,
        http_only: bool,
    )! {
        _.setCookieFull(
            domain,
            path,
            name,
            value,
            expires_ms,
            secure,
            http_only,
            SameSite.Lax,
            true,
            0,
            0,
        )?;
    }

    fn setCookieFull(
        *_,
        domain: []const u8,
        path: []const u8,
        name: []const u8,
        value: []const u8,
        expires_ms: i64,
        secure: bool,
        http_only: bool,
        same_site: SameSite,
        host_only: bool,
        created_ms: i64,
        last_accessed_ms: i64,
    )! {
        let stmt = _.db.query(SQL_SET_COOKIE_FULL)?;
        defer stmt.close();
        stmt.bindText(1, domain)?;
        stmt.bindText(2, path)?;
        stmt.bindText(3, name)?;
        stmt.bindText(4, value)?;
        stmt.bindInt(5, expires_ms)?;
        const sec_i: i64 = if (secure) 1 else 0;
        const http_i: i64 = if (http_only) 1 else 0;
        const host_i: i64 = if (host_only) 1 else 0;
        stmt.bindInt(6, sec_i)?;
        stmt.bindInt(7, http_i)?;
        stmt.bindInt(8, same_site.toInt())?;
        stmt.bindInt(9, host_i)?;
        stmt.bindInt(10, created_ms)?;
        stmt.bindInt(11, last_accessed_ms)?;
        stmt.run()?;
    }

    fn getCookieValue(
        *_,
        allocator: std.mem.Allocator,
        domain: []const u8,
        path: []const u8,
        name: []const u8,
    ): (([]u8)?)! {
        let stmt = _.db.query(SQL_GET_COOKIE_VALUE)?;
        defer stmt.close();
        stmt.bindText(1, domain)?;
        stmt.bindText(2, path)?;
        stmt.bindText(3, name)?;
        if (stmt.step()?) {
            const raw = stmt.columnText(0);
            let copy = OwnedBytes.fromSlice(allocator, raw)?;
            return copy.toOwnedSlice();
        }
        return null;
    }

    fn deleteCookie(*_, domain: []const u8, path: []const u8, name: []const u8)! {
        let stmt = _.db.query(SQL_DELETE_COOKIE)?;
        defer stmt.close();
        stmt.bindText(1, domain)?;
        stmt.bindText(2, path)?;
        stmt.bindText(3, name)?;
        stmt.run()?;
    }

    fn pruneExpiredCookies(*_, now_ms: i64): usize! {
        let stmt = _.db.query(SQL_PRUNE_EXPIRED_COOKIES)?;
        defer stmt.close();
        stmt.bindInt(1, now_ms)?;
        stmt.run()?;
        const n = _.db.changes();
        if (n > 0) return @as(usize, @intCast(n));
        return 0;
    }

    fn getMatchingCookies(
        *_,
        allocator: std.mem.Allocator,
        host: []const u8,
        path: []const u8,
        is_https: bool,
        now_ms: i64,
    ): ([]StoredCookie)! {
        // Prune expired cookies first
        * = _.pruneExpiredCookies(now_ms)?;

        let list = ManagedVec<StoredCookie>.init(allocator);
        errdefer {
            for (c of list.items) {
                c.deinit(allocator);
            }
        }

        {
            let stmt = _.db.query(SQL_SELECT_ALL_COOKIES)?;
            defer stmt.close();

            while (stmt.step()?) {
                const raw_domain = stmt.columnText(0);
                const raw_path = stmt.columnText(1);
                const raw_name = stmt.columnText(2);
                const raw_value = stmt.columnText(3);
                const expires_ms = stmt.columnInt(4);
                const secure = stmt.columnInt(5) != 0;
                const http_only = stmt.columnInt(6) != 0;
                const same_site = SameSite.fromInt(stmt.columnInt(7));
                const host_only = stmt.columnInt(8) != 0;
                const created_ms = stmt.columnInt(9);
                const last_accessed_ms = stmt.columnInt(10);

                if (secure && !is_https) continue;
                if (expires_ms < 0 || (expires_ms > 0 && expires_ms <= now_ms)) continue;
                if (!psDomainMatches(raw_domain, host, host_only)) continue;
                if (!psPathMatches(raw_path, path)) continue;

                let d_buf = OwnedBytes.fromSlice(allocator, raw_domain)?;
                const d_copy = d_buf.toOwnedSlice();
                errdefer unsafe { allocator.free(d_copy); }
                let p_buf = OwnedBytes.fromSlice(allocator, raw_path)?;
                const p_copy = p_buf.toOwnedSlice();
                errdefer unsafe { allocator.free(p_copy); }
                let n_buf = OwnedBytes.fromSlice(allocator, raw_name)?;
                const n_copy = n_buf.toOwnedSlice();
                errdefer unsafe { allocator.free(n_copy); }
                let v_buf = OwnedBytes.fromSlice(allocator, raw_value)?;
                const v_copy = v_buf.toOwnedSlice();
                errdefer unsafe { allocator.free(v_copy); }

                const effective_access: i64 = if (now_ms > 0) now_ms else last_accessed_ms;
                list.push(StoredCookie{
                    domain: d_copy,
                    path: p_copy,
                    name: n_copy,
                    value: v_copy,
                    expires_ms: expires_ms,
                    secure: secure,
                    http_only: http_only,
                    same_site: same_site,
                    host_only: host_only,
                    created_ms: created_ms,
                    last_accessed_ms: effective_access,
                })?;
            }
        }

        // Update last_accessed_ms for matched cookies
        if (now_ms > 0 && list.items.len > 0) {
            for (c of list.items) {
                let upd = _.db.query(SQL_TOUCH_COOKIE_ACCESS)?;
                defer upd.close();
                upd.bindInt(1, now_ms)?;
                upd.bindText(2, c.domain)?;
                upd.bindText(3, c.path)?;
                upd.bindText(4, c.name)?;
                upd.run()?;
            }
        }

        psSortCookies(list.items);
        return list.toOwnedSlice();
    }

    // ---- Session Persistence Metadata (session_state) ----

    fn setMeta(*_, key: []const u8, value: []const u8)! {
        let stmt = _.db.query(SQL_SET_META)?;
        defer stmt.close();
        stmt.bindText(1, key)?;
        stmt.bindText(2, value)?;
        stmt.run()?;
    }

    fn getMeta(*_, allocator: std.mem.Allocator, key: []const u8): (([]u8)?)! {
        let stmt = _.db.query(SQL_GET_META)?;
        defer stmt.close();
        stmt.bindText(1, key)?;
        if (stmt.step()?) {
            const raw = stmt.columnText(0);
            let copy = OwnedBytes.fromSlice(allocator, raw)?;
            return copy.toOwnedSlice();
        }
        return null;
    }

    fn deleteMeta(*_, key: []const u8)! {
        let stmt = _.db.query(SQL_DELETE_META)?;
        defer stmt.close();
        stmt.bindText(1, key)?;
        stmt.run()?;
    }

    fn deinit(*_) {
        _.db.close();
    }

    ~init() {
        _.deinit();
    }
}
