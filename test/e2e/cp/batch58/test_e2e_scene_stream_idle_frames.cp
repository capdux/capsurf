import {
    CdpClient,
    checkCase,
    shouldRunCase,
    extractJsonString,
    extractJsonI64,
    decodeBase64Alloc,
    nowMs,
    sleepMs,
} from "./batch58_helpers";

struct StreamCollector {
    frames: std.ArrayList(u32),
    heartbeats: u32 = 0,
    screenshots: u32 = 0,
    only_full: bool = false,

    static fn init(): StreamCollector {
        return StreamCollector{
            frames: .empty,
            heartbeats: 0,
            screenshots: 0,
            only_full: false,
        };
    }

    fn deinit(*_, alloc: std.mem.Allocator) {
        _.frames.deinit(alloc);
    }

    fn drain(*_, client: *CdpClient, alloc: std.mem.Allocator) {
        let ack_seqs: [64]u32 = undefined;
        let ack_seq_n: usize = 0;
        let ack_sids: [64]i64 = undefined;
        let ack_sid_n: usize = 0;

        for (ev of client.events.items) {
            if (std.mem.indexOf(u8, ev, "\"Kitesurf.sceneFrame\"") != null) {
                if (b64 := extractJsonString(ev, "data")) {
                    if (bytes := decodeBase64Alloc(alloc, b64)) {
                        defer alloc.free(bytes);
                        if (bytes.len > 11 && bytes[0] == 2) {
                            if (std.mem.indexOf(u8, bytes[11..], "\"t\":\"sceneAlive\"") != null) {
                                _.heartbeats += 1;
                            }
                        } else if (bytes.len >= 7 && (bytes[0] == 3 || (!_.only_full && bytes[0] == 5))) {
                            const seq: u32 = (@as(u32, bytes[3])) |
                                (@as(u32, bytes[4]) << 8) |
                                (@as(u32, bytes[5]) << 16) |
                                (@as(u32, bytes[6]) << 24);
                            _.frames.append(alloc, seq) catch {};
                            if (ack_seq_n < ack_seqs.len) {
                                ack_seqs[ack_seq_n] = seq;
                                ack_seq_n += 1;
                            }
                        }
                    }
                }
            } else if (std.mem.indexOf(u8, ev, "\"Page.screencastFrame\"") != null) {
                _.screenshots += 1;
                if (sid := extractJsonI64(ev, "sessionId")) {
                    if (ack_sid_n < ack_sids.len) {
                        ack_sids[ack_sid_n] = sid;
                        ack_sid_n += 1;
                    }
                }
            }
        }
        client.clearEvents();

        let i: usize = 0;
        while (i < ack_seq_n) : (i += 1) {
            let pbuf: [64]u8 = undefined;
            const params = std.fmt.bufPrint(&pbuf, "{{\"seq\":{d},\"painted\":true}}", .{ack_seqs[i]}) catch continue;
            const mid = client.sendAsync(client.sessionId(), "Kitesurf.sceneFrameAck", params) catch continue;
            const r = client.recvById(mid, 64) catch "";
            if (r.len > 0) alloc.free(r);
        }

        let j: usize = 0;
        while (j < ack_sid_n) : (j += 1) {
            let pbuf: [64]u8 = undefined;
            const params = std.fmt.bufPrint(&pbuf, "{{\"sessionId\":{d}}}", .{ack_sids[j]}) catch continue;
            const mid = client.sendAsync(client.sessionId(), "Page.screencastFrameAck", params) catch continue;
            const r = client.recvById(mid, 64) catch "";
            if (r.len > 0) alloc.free(r);
        }
    }

    fn pollFramesGt(*_, client: *CdpClient, alloc: std.mem.Allocator, target: usize, timeout_ms: i64): bool {
        const t0 = nowMs();
        while ((nowMs() - t0) < timeout_ms) {
            client.pumpEvents();
            _.drain(client, alloc);
            if (_.frames.items.len > target) return true;
            sleepMs(20);
        }
        return _.frames.items.len > target;
    }

    fn pollHeartbeatsGt(*_, client: *CdpClient, alloc: std.mem.Allocator, target: u32, timeout_ms: i64): bool {
        const t0 = nowMs();
        while ((nowMs() - t0) < timeout_ms) {
            client.pumpEvents();
            _.drain(client, alloc);
            if (_.heartbeats > target) return true;
            sleepMs(20);
        }
        return _.heartbeats > target;
    }
}

fn runIdleWakeCase(client: *CdpClient, alloc: std.mem.Allocator, text_mode: bool): bool {
    let col = StreamCollector.init();
    defer col.deinit(alloc);

    const start_params = if (text_mode)
        "{\"width\":800,\"height\":600,\"fps\":60,\"terminal\":true,\"text\":true,\"allowPartial\":false}"
    else
        "{\"width\":800,\"height\":600,\"fps\":60,\"terminal\":true,\"text\":false,\"allowPartial\":false}";

    if (!client.sendOk("Kitesurf.startSceneStream", start_params)) return false;

    let ok = client.setContent(
        "<body style=\"margin:0;min-height:3000px\">" ++
        "<a href=\"#done\">link</a><div id=\"visible\">initial</div>" ++
        "<canvas id=\"canvas\" width=\"40\" height=\"40\"></canvas>",
    );

    if (ok) ok = col.pollFramesGt(client, alloc, 0, 5000);
    if (ok) ok = col.pollHeartbeatsGt(client, alloc, 0, 3000);

    const idle_count = col.frames.items.len;
    if (ok) {
        sleepMs(150);
        client.pumpEvents();
        col.drain(client, alloc);
        if (col.frames.items.len != idle_count) ok = false;
    }

    // 1. textContent mutation
    if (ok) {
        sleepMs(100);
        const count = col.frames.items.len;
        const r = client.evaluate("(() => { const v = document.getElementById('visible'); if (v) v.textContent = 'updated'; return true; })()") catch "";
        if (r.len > 0) alloc.free(r);
        ok = col.pollFramesGt(client, alloc, count, 650);
    }

    // 2. Input.dispatchKeyEvent Tab
    if (ok) {
        sleepMs(100);
        const count = col.frames.items.len;
        * = client.sendOk("Input.dispatchKeyEvent", "{\"type\":\"keyDown\",\"key\":\"Tab\"}");
        ok = col.pollFramesGt(client, alloc, count, 650);
    }

    // 3. setTimeout mutation
    if (ok) {
        sleepMs(100);
        const count = col.frames.items.len;
        const r = client.evaluate("setTimeout(() => { const v = document.getElementById('visible'); if (v) v.textContent = 'timer updated'; }, 100);") catch "";
        if (r.len > 0) alloc.free(r);
        ok = col.pollFramesGt(client, alloc, count, 650);
    }

    // 4. Canvas 2d fillRect
    if (ok) {
        sleepMs(100);
        const count = col.frames.items.len;
        const r = client.evaluate("(() => { const c = document.querySelector('#canvas'); const ctx = c && c.getContext('2d'); if (!ctx) return false; ctx.fillStyle = 'red'; ctx.fillRect(0, 0, 40, 40); return true; })()") catch "";
        if (r.len > 0) alloc.free(r);
        ok = col.pollFramesGt(client, alloc, count, 650);
    }

    // 5. mouseWheel
    if (ok) {
        sleepMs(100);
        const count = col.frames.items.len;
        * = client.sendOk("Input.dispatchMouseEvent", "{\"type\":\"mouseWheel\",\"x\":10,\"y\":10,\"deltaY\":80}");
        ok = col.pollFramesGt(client, alloc, count, 650);
    }

    // 6. setContent next document
    if (ok) {
        sleepMs(100);
        const before_nav = col.frames.items.len;
        const prev_seq: u32 = if (before_nav > 0) col.frames.items[before_nav - 1] else 0;
        ok = client.setContent("<div>next document</div>");
        if (ok) ok = col.pollFramesGt(client, alloc, before_nav, 650);
        if (ok && col.frames.items.len > 0) {
            const last_seq = col.frames.items[col.frames.items.len - 1];
            if (before_nav > 0 && last_seq <= prev_seq) ok = false;
        }
    }

    // 7. Resize + restartSceneStream
    if (ok) {
        sleepMs(100);
        const count = col.frames.items.len;
        ok = client.setViewport(640, 480);
        if (ok) {
            const restart_params = if (text_mode)
                "{\"width\":640,\"height\":480,\"fps\":60,\"terminal\":true,\"text\":true,\"allowPartial\":false}"
            else
                "{\"width\":640,\"height\":480,\"fps\":60,\"terminal\":true,\"text\":false,\"allowPartial\":false}";
            ok = client.sendOk("Kitesurf.startSceneStream", restart_params);
        }
        if (ok) ok = col.pollFramesGt(client, alloc, count, 650);
    }

    * = client.sendOk("Kitesurf.stopSceneStream", "{}");
    return ok;
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_scene_stream_idle_frames] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "idle scene streams wake promptly without extra scenes (text=false)")) {
        const ok = runIdleWakeCase(*client, alloc, false);
        checkCase("e2e_scene_stream_idle_frames", *passed, *failed, "idle scene streams wake promptly without extra scenes (text=false)", ok);
    }

    if (shouldRunCase(case_filter, "idle scene streams wake promptly without extra scenes (text=true)")) {
        let ok = client.resetTarget();
        if (ok) ok = runIdleWakeCase(*client, alloc, true);
        checkCase("e2e_scene_stream_idle_frames", *passed, *failed, "idle scene streams wake promptly without extra scenes (text=true)", ok);
    }

    if (shouldRunCase(case_filter, "idle scene streams wake for rAF and CSS animation and coexist with screencast")) {
        let ok = client.resetTarget();
        let col = StreamCollector.init();
        defer col.deinit(alloc);

        if (ok) ok = client.sendOk("Kitesurf.startSceneStream", "{\"width\":800,\"height\":600,\"fps\":30,\"allowPartial\":false}");
        if (ok) {
            ok = client.setContent(
                "<style>" ++
                "@keyframes slide { from { left: 0 } to { left: 400px } }" ++
                "#box { position: absolute; top: 100px; width: 40px; height: 40px; background: red }" ++
                ".moving { animation: slide 2s linear infinite }" ++
                "</style><div id=\"box\"></div>",
            );
        }
        if (ok) ok = client.sendOk("Page.startScreencast", "{\"format\":\"png\"}");
        if (ok) {
            const t0 = nowMs();
            while ((nowMs() - t0) < 5000) {
                client.pumpEvents();
                col.drain(*client, alloc);
                if (col.frames.items.len > 0 && col.screenshots > 0) break;
                sleepMs(20);
            }
            if (col.frames.items.len == 0 || col.screenshots == 0) ok = false;
        }
        if (ok) {
            sleepMs(200);
            client.pumpEvents();
            col.drain(*client, alloc);
            const before_raf = col.frames.items.len;
            const before_shots = col.screenshots;

            const r = client.evaluate(
                "(() => { const box = document.getElementById('box'); if (!box) return false; let ticks = 0; const animate = () => { box.style.left = (++ticks * 10) + 'px'; if (ticks < 12) requestAnimationFrame(animate); }; requestAnimationFrame(animate); return true; })()",
            ) catch "";
            if (r.len > 0) alloc.free(r);

            const t1 = nowMs();
            while ((nowMs() - t1) < 650) {
                client.pumpEvents();
                col.drain(*client, alloc);
                if (col.frames.items.len >= before_raf + 3 && col.screenshots > before_shots) break;
                sleepMs(20);
            }
            if (col.frames.items.len < before_raf + 3 || col.screenshots <= before_shots) ok = false;
        }
        if (ok) {
            sleepMs(700);
            client.pumpEvents();
            col.drain(*client, alloc);
            const before_css = col.frames.items.len;

            const r = client.evaluate("(() => { const box = document.getElementById('box'); if (box) box.className = 'moving'; })()") catch "";
            if (r.len > 0) alloc.free(r);

            const t2 = nowMs();
            while ((nowMs() - t2) < 650) {
                client.pumpEvents();
                col.drain(*client, alloc);
                if (col.frames.items.len >= before_css + 3) break;
                sleepMs(20);
            }
            if (col.frames.items.len < before_css + 3) ok = false;

            const r2 = client.evaluate("(() => { const box = document.getElementById('box'); if (box) box.className = ''; })()") catch "";
            if (r2.len > 0) alloc.free(r2);
        }
        * = client.sendOk("Kitesurf.stopSceneStream", "{}");
        * = client.sendOk("Page.stopScreencast", "{}");
        checkCase("e2e_scene_stream_idle_frames", *passed, *failed, "idle scene streams wake for rAF and CSS animation and coexist with screencast", ok);
    }

    if (shouldRunCase(case_filter, "offscreen mutations do not flood the terminal scene stream")) {
        let ok = client.resetTarget();
        let col = StreamCollector.init();
        col.only_full = true;
        defer col.deinit(alloc);

        if (ok) ok = client.sendOk("Kitesurf.startSceneStream", "{\"width\":800,\"height\":600,\"fps\":30,\"terminal\":true,\"allowPartial\":false}");
        if (ok) {
            const html = "data:text/html,%3C!doctype%20html%3E%3Cbody%20style%3D%22margin%3A0%3Bheight%3A3000px%22%3E%3Cdiv%20id%3D%22visible%22%3Einitial%3C%2Fdiv%3E%3Cdiv%20id%3D%22offscreen%22%20style%3D%22position%3Aabsolute%3Btop%3A2500px%3Bwidth%3A30px%3Bheight%3A30px%22%3E%3C%2Fdiv%3E%3Cscript%3Elet%20ticks%3D0%3Bwindow.running%3Dtrue%3Bfunction%20animate()%7Bdocument.getElementById(%22offscreen%22).setAttribute(%22data-tick%22%2CString(%2B%2Bticks))%3Bwindow.ticks%3Dticks%3Bif(window.running)requestAnimationFrame(animate)%3B%7DrequestAnimationFrame(animate)%3B%3C%2Fscript%3E";
            ok = client.gotoLoad(html, 10000);
        }
        if (ok) ok = col.pollFramesGt(*client, alloc, 0, 5000);
        if (ok) {
            const t0 = nowMs();
            let ticks_ok = false;
            while ((nowMs() - t0) < 5000) {
                col.drain(*client, alloc);
                if (client.evalTrue("(window.ticks || 0) > 10")) {
                    ticks_ok = true;
                    break;
                }
                sleepMs(20);
            }
            if (!ticks_ok) ok = false;
        }
        let idle_count: usize = 0;
        if (ok) {
            col.drain(*client, alloc);
            idle_count = col.frames.items.len;
            sleepMs(300);
            client.pumpEvents();
            col.drain(*client, alloc);
            if (col.frames.items.len - idle_count > 1) ok = false;
        }
        if (ok) {
            const r = client.evaluate("(() => { const v = document.getElementById('visible'); if (v) v.textContent = 'updated'; })()") catch "";
            if (r.len > 0) alloc.free(r);
            ok = col.pollFramesGt(*client, alloc, idle_count, 5000);
        }
        if (ok) {
            const before_wheel = col.frames.items.len;
            * = client.sendOk("Input.dispatchMouseEvent", "{\"type\":\"mouseWheel\",\"x\":10,\"y\":10,\"deltaY\":80}");
            if (!client.evalTrue("scrollY === 80")) ok = false;
            if (ok) ok = col.pollFramesGt(*client, alloc, before_wheel, 5000);
        }
        const r_stop = client.evaluate("window.running = false;") catch "";
        if (r_stop.len > 0) alloc.free(r_stop);
        * = client.sendOk("Kitesurf.stopSceneStream", "{}");
        checkCase("e2e_scene_stream_idle_frames", *passed, *failed, "offscreen mutations do not flood the terminal scene stream", ok);
    }

    if (shouldRunCase(case_filter, "terminal wheel bursts coalesce without losing scroll distance")) {
        let ok = client.resetTarget();
        if (ok) {
            ok = client.setContent(
                "<body style=\"height:3000px\"><script>" ++
                "window.wheelEvents = 0;" ++
                "document.addEventListener('wheel', () => {" ++
                "  if (++window.wheelEvents === 1) {" ++
                "    const until = Date.now() + 30;" ++
                "    while (Date.now() < until) {}" ++
                "  }" ++
                "});" ++
                "</script>",
            );
        }
        if (ok) ok = client.sendOk("Kitesurf.startSceneStream", "{\"width\":800,\"height\":600,\"fps\":10,\"terminal\":true,\"allowPartial\":false}");
        if (ok) {
            let ids: [10]i64 = undefined;
            let k: usize = 0;
            while (k < 10) : (k += 1) {
                ids[k] = client.sendAsync(client.sessionId(), "Input.dispatchMouseEvent", "{\"type\":\"mouseWheel\",\"x\":10,\"y\":10,\"deltaY\":80}") catch -1;
            }
            k = 0;
            while (k < 10) : (k += 1) {
                if (ids[k] >= 0) {
                    const r = client.recvById(ids[k], 512) catch "";
                    if (r.len > 0) alloc.free(r);
                }
            }
            if (!client.evalTrue("scrollY === 800 && (window.wheelEvents || 0) < 10")) ok = false;
        }
        if (ok) {
            * = client.sendOk("Input.dispatchKeyEvent", "{\"type\":\"rawKeyDown\",\"key\":\"ArrowDown\"}");
            if (!client.evalTrue("scrollY === 840")) ok = false;
        }
        * = client.sendOk("Kitesurf.stopSceneStream", "{}");
        if (ok) {
            const before_str = client.evaluate("window.wheelEvents") catch "";
            let before_ev: i64 = 0;
            if (before_str.len > 0) {
                if (v := extractJsonI64(before_str, "value")) before_ev = v;
                alloc.free(before_str);
            }
            * = client.sendOk("Input.dispatchMouseEvent", "{\"type\":\"mouseWheel\",\"x\":10,\"y\":10,\"deltaY\":80}");
            let expr_buf: [128]u8 = undefined;
            const expr = std.fmt.bufPrint(&expr_buf, "scrollY === 920 && window.wheelEvents === {d}", .{before_ev + 1}) catch "";
            if (expr.len == 0 || !client.evalTrue(expr)) ok = false;
        }
        checkCase("e2e_scene_stream_idle_frames", *passed, *failed, "terminal wheel bursts coalesce without losing scroll distance", ok);
    }

    std.debug.print("[e2e_scene_stream_idle_frames] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
