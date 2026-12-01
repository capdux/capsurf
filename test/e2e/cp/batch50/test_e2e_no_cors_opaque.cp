import { CdpClient, checkCase, shouldRunCase } from "./batch50_helpers";

const HOST = "https://ks.invalid/__fixtures/lifecycle.html";
const SECRET = "https://ks-other.invalid/__fixtures/no-acao-secret.json";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_no_cors_opaque] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "cross-origin no-cors yields an opaque, bodyless response")) {
        const nav_ok = client.gotoDomContentLoaded(HOST, 15000);
        const ok = nav_ok && client.evalTrue(
            "fetch(\"" ++ SECRET ++ "\", { mode: \"no-cors\" }).then(async (r) => {" ++
            "  const body = await r.text();" ++
            "  return r.type === \"opaque\" && r.status === 0 && r.ok === false && Array.from(r.headers.keys()).length === 0 && body === \"\";" ++
            "}).catch(() => false)",
        );
        checkCase(
            "e2e_no_cors_opaque",
            *passed,
            *failed,
            "cross-origin no-cors yields an opaque, bodyless response",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "same-origin no-cors stays readable")) {
        const nav_ok = client.gotoDomContentLoaded(HOST, 15000);
        const ok = nav_ok && client.evalTrue(
            "fetch(\"/__fixtures/echo-headers.json\", { mode: \"no-cors\" }).then((r) => {" ++
            "  return r.type === \"basic\" && r.status === 200;" ++
            "}).catch(() => false)",
        );
        checkCase(
            "e2e_no_cors_opaque",
            *passed,
            *failed,
            "same-origin no-cors stays readable",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "no-cors rejects methods a form could not send")) {
        const nav_ok = client.gotoDomContentLoaded(HOST, 15000);
        const ok = nav_ok && client.evalTrue(
            "fetch(\"/__fixtures/echo-headers.json\", { mode: \"no-cors\", method: \"PUT\" })" ++
            "  .then(() => false)" ++
            "  .catch((e) => e.name === \"TypeError\")",
        );
        checkCase(
            "e2e_no_cors_opaque",
            *passed,
            *failed,
            "no-cors rejects methods a form could not send",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "a no-cors request is reduced to safelisted headers, gateway-side")) {
        const nav_ok = client.gotoDomContentLoaded(HOST, 15000);
        const ok = nav_ok && client.evalTrue(
            "(async () => {" ++
            "  const echo = await fetch(\"/__fixtures/echo-headers.json\", {" ++
            "    mode: \"no-cors\"," ++
            "    method: \"POST\"," ++
            "    headers: { \"x-probe\": \"leaked\", \"content-type\": \"text/plain\" }," ++
            "  }).then((r) => r.json());" ++
            "  const sawProbe = \"x-probe\" in echo;" ++
            "  const sawContentType = (echo[\"content-type\"] || \"\").includes(\"text/plain\");" ++
            "  const sawUa = \"user-agent\" in echo;" ++
            "  return sawProbe === false && sawContentType === true && sawUa === true;" ++
            "})()",
        );
        checkCase(
            "e2e_no_cors_opaque",
            *passed,
            *failed,
            "a no-cors request is reduced to safelisted headers, gateway-side",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "a cross-origin iframe exposes no contentDocument")) {
        const nav_ok = client.gotoDomContentLoaded(HOST, 15000);
        const ok = nav_ok && client.evalTrue(
            "(async () => {" ++
            "  const f = document.createElement(\"iframe\");" ++
            "  const settled = new Promise((r) => {" ++
            "    f.addEventListener(\"load\", () => r(\"load\"));" ++
            "    f.addEventListener(\"error\", () => r(\"error\"));" ++
            "    setTimeout(() => r(\"timeout\"), 5000);" ++
            "  });" ++
            "  f.src = \"" ++ SECRET ++ "\";" ++
            "  document.body.appendChild(f);" ++
            "  await settled;" ++
            "  return f.contentDocument === null;" ++
            "})()",
        );
        checkCase(
            "e2e_no_cors_opaque",
            *passed,
            *failed,
            "a cross-origin iframe exposes no contentDocument",
            ok,
        );
    }

    std.debug.print("[e2e_no_cors_opaque] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
