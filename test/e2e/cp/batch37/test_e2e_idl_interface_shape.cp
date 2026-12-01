import {
    CdpClient,
    checkCase,
    shouldRunCase,
    readFileAlloc,
} from "./batch37_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_idl_interface_shape] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    const case_name = "idlStub interface objects have WebIDL name/class-string shape";
    if (shouldRunCase(case_filter, case_name)) {
        let ok = false;
        if (html := (readFileAlloc(alloc, "/data/dev/capsurf/test/e2e/html/idl-interface-shape.html") catch null)) {
            defer alloc.free(html);
            if (client.setContent(html)) {
                const html_doc_ok = client.evalTrue(
                    "typeof HTMLDocument === 'function' && (document instanceof HTMLDocument)",
                );
                const report_ok = client.evalTrue(
                    "(() => {" ++
                    "  const r = JSON.parse(globalThis.__idlReport || 'null');" ++
                    "  if (!r) return false;" ++
                    "  const names = ['ValidityState','TimeRanges','MediaError','CanvasRenderingContext2D','Storage','Navigation','HTMLElement'];" ++
                    "  for (const name of names) {" ++
                    "    const e = r[name];" ++
                    "    if (!e || e.name !== name || e.ctorTag !== '[object Function]' || e.protoTag !== '[object ' + name + ']' || e.tagIsData !== true || e.tagEnumerable !== false) return false;" ++
                    "  }" ++
                    "  return true;" ++
                    "})()",
                );
                ok = html_doc_ok && report_ok;
            }
        }
        checkCase("e2e_idl_interface_shape", *passed, *failed, case_name, ok);
    }

    std.debug.print("[e2e_idl_interface_shape] passed={d} failed={d}\n", .{ passed, failed });
    return failed == 0;
}
