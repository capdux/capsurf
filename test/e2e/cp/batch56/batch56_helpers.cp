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
    fn usleep(usec: u32): i32;
    fn fopen(path: [*:0]const u8, mode: [*:0]const u8): *!?;
    fn fread(ptr: [*]u8!, size: usize, nmemb: usize, stream: *!): usize;
    fn fclose(stream: *!): i32;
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

pub struct DecodedPng {
    width: u32,
    height: u32,
    data: []u8,

    fn deinit(alloc: std.mem.Allocator) {
        alloc.free(_.data);
    }

    fn isGreenAt(x: u32, y: u32): bool {
        if (x >= _.width || y >= _.height) return false;
        const idx = (@as(usize, y) * @as(usize, _.width) + @as(usize, x)) * 4;
        if (idx + 2 >= _.data.len) return false;
        const r = _.data[idx];
        const g = _.data[idx + 1];
        const b = _.data[idx + 2];
        return r < 40 && g > 100 && b < 40;
    }

    fn isRedAt(x: u32, y: u32): bool {
        if (x >= _.width || y >= _.height) return false;
        const idx = (@as(usize, y) * @as(usize, _.width) + @as(usize, x)) * 4;
        if (idx + 2 >= _.data.len) return false;
        const r = _.data[idx];
        const g = _.data[idx + 1];
        const b = _.data[idx + 2];
        return r > 200 && g < 40 && b < 40;
    }

    fn bboxColor(y0: u32, y1: u32, is_green: bool): Bbox? {
        let min_x: u32 = _.width;
        let min_y: u32 = _.height;
        let max_x: i64 = -1;
        let max_y: i64 = -1;
        const y_end = @min(y1, _.height);
        let y = y0;
        while (y < y_end) : (y += 1) {
            let x: u32 = 0;
            while (x < _.width) : (x += 1) {
                const matched = if (is_green) _.isGreenAt(x, y) else _.isRedAt(x, y);
                if (matched) {
                    if (x < min_x) min_x = x;
                    if (@as(i64, x) > max_x) max_x = @as(i64, x);
                    if (y < min_y) min_y = y;
                    if (@as(i64, y) > max_y) max_y = @as(i64, y);
                }
            }
        }
        if (max_x < 0) return null;
        return Bbox{
            x: min_x,
            y: min_y - y0,
            w: @as(u32, @intCast(max_x)) - min_x + 1,
            h: @as(u32, @intCast(max_y)) - min_y + 1,
        };
    }

    fn bboxGreen(y0: u32, y1: u32): Bbox? {
        return _.bboxColor(y0, y1, true);
    }

    fn bboxRed(y0: u32, y1: u32): Bbox? {
        return _.bboxColor(y0, y1, false);
    }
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

    let out = alloc.alloc(u8, @as(usize, width) * @as(usize, height) * 4) catch return null;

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
            const s = @as(usize, x) * bpp;
            const d = (@as(usize, y) * @as(usize, width) + @as(usize, x)) * 4;
            out[d] = line[s];
            out[d + 1] = line[s + 1];
            out[d + 2] = line[s + 2];
            out[d + 3] = if (bpp == 4) line[s + 3] else 255;
        }
        @memcpy(prev, line);
    }

    return DecodedPng{
        width: width,
        height: height,
        data: out,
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
    events: std.ArrayList([]u8),
    pending_frames: std.ArrayList([]u8),
    lifecycle_enabled: bool = false,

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
            events: .empty,
            pending_frames: .empty,
            lifecycle_enabled: false,
        };

        client.attachFreshTarget()?;
        return client;
    }

    fn attachFreshTarget(*_)! {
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
        _.lifecycle_enabled = false;
    }

    fn resetTarget(*_): bool {
        if (_.target_id_len > 0) {
            let close_buf: [256]u8 = undefined;
            const close_params = std.fmt.bufPrint(
                &close_buf,
                "{{\"targetId\":\"{s}\"}}",
                .{_.targetId()},
            ) catch return false;
            const close_res = _.sendRoot("Target.closeTarget", close_params) catch "";
            if (close_res.len > 0) _.alloc.free(close_res);
        }
        _.clearEvents();
        _.attachFreshTarget() catch return false;
        return true;
    }

    fn targetId(): []const u8 {
        return _.target_id_buf[0.._.target_id_len];
    }

    fn sessionId(): []const u8 {
        return _.session_id_buf[0.._.session_id_len];
    }

    fn clearEvents(*_) {
        for (ev of _.events.items) {
            _.alloc.free(ev);
        }
        _.events.clearRetainingCapacity();
    }

    fn hasLifecycleEvent(name: []const u8): bool {
        let pat_buf: [128]u8 = undefined;
        const pat = std.fmt.bufPrint(&pat_buf, "\"name\":\"{s}\"", .{name}) catch return false;
        for (ev of _.events.items) {
            if (std.mem.indexOf(u8, ev, "\"Page.lifecycleEvent\"") != null &&
                std.mem.indexOf(u8, ev, pat) != null)
            {
                return true;
            }
        }
        return false;
    }

    fn hasDomContentLoadedEvent(): bool {
        return _.hasLifecycleEvent("DOMContentLoaded");
    }

    fn hasLoadEvent(): bool {
        return _.hasLifecycleEvent("load");
    }

    fn hasEventContaining(needle1: []const u8, needle2: []const u8): bool {
        for (ev of _.events.items) {
            if (std.mem.indexOf(u8, ev, needle1) != null &&
                std.mem.indexOf(u8, ev, needle2) != null)
            {
                return true;
            }
        }
        return false;
    }

    fn sendAsync(*_, sid: []const u8, method: []const u8, params_json: []const u8): i64! {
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
        return msg_id;
    }

    fn recvById(*_, target_id: i64, max_tries: usize): ([]u8)! {
        let i: usize = 0;
        while (i < _.pending_frames.items.len) : (i += 1) {
            const frame = _.pending_frames.items[i];
            if (rid_str := CdpFrameScanner.extractTopLevelField(frame, "id", true)) {
                if (rid := CdpFrameScanner.parseFastI64(rid_str)) {
                    if (rid == target_id) {
                        * = _.pending_frames.orderedRemove(i);
                        return frame;
                    }
                }
            }
        }

        let tries: usize = 0;
        while (tries < max_tries) : (tries += 1) {
            const frame = _.tr.recvTextFrame() orelse return error.RecvFailed;
            if (rid_str := CdpFrameScanner.extractTopLevelField(frame, "id", true)) {
                if (rid := CdpFrameScanner.parseFastI64(rid_str)) {
                    if (rid == target_id) {
                        return frame;
                    }
                    _.pending_frames.append(_.alloc, frame) catch _.alloc.free(frame);
                    continue;
                }
            }
            if (_.events.items.len < 512) {
                _.events.append(_.alloc, frame) catch _.alloc.free(frame);
            } else {
                _.alloc.free(frame);
            }
        }
        return error.Timeout;
    }

    fn sendRoot(*_, method: []const u8, params_json: []const u8): ([]u8)! {
        return _.sendWithSession("", method, params_json);
    }

    fn send(*_, method: []const u8, params_json: []const u8): ([]u8)! {
        return _.sendWithSession(_.sessionId(), method, params_json);
    }

    fn sendWithSession(*_, sid: []const u8, method: []const u8, params_json: []const u8): ([]u8)! {
        const msg_id = _.sendAsync(sid, method, params_json)?;
        return _.recvById(msg_id, 512);
    }

    fn ensureLifecycleEnabled(*_): bool {
        if (_.lifecycle_enabled) return true;
        const en = _.send("Page.enable", "{}") catch return false;
        _.alloc.free(en);
        const lc = _.send("Page.setLifecycleEventsEnabled", "{\"enabled\":true}") catch return false;
        _.alloc.free(lc);
        _.lifecycle_enabled = true;
        return true;
    }

    fn enableRuntime(*_): bool {
        const res = _.send("Runtime.enable", "{}") catch return false;
        defer _.alloc.free(res);
        return std.mem.indexOf(u8, res, "\"error\"") == null;
    }

    fn enableNetwork(*_): bool {
        const res = _.send("Network.enable", "{}") catch return false;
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

    fn gotoDomContentLoaded(*_, url: []const u8, timeout_ms: i64): bool {
        if (!_.ensureLifecycleEnabled()) return false;
        _.clearEvents();
        if (!_.navigate(url)) return false;

        const t0 = nowMs();
        while (!_.hasDomContentLoadedEvent() && !_.hasLoadEvent() && (nowMs() - t0) < timeout_ms) {
            const probe = _.evaluate("document.readyState") catch "";
            if (probe.len > 0) _.alloc.free(probe);
            if (_.hasDomContentLoadedEvent() || _.hasLoadEvent()) return true;
            sleepMs(20);
        }
        return _.hasDomContentLoadedEvent() || _.hasLoadEvent();
    }

    fn gotoLoad(*_, url: []const u8, timeout_ms: i64): bool {
        if (!_.ensureLifecycleEnabled()) return false;
        _.clearEvents();
        if (!_.navigate(url)) return false;

        const t0 = nowMs();
        while (!_.hasLoadEvent() && (nowMs() - t0) < timeout_ms) {
            const probe = _.evaluate("document.readyState") catch "";
            if (probe.len > 0) _.alloc.free(probe);
            if (_.hasLoadEvent()) return true;
            sleepMs(20);
        }
        return _.hasLoadEvent();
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

    fn close(*_) {
        _.tr.close();
    }

    fn deinit(*_) {
        _.clearEvents();
        _.events.deinit(_.alloc);
        for (f of _.pending_frames.items) {
            _.alloc.free(f);
        }
        _.pending_frames.deinit(_.alloc);
        _.tr.deinit();
    }
}
