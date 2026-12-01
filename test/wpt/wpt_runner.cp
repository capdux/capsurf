import { CdpBrowserLaunchOptions, CdpNativeWsTransport, CdpFrameScanner } from "cap:cdp";

@c {
    struct Timespec {
        tv_sec: i64,
        tv_nsec: i64,
    }
    struct Timeval {
        tv_sec: i64,
        tv_usec: i64,
    }
    struct SockAddrIn {
        sin_family: u16,
        sin_port: u16,
        sin_addr: u32,
        sin_zero: [8]u8,
    }
    fn clock_gettime(clk_id: i32, tp: *Timespec): i32;
    fn fopen(path: [*:0]const u8, mode: [*:0]const u8): *!?;
    fn fread(ptr: [*]u8!, size: usize, nmemb: usize, stream: *!): usize;
    fn fwrite(ptr: [*]const u8!, size: usize, nmemb: usize, stream: *!): usize;
    fn fseek(stream: *!, offset: i64, whence: i32): i32;
    fn ftell(stream: *!): i64;
    fn fclose(stream: *!): i32;
    fn opendir(name: [*:0]const u8): *!?;
    fn closedir(dirp: *!): i32;
    fn setsockopt(sockfd: i32, level: i32, optname: i32, optval: *const!, optlen: u32): i32;
    fn open(path: [*:0]const u8, oflag: i32): i32;
    fn dup2(oldfd: i32, newfd: i32): i32;
    fn execvp(file: [*:0]const u8, argv: [*:null]const ([*:0]const u8)?): i32;
}

const SEEK_SET: i32 = 0;
const SEEK_END: i32 = 2;
const SOL_SOCKET: i32 = 1;
const SO_REUSEADDR: i32 = 2;
const SO_RCVTIMEO: i32 = 20;

const WPT_DIR_DEFAULT: []const u8 = "/data/dev/capsurf/test/wpt/.wpt";
const TESTS_FILE_DEFAULT: []const u8 = "/data/dev/capsurf/test/wpt/wpt-tests.json";
const BIN_DEFAULT: []const u8 = "/data/dev/capsurf/bin_dev/main";
const OUT_DEFAULT: []const u8 = "/data/dev/capsurf/tmp/wpt_cp_res.json";

const STATUS_PASS: u8 = 0;
const STATUS_FAIL: u8 = 1;
const STATUS_TIMEOUT: u8 = 2;

const TESTHARNESS_REPORT_JS: []const u8 =
    "if (typeof setup === 'function') { try { setup({ output: false }); } catch (e) {} }\n" ++
    "if (typeof add_completion_callback === 'function') {\n" ++
    "  add_completion_callback(function(tests, harness_status) {\n" ++
    "    var pass = 0, fail = 0, timeout = 0, notrun = 0;\n" ++
    "    var msgs = [];\n" ++
    "    if (tests && tests.length) {\n" ++
    "      for (var i = 0; i < tests.length; i++) {\n" ++
    "        var t = tests[i];\n" ++
    "        if (t.status === 0) pass++;\n" ++
    "        else if (t.status === 2) timeout++;\n" ++
    "        else if (t.status === 3) notrun++;\n" ++
    "        else {\n" ++
    "          fail++;\n" ++
    "          if (msgs.length < 3) msgs.push((t.name || '') + ': ' + (t.message || 'fail'));\n" ++
    "        }\n" ++
    "      }\n" ++
    "    }\n" ++
    "    var hs = harness_status ? harness_status.status : -1;\n" ++
    "    window.__wpt_results = {\n" ++
    "      done: true,\n" ++
    "      harness_status: hs,\n" ++
    "      harness_message: harness_status ? (harness_status.message || '') : '',\n" ++
    "      pass: pass,\n" ++
    "      fail: fail,\n" ++
    "      timeout: timeout,\n" ++
    "      notrun: notrun,\n" ++
    "      total: tests ? tests.length : 0,\n" ++
    "      error: msgs.join(' | ')\n" ++
    "    };\n" ++
    "  });\n" ++
    "}\n";

fn toZ(alloc: std.mem.Allocator, s: []const u8): ([:0]u8)? {
    let raw = alloc.alloc(u8, s.len + 1) catch return null;
    if (s.len > 0) @memcpy(raw[0..s.len], s);
    raw[s.len] = 0;
    return raw[0..s.len :0];
}

fn isDirPath(alloc: std.mem.Allocator, path: []const u8): bool {
    const z = toZ(alloc, path) orelse return false;
    defer alloc.free(z);
    const dp = opendir(z.ptr) orelse return false;
    * = closedir(dp);
    return true;
}

fn readFileAlloc(alloc: std.mem.Allocator, path: []const u8, max_bytes: usize): ([]u8)? {
    const z = toZ(alloc, path) orelse return null;
    defer alloc.free(z);
    const fp = fopen(z.ptr, "rb") orelse return null;
    defer * = fclose(fp);
    if (fseek(fp, 0, SEEK_END) != 0) return null;
    const sz_i = ftell(fp);
    if (sz_i < 0) return null;
    const sz: usize = sz_i as usize;
    if (sz > max_bytes) return null;
    if (fseek(fp, 0, SEEK_SET) != 0) return null;
    let buf = alloc.alloc(u8, sz) catch return null;
    if (sz > 0) {
        const ptr: [*]u8! = unsafe { @ptrCast(buf.ptr) };
        const got = fread(ptr, 1, sz, fp);
        if (got != sz) {
            alloc.free(buf);
            return null;
        }
    }
    return buf;
}

fn writeFileAll(alloc: std.mem.Allocator, path: []const u8, data: []const u8): bool {
    const z = toZ(alloc, path) orelse return false;
    defer alloc.free(z);
    const fp = fopen(z.ptr, "wb") orelse return false;
    defer * = fclose(fp);
    if (data.len > 0) {
        const ptr: [*]const u8! = unsafe { @ptrCast(data.ptr) };
        const written = fwrite(ptr, 1, data.len, fp);
        return written == data.len;
    }
    return true;
}

fn nowMs(): i64 {
    let ts = Timespec{ tv_sec: 0, tv_nsec: 0 };
    * = clock_gettime(1, *ts);
    return ts.tv_sec * 1000 + @divTrunc(ts.tv_nsec, 1_000_000);
}

fn sleepMs(ms: i64) {
    if (ms <= 0) return;
    const ts = Timespec{
        tv_sec: @divTrunc(ms, 1000),
        tv_nsec: @mod(ms, 1000) * 1_000_000,
    };
    const ts_ptr: *const std.c.timespec = unsafe { @ptrCast(&ts) };
    * = std.c.nanosleep(ts_ptr, null);
}

fn readVmHwmKb(): u64 {
    const fp = fopen("/proc/self/status", "r") orelse return 0;
    defer * = fclose(fp);
    let buf: [4096]u8 = undefined;
    const ptr: [*]u8! = unsafe { @ptrCast(&buf[0]) };
    const n = fread(ptr, 1, buf.len, fp);
    const content = buf[0..n];
    let it = std.mem.splitScalar(u8, content, '\n');
    while (line := it.next()) {
        if (std.mem.startsWith(u8, line, "VmHWM:")) {
            const rest = std.mem.trim(u8, line["VmHWM:".len..], " \tkB");
            return std.fmt.parseInt(u64, rest, 10) catch 0;
        }
    }
    return 0;
}

fn htons(port: u16): u16 {
    return ((port & 0x00ff) << 8) | ((port & 0xff00) >> 8);
}

fn htonl(ip: u32): u32 {
    return ((ip & 0x000000ff) << 24) |
        ((ip & 0x0000ff00) << 8) |
        ((ip & 0x00ff0000) >> 8) |
        ((ip & 0xff000000) >> 24);
}

fn sendAllFd(fd: i32, data: []const u8): bool {
    let sent: usize = 0;
    while (sent < data.len) {
        const n = std.c.send(fd, data.ptr + sent, data.len - sent, 0);
        if (n <= 0) return false;
        sent += n as usize;
    }
    return true;
}

fn setRecvTimeoutMs(fd: i32, ms: i64) {
    let tv = Timeval{
        tv_sec: @divTrunc(ms, 1000),
        tv_usec: @mod(ms, 1000) * 1000,
    };
    const tv_ptr: *const! = unsafe { @ptrCast(&tv) };
    * = setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, tv_ptr, @sizeOf(Timeval) as u32);
}

fn mimeTypeFor(path: []const u8): []const u8 {
    if (std.mem.endsWith(u8, path, ".html") || std.mem.endsWith(u8, path, ".htm")) return "text/html; charset=utf-8";
    if (std.mem.endsWith(u8, path, ".xhtml") || std.mem.endsWith(u8, path, ".xht")) return "application/xhtml+xml; charset=utf-8";
    if (std.mem.endsWith(u8, path, ".js") || std.mem.endsWith(u8, path, ".mjs")) return "application/javascript; charset=utf-8";
    if (std.mem.endsWith(u8, path, ".css")) return "text/css; charset=utf-8";
    if (std.mem.endsWith(u8, path, ".json")) return "application/json; charset=utf-8";
    if (std.mem.endsWith(u8, path, ".txt")) return "text/plain; charset=utf-8";
    if (std.mem.endsWith(u8, path, ".svg")) return "image/svg+xml";
    if (std.mem.endsWith(u8, path, ".png")) return "image/png";
    if (std.mem.endsWith(u8, path, ".wasm")) return "application/wasm";
    if (std.mem.endsWith(u8, path, ".xml")) return "application/xml";
    return "application/octet-stream";
}

struct HttpConnArgs {
    fd: i32,
    http_port: u16,
    root_dir: []const u8,
}

fn normalizeRelPath(alloc: std.mem.Allocator, base_dir: []const u8, rel: []const u8): ([]u8)? {
    let segs: std.ArrayList([]const u8) = .empty;
    defer segs.deinit(alloc);

    if (rel.len == 0 || rel[0] != '/') {
        let bit = std.mem.splitScalar(u8, base_dir, '/');
        while (seg := bit.next()) {
            if (seg.len == 0 || std.mem.eql(u8, seg, ".")) continue;
            if (std.mem.eql(u8, seg, "..")) {
                if (segs.items.len == 0) return null;
                segs.items.len -= 1;
            } else {
                segs.append(alloc, seg) catch return null;
            }
        }
    }

    let rit = std.mem.splitScalar(u8, rel, '/');
    while (seg := rit.next()) {
        if (seg.len == 0 || std.mem.eql(u8, seg, ".")) continue;
        if (std.mem.eql(u8, seg, "..")) {
            if (segs.items.len == 0) return null;
            segs.items.len -= 1;
        } else {
            segs.append(alloc, seg) catch return null;
        }
    }

    if (segs.items.len == 0) {
        return alloc.dupe(u8, "") catch null;
    }

    let out: std.ArrayList(u8) = .empty;
    let i: usize = 0;
    while (i < segs.items.len) : (i += 1) {
        if (i > 0) {
            out.append(alloc, '/') catch {
                out.deinit(alloc);
                return null;
            };
        }
        out.appendSlice(alloc, segs.items[i]) catch {
            out.deinit(alloc);
            return null;
        };
    }
    return out.toOwnedSlice(alloc) catch {
        out.deinit(alloc);
        return null;
    };
}

fn isSubOrTextPath(path: []const u8): bool {
    if (std.mem.indexOf(u8, path, ".sub.") != null) return true;
    if (std.mem.endsWith(u8, path, ".html") || std.mem.endsWith(u8, path, ".htm")) return true;
    if (std.mem.endsWith(u8, path, ".xhtml") || std.mem.endsWith(u8, path, ".xht")) return true;
    if (std.mem.endsWith(u8, path, ".js") || std.mem.endsWith(u8, path, ".mjs")) return true;
    if (std.mem.endsWith(u8, path, ".css") || std.mem.endsWith(u8, path, ".json")) return true;
    if (std.mem.endsWith(u8, path, ".txt") || std.mem.endsWith(u8, path, ".xml")) return true;
    if (std.mem.endsWith(u8, path, ".svg")) return true;
    return false;
}

fn substituteWptTemplate(alloc: std.mem.Allocator, body: []const u8, http_port: u16): ([]u8)? {
    if (std.mem.indexOf(u8, body, "{{") == null) return null;

    const port_str = std.fmt.allocPrint(alloc, "{d}", .{http_port}) catch return null;
    defer alloc.free(port_str);
    const loc_host = std.fmt.allocPrint(alloc, "127.0.0.1:{d}", .{http_port}) catch return null;
    defer alloc.free(loc_host);
    const loc_server = std.fmt.allocPrint(alloc, "http://127.0.0.1:{d}", .{http_port}) catch return null;
    defer alloc.free(loc_server);

    let out: std.ArrayList(u8) = .empty;
    let i: usize = 0;
    let changed = false;
    while (i < body.len) {
        if (i + 3 < body.len && body[i] == '{' && body[i + 1] == '{') {
            if (rel_end := std.mem.indexOf(u8, body[i + 2 ..], "}}")) {
                if (rel_end <= 64) {
                    const key = body[i + 2 .. i + 2 + rel_end];
                    if (std.mem.indexOfScalar(u8, key, '\n') == null && std.mem.indexOfScalar(u8, key, '{') == null) {
                        let repl: ([]const u8)? = null;
                        if (std.mem.eql(u8, key, "host") || std.mem.eql(u8, key, "domains[]")) {
                            repl = "127.0.0.1";
                        } else if (std.mem.startsWith(u8, key, "domains[") || std.mem.startsWith(u8, key, "hosts[")) {
                            repl = "127.0.0.1";
                        } else if (std.mem.eql(u8, key, "ports[http][0]") || std.mem.eql(u8, key, "ports[http][1]") ||
                            std.mem.eql(u8, key, "ports[https][0]") || std.mem.eql(u8, key, "ports[https][1]"))
                        {
                            repl = port_str;
                        } else if (std.mem.eql(u8, key, "location[server]")) {
                            repl = loc_server;
                        } else if (std.mem.eql(u8, key, "location[host]")) {
                            repl = loc_host;
                        } else if (std.mem.eql(u8, key, "location[hostname]")) {
                            repl = "127.0.0.1";
                        } else if (std.mem.eql(u8, key, "location[port]")) {
                            repl = port_str;
                        } else if (std.mem.eql(u8, key, "location[scheme]")) {
                            repl = "http";
                        }

                        if (r := repl) {
                            out.appendSlice(alloc, r) catch {
                                out.deinit(alloc);
                                return null;
                            };
                            i += 4 + rel_end;
                            changed = true;
                            continue;
                        }
                    }
                }
            }
        }
        out.append(alloc, body[i]) catch {
            out.deinit(alloc);
            return null;
        };
        i += 1;
    }

    if (!changed) {
        out.deinit(alloc);
        return null;
    }
    return out.toOwnedSlice(alloc) catch {
        out.deinit(alloc);
        return null;
    };
}

fn sendHttp404(fd: i32) {
    const resp = "HTTP/1.1 404 Not Found\r\nContent-Length: 9\r\nConnection: close\r\n\r\nNot found";
    * = sendAllFd(fd, resp);
}

fn sendHttpOk(fd: i32, method: []const u8, ct: []const u8, extra_hdrs: []const u8, body: []const u8) {
    const alloc: std.mem.Allocator = std.heap.page_allocator;
    const head = std.fmt.allocPrint(
        alloc,
        "HTTP/1.1 200 OK\r\nContent-Type: {s}\r\nContent-Length: {d}\r\nConnection: close\r\n{s}\r\n",
        .{ ct, body.len, extra_hdrs },
    ) catch return;
    defer alloc.free(head);
    * = sendAllFd(fd, head);
    if (!std.mem.eql(u8, method, "HEAD") && body.len > 0) {
        * = sendAllFd(fd, body);
    }
}

fn buildDynamicWptHtml(alloc: std.mem.Allocator, root_dir: []const u8, url_path: []const u8): ([]u8)? {
    let suffix_len: usize = 0;
    let js_suffix: []const u8 = "";
    if (std.mem.endsWith(u8, url_path, ".any.html")) {
        suffix_len = ".any.html".len;
        js_suffix = ".any.js";
    } else if (std.mem.endsWith(u8, url_path, ".window.html")) {
        suffix_len = ".window.html".len;
        js_suffix = ".window.js";
    } else {
        return null;
    }

    const base_rel = url_path[0 .. url_path.len - suffix_len];
    const js_rel = std.fmt.allocPrint(alloc, "{s}{s}", .{ base_rel, js_suffix }) catch return null;
    defer alloc.free(js_rel);

    const js_full = std.fmt.allocPrint(alloc, "{s}/{s}", .{ root_dir, js_rel }) catch return null;
    defer alloc.free(js_full);

    const js_data = readFileAlloc(alloc, js_full, 256 * 1024) orelse return null;
    defer alloc.free(js_data);

    let html: std.ArrayList(u8) = .empty;
    html.appendSlice(alloc, "<!doctype html>\n<meta charset=\"utf-8\">\n") catch {
        html.deinit(alloc);
        return null;
    };
    html.appendSlice(alloc, "<script src=\"/resources/testharness.js\"></script>\n") catch {};
    html.appendSlice(alloc, "<script src=\"/resources/testharnessreport.js\"></script>\n") catch {};

    let dir_rel: []const u8 = "";
    if (slash_idx := std.mem.lastIndexOfScalar(u8, js_rel, '/')) {
        dir_rel = js_rel[0..slash_idx];
    }

    let it = std.mem.splitScalar(u8, js_data, '\n');
    let line_count: usize = 0;
    while (line_raw := it.next()) {
        line_count += 1;
        if (line_count > 40) break;
        const line = std.mem.trim(u8, line_raw, " \t\r");
        if (!std.mem.startsWith(u8, line, "//")) {
            if (line.len > 0) break;
            continue;
        }
        if (m_idx := std.mem.indexOf(u8, line, "META:")) {
            const meta = std.mem.trim(u8, line[m_idx + 5 ..], " \t");
            if (std.mem.startsWith(u8, meta, "script=")) {
                const s_val = std.mem.trim(u8, meta["script=".len..], " \t");
                if (s_val.len > 0) {
                    if (norm_script := normalizeRelPath(alloc, dir_rel, s_val)) {
                        defer alloc.free(norm_script);
                        if (norm_script.len > 0) {
                            const tag = std.fmt.allocPrint(alloc, "<script src=\"/{s}\"></script>\n", .{norm_script}) catch "";
                            defer if (tag.len > 0) alloc.free(tag);
                            html.appendSlice(alloc, tag) catch {};
                        }
                    }
                }
            }
        }
    }

    const main_tag = std.fmt.allocPrint(alloc, "<script src=\"/{s}\"></script>\n", .{js_rel}) catch {
        html.deinit(alloc);
        return null;
    };
    defer alloc.free(main_tag);
    html.appendSlice(alloc, main_tag) catch {};

    return html.toOwnedSlice(alloc) catch {
        html.deinit(alloc);
        return null;
    };
}

fn hexVal(c: u8): u8? {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return null;
}

fn urlDecodeQuery(alloc: std.mem.Allocator, s: []const u8): ([]u8)? {
    let out: std.ArrayList(u8) = .empty;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        const ch = s[i];
        if (ch == '+') {
            out.append(alloc, ' ') catch {
                out.deinit(alloc);
                return null;
            };
        } else if (ch == '%' && i + 2 < s.len) {
            if (hi := hexVal(s[i + 1])) {
                if (lo := hexVal(s[i + 2])) {
                    out.append(alloc, (hi << 4) | lo) catch {
                        out.deinit(alloc);
                        return null;
                    };
                    i += 2;
                    continue;
                }
            }
            out.append(alloc, ch) catch {
                out.deinit(alloc);
                return null;
            };
        } else {
            out.append(alloc, ch) catch {
                out.deinit(alloc);
                return null;
            };
        }
    }
    return out.toOwnedSlice(alloc) catch {
        out.deinit(alloc);
        return null;
    };
}

fn hasQueryParam(query: []const u8, key: []const u8): bool {
    if (query.len == 0) return false;
    let it = std.mem.splitScalar(u8, query, '&');
    while (part := it.next()) {
        if (part.len == 0) continue;
        const k = if (eq := std.mem.indexOfScalar(u8, part, '=')) part[0..eq] else part;
        if (std.mem.eql(u8, k, key)) return true;
    }
    return false;
}

fn getQueryParam(alloc: std.mem.Allocator, query: []const u8, key: []const u8): ([]u8)? {
    if (query.len == 0) return null;
    let it = std.mem.splitScalar(u8, query, '&');
    while (part := it.next()) {
        if (part.len == 0) continue;
        if (eq := std.mem.indexOfScalar(u8, part, '=')) {
            const k = part[0..eq];
            if (std.mem.eql(u8, k, key)) {
                return urlDecodeQuery(alloc, part[eq + 1 ..]);
            }
        } else if (std.mem.eql(u8, part, key)) {
            return urlDecodeQuery(alloc, "");
        }
    }
    return null;
}

fn getReqHeader(req_headers: []const u8, name: []const u8): ([]const u8)? {
    let it = std.mem.splitScalar(u8, req_headers, '\n');
    * = it.next();
    while (line_raw := it.next()) {
        const line = std.mem.trimEnd(u8, line_raw, "\r");
        if (line.len == 0) continue;
        if (colon := std.mem.indexOfScalar(u8, line, ':')) {
            const k = std.mem.trim(u8, line[0..colon], " \t");
            if (std.ascii.eqlIgnoreCase(k, name)) {
                return std.mem.trim(u8, line[colon + 1 ..], " \t");
            }
        }
    }
    return null;
}

fn sendHttpStatus(
    alloc: std.mem.Allocator,
    fd: i32,
    method: []const u8,
    code: u16,
    text: []const u8,
    extra_hdrs: []const u8,
    body: []const u8,
) {
    const no_body = (code == 204 || code == 205 || code == 304);
    const head = if (no_body)
        std.fmt.allocPrint(
            alloc,
            "HTTP/1.1 {d} {s}\r\n{s}Connection: close\r\n\r\n",
            .{ code, text, extra_hdrs },
        ) catch return
    else
        std.fmt.allocPrint(
            alloc,
            "HTTP/1.1 {d} {s}\r\n{s}Content-Length: {d}\r\nConnection: close\r\n\r\n",
            .{ code, text, extra_hdrs, body.len },
        ) catch return;
    defer alloc.free(head);
    * = sendAllFd(fd, head);
    if (!no_body && !std.mem.eql(u8, method, "HEAD") && body.len > 0) {
        * = sendAllFd(fd, body);
    }
}

fn handleWptPyEndpoint(
    alloc: std.mem.Allocator,
    fd: i32,
    method: []const u8,
    norm_path: []const u8,
    query: []const u8,
    req_headers: []const u8,
    req_body: []const u8,
): bool {
    let base = norm_path;
    if (slash := std.mem.lastIndexOfScalar(u8, norm_path, '/')) {
        base = norm_path[slash + 1 ..];
    }

    if (std.mem.eql(u8, base, "inspect-headers.py")) {
        let hdrs: std.ArrayList(u8) = .empty;
        defer hdrs.deinit(alloc);

        let exposed: std.ArrayList(u8) = .empty;
        defer exposed.deinit(alloc);

        if (h_param := getQueryParam(alloc, query, "headers")) {
            defer alloc.free(h_param);
            let hit = std.mem.splitScalar(u8, h_param, '|');
            while (hname_raw := hit.next()) {
                const hname = std.mem.trim(u8, hname_raw, " \t");
                if (hname.len == 0) continue;
                if (exposed.items.len > 0) exposed.appendSlice(alloc, ", ") catch {};
                exposed.appendSlice(alloc, "x-request-") catch {};
                exposed.appendSlice(alloc, hname) catch {};
                if (hval := getReqHeader(req_headers, hname)) {
                    const line = std.fmt.allocPrint(alloc, "x-request-{s}: {s}\r\n", .{ hname, hval }) catch continue;
                    defer alloc.free(line);
                    hdrs.appendSlice(alloc, line) catch {};
                }
            }
        }

        if (hasQueryParam(query, "cors")) {
            if (orig := getReqHeader(req_headers, "Origin")) {
                const line = std.fmt.allocPrint(alloc, "Access-Control-Allow-Origin: {s}\r\n", .{orig}) catch "";
                defer if (line.len > 0) alloc.free(line);
                hdrs.appendSlice(alloc, line) catch {};
            } else {
                hdrs.appendSlice(alloc, "Access-Control-Allow-Origin: *\r\n") catch {};
            }
            hdrs.appendSlice(alloc, "Access-Control-Allow-Credentials: true\r\n") catch {};
            hdrs.appendSlice(alloc, "Access-Control-Allow-Methods: GET, POST, HEAD\r\n") catch {};
            if (exposed.items.len > 0) {
                const eline = std.fmt.allocPrint(alloc, "Access-Control-Expose-Headers: {s}\r\n", .{exposed.items}) catch "";
                defer if (eline.len > 0) alloc.free(eline);
                hdrs.appendSlice(alloc, eline) catch {};
            } else {
                hdrs.appendSlice(alloc, "Access-Control-Expose-Headers: \r\n") catch {};
            }
            if (ah := getQueryParam(alloc, query, "allow_headers")) {
                defer alloc.free(ah);
                const aline = std.fmt.allocPrint(alloc, "Access-Control-Allow-Headers: {s}\r\n", .{ah}) catch "";
                defer if (aline.len > 0) alloc.free(aline);
                hdrs.appendSlice(alloc, aline) catch {};
            } else {
                let all_names: std.ArrayList(u8) = .empty;
                defer all_names.deinit(alloc);
                let rit = std.mem.splitScalar(u8, req_headers, '\n');
                * = rit.next();
                while (rl_raw := rit.next()) {
                    const rl = std.mem.trimEnd(u8, rl_raw, "\r");
                    if (colon := std.mem.indexOfScalar(u8, rl, ':')) {
                        const k = std.mem.trim(u8, rl[0..colon], " \t");
                        if (k.len > 0) {
                            if (all_names.items.len > 0) all_names.appendSlice(alloc, ", ") catch {};
                            all_names.appendSlice(alloc, k) catch {};
                        }
                    }
                }
                const aline = std.fmt.allocPrint(alloc, "Access-Control-Allow-Headers: {s}\r\n", .{all_names.items}) catch "";
                defer if (aline.len > 0) alloc.free(aline);
                hdrs.appendSlice(alloc, aline) catch {};
            }
        }

        sendHttpOk(fd, method, "text/plain", hdrs.items, "");
        return true;
    }

    if (std.mem.eql(u8, base, "status.py")) {
        let code: u16 = 200;
        if (c_str := getQueryParam(alloc, query, "code")) {
            defer alloc.free(c_str);
            code = std.fmt.parseInt(u16, c_str, 10) catch 200;
        }
        const text_opt = getQueryParam(alloc, query, "text");
        defer if (t := text_opt) alloc.free(t);
        const text: []const u8 = text_opt orelse "OMG";

        const content_opt = getQueryParam(alloc, query, "content");
        defer if (c := content_opt) alloc.free(c);
        const content: []const u8 = content_opt orelse "";

        const ctype_opt = getQueryParam(alloc, query, "type");
        defer if (ct := ctype_opt) alloc.free(ct);
        const ctype: []const u8 = ctype_opt orelse "";

        const extra = std.fmt.allocPrint(
            alloc,
            "Content-Type: {s}\r\nX-Request-Method: {s}\r\n",
            .{ ctype, method },
        ) catch return false;
        defer alloc.free(extra);

        sendHttpStatus(alloc, fd, method, code, text, extra, content);
        return true;
    }

    if (std.mem.eql(u8, base, "redirect.py") || std.mem.eql(u8, base, "redirect.h2.py")) {
        let hdrs: std.ArrayList(u8) = .empty;
        defer hdrs.deinit(alloc);

        hdrs.appendSlice(alloc, "Content-Type: text/plain\r\nCache-Control: no-cache\r\nPragma: no-cache\r\n") catch {};
        if (orig := getReqHeader(req_headers, "Origin")) {
            const line = std.fmt.allocPrint(alloc, "Access-Control-Allow-Origin: {s}\r\nAccess-Control-Allow-Credentials: true\r\n", .{orig}) catch "";
            defer if (line.len > 0) alloc.free(line);
            hdrs.appendSlice(alloc, line) catch {};
        } else {
            hdrs.appendSlice(alloc, "Access-Control-Allow-Origin: *\r\n") catch {};
        }

        if (std.mem.eql(u8, method, "OPTIONS") && !hasQueryParam(query, "redirect_preflight")) {
            if (ah := getQueryParam(alloc, query, "allow_headers")) {
                defer alloc.free(ah);
                const aline = std.fmt.allocPrint(alloc, "Access-Control-Allow-Headers: {s}\r\n", .{ah}) catch "";
                defer if (aline.len > 0) alloc.free(aline);
                hdrs.appendSlice(alloc, aline) catch {};
            }
            sendHttpStatus(alloc, fd, method, 200, "OK", hdrs.items, "");
            return true;
        }

        let status: u16 = 302;
        if (rs := getQueryParam(alloc, query, "redirect_status")) {
            defer alloc.free(rs);
            status = std.fmt.parseInt(u16, rs, 10) catch 302;
        }

        if (loc := getQueryParam(alloc, query, "location")) {
            defer alloc.free(loc);
            const lline = std.fmt.allocPrint(alloc, "Location: {s}\r\n", .{loc}) catch "";
            defer if (lline.len > 0) alloc.free(lline);
            hdrs.appendSlice(alloc, lline) catch {};
        }

        if (rp := getQueryParam(alloc, query, "redirect_referrerpolicy")) {
            defer alloc.free(rp);
            const rline = std.fmt.allocPrint(alloc, "Referrer-Policy: {s}\r\n", .{rp}) catch "";
            defer if (rline.len > 0) alloc.free(rline);
            hdrs.appendSlice(alloc, rline) catch {};
        }

        const stext: []const u8 = switch (status) {
            301 => "Moved Permanently",
            302 => "Found",
            303 => "See Other",
            307 => "Temporary Redirect",
            308 => "Permanent Redirect",
            else => "Redirect",
        };
        sendHttpStatus(alloc, fd, method, status, stext, hdrs.items, "");
        return true;
    }

    if (std.mem.eql(u8, base, "echo-content.py") || std.mem.eql(u8, base, "echo-content.h2.py")) {
        const cl = getReqHeader(req_headers, "Content-Length") orelse "NO";
        const ct = getReqHeader(req_headers, "Content-Type") orelse "NO";
        const extra = std.fmt.allocPrint(
            alloc,
            "X-Request-Method: {s}\r\nX-Request-Content-Length: {s}\r\nX-Request-Content-Type: {s}\r\n",
            .{ method, cl, ct },
        ) catch return false;
        defer alloc.free(extra);
        sendHttpOk(fd, method, "text/plain", extra, req_body);
        return true;
    }

    if (std.mem.eql(u8, base, "method.py")) {
        let hdrs: std.ArrayList(u8) = .empty;
        defer hdrs.deinit(alloc);
        if (hasQueryParam(query, "cors")) {
            hdrs.appendSlice(alloc, "Access-Control-Allow-Origin: *\r\nAccess-Control-Allow-Credentials: true\r\nAccess-Control-Allow-Methods: GET, POST, PUT, FOO\r\nAccess-Control-Allow-Headers: x-test, x-foo\r\nAccess-Control-Expose-Headers: x-request-method\r\n") catch {};
        }
        const cl = getReqHeader(req_headers, "Content-Length") orelse "NO";
        const ct = getReqHeader(req_headers, "Content-Type") orelse "NO";
        const ce = getReqHeader(req_headers, "Content-Encoding") orelse "NO";
        const clang = getReqHeader(req_headers, "Content-Language") orelse "NO";
        const cloc = getReqHeader(req_headers, "Content-Location") orelse "NO";
        const extra = std.fmt.allocPrint(
            alloc,
            "{s}x-request-method: {s}\r\nx-request-content-type: {s}\r\nx-request-content-length: {s}\r\nx-request-content-encoding: {s}\r\nx-request-content-language: {s}\r\nx-request-content-location: {s}\r\n",
            .{ hdrs.items, method, ct, cl, ce, clang, cloc },
        ) catch return false;
        defer alloc.free(extra);
        sendHttpOk(fd, method, "text/plain", extra, req_body);
        return true;
    }

    if (std.mem.eql(u8, base, "trickle.py")) {
        let ms: i64 = 10;
        if (ms_str := getQueryParam(alloc, query, "ms")) {
            defer alloc.free(ms_str);
            ms = std.fmt.parseInt(i64, ms_str, 10) catch 10;
        }
        if (ms > 50) ms = 50;
        if (ms < 0) ms = 0;

        let count: usize = 10;
        if (cnt_str := getQueryParam(alloc, query, "count")) {
            defer alloc.free(cnt_str);
            count = std.fmt.parseInt(usize, cnt_str, 10) catch 10;
        }
        if (count > 50) count = 50;

        const has_notype = hasQueryParam(query, "notype");
        const head = if (has_notype)
            "HTTP/1.1 200 OK\r\nConnection: close\r\n\r\n"
        else
            "HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\nConnection: close\r\n\r\n";
        * = sendAllFd(fd, head);
        if (!std.mem.eql(u8, method, "HEAD")) {
            let i: usize = 0;
            while (i < count) : (i += 1) {
                if (ms > 0) sleepMs(ms);
                if (!sendAllFd(fd, "TEST_TRICKLE\n")) break;
            }
        }
        return true;
    }

    return false;
}

fn httpHandleConn(args: *HttpConnArgs) {
    const alloc: std.mem.Allocator = std.heap.page_allocator;
    const fd = args.fd;
    const http_port = args.http_port;
    const root_dir = args.root_dir;
    alloc.destroy(args);
    defer { * = std.c.close(fd); }

    let req_list: std.ArrayList(u8) = .empty;
    defer req_list.deinit(alloc);

    let req_buf: [8192]u8 = undefined;
    const req_ptr: [*]u8! = unsafe { @ptrCast(&req_buf[0]) };
    const n0 = std.c.recv(fd, req_ptr, req_buf.len, 0);
    if (n0 <= 0) return;
    req_list.appendSlice(alloc, req_buf[0..(n0 as usize)]) catch return;

    while (std.mem.indexOf(u8, req_list.items, "\r\n\r\n") == null && req_list.items.len < 65536) {
        const nk = std.c.recv(fd, req_ptr, req_buf.len, 0);
        if (nk <= 0) break;
        req_list.appendSlice(alloc, req_buf[0..(nk as usize)]) catch break;
    }

    let hdr_end = req_list.items.len;
    let body_start = req_list.items.len;
    if (hend := std.mem.indexOf(u8, req_list.items, "\r\n\r\n")) {
        hdr_end = hend;
        body_start = hend + 4;
    }

    const req_headers = req_list.items[0..hdr_end];
    if (cl_str := getReqHeader(req_headers, "Content-Length")) {
        let cl: usize = std.fmt.parseInt(usize, cl_str, 10) catch 0;
        if (cl > 1024 * 1024) cl = 1024 * 1024;
        while (req_list.items.len < body_start + cl) {
            const nb = std.c.recv(fd, req_ptr, req_buf.len, 0);
            if (nb <= 0) break;
            req_list.appendSlice(alloc, req_buf[0..(nb as usize)]) catch break;
        }
    }

    const req = req_list.items;
    const final_headers = req[0..hdr_end];
    const req_body: []const u8 = if (body_start < req.len) req[body_start..] else "";

    const line_end = std.mem.indexOf(u8, final_headers, "\r\n") orelse std.mem.indexOfScalar(u8, final_headers, '\n') orelse final_headers.len;
    const first_line = final_headers[0..line_end];

    let tok_it = std.mem.splitScalar(u8, first_line, ' ');
    const method = tok_it.next() orelse return;
    const raw_url = tok_it.next() orelse return;

    let url_path = raw_url;
    let query_str: []const u8 = "";
    if (q_idx := std.mem.indexOfScalar(u8, url_path, '?')) {
        query_str = url_path[q_idx + 1 ..];
        url_path = url_path[0..q_idx];
    }
    while (url_path.len > 0 && url_path[0] == '/') {
        url_path = url_path[1..];
    }

    const norm_path = normalizeRelPath(alloc, "", url_path) orelse {
        sendHttp404(fd);
        return;
    };
    defer alloc.free(norm_path);

    if (norm_path.len == 0) {
        sendHttp404(fd);
        return;
    }

    if (std.mem.eql(u8, norm_path, "resources/testharnessreport.js")) {
        sendHttpOk(fd, method, "application/javascript; charset=utf-8", "", TESTHARNESS_REPORT_JS);
        return;
    }

    if (std.mem.endsWith(u8, norm_path, ".py")) {
        if (handleWptPyEndpoint(alloc, fd, method, norm_path, query_str, final_headers, req_body)) {
            return;
        }
    }

    const full_path = std.fmt.allocPrint(alloc, "{s}/{s}", .{ root_dir, norm_path }) catch return;
    defer alloc.free(full_path);

    if (isDirPath(alloc, full_path)) {
        sendHttp404(fd);
        return;
    }

    const file_body = readFileAlloc(alloc, full_path, 32 * 1024 * 1024);
    if (file_body == null) {
        if (dyn_html := buildDynamicWptHtml(alloc, root_dir, norm_path)) {
            defer alloc.free(dyn_html);
            if (sub_dyn := substituteWptTemplate(alloc, dyn_html, http_port)) {
                defer alloc.free(sub_dyn);
                sendHttpOk(fd, method, "text/html; charset=utf-8", "", sub_dyn);
                return;
            }
            sendHttpOk(fd, method, "text/html; charset=utf-8", "", dyn_html);
            return;
        }
        sendHttp404(fd);
        return;
    }
    const raw_body = file_body.?;
    defer alloc.free(raw_body);

    let sub_body: ([]u8)? = null;
    if (isSubOrTextPath(norm_path)) {
        sub_body = substituteWptTemplate(alloc, raw_body, http_port);
    }
    defer if (sb := sub_body) alloc.free(sb);

    let body: []const u8 = raw_body;
    if (sb := sub_body) {
        body = sb;
    }

    let has_ct = false;
    const hdr_path = std.fmt.allocPrint(alloc, "{s}.headers", .{full_path}) catch "";
    defer if (hdr_path.len > 0) alloc.free(hdr_path);

    let extra_hdrs: std.ArrayList(u8) = .empty;
    defer extra_hdrs.deinit(alloc);

    if (hdr_path.len > 0) {
        if (hdata := readFileAlloc(alloc, hdr_path, 64 * 1024)) {
            defer alloc.free(hdata);
            let hit = std.mem.splitScalar(u8, hdata, '\n');
            while (hline_raw := hit.next()) {
                const hline = std.mem.trimEnd(u8, hline_raw, "\r");
                if (colon := std.mem.indexOfScalar(u8, hline, ':')) {
                    const k = std.mem.trim(u8, hline[0..colon], " \t");
                    const v = std.mem.trim(u8, hline[colon + 1 ..], " \t");
                    if (k.len > 0) {
                        if (std.ascii.eqlIgnoreCase(k, "content-type")) has_ct = true;
                        const kv = std.fmt.allocPrint(alloc, "{s}: {s}\r\n", .{ k, v }) catch continue;
                        defer alloc.free(kv);
                        extra_hdrs.appendSlice(alloc, kv) catch {};
                    }
                }
            }
        }
    }

    const ct = mimeTypeFor(full_path);
    const head_prefix = if (has_ct)
        std.fmt.allocPrint(
            alloc,
            "HTTP/1.1 200 OK\r\nContent-Length: {d}\r\nConnection: close\r\n{s}\r\n",
            .{ body.len, extra_hdrs.items },
        ) catch return
    else
        std.fmt.allocPrint(
            alloc,
            "HTTP/1.1 200 OK\r\nContent-Type: {s}\r\nContent-Length: {d}\r\nConnection: close\r\n{s}\r\n",
            .{ ct, body.len, extra_hdrs.items },
        ) catch return;
    defer alloc.free(head_prefix);

    * = sendAllFd(fd, head_prefix);
    if (!std.mem.eql(u8, method, "HEAD") && body.len > 0) {
        * = sendAllFd(fd, body);
    }
}

fn httpAcceptLoop(ctx: *HttpConnArgs) {
    const alloc: std.mem.Allocator = std.heap.page_allocator;
    const listen_fd = ctx.fd;
    const http_port = ctx.http_port;
    const root_dir = ctx.root_dir;
    while (true) {
        let addr = SockAddrIn{ sin_family: 2, sin_port: 0, sin_addr: 0, sin_zero: [0, 0, 0, 0, 0, 0, 0, 0] };
        let addr_len: std.c.socklen_t = @sizeOf(SockAddrIn) as std.c.socklen_t;
        const sa_ptr: *std.c.sockaddr = unsafe { @ptrCast(&addr) };
        const client_fd = std.c.accept(listen_fd, sa_ptr, &addr_len);
        if (client_fd < 0) break;

        let conn_args = alloc.create(HttpConnArgs) catch {
            * = std.c.close(client_fd);
            continue;
        };
        conn_args.* = HttpConnArgs{ fd: client_fd, http_port: http_port, root_dir: root_dir };
        const th = std.Thread.spawn(.{}, httpHandleConn, .{conn_args}) catch {
            alloc.destroy(conn_args);
            * = std.c.close(client_fd);
            continue;
        };
        th.detach();
    }
}

fn startHttpServer(port: u16, root_dir: []const u8): i32! {
    const fd = std.c.socket(2, 1, 0);
    if (fd < 0) return error.SocketFailed;

    let optval: i32 = 1;
    const opt_ptr: *const! = unsafe { @ptrCast(&optval) };
    * = setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, opt_ptr, @sizeOf(i32) as u32);

    let addr = SockAddrIn{
        sin_family: 2,
        sin_port: htons(port),
        sin_addr: htonl(0x7f000001),
        sin_zero: [0, 0, 0, 0, 0, 0, 0, 0],
    };
    const sa_ptr: *const std.c.sockaddr = unsafe { @ptrCast(&addr) };
    if (std.c.bind(fd, sa_ptr, @sizeOf(SockAddrIn) as u32) < 0) {
        * = std.c.close(fd);
        return error.BindFailed;
    }
    if (std.c.listen(fd, 128) < 0) {
        * = std.c.close(fd);
        return error.ListenFailed;
    }

    let ctx = std.heap.page_allocator.create(HttpConnArgs) catch return error.OutOfMemory;
    ctx.* = HttpConnArgs{ fd: fd, http_port: port, root_dir: root_dir };
    const th = std.Thread.spawn(.{}, httpAcceptLoop, .{ctx}) catch return error.SpawnFailed;
    th.detach();
    return fd;
}

fn collectWptTests(
    alloc: std.mem.Allocator,
    tests_file: []const u8,
    filter: []const u8,
    limit: usize,
    out: *std.ArrayList([]const u8),
) {
    const data = readFileAlloc(alloc, tests_file, 16 * 1024 * 1024) orelse return;
    defer alloc.free(data);

    let it = std.mem.splitScalar(u8, data, '\n');
    while (line_raw := it.next()) {
        if (limit > 0 && out.items.len >= limit) break;
        let line = std.mem.trim(u8, line_raw, " \t\r,");
        if (line.len < 3) continue;
        if (line[0] == '"' && line[line.len - 1] == '"') {
            line = line[1 .. line.len - 1];
        }
        if (line.len == 0 || line[0] != '/') continue;
        if (filter.len > 0 && std.mem.indexOf(u8, line, filter) == null) continue;
        const duped = alloc.dupe(u8, line) catch continue;
        out.append(alloc, duped) catch alloc.free(duped);
    }
}

struct TestOutcome {
    rel: []const u8,
    status: u8,
    sub_pass: i64,
    sub_fail: i64,
    sub_total: i64,
    err_msg: []const u8,
}

struct SpinLock {
    state: std.atomic.Value(u32) = std.atomic.Value(u32).init(0),

    fn lock(*_) {
        while (_.state.cmpxchgWeak(0, 1, .acquire, .monotonic) != null) {
            std.atomic.spinLoopHint();
        }
    }

    fn unlock(*_) {
        _.state.store(0, .release);
    }
}

struct SharedRunner {
    mu: SpinLock = SpinLock{},
    files: [][]const u8,
    next_idx: usize = 0,
    outcomes: []TestOutcome,
    done: usize = 0,
    pass: usize = 0,
    fail: usize = 0,
    timeout: usize = 0,
    http_port: u16,
    base_port: u16,
    timeout_ms: i64,
    bin_path: []const u8,
}

struct WorkerArgs {
    idx: usize,
    shared: *SharedRunner,
}

struct CdpClient {
    alloc: std.mem.Allocator,
    tr: CdpNativeWsTransport,
    connected: bool = false,
    next_id: i64 = 1,
    logs: std.ArrayList([]u8),

    static fn init(alloc: std.mem.Allocator): CdpClient {
        return CdpClient{
            alloc: alloc,
            tr: CdpNativeWsTransport.init(alloc),
            connected: false,
            next_id: 1,
            logs: .empty,
        };
    }

    fn clearLogs(*_) {
        for (item of _.logs.items) {
            _.alloc.free(item);
        }
        _.logs.clearRetainingCapacity();
    }

    fn deinit(*_) {
        _.clearLogs();
        _.logs.deinit(_.alloc);
        _.tr.deinit();
        _.connected = false;
    }

    fn reset(*_) {
        _.tr.close();
        _.connected = false;
        _.next_id = 1;
    }

    fn ensureConnected(*_, bin_path: []const u8, port: u16, user_data_dir: []const u8): bool {
        if (_.connected && _.tr.isConnected()) return true;
        _.reset();

        const bin_z = toZ(_.alloc, bin_path) orelse return false;
        defer _.alloc.free(bin_z);
        const port_flag = std.fmt.allocPrint(_.alloc, "--remote-debugging-port={d}", .{port}) catch return false;
        defer _.alloc.free(port_flag);
        const port_z = toZ(_.alloc, port_flag) orelse return false;
        defer _.alloc.free(port_z);
        const udd_flag = std.fmt.allocPrint(_.alloc, "--user-data-dir={s}", .{user_data_dir}) catch return false;
        defer _.alloc.free(udd_flag);
        const udd_z = toZ(_.alloc, udd_flag) orelse return false;
        defer _.alloc.free(udd_z);

        const hl_z = toZ(_.alloc, "--headless") orelse return false;
        defer _.alloc.free(hl_z);
        let argv_arr: [5]([*:0]const u8)? = undefined;
        argv_arr[0] = bin_z.ptr;
        argv_arr[1] = port_z.ptr;
        argv_arr[2] = udd_z.ptr;
        argv_arr[3] = hl_z.ptr;
        argv_arr[4] = null;
        const pid = std.c.fork();
        if (pid < 0) return false;
        if (pid == 0) {
            const devnull = open("/dev/null", 2);
            if (devnull >= 0) {
                * = dup2(devnull, 1);
                * = dup2(devnull, 2);
                if (devnull > 2) * = std.c.close(devnull);
            }
            const argv_ptr: [*:null]const ([*:0]const u8)? = unsafe { @ptrCast(&argv_arr[0]) };
            * = unsafe { execvp(bin_z.ptr, argv_ptr) };
            std.c._exit(127);
        }
        _.tr.child_pid = pid;

        let tries: usize = 0;
        let ws_url: ([]u8)? = null;
        while (tries < 120) : (tries += 1) {
            if (ws := CdpNativeWsTransport.fetchWsUrlFromPort(_.alloc, port)) {
                ws_url = ws;
                break;
            }
            sleepMs(50);
        }
        const ws_str = ws_url orelse {
            _.reset();
            return false;
        };
        defer _.alloc.free(ws_str);

        _.tr.connectWs(ws_str) catch {
            _.reset();
            return false;
        };
        setRecvTimeoutMs(_.tr.fd, 10000);
        _.connected = true;
        return true;
    }

    fn maybeRecordConsole(*_, frame: []const u8) {
        const method = CdpFrameScanner.extractTopLevelField(frame, "method", true) orelse return;
        if (!std.mem.eql(u8, method, "Runtime.consoleAPICalled")) return;
        const params = CdpFrameScanner.extractTopLevelField(frame, "params", false) orelse return;
        const ctype = CdpFrameScanner.extractTopLevelField(params, "type", true) orelse return;
        if (!std.mem.eql(u8, ctype, "error")) return;
        if (_.logs.items.len >= 6) return;
        const args_raw = CdpFrameScanner.extractTopLevelField(params, "args", false) orelse return;
        const cap_len = @min(args_raw.len, 240);
        const duped = _.alloc.dupe(u8, args_raw[0..cap_len]) catch return;
        _.logs.append(_.alloc, duped) catch _.alloc.free(duped);
    }

    fn send(*_, method: []const u8, params_json: []const u8, session_id: []const u8): ([]u8)? {
        const req_id = _.next_id;
        _.next_id += 1;

        const payload = if (session_id.len > 0)
            std.fmt.allocPrint(
                _.alloc,
                "{{\"id\":{d},\"method\":\"{s}\",\"params\":{s},\"sessionId\":\"{s}\"}}",
                .{ req_id, method, params_json, session_id },
            ) catch return null
        else
            std.fmt.allocPrint(
                _.alloc,
                "{{\"id\":{d},\"method\":\"{s}\",\"params\":{s}}}",
                .{ req_id, method, params_json },
            ) catch return null;
        defer _.alloc.free(payload);

        if (!_.tr.sendTextFrame(payload)) {
            _.reset();
            return null;
        }

        let reads: usize = 0;
        while (reads < 256) : (reads += 1) {
            const frame = _.tr.recvTextFrame() orelse {
                _.reset();
                return null;
            };
            if (rid_str := CdpFrameScanner.extractTopLevelField(frame, "id", true)) {
                if (rid := CdpFrameScanner.parseFastI64(rid_str)) {
                    if (rid == req_id) {
                        return frame;
                    }
                }
            } else {
                _.maybeRecordConsole(frame);
            }
            _.alloc.free(frame);
        }
        return null;
    }

    fn joinLogs(*_): []u8 {
        if (_.logs.items.len == 0) return _.alloc.dupe(u8, "") catch "";
        let buf: std.ArrayList(u8) = .empty;
        let first = true;
        for (item of _.logs.items) {
            if (!first) buf.appendSlice(_.alloc, " | ") catch {};
            first = false;
            buf.appendSlice(_.alloc, item) catch {};
        }
        return buf.toOwnedSlice(_.alloc) catch "";
    }
}

fn unescapeJsonStr(alloc: std.mem.Allocator, raw: []const u8): []u8 {
    let out: std.ArrayList(u8) = .empty;
    let i: usize = 0;
    while (i < raw.len) : (i += 1) {
        if (raw[i] == '\\' && i + 1 < raw.len) {
            i += 1;
            const c = raw[i];
            if (c == '"' || c == '\\' || c == '/') {
                out.append(alloc, c) catch {};
            } else if (c == 'n') {
                out.append(alloc, '\n') catch {};
            } else if (c == 'r') {
                out.append(alloc, '\r') catch {};
            } else if (c == 't') {
                out.append(alloc, '\t') catch {};
            } else {
                out.append(alloc, c) catch {};
            }
        } else {
            out.append(alloc, raw[i]) catch {};
        }
    }
    return out.toOwnedSlice(alloc) catch {
        return alloc.dupe(u8, "") catch "";
    };
}

fn runSingleTest(
    alloc: std.mem.Allocator,
    client: *CdpClient,
    bin_path: []const u8,
    port: u16,
    user_data_dir: []const u8,
    http_port: u16,
    rel: []const u8,
    timeout_ms: i64,
    sub_pass_out: *i64,
    sub_fail_out: *i64,
    sub_total_out: *i64,
    err_out: *[]const u8,
): u8 {
    sub_pass_out.* = 0;
    sub_fail_out.* = 0;
    sub_total_out.* = 0;
    client.clearLogs();

    if (!client.ensureConnected(bin_path, port, user_data_dir)) {
        err_out.* = alloc.dupe(u8, "CDP connect failed") catch "";
        return STATUS_FAIL;
    }

    const f_create = client.send("Target.createTarget", "{\"url\":\"about:blank\"}", "") orelse {
        err_out.* = alloc.dupe(u8, "Target.createTarget failed") catch "";
        return STATUS_TIMEOUT;
    };
    defer alloc.free(f_create);

    const res_create = CdpFrameScanner.extractTopLevelField(f_create, "result", false) orelse {
        err_out.* = alloc.dupe(u8, "Target.createTarget error") catch "";
        return STATUS_FAIL;
    };
    const tid_raw = CdpFrameScanner.extractTopLevelField(res_create, "targetId", true) orelse {
        err_out.* = alloc.dupe(u8, "Missing targetId") catch "";
        return STATUS_FAIL;
    };
    const target_id = alloc.dupe(u8, tid_raw) catch return STATUS_FAIL;
    defer alloc.free(target_id);

    const attach_params = std.fmt.allocPrint(alloc, "{{\"targetId\":\"{s}\",\"flatten\":true}}", .{target_id}) catch return STATUS_FAIL;
    defer alloc.free(attach_params);
    const f_attach = client.send("Target.attachToTarget", attach_params, "") orelse {
        err_out.* = alloc.dupe(u8, "Target.attachToTarget failed") catch "";
        return STATUS_TIMEOUT;
    };
    defer alloc.free(f_attach);

    const res_attach = CdpFrameScanner.extractTopLevelField(f_attach, "result", false) orelse {
        err_out.* = alloc.dupe(u8, "Target.attachToTarget error") catch "";
        return STATUS_FAIL;
    };
    const sid_raw = CdpFrameScanner.extractTopLevelField(res_attach, "sessionId", true) orelse {
        err_out.* = alloc.dupe(u8, "Missing sessionId") catch "";
        return STATUS_FAIL;
    };
    const session_id = alloc.dupe(u8, sid_raw) catch return STATUS_FAIL;
    defer alloc.free(session_id);

    if (f_pe := client.send("Page.enable", "{}", session_id)) alloc.free(f_pe);
    if (f_re := client.send("Runtime.enable", "{}", session_id)) alloc.free(f_re);

    const nav_params = std.fmt.allocPrint(
        alloc,
        "{{\"url\":\"http://127.0.0.1:{d}{s}\"}}",
        .{ http_port, rel },
    ) catch return STATUS_FAIL;
    defer alloc.free(nav_params);

    if (f_nav := client.send("Page.navigate", nav_params, session_id)) {
        alloc.free(f_nav);
    } else {
        err_out.* = alloc.dupe(u8, "Page.navigate timeout") catch "";
        return STATUS_TIMEOUT;
    }

    const eval_params = "{\"expression\":\"window.__wpt_results ? JSON.stringify(window.__wpt_results) : (typeof document !== 'undefined' && document.getElementById && document.getElementById('summary') ? 'DOM_SUMMARY:' + (document.getElementById('summary').textContent || '') : '')\",\"returnByValue\":true}";
    const deadline = nowMs() + timeout_ms;
    let status: u8 = STATUS_TIMEOUT;

    while (nowMs() < deadline) {
        const f_ev = client.send("Runtime.evaluate", eval_params, session_id) orelse {
            status = STATUS_TIMEOUT;
            err_out.* = alloc.dupe(u8, "Runtime.evaluate timeout") catch "";
            break;
        };
        defer alloc.free(f_ev);

        if (res_ev := CdpFrameScanner.extractTopLevelField(f_ev, "result", false)) {
            if (exc := CdpFrameScanner.extractTopLevelField(res_ev, "exceptionDetails", false)) {
                status = STATUS_FAIL;
                if (client.logs.items.len > 0) {
                    err_out.* = client.joinLogs();
                } else if (txt := CdpFrameScanner.extractTopLevelField(exc, "text", true)) {
                    err_out.* = alloc.dupe(u8, txt) catch "";
                } else {
                    err_out.* = alloc.dupe(u8, "Exception") catch "";
                }
                break;
            }
            if (inner := CdpFrameScanner.extractTopLevelField(res_ev, "result", false)) {
                const vtype = CdpFrameScanner.extractTopLevelField(inner, "type", true) orelse "";
                const vval_raw = CdpFrameScanner.extractTopLevelField(inner, "value", true) orelse "";
                if (std.mem.eql(u8, vtype, "string") && vval_raw.len > 0) {
                    const vval = unescapeJsonStr(alloc, vval_raw);
                    defer alloc.free(vval);

                    if (vval[0] == '{') {
                        const hs_s = CdpFrameScanner.extractTopLevelField(vval, "harness_status", true) orelse "-1";
                        const p_s = CdpFrameScanner.extractTopLevelField(vval, "pass", true) orelse "0";
                        const f_s = CdpFrameScanner.extractTopLevelField(vval, "fail", true) orelse "0";
                        const to_s = CdpFrameScanner.extractTopLevelField(vval, "timeout", true) orelse "0";
                        const nr_s = CdpFrameScanner.extractTopLevelField(vval, "notrun", true) orelse "0";
                        const tot_s = CdpFrameScanner.extractTopLevelField(vval, "total", true) orelse "0";

                        const hs = CdpFrameScanner.parseFastI64(hs_s) orelse -1;
                        const sp = CdpFrameScanner.parseFastI64(p_s) orelse 0;
                        const sf = CdpFrameScanner.parseFastI64(f_s) orelse 0;
                        const sto = CdpFrameScanner.parseFastI64(to_s) orelse 0;
                        const snr = CdpFrameScanner.parseFastI64(nr_s) orelse 0;
                        const stot = CdpFrameScanner.parseFastI64(tot_s) orelse 0;

                        sub_pass_out.* = sp;
                        sub_fail_out.* = sf + sto + snr;
                        sub_total_out.* = stot;

                        if (hs == 0 && sf == 0 && sto == 0 && snr == 0) {
                            status = STATUS_PASS;
                        } else if (hs == 2 || (sto > 0 && sf == 0)) {
                            status = STATUS_TIMEOUT;
                            const hm = CdpFrameScanner.extractTopLevelField(vval, "harness_message", true) orelse "harness timeout";
                            err_out.* = alloc.dupe(u8, hm) catch "";
                        } else {
                            status = STATUS_FAIL;
                            const em = CdpFrameScanner.extractTopLevelField(vval, "error", true) orelse "";
                            if (em.len > 0) {
                                err_out.* = alloc.dupe(u8, em) catch "";
                            } else {
                                err_out.* = std.fmt.allocPrint(alloc, "hs={d} pass={d} fail={d}", .{ hs, sp, sf }) catch "";
                            }
                        }
                        break;
                    } else if (std.mem.startsWith(u8, vval, "DOM_SUMMARY:")) {
                        if (std.mem.indexOf(u8, vval, "Harness status: OK") != null &&
                            std.mem.indexOf(u8, vval, "Fail") == null &&
                            std.mem.indexOf(u8, vval, "Timeout") == null)
                        {
                            status = STATUS_PASS;
                        } else if (std.mem.indexOf(u8, vval, "Harness status: Timeout") != null) {
                            status = STATUS_TIMEOUT;
                            err_out.* = alloc.dupe(u8, "DOM_SUMMARY timeout") catch "";
                        } else {
                            status = STATUS_FAIL;
                            err_out.* = alloc.dupe(u8, "DOM_SUMMARY fail") catch "";
                        }
                        break;
                    }
                }
            }
        } else {
            status = STATUS_FAIL;
            err_out.* = alloc.dupe(u8, "Runtime.evaluate error") catch "";
            break;
        }
        sleepMs(40);
    }

    const close_params = std.fmt.allocPrint(alloc, "{{\"targetId\":\"{s}\"}}", .{target_id}) catch "";
    defer if (close_params.len > 0) alloc.free(close_params);
    if (close_params.len > 0 && client.connected) {
        if (f_cl := client.send("Target.closeTarget", close_params, "")) alloc.free(f_cl);
    }
    return status;
}

fn workerThread(args: *WorkerArgs) {
    const alloc: std.mem.Allocator = std.heap.page_allocator;
    const idx = args.idx;
    const shared = args.shared;
    const port: u16 = shared.base_port + (idx as u16);
    const user_data_dir = std.fmt.allocPrint(alloc, "/tmp/wpt-cp-{d}", .{port}) catch "/tmp/wpt-cp";
    defer alloc.free(user_data_dir);

    let client = CdpClient.init(alloc);
    defer client.deinit();

    while (true) {
        let my_idx: usize = 0;
        {
            shared.mu.lock();
            defer shared.mu.unlock();
            if (shared.next_idx >= shared.files.len) break;
            my_idx = shared.next_idx;
            shared.next_idx += 1;
        }

        const rel = shared.files[my_idx];
        let err_msg: []const u8 = "";
        let sp: i64 = 0;
        let sf: i64 = 0;
        let stot: i64 = 0;
        const status = runSingleTest(
            alloc,
            &client,
            shared.bin_path,
            port,
            user_data_dir,
            shared.http_port,
            rel,
            shared.timeout_ms,
            &sp,
            &sf,
            &stot,
            &err_msg,
        );

        {
            shared.mu.lock();
            defer shared.mu.unlock();
            shared.outcomes[my_idx] = TestOutcome{
                rel: rel,
                status: status,
                sub_pass: sp,
                sub_fail: sf,
                sub_total: stot,
                err_msg: err_msg,
            };
            if (status == STATUS_PASS) {
                shared.pass += 1;
            } else if (status == STATUS_FAIL) {
                shared.fail += 1;
            } else {
                shared.timeout += 1;
            }
            shared.done += 1;
            if (shared.done % 20 == 0 || shared.done == shared.files.len) {
                std.debug.print(
                    "[wpt-cp] {d}/{d}: PASS={d} FAIL={d} TIMEOUT={d}\n",
                    .{ shared.done, shared.files.len, shared.pass, shared.fail, shared.timeout },
                );
            }
        }
    }
}

fn writeJsonEscaped(w: *std.ArrayList(u8), alloc: std.mem.Allocator, s: []const u8) {
    let max_len = @min(s.len, 300);
    while (max_len > 0 && max_len < s.len && (s[max_len] & 0xC0) == 0x80) {
        max_len -= 1;
    }
    w.append(alloc, '"') catch return;
    let i: usize = 0;
    while (i < max_len) : (i += 1) {
        const c = s[i];
        if (c == '"') {
            w.appendSlice(alloc, "\\\"") catch return;
        } else if (c == '\\') {
            w.appendSlice(alloc, "\\\\") catch return;
        } else if (c == '\n') {
            w.appendSlice(alloc, "\\n") catch return;
        } else if (c == '\r') {
            w.appendSlice(alloc, "\\r") catch return;
        } else if (c == '\t') {
            w.appendSlice(alloc, "\\t") catch return;
        } else if (c < 0x20) {
            w.append(alloc, ' ') catch return;
        } else {
            w.append(alloc, c) catch return;
        }
    }
    w.append(alloc, '"') catch return;
}

fn writeResultsJson(
    alloc: std.mem.Allocator,
    out_path: []const u8,
    total: usize,
    pass: usize,
    fail: usize,
    timeout: usize,
    elapsed_ms: i64,
    vm_hwm_kb: u64,
    outcomes: []TestOutcome,
) {
    let buf: std.ArrayList(u8) = .empty;
    defer buf.deinit(alloc);

    const header = std.fmt.allocPrint(
        alloc,
        "{{\n  \"total\": {d},\n  \"pass\": {d},\n  \"fail\": {d},\n  \"timeout\": {d},\n  \"elapsed_ms\": {d},\n  \"vm_hwm_kb\": {d},\n  \"results\": {{\n",
        .{ total, pass, fail, timeout, elapsed_ms, vm_hwm_kb },
    ) catch return;
    defer alloc.free(header);
    buf.appendSlice(alloc, header) catch return;

    let i: usize = 0;
    while (i < outcomes.len) : (i += 1) {
        const o = outcomes[i];
        const st_str = if (o.status == STATUS_PASS) "PASS" else if (o.status == STATUS_FAIL) "FAIL" else "TIMEOUT";
        buf.appendSlice(alloc, "    ") catch return;
        writeJsonEscaped(&buf, alloc, o.rel);
        buf.appendSlice(alloc, ": \"") catch return;
        buf.appendSlice(alloc, st_str) catch return;
        buf.append(alloc, '"') catch return;
        if (i + 1 < outcomes.len) buf.append(alloc, ',') catch return;
        buf.append(alloc, '\n') catch return;
    }

    buf.appendSlice(alloc, "  },\n  \"subtests\": {\n") catch return;
    i = 0;
    while (i < outcomes.len) : (i += 1) {
        const o = outcomes[i];
        buf.appendSlice(alloc, "    ") catch return;
        writeJsonEscaped(&buf, alloc, o.rel);
        const sub_line = std.fmt.allocPrint(
            alloc,
            ": {{ \"pass\": {d}, \"fail\": {d}, \"total\": {d} }}",
            .{ o.sub_pass, o.sub_fail, o.sub_total },
        ) catch return;
        defer alloc.free(sub_line);
        buf.appendSlice(alloc, sub_line) catch return;
        if (i + 1 < outcomes.len) buf.append(alloc, ',') catch return;
        buf.append(alloc, '\n') catch return;
    }

    buf.appendSlice(alloc, "  },\n  \"errors\": {\n") catch return;
    let first_err = true;
    i = 0;
    while (i < outcomes.len) : (i += 1) {
        const o = outcomes[i];
        if (o.err_msg.len == 0) continue;
        if (!first_err) buf.appendSlice(alloc, ",\n") catch return;
        first_err = false;
        buf.appendSlice(alloc, "    ") catch return;
        writeJsonEscaped(&buf, alloc, o.rel);
        buf.appendSlice(alloc, ": ") catch return;
        writeJsonEscaped(&buf, alloc, o.err_msg);
    }
    buf.appendSlice(alloc, "\n  }\n}\n") catch return;

    if (!writeFileAll(alloc, out_path, buf.items)) {
        std.debug.print("[wpt-cp] warn: failed to write {s}\n", .{out_path});
    }
}

fn readProcessArgs(alloc: std.mem.Allocator, out: *std.ArrayList([]const u8)) {
    const fp = fopen("/proc/self/cmdline", "r") orelse return;
    defer * = fclose(fp);
    let buf: [8192]u8 = undefined;
    const ptr: [*]u8! = unsafe { @ptrCast(&buf[0]) };
    const n = fread(ptr, 1, buf.len, fp);
    if (n == 0) return;
    const raw = alloc.dupe(u8, buf[0..n]) catch return;
    let start: usize = 0;
    let i: usize = 0;
    while (i < raw.len) : (i += 1) {
        if (raw[i] == 0) {
            if (i > start) {
                out.append(alloc, raw[start..i]) catch {};
            }
            start = i + 1;
        }
    }
}

pub fn main() {
    const alloc: std.mem.Allocator = std.heap.page_allocator;
    let argv_list: std.ArrayList([]const u8) = .empty;
    defer argv_list.deinit(alloc);
    readProcessArgs(alloc, &argv_list);
    const argv: [][]const u8 = argv_list.items;

    let bin_path: []const u8 = BIN_DEFAULT;
    let wpt_dir: []const u8 = WPT_DIR_DEFAULT;
    let tests_file: []const u8 = TESTS_FILE_DEFAULT;
    let filter: []const u8 = "";
    let limit: usize = 0;
    let out_path: []const u8 = OUT_DEFAULT;
    let jobs: usize = 8;
    let http_port: u16 = 19570;
    let base_port: u16 = 19571;
    let timeout_ms: i64 = 3000;

    let ai: usize = 1;
    let arg: []const u8 = "";
    while (ai < argv.len) : (ai += 1) {
        arg = argv[ai];
        if (std.mem.eql(u8, arg, "--filter") && ai + 1 < argv.len) {
            ai += 1;
            filter = argv[ai];
        } else if (std.mem.eql(u8, arg, "--limit") && ai + 1 < argv.len) {
            ai += 1;
            limit = std.fmt.parseInt(usize, argv[ai], 10) catch 0;
        } else if ((std.mem.eql(u8, arg, "--jobs") || std.mem.eql(u8, arg, "-j")) && ai + 1 < argv.len) {
            ai += 1;
            jobs = std.fmt.parseInt(usize, argv[ai], 10) catch 8;
        } else if (std.mem.eql(u8, arg, "--timeout") && ai + 1 < argv.len) {
            ai += 1;
            timeout_ms = std.fmt.parseInt(i64, argv[ai], 10) catch 3000;
        } else if (std.mem.eql(u8, arg, "--bin") && ai + 1 < argv.len) {
            ai += 1;
            bin_path = argv[ai];
        } else if (std.mem.eql(u8, arg, "--results-out") && ai + 1 < argv.len) {
            ai += 1;
            out_path = argv[ai];
        } else if (std.mem.eql(u8, arg, "--http-port") && ai + 1 < argv.len) {
            ai += 1;
            http_port = std.fmt.parseInt(u16, argv[ai], 10) catch 19570;
        } else if (std.mem.eql(u8, arg, "--base-port") && ai + 1 < argv.len) {
            ai += 1;
            base_port = std.fmt.parseInt(u16, argv[ai], 10) catch 19571;
        } else if (std.mem.eql(u8, arg, "--wpt-dir") && ai + 1 < argv.len) {
            ai += 1;
            wpt_dir = argv[ai];
        } else if (std.mem.eql(u8, arg, "--tests-file") && ai + 1 < argv.len) {
            ai += 1;
            tests_file = argv[ai];
        }
    }

    if (jobs < 1) jobs = 1;
    if (jobs > 18) jobs = 18;

    let files: std.ArrayList([]const u8) = .empty;
    collectWptTests(alloc, tests_file, filter, limit, &files);

    if (files.items.len == 0) {
        std.debug.print("[wpt-cp] 0 tests matched.\n", .{});
        return;
    }

    const actual_jobs: usize = @min(jobs, files.items.len);
    std.debug.print(
        "[wpt-cp] {d} test(s), jobs={d}, timeout={d}ms, http=:{d}, cdp=:{d}..:{d}\n",
        .{ files.items.len, actual_jobs, timeout_ms, http_port, base_port, base_port + (actual_jobs as u16) - 1 },
    );

    const listen_fd: i32 = startHttpServer(http_port, wpt_dir) catch |e| {
        std.debug.print("[wpt-cp] failed to start HTTP server on :{d}: {any}\n", .{ http_port, e });
        return;
    };
    defer * = std.c.close(listen_fd);

    let outcomes: []TestOutcome = alloc.alloc(TestOutcome, files.items.len) catch return;
    let idx: usize = 0;
    while (idx < outcomes.len) : (idx += 1) {
        outcomes[idx] = TestOutcome{
            rel: files.items[idx],
            status: STATUS_TIMEOUT,
            sub_pass: 0,
            sub_fail: 0,
            sub_total: 0,
            err_msg: "",
        };
    }

    let shared: SharedRunner = SharedRunner{
        files: files.items,
        outcomes: outcomes,
        http_port: http_port,
        base_port: base_port,
        timeout_ms: timeout_ms,
        bin_path: bin_path,
    };

    const t0: i64 = nowMs();
    let threads: [18]std.Thread = undefined;
    let w_args: [18]WorkerArgs = undefined;
    let spawned: usize = 0;
    while (spawned < actual_jobs) : (spawned += 1) {
        w_args[spawned] = WorkerArgs{ idx: spawned, shared: &shared };
        threads[spawned] = std.Thread.spawn(.{}, workerThread, .{&w_args[spawned]}) catch break;
    }

    let j: usize = 0;
    while (j < spawned) : (j += 1) {
        threads[j].join();
    }

    const elapsed_ms: i64 = nowMs() - t0;
    const hwm_kb: u64 = readVmHwmKb();

    writeResultsJson(
        alloc,
        out_path,
        files.items.len,
        shared.pass,
        shared.fail,
        shared.timeout,
        elapsed_ms,
        hwm_kb,
        outcomes,
    );

    std.debug.print(
        "[wpt-cp] DONE PASS={d} FAIL={d} TIMEOUT={d} (total {d}) in {d}ms | VmHWM={d}KB -> {s}\n",
        .{ shared.pass, shared.fail, shared.timeout, files.items.len, elapsed_ms, hwm_kb, out_path },
    );
}
