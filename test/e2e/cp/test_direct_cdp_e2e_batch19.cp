// test/e2e/cp/test_direct_cdp_e2e_batch19.cp
// Pure CP Direct-to-Kernel CDP E2E Test Suite - Batch 19 (4-thread concurrent, 32MB stack)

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

fn extractJsonString(json: []const u8, key: []const u8): ([]const u8)? {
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

fn sendWithEvents(
    client: *DirectCdpClient,
    method: []const u8,
    params_json: []const u8,
    out_evts: *[MAX_CDP_EVENTS]CdpEvent,
    evt_cnt: *usize,
): ([]u8)! {
    const id = client.next_id;
    client.next_id += 1;

    const req = CdpRequest{
        id: id,
        method: method,
        params_raw: params_json,
    };
    const resp = CdpDispatcher.dispatch(client.session, req, client.out_buf, out_evts, evt_cnt);
    if (!resp.isOk()) {
        return error.CdpCommandFailed;
    }
    return client.alloc.dupe(u8, resp.result_json);
}

// 1. pixel-free-shaping-fonts (computed-style / shaping-metrics)
fn runPixelFreeShapingFonts(client: *DirectCdpClient, res: *SuiteResult) {
    const html =
        "<!doctype html><html><head><meta charset=\"utf-8\" /><title>shaping-metrics</title>" ++
        "<style>" ++
        "body { margin: 0; font-family: sans-serif; }" ++
        "span, code { display: inline-block; font-size: 24px; }" ++
        "#b { font-weight: 700; }" ++
        "#i { font-style: italic; }" ++
        "#s { font-family: serif; }" ++
        "</style></head><body>" ++
        "<div><span id=\"r\">Hamburgefonstiv 0123</span></div>" ++
        "<div><span id=\"b\">Hamburgefonstiv 0123</span></div>" ++
        "<div><span id=\"i\">Hamburgefonstiv 0123</span></div>" ++
        "<div><span id=\"s\">Hamburgefonstiv 0123</span></div>" ++
        "<div><code id=\"m\">Hamburgefonstiv 0123</code></div>" ++
        "<ul><li id=\"l\">arrow \u{2192} dingbat \u{2756}</li></ul>" ++
        "</body></html>";

    let ok = client.setContent(html);
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const ids = ['r','b','i','s','m','l'];" ++
            "const out = {};" ++
            "for (const id of ids) {" ++
            "  const w = document.getElementById(id).getBoundingClientRect().width;" ++
            "  if (typeof w !== 'number' || !Number.isFinite(w) || !(w > 0)) return false;" ++
            "  out[id] = w;" ++
            "}" ++
            "const csB = getComputedStyle(document.getElementById('b'));" ++
            "const csI = getComputedStyle(document.getElementById('i'));" ++
            "return out.b >= out.r && csB.fontWeight !== '' && csI.fontStyle === 'italic';" ++
            "})()",
        );
    }
    if (ok) {
        const stats = client.send("Kitesurf.getMemoryStats", "{}") catch {
            ok = false;
            recordCase(res, "pixel-free-shaping-fonts", ok);
            return;
        };
        defer client.alloc.free(stats);
        if (std.mem.indexOf(u8, stats, "\"total\"") == null &&
            std.mem.indexOf(u8, stats, "\"wasmDeltaBytes\"") == null) {
            ok = false;
        }
    }
    recordCase(res, "pixel-free-shaping-fonts", ok);
}

// 2. post-load-settle
fn runPostLoadSettleCase(
    client: *DirectCdpClient,
    probe: []const u8,
    html: []const u8,
    check_js: []const u8,
): bool {
    const full = std.fmt.allocPrint(client.alloc, "{s}{s}", .{ probe, html }) catch return false;
    defer client.alloc.free(full);

    if (!client.setContent(full)) return false;

    const expr = std.fmt.allocPrint(
        client.alloc,
        "(function(){{" ++
        "const r = {{" ++
        "  turns: (globalThis.__ks_zeroTurns | 0) - (globalThis.__ks_mine | 0)," ++
        "  mine: globalThis.__ks_mine | 0," ++
        "  step: (document.getElementById('h') || {{}}).getAttribute ? document.getElementById('h').getAttribute('data-step') : null," ++
        "  title: document.title" ++
        "}};" ++
        "return {s};" ++
        "}})()",
        .{check_js},
    ) catch return false;
    defer client.alloc.free(expr);

    return client.evalTrue(expr);
}

fn runPostLoadSettle(client: *DirectCdpClient, res: *SuiteResult) {
    const probe =
        "<script>(function(){" ++
        "var real = globalThis.setTimeout;" ++
        "globalThis.__ks_zeroTurns = 0;" ++
        "globalThis.__ks_mine = 0;" ++
        "globalThis.setTimeout = function(fn, ms){" ++
        "  if (!ms) globalThis.__ks_zeroTurns++;" ++
        "  return real.apply(globalThis, arguments);" ++
        "};" ++
        "})();</script>";

    const settle_static = "<title>settle static</title><h1 id=\"h\">static</h1>";
    const settle_chained =
        "<title>settle chained</title><h1 id=\"h\">chained</h1>" ++
        "<script>window.addEventListener('load', function(){" ++
        "  var el = document.getElementById('h');" ++
        "  el.setAttribute('data-step', '1');" ++
        "  globalThis.__ks_mine++;" ++
        "  setTimeout(function(){" ++
        "    el.setAttribute('data-step', '2');" ++
        "    Promise.resolve().then(function(){" ++
        "      globalThis.__ks_mine++;" ++
        "      setTimeout(function(){" ++
        "        el.setAttribute('data-step', '3');" ++
        "        document.title = 'SETTLED:3';" ++
        "      }, 0);" ++
        "    });" ++
        "  }, 0);" ++
        "});</script>";
    const resource_quiet_chain =
        "<title>resource quiet chain</title><h1 id=\"h\">quiet</h1>" ++
        "<script>" ++
        "var el = document.getElementById('h');" ++
        "globalThis.__ks_mine++;" ++
        "setTimeout(function(){" ++
        "  el.setAttribute('data-step', '1');" ++
        "  globalThis.__ks_mine++;" ++
        "  setTimeout(function(){" ++
        "    el.setAttribute('data-step', '2');" ++
        "    globalThis.__ks_mine++;" ++
        "    setTimeout(function(){" ++
        "      el.setAttribute('data-step', '3');" ++
        "      document.title = 'RESOURCE_QUIET_SETTLED';" ++
        "    }, 0);" ++
        "  }, 0);" ++
        "}, 0);" ++
        "</script>";
    const settle_microtask_chain =
        "<title>settle microtask chain</title><h1 id=\"h\">chain</h1>" ++
        "<script>window.addEventListener('load', function(){" ++
        "  var p = Promise.resolve();" ++
        "  for (var i = 0; i < 12; i++) { p = p.then(function(){ return null; }); }" ++
        "  p.then(function(){" ++
        "    document.getElementById('h').setAttribute('data-step', 'deep');" ++
        "    document.title = 'CHAIN_SETTLED';" ++
        "  });" ++
        "});</script>";
    const settle_late_timer =
        "<title>settle late timer</title><h1 id=\"h\">late</h1>" ++
        "<script>window.addEventListener('load', function(){" ++
        "  setTimeout(function(){ document.title = 'LATE_FIRED'; }, 30000);" ++
        "  document.title = 'SETTLE_LATE_READY';" ++
        "});</script>";
    const settle_timer_ticker =
        "<title>settle timer ticker</title><h1 id=\"h\">ticker</h1>" ++
        "<script>window.addEventListener('load', function(){" ++
        "  function tick(){ globalThis.__ks_mine++; setTimeout(tick, 0); }" ++
        "  globalThis.__ks_mine++;" ++
        "  setTimeout(tick, 0);" ++
        "  document.title = 'TIMER_TICKER_READY';" ++
        "});</script>";
    const settle_mutation_ticker =
        "<title>settle mutation ticker</title><h1 id=\"h\">mutating</h1>" ++
        "<script>window.addEventListener('load', function(){" ++
        "  var n = 0;" ++
        "  function tick(){ n++; document.getElementById('h').setAttribute('data-tick', String(n)); globalThis.__ks_mine++; setTimeout(tick, 0); }" ++
        "  globalThis.__ks_mine++;" ++
        "  setTimeout(tick, 0);" ++
        "  document.title = 'MUTATION_TICKER_READY';" ++
        "});</script>";

    let ok = true;
    if (!runPostLoadSettleCase(client, probe, settle_static, "r.mine === 0 && r.turns === 0")) ok = false;
    if (ok && !runPostLoadSettleCase(client, probe, settle_chained, "r.step === '3' && r.title === 'SETTLED:3' && r.turns > 0 && r.turns <= 4")) ok = false;
    if (ok && !runPostLoadSettleCase(client, probe, resource_quiet_chain, "r.step === '3' && r.title === 'RESOURCE_QUIET_SETTLED'")) ok = false;
    if (ok && !runPostLoadSettleCase(client, probe, settle_microtask_chain, "r.step === 'deep' && r.title === 'CHAIN_SETTLED' && r.turns <= 1")) ok = false;
    if (ok && !runPostLoadSettleCase(client, probe, settle_late_timer, "r.title === 'SETTLE_LATE_READY' && r.turns <= 1")) ok = false;
    if (ok && !runPostLoadSettleCase(client, probe, settle_timer_ticker, "r.title === 'TIMER_TICKER_READY' && r.turns <= 1")) ok = false;
    if (ok && !runPostLoadSettleCase(client, probe, settle_mutation_ticker, "r.title === 'MUTATION_TICKER_READY' && r.turns > 0 && r.turns <= 4")) ok = false;

    recordCase(res, "post-load-settle", ok);
}

// 3. percent-margin-basis
fn runPercentMarginBasis(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(1000, 800);
    if (ok) {
        ok = client.setContent(
            "<style>" ++
            "  body { margin: 0; }" ++
            "  #cb { width: 800px; padding: 0 50px; box-sizing: border-box; }" ++
            "  #cb > div { height: 8px; }" ++
            "  #ml { margin-left: 50%; }" ++
            "  #mlc { margin-left: calc(50% - 100px); }" ++
            "  #mr { margin-right: 50%; }" ++
            "  #col { width: 800px; margin: 0 auto; padding: 0 48px; box-sizing: border-box; }" ++
            "  #bleed { inline-size: 100vw; margin-inline: calc(50% - 50vw); height: 8px; }" ++
            "</style>" ++
            "<div id=\"cb\">" ++
            "  <div id=\"ml\"></div>" ++
            "  <div id=\"mlc\"></div>" ++
            "  <div id=\"mr\"></div>" ++
            "</div>" ++
            "<div id=\"col\"><div id=\"bleed\"></div></div>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const cb = document.getElementById('cb');" ++
            "const contentLeft = cb.getBoundingClientRect().x + parseFloat(getComputedStyle(cb).paddingLeft);" ++
            "const rel = (id) => { const r = document.getElementById(id).getBoundingClientRect(); return [Math.round(r.x - contentLeft), Math.round(r.width)]; };" ++
            "const bleed = document.getElementById('bleed').getBoundingClientRect();" ++
            "const res = { ml: rel('ml'), mlc: rel('mlc'), mr: rel('mr'), bleed: [Math.round(bleed.x), Math.round(bleed.right)] };" ++
            "return JSON.stringify(res) === JSON.stringify({ ml: [350, 350], mlc: [250, 450], mr: [0, 350], bleed: [0, 1000] });" ++
            "})()",
        );
    }
    recordCase(res, "percent-margin-basis", ok);
}

// 4. raf-overrun-frame-gap
fn runRafOverrunFrameGap(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<canvas id=\"c\" width=\"200\" height=\"100\"></canvas>" ++
        "<script>" ++
        "  window.__gaps = [];" ++
        "  let lastEnd = 0;" ++
        "  const ctx = document.getElementById('c').getContext('2d');" ++
        "  function frame() {" ++
        "    const start = Date.now();" ++
        "    if (lastEnd) window.__gaps.push(start - lastEnd);" ++
        "    while (Date.now() - start < 30) {}" ++
        "    ctx.fillStyle = window.__gaps.length % 2 ? '#f00' : '#00f';" ++
        "    ctx.fillRect(0, 0, 200, 100);" ++
        "    lastEnd = Date.now();" ++
        "    if (window.__gaps.length < 30) requestAnimationFrame(frame);" ++
        "  }" ++
        "  requestAnimationFrame(frame);" ++
        "</script>",
    );
    if (ok) {
        const sc_start = client.send("Page.startScreencast", "{\"format\":\"jpeg\",\"everyNthFrame\":1}") catch {
            ok = false;
            recordCase(res, "raf-overrun-frame-gap", ok);
            return;
        };
        client.alloc.free(sc_start);

        let polls: usize = 0;
        let ready = false;
        while (polls < 400) : (polls += 1) {
            if (client.evalTrue("window.__gaps && window.__gaps.length >= 30")) {
                ready = true;
                break;
            }
            * = usleep(16000);
        }

        const sc_stop = client.send("Page.stopScreencast", "{}") catch "";
        if (sc_stop.len > 0) client.alloc.free(sc_stop);

        if (!ready) {
            ok = false;
        } else {
            ok = client.evalTrue(
                "window.__gaps.length >= 30 && Math.min(...window.__gaps) >= 15",
            );
        }
    }
    recordCase(res, "raf-overrun-frame-gap", ok);
}

// 5. raf-wrap-reentrancy
fn runRafWrapReentrancy(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<!doctype html><title>dynprobe-raf</title><body>" ++
        "<div id=\"out\" data-status=\"pending\"></div>" ++
        "<pre id=\"results\" data-done=\"0\"></pre>" ++
        "<script>" ++
        "const orig = window.requestAnimationFrame;" ++
        "globalThis.requestAnimationFrame = (cb) => orig(cb);" ++
        "function run(el) {" ++
        "  return new Promise((resolve) => {" ++
        "    const t = setTimeout(() => { el.setAttribute('data-status', 'raf-timeout'); resolve('timeout'); }, 8000);" ++
        "    try {" ++
        "      requestAnimationFrame(() => {" ++
        "        clearTimeout(t);" ++
        "        el.setAttribute('data-status', 'raf-fired');" ++
        "        resolve('ok');" ++
        "      });" ++
        "    } catch (e) {" ++
        "      clearTimeout(t);" ++
        "      el.setAttribute('data-status', 'raf-threw');" ++
        "      resolve('threw');" ++
        "    }" ++
        "  });" ++
        "}" ++
        "run(document.getElementById('out')).then((v) => {" ++
        "  const el = document.getElementById('results');" ++
        "  el.textContent = JSON.stringify({ raf: v ?? null, status: document.getElementById('out').getAttribute('data-status') });" ++
        "  el.setAttribute('data-done', '1');" ++
        "});" ++
        "</script></body>",
    );
    if (ok) {
        let polls: usize = 0;
        let done = false;
        while (polls < 300) : (polls += 1) {
            if (client.evalTrue("document.getElementById('results')?.getAttribute('data-done') === '1'")) {
                done = true;
                break;
            }
            * = usleep(10000);
        }
        if (!done) {
            ok = false;
        } else {
            ok = client.evalTrue(
                "(function(){" ++
                "const out = JSON.parse(document.getElementById('results')?.textContent ?? '{}');" ++
                "return out.status === 'raf-fired' && out.raf === 'ok';" ++
                "})()",
            );
        }
    }
    recordCase(res, "raf-wrap-reentrancy", ok);
}

// 6. reentrant-new-function-scope
fn runReentrantNewFunctionScope(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<script>" ++
        "  window.mk = function (params, body) { return new Function(params, body); };" ++
        "</script>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const body = \"return a + '/' + b + '/' + Array.prototype.slice.call(arguments).join(',');\";" ++
            "const mk = window.mk;" ++
            "const out = {};" ++
            "out.topLevel = mk('a,b', body)(11, 22);" ++
            "function outer(q) { const z = q; return mk('a,b', body)(11, 22) + '|' + z; }" ++
            "out.inFunction = outer('Q');" ++
            "function lvl1(p1) { return (function lvl2(p2) { return mk('a,b', body)(11, 22) + '|' + p1 + p2; })('2'); }" ++
            "out.nested = lvl1('1');" ++
            "return out.topLevel === '11/22/11,22' && out.inFunction === '11/22/11,22|Q' && out.nested === '11/22/11,22|12';" ++
            "})()",
        );
    }
    recordCase(res, "reentrant-new-function-scope", ok);
}

// 7. runtime-get-heap-usage
fn runRuntimeGetHeapUsage(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<!doctype html><html><head><meta charset=\"utf-8\" /><title>kitesurf lifecycle fixture</title>" ++
        "<script>" ++
        "  globalThis.__ks_lifecycle_log = [];" ++
        "  globalThis.__ks_lifecycle_push = (label) => globalThis.__ks_lifecycle_log.push({ label, readyState: document.readyState });" ++
        "  globalThis.__ks_lifecycle_push('inline-1');" ++
        "  document.addEventListener('DOMContentLoaded', () => globalThis.__ks_lifecycle_push('DOMContentLoaded'));" ++
        "  window.addEventListener('load', () => globalThis.__ks_lifecycle_push('load'));" ++
        "</script></head><body><h1 id=\"hdr\">lifecycle</h1></body></html>",
    );
    if (ok) {
        const usage = client.send("Runtime.getHeapUsage", "{}") catch {
            ok = false;
            recordCase(res, "runtime-get-heap-usage", ok);
            return;
        };
        defer client.alloc.free(usage);
        if (std.mem.indexOf(u8, usage, "\"usedSize\":") == null ||
            std.mem.indexOf(u8, usage, "\"totalSize\":") == null) {
            ok = false;
        }
    }
    if (ok) {
        const shot = client.send("Page.captureScreenshot", "{\"format\":\"png\"}") catch {
            ok = false;
            recordCase(res, "runtime-get-heap-usage", ok);
            return;
        };
        defer client.alloc.free(shot);
        if (std.mem.indexOf(u8, shot, "\"data\":\"") == null) {
            ok = false;
        }
    }
    if (ok) {
        const stats = client.send("Kitesurf.getMemoryStats", "{}") catch {
            ok = false;
            recordCase(res, "runtime-get-heap-usage", ok);
            return;
        };
        defer client.alloc.free(stats);
        if (std.mem.indexOf(u8, stats, "\"total\":") == null ||
            std.mem.indexOf(u8, stats, "\"engineBytes\":") == null ||
            std.mem.indexOf(u8, stats, "\"pageScriptBytes\":") == null ||
            std.mem.indexOf(u8, stats, "\"rendererBytes\":") == null) {
            ok = false;
        }
    }
    recordCase(res, "runtime-get-heap-usage", ok);
}

// 8. runtime-remote-object-classname
fn runRuntimeRemoteObjectClassname(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent("<!doctype html><main>class names</main>");
    let global_obj_id_buf: [256]u8 = [0; 256];
    let global_obj_id: []const u8 = "";

    if (ok) {
        const g_res = client.send("Runtime.evaluate", "{\"expression\":\"globalThis\",\"returnByValue\":false}") catch {
            ok = false;
            recordCase(res, "runtime-remote-object-classname", ok);
            return;
        };
        defer client.alloc.free(g_res);
        if (oid := extractJsonString(g_res, "objectId")) {
            if (oid.len > 0 && oid.len <= global_obj_id_buf.len) {
                @memcpy(global_obj_id_buf[0..oid.len], oid);
                global_obj_id = global_obj_id_buf[0..oid.len];
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }
    }

    if (ok) {
        const eval_exprs: [2][]const u8 = [
            "{\"expression\":\"({ answer: 42 })\",\"returnByValue\":false}",
            "{\"expression\":\"[1, 2, 3]\",\"returnByValue\":false}",
        ];
        const eval_classes: [2][]const u8 = [ "\"className\":\"Object\"", "\"className\":\"Array\"" ];
        let idx: usize = 0;
        while (idx < 2) : (idx += 1) {
            const r = client.send("Runtime.evaluate", eval_exprs[idx]) catch {
                ok = false;
                break;
            };
            defer client.alloc.free(r);
            if (std.mem.indexOf(u8, r, "\"exceptionDetails\"") != null ||
                std.mem.indexOf(u8, r, eval_classes[idx]) == null ||
                extractJsonString(r, "objectId") == null) {
                ok = false;
                break;
            }
        }
    }

    if (ok) {
        const fn_decls: [3][]const u8 = [
            "function () { return { answer: 42 }; }",
            "function () { return [1, 2, 3]; }",
            "function () { return function named() {}; }",
        ];
        const fn_classes: [3][]const u8 = [
            "\"className\":\"Object\"",
            "\"className\":\"Array\"",
            "\"className\":\"Function\"",
        ];
        let idx: usize = 0;
        while (idx < 3) : (idx += 1) {
            const params = std.fmt.allocPrint(
                client.alloc,
                "{{\"objectId\":\"{s}\",\"functionDeclaration\":\"{s}\",\"returnByValue\":false,\"awaitPromise\":true}}",
                .{ global_obj_id, fn_decls[idx] },
            ) catch {
                ok = false;
                break;
            };
            defer client.alloc.free(params);
            const r = client.send("Runtime.callFunctionOn", params) catch {
                ok = false;
                break;
            };
            defer client.alloc.free(r);
            if (std.mem.indexOf(u8, r, "\"exceptionDetails\"") != null ||
                std.mem.indexOf(u8, r, fn_classes[idx]) == null ||
                extractJsonString(r, "objectId") == null) {
                ok = false;
                break;
            }
        }
    }

    if (ok) {
        const en = client.send("Runtime.enable", "{}") catch "";
        if (en.len > 0) client.alloc.free(en);

        let evts: [MAX_CDP_EVENTS]CdpEvent = [CdpEvent{}; MAX_CDP_EVENTS];
        let evt_cnt: usize = 0;
        const log_res = sendWithEvents(
            client,
            "Runtime.evaluate",
            "{\"expression\":\"console.log({ answer: 42 }, [1, 2, 3], function named() {})\",\"returnByValue\":true}",
            &evts,
            &evt_cnt,
        ) catch {
            ok = false;
            recordCase(res, "runtime-remote-object-classname", ok);
            return;
        };
        defer client.alloc.free(log_res);

        let found_console = false;
        let i: usize = 0;
        while (i < evt_cnt) : (i += 1) {
            if (std.mem.eql(u8, evts[i].method, "Runtime.consoleAPICalled")) {
                const p = evts[i].params_json;
                if (std.mem.indexOf(u8, p, "\"className\":\"Object\"") != null &&
                    std.mem.indexOf(u8, p, "\"className\":\"Array\"") != null &&
                    std.mem.indexOf(u8, p, "\"className\":\"Function\"") != null) {
                    found_console = true;
                    break;
                }
            }
        }
        if (!found_console) ok = false;
    }

    recordCase(res, "runtime-remote-object-classname", ok);
}

fn worker1(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runPixelFreeShapingFonts(&client, res);
    runPostLoadSettle(&client, res);
}

fn worker2(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runPercentMarginBasis(&client, res);
    runRafOverrunFrameGap(&client, res);
}

fn worker3(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runRafWrapReentrancy(&client, res);
    runReentrantNewFunctionScope(&client, res);
}

fn worker4(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runRuntimeGetHeapUsage(&client, res);
    runRuntimeRemoteObjectClassname(&client, res);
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
    std.debug.print("Direct CDP E2E Batch 19 Summary (4 threads): {d} passed, {d} failed in {d}ms\n", .{ total_passed, total_failed, elapsed_ms });
    if (total_failed > 0 || total_passed != 8) {
        std.process.exit(1);
    }
}
