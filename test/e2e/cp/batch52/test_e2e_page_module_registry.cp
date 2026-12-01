import { CdpClient, checkCase, shouldRunCase, sleepMs } from "./batch52_helpers";

fn pollTitleEquals(client: *CdpClient, expected: []const u8): bool {
    let expr_buf: [256]u8 = undefined;
    const expr = std.fmt.bufPrint(&expr_buf, "document.title === '{s}'", .{expected}) catch return false;
    let tries: usize = 0;
    while (tries < 150) : (tries += 1) {
        if (client.evalTrue(expr)) return true;
        sleepMs(50);
    }
    return false;
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_page_module_registry] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "a page module cannot statically import the isolate's own modules")) {
        const set_ok = client.setContent(
            "<!doctype html><title>start</title><script type=\"module\">" ++
            "  import * as ns from \"file:///bundle/internal-state.js\";" ++
            "  ((ns) => { document.title = \"static:\" + typeof ns.getInternalState; })(ns);" ++
            "</script>",
        );
        let ready = false;
        if (set_ok) {
            let tries: usize = 0;
            while (tries < 150) : (tries += 1) {
                if (client.evalTrue("document.readyState === 'complete'")) {
                    ready = true;
                    break;
                }
                sleepMs(50);
            }
        }
        const ok = set_ok && ready && client.evalTrue("document.title === 'start'");
        checkCase("e2e_page_module_registry", *passed, *failed, "a page module cannot statically import the isolate's own modules", ok);
    }

    if (shouldRunCase(case_filter, "a classic script cannot import the isolate's own modules")) {
        const set_ok = client.setContent(
            "<!doctype html><title>start</title><script>" ++
            "  import(\"file:///bundle/internal-state.js\").then(" ++
            "    (ns) => { document.title = \"dynamic:\" + typeof ns.getInternalState; }," ++
            "    () => { document.title = \"refused\"; }" ++
            "  );" ++
            "</script>",
        );
        const ok = set_ok && pollTitleEquals(*client, "refused");
        checkCase("e2e_page_module_registry", *passed, *failed, "a classic script cannot import the isolate's own modules", ok);
    }

    if (shouldRunCase(case_filter, "the runtime module loader does not load the isolate's own modules")) {
        const set_ok = client.setContent(
            "<!doctype html><title>start</title><script>" ++
            "  try {" ++
            "    const internals = globalThis[Symbol.for(\"kitesurf.internals\")];" ++
            "    Promise.resolve(internals.nativeImport(\"file:///bundle/internal-state.js\"))" ++
            "      .then((ns) => { document.title = \"loader:\" + typeof ns.getInternalState; }, () => { document.title = \"refused\"; });" ++
            "  } catch {" ++
            "    document.title = \"refused\";" ++
            "  }" ++
            "</script>",
        );
        const ok = set_ok && pollTitleEquals(*client, "refused");
        checkCase("e2e_page_module_registry", *passed, *failed, "the runtime module loader does not load the isolate's own modules", ok);
    }

    if (shouldRunCase(case_filter, "an inserted script cannot import the isolate's own modules")) {
        const set_ok = client.setContent(
            "<!doctype html><title>start</title><script>" ++
            "  const s = document.createElement(\"script\");" ++
            "  s.textContent = 'import(\"file:///bundle/internal-state.js\").then((ns) => { document.title = \"inserted:\" + typeof ns.getInternalState; }, () => { document.title = \"refused\"; });';" ++
            "  document.body.appendChild(s);" ++
            "</script>",
        );
        const ok = set_ok && pollTitleEquals(*client, "refused");
        checkCase("e2e_page_module_registry", *passed, *failed, "an inserted script cannot import the isolate's own modules", ok);
    }

    if (shouldRunCase(case_filter, "a classic script the module lexer misreads cannot import the isolate's own modules")) {
        const set_ok = client.setContent(
            "<!doctype html><title>start</title><script>" ++
            "  {}\n" ++
            "  /}/.test(\"\");\n" ++
            "  import(\"./internal-state.js\").then(" ++
            "    (ns) => { document.title = \"lexer:\" + typeof ns.getInternalState; }," ++
            "    () => { document.title = \"refused\"; }" ++
            "  );" ++
            "</script>",
        );
        const ok = set_ok && pollTitleEquals(*client, "refused");
        checkCase("e2e_page_module_registry", *passed, *failed, "a classic script the module lexer misreads cannot import the isolate's own modules", ok);
    }

    std.debug.print("[e2e_page_module_registry] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
