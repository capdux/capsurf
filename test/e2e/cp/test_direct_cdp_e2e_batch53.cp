// test/e2e/cp/test_direct_cdp_e2e_batch53.cp
// Pure CP Direct-to-Kernel CDP E2E Test Suite - Batch 53 (4-thread concurrent, 32MB stack)
//
// 1:1 complete replication of 8 demo E2E suites:
//   1. document-fonts-ready (test/e2e/demo/document-fonts-ready.e2e.test.ts)
//   2. dom-innerhtml-rebuild-demo (test/e2e/demo/dom-innerhtml-rebuild-demo.e2e.test.ts)
//   3. dom-mutation-events-demo (test/e2e/demo/dom-mutation-events-demo.e2e.test.ts)
//   4. dynamic-behavior-demo (test/e2e/demo/dynamic-behavior-demo.e2e.test.ts)
//   5. dynamic-import-bake-demo (test/e2e/demo/dynamic-import-bake-demo.e2e.test.ts)
//   6. element-scroll-demo (test/e2e/demo/element-scroll-demo.e2e.test.ts)
//   7. forms-activation-demo (test/e2e/demo/forms-activation-demo.e2e.test.ts)
//   8. forms-dir-auto-value (test/e2e/demo/forms-dir-auto-value.e2e.test.ts)

import { DirectCdpClient } from "./direct_cdp.cp";
import { CdpRequest, CdpEvent, MAX_CDP_EVENTS } from "../../../src/cdp/types.cp";
import { CdpDispatcher } from "../../../src/cdp/dispatch.cp";
import { performPendingNavigation } from "../../../src/cdp/page.cp";
import { drainDomMutationEvents, ByteSlice } from "../../../src/cdp/dom.cp";
import { CdpPageSession } from "../../../src/cdp/session.cp";

@c {
    struct Timespec {
        tv_sec: i64,
        tv_nsec: i64,
    }
    fn clock_gettime(clk_id: i32, tp: *Timespec): i32;
    fn usleep(usec: u32): i32;
}

fn nowMs(): i64 {
    let ts = Timespec{ tv_sec: 0, tv_nsec: 0 };
    * = clock_gettime(1, *ts);
    return ts.tv_sec * 1000 + @divTrunc(ts.tv_nsec, 1_000_000);
}

pub struct SuiteResult {
    passed: u32 = 0,
    failed: u32 = 0,
}

fn recordCase(res: *SuiteResult, name: []const u8, ok: bool) {
    if (ok) {
        res.passed += 1;
        std.debug.print("PASS: {s}\n", .{name});
    } else {
        res.failed += 1;
        std.debug.print("FAIL: {s}\n", .{name});
    }
}

fn appendSliceLocal(buf: []u8, pos: *usize, s: []const u8): bool {
    if (pos.* + s.len > buf.len) return false;
    std.mem.copyForwards(u8, buf[pos.* .. pos.* + s.len], s);
    pos.* += s.len;
    return true;
}

fn appendJsonQuotedLocal(buf: []u8, pos: *usize, s: []const u8): bool {
    if (!appendSliceLocal(buf, pos, "\"")) return false;
    const hex = "0123456789abcdef";
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        const c = s[i];
        if (c == '"') {
            if (!appendSliceLocal(buf, pos, "\\\"")) return false;
        } else if (c == '\\') {
            if (!appendSliceLocal(buf, pos, "\\\\")) return false;
        } else if (c == '\n') {
            if (!appendSliceLocal(buf, pos, "\\n")) return false;
        } else if (c == '\r') {
            if (!appendSliceLocal(buf, pos, "\\r")) return false;
        } else if (c == '\t') {
            if (!appendSliceLocal(buf, pos, "\\t")) return false;
        } else if (c < 0x20) {
            const esc: [6]u8 = [
                '\\',
                'u',
                '0',
                '0',
                hex[@as(usize, (c >> 4) & 0x0f)],
                hex[@as(usize, c & 0x0f)],
            ];
            if (!appendSliceLocal(buf, pos, esc[0..])) return false;
        } else {
            if (pos.* + 1 > buf.len) return false;
            buf[pos.*] = c;
            pos.* += 1;
        }
    }
    return appendSliceLocal(buf, pos, "\"");
}

fn extractJsonInt(json: []const u8, key_prefix: []const u8): i64? {
    const idx_opt = std.mem.indexOf(u8, json, key_prefix);
    let idx: usize = 0;
    if (v := idx_opt) {
        idx = v;
    } else {
        return null;
    }
    let i = idx + key_prefix.len;
    while (i < json.len && (json[i] == ' ' || json[i] == '\t')) : (i += 1) {}
    if (i >= json.len) return null;
    let neg = false;
    if (json[i] == '-') {
        neg = true;
        i += 1;
    }
    if (i >= json.len || json[i] < '0' || json[i] > '9') return null;
    let val: i64 = 0;
    while (i < json.len && json[i] >= '0' && json[i] <= '9') : (i += 1) {
        val = val * 10 + @as(i64, json[i] - '0');
    }
    return if (neg) -val else val;
}

fn extractJsonFloat(json: []const u8, key_prefix: []const u8): f64? {
    const idx_opt = std.mem.indexOf(u8, json, key_prefix);
    let idx: usize = 0;
    if (v := idx_opt) {
        idx = v;
    } else {
        return null;
    }
    let i = idx + key_prefix.len;
    while (i < json.len && (json[i] == ' ' || json[i] == '\t')) : (i += 1) {}
    if (i >= json.len) return null;
    let start = i;
    if (json[i] == '-') i += 1;
    let has_digit = false;
    while (i < json.len && ((json[i] >= '0' && json[i] <= '9') || json[i] == '.')) : (i += 1) {
        if (json[i] >= '0' && json[i] <= '9') has_digit = true;
    }
    if (!has_digit) return null;
    return std.fmt.parseFloat(f64, json[start..i]) catch null;
}

fn waitEvalTrue(client: *DirectCdpClient, expr: []const u8, max_iters: u32): bool {
    let i: u32 = 0;
    while (i < max_iters) : (i += 1) {
        if (client.evalTrue(expr)) return true;
        * = usleep(10_000);
    }
    return false;
}

fn dispatchMouseEvent(client: *DirectCdpClient, event_type: []const u8, x: i32, y: i32, delta_x: i32, delta_y: i32): bool {
    let buf: [256]u8 = [0; 256];
    const params = if (std.mem.eql(u8, event_type, "mouseWheel"))
        std.fmt.bufPrint(&buf, "{{\"type\":\"mouseWheel\",\"x\":{d},\"y\":{d},\"deltaX\":{d},\"deltaY\":{d}}}", .{ x, y, delta_x, delta_y }) catch return false
    else
        std.fmt.bufPrint(&buf, "{{\"type\":\"{s}\",\"x\":{d},\"y\":{d}}}", .{ event_type, x, y }) catch return false;
    const res = client.send("Input.dispatchMouseEvent", params) catch return false;
    defer client.alloc.free(res);
    return std.mem.indexOf(u8, res, "\"error\"") == null;
}

fn dispatchKeyDown(client: *DirectCdpClient, key: []const u8, code: []const u8, text: []const u8, vk: i32): bool {
    let buf: [256]u8 = [0; 256];
    const params = if (text.len > 0)
        std.fmt.bufPrint(&buf, "{{\"type\":\"keyDown\",\"text\":\"{s}\",\"key\":\"{s}\",\"code\":\"{s}\",\"windowsVirtualKeyCode\":{d}}}", .{ text, key, code, vk }) catch return false
    else
        std.fmt.bufPrint(&buf, "{{\"type\":\"keyDown\",\"key\":\"{s}\",\"code\":\"{s}\",\"windowsVirtualKeyCode\":{d}}}", .{ key, code, vk }) catch return false;
    const res = client.send("Input.dispatchKeyEvent", params) catch return false;
    defer client.alloc.free(res);
    return std.mem.indexOf(u8, res, "\"error\"") == null;
}

fn dispatchKeyUp(client: *DirectCdpClient, key: []const u8, code: []const u8, vk: i32): bool {
    let buf: [256]u8 = [0; 256];
    const params = std.fmt.bufPrint(&buf, "{{\"type\":\"keyUp\",\"key\":\"{s}\",\"code\":\"{s}\",\"windowsVirtualKeyCode\":{d}}}", .{ key, code, vk }) catch return false;
    const res = client.send("Input.dispatchKeyEvent", params) catch return false;
    defer client.alloc.free(res);
    return std.mem.indexOf(u8, res, "\"error\"") == null;
}

struct CapturedEvent {
    method: []u8,
    params_json: []u8,
}

struct EventJournal {
    alloc: std.mem.Allocator,
    events: std.ArrayList(CapturedEvent),

    static fn init(alloc: std.mem.Allocator): EventJournal {
        return EventJournal{
            alloc: alloc,
            events: .empty,
        };
    }

    fn deinit(*_) {
        for (ev of _.events.items) {
            _.alloc.free(ev.method);
            _.alloc.free(ev.params_json);
        }
        _.events.deinit(_.alloc);
    }

    fn clear(*_) {
        for (ev of _.events.items) {
            _.alloc.free(ev.method);
            _.alloc.free(ev.params_json);
        }
        _.events.clearRetainingCapacity();
    }

    fn push(*_, method: []const u8, params_json: []const u8) {
        const m = _.alloc.dupe(u8, method) catch return;
        const p = _.alloc.dupe(u8, params_json) catch {
            _.alloc.free(m);
            return;
        };
        _.events.append(_.alloc, CapturedEvent{ method: m, params_json: p }) catch {
            _.alloc.free(m);
            _.alloc.free(p);
        };
    }

    fn countMethod(method: []const u8, needle: []const u8): usize {
        let cnt: usize = 0;
        for (ev of _.events.items) {
            if (std.mem.eql(u8, ev.method, method)) {
                if (needle.len == 0 || std.mem.indexOf(u8, ev.params_json, needle) != null) {
                    cnt += 1;
                }
            }
        }
        return cnt;
    }

    fn findEvent(method: []const u8, needle: []const u8): ([]const u8)? {
        for (ev of _.events.items) {
            if (std.mem.eql(u8, ev.method, method)) {
                if (needle.len == 0 || std.mem.indexOf(u8, ev.params_json, needle) != null) {
                    return ev.params_json;
                }
            }
        }
        return null;
    }

    fn countDomMutationEvents(): usize {
        let cnt: usize = 0;
        for (ev of _.events.items) {
            if (std.mem.eql(u8, ev.method, "DOM.childNodeInserted") ||
                std.mem.eql(u8, ev.method, "DOM.childNodeRemoved") ||
                std.mem.eql(u8, ev.method, "DOM.childNodeCountUpdated") ||
                std.mem.eql(u8, ev.method, "DOM.attributeModified") ||
                std.mem.eql(u8, ev.method, "DOM.attributeRemoved") ||
                std.mem.eql(u8, ev.method, "DOM.characterDataModified") ||
                std.mem.eql(u8, ev.method, "DOM.setChildNodes"))
            {
                cnt += 1;
            }
        }
        return cnt;
    }
}

fn flushDomMutationsToJournal(session: *CdpPageSession, journal: *EventJournal) {
    let msgs = std.ArrayListUnmanaged(ByteSlice).empty;
    const c_alloc = std.heap.c_allocator;
    defer {
        for (m of msgs.items) {
            c_alloc.free(m);
        }
        msgs.deinit(c_alloc);
    }
    drainDomMutationEvents(session, &msgs);
    for (m of msgs.items) {
        if (m_idx := std.mem.indexOf(u8, m, "\"method\":\"")) {
            const m_start = m_idx + "\"method\":\"".len;
            if (m_end := std.mem.indexOfScalarPos(u8, m, m_start, '"')) {
                const m_val = m[m_start..m_end];
                let p_slice: []const u8 = "{}";
                if (p_idx := std.mem.indexOf(u8, m, "\"params\":")) {
                    const start = p_idx + "\"params\":".len;
                    if (start < m.len && m[m.len - 1] == '}') {
                        p_slice = m[start .. m.len - 1];
                    }
                }
                journal.push(m_val, p_slice);
            }
        }
    }
}

fn sendWithJournal(client: *DirectCdpClient, journal: *EventJournal, method: []const u8, params_json: []const u8): ([]u8)! {
    const id = client.next_id;
    client.next_id += 1;

    let out_evts: [MAX_CDP_EVENTS]CdpEvent = [CdpEvent{}; MAX_CDP_EVENTS];
    let evt_cnt: usize = 0;

    const req = CdpRequest{
        id: id,
        method: method,
        params_raw: params_json,
    };
    const resp = CdpDispatcher.dispatch(client.session, req, client.out_buf, &out_evts, &evt_cnt);
    let i: usize = 0;
    while (i < evt_cnt) : (i += 1) {
        journal.push(out_evts[i].method, out_evts[i].params_json);
    }
    flushDomMutationsToJournal(client.session, journal);
    if (!resp.isOk()) {
        return error.CdpCommandFailed;
    }

    if (std.mem.eql(u8, resp.result_json, "{\"__capsurf_promise_pending\":true}")) {
        if (slot := client.session.takeLastParkedPromiseSlot()) {
            let polls: usize = 0;
            while (polls < 5000) : (polls += 1) {
                let res_len: usize = 0;
                const st = client.session.tryResolveParkedPromiseSlot(slot, true, client.out_buf, &res_len);
                if (st == 0) {
                    * = usleep(1000);
                    continue;
                }
                client.session.freeParkedPromiseSlot(slot);
                let nav_evts: [MAX_CDP_EVENTS]CdpEvent = [CdpEvent{}; MAX_CDP_EVENTS];
                let nav_evt_cnt: usize = 0;
                * = performPendingNavigation(client.session, &nav_evts, &nav_evt_cnt);
                let j: usize = 0;
                while (j < nav_evt_cnt) : (j += 1) {
                    journal.push(nav_evts[j].method, nav_evts[j].params_json);
                }
                if (st == 1) {
                    return client.alloc.dupe(u8, client.out_buf[0..res_len]);
                }
                return error.CdpPromiseRejected;
            }
            client.session.freeParkedPromiseSlot(slot);
            return error.CdpPromiseTimeout;
        }
        return error.CdpPromiseMissingSlot;
    }

    let nav_evts: [MAX_CDP_EVENTS]CdpEvent = [CdpEvent{}; MAX_CDP_EVENTS];
    let nav_evt_cnt: usize = 0;
    * = performPendingNavigation(client.session, &nav_evts, &nav_evt_cnt);
    let j: usize = 0;
    while (j < nav_evt_cnt) : (j += 1) {
        journal.push(nav_evts[j].method, nav_evts[j].params_json);
    }

    return client.alloc.dupe(u8, resp.result_json);
}

fn evalWithJournal(client: *DirectCdpClient, journal: *EventJournal, expr: []const u8): ([]u8)! {
    const cap = expr.len * 6 + 96;
    const buf = client.alloc.alloc(u8, cap)?;
    defer client.alloc.free(buf);

    let pos: usize = 0;
    if (!appendSliceLocal(buf, &pos, "{\"expression\":")) return error.OutOfMemory;
    if (!appendJsonQuotedLocal(buf, &pos, expr)) return error.OutOfMemory;
    if (!appendSliceLocal(buf, &pos, ",\"returnByValue\":true,\"awaitPromise\":true}")) return error.OutOfMemory;

    return sendWithJournal(client, journal, "Runtime.evaluate", buf[0..pos]);
}

fn setContentWithJournal(client: *DirectCdpClient, journal: *EventJournal, html: []const u8): bool {
    const cap = html.len * 6 + client.session.frame_id.len * 6 + 64;
    const buf = client.alloc.alloc(u8, cap) catch return false;
    defer client.alloc.free(buf);

    let pos: usize = 0;
    if (!appendSliceLocal(buf, &pos, "{\"frameId\":")) return false;
    if (!appendJsonQuotedLocal(buf, &pos, client.session.frame_id)) return false;
    if (!appendSliceLocal(buf, &pos, ",\"html\":")) return false;
    if (!appendJsonQuotedLocal(buf, &pos, html)) return false;
    if (!appendSliceLocal(buf, &pos, "}")) return false;

    const res = sendWithJournal(client, journal, "Page.setDocumentContent", buf[0..pos]) catch return false;
    client.alloc.free(res);
    return true;
}

fn queryNodeIdWithJournal(client: *DirectCdpClient, journal: *EventJournal, selector: []const u8): i64? {
    const doc_res = sendWithJournal(client, journal, "DOM.getDocument", "{\"depth\":0}") catch return null;
    defer client.alloc.free(doc_res);
    const root_id = extractJsonInt(doc_res, "\"nodeId\":") ?? return null;

    let buf: [512]u8 = [0; 512];
    const params = std.fmt.bufPrint(
        &buf,
        "{{\"nodeId\":{d},\"selector\":\"{s}\"}}",
        .{ root_id, selector },
    ) catch return null;
    const q_res = sendWithJournal(client, journal, "DOM.querySelector", params) catch return null;
    defer client.alloc.free(q_res);
    const nid = extractJsonInt(q_res, "\"nodeId\":") ?? return null;
    if (nid <= 0) return null;
    return nid;
}

// ---------------------------------------------------------------------------
// 1. document-fonts-ready (test/e2e/demo/document-fonts-ready.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runDocumentFontsReady(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.navigate("about:blank");
    if (ok) {
        ok = client.evalTrue(
            "(async () => {\n" ++
            "  const g = Reflect.get(globalThis, Symbol.for('kitesurf.internals'));\n" ++
            "  if (typeof g !== 'object' || g === null) return false;\n" ++
            "  const hooksPresent =\n" ++
            "    typeof Reflect.get(g, 'fontsReady') === 'function' &&\n" ++
            "    typeof Reflect.get(g, 'fontsInflightCount') === 'function';\n" ++
            "  let inflight = 2;\n" ++
            "  let resolveGate;\n" ++
            "  const gate = new Promise((r) => { resolveGate = r; });\n" ++
            "  Reflect.set(g, 'fontsInflightCount', () => inflight);\n" ++
            "  Reflect.set(g, 'fontsReady', () => gate);\n" ++
            "  const fonts = document.fonts;\n" ++
            "  const statusWhileLoading = fonts.status;\n" ++
            "  let resolved = false;\n" ++
            "  const readyPromise = fonts.ready.then(() => { resolved = true; });\n" ++
            "  await Promise.resolve();\n" ++
            "  const settledEarly = resolved;\n" ++
            "  inflight = 0;\n" ++
            "  resolveGate();\n" ++
            "  await readyPromise;\n" ++
            "  const statusAfter = fonts.status;\n" ++
            "  return hooksPresent === true &&\n" ++
            "    statusWhileLoading === 'loading' &&\n" ++
            "    settledEarly === false &&\n" ++
            "    statusAfter === 'loaded';\n" ++
            "})()",
        );
    }
    recordCase(res, "document-fonts-ready", ok);
}

// ---------------------------------------------------------------------------
// 2. dom-innerhtml-rebuild-demo (test/e2e/demo/dom-innerhtml-rebuild-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runDomInnerhtmlRebuildDemo(client: *DirectCdpClient, res: *SuiteResult) {
    let journal = EventJournal.init(client.alloc);
    defer journal.deinit();

    const html =
        "<!doctype html><html><head><title>innerhtml-rebuild-probe</title></head>" ++
        "<body><div id=\"menu\"><div id=\"buttons\">" ++
        "<a id=\"multiplayer\">Start Multiplayer</a>" ++
        "<a id=\"solo\">Play Solo</a>" ++
        "</div></div></body></html>";

    let ok = setContentWithJournal(client, &journal, html);
    if (ok) {
        const en_res = sendWithJournal(client, &journal, "DOM.enable", "{}") catch null;
        if (r := en_res) {
            client.alloc.free(r);
        } else {
            ok = false;
        }
    }
    if (ok) {
        const doc_res = sendWithJournal(client, &journal, "DOM.getDocument", "{}") catch null;
        if (r := doc_res) {
            client.alloc.free(r);
        } else {
            ok = false;
        }
    }

    let buttons_id: i64 = 0;
    if (ok) {
        if (bid := queryNodeIdWithJournal(client, &journal, "#buttons")) {
            buttons_id = bid;
        } else {
            ok = false;
        }
    }

    if (ok) {
        journal.clear();
        const ev_res = evalWithJournal(
            client,
            &journal,
            "setTimeout(() => { document.getElementById('buttons').innerHTML = '<a id=\"invite\" href=\"https://example.com/room/42\">invite link</a>'; }, 100);",
        ) catch null;
        if (r := ev_res) {
            client.alloc.free(r);
        } else {
            ok = false;
        }
    }

    if (ok) {
        let parent_needle_buf: [64]u8 = [0; 64];
        const parent_needle = std.fmt.bufPrint(&parent_needle_buf, "\"parentId\":{d}", .{buttons_id}) catch "";
        let node_needle_buf: [64]u8 = [0; 64];
        const node_needle = std.fmt.bufPrint(&node_needle_buf, "\"nodeId\":{d}", .{buttons_id}) catch "";

        let polls: u32 = 0;
        while (polls < 300) : (polls += 1) {
            if (journal.findEvent("DOM.setChildNodes", parent_needle) != null) break;
            * = usleep(10_000);
            client.session.pumpTimers();
            flushDomMutationsToJournal(client.session, &journal);
        }

        const has_count_upd = journal.findEvent("DOM.childNodeCountUpdated", node_needle) != null;
        const rebind_opt = journal.findEvent("DOM.setChildNodes", parent_needle);
        if (rebind_params := rebind_opt) {
            const has_invite = std.mem.indexOf(u8, rebind_params, "\"invite\"") != null;
            const has_tag_a = std.mem.indexOf(u8, rebind_params, "\"nodeName\":\"A\"") != null;
            ok = has_count_upd && has_invite && has_tag_a;
        } else {
            ok = false;
        }
    }

    recordCase(res, "dom-innerhtml-rebuild-demo", ok);
}

// ---------------------------------------------------------------------------
// 3. dom-mutation-events-demo (test/e2e/demo/dom-mutation-events-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runDomMutationEventsDemo(client: *DirectCdpClient, res: *SuiteResult) {
    let journal = EventJournal.init(client.alloc);
    defer journal.deinit();

    const html =
        "<!doctype html><html><head><title>mutation-events-probe</title></head>" ++
        "<body><div id=\"root\"><p id=\"hello\">hello</p></div>" ++
        "<script>window.__ready = true;</script></body></html>";

    let ok = setContentWithJournal(client, &journal, html);
    if (ok) {
        if (journal.countDomMutationEvents() != 0) ok = false;
    }

    if (ok) {
        const pre_res = evalWithJournal(
            client,
            &journal,
            "document.getElementById('hello').setAttribute('data-stage', 'pre-observe');",
        ) catch null;
        if (r := pre_res) {
            client.alloc.free(r);
        } else {
            ok = false;
        }
        if (journal.countDomMutationEvents() != 0) ok = false;
    }

    if (ok) {
        const en_res = sendWithJournal(client, &journal, "DOM.enable", "{}") catch null;
        if (r := en_res) client.alloc.free(r) else ok = false;
    }
    if (ok) {
        const doc_res = sendWithJournal(client, &journal, "DOM.getDocument", "{}") catch null;
        if (r := doc_res) {
            ok = extractJsonInt(r, "\"nodeId\":") != null;
            client.alloc.free(r);
        } else {
            ok = false;
        }
    }
    if (ok) {
        ok = queryNodeIdWithJournal(client, &journal, "#root") != null &&
            queryNodeIdWithJournal(client, &journal, "#hello") != null;
    }

    // Step 1: attributeModified
    if (ok) {
        journal.clear();
        const r1 = evalWithJournal(client, &journal, "document.getElementById('hello').setAttribute('data-tag', 'first-attr');") catch null;
        if (r := r1) client.alloc.free(r) else ok = false;
        if (ev := journal.findEvent("DOM.attributeModified", "\"name\":\"data-tag\"")) {
            ok = std.mem.indexOf(u8, ev, "\"value\":\"first-attr\"") != null &&
                extractJsonInt(ev, "\"nodeId\":") != null;
        } else {
            ok = false;
        }
    }

    // Step 2: attributeRemoved
    if (ok) {
        journal.clear();
        const r2 = evalWithJournal(client, &journal, "document.getElementById('hello').removeAttribute('data-tag');") catch null;
        if (r := r2) client.alloc.free(r) else ok = false;
        ok = journal.findEvent("DOM.attributeRemoved", "\"name\":\"data-tag\"") != null;
    }

    // Step 3: characterDataModified
    if (ok) {
        journal.clear();
        const r3 = evalWithJournal(client, &journal, "document.getElementById('hello').firstChild.data = 'world';") catch null;
        if (r := r3) client.alloc.free(r) else ok = false;
        if (ev := journal.findEvent("DOM.characterDataModified", "")) {
            ok = std.mem.indexOf(u8, ev, "\"characterData\":\"world\"") != null;
        } else {
            ok = false;
        }
    }

    // Step 4: childNodeInserted
    if (ok) {
        journal.clear();
        const r4 = evalWithJournal(
            client,
            &journal,
            "(() => { const span = document.createElement('span'); span.id = 'appended'; span.className = 'boxy'; span.textContent = 'buy milk'; document.getElementById('root').appendChild(span); })()",
        ) catch null;
        if (r := r4) client.alloc.free(r) else ok = false;
        if (ev := journal.findEvent("DOM.childNodeInserted", "")) {
            ok = std.mem.indexOf(u8, ev, "\"nodeName\":\"SPAN\"") != null &&
                std.mem.indexOf(u8, ev, "\"appended\"") != null &&
                std.mem.indexOf(u8, ev, "\"nodeValue\":\"buy milk\"") != null;
        } else {
            ok = false;
        }
    }

    // Step 5: childNodeRemoved
    if (ok) {
        journal.clear();
        const r5 = evalWithJournal(client, &journal, "(() => { const el = document.getElementById('appended'); el.parentNode.removeChild(el); })()") catch null;
        if (r := r5) client.alloc.free(r) else ok = false;
        ok = journal.findEvent("DOM.childNodeRemoved", "") != null;
    }

    // Step 6: 3 inserts + previousNodeId chain + barrier
    if (ok) {
        journal.clear();
        const r6 = evalWithJournal(
            client,
            &journal,
            "(() => { const root = document.getElementById('root'); const a = document.createElement('li'); a.textContent = 'buy'; const b = document.createElement('li'); b.textContent = 'ship'; const c = document.createElement('li'); c.textContent = 'win'; root.appendChild(a); root.appendChild(b); root.appendChild(c); root.setAttribute('data-batch-barrier', '1'); })()",
        ) catch null;
        if (r := r6) client.alloc.free(r) else ok = false;
        const has_barrier = journal.findEvent("DOM.attributeModified", "\"name\":\"data-batch-barrier\"") != null;
        let insert_ids: [3]i64 = [0, 0, 0];
        let insert_prevs: [3]i64 = [0, 0, 0];
        let ins_cnt: usize = 0;
        for (ev of journal.events.items) {
            if (std.mem.eql(u8, ev.method, "DOM.childNodeInserted")) {
                if (ins_cnt < 3) {
                    if (nid := extractJsonInt(ev.params_json, "\"node\":{\"nodeId\":")) {
                        insert_ids[ins_cnt] = nid;
                    } else if (nid2 := extractJsonInt(ev.params_json, "\"nodeId\":")) {
                        insert_ids[ins_cnt] = nid2;
                    }
                    if (pid := extractJsonInt(ev.params_json, "\"previousNodeId\":")) {
                        insert_prevs[ins_cnt] = pid;
                    }
                }
                ins_cnt += 1;
            }
        }
        ok = has_barrier && ins_cnt == 3 &&
            insert_ids[0] > 0 && insert_prevs[1] == insert_ids[0] &&
            insert_ids[1] > 0 && insert_prevs[2] == insert_ids[1];
    }

    // Step 7: input keydown updates IDL value without spurious attributeModified(value)
    if (ok) {
        journal.clear();
        const r7 = evalWithJournal(
            client,
            &journal,
            "(() => { const inp = document.createElement('input'); inp.id = 'todo-in'; inp.type = 'text'; document.getElementById('root').appendChild(inp); })()",
        ) catch null;
        if (r := r7) client.alloc.free(r) else ok = false;
        if (journal.findEvent("DOM.childNodeInserted", "\"nodeName\":\"INPUT\"") == null) ok = false;
    }
    if (ok) {
        journal.clear();
        const rf = evalWithJournal(client, &journal, "document.getElementById('todo-in').focus()") catch null;
        if (r := rf) client.alloc.free(r) else ok = false;
        const rk = sendWithJournal(
            client,
            &journal,
            "Input.dispatchKeyEvent",
            "{\"type\":\"keyDown\",\"text\":\"b\",\"key\":\"b\",\"code\":\"KeyB\",\"windowsVirtualKeyCode\":66}",
        ) catch null;
        if (r := rk) client.alloc.free(r) else ok = false;
        const val_ok = client.evalTrue("document.getElementById('todo-in').value === 'b'");
        const spurious = journal.findEvent("DOM.attributeModified", "\"name\":\"value\"") != null;
        ok = val_ok && !spurious;
    }

    recordCase(res, "dom-mutation-events-demo", ok);
}

// ---------------------------------------------------------------------------
// 4. dynamic-behavior-demo (test/e2e/demo/dynamic-behavior-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runDynamicBehaviorDemo(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.navigate("https://ks.invalid/__fixtures/dynamic-app.html");
    if (ok) {
        ok = waitEvalTrue(
            client,
            "document.getElementById('a')?.textContent === 'eval-total:42' && document.getElementById('b')?.textContent === 'items:apple,banana,cherry'",
            100,
        );
    }
    recordCase(res, "dynamic-behavior-demo", ok);
}

// ---------------------------------------------------------------------------
// 5. dynamic-import-bake-demo (test/e2e/demo/dynamic-import-bake-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runDynamicImportBakeDemo(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.navigate("https://ks.invalid/__fixtures/dynimport.html");
    if (ok) {
        ok = waitEvalTrue(
            client,
            "document.getElementById('out')?.hasAttribute('data-compute') === true",
            200,
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const el = document.getElementById('out');\n" ++
            "  return el !== null && el.getAttribute('data-compute') === '42' && el.textContent === 'val=42';\n" ++
            "})()",
        );
    }
    recordCase(res, "dynamic-import-bake-demo", ok);
}

// ---------------------------------------------------------------------------
// 6. element-scroll-demo (test/e2e/demo/element-scroll-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runElementScrollDemo(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(
            "<!doctype html><html><body style='margin:0;height:5000px'>" ++
            "<div id='outer' style='width:300px;height:300px;overflow:scroll;border:1px solid red;margin-top:100px'>" ++
            "<div id='inner' style='width:1000px;height:1500px;background:linear-gradient(red,blue)'></div>" ++
            "</div></body></html>",
        );
    }

    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const o = document.getElementById('outer');\n" ++
            "  return o.clientWidth > 0 && o.clientWidth <= 302 &&\n" ++
            "    o.clientHeight > 0 && o.clientHeight <= 302 &&\n" ++
            "    o.scrollWidth >= 998 && o.scrollWidth <= 1002 &&\n" ++
            "    o.scrollHeight >= 1498 && o.scrollHeight <= 1502 &&\n" ++
            "    o.scrollTop === 0 && o.scrollLeft === 0;\n" ++
            "})()",
        );
    }

    if (ok) {
        ok = client.evalTrue(
            "(async () => {\n" ++
            "  const o = document.getElementById('outer');\n" ++
            "  o.scrollTop = 200; o.scrollLeft = 100;\n" ++
            "  await new Promise((r) => setTimeout(r, 30));\n" ++
            "  const atOk = o.scrollTop === 200 && o.scrollLeft === 100;\n" ++
            "  o.scrollTop = 9999; o.scrollLeft = 9999;\n" ++
            "  await new Promise((r) => setTimeout(r, 30));\n" ++
            "  const hiOk = o.scrollTop > 0 && o.scrollTop < 9999;\n" ++
            "  o.scrollTop = -50; o.scrollLeft = -50;\n" ++
            "  await new Promise((r) => setTimeout(r, 30));\n" ++
            "  const loOk = o.scrollTop === 0 && o.scrollLeft === 0;\n" ++
            "  return atOk && hiOk && loOk;\n" ++
            "})()",
        );
    }

    if (ok) {
        ok = client.evalTrue(
            "(async () => {\n" ++
            "  const o = document.getElementById('outer');\n" ++
            "  o.scrollTop = 0;\n" ++
            "  const evs = [];\n" ++
            "  const onScroll = (e) => evs.push({ type: e.type, target: e.target.id, isTrusted: e.isTrusted });\n" ++
            "  o.addEventListener('scroll', onScroll);\n" ++
            "  o.addEventListener('scrollend', onScroll);\n" ++
            "  let winSaw = false;\n" ++
            "  const onWinScroll = () => { winSaw = true; };\n" ++
            "  window.addEventListener('scroll', onWinScroll, { capture: false });\n" ++
            "  o.scrollTop = 500;\n" ++
            "  await new Promise((r) => setTimeout(r, 80));\n" ++
            "  o.removeEventListener('scroll', onScroll);\n" ++
            "  o.removeEventListener('scrollend', onScroll);\n" ++
            "  window.removeEventListener('scroll', onWinScroll);\n" ++
            "  return evs.some((e) => e.type === 'scroll' && e.target === 'outer') &&\n" ++
            "    evs.some((e) => e.type === 'scrollend' && e.target === 'outer') &&\n" ++
            "    evs.every((e) => e.isTrusted === true) && !winSaw;\n" ++
            "})()",
        );
    }

    let cx: i32 = 50;
    let cy: i32 = 150;
    if (ok) {
        const rect_res = client.eval("(() => { const r = document.getElementById('outer').getBoundingClientRect(); return { left: r.left, top: r.top }; })()") catch null;
        if (r := rect_res) {
            if (lx := extractJsonFloat(r, "\"left\":")) {
                cx = @as(i32, @intFromFloat(lx)) + 50;
            }
            if (ty := extractJsonFloat(r, "\"top\":")) {
                cy = @as(i32, @intFromFloat(ty)) + 50;
            }
            client.alloc.free(r);
        } else {
            ok = false;
        }
    }

    if (ok) {
        ok = client.evalTrue("(() => { document.getElementById('outer').scrollTop = 0; window.scrollTo(0, 0); return true; })()");
        if (ok) ok = dispatchMouseEvent(client, "mouseMoved", cx, cy, 0, 0);
        if (ok) ok = dispatchMouseEvent(client, "mouseWheel", cx, cy, 0, 200);
        * = usleep(60_000);
        if (ok) {
            ok = client.evalTrue("document.getElementById('outer').scrollTop === 200 && window.scrollY === 0");
        }
    }

    if (ok) {
        ok = client.evalTrue("(() => { document.getElementById('outer').scrollTop = 9999; window.__maxSt = document.getElementById('outer').scrollTop; return true; })()");
        if (ok) ok = dispatchMouseEvent(client, "mouseWheel", cx, cy, 0, 400);
        * = usleep(60_000);
        if (ok) {
            ok = client.evalTrue("document.getElementById('outer').scrollTop === window.__maxSt && window.scrollY === 400");
        }
    }

    if (ok) {
        ok = client.evalTrue("(() => { document.getElementById('outer').scrollTop = 500; window.scrollTo(0, 0); return true; })()");
        if (ok) ok = dispatchMouseEvent(client, "mouseWheel", cx, cy, 0, -100);
        * = usleep(60_000);
        if (ok) {
            ok = client.evalTrue("document.getElementById('outer').scrollTop === 400");
        }
    }

    if (ok) {
        ok = client.evalTrue("(() => { document.getElementById('outer').scrollLeft = 0; document.getElementById('outer').scrollTop = 0; return true; })()");
        if (ok) ok = dispatchMouseEvent(client, "mouseWheel", cx, cy, 50, 0);
        * = usleep(60_000);
        if (ok) {
            ok = client.evalTrue("document.getElementById('outer').scrollLeft === 50");
        }
    }

    recordCase(res, "element-scroll-demo", ok);
}

// ---------------------------------------------------------------------------
// 7. forms-activation-demo (test/e2e/demo/forms-activation-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runFormsActivationDemo(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(
            "<!doctype html><html><body>" ++
            "<form id=\"f\">" ++
            "<input id=\"text\" name=\"q\" type=\"text\">" ++
            "<input id=\"email\" name=\"e\" type=\"email\">" ++
            "<button id=\"b1\" type=\"submit\" name=\"action\" value=\"save\">Save</button>" ++
            "<button id=\"b2\" type=\"button\">Plain</button>" ++
            "<button id=\"b3\" type=\"reset\">Reset</button>" ++
            "</form>" ++
            "<form id=\"f2\"><input id=\"t2\" name=\"x\" value=\"orig\"></form>" ++
            "</body></html>",
        );
    }

    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  window.__submits = 0;\n" ++
            "  window.__lastSubmitter = '';\n" ++
            "  document.getElementById('f').addEventListener('submit', (e) => {\n" ++
            "    window.__submits++;\n" ++
            "    window.__lastSubmitter = e.submitter ? e.submitter.id : 'null';\n" ++
            "    e.preventDefault();\n" ++
            "  });\n" ++
            "  document.getElementById('b1').click();\n" ++
            "  return window.__submits === 1 && window.__lastSubmitter === 'b1';\n" ++
            "})()",
        );
    }

    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const t = document.getElementById('text');\n" ++
            "  t.value = 'modified';\n" ++
            "  const m = t.value === 'modified';\n" ++
            "  document.getElementById('b3').click();\n" ++
            "  return m && t.value === '';\n" ++
            "})()",
        );
    }

    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  window.__submits = 0;\n" ++
            "  document.getElementById('b2').click();\n" ++
            "  return window.__submits === 0;\n" ++
            "})()",
        );
    }

    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  window.__submits = 0;\n" ++
            "  window.__lastSubmitter = 'MISSING';\n" ++
            "  document.getElementById('f').addEventListener('submit', (e) => {\n" ++
            "    window.__submits++;\n" ++
            "    window.__lastSubmitter = e.submitter ? e.submitter.id : 'null';\n" ++
            "    e.preventDefault();\n" ++
            "  });\n" ++
            "  document.getElementById('text').focus();\n" ++
            "  return true;\n" ++
            "})()",
        );
        if (ok) ok = dispatchKeyDown(client, "h", "KeyH", "h", 72);
        if (ok) ok = dispatchKeyUp(client, "h", "KeyH", 72);
        if (ok) ok = dispatchKeyDown(client, "e", "KeyE", "e", 69);
        if (ok) ok = dispatchKeyUp(client, "e", "KeyE", 69);
        if (ok) ok = dispatchKeyDown(client, "l", "KeyL", "l", 76);
        if (ok) ok = dispatchKeyUp(client, "l", "KeyL", 76);
        if (ok) ok = dispatchKeyDown(client, "l", "KeyL", "l", 76);
        if (ok) ok = dispatchKeyUp(client, "l", "KeyL", 76);
        if (ok) ok = dispatchKeyDown(client, "o", "KeyO", "o", 79);
        if (ok) ok = dispatchKeyUp(client, "o", "KeyO", 79);
        if (ok) ok = dispatchKeyDown(client, "Enter", "Enter", "\r", 13);
        if (ok) ok = dispatchKeyUp(client, "Enter", "Enter", 13);
        if (ok) {
            ok = waitEvalTrue(client, "window.__submits >= 1 && window.__lastSubmitter === 'b1'", 100);
        }
    }

    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  window.__submits = 0;\n" ++
            "  const b = document.getElementById('b1');\n" ++
            "  b.addEventListener('click', (e) => e.preventDefault(), { once: true });\n" ++
            "  b.click();\n" ++
            "  return window.__submits === 0;\n" ++
            "})()",
        );
    }

    recordCase(res, "forms-activation-demo", ok);
}

// ---------------------------------------------------------------------------
// 8. forms-dir-auto-value (test/e2e/demo/forms-dir-auto-value.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runFormsDirAutoValue(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(
            "<!doctype html><body>" ++
            "<input id=\"i\" dir=\"auto\">" ++
            "<input id=\"attr\" dir=\"auto\" value=\"&#x5D0;&#x5D1;\">" ++
            "<textarea id=\"t\" dir=\"auto\"></textarea>" ++
            "<input id=\"up\" type=\"TEXT\" style=\"font-size:32px;width:300px\">" ++
            "<input id=\"empty\" type=\"\" style=\"font-size:32px;width:300px\">" ++
            "<input id=\"unk\" type=\"bogus\" style=\"font-size:32px;width:300px\">" ++
            "<script>" ++
            "document.getElementById('up').value = 'upper';" ++
            "document.getElementById('empty').value = 'empty';" ++
            "document.getElementById('unk').value = 'unknown';" ++
            "</script></body>",
        );
    }

    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const i = document.getElementById('i');\n" ++
            "  const t = document.getElementById('t');\n" ++
            "  const emptyLtr = i.matches(':dir(ltr)');\n" ++
            "  i.value = '\\u05D0\\u05D1\\u05D2';\n" ++
            "  const rtlAfterValue = i.matches(':dir(rtl)');\n" ++
            "  const rtlComputed = getComputedStyle(i).direction;\n" ++
            "  i.value = 'abc';\n" ++
            "  const ltrAgain = i.matches(':dir(ltr)');\n" ++
            "  const attrRtl = document.getElementById('attr').matches(':dir(rtl)');\n" ++
            "  t.value = '\\u05D0\\u05D1';\n" ++
            "  const textareaRtl = t.matches(':dir(rtl)');\n" ++
            "  return emptyLtr === true && rtlAfterValue === true && rtlComputed === 'rtl' &&\n" ++
            "    ltrAgain === true && attrRtl === true && textareaRtl === true;\n" ++
            "})()",
        );
    }

    if (ok) {
        const shot0_opt = client.send("Page.captureScreenshot", "{\"format\":\"png\"}") catch null;
        if (shot0 := shot0_opt) {
            defer client.alloc.free(shot0);
            ok = client.evalTrue(
                "(() => { for (const id of ['up', 'empty', 'unk']) document.getElementById(id).value = ''; return true; })()",
            );
            if (ok) {
                const shot1_opt = client.send("Page.captureScreenshot", "{\"format\":\"png\"}") catch null;
                if (shot1 := shot1_opt) {
                    defer client.alloc.free(shot1);
                    ok = !std.mem.eql(u8, shot0, shot1);
                } else {
                    ok = false;
                }
            }
        } else {
            ok = false;
        }
    }

    recordCase(res, "forms-dir-auto-value", ok);
}

// ---------------------------------------------------------------------------
// 4-thread concurrent runner
// ---------------------------------------------------------------------------

fn worker1(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runDocumentFontsReady(&client, res);
    runDomInnerhtmlRebuildDemo(&client, res);
}

fn worker2(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runDomMutationEventsDemo(&client, res);
    runDynamicBehaviorDemo(&client, res);
}

fn worker3(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runDynamicImportBakeDemo(&client, res);
    runElementScrollDemo(&client, res);
}

fn worker4(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runFormsActivationDemo(&client, res);
    runFormsDirAutoValue(&client, res);
}

pub fn main() {
    let r1 = SuiteResult{};
    let r2 = SuiteResult{};
    let r3 = SuiteResult{};
    let r4 = SuiteResult{};

    const t0: i64 = nowMs();
    const cfg = std.Thread.SpawnConfig{ stack_size: 32 * 1024 * 1024 };

    const th1 = std.Thread.spawn(cfg, worker1, .{&r1}) catch null;
    const th2 = std.Thread.spawn(cfg, worker2, .{&r2}) catch null;
    const th3 = std.Thread.spawn(cfg, worker3, .{&r3}) catch null;
    const th4 = std.Thread.spawn(cfg, worker4, .{&r4}) catch null;

    if (t := th1) t.join();
    if (t := th2) t.join();
    if (t := th3) t.join();
    if (t := th4) t.join();

    const elapsed_ms: i64 = nowMs() - t0;
    const total_passed = r1.passed + r2.passed + r3.passed + r4.passed;
    const total_failed = r1.failed + r2.failed + r3.failed + r4.failed;
    std.debug.print("Direct CDP E2E Batch 53 Summary (4 threads): {d} passed, {d} failed in {d}ms\n", .{ total_passed, total_failed, elapsed_ms });
    if (total_failed > 0 || total_passed != 8) {
        std.process.exit(1);
    }
}
