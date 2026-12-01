import { CdpClient, appendUrlEncoded, checkCase, shouldRunCase, sleepMs } from "./batch60_helpers";

fn buildPolicyDocUrl(alloc: std.mem.Allocator, body: []const u8): ([]u8)! {
    let url: std.ArrayList(u8) = .empty;
    errdefer url.deinit(alloc);
    url.appendSlice(alloc, "https://ks.invalid/__fixtures/policy-doc.html?body=")?;
    appendUrlEncoded(alloc, *url, body)?;
    return url.toOwnedSlice(alloc);
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_script_nomodule] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    const c1 = "nomodule classic scripts are skipped; modules ignore the attribute";
    if (shouldRunCase(case_filter, c1)) {
        const body1 =
            "<script>window.__ev = [];" ++
            "window.__mark = function (tag) { window.__ksRan = (window.__ksRan || []).concat([tag]); };</script>" ++
            "<script nomodule>__mark(\"parser-inline-nomodule\");</script>" ++
            "<script nomodule src=\"https://ks.invalid/__fixtures/policy-script.js?tag=parser-external-nomodule\" onload=\"__ev.push('load:parser')\" onerror=\"__ev.push('error:parser')\"></script>" ++
            "<script type=\"module\" nomodule>__mark(\"parser-module-nomodule\");</script>" ++
            "<script>" ++
            "  var legacy = document.createElement(\"script\");" ++
            "  legacy.src = \"https://ks.invalid/__fixtures/policy-script.js?tag=inserted-nomodule\";" ++
            "  legacy.setAttribute(\"nomodule\", \"\");" ++
            "  legacy.onload = function () { __ev.push(\"load:inserted-nomodule\"); };" ++
            "  legacy.onerror = function () { __ev.push(\"error:inserted-nomodule\"); };" ++
            "  document.head.appendChild(legacy);" ++
            "  var modern = document.createElement(\"script\");" ++
            "  modern.type = \"module\";" ++
            "  modern.src = \"https://ks.invalid/__fixtures/policy-script.js?tag=inserted-module\";" ++
            "  modern.onload = function () { __ev.push(\"load:inserted-module\"); };" ++
            "  document.head.appendChild(modern);" ++
            "</script>";

        let ok = false;
        if (url1 := buildPolicyDocUrl(alloc, body1) catch null) {
            defer alloc.free(url1);
            if (client.gotoLoad(url1, 30000)) {
                if (client.waitForTrue("((globalThis.__ev ?? []).includes('load:inserted-module'))", 20000)) {
                    sleepMs(500);
                    ok = client.evalTrue(
                        "(() => {" ++
                        "  const ran = (globalThis.__ksRan ?? []).slice().sort();" ++
                        "  const ev = globalThis.__ev ?? [];" ++
                        "  return JSON.stringify(ran) === '[\"inserted-module\",\"parser-module-nomodule\"]'" ++
                        "    && JSON.stringify(ev) === '[\"load:inserted-module\"]';" ++
                        "})()",
                    );
                }
            }
        }
        checkCase("e2e_script_nomodule", *passed, *failed, c1, ok);
    }

    const c2 = "an empty nomodule script can still run later";
    if (shouldRunCase(case_filter, c2)) {
        const body2 =
            "<script>" ++
            "  var s = document.createElement(\"script\");" ++
            "  s.setAttribute(\"nomodule\", \"\");" ++
            "  document.head.appendChild(s);" ++
            "  s.remove();" ++
            "  s.removeAttribute(\"nomodule\");" ++
            "  s.src = \"https://ks.invalid/__fixtures/policy-script.js?tag=empty-reuse\";" ++
            "  document.head.appendChild(s);" ++
            "</script>";

        let ok = false;
        if (client.resetTarget()) {
            if (url2 := buildPolicyDocUrl(alloc, body2) catch null) {
                defer alloc.free(url2);
                if (client.gotoLoad(url2, 30000)) {
                    ok = client.waitForTrue("((globalThis.__ksRan ?? []).includes('empty-reuse'))", 20000);
                }
            }
        }
        checkCase("e2e_script_nomodule", *passed, *failed, c2, ok);
    }

    std.debug.print("[e2e_script_nomodule] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
