import { CdpClient, checkCase, shouldRunCase } from "./batch7_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_dommatrix_transform_string] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    // Case 1: DOMMatrix parses matrix and matrix3d strings
    if (shouldRunCase(case_filter, "dommatrix-parse-matrix")) {
        const html =
            "<script>" ++
            "  (function () {" ++
            "    var m = new DOMMatrix(\"matrix(1, 2, 3, 4, 5, 6)\");" ++
            "    var m3 = new DOMMatrix(\"matrix3d(1,0,0,0, 0,1,0,0, 0,0,1,0, 7,8,9,1)\");" ++
            "    var none = new DOMMatrix(\"none\");" ++
            "    globalThis.__matrixReport = JSON.stringify({" ++
            "      m2d: [m.a, m.b, m.c, m.d, m.e, m.f]," ++
            "      is2D: m.is2D," ++
            "      m3d: [m3.m41, m3.m42, m3.m43]," ++
            "      noneIdentity: [none.a, none.e, none.f]," ++
            "    });" ++
            "  })();" ++
            "</script>";

        let ok1 = false;
        if (client.setContent(html)) {
            ok1 = client.evalTrue(
                "(() => {" ++
                "  const r = JSON.parse(globalThis.__matrixReport);" ++
                "  return r.m2d.length === 6" ++
                "    && r.m2d[0] === 1 && r.m2d[1] === 2 && r.m2d[2] === 3" ++
                "    && r.m2d[3] === 4 && r.m2d[4] === 5 && r.m2d[5] === 6" ++
                "    && r.is2D === true" ++
                "    && r.m3d[0] === 7 && r.m3d[1] === 8 && r.m3d[2] === 9" ++
                "    && r.noneIdentity[0] === 1 && r.noneIdentity[1] === 0 && r.noneIdentity[2] === 0;" ++
                "})()",
            );
        }
        checkCase(
            "e2e_dommatrix_transform_string",
            *passed,
            *failed,
            "dommatrix-parse-matrix",
            ok1,
        );
    }

    // Case 2: DOMMatrix throws for a string that is not a matrix
    if (shouldRunCase(case_filter, "dommatrix-throws-invalid")) {
        const invalid =
            "<script>" ++
            "  (function () {" ++
            "    var out = {};" ++
            "    for (var value of [\"translateX(10px)\", \"foobar\"]) {" ++
            "      try {" ++
            "        new DOMMatrix(value);" ++
            "        out[value] = \"ok\";" ++
            "      } catch (e) {" ++
            "        out[value] = e.name;" ++
            "      }" ++
            "    }" ++
            "    globalThis.__matrixInvalid = JSON.stringify(out);" ++
            "  })();" ++
            "</script>";

        let ok2 = false;
        if (client.setContent(invalid)) {
            ok2 = client.evalTrue(
                "(() => {" ++
                "  const r = JSON.parse(globalThis.__matrixInvalid);" ++
                "  return r['translateX(10px)'] === 'SyntaxError' && r['foobar'] === 'SyntaxError';" ++
                "})()",
            );
        }
        checkCase(
            "e2e_dommatrix_transform_string",
            *passed,
            *failed,
            "dommatrix-throws-invalid",
            ok2,
        );
    }

    std.debug.print(
        "[e2e_dommatrix_transform_string] SUMMARY: {d}/{d} passed\n",
        .{ passed, passed + failed },
    );
    return failed == 0;
}
