// src/net/cookies.cp
// CapSurf RFC 6265 CookieJar Engine & CDP Network Interceptor
// Implements secure origin validation, eTLD+1 domain bounds, prefix invariants,
// SameSite context checks, and HttpOnly shadow protection.

import { isIpHost, isPublicSuffix, siteKey, schemefulSite } from "./public_suffix.cp";
import { OwnedBytes, ManagedVec } from "cap:col";

@c {
    fn time(t: *!?): c_long;
}

pub const MAX_COOKIE_BYTES: usize = 4096;
pub const MAX_COOKIES_PER_HOST: usize = 180;
pub const MAX_COOKIES_TOTAL: usize = 3000;
pub const MILLISECONDS_PER_SECOND: i64 = 1000;

pub enum SameSite {
    Strict,
    Lax,
    None,
}

pub struct CookieEntry {
    name: []const u8 = "",
    value: []const u8 = "",
    host: []const u8 = "",
    path: []const u8 = "/",
    secure: bool = false,
    http_only: bool = false,
    same_site: SameSite? = null,
    host_only: bool = false,
    expires_at: i64? = null,
    created_at: i64 = 0,
    priority: []const u8 = "Medium",
    source_scheme: []const u8 = "Unset",
    source_port: i32 = -1,
}

pub struct RequestContext {
    initiator_origin: []const u8 = "",
    top_level: bool = false,
    method: []const u8 = "GET",
}

pub struct CdpCookie {
    name: []const u8 = "",
    value: []const u8 = "",
    domain: []const u8 = "",
    path: []const u8 = "/",
    expires: f64 = -1.0,
    size: usize = 0,
    http_only: bool = false,
    secure: bool = false,
    session: bool = false,
    same_site: []const u8 = "",
    priority: []const u8 = "Medium",
    source_scheme: []const u8 = "Unset",
    source_port: i32 = -1,
}

pub struct UrlParts {
    host: []const u8 = "",
    path: []const u8 = "/",
    secure: bool = false,
    trustworthy: bool = false,
    source_scheme: []const u8 = "Unset",
    source_port: i32 = -1,
}

fn startsWithIgnoreCase(s: []const u8, prefix: []const u8): bool {
    if (s.len < prefix.len) return false;
    return std.ascii.eqlIgnoreCase(s[0..prefix.len], prefix);
}

fn endsWithIgnoreCase(s: []const u8, suffix: []const u8): bool {
    if (s.len < suffix.len) return false;
    return std.ascii.eqlIgnoreCase(s[s.len - suffix.len..], suffix);
}

pub fn isTrustworthy(host: []const u8, secure: bool): bool {
    if (secure) return true;
    if (std.ascii.eqlIgnoreCase(host, "localhost") || endsWithIgnoreCase(host, ".localhost")) return true;
    if (std.mem.eql(u8, host, "[::1]") || std.mem.eql(u8, host, "::1")) return true;
    if (std.mem.startsWith(u8, host, "127.")) return true;
    return false;
}

pub fn parseUrlParts(url_str: []const u8): UrlParts? {
    let secure = false;
    let source_scheme: []const u8 = "Unset";
    let default_port: i32 = -1;
    let rest: []const u8 = "";
    if (std.mem.startsWith(u8, url_str, "https://")) {
        secure = true;
        source_scheme = "Secure";
        default_port = 443;
        rest = url_str[8..];
    } else if (std.mem.startsWith(u8, url_str, "http://")) {
        secure = false;
        source_scheme = "NonSecure";
        default_port = 80;
        rest = url_str[7..];
    } else {
        return null;
    }

    let host_end: usize = 0;
    if (rest.len > 0 && rest[0] == '[') {
        while (host_end < rest.len && rest[host_end] != ']') : (host_end += 1) {}
        if (host_end < rest.len && rest[host_end] == ']') host_end += 1;
    } else {
        while (host_end < rest.len) : (host_end += 1) {
            const ch = rest[host_end];
            if (ch == '/' || ch == ':' || ch == '?' || ch == '#') break;
        }
    }
    const host = rest[0..host_end];
    if (host.len == 0) return null;

    let cursor = host_end;
    let source_port: i32 = default_port;
    if (cursor < rest.len && rest[cursor] == ':') {
        cursor += 1;
        const port_start = cursor;
        while (cursor < rest.len && rest[cursor] >= '0' && rest[cursor] <= '9') : (cursor += 1) {}
        if (cursor > port_start) {
            source_port = std.fmt.parseInt(i32, rest[port_start..cursor], 10) catch default_port;
        }
    }

    let path: []const u8 = "/";
    if (cursor < rest.len && rest[cursor] == '/') {
        let path_end = cursor;
        while (path_end < rest.len) : (path_end += 1) {
            const ch = rest[path_end];
            if (ch == '?' || ch == '#') break;
        }
        path = rest[cursor..path_end];
    }

    return UrlParts {
        host: host,
        path: path,
        secure: secure,
        trustworthy: isTrustworthy(host, secure),
        source_scheme: source_scheme,
        source_port: source_port,
    };
}

// RFC 6265 5.1.4: the directory of the request path, "/" at the top level.
pub fn defaultPath(request_path: []const u8): []const u8 {
    if (request_path.len == 0 || request_path[0] != '/') return "/";
    if (slash := std.mem.lastIndexOfScalar(u8, request_path, '/')) {
        return if (slash == 0) "/" else request_path[0..slash];
    }
    return "/";
}

pub fn pathMatches(cookie_path: []const u8, request_path: []const u8): bool {
    if (std.mem.eql(u8, cookie_path, request_path)) return true;
    if (std.mem.startsWith(u8, request_path, cookie_path)) {
        if (cookie_path.len > 0 && cookie_path[cookie_path.len - 1] == '/') return true;
        if (request_path.len > cookie_path.len && request_path[cookie_path.len] == '/') return true;
    }
    return false;
}

pub fn domainMatches(cookie_host: []const u8, host: []const u8): bool {
    if (cookie_host.len == 0 || host.len == 0) return false;
    if (std.ascii.eqlIgnoreCase(cookie_host, host)) return true;
    if (host.len > cookie_host.len + 1) {
        const suffix = host[host.len - cookie_host.len..];
        const dot = host[host.len - cookie_host.len - 1];
        if (dot == '.' && std.ascii.eqlIgnoreCase(suffix, cookie_host)) return true;
    }
    return false;
}

pub fn resolveDomain(claimed: []const u8, host: []const u8): ([]const u8)? {
    let raw = claimed;
    if (raw.len > 0 && raw[0] == '.') raw = raw[1..];
    if (raw.len > 0 && raw[raw.len - 1] == '.') raw = raw[0..raw.len - 1];
    if (raw.len == 0) return null;
    if (std.ascii.eqlIgnoreCase(raw, host)) return raw;
    if (isIpHost(host)) return null;

    for (ch of raw) {
        if (ch == '/' || ch == '\\' || ch == ' ' || ch == ':' || ch == '@' || ch == '?' || ch == '#' || ch == '%' || ch == '[' || ch == ']') {
            return null;
        }
    }

    if (isIpHost(raw) || !domainMatches(raw, host) || isPublicSuffix(raw)) return null;
    return raw;
}

fn isValidCookieName(s: []const u8): bool {
    if (s.len == 0) return false;
    for (ch of s) {
        if (ch < 0x21 || ch > 0x7e) return false;
        if (ch == '(' || ch == ')' || ch == ',' || ch == '/') return false;
        if (ch >= ':' && ch <= '@') return false;
        if (ch == '[' || ch == '\\' || ch == ']') return false;
        if (ch == '{' || ch == '}') return false;
        if (ch == '"') return false;
    }
    return true;
}

fn isValidCookieValue(s: []const u8): bool {
    let v = s;
    if (v.len >= 2 && v[0] == '"' && v[v.len - 1] == '"') {
        v = v[1..v.len - 1];
    }
    for (ch of v) {
        if (ch < 0x20 || ch > 0x7e) return false;
        if (ch == '"' || ch == ',' || ch == ';' || ch == '\\') return false;
    }
    return true;
}

fn parseMonth3(s: []const u8): i64? {
    if (s.len < 3) return null;
    const m = s[0..3];
    if (std.ascii.eqlIgnoreCase(m, "jan")) return 1;
    if (std.ascii.eqlIgnoreCase(m, "feb")) return 2;
    if (std.ascii.eqlIgnoreCase(m, "mar")) return 3;
    if (std.ascii.eqlIgnoreCase(m, "apr")) return 4;
    if (std.ascii.eqlIgnoreCase(m, "may")) return 5;
    if (std.ascii.eqlIgnoreCase(m, "jun")) return 6;
    if (std.ascii.eqlIgnoreCase(m, "jul")) return 7;
    if (std.ascii.eqlIgnoreCase(m, "aug")) return 8;
    if (std.ascii.eqlIgnoreCase(m, "sep")) return 9;
    if (std.ascii.eqlIgnoreCase(m, "oct")) return 10;
    if (std.ascii.eqlIgnoreCase(m, "nov")) return 11;
    if (std.ascii.eqlIgnoreCase(m, "dec")) return 12;
    return null;
}

fn daysFromCivil(y_in: i64, m: i64, d: i64): i64 {
    const y = if (m <= 2) y_in - 1 else y_in;
    const era = @divFloor(y, 400);
    const yoe = y - era * 400;
    const doy = @divFloor(153 * (m + (if (m > 2) @as(i64, -3) else @as(i64, 9))) + 2, 5) + d - 1;
    const doe = yoe * 365 + @divFloor(yoe, 4) - @divFloor(yoe, 100) + doy;
    return era * 146097 + doe - 719468;
}

fn parseHttpDateMs(raw: []const u8): i64? {
    let s = std.mem.trim(u8, raw, " \t\r\n");
    if (s.len == 0) return null;

    if (comma := std.mem.indexOfScalar(u8, s, ',')) {
        s = std.mem.trim(u8, s[comma + 1 ..], " \t");
    }

    let toks: [8][]const u8 = [""; 8];
    let tok_count: usize = 0;
    let i: usize = 0;
    while (i < s.len && tok_count < 8) {
        while (i < s.len && (s[i] == ' ' || s[i] == '\t' || s[i] == '-' || s[i] == ':')) : (i += 1) {}
        if (i >= s.len) break;
        const start = i;
        while (i < s.len && s[i] != ' ' && s[i] != '\t' && s[i] != '-' && s[i] != ':') : (i += 1) {}
        toks[tok_count] = s[start..i];
        tok_count += 1;
    }

    if (tok_count < 6) return null;

    let day: i64 = 0;
    let mon: i64 = 0;
    let year: i64 = 0;
    let hh: i64 = 0;
    let mm: i64 = 0;
    let ss: i64 = 0;

    if (m0 := parseMonth3(toks[0])) {
        // asctime: Jan 01 00:00:00 1970 (or after skipping weekday)
        mon = m0;
        day = std.fmt.parseInt(i64, toks[1], 10) catch return null;
        hh = std.fmt.parseInt(i64, toks[2], 10) catch return null;
        mm = std.fmt.parseInt(i64, toks[3], 10) catch return null;
        ss = std.fmt.parseInt(i64, toks[4], 10) catch return null;
        year = std.fmt.parseInt(i64, toks[5], 10) catch return null;
    } else if (m1 := parseMonth3(toks[1])) {
        // RFC 1123 / RFC 850: 01 Jan 1970 00:00:00 GMT
        day = std.fmt.parseInt(i64, toks[0], 10) catch return null;
        mon = m1;
        year = std.fmt.parseInt(i64, toks[2], 10) catch return null;
        hh = std.fmt.parseInt(i64, toks[3], 10) catch return null;
        mm = std.fmt.parseInt(i64, toks[4], 10) catch return null;
        ss = std.fmt.parseInt(i64, toks[5], 10) catch return null;
    } else if (tok_count >= 7) {
        // asctime with weekday without comma: Thu Jan 01 00:00:00 1970
        const m1b = parseMonth3(toks[1]);
        if (m1b == null) return null;
        mon = m1b.?;
        day = std.fmt.parseInt(i64, toks[2], 10) catch return null;
        hh = std.fmt.parseInt(i64, toks[3], 10) catch return null;
        mm = std.fmt.parseInt(i64, toks[4], 10) catch return null;
        ss = std.fmt.parseInt(i64, toks[5], 10) catch return null;
        year = std.fmt.parseInt(i64, toks[6], 10) catch return null;
    } else {
        return null;
    }

    if (year >= 0 && year <= 69) {
        year += 2000;
    } else if (year >= 70 && year <= 99) {
        year += 1900;
    }
    if (year < 1601 || mon < 1 || mon > 12 || day < 1 || day > 31) return null;
    if (hh < 0 || hh > 23 || mm < 0 || mm > 59 || ss < 0 || ss > 59) return null;

    const days = daysFromCivil(year, mon, day);
    const secs = days * 86400 + hh * 3600 + mm * 60 + ss;
    return secs * MILLISECONDS_PER_SECOND;
}

pub struct ParsedSetCookie {
    name: []const u8 = "",
    value: []const u8 = "",
    domain: []const u8 = "",
    has_domain: bool = false,
    path: []const u8 = "",
    has_path: bool = false,
    secure: bool = false,
    http_only: bool = false,
    same_site: SameSite? = null,
    has_same_site: bool = false,
    max_age: i64? = null,
    has_max_age: bool = false,
    expires: []const u8 = "",
}

pub fn parseSetCookie(raw: []const u8): ParsedSetCookie? {
    if (raw.len == 0) return null;
    let it = std.mem.splitScalar(u8, raw, ';');
    const first_opt = it.next();
    if (first_opt == null) return null;
    const first = std.mem.trim(u8, first_opt.?, " \t");
    const eq = std.mem.indexOfScalar(u8, first, '=');
    if (eq == null) return null;

    const name = std.mem.trim(u8, first[0..eq.?], " \t");
    const val = std.mem.trim(u8, first[eq.? + 1..], " \t");
    if (!isValidCookieName(name) || !isValidCookieValue(val)) return null;

    let res = ParsedSetCookie {
        name: name,
        value: val,
    };

    while (seg := it.next()) {
        const s = std.mem.trim(u8, seg, " \t");
        if (s.len == 0) continue;
        const attr_eq = std.mem.indexOfScalar(u8, s, '=');
        let attr_name = s;
        let attr_val: []const u8 = "";
        if (attr_eq != null) {
            attr_name = std.mem.trim(u8, s[0..attr_eq.?], " \t");
            attr_val = std.mem.trim(u8, s[attr_eq.? + 1..], " \t");
        }

        if (std.ascii.eqlIgnoreCase(attr_name, "domain")) {
            res.domain = attr_val;
            res.has_domain = true;
        } else if (std.ascii.eqlIgnoreCase(attr_name, "path")) {
            res.path = attr_val;
            res.has_path = true;
        } else if (std.ascii.eqlIgnoreCase(attr_name, "secure")) {
            res.secure = true;
        } else if (std.ascii.eqlIgnoreCase(attr_name, "httponly")) {
            res.http_only = true;
        } else if (std.ascii.eqlIgnoreCase(attr_name, "samesite")) {
            res.has_same_site = true;
            if (std.ascii.eqlIgnoreCase(attr_val, "strict")) {
                res.same_site = SameSite.Strict;
            } else if (std.ascii.eqlIgnoreCase(attr_val, "lax")) {
                res.same_site = SameSite.Lax;
            } else if (std.ascii.eqlIgnoreCase(attr_val, "none")) {
                res.same_site = SameSite.None;
            }
        } else if (std.ascii.eqlIgnoreCase(attr_name, "max-age")) {
            const parsed_age = std.fmt.parseInt(i64, attr_val, 10) catch 0;
            res.max_age = parsed_age;
            res.has_max_age = true;
        } else if (std.ascii.eqlIgnoreCase(attr_name, "expires")) {
            res.expires = attr_val;
        }
    }

    return res;
}

pub struct CookieJar {
    allocator: std.mem.Allocator = std.heap.page_allocator,
    entries: ManagedVec<CookieEntry> = ManagedVec<CookieEntry>.init(std.heap.page_allocator),
    clock_skew_ms: i64 = 0,
    seq: i64 = 0,

    static fn init(allocator: std.mem.Allocator): CookieJar {
        return CookieJar {
            allocator: allocator,
            entries: ManagedVec<CookieEntry>.init(allocator),
            clock_skew_ms: 0,
            seq: 0,
        };
    }

    fn deinit(*_) {
        for (ck of _.entries.items) {
            unsafe {
                if (ck.name.len > 0) _.allocator.free(ck.name);
                if (ck.value.len > 0) _.allocator.free(ck.value);
                if (ck.host.len > 0) _.allocator.free(ck.host);
                if (ck.path.len > 0) _.allocator.free(ck.path);
            }
        }
        _.entries.deinit();
    }

    fn now(): i64 {
        const t: i64 = @intCast(time(null));
        return t * 1000 + _.clock_skew_ms;
    }

    fn purgeExpired(*_) {
        const cur_now = _.now();
        let i: usize = 0;
        while (i < _.entries.items.len) {
            const ck = &_.entries.items[i];
            if (ck.expires_at != null && ck.expires_at.? <= cur_now) {
                unsafe {
                    if (ck.name.len > 0) _.allocator.free(ck.name);
                    if (ck.value.len > 0) _.allocator.free(ck.value);
                    if (ck.host.len > 0) _.allocator.free(ck.host);
                    if (ck.path.len > 0) _.allocator.free(ck.path);
                }
                * = _.entries.swapRemove(i);
            } else {
                i += 1;
            }
        }
    }

    fn getAll(*_): []CookieEntry {
        _.purgeExpired();
        return _.entries.items;
    }

    fn store(
        *_,
        url_str: []const u8,
        raw_header: []const u8,
        from_script: bool,
        ctx: (*const RequestContext)?,
    ): CookieEntry? {
        const parts = parseUrlParts(url_str) orelse return null;
        const parsed = parseSetCookie(raw_header) orelse return null;

        let host = parts.host;
        let host_only = true;
        if (parsed.has_domain && parsed.domain.len > 0) {
            const resolved = resolveDomain(parsed.domain, parts.host) orelse return null;
            host = resolved;
            host_only = isPublicSuffix(resolved);
        }

        // RFC 6265 5.2.4: a Path attribute that is missing, empty or does not start
        // with "/" leaves the cookie on the request's default-path (5.1.4).
        const cookie_path: []const u8 = if (parsed.has_path && parsed.path.len > 0 && parsed.path[0] == '/')
            parsed.path
        else
            defaultPath(parts.path);

        // Prefix invariants (RFC 6265bis, case-insensitive)
        if (startsWithIgnoreCase(parsed.name, "__Secure-")) {
            if (!parsed.secure || !parts.trustworthy) return null;
        }
        if (startsWithIgnoreCase(parsed.name, "__Host-Http-")) {
            if (!parsed.secure || !parts.trustworthy) return null;
            if (!parsed.http_only || from_script) return null;
            if (parsed.has_domain && parsed.domain.len > 0) return null;
            // The Path attribute itself must be "/"; a default path of "/" does not count.
            if (!parsed.has_path || !std.mem.eql(u8, parsed.path, "/")) return null;
        } else if (startsWithIgnoreCase(parsed.name, "__Host-")) {
            if (!parsed.secure || !parts.trustworthy) return null;
            if (parsed.has_domain && parsed.domain.len > 0) return null;
            // The Path attribute itself must be "/"; a default path of "/" does not count.
            if (!parsed.has_path || !std.mem.eql(u8, parsed.path, "/")) return null;
        } else if (startsWithIgnoreCase(parsed.name, "__Http-")) {
            if (!parsed.secure || !parts.trustworthy) return null;
            if (!parsed.http_only || from_script) return null;
        }

        if (parsed.secure && !parts.trustworthy) return null;

        // SameSite=None requires Secure
        if (parsed.has_same_site && parsed.same_site == SameSite.None && !parsed.secure) {
            return null;
        }

        // Cross-site top-level write check
        if (ctx != null && !ctx.?.top_level && parsed.same_site != SameSite.None) {
            if (ctx.?.initiator_origin.len > 0) {
                let s1_buf: [256]u8 = [0; 256];
                let s2_buf: [256]u8 = [0; 256];
                const s1 = schemefulSite(ctx.?.initiator_origin, s1_buf[0..256]);
                const s2 = schemefulSite(url_str, s2_buf[0..256]);
                if (s1 == null || s2 == null || !std.mem.eql(u8, s1.?, s2.?)) return null;
            }
        }

        let is_http_only = parsed.http_only;
        if (from_script) is_http_only = false;

        // Check if script write shadows an HttpOnly cookie
        if (from_script) {
            for (ck of _.entries.items) {
                if (std.mem.eql(u8, ck.name, parsed.name) && ck.http_only) {
                    if (host_only) {
                        const reaches = if (ck.host_only) std.ascii.eqlIgnoreCase(ck.host, host) else domainMatches(ck.host, host);
                        if (reaches) return null;
                    } else {
                        const reaches = if (ck.host_only) domainMatches(host, ck.host) else (domainMatches(host, ck.host) || domainMatches(ck.host, host));
                        if (reaches) return null;
                    }
                }
            }
        }

        // Non-trustworthy origin cannot overwrite secure cookie
        if (!parts.trustworthy) {
            for (ck of _.entries.items) {
                if (ck.secure && std.mem.eql(u8, ck.name, parsed.name)) {
                    if (domainMatches(ck.host, host) || domainMatches(host, ck.host)) {
                        if (pathMatches(ck.path, cookie_path)) return null;
                    }
                }
            }
        }

        // Calculate expires_at (Max-Age takes precedence over Expires per RFC 6265)
        let expires_at: i64? = null;
        if (parsed.has_max_age) {
            if (parsed.max_age.? <= 0) {
                // Immediate removal of existing cookie
                * = _.remove(parsed.name, "", host, cookie_path);
                return CookieEntry {
                    name: parsed.name,
                    value: parsed.value,
                    host: host,
                    path: cookie_path,
                    secure: parsed.secure,
                    http_only: is_http_only,
                    same_site: parsed.same_site,
                    host_only: host_only,
                    expires_at: _.now() - 1000,
                    created_at: _.now(),
                    priority: "Medium",
                    source_scheme: parts.source_scheme,
                    source_port: parts.source_port,
                };
            } else {
                expires_at = _.now() + parsed.max_age.? * MILLISECONDS_PER_SECOND;
            }
        } else if (parsed.expires.len > 0) {
            if (exp_ms := parseHttpDateMs(parsed.expires)) {
                if (exp_ms <= _.now()) {
                    * = _.remove(parsed.name, "", host, cookie_path);
                    return CookieEntry {
                        name: parsed.name,
                        value: parsed.value,
                        host: host,
                        path: cookie_path,
                        secure: parsed.secure,
                        http_only: is_http_only,
                        same_site: parsed.same_site,
                        host_only: host_only,
                        expires_at: exp_ms,
                        created_at: _.now(),
                        priority: "Medium",
                        source_scheme: parts.source_scheme,
                        source_port: parts.source_port,
                    };
                } else {
                    expires_at = exp_ms;
                }
            }
        }

        // Check entry size
        if (parsed.name.len + parsed.value.len + cookie_path.len > MAX_COOKIE_BYTES) {
            return null;
        }

        // CookieEntry is a POD value type shared across CDP/HTTP callers; heap-owned
        // slices are allocated and freed by CookieJar inside unsafe blocks.
        const d_name = unsafe { _.allocator.dupe(u8, parsed.name) } catch return null;
        const d_val = unsafe { _.allocator.dupe(u8, parsed.value) } catch {
            unsafe { _.allocator.free(d_name); }
            return null;
        };
        let d_host = unsafe { _.allocator.dupe(u8, host) } catch {
            unsafe {
                _.allocator.free(d_name);
                _.allocator.free(d_val);
            }
            return null;
        };
        let hi: usize = 0;
        while (hi < d_host.len) : (hi += 1) {
            d_host[hi] = std.ascii.toLower(d_host[hi]);
        }
        const d_path = unsafe { _.allocator.dupe(u8, cookie_path) } catch {
            unsafe {
                _.allocator.free(d_name);
                _.allocator.free(d_val);
                _.allocator.free(d_host);
            }
            return null;
        };

        _.seq += 1;
        const entry = CookieEntry {
            name: d_name,
            value: d_val,
            host: d_host,
            path: d_path,
            secure: parsed.secure,
            http_only: is_http_only,
            same_site: parsed.same_site,
            host_only: host_only,
            expires_at: expires_at,
            created_at: _.seq,
            priority: "Medium",
            source_scheme: parts.source_scheme,
            source_port: parts.source_port,
        };

        // Update or insert
        let found = false;
        let i: usize = 0;
        while (i < _.entries.items.len) : (i += 1) {
            const ex = &_.entries.items[i];
            if (std.mem.eql(u8, ex.name, entry.name) &&
                std.mem.eql(u8, ex.path, entry.path) &&
                std.ascii.eqlIgnoreCase(ex.host, entry.host) &&
                ex.host_only == entry.host_only)
            {
                if (from_script && ex.http_only) {
                    unsafe {
                        _.allocator.free(d_name);
                        _.allocator.free(d_val);
                        _.allocator.free(d_host);
                        _.allocator.free(d_path);
                    }
                    return null;
                }
                const old_created = ex.created_at;
                unsafe {
                    if (ex.name.len > 0) _.allocator.free(ex.name);
                    if (ex.value.len > 0) _.allocator.free(ex.value);
                    if (ex.host.len > 0) _.allocator.free(ex.host);
                    if (ex.path.len > 0) _.allocator.free(ex.path);
                }
                _.entries.items[i] = entry;
                _.entries.items[i].created_at = old_created;
                found = true;
                break;
            }
        }

        if (!found) {
            if (_.entries.items.len >= MAX_COOKIES_TOTAL) {
                _.purgeExpired();
            }
            if (_.entries.items.len >= MAX_COOKIES_TOTAL) {
                unsafe {
                    _.allocator.free(d_name);
                    _.allocator.free(d_val);
                    _.allocator.free(d_host);
                    _.allocator.free(d_path);
                }
                return null;
            }
            _.entries.push(entry) catch {
                unsafe {
                    _.allocator.free(d_name);
                    _.allocator.free(d_val);
                    _.allocator.free(d_host);
                    _.allocator.free(d_path);
                }
                return null;
            };
        }

        return entry;
    }

    fn setFromHeader(*_, url_str: []const u8, set_cookie_header: []const u8, ctx: (*const RequestContext)?): CookieEntry? {
        return _.store(url_str, set_cookie_header, false, ctx);
    }

    fn setFromDocumentCookie(*_, url_str: []const u8, raw: []const u8): CookieEntry? {
        return _.store(url_str, raw, true, null);
    }

    fn cookieHeaderForUrl(*_, url_str: []const u8, ctx: (*const RequestContext)?, allocator: std.mem.Allocator): ([]const u8)? {
        const parts = parseUrlParts(url_str) orelse return null;
        _.purgeExpired();

        const cur_now = _.now();
        let matched: [64]CookieEntry = [CookieEntry{} ; 64];
        let match_count: usize = 0;

        for (ck of _.entries.items) {
            if (ck.expires_at != null && ck.expires_at.? <= cur_now) continue;
            const host_ok = if (ck.host_only) std.ascii.eqlIgnoreCase(ck.host, parts.host) else domainMatches(ck.host, parts.host);
            if (!host_ok) continue;
            if (ck.secure && !parts.trustworthy) continue;
            if (!pathMatches(ck.path, parts.path)) continue;

            // RFC 6265bis SameSite enforcement
            if (ctx != null && ctx.?.initiator_origin.len > 0) {
                let s1_buf: [256]u8 = [0; 256];
                let s2_buf: [256]u8 = [0; 256];
                const s1 = schemefulSite(ctx.?.initiator_origin, s1_buf[0..256]);
                const s2 = schemefulSite(url_str, s2_buf[0..256]);
                const is_same_site = (s1 != null && s2 != null && std.mem.eql(u8, s1.?, s2.?));
                if (!is_same_site) {
                    if (ck.same_site == SameSite.Strict) continue;
                    if (ck.same_site == SameSite.Lax || ck.same_site == null) {
                        const is_safe_method = std.ascii.eqlIgnoreCase(ctx.?.method, "GET") ||
                            std.ascii.eqlIgnoreCase(ctx.?.method, "HEAD") ||
                            std.ascii.eqlIgnoreCase(ctx.?.method, "OPTIONS") ||
                            std.ascii.eqlIgnoreCase(ctx.?.method, "TRACE");
                        if (!ctx.?.top_level || !is_safe_method) continue;
                    }
                }
            }

            if (match_count < matched.len) {
                matched[match_count] = ck;
                match_count += 1;
            }
        }

        if (match_count == 0) return null;

        // Sort: longer path first, then older created_at
        let s: usize = 0;
        while (s < match_count) : (s += 1) {
            let min_idx = s;
            let k = s + 1;
            while (k < match_count) : (k += 1) {
                if (matched[k].path.len > matched[min_idx].path.len) {
                    min_idx = k;
                } else if (matched[k].path.len == matched[min_idx].path.len && matched[k].created_at < matched[min_idx].created_at) {
                    min_idx = k;
                }
            }
            if (min_idx != s) {
                const tmp = matched[s];
                matched[s] = matched[min_idx];
                matched[min_idx] = tmp;
            }
        }

        // Format name=value; name2=value2
        let out = OwnedBytes.init(allocator);
        let idx: usize = 0;
        while (idx < match_count) : (idx += 1) {
            if (idx > 0) out.appendSlice("; ") catch return null;
            out.appendSlice(matched[idx].name) catch return null;
            out.appendByte('=') catch return null;
            out.appendSlice(matched[idx].value) catch return null;
        }
        return out.toOwnedSlice() catch null;
    }

    fn documentCookieString(*_, url_str: []const u8, allocator: std.mem.Allocator): []const u8 {
        const parts = parseUrlParts(url_str) orelse return "";
        _.purgeExpired();

        const cur_now = _.now();
        let matched: [64]CookieEntry = [CookieEntry{} ; 64];
        let match_count: usize = 0;

        for (ck of _.entries.items) {
            if (ck.http_only) continue; // HttpOnly omitted from document.cookie
            if (ck.expires_at != null && ck.expires_at.? <= cur_now) continue;
            const host_ok = if (ck.host_only) std.ascii.eqlIgnoreCase(ck.host, parts.host) else domainMatches(ck.host, parts.host);
            if (!host_ok) continue;
            if (ck.secure && !parts.trustworthy) continue;
            if (!pathMatches(ck.path, parts.path)) continue;

            if (match_count < matched.len) {
                matched[match_count] = ck;
                match_count += 1;
            }
        }

        if (match_count == 0) return "";

        let out = OwnedBytes.init(allocator);
        let idx: usize = 0;
        while (idx < match_count) : (idx += 1) {
            if (idx > 0) out.appendSlice("; ") catch return "";
            out.appendSlice(matched[idx].name) catch return "";
            out.appendByte('=') catch return "";
            out.appendSlice(matched[idx].value) catch return "";
        }
        return out.toOwnedSlice() catch "";
    }

    fn remove(*_, name: []const u8, url: []const u8, domain: []const u8, path: []const u8): usize {
        let filter_host: []const u8 = domain;
        if (filter_host.len > 0 && filter_host[0] == '.') {
            filter_host = filter_host[1..];
        } else if (url.len > 0) {
            if (parts := parseUrlParts(url)) {
                filter_host = parts.host;
            }
        }

        let removed: usize = 0;
        let i: usize = 0;
        while (i < _.entries.items.len) {
            const ck = &_.entries.items[i];
            let is_match = std.mem.eql(u8, ck.name, name);
            if (is_match && filter_host.len > 0) {
                is_match = std.ascii.eqlIgnoreCase(ck.host, filter_host);
            }
            if (is_match && path.len > 0) {
                is_match = std.mem.eql(u8, ck.path, path);
            }
            if (is_match) {
                unsafe {
                    if (ck.name.len > 0) _.allocator.free(ck.name);
                    if (ck.value.len > 0) _.allocator.free(ck.value);
                    if (ck.host.len > 0) _.allocator.free(ck.host);
                    if (ck.path.len > 0) _.allocator.free(ck.path);
                }
                * = _.entries.swapRemove(i);
                removed += 1;
            } else {
                i += 1;
            }
        }
        return removed;
    }

    fn clear(*_) {
        for (ck of _.entries.items) {
            unsafe {
                if (ck.name.len > 0) _.allocator.free(ck.name);
                if (ck.value.len > 0) _.allocator.free(ck.value);
                if (ck.host.len > 0) _.allocator.free(ck.host);
                if (ck.path.len > 0) _.allocator.free(ck.path);
            }
        }
        _.entries.clearRetainingCapacity();
    }
}

pub fn entryToCdp(cookie: *const CookieEntry): CdpCookie {
    let ss_str: []const u8 = "";
    if (cookie.same_site != null) {
        ss_str = switch (cookie.same_site.?) {
            SameSite.Strict => "Strict",
            SameSite.Lax => "Lax",
            SameSite.None => "None",
        };
    }

    let exp_sec: f64 = -1.0;
    if (cookie.expires_at != null) {
        const ms: f64 = @floatFromInt(cookie.expires_at.?);
        exp_sec = ms / 1000.0;
    }

    return CdpCookie {
        name: cookie.name,
        value: cookie.value,
        domain: cookie.host,
        path: cookie.path,
        expires: exp_sec,
        size: cookie.name.len + cookie.value.len,
        http_only: cookie.http_only,
        secure: cookie.secure,
        session: cookie.expires_at == null,
        same_site: ss_str,
        priority: if (cookie.priority.len > 0) cookie.priority else "Medium",
        source_scheme: if (cookie.source_scheme.len > 0) cookie.source_scheme else "Unset",
        source_port: cookie.source_port,
    };
}
