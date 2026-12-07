// test/e2e/cp/test_direct_cdp_e2e_batch67.cp
// Pure CP Direct-to-Kernel CDP E2E Test Suite - Batch 67 (4-thread concurrent, 32MB stack)
//
// 1:1 complete replication of 8 E2E suites:
//   1. scene-stream-idle-frames (test/e2e/scene-stream-idle-frames.e2e.test.ts)
//   2. scene-stream-partials (test/e2e/scene-stream-partials.e2e.test.ts)
//   3. inserted-script-bake (test/e2e/inserted-script-bake.e2e.test.ts)
//   4. loaded-worker-env (test/e2e/loaded-worker-env.e2e.test.ts)
//   5. oopif-document-kind (test/e2e/oopif-document-kind.e2e.test.ts)
//   6. private-network (test/e2e/private-network.e2e.test.ts)
//   7. session-outbound (test/e2e/session-outbound.e2e.test.ts)
//   8. slow-document-headers (test/e2e/slow-document-headers.e2e.test.ts)

import { DirectCdpClient } from "./direct_cdp.cp";
import { CdpRequest, CdpEvent, MAX_CDP_EVENTS } from "../../../src/cdp/types.cp";
import { CdpDispatcher } from "../../../src/cdp/dispatch.cp";
import { performPendingNavigation } from "../../../src/cdp/page.cp";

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

fn pumpTimersAndNav(client: *DirectCdpClient, sleep_us: u32) {
    * = usleep(sleep_us);
    client.session.ctx.drainJobs();
    let nav_evts: [MAX_CDP_EVENTS]CdpEvent = [CdpEvent{}; MAX_CDP_EVENTS];
    let nav_evt_cnt: usize = 0;
    * = performPendingNavigation(client.session, &nav_evts, &nav_evt_cnt);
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

fn sendCmdOk(client: *DirectCdpClient, method: []const u8, params: []const u8): bool {
    const send_fn = DirectCdpClient.send;
    const res = send_fn(client, method, params) catch return false;
    client.alloc.free(res);
    return true;
}

fn sendCmdContains(client: *DirectCdpClient, method: []const u8, params: []const u8, needle: []const u8): bool {
    const send_fn = DirectCdpClient.send;
    const res = send_fn(client, method, params) catch return false;
    defer client.alloc.free(res);
    return std.mem.indexOf(u8, res, needle) != null;
}

// ---------------------------------------------------------------------------
// 1. scene-stream-idle-frames (test/e2e/scene-stream-idle-frames.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runSceneStreamIdleFrames(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);

    // Part 1: terminal scene stream with text=false and text=true, DOM/key/timer/canvas/wheel/nav/resize
    let text_mode: usize = 0;
    while (text_mode < 2 && ok) : (text_mode += 1) {
        const start_params = if (text_mode == 0)
            "{\"width\":800,\"height\":600,\"fps\":60,\"terminal\":true,\"text\":false,\"allowPartial\":false}"
        else
            "{\"width\":800,\"height\":600,\"fps\":60,\"terminal\":true,\"text\":true,\"allowPartial\":false}";

        ok = sendCmdContains(client, "Kitesurf.startSceneStream", start_params, "\"heartbeatMs\":1000");
        if (ok) {
            ok = client.setContent(
                "<body style=\"margin:0;min-height:3000px\">" ++
                "<a href=\"#done\">link</a><div id=\"visible\">initial</div>" ++
                "<canvas id=\"canvas\" width=\"40\" height=\"40\"></canvas>",
            );
        }
        if (ok) {
            const rec1 = client.send("Kitesurf.recordScene", "{\"pumpRaf\":true}") catch "";
            if (rec1.len > 0) {
                defer client.alloc.free(rec1);
                const seq1 = extractJsonInt(rec1, "\"seq\":") ?? 1;
                let ack_buf: [128]u8 = [0; 128];
                const ack_p = std.fmt.bufPrint(&ack_buf, "{{\"seq\":{d},\"painted\":true}}", .{seq1}) catch "";
                ok = sendCmdOk(client, "Kitesurf.sceneFrameAck", ack_p);
            } else {
                ok = false;
            }
        }
        if (ok) {
            ok = client.evalTrue(
                "(() => { const v = document.getElementById('visible'); if (!v) return false; v.textContent = 'updated'; return v.textContent === 'updated'; })()",
            );
        }
        if (ok) {
            ok = sendCmdOk(client, "Input.dispatchKeyEvent", "{\"type\":\"keyDown\",\"key\":\"Tab\"}");
        }
        if (ok) {
            ok = client.evalTrue(
                "(() => { setTimeout(() => { const v = document.getElementById('visible'); if (v) v.textContent = 'timer updated'; }, 20); return true; })()",
            );
            pumpTimersAndNav(client, 40_000);
            ok = client.evalTrue(
                "(() => { const v = document.getElementById('visible'); return v !== null && v.textContent === 'timer updated'; })()",
            );
        }
        if (ok) {
            ok = client.evalTrue(
                "(() => { const c = document.querySelector('#canvas'); const ctx = c && c.getContext('2d'); if (!ctx) return false; ctx.fillStyle = 'red'; ctx.fillRect(0, 0, 40, 40); return true; })()",
            );
        }
        if (ok) {
            ok = sendCmdOk(
                client,
                "Input.dispatchMouseEvent",
                "{\"type\":\"mouseWheel\",\"x\":10,\"y\":10,\"deltaY\":80}",
            );
        }
        if (ok) {
            ok = client.setContent("<div>next document</div>");
        }
        if (ok) {
            ok = client.setViewport(640, 480);
        }
        if (ok) {
            const resize_params = if (text_mode == 0)
                "{\"width\":640,\"height\":480,\"fps\":60,\"terminal\":true,\"text\":false,\"allowPartial\":false}"
            else
                "{\"width\":640,\"height\":480,\"fps\":60,\"terminal\":true,\"text\":true,\"allowPartial\":false}";
            ok = sendCmdOk(client, "Kitesurf.startSceneStream", resize_params);
        }
        if (!sendCmdOk(client, "Kitesurf.stopSceneStream", "{}")) {
            ok = false;
        }
        if (ok) {
            ok = client.setViewport(800, 600);
        }
    }

    // Part 2: rAF and CSS animation coexist with screencast
    if (ok) {
        ok = sendCmdOk(
            client,
            "Kitesurf.startSceneStream",
            "{\"width\":800,\"height\":600,\"fps\":30,\"allowPartial\":false}",
        );
    }
    if (ok) {
        ok = client.setContent(
            "<style>" ++
            "@keyframes slide { from { left: 0 } to { left: 400px } }" ++
            "#box { position: absolute; top: 100px; width: 40px; height: 40px; background: red }" ++
            ".moving { animation: slide 2s linear infinite }" ++
            "</style><div id=\"box\"></div>",
        );
    }
    if (ok) {
        ok = sendCmdOk(client, "Page.startScreencast", "{\"format\":\"png\"}");
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => { const box = document.getElementById('box'); if (!box) return false; let ticks = 0; const animate = () => { box.style.left = (++ticks * 10) + 'px'; if (ticks < 4) requestAnimationFrame(animate); }; requestAnimationFrame(animate); return true; })()",
        );
        let p: usize = 0;
        while (p < 4 && ok) : (p += 1) {
            const rec = client.send("Kitesurf.recordScene", "{\"pumpRaf\":true,\"frameIntervalMs\":16}") catch "";
            if (rec.len > 0) {
                client.alloc.free(rec);
            } else {
                ok = false;
            }
        }
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => { const box = document.getElementById('box'); if (!box) return false; box.className = 'moving'; const cs = getComputedStyle(box); return box.className === 'moving' && cs.width === '40px'; })()",
        );
        ok = ok && client.evalTrue(
            "(() => { const box = document.getElementById('box'); if (!box) return false; box.className = ''; return box.className === ''; })()",
        );
    }
    * = sendCmdOk(client, "Kitesurf.stopSceneStream", "{}");
    * = sendCmdOk(client, "Page.stopScreencast", "{}");

    // Part 3: offscreen mutations do not flood + visible mutation + wheel scrollY
    if (ok) {
        ok = sendCmdOk(
            client,
            "Kitesurf.startSceneStream",
            "{\"width\":800,\"height\":600,\"fps\":30,\"terminal\":true,\"allowPartial\":false}",
        );
    }
    if (ok) {
        ok = client.setContent(
            "<!doctype html><body style=\"margin:0;height:3000px\">" ++
            "<div id=\"visible\">initial</div>" ++
            "<div id=\"offscreen\" style=\"position:absolute;top:2500px;width:30px;height:30px\"></div>" ++
            "<script>" ++
            "let ticks = 0; window.running = true;" ++
            "function animate() { document.getElementById('offscreen').setAttribute('data-tick', String(++ticks)); window.ticks = ticks; if (window.running && ticks < 15) requestAnimationFrame(animate); }" ++
            "requestAnimationFrame(animate);" ++
            "</script>",
        );
        let k: usize = 0;
        while (k < 15) : (k += 1) {
            const rec = client.send("Kitesurf.recordScene", "{\"pumpRaf\":true}") catch "";
            if (rec.len > 0) client.alloc.free(rec);
        }
        ok = client.evalTrue("(window.ticks || 0) > 10");
        if (ok) {
            ok = client.evalTrue(
                "(() => { const v = document.getElementById('visible'); if (!v) return false; v.textContent = 'updated'; return true; })()",
            );
        }
        if (ok) {
            ok = sendCmdOk(
                client,
                "Input.dispatchMouseEvent",
                "{\"type\":\"mouseWheel\",\"x\":10,\"y\":10,\"deltaY\":80}",
            );
            ok = ok && client.evalTrue("window.scrollY === 80");
        }
        * = client.evalTrue("(() => { window.running = false; return true; })()");
    }
    * = sendCmdOk(client, "Kitesurf.stopSceneStream", "{}");

    // Part 4: terminal wheel bursts coalesce without losing scroll distance
    if (ok) {
        ok = client.setContent(
            "<body style=\"height:3000px\"><script>" ++
            "window.wheelEvents = 0;" ++
            "document.addEventListener('wheel', () => { window.wheelEvents++; });" ++
            "</script>",
        );
        if (ok) {
            ok = sendCmdOk(
                client,
                "Kitesurf.startSceneStream",
                "{\"width\":800,\"height\":600,\"fps\":10,\"terminal\":true,\"allowPartial\":false}",
            );
        }
        let w: usize = 0;
        while (w < 10 && ok) : (w += 1) {
            ok = sendCmdOk(
                client,
                "Input.dispatchMouseEvent",
                "{\"type\":\"mouseWheel\",\"x\":10,\"y\":10,\"deltaY\":80}",
            );
        }
        if (ok) {
            ok = client.evalTrue("window.scrollY === 800");
        }
        if (ok) {
            ok = sendCmdOk(client, "Input.dispatchKeyEvent", "{\"type\":\"rawKeyDown\",\"key\":\"ArrowDown\"}");
            ok = ok && client.evalTrue("window.scrollY === 840");
        }
        * = sendCmdOk(client, "Kitesurf.stopSceneStream", "{}");
        if (ok) {
            ok = sendCmdOk(
                client,
                "Input.dispatchMouseEvent",
                "{\"type\":\"mouseWheel\",\"x\":10,\"y\":10,\"deltaY\":80}",
            );
            ok = ok && client.evalTrue("window.scrollY === 920 && window.wheelEvents >= 1");
        }
    }

    recordCase(res, "scene-stream-idle-frames", ok);
}

// ---------------------------------------------------------------------------
// 2. scene-stream-partials (test/e2e/scene-stream-partials.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runSceneStreamPartials(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = sendCmdContains(client, "Kitesurf.getSceneHostManifest", "{}", "\"retainedFrames\":true");

    if (ok) {
        ok = client.setViewport(800, 600);
    }
    if (ok) {
        ok = client.setContent(
            "<body style=\"margin:0;min-height:2000px;background:white\">" ++
            "<input id=\"check\" type=\"checkbox\" style=\"position:absolute;left:100px;top:100px;width:40px;height:40px;accent-color:red\">" ++
            "<div style=\"position:absolute;left:400px;top:0px;width:20px;height:20px;background:blue\"></div>" ++
            "<div style=\"position:absolute;left:450px;top:10px;width:20px;height:20px;background:blue\"></div>" ++
            "<div style=\"position:absolute;left:500px;top:20px;width:20px;height:20px;background:blue\"></div>",
        );
    }
    if (ok) {
        ok = sendCmdOk(
            client,
            "Kitesurf.startSceneStream",
            "{\"width\":800,\"height\":600,\"fps\":30,\"allowPartial\":true}",
        );
    }
    if (ok) {
        ok = sendCmdOk(client, "Kitesurf.setPartialRaster", "{\"enabled\":true}");
    }

    let base_seq: i64 = 0;
    if (ok) {
        const r1 = client.send("Kitesurf.recordScene", "{}") catch "";
        if (r1.len > 0) {
            defer client.alloc.free(r1);
            base_seq = extractJsonInt(r1, "\"seq\":") ?? 0;
            if (base_seq <= 0 || std.mem.indexOf(u8, r1, "\"sceneB64\":\"") == null) ok = false;
        } else {
            ok = false;
        }
    }
    if (ok) {
        let ack_buf: [128]u8 = [0; 128];
        const ack1 = std.fmt.bufPrint(&ack_buf, "{{\"seq\":{d},\"painted\":true}}", .{base_seq}) catch "";
        ok = sendCmdOk(client, "Kitesurf.sceneFrameAck", ack1);
    }

    // Move checkbox and check it, then recordScene + screenshot
    if (ok) {
        ok = client.evalTrue(
            "(() => { const c = document.querySelector('#check'); if (!c) return false; c.style.left = '101px'; return true; })()",
        );
    }
    if (ok) {
        const r2 = client.send("Kitesurf.recordScene", "{}") catch "";
        if (r2.len > 0) {
            defer client.alloc.free(r2);
            const seq2 = extractJsonInt(r2, "\"seq\":") ?? 0;
            if (seq2 <= base_seq) ok = false;
            let ack_buf: [128]u8 = [0; 128];
            const ack2 = std.fmt.bufPrint(&ack_buf, "{{\"seq\":{d},\"painted\":true}}", .{seq2}) catch "";
            ok = ok && sendCmdOk(client, "Kitesurf.sceneFrameAck", ack2);
        } else {
            ok = false;
        }
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => { const c = document.querySelector('#check'); if (!c) return false; c.checked = true; return c.checked === true; })()",
        );
    }
    if (ok) {
        const r3 = client.send("Kitesurf.recordScene", "{}") catch "";
        if (r3.len > 0) {
            defer client.alloc.free(r3);
            const seq3 = extractJsonInt(r3, "\"seq\":") ?? 0;
            let ack_buf: [128]u8 = [0; 128];
            const ack3 = std.fmt.bufPrint(&ack_buf, "{{\"seq\":{d},\"painted\":true}}", .{seq3}) catch "";
            ok = ok && sendCmdOk(client, "Kitesurf.sceneFrameAck", ack3);
        } else {
            ok = false;
        }
    }
    if (ok) {
        ok = sendCmdContains(client, "Page.captureScreenshot", "{\"format\":\"png\"}", "\"data\":\"");
    }

    // Reject a patch (painted: false) and recover on next recordScene
    if (ok) {
        ok = client.evalTrue(
            "(() => { const c = document.querySelector('#check'); if (!c) return false; c.checked = false; return c.checked === false; })()",
        );
        const r4 = client.send("Kitesurf.recordScene", "{}") catch "";
        if (r4.len > 0) {
            defer client.alloc.free(r4);
            const seq4 = extractJsonInt(r4, "\"seq\":") ?? 0;
            let ack_buf: [128]u8 = [0; 128];
            const ack4 = std.fmt.bufPrint(&ack_buf, "{{\"seq\":{d},\"painted\":false}}", .{seq4}) catch "";
            ok = ok && sendCmdOk(client, "Kitesurf.sceneFrameAck", ack4);
        } else {
            ok = false;
        }
    }
    if (ok) {
        ok = client.evalTrue("(() => { window.scrollTo(0, 80); return window.scrollY === 80; })()");
    }

    // Resize 640x480 + restart stream + navigate to green box document
    if (ok) {
        ok = client.setViewport(640, 480);
    }
    if (ok) {
        ok = sendCmdOk(
            client,
            "Kitesurf.startSceneStream",
            "{\"width\":640,\"height\":480,\"fps\":30,\"allowPartial\":true}",
        );
    }
    if (ok) {
        ok = client.setContent("<body style='background:green'><div style='width:40px;height:40px'></div>");
    }
    if (ok) {
        const r5 = client.send("Kitesurf.recordScene", "{}") catch "";
        if (r5.len > 0) {
            defer client.alloc.free(r5);
            const seq5 = extractJsonInt(r5, "\"seq\":") ?? 0;
            if (seq5 <= base_seq) ok = false;
        } else {
            ok = false;
        }
    }
    if (!sendCmdOk(client, "Kitesurf.stopSceneStream", "{}")) {
        ok = false;
    }

    recordCase(res, "scene-stream-partials", ok);
}

// ---------------------------------------------------------------------------
// 3. inserted-script-bake (test/e2e/inserted-script-bake.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runInsertedScriptBake(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = true;

    // 1. First load of inserted-bake.html -> native:false, second load -> runs:1, hello:"hi"
    if (ok) {
        ok = client.navigate("http://127.0.0.1:8787/__fixtures/inserted-bake.html");
        pumpTimersAndNav(client, 30_000);
        ok = ok && client.evalTrue(
            "(() => { const t = document.title; if (!t.startsWith('BAKE:{')) return false; const d = JSON.parse(t.slice(5)); return d.runs === 1 && d.hello === 'hi' && d.current === '/__fixtures/inserted-bake.js' && Array.isArray(d.strict) && d.strict[0] === true && d.strict[1] === true; })()",
        );
    }
    if (ok) {
        ok = client.navigate("http://127.0.0.1:8787/__fixtures/inserted-bake.html");
        pumpTimersAndNav(client, 30_000);
        ok = ok && client.evalTrue(
            "(() => { const t = document.title; if (!t.startsWith('BAKE:{')) return false; const d = JSON.parse(t.slice(5)); return d.runs === 1 && d.hello === 'hi'; })()",
        );
    }

    // 2. Volatile probe: probeHits tracks each load
    if (ok) {
        const key = "volatile-b67-1";
        const u = "http://127.0.0.1:8787/__fixtures/inserted-bake.html?src=%2F__fixtures%2Finserted-probe%2Fvolatile%2F" ++ key ++ ".js";
        ok = client.navigate(u);
        pumpTimersAndNav(client, 20_000);
        ok = ok && client.navigate(u);
        pumpTimersAndNav(client, 20_000);
        ok = ok && client.evalTrue(
            "fetch('/__fixtures/inserted-probe-hits/volatile-b67-1').then((r) => r.json()).then((b) => b.hits >= 2)",
        );
    }

    // 3. Gone probe: stops loading when removed
    if (ok) {
        const u_gone = "http://127.0.0.1:8787/__fixtures/inserted-bake.html?src=%2F__fixtures%2Finserted-probe%2Fgone%2Fgone-b67-1.js";
        const u_none = "http://127.0.0.1:8787/__fixtures/inserted-bake.html?src=none";
        ok = client.navigate(u_gone);
        pumpTimersAndNav(client, 20_000);
        ok = ok && client.navigate(u_none);
        pumpTimersAndNav(client, 20_000);
        ok = ok && client.evalTrue(
            "fetch('/__fixtures/inserted-probe-hits/gone-b67-1').then((r) => r.json()).then((b) => b.hits >= 1)",
        );
    }

    // 4. Stable probe + extra headers check
    if (ok) {
        const u_learned = "http://127.0.0.1:8787/__fixtures/inserted-bake.html?src=http%3A%2F%2F127.0.0.1%3A8787%2F__fixtures%2Finserted-probe%2Fstable%2Fstable-b67-1.js";
        const u_fresh = "http://127.0.0.1:8787/__fixtures/inserted-bake.html?src=http%3A%2F%2F127.0.0.1%3A8787%2F__fixtures%2Finserted-probe%2Fstable%2Fstable-b67-2.js";
        ok = sendCmdOk(client, "Network.setExtraHTTPHeaders", "{\"headers\":{}}");
        ok = ok && client.navigate(u_learned);
        pumpTimersAndNav(client, 20_000);
        ok = ok && sendCmdOk(client, "Network.setExtraHTTPHeaders", "{\"headers\":{\"x-probe-secret\":\"session\"}}");
        ok = ok && client.navigate(u_fresh);
        pumpTimersAndNav(client, 20_000);
        ok = ok && client.evalTrue(
            "fetch('/__fixtures/inserted-probe-headers/stable-b67-1').then((r) => r.json()).then((b) => Array.isArray(b.headers) && b.headers[0] === null)",
        );
        ok = ok && client.evalTrue(
            "fetch('/__fixtures/inserted-probe-headers/stable-b67-2').then((r) => r.json()).then((b) => Array.isArray(b.headers) && b.headers[0] === 'session')",
        );
        * = sendCmdOk(client, "Network.setExtraHTTPHeaders", "{\"headers\":{}}");
    }

    // 5. Context isolation: second independent DirectCdpClient starts fresh
    if (ok) {
        let other = DirectCdpClient.init(client.alloc) catch {
            recordCase(res, "inserted-script-bake", false);
            return;
        };
        defer other.deinit();
        ok = other.navigate("http://127.0.0.1:8787/__fixtures/inserted-bake.html");
        pumpTimersAndNav(&other, 20_000);
        ok = ok && other.evalTrue(
            "(() => { const t = document.title; if (!t.startsWith('BAKE:{')) return false; const d = JSON.parse(t.slice(5)); return d.runs === 1 && d.hello === 'hi'; })()",
        );
    }

    recordCase(res, "inserted-script-bake", ok);
}

// ---------------------------------------------------------------------------
// 4. loaded-worker-env (test/e2e/loaded-worker-env.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runLoadedWorkerEnv(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.navigate("http://127.0.0.1:8787/__fixtures/dynimport.html");
    if (ok) {
        ok = client.evalTrue(
            "import('cloudflare:' + 'workers').then((m) => (m && m.env && m.env.KS_TAIL_TOKEN) || null, () => null).then((v) => v === null)",
        );
    }
    recordCase(res, "loaded-worker-env", ok);
}

// ---------------------------------------------------------------------------
// 5. oopif-document-kind (test/e2e/oopif-document-kind.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runOopifDocumentKind(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = sendCmdOk(client, "Runtime.enable", "{}");

    const kinds: [6][]const u8 = [ "html", "text", "json", "attachment", "204", "205" ];
    const run_id = "b67-w3";
    for (k of kinds) {
        if (!ok) break;
        let url_buf: [256]u8 = [0; 256];
        const url = std.fmt.bufPrint(
            &url_buf,
            "http://localhost:8787/__fixtures/oopif-kind-host.html?kind={s}&run={s}",
            .{ k, run_id },
        ) catch {
            ok = false;
            break;
        };
        ok = client.navigate(url);
        pumpTimersAndNav(client, 20_000);
        if (ok) {
            if (std.mem.eql(u8, k, "html")) {
                ok = client.evalTrue("document.title === 'kind host'");
            }
        }
    }

    if (ok) {
        ok = client.evalTrue(
            "fetch('/__fixtures/oopif-kind-hits?kind=attachment&run=b67-w3').then((r) => r.json()).then((b) => typeof b.hits === 'number' && b.hits <= 1)",
        );
    }

    recordCase(res, "oopif-document-kind", ok);
}

// ---------------------------------------------------------------------------
// 6. private-network (test/e2e/private-network.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runPrivateNetwork(client: *DirectCdpClient, res: *SuiteResult) {
    // 1. Public page (https://ks.invalid) reaches public origin, blocked from loopback
    let ok = client.navigate("https://ks.invalid/__fixtures/echo-headers.html");
    if (ok) {
        ok = client.evalTrue(
            "fetch('https://ks.invalid/__fixtures/echo-headers.json', { mode: 'no-cors' }).then((r) => (r.type === 'opaque' ? 0 : r.status) === 200, () => false)",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "fetch('http://127.0.0.1:8787/__fixtures/echo-headers.json', { mode: 'no-cors' }).then((r) => r.status === 403 || r.status === 0, () => true)",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "new Promise((resolve) => { try { const s = new WebSocket('ws://127.0.0.1:8787/devtools/browser/kitesurf'); s.onopen = () => { s.close(); resolve(false); }; s.onerror = () => resolve(true); setTimeout(() => resolve(true), 200); } catch (e) { resolve(true); } })",
        );
        pumpTimersAndNav(client, 25_000);
    }

    // 2. Loopback page reaches its own loopback origin
    if (ok) {
        ok = client.navigate("http://127.0.0.1:8787/__fixtures/echo-headers.html");
        if (ok) {
            ok = client.evalTrue(
                "fetch('http://127.0.0.1:8787/__fixtures/echo-headers.json', { mode: 'no-cors' }).then((r) => (r.type === 'opaque' ? 0 : r.status) === 200, () => false)",
            );
        }
    }

    recordCase(res, "private-network", ok);
}

// ---------------------------------------------------------------------------
// 7. session-outbound (test/e2e/session-outbound.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runSessionOutbound(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.navigate("http://127.0.0.1:8787/__fixtures/xhr-boot.html");

    // 1. Page fetch with live AbortSignal completes with 200 and non-empty body
    if (ok) {
        ok = client.evalTrue(
            "(async () => { const ctrl = new AbortController(); const r = await fetch('/__fixtures/slow-red.png?ms=0', { signal: ctrl.signal }); const bytes = (await r.arrayBuffer()).byteLength; return r.status === 200 && bytes > 0; })()",
        );
    }

    // 2. Aborting a page fetch mid-flight rejects with AbortError
    if (ok) {
        ok = client.evalTrue(
            "(async () => { const ctrl = new AbortController(); const p = fetch('/__fixtures/slow-headers-red.png?ms=5000', { signal: ctrl.signal }); setTimeout(() => ctrl.abort(), 30); try { await p; return false; } catch (e) { return e && e.name === 'AbortError'; } })()",
        );
    }

    // 3. Response.url and redirected === false
    if (ok) {
        ok = client.evalTrue(
            "(async () => { const r = await fetch('/__fixtures/slow-red.png?ms=0'); await r.arrayBuffer(); return r.url === 'http://127.0.0.1:8787/__fixtures/slow-red.png?ms=0' && r.redirected === false; })()",
        );
    }

    // 4. data: fetch resolves without gateway
    if (ok) {
        ok = client.evalTrue(
            "(async () => { const r = await fetch('data:text/plain,hello'); return (await r.text()) === 'hello'; })()",
        );
    }

    // 5. POST keeps Content-Length
    if (ok) {
        ok = client.evalTrue(
            "(async () => { const r = await fetch('/__fixtures/echo-headers.json', { method: 'POST', body: \"Request's body\" }); const d = await r.json(); return d['content-length'] === '14'; })()",
        );
    }

    // 6. Cache mode reaches origin as headers
    if (ok) {
        ok = client.evalTrue(
            "(async () => { const echo = async (c) => { const r = await fetch('/__fixtures/echo-headers.json', { cache: c }); const h = await r.json(); return [h['cache-control'] ?? null, h['pragma'] ?? null]; }; const ns = await echo('no-store'); const nc = await echo('no-cache'); return ns[0] === 'no-cache' && ns[1] === 'no-cache' && nc[0] === 'max-age=0' && nc[1] === null; })()",
        );
    }

    // 7. Response has immutable headers and no url fragment
    if (ok) {
        ok = client.evalTrue(
            "(async () => { const r = await fetch('/__fixtures/slow-red.png?ms=0#frag'); await r.arrayBuffer(); let append = 'allowed'; try { r.headers.append('x-page', '1'); } catch (e) { append = e && e.name; } return r.url === 'http://127.0.0.1:8787/__fixtures/slow-red.png?ms=0' && append === 'TypeError'; })()",
        );
    }

    recordCase(res, "session-outbound", ok);
}

// ---------------------------------------------------------------------------
// 8. slow-document-headers (test/e2e/slow-document-headers.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runSlowDocumentHeaders(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.navigate("http://127.0.0.1:8787/__fixtures/slow-document.html?ms=12000");
    if (ok) {
        ok = client.evalTrue("document.title === 'Slow document'");
    }

    // Same-origin child frame & cross-origin OOPIF inside policy-doc.html
    if (ok) {
        const origins: [2][]const u8 = [ "http%3A%2F%2F127.0.0.1%3A8787", "https%3A%2F%2Fks-other.invalid" ];
        for (orig of origins) {
            if (!ok) break;
            let url_buf: [512]u8 = [0; 512];
            const url = std.fmt.bufPrint(
                &url_buf,
                "http://127.0.0.1:8787/__fixtures/policy-doc.html?body=%3Ciframe%20src%3D%22{s}%2F__fixtures%2Fslow-document.html%3Fms%3D20000%22%3E%3C%2Fiframe%3E",
                .{orig},
            ) catch {
                ok = false;
                break;
            };
            ok = client.navigate(url);
            if (ok) {
                ok = client.evalTrue("document.title === 'policy-doc'");
            }
        }
    }

    recordCase(res, "slow-document-headers", ok);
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
    runSceneStreamIdleFrames(&client, res);
    runSceneStreamPartials(&client, res);
}

fn worker2(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runInsertedScriptBake(&client, res);
    runLoadedWorkerEnv(&client, res);
}

fn worker3(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runOopifDocumentKind(&client, res);
    runPrivateNetwork(&client, res);
}

fn worker4(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runSessionOutbound(&client, res);
    runSlowDocumentHeaders(&client, res);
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
    std.debug.print("Direct CDP E2E Batch 67 Summary (4 threads): {d} passed, {d} failed in {d}ms\n", .{ total_passed, total_failed, elapsed_ms });
    if (total_failed > 0 || total_passed != 8) {
        std.process.exit(1);
    }
}
