import { CdpClient, checkCase, shouldRunCase, nowMs, sleepMs } from "./batch67_helpers";

const FIXTURE_ORIGIN: []const u8 = "https://ks.invalid";
const FONT_TIMEOUT_MS: i64 = 10_000;

fn hasFontResponse200(client: *CdpClient, url: []const u8): bool {
    for (ev of client.events.items) {
        if (std.mem.indexOf(u8, ev, "\"Network.responseReceived\"") != null &&
            std.mem.indexOf(u8, ev, "\"Font\"") != null &&
            std.mem.indexOf(u8, ev, url) != null &&
            std.mem.indexOf(u8, ev, "\"status\":200") != null)
        {
            return true;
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

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_webfont_link] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "linked font aliases and weight descriptors use the Bungee fixture")) {
        const net_ok = client.sendOk("Network.enable", "{}");
        const nav_ok = net_ok && client.gotoLoad("https://ks.invalid/__fixtures/webfont-link.html", 15_000);

        let fonts_ok = false;
        if (nav_ok) {
            const url1 = "https://ks.invalid/__fixtures/bungee.woff2\"";
            const url2 = "https://ks.invalid/__fixtures/bungee.woff2?v=med\"";
            const t0 = nowMs();
            while ((nowMs() - t0) < FONT_TIMEOUT_MS) {
                if (hasFontResponse200(*client, url1) && hasFontResponse200(*client, url2)) {
                    fonts_ok = true;
                    break;
                }
                client.pumpEvents();
                sleepMs(25);
            }
        }

        const width_ok = fonts_ok && client.waitForEvalTrue(
            "(() => {" ++
            "  const width = (id) => {" ++
            "    const el = document.getElementById(id);" ++
            "    if (!el) return NaN;" ++
            "    return el.getBoundingClientRect().width;" ++
            "  };" ++
            "  const fallback = width('fallback');" ++
            "  if (!Number.isFinite(fallback)) return false;" ++
            "  const ids = ['fixture', 'fixturedesc', 'fixturedesc500', 'duo400', 'duo500'];" ++
            "  const deltas = ids.map((id) => Math.abs(width(id) - fallback));" ++
            "  return Math.min(...deltas) >= 30;" ++
            "})()",
            FONT_TIMEOUT_MS,
        );

        checkCase(
            "e2e_webfont_link",
            *passed,
            *failed,
            "linked font aliases and weight descriptors use the Bungee fixture",
            width_ok,
        );
    }

    std.debug.print("[e2e_webfont_link] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
