import {
    CdpNativeWsTransport,
    CdpBrowserLaunchOptions,
    CdpFrameScanner,
} from "cap:cdp";

@c {
    struct Timespec {
        tv_sec: i64,
        tv_nsec: i64,
    }
    fn clock_gettime(clk_id: i32, tp: *Timespec): i32;
    fn fopen(path: [*:0]const u8, mode: [*:0]const u8): *!?;
    fn fread(ptr: [*]u8!, size: usize, nmemb: usize, stream: *!): usize;
    fn fclose(stream: *!): i32;
    fn nanosleep(req: *const Timespec, rem: *Timespec?): i32;
}

const SockAddrIn = extern struct {
    sin_family: u16 = 2,
    sin_port: u16 = 0,
    sin_addr: u32 = 0,
    sin_zero: [8]u8 = [0, 0, 0, 0, 0, 0, 0, 0],
};

fn htons(port: u16): u16 {
    return ((port & 0x00ff) << 8) | ((port & 0xff00) >> 8);
}

fn htonl(ip: u32): u32 {
    return ((ip & 0x000000ff) << 24) |
        ((ip & 0x0000ff00) << 8) |
        ((ip & 0x00ff0000) >> 8) |
        ((ip & 0xff000000) >> 24);
}

pub fn nowMs(): i64 {
    let ts = Timespec{ tv_sec: 0, tv_nsec: 0 };
    * = clock_gettime(1, *ts);
    return ts.tv_sec * 1000 + @divTrunc(ts.tv_nsec, 1_000_000);
}

pub fn sleepMs(ms: i64) {
    if (ms <= 0) return;
    const ts = Timespec{
        tv_sec: @divTrunc(ms, 1000),
        tv_nsec: @mod(ms, 1000) * 1_000_000,
    };
    * = nanosleep(&ts, null);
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
    const start = i;
    if (i < json.len && json[i] == '-') i += 1;
    while (i < json.len && json[i] >= '0' && json[i] <= '9') : (i += 1) {}
    if (i == start) return null;
    return std.fmt.parseInt(i64, json[start..i], 10) catch null;
}

pub fn containsIgnoreCase(haystack: []const u8, needle: []const u8): bool {
    if (needle.len == 0) return true;
    if (haystack.len < needle.len) return false;
    let i: usize = 0;
    while (i + needle.len <= haystack.len) : (i += 1) {
        if (std.ascii.eqlIgnoreCase(haystack[i .. i + needle.len], needle)) return true;
    }
    return false;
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

pub struct TargetSession {
    target_id_buf: [128]u8 = undefined,
    target_id_len: usize = 0,
    session_id_buf: [128]u8 = undefined,
    session_id_len: usize = 0,

    fn targetId(): []const u8 {
        return _.target_id_buf[0.._.target_id_len];
    }

    fn sessionId(): []const u8 {
        return _.session_id_buf[0.._.session_id_len];
    }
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
    events: std.ArrayList([]u8),
    pending_frames: std.ArrayList([]u8),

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
            events: .empty,
            pending_frames: .empty,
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

    fn createBrowserContext(*_): ([]u8)! {
        const res = _.sendRoot("Target.createBrowserContext", "{}")?;
        defer _.alloc.free(res);
        if (cid := extractJsonString(res, "browserContextId")) {
            return _.alloc.dupe(u8, cid);
        }
        return error.NoBrowserContextId;
    }

    fn disposeBrowserContext(*_, ctx_id: []const u8): bool {
        let params_buf: [256]u8 = undefined;
        const params = std.fmt.bufPrint(
            &params_buf,
            "{{\"browserContextId\":\"{s}\"}}",
            .{ctx_id},
        ) catch return false;
        const res = _.sendRoot("Target.disposeBrowserContext", params) catch return false;
        defer _.alloc.free(res);
        return std.mem.indexOf(u8, res, "\"error\"") == null;
    }

    fn createTargetInContext(*_, ctx_id: []const u8): TargetSession! {
        let params_buf: [512]u8 = undefined;
        const params = std.fmt.bufPrint(
            &params_buf,
            "{{\"url\":\"about:blank\",\"browserContextId\":\"{s}\"}}",
            .{ctx_id},
        )?;
        const create_res = _.sendRoot("Target.createTarget", params)?;
        defer _.alloc.free(create_res);

        let ts = TargetSession{};
        if (tid := extractJsonString(create_res, "targetId")) {
            const n = @min(tid.len, ts.target_id_buf.len);
            @memcpy(ts.target_id_buf[0..n], tid[0..n]);
            ts.target_id_len = n;
        } else {
            return error.NoTargetId;
        }

        let attach_buf: [256]u8 = undefined;
        const attach_params = std.fmt.bufPrint(
            &attach_buf,
            "{{\"targetId\":\"{s}\",\"flatten\":true}}",
            .{ts.targetId()},
        )?;
        const attach_res = _.sendRoot("Target.attachToTarget", attach_params)?;
        defer _.alloc.free(attach_res);
        if (sid := extractJsonString(attach_res, "sessionId")) {
            const n = @min(sid.len, ts.session_id_buf.len);
            @memcpy(ts.session_id_buf[0..n], sid[0..n]);
            ts.session_id_len = n;
        } else {
            return error.NoSessionId;
        }
        return ts;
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

    fn hasLifecycleEventOn(sid: []const u8, name: []const u8): bool {
        let pat_buf: [128]u8 = undefined;
        const pat = std.fmt.bufPrint(&pat_buf, "\"name\":\"{s}\"", .{name}) catch return false;
        let sid_buf: [160]u8 = undefined;
        const sid_pat = std.fmt.bufPrint(&sid_buf, "\"sessionId\":\"{s}\"", .{sid}) catch return false;
        for (ev of _.events.items) {
            if (std.mem.indexOf(u8, ev, "\"Page.lifecycleEvent\"") != null &&
                std.mem.indexOf(u8, ev, pat) != null &&
                (sid.len == 0 || std.mem.indexOf(u8, ev, sid_pat) != null))
            {
                return true;
            }
        }
        return false;
    }

    fn findContextIdByOrigin(origin: []const u8): i64? {
        let pat_buf: [256]u8 = undefined;
        const pat = std.fmt.bufPrint(&pat_buf, "\"origin\":\"{s}\"", .{origin}) catch return null;
        for (ev of _.events.items) {
            if (std.mem.indexOf(u8, ev, "\"Runtime.executionContextCreated\"") != null &&
                std.mem.indexOf(u8, ev, pat) != null)
            {
                if (id := extractJsonInt(ev, "id")) {
                    return id;
                }
            }
        }
        return null;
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
            if (_.events.items.len < 1024) {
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

    fn ensureLifecycleEnabledOn(*_, sid: []const u8): bool {
        const en = _.sendWithSession(sid, "Page.enable", "{}") catch return false;
        _.alloc.free(en);
        const lc = _.sendWithSession(sid, "Page.setLifecycleEventsEnabled", "{\"enabled\":true}") catch return false;
        _.alloc.free(lc);
        return true;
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

    fn navigateOn(*_, sid: []const u8, url: []const u8): bool {
        let buf: std.ArrayList(u8) = .empty;
        defer buf.deinit(_.alloc);
        buf.appendSlice(_.alloc, "{\"url\":\"") catch return false;
        appendJsonEscaped(_.alloc, *buf, url) catch return false;
        buf.appendSlice(_.alloc, "\"}") catch return false;

        const res = _.sendWithSession(sid, "Page.navigate", buf.items) catch return false;
        defer _.alloc.free(res);
        return std.mem.indexOf(u8, res, "\"error\"") == null &&
            std.mem.indexOf(u8, res, "\"errorText\"") == null;
    }

    fn gotoDomContentLoadedOn(*_, sid: []const u8, url: []const u8, timeout_ms: i64): bool {
        if (!_.ensureLifecycleEnabledOn(sid)) return false;
        if (!_.navigateOn(sid, url)) return false;

        const t0 = nowMs();
        while (!_.hasLifecycleEventOn(sid, "DOMContentLoaded") && (nowMs() - t0) < timeout_ms) {
            const probe = _.evaluateOn(sid, "document.readyState") catch "";
            if (probe.len > 0) _.alloc.free(probe);
            if (_.hasLifecycleEventOn(sid, "DOMContentLoaded")) return true;
            sleepMs(20);
        }
        return _.hasLifecycleEventOn(sid, "DOMContentLoaded");
    }

    fn gotoLoadOn(*_, sid: []const u8, url: []const u8, timeout_ms: i64): bool {
        if (!_.ensureLifecycleEnabledOn(sid)) return false;
        if (!_.navigateOn(sid, url)) return false;

        const t0 = nowMs();
        while (!_.hasLifecycleEventOn(sid, "load") && (nowMs() - t0) < timeout_ms) {
            const probe = _.evaluateOn(sid, "document.readyState") catch "";
            if (probe.len > 0) _.alloc.free(probe);
            if (_.hasLifecycleEventOn(sid, "load")) return true;
            sleepMs(20);
        }
        return _.hasLifecycleEventOn(sid, "load");
    }

    fn evaluateOn(*_, sid: []const u8, expr: []const u8): ([]u8)! {
        let buf: std.ArrayList(u8) = .empty;
        defer buf.deinit(_.alloc);
        buf.appendSlice(_.alloc, "{\"expression\":\"")?;
        appendJsonEscaped(_.alloc, *buf, expr)?;
        buf.appendSlice(_.alloc, "\",\"returnByValue\":true,\"awaitPromise\":true}")?;
        return _.sendWithSession(sid, "Runtime.evaluate", buf.items);
    }

    fn evaluateInContext(*_, sid: []const u8, ctx_id: i64, expr: []const u8): ([]u8)! {
        let buf: std.ArrayList(u8) = .empty;
        defer buf.deinit(_.alloc);
        let cid_buf: [32]u8 = undefined;
        const cid_str = std.fmt.bufPrint(&cid_buf, "{d}", .{ctx_id})?;
        buf.appendSlice(_.alloc, "{\"contextId\":")?;
        buf.appendSlice(_.alloc, cid_str)?;
        buf.appendSlice(_.alloc, ",\"expression\":\"")?;
        appendJsonEscaped(_.alloc, *buf, expr)?;
        buf.appendSlice(_.alloc, "\",\"returnByValue\":true,\"awaitPromise\":true}")?;
        return _.sendWithSession(sid, "Runtime.evaluate", buf.items);
    }

    fn evaluate(*_, expr: []const u8): ([]u8)! {
        return _.evaluateOn(_.sessionId(), expr);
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

pub struct WsFrameEvent {
    kind: u8 = 0, // 0 = none, 1 = text, 2 = close
    text: ([]u8)? = null,
    close_code: u16 = 0,
    reason_buf: [256]u8 = undefined,
    reason_len: usize = 0,

    fn reason(): []const u8 {
        return _.reason_buf[0.._.reason_len];
    }
}

pub struct RawWsSession {
    alloc: std.mem.Allocator,
    fd: i32 = -1,
    rx_buf: std.ArrayList(u8),

    static fn connect(alloc: std.mem.Allocator, port: u16, path_and_query: []const u8): RawWsSession! {
        const fd = std.c.socket(2, 1, 0);
        if (fd < 0) return error.ConnectFailed;
        errdefer { * = std.c.close(fd); }

        let addr = SockAddrIn{
            sin_family: 2,
            sin_port: htons(port),
            sin_addr: htonl(0x7f000001),
        };
        const sa_ptr: *const std.c.sockaddr = unsafe { @ptrCast(&addr) };
        if (std.c.connect(fd, sa_ptr, 16) < 0) {
            return error.ConnectFailed;
        }

        const req = std.fmt.allocPrint(
            alloc,
            "GET {s} HTTP/1.1\r\n" ++
            "Host: 127.0.0.1:{d}\r\n" ++
            "Upgrade: websocket\r\n" ++
            "Connection: Upgrade\r\n" ++
            "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\n" ++
            "Sec-WebSocket-Version: 13\r\n\r\n",
            .{ path_and_query, port },
        )?;
        defer alloc.free(req);

        let sent: usize = 0;
        while (sent < req.len) {
            const n = std.c.send(fd, req.ptr + sent, req.len - sent, 0);
            if (n <= 0) return error.SendFailed;
            sent += n as usize;
        }

        let rx: std.ArrayList(u8) = .empty;
        errdefer rx.deinit(alloc);
        let tmp: [1024]u8 = undefined;
        let hdr_end_pos: usize = 0;
        let got_hdr = false;
        const t0 = nowMs();
        while (!got_hdr && (nowMs() - t0) < 5000) {
            const n = std.c.recv(fd, &tmp, tmp.len, 0x40);
            if (n > 0) {
                rx.appendSlice(alloc, tmp[0..(n as usize)])?;
                if (pos := std.mem.indexOf(u8, rx.items, "\r\n\r\n")) {
                    hdr_end_pos = pos + 4;
                    got_hdr = true;
                    break;
                }
            } else if (n == 0) {
                return error.HandshakeEof;
            } else {
                sleepMs(10);
            }
        }
        if (!got_hdr) return error.HandshakeTimeout;
        if (std.mem.indexOf(u8, rx.items[0..hdr_end_pos], "101") == null) {
            return error.HandshakeRejected;
        }

        const leftover = rx.items.len - hdr_end_pos;
        if (leftover > 0) {
            let idx: usize = 0;
            while (idx < leftover) : (idx += 1) {
                rx.items[idx] = rx.items[hdr_end_pos + idx];
            }
            rx.shrinkRetainingCapacity(leftover);
        } else {
            rx.clearRetainingCapacity();
        }

        return RawWsSession{
            alloc: alloc,
            fd: fd,
            rx_buf: rx,
        };
    }

    fn sendText(*_, payload: []const u8): bool {
        if (_.fd < 0) return false;
        let header: [14]u8 = undefined;
        let hlen: usize = 0;
        header[0] = 0x81;
        if (payload.len <= 125) {
            header[1] = 0x80 | (payload.len as u8);
            hlen = 2;
        } else if (payload.len <= 65535) {
            header[1] = 0x80 | 126;
            header[2] = ((payload.len >> 8) & 0xff) as u8;
            header[3] = (payload.len & 0xff) as u8;
            hlen = 4;
        } else {
            return false;
        }
        let mask: [4]u8 = [0x12, 0x34, 0x56, 0x78];
        @memcpy(header[hlen .. hlen + 4], &mask);
        hlen += 4;

        let frame = _.alloc.alloc(u8, hlen + payload.len) catch return false;
        defer _.alloc.free(frame);
        @memcpy(frame[0..hlen], header[0..hlen]);
        let i: usize = 0;
        while (i < payload.len) : (i += 1) {
            frame[hlen + i] = payload[i] ^ mask[i & 3];
        }

        let sent: usize = 0;
        while (sent < frame.len) {
            const n = std.c.send(_.fd, frame.ptr + sent, frame.len - sent, 0);
            if (n <= 0) return false;
            sent += n as usize;
        }
        return true;
    }

    fn pollFrame(*_): WsFrameEvent {
        if (_.fd < 0) return WsFrameEvent{ kind: 2 };
        let tmp: [2048]u8 = undefined;
        let eof = false;
        while (true) {
            const n = std.c.recv(_.fd, &tmp, tmp.len, 0x40);
            if (n > 0) {
                _.rx_buf.appendSlice(_.alloc, tmp[0..(n as usize)]) catch return WsFrameEvent{ kind: 0 };
                continue;
            }
            if (n == 0) {
                eof = true;
            }
            break;
        }

        while (_.rx_buf.items.len >= 2) {
            const b0 = _.rx_buf.items[0];
            const b1 = _.rx_buf.items[1];
            const opcode = b0 & 0x0f;
            const masked = (b1 & 0x80) != 0;
            let plen: usize = (b1 & 0x7f) as usize;
            let off: usize = 2;

            if (plen == 126) {
                if (_.rx_buf.items.len < 4) break;
                plen = ((_.rx_buf.items[2] as usize) << 8) | (_.rx_buf.items[3] as usize);
                off = 4;
            } else if (plen == 127) {
                if (_.rx_buf.items.len < 10) break;
                plen = 0;
                let k: usize = 0;
                while (k < 8) : (k += 1) {
                    plen = (plen << 8) | (_.rx_buf.items[2 + k] as usize);
                }
                off = 10;
            }
            if (masked) off += 4;
            if (_.rx_buf.items.len < off + plen) break;

            const total = off + plen;
            let ev = WsFrameEvent{ kind: 0 };
            if (opcode == 0x8) {
                ev.kind = 2;
                const payload = _.rx_buf.items[off..total];
                if (payload.len >= 2) {
                    ev.close_code = ((payload[0] as u16) << 8) | (payload[1] as u16);
                    const r = payload[2..];
                    const rn = @min(r.len, ev.reason_buf.len);
                    @memcpy(ev.reason_buf[0..rn], r[0..rn]);
                    ev.reason_len = rn;
                }
            } else if (opcode == 0x1) {
                ev.kind = 1;
                ev.text = _.alloc.dupe(u8, _.rx_buf.items[off..total]) catch null;
            }

            const rem = _.rx_buf.items.len - total;
            if (rem > 0) {
                let i: usize = 0;
                while (i < rem) : (i += 1) {
                    _.rx_buf.items[i] = _.rx_buf.items[total + i];
                }
            }
            _.rx_buf.shrinkRetainingCapacity(rem);

            if (ev.kind != 0) return ev;
        }
        if (eof) return WsFrameEvent{ kind: 2 };
        return WsFrameEvent{ kind: 0 };
    }

    fn deinit(*_) {
        if (_.fd >= 0) {
            * = std.c.close(_.fd);
            _.fd = -1;
        }
        _.rx_buf.deinit(_.alloc);
    }
}
