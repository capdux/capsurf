import {
    CdpClient,
    checkCase,
    shouldRunCase,
    appendJsonEscaped,
    extractJsonString,
} from "./batch52_helpers";

fn evalCheckMetrics(client: *CdpClient, metrics_json: []const u8, js_fn: []const u8): bool {
    let expr: std.ArrayList(u8) = .empty;
    defer expr.deinit(client.alloc);
    expr.appendSlice(client.alloc, "(") catch return false;
    expr.appendSlice(client.alloc, js_fn) catch return false;
    expr.appendSlice(client.alloc, ")(JSON.parse(\"") catch return false;
    appendJsonEscaped(client.alloc, *expr, metrics_json) catch return false;
    expr.appendSlice(client.alloc, "\"))") catch return false;
    return client.evalTrue(expr.items);
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_page_get_layout_metrics] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "returns every field with the viewport size and scale 1")) {
        let ok = false;
        if (client.setViewport(600, 300) && client.setContent("<p>hello</p>")) {
            const m_res = client.send("Page.getLayoutMetrics", "") catch "";
            defer if (m_res.len > 0) alloc.free(m_res);
            if (m_res.len > 0) {
                ok = evalCheckMetrics(
                    *client,
                    m_res,
                    "(r) => {" ++
                    "  const m = r && r.result;" ++
                    "  if (!m) return false;" ++
                    "  const keys = ['layoutViewport','visualViewport','contentSize','cssLayoutViewport','cssVisualViewport','cssContentSize'];" ++
                    "  for (const k of keys) { if (!m[k] || typeof m[k] !== 'object') return false; }" ++
                    "  const nums = (v) => (v === null || typeof v !== 'object') ? [v] : Object.values(v).flatMap(nums);" ++
                    "  for (const n of nums(m)) { if (!Number.isFinite(n)) return false; }" ++
                    "  if (m.visualViewport.scale !== 1 || m.cssVisualViewport.scale !== 1) return false;" ++
                    "  const cv = m.cssVisualViewport;" ++
                    "  if (cv.offsetX !== 0 || cv.offsetY !== 0 || cv.pageX !== 0 || cv.pageY !== 0 || cv.clientWidth !== 600 || cv.clientHeight !== 300) return false;" ++
                    "  if (JSON.stringify(m.cssLayoutViewport) !== JSON.stringify({ pageX: 0, pageY: 0, clientWidth: 600, clientHeight: 300 })) return false;" ++
                    "  if (JSON.stringify(m.cssContentSize) !== JSON.stringify({ x: 0, y: 0, width: 600, height: 300 })) return false;" ++
                    "  return true;" ++
                    "}",
                );
            }
        }
        checkCase("e2e_page_get_layout_metrics", *passed, *failed, "returns every field with the viewport size and scale 1", ok);
    }

    if (shouldRunCase(case_filter, "reports the document size of a page taller than the viewport")) {
        let ok = false;
        if (client.setViewport(600, 300) && client.setContent("<div style=\"height:3000px\">tall</div>")) {
            const m_res = client.send("Page.getLayoutMetrics", "") catch "";
            defer if (m_res.len > 0) alloc.free(m_res);
            if (m_res.len > 0) {
                ok = evalCheckMetrics(
                    *client,
                    m_res,
                    "(r) => {" ++
                    "  const m = r && r.result;" ++
                    "  if (!m || !m.cssContentSize) return false;" ++
                    "  return m.cssContentSize.height >= 3000" ++
                    "    && m.cssContentSize.width === 600" ++
                    "    && JSON.stringify(m.contentSize) === JSON.stringify(m.cssContentSize)" ++
                    "    && JSON.stringify(m.layoutViewport) === JSON.stringify(m.cssLayoutViewport)" ++
                    "    && JSON.stringify(m.visualViewport) === JSON.stringify(m.cssVisualViewport);" ++
                    "}",
                );
            }
        }
        checkCase("e2e_page_get_layout_metrics", *passed, *failed, "reports the document size of a page taller than the viewport", ok);
    }

    if (shouldRunCase(case_filter, "reports the scroll offset in both viewports")) {
        let ok = false;
        if (client.setViewport(600, 300) && client.setContent("<div style=\"width:2000px;height:3000px\">big</div>")) {
            const scrolled_ok = client.evalTrue(
                "(() => { window.scrollTo(150, 500); return window.scrollX === 150 && window.scrollY === 500; })()",
            );
            if (scrolled_ok) {
                const m_res = client.send("Page.getLayoutMetrics", "") catch "";
                defer if (m_res.len > 0) alloc.free(m_res);
                if (m_res.len > 0) {
                    ok = evalCheckMetrics(
                        *client,
                        m_res,
                        "(r) => {" ++
                        "  const m = r && r.result;" ++
                        "  if (!m || !m.cssContentSize) return false;" ++
                        "  return m.cssContentSize.width >= 2000" ++
                        "    && m.cssVisualViewport.pageX === 150 && m.cssVisualViewport.pageY === 500" ++
                        "    && m.cssLayoutViewport.pageX === 150 && m.cssLayoutViewport.pageY === 500" ++
                        "    && m.visualViewport.pageX === 150 && m.visualViewport.pageY === 500" ++
                        "    && m.layoutViewport.pageX === 150 && m.layoutViewport.pageY === 500;" ++
                        "}",
                    );
                }
            }
        }
        checkCase("e2e_page_get_layout_metrics", *passed, *failed, "reports the scroll offset in both viewports", ok);
    }

    if (shouldRunCase(case_filter, "a never-navigated page reports its viewport")) {
        let ok = false;
        const create_res = client.sendRoot("Target.createTarget", "{\"url\":\"about:blank\"}") catch "";
        defer if (create_res.len > 0) alloc.free(create_res);
        if (tid := extractJsonString(create_res, "targetId")) {
            let attach_buf: [256]u8 = undefined;
            const attach_params = std.fmt.bufPrint(
                &attach_buf,
                "{{\"targetId\":\"{s}\",\"flatten\":true}}",
                .{tid},
            ) catch "";
            const attach_res = client.sendRoot("Target.attachToTarget", attach_params) catch "";
            defer if (attach_res.len > 0) alloc.free(attach_res);
            if (sid := extractJsonString(attach_res, "sessionId")) {
                const vp_res = client.sendWithSession(
                    sid,
                    "Emulation.setDeviceMetricsOverride",
                    "{\"width\":600,\"height\":300,\"deviceScaleFactor\":1,\"mobile\":false}",
                ) catch "";
                if (vp_res.len > 0) alloc.free(vp_res);
                const m_res = client.sendWithSession(sid, "Page.getLayoutMetrics", "") catch "";
                defer if (m_res.len > 0) alloc.free(m_res);
                if (m_res.len > 0) {
                    ok = evalCheckMetrics(
                        *client,
                        m_res,
                        "(r) => {" ++
                        "  const m = r && r.result;" ++
                        "  if (!m) return false;" ++
                        "  const cvOk = JSON.stringify(m.cssVisualViewport) === JSON.stringify({" ++
                        "    offsetX: 0, offsetY: 0, pageX: 0, pageY: 0," ++
                        "    clientWidth: 600, clientHeight: 300, scale: 1, zoom: 1" ++
                        "  });" ++
                        "  const csOk = JSON.stringify(m.cssContentSize) === JSON.stringify({" ++
                        "    x: 0, y: 0, width: 600, height: 300" ++
                        "  });" ++
                        "  return cvOk && csOk;" ++
                        "}",
                    );
                }
                let close_buf: [256]u8 = undefined;
                const close_params = std.fmt.bufPrint(&close_buf, "{{\"targetId\":\"{s}\"}}", .{tid}) catch "";
                const close_res = client.sendRoot("Target.closeTarget", close_params) catch "";
                if (close_res.len > 0) alloc.free(close_res);
            }
        }
        checkCase("e2e_page_get_layout_metrics", *passed, *failed, "a never-navigated page reports its viewport", ok);
    }

    std.debug.print("[e2e_page_get_layout_metrics] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
