// src/net/http_simple.cp
// Lightweight HTTP/HTTPS GET fetcher for CapSurf Lite profile.
// Uses CP stdlib `cap:http/client`, `cap:http/method`, `cap:http/encoding`, `cap:pack`,
// and `cap:col` OwnedBytes with zero `cdp/*`, `js/*`, or `std.crypto` dependencies.

import { OwnedBytes } from "cap:col";
import { HTTPClient } from "cap:http/client";
import { Method } from "cap:http/method";
import { Encoding } from "cap:http/encoding";
import { brotliDecompress, gunzipAlloc, inflateAlloc, zstdDecompress } from "cap:pack";

@c {
    struct SimpleAddrInfo {
        ai_flags: i32;
        ai_family: i32;
        ai_socktype: i32;
        ai_protocol: i32;
        ai_addrlen: u32;
        ai_addr: *!?;
        ai_canonname: *!?;
        ai_next: (*SimpleAddrInfo)?;
    }
    fn getaddrinfo(node: [*:0]const u8, service: [*:0]const u8, hints: *const SimpleAddrInfo, res: *((*SimpleAddrInfo)?)): i32;
    fn freeaddrinfo(res: *SimpleAddrInfo);
    fn socket(domain: i32, sock_type: i32, protocol: i32): i32;
    fn connect(fd: i32, addr: *!?, addrlen: u32): i32;
    fn send(fd: i32, buf: [*]const u8, len: usize, flags: i32): isize;
    fn recv(fd: i32, buf: [*]u8, len: usize, flags: i32): isize;
    fn pipe(fds: *[2]i32): i32;
    fn fork(): i32;
    fn dup2(oldfd: i32, newfd: i32): i32;
    fn execvp(file: [*c]const u8, argv: [*]const *!?): i32;
    fn waitpid(pid: i32, status: *i32, options: i32): i32;
    fn _exit(status: i32);
}

const SIMPLE_AF_UNSPEC: i32 = 0;
const SIMPLE_SOCK_STREAM: i32 = 1;
const SIMPLE_MAX_REDIRECTS: u8 = 8;
const SIMPLE_MAX_BODY_BYTES: usize = 16 * 1024 * 1024;
const SIMPLE_MAX_DECOMPRESSED_BYTES: usize = 64 * 1024 * 1024;
const SIMPLE_DEFAULT_USER_AGENT: [:0]const u8 = "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/136.0.0.0 Safari/537.36";
const SIMPLE_DEFAULT_ACCEPT_ENCODING: [:0]const u8 = "gzip, deflate, br, zstd";
const SIMPLE_DEFAULT_ACCEPT_ENCODING_HDR: [:0]const u8 = "Accept-Encoding: gzip, deflate, br, zstd";

fn simpleFindHeaderValue(headers: []const u8, target_name: []const u8): ([]const u8)? {
    let pos: usize = 0;
    while (pos < headers.len) {
        const nl_rel = std.mem.indexOfScalar(u8, headers[pos..], '\n');
        const line_end = if (nl_rel != null) pos + nl_rel.? else headers.len;
        const line = std.mem.trim(u8, headers[pos..line_end], " \t\r\n");
        pos = if (nl_rel != null) line_end + 1 else headers.len;
        if (colon := std.mem.indexOfScalar(u8, line, ':')) {
            if (std.ascii.eqlIgnoreCase(std.mem.trim(u8, line[0..colon], " \t"), target_name)) {
                return std.mem.trim(u8, line[colon + 1 ..], " \t");
            }
        }
    }
    return null;
}

fn simpleResolveRedirectUrl(client: *const HTTPClient, location: []const u8, out: []u8): ([]const u8)? {
    const loc = std.mem.trim(u8, location, " \t\r\n");
    if (loc.len == 0) return null;
    if (std.ascii.startsWithIgnoreCase(loc, "http://") || std.ascii.startsWithIgnoreCase(loc, "https://")) {
        if (loc.len > out.len) return null;
        @memcpy(out[0..loc.len], loc);
        return out[0..loc.len];
    }
    const scheme: []const u8 = if (client.is_ssl) "https" else "http";
    if (std.mem.startsWith(u8, loc, "//")) {
        return std.fmt.bufPrint(out, "{s}:{s}", .{ scheme, loc }) catch null;
    }
    const default_port: u16 = if (client.is_ssl) 443 else 80;
    const slash: []const u8 = if (loc[0] == '/') "" else "/";
    if (client.port != default_port) {
        return std.fmt.bufPrint(out, "{s}://{s}:{d}{s}{s}", .{ scheme, client.hostname, client.port, slash, loc }) catch null;
    }
    return std.fmt.bufPrint(out, "{s}://{s}{s}{s}", .{ scheme, client.hostname, slash, loc }) catch null;
}

fn simpleStripUtf8Bom(allocator: std.mem.Allocator, data: []const u8): OwnedBytes! {
    let slice = data;
    if (slice.len >= 3 && slice[0] == 0xEF && slice[1] == 0xBB && slice[2] == 0xBF) slice = slice[3..];
    return OwnedBytes.fromSlice(allocator, slice);
}

fn simpleFetchHttpsCurl(allocator: std.mem.Allocator, url: []const u8): OwnedBytes! {
    if (url.len == 0 || url.len >= 4095) return error.InvalidUrl;
    let url_z: [4096]u8 = [0; 4096];
    @memcpy(url_z[0..url.len], url);
    url_z[url.len] = 0;

    let fds: [2]i32 = [-1, -1];
    if (unsafe { pipe(&fds) } != 0) return error.HttpsFetchFailed;
    const pid = unsafe { fork() };
    if (pid < 0) {
        * = std.c.close(fds[0]); * = std.c.close(fds[1]);
        return error.HttpsFetchFailed;
    }
    if (pid == 0) {
        * = std.c.close(fds[0]);
        * = unsafe { dup2(fds[1], 1) };
        * = std.c.close(fds[1]);
        const devnull = std.c.open("/dev/null", .{ .ACCMODE = .WRONLY });
        if (devnull >= 0) { * = unsafe { dup2(devnull, 2) }; * = std.c.close(devnull); }
        let argv: [11]*!? = [null; 11];
        argv[0] = unsafe { @ptrCast(@constCast("curl".ptr)) };
        argv[1] = unsafe { @ptrCast(@constCast("-sSL".ptr)) };
        argv[2] = unsafe { @ptrCast(@constCast("--max-time".ptr)) };
        argv[3] = unsafe { @ptrCast(@constCast("15".ptr)) };
        argv[4] = unsafe { @ptrCast(@constCast("-A".ptr)) };
        argv[5] = unsafe { @ptrCast(@constCast(SIMPLE_DEFAULT_USER_AGENT.ptr)) };
        argv[6] = unsafe { @ptrCast(@constCast("-H".ptr)) };
        argv[7] = unsafe { @ptrCast(@constCast(SIMPLE_DEFAULT_ACCEPT_ENCODING_HDR.ptr)) };
        argv[8] = unsafe { @ptrCast(@constCast("--".ptr)) };
        argv[9] = unsafe { @ptrCast(&url_z) };
        * = unsafe { execvp("curl", @ptrCast(&argv)) };
        unsafe { _exit(127); }
    }

    * = std.c.close(fds[1]);
    let out = OwnedBytes.init(allocator);
    let chunk: [8192]u8 = [0; 8192];
    while (out.len < SIMPLE_MAX_BODY_BYTES) {
        const n = std.c.read(fds[0], &chunk, chunk.len);
        if (n <= 0) break;
        out.appendSlice(chunk[0..@as(usize, @intCast(n))])?;
    }
    * = std.c.close(fds[0]);
    let status: i32 = 0;
    * = unsafe { waitpid(pid, &status, 0) };
    if (status != 0 && out.len == 0) return error.HttpsFetchFailed;
    return simpleStripUtf8Bom(allocator, out.asSlice());
}

fn simpleHasCustomHeader(client: *const HTTPClient, target_name: []const u8): bool {
    if (h := client.headers) {
        let i: usize = 0;
        while (i < h.count()) : (i += 1) {
            if (entry := h.at(i)) {
                if (std.ascii.eqlIgnoreCase(entry.name, target_name)) return true;
            }
        }
    }
    return false;
}

fn simpleFormatRequest(client: *const HTTPClient, buf: []u8): ([]const u8)! {
    let pos: usize = 0;

    const line = std.fmt.bufPrint(buf[pos..], "{s} {s} HTTP/1.1\r\n", .{ client.method.toString(), client.path }) catch return error.RequestFormatFailed;
    pos += line.len;

    let host_line: []const u8 = "";
    if (client.port == 80 || client.port == 443) {
        host_line = std.fmt.bufPrint(buf[pos..], "Host: {s}\r\n", .{ client.hostname }) catch return error.RequestFormatFailed;
    } else {
        host_line = std.fmt.bufPrint(buf[pos..], "Host: {s}:{d}\r\n", .{ client.hostname, client.port }) catch return error.RequestFormatFailed;
    }
    pos += host_line.len;

    if (!simpleHasCustomHeader(client, "user-agent")) {
        const ua_line = std.fmt.bufPrint(buf[pos..], "User-Agent: {s}\r\n", .{ SIMPLE_DEFAULT_USER_AGENT }) catch return error.RequestFormatFailed;
        pos += ua_line.len;
    }
    if (!simpleHasCustomHeader(client, "accept")) {
        const accept_line = "Accept: */*\r\n";
        if (pos + accept_line.len > buf.len) return error.RequestFormatFailed;
        @memcpy(buf[pos .. pos + accept_line.len], accept_line);
        pos += accept_line.len;
    }
    if (!simpleHasCustomHeader(client, "accept-encoding")) {
        const ae_line = std.fmt.bufPrint(buf[pos..], "Accept-Encoding: {s}\r\n", .{ SIMPLE_DEFAULT_ACCEPT_ENCODING }) catch return error.RequestFormatFailed;
        pos += ae_line.len;
    }

    const conn_hdr: []const u8 = if (client.keep_alive) "Connection: keep-alive\r\n" else "Connection: close\r\n";
    if (pos + conn_hdr.len > buf.len) return error.RequestFormatFailed;
    @memcpy(buf[pos .. pos + conn_hdr.len], conn_hdr);
    pos += conn_hdr.len;

    if (h := client.headers) {
        let i: usize = 0;
        while (i < h.count()) : (i += 1) {
            if (entry := h.at(i)) {
                const custom_hdr = std.fmt.bufPrint(buf[pos..], "{s}: {s}\r\n", .{ entry.name, entry.value }) catch return error.RequestFormatFailed;
                pos += custom_hdr.len;
            }
        }
    }

    if (client.body.len > 0) {
        const cl_hdr = std.fmt.bufPrint(buf[pos..], "Content-Length: {d}\r\n\r\n", .{ client.body.len }) catch return error.RequestFormatFailed;
        pos += cl_hdr.len;
        if (pos + client.body.len > buf.len) return error.RequestFormatFailed;
        @memcpy(buf[pos .. pos + client.body.len], client.body);
        pos += client.body.len;
    } else {
        const end_hdr = "\r\n";
        if (pos + end_hdr.len > buf.len) return error.RequestFormatFailed;
        @memcpy(buf[pos .. pos + end_hdr.len], end_hdr);
        pos += end_hdr.len;
    }

    return buf[0..pos];
}

fn simpleFetchHttpOnce(allocator: std.mem.Allocator, client: *HTTPClient): OwnedBytes! {
    if (client.hostname.len == 0 || client.hostname.len >= 255) return error.InvalidHost;
    let host_z: [256]u8 = [0; 256];
    @memcpy(host_z[0..client.hostname.len], client.hostname);
    host_z[client.hostname.len] = 0;

    let port_z: [16]u8 = [0; 16];
    const port_s = std.fmt.bufPrint(port_z[0..15], "{d}", .{client.port}) catch return error.InvalidPort;
    port_z[port_s.len] = 0;

    const hints = SimpleAddrInfo{
        ai_flags: 0, ai_family: SIMPLE_AF_UNSPEC, ai_socktype: SIMPLE_SOCK_STREAM,
        ai_protocol: 0, ai_addrlen: 0, ai_addr: null, ai_canonname: null, ai_next: null,
    };
    let res_ptr: (*SimpleAddrInfo)? = null;
    if (unsafe { getaddrinfo(@ptrCast(&host_z), @ptrCast(&port_z), &hints, &res_ptr) } != 0 || res_ptr == null) {
        return error.DnsResolveFailed;
    }
    defer unsafe { freeaddrinfo(res_ptr.?); }

    let sock_fd: i32 = -1;
    let cur = res_ptr;
    while (ai := cur) {
        const fd = unsafe { socket(ai.ai_family, ai.ai_socktype, ai.ai_protocol) };
        if (fd >= 0) {
            if (unsafe { connect(fd, ai.ai_addr, ai.ai_addrlen) } == 0) { sock_fd = fd; break; }
            * = std.c.close(fd);
        }
        cur = ai.ai_next;
    }
    if (sock_fd < 0) return error.ConnectionFailed;
    defer * = std.c.close(sock_fd);

    let req_buf: [4096]u8 = [0; 4096];
    const req = simpleFormatRequest(client, &req_buf)?;
    let sent: usize = 0;
    while (sent < req.len) {
        const n = unsafe { send(sock_fd, req.ptr + sent, req.len - sent, 0) };
        if (n <= 0) return error.SendFailed;
        sent += @as(usize, @intCast(n));
    }

    let raw = OwnedBytes.init(allocator);
    let chunk: [8192]u8 = [0; 8192];
    while (raw.len < SIMPLE_MAX_BODY_BYTES) {
        const n = unsafe { recv(sock_fd, &chunk, chunk.len, 0) };
        if (n <= 0) break;
        raw.appendSlice(chunk[0..@as(usize, @intCast(n))])?;
    }
    return raw;
}

fn simpleContainsIgnoreCase(hay: []const u8, needle: []const u8): bool {
    if (needle.len == 0) return true;
    if (needle.len > hay.len) return false;
    let i: usize = 0;
    while (i + needle.len <= hay.len) : (i += 1) {
        if (std.ascii.eqlIgnoreCase(hay[i .. i + needle.len], needle)) return true;
    }
    return false;
}

/// Lightweight HTTP/HTTPS GET fetcher returning decoded UTF-8 HTML body as OwnedBytes.
pub fn fetchHttpSimple(allocator: std.mem.Allocator, url: []const u8): OwnedBytes! {
    if (std.mem.startsWith(u8, url, "data:text/html,")) return simpleStripUtf8Bom(allocator, url["data:text/html,".len..]);
    if (std.ascii.startsWithIgnoreCase(url, "https://")) return simpleFetchHttpsCurl(allocator, url);

    let url_buf: [8192]u8 = [0; 8192];
    if (url.len == 0 || url.len > url_buf.len) return error.InvalidUrl;
    @memcpy(url_buf[0..url.len], url);
    let cur_len = url.len;

    let hop: u8 = 0;
    while (hop <= SIMPLE_MAX_REDIRECTS) : (hop += 1) {
        const cur_url = url_buf[0..cur_len];
        if (std.ascii.startsWithIgnoreCase(cur_url, "https://")) return simpleFetchHttpsCurl(allocator, cur_url);
        let client = HTTPClient.init(Method.GET, cur_url);
        client.keep_alive = false;

        let raw = simpleFetchHttpOnce(allocator, &client)?;
        const raw_slice = raw.asSlice();
        const status = HTTPClient.parseResponseStatus(raw_slice) ?? 200;
        const sep = std.mem.indexOf(u8, raw_slice, "\r\n\r\n") ?? return error.MalformedResponse;
        const hdrs = raw_slice[0..sep];
        let body = HTTPClient.parseResponseBody(raw_slice);

        if (status == 301 || status == 302 || status == 303 || status == 307 || status == 308) {
            if (loc := simpleFindHeaderValue(hdrs, "location")) {
                let next_buf: [4096]u8 = [0; 4096];
                if (resolved := simpleResolveRedirectUrl(&client, loc, &next_buf)) {
                    @memcpy(url_buf[0..resolved.len], resolved);
                    cur_len = resolved.len;
                    continue;
                }
            }
        }

        let unchunked = OwnedBytes.init(allocator);
        if (te := simpleFindHeaderValue(hdrs, "transfer-encoding")) {
            if (simpleContainsIgnoreCase(te, "chunked")) {
                unchunked.reserve(body.len + 16)?;
                const dec_len = HTTPClient.decodeChunkedBody(body, unchunked.buf[0..unchunked.buf.len]) catch body.len;
                unchunked.len = @min(dec_len, unchunked.buf.len);
                unchunked.items = unchunked.buf[0..unchunked.len];
                body = unchunked.asSlice();
            }
        }

        if (ce := simpleFindHeaderValue(hdrs, "content-encoding")) {
            if (enc := Encoding.fromString(ce)) {
                if (enc == Encoding.Gzip) {
                    let dec_opt = gunzipAlloc(allocator, body) catch null;
                    if (*dec_ob := dec_opt) {
                        defer dec_ob.deinit();
                        return simpleStripUtf8Bom(allocator, dec_ob.asSlice());
                    }
                } else if (enc == Encoding.Deflate) {
                    let dec_opt = inflateAlloc(allocator, body) catch null;
                    if (*dec_ob := dec_opt) {
                        defer dec_ob.deinit();
                        return simpleStripUtf8Bom(allocator, dec_ob.asSlice());
                    }
                } else if (enc == Encoding.Brotli) {
                    const dec_buf = brotliDecompress(allocator, body) catch "";
                    if (dec_buf.len > 0) {
                        defer unsafe { allocator.free(dec_buf); }
                        return simpleStripUtf8Bom(allocator, dec_buf);
                    }
                } else if (enc == Encoding.Zstd) {
                    const dec_buf = zstdDecompress(allocator, body, SIMPLE_MAX_DECOMPRESSED_BYTES) catch "";
                    if (dec_buf.len > 0) {
                        defer unsafe { allocator.free(dec_buf); }
                        return simpleStripUtf8Bom(allocator, dec_buf);
                    }
                }
            }
        }
        return simpleStripUtf8Bom(allocator, body);
    }
    return error.TooManyRedirects;
}
