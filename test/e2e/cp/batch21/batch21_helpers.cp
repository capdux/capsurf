import {
    CdpNativeWsTransport,
    CdpBrowserLaunchOptions,
    CdpBrowserLauncher,
    CdpFrameScanner,
} from "cap:cdp";
import { inflate } from "cap:pack";

@c {
    struct Timespec {
        tv_sec: i64,
        tv_nsec: i64,
    }
    fn clock_gettime(clk_id: i32, tp: *Timespec): i32;
    fn fopen(path: [*:0]const u8, mode: [*:0]const u8): *!?;
    fn fread(ptr: [*]u8!, size: usize, nmemb: usize, stream: *!): usize;
    fn fclose(stream: *!): i32;

    struct SockAddrIn {
        sin_family: u16,
        sin_port: u16,
        sin_addr: u32,
        sin_zero: [8]u8,
    }
    fn socket(domain: i32, stype: i32, protocol: i32): i32;
    fn connect(fd: i32, addr: *const SockAddrIn, addrlen: u32): i32;
    fn usleep(usec: u32): i32;
    fn execvp(file: [*:0]const u8, argv: [*:null]const ([*:0]const u8)?): i32;
}

pub fn htons(v: u16): u16 {
    return ((v & 0xFF) << 8) | ((v >> 8) & 0xFF);
}

pub fn nowMs(): i64 {
    let ts = Timespec{ tv_sec: 0, tv_nsec: 0 };
    * = clock_gettime(1, *ts);
    return ts.tv_sec * 1000 + @divTrunc(ts.tv_nsec, 1_000_000);
}

pub fn sleepMs(ms: u32) {
    * = usleep(ms * 1000);
}

pub fn readCmdline(buf: []u8): []const u8 {
    const fp = fopen("/proc/self/cmdline", "r") orelse return "";
    defer * = fclose(fp);
    const n = fread(buf.ptr, 1, buf.len, fp);
    return buf[0..n];
}

pub fn readVmHwmKb(): u64 {
    const fp = fopen("/proc/self/status", "r") orelse return 0;
    defer * = fclose(fp);
    let buf: [4096]u8 = undefined;
    const n = fread(&buf, 1, buf.len, fp);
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

pub fn appendJsonEscaped(alloc: std.mem.Allocator, out: *std.ArrayList(u8), s: []const u8)! {
    for (c of s) {
        if (c == '"') {
            out.appendSlice(alloc, "\\\"")?;
        } else if (c == '\\') {
            out.appendSlice(alloc, "\\\\")?;
        } else if (c == '\n') {
            out.appendSlice(alloc, "\\n")?;
        } else if (c == '\r') {
            out.appendSlice(alloc, "\\r")?;
        } else if (c == '\t') {
            out.appendSlice(alloc, "\\t")?;
        } else if (c < 0x20) {
            let esc: [6]u8 = undefined;
            const hex = std.fmt.bufPrint(&esc, "\\u{x:0>4}", .{c})?;
            out.appendSlice(alloc, hex)?;
        } else {
            out.append(alloc, c)?;
        }
    }
}

pub fn extractJsonString(json: []const u8, key: []const u8): ([]const u8)? {
    let pat_buf: [128]u8 = undefined;
    const pat = std.fmt.bufPrint(&pat_buf, "\"{s}\":\"", .{key}) catch return null;
    const pos = std.mem.indexOf(u8, json, pat) orelse return null;
    const start = pos + pat.len;
    let i = start;
    while (i < json.len) : (i += 1) {
        if (json[i] == '\\') {
            i += 1;
            continue;
        }
        if (json[i] == '"') {
            return json[start..i];
        }
    }
    return null;
}

pub fn shouldRunCase(case_filter: []const u8, name: []const u8): bool {
    if (case_filter.len == 0) return true;
    return std.mem.indexOf(u8, name, case_filter) != null;
}

pub fn checkCase(suite: []const u8, passed: *u32, failed: *u32, name: []const u8, ok: bool) {
    if (ok) {
        std.debug.print("[{s}] PASS: {s}\n", .{ suite, name });
        passed.* += 1;
    } else {
        std.debug.print("[{s}] FAIL: {s}\n", .{ suite, name });
        failed.* += 1;
    }
}

pub struct Bbox {
    x: u32,
    y: u32,
    w: u32,
    h: u32,
}

fn readBeU32(b: []const u8, off: usize): u32 {
    return (@as(u32, b[off]) << 24) |
        (@as(u32, b[off + 1]) << 16) |
        (@as(u32, b[off + 2]) << 8) |
        @as(u32, b[off + 3]);
}

fn paethPredictor(a: u8, b: u8, c: u8): u8 {
    const ai: i32 = @as(i32, a);
    const bi: i32 = @as(i32, b);
    const ci: i32 = @as(i32, c);
    const p: i32 = ai + bi - ci;
    const pa: i32 = @intCast(@abs(p - ai));
    const pb: i32 = @intCast(@abs(p - bi));
    const pc: i32 = @intCast(@abs(p - ci));
    if (pa <= pb && pa <= pc) return a;
    if (pb <= pc) return b;
    return c;
}

/// mode: 0 = red (r > 150 && g < 100 && b < 100), 1 = green (g > 120 && r < 100 && b < 100)
pub fn decodePngBboxInRange(alloc: std.mem.Allocator, png: []const u8, y0_in: i32, y1_in: i32, mode: u8): (Bbox)? {
    if (png.len < 8) return null;
    let off: usize = 8;
    let width: u32 = 0;
    let height: u32 = 0;
    let color_type: u8 = 6;

    let idat: std.ArrayList(u8) = .empty;
    defer idat.deinit(alloc);

    while (off + 12 <= png.len) {
        const len = readBeU32(png, off);
        const ctype = png[off + 4 .. off + 8];
        if (off + 12 + len > png.len) break;
        const body = png[off + 8 .. off + 8 + len];
        if (std.mem.eql(u8, ctype, "IHDR")) {
            if (body.len < 13) return null;
            width = readBeU32(body, 0);
            height = readBeU32(body, 4);
            color_type = body[9];
            if (body[8] != 8 || body[12] != 0 || (color_type != 6 && color_type != 2)) {
                return null;
            }
        } else if (std.mem.eql(u8, ctype, "IDAT")) {
            idat.appendSlice(alloc, body) catch return null;
        } else if (std.mem.eql(u8, ctype, "IEND")) {
            break;
        }
        off += 12 + len;
    }

    if (width == 0 || height == 0 || idat.items.len == 0) return null;
    const raw = inflate(idat.items) orelse return null;

    const bpp: usize = if (color_type == 6) 4 else 3;
    const stride: usize = @as(usize, width) * bpp;
    const expected_raw: usize = @as(usize, height) * (1 + stride);
    if (raw.len < expected_raw) return null;

    let line = alloc.alloc(u8, stride) catch return null;
    defer alloc.free(line);
    const prev = alloc.alloc(u8, stride) catch return null;
    defer alloc.free(prev);
    @memset(prev, 0);

    const y0: u32 = if (y0_in < 0) 0 else @intCast(y0_in);
    const y1_clamped: u32 = if (y1_in < 0) 0 else @min(@as(u32, @intCast(y1_in)), height);

    let min_x: u32 = width;
    let min_y: u32 = height;
    let max_x: u32 = 0;
    let max_y: u32 = 0;
    let found = false;

    let src: usize = 0;
    let y: u32 = 0;
    while (y < height) : (y += 1) {
        const filter = raw[src];
        src += 1;
        let i: usize = 0;
        while (i < stride) : (i += 1) {
            const x = raw[src + i];
            const a: u8 = if (i >= bpp) line[i - bpp] else 0;
            const b: u8 = prev[i];
            const c: u8 = if (i >= bpp) prev[i - bpp] else 0;
            let val: u16 = @as(u16, x);
            if (filter == 1) {
                val = @as(u16, x) + @as(u16, a);
            } else if (filter == 2) {
                val = @as(u16, x) + @as(u16, b);
            } else if (filter == 3) {
                val = @as(u16, x) + ((@as(u16, a) + @as(u16, b)) >> 1);
            } else if (filter == 4) {
                val = @as(u16, x) + @as(u16, paethPredictor(a, b, c));
            }
            line[i] = @truncate(val & 0xFF);
        }
        src += stride;

        if (y >= y0 && y < y1_clamped) {
            let x: u32 = 0;
            while (x < width) : (x += 1) {
                const px = @as(usize, x) * bpp;
                const r = line[px];
                const g = line[px + 1];
                const bl = line[px + 2];
                const matched = if (mode == 0)
                    (r > 150 && g < 100 && bl < 100)
                else
                    (g > 120 && r < 100 && bl < 100);
                if (matched) {
                    if (!found || x < min_x) min_x = x;
                    if (!found || y < min_y) min_y = y;
                    if (!found || x > max_x) max_x = x;
                    if (!found || y > max_y) max_y = y;
                    found = true;
                }
            }
        }
        @memcpy(prev, line);
    }

    if (!found) return null;
    return Bbox{
        x: min_x,
        y: min_y - y0,
        w: max_x - min_x + 1,
        h: max_y - min_y + 1,
    };
}

fn sendAllFd(fd: i32, data: []const u8): bool {
    let sent: usize = 0;
    while (sent < data.len) {
        const n = std.c.send(fd, data.ptr + sent, data.len - sent, 0);
        if (n <= 0) return false;
        sent += @as(usize, @intCast(n));
    }
    return true;
}

fn connectWsWithExtraHeader(alloc: std.mem.Allocator, ws_url: []const u8, extra_header: []const u8): i32 {
    const parsed = CdpBrowserLauncher.parseWsUrl(ws_url) orelse return -1;
    const fd = socket(2, 1, 0);
    if (fd < 0) return -1;

    const addr = SockAddrIn{
        sin_family: 2,
        sin_port: htons(parsed.port),
        sin_addr: 0x0100007F,
        sin_zero: [ 0, 0, 0, 0, 0, 0, 0, 0 ],
    };
    if (connect(fd, &addr, 16) < 0) {
        * = std.c.close(fd);
        return -1;
    }

    const hs = std.fmt.allocPrint(
        alloc,
        "GET {s} HTTP/1.1\r\nHost: {s}:{d}\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\nSec-WebSocket-Version: 13\r\n{s}\r\n",
        .{ parsed.path, parsed.host, parsed.port, extra_header },
    ) catch {
        * = std.c.close(fd);
        return -1;
    };
    defer alloc.free(hs);

    if (!sendAllFd(fd, hs)) {
        * = std.c.close(fd);
        return -1;
    }

    let resp_buf: [2048]u8 = undefined;
    let total: usize = 0;
    while (total < resp_buf.len) {
        const n = std.c.recv(fd, &resp_buf[total], resp_buf.len - total, 0);
        if (n <= 0) break;
        total += @as(usize, @intCast(n));
        if (std.mem.indexOf(u8, resp_buf[0..total], "\r\n\r\n") != null) break;
    }
    if (std.mem.indexOf(u8, resp_buf[0..total], " 101 ") == null) {
        * = std.c.close(fd);
        return -1;
    }
    return fd;
}

fn allocZ(alloc: std.mem.Allocator, s: []const u8): ([:0]u8)! {
    let raw = alloc.alloc(u8, s.len + 1)?;
    if (s.len > 0) @memcpy(raw[0..s.len], s);
    raw[s.len] = 0;
    return raw[0..s.len :0];
}

fn launchWithExtraHeader(tr: *CdpNativeWsTransport, alloc: std.mem.Allocator, opts: CdpBrowserLaunchOptions, extra_ws_header: []const u8)! {
    const args = CdpBrowserLauncher.buildLaunchArgs(alloc, opts)?;
    defer CdpBrowserLauncher.freeLaunchArgs(alloc, args);

    let c_strs: std.ArrayList(([*:0]const u8)?) = .empty;
    defer c_strs.deinit(alloc);
    let owned_z: std.ArrayList([:0]u8) = .empty;
    defer {
        for (z of owned_z.items) { alloc.free(z); }
        owned_z.deinit(alloc);
    }

    const exe_z = allocZ(alloc, opts.executable_path)?;
    owned_z.append(alloc, exe_z)?;
    c_strs.append(alloc, exe_z.ptr)?;

    for (a of args) {
        const az = allocZ(alloc, a)?;
        owned_z.append(alloc, az)?;
        c_strs.append(alloc, az.ptr)?;
    }
    const allow_z = allocZ(alloc, "--remote-allow-origins=*")?;
    owned_z.append(alloc, allow_z)?;
    c_strs.append(alloc, allow_z.ptr)?;
    if (std.c.geteuid() == 0) {
        const ns_z = allocZ(alloc, "--no-sandbox")?;
        owned_z.append(alloc, ns_z)?;
        c_strs.append(alloc, ns_z.ptr)?;
        const shm_z = allocZ(alloc, "--disable-dev-shm-usage")?;
        owned_z.append(alloc, shm_z)?;
        c_strs.append(alloc, shm_z.ptr)?;
    }
    c_strs.append(alloc, null)?;

    const pid = std.c.fork();
    if (pid < 0) return error.ForkFailed;
    if (pid == 0) {
        const argv_ptr: [*:null]const ([*:0]const u8)? = unsafe { @ptrCast(c_strs.items.ptr) };
        * = unsafe { execvp(exe_z.ptr, argv_ptr) };
        std.c._exit(127);
    }
    tr.child_pid = pid;

    let tries: usize = 0;
    let discovered_ws: ([]u8)? = null;
    while (tries < 100) : (tries += 1) {
        if (ws := CdpNativeWsTransport.fetchWsUrlFromPort(alloc, opts.remote_debugging_port)) {
            discovered_ws = ws;
            break;
        }
        sleepMs(50);
    }
    const ws_str = discovered_ws orelse return error.Timeout;
    defer alloc.free(ws_str);

    const new_fd = connectWsWithExtraHeader(alloc, ws_str, extra_ws_header);
    if (new_fd < 0) return error.NotConnected;
    tr.fd = new_fd;
    const wn = @min(ws_str.len, tr.ws_url_buf.len);
    if (wn > 0) @memcpy(tr.ws_url_buf[0..wn], ws_str[0..wn]);
    tr.ws_url_len = wn;
}

pub struct CdpClient {
    alloc: std.mem.Allocator,
    tr: CdpNativeWsTransport,
    next_id: i64 = 1,
    target_id_buf: [128]u8 = undefined,
    target_id_len: usize = 0,
    session_id_buf: [128]u8 = undefined,
    session_id_len: usize = 0,

    static fn launchInternal(alloc: std.mem.Allocator, port: u16, dir: []const u8, extra_ws_header: []const u8): CdpClient! {
        let tr = CdpNativeWsTransport.init(alloc);
        errdefer tr.deinit();

        const opts = CdpBrowserLaunchOptions{
            headless: true,
            executable_path: "/data/dev/capsurf/bin_dev/main",
            remote_debugging_port: port,
            user_data_dir: dir,
            timeout_ms: 15000,
        };
        if (extra_ws_header.len > 0) {
            launchWithExtraHeader(*tr, alloc, opts, extra_ws_header)?;
        } else {
            tr.launchAndConnect(opts)?;
        }

        let client = CdpClient{
            alloc: alloc,
            tr: tr,
            next_id: 1,
            target_id_len: 0,
            session_id_len: 0,
        };

        const create_res = client.sendRoot("Target.createTarget", "{\"url\":\"about:blank\"}")?;
        defer alloc.free(create_res);
        if (tid := extractJsonString(create_res, "targetId")) {
            const n = @min(tid.len, client.target_id_buf.len);
            @memcpy(client.target_id_buf[0..n], tid[0..n]);
            client.target_id_len = n;
        } else {
            return error.NoTargetId;
        }

        let attach_buf: [256]u8 = undefined;
        const attach_params = std.fmt.bufPrint(
            &attach_buf,
            "{{\"targetId\":\"{s}\",\"flatten\":true}}",
            .{client.targetId()},
        )?;
        const attach_res = client.sendRoot("Target.attachToTarget", attach_params)?;
        defer alloc.free(attach_res);
        if (sid := extractJsonString(attach_res, "sessionId")) {
            const n = @min(sid.len, client.session_id_buf.len);
            @memcpy(client.session_id_buf[0..n], sid[0..n]);
            client.session_id_len = n;
        } else {
            return error.NoSessionId;
        }

        return client;
    }

    static fn launch(alloc: std.mem.Allocator, port: u16, dir: []const u8): CdpClient! {
        return CdpClient.launchInternal(alloc, port, dir, "");
    }

    static fn launchSkipRaster(alloc: std.mem.Allocator, port: u16, dir: []const u8): CdpClient! {
        return CdpClient.launchInternal(alloc, port, dir, "x-kitesurf-skip-raster: 1\r\n");
    }

    fn targetId(): []const u8 {
        return _.target_id_buf[0.._.target_id_len];
    }

    fn sessionId(): []const u8 {
        return _.session_id_buf[0.._.session_id_len];
    }

    fn sendRoot(*_, method: []const u8, params_json: []const u8): ([]u8)! {
        return _.sendWithSession("", method, params_json);
    }

    fn send(*_, method: []const u8, params_json: []const u8): ([]u8)! {
        return _.sendWithSession(_.sessionId(), method, params_json);
    }

    fn sendWithSession(*_, sid: []const u8, method: []const u8, params_json: []const u8): ([]u8)! {
        const msg_id = _.next_id;
        _.next_id += 1;

        let buf: std.ArrayList(u8) = .empty;
        defer buf.deinit(_.alloc);

        let id_buf: [32]u8 = undefined;
        const id_str = std.fmt.bufPrint(&id_buf, "{d}", .{msg_id})?;

        buf.appendSlice(_.alloc, "{\"id\":")?;
        buf.appendSlice(_.alloc, id_str)?;
        buf.appendSlice(_.alloc, ",\"method\":\"")?;
        buf.appendSlice(_.alloc, method)?;
        buf.appendSlice(_.alloc, "\"")?;
        if (sid.len > 0) {
            buf.appendSlice(_.alloc, ",\"sessionId\":\"")?;
            buf.appendSlice(_.alloc, sid)?;
            buf.appendSlice(_.alloc, "\"")?;
        }
        if (params_json.len > 0) {
            buf.appendSlice(_.alloc, ",\"params\":")?;
            buf.appendSlice(_.alloc, params_json)?;
        }
        buf.appendSlice(_.alloc, "}")?;

        if (!_.tr.sendTextFrame(buf.items)) return error.SendFailed;

        let tries: usize = 0;
        while (tries < 512) : (tries += 1) {
            const frame = _.tr.recvTextFrame() orelse return error.RecvFailed;
            if (rid_str := CdpFrameScanner.extractTopLevelField(frame, "id", true)) {
                if (rid := CdpFrameScanner.parseFastI64(rid_str)) {
                    if (rid == msg_id) {
                        return frame;
                    }
                }
            }
            _.alloc.free(frame);
        }
        return error.Timeout;
    }

    fn setContent(*_, html: []const u8): bool {
        let buf: std.ArrayList(u8) = .empty;
        defer buf.deinit(_.alloc);
        buf.appendSlice(_.alloc, "{\"frameId\":\"") catch return false;
        appendJsonEscaped(_.alloc, *buf, _.targetId()) catch return false;
        buf.appendSlice(_.alloc, "\",\"html\":\"") catch return false;
        appendJsonEscaped(_.alloc, *buf, html) catch return false;
        buf.appendSlice(_.alloc, "\"}") catch return false;

        const res = _.send("Page.setDocumentContent", buf.items) catch return false;
        defer _.alloc.free(res);
        return std.mem.indexOf(u8, res, "\"error\"") == null;
    }

    fn navigate(*_, url: []const u8): bool {
        let buf: std.ArrayList(u8) = .empty;
        defer buf.deinit(_.alloc);
        buf.appendSlice(_.alloc, "{\"url\":\"") catch return false;
        appendJsonEscaped(_.alloc, *buf, url) catch return false;
        buf.appendSlice(_.alloc, "\"}") catch return false;

        const res = _.send("Page.navigate", buf.items) catch return false;
        defer _.alloc.free(res);
        return std.mem.indexOf(u8, res, "\"error\"") == null &&
            std.mem.indexOf(u8, res, "\"errorText\"") == null;
    }

    fn setViewport(*_, width: i32, height: i32): bool {
        let buf: [128]u8 = undefined;
        const params = std.fmt.bufPrint(
            &buf,
            "{{\"width\":{d},\"height\":{d},\"deviceScaleFactor\":1,\"mobile\":false}}",
            .{ width, height },
        ) catch return false;
        const res = _.send("Emulation.setDeviceMetricsOverride", params) catch return false;
        defer _.alloc.free(res);
        return std.mem.indexOf(u8, res, "\"error\"") == null;
    }

    fn captureScreenshotPng(*_, alloc: std.mem.Allocator): ([]u8)? {
        const res = _.send("Page.captureScreenshot", "{\"format\":\"png\"}") catch return null;
        defer _.alloc.free(res);
        const b64 = extractJsonString(res, "data") orelse return null;
        const dec_len = std.base64.standard.Decoder.calcSizeForSlice(b64) catch return null;
        const out = alloc.alloc(u8, dec_len) catch return null;
        std.base64.standard.Decoder.decode(out, b64) catch {
            alloc.free(out);
            return null;
        };
        return out;
    }

    fn evaluate(*_, expr: []const u8): ([]u8)! {
        let buf: std.ArrayList(u8) = .empty;
        defer buf.deinit(_.alloc);
        buf.appendSlice(_.alloc, "{\"expression\":\"")?;
        appendJsonEscaped(_.alloc, *buf, expr)?;
        buf.appendSlice(_.alloc, "\",\"returnByValue\":true,\"awaitPromise\":true}")?;
        return _.send("Runtime.evaluate", buf.items);
    }

    fn evalContains(*_, expr: []const u8, needle: []const u8): bool {
        const res = _.evaluate(expr) catch return false;
        defer _.alloc.free(res);
        return std.mem.indexOf(u8, res, needle) != null;
    }

    fn evalTrue(*_, expr: []const u8): bool {
        return _.evalContains(expr, "\"value\":true");
    }

    fn waitForTitle(*_, want: []const u8, timeout_ms: i64): bool {
        const deadline = nowMs() + timeout_ms;
        while (nowMs() < deadline) {
            const res = _.evaluate("document.title") catch {
                sleepMs(50);
                continue;
            };
            defer _.alloc.free(res);
            if (val := extractJsonString(res, "value")) {
                if (std.mem.eql(u8, val, want)) return true;
            }
            sleepMs(50);
        }
        return false;
    }

    fn close(*_) {
        _.tr.close();
    }

    fn deinit(*_) {
        _.tr.deinit();
    }
}
