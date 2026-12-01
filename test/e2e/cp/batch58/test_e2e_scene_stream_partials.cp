import {
    CdpClient,
    checkCase,
    shouldRunCase,
    extractJsonString,
    decodeBase64Alloc,
    httpGetBody,
    nowMs,
    sleepMs,
} from "./batch58_helpers";

struct PartialFrameInfo {
    kind: u8,
    seq: u32,
    width: u16,
    height: u16,
    base_seq: u32,
    byte_len: usize,
}

fn readLeU32(b: []const u8, off: usize): u32 {
    if (off + 4 > b.len) return 0;
    return (@as(u32, b[off])) |
        (@as(u32, b[off + 1]) << 8) |
        (@as(u32, b[off + 2]) << 16) |
        (@as(u32, b[off + 3]) << 24);
}

fn readLeU16(b: []const u8, off: usize): u16 {
    if (off + 2 > b.len) return 0;
    return (@as(u16, b[off])) | (@as(u16, b[off + 1]) << 8);
}

fn drainSceneFrames(
    client: *CdpClient,
    alloc: std.mem.Allocator,
    frames: *std.ArrayList(PartialFrameInfo),
) {
    for (ev of client.events.items) {
        if (std.mem.indexOf(u8, ev, "\"Kitesurf.sceneFrame\"") != null) {
            if (b64 := extractJsonString(ev, "data")) {
                if (bytes := decodeBase64Alloc(alloc, b64)) {
                    defer alloc.free(bytes);
                    if (bytes.len >= 11 && (bytes[0] == 3 || bytes[0] == 5)) {
                        const info = PartialFrameInfo{
                            kind: bytes[0],
                            seq: readLeU32(bytes, 3),
                            width: readLeU16(bytes, 7),
                            height: readLeU16(bytes, 9),
                            base_seq: if (bytes[0] == 5 && bytes.len >= 31) readLeU32(bytes, 27) else 0,
                            byte_len: bytes.len,
                        };
                        frames.append(alloc, info) catch {};
                    }
                }
            }
        }
    }
    client.clearEvents();
}

fn nextSceneFrame(
    client: *CdpClient,
    alloc: std.mem.Allocator,
    frames: *std.ArrayList(PartialFrameInfo),
    consumed: *usize,
    painted: bool,
    timeout_ms: i64,
): (PartialFrameInfo)? {
    const t0 = nowMs();
    while ((nowMs() - t0) < timeout_ms) {
        client.pumpEvents();
        drainSceneFrames(client, alloc, frames);
        if (frames.items.len > consumed.*) {
            const f = frames.items[consumed.*];
            consumed.* += 1;
            let pbuf: [64]u8 = undefined;
            const p_str = if (painted) "true" else "false";
            const params = std.fmt.bufPrint(&pbuf, "{{\"seq\":{d},\"painted\":{s}}}", .{ f.seq, p_str }) catch "";
            if (params.len > 0) {
                * = client.sendOk("Kitesurf.sceneFrameAck", params);
            }
            return f;
        }
        sleepMs(20);
    }
    return null;
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_scene_stream_partials] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "scene patches composite through the CLI wasm and recover with full frames")) {
        let ok = true;

        // 1. Check /rbi/scene_host.json has retainedFrames: true
        if (manifest := httpGetBody(alloc, port, "/rbi/scene_host.json")) {
            defer alloc.free(manifest);
            if (std.mem.indexOf(u8, manifest, "\"retainedFrames\":true") == null) ok = false;
        } else {
            ok = false;
        }

        if (ok) ok = client.setViewport(800, 600);

        // 2. Build HTML with checkbox + 40 blue boxes
        if (ok) {
            let html: std.ArrayList(u8) = .empty;
            defer html.deinit(alloc);
            html.appendSlice(
                alloc,
                "<body style=\"margin:0;min-height:2000px;background:white\">" ++
                "<input id=\"check\" type=\"checkbox\" style=\"position:absolute;left:100px;top:100px;width:40px;height:40px;accent-color:red\">",
            ) catch {
                ok = false;
            };
            if (ok) {
                let i: usize = 0;
                while (i < 40) : (i += 1) {
                    let bbuf: [160]u8 = undefined;
                    const box = std.fmt.bufPrint(
                        &bbuf,
                        "<div style=\"position:absolute;left:{d}px;top:{d}px;width:20px;height:20px;background:blue\"></div>",
                        .{ 400 + (i % 5) * 50, i * 10 },
                    ) catch "";
                    html.appendSlice(alloc, box) catch {
                        ok = false;
                        break;
                    };
                }
            }
            if (ok) ok = client.setContent(html.items);
        }

        let frames: std.ArrayList(PartialFrameInfo) = .empty;
        defer frames.deinit(alloc);
        let consumed: usize = 0;

        if (ok) ok = client.sendOk("Kitesurf.startSceneStream", "{\"width\":800,\"height\":600,\"fps\":30,\"allowPartial\":true}");

        // Initial full frame
        if (ok) {
            if (f0 := nextSceneFrame(*client, alloc, *frames, *consumed, true, 5000)) {
                if (f0.kind != 3) ok = false;
            } else {
                ok = false;
            }
        }

        // Move checkbox to commit cascade damage, expect full base frame
        let base_seq: u32 = 0;
        let base_len: usize = 0;
        if (ok) {
            const r = client.evaluate("(() => { const cb = document.querySelector('#check'); if (cb) cb.style.left = '101px'; })()") catch "";
            if (r.len > 0) alloc.free(r);
            if (base := nextSceneFrame(*client, alloc, *frames, *consumed, true, 5000)) {
                if (base.kind != 3) ok = false;
                base_seq = base.seq;
                base_len = base.byte_len;
            } else {
                ok = false;
            }
        }

        // Toggle checkbox.checked = true -> expect partial patch frame (kind 5)
        if (ok) {
            const r = client.evaluate("(() => { const cb = document.querySelector('#check'); if (cb) cb.checked = true; })()") catch "";
            if (r.len > 0) alloc.free(r);
            if (patch := nextSceneFrame(*client, alloc, *frames, *consumed, true, 5000)) {
                if (patch.kind != 5 || patch.base_seq != base_seq || patch.byte_len >= base_len) {
                    ok = false;
                }
            } else {
                ok = false;
            }
        }

        // Toggle checkbox.checked = false -> reject patch (painted: false) -> expect full recovery frame (kind 3)
        if (ok) {
            const r = client.evaluate("(() => { const cb = document.querySelector('#check'); if (cb) cb.checked = false; })()") catch "";
            if (r.len > 0) alloc.free(r);
            if (rej := nextSceneFrame(*client, alloc, *frames, *consumed, false, 5000)) {
                if (rej.kind != 5) ok = false;
            } else {
                ok = false;
            }
            if (ok) {
                if (rec := nextSceneFrame(*client, alloc, *frames, *consumed, true, 5000)) {
                    if (rec.kind != 3) ok = false;
                } else {
                    ok = false;
                }
            }
        }

        // Scroll -> expect full frame (kind 3)
        if (ok) {
            const r = client.evaluate("scrollTo(0, 80)") catch "";
            if (r.len > 0) alloc.free(r);
            if (scr := nextSceneFrame(*client, alloc, *frames, *consumed, true, 5000)) {
                if (scr.kind != 3) ok = false;
            } else {
                ok = false;
            }
        }

        // Resize to 640x480 -> expect full frame (kind 3) with 640x480
        let resized_seq: u32 = 0;
        if (ok) {
            ok = client.setViewport(640, 480);
            if (ok) ok = client.sendOk("Kitesurf.startSceneStream", "{\"width\":640,\"height\":480,\"fps\":30,\"allowPartial\":true}");
            if (ok) {
                if (rs := nextSceneFrame(*client, alloc, *frames, *consumed, true, 5000)) {
                    if (rs.kind != 3 || rs.width != 640 || rs.height != 480) ok = false;
                    resized_seq = rs.seq;
                } else {
                    ok = false;
                }
            }
        }

        // Navigate / setContent -> expect full frame with seq > resized_seq
        if (ok) {
            ok = client.setContent("<body style=\"background:green\"><div style=\"width:40px;height:40px\"></div>");
            if (ok) {
                if (nav := nextSceneFrame(*client, alloc, *frames, *consumed, true, 5000)) {
                    if (nav.kind != 3 || nav.seq <= resized_seq) ok = false;
                } else {
                    ok = false;
                }
            }
        }

        * = client.sendOk("Kitesurf.stopSceneStream", "{}");
        checkCase("e2e_scene_stream_partials", *passed, *failed, "scene patches composite through the CLI wasm and recover with full frames", ok);
    }

    std.debug.print("[e2e_scene_stream_partials] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
