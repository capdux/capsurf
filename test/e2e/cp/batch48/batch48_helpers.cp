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

pub struct Point {
    x: i64 = 0,
    y: i64 = 0,
    ok: bool = false,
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

pub fn encodeBase64(alloc: std.mem.Allocator, data: []const u8): ([]u8)! {
    const enc_len = std.base64.standard.Encoder.calcSize(data.len);
    const out = alloc.alloc(u8, enc_len)?;
    * = std.base64.standard.Encoder.encode(out, data);
    return out;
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
    events: std.ArrayList([]u8) = .empty,
    pending_frames: std.ArrayList([]u8) = .empty,
    lifecycle_enabled: bool = false,
    intercept_suffix: []const u8 = "",
    intercept_html_b64: []const u8 = "",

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
            intercept_suffix: "",
            intercept_html_b64: "",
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
        for (ev of _.events.items) {
            _.alloc.free(ev);
        }
        _.events.clearRetainingCapacity();
    }

    fn hasLifecycleEvent(name: []const u8): bool {
        let pat_buf: [64]u8 = undefined;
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

    fn hasLoadEvent(): bool {
        return _.hasLifecycleEvent("load");
    }

    fn countFrameNavigatedPrefix(prefix: []const u8): u32 {
        let count: u32 = 0;
        let pat_buf: [256]u8 = undefined;
        const pat = std.fmt.bufPrint(&pat_buf, "\"url\":\"{s}", .{prefix}) catch return 0;
        for (ev of _.events.items) {
            if (std.mem.indexOf(u8, ev, "\"Page.frameNavigated\"") != null &&
                std.mem.indexOf(u8, ev, pat) != null)
            {
                count += 1;
            }
        }
        return count;
    }

    fn setInterceptHtml(*_, suffix: []const u8, html_b64: []const u8) {
        _.intercept_suffix = suffix;
        _.intercept_html_b64 = html_b64;
    }

    fn handleFetchPaused(*_, frame: []const u8) {
        if (_.intercept_suffix.len == 0) return;
        const req_id = extractJsonString(frame, "requestId") orelse return;
        const url = extractJsonString(frame, "url") orelse "";
        if (std.mem.endsWith(u8, url, _.intercept_suffix)) {
            let buf: std.ArrayList(u8) = .empty;
            defer buf.deinit(_.alloc);
            buf.appendSlice(_.alloc, "{\"requestId\":\"") catch return;
            appendJsonEscaped(_.alloc, *buf, req_id) catch return;
            buf.appendSlice(_.alloc, "\",\"responseCode\":200,\"responseHeaders\":[{\"name\":\"Content-Type\",\"value\":\"text/html\"}],\"body\":\"") catch return;
            buf.appendSlice(_.alloc, _.intercept_html_b64) catch return;
            buf.appendSlice(_.alloc, "\"}") catch return;
            * = _.sendAsync(_.sessionId(), "Fetch.fulfillRequest", buf.items) catch 0;
        } else {
            let buf: std.ArrayList(u8) = .empty;
            defer buf.deinit(_.alloc);
            buf.appendSlice(_.alloc, "{\"requestId\":\"") catch return;
            appendJsonEscaped(_.alloc, *buf, req_id) catch return;
            buf.appendSlice(_.alloc, "\"}") catch return;
            * = _.sendAsync(_.sessionId(), "Fetch.continueRequest", buf.items) catch 0;
        }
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
            if (_.intercept_suffix.len > 0 && std.mem.indexOf(u8, frame, "\"Fetch.requestPaused\"") != null) {
                _.handleFetchPaused(frame);
                _.alloc.free(frame);
                continue;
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
        return _.recvById(msg_id, 1024);
    }

    fn sendOk(*_, method: []const u8, params_json: []const u8): bool {
        const res = _.sendWithSession(_.sessionId(), method, params_json) catch return false;
        defer _.alloc.free(res);
        return std.mem.indexOf(u8, res, "\"error\"") == null;
    }

    fn enableFetch(*_): bool {
        return _.sendOk("Fetch.enable", "{\"patterns\":[{\"urlPattern\":\"*\"}]}");
    }

    fn disableFetch(*_): bool {
        _.intercept_suffix = "";
        _.intercept_html_b64 = "";
        return _.sendOk("Fetch.disable", "{}");
    }

    fn ensureLifecycleEnabled(*_): bool {
        if (_.lifecycle_enabled) return true;
        if (!_.sendOk("Page.enable", "{}")) return false;
        if (!_.sendOk("Page.setLifecycleEventsEnabled", "{\"enabled\":true}")) return false;
        _.lifecycle_enabled = true;
        return true;
    }

    fn resetTarget(*_): bool {
        if (_.target_id_len > 0) {
            let close_buf: [256]u8 = undefined;
            const close_params = std.fmt.bufPrint(
                &close_buf,
                "{{\"targetId\":\"{s}\"}}",
                .{_.targetId()},
            ) catch "";
            if (close_params.len > 0) {
                const res = _.sendRoot("Target.closeTarget", close_params) catch "";
                if (res.len > 0) _.alloc.free(res);
            }
        }
        _.clearEvents();
        _.lifecycle_enabled = false;
        _.intercept_suffix = "";
        _.intercept_html_b64 = "";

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

    fn setContentViaDataUrl(*_, html: []const u8): bool {
        let buf: std.ArrayList(u8) = .empty;
        defer buf.deinit(_.alloc);
        buf.appendSlice(_.alloc, "data:text/html;charset=utf-8,") catch return false;
        const hex = "0123456789ABCDEF";
        for (c of html) {
            if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
                c == '-' || c == '_' || c == '.' || c == '~')
            {
                buf.append(_.alloc, c) catch return false;
            } else {
                buf.append(_.alloc, '%') catch return false;
                buf.append(_.alloc, hex[c >> 4]) catch return false;
                buf.append(_.alloc, hex[c & 0x0f]) catch return false;
            }
        }
        return _.gotoLoad(buf.items, 15_000);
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
        while (!_.hasLoadEvent() && (nowMs() - t0) < timeout_ms) {
            const probe = _.evaluate("document.readyState") catch "";
            if (probe.len > 0) _.alloc.free(probe);
            if (_.hasLoadEvent()) return true;
            sleepMs(20);
        }
        return _.hasLoadEvent();
    }

    fn gotoDomContentLoaded(*_, url: []const u8, timeout_ms: i64): bool {
        if (!_.ensureLifecycleEnabled()) return false;
        _.clearEvents();
        if (!_.navigate(url)) return false;

        const t0 = nowMs();
        while (!_.hasLifecycleEvent("DOMContentLoaded") && (nowMs() - t0) < timeout_ms) {
            const probe = _.evaluate("document.readyState") catch "";
            if (probe.len > 0) _.alloc.free(probe);
            if (_.hasLifecycleEvent("DOMContentLoaded") || _.hasLoadEvent()) return true;
            sleepMs(20);
        }
        return _.hasLifecycleEvent("DOMContentLoaded") || _.hasLoadEvent();
    }

    fn waitForFrameNavigatedPrefix(*_, prefix: []const u8, timeout_ms: i64): bool {
        const t0 = nowMs();
        while (_.countFrameNavigatedPrefix(prefix) == 0 && (nowMs() - t0) < timeout_ms) {
            const probe = _.evaluate("document.readyState") catch "";
            if (probe.len > 0) _.alloc.free(probe);
            if (_.countFrameNavigatedPrefix(prefix) > 0) return true;
            sleepMs(20);
        }
        return _.countFrameNavigatedPrefix(prefix) > 0;
    }

    fn waitForTrue(*_, expr: []const u8, timeout_ms: i64): bool {
        const t0 = nowMs();
        while ((nowMs() - t0) < timeout_ms) {
            if (_.evalTrue(expr)) return true;
            sleepMs(20);
        }
        return _.evalTrue(expr);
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

    fn evalPoint(*_, expr: []const u8): Point {
        const res = _.evaluate(expr) catch return Point{};
        defer _.alloc.free(res);
        const val = extractJsonString(res, "value") orelse return Point{};
        const comma = std.mem.indexOfScalar(u8, val, ',') orelse return Point{};
        const x = std.fmt.parseInt(i64, val[0..comma], 10) catch return Point{};
        const y = std.fmt.parseInt(i64, val[comma + 1 ..], 10) catch return Point{};
        return Point{ x: x, y: y, ok: true };
    }

    fn dispatchMouse(*_, params_json: []const u8): bool {
        return _.sendOk("Input.dispatchMouseEvent", params_json);
    }

    fn dispatchMouseBtn(*_, ev_type: []const u8, x: i64, y: i64, button: []const u8, click_count: i64): bool {
        let buf: [256]u8 = undefined;
        const params = std.fmt.bufPrint(
            &buf,
            "{{\"type\":\"{s}\",\"x\":{d},\"y\":{d},\"button\":\"{s}\",\"clickCount\":{d}}}",
            .{ ev_type, x, y, button, click_count },
        ) catch return false;
        return _.dispatchMouse(params);
    }

    fn dispatchKey(*_, params_json: []const u8): bool {
        return _.sendOk("Input.dispatchKeyEvent", params_json);
    }

    fn close(*_) {
        _.tr.close();
    }

    fn deinit(*_) {
        _.clearEvents();
        _.events.deinit(_.alloc);
        for (fr of _.pending_frames.items) {
            _.alloc.free(fr);
        }
        _.pending_frames.deinit(_.alloc);
        _.tr.deinit();
    }
}
