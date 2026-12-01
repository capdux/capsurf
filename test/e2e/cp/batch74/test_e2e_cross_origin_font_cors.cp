import { CdpClient, checkCase, shouldRunCase, sleepMs } from "./batch74_helpers";

const FIXTURE: []const u8 = "https://ks.invalid/__fixtures/cross-origin-font.html";

fn verifyFontVerdicts(client: *CdpClient): bool {
    if (!client.setViewport(600, 300)) return false;
    if (!client.gotoDomContentLoaded(FIXTURE, 30000)) return false;
    if (!client.waitForEvalTrue("document.title === 'FONTSETTLED'", 20000)) return false;

    return client.evalTrue(
        "(() => {" ++
        "  const w = (id) => document.getElementById(id).getBoundingClientRect().width;" ++
        "  const fallback = w('fallback');" ++
        "  const cors = w('cors');" ++
        "  const nocors = w('nocors');" ++
        "  const fontsReady = !!document.getElementById('fontsready');" ++
        "  return Number.isFinite(fallback) && Number.isFinite(cors) && Number.isFinite(nocors)" ++
        "    && cors > fallback * 1.1 && nocors === fallback && fontsReady === true && nocors > 0;" ++
        "})()",
    );
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    if (shouldRunCase(case_filter, "an ACAO-granted cross-origin face shapes; an ACAO-less one falls back")) {
        let ok = false;
        if (client := CdpClient.launch(alloc, port, dir) catch null) {
            let c = client;
            defer c.deinit();
            defer c.close();
            ok = verifyFontVerdicts(*c);
        } else {
            std.debug.print("[e2e_cross_origin_font_cors] launch error\n", .{});
        }
        checkCase(
            "e2e_cross_origin_font_cors",
            *passed,
            *failed,
            "an ACAO-granted cross-origin face shapes; an ACAO-less one falls back",
            ok,
        );
        sleepMs(100);
    }

    if (shouldRunCase(case_filter, "the same verdicts hold on a pixel-free CDP session")) {
        let dir_buf: [256]u8 = undefined;
        const skip_dir = std.fmt.bufPrint(&dir_buf, "{s}-skip", .{dir}) catch dir;
        let ok = false;
        if (client := CdpClient.launchSkipRaster(alloc, port, skip_dir) catch null) {
            let c = client;
            defer c.deinit();
            defer c.close();
            ok = verifyFontVerdicts(*c);
        } else {
            std.debug.print("[e2e_cross_origin_font_cors] launchSkipRaster error\n", .{});
        }
        checkCase(
            "e2e_cross_origin_font_cors",
            *passed,
            *failed,
            "the same verdicts hold on a pixel-free CDP session",
            ok,
        );
    }

    std.debug.print("[e2e_cross_origin_font_cors] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
