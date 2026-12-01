import { CdpClient, checkCase, nowMs, shouldRunCase } from "./batch78_helpers";

const FIXTURE: []const u8 = "https://ks.invalid/__fixtures/font-face-unicode-range.html";
const WEBFONT_FIXTURE: []const u8 = "https://ks.invalid/__fixtures/webfont.html";

fn waitForWoff2Count(client: *CdpClient, min_count: u32, timeout_ms: i64): bool {
    const t0 = nowMs();
    while (client.woff2_count < min_count && (nowMs() - t0) < timeout_ms) {
        client.pumpEvents(100);
    }
    return client.woff2_count >= min_count;
}

fn waitForGreekWoff2(client: *CdpClient, timeout_ms: i64): bool {
    const t0 = nowMs();
    while (!client.seen_greek_woff2 && (nowMs() - t0) < timeout_ms) {
        client.pumpEvents(100);
    }
    return client.seen_greek_woff2;
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_font_face_unicode_range_gating] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "only the subsets covering the page's text are fetched")) {
        let ok = false;
        if (client.enableNetwork() && client.gotoLoad(FIXTURE, 30000)) {
            * = waitForWoff2Count(*client, 2, 5000);
            client.pumpEvents(800);
            const initial_ok = client.seen_bungee_woff2 &&
                client.seen_cyrillic_woff2 &&
                !client.seen_greek_woff2;
            const delta_ok = client.evalTrue(
                "(() => { const w = (id) => document.getElementById(id).getBoundingClientRect().width; return Math.abs(w('target') - w('control')) >= 30; })()",
            );
            if (initial_ok && delta_ok) {
                const ev = client.evaluate(
                    "(() => { const p = document.createElement('p'); p.style.fontFamily = '\"RangeFont\", serif'; p.textContent = 'Ωμέγα'; document.body.appendChild(p); return p.getBoundingClientRect().width; })()",
                ) catch "";
                if (ev.len > 0) alloc.free(ev);
                ok = waitForGreekWoff2(*client, 5000);
            }
        }
        checkCase(
            "e2e_font_face_unicode_range_gating",
            *passed,
            *failed,
            "only the subsets covering the page's text are fetched",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "a face without unicode-range is fetched on family use alone")) {
        let ok = false;
        if (client.enableNetwork() && client.gotoLoad(WEBFONT_FIXTURE, 30000)) {
            ok = waitForWoff2Count(*client, 1, 5000);
        }
        checkCase(
            "e2e_font_face_unicode_range_gating",
            *passed,
            *failed,
            "a face without unicode-range is fetched on family use alone",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "an in-place CharacterData write pulls the subset it needs")) {
        let ok = false;
        if (client.enableNetwork() && client.gotoLoad(FIXTURE, 30000)) {
            if (waitForWoff2Count(*client, 2, 5000) && !client.seen_greek_woff2) {
                const ev = client.evaluate(
                    "(() => { const p = document.getElementById('target'); p.firstChild.data = 'Ωμέγα'; return p.getBoundingClientRect().width; })()",
                ) catch "";
                if (ev.len > 0) alloc.free(ev);
                ok = waitForGreekWoff2(*client, 5000);
            }
        }
        checkCase(
            "e2e_font_face_unicode_range_gating",
            *passed,
            *failed,
            "an in-place CharacterData write pulls the subset it needs",
            ok,
        );
    }

    std.debug.print("[e2e_font_face_unicode_range_gating] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
