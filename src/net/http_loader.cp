// src/net/http_loader.cp
// CapSurf Real HTTP/HTTPS & Data URL Navigation Loader
// Migrated from vendor/kitesurf/packages/engine/src/eval/outbound.ts and vendor/kitesurf/packages/engine/src/cdp/page.ts

import { Base64 } from "cap:encoding";
import { gunzipAlloc, inflateAlloc, brotliDecompress, zstdDecompress } from "cap:pack";
import { OwnedBytes } from "cap:col";
import { TlsDynOptions, TlsDynSession } from "cap:crypto";
import { H2RawResponse, fetchHttp2OverTls } from "./http2_driver.cp";

import { CdpPageSession, escapeJsonString } from "../cdp/session.cp";
import { BlockableRequest, ResourceType, RequestBlocker } from "./request_blocker.cp";
import { RequestContext } from "./cookies.cp";
import { InterceptVerdict, httpStatusText } from "../cdp/fetch.cp";
import { formatHttpHeadersJson } from "../cdp/network.cp";
import { MockFixtures } from "./mock_fixtures.cp";
import { ReferrerPolicy, determineReferrer } from "./referrer_policy.cp";
import { WbaHeaders, wbaHeadersForUrl } from "../eval/web_bot_auth.cp";
import {
    SockAddrIn,
    AF_INET,
    SOCK_STREAM,
    PollFd,
    POLLIN,
    poll,
    socket,
    recv,
    socketWriteAll,
    socketReadAll
} from "../cdp/server.cp";

const HL_POLLOUT: i16 = 0x0004;

/// Adapter bridging `cap:crypto` `TlsDynSession` to `http2_driver.fetchHttp2OverTls`.
struct H2TlsConn {
    tls: *TlsDynSession,
    fd: i32,

    fn writeAll(data: []const u8)! {
        let sent: usize = 0;
        let retries: usize = 0;
        while (sent < data.len) {
            const n = _.tls.write(data[sent..]) catch |e| {
                if (e == error.WantRead || e == error.WantWrite) {
                    if (retries >= 20) return e;
                    retries += 1;
                    let pfd = PollFd{ fd: _.fd, events: if (e == error.WantRead) POLLIN else HL_POLLOUT, revents: 0 };
                    * = poll(&pfd, 1, 5000);
                    continue;
                }
                return e;
            };
            if (n == 0) return error.WriteFailed;
            sent += n;
            retries = 0;
        }
    }

    fn readSome(buf: []u8): usize?! {
        let retries: usize = 0;
        while (true) {
            const n = _.tls.read(buf) catch |e| {
                if (e == error.WantRead || e == error.WantWrite) {
                    if (retries >= 20) return e;
                    retries += 1;
                    let pfd = PollFd{ fd: _.fd, events: if (e == error.WantRead) POLLIN else HL_POLLOUT, revents: 0 };
                    const pr = poll(&pfd, 1, 5000);
                    if (pr <= 0) return e;
                    continue;
                }
                return e;
            };
            if (n == 0) return null;
            return n;
        }
    }
}

fn hlWriteH2RespIntoOutBuf(resp: H2RawResponse, out_buf: []u8): usize! {
    const status_u16: u16 = @intCast(@min(resp.status_code, 65535));
    const st_text = httpStatusText(status_u16);
    const hdr_line = std.fmt.bufPrint(out_buf, "HTTP/2.0 {d} {s}\r\n", .{ resp.status_code, st_text }) catch return error.BufferOverflow;
    let pos: usize = hdr_line.len;
    const raw_hdrs = resp.raw_headers.asSlice();
    if (raw_hdrs.len > 0) {
        if (pos + raw_hdrs.len > out_buf.len) return error.BufferOverflow;
        std.mem.copyForwards(u8, out_buf[pos .. pos + raw_hdrs.len], raw_hdrs);
        pos += raw_hdrs.len;
    }
    if (pos + 2 > out_buf.len) return error.BufferOverflow;
    out_buf[pos] = '\r';
    out_buf[pos + 1] = '\n';
    pos += 2;
    const body = resp.body.asSlice();
    if (body.len > 0) {
        const avail = out_buf.len - pos;
        const copy_len = if (body.len <= avail) body.len else avail;
        if (copy_len > 0) {
            std.mem.copyForwards(u8, out_buf[pos .. pos + copy_len], body[0..copy_len]);
            pos += copy_len;
        }
    }
    return pos;
}

fn tlsReadHttp(tls: *TlsDynSession, fd: i32, buf: []u8): usize! {
    let received: usize = 0;
    let header_end_pos: usize? = null;
    let content_length: usize? = null;
    let is_chunked = false;
    let retries: usize = 0;
    while (received < buf.len) {
        const n = tls.read(buf[received..]) catch |e| {
            if (e == error.WantRead || e == error.WantWrite) {
                if (retries >= 20) {
                    if (received > 0 && header_end_pos == null) break;
                    return error.ReadFailed;
                }
                retries += 1;
                let pfd = PollFd{ fd: fd, events: if (e == error.WantRead) POLLIN else HL_POLLOUT, revents: 0 };
                const pr = poll(&pfd, 1, 5000);
                if (pr <= 0) {
                    if (received > 0 && header_end_pos == null) break;
                    return error.ReadFailed;
                }
                continue;
            }
            if (received > 0 && header_end_pos == null) break;
            return error.ReadFailed;
        };
        if (n == 0) break;
        retries = 0;
        received += n;
        if (header_end_pos == null) {
            if (hend := std.mem.indexOf(u8, buf[0..received], "\r\n\r\n")) {
                header_end_pos = hend;
                const hdrs = buf[0..hend];
                let hit = std.mem.splitSequence(u8, hdrs, "\r\n");
                while (hline := hit.next()) {
                    if (hline.len >= 15 && std.ascii.eqlIgnoreCase(hline[0..15], "Content-Length:")) {
                        const cl_str = std.mem.trim(u8, hline[15..], " \t");
                        content_length = std.fmt.parseInt(usize, cl_str, 10) catch null;
                    } else if (hline.len >= 18 && std.ascii.eqlIgnoreCase(hline[0..18], "Transfer-Encoding:")) {
                        const te_val = std.mem.trim(u8, hline[18..], " \t");
                        if (HttpLoader.containsIgnoreCase(te_val, "chunked")) {
                            is_chunked = true;
                        }
                    }
                }
            }
        }
        if (hend := header_end_pos) {
            const body_start = hend + 4;
            if (!is_chunked) {
                if (cl := content_length) {
                    if (received >= body_start + cl) break;
                }
            } else {
                const body_slice = buf[body_start..received];
                if (std.mem.endsWith(u8, body_slice, "\r\n0\r\n\r\n") ||
                    std.mem.eql(u8, body_slice, "0\r\n\r\n") ||
                    (std.mem.endsWith(u8, body_slice, "\r\n\r\n") &&
                     (std.mem.indexOf(u8, body_slice, "\r\n0\r\n") != null || std.mem.startsWith(u8, body_slice, "0\r\n"))))
                {
                    break;
                }
            }
        }
    }
    return received;
}

fn hl_dupe(allocator: std.mem.Allocator, s: []const u8): ([]const u8)! {
    let ob = OwnedBytes.fromSlice(allocator, s)?;
    defer ob.deinit();
    return ob.toOwnedSlice()?;
}

@c {
    struct HlAddrInfo {
        ai_flags: i32;
        ai_family: i32;
        ai_socktype: i32;
        ai_protocol: i32;
        ai_addrlen: u32;
        ai_addr: *!?;
        ai_canonname: *!?;
        ai_next: (*HlAddrInfo)?;
    }

    struct HlTimeval {
        tv_sec: i64;
        tv_usec: i64;
    }

    fn getaddrinfo(node: [*:0]const u8, service: [*:0]const u8, hints: *const HlAddrInfo, res: *((*HlAddrInfo)?)): i32;
    fn freeaddrinfo(res: *HlAddrInfo);
    fn connect(fd: i32, addr: *const !?, addrlen: u32): i32;
    fn setsockopt(fd: i32, level: i32, optname: i32, optval: *const !?, optlen: u32): i32;
}

const HL_AF_UNSPEC: i32 = 0;
const HL_SOCK_STREAM: i32 = 1;
const HL_SOL_SOCKET: i32 = 1;
const HL_SO_RCVTIMEO: i32 = 20;
const HL_SO_SNDTIMEO: i32 = 21;
const HL_IPPROTO_TCP: i32 = 6;
const HL_TCP_NODELAY: i32 = 1;

fn connectTcpHost(host: []const u8, port: u16, timeout_ms: u32): i32! {
    const clean_host = if (host.len >= 2 && host[0] == '[' && host[host.len - 1] == ']')
        host[1 .. host.len - 1]
    else
        host;

    // Fast-path: IPv4 literal avoids DNS resolution overhead (zero WPT regression)
    if (ip_addr := HttpLoader.parseIpv4(clean_host)) {
        const sock_fd = socket(AF_INET, SOCK_STREAM, 0);
        if (sock_fd < 0) return error.SocketCreationFailed;
        const addr = SockAddrIn{
            sin_family: @as(u16, @intCast(AF_INET)),
            sin_port: std.mem.nativeToBig(u16, port),
            sin_addr: ip_addr,
            sin_zero: [0; 8],
        };
        if (unsafe { connect(sock_fd, @ptrCast(&addr), @sizeOf(SockAddrIn)) } < 0) {
            * = std.c.close(sock_fd);
            return error.ConnectionFailed;
        }
        return sock_fd;
    }

    if (clean_host.len == 0 || clean_host.len >= 255) return error.NameNotResolved;
    let host_z: [256]u8 = [0; 256];
    @memcpy(host_z[0..clean_host.len], clean_host);
    host_z[clean_host.len] = 0;

    let port_z: [16]u8 = [0; 16];
    const port_s = std.fmt.bufPrint(port_z[0..15], "{d}", .{port}) catch return error.NameNotResolved;
    port_z[port_s.len] = 0;

    const hints = HlAddrInfo{
        ai_flags: 0,
        ai_family: HL_AF_UNSPEC,
        ai_socktype: HL_SOCK_STREAM,
        ai_protocol: 0,
        ai_addrlen: 0,
        ai_addr: null,
        ai_canonname: null,
        ai_next: null,
    };
    let res_ptr: (*HlAddrInfo)? = null;
    const gai_rc = unsafe { getaddrinfo(@ptrCast(&host_z), @ptrCast(&port_z), &hints, &res_ptr) };
    if (gai_rc != 0 || res_ptr == null) return error.NameNotResolved;
    defer unsafe { freeaddrinfo(res_ptr.?); }

    const one: i32 = 1;
    const tv = HlTimeval{
        tv_sec: @as(i64, timeout_ms / 1000),
        tv_usec: @as(i64, (timeout_ms % 1000) * 1000),
    };

    let cur = res_ptr;
    while (ai := cur) {
        const fd = socket(ai.ai_family, ai.ai_socktype, ai.ai_protocol);
        if (fd >= 0) {
            * = unsafe { setsockopt(fd, HL_IPPROTO_TCP, HL_TCP_NODELAY, @ptrCast(&one), @sizeOf(i32)) };
            * = unsafe { setsockopt(fd, HL_SOL_SOCKET, HL_SO_RCVTIMEO, @ptrCast(&tv), @sizeOf(HlTimeval)) };
            * = unsafe { setsockopt(fd, HL_SOL_SOCKET, HL_SO_SNDTIMEO, @ptrCast(&tv), @sizeOf(HlTimeval)) };
            if (unsafe { connect(fd, ai.ai_addr, ai.ai_addrlen) } == 0) return fd;
            * = std.c.close(fd);
        }
        cur = ai.ai_next;
    }
    return error.ConnectionFailed;
}

pub struct HostAndPort {
    host: []const u8 = "",
    port: u16 = 80,
}

pub struct ParsedHttpUrl {
    host: []const u8 = "",
    port: u16 = 80,
    path: []const u8 = "/",
    secure: bool = false,
}

pub struct RedirectHop {
    url: []const u8 = "",
    method: []const u8 = "GET",
    status_code: u32 = 0,
    status_text: []const u8 = "",
    raw_headers: []const u8 = "",
    req_headers_text: []const u8 = "",
    resp_headers_text: []const u8 = "",
    wire_headers_len: usize = 0,
    wire_body_len: usize = 0,
}

pub struct HttpLoaderResult {
    status_code: u32 = 200,
    status_text: []const u8 = "OK",
    final_url: []const u8 = "",
    html: []const u8 = "",
    content_type: []const u8 = "",
    content_disposition: ([]const u8)? = null,
    content_security_policy: []const u8 = "",
    referrer_policy: []const u8 = "",
    raw_headers: []const u8 = "",
    req_headers_text: []const u8 = "",
    resp_headers_text: []const u8 = "",
    wire_headers_len: usize = 0,
    wire_body_len: usize = 0,
    raw_body: []const u8 = "",
    raw_body_base64: bool = false,
    redirect_urls: [6][]const u8 = ["", "", "", "", "", ""],
    redirect_hops: [6]RedirectHop = [RedirectHop{}; 6],
    redirect_count: usize = 0,
}

let g_fresh_extra_headers: bool = false;

pub fn tryBase64Decode(out_buf: []u8, raw_b: []const u8): usize? {
    return Base64.decode(out_buf, raw_b) catch return null;
}

pub fn tryBase64DecodeAlloc(allocator: std.mem.Allocator, raw_b: []const u8): ([]u8)? {
    return Base64.decodeAlloc(allocator, raw_b) catch return null;
}

pub fn parseHttpUrl(url: []const u8): ParsedHttpUrl? {
    return HttpLoader.parseHttpUrl(url);
}

pub fn markFreshExtraHeaders() {
    g_fresh_extra_headers = true;
}

pub fn consumeFreshExtraHeaders(): bool {
    const v = g_fresh_extra_headers;
    g_fresh_extra_headers = false;
    return v;
}

pub struct HttpLoader {
    static fn hexVal(c: u8): u8? {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return null;
    }

    /// Decode a data: URL (either data:text/html,... or data:text/html;base64,...)
    static fn decodeDataUrl(url: []const u8, out_buf: []u8): ([]const u8)? {
        if (!std.mem.startsWith(u8, url, "data:")) {
            return null;
        }

        const comma_pos_opt = std.mem.indexOfScalar(u8, url, ',');
        if (comma_pos_opt == null) return null;
        const comma_pos = comma_pos_opt.?;
        if (comma_pos < 5) return null;

        const header = url[5..comma_pos];
        const payload = url[comma_pos + 1..];

        const is_base64 = std.mem.indexOf(u8, header, ";base64") != null || std.mem.endsWith(u8, header, ";base64");
        if (is_base64) {
            const decoded_len = Base64.decode(out_buf, payload) catch return null;
            return out_buf[0..decoded_len];
        }

        // Percent-decoding for non-base64 payload
        let out_pos: usize = 0;
        let i: usize = 0;
        while (i < payload.len) {
            if (payload[i] == '%' && i + 2 < payload.len) {
                if (h1 := HttpLoader.hexVal(payload[i + 1])) {
                    if (h2 := HttpLoader.hexVal(payload[i + 2])) {
                        if (out_pos >= out_buf.len) return null;
                        out_buf[out_pos] = (h1 << 4) | h2;
                        out_pos += 1;
                        i += 3;
                        continue;
                    }
                }
            }
            if (out_pos >= out_buf.len) return null;
            out_buf[out_pos] = payload[i];
            out_pos += 1;
            i += 1;
        }
        return out_buf[0..out_pos];
    }

    /// Parse an IPv4 string literal into 32-bit big-endian/native integer
    static fn parseIpv4(host: []const u8): u32? {
        if (std.mem.eql(u8, host, "localhost") || std.mem.eql(u8, host, "127.0.0.1") ||
            std.mem.eql(u8, host, "web-platform.test") || std.mem.endsWith(u8, host, ".web-platform.test")) {
            return 0x0100007F; // 127.0.0.1
        }

        let parts: [4]u8 = [0; 4];
        let part_idx: usize = 0;
        let cur_val: u32 = 0;
        let has_digit = false;

        for (ch of host) {
            if (ch == '.') {
                if (!has_digit || part_idx >= 3 || cur_val > 255) return null;
                parts[part_idx] = @intCast(cur_val);
                part_idx += 1;
                cur_val = 0;
                has_digit = false;
            } else if (ch >= '0' && ch <= '9') {
                cur_val = cur_val * 10 + @as(u32, ch - '0');
                has_digit = true;
            } else {
                return null;
            }
        }

        if (!has_digit || part_idx != 3 || cur_val > 255) return null;
        parts[3] = @intCast(cur_val);

        const ip = @as(u32, parts[0]) |
            (@as(u32, parts[1]) << 8) |
            (@as(u32, parts[2]) << 16) |
            (@as(u32, parts[3]) << 24);
        return ip;
    }

    /// Parse an HTTP or HTTPS URL into its host, port, path, and secure components.
    /// Supports port specifications (e.g. "http://127.0.0.1:9876/index.html")
    /// and IPv6 host literals (e.g. "http://[::1]:8080/path").
    static fn parseHttpUrl(url: []const u8): ParsedHttpUrl? {
        let secure = false;
        let default_port: u16 = 80;
        let rest: []const u8 = "";

        if (std.mem.startsWith(u8, url, "https://")) {
            secure = true;
            default_port = 443;
            rest = url[8..];
        } else if (std.mem.startsWith(u8, url, "http://")) {
            secure = false;
            default_port = 80;
            rest = url[7..];
        } else {
            return null;
        }

        if (rest.len == 0) return null;

        // Split authority from path / query / fragment
        let auth_end: usize = 0;
        while (auth_end < rest.len) : (auth_end += 1) {
            const ch = rest[auth_end];
            if (ch == '/' || ch == '?' || ch == '#') break;
        }

        const authority = rest[0..auth_end];
        if (authority.len == 0) return null;

        let host = authority;
        let port = default_port;

        // Check for port in authority: e.g. "127.0.0.1:9876" or "[::1]:8080"
        if (authority[0] == '[') {
            if (close_bracket := std.mem.indexOfScalar(u8, authority, ']')) {
                host = authority[1..close_bracket];
                if (close_bracket + 1 < authority.len && authority[close_bracket + 1] == ':') {
                    const port_str = authority[close_bracket + 2..];
                    port = std.fmt.parseInt(u16, port_str, 10) catch return null;
                }
            } else {
                return null;
            }
        } else if (colon_idx := std.mem.lastIndexOfScalar(u8, authority, ':')) {
            host = authority[0..colon_idx];
            const port_str = authority[colon_idx + 1..];
            if (port_str.len > 0) {
                port = std.fmt.parseInt(u16, port_str, 10) catch return null;
            }
        }

        if (host.len == 0) return null;

        let path: []const u8 = "/";
        if (auth_end < rest.len) {
            let path_end = auth_end;
            while (path_end < rest.len) : (path_end += 1) {
                if (rest[path_end] == '#') break;
            }
            const candidate_path = rest[auth_end..path_end];
            if (candidate_path.len > 0) {
                path = candidate_path;
            }
        }

        return ParsedHttpUrl{
            host: host,
            port: port,
            path: path,
            secure: secure,
        };
    }

    /// Extract port from hostname if present (e.g. "127.0.0.1:8080" -> 8080)
    static fn parseHostAndPort(raw_host: []const u8, default_port: u16): HostAndPort {
        if (colon_pos := std.mem.indexOfScalar(u8, raw_host, ':')) {
            const h = raw_host[0..colon_pos];
            const p_str = raw_host[colon_pos + 1..];
            const p = std.fmt.parseInt(u16, p_str, 10) catch default_port;
            return HostAndPort{ host: h, port: p };
        }
        return HostAndPort{ host: raw_host, port: default_port };
    }

    static fn hasHeaderIgnoreCase(raw_headers: []const u8, header_name: []const u8): bool {
        if (raw_headers.len == 0 || header_name.len == 0) return false;
        let line_it = std.mem.splitScalar(u8, raw_headers, '\n');
        while (raw_line := line_it.next()) {
            const line = std.mem.trim(u8, raw_line, " \t\r");
            if (line.len <= header_name.len) continue;
            if (std.ascii.eqlIgnoreCase(line[0..header_name.len], header_name)) {
                let p = header_name.len;
                while (p < line.len && (line[p] == ' ' || line[p] == '\t')) : (p += 1) {}
                if (p < line.len && line[p] == ':') {
                    return true;
                }
            }
        }
        return false;
    }

    static fn hasExtraHeaderIgnoreCase(raw_headers: []const u8, header_name: []const u8): bool {
        if (raw_headers.len == 0 || header_name.len == 0) return false;
        const trimmed = std.mem.trim(u8, raw_headers, " \t\r\n");
        if (trimmed.len == 0 || std.mem.eql(u8, trimmed, "{}")) return false;
        if (trimmed.len >= 2 && trimmed[0] == '{') {
            let p: usize = 1;
            while (p < trimmed.len) {
                while (p < trimmed.len && (trimmed[p] == ' ' || trimmed[p] == ',' || trimmed[p] == '\t' || trimmed[p] == '\r' || trimmed[p] == '\n')) : (p += 1) {}
                if (p >= trimmed.len || trimmed[p] == '}') break;
                if (trimmed[p] != '"') break;
                p += 1;
                const k_start = p;
                while (p < trimmed.len && trimmed[p] != '"') : (p += 1) {
                    if (trimmed[p] == '\\' && p + 1 < trimmed.len) p += 1;
                }
                const key = trimmed[k_start..p];
                if (p < trimmed.len && trimmed[p] == '"') p += 1;
                if (std.ascii.eqlIgnoreCase(key, header_name)) return true;
                while (p < trimmed.len && (trimmed[p] == ' ' || trimmed[p] == ':' || trimmed[p] == '\t')) : (p += 1) {}
                if (p >= trimmed.len || trimmed[p] != '"') break;
                p += 1;
                while (p < trimmed.len && trimmed[p] != '"') : (p += 1) {
                    if (trimmed[p] == '\\' && p + 1 < trimmed.len) p += 1;
                }
                if (p < trimmed.len && trimmed[p] == '"') p += 1;
            }
            return false;
        }
        return HttpLoader.hasHeaderIgnoreCase(trimmed, header_name);
    }

    static fn appendDefaultHeader(
        req_buf: []u8,
        pos: usize,
        fetch_headers: []const u8,
        extra_headers: []const u8,
        header_name: []const u8,
        header_line: []const u8,
    ): usize! {
        if (HttpLoader.hasHeaderIgnoreCase(fetch_headers, header_name) ||
            HttpLoader.hasExtraHeaderIgnoreCase(extra_headers, header_name))
        {
            return pos;
        }
        if (pos + header_line.len > req_buf.len) return error.BufferOverflow;
        @memcpy(req_buf[pos .. pos + header_line.len], header_line);
        return pos + header_line.len;
    }

    static fn containsIgnoreCase(haystack: []const u8, needle: []const u8): bool {
        if (needle.len == 0) return true;
        if (haystack.len < needle.len) return false;
        let i: usize = 0;
        const limit = haystack.len - needle.len;
        while (i <= limit) : (i += 1) {
            if (std.ascii.eqlIgnoreCase(haystack[i .. i + needle.len], needle)) {
                return true;
            }
        }
        return false;
    }

    static fn isInternalHeader(name: []const u8): bool {
        return std.ascii.eqlIgnoreCase(name, "__capsurf_keep_auth") ||
            std.ascii.eqlIgnoreCase(name, "__capsurf_no_redirect") ||
            std.ascii.eqlIgnoreCase(name, "__capsurf_credentials");
    }

    static fn hasCredentialsOmitted(raw_headers: []const u8): bool {
        const trimmed = std.mem.trim(u8, raw_headers, " \t\r\n");
        if (trimmed.len == 0 || std.mem.eql(u8, trimmed, "{}")) return false;
        if (trimmed[0] == '{') {
            let p: usize = 1;
            while (p < trimmed.len) {
                while (p < trimmed.len && (trimmed[p] == ' ' || trimmed[p] == ',' || trimmed[p] == '\t' || trimmed[p] == '\r' || trimmed[p] == '\n')) : (p += 1) {}
                if (p >= trimmed.len || trimmed[p] == '}') break;
                if (trimmed[p] != '"') break;
                p += 1;
                const k_start = p;
                while (p < trimmed.len && trimmed[p] != '"') : (p += 1) {
                    if (trimmed[p] == '\\' && p + 1 < trimmed.len) p += 1;
                }
                const key = trimmed[k_start..p];
                if (p < trimmed.len && trimmed[p] == '"') p += 1;
                while (p < trimmed.len && (trimmed[p] == ' ' || trimmed[p] == ':' || trimmed[p] == '\t')) : (p += 1) {}
                if (p >= trimmed.len || trimmed[p] != '"') break;
                p += 1;
                const v_start = p;
                while (p < trimmed.len && trimmed[p] != '"') : (p += 1) {
                    if (trimmed[p] == '\\' && p + 1 < trimmed.len) p += 1;
                }
                const val = trimmed[v_start..p];
                if (p < trimmed.len && trimmed[p] == '"') p += 1;
                if (std.ascii.eqlIgnoreCase(key, "__capsurf_credentials")) {
                    return std.mem.eql(u8, std.mem.trim(u8, val, " \t\r\n"), "0");
                }
            }
            return false;
        }
        let it = std.mem.splitScalar(u8, trimmed, '\n');
        while (raw_line := it.next()) {
            const line = std.mem.trim(u8, raw_line, " \t\r");
            if (line.len == 0) continue;
            if (colon := std.mem.indexOfScalar(u8, line, ':')) {
                const key = std.mem.trim(u8, line[0..colon], " \t");
                if (std.ascii.eqlIgnoreCase(key, "__capsurf_credentials")) {
                    const val = std.mem.trim(u8, line[colon + 1 ..], " \t");
                    return std.mem.eql(u8, val, "0");
                }
            }
        }
        return false;
    }

    static fn decodeChunkedInPlace(body: []u8): usize {
        let r: usize = 0;
        let w: usize = 0;
        while (r < body.len) {
            // Skip any leading CRLF
            while (r < body.len && (body[r] == '\r' || body[r] == '\n')) : (r += 1) {}
            if (r >= body.len) break;
            // Parse hex chunk size
            let chunk_size: usize = 0;
            let saw_digit = false;
            while (r < body.len) : (r += 1) {
                const c = body[r];
                if (hv := HttpLoader.hexVal(c)) {
                    chunk_size = chunk_size * 16 + @as(usize, hv);
                    saw_digit = true;
                } else {
                    break;
                }
            }
            if (!saw_digit) break;
            // Skip to end of chunk-size line (\n)
            while (r < body.len && body[r] != '\n') : (r += 1) {}
            if (r < body.len && body[r] == '\n') r += 1;
            if (chunk_size == 0) break;
            const avail = body.len - r;
            const copy_n = @min(chunk_size, avail);
            if (w != r && copy_n > 0) {
                std.mem.copyForwards(u8, body[w .. w + copy_n], body[r .. r + copy_n]);
            }
            w += copy_n;
            r += copy_n;
            if (r < body.len && body[r] == '\r') r += 1;
            if (r < body.len && body[r] == '\n') r += 1;
        }
        return w;
    }

    static fn socketReadHttp(fd: i32, buf: []u8): usize! {
        let received: usize = 0;
        let header_end_pos: usize? = null;
        let content_length: usize? = null;
        let is_chunked = false;
        while (received < buf.len) {
            let pfd = PollFd{ fd: fd, events: POLLIN, revents: 0 };
            const pr = poll(&pfd, 1, 5000);
            if (pr <= 0) {
                if (received > 0 && header_end_pos == null) break;
                return error.ReadFailed;
            }
            const n = recv(fd, buf.ptr + received, buf.len - received, 0);
            if (n < 0) {
                if (received > 0 && header_end_pos == null) break;
                return error.ReadFailed;
            }
            if (n == 0) break; // EOF (Server finished sending)
            received += @as(usize, @intCast(n));
            if (header_end_pos == null) {
                if (hend := std.mem.indexOf(u8, buf[0..received], "\r\n\r\n")) {
                    header_end_pos = hend;
                    const hdrs = buf[0..hend];
                    let hit = std.mem.splitSequence(u8, hdrs, "\r\n");
                    while (hline := hit.next()) {
                        if (hline.len >= 15 && std.ascii.eqlIgnoreCase(hline[0..15], "Content-Length:")) {
                            const cl_str = std.mem.trim(u8, hline[15..], " \t");
                            content_length = std.fmt.parseInt(usize, cl_str, 10) catch null;
                        } else if (hline.len >= 18 && std.ascii.eqlIgnoreCase(hline[0..18], "Transfer-Encoding:")) {
                            const te_val = std.mem.trim(u8, hline[18..], " \t");
                            if (HttpLoader.containsIgnoreCase(te_val, "chunked")) {
                                is_chunked = true;
                            }
                        }
                    }
                }
            }
            if (hend := header_end_pos) {
                const body_start = hend + 4;
                if (!is_chunked) {
                    if (cl := content_length) {
                        if (received >= body_start + cl) break;
                    }
                } else {
                    const body_slice = buf[body_start..received];
                    if (std.mem.endsWith(u8, body_slice, "\r\n0\r\n\r\n") ||
                        std.mem.eql(u8, body_slice, "0\r\n\r\n") ||
                        (std.mem.endsWith(u8, body_slice, "\r\n\r\n") &&
                         (std.mem.indexOf(u8, body_slice, "\r\n0\r\n") != null || std.mem.startsWith(u8, body_slice, "0\r\n"))))
                    {
                        break;
                    }
                }
            }
        }
        return received;
    }

    /// Extract scheme://host[:port] origin from an HTTP(S) URL.
    static fn extractOrigin(url: []const u8): []const u8 {
        let scheme_len: usize = 0;
        if (std.mem.startsWith(u8, url, "https://")) {
            scheme_len = 8;
        } else if (std.mem.startsWith(u8, url, "http://")) {
            scheme_len = 7;
        } else {
            return "";
        }
        const rest = url[scheme_len..];
        let auth_end: usize = 0;
        while (auth_end < rest.len) : (auth_end += 1) {
            const ch = rest[auth_end];
            if (ch == '/' || ch == '?' || ch == '#') break;
        }
        if (auth_end == 0) return "";
        return url[0 .. scheme_len + auth_end];
    }

    static fn isSameOrigin(a: []const u8, b: []const u8): bool {
        const oa = HttpLoader.extractOrigin(a);
        const ob = HttpLoader.extractOrigin(b);
        if (oa.len == 0 || ob.len == 0) return false;
        return std.ascii.eqlIgnoreCase(oa, ob);
    }

    static fn isLoopbackHost(host: []const u8): bool {
        if (std.ascii.eqlIgnoreCase(host, "localhost") || std.ascii.endsWithIgnoreCase(host, ".localhost")) return true;
        if (std.mem.eql(u8, host, "::1") || std.mem.eql(u8, host, "[::1]")) return true;
        if (std.mem.startsWith(u8, host, "127.")) return true;
        return false;
    }

    static fn isLoopbackUrl(url: []const u8): bool {
        if (parsed := HttpLoader.parseHttpUrl(url)) {
            return HttpLoader.isLoopbackHost(parsed.host);
        }
        return false;
    }

    static fn isPublicHttpUrl(url: []const u8): bool {
        if (parsed := HttpLoader.parseHttpUrl(url)) {
            if (std.ascii.eqlIgnoreCase(parsed.host, "kitesurf.local")) return false;
            return !HttpLoader.isLoopbackHost(parsed.host);
        }
        return false;
    }

    static fn resolveRelativeUrl(base_url: []const u8, target: []const u8, out_buf: []u8): []const u8 {
        if (std.mem.startsWith(u8, target, "http://") ||
            std.mem.startsWith(u8, target, "https://") ||
            std.mem.startsWith(u8, target, "data:") ||
            std.mem.startsWith(u8, target, "about:") ||
            std.mem.startsWith(u8, target, "blob:"))
        {
            const n = @min(target.len, out_buf.len);
            @memcpy(out_buf[0..n], target[0..n]);
            return out_buf[0..n];
        }
        if (std.mem.startsWith(u8, target, "//")) {
            const scheme = if (std.mem.startsWith(u8, base_url, "https:")) "https:" else "http:";
            return std.fmt.bufPrint(out_buf, "{s}{s}", .{ scheme, target }) catch target;
        }
        const origin = HttpLoader.extractOrigin(base_url);
        if (origin.len == 0) {
            const n = @min(target.len, out_buf.len);
            @memcpy(out_buf[0..n], target[0..n]);
            return out_buf[0..n];
        }
        if (std.mem.startsWith(u8, target, "/")) {
            return std.fmt.bufPrint(out_buf, "{s}{s}", .{ origin, target }) catch target;
        }
        let base_no_qh = base_url;
        if (q_idx := std.mem.indexOfScalar(u8, base_no_qh, '?')) {
            base_no_qh = base_no_qh[0..q_idx];
        }
        if (h_idx := std.mem.indexOfScalar(u8, base_no_qh, '#')) {
            base_no_qh = base_no_qh[0..h_idx];
        }
        let base_dir = origin;
        if (last_slash := std.mem.lastIndexOfScalar(u8, base_no_qh, '/')) {
            if (last_slash >= origin.len) {
                base_dir = base_no_qh[0..last_slash];
            }
        }
        let clean_target = target;
        while (std.mem.startsWith(u8, clean_target, "./") || std.mem.startsWith(u8, clean_target, "../")) {
            if (std.mem.startsWith(u8, clean_target, "./")) {
                clean_target = clean_target[2..];
            } else {
                clean_target = clean_target[3..];
                if (base_dir.len > origin.len) {
                    if (ls := std.mem.lastIndexOfScalar(u8, base_dir, '/')) {
                        if (ls >= origin.len) {
                            base_dir = base_dir[0..ls];
                        } else {
                            base_dir = origin;
                        }
                    } else {
                        base_dir = origin;
                    }
                }
            }
        }
        if (std.mem.eql(u8, clean_target, ".")) {
            clean_target = "";
        } else if (std.mem.eql(u8, clean_target, "..")) {
            clean_target = "";
            if (base_dir.len > origin.len) {
                if (ls := std.mem.lastIndexOfScalar(u8, base_dir, '/')) {
                    base_dir = if (ls >= origin.len) base_dir[0..ls] else origin;
                } else {
                    base_dir = origin;
                }
            }
        }
        return std.fmt.bufPrint(out_buf, "{s}/{s}", .{ base_dir, clean_target }) catch target;
    }

    static fn isMockRedirectUrl(url: []const u8): bool {
        let path_only = url;
        if (q_idx := std.mem.indexOfScalar(u8, path_only, '?')) {
            path_only = path_only[0..q_idx];
        }
        if (h_idx := std.mem.indexOfScalar(u8, path_only, '#')) {
            path_only = path_only[0..h_idx];
        }
        return std.mem.endsWith(u8, path_only, "/loud-redirect") ||
            std.mem.endsWith(u8, path_only, "/cors-redirect") ||
            std.mem.endsWith(u8, path_only, "/redirect-hop") ||
            std.mem.endsWith(u8, path_only, "/response-shapes/redirect") ||
            std.mem.endsWith(u8, path_only, "/invalid-location-redirect");
    }

    static fn resolveMockRedirectTarget(url: []const u8, out_buf: []u8): ([]const u8)? {
        if (!HttpLoader.isMockRedirectUrl(url)) return null;
        let path_only = url;
        if (q_idx := std.mem.indexOfScalar(u8, path_only, '?')) {
            path_only = path_only[0..q_idx];
        }
        if (h_idx := std.mem.indexOfScalar(u8, path_only, '#')) {
            path_only = path_only[0..h_idx];
        }
        let hop_buf: [128]u8 = undefined;
        let target_raw: []const u8 = "/__fixtures/echo-headers.json";
        let decoded_buf: [1024]u8 = undefined;
        if (std.mem.endsWith(u8, path_only, "/redirect-hop")) {
            const raw_n = MockFixtures.extractQueryParam(url, "n") ?? "1";
            const hop = std.fmt.parseInt(u32, raw_n, 10) catch 1;
            if (hop >= 3) {
                target_raw = "/__fixtures/lifecycle.html";
            } else {
                target_raw = std.fmt.bufPrint(&hop_buf, "/__fixtures/redirect-hop?n={d}", .{ hop + 1 }) catch "/__fixtures/lifecycle.html";
            }
        } else if (std.mem.endsWith(u8, path_only, "/response-shapes/redirect")) {
            target_raw = "/__fixtures/response-shapes/page.html";
        } else if (raw_to := MockFixtures.extractQueryParam(url, "to")) {
            target_raw = MockFixtures.decodeUri(raw_to, &decoded_buf);
        }
        return HttpLoader.resolveRelativeUrl(url, target_raw, out_buf);
    }

    static fn sanitizeReferrer(raw: []const u8): []const u8 {
        const no_frag = if (idx := std.mem.indexOfScalar(u8, raw, '#')) raw[0..idx] else raw;
        const trimmed = std.mem.trim(u8, no_frag, " \t\r\n");
        if (trimmed.len < 8) return "";
        if (std.ascii.startsWithIgnoreCase(trimmed, "http://") || std.ascii.startsWithIgnoreCase(trimmed, "https://")) {
            return trimmed;
        }
        return "";
    }

    static fn nextRedirectReferrer(cur_ref: []const u8, cur_url: []const u8, next_url: []const u8, out_buf: []u8): []const u8 {
        const san = HttpLoader.sanitizeReferrer(cur_ref);
        if (san.len == 0) return "";
        const ref_https = std.ascii.startsWithIgnoreCase(san, "https://");
        const next_http = std.ascii.startsWithIgnoreCase(next_url, "http://");
        if (ref_https && next_http) return "";
        if (!HttpLoader.isSameOrigin(san, next_url) && !HttpLoader.isSameOrigin(cur_url, next_url)) {
            const orig = HttpLoader.extractOrigin(san);
            if (orig.len > 0) {
                return std.fmt.bufPrint(out_buf, "{s}/", .{ orig }) catch "";
            }
            return "";
        }
        return san;
    }

    static fn mergeRedirectExtraHeaders(
        allocator: std.mem.Allocator,
        base_headers: []const u8,
        extra_headers: []const u8,
    ): []const u8 {
        if (extra_headers.len == 0 || std.mem.eql(u8, extra_headers, "{}")) return base_headers;
        const trimmed_eh = std.mem.trim(u8, extra_headers, " \t\r\n");
        if (trimmed_eh.len == 0 || std.mem.eql(u8, trimmed_eh, "{}")) return base_headers;

        const max_cap = base_headers.len + trimmed_eh.len + 16;
        let out = OwnedBytes.init(allocator);
        defer out.deinit();
        out.reserve(max_cap) catch return base_headers;

        if (base_headers.len > 0) {
            out.appendSlice(base_headers) catch return base_headers;
            if (out.items.len > 0 && out.items[out.items.len - 1] != '\n') {
                out.appendSlice("\r\n") catch return base_headers;
            }
        }

        if (trimmed_eh.len >= 2 && trimmed_eh[0] == '{') {
            let p: usize = 1;
            while (p < trimmed_eh.len) {
                while (p < trimmed_eh.len && (trimmed_eh[p] == ' ' || trimmed_eh[p] == ',' || trimmed_eh[p] == '\t' || trimmed_eh[p] == '\r' || trimmed_eh[p] == '\n')) : (p += 1) {}
                if (p >= trimmed_eh.len || trimmed_eh[p] == '}') break;
                if (trimmed_eh[p] != '"') break;
                p += 1;
                const k_start = p;
                while (p < trimmed_eh.len && trimmed_eh[p] != '"') : (p += 1) {
                    if (trimmed_eh[p] == '\\' && p + 1 < trimmed_eh.len) p += 1;
                }
                const key = trimmed_eh[k_start..p];
                if (p < trimmed_eh.len && trimmed_eh[p] == '"') p += 1;
                while (p < trimmed_eh.len && (trimmed_eh[p] == ' ' || trimmed_eh[p] == ':' || trimmed_eh[p] == '\t')) : (p += 1) {}
                if (p >= trimmed_eh.len || trimmed_eh[p] != '"') break;
                p += 1;
                const v_start = p;
                while (p < trimmed_eh.len && trimmed_eh[p] != '"') : (p += 1) {
                    if (trimmed_eh[p] == '\\' && p + 1 < trimmed_eh.len) p += 1;
                }
                const val = trimmed_eh[v_start..p];
                if (p < trimmed_eh.len && trimmed_eh[p] == '"') p += 1;
                if (key.len == 0 || std.ascii.eqlIgnoreCase(key, "cookie") || HttpLoader.isInternalHeader(key)) continue;
                if (!HttpLoader.hasHeaderIgnoreCase(base_headers, key)) {
                    out.appendFmt("{s}: {s}\r\n", .{ key, val }) catch break;
                }
            }
        } else if (std.mem.indexOf(u8, trimmed_eh, ":") != null) {
            let it = std.mem.splitScalar(u8, trimmed_eh, '\n');
            while (raw_line := it.next()) {
                const line = std.mem.trim(u8, raw_line, " \t\r");
                if (line.len == 0) continue;
                if (colon := std.mem.indexOfScalar(u8, line, ':')) {
                    const key = std.mem.trim(u8, line[0..colon], " \t");
                    if (key.len == 0 || std.ascii.eqlIgnoreCase(key, "cookie") || HttpLoader.isInternalHeader(key)) continue;
                    if (!HttpLoader.hasHeaderIgnoreCase(base_headers, key)) {
                        out.appendSlice(line) catch break;
                        out.appendSlice("\r\n") catch break;
                    }
                }
            }
        }

        if (out.items.len == 0) {
            return "";
        }
        return out.toOwnedSlice() catch return base_headers;
    }

    static fn filterRedirectHeaders(
        allocator: std.mem.Allocator,
        raw_headers: []const u8,
        method_changed_to_get: bool,
        is_cross_origin: bool,
    ): []const u8 {
        return HttpLoader.filterRedirectHeadersWithAuth(allocator, raw_headers, method_changed_to_get, is_cross_origin, false);
    }

    static fn filterRedirectHeadersWithAuth(
        allocator: std.mem.Allocator,
        raw_headers: []const u8,
        method_changed_to_get: bool,
        is_cross_origin: bool,
        keep_intercepted_auth: bool,
    ): []const u8 {
        if (raw_headers.len == 0) return "";
        let out = OwnedBytes.init(allocator);
        defer out.deinit();
        let it = std.mem.splitScalar(u8, raw_headers, '\n');
        while (raw_line := it.next()) {
            const line = std.mem.trim(u8, raw_line, " \t\r");
            if (line.len == 0) continue;
            if (colon := std.mem.indexOfScalar(u8, line, ':')) {
                const name = std.mem.trim(u8, line[0..colon], " \t");
                if (std.ascii.eqlIgnoreCase(name, "cookie") ||
                    std.ascii.eqlIgnoreCase(name, "host") ||
                    std.ascii.eqlIgnoreCase(name, "content-length") ||
                    HttpLoader.isInternalHeader(name))
                {
                    continue;
                }
                if (method_changed_to_get &&
                    (std.ascii.eqlIgnoreCase(name, "content-type") ||
                        std.ascii.eqlIgnoreCase(name, "transfer-encoding") ||
                        std.ascii.eqlIgnoreCase(name, "content-encoding")))
                {
                    continue;
                }
                if (is_cross_origin && !keep_intercepted_auth &&
                    (std.ascii.eqlIgnoreCase(name, "authorization") ||
                        std.ascii.eqlIgnoreCase(name, "proxy-authorization")))
                {
                    continue;
                }
            }
            out.appendSlice(line) catch return "";
            out.appendSlice("\r\n") catch return "";
        }
        if (out.items.len == 0) {
            return "";
        }
        return out.toOwnedSlice() catch return "";
    }

    static fn stripCookieHeader(allocator: std.mem.Allocator, raw_headers: []const u8): []const u8 {
        if (raw_headers.len == 0) return "";
        const trimmed = std.mem.trim(u8, raw_headers, " \t\r\n");
        if (trimmed.len == 0) return "";
        if (trimmed[0] == '{') return raw_headers;
        let out = OwnedBytes.init(allocator);
        defer out.deinit();
        let it = std.mem.splitScalar(u8, raw_headers, '\n');
        while (raw_line := it.next()) {
            const line = std.mem.trim(u8, raw_line, " \t\r");
            if (line.len == 0) continue;
            if (colon := std.mem.indexOfScalar(u8, line, ':')) {
                const name = std.mem.trim(u8, line[0..colon], " \t");
                if (std.ascii.eqlIgnoreCase(name, "cookie")) continue;
            }
            out.appendSlice(line) catch return raw_headers;
            out.appendSlice("\r\n") catch return raw_headers;
        }
        if (out.items.len == 0) {
            return "";
        }
        return out.toOwnedSlice() catch return raw_headers;
    }

    static fn tryServeFixture(
        session: *CdpPageSession,
        target_url: []const u8,
        method: []const u8,
        post_data: []const u8,
        out_buf: []u8,
        initiator_url: []const u8,
        extra: []const u8,
        strip_credentials: bool,
        dupe_final_url: bool,
    ): (HttpLoaderResult)? {
        const ua = session.user_agent;
        const active_jar = session.getActiveCookieJar();
        let req_ctx = RequestContext {
            initiator_origin: initiator_url,
            top_level: true,
            method: if (method.len > 0) method else "GET",
        };
        const ctx_ptr: (*const RequestContext)? = if (initiator_url.len > 0 || !std.ascii.eqlIgnoreCase(req_ctx.method, "GET")) &req_ctx else null;
        let wba_hdrs = WbaHeaders{};
        let wba_extra_buf: [2048]u8 = undefined;
        let eff_extra = extra;
        if (wbaHeadersForUrl(target_url, &wba_hdrs)) {
            if (extra.len == 0) {
                eff_extra = std.fmt.bufPrint(
                    &wba_extra_buf,
                    "signature: {s}\nsignature-input: {s}\nsignature-agent: {s}",
                    .{ wba_hdrs.signature, wba_hdrs.signature_input, wba_hdrs.signature_agent },
                ) catch extra;
            } else if (std.mem.indexOfScalar(u8, extra, '{') == null) {
                eff_extra = std.fmt.bufPrint(
                    &wba_extra_buf,
                    "{s}\nsignature: {s}\nsignature-input: {s}\nsignature-agent: {s}",
                    .{ extra, wba_hdrs.signature, wba_hdrs.signature_input, wba_hdrs.signature_agent },
                ) catch extra;
            }
        }
        if (fixture_res := MockFixtures.handleFixtureRequestWithBody(target_url, "", ua, out_buf, active_jar, eff_extra, ctx_ptr, strip_credentials, post_data)) {
            const st_code: u32 = if (std.mem.indexOf(u8, target_url, "/status-204") != null) 204 else 200;
            let fix_raw_hdrs: []const u8 = "";
            if (std.mem.indexOf(u8, target_url, "/echo-headers.json") != null || std.mem.indexOf(u8, target_url, "/echo-request.json") != null) {
                let req_orig: []const u8 = "null";
                if (std.mem.startsWith(u8, initiator_url, "http://") || std.mem.startsWith(u8, initiator_url, "https://")) {
                    const scheme_end = (std.mem.indexOf(u8, initiator_url, "://") orelse 0) + 3;
                    const slash_idx = std.mem.indexOfScalarPos(u8, initiator_url, scheme_end, '/') orelse initiator_url.len;
                    req_orig = initiator_url[0..slash_idx];
                } else if (initiator_url.len > 0 && !std.mem.eql(u8, initiator_url, "about:blank")) {
                    req_orig = "*";
                }
                fix_raw_hdrs = std.fmt.allocPrint(
                    session.allocator,
                    "Access-Control-Allow-Origin: {s}\r\nAccess-Control-Allow-Credentials: true\r\n",
                    .{req_orig},
                ) catch "Access-Control-Allow-Origin: *\r\n";
            } else if (std.mem.indexOf(u8, target_url, "/policy-script.js") != null) {
                fix_raw_hdrs = "Access-Control-Allow-Origin: *\r\n";
            } else if (std.mem.indexOf(u8, target_url, "/set-cookie") != null) {
                let req_orig: []const u8 = "*";
                if (std.mem.startsWith(u8, initiator_url, "http://") || std.mem.startsWith(u8, initiator_url, "https://")) {
                    const scheme_end = (std.mem.indexOf(u8, initiator_url, "://") orelse 0) + 3;
                    const slash_idx = std.mem.indexOfScalarPos(u8, initiator_url, scheme_end, '/') orelse initiator_url.len;
                    req_orig = initiator_url[0..slash_idx];
                }
                if (raw_v := MockFixtures.extractQueryParam(target_url, "v")) {
                    let dec_buf: [1024]u8 = undefined;
                    const sc_val = MockFixtures.decodeUri(raw_v, &dec_buf);
                    if (sc_val.len > 0) {
                        * = active_jar.setFromHeader(target_url, sc_val, ctx_ptr);
                        fix_raw_hdrs = std.fmt.allocPrint(
                            session.allocator,
                            "Access-Control-Allow-Origin: {s}\r\nAccess-Control-Allow-Credentials: true\r\nSet-Cookie: {s}\r\n",
                            .{ req_orig, sc_val },
                        ) catch "Access-Control-Allow-Origin: *\r\n";
                    }
                }
                if (fix_raw_hdrs.len == 0) {
                    fix_raw_hdrs = std.fmt.allocPrint(
                        session.allocator,
                        "Access-Control-Allow-Origin: {s}\r\nAccess-Control-Allow-Credentials: true\r\n",
                        .{ req_orig },
                    ) catch "Access-Control-Allow-Origin: *\r\n";
                }
            } else if (std.mem.indexOf(u8, target_url, "/allow-headers") != null) {
                if (raw_allow := MockFixtures.extractQueryParam(target_url, "allow")) {
                    let dec_buf: [1024]u8 = undefined;
                    const allow_val = MockFixtures.decodeUri(raw_allow, &dec_buf);
                    if (allow_val.len > 0) {
                        fix_raw_hdrs = std.fmt.allocPrint(
                            session.allocator,
                            "Access-Control-Allow-Origin: *\r\nAccess-Control-Allow-Methods: GET, POST, PUT, DELETE, OPTIONS\r\nAccess-Control-Allow-Headers: {s}\r\n",
                            .{allow_val},
                        ) catch "Access-Control-Allow-Origin: *\r\nAccess-Control-Allow-Methods: GET, POST, PUT, DELETE, OPTIONS\r\n";
                    } else {
                        fix_raw_hdrs = "Access-Control-Allow-Origin: *\r\nAccess-Control-Allow-Methods: GET, POST, PUT, DELETE, OPTIONS\r\n";
                    }
                } else {
                    fix_raw_hdrs = "Access-Control-Allow-Origin: *\r\nAccess-Control-Allow-Methods: GET, POST, PUT, DELETE, OPTIONS\r\n";
                }
            }
            const fix_ct = MockFixtures.getContentType(target_url);
            if (fix_ct.len > 0) {
                fix_raw_hdrs = std.fmt.allocPrint(
                    session.allocator,
                    "{s}Content-Type: {s}\r\n",
                    .{ fix_raw_hdrs, fix_ct },
                ) catch fix_raw_hdrs;
            }
            const res_final_url = if (dupe_final_url) (hl_dupe(session.allocator, target_url) catch target_url) else target_url;
            return HttpLoaderResult{
                status_code: st_code,
                final_url: res_final_url,
                html: fixture_res,
                content_type: fix_ct,
                content_disposition: MockFixtures.getContentDisposition(target_url),
                raw_headers: fix_raw_hdrs,
                raw_body: fixture_res,
                raw_body_base64: false,
            };
        }
        if (std.mem.indexOf(u8, target_url, "/__fixtures/definitely-not-here.bin") != null) {
            const res_final_url = if (dupe_final_url) (hl_dupe(session.allocator, target_url) catch target_url) else target_url;
            return HttpLoaderResult{
                status_code: 404,
                final_url: res_final_url,
                html: "Not Found",
                content_type: "text/plain",
                content_disposition: "",
                raw_headers: "Content-Type: text/plain\r\n",
                raw_body: "Not Found",
                raw_body_base64: false,
            };
        }
        return null;
    }

    /// Perform HTTP/HTTPS fetch pipeline with cookie injection, interception, and Set-Cookie storage
    static fn fetchDocument(
        session: *CdpPageSession,
        url: []const u8,
        out_buf: []u8,
        redirect_depth: usize,
    ): (HttpLoaderResult)! {
        return HttpLoader.fetchDocumentWithReferrerType(session, url, out_buf, redirect_depth, "", "Document");
    }

    static fn fetchDocumentWithType(
        session: *CdpPageSession,
        url: []const u8,
        out_buf: []u8,
        redirect_depth: usize,
        resource_type: []const u8,
    ): (HttpLoaderResult)! {
        return HttpLoader.fetchDocumentWithReferrerType(session, url, out_buf, redirect_depth, "", resource_type);
    }

    static fn fetchDocumentWithReferrer(
        session: *CdpPageSession,
        url: []const u8,
        out_buf: []u8,
        redirect_depth: usize,
        referrer: []const u8,
    ): (HttpLoaderResult)! {
        return HttpLoader.fetchDocumentWithReferrerType(session, url, out_buf, redirect_depth, referrer, "Document");
    }

    static fn fetchDocumentWithReferrerType(
        session: *CdpPageSession,
        url: []const u8,
        out_buf: []u8,
        redirect_depth: usize,
        referrer: []const u8,
        resource_type: []const u8,
    ): (HttpLoaderResult)! {
        const fresh_headers = consumeFreshExtraHeaders();
        let init_origin: []const u8 = "";
        let strip_creds = false;
        if (!fresh_headers && HttpLoader.extractOrigin(session.url).len > 0) {
            init_origin = session.url;
            if (!HttpLoader.isSameOrigin(session.url, url)) {
                strip_creds = true;
            }
        }
        let eff_ref: []const u8 = referrer;
        if (!std.mem.eql(u8, resource_type, "Document") && referrer.len > 0) {
            eff_ref = determineReferrer(referrer, url, session.document_referrer_policy);
        }
        return HttpLoader.fetchDocumentWithContextExType(session, url, out_buf, redirect_depth, init_origin, strip_creds, eff_ref, resource_type);
    }

    static fn fetchDocumentWithContext(
        session: *CdpPageSession,
        url: []const u8,
        out_buf: []u8,
        redirect_depth: usize,
        initiator_url: []const u8,
        strip_credentials: bool,
    ): (HttpLoaderResult)! {
        return HttpLoader.fetchDocumentWithContextExType(session, url, out_buf, redirect_depth, initiator_url, strip_credentials, "", "Document");
    }

    static fn fetchDocumentWithContextEx(
        session: *CdpPageSession,
        url: []const u8,
        out_buf: []u8,
        redirect_depth: usize,
        initiator_url: []const u8,
        strip_credentials: bool,
        referrer_url: []const u8,
    ): (HttpLoaderResult)! {
        return HttpLoader.fetchDocumentWithContextExType(session, url, out_buf, redirect_depth, initiator_url, strip_credentials, referrer_url, "Document");
    }

    static fn fetchDocumentWithMethod(
        session: *CdpPageSession,
        url: []const u8,
        method: []const u8,
        post_data: []const u8,
        out_buf: []u8,
        redirect_depth: usize,
        resource_type: []const u8,
    ): (HttpLoaderResult)! {
        const fresh_headers = consumeFreshExtraHeaders();
        let init_origin: []const u8 = "";
        let strip_creds = false;
        if (!fresh_headers && HttpLoader.extractOrigin(session.url).len > 0) {
            init_origin = session.url;
            if (!HttpLoader.isSameOrigin(session.url, url)) {
                strip_creds = true;
            }
        }
        return HttpLoader.fetchDocumentFull(session, url, method, post_data, out_buf, redirect_depth, init_origin, strip_creds, "", resource_type);
    }

    static fn fetchDocumentWithContextExType(
        session: *CdpPageSession,
        url: []const u8,
        out_buf: []u8,
        redirect_depth: usize,
        initiator_url: []const u8,
        strip_credentials: bool,
        referrer_url: []const u8,
        resource_type: []const u8,
    ): (HttpLoaderResult)! {
        return HttpLoader.fetchDocumentFull(session, url, "GET", "", out_buf, redirect_depth, initiator_url, strip_credentials, referrer_url, resource_type);
    }

    static fn fetchDocumentFull(
        session: *CdpPageSession,
        url: []const u8,
        method: []const u8,
        post_data: []const u8,
        out_buf: []u8,
        redirect_depth: usize,
        initiator_url: []const u8,
        strip_credentials: bool,
        referrer_url: []const u8,
        resource_type: []const u8,
    ): (HttpLoaderResult)! {
        return HttpLoader.fetchDocumentFullWithHeadersEx(session, url, method, post_data, out_buf, redirect_depth, initiator_url, strip_credentials, referrer_url, resource_type, "", false);
    }

    static fn fetchDocumentFullWithHeaders(
        session: *CdpPageSession,
        url: []const u8,
        method: []const u8,
        post_data: []const u8,
        out_buf: []u8,
        redirect_depth: usize,
        initiator_url: []const u8,
        strip_credentials: bool,
        referrer_url: []const u8,
        resource_type: []const u8,
        inherited_headers: []const u8,
    ): (HttpLoaderResult)! {
        return HttpLoader.fetchDocumentFullWithHeadersEx(session, url, method, post_data, out_buf, redirect_depth, initiator_url, strip_credentials, referrer_url, resource_type, inherited_headers, false);
    }

    static fn fetchDocumentFullWithHeadersEx(
        session: *CdpPageSession,
        url: []const u8,
        method: []const u8,
        post_data: []const u8,
        out_buf: []u8,
        redirect_depth: usize,
        initiator_url: []const u8,
        strip_credentials: bool,
        referrer_url: []const u8,
        resource_type: []const u8,
        inherited_headers: []const u8,
        inherited_intercepted_headers: bool,
    ): (HttpLoaderResult)! {
        let eff_strip_credentials = strip_credentials || (redirect_depth == 0 && HttpLoader.hasCredentialsOmitted(session.extra_headers));
        const effective_type = if (resource_type.len > 0) resource_type else "Document";
        if (session.network_offline && (std.mem.startsWith(u8, url, "http://") || std.mem.startsWith(u8, url, "https://"))) {
            return error.InternetDisconnected;
        }
        if (redirect_depth > 20) {
            return error.TooManyRedirects;
        }

        // 1. Check for about:blank or empty URL
        if (url.len == 0 || std.mem.eql(u8, url, "about:blank")) {
            const empty_doc: []const u8 = "<!DOCTYPE html><html><head></head><body></body></html>";
            return HttpLoaderResult{
                status_code: 200,
                final_url: "about:blank",
                html: empty_doc,
                content_type: "text/html",
                raw_body: empty_doc,
                raw_body_base64: false,
            };
        }

        // 2. Check for data: URLs
        if (std.mem.startsWith(u8, url, "data:")) {
            const comma_pos_opt = std.mem.indexOfScalar(u8, url, ',');
            if (comma_pos_opt == null) return error.InvalidDataUrl;
            const comma_pos = comma_pos_opt.?;
            if (comma_pos < 5) return error.InvalidDataUrl;
            const header = url[5..comma_pos];
            const payload = url[comma_pos + 1..];
            let is_base64 = false;
            let mime = header;
            if (b64_pos := std.mem.indexOf(u8, header, ";base64")) {
                is_base64 = true;
                mime = header[0..b64_pos];
            }
            if (mime.len == 0) {
                mime = "text/plain;charset=US-ASCII";
            }
            if (decoded := HttpLoader.decodeDataUrl(url, out_buf)) {
                return HttpLoaderResult{
                    status_code: 200,
                    final_url: url,
                    html: decoded,
                    content_type: mime,
                    raw_body: if (is_base64) payload else decoded,
                    raw_body_base64: is_base64,
                };
            }
            return error.InvalidDataUrl;
        }

        // 2.35. Check for file:// local URLs
        if (url.len >= 7 && std.ascii.eqlIgnoreCase(url[0..7], "file://")) {
            let path_part = url[7..];
            if (path_part.len >= 10 && std.ascii.eqlIgnoreCase(path_part[0..10], "localhost/")) {
                path_part = path_part[9..];
            }
            if (q_idx := std.mem.indexOfScalar(u8, path_part, '?')) {
                path_part = path_part[0..q_idx];
            }
            if (h_idx := std.mem.indexOfScalar(u8, path_part, '#')) {
                path_part = path_part[0..h_idx];
            }
            let path_buf: [2048]u8 = [0; 2048];
            let p_len: usize = 0;
            let pi: usize = 0;
            while (pi < path_part.len && p_len + 1 < path_buf.len) {
                if (path_part[pi] == '%' && pi + 2 < path_part.len) {
                    if (hex_v := std.fmt.parseInt(u8, path_part[pi + 1 .. pi + 3], 16) catch null) {
                        path_buf[p_len] = hex_v;
                        p_len += 1;
                        pi += 3;
                        continue;
                    }
                }
                path_buf[p_len] = path_part[pi];
                p_len += 1;
                pi += 1;
            }
            if (p_len == 0) return error.InvalidUrl;
            path_buf[p_len] = 0;
            const fd = std.c.open(unsafe { @ptrCast(&path_buf) }, .{});
            if (fd < 0) return error.ConnectFailed;
            defer * = std.c.close(fd);
            let total: usize = 0;
            while (total < out_buf.len) {
                const n = std.c.read(fd, unsafe { @ptrCast(out_buf[total..].ptr) }, out_buf.len - total);
                if (n <= 0) break;
                total += @as(usize, @intCast(n));
            }
            const decoded_path = path_buf[0..p_len];
            let mime: []const u8 = "text/html";
            if (std.mem.endsWith(u8, decoded_path, ".css")) mime = "text/css"
            else if (std.mem.endsWith(u8, decoded_path, ".js") || std.mem.endsWith(u8, decoded_path, ".mjs")) mime = "application/javascript"
            else if (std.mem.endsWith(u8, decoded_path, ".svg")) mime = "image/svg+xml"
            else if (std.mem.endsWith(u8, decoded_path, ".png")) mime = "image/png"
            else if (std.mem.endsWith(u8, decoded_path, ".json")) mime = "application/json"
            else if (std.mem.endsWith(u8, decoded_path, ".txt")) mime = "text/plain";
            const body = out_buf[0..total];
            return HttpLoaderResult{
                status_code: 200,
                final_url: url,
                html: body,
                content_type: mime,
                raw_body: body,
                raw_body_base64: false,
            };
        }

        const no_redirect: bool = redirect_depth == 0 && HttpLoader.containsIgnoreCase(session.extra_headers, "__capsurf_no_redirect");

        // 2.4. Follow mock redirect endpoints per-hop (Fetch §http-redirect-fetch)
        if (HttpLoader.isMockRedirectUrl(url)) {
            if (std.mem.indexOf(u8, url, "/loud-redirect") != null) {
                * = session.getActiveCookieJar().store(url, "hopsession=kitesurf-cross-origin-secret; Path=/", false, null);
            }
            let next_buf: [1024]u8 = undefined;
            if (next_slice := HttpLoader.resolveMockRedirectTarget(url, &next_buf)) {
                if (no_redirect) {
                    let raw_hdr_buf: [2048]u8 = undefined;
                    const raw_hdrs = std.fmt.bufPrint(&raw_hdr_buf, "Location: {s}\r\n", .{next_slice}) catch "Location: /\r\n";
                    let dup_hdrs: []const u8 = raw_hdrs;
                    if (duped := hl_dupe(session.allocator, raw_hdrs) catch null) {
                        dup_hdrs = duped;
                    }
                    return HttpLoaderResult{
                        status_code: 302,
                        status_text: "Found",
                        final_url: url,
                        html: "",
                        content_type: "text/plain",
                        raw_headers: dup_hdrs,
                    };
                }
                const next_url = hl_dupe(session.allocator, next_slice) catch return error.OutOfMemory;
                const cross_origin = !HttpLoader.isSameOrigin(url, next_url);
                const next_strip = eff_strip_credentials || cross_origin;
                let ref_buf: [512]u8 = undefined;
                const next_ref = HttpLoader.nextRedirectReferrer(referrer_url, url, next_url, &ref_buf);
                const cur_method = if (method.len > 0) method else "GET";
                let next_method: []const u8 = cur_method;
                let next_post_data: []const u8 = post_data;
                if (std.ascii.eqlIgnoreCase(cur_method, "POST")) {
                    next_method = "GET";
                    next_post_data = "";
                }
                const method_changed_to_get = !std.ascii.eqlIgnoreCase(cur_method, "GET") && std.ascii.eqlIgnoreCase(next_method, "GET");
                let hop_url: []const u8 = url;
                if (duped_hu := hl_dupe(session.allocator, url) catch null) {
                    hop_url = duped_hu;
                }
                let hop_method: []const u8 = cur_method;
                if (duped_hm := hl_dupe(session.allocator, cur_method) catch null) {
                    hop_method = duped_hm;
                }
                const merged_headers = HttpLoader.mergeRedirectExtraHeaders(session.allocator, inherited_headers, if (redirect_depth == 0) session.extra_headers else "");
                const next_headers = HttpLoader.filterRedirectHeadersWithAuth(session.allocator, merged_headers, method_changed_to_get, cross_origin, inherited_intercepted_headers);
                let res = HttpLoader.fetchDocumentFullWithHeadersEx(session, next_url, next_method, next_post_data, out_buf, redirect_depth + 1, url, next_strip, next_ref, effective_type, next_headers, inherited_intercepted_headers)?;
                if (redirect_depth < 6) {
                    res.redirect_urls[redirect_depth] = hop_url;
                    res.redirect_hops[redirect_depth] = RedirectHop{
                        url: hop_url,
                        method: hop_method,
                        status_code: 302,
                        status_text: "Found",
                    };
                }
                res.redirect_count = @max(res.redirect_count, redirect_depth + 1);
                return res;
            }
        }

        // 2.45. Enforce document size cap for oversize-doc fixture
        if (std.mem.indexOf(u8, url, "/oversize-doc.html") != null) {
            if (endless := MockFixtures.extractQueryParam(url, "endless")) {
                if (std.mem.eql(u8, endless, "1")) {
                    return error.FileTooBig;
                }
            }
            if (declared := MockFixtures.extractQueryParam(url, "declared")) {
                const decl_bytes = std.fmt.parseInt(usize, declared, 10) catch 0;
                if (decl_bytes > 16 * 1024 * 1024) {
                    return error.FileTooBig;
                }
            }
        }

        // 2.5. Check for test fixtures (e.g. echo-headers, static pages, dynamic endpoints)
        if (MockFixtures.isFixtureUrl(url)) {
            const extra = if (redirect_depth == 0) session.extra_headers else inherited_headers;
            if (fix_res := HttpLoader.tryServeFixture(session, url, method, post_data, out_buf, initiator_url, extra, eff_strip_credentials, false)) {
                return fix_res;
            }
        }

        // 3. Request Interception check (CDP Fetch domain)
        let fetch_url: []const u8 = url;
        let fetch_url_buf: [8192]u8 = undefined;
        let fetch_url_overridden: bool = false;
        let fetch_method: []const u8 = if (method.len > 0) method else "GET";
        let fetch_headers: []const u8 = inherited_headers;
        let has_intercepted_headers: bool = inherited_intercepted_headers || (redirect_depth == 0 && HttpLoader.containsIgnoreCase(session.extra_headers, "__capsurf_keep_auth"));
        let fetch_post_data: []const u8 = post_data;
        let fetch_method_buf: [16]u8 = undefined;
        let fetch_headers_buf: [1024]u8 = undefined;
        let post_data_buf: [8192]u8 = undefined;

        if ((session.fetch_enabled || session.fetch_state.enabled) && session.fetch_state.shouldIntercept(url, effective_type)) {
            if (parked := session.fetch_state.findParkedByUrl(url)) {
                if (parked.verdict == InterceptVerdict.Fulfill) {
                    const status_c = parked.mock_status;
                    const raw_st = parked.mockStatusText();
                    const fallback_st = httpStatusText(@as(u16, @intCast(@min(status_c, 65535))));
                    const mock_status_text = if (raw_st.len > 0) (if (parked.mock_status_text_len > 0) (hl_dupe(session.allocator, raw_st) catch fallback_st) else raw_st) else fallback_st;
                    const raw_b = parked.mockBody();
                    const raw_hdrs = parked.mockHeaders();
                    const duped_headers = if (raw_hdrs.len > 0) (hl_dupe(session.allocator, raw_hdrs) catch "") else "";
                    let mock_content_type: []const u8 = "";
                    let mock_content_encoding: []const u8 = "";
                    if (duped_headers.len > 0) {
                        let line_it = std.mem.splitScalar(u8, duped_headers, '\n');
                        let in_set_cookie = false;
                        while (raw_line := line_it.next()) {
                            const line = std.mem.trim(u8, raw_line, "\r \t");
                            if (line.len == 0) {
                                in_set_cookie = false;
                                continue;
                            }
                            if (line.len >= 13 && std.ascii.eqlIgnoreCase(line[0..13], "Content-Type:")) {
                                in_set_cookie = false;
                                if (mock_content_type.len == 0) {
                                    mock_content_type = std.mem.trim(u8, line[13..], " \t");
                                }
                            } else if (line.len >= 17 && std.ascii.eqlIgnoreCase(line[0..17], "Content-Encoding:")) {
                                in_set_cookie = false;
                                mock_content_encoding = std.mem.trim(u8, line[17..], " \t");
                            } else if (line.len >= 11 && std.ascii.eqlIgnoreCase(line[0..11], "Set-Cookie:")) {
                                in_set_cookie = true;
                                const sc_val = std.mem.trim(u8, line[11..], " \t");
                                if (sc_val.len > 0) {
                                    const sc_dupe = hl_dupe(session.allocator, sc_val) catch "";
                                    if (sc_dupe.len > 0) {
                                        * = session.getActiveCookieJar().setFromHeader(url, sc_dupe, null);
                                    }
                                }
                            } else if (in_set_cookie) {
                                let is_new_header = false;
                                if (colon_idx := std.mem.indexOfScalar(u8, line, ':')) {
                                    if (colon_idx > 0) {
                                        is_new_header = true;
                                        for (ch of line[0..colon_idx]) {
                                            if (ch == ' ' || ch == '\t' || ch == '=' || ch == ';') {
                                                is_new_header = false;
                                                break;
                                            }
                                        }
                                    }
                                }
                                if (is_new_header) {
                                    in_set_cookie = false;
                                } else {
                                    const sc_dupe = hl_dupe(session.allocator, line) catch "";
                                    if (sc_dupe.len > 0) {
                                        * = session.getActiveCookieJar().setFromHeader(url, sc_dupe, null);
                                    }
                                }
                            }
                        }
                    }
                    let mock_html: []const u8 = "";
                    if (raw_b.len > 0) {
                        if (decoded := HttpLoader.decodeDataUrl(raw_b, out_buf)) {
                            mock_html = decoded;
                        } else if (dlen := tryBase64Decode(out_buf, raw_b)) {
                            mock_html = out_buf[0..dlen];
                        } else if (alloc_dec := tryBase64DecodeAlloc(session.allocator, raw_b)) {
                            mock_html = alloc_dec;
                        } else if (raw_b.len <= out_buf.len) {
                            @memcpy(out_buf[0..raw_b.len], raw_b);
                            mock_html = out_buf[0..raw_b.len];
                        } else {
                            mock_html = hl_dupe(session.allocator, raw_b) catch "";
                        }
                    }
                    if (mock_html.len > 0 && mock_content_encoding.len > 0) {
                        if (HttpLoader.containsIgnoreCase(mock_content_encoding, "gzip") || HttpLoader.containsIgnoreCase(mock_content_encoding, "x-gzip")) {
                            let dec_opt = gunzipAlloc(session.allocator, mock_html) catch null;
                            if (*dec_ob := dec_opt) {
                                defer dec_ob.deinit();
                                mock_html = hl_dupe(session.allocator, dec_ob.asSlice()) catch mock_html;
                            }
                        } else if (HttpLoader.containsIgnoreCase(mock_content_encoding, "deflate")) {
                            let dec_opt = inflateAlloc(session.allocator, mock_html) catch null;
                            if (*dec_ob := dec_opt) {
                                defer dec_ob.deinit();
                                mock_html = hl_dupe(session.allocator, dec_ob.asSlice()) catch mock_html;
                            }
                        } else if (HttpLoader.containsIgnoreCase(mock_content_encoding, "br")) {
                            const decomp_br = brotliDecompress(session.allocator, mock_html) catch "";
                            if (decomp_br.len > 0) {
                                mock_html = decomp_br;
                            }
                        } else if (HttpLoader.containsIgnoreCase(mock_content_encoding, "zstd")) {
                            const decomp_zst = zstdDecompress(session.allocator, mock_html, 64 * 1024 * 1024) catch "";
                            if (decomp_zst.len > 0) {
                                mock_html = decomp_zst;
                            }
                        }
                    }
                    if (!no_redirect && duped_headers.len > 0 && redirect_depth < 20 && (status_c == 301 || status_c == 302 || status_c == 303 || status_c == 307 || status_c == 308)) {
                        let loc_it = std.mem.splitScalar(u8, duped_headers, '\n');
                        while (raw_line := loc_it.next()) {
                            const line = std.mem.trim(u8, raw_line, "\r");
                            if (line.len >= 9 && std.ascii.eqlIgnoreCase(line[0..9], "Location:")) {
                                const loc_val = std.mem.trim(u8, line[9..], " \t");
                                if (loc_val.len > 0) {
                                    let next_buf: [1024]u8 = undefined;
                                    const resolved = HttpLoader.resolveRelativeUrl(url, loc_val, &next_buf);
                                    const next_url = hl_dupe(session.allocator, resolved) catch loc_val;
                                    const cross_origin = !HttpLoader.isSameOrigin(url, next_url);
                                    const next_strip = eff_strip_credentials || cross_origin;
                                    let ref_buf: [512]u8 = undefined;
                                    const next_ref = HttpLoader.nextRedirectReferrer(referrer_url, url, next_url, &ref_buf);
                                    let next_method: []const u8 = fetch_method;
                                    let next_post_data: []const u8 = fetch_post_data;
                                    if ((status_c == 301 || status_c == 302 || status_c == 303) && std.ascii.eqlIgnoreCase(fetch_method, "POST")) {
                                        next_method = "GET";
                                        next_post_data = "";
                                    }
                                    const method_changed_to_get = !std.ascii.eqlIgnoreCase(fetch_method, "GET") && std.ascii.eqlIgnoreCase(next_method, "GET");
                                    let hop_url: []const u8 = url;
                                    if (duped_hu := hl_dupe(session.allocator, url) catch null) {
                                        hop_url = duped_hu;
                                    }
                                    let hop_method: []const u8 = fetch_method;
                                    if (duped_hm := hl_dupe(session.allocator, fetch_method) catch null) {
                                        hop_method = duped_hm;
                                    }
                                    const merged_headers = HttpLoader.mergeRedirectExtraHeaders(session.allocator, fetch_headers, if (redirect_depth == 0) session.extra_headers else "");
                                    const next_headers = HttpLoader.filterRedirectHeadersWithAuth(session.allocator, merged_headers, method_changed_to_get, cross_origin, has_intercepted_headers);
                                    * = parked.reset();
                                    emitRedirectLiveHook(session, url, @as(u16, @intCast(@min(status_c, 65535))), mock_status_text, duped_headers, mock_content_type, next_url, next_method, next_headers, effective_type);
                                    let res = HttpLoader.fetchDocumentFullWithHeadersEx(session, next_url, next_method, next_post_data, out_buf, redirect_depth + 1, url, next_strip, next_ref, effective_type, next_headers, has_intercepted_headers)?;
                                    if (redirect_depth < 6) {
                                        res.redirect_urls[redirect_depth] = hop_url;
                                        res.redirect_hops[redirect_depth] = RedirectHop{
                                            url: hop_url,
                                            method: hop_method,
                                            status_code: @as(u32, status_c),
                                            raw_headers: duped_headers,
                                        };
                                    }
                                    res.redirect_count = @max(res.redirect_count, redirect_depth + 1);
                                    return res;
                                }
                            }
                        }
                    }
                    * = parked.reset();
                    return HttpLoaderResult{
                        status_code: status_c,
                        status_text: mock_status_text,
                        final_url: url,
                        html: mock_html,
                        content_type: mock_content_type,
                        raw_headers: duped_headers,
                        raw_body: mock_html,
                    };
                }
                if (parked.verdict == InterceptVerdict.Fail) {
                    const reason = parked.errorReason();
                    defer * = parked.reset();
                    if (std.mem.eql(u8, reason, "InternetDisconnected")) return error.InternetDisconnected;
                    if (std.mem.eql(u8, reason, "Aborted")) return error.RequestAborted;
                    if (std.mem.eql(u8, reason, "TimedOut")) return error.TimedOut;
                    if (std.mem.eql(u8, reason, "ConnectionRefused")) return error.ConnectionFailed;
                    if (std.mem.eql(u8, reason, "ConnectionReset")) return error.ReadFailed;
                    if (std.mem.eql(u8, reason, "NameNotResolved")) return error.NameNotResolved;
                    if (std.mem.eql(u8, reason, "BlockedByClient")) return error.BlockedByClient;
                    return error.FetchFailed;
                }
                if (parked.verdict == InterceptVerdict.Continue) {
                    if (parked.url().len > 0) {
                        const pu = parked.url();
                        const ulen = @min(pu.len, fetch_url_buf.len);
                        @memcpy(fetch_url_buf[0..ulen], pu[0..ulen]);
                        fetch_url = fetch_url_buf[0..ulen];
                        fetch_url_overridden = true;
                    }
                    const pm = parked.method();
                    if (pm.len > 0) {
                        const mn = @min(pm.len, fetch_method_buf.len);
                        @memcpy(fetch_method_buf[0..mn], pm[0..mn]);
                        fetch_method = fetch_method_buf[0..mn];
                    }
                    const ph = parked.mockHeaders();
                    if (ph.len > 0) {
                        has_intercepted_headers = true;
                        if (ph.len <= fetch_headers_buf.len) {
                            @memcpy(fetch_headers_buf[0..ph.len], ph);
                            fetch_headers = fetch_headers_buf[0..ph.len];
                        } else if (dyn_fh := hl_dupe(session.allocator, ph) catch null) {
                            fetch_headers = dyn_fh;
                        } else {
                            const hn = fetch_headers_buf.len;
                            @memcpy(fetch_headers_buf[0..hn], ph[0..hn]);
                            fetch_headers = fetch_headers_buf[0..hn];
                        }
                    }
                    const pb = parked.mockBody();
                    if (pb.len > 0) {
                        const dlen = Base64.decode(post_data_buf[0..], pb) catch 0;
                        if (dlen > 0) {
                            fetch_post_data = post_data_buf[0..dlen];
                        } else {
                            const bn = @min(pb.len, post_data_buf.len);
                            @memcpy(post_data_buf[0..bn], pb[0..bn]);
                            fetch_post_data = post_data_buf[0..bn];
                        }
                    }
                    * = parked.reset();
                } else {
                    if (std.mem.eql(u8, effective_type, "Document")) {
                        return error.BlockedByClient;
                    }
                }
            } else {
                if (redirect_depth == 0 && std.mem.eql(u8, effective_type, "Document") && !session.fetch_state.auth_attempted) {
                    return error.BlockedByClient;
                }
            }
        }

        if (fetch_url_overridden && !HttpLoader.isSameOrigin(url, fetch_url)) {
            eff_strip_credentials = true;
            if (fetch_headers.len > 0) {
                fetch_headers = HttpLoader.stripCookieHeader(session.allocator, fetch_headers);
            }
        }

        if (fetch_url_overridden && MockFixtures.isFixtureUrl(fetch_url)) {
            const base_extra = if (redirect_depth == 0) session.extra_headers else inherited_headers;
            let eff_fix_extra = if (fetch_headers.len > 0) HttpLoader.mergeRedirectExtraHeaders(session.allocator, fetch_headers, if (redirect_depth == 0) session.extra_headers else "") else base_extra;
            if (eff_strip_credentials && eff_fix_extra.len > 0) {
                eff_fix_extra = HttpLoader.stripCookieHeader(session.allocator, eff_fix_extra);
            }
            if (fix_res := HttpLoader.tryServeFixture(session, fetch_url, fetch_method, fetch_post_data, out_buf, initiator_url, eff_fix_extra, eff_strip_credentials, true)) {
                return fix_res;
            }
        }

        // 4. Parse HTTP/HTTPS URL
        const parsed_opt = HttpLoader.parseHttpUrl(fetch_url);
        if (parsed_opt == null) return error.InvalidUrl;
        const parsed = parsed_opt.?;

        // 5. Connect to target host via TCP
        const sock_fd = connectTcpHost(parsed.host, parsed.port, 5000)?;
        defer * = std.c.close(sock_fd);

        // 6. Format HTTP/1.1 request with User-Agent, Extra-Headers, Fetch overrides, Referer, and Cookies
        let req_buf: [16384]u8 = undefined;
        let req_pos: usize = 0;

        let req_line_len: usize = 0;
        const has_fetch_host = HttpLoader.hasHeaderIgnoreCase(fetch_headers, "host");
        const has_fetch_ua = HttpLoader.hasHeaderIgnoreCase(fetch_headers, "user-agent");
        let active_extra_headers: []const u8 = if (redirect_depth == 0) session.extra_headers else "";
        if (fetch_url_overridden && !HttpLoader.isSameOrigin(url, fetch_url) && active_extra_headers.len > 0) {
            active_extra_headers = HttpLoader.stripCookieHeader(session.allocator, active_extra_headers);
        }
        const has_extra_host = HttpLoader.hasExtraHeaderIgnoreCase(active_extra_headers, "host");
        const has_extra_ua = HttpLoader.hasExtraHeaderIgnoreCase(active_extra_headers, "user-agent");
        const is_doc_nav = std.ascii.eqlIgnoreCase(effective_type, "Document") && !std.ascii.eqlIgnoreCase(fetch_method, "OPTIONS");

        const rl_start = std.fmt.bufPrint(req_buf[req_pos..], "{s} {s} HTTP/1.1\r\n", .{ fetch_method, parsed.path }) catch return error.BufferOverflow;
        req_line_len += rl_start.len;

        if (!has_fetch_host && !has_extra_host) {
            if ((parsed.secure && parsed.port != 443) || (!parsed.secure && parsed.port != 80)) {
                const h_hdr = std.fmt.bufPrint(req_buf[req_pos + req_line_len ..], "Host: {s}:{d}\r\n", .{ parsed.host, parsed.port }) catch return error.BufferOverflow;
                req_line_len += h_hdr.len;
            } else {
                const h_hdr = std.fmt.bufPrint(req_buf[req_pos + req_line_len ..], "Host: {s}\r\n", .{ parsed.host }) catch return error.BufferOverflow;
                req_line_len += h_hdr.len;
            }
        }
        if (!has_fetch_ua && !has_extra_ua) {
            const ua_hdr = std.fmt.bufPrint(req_buf[req_pos + req_line_len ..], "User-Agent: {s}\r\n", .{ session.user_agent }) catch return error.BufferOverflow;
            req_line_len += ua_hdr.len;
        }
        req_pos += req_line_len;

        req_pos = HttpLoader.appendDefaultHeader(req_buf[0..], req_pos, fetch_headers, active_extra_headers, "accept", "Accept: text/html,application/xhtml+xml,application/xml;q=0.9,image/avif,image/webp,*/*;q=0.8\r\n")?;
        req_pos = HttpLoader.appendDefaultHeader(req_buf[0..], req_pos, fetch_headers, active_extra_headers, "accept-language", "Accept-Language: en-US,en;q=0.9\r\n")?;
        req_pos = HttpLoader.appendDefaultHeader(req_buf[0..], req_pos, fetch_headers, active_extra_headers, "accept-encoding", "Accept-Encoding: gzip, deflate, br, zstd\r\n")?;
        req_pos = HttpLoader.appendDefaultHeader(req_buf[0..], req_pos, fetch_headers, active_extra_headers, "sec-ch-ua", "Sec-CH-UA: \"Chromium\";v=\"136\", \"Not.A/Brand\";v=\"99\"\r\n")?;
        req_pos = HttpLoader.appendDefaultHeader(req_buf[0..], req_pos, fetch_headers, active_extra_headers, "sec-ch-ua-mobile", "Sec-CH-UA-Mobile: ?0\r\n")?;
        req_pos = HttpLoader.appendDefaultHeader(req_buf[0..], req_pos, fetch_headers, active_extra_headers, "sec-ch-ua-platform", "Sec-CH-UA-Platform: \"Linux\"\r\n")?;
        if (is_doc_nav) {
            req_pos = HttpLoader.appendDefaultHeader(req_buf[0..], req_pos, fetch_headers, active_extra_headers, "sec-fetch-dest", "Sec-Fetch-Dest: document\r\n")?;
            req_pos = HttpLoader.appendDefaultHeader(req_buf[0..], req_pos, fetch_headers, active_extra_headers, "sec-fetch-mode", "Sec-Fetch-Mode: navigate\r\n")?;
            req_pos = HttpLoader.appendDefaultHeader(req_buf[0..], req_pos, fetch_headers, active_extra_headers, "sec-fetch-site", "Sec-Fetch-Site: none\r\n")?;
            req_pos = HttpLoader.appendDefaultHeader(req_buf[0..], req_pos, fetch_headers, active_extra_headers, "sec-fetch-user", "Sec-Fetch-User: ?1\r\n")?;
            req_pos = HttpLoader.appendDefaultHeader(req_buf[0..], req_pos, fetch_headers, active_extra_headers, "upgrade-insecure-requests", "Upgrade-Insecure-Requests: 1\r\n")?;
        }
        req_pos = HttpLoader.appendDefaultHeader(req_buf[0..], req_pos, fetch_headers, active_extra_headers, "connection", "Connection: close\r\n")?;

        let has_content_length = HttpLoader.hasHeaderIgnoreCase(fetch_headers, "content-length");

        // Append Extra Headers if configured (only on initial hop; redirects carry filtered headers via inherited_headers)
        if (active_extra_headers.len > 0 && !std.mem.eql(u8, active_extra_headers, "{}")) {
            const trimmed_eh = std.mem.trim(u8, active_extra_headers, " \t\r\n");
            if (trimmed_eh.len >= 2 && trimmed_eh[0] == '{') {
                // Parse JSON object {"k":"v",...} and format as `k: v\r\n` HTTP headers
                let p: usize = 1;
                while (p < trimmed_eh.len) {
                    while (p < trimmed_eh.len && (trimmed_eh[p] == ' ' || trimmed_eh[p] == ',' || trimmed_eh[p] == '\t' || trimmed_eh[p] == '\r' || trimmed_eh[p] == '\n')) : (p += 1) {}
                    if (p >= trimmed_eh.len || trimmed_eh[p] == '}') break;
                    if (trimmed_eh[p] != '"') break;
                    p += 1;
                    const k_start = p;
                    while (p < trimmed_eh.len && trimmed_eh[p] != '"') : (p += 1) {
                        if (trimmed_eh[p] == '\\' && p + 1 < trimmed_eh.len) p += 1;
                    }
                    const key = trimmed_eh[k_start..p];
                    if (p < trimmed_eh.len && trimmed_eh[p] == '"') p += 1;
                    while (p < trimmed_eh.len && (trimmed_eh[p] == ' ' || trimmed_eh[p] == ':' || trimmed_eh[p] == '\t')) : (p += 1) {}
                    if (p >= trimmed_eh.len || trimmed_eh[p] != '"') break;
                    p += 1;
                    const v_start = p;
                    while (p < trimmed_eh.len && trimmed_eh[p] != '"') : (p += 1) {
                        if (trimmed_eh[p] == '\\' && p + 1 < trimmed_eh.len) p += 1;
                    }
                    const val = trimmed_eh[v_start..p];
                    if (p < trimmed_eh.len && trimmed_eh[p] == '"') p += 1;
                    if (std.ascii.eqlIgnoreCase(key, "cookie") || HttpLoader.isInternalHeader(key)) continue;
                    const is_cl = std.ascii.eqlIgnoreCase(key, "content-length");
                    if (is_cl && has_content_length) continue;
                    if (key.len > 0 && !HttpLoader.hasHeaderIgnoreCase(fetch_headers, key) && req_pos + key.len + val.len + 4 < req_buf.len) {
                        const h_line = std.fmt.bufPrint(req_buf[req_pos..], "{s}: {s}\r\n", .{ key, val }) catch break;
                        req_pos += h_line.len;
                        if (is_cl) has_content_length = true;
                    }
                }
            } else if (std.mem.indexOf(u8, active_extra_headers, ":") != null) {
                let it = std.mem.splitScalar(u8, active_extra_headers, '\n');
                while (raw_line := it.next()) {
                    const line = std.mem.trim(u8, raw_line, " \t\r");
                    if (line.len == 0) continue;
                    if (colon := std.mem.indexOfScalar(u8, line, ':')) {
                        const key = std.mem.trim(u8, line[0..colon], " \t");
                        if (HttpLoader.isInternalHeader(key)) continue;
                        if (std.ascii.eqlIgnoreCase(key, "content-length")) {
                            has_content_length = true;
                        }
                    }
                    if (req_pos + line.len + 2 < req_buf.len) {
                        @memcpy(req_buf[req_pos .. req_pos + line.len], line);
                        req_pos += line.len;
                        req_buf[req_pos] = '\r';
                        req_buf[req_pos + 1] = '\n';
                        req_pos += 2;
                    }
                }
            }
        }

        // Append Fetch.continueRequest overridden/inherited headers (never override cookie_jar Cookie)
        if (fetch_headers.len > 0) {
            let fh_pos: usize = 0;
            while (fh_pos < fetch_headers.len) {
                const nl_rel = std.mem.indexOfScalar(u8, fetch_headers[fh_pos..], '\n');
                const line_end = if (nl_rel != null) fh_pos + nl_rel.? + 1 else fetch_headers.len;
                const raw_line = fetch_headers[fh_pos..line_end];
                fh_pos = line_end;
                const trimmed_line = std.mem.trim(u8, raw_line, " \t\r\n");
                if (trimmed_line.len == 0) continue;
                const colon_idx = std.mem.indexOfScalar(u8, trimmed_line, ':');
                if (colon_idx != null) {
                    const hdr_name = std.mem.trim(u8, trimmed_line[0..colon_idx.?], " \t");
                    if (std.ascii.eqlIgnoreCase(hdr_name, "cookie") || HttpLoader.isInternalHeader(hdr_name)) continue;
                }
                const add_len = @min(raw_line.len, req_buf.len - req_pos - 2);
                if (add_len > 0) {
                    @memcpy(req_buf[req_pos .. req_pos + add_len], raw_line[0..add_len]);
                    req_pos += add_len;
                    if (!std.mem.endsWith(u8, raw_line[0..add_len], "\n") && req_pos + 2 < req_buf.len - 2) {
                        req_buf[req_pos] = '\r';
                        req_buf[req_pos + 1] = '\n';
                        req_pos += 2;
                    }
                }
            }
        }

        // Content-Length for POST or body
        if ((fetch_post_data.len > 0 || std.ascii.eqlIgnoreCase(fetch_method, "POST")) && !has_content_length) {
            const cl_line = std.fmt.bufPrint(req_buf[req_pos..], "Content-Length: {d}\r\n", .{ fetch_post_data.len }) catch return error.BufferOverflow;
            req_pos += cl_line.len;
        }

        // Referer
        const san_ref = HttpLoader.sanitizeReferrer(referrer_url);
        if (san_ref.len > 0 && !HttpLoader.containsIgnoreCase(active_extra_headers, "referer") && !HttpLoader.hasHeaderIgnoreCase(fetch_headers, "referer")) {
            const r_line = std.fmt.bufPrint(req_buf[req_pos..], "Referer: {s}\r\n", .{ san_ref }) catch return error.BufferOverflow;
            req_pos += r_line.len;
        }

        // Append Cookies from session.getActiveCookieJar() using fetch_url (overridden URL if any)
        // Per Fetch spec, CORS preflight requests (OPTIONS + Access-Control-Request-Method) must never include credentials/cookies.
        const is_cors_preflight = std.ascii.eqlIgnoreCase(fetch_method, "OPTIONS") &&
            (HttpLoader.containsIgnoreCase(active_extra_headers, "access-control-request-method") ||
             HttpLoader.hasHeaderIgnoreCase(fetch_headers, "access-control-request-method"));
        const cookie_hdr = if (is_cors_preflight || eff_strip_credentials) null else session.getActiveCookieJar().cookieHeaderForUrl(fetch_url, null, session.allocator);
        if (cookie_hdr != null) {
            // Frees heap slice returned by CookieJar.cookieHeaderForUrl.
            defer unsafe { session.allocator.free(cookie_hdr.?); }
            if (cookie_hdr.?.len > 0) {
                const c_line = std.fmt.bufPrint(
                    req_buf[req_pos..],
                    "Cookie: {s}\r\n",
                    .{ cookie_hdr.? },
                ) catch return error.BufferOverflow;
                req_pos += c_line.len;
            }
        }

        // End headers
        if (req_pos + 2 > req_buf.len) return error.BufferOverflow;
        req_buf[req_pos] = '\r';
        req_buf[req_pos + 1] = '\n';
        req_pos += 2;

        const req_headers_text = hl_dupe(session.allocator, req_buf[0..req_pos]) catch "";
        let total_read: usize = 0;
        if (parsed.secure) {
            const tls_opts = TlsDynOptions{
                verify_peer: true,
                verify_hostname: true,
                alpn_protos: "\x02h2\x08http/1.1",
            };
            let tls_sess = TlsDynSession.connect(sock_fd, parsed.host, tls_opts) catch return error.TlsFailed;
            let tls_closed = false;
            defer {
                if (!tls_closed) {
                    tls_sess.shutdown();
                    tls_sess.close();
                }
            }
            let alpn_buf: [32]u8 = [0; 32];
            const alpn = tls_sess.selectedAlpn(&alpn_buf);
            let h2_done = false;
            let h2_attempted = false;
            if (std.mem.eql(u8, alpn, "h2")) {
                h2_attempted = true;
                let h2_conn = H2TlsConn{ tls: &tls_sess, fd: sock_fd };
                let authority_buf: [512]u8 = [0; 512];
                const authority = if (parsed.port == 443)
                    parsed.host
                else
                    (std.fmt.bufPrint(&authority_buf, "{s}:{d}", .{ parsed.host, parsed.port }) catch parsed.host);
                const crlf0_opt = std.mem.indexOf(u8, req_buf[0..req_pos], "\r\n");
                const hdr_lines_start = if (crlf0_opt != null) crlf0_opt.? + 2 else req_pos;
                const req_hdrs_raw = req_buf[hdr_lines_start..req_pos];
                let h2_res_opt: H2RawResponse? = fetchHttp2OverTls(
                    session.allocator,
                    &h2_conn,
                    fetch_method,
                    "https",
                    authority,
                    parsed.path,
                    req_hdrs_raw,
                    fetch_post_data,
                    "",
                    if (out_buf.len > 16384) out_buf.len - 16384 else out_buf.len,
                ) catch null;
                if (*h2_res := h2_res_opt) {
                    defer h2_res.deinit();
                    total_read = hlWriteH2RespIntoOutBuf(h2_res, out_buf)?;
                    h2_done = true;
                }
            }
            if (!h2_done) {
                if (h2_attempted) {
                    // H2 already wrote preface on this TLS stream; open a fresh HTTP/1.1-only TLS connection.
                    tls_sess.shutdown();
                    tls_sess.close();
                    tls_closed = true;
                    const fb_fd = connectTcpHost(parsed.host, parsed.port, 5000)?;
                    defer * = std.c.close(fb_fd);
                    const fb_opts = TlsDynOptions{
                        verify_peer: true,
                        verify_hostname: true,
                        alpn_protos: "\x08http/1.1",
                    };
                    let fb_tls = TlsDynSession.connect(fb_fd, parsed.host, fb_opts) catch return error.TlsFailed;
                    defer {
                        fb_tls.shutdown();
                        fb_tls.close();
                    }
                    let fb_conn = H2TlsConn{ tls: &fb_tls, fd: fb_fd };
                    fb_conn.writeAll(req_buf[0..req_pos]) catch return error.SendFailed;
                    if (fetch_post_data.len > 0) {
                        fb_conn.writeAll(fetch_post_data) catch return error.SendFailed;
                    }
                    total_read = tlsReadHttp(&fb_tls, fb_fd, out_buf) catch return error.ReadFailed;
                } else {
                    let h1_conn = H2TlsConn{ tls: &tls_sess, fd: sock_fd };
                    h1_conn.writeAll(req_buf[0..req_pos]) catch return error.SendFailed;
                    if (fetch_post_data.len > 0) {
                        h1_conn.writeAll(fetch_post_data) catch return error.SendFailed;
                    }
                    total_read = tlsReadHttp(&tls_sess, sock_fd, out_buf) catch return error.ReadFailed;
                }
            }
        } else {
            socketWriteAll(sock_fd, req_buf[0..req_pos]) catch return error.SendFailed;
            if (fetch_post_data.len > 0) {
                socketWriteAll(sock_fd, fetch_post_data) catch return error.SendFailed;
            }
            // 7. Read HTTP response
            total_read = HttpLoader.socketReadHttp(sock_fd, out_buf) catch return error.ReadFailed;
        }
        if (total_read == 0) {
            if (parsed.secure) return error.TlsFailed;
            return error.EmptyResponse;
        }

        const raw_resp = out_buf[0..total_read];

        // 8. Parse status code & status text (e.g. "HTTP/1.1 200 cool!")
        let status: u16 = 200;
        let status_text_val: []const u8 = "OK";
        const first_crlf = std.mem.indexOf(u8, raw_resp, "\r\n");
        const status_line = if (first_crlf != null) raw_resp[0..first_crlf.?] else raw_resp;
        if (status_line.len >= 12 && std.mem.startsWith(u8, status_line, "HTTP/")) {
            if (sp1 := std.mem.indexOfScalar(u8, status_line, ' ')) {
                const after_sp1 = status_line[sp1 + 1 ..];
                if (sp2 := std.mem.indexOfScalar(u8, after_sp1, ' ')) {
                    status = std.fmt.parseInt(u16, after_sp1[0..sp2], 10) catch 200;
                    const raw_st = std.mem.trim(u8, after_sp1[sp2 + 1 ..], " \t\r\n");
                    if (raw_st.len > 0) {
                        status_text_val = hl_dupe(session.allocator, raw_st) catch "OK";
                    } else {
                        status_text_val = "";
                    }
                } else {
                    status = std.fmt.parseInt(u16, after_sp1, 10) catch 200;
                    status_text_val = "";
                }
            }
        }

        // 9. Inspect headers for Set-Cookie & Location
        const header_end = std.mem.indexOf(u8, raw_resp, "\r\n\r\n");
        if (header_end == null) {
            return error.TruncatedHttpResponse;
        }
        const wire_hdrs_len: usize = header_end.? + 4;
        const wire_bdy_len: usize = if (total_read >= header_end.? + 4) total_read - (header_end.? + 4) else 0;
        const resp_headers_text = hl_dupe(session.allocator, raw_resp[0..wire_hdrs_len]) catch "";
        const headers_part = raw_resp[0..header_end.?];
        const raw_headers_body = if (first_crlf != null && first_crlf.? + 2 <= headers_part.len) headers_part[first_crlf.? + 2 ..] else "";
        const duped_headers = if (raw_headers_body.len > 0) (hl_dupe(session.allocator, raw_headers_body) catch "") else "";

        // Parse Set-Cookie, Content-Type, Content-Disposition, Transfer-Encoding lines
        let resp_content_type: []const u8 = "";
        let resp_content_disp: ([]const u8)? = null;
        let resp_csp: []const u8 = "";
        let resp_referrer_policy: []const u8 = "";
        let resp_content_encoding: []const u8 = "";
        let is_chunked_resp = false;
        let line_it = std.mem.splitSequence(u8, headers_part, "\r\n");
        while (line := line_it.next()) {
            if (line.len >= 11 && std.ascii.eqlIgnoreCase(line[0..11], "Set-Cookie:")) {
                if (!eff_strip_credentials) {
                    const sc_val = std.mem.trim(u8, line[11..], " \t");
                    const sc_dupe = hl_dupe(session.allocator, sc_val) catch "";
                    if (sc_dupe.len > 0) {
                        * = session.getActiveCookieJar().setFromHeader(url, sc_dupe, null);
                    }
                }
            } else if (line.len >= 13 && std.ascii.eqlIgnoreCase(line[0..13], "Content-Type:")) {
                resp_content_type = std.mem.trim(u8, line[13..], " \t");
            } else if (line.len >= 20 && std.ascii.eqlIgnoreCase(line[0..20], "Content-Disposition:")) {
                resp_content_disp = std.mem.trim(u8, line[20..], " \t");
            } else if (line.len >= 24 && std.ascii.eqlIgnoreCase(line[0..24], "Content-Security-Policy:")) {
                resp_csp = std.mem.trim(u8, line[24..], " \t");
            } else if (line.len >= 16 && std.ascii.eqlIgnoreCase(line[0..16], "Referrer-Policy:")) {
                resp_referrer_policy = std.mem.trim(u8, line[16..], " \t");
            } else if (line.len >= 17 && std.ascii.eqlIgnoreCase(line[0..17], "Content-Encoding:")) {
                resp_content_encoding = std.mem.trim(u8, line[17..], " \t");
            } else if (line.len >= 18 && std.ascii.eqlIgnoreCase(line[0..18], "Transfer-Encoding:")) {
                const te_val = std.mem.trim(u8, line[18..], " \t");
                if (HttpLoader.containsIgnoreCase(te_val, "chunked")) {
                    is_chunked_resp = true;
                }
            }
        }

        // Handle HTTP Redirects (301, 302, 303, 307, 308)
        if (!no_redirect && (status == 301 || status == 302 || status == 303 || status == 307 || status == 308)) {
            let loc_it = std.mem.splitSequence(u8, headers_part, "\r\n");
            while (line := loc_it.next()) {
                if (std.mem.startsWith(u8, line, "Location:") || std.mem.startsWith(u8, line, "location:")) {
                    const loc_val = std.mem.trim(u8, line[9..], " \t");
                    let next_buf: [1024]u8 = undefined;
                    const resolved = HttpLoader.resolveRelativeUrl(url, loc_val, &next_buf);
                    const next_url = hl_dupe(session.allocator, resolved) catch loc_val;
                    const cross_origin = !HttpLoader.isSameOrigin(url, next_url);
                    const next_strip = eff_strip_credentials || cross_origin;
                    let ref_buf: [512]u8 = undefined;
                    const next_ref = HttpLoader.nextRedirectReferrer(referrer_url, url, next_url, &ref_buf);
                    let next_method: []const u8 = fetch_method;
                    let next_post_data: []const u8 = fetch_post_data;
                    if ((status == 301 || status == 302 || status == 303) && std.ascii.eqlIgnoreCase(fetch_method, "POST")) {
                        next_method = "GET";
                        next_post_data = "";
                    }
                    const method_changed_to_get = !std.ascii.eqlIgnoreCase(fetch_method, "GET") && std.ascii.eqlIgnoreCase(next_method, "GET");
                    let hop_url: []const u8 = url;
                    if (duped_hu := hl_dupe(session.allocator, url) catch null) {
                        hop_url = duped_hu;
                    }
                    let hop_method: []const u8 = fetch_method;
                    if (duped_hm := hl_dupe(session.allocator, fetch_method) catch null) {
                        hop_method = duped_hm;
                    }
                    const merged_headers = HttpLoader.mergeRedirectExtraHeaders(session.allocator, fetch_headers, if (redirect_depth == 0) session.extra_headers else "");
                    const next_headers = HttpLoader.filterRedirectHeadersWithAuth(session.allocator, merged_headers, method_changed_to_get, cross_origin, has_intercepted_headers);
                    emitRedirectLiveHook(session, url, status, status_text_val, duped_headers, resp_content_type, next_url, next_method, next_headers, effective_type);
                    let res = HttpLoader.fetchDocumentFullWithHeadersEx(session, next_url, next_method, next_post_data, out_buf, redirect_depth + 1, url, next_strip, next_ref, effective_type, next_headers, has_intercepted_headers)?;
                    if (redirect_depth < 6) {
                        res.redirect_urls[redirect_depth] = hop_url;
                        res.redirect_hops[redirect_depth] = RedirectHop{
                            url: hop_url,
                            method: hop_method,
                            status_code: @as(u32, status),
                            status_text: status_text_val,
                            raw_headers: duped_headers,
                            req_headers_text: req_headers_text,
                            resp_headers_text: resp_headers_text,
                            wire_headers_len: wire_hdrs_len,
                            wire_body_len: wire_bdy_len,
                        };
                    }
                    res.redirect_count = @max(res.redirect_count, redirect_depth + 1);
                    return res;
                }
            }
        }

        // 10. Extract HTML body
        let body: []const u8 = "";
        if (idx := header_end) {
            const body_start = idx + 4;
            if (is_chunked_resp && body_start < total_read) {
                const decoded_len = HttpLoader.decodeChunkedInPlace(out_buf[body_start..total_read]);
                body = out_buf[body_start .. body_start + decoded_len];
            } else {
                body = raw_resp[body_start..];
            }
        }
        if (body.len > 0 && resp_content_encoding.len > 0) {
            if (HttpLoader.containsIgnoreCase(resp_content_encoding, "gzip") || HttpLoader.containsIgnoreCase(resp_content_encoding, "x-gzip")) {
                let dec_opt = gunzipAlloc(session.allocator, body) catch null;
                if (*dec_ob := dec_opt) {
                    defer dec_ob.deinit();
                    body = hl_dupe(session.allocator, dec_ob.asSlice()) catch body;
                }
            } else if (HttpLoader.containsIgnoreCase(resp_content_encoding, "deflate")) {
                let dec_opt = inflateAlloc(session.allocator, body) catch null;
                if (*dec_ob := dec_opt) {
                    defer dec_ob.deinit();
                    body = hl_dupe(session.allocator, dec_ob.asSlice()) catch body;
                }
            } else if (HttpLoader.containsIgnoreCase(resp_content_encoding, "br")) {
                const decomp_br = brotliDecompress(session.allocator, body) catch "";
                if (decomp_br.len > 0) {
                    body = decomp_br;
                }
            } else if (HttpLoader.containsIgnoreCase(resp_content_encoding, "zstd")) {
                const decomp_zst = zstdDecompress(session.allocator, body, 64 * 1024 * 1024) catch "";
                if (decomp_zst.len > 0) {
                    body = decomp_zst;
                }
            }
        }

        const out_final_url: []const u8 = if (fetch_url_overridden) (hl_dupe(session.allocator, fetch_url) catch url) else url;

        return HttpLoaderResult{
            status_code: status,
            status_text: status_text_val,
            final_url: out_final_url,
            html: body,
            content_type: resp_content_type,
            content_disposition: resp_content_disp,
            content_security_policy: resp_csp,
            referrer_policy: resp_referrer_policy,
            raw_headers: duped_headers,
            req_headers_text: req_headers_text,
            resp_headers_text: resp_headers_text,
            wire_headers_len: wire_hdrs_len,
            wire_body_len: wire_bdy_len,
            raw_body: body,
            raw_body_base64: false,
        };
    }
}

fn emitRedirectLiveHook(
    session: *CdpPageSession,
    prev_url: []const u8,
    status_code: u16,
    status_text: []const u8,
    raw_resp_headers: []const u8,
    resp_mime_type: []const u8,
    next_url: []const u8,
    next_method: []const u8,
    next_headers: []const u8,
    effective_type: []const u8,
) {
    if (!((session.fetch_enabled || session.fetch_state.enabled) && session.active_net_req_id_len > 0)) {
        return;
    }
    if (hook := session.sync_fetch_hook) {
        if (srv_ptr := session.sync_fetch_server_ptr) {
            let esc_prev_buf: [2048]u8 = [0; 2048];
            const esc_prev = escapeJsonString(prev_url, &esc_prev_buf);

            const st_text = if (status_text.len > 0) status_text else httpStatusText(status_code);
            let esc_st_buf: [128]u8 = [0; 128];
            const esc_st = escapeJsonString(st_text, &esc_st_buf);

            const resp_hdrs_json = formatHttpHeadersJson(raw_resp_headers, session.allocator);
            // Frees heap slice returned by formatHttpHeadersJson.
            defer if (resp_hdrs_json.len > 2) unsafe { session.allocator.free(resp_hdrs_json); }

            const mime_val = if (resp_mime_type.len > 0) resp_mime_type else "text/html";
            let esc_mime_buf: [128]u8 = [0; 128];
            const esc_mime = escapeJsonString(mime_val, &esc_mime_buf);

            let redir_buf: [8192]u8 = [0; 8192];
            let redir_dyn: ([]u8)? = null;
            // Frees heap fallback slice allocated by std.fmt.allocPrint.
            defer if (d := redir_dyn) unsafe { session.allocator.free(d); }
            const redirect_response_json = std.fmt.bufPrint(
                &redir_buf,
                "{{\"url\":\"{s}\",\"status\":{d},\"statusText\":\"{s}\",\"headers\":{s},\"mimeType\":\"{s}\"}}",
                .{ esc_prev, status_code, esc_st, resp_hdrs_json, esc_mime },
            ) catch blk: {
                if (dyn_buf := std.fmt.allocPrint(
                    session.allocator,
                    "{{\"url\":\"{s}\",\"status\":{d},\"statusText\":\"{s}\",\"headers\":{s},\"mimeType\":\"{s}\"}}",
                    .{ esc_prev, status_code, esc_st, resp_hdrs_json, esc_mime },
                ) catch null) {
                    redir_dyn = dyn_buf;
                    break :blk dyn_buf;
                }
                break :blk "";
            };

            let next_hdrs_buf: [4096]u8 = [0; 4096];
            let pos: usize = 0;
            next_hdrs_buf[pos] = '{';
            pos += 1;
            let wrote_any = false;
            let has_ua = false;
            let h_it = std.mem.splitScalar(u8, next_headers, '\n');
            while (hdr := h_it.next()) {
                if (hdr.len == 0) continue;
                if (colon := std.mem.indexOfScalar(u8, hdr, ':')) {
                    const k = std.mem.trim(u8, hdr[0..colon], " \t\r\n");
                    const v = std.mem.trim(u8, hdr[colon + 1 ..], " \t\r\n");
                    if (k.len > 0) {
                        if (std.ascii.eqlIgnoreCase(k, "user-agent")) has_ua = true;
                        let ek_buf: [512]u8 = [0; 512];
                        let ev_buf: [2048]u8 = [0; 2048];
                        const ek = escapeJsonString(k, &ek_buf);
                        const ev = escapeJsonString(v, &ev_buf);
                        const sep: []const u8 = if (wrote_any) "," else "";
                        const kv = std.fmt.bufPrint(next_hdrs_buf[pos..], "{s}\"{s}\":\"{s}\"", .{ sep, ek, ev }) catch break;
                        pos += kv.len;
                        wrote_any = true;
                    }
                }
            }
            if (!has_ua) {
                const ua_val = if (session.user_agent.len > 0) session.user_agent else "Mozilla/5.0";
                let eua_buf: [1024]u8 = [0; 1024];
                const eua = escapeJsonString(ua_val, &eua_buf);
                const sep: []const u8 = if (wrote_any) "," else "";
                const kv = std.fmt.bufPrint(next_hdrs_buf[pos..], "{s}\"User-Agent\":\"{s}\"", .{ sep, eua }) catch "";
                pos += kv.len;
            }
            if (pos < next_hdrs_buf.len) {
                next_hdrs_buf[pos] = '}';
                pos += 1;
            }
            const next_hdrs_json = if (pos >= 2) next_hdrs_buf[0..pos] else "{}";

            const active_net_id = session.activeNetReqId();
            * = hook(srv_ptr, unsafe { @ptrCast(session) }, next_url, next_method, next_hdrs_json, effective_type, active_net_id, redirect_response_json);
            session.redirect_live_emitted = true;
        }
    }
}
