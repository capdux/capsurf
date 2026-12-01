import {
    CdpClient,
    checkCase,
    shouldRunCase,
    extractJsonString,
    extractJsonI64,
    decodeBase64Alloc,
    decodePng,
    nowMs,
    sleepMs,
} from "./batch58_helpers";

const FIXTURE: []const u8 = "https://ks.invalid/__fixtures/screencast-partial-image.html";

fn drainScreencastFrames(
    client: *CdpClient,
    alloc: std.mem.Allocator,
    frames: *std.ArrayList([]u8),
) {
    let ack_sids: [64]i64 = undefined;
    let ack_n: usize = 0;

    for (ev of client.events.items) {
        if (std.mem.indexOf(u8, ev, "\"Page.screencastFrame\"") != null) {
            if (b64 := extractJsonString(ev, "data")) {
                if (png_bytes := decodeBase64Alloc(alloc, b64)) {
                    frames.append(alloc, png_bytes) catch alloc.free(png_bytes);
                }
            }
            if (sid := extractJsonI64(ev, "sessionId")) {
                if (ack_n < ack_sids.len) {
                    ack_sids[ack_n] = sid;
                    ack_n += 1;
                }
            }
        }
    }
    client.clearEvents();

    let i: usize = 0;
    while (i < ack_n) : (i += 1) {
        let pbuf: [64]u8 = undefined;
        const params = std.fmt.bufPrint(&pbuf, "{{\"sessionId\":{d}}}", .{ack_sids[i]}) catch continue;
        const mid = client.sendAsync(client.sessionId(), "Page.screencastFrameAck", params) catch continue;
        const r = client.recvById(mid, 64) catch "";
        if (r.len > 0) alloc.free(r);
    }
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_screencast_partial_image] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "screencast ships partial frames while an image is in flight")) {
        let frames: std.ArrayList([]u8) = .empty;
        defer {
            for (f of frames.items) alloc.free(f);
            frames.deinit(alloc);
        }

        let ok = client.gotoDomContentLoaded(FIXTURE, 25000);
        if (ok) {
            ok = client.sendOk(
                "Page.startScreencast",
                "{\"format\":\"png\",\"maxWidth\":200,\"maxHeight\":200,\"everyNthFrame\":1}",
            );
        }

        if (ok) {
            const t0 = nowMs();
            while ((nowMs() - t0) < 4000) {
                client.pumpEvents();
                drainScreencastFrames(*client, alloc, *frames);
                if (frames.items.len > 0) break;
                sleepMs(20);
            }
            if (frames.items.len == 0) ok = false;
        }

        if (ok) {
            if (!client.evalTrue("(() => { const img = document.getElementById('slow'); return !!img && !img.complete; })()")) {
                ok = false;
            }
        }

        if (ok) {
            if (first := decodePng(alloc, frames.items[0])) {
                defer first.deinit(alloc);
                if (first.isRedAt200(100, 100) || !first.isWhiteAt200(100, 100)) {
                    ok = false;
                }
            } else {
                ok = false;
            }
        }

        if (ok) {
            const deadline = nowMs() + 12000;
            let saw_red = false;
            let decoded_through: usize = 0;
            while (nowMs() < deadline) {
                client.pumpEvents();
                drainScreencastFrames(*client, alloc, *frames);
                if (frames.items.len <= decoded_through) {
                    sleepMs(25);
                    continue;
                }
                decoded_through = frames.items.len;
                const latest = frames.items[frames.items.len - 1];
                if (png := decodePng(alloc, latest)) {
                    defer png.deinit(alloc);
                    if (png.isRedAt200(100, 100)) {
                        saw_red = true;
                        break;
                    }
                }
            }
            if (!saw_red) ok = false;
        }

        if (ok) {
            if (!client.evalTrue("window.__imgLoadedAt > 0")) ok = false;
        }

        * = client.sendOk("Page.stopScreencast", "{}");
        checkCase("e2e_screencast_partial_image", *passed, *failed, "screencast ships partial frames while an image is in flight", ok);
    }

    std.debug.print("[e2e_screencast_partial_image] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
