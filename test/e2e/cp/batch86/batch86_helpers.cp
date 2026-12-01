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
    if (i >= json.len) return null;
    let end = i;
    if (json[end] == '-') end += 1;
    while (end < json.len && json[end] >= '0' && json[end] <= '9') : (end += 1) {}
    if (end == i) return null;
    return std.fmt.parseInt(i64, json[i..end], 10) catch null;
}

pub fn containsIgnoreCase(haystack: []const u8, needle: []const u8): bool {
    if (needle.len == 0) return true;
    if (haystack.len < needle.len) return false;
    let i: usize = 0;
    while (i + needle.len <= haystack.len) : (i += 1) {
        if (std.ascii.eqlIgnoreCase(haystack[i .. i + needle.len], needle)) {
            return true;
        }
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

    fn navigateRaw(*_, url: []const u8): ([]u8)! {
        let buf: std.ArrayList(u8) = .empty;
        defer buf.deinit(_.alloc);
        buf.appendSlice(_.alloc, "{\"url\":\"")?;
        appendJsonEscaped(_.alloc, *buf, url)?;
        buf.appendSlice(_.alloc, "\"}")?;
        return _.send("Page.navigate", buf.items);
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

    fn gotoDomContentLoaded(*_, url: []const u8, timeout_ms: i64): bool {
        const sid = _.sessionId();
        _.clearEvents();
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

    fn gotoLoad(*_, url: []const u8, timeout_ms: i64): bool {
        const sid = _.sessionId();
        _.clearEvents();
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
