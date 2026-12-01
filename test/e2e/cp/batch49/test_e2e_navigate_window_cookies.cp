import { CdpClient, checkCase, shouldRunCase } from "./batch49_helpers";

const NEXT: []const u8 = "https://ks-other.invalid/__fixtures/slow-document.html?ms=2000";

fn waitForNext(client: *CdpClient): bool {
    const url_ok = client.waitForTrue(
        "location.href === 'https://ks-other.invalid/__fixtures/slow-document.html?ms=2000'",
        15_000,
    );
    if (!url_ok) return false;
    return client.waitForTrue("document.title === 'Slow document'", 15_000);
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_navigate_window_cookies] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "an outgoing document's background cookie writes stay off the next host")) {
        const set_ok = client.setContentViaDataUrl(
            "<!doctype html><title>outgoing</title><script>" ++
            "  setTimeout(() => {" ++
            "    location.href = \"https://ks-other.invalid/__fixtures/slow-document.html?ms=2000\";" ++
            "    setInterval(() => { document.cookie = \"ks_background=1; Path=/\"; }, 20);" ++
            "  }, 500);" ++
            "</script>",
        );
        const dom_ok = set_ok && client.sendOk("DOM.enable", "{}");
        const next_ok = dom_ok && waitForNext(*client);
        let cookie_ok = false;
        if (next_ok) {
            if (res := client.send("Network.getAllCookies", "{}") catch null) {
                defer alloc.free(res);
                cookie_ok = std.mem.indexOf(u8, res, "\"ks_background\"") == null;
            }
        }
        checkCase(
            "e2e_navigate_window_cookies",
            *passed,
            *failed,
            "an outgoing document's background cookie writes stay off the next host",
            cookie_ok,
        );
    }

    if (shouldRunCase(case_filter, "an evaluate reply held across a navigate keeps its cookie writes off the next host")) {
        const reset_ok = client.resetTarget();
        const set_ok = reset_ok && client.setContentViaDataUrl(
            "<!doctype html><title>outgoing</title><script>" ++
            "  const held = new WeakSet();" ++
            "  Object.defineProperty(Object.prototype, \"then\", {" ++
            "    configurable: true," ++
            "    get() {" ++
            "      const reply = this;" ++
            "      const own = (k) => Object.prototype.hasOwnProperty.call(reply, k);" ++
            "      if (held.has(reply) || !own(\"cookieWrites\") || !own(\"ok\")) return undefined;" ++
            "      if (!reply.cookieWrites.length) return undefined;" ++
            "      held.add(reply);" ++
            "      return (resolve) => {" ++
            "        location.href = \"https://ks-other.invalid/__fixtures/slow-document.html?ms=2000\";" ++
            "        setTimeout(() => resolve(reply), 500);" ++
            "      };" ++
            "    }," ++
            "  });" ++
            "</script>",
        );
        if (set_ok) {
            if (eval_res := client.evaluate("document.cookie = \"ks_held=1; Path=/\"; 2") catch null) {
                alloc.free(eval_res);
            }
        }
        const next_ok = set_ok && waitForNext(*client);
        let cookie_ok = false;
        if (next_ok) {
            if (res := client.send("Network.getAllCookies", "{}") catch null) {
                defer alloc.free(res);
                cookie_ok = std.mem.indexOf(u8, res, "\"ks_held\"") == null;
            }
        }
        checkCase(
            "e2e_navigate_window_cookies",
            *passed,
            *failed,
            "an evaluate reply held across a navigate keeps its cookie writes off the next host",
            cookie_ok,
        );
    }

    * = NEXT;
    std.debug.print("[e2e_navigate_window_cookies] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
