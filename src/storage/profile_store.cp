// src/storage/profile_store.cp
// CapSurf SQLite-backed Persistent Browser Profile Store (localStorage + cookies)
// Reuses CP built-in `cap:sqlite` with prepared-statement LRU caching and RAII cleanup.

import { Database } from "cap:sqlite";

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
    "PRIMARY KEY (domain, path, name)" ++
    ");";

const SQL_SET_ITEM: []const u8 =
    "INSERT OR REPLACE INTO kv_storage (origin, key, value) VALUES (?1, ?2, ?3);";

const SQL_GET_ITEM: []const u8 =
    "SELECT value FROM kv_storage WHERE origin = ?1 AND key = ?2;";

const SQL_REMOVE_ITEM: []const u8 =
    "DELETE FROM kv_storage WHERE origin = ?1 AND key = ?2;";

const SQL_CLEAR_ORIGIN: []const u8 =
    "DELETE FROM kv_storage WHERE origin = ?1;";

const SQL_SET_COOKIE: []const u8 =
    "INSERT OR REPLACE INTO cookies " ++
    "(domain, path, name, value, expires_ms, secure, http_only) " ++
    "VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7);";

const SQL_GET_COOKIE_VALUE: []const u8 =
    "SELECT value FROM cookies WHERE domain = ?1 AND path = ?2 AND name = ?3;";

const SQL_DELETE_COOKIE: []const u8 =
    "DELETE FROM cookies WHERE domain = ?1 AND path = ?2 AND name = ?3;";

fn migrateSchema(db: Database)! {
    db.exec(SCHEMA_KV_SQL)?;
    db.exec(SCHEMA_COOKIES_SQL)?;
}

pub struct ProfileStore {
    db: Database,

    static fn openMemory(): ProfileStore! {
        let mem_db = Database.openMemory()?;
        migrateSchema(mem_db)?;
        return ProfileStore{ db: move mem_db };
    }

    static fn openFile(path: []const u8): ProfileStore! {
        let file_db = Database.openDefault(path)?;
        file_db.exec("PRAGMA journal_mode=WAL;") catch {};
        migrateSchema(file_db)?;
        return ProfileStore{ db: move file_db };
    }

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
            const copy = allocator.dupe(u8, raw)?;
            return copy;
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
        let stmt = _.db.query(SQL_SET_COOKIE)?;
        defer stmt.close();
        stmt.bindText(1, domain)?;
        stmt.bindText(2, path)?;
        stmt.bindText(3, name)?;
        stmt.bindText(4, value)?;
        stmt.bindInt(5, expires_ms)?;
        const sec_i: i64 = if (secure) 1 else 0;
        const http_i: i64 = if (http_only) 1 else 0;
        stmt.bindInt(6, sec_i)?;
        stmt.bindInt(7, http_i)?;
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
            const copy = allocator.dupe(u8, raw)?;
            return copy;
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

    fn deinit(*_) {
        _.db.close();
    }

    ~init() {
        _.deinit();
    }
}
