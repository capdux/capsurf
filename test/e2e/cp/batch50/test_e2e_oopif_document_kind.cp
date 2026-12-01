import { CdpClient, checkCase, shouldRunCase, nowMs, sleepMs } from "./batch50_helpers";

const CHILD_ORIGIN = "http://127.0.0.1:8787";

fn checkChildRan(client: *CdpClient, kind: []const u8, run_str: []const u8): i32 {
    client.clearEvents();
    let url_buf: [256]u8 = undefined;
    const url = std.fmt.bufPrint(
        &url_buf,
        "http://localhost:8787/__fixtures/oopif-kind-host.html?kind={s}&run={s}",
        .{ kind, run_str },
    ) catch return -2;

    if (!client.gotoLoad(url, 15000)) return -2;

    let ctx_id_opt: i64? = null;
    let i: usize = 0;
    while (i < 20) : (i += 1) {
        if (found := client.findContextIdByOrigin(CHILD_ORIGIN)) {
            ctx_id_opt = found;
            break;
        }
        sleepMs(250);
        const probe = client.evaluate("document.readyState") catch "";
        if (probe.len > 0) client.alloc.free(probe);
        if (found2 := client.findContextIdByOrigin(CHILD_ORIGIN)) {
            ctx_id_opt = found2;
            break;
        }
    }

    const ctx_id = ctx_id_opt orelse return -1;
    const r = client.evaluateInContext(
        "document.documentElement.getAttribute(\"data-executed\")",
        ctx_id,
    ) catch return -2;
    defer client.alloc.free(r);

    if (std.mem.indexOf(u8, r, "\"value\":\"1\"") != null) {
        return 1;
    }
    return 0;
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_oopif_document_kind] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "a cross-origin child document is classified like a top-level document")) {
        const en = client.send("Runtime.enable", "{}") catch "";
        if (en.len > 0) alloc.free(en);

        let run_buf: [32]u8 = undefined;
        const run_str = std.fmt.bufPrint(&run_buf, "{d}", .{nowMs()}) catch "0";

        const r_html = checkChildRan(*client, "html", run_str);
        const r_text = checkChildRan(*client, "text", run_str);
        const r_json = checkChildRan(*client, "json", run_str);
        const r_att = checkChildRan(*client, "attachment", run_str);
        const r_204 = checkChildRan(*client, "204", run_str);
        const r_205 = checkChildRan(*client, "205", run_str);

        let hits_buf: [256]u8 = undefined;
        const hits_expr = std.fmt.bufPrint(
            &hits_buf,
            "fetch(\"http://localhost:8787/__fixtures/oopif-kind-hits?kind=attachment&run={s}\").then((r) => r.json()).then((d) => d.hits === 1)",
            .{run_str},
        ) catch "";
        const hits_ok = hits_expr.len > 0 && client.evalTrue(hits_expr);

        const ok = (r_html == 1) && (r_text == 0) && (r_json == 0) &&
            (r_att == -1) && (r_204 == -1) && (r_205 == -1) && hits_ok;

        if (!ok) {
            std.debug.print(
                "[e2e_oopif_document_kind] detail: html={d} text={d} json={d} att={d} 204={d} 205={d} hits={any}\n",
                .{ r_html, r_text, r_json, r_att, r_204, r_205, hits_ok },
            );
        }

        checkCase(
            "e2e_oopif_document_kind",
            *passed,
            *failed,
            "a cross-origin child document is classified like a top-level document",
            ok,
        );
    }

    std.debug.print("[e2e_oopif_document_kind] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
