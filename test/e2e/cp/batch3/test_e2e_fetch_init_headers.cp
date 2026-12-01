import { CdpClient, checkCase, shouldRunCase } from "./batch3_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_fetch_init_headers] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    // Case 1: Request and Response accept frozen init dictionaries
    if (shouldRunCase(case_filter, "frozen-init-dictionaries")) {
        let ok1 = false;
        if (client.setContent("<p>Frozen fetch options</p>")) {
            ok1 = client.evalTrue(
                "(() => {" ++
                "  const capture = (construct) => {" ++
                "    try { return { value: construct(), error: null }; }" ++
                "    catch (error) { return { value: null, error: error.name }; }" ++
                "  };" ++
                "  const request = capture(() => {" ++
                "    const init = Object.freeze({ headers: Object.freeze({ 'x-test': 'request' }) });" ++
                "    return new Request('https://example.test/', init).headers.get('x-test');" ++
                "  });" ++
                "  const response = capture(() => {" ++
                "    const init = Object.freeze({ headers: Object.freeze({ 'x-test': 'response' }) });" ++
                "    return new Response('body', init).headers.get('x-test');" ++
                "  });" ++
                "  return request.value === 'request' && request.error === null" ++
                "    && response.value === 'response' && response.error === null;" ++
                "})()",
            );
        }
        checkCase("e2e_fetch_init_headers", *passed, *failed, "frozen-init-dictionaries", ok1);
    }

    // Case 2: Request header sequences follow single-read Web IDL iteration
    if (shouldRunCase(case_filter, "single-read-webidl-iteration")) {
        let ok2 = false;
        if (client.setContent("<p>Header sequence conversion</p>")) {
            ok2 = client.evalTrue(
                "(() => {" ++
                "  const capture = (construct) => {" ++
                "    try { return { value: construct(), error: null }; }" ++
                "    catch (error) { return { value: null, error: error.name }; }" ++
                "  };" ++
                "  let nextGetterReads = 0;" ++
                "  let step = 0;" ++
                "  const iterator = Object.defineProperty({}, 'next', {" ++
                "    get() {" ++
                "      nextGetterReads++;" ++
                "      if (nextGetterReads > 1) throw new Error('next getter read twice');" ++
                "      return () => (step++ === 0 ? { done: false, value: ['x-test', 'yes'] } : { done: true });" ++
                "    }" ++
                "  });" ++
                "  const headers = { [Symbol.iterator]() { return iterator; } };" ++
                "  const iteratorRequest = capture(() => new Request('https://example.test/', { headers }).headers.get('x-test'));" ++
                "  const arrayLikePairRequest = capture(() => new Request('https://example.test/', { headers: [{ 0: 'x-test', 1: 'yes', length: 2 }] }).headers.get('x-test'));" ++
                "  const primitivePairRequest = capture(() => new Request('https://example.test/', { headers: ['xy'] }).headers.get('x-test'));" ++
                "  const primitiveHeaderRequests = [1, true, ''].map((h) => capture(() => new Request('https://example.test/', { headers: h }).headers.get('x-test')));" ++
                "  return iteratorRequest.value === 'yes' && iteratorRequest.error === null" ++
                "    && nextGetterReads === 1" ++
                "    && arrayLikePairRequest.value === null && arrayLikePairRequest.error === 'TypeError'" ++
                "    && primitivePairRequest.value === null && primitivePairRequest.error === 'TypeError'" ++
                "    && primitiveHeaderRequests.length === 3" ++
                "    && primitiveHeaderRequests.every(x => x.value === null && x.error === 'TypeError');" ++
                "})()",
            );
        }
        checkCase("e2e_fetch_init_headers", *passed, *failed, "single-read-webidl-iteration", ok2);
    }

    std.debug.print("[e2e_fetch_init_headers] SUMMARY: {d}/{d} passed\n", .{ passed, passed + failed });
    return failed == 0;
}
