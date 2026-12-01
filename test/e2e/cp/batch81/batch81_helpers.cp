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
    fn usleep(usec: u32): i32;
}

pub fn sleepMs(ms: u32) {
    * = usleep(ms * 1000);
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
    if (bind(sfd, &addr, @sizeOf(SockAddrIn)) < 0 || listen(sfd, 32) < 0) {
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

pub fn readLocalFileAlloc(alloc: std.mem.Allocator, path: []const u8): ([]u8)? {
    if (path.len == 0 || path.len >= 512) return null;
    let cpath: [512]u8 = undefined;
    @memcpy(cpath[0..path.len], path);
    cpath[path.len] = 0;
    const fp = unsafe { fopen(@ptrCast(&cpath), "rb") } orelse return null;
    defer * = fclose(fp);
    let out: std.ArrayList(u8) = .empty;
    errdefer out.deinit(alloc);
    let buf: [8192]u8 = undefined;
    while (true) {
        const n = fread(&buf, 1, buf.len, fp);
        if (n == 0) break;
        out.appendSlice(alloc, buf[0..n]) catch return null;
    }
    return out.toOwnedSlice(alloc) catch return null;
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

pub fn extractJsonNumber(json: []const u8, key: []const u8): f64? {
    let pat_buf: [128]u8 = undefined;
    const pat = std.fmt.bufPrint(&pat_buf, "\"{s}\":", .{key}) catch return null;
    const pos = std.mem.indexOf(u8, json, pat) orelse return null;
    let start = pos + pat.len;
    while (start < json.len && (json[start] == ' ' || json[start] == '\t')) : (start += 1) {}
    let end = start;
    while (end < json.len) : (end += 1) {
        const ch = json[end];
        if ((ch >= '0' && ch <= '9') || ch == '.' || ch == '-' || ch == '+' || ch == 'e' || ch == 'E') {
            continue;
        }
        break;
    }
    if (end == start) return null;
    return std.fmt.parseFloat(f64, json[start..end]) catch null;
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

pub struct CdpClient {
    alloc: std.mem.Allocator,
    tr: CdpNativeWsTransport,
    next_id: i64 = 1,
    target_id_buf: [128]u8 = undefined,
    target_id_len: usize = 0,
    session_id_buf: [128]u8 = undefined,
    session_id_len: usize = 0,
    capture_events: bool = false,
    events: std.ArrayList([]u8) = .empty,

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
            capture_events: false,
            events: .empty,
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

    fn setCaptureEvents(*_, enable: bool) {
        _.capture_events = enable;
    }

    fn clearEvents(*_) {
        for (ev of _.events.items) {
            _.alloc.free(ev);
        }
        _.events.clearRetainingCapacity();
    }

    fn sendRoot(*_, method: []const u8, params_json: []const u8): ([]u8)! {
        return _.sendWithSession("", method, params_json);
    }

    fn send(*_, method: []const u8, params_json: []const u8): ([]u8)! {
        return _.sendWithSession(_.sessionId(), method, params_json);
    }

    fn sendRaw(*_, sid: []const u8, method: []const u8, params_json: []const u8): i64! {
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

    fn sendWithSession(*_, sid: []const u8, method: []const u8, params_json: []const u8): ([]u8)! {
        const msg_id = _.sendRaw(sid, method, params_json)?;

        let tries: usize = 0;
        while (tries < 4096) : (tries += 1) {
            const frame = _.tr.recvTextFrame() orelse return error.RecvFailed;
            if (rid_str := CdpFrameScanner.extractTopLevelField(frame, "id", true)) {
                if (rid := CdpFrameScanner.parseFastI64(rid_str)) {
                    if (rid == msg_id) {
                        return frame;
                    }
                }
            }
            if (_.capture_events) {
                _.events.append(_.alloc, frame) catch {
                    _.alloc.free(frame);
                };
            } else {
                _.alloc.free(frame);
            }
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

    fn setDataContent(*_, html: []const u8): bool {
        let url_buf: std.ArrayList(u8) = .empty;
        defer url_buf.deinit(_.alloc);
        url_buf.appendSlice(_.alloc, "data:text/html;charset=utf-8,") catch return false;
        const hex = "0123456789ABCDEF";
        for (c of html) {
            const is_unreserved = (c >= 'A' && c <= 'Z') ||
                (c >= 'a' && c <= 'z') ||
                (c >= '0' && c <= '9') ||
                c == '-' || c == '_' || c == '.' || c == '~';
            if (is_unreserved) {
                url_buf.append(_.alloc, c) catch return false;
            } else {
                let enc: [3]u8 = [ '%', hex[(c >> 4) & 0x0F], hex[c & 0x0F] ];
                url_buf.appendSlice(_.alloc, &enc) catch return false;
            }
        }
        return _.gotoLoad(url_buf.items, 15000);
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
        if (!_.navigate(url)) return false;
        return _.waitForEvalTrue("document.readyState === 'complete'", timeout_ms);
    }

    fn gotoDomContentLoaded(*_, url: []const u8, timeout_ms: i64): bool {
        if (!_.navigate(url)) return false;
        return _.waitForEvalTrue(
            "document.readyState === 'interactive' || document.readyState === 'complete'",
            timeout_ms,
        );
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
        _.clearEvents();
        _.tr.close();
    }

    fn deinit(*_) {
        _.clearEvents();
        _.events.deinit(_.alloc);
        _.tr.deinit();
    }
}
