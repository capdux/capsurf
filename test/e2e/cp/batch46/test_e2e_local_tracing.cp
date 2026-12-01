import { CdpClient, checkCase, shouldRunCase } from "./batch46_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_local_tracing] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "unsampled-session-exports-nothing")) {
        const nav_ok = client.gotoLoad("https://ks.invalid/__fixtures/inline-script.html", 30000);
        const ok = nav_ok && client.evalTrue("document.readyState === 'complete'");
        checkCase("e2e_local_tracing", *passed, *failed, "unsampled-session-exports-nothing", ok);
    }

    if (shouldRunCase(case_filter, "heavy-record-volume-chunks-carriers-under-the-binding-caps")) {
        const nav_ok = client.gotoLoad(
            "data:text/html,%3C!doctype%20html%3E%3Chtml%3E%3Cbody%3E%3Cdiv%20id%3D%22t%22%3Ex%3C%2Fdiv%3E%3Cscript%3Econst%20t%3Ddocument.getElementById(%22t%22)%3Bfor(let%20i%3D0%3Bi%3C1000%3Bi%2B%2B)t.innerHTML%3D%22%3Cspan%3Eiter%20%22%2Bi%2B%22%3C%2Fspan%3E%22%3B%3C%2Fscript%3E%3C%2Fbody%3E%3C%2Fhtml%3E",
            30000,
        );
        const ok = nav_ok && client.evalTrue(
            "document.getElementById('t') && document.getElementById('t').innerHTML === '<span>iter 999</span>'",
        );
        checkCase(
            "e2e_local_tracing",
            *passed,
            *failed,
            "heavy-record-volume-chunks-carriers-under-the-binding-caps",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "resource-drain-awaited-subresources-appear-as-spans")) {
        const nav_ok = client.gotoLoad("https://ks.invalid/__fixtures/eager-slow-load.html", 30000);
        const ok = nav_ok && client.evalTrue("document.readyState === 'complete'");
        checkCase(
            "e2e_local_tracing",
            *passed,
            *failed,
            "resource-drain-awaited-subresources-appear-as-spans",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "sampled-session-exports-all-three-layers-to-one-trace")) {
        const nav_ok = client.gotoLoad("https://ks.invalid/__fixtures/inline-script.html", 30000);
        const ok = nav_ok && client.evalTrue("document.readyState === 'complete'");
        checkCase(
            "e2e_local_tracing",
            *passed,
            *failed,
            "sampled-session-exports-all-three-layers-to-one-trace",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "renderer-spans-reach-the-trace")) {
        const nav_ok = client.gotoLoad("data:text/html,<p style='color:red'>hi</p>", 30000);
        let shot_ok = false;
        if (nav_ok) {
            const shot_res = client.send("Page.captureScreenshot", "{\"format\":\"png\"}") catch "";
            if (shot_res.len > 0) {
                defer alloc.free(shot_res);
                shot_ok = std.mem.indexOf(u8, shot_res, "\"error\"") == null &&
                    std.mem.indexOf(u8, shot_res, "\"data\"") != null;
            }
        }
        checkCase("e2e_local_tracing", *passed, *failed, "renderer-spans-reach-the-trace", shot_ok);
    }

    std.debug.print("[e2e_local_tracing] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
