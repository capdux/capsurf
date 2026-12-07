// test/e2e/cp/test_direct_cdp_e2e_batch23.cp
// Pure CP Direct-to-Kernel CDP E2E Test Suite - Batch 23 (4-thread concurrent, 32MB stack)

import { DirectCdpClient } from "./direct_cdp.cp";
import { CdpRequest, CdpEvent, MAX_CDP_EVENTS } from "../../../src/cdp/types.cp";
import { CdpDispatcher } from "../../../src/cdp/dispatch.cp";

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

fn waitForTrue(client: *DirectCdpClient, expr: []const u8, max_iters: usize): bool {
    let i: usize = 0;
    while (i < max_iters) : (i += 1) {
        if (client.evalTrue(expr)) return true;
        * = usleep(10_000);
    }
    return false;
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

fn evalWithLongTimeout(client: *DirectCdpClient, expr: []const u8, max_polls: usize): ([]u8)! {
    const cap = expr.len * 6 + 96;
    const buf = client.alloc.alloc(u8, cap)?;
    defer client.alloc.free(buf);

    let pos: usize = 0;
    if (!appendSliceLocal(buf, &pos, "{\"expression\":")) return error.OutOfMemory;
    if (!appendJsonQuotedLocal(buf, &pos, expr)) return error.OutOfMemory;
    if (!appendSliceLocal(buf, &pos, ",\"returnByValue\":true,\"awaitPromise\":true}")) return error.OutOfMemory;

    const id = client.next_id;
    client.next_id += 1;

    let out_evts: [MAX_CDP_EVENTS]CdpEvent = [CdpEvent{}; MAX_CDP_EVENTS];
    let evt_cnt: usize = 0;

    const req = CdpRequest{
        id: id,
        method: "Runtime.evaluate",
        params_raw: buf[0..pos],
    };
    const resp = CdpDispatcher.dispatch(client.session, req, client.out_buf, &out_evts, &evt_cnt);
    if (!resp.isOk()) {
        return error.CdpCommandFailed;
    }

    if (std.mem.eql(u8, resp.result_json, "{\"__capsurf_promise_pending\":true}")) {
        if (slot := client.session.takeLastParkedPromiseSlot()) {
            let polls: usize = 0;
            while (polls < max_polls) : (polls += 1) {
                let res_len: usize = 0;
                const st = client.session.tryResolveParkedPromiseSlot(slot, true, client.out_buf, &res_len);
                if (st == 0) {
                    * = usleep(1000);
                    continue;
                }
                client.session.freeParkedPromiseSlot(slot);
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

    return client.alloc.dupe(u8, resp.result_json);
}

fn evalResultJsonValue(alloc: std.mem.Allocator, raw: []const u8): ([]u8)? {
    const parsed = std.json.parseFromSlice(std.json.Value, alloc, raw, .{}) catch return null;
    defer parsed.deinit();
    if (parsed.value != .object) return null;
    if (parsed.value.object.get("exceptionDetails") != null) return null;
    const res_obj = parsed.value.object.get("result") orelse return null;
    if (res_obj != .object) return null;
    const val = res_obj.object.get("value") orelse return null;
    return std.json.Stringify.valueAlloc(alloc, val, .{}) catch null;
}

fn dispatchMouse(client: *DirectCdpClient, etype: []const u8, x: f64, y: f64, button: []const u8, buttons: u32, click_count: u32): bool {
    let buf: [256]u8 = [0; 256];
    const params = if (button.len > 0)
        std.fmt.bufPrint(
            &buf,
            "{{\"type\":\"{s}\",\"x\":{d:.2},\"y\":{d:.2},\"button\":\"{s}\",\"buttons\":{d},\"clickCount\":{d}}}",
            .{ etype, x, y, button, buttons, click_count },
        ) catch return false
    else
        std.fmt.bufPrint(
            &buf,
            "{{\"type\":\"{s}\",\"x\":{d:.2},\"y\":{d:.2}}}",
            .{ etype, x, y },
        ) catch return false;
    const res = client.send("Input.dispatchMouseEvent", params) catch return false;
    defer client.alloc.free(res);
    return std.mem.indexOf(u8, res, "\"error\"") == null;
}

fn clickSelectorCenter(client: *DirectCdpClient, selector: []const u8): bool {
    let expr_buf: [512]u8 = [0; 512];
    const expr = std.fmt.bufPrint(
        &expr_buf,
        "(function(){{ const el = document.querySelector('{s}'); if (!el) return null; const r = el.getBoundingClientRect(); return {{ x: r.left + r.width / 2, y: r.top + r.height / 2 }}; }})()",
        .{selector},
    ) catch return false;

    const raw = client.eval(expr) catch return false;
    defer client.alloc.free(raw);

    const parsed = std.json.parseFromSlice(std.json.Value, client.alloc, raw, .{}) catch return false;
    defer parsed.deinit();
    if (parsed.value != .object) return false;
    if (parsed.value.object.get("exceptionDetails") != null) return false;
    const res_obj = parsed.value.object.get("result") orelse return false;
    if (res_obj != .object) return false;
    const val = res_obj.object.get("value") orelse return false;
    if (val != .object) return false;
    const xv = val.object.get("x") orelse return false;
    const yv = val.object.get("y") orelse return false;

    const x: f64 = if (xv == .float) xv.float else if (xv == .integer) @floatFromInt(xv.integer) else return false;
    const y: f64 = if (yv == .float) yv.float else if (yv == .integer) @floatFromInt(yv.integer) else return false;

    if (!dispatchMouse(client, "mouseMoved", x, y, "", 0, 0)) return false;
    if (!dispatchMouse(client, "mousePressed", x, y, "left", 1, 1)) return false;
    if (!dispatchMouse(client, "mouseReleased", x, y, "left", 0, 1)) return false;
    return true;
}

// 1. awaited-eval-message-channel
fn runAwaitedEvalMessageChannel(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent("<main>awaited eval</main>");
    if (ok) {
        const raw1 = client.eval(
            "new Promise(resolve => {" ++
            "  let n = 0;" ++
            "  const channel = new MessageChannel();" ++
            "  channel.port1.onmessage = () => {" ++
            "    if (++n < 8) channel.port2.postMessage(0);" ++
            "    else resolve(n);" ++
            "  };" ++
            "  channel.port2.postMessage(0);" ++
            "})",
        ) catch "";
        if (raw1.len == 0) {
            ok = false;
        } else {
            defer client.alloc.free(raw1);
            if (val := evalResultJsonValue(client.alloc, raw1)) {
                defer client.alloc.free(val);
                ok = std.mem.eql(u8, val, "8");
            } else {
                ok = false;
            }
        }
    }

    if (ok) {
        ok = client.setContent("<main>timer ordering</main>");
        if (ok) {
            const raw2 = client.eval(
                "new Promise(resolve => {" ++
                "  const order = [];" ++
                "  setTimeout(() => {" ++
                "    order.push(\"timer-a\");" ++
                "    Promise.resolve().then(() => order.push(\"microtask-a\"));" ++
                "  }, 0);" ++
                "  setTimeout(() => {" ++
                "    order.push(\"timer-b\");" ++
                "    resolve(order);" ++
                "  }, 0);" ++
                "})",
            ) catch "";
            if (raw2.len == 0) {
                ok = false;
            } else {
                defer client.alloc.free(raw2);
                if (val := evalResultJsonValue(client.alloc, raw2)) {
                    defer client.alloc.free(val);
                    ok = std.mem.eql(u8, val, "[\"timer-a\",\"microtask-a\",\"timer-b\"]");
                } else {
                    ok = false;
                }
            }
        }
    }

    if (ok) {
        ok = client.setContent("<main>native ordering</main>");
        if (ok) {
            const raw3 = client.eval(
                "new Promise(resolve => {" ++
                "  const order = [];" ++
                "  setTimeout(() => order.push(\"timer\"), 0);" ++
                "  queueMicrotask(() => order.push(\"microtask\"));" ++
                "  setTimeout(() => resolve(order), 0);" ++
                "})",
            ) catch "";
            if (raw3.len == 0) {
                ok = false;
            } else {
                defer client.alloc.free(raw3);
                if (val := evalResultJsonValue(client.alloc, raw3)) {
                    defer client.alloc.free(val);
                    ok = std.mem.eql(u8, val, "[\"microtask\",\"timer\"]");
                } else {
                    ok = false;
                }
            }
        }
    }

    if (ok) {
        const raw4 = client.eval(
            "new Promise(resolve => {" ++
            "  const order = [];" ++
            "  const observer = new MutationObserver(() => order.push(\"observer\"));" ++
            "  observer.observe(document.body, { attributes: true });" ++
            "  setTimeout(() => order.push(\"timer\"), 0);" ++
            "  document.body.setAttribute(\"data-order\", \"1\");" ++
            "  setTimeout(() => {" ++
            "    observer.disconnect();" ++
            "    resolve(order);" ++
            "  }, 0);" ++
            "})",
        ) catch "";
        if (raw4.len == 0) {
            ok = false;
        } else {
            defer client.alloc.free(raw4);
            if (val := evalResultJsonValue(client.alloc, raw4)) {
                defer client.alloc.free(val);
                ok = std.mem.eql(u8, val, "[\"observer\",\"timer\"]");
            } else {
                ok = false;
            }
        }
    }

    recordCase(res, "awaited-eval-message-channel", ok);
}

// 2. awaited-eval-no-deadline
fn runAwaitedEvalNoDeadline(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent("<!doctype html><title>events</title><body></body>");
    if (ok) {
        const started = nowMs();
        const raw = evalWithLongTimeout(
            client,
            "new Promise((resolve) => setTimeout(() => resolve(\"late\"), 11000))",
            20_000,
        ) catch "";
        const elapsed = nowMs() - started;
        if (raw.len == 0) {
            ok = false;
        } else {
            defer client.alloc.free(raw);
            if (val := evalResultJsonValue(client.alloc, raw)) {
                defer client.alloc.free(val);
                ok = std.mem.eql(u8, val, "\"late\"") && elapsed > 10_500;
            } else {
                ok = false;
            }
        }
    }
    recordCase(res, "awaited-eval-no-deadline", ok);
}

// 3. img-data-url-load
fn runImgDataUrlLoad(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent("<body></body>");
    if (ok) {
        const raw = client.eval(
            "new Promise((resolve) => {" ++
            "  const out = {};" ++
            "  const settle = (key, img, type) => {" ++
            "    out[key] = type + ':' + img.naturalWidth + ':' + img.complete;" ++
            "    if (Object.keys(out).length === 2) resolve(out);" ++
            "  };" ++
            "  const ok = new Image();" ++
            "  ok.onload = () => settle('ok', ok, 'load');" ++
            "  ok.onerror = () => settle('ok', ok, 'error');" ++
            "  ok.src = 'data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAAIAAAACCAYAAABytg0kAAAAFElEQVR4nGP4z8DwnwEKGBgYGABQfgP9Qd1EnQAAAABJRU5ErkJggg==';" ++
            "  const bad = new Image();" ++
            "  bad.onload = () => settle('bad', bad, 'load');" ++
            "  bad.onerror = () => settle('bad', bad, 'error');" ++
            "  bad.src = 'data:image/png;base64,bm90IGFuIGltYWdl';" ++
            "  setTimeout(() => resolve(out), 5000);" ++
            "})",
        ) catch "";
        if (raw.len == 0) {
            ok = false;
        } else {
            defer client.alloc.free(raw);
            const parsed = std.json.parseFromSlice(std.json.Value, client.alloc, raw, .{}) catch null;
            if (p := parsed) {
                defer p.deinit();
                ok = false;
                if (p.value == .object && p.value.object.get("exceptionDetails") == null) {
                    if (res_obj := p.value.object.get("result")) {
                        if (res_obj == .object) {
                            if (val := res_obj.object.get("value")) {
                                if (val == .object) {
                                    const ok_v = val.object.get("ok");
                                    const bad_v = val.object.get("bad");
                                    if (ok_v != null && bad_v != null && ok_v.? == .string && bad_v.? == .string) {
                                        ok = std.mem.eql(u8, ok_v.?.string, "load:2:true") &&
                                            std.mem.eql(u8, bad_v.?.string, "error:0:true");
                                    }
                                }
                            }
                        }
                    }
                }
            } else {
                ok = false;
            }
        }
    }
    recordCase(res, "img-data-url-load", ok);
}

// 4. img-dimensions
fn runImgDimensions(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<!doctype html><html><head><meta charset=\"utf-8\"><title>img dimensions fixture</title></head><body>" ++
        "<img id=\"s1\" src=\"data:image/svg+xml,<svg xmlns='http://www.w3.org/2000/svg'></svg>\">" ++
        "<img id=\"s2\" src=\"data:image/svg+xml,<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 600 200'></svg>\">" ++
        "<img id=\"s3\" src=\"data:image/svg+xml,<svg xmlns='http://www.w3.org/2000/svg' width='60' viewBox='0 0 600 200'></svg>\">" ++
        "<img id=\"s4\" src=\"data:image/svg+xml,<svg xmlns='http://www.w3.org/2000/svg' width='60' height='40'></svg>\">" ++
        "<img id=\"r1\" width=\"10\" height=\"10\" src=\"data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAAQAAAAECAIAAAAmkwkpAAAAFElEQVR4nGM8ISfHAANMDEgANwcANHYBDK9qubUAAAAASUVORK5CYII=\">" ++
        "<img id=\"r2\" style=\"display:block\" src=\"data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAAQAAAAECAIAAAAmkwkpAAAAFElEQVR4nGM8ISfHAANMDEgANwcANHYBDK9qubUAAAAASUVORK5CYII=\">" ++
        "<p id=\"status\">init</p>" ++
        "<script>" ++
        "  window.addEventListener('load', function () {" ++
        "    var report = {};" ++
        "    function nat(id) {" ++
        "      var e = document.getElementById(id);" ++
        "      return e.naturalWidth + 'x' + e.naturalHeight;" ++
        "    }" ++
        "    report.svgDefault = nat('s1') === '300x150';" ++
        "    report.svgViewBoxRatio = nat('s2') === '300x100';" ++
        "    report.svgWidthPlusRatio = nat('s3') === '60x20';" ++
        "    report.svgBothAttrs = nat('s4') === '60x40';" ++
        "    report.rasterNatural = nat('r1') === '4x4';" ++
        "    var r1 = document.getElementById('r1');" ++
        "    report.rasterRenderedWidth = r1.width === 10;" ++
        "    r1.style.display = 'none';" ++
        "    r1.getBoundingClientRect();" ++
        "    report.rasterHiddenWidthFromAttr = r1.width === 10;" ++
        "    r1.removeAttribute('width');" ++
        "    report.rasterHiddenWidthFromNatural = r1.width === 4;" ++
        "    var r2 = document.getElementById('r2');" ++
        "    report.blockImgNotStretched = r2.width === 4 && r2.getBoundingClientRect().width === 4;" ++
        "    globalThis.__imgReport = JSON.stringify(report);" ++
        "    document.getElementById('status').textContent = 'done';" ++
        "  });" ++
        "</script></body></html>",
    );
    if (ok) {
        ok = waitForTrue(client, "Boolean(globalThis.__imgReport)", 300);
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "  const r = JSON.parse(globalThis.__imgReport);" ++
            "  return r.svgDefault === true &&" ++
            "    r.svgViewBoxRatio === true &&" ++
            "    r.svgWidthPlusRatio === true &&" ++
            "    r.svgBothAttrs === true &&" ++
            "    r.rasterNatural === true &&" ++
            "    r.rasterRenderedWidth === true &&" ++
            "    r.rasterHiddenWidthFromAttr === true &&" ++
            "    r.rasterHiddenWidthFromNatural === true &&" ++
            "    r.blockImgNotStretched === true;" ++
            "})()",
        );
    }
    recordCase(res, "img-dimensions", ok);
}

// 5. img-src-change
fn runImgSrcChange(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent("<!doctype html><body></body>");
    if (ok) {
        ok = client.evalTrue(
            "(async function(){" ++
            "  const got = await new Promise((resolve) => {" ++
            "    const img = document.createElement('img');" ++
            "    document.body.appendChild(img);" ++
            "    const events = [];" ++
            "    const done = () => resolve({ events, complete: img.complete, width: img.naturalWidth });" ++
            "    img.onload = () => { events.push('load'); done(); };" ++
            "    img.onerror = () => { events.push('error'); };" ++
            "    img.src = 'data:image/png;base64,bm90IGFuIGltYWdl';" ++
            "    img.src = 'data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAAIAAAACCAYAAABytg0kAAAAFElEQVR4nGP4z8DwnwEKGBgYGABQfgP9Qd1EnQAAAABJRU5ErkJggg==';" ++
            "    setTimeout(done, 5000);" ++
            "  });" ++
            "  return JSON.stringify(got.events) === '[\"load\"]' && got.complete === true && got.width > 0;" ++
            "})()",
        );
    }
    recordCase(res, "img-src-change", ok);
}

// 6. navigate-window-frames
fn runNavigateWindowFrames(client: *DirectCdpClient, res: *SuiteResult) {
    const next_url = "data:text/html,<title>Slow document</title><body>slow</body>";
    const en_res = client.send("Page.enable", "{}") catch "";
    let ok = en_res.len > 0;
    if (en_res.len > 0) client.alloc.free(en_res);

    if (ok) {
        ok = client.setContent(
            "<!doctype html><title>outgoing</title><script>" ++
            "  setTimeout(() => {" ++
            "    location.href = 'data:text/html,<title>Slow document</title><body>slow</body>';" ++
            "    setTimeout(() => {" ++
            "      const f = document.createElement('iframe');" ++
            "      f.src = 'data:text/html,<title>lifecycle</title>';" ++
            "      document.body.appendChild(f);" ++
            "    }, 10);" ++
            "  }, 150);" ++
            "</script>",
        );
    }
    if (ok) {
        ok = waitForTrue(client, "document.title === 'Slow document'", 500);
    }
    if (ok) {
        const ft_raw = client.send("Page.getFrameTree", "{}") catch "";
        if (ft_raw.len == 0) {
            ok = false;
        } else {
            defer client.alloc.free(ft_raw);
            const parsed = std.json.parseFromSlice(std.json.Value, client.alloc, ft_raw, .{}) catch null;
            if (p := parsed) {
                defer p.deinit();
                ok = false;
                if (p.value == .object) {
                    if (ft := p.value.object.get("frameTree")) {
                        if (ft == .object) {
                            const frame = ft.object.get("frame");
                            const children = ft.object.get("childFrames");
                            const children_empty = children == null || (children.? == .array && children.?.array.items.len == 0);
                            if (frame != null && frame.? == .object && children_empty) {
                                if (url_v := frame.?.object.get("url")) {
                                    if (url_v == .string) {
                                        ok = std.mem.eql(u8, url_v.string, next_url);
                                    }
                                }
                            }
                        }
                    }
                }
            } else {
                ok = false;
            }
        }
    }
    recordCase(res, "navigate-window-frames", ok);
}

// 7. label-activation-trust
fn runLabelActivationTrust(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<!doctype html>" ++
        "<input id=\"c\" type=\"checkbox\">" ++
        "<label for=\"c\"><span id=\"s\">Activate</span></label>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "  const control = document.querySelector('#c');" ++
            "  const span = document.querySelector('#s');" ++
            "  if (!control || !span) return false;" ++
            "  const clicks = [];" ++
            "  control.addEventListener('click', (event) => clicks.push(event.isTrusted));" ++
            "  const helper = Reflect.get(window, '__ksLabelActivate');" ++
            "  if (typeof helper === 'function') helper(span, { isTrusted: true });" ++
            "  return typeof helper === 'undefined' && clicks.length === 0 && control.checked === false;" ++
            "})()",
        );
    }

    if (ok) {
        ok = client.setContent(
            "<!doctype html>" ++
            "<input id=\"c\" type=\"checkbox\">" ++
            "<label for=\"c\"><span id=\"s\">Activate</span></label>" ++
            "<button id=\"other\" type=\"button\">Other</button>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "  const control = document.querySelector('#c');" ++
            "  const other = document.querySelector('#other');" ++
            "  if (!control || !other) return false;" ++
            "  control.dataset.overrideCalls = '0';" ++
            "  control.click = () => {" ++
            "    control.dataset.overrideCalls = String(Number(control.dataset.overrideCalls) + 1);" ++
            "  };" ++
            "  control.addEventListener('click', (event) => {" ++
            "    control.dataset.clickTrusted = String(event.isTrusted);" ++
            "  });" ++
            "  other.addEventListener('click', (event) => {" ++
            "    other.dataset.clickTrusted = String(event.isTrusted);" ++
            "  });" ++
            "  return true;" ++
            "})()",
        );
    }
    if (ok) {
        ok = clickSelectorCenter(client, "#s");
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "  const control = document.querySelector('#c');" ++
            "  const other = document.querySelector('#other');" ++
            "  if (!control || !other) return false;" ++
            "  other.click();" ++
            "  return other.dataset.clickTrusted === 'false' &&" ++
            "    control.checked === true &&" ++
            "    control.dataset.clickTrusted === 'true' &&" ++
            "    control.dataset.overrideCalls === '0';" ++
            "})()",
        );
    }
    recordCase(res, "label-activation-trust", ok);
}

// 8. label-svg-content-activation
fn runLabelSvgContentActivation(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<!doctype html>" ++
        "<input type=\"checkbox\" id=\"c\">" ++
        "<label for=\"c\" id=\"l\"></label>" ++
        "<script>" ++
        "  const ns = 'http://www.w3.org/2000/svg';" ++
        "  const svg = document.createElementNS(ns, 'svg');" ++
        "  svg.id = 'icon';" ++
        "  svg.setAttribute('width', '40');" ++
        "  svg.setAttribute('height', '40');" ++
        "  const rect = document.createElementNS(ns, 'rect');" ++
        "  rect.setAttribute('width', '40');" ++
        "  rect.setAttribute('height', '40');" ++
        "  rect.setAttribute('fill', 'red');" ++
        "  svg.appendChild(rect);" ++
        "  document.getElementById('l').appendChild(svg);" ++
        "</script>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "  const b = document.getElementById('icon').getBoundingClientRect();" ++
            "  const e = document.elementFromPoint(b.x + b.width / 2, b.y + b.height / 2);" ++
            "  return e !== null && e.namespaceURI === 'http://www.w3.org/2000/svg';" ++
            "})()",
        );
    }
    if (ok) {
        ok = clickSelectorCenter(client, "#icon");
    }
    if (ok) {
        ok = client.evalTrue("document.getElementById('c').checked === true");
    }
    recordCase(res, "label-svg-content-activation", ok);
}

fn worker1(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runAwaitedEvalMessageChannel(&client, res);
    runAwaitedEvalNoDeadline(&client, res);
}

fn worker2(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runImgDataUrlLoad(&client, res);
    runImgDimensions(&client, res);
}

fn worker3(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runImgSrcChange(&client, res);
    runNavigateWindowFrames(&client, res);
}

fn worker4(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runLabelActivationTrust(&client, res);
    runLabelSvgContentActivation(&client, res);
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
    std.debug.print("Direct CDP E2E Batch 23 Summary (4 threads): {d} passed, {d} failed in {d}ms\n", .{ total_passed, total_failed, elapsed_ms });
    if (total_failed > 0 || total_passed != 8) {
        std.process.exit(1);
    }
}
