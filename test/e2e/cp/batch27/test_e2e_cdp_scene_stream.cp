import {
    CdpClient,
    checkCase,
    shouldRunCase,
    httpGet,
    nowMs,
    sleepMs,
    extractJsonString,
} from "./batch27_helpers";

struct DecodedSceneFrame {
    data: []u8,
}

fn decodeBase64Alloc(alloc: std.mem.Allocator, b64: []const u8): ([]u8)? {
    const dec_len = std.base64.standard.Decoder.calcSizeForSlice(b64) catch return null;
    const out = alloc.alloc(u8, dec_len) catch return null;
    std.base64.standard.Decoder.decode(out, b64) catch {
        alloc.free(out);
        return null;
    };
    return out;
}

fn frameSeq(data: []const u8): u32 {
    if (data.len < 7) return 0;
    return (@as(u32, data[3])) |
        (@as(u32, data[4]) << 8) |
        (@as(u32, data[5]) << 16) |
        (@as(u32, data[6]) << 24);
}

fn frameWidth(data: []const u8): u16 {
    if (data.len < 9) return 0;
    return (@as(u16, data[7])) | (@as(u16, data[8]) << 8);
}

fn frameHeight(data: []const u8): u16 {
    if (data.len < 11) return 0;
    return (@as(u16, data[9])) | (@as(u16, data[10]) << 8);
}

fn isSceneKind(data: []const u8): bool {
    return data.len > 0 && (data[0] == 3 || data[0] == 5);
}

fn isAliveHeartbeat(data: []const u8): bool {
    if (data.len <= 11 || data[0] != 2) return false;
    return std.mem.indexOf(u8, data[11..], "\"t\":\"sceneAlive\"") != null;
}

fn countScenes(frames: []const DecodedSceneFrame): usize {
    let c: usize = 0;
    for (f of frames) {
        if (isSceneKind(f.data)) c += 1;
    }
    return c;
}

fn sendCmdCollectEvents(
    client: *CdpClient,
    alloc: std.mem.Allocator,
    sid: []const u8,
    method: []const u8,
    params_json: []const u8,
    frames: *std.ArrayList(DecodedSceneFrame),
    session_ok: *bool,
): ([]u8)? {
    const msg_id = client.next_id;
    client.next_id += 1;

    let buf: std.ArrayList(u8) = .empty;
    defer buf.deinit(alloc);

    let id_buf: [32]u8 = undefined;
    const id_str = std.fmt.bufPrint(&id_buf, "{d}", .{msg_id}) catch return null;
    buf.appendSlice(alloc, "{\"id\":") catch return null;
    buf.appendSlice(alloc, id_str) catch return null;
    buf.appendSlice(alloc, ",\"method\":\"") catch return null;
    buf.appendSlice(alloc, method) catch return null;
    buf.appendSlice(alloc, "\"") catch return null;
    if (sid.len > 0) {
        buf.appendSlice(alloc, ",\"sessionId\":\"") catch return null;
        buf.appendSlice(alloc, sid) catch return null;
        buf.appendSlice(alloc, "\"") catch return null;
    }
    if (params_json.len > 0) {
        buf.appendSlice(alloc, ",\"params\":") catch return null;
        buf.appendSlice(alloc, params_json) catch return null;
    }
    buf.appendSlice(alloc, "}") catch return null;

    if (!client.sendRawJson(buf.items)) return null;

    let tries: usize = 0;
    while (tries < 512) : (tries += 1) {
        const frame = client.recvFrame() orelse return null;
        const parsed = std.json.parseFromSlice(std.json.Value, alloc, frame, .{}) catch null;
        if (p_val := parsed) {
            defer p_val.deinit();
            if (p_val.value == .object) {
                const obj = p_val.value.object;
                if (id_v := obj.get("id")) {
                    if (id_v == .integer && id_v.integer == msg_id) {
                        return frame;
                    }
                } else if (m_v := obj.get("method")) {
                    if (m_v == .string && std.mem.eql(u8, m_v.string, "Kitesurf.sceneFrame")) {
                        if (sv := obj.get("sessionId")) {
                            if (sv != .string || !std.mem.eql(u8, sv.string, sid)) session_ok.* = false;
                        } else {
                            session_ok.* = false;
                        }
                        if (pv := obj.get("params")) {
                            if (pv == .object) {
                                if (dv := pv.object.get("data")) {
                                    if (dv == .string) {
                                        if (dec_buf := decodeBase64Alloc(alloc, dv.string)) {
                                            frames.append(alloc, DecodedSceneFrame{ data: dec_buf }) catch alloc.free(dec_buf);
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
        alloc.free(frame);
    }
    return null;
}

fn pollEventsUntil(
    client: *CdpClient,
    alloc: std.mem.Allocator,
    sid: []const u8,
    frames: *std.ArrayList(DecodedSceneFrame),
    session_ok: *bool,
    timeout_ms: i64,
    want_scenes_gt: usize,
    want_alive_from: usize,
): bool {
    const deadline = nowMs() + timeout_ms;
    while (nowMs() < deadline) {
        if (want_scenes_gt > 0 && countScenes(frames.items) >= want_scenes_gt) return true;
        if (want_scenes_gt == 0 && want_alive_from < frames.items.len) {
            let idx = want_alive_from;
            while (idx < frames.items.len) : (idx += 1) {
                if (isAliveHeartbeat(frames.items[idx].data)) return true;
            }
        }
        const frame_opt = client.recvFrame();
        if (frame := frame_opt) {
            defer alloc.free(frame);
            const parsed = std.json.parseFromSlice(std.json.Value, alloc, frame, .{}) catch null;
            if (p_val := parsed) {
                defer p_val.deinit();
                if (p_val.value == .object) {
                    const obj = p_val.value.object;
                    if (m_v := obj.get("method")) {
                        if (m_v == .string && std.mem.eql(u8, m_v.string, "Kitesurf.sceneFrame")) {
                            if (sv := obj.get("sessionId")) {
                                if (sv != .string || !std.mem.eql(u8, sv.string, sid)) session_ok.* = false;
                            } else {
                                session_ok.* = false;
                            }
                            if (pv := obj.get("params")) {
                                if (pv == .object) {
                                    if (dv := pv.object.get("data")) {
                                        if (dv == .string) {
                                            if (dec_buf := decodeBase64Alloc(alloc, dv.string)) {
                                                frames.append(alloc, DecodedSceneFrame{ data: dec_buf }) catch alloc.free(dec_buf);
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        } else {
            sleepMs(20);
        }
    }
    if (want_scenes_gt > 0) return countScenes(frames.items) >= want_scenes_gt;
    if (want_scenes_gt == 0 && want_alive_from < frames.items.len) {
        let idx = want_alive_from;
        while (idx < frames.items.len) : (idx += 1) {
            if (isAliveHeartbeat(frames.items[idx].data)) return true;
        }
    }
    return false;
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launchRoot(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_cdp_scene_stream] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "retired terminal and binary scene endpoints return 404")) {
        let ok = true;
        const paths: [4][]const u8 = [ "/tui", "/tui?wire=rbi", "/tui/", "/rbi/ws" ];
        for (p of paths) {
            let r1_opt = httpGet(alloc, port, p, "") catch null;
            if (*r1 := r1_opt) {
                defer r1.deinit();
                if (r1.status != 404) ok = false;
            } else {
                ok = false;
            }
            let r2_opt = httpGet(alloc, port, p, "Upgrade: websocket\r\n") catch null;
            if (*r2 := r2_opt) {
                defer r2.deinit();
                if (r2.status != 404) ok = false;
            } else {
                ok = false;
            }
        }
        checkCase("e2e_cdp_scene_stream", *passed, *failed, "retired terminal and binary scene endpoints return 404", ok);
    }

    if (shouldRunCase(case_filter, "RBI only serves CLI scene-host and font assets")) {
        let ok = true;
        const paths404: [5][]const u8 = [ "/rbi", "/rbi/", "/rbi/index.html", "/rbi/scene_client.js", "/rbi/scene_client_bg.wasm" ];
        for (p of paths404) {
            let r_opt = httpGet(alloc, port, p, "") catch null;
            if (*r := r_opt) {
                defer r.deinit();
                if (r.status != 404) ok = false;
            } else {
                ok = false;
            }
        }
        if (ok) {
            let mj_opt = httpGet(alloc, port, "/rbi/scene_host.json", "") catch null;
            if (*mj := mj_opt) {
                defer mj.deinit();
                if (mj.status != 200) ok = false;
                if (w := extractJsonString(mj.body(), "wasm")) {
                    if (!std.mem.eql(u8, w, "scene_host.wasm")) ok = false;
                } else ok = false;
            } else {
                ok = false;
            }
        }
        if (ok) {
            let mw_opt = httpGet(alloc, port, "/rbi/scene_host.wasm", "") catch null;
            if (*mw := mw_opt) {
                defer mw.deinit();
                if (mw.status != 200) ok = false;
                if (ct := mw.getHeader("content-type")) {
                    if (!std.mem.eql(u8, ct, "application/wasm")) ok = false;
                } else ok = false;
            } else {
                ok = false;
            }
        }
        if (ok) {
            let mf_opt = httpGet(alloc, port, "/rbi/fonts/NotoSans.ttf", "") catch null;
            if (*mf := mf_opt) {
                defer mf.deinit();
                if (mf.status != 200) ok = false;
            } else {
                ok = false;
            }
        }
        checkCase("e2e_cdp_scene_stream", *passed, *failed, "RBI only serves CLI scene-host and font assets", ok);
    }

    if (shouldRunCase(case_filter, "scene stream rejects malformed CDP parameters and the retired splash command")) {
        let ok = true;
        if (r0 := (client.sendRoot("Kitesurf.getRbiStartUrl", "{}")) catch null) {
            defer alloc.free(r0);
            if (std.mem.indexOf(u8, r0, "\"error\"") == null) ok = false;
        } else {
            ok = false;
        }
        const bad_params: [4][]const u8 = [
            "{\"width\":\"800\",\"height\":600}",
            "{\"width\":800,\"height\":600,\"fps\":60.5}",
            "{\"width\":800,\"height\":600,\"terminal\":\"yes\"}",
            "{\"width\":800,\"height\":600,\"cellW\":0}",
        ];
        for (bp of bad_params) {
            if (r := (client.sendRoot("Kitesurf.startSceneStream", bp)) catch null) {
                defer alloc.free(r);
                if (std.mem.indexOf(u8, r, "\"error\"") == null) ok = false;
            } else {
                ok = false;
            }
        }
        checkCase("e2e_cdp_scene_stream", *passed, *failed, "scene stream rejects malformed CDP parameters and the retired splash command", ok);
    }

    if (shouldRunCase(case_filter, "CDP scene stream preserves credit and resets after navigation")) {
        let ok = true;
        let session_ok = true;
        let frames: std.ArrayList(DecodedSceneFrame) = .empty;
        defer {
            for (f of frames.items) alloc.free(f.data);
            frames.deinit(alloc);
        }

        let sid_buf: [128]u8 = undefined;
        let sid: []const u8 = "";

        if (tr := (client.sendRoot("Target.getTargets", "{}")) catch null) {
            defer alloc.free(tr);
            if (tid := extractJsonString(tr, "targetId")) {
                let ap_buf: [256]u8 = undefined;
                const ap = std.fmt.bufPrint(&ap_buf, "{{\"targetId\":\"{s}\",\"flatten\":true}}", .{tid}) catch "";
                if (ar := (client.sendRoot("Target.attachToTarget", ap)) catch null) {
                    defer alloc.free(ar);
                    if (s := extractJsonString(ar, "sessionId")) {
                        const n = @min(s.len, sid_buf.len);
                        @memcpy(sid_buf[0..n], s[0..n]);
                        sid = sid_buf[0..n];
                    } else ok = false;
                } else { ok = false; }
            } else ok = false;
        } else { ok = false; }

        if (ok) {
            if (dm := sendCmdCollectEvents(*client, alloc, sid, "Emulation.setDeviceMetricsOverride", "{\"width\":800,\"height\":600,\"deviceScaleFactor\":1,\"mobile\":false}", *frames, *session_ok)) {
                defer alloc.free(dm);
                if (std.mem.indexOf(u8, dm, "\"error\"") != null) ok = false;
            } else ok = false;
        }

        if (ok) {
            if (ss := sendCmdCollectEvents(*client, alloc, sid, "Kitesurf.startSceneStream", "{\"width\":800,\"height\":600,\"fps\":60,\"allowPartial\":false}", *frames, *session_ok)) {
                defer alloc.free(ss);
                if (std.mem.indexOf(u8, ss, "\"heartbeatMs\":1000") == null) ok = false;
            } else ok = false;
        }

        if (ok) {
            if (nv := sendCmdCollectEvents(*client, alloc, sid, "Page.navigate", "{\"url\":\"https://ks.invalid/__fixtures/rbi-credit-window.html\"}", *frames, *session_ok)) {
                defer alloc.free(nv);
                if (std.mem.indexOf(u8, nv, "\"error\"") != null) ok = false;
            } else ok = false;
        }

        if (ok) {
            if (!pollEventsUntil(*client, alloc, sid, *frames, *session_ok, 12000, 2, 0)) ok = false;
            const stalled = countScenes(frames.items);
            * = pollEventsUntil(*client, alloc, sid, *frames, *session_ok, 300, 999999, frames.items.len + 999999);
            if (countScenes(frames.items) != stalled || stalled != 2) ok = false;

            const hb_start = frames.items.len;
            if (!pollEventsUntil(*client, alloc, sid, *frames, *session_ok, 5000, 0, hb_start)) ok = false;
            if (countScenes(frames.items) != stalled) ok = false;
        }

        if (ok) {
            if (bv := sendCmdCollectEvents(*client, alloc, sid, "Browser.getVersion", "{}", *frames, *session_ok)) {
                defer alloc.free(bv);
                if (std.mem.indexOf(u8, bv, "\"Chrome/145.0.0.0\"") == null) ok = false;
            } else ok = false;
        }

        if (ok) {
            if (a1 := sendCmdCollectEvents(*client, alloc, sid, "Kitesurf.sceneFrameAck", "{\"seq\":\"0\",\"painted\":true}", *frames, *session_ok)) {
                defer alloc.free(a1);
                if (std.mem.indexOf(u8, a1, "\"error\"") != null) ok = false;
            } else ok = false;
            if (gr := sendCmdCollectEvents(*client, alloc, sid, "Kitesurf.getSceneResources", "{\"missingB64\":123}", *frames, *session_ok)) {
                defer alloc.free(gr);
                if (std.mem.indexOf(u8, gr, "\"error\"") == null) ok = false;
            } else ok = false;
            if (a2 := sendCmdCollectEvents(*client, alloc, sid, "Kitesurf.sceneFrameAck", "{\"seq\":99999,\"painted\":true}", *frames, *session_ok)) {
                defer alloc.free(a2);
                if (std.mem.indexOf(u8, a2, "\"error\"") != null) ok = false;
            } else ok = false;
        }

        if (ok) {
            let first_seq: u32 = 0;
            for (f of frames.items) {
                if (isSceneKind(f.data)) {
                    first_seq = frameSeq(f.data);
                    break;
                }
            }
            let ack_buf: [64]u8 = undefined;
            const ack_p = std.fmt.bufPrint(&ack_buf, "{{\"seq\":{d},\"painted\":false}}", .{first_seq}) catch "";
            const stalled = countScenes(frames.items);
            if (a3 := sendCmdCollectEvents(*client, alloc, sid, "Kitesurf.sceneFrameAck", ack_p, *frames, *session_ok)) {
                defer alloc.free(a3);
                if (std.mem.indexOf(u8, a3, "\"error\"") != null) ok = false;
            } else ok = false;
            if (!pollEventsUntil(*client, alloc, sid, *frames, *session_ok, 12000, stalled + 1, 0)) ok = false;
        }

        if (ok) {
            const before = countScenes(frames.items);
            if (nv2 := sendCmdCollectEvents(*client, alloc, sid, "Page.navigate", "{\"url\":\"https://ks.invalid/__fixtures/accessibility.html\"}", *frames, *session_ok)) {
                defer alloc.free(nv2);
                if (std.mem.indexOf(u8, nv2, "\"error\"") != null) ok = false;
            } else ok = false;
            if (!pollEventsUntil(*client, alloc, sid, *frames, *session_ok, 12000, before + 1, 0)) ok = false;
            if (gr2 := sendCmdCollectEvents(*client, alloc, sid, "Kitesurf.getSceneResources", "{\"missingB64\":\"AAAAAA==\"}", *frames, *session_ok)) {
                defer alloc.free(gr2);
                if (std.mem.indexOf(u8, gr2, "\"batchB64\"") == null || std.mem.indexOf(u8, gr2, "\"error\"") != null) ok = false;
            } else ok = false;
        }

        if (ok) {
            if (dm2 := sendCmdCollectEvents(*client, alloc, sid, "Emulation.setDeviceMetricsOverride", "{\"width\":640,\"height\":480,\"deviceScaleFactor\":1,\"mobile\":false}", *frames, *session_ok)) {
                defer alloc.free(dm2);
                if (std.mem.indexOf(u8, dm2, "\"error\"") != null) ok = false;
            } else ok = false;
            const before_resize = countScenes(frames.items);
            if (ss2 := sendCmdCollectEvents(*client, alloc, sid, "Kitesurf.startSceneStream", "{\"width\":640,\"height\":480,\"allowPartial\":false}", *frames, *session_ok)) {
                defer alloc.free(ss2);
                if (std.mem.indexOf(u8, ss2, "\"error\"") != null) ok = false;
            } else ok = false;
            if (!pollEventsUntil(*client, alloc, sid, *frames, *session_ok, 12000, before_resize + 1, 0)) ok = false;
            let last_scene: []const u8 = "";
            for (f of frames.items) {
                if (isSceneKind(f.data)) last_scene = f.data;
            }
            if (last_scene.len == 0 || last_scene[0] != 3 || frameWidth(last_scene) != 640 || frameHeight(last_scene) != 480) ok = false;
        }

        if (stop_r := sendCmdCollectEvents(*client, alloc, sid, "Kitesurf.stopSceneStream", "{}", *frames, *session_ok)) {
            alloc.free(stop_r);
        }

        if (!session_ok) ok = false;
        checkCase("e2e_cdp_scene_stream", *passed, *failed, "CDP scene stream preserves credit and resets after navigation", ok);
    }

    std.debug.print("[e2e_cdp_scene_stream] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
