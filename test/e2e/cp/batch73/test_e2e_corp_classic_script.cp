import { CdpClient, checkCase, shouldRunCase } from "./batch73_helpers";

const PAGE = "https://ks.invalid/__fixtures/corp-script-page.html";

fn ranIs(client: *CdpClient, alloc: std.mem.Allocator, query: []const u8, expected: []const u8): bool {
    let url: std.ArrayList(u8) = .empty;
    defer url.deinit(alloc);
    url.appendSlice(alloc, PAGE) catch return false;
    url.appendSlice(alloc, query) catch return false;

    if (!client.gotoLoad(url.items, 15000)) return false;
    return client.evalContains("(() => Number(globalThis.__ks_corp_ran || 0))()", expected);
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_corp_classic_script] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "no CORP header executes")) {
        const ok = ranIs(*client, alloc, "", "\"value\":1");
        checkCase("e2e_corp_classic_script", *passed, *failed, "no CORP header executes", ok);
    }

    if (shouldRunCase(case_filter, "CORP same-origin blocks a cross-origin classic script")) {
        const ok = ranIs(*client, alloc, "?policy=same-origin", "\"value\":0");
        checkCase(
            "e2e_corp_classic_script",
            *passed,
            *failed,
            "CORP same-origin blocks a cross-origin classic script",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "CORP same-site blocks across sites")) {
        const ok = ranIs(*client, alloc, "?policy=same-site", "\"value\":0");
        checkCase(
            "e2e_corp_classic_script",
            *passed,
            *failed,
            "CORP same-site blocks across sites",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "an unrecognized CORP value is ignored")) {
        const ok = ranIs(*client, alloc, "?policy=SAME-ORIGIN", "\"value\":1") &&
            ranIs(*client, alloc, "?policy=cross-origin", "\"value\":1") &&
            ranIs(*client, alloc, "?policy=same-origin%2C%20x", "\"value\":1");
        checkCase(
            "e2e_corp_classic_script",
            *passed,
            *failed,
            "an unrecognized CORP value is ignored",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "a crossorigin script is governed by ACAO, not CORP")) {
        const ok = ranIs(*client, alloc, "?crossorigin=1&policy=cross-origin", "\"value\":0");
        checkCase(
            "e2e_corp_classic_script",
            *passed,
            *failed,
            "a crossorigin script is governed by ACAO, not CORP",
            ok,
        );
    }

    std.debug.print("[e2e_corp_classic_script] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
