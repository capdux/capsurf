import { CdpClient, checkCase, shouldRunCase } from "./batch8_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_blob_mime_type] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    // Case 1: Blob and File types use File API normalization
    if (shouldRunCase(case_filter, "blob-and-file-types-use-file-api-normalization")) {
        let ok1 = false;
        if (client.setContent("<p>Blob type normalization</p>")) {
            ok1 = client.evalTrue(
                "(() => {" ++
                "  const inputs = [" ++
                "    'TEXT/HTML;CHARSET=GBK'," ++
                "    'text/html;charset=gbk;charset=windows-1255'," ++
                "    'text/html;charset=gbk('," ++
                "    'text/html;charset=\\u000bgbk'," ++
                "    'a'," ++
                "    ' image/gif '," ++
                "    'text/\\u00e5'" ++
                "  ];" ++
                "  const expected = [" ++
                "    'text/html;charset=gbk'," ++
                "    'text/html;charset=gbk;charset=windows-1255'," ++
                "    'text/html;charset=gbk('," ++
                "    ''," ++
                "    'a'," ++
                "    ' image/gif '," ++
                "    ''" ++
                "  ];" ++
                "  for (let i = 0; i < inputs.length; i++) {" ++
                "    if (new Blob([], { type: inputs[i] }).type !== expected[i]) return false;" ++
                "    if (new File([], 'mime-test', { type: inputs[i] }).type !== expected[i]) return false;" ++
                "  }" ++
                "  if (new Blob([], Object.freeze({ type: ' TEXT/HTML ' })).type !== ' text/html ') return false;" ++
                "  if (new File([], 'mime-test', Object.freeze({ type: ' TEXT/HTML ' })).type !== ' text/html ') return false;" ++
                "  const errName = (fn) => { try { fn(); return null; } catch (e) { return e.name; } };" ++
                "  return errName(() => Reflect.construct(Blob, [[], 1])) === 'TypeError'" ++
                "    && errName(() => Reflect.construct(File, [[], 'mime-test', 1])) === 'TypeError';" ++
                "})()",
            );
        }
        checkCase(
            "e2e_blob_mime_type",
            *passed,
            *failed,
            "blob-and-file-types-use-file-api-normalization",
            ok1,
        );
    }

    // Case 2: Request and Response blobs retain MIME serialization
    if (shouldRunCase(case_filter, "request-and-response-blobs-retain-mime-serialization")) {
        let ok2 = false;
        if (client.setContent("<p>Response body MIME type</p>")) {
            ok2 = client.evalTrue(
                "(async () => {" ++
                "  const headers = { 'content-type': 'TEXT/HTML;CHARSET=GBK' };" ++
                "  const request = new Request('https://example.test/', {" ++
                "    method: 'POST'," ++
                "    headers," ++
                "    body: 'request body'" ++
                "  });" ++
                "  const response = new Response('response body', { headers });" ++
                "  const shadowedResponse = new Response('shadowed body', { headers });" ++
                "  Object.defineProperty(shadowedResponse, 'headers', {" ++
                "    get() { throw new Error('instance headers getter was called'); }" ++
                "  });" ++
                "  const [requestBlob, responseBlob, shadowedBlob] = await Promise.all([" ++
                "    request.blob()," ++
                "    response.blob()," ++
                "    shadowedResponse.blob()" ++
                "  ]);" ++
                "  return requestBlob.type === 'text/html;charset=GBK'" ++
                "    && responseBlob.type === 'text/html;charset=GBK'" ++
                "    && shadowedBlob.type === 'text/html;charset=GBK';" ++
                "})()",
            );
        }
        checkCase(
            "e2e_blob_mime_type",
            *passed,
            *failed,
            "request-and-response-blobs-retain-mime-serialization",
            ok2,
        );
    }

    std.debug.print(
        "[e2e_blob_mime_type] SUMMARY: {d}/{d} passed\n",
        .{ passed, passed + failed },
    );
    return failed == 0;
}
