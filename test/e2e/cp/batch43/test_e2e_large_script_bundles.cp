import { CdpClient, checkCase, shouldRunCase, appendUriComponent } from "./batch43_helpers";

fn buildPolicyUrl(alloc: std.mem.Allocator, is_module: bool): ([]u8)? {
    let body: std.ArrayList(u8) = .empty;
    defer body.deinit(alloc);

    const tags: [4][]const u8 = [ "a", "b", "c", "d" ];
    const attr: []const u8 = if (is_module) " type=\"module\"" else "";
    for (tag of tags) {
        let tag_buf: [256]u8 = undefined;
        const s = std.fmt.bufPrint(
            &tag_buf,
            "<script{s} src=\"https://ks.invalid/__fixtures/policy-script.js?tag={s}&pad=7340032\"></script>",
            .{ attr, tag },
        ) catch return null;
        body.appendSlice(alloc, s) catch return null;
    }

    let url: std.ArrayList(u8) = .empty;
    errdefer url.deinit(alloc);
    url.appendSlice(alloc, "https://ks.invalid/__fixtures/policy-doc.html?body=") catch return null;
    appendUriComponent(alloc, *url, body.items) catch return null;
    return url.toOwnedSlice(alloc) catch null;
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_large_script_bundles] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "classic-parser-scripts-all-run")) {
        let ok = false;
        if (url := buildPolicyUrl(alloc, false)) {
            defer alloc.free(url);
            if (client.gotoLoad(url, 60000)) {
                ok = client.evalTrue("[...(globalThis.__ksRan || [])].sort().join(',') === 'a,b,c,d'");
            }
        }
        checkCase("e2e_large_script_bundles", *passed, *failed, "classic-parser-scripts-all-run", ok);
    }

    if (shouldRunCase(case_filter, "module-parser-scripts-all-run")) {
        let ok = false;
        if (url := buildPolicyUrl(alloc, true)) {
            defer alloc.free(url);
            if (client.gotoLoad(url, 60000)) {
                ok = client.evalTrue("[...(globalThis.__ksRan || [])].sort().join(',') === 'a,b,c,d'");
            }
        }
        checkCase("e2e_large_script_bundles", *passed, *failed, "module-parser-scripts-all-run", ok);
    }

    std.debug.print("[e2e_large_script_bundles] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
