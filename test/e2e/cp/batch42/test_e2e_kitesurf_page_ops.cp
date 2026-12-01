import {
    CdpClient,
    appendJsonEscaped,
    checkCase,
    extractJsonI64,
    extractJsonString,
    shouldRunCase,
} from "./batch42_helpers";

fn sendSetControlValue(
    client: *CdpClient,
    alloc: std.mem.Allocator,
    node_id: i64,
    value_json: []const u8,
): ([]u8)? {
    let buf: std.ArrayList(u8) = .empty;
    defer buf.deinit(alloc);
    buf.appendSlice(alloc, "{\"targetId\":\"") catch return null;
    appendJsonEscaped(alloc, *buf, client.targetId()) catch return null;
    let nb: [32]u8 = undefined;
    const ns = std.fmt.bufPrint(&nb, "\",\"nodeId\":{d},\"value\":", .{node_id}) catch return null;
    buf.appendSlice(alloc, ns) catch return null;
    buf.appendSlice(alloc, value_json) catch return null;
    buf.appendSlice(alloc, "}") catch return null;
    return client.send("Kitesurf.setControlValue", buf.items) catch return null;
}

fn nodeIdsContains(json: []const u8, target_id: i64): bool {
    const key = "\"nodeIds\":[";
    const pos = std.mem.indexOf(u8, json, key) orelse return false;
    const rest = json[pos + key.len ..];
    const end_pos = std.mem.indexOfScalar(u8, rest, ']') orelse return false;
    const list_str = rest[0..end_pos];
    let it = std.mem.splitScalar(u8, list_str, ',');
    while (tok := it.next()) {
        const trimmed = std.mem.trim(u8, tok, " \t");
        if (trimmed.len == 0) continue;
        const val = std.fmt.parseInt(i64, trimmed, 10) catch continue;
        if (val == target_id) return true;
    }
    return false;
}

pub fn runSuite(port: u16, user_data_dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc = gpa.allocator();

    let client = CdpClient.launch(alloc, port, user_data_dir) catch return false;
    defer {
        client.close();
        client.deinit();
    }

    let passed: u32 = 0;
    let failed: u32 = 0;

    if (shouldRunCase(case_filter, "getPageState_reports_url_title_seq")) {
        let ok = client.setContentDataUrl("<title>State</title><p id=p>a</p>");
        let tid_param_buf: [256]u8 = undefined;
        const tid_param = std.fmt.bufPrint(
            &tid_param_buf,
            "{{\"targetId\":\"{s}\"}}",
            .{client.targetId()},
        ) catch "";
        if (ok && tid_param.len > 0) {
            if (before := client.send("Kitesurf.getPageState", tid_param) catch null) {
                defer alloc.free(before);
                let title_ok = false;
                if (t := extractJsonString(before, "title")) {
                    title_ok = std.mem.eql(u8, t, "State");
                }
                let href_ok = false;
                if (h := extractJsonString(before, "href")) {
                    href_ok = std.mem.startsWith(u8, h, "data:text/html");
                }
                let sy_ok = false;
                if (sy := extractJsonI64(before, "scrollY")) {
                    sy_ok = sy == 0;
                }
                const bseq = extractJsonI64(before, "seq");
                ok = std.mem.indexOf(u8, before, "\"error\"") == null &&
                    title_ok && href_ok && sy_ok && bseq != null;
                if (ok) {
                    const ev = client.evaluate("document.getElementById('p')?.append('b')") catch null;
                    if (ev_res := ev) {
                        alloc.free(ev_res);
                    } else {
                        ok = false;
                    }
                }
                if (ok) {
                    if (after := client.send("Kitesurf.getPageState", tid_param) catch null) {
                        defer alloc.free(after);
                        const aseq = extractJsonI64(after, "seq");
                        if (bs := bseq) {
                            if (as_val := aseq) {
                                ok = as_val > bs;
                            } else {
                                ok = false;
                            }
                        } else {
                            ok = false;
                        }
                    } else {
                        ok = false;
                    }
                }
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }
        checkCase("kitesurf_page_ops", *passed, *failed, "getPageState_reports_url_title_seq", ok);
    }

    if (shouldRunCase(case_filter, "setControlValue_writes_and_refuses")) {
        let ok = client.setContent(
            "<input id=t><input id=ro readonly value=keep><input id=off disabled>" ++
            "<select id=s><option value=a>A<option value=b>B<option value=c disabled>C</select>" ++
            "<script>" ++
            "  window.events = [];" ++
            "  for (const id of ['t', 's']) {" ++
            "    const el = document.getElementById(id);" ++
            "    el.addEventListener('input', (e) => events.push(id + ':input:' + e.isTrusted));" ++
            "    el.addEventListener('change', (e) => events.push(id + ':change:' + e.isTrusted));" ++
            "  }" ++
            "</script>",
        );
        if (ok) {
            if (nid := client.querySelectorNodeId("#t")) {
                if (r := sendSetControlValue(*client, alloc, nid, "\"hello\"")) {
                    defer alloc.free(r);
                    ok = std.mem.indexOf(u8, r, "\"changed\":true") != null &&
                        std.mem.indexOf(u8, r, "\"value\":\"hello\"") != null;
                } else ok = false;
            } else ok = false;
        }
        if (ok) {
            if (nid := client.querySelectorNodeId("#s")) {
                if (r := sendSetControlValue(*client, alloc, nid, "\"b\"")) {
                    defer alloc.free(r);
                    ok = std.mem.indexOf(u8, r, "\"changed\":true") != null &&
                        std.mem.indexOf(u8, r, "\"value\":\"b\"") != null;
                } else ok = false;
            } else ok = false;
        }
        if (ok) {
            ok = client.evalTrue(
                "JSON.stringify(window.events) === JSON.stringify(['t:input:true','t:change:true','s:input:true','s:change:true'])",
            );
        }
        if (ok) {
            if (nid := client.querySelectorNodeId("#ro")) {
                if (r := sendSetControlValue(*client, alloc, nid, "\"x\"")) {
                    defer alloc.free(r);
                    ok = std.mem.indexOf(u8, r, "\"changed\":false") != null &&
                        std.mem.indexOf(u8, r, "control is read-only") != null;
                } else ok = false;
            } else ok = false;
        }
        if (ok) {
            if (nid := client.querySelectorNodeId("#off")) {
                if (r := sendSetControlValue(*client, alloc, nid, "\"x\"")) {
                    defer alloc.free(r);
                    ok = std.mem.indexOf(u8, r, "\"changed\":false") != null &&
                        std.mem.indexOf(u8, r, "control is disabled") != null;
                } else ok = false;
            } else ok = false;
        }
        if (ok) {
            if (nid := client.querySelectorNodeId("#s")) {
                if (r := sendSetControlValue(*client, alloc, nid, "\"c\"")) {
                    defer alloc.free(r);
                    ok = std.mem.indexOf(u8, r, "\"changed\":false") != null &&
                        std.mem.indexOf(u8, r, "no such option") != null;
                } else ok = false;
            } else ok = false;
        }
        if (ok) {
            if (nid := client.querySelectorNodeId("p, body")) {
                if (r := sendSetControlValue(*client, alloc, nid, "\"x\"")) {
                    defer alloc.free(r);
                    ok = std.mem.indexOf(u8, r, "\"changed\":false") != null;
                } else ok = false;
            } else ok = false;
        }
        if (ok) {
            if (r := sendSetControlValue(*client, alloc, -1, "\"x\"")) {
                defer alloc.free(r);
                ok = std.mem.indexOf(u8, r, "\"changed\":false") != null &&
                    std.mem.indexOf(u8, r, "bad nodeId") != null;
            } else ok = false;
        }
        checkCase("kitesurf_page_ops", *passed, *failed, "setControlValue_writes_and_refuses", ok);
    }

    if (shouldRunCase(case_filter, "getPaintDamageSince_reports_repainted_nodes")) {
        let ok = client.setContent(
            "<style>.on { background: rgb(200, 0, 0) }</style>" ++
            "<div id=box style=\"width:40px;height:40px\">x</div><div id=still>y</div>",
        );
        let tid_param_buf: [256]u8 = undefined;
        const tid_param = std.fmt.bufPrint(
            &tid_param_buf,
            "{{\"targetId\":\"{s}\"}}",
            .{client.targetId()},
        ) catch "";
        if (ok && tid_param.len > 0) {
            if (s1 := client.captureScreenshotPng(alloc)) {
                alloc.free(s1);
            } else ok = false;

            if (ok) {
                if (mr := client.send("Kitesurf.markPaintDamage", tid_param) catch null) {
                    defer alloc.free(mr);
                    ok = std.mem.indexOf(u8, mr, "\"error\"") == null;
                } else ok = false;
            }
            if (ok) {
                if (ev := client.evaluate("document.getElementById('box')?.classList.add('on')") catch null) {
                    alloc.free(ev);
                } else ok = false;
            }
            if (ok) {
                if (s2 := client.captureScreenshotPng(alloc)) {
                    alloc.free(s2);
                } else ok = false;
            }

            const box_id = if (ok) client.querySelectorNodeId("#box") else null;
            const still_id = if (ok) client.querySelectorNodeId("#still") else null;
            if (box_id == null || still_id == null) ok = false;

            if (ok) {
                if (dmg := client.send("Kitesurf.getPaintDamageSince", tid_param) catch null) {
                    defer alloc.free(dmg);
                    ok = std.mem.indexOf(u8, dmg, "\"error\"") == null &&
                        nodeIdsContains(dmg, box_id.?) &&
                        !nodeIdsContains(dmg, still_id.?);
                } else ok = false;
            }

            if (ok) {
                if (mr2 := client.send("Kitesurf.markPaintDamage", tid_param) catch null) {
                    alloc.free(mr2);
                } else ok = false;
            }
            if (ok) {
                if (ev2 := client.evaluate("document.getElementById('box')?.classList.remove('on')") catch null) {
                    alloc.free(ev2);
                } else ok = false;
            }
            if (ok) {
                if (s3 := client.captureScreenshotPng(alloc)) {
                    alloc.free(s3);
                } else ok = false;
            }
            if (ok) {
                let ex_buf: [320]u8 = undefined;
                const ex_param = std.fmt.bufPrint(
                    &ex_buf,
                    "{{\"targetId\":\"{s}\",\"excludeNodeId\":{d}}}",
                    .{ client.targetId(), box_id.? },
                ) catch "";
                if (ex_param.len > 0) {
                    if (ex_res := client.send("Kitesurf.getPaintDamageSince", ex_param) catch null) {
                        defer alloc.free(ex_res);
                        ok = std.mem.indexOf(u8, ex_res, "\"error\"") == null &&
                            !nodeIdsContains(ex_res, box_id.?);
                    } else ok = false;
                } else ok = false;
            }
        } else {
            ok = false;
        }
        checkCase("kitesurf_page_ops", *passed, *failed, "getPaintDamageSince_reports_repainted_nodes", ok);
    }

    std.debug.print(
        "[kitesurf_page_ops] summary: passed={d}, failed={d}\n",
        .{ passed, failed },
    );
    return failed == 0;
}
