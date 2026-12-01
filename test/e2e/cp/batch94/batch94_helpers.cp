import {
    CdpNativeWsTransport,
    CdpBrowserLaunchOptions,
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
    struct PollFd {
        fd: i32,
        events: i16,
        revents: i16,
    }
    fn socket(domain: i32, stype: i32, protocol: i32): i32;
    fn setsockopt(fd: i32, level: i32, optname: i32, optval: *const i32, optlen: u32): i32;
    fn bind(fd: i32, addr: *const SockAddrIn, addrlen: u32): i32;
    fn listen(fd: i32, backlog: i32): i32;
    fn accept(fd: i32, addr: *!?, addrlen: *!?): i32;
    fn read(fd: i32, buf: [*]u8!, count: usize): isize;
    fn write(fd: i32, buf: [*]const u8!, count: usize): isize;
    fn close(fd: i32): i32;
    fn poll(fds: *PollFd, nfds: usize, timeout: i32): i32;
}

pub fn htons(v: u16): u16 {
    return ((v & 0xFF) << 8) | ((v >> 8) & 0xFF);
}

pub fn openLocalServerSocket(http_port: u16): i32 {
    const sfd = socket(2, 1, 0);
    if (sfd < 0) return -1;
    const one: i32 = 1;
    * = setsockopt(sfd, 1, 2, &one, 4);
    let addr = SockAddrIn{
        sin_family: 2,
        sin_port: htons(http_port),
        sin_addr: 0x0100007F,
        sin_zero: [ 0, 0, 0, 0, 0, 0, 0, 0 ],
    };
    if (bind(sfd, &addr, @sizeOf(SockAddrIn)) < 0 || listen(sfd, 16) < 0) {
        * = close(sfd);
        return -1;
    }
    return sfd;
}

pub fn pollAccept(sfd: i32, timeout_ms: i32): i32 {
    let pfd = PollFd{ fd: sfd, events: 1, revents: 0 };
    const pr = unsafe { poll(&pfd, 1, timeout_ms) };
    if (pr <= 0) return -1;
    return accept(sfd, null, null);
}

pub fn pollReadable(fd: i32, timeout_ms: i32): bool {
    if (fd < 0) return false;
    let pfd = PollFd{ fd: fd, events: 1, revents: 0 };
    const pr = unsafe { poll(&pfd, 1, timeout_ms) };
    return pr > 0 && (pfd.revents & 1) != 0;
}

pub fn readFd(fd: i32, buf: []u8): usize {
    const n = unsafe { read(fd, buf.ptr, buf.len) };
    if (n <= 0) return 0;
    return @as(usize, @intCast(n));
}

pub fn writeAllFd(fd: i32, data: []const u8) {
    let off: usize = 0;
    while (off < data.len) {
        const w = unsafe { write(fd, data.ptr + off, data.len - off) };
        if (w <= 0) break;
        off += @as(usize, @intCast(w));
    }
}

pub fn closeFd(fd: i32) {
    * = close(fd);
}

pub fn sleepMs(ms: i32) {
    let dummy = PollFd{ fd: -1, events: 0, revents: 0 };
    * = unsafe { poll(&dummy, 0, ms) };
}

pub fn nowMs(): i64 {
    let ts = Timespec{ tv_sec: 0, tv_nsec: 0 };
    * = clock_gettime(1, *ts);
    return ts.tv_sec * 1000 + @divTrunc(ts.tv_nsec, 1_000_000);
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

pub fn extractJsonInt(json: []const u8, key: []const u8): i64? {
    let pat_buf: [128]u8 = undefined;
    const pat = std.fmt.bufPrint(&pat_buf, "\"{s}\":", .{key}) catch return null;
    const pos = std.mem.indexOf(u8, json, pat) orelse return null;
    let i = pos + pat.len;
    while (i < json.len && (json[i] == ' ' || json[i] == '\t')) : (i += 1) {}
    if (i >= json.len) return null;
    let end = i;
    if (json[end] == '-') end += 1;
    while (end < json.len && json[end] >= '0' && json[end] <= '9') : (end += 1) {}
    if (end == i) return null;
    return std.fmt.parseInt(i64, json[i..end], 10) catch null;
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

pub struct DecodedPng {
    width: u32,
    height: u32,
    rgba: []u8,

    fn deinit(alloc: std.mem.Allocator) {
        alloc.free(_.rgba);
    }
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

pub fn decodePng(alloc: std.mem.Allocator, png: []const u8): (DecodedPng)? {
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

    if (width == 0 || height == 0 || idat.items.len < 6) return null;
    const raw = inflate(idat.items) orelse return null;

    const bpp: usize = if (color_type == 6) 4 else 3;
    const row_bytes: usize = @as(usize, width) * bpp;
    const expected: usize = @as(usize, height) * (1 + row_bytes);
    if (raw.len < expected) return null;

    let rgba = alloc.alloc(u8, @as(usize, width) * @as(usize, height) * 4) catch return null;
    errdefer alloc.free(rgba);
    const prev = alloc.alloc(u8, row_bytes) catch return null;
    defer alloc.free(prev);
    @memset(prev, 0);
    let line = alloc.alloc(u8, row_bytes) catch return null;
    defer alloc.free(line);

    let y: u32 = 0;
    while (y < height) : (y += 1) {
        const src_off = @as(usize, y) * (1 + row_bytes);
        const f = raw[src_off];
        const src = raw[src_off + 1 .. src_off + 1 + row_bytes];
        let x: usize = 0;
        while (x < row_bytes) : (x += 1) {
            const left: u8 = if (x >= bpp) line[x - bpp] else 0;
            const up: u8 = prev[x];
            const up_left: u8 = if (x >= bpp) prev[x - bpp] else 0;
            let val: u8 = src[x];
            if (f == 1) {
                val = val +% left;
            } else if (f == 2) {
                val = val +% up;
            } else if (f == 3) {
                const avg: u16 = (@as(u16, left) + @as(u16, up)) / 2;
                val = val +% @as(u8, @intCast(avg));
            } else if (f == 4) {
                val = val +% paethPredictor(left, up, up_left);
            }
            line[x] = val;
        }
        let px: u32 = 0;
        while (px < width) : (px += 1) {
            const spx = @as(usize, px) * bpp;
            const dpx = (@as(usize, y) * @as(usize, width) + @as(usize, px)) * 4;
            rgba[dpx] = line[spx];
            rgba[dpx + 1] = line[spx + 1];
            rgba[dpx + 2] = line[spx + 2];
            rgba[dpx + 3] = if (bpp == 4) line[spx + 3] else 255;
        }
        @memcpy(prev, line);
    }

    return DecodedPng{
        width: width,
        height: height,
        rgba: rgba,
    };
}

pub struct CdpClient {
    alloc: std.mem.Allocator,
    tr: CdpNativeWsTransport,
    next_id: i64 = 1,
    target_id_buf: [128]u8 = undefined,
    target_id_len: usize = 0,
    session_id_buf: [128]u8 = undefined,
    session_id_len: usize = 0,
    lifecycle_enabled: bool = false,
    saw_load_event: bool = false,
    saw_dom_content_event: bool = false,
    saw_target_crashed: bool = false,
    saw_engine_crashed_console: bool = false,

    static fn launch(alloc: std.mem.Allocator, port: u16, dir: []const u8): CdpClient! {
        let tr = CdpNativeWsTransport.init(alloc);
        errdefer tr.deinit();

        const opts = CdpBrowserLaunchOptions{
            headless: true,
            executable_path: "/data/dev/capsurf/bin_dev/main",
            remote_debugging_port: port,
            user_data_dir: dir,
            timeout_ms: 15000,
        };
        tr.launchAndConnect(opts)?;

        let client = CdpClient{
            alloc: alloc,
            tr: tr,
            next_id: 1,
            target_id_len: 0,
            session_id_len: 0,
            lifecycle_enabled: false,
            saw_load_event: false,
            saw_dom_content_event: false,
            saw_target_crashed: false,
            saw_engine_crashed_console: false,
        };

        client.newPage()?;
        return client;
    }

    fn newPage(*_)! {
        _.lifecycle_enabled = false;
        _.clearEvents();

        const create_res = _.sendRoot("Target.createTarget", "{\"url\":\"about:blank\"}")?;
        defer _.alloc.free(create_res);
        if (tid := extractJsonString(create_res, "targetId")) {
            const n = @min(tid.len, _.target_id_buf.len);
            @memcpy(_.target_id_buf[0..n], tid[0..n]);
            _.target_id_len = n;
        } else {
            return error.NoTargetId;
        }

        let attach_buf: [256]u8 = undefined;
        const attach_params = std.fmt.bufPrint(
            &attach_buf,
            "{{\"targetId\":\"{s}\",\"flatten\":true}}",
            .{_.targetId()},
        )?;
        const attach_res = _.sendRoot("Target.attachToTarget", attach_params)?;
        defer _.alloc.free(attach_res);
        if (sid := extractJsonString(attach_res, "sessionId")) {
            const n = @min(sid.len, _.session_id_buf.len);
            @memcpy(_.session_id_buf[0..n], sid[0..n]);
            _.session_id_len = n;
        } else {
            return error.NoSessionId;
        }
    }

    fn targetId(): []const u8 {
        return _.target_id_buf[0.._.target_id_len];
    }

    fn sessionId(): []const u8 {
        return _.session_id_buf[0.._.session_id_len];
    }

    fn clearEvents(*_) {
        _.saw_load_event = false;
        _.saw_dom_content_event = false;
        _.saw_target_crashed = false;
        _.saw_engine_crashed_console = false;
    }

    fn recordEvent(*_, frame: []const u8) {
        if (std.mem.indexOf(u8, frame, "\"method\":\"Page.loadEventFired\"") != null) {
            _.saw_load_event = true;
        }
        if (std.mem.indexOf(u8, frame, "\"method\":\"Page.domContentEventFired\"") != null) {
            _.saw_dom_content_event = true;
        }
        if (std.mem.indexOf(u8, frame, "\"method\":\"Inspector.targetCrashed\"") != null) {
            _.saw_target_crashed = true;
        }
        if (std.mem.indexOf(u8, frame, "\"method\":\"Runtime.consoleAPICalled\"") != null &&
            std.mem.indexOf(u8, frame, "engine crashed") != null)
        {
            _.saw_engine_crashed_console = true;
        }
    }

    fn pumpEvents(*_, timeout_ms: i32) {
        if (!pollReadable(_.tr.fd, timeout_ms)) return;
        let count: usize = 0;
        while (count < 64) : (count += 1) {
            const frame = _.tr.recvTextFrame() orelse break;
            _.recordEvent(frame);
            _.alloc.free(frame);
            if (!pollReadable(_.tr.fd, 0)) break;
        }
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
            _.recordEvent(frame);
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

    fn ensureLifecycleEnabled(*_): bool {
        if (_.lifecycle_enabled) return true;
        const pe = _.send("Page.enable", "{}") catch return false;
        _.alloc.free(pe);
        const lc = _.send("Page.setLifecycleEventsEnabled", "{\"enabled\":true}") catch return false;
        _.alloc.free(lc);
        _.lifecycle_enabled = true;
        return true;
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

    fn gotoLoad(*_, url: []const u8, timeout_ms: i64): bool {
        if (!_.ensureLifecycleEnabled()) return false;
        _.clearEvents();
        if (!_.navigate(url)) return false;

        const t0 = nowMs();
        while (!_.saw_load_event && (nowMs() - t0) < timeout_ms) {
            _.pumpEvents(25);
            if (_.saw_load_event) return true;
        }
        return _.saw_load_event;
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

    fn printToPdfNonEmpty(*_): bool {
        const res = _.send("Page.printToPDF", "{}") catch return false;
        defer _.alloc.free(res);
        const b64 = extractJsonString(res, "data") orelse return false;
        return b64.len > 0;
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

    fn waitForEvalTrue(*_, expr: []const u8, timeout_ms: i64): bool {
        const t0 = nowMs();
        while ((nowMs() - t0) < timeout_ms) {
            if (_.evalTrue(expr)) return true;
            sleepMs(50);
        }
        return _.evalTrue(expr);
    }

    fn close(*_) {
        _.tr.close();
    }

    fn deinit(*_) {
        _.tr.deinit();
    }
}
