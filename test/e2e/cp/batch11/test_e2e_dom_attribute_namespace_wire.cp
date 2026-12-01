import { CdpClient, extractJsonString, checkCase, shouldRunCase } from "./batch11_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_dom_attribute_namespace_wire] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    // Case 1: DOM.describeNode exposes qualified attributes without internal namespace metadata
    if (shouldRunCase(case_filter, "describeNode-exposes-qualified-attributes")) {
        const set_ok = client.setContent(
            "<svg xmlns=\"http://www.w3.org/2000/svg\" xmlns:xlink=\"http://www.w3.org/1999/xlink\">" ++
            "<path xlink:href=\"#source\"></path></svg>",
        );
        let ok1 = false;
        if (set_ok) {
            if (doc_res := client.send("DOM.getDocument", "{\"depth\":-1}") catch null) {
                defer alloc.free(doc_res);
                // Extract root nodeId from {"result":{"root":{"nodeId":N,...}}}
                let root_id: i64 = 0;
                if (root_pos := std.mem.indexOf(u8, doc_res, "\"nodeId\":")) {
                    const after = doc_res[root_pos + "\"nodeId\":".len..];
                    let end_i: usize = 0;
                    while (end_i < after.len && after[end_i] >= '0' && after[end_i] <= '9') : (end_i += 1) {}
                    if (end_i > 0) {
                        root_id = std.fmt.parseInt(i64, after[0..end_i], 10) catch 0;
                    }
                }
                if (root_id > 0) {
                    let q_buf: [128]u8 = undefined;
                    if (q_params := std.fmt.bufPrint(&q_buf, "{{\"nodeId\":{d},\"selector\":\"path\"}}", .{root_id}) catch null) {
                        if (q_res := client.send("DOM.querySelector", q_params) catch null) {
                            defer alloc.free(q_res);
                            let path_id: i64 = 0;
                            if (p_pos := std.mem.indexOf(u8, q_res, "\"nodeId\":")) {
                                const after = q_res[p_pos + "\"nodeId\":".len..];
                                let end_i: usize = 0;
                                while (end_i < after.len && after[end_i] >= '0' && after[end_i] <= '9') : (end_i += 1) {}
                                if (end_i > 0) {
                                    path_id = std.fmt.parseInt(i64, after[0..end_i], 10) catch 0;
                                }
                            }
                            if (path_id > 0) {
                                let d_buf: [128]u8 = undefined;
                                if (d_params := std.fmt.bufPrint(&d_buf, "{{\"nodeId\":{d}}}", .{path_id}) catch null) {
                                    if (d_res := client.send("DOM.describeNode", d_params) catch null) {
                                        defer alloc.free(d_res);
                                        ok1 = std.mem.indexOf(u8, d_res, "\"xlink:href\"") != null
                                            && std.mem.indexOf(u8, d_res, "attributeNamespaces") == null;
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
        checkCase(
            "e2e_dom_attribute_namespace_wire",
            *passed,
            *failed,
            "describeNode-exposes-qualified-attributes",
            ok1,
        );
    }

    // Case 2: DOM.getDocument omits internal namespace metadata in shadow roots
    if (shouldRunCase(case_filter, "getDocument-omits-namespace-in-shadow-roots")) {
        const set_ok = client.setContent("<div id=host></div>");
        const eval_ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const host = document.querySelector('#host');" ++
            "  if (!(host instanceof HTMLElement)) return false;" ++
            "  host.attachShadow({ mode: 'open' }).innerHTML =" ++
            "    '<svg xmlns=\"http://www.w3.org/2000/svg\" xmlns:xlink=\"http://www.w3.org/1999/xlink\">' +" ++
            "    '<path xlink:href=\"#source\"></path></svg>';" ++
            "  return true;" ++
            "})()",
        );
        let ok2 = false;
        if (eval_ok) {
            if (doc_res := client.send("DOM.getDocument", "{\"depth\":-1}") catch null) {
                defer alloc.free(doc_res);
                ok2 = (std.mem.indexOf(u8, doc_res, "\"path\"") != null || std.mem.indexOf(u8, doc_res, "\"PATH\"") != null)
                    && std.mem.indexOf(u8, doc_res, "\"xlink:href\"") != null
                    && std.mem.indexOf(u8, doc_res, "attributeNamespaces") == null;
            }
        }
        checkCase(
            "e2e_dom_attribute_namespace_wire",
            *passed,
            *failed,
            "getDocument-omits-namespace-in-shadow-roots",
            ok2,
        );
    }

    // Case 3: DOM.childNodeInserted omits internal attribute namespace metadata
    if (shouldRunCase(case_filter, "childNodeInserted-omits-namespace-metadata")) {
        const set_ok = client.setContent("<body></body>");
        let ok3 = false;
        if (set_ok) {
            if (en_res := client.send("DOM.enable", "{}") catch null) {
                alloc.free(en_res);
                if (ev := client.evalAndCaptureEvent(
                    "(() => {" ++
                    "  const host = document.createElement('div');" ++
                    "  host.innerHTML =" ++
                    "    '<svg xmlns=\"http://www.w3.org/2000/svg\" xmlns:xlink=\"http://www.w3.org/1999/xlink\">' +" ++
                    "    '<path xlink:href=\"#source\"></path></svg>';" ++
                    "  document.body.appendChild(host);" ++
                    "  return true;" ++
                    "})()",
                    "DOM.childNodeInserted",
                    "\"path\"",
                ) catch null) {
                    defer alloc.free(ev);
                    ok3 = std.mem.indexOf(u8, ev, "\"xlink:href\"") != null
                        && std.mem.indexOf(u8, ev, "attributeNamespaces") == null;
                }
            }
        }
        checkCase(
            "e2e_dom_attribute_namespace_wire",
            *passed,
            *failed,
            "childNodeInserted-omits-namespace-metadata",
            ok3,
        );
    }

    // Case 4: the first setAttributeNS write retains its namespace
    if (shouldRunCase(case_filter, "first-setAttributeNS-retains-namespace")) {
        const set_ok = client.setContent("<p>Namespace mutation</p>");
        const ok4 = set_ok && client.evalTrue(
            "(() => {" ++
            "  const element = document.createElement('div');" ++
            "  element.setAttributeNS('urn:test', 'p:name', 'yes');" ++
            "  const attribute = element.getAttributeNode('p:name');" ++
            "  return element.getAttributeNS('urn:test', 'name') === 'yes'" ++
            "    && (attribute ? attribute.namespaceURI : null) === 'urn:test'" ++
            "    && (attribute ? attribute.localName : null) === 'name';" ++
            "})()",
        );
        checkCase(
            "e2e_dom_attribute_namespace_wire",
            *passed,
            *failed,
            "first-setAttributeNS-retains-namespace",
            ok4,
        );
    }

    std.debug.print(
        "[e2e_dom_attribute_namespace_wire] SUMMARY: {d}/{d} passed\n",
        .{ passed, passed + failed },
    );
    return failed == 0;
}
