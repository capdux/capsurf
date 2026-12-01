import { chromium, Browser, Page, LaunchOptions } from "playwright";
import { evalTrue, checkCase } from "./e2e_helpers";

pub fn runSuite(port: u16, dir: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let browser: Browser = chromium.launch(alloc, LaunchOptions{
        headless: true,
        executable_path: "/data/dev/capsurf/bin_dev/main",
        remote_debugging_port: port,
        user_data_dir: dir,
        require_executable: true,
    }) catch |e| {
        std.debug.print("[e2e_worker] launch error: {any}\n", .{e});
        return false;
    };
    defer browser.deinit();
    defer browser.close();

    const page: *Page = browser.newPage() catch |e| {
        std.debug.print("[e2e_worker] newPage error: {any}\n", .{e});
        return false;
    };

    // Case 1: blob worker echoes messages and sees DedicatedWorkerGlobalScope
    let ok1: bool = false;
    let set1_ok = true;
    page.setContent("<p>worker-host</p>") catch {
        set1_ok = false;
    };
    if (set1_ok) {
        const expr1 =
            "(() => new Promise((resolve) => {" ++
            "  const src = `var seen = 0; self.onmessage = function(e) { seen += 1; postMessage({ echo: e.data.n, seen: seen, name: self.name, isScope: self instanceof DedicatedWorkerGlobalScope, noDoc: typeof document === 'undefined', proto: location.protocol, ua: navigator.userAgent.length > 0, imgLen: new ImageData(2, 1).data.length }); };`;" ++
            "  const url = URL.createObjectURL(new Blob([src], { type: 'text/javascript' }));" ++
            "  const w = new Worker(url, { name: 'echo' });" ++
            "  const out = [];" ++
            "  const timer = setTimeout(() => resolve(false), 8000);" ++
            "  w.onmessage = (e) => {" ++
            "    out.push(e.data);" ++
            "    if (out.length === 2) {" ++
            "      clearTimeout(timer);" ++
            "      w.terminate();" ++
            "      resolve(out[0].echo === 1 && out[0].seen === 1 && out[1].echo === 2 && out[1].seen === 2 && out[0].name === 'echo' && out[0].isScope === true && out[0].noDoc === true && out[0].proto === 'blob:' && out[0].ua === true && out[0].imgLen === 8);" ++
            "    }" ++
            "  };" ++
            "  w.postMessage({ n: 1 });" ++
            "  w.postMessage({ n: 2 });" ++
            "}))()";
        ok1 = evalTrue(page, expr1);
    }
    checkCase("e2e_worker", *passed, *failed, "blob-worker-echo-and-global-scope", ok1);

    // Case 2: data: worker runs and importScripts throws NetworkError
    let ok2: bool = false;
    let set2_ok = true;
    page.setContent("<p>worker-data</p>") catch {
        set2_ok = false;
    };
    if (set2_ok) {
        const expr2 =
            "(() => new Promise((resolve) => {" ++
            "  const src = \"var r = 6 * 7; try { importScripts('x.js'); } catch (e) { r = [r, e.name]; } postMessage(r);\";" ++
            "  const w = new Worker('data:text/javascript,' + encodeURIComponent(src));" ++
            "  const timer = setTimeout(() => resolve(false), 8000);" ++
            "  w.addEventListener('message', (e) => {" ++
            "    clearTimeout(timer);" ++
            "    w.terminate();" ++
            "    resolve(Array.isArray(e.data) && e.data[0] === 42 && e.data[1] === 'NetworkError');" ++
            "  }, { once: true });" ++
            "}))()";
        ok2 = evalTrue(page, expr2);
    }
    checkCase("e2e_worker", *passed, *failed, "data-worker-importScripts-throws-NetworkError", ok2);

    std.debug.print("[e2e_worker] SUMMARY: {d}/{d} passed\n", .{ passed, passed + failed });
    return failed == 0;
}
