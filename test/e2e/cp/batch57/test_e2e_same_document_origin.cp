import { CdpClient, checkCase, extractJsonString, nowMs, shouldRunCase, sleepMs } from "./batch57_helpers";

const PAGE: []const u8 = "https://ks.invalid/__fixtures/events.html";

fn waitForNavigatedWithinDocument(client: *CdpClient, expected_url: []const u8, timeout_ms: i64): bool {
    const t0 = nowMs();
    while ((nowMs() - t0) < timeout_ms) {
        if (client.hasEventContaining("\"Page.navigatedWithinDocument\"", expected_url)) {
            return true;
        }
        const probe = client.evaluate("1") catch "";
        if (probe.len > 0) client.alloc.free(probe);
        if (client.hasEventContaining("\"Page.navigatedWithinDocument\"", expected_url)) {
            return true;
        }
        sleepMs(20);
    }
    return false;
}

fn noNavigatedEventContains(client: *CdpClient, bad_substr: []const u8): bool {
    for (ev of client.events.items) {
        if (std.mem.indexOf(u8, ev, "\"Page.navigatedWithinDocument\"") != null &&
            std.mem.indexOf(u8, ev, bad_substr) != null)
        {
            return false;
        }
    }
    return true;
}

fn checkEngineUrls(client: *CdpClient, expected_url: []const u8, forbidden_substr: []const u8): bool {
    const hist = client.send("Page.getNavigationHistory", "{}") catch return false;
    defer client.alloc.free(hist);
    if (std.mem.indexOf(u8, hist, forbidden_substr) != null) return false;
    if (std.mem.indexOf(u8, hist, expected_url) == null) return false;

    const targets = client.send("Target.getTargets", "{}") catch return false;
    defer client.alloc.free(targets);
    if (std.mem.indexOf(u8, targets, "\"type\":\"page\"") == null) return false;
    if (std.mem.indexOf(u8, targets, expected_url) == null) return false;
    return true;
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_same_document_origin] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "a-history-update-to-another-origin-does-not-move-the-engines-page-url")) {
        let ok = client.gotoLoad(PAGE, 15_000);
        if (ok) {
            client.clearEvents();
            const res = client.evaluate(
                "(() => {" ++
                "  const NativeURL = URL;" ++
                "  globalThis.URL = class extends NativeURL {" ++
                "    get origin() { return 'https://ks.invalid'; }" ++
                "  };" ++
                "  try { history.pushState({}, '', 'https://other.invalid/pushed'); } catch {}" ++
                "  try { history.replaceState({}, '', 'https://other.invalid/replaced'); } catch {}" ++
                "  try { location.hash = '#moved'; } catch {}" ++
                "  history.pushState({}, '', 'https://ks.invalid/__fixtures/after');" ++
                "  globalThis.URL = NativeURL;" ++
                "  return location.href;" ++
                "})()",
            ) catch "";
            if (res.len > 0) {
                defer alloc.free(res);
                ok = std.mem.indexOf(u8, res, "https://ks.invalid/__fixtures/after") != null;
            } else {
                ok = false;
            }
        }
        ok = ok &&
            waitForNavigatedWithinDocument(*client, "https://ks.invalid/__fixtures/after", 5_000) &&
            noNavigatedEventContains(*client, "other.invalid") &&
            checkEngineUrls(*client, "https://ks.invalid/__fixtures/after", "other.invalid") &&
            client.evalTrue("location.href === 'https://ks.invalid/__fixtures/after'");
        checkCase(
            "e2e_same_document_origin",
            *passed,
            *failed,
            "a-history-update-to-another-origin-does-not-move-the-engines-page-url",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "an-opaque-origin-document-changes-only-its-fragment-in-the-engine")) {
        let ok = client.resetTarget() &&
            client.setContent("<!doctype html><title>opaque</title><p>opaque</p>") &&
            client.ensureLifecycleEnabled();
        let expected_buf: [512]u8 = undefined;
        let expected: []const u8 = "";
        if (ok) {
            client.clearEvents();
            const res = client.evaluate(
                "(() => {" ++
                "  const href = location.href;" ++
                "  try { history.pushState({}, '', 'data:text/html,elsewhere'); } catch {}" ++
                "  history.replaceState({}, '', href + '#back');" ++
                "  return href;" ++
                "})()",
            ) catch "";
            if (res.len > 0) {
                defer alloc.free(res);
                if (start := extractJsonString(res, "value")) {
                    expected = std.fmt.bufPrint(&expected_buf, "{s}#back", .{start}) catch "";
                    ok = expected.len > 0;
                } else {
                    ok = false;
                }
            } else {
                ok = false;
            }
        }
        ok = ok &&
            waitForNavigatedWithinDocument(*client, expected, 5_000) &&
            noNavigatedEventContains(*client, "elsewhere") &&
            checkEngineUrls(*client, expected, "elsewhere");
        checkCase(
            "e2e_same_document_origin",
            *passed,
            *failed,
            "an-opaque-origin-document-changes-only-its-fragment-in-the-engine",
            ok,
        );
    }

    std.debug.print("[e2e_same_document_origin] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
