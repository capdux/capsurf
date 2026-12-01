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
    fn usleep(usec: u32): i32;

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

pub fn appendUrlEncoded(alloc: std.mem.Allocator, out: *std.ArrayList(u8), s: []const u8)! {
    const hex = "0123456789ABCDEF";
    for (c of s) {
        const is_unreserved =
            (c >= 'A' && c <= 'Z') ||
            (c >= 'a' && c <= 'z') ||
            (c >= '0' && c <= '9') ||
            c == '-' || c == '_' || c == '.' || c == '!' || c == '~' ||
            c == '*' || c == '\'' || c == '(' || c == ')';
        if (is_unreserved) {
            out.append(alloc, c)?;
        } else {
            let enc: [3]u8 = undefined;
            enc[0] = '%';
            enc[1] = hex[c >> 4];
            enc[2] = hex[c & 0x0F];
            out.appendSlice(alloc, enc[0..3])?;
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
    const start = i;
    if (json[i] == '-') i += 1;
    while (i < json.len && json[i] >= '0' && json[i] <= '9') : (i += 1) {}
    if (i == start || (i == start + 1 && json[start] == '-')) return null;
    return std.fmt.parseInt(i64, json[start..i], 10) catch null;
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

    fn deinit(*_, alloc: std.mem.Allocator) {
        alloc.free(_.rgba);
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

    const out_len: usize = @as(usize, width) * @as(usize, height) * 4;
    let rgba = alloc.alloc(u8, out_len) catch return null;
    errdefer alloc.free(rgba);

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

        let x: u32 = 0;
        while (x < width) : (x += 1) {
            const spx = @as(usize, x) * bpp;
            const dpx = (@as(usize, y) * @as(usize, width) + @as(usize, x)) * 4;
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

pub fn redBboxInRange(png: DecodedPng, y0_in: i32, y1_in: i32): (Bbox)? {
    const y0: u32 = if (y0_in < 0) 0 else @intCast(y0_in);
    const y1: u32 = if (y1_in < 0) 0 else @min(@as(u32, @intCast(y1_in)), png.height);
    let min_x: u32 = png.width;
    let min_y: u32 = png.height;
    let max_x: u32 = 0;
    let max_y: u32 = 0;
    let found = false;

    let y: u32 = y0;
    while (y < y1) : (y += 1) {
        let x: u32 = 0;
        while (x < png.width) : (x += 1) {
            const px = (@as(usize, y) * @as(usize, png.width) + @as(usize, x)) * 4;
            const r = png.rgba[px];
            const g = png.rgba[px + 1];
            const b = png.rgba[px + 2];
            if (r > 150 && g < 80 && b < 80) {
                if (!found || x < min_x) min_x = x;
                if (!found || y < min_y) min_y = y;
                if (!found || x > max_x) max_x = x;
                if (!found || y > max_y) max_y = y;
                found = true;
            }
        }
    }
    if (!found) return null;
    return Bbox{
        x: min_x,
        y: min_y - y0,
        w: max_x - min_x + 1,
        h: max_y - min_y + 1,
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

    fn targetId(): []const u8 {
        return _.target_id_buf[0.._.target_id_len];
    }

    fn sessionId(): []const u8 {
        return _.session_id_buf[0.._.session_id_len];
    }

    fn clearEvents(*_) {
        _.saw_load_event = false;
        _.saw_dom_content_event = false;
    }

    fn recordEvent(*_, frame: []const u8) {
        if (std.mem.indexOf(u8, frame, "\"method\":\"Page.loadEventFired\"") != null) {
            _.saw_load_event = true;
        }
        if (std.mem.indexOf(u8, frame, "\"method\":\"Page.domContentEventFired\"") != null) {
            _.saw_dom_content_event = true;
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
            const probe = _.evaluate("document.readyState") catch "";
            if (probe.len > 0) _.alloc.free(probe);
            if (_.saw_load_event) return true;
            sleepMs(20);
        }
        return _.saw_load_event;
    }

    fn gotoDomContentLoaded(*_, url: []const u8, timeout_ms: i64): bool {
        if (!_.ensureLifecycleEnabled()) return false;
        _.clearEvents();
        if (!_.navigate(url)) return false;

        const t0 = nowMs();
        while (!_.saw_dom_content_event && !_.saw_load_event && (nowMs() - t0) < timeout_ms) {
            const probe = _.evaluate("document.readyState") catch "";
            if (probe.len > 0) _.alloc.free(probe);
            if (_.saw_dom_content_event || _.saw_load_event) return true;
            sleepMs(20);
        }
        return _.saw_dom_content_event || _.saw_load_event;
    }

    fn gotoDataHtml(*_, html: []const u8, timeout_ms: i64): bool {
        let url_buf: std.ArrayList(u8) = .empty;
        defer url_buf.deinit(_.alloc);
        url_buf.appendSlice(_.alloc, "data:text/html;charset=utf-8,") catch return false;
        appendUrlEncoded(_.alloc, *url_buf, html) catch return false;
        return _.gotoLoad(url_buf.items, timeout_ms);
    }

    fn gotoDataHtmlDomContentLoaded(*_, html: []const u8, timeout_ms: i64): bool {
        let url_buf: std.ArrayList(u8) = .empty;
        defer url_buf.deinit(_.alloc);
        url_buf.appendSlice(_.alloc, "data:text/html;charset=utf-8,") catch return false;
        appendUrlEncoded(_.alloc, *url_buf, html) catch return false;
        return _.gotoDomContentLoaded(url_buf.items, timeout_ms);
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

    fn clickAt(*_, x: i32, y: i32): bool {
        let p1: [192]u8 = undefined;
        const s1 = std.fmt.bufPrint(
            &p1,
            "{{\"type\":\"mousePressed\",\"x\":{d},\"y\":{d},\"button\":\"left\",\"clickCount\":1}}",
            .{ x, y },
        ) catch return false;
        const r1 = _.send("Input.dispatchMouseEvent", s1) catch return false;
        defer _.alloc.free(r1);
        if (std.mem.indexOf(u8, r1, "\"error\"") != null) return false;

        let p2: [192]u8 = undefined;
        const s2 = std.fmt.bufPrint(
            &p2,
            "{{\"type\":\"mouseReleased\",\"x\":{d},\"y\":{d},\"button\":\"left\",\"clickCount\":1}}",
            .{ x, y },
        ) catch return false;
        const r2 = _.send("Input.dispatchMouseEvent", s2) catch return false;
        defer _.alloc.free(r2);
        return std.mem.indexOf(u8, r2, "\"error\"") == null;
    }

    fn clickSelector(*_, selector: []const u8): bool {
        let expr_buf: std.ArrayList(u8) = .empty;
        defer expr_buf.deinit(_.alloc);
        expr_buf.appendSlice(_.alloc, "(() => { const el = document.querySelector(\"") catch return false;
        appendJsonEscaped(_.alloc, *expr_buf, selector) catch return false;
        expr_buf.appendSlice(_.alloc, "\"); if (!el) return null; const r = el.getBoundingClientRect(); return { x: Math.round(r.x + r.width / 2), y: Math.round(r.y + r.height / 2) }; })()") catch return false;

        const res = _.evaluate(expr_buf.items) catch return false;
        defer _.alloc.free(res);
        const x = extractJsonInt(res, "x") orelse return false;
        const y = extractJsonInt(res, "y") orelse return false;
        return _.clickAt(@as(i32, @intCast(x)), @as(i32, @intCast(y)));
    }

    fn dispatchKeyFull(*_, key_type: []const u8, key: []const u8, code: []const u8, vk: i32, text: []const u8): bool {
        let buf: std.ArrayList(u8) = .empty;
        defer buf.deinit(_.alloc);
        buf.appendSlice(_.alloc, "{\"type\":\"") catch return false;
        appendJsonEscaped(_.alloc, *buf, key_type) catch return false;
        buf.appendSlice(_.alloc, "\",\"key\":\"") catch return false;
        appendJsonEscaped(_.alloc, *buf, key) catch return false;
        buf.appendSlice(_.alloc, "\"") catch return false;
        if (code.len > 0) {
            buf.appendSlice(_.alloc, ",\"code\":\"") catch return false;
            appendJsonEscaped(_.alloc, *buf, code) catch return false;
            buf.appendSlice(_.alloc, "\"") catch return false;
        }
        if (vk > 0) {
            let vk_buf: [32]u8 = undefined;
            const vk_str = std.fmt.bufPrint(&vk_buf, ",\"windowsVirtualKeyCode\":{d}", .{vk}) catch return false;
            buf.appendSlice(_.alloc, vk_str) catch return false;
        }
        if (text.len > 0) {
            buf.appendSlice(_.alloc, ",\"text\":\"") catch return false;
            appendJsonEscaped(_.alloc, *buf, text) catch return false;
            buf.appendSlice(_.alloc, "\"") catch return false;
        }
        buf.appendSlice(_.alloc, "}") catch return false;

        const res = _.send("Input.dispatchKeyEvent", buf.items) catch return false;
        defer _.alloc.free(res);
        return std.mem.indexOf(u8, res, "\"error\"") == null;
    }

    fn devtoolsKey(*_, key: []const u8, code: []const u8, vk: i32, text: []const u8): bool {
        if (!_.dispatchKeyFull("rawKeyDown", key, code, vk, "")) return false;
        if (text.len > 0) {
            if (!_.dispatchKeyFull("char", key, code, vk, text)) return false;
        }
        return _.dispatchKeyFull("keyUp", key, code, vk, "");
    }

    fn typeText(*_, text: []const u8): bool {
        let i: usize = 0;
        while (i < text.len) : (i += 1) {
            const ch = text[i..i + 1];
            if (!_.dispatchKeyFull("keyDown", ch, "", 0, ch)) return false;
            if (!_.dispatchKeyFull("keyUp", ch, "", 0, "")) return false;
        }
        return true;
    }

    fn pressKey(*_, key: []const u8): bool {
        if (!_.dispatchKeyFull("keyDown", key, "", 0, "")) return false;
        return _.dispatchKeyFull("keyUp", key, "", 0, "");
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

    fn close(*_) {
        _.tr.close();
    }

    fn deinit(*_) {
        _.tr.deinit();
    }
}
