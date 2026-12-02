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
    fn nanosleep(req: *const Timespec, rem: *Timespec?): i32;
    fn fopen(path: [*:0]const u8, mode: [*:0]const u8): *!?;
    fn fread(ptr: [*]u8!, size: usize, nmemb: usize, stream: *!): usize;
    fn fclose(stream: *!): i32;
}

pub fn nowMs(): i64 {
    let ts = Timespec{ tv_sec: 0, tv_nsec: 0 };
    * = clock_gettime(1, *ts);
    return ts.tv_sec * 1000 + @divTrunc(ts.tv_nsec, 1_000_000);
}

pub fn sleepMs(ms: i64) {
    if (ms <= 0) return;
    const req = Timespec{
        tv_sec: @divTrunc(ms, 1000),
        tv_nsec: @rem(ms, 1000) * 1_000_000,
    };
    * = nanosleep(&req, null);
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

pub fn unescapeJsonString(alloc: std.mem.Allocator, s: []const u8): ([]u8)! {
    let out: std.ArrayList(u8) = .empty;
    errdefer out.deinit(alloc);
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        if (s[i] == '\\' && i + 1 < s.len) {
            const nxt = s[i + 1];
            if (nxt == '"') {
                out.append(alloc, '"')?;
                i += 1;
                continue;
            } else if (nxt == '\\') {
                out.append(alloc, '\\')?;
                i += 1;
                continue;
            } else if (nxt == 'n') {
                out.append(alloc, '\n')?;
                i += 1;
                continue;
            } else if (nxt == 'r') {
                out.append(alloc, '\r')?;
                i += 1;
                continue;
            } else if (nxt == 't') {
                out.append(alloc, '\t')?;
                i += 1;
                continue;
            } else if (nxt == '/') {
                out.append(alloc, '/')?;
                i += 1;
                continue;
            }
        }
        out.append(alloc, s[i])?;
    }
    return out.toOwnedSlice(alloc);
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
    fetch_mode: u8 = 0,
    pending_frames: std.ArrayList([]u8) = .empty,
    events: std.ArrayList([]u8) = .empty,

    static fn launch(alloc: std.mem.Allocator, port: u16, dir: []const u8): CdpClient! {
        return CdpClient.launchWithArgs(alloc, port, dir, &.{});
    }

    static fn launchWithArgs(alloc: std.mem.Allocator, port: u16, dir: []const u8, extra_args: []const []const u8): CdpClient! {
        let tr = CdpNativeWsTransport.init(alloc);
        errdefer tr.deinit();

        const opts = CdpBrowserLaunchOptions{
            headless: true,
            executable_path: "/data/dev/capsurf/bin_dev/main",
            remote_debugging_port: port,
            user_data_dir: dir,
            args: extra_args,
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
            fetch_mode: 0,
            pending_frames: .empty,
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

    fn clearEvents(*_) {
        _.saw_load_event = false;
        _.saw_dom_content_event = false;
        for (ev of _.events.items) {
            _.alloc.free(ev);
        }
        _.events.clearRetainingCapacity();
    }

    fn recordEvent(*_, frame: []const u8) {
        if (std.mem.indexOf(u8, frame, "\"method\":\"Page.loadEventFired\"") != null) {
            _.saw_load_event = true;
        }
        if (std.mem.indexOf(u8, frame, "\"method\":\"Page.domContentEventFired\"") != null) {
            _.saw_dom_content_event = true;
        }
    }

    fn handleFetchPaused(*_, frame: []const u8) {
        if (_.fetch_mode == 0) return;
        const req_id = extractJsonString(frame, "requestId") orelse return;
        const url = extractJsonString(frame, "url") orelse "";
        let buf: std.ArrayList(u8) = .empty;
        defer buf.deinit(_.alloc);

        if (_.fetch_mode == 1 && std.mem.endsWith(u8, url, "/echo-headers.json")) {
            buf.appendSlice(_.alloc, "{\"requestId\":\"") catch return;
            appendJsonEscaped(_.alloc, *buf, req_id) catch return;
            buf.appendSlice(_.alloc, "\",\"headers\":[{\"name\":\"x-client\",\"value\":\"1\"}]}") catch return;
        } else if (_.fetch_mode == 2 && std.mem.endsWith(u8, url, "/reroute-me.json")) {
            buf.appendSlice(_.alloc, "{\"requestId\":\"") catch return;
            appendJsonEscaped(_.alloc, *buf, req_id) catch return;
            buf.appendSlice(_.alloc, "\",\"url\":\"https://ks-other.invalid/__fixtures/echo-headers.json\"}") catch return;
        } else {
            buf.appendSlice(_.alloc, "{\"requestId\":\"") catch return;
            appendJsonEscaped(_.alloc, *buf, req_id) catch return;
            buf.appendSlice(_.alloc, "\"}") catch return;
        }
        * = _.sendAsync(_.sessionId(), "Fetch.continueRequest", buf.items) catch 0;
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
            _.recordEvent(frame);
            if (_.fetch_mode > 0 && std.mem.indexOf(u8, frame, "\"Fetch.requestPaused\"") != null) {
                _.handleFetchPaused(frame);
                _.alloc.free(frame);
                continue;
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
        return _.recvById(msg_id, 1024);
    }

    fn sendOk(*_, method: []const u8, params_json: []const u8): bool {
        const res = _.sendWithSession(_.sessionId(), method, params_json) catch return false;
        defer _.alloc.free(res);
        return std.mem.indexOf(u8, res, "\"error\"") == null;
    }

    fn sendOkWithSession(*_, sid: []const u8, method: []const u8, params_json: []const u8): bool {
        const res = _.sendWithSession(sid, method, params_json) catch return false;
        defer _.alloc.free(res);
        return std.mem.indexOf(u8, res, "\"error\"") == null;
    }

    fn attachNewSession(*_): ([]u8)? {
        let attach_buf: [256]u8 = undefined;
        const attach_params = std.fmt.bufPrint(
            &attach_buf,
            "{{\"targetId\":\"{s}\",\"flatten\":true}}",
            .{_.targetId()},
        ) catch return null;
        const attach_res = _.sendRoot("Target.attachToTarget", attach_params) catch return null;
        defer _.alloc.free(attach_res);
        const sid = extractJsonString(attach_res, "sessionId") orelse return null;
        return _.alloc.dupe(u8, sid) catch null;
    }

    fn detachSession(*_, sid: []const u8): bool {
        let buf: [256]u8 = undefined;
        const params = std.fmt.bufPrint(&buf, "{{\"sessionId\":\"{s}\"}}", .{sid}) catch return false;
        const res = _.sendRoot("Target.detachFromTarget", params) catch return false;
        defer _.alloc.free(res);
        return std.mem.indexOf(u8, res, "\"error\"") == null;
    }

    fn resetTarget(*_): bool {
        _.clearEvents();
        _.fetch_mode = 0;
        if (_.target_id_len > 0) {
            let close_buf: [256]u8 = undefined;
            const close_params = std.fmt.bufPrint(
                &close_buf,
                "{{\"targetId\":\"{s}\"}}",
                .{_.targetId()},
            ) catch "";
            if (close_params.len > 0) {
                const cres = _.sendRoot("Target.closeTarget", close_params) catch "";
                if (cres.len > 0) _.alloc.free(cres);
            }
        }
        _.target_id_len = 0;
        _.session_id_len = 0;
        _.lifecycle_enabled = false;

        const create_res = _.sendRoot("Target.createTarget", "{\"url\":\"about:blank\"}") catch return false;
        defer _.alloc.free(create_res);
        if (tid := extractJsonString(create_res, "targetId")) {
            const n = @min(tid.len, _.target_id_buf.len);
            @memcpy(_.target_id_buf[0..n], tid[0..n]);
            _.target_id_len = n;
        } else {
            return false;
        }

        let attach_buf: [256]u8 = undefined;
        const attach_params = std.fmt.bufPrint(
            &attach_buf,
            "{{\"targetId\":\"{s}\",\"flatten\":true}}",
            .{_.targetId()},
        ) catch return false;
        const attach_res = _.sendRoot("Target.attachToTarget", attach_params) catch return false;
        defer _.alloc.free(attach_res);
        if (sid := extractJsonString(attach_res, "sessionId")) {
            const n = @min(sid.len, _.session_id_buf.len);
            @memcpy(_.session_id_buf[0..n], sid[0..n]);
            _.session_id_len = n;
        } else {
            return false;
        }
        return true;
    }

    fn pumpEvents(*_) {
        const probe = _.evaluate("1") catch "";
        if (probe.len > 0) _.alloc.free(probe);
    }

    fn hasEventContaining(method: []const u8, needle: []const u8): bool {
        for (ev of _.events.items) {
            if (std.mem.indexOf(u8, ev, method) != null &&
                (needle.len == 0 || std.mem.indexOf(u8, ev, needle) != null))
            {
                return true;
            }
        }
        return false;
    }

    fn hasEventForSession(sid: []const u8, method: []const u8, needle: []const u8): bool {
        let sid_buf: [192]u8 = undefined;
        const sid_pat = std.fmt.bufPrint(&sid_buf, "\"sessionId\":\"{s}\"", .{sid}) catch return false;
        for (ev of _.events.items) {
            if (std.mem.indexOf(u8, ev, sid_pat) != null &&
                std.mem.indexOf(u8, ev, method) != null &&
                (needle.len == 0 || std.mem.indexOf(u8, ev, needle) != null))
            {
                return true;
            }
        }
        return false;
    }

    fn countEventsForSession(sid: []const u8, method: []const u8, needle: []const u8): u32 {
        let sid_buf: [192]u8 = undefined;
        const sid_pat = std.fmt.bufPrint(&sid_buf, "\"sessionId\":\"{s}\"", .{sid}) catch return 0;
        let count: u32 = 0;
        for (ev of _.events.items) {
            if (std.mem.indexOf(u8, ev, sid_pat) != null &&
                std.mem.indexOf(u8, ev, method) != null &&
                (needle.len == 0 || std.mem.indexOf(u8, ev, needle) != null))
            {
                count += 1;
            }
        }
        return count;
    }

    fn findEventForSession(sid: []const u8, method: []const u8, needle: []const u8): ([]const u8)? {
        let sid_buf: [192]u8 = undefined;
        const sid_pat = std.fmt.bufPrint(&sid_buf, "\"sessionId\":\"{s}\"", .{sid}) catch return null;
        for (ev of _.events.items) {
            if (std.mem.indexOf(u8, ev, sid_pat) != null &&
                std.mem.indexOf(u8, ev, method) != null &&
                (needle.len == 0 || std.mem.indexOf(u8, ev, needle) != null))
            {
                return ev;
            }
        }
        return null;
    }

    fn ensureLifecycleEnabled(*_): bool {
        if (_.lifecycle_enabled) return true;
        if (!_.sendOk("Page.enable", "{}")) return false;
        if (!_.sendOk("Page.setLifecycleEventsEnabled", "{\"enabled\":true}")) return false;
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
        _.saw_load_event = false;
        _.saw_dom_content_event = false;
        if (!_.navigate(url)) return false;

        const t0 = nowMs();
        while (!_.saw_load_event && (nowMs() - t0) < timeout_ms) {
            _.pumpEvents();
            if (_.saw_load_event) return true;
            sleepMs(20);
        }
        return _.saw_load_event;
    }

    fn gotoDomContentLoaded(*_, url: []const u8, timeout_ms: i64): bool {
        if (!_.ensureLifecycleEnabled()) return false;
        _.saw_load_event = false;
        _.saw_dom_content_event = false;
        if (!_.navigate(url)) return false;

        const t0 = nowMs();
        while (!_.saw_dom_content_event && !_.saw_load_event && (nowMs() - t0) < timeout_ms) {
            _.pumpEvents();
            if (_.saw_dom_content_event || _.saw_load_event) return true;
            sleepMs(20);
        }
        return _.saw_dom_content_event || _.saw_load_event;
    }

    fn evaluateWithSession(*_, sid: []const u8, expr: []const u8): ([]u8)! {
        let buf: std.ArrayList(u8) = .empty;
        defer buf.deinit(_.alloc);
        buf.appendSlice(_.alloc, "{\"expression\":\"")?;
        appendJsonEscaped(_.alloc, *buf, expr)?;
        buf.appendSlice(_.alloc, "\",\"returnByValue\":true,\"awaitPromise\":true}")?;
        return _.sendWithSession(sid, "Runtime.evaluate", buf.items);
    }

    fn evaluate(*_, expr: []const u8): ([]u8)! {
        return _.evaluateWithSession(_.sessionId(), expr);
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
            sleepMs(25);
        }
        return false;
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

    fn close(*_) {
        _.tr.close();
    }

    fn deinit(*_) {
        for (f of _.pending_frames.items) {
            _.alloc.free(f);
        }
        _.pending_frames.deinit(_.alloc);
        for (ev of _.events.items) {
            _.alloc.free(ev);
        }
        _.events.deinit(_.alloc);
        _.tr.deinit();
    }
}
