import {
    CdpClient,
    checkCase,
    shouldRunCase,
    extractJsonString,
    extractJsonInt,
    unescapeJsonString,
    nowMs,
    sleepMs,
} from "./batch67_helpers";

const ORIGIN: []const u8 = "https://ks.invalid";
const FIXTURE: []const u8 = "https://ks.invalid/__fixtures/webmcp-tools.html";

fn waitForEventForSession(client: *CdpClient, sid: []const u8, method: []const u8, needle: []const u8, timeout_ms: i64): bool {
    const t0 = nowMs();
    while ((nowMs() - t0) < timeout_ms) {
        if (client.hasEventForSession(sid, method, needle)) return true;
        client.pumpEvents();
        sleepMs(25);
    }
    return false;
}

fn invokeTool(client: *CdpClient, sid: []const u8, frame_id: []const u8, tool_name: []const u8, input_json: []const u8): ([]u8)? {
    let buf: std.ArrayList(u8) = .empty;
    defer buf.deinit(client.alloc);
    buf.appendSlice(client.alloc, "{\"frameId\":\"") catch return null;
    buf.appendSlice(client.alloc, frame_id) catch return null;
    buf.appendSlice(client.alloc, "\",\"toolName\":\"") catch return null;
    buf.appendSlice(client.alloc, tool_name) catch return null;
    buf.appendSlice(client.alloc, "\",\"input\":") catch return null;
    buf.appendSlice(client.alloc, input_json) catch return null;
    buf.appendSlice(client.alloc, "}") catch return null;

    const res = client.sendWithSession(sid, "WebMCP.invokeTool", buf.items) catch return null;
    defer client.alloc.free(res);
    const inv_id = extractJsonString(res, "invocationId") orelse return null;
    return client.alloc.dupe(u8, inv_id) catch null;
}

fn cancelInvocation(client: *CdpClient, sid: []const u8, inv_id: []const u8): bool {
    let buf: [256]u8 = undefined;
    const params = std.fmt.bufPrint(&buf, "{{\"invocationId\":\"{s}\"}}", .{inv_id}) catch return false;
    return client.sendOkWithSession(sid, "WebMCP.cancelInvocation", params);
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_webmcp] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    // Case 1: WebMCP announces tools as deltas and invokes them
    if (shouldRunCase(case_filter, "WebMCP announces tools as deltas and invokes them")) {
        let ok = false;
        const en = client.sendOk("WebMCP.enable", "{}");
        const nav = en && client.gotoDomContentLoaded(FIXTURE, 15_000);
        if (nav) {
            const r = client.evaluate("window.__ready") catch "";
            if (r.len > 0) alloc.free(r);

            const sid = client.sessionId();
            const got_tools = waitForEventForSession(*client, sid, "\"WebMCP.toolsAdded\"", "\"echo\"", 10_000) &&
                waitForEventForSession(*client, sid, "\"WebMCP.toolsAdded\"", "\"readTitle\"", 10_000) &&
                waitForEventForSession(*client, sid, "\"WebMCP.toolsAdded\"", "\"boom\"", 10_000);

            if (got_tools) {
                const echo_ev = client.findEventForSession(sid, "\"WebMCP.toolsAdded\"", "\"echo\"") orelse "";
                const frame_id = extractJsonString(echo_ev, "frameId") orelse "";
                const meta_ok = frame_id.len > 0 &&
                    std.mem.indexOf(u8, echo_ev, "Echo the message back") != null &&
                    std.mem.indexOf(u8, echo_ev, "\"readOnly\":true") != null &&
                    std.mem.indexOf(u8, echo_ev, "\"untrustedContent\":false") != null;

                let inv1_ok = false;
                if (meta_ok) {
                    if (inv_id := invokeTool(*client, sid, frame_id, "echo", "{\"message\":\"hi\"}")) {
                        defer alloc.free(inv_id);
                        const got_inv = waitForEventForSession(*client, sid, "\"WebMCP.toolInvoked\"", inv_id, 10_000);
                        const got_resp = waitForEventForSession(*client, sid, "\"WebMCP.toolResponded\"", inv_id, 10_000);
                        if (got_inv && got_resp) {
                            const resp_ev = client.findEventForSession(sid, "\"WebMCP.toolResponded\"", inv_id) orelse "";
                            inv1_ok = std.mem.indexOf(u8, resp_ev, "\"Completed\"") != null &&
                                std.mem.indexOf(u8, resp_ev, "echo: hi") != null &&
                                client.evalContains("window.__executeSignalAborted", "\"value\":false");
                        }
                    }
                }

                let boom_ok = false;
                if (inv1_ok) {
                    if (boom_id := invokeTool(*client, sid, frame_id, "boom", "{}")) {
                        defer alloc.free(boom_id);
                        if (waitForEventForSession(*client, sid, "\"WebMCP.toolResponded\"", boom_id, 10_000)) {
                            const boom_ev = client.findEventForSession(sid, "\"WebMCP.toolResponded\"", boom_id) orelse "";
                            boom_ok = std.mem.indexOf(u8, boom_ev, "\"Error\"") != null &&
                                std.mem.indexOf(u8, boom_ev, "tool exploded") != null;
                        }
                    }
                }

                let nope_ok = false;
                if (boom_ok) {
                    if (nope_id := invokeTool(*client, sid, frame_id, "nope", "{}")) {
                        defer alloc.free(nope_id);
                        if (waitForEventForSession(*client, sid, "\"WebMCP.toolResponded\"", nope_id, 10_000)) {
                            const nope_ev = client.findEventForSession(sid, "\"WebMCP.toolResponded\"", nope_id) orelse "";
                            nope_ok = std.mem.indexOf(u8, nope_ev, "\"Error\"") != null &&
                                std.mem.indexOf(u8, nope_ev, "no such tool") != null;
                        }
                    }
                }

                let cancel_ok = false;
                if (nope_ok) {
                    const reg = client.evaluate("void window.__registerCancellable()") catch "";
                    if (reg.len > 0) alloc.free(reg);
                    if (waitForEventForSession(*client, sid, "\"WebMCP.toolsAdded\"", "\"waitForCancel\"", 10_000)) {
                        if (wait_id := invokeTool(*client, sid, frame_id, "waitForCancel", "{}")) {
                            defer alloc.free(wait_id);
                            if (waitForEventForSession(*client, sid, "\"WebMCP.toolInvoked\"", wait_id, 10_000)) {
                                * = cancelInvocation(*client, sid, wait_id);
                                const sig_aborted = client.waitForEvalTrue("Boolean(window.__cancelSignalAborted)", 10_000);
                                const resp_canceled = waitForEventForSession(*client, sid, "\"WebMCP.toolResponded\"", "\"Canceled\"", 10_000);
                                cancel_ok = sig_aborted && resp_canceled;
                            }
                        }
                    }
                }

                let late_ok = false;
                if (cancel_ok) {
                    const reg2 = client.evaluate("void window.__registerLate()") catch "";
                    if (reg2.len > 0) alloc.free(reg2);
                    if (waitForEventForSession(*client, sid, "\"WebMCP.toolsAdded\"", "\"late\"", 10_000)) {
                        const abr = client.evaluate("window.__lateController.abort()") catch "";
                        if (abr.len > 0) alloc.free(abr);
                        late_ok = waitForEventForSession(*client, sid, "\"WebMCP.toolsRemoved\"", "\"late\"", 10_000);
                    }
                }
                ok = late_ok;
            }
        }
        checkCase("e2e_webmcp", *passed, *failed, "WebMCP announces tools as deltas and invokes them", ok);
    }

    // Case 2: WebMCP cancellation suppresses results before and after dispatch
    if (shouldRunCase(case_filter, "WebMCP cancellation suppresses results before and after dispatch")) {
        let ok = false;
        if (client.resetTarget() && client.sendOk("WebMCP.enable", "{}") && client.gotoDomContentLoaded(FIXTURE, 15_000)) {
            const r = client.evaluate("window.__ready") catch "";
            if (r.len > 0) alloc.free(r);
            const sid = client.sessionId();
            if (waitForEventForSession(*client, sid, "\"WebMCP.toolsAdded\"", "\"echo\"", 10_000)) {
                const echo_ev = client.findEventForSession(sid, "\"WebMCP.toolsAdded\"", "\"echo\"") orelse "";
                const frame_id = extractJsonString(echo_ev, "frameId") orelse "";
                const reg_res = client.evaluate(
                    "(() => {" ++
                    "  window.__webmcpSideEffects = 0;" ++
                    "  window.__webmcpCompletions = 0;" ++
                    "  return document.modelContext.registerTool({" ++
                    "    name: 'sideEffect'," ++
                    "    description: 'Record that the tool ran'," ++
                    "    execute: async () => {" ++
                    "      window.__webmcpSideEffects++;" ++
                    "      await new Promise((resolve) => setTimeout(resolve, 500));" ++
                    "      window.__webmcpCompletions++;" ++
                    "      return { content: [{ type: 'text', text: String(window.__webmcpSideEffects) }] };" ++
                    "    }" ++
                    "  });" ++
                    "})()",
                ) catch "";
                if (reg_res.len > 0) alloc.free(reg_res);

                if (frame_id.len > 0) {
                    let qbuf: std.ArrayList(u8) = .empty;
                    defer qbuf.deinit(alloc);
                    * = qbuf.appendSlice(alloc, "{\"frameId\":\"") catch {};
                    * = qbuf.appendSlice(alloc, frame_id) catch {};
                    * = qbuf.appendSlice(alloc, "\",\"toolName\":\"sideEffect\",\"input\":{}}") catch {};

                    const q_msg_id = client.sendAsync(sid, "WebMCP.invokeTool", qbuf.items) catch 0;
                    const c_msg_id = client.sendAsync(sid, "WebMCP.cancelInvocation", "{\"invocationId\":\"webmcp-1\"}") catch 0;
                    if (q_msg_id > 0 && c_msg_id > 0) {
                        const q_res = client.recvById(q_msg_id, 1024) catch "";
                        defer if (q_res.len > 0) alloc.free(q_res);
                        const c_res = client.recvById(c_msg_id, 1024) catch "";
                        defer if (c_res.len > 0) alloc.free(c_res);

                        const q_inv_id = extractJsonString(q_res, "invocationId") orelse "";
                        const q_canceled = q_inv_id.len > 0 &&
                            waitForEventForSession(*client, sid, "\"WebMCP.toolResponded\"", q_inv_id, 10_000) &&
                            !client.hasEventForSession(sid, "\"WebMCP.toolInvoked\"", q_inv_id) &&
                            client.evalContains("window.__webmcpSideEffects", "\"value\":0");

                        if (q_canceled) {
                            if (run_id := invokeTool(*client, sid, frame_id, "sideEffect", "{}")) {
                                defer alloc.free(run_id);
                                const started = waitForEventForSession(*client, sid, "\"WebMCP.toolInvoked\"", run_id, 10_000) &&
                                    client.waitForEvalTrue("window.__webmcpSideEffects === 1", 10_000);
                                if (started) {
                                    * = cancelInvocation(*client, sid, run_id);
                                    const got_cancel = waitForEventForSession(*client, sid, "\"WebMCP.toolResponded\"", run_id, 10_000);
                                    const completed = client.waitForEvalTrue("window.__webmcpCompletions === 1", 10_000);
                                    const cnt = client.countEventsForSession(sid, "\"WebMCP.toolResponded\"", run_id);
                                    const run_ev = client.findEventForSession(sid, "\"WebMCP.toolResponded\"", run_id) orelse "";
                                    ok = got_cancel && completed && cnt == 1 &&
                                        std.mem.indexOf(u8, run_ev, "\"Canceled\"") != null;
                                }
                            }
                        }
                    }
                }
            }
        }
        checkCase("e2e_webmcp", *passed, *failed, "WebMCP cancellation suppresses results before and after dispatch", ok);
    }

    // Case 3: page WebMCP serializes results and propagates cancellation
    if (shouldRunCase(case_filter, "page WebMCP serializes results and propagates cancellation")) {
        let ok = false;
        if (client.resetTarget() && client.gotoDomContentLoaded(FIXTURE, 15_000)) {
            const r = client.evaluate("window.__ready") catch "";
            if (r.len > 0) alloc.free(r);

            const res = client.evaluate("window.__cancellationScenario()") catch "";
            defer if (res.len > 0) alloc.free(res);
            const raw_val = extractJsonString(res, "value") orelse "";
            if (raw_val.len > 0) {
                const val = unescapeJsonString(alloc, raw_val) catch "";
                defer if (val.len > 0) alloc.free(val);
                ok = val.len > 0 &&
                    std.mem.indexOf(u8, val, "\"readOnlyHint\":true") != null &&
                    std.mem.indexOf(u8, val, "\"callbackSignal\":true") != null &&
                    std.mem.indexOf(u8, val, "\"rejection\":\"stop\"") != null &&
                    std.mem.indexOf(u8, val, "\"abortAfterCompletionQueued\":\"queued completion abort\"") != null &&
                    std.mem.indexOf(u8, val, "\"abortBeforeCancelTask\":\"abort before cancel task\"") != null &&
                    std.mem.indexOf(u8, val, "\"circularError\":\"UnknownError\"") != null &&
                    std.mem.indexOf(u8, val, "\"callbackError\":\"UnknownError\"") != null;
            }
        }
        checkCase("e2e_webmcp", *passed, *failed, "page WebMCP serializes results and propagates cancellation", ok);
    }

    // Case 4: WebMCP replays tools on enable and retracts them on navigate
    if (shouldRunCase(case_filter, "WebMCP replays tools on enable and retracts them on navigate")) {
        let ok = false;
        if (client.resetTarget() && client.gotoDomContentLoaded(FIXTURE, 15_000)) {
            const r = client.evaluate("window.__ready") catch "";
            if (r.len > 0) alloc.free(r);
            const sid = client.sessionId();
            if (client.sendOk("WebMCP.enable", "{}")) {
                const replayed = waitForEventForSession(*client, sid, "\"WebMCP.toolsAdded\"", "\"boom\"", 10_000) &&
                    waitForEventForSession(*client, sid, "\"WebMCP.toolsAdded\"", "\"echo\"", 10_000) &&
                    waitForEventForSession(*client, sid, "\"WebMCP.toolsAdded\"", "\"readTitle\"", 10_000);
                if (replayed && client.gotoDomContentLoaded("https://ks.invalid/__fixtures/lifecycle.html", 15_000)) {
                    ok = waitForEventForSession(*client, sid, "\"WebMCP.toolsRemoved\"", "\"boom\"", 10_000) &&
                        waitForEventForSession(*client, sid, "\"WebMCP.toolsRemoved\"", "\"echo\"", 10_000) &&
                        waitForEventForSession(*client, sid, "\"WebMCP.toolsRemoved\"", "\"readTitle\"", 10_000);
                }
            }
        }
        checkCase("e2e_webmcp", *passed, *failed, "WebMCP replays tools on enable and retracts them on navigate", ok);
    }

    // Case 5: WebMCP watches tools created on lazy about:blank
    if (shouldRunCase(case_filter, "WebMCP watches tools created on lazy about:blank")) {
        let ok = false;
        if (client.resetTarget() && client.sendOk("WebMCP.enable", "{}")) {
            const ev = client.evaluate(
                "(() => {" ++
                "  const form = document.createElement('form');" ++
                "  form.setAttribute('toolname', 'blank_form');" ++
                "  form.setAttribute('tooldescription', 'A tool created on about:blank');" ++
                "  document.body.appendChild(form);" ++
                "  return true;" ++
                "})()",
            ) catch "";
            if (ev.len > 0) alloc.free(ev);
            ok = waitForEventForSession(*client, client.sessionId(), "\"WebMCP.toolsAdded\"", "\"blank_form\"", 10_000);
        }
        checkCase("e2e_webmcp", *passed, *failed, "WebMCP watches tools created on lazy about:blank", ok);
    }

    // Case 6: WebMCP finds declarative tools after text churn skips rescans
    if (shouldRunCase(case_filter, "WebMCP finds declarative tools after text churn skips rescans")) {
        let ok = false;
        if (client.resetTarget() && client.sendOk("WebMCP.enable", "{}")) {
            const ev1 = client.evaluate(
                "(() => {" ++
                "  document.body.innerHTML = '<p id=\"t\">0</p><form id=\"f\"></form>';" ++
                "  const t = document.getElementById('t');" ++
                "  for (let i = 1; i <= 20; i++) t.textContent = String(i);" ++
                "  const f = document.getElementById('f');" ++
                "  f.setAttribute('toolname', 'late_attrs');" ++
                "  f.setAttribute('tooldescription', 'Tool attributes added later');" ++
                "  return true;" ++
                "})()",
            ) catch "";
            if (ev1.len > 0) alloc.free(ev1);
            const got1 = waitForEventForSession(*client, client.sessionId(), "\"WebMCP.toolsAdded\"", "\"late_attrs\"", 10_000);
            if (got1) {
                const ev2 = client.evaluate(
                    "(() => {" ++
                    "  document.getElementById('t').textContent = 'x';" ++
                    "  document.body.insertAdjacentHTML('beforeend', '<form toolname=\"inserted\" tooldescription=\"Inserted form\"></form>');" ++
                    "  return true;" ++
                    "})()",
                ) catch "";
                if (ev2.len > 0) alloc.free(ev2);
                ok = waitForEventForSession(*client, client.sessionId(), "\"WebMCP.toolsAdded\"", "\"inserted\"", 10_000);
            }
        }
        checkCase("e2e_webmcp", *passed, *failed, "WebMCP finds declarative tools after text churn skips rescans", ok);
    }

    // Case 7: WebMCP replays to a late session without re-announcing to the first
    if (shouldRunCase(case_filter, "WebMCP replays to a late session without re-announcing to the first")) {
        let ok = false;
        if (client.resetTarget() && client.sendOk("WebMCP.enable", "{}") && client.gotoDomContentLoaded(FIXTURE, 15_000)) {
            const r = client.evaluate("window.__ready") catch "";
            if (r.len > 0) alloc.free(r);
            const sid1 = client.sessionId();
            const got_first = waitForEventForSession(*client, sid1, "\"WebMCP.toolsAdded\"", "\"boom\"", 10_000) &&
                waitForEventForSession(*client, sid1, "\"WebMCP.toolsAdded\"", "\"echo\"", 10_000) &&
                waitForEventForSession(*client, sid1, "\"WebMCP.toolsAdded\"", "\"readTitle\"", 10_000);
            if (got_first) {
                const first_count_before = client.countEventsForSession(sid1, "\"WebMCP.toolsAdded\"", "");
                if (sid2 := client.attachNewSession()) {
                    defer alloc.free(sid2);
                    if (client.sendOkWithSession(sid2, "WebMCP.enable", "{}")) {
                        const got_second = waitForEventForSession(*client, sid2, "\"WebMCP.toolsAdded\"", "\"boom\"", 10_000) &&
                            waitForEventForSession(*client, sid2, "\"WebMCP.toolsAdded\"", "\"echo\"", 10_000) &&
                            waitForEventForSession(*client, sid2, "\"WebMCP.toolsAdded\"", "\"readTitle\"", 10_000);
                        const first_unchanged = client.countEventsForSession(sid1, "\"WebMCP.toolsAdded\"", "") == first_count_before;
                        if (got_second && first_unchanged) {
                            const reg = client.evaluate("void window.__registerLate()") catch "";
                            if (reg.len > 0) alloc.free(reg);
                            if (waitForEventForSession(*client, sid2, "\"WebMCP.toolsAdded\"", "\"late\"", 10_000)) {
                                const abr = client.evaluate("window.__lateController.abort()") catch "";
                                if (abr.len > 0) alloc.free(abr);
                                ok = waitForEventForSession(*client, sid2, "\"WebMCP.toolsRemoved\"", "\"late\"", 10_000) &&
                                    waitForEventForSession(*client, sid1, "\"WebMCP.toolsRemoved\"", "\"late\"", 10_000);
                            }
                        }
                    }
                    * = client.detachSession(sid2);
                }
            }
        }
        checkCase("e2e_webmcp", *passed, *failed, "WebMCP replays to a late session without re-announcing to the first", ok);
    }

    // Case 8: WebMCP cancellation belongs to the invoking session
    if (shouldRunCase(case_filter, "WebMCP cancellation belongs to the invoking session")) {
        let ok = false;
        if (client.resetTarget()) {
            const sid1 = client.sessionId();
            if (sid2 := client.attachNewSession()) {
                defer alloc.free(sid2);
                const en = client.sendOkWithSession(sid1, "WebMCP.enable", "{}") &&
                    client.sendOkWithSession(sid2, "WebMCP.enable", "{}");
                if (en && client.gotoDomContentLoaded(FIXTURE, 15_000)) {
                    const r = client.evaluate("window.__ready") catch "";
                    if (r.len > 0) alloc.free(r);
                    const reg = client.evaluate(
                        "document.modelContext.registerTool({" ++
                        "  name: 'slow'," ++
                        "  description: 'Resolve after a delay'," ++
                        "  execute: () => new Promise((resolve) => setTimeout(() => resolve('slow result'), 200))" ++
                        "})",
                    ) catch "";
                    if (reg.len > 0) alloc.free(reg);

                    if (waitForEventForSession(*client, sid1, "\"WebMCP.toolsAdded\"", "\"slow\"", 10_000)) {
                        const slow_ev = client.findEventForSession(sid1, "\"WebMCP.toolsAdded\"", "\"slow\"") orelse "";
                        const frame_id = extractJsonString(slow_ev, "frameId") orelse "";
                        if (frame_id.len > 0) {
                            if (foreign_id := invokeTool(*client, sid1, frame_id, "slow", "{}")) {
                                defer alloc.free(foreign_id);
                                * = cancelInvocation(*client, sid2, foreign_id);
                                if (waitForEventForSession(*client, sid1, "\"WebMCP.toolResponded\"", foreign_id, 10_000)) {
                                    const f_ev = client.findEventForSession(sid1, "\"WebMCP.toolResponded\"", foreign_id) orelse "";
                                    if (std.mem.indexOf(u8, f_ev, "\"Completed\"") != null) {
                                        if (own_id := invokeTool(*client, sid1, frame_id, "slow", "{}")) {
                                            defer alloc.free(own_id);
                                            * = cancelInvocation(*client, sid1, own_id);
                                            if (waitForEventForSession(*client, sid1, "\"WebMCP.toolResponded\"", own_id, 10_000)) {
                                                const o_ev = client.findEventForSession(sid1, "\"WebMCP.toolResponded\"", own_id) orelse "";
                                                ok = std.mem.indexOf(u8, o_ev, "\"Canceled\"") != null;
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
                * = client.detachSession(sid2);
            }
        }
        checkCase("e2e_webmcp", *passed, *failed, "WebMCP cancellation belongs to the invoking session", ok);
    }

    // Case 9: WebMCP recovers tools registered at module-init scope
    if (shouldRunCase(case_filter, "WebMCP recovers tools registered at module-init scope")) {
        let ok = false;
        if (client.resetTarget() && client.sendOk("WebMCP.enable", "{}") &&
            client.gotoLoad("https://ks.invalid/__fixtures/webmcp-module.html", 15_000))
        {
            const sid = client.sessionId();
            if (waitForEventForSession(*client, sid, "\"WebMCP.toolsAdded\"", "\"mod_one\"", 15_000) &&
                waitForEventForSession(*client, sid, "\"WebMCP.toolsAdded\"", "\"mod_two\"", 15_000))
            {
                const m_ev = client.findEventForSession(sid, "\"WebMCP.toolsAdded\"", "\"mod_one\"") orelse "";
                const frame_id = extractJsonString(m_ev, "frameId") orelse "";
                if (frame_id.len > 0) {
                    if (inv_id := invokeTool(*client, sid, frame_id, "mod_one", "{}")) {
                        defer alloc.free(inv_id);
                        if (waitForEventForSession(*client, sid, "\"WebMCP.toolResponded\"", inv_id, 10_000)) {
                            const r_ev = client.findEventForSession(sid, "\"WebMCP.toolResponded\"", inv_id) orelse "";
                            ok = std.mem.indexOf(u8, r_ev, "\"one\"") != null;
                        }
                    }
                }
            }
        }
        checkCase("e2e_webmcp", *passed, *failed, "WebMCP recovers tools registered at module-init scope", ok);
    }

    // Case 10: WebMCP exposes declarative form tools
    if (shouldRunCase(case_filter, "WebMCP exposes declarative form tools")) {
        let ok = false;
        if (client.resetTarget() && client.sendOk("WebMCP.enable", "{}") &&
            client.gotoLoad("https://ks.invalid/__fixtures/webmcp-declarative.html", 15_000))
        {
            const sid = client.sessionId();
            if (waitForEventForSession(*client, sid, "\"WebMCP.toolsAdded\"", "\"complete_booking\"", 15_000) &&
                waitForEventForSession(*client, sid, "\"WebMCP.toolsAdded\"", "\"scan_url\"", 15_000))
            {
                const book_ev = client.findEventForSession(sid, "\"WebMCP.toolsAdded\"", "\"complete_booking\"") orelse "";
                const scan_ev = client.findEventForSession(sid, "\"WebMCP.toolsAdded\"", "\"scan_url\"") orelse "";
                const frame_id = extractJsonString(book_ev, "frameId") orelse "";
                const bnode = extractJsonInt(book_ev, "backendNodeId") orelse 0;
                const schema_ok = frame_id.len > 0 && bnode > 0 &&
                    std.mem.indexOf(u8, book_ev, "\"firstName\"") != null &&
                    std.mem.indexOf(u8, scan_ev, "\"autosubmit\":true") != null;

                if (schema_ok) {
                    if (inv_id := invokeTool(*client, sid, frame_id, "complete_booking", "{\"firstName\":\"Rui\",\"email\":\"rui@example.com\",\"room\":\"suite\"}")) {
                        defer alloc.free(inv_id);
                        const active_ok = waitForEventForSession(*client, sid, "\"WebMCP.toolInvoked\"", inv_id, 10_000) &&
                            client.waitForEvalTrue("document.querySelector('[toolname=\"complete_booking\"]').matches(':tool-form-active')", 10_000);
                        if (active_ok && client.clickSelector("[toolname=\"complete_booking\"] button[type=\"submit\"]")) {
                            if (waitForEventForSession(*client, sid, "\"WebMCP.toolResponded\"", inv_id, 10_000)) {
                                const b_resp = client.findEventForSession(sid, "\"WebMCP.toolResponded\"", inv_id) orelse "";
                                if (std.mem.indexOf(u8, b_resp, "\"Completed\"") != null &&
                                    std.mem.indexOf(u8, b_resp, "test-reservation") != null)
                                {
                                    if (scan_id := invokeTool(*client, sid, frame_id, "scan_url", "{\"url\":\"https://example.com\"}")) {
                                        defer alloc.free(scan_id);
                                        if (waitForEventForSession(*client, sid, "\"WebMCP.toolResponded\"", scan_id, 10_000)) {
                                            const s_resp = client.findEventForSession(sid, "\"WebMCP.toolResponded\"", scan_id) orelse "";
                                            ok = std.mem.indexOf(u8, s_resp, "Started a scan for https://example.com/") != null;
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
        checkCase("e2e_webmcp", *passed, *failed, "WebMCP exposes declarative form tools", ok);
    }

    // Case 11: registerTool rejects duplicates, empty fields and bad names
    if (shouldRunCase(case_filter, "registerTool rejects duplicates, empty fields and bad names")) {
        let ok = false;
        if (client.resetTarget() && client.gotoDomContentLoaded(FIXTURE, 15_000)) {
            const r = client.evaluate("window.__ready") catch "";
            if (r.len > 0) alloc.free(r);

            ok = client.evalTrue(
                "(async () => {" ++
                "  const errName = (t) => document.modelContext.registerTool(t).then(() => 'resolved', (e) => e.name);" ++
                "  if (await errName({ name: 'echo', description: 'dupe', execute: () => {} }) !== 'InvalidStateError') return false;" ++
                "  if (await errName({ name: 'x', description: '', execute: () => {} }) !== 'InvalidStateError') return false;" ++
                "  if (await errName({ name: 'primitiveSchema', description: 'd', inputSchema: 1, execute: () => {} }) !== 'TypeError') return false;" ++
                "  if (await errName({ name: 'bad name', description: 'd', execute: () => {} }) !== 'InvalidStateError') return false;" ++
                "  const circ = {}; circ.self = circ;" ++
                "  if (await errName({ name: 'circ', description: 'd', inputSchema: circ, execute: () => {} }) !== 'TypeError') return false;" ++
                "  const c = new AbortController(); c.abort();" ++
                "  const abortErr = await document.modelContext.registerTool({ name: 'never', description: 'd', execute: () => {} }, { signal: c.signal }).then(() => 'resolved', (e) => e.name);" ++
                "  if (abortErr !== 'AbortError') return false;" ++
                "  const tools = await document.modelContext.getTools();" ++
                "  const echo = tools.find((t) => t.name === 'echo');" ++
                "  if (!echo || echo.title !== 'Echo') return false;" ++
                "  const execOut = await document.modelContext.executeTool(echo, JSON.stringify({ message: 'page' }));" ++
                "  return execOut === '{\"content\":[{\"type\":\"text\",\"text\":\"echo: page\"}]}';" ++
                "})()",
            );
        }
        checkCase("e2e_webmcp", *passed, *failed, "registerTool rejects duplicates, empty fields and bad names", ok);
    }

    // Case 12: a declarative tool form with a control named elements keeps its schema
    if (shouldRunCase(case_filter, "a declarative tool form with a control named elements keeps its schema")) {
        let ok = false;
        if (client.resetTarget() && client.sendOk("WebMCP.enable", "{}") &&
            client.gotoLoad("https://ks.invalid/__fixtures/policy-doc.html?body=%3Cform%20toolname%3D%22lookup%22%20tooldescription%3D%22Look%20up%20an%20item%22%20onsubmit%3D%22event.preventDefault()%22%3E%3Cinput%20name%3D%22q%22%20required%3E%3Cinput%20name%3D%22elements%22%3E%3Cbutton%3Ego%3C%2Fbutton%3E%3C%2Fform%3E", 15_000))
        {
            const sid = client.sessionId();
            if (waitForEventForSession(*client, sid, "\"WebMCP.toolsAdded\"", "\"lookup\"", 15_000)) {
                const l_ev = client.findEventForSession(sid, "\"WebMCP.toolsAdded\"", "\"lookup\"") orelse "";
                const frame_id = extractJsonString(l_ev, "frameId") orelse "";
                if (frame_id.len > 0 &&
                    std.mem.indexOf(u8, l_ev, "\"elements\"") != null &&
                    std.mem.indexOf(u8, l_ev, "\"q\"") != null)
                {
                    if (inv_id := invokeTool(*client, sid, frame_id, "lookup", "{\"q\":\"hat\",\"elements\":\"two\"}")) {
                        defer alloc.free(inv_id);
                        ok = client.waitForEvalTrue("document.querySelector('[name=q]').value === 'hat'", 10_000);
                    }
                }
            }
        }
        checkCase("e2e_webmcp", *passed, *failed, "a declarative tool form with a control named elements keeps its schema", ok);
    }

    std.debug.print("[e2e_webmcp] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
