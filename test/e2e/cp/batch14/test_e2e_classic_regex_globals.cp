import { CdpClient, checkCase, shouldRunCase } from "./batch14_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_classic_regex_globals] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "declarations-after-regex-literal-with-quotes")) {
        const set_ok = client.setContent(
            "<!doctype html><title>t</title>" ++
            "<script>" ++
            "  var xss = /[<>'\"]/, half = 4 / 2;" ++
            "  var experiments = {}, WIDTH, B = window.lib = { ready: true };" ++
            "  function later() { return /}/.test('}'); }" ++
            "</script>" ++
            "<script>" ++
            "  document.title = JSON.stringify([window.B === B, !!(window.B && window.B.ready), typeof window.later, 'WIDTH' in window, half]);" ++
            "</script>",
        );
        const ok1 = set_ok && client.evalTrue(
            "(() => {" ++
            "  const r = JSON.parse(document.title);" ++
            "  return r[0] === true && r[1] === true && r[2] === 'function' && r[3] === true && r[4] === 2;" ++
            "})()",
        );
        checkCase(
            "e2e_classic_regex_globals",
            *passed,
            *failed,
            "declarations-after-regex-literal-with-quotes",
            ok1,
        );
    }

    if (shouldRunCase(case_filter, "division-after-keyword-identifier-not-regex")) {
        const set_ok = client.setContent(
            "<!doctype html><title>t</title>" ++
            "<script>!function(){var of=g(4),x=of/2;function s(e){var t=e+1;return t/2}var k=5;function g(n){return n}}();</script>" ++
            "<script>var of=4;var a=of/2;function f(){return 1}var b=a/3;var c=1;</script>" ++
            "<script>" ++
            "  var s = document.createElement('script');" ++
            "  s.textContent = 'var o2 = { in: 4 }; var a2 = o2.in/2; function f2() { return 1 } var b2 = a2/3; window.ran2 = 1;';" ++
            "  document.head.appendChild(s);" ++
            "  (function done() {" ++
            "    if (!window.ran2) return setTimeout(done, 10);" ++
            "    document.title = JSON.stringify([typeof window.k, typeof window.f, typeof window.b, typeof window.f2, typeof window.b2]);" ++
            "  })();" ++
            "</script>",
        );
        const ok2 = set_ok && client.evalTrue(
            "new Promise((resolve) => {" ++
            "  const deadline = Date.now() + 15000;" ++
            "  function poll() {" ++
            "    if (document.title.startsWith('[')) {" ++
            "      const r = JSON.parse(document.title);" ++
            "      return resolve(r[0] === 'undefined' && r[1] === 'function' && r[2] === 'number' && r[3] === 'function' && r[4] === 'number');" ++
            "    }" ++
            "    if (Date.now() > deadline) return resolve(false);" ++
            "    setTimeout(poll, 10);" ++
            "  }" ++
            "  poll();" ++
            "})",
        );
        checkCase(
            "e2e_classic_regex_globals",
            *passed,
            *failed,
            "division-after-keyword-identifier-not-regex",
            ok2,
        );
    }

    if (shouldRunCase(case_filter, "division-after-string-not-regex")) {
        const set_ok = client.setContent(
            "<!doctype html><title>t</title>" ++
            "<script>var ratio = '50' / 2, R2 = 1; function afterDivision() { return ratio; }</script>" ++
            "<script>var q = '8' / 2; function scoped(n) { var h = n / 2; var local = h; return local; }</script>" ++
            "<script>" ++
            "  document.title = JSON.stringify([typeof window.afterDivision, window.R2, scoped(4), 'local' in window]);" ++
            "</script>",
        );
        const ok3 = set_ok && client.evalTrue(
            "(() => {" ++
            "  const r = JSON.parse(document.title);" ++
            "  return r[0] === 'function' && r[1] === 1 && r[2] === 2 && r[3] === false;" ++
            "})()",
        );
        checkCase(
            "e2e_classic_regex_globals",
            *passed,
            *failed,
            "division-after-string-not-regex",
            ok3,
        );
    }

    std.debug.print("[e2e_classic_regex_globals] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
