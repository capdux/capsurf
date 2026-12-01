import {
    CdpClient,
    checkCase,
    shouldRunCase,
    decodePng,
    extractJsonString,
    appendJsonEscaped,
} from "./batch30_helpers";

const RED_40x20 =
    "iVBORw0KGgoAAAANSUhEUgAAACgAAAAUCAIAAABwJOjsAAAAI0lEQVR42u3NsQ0AAAjAoP7/tJ7hIAk7TZ1ILBaLxWKx+E+8ffodDqIehz0AAAAASUVORK5CYII=";
const BLUE_800x200 =
    "iVBORw0KGgoAAAANSUhEUgAAAyAAAADICAIAAACf7RJNAAAC/0lEQVR42u3WMQ0AAAjAsPk3DSb4aFIFu1YNAACnJAAAMFgAAAYLAMBgAQBgsAAADBYAgMECAMBgAQAYLAAAgwUAgMECADBYAAAGCwDAYAEAYLAAAAwWAIDBAgDAYAEAGCwAAIMFAIDBAgAwWAAABgsAwGABAGCwAAAMFgCAwQIAwGABABgsAACDBQCAwQIAMFgAAAYLAACDBQBgsAAADBYAAAYLAMBgAQAYLAAAgwUAgMECADBYAAAGCwAAgwUAYLAAAAwWAAAGCwDAYAEAGCwAACQAADBYAAAGCwDAYAEAYLAAAAwWAIDBAgDAYAEAGCwAAIMFAIDBAgAwWAAABgsAwGABAGCwAAAMFgCAwQIAwGABABgsAACDBQCAwQIAMFgAAAYLAACDBQBgsAAADBYAgMECAMBgAQAYLAAAgwUAgMECADBYAAAGCwAAgwUAYLAAAAwWAAAGCwDAYAEAGCwAAIMFAIDBAgAwWAAABgsAAIMFAGCwAAAMFgAABgsAwGABABgsAAAMFgCAwQIAMFgAAAYLAACDBQBgsAAADBYAAAYLAMBgAQAYLAAADBYAgMECADBYAAAGCwAAgwUAYLAAAAwWAAAGCwDAYAEAGCwAAAwWAIDBAgAwWAAAGCwAAIMFAGCwAAAMFgAABgsAwGABABgsAAAMFgCAwQIAMFgAABgsAACDBQBgsAAAMFgAAAYLAMBgAQAYLAAADBYAgMECADBYAAAYLAAAgwUAYLAAADBYAAAGCwDAYAEAYLAAAAwWAIDBAgAwWAAAGCwAAIMFAGCwAAAwWAAABgsAwGABAGCwAAAMFgCAwQIAMFgAABgsAACDBQBgsAAAMFgAAAYLAMBgAQBgsAAADBYAgMECAMBgAQAYLAAAgwUAYLAAADBYAAAGCwDAYAEAYLAAAAwWAIDBAgDAYAEAGCwAAIMFAIDBAgAwWAAABgsAwGABAGCwAAAMFgCAwQIAwGABABgsAACDBQCAwQIAMFgAAAYLAACDBQBgsAAADBYAwDMLO9Wzc2k+TA8AAAAASUVORK5CYII=";

fn setViewport(client: *CdpClient, width: u32, height: u32): bool {
    let buf: [128]u8 = undefined;
    const params = std.fmt.bufPrint(
        &buf,
        "{{\"width\":{d},\"height\":{d},\"deviceScaleFactor\":1,\"mobile\":false}}",
        .{ width, height },
    ) catch return false;
    const res = client.send("Emulation.setDeviceMetricsOverride", params) catch return false;
    defer client.alloc.free(res);
    return std.mem.indexOf(u8, res, "\"error\"") == null;
}

fn findDocRequestId(events: []const u8): ([]const u8)? {
    let it = std.mem.splitScalar(u8, events, '\n');
    while (line := it.next()) {
        if (std.mem.indexOf(u8, line, "Network.responseReceived") != null &&
            std.mem.indexOf(u8, line, "\"type\":\"Document\"") != null)
        {
            if (rid := extractJsonString(line, "requestId")) {
                return rid;
            }
        }
    }
    return null;
}

fn countLoadingFailedAborted(events: []const u8): usize {
    let count: usize = 0;
    let it = std.mem.splitScalar(u8, events, '\n');
    while (line := it.next()) {
        if (std.mem.indexOf(u8, line, "Network.loadingFailed") != null &&
            std.mem.indexOf(u8, line, "net::ERR_ABORTED") != null)
        {
            count += 1;
        }
    }
    return count;
}

fn checkRgb(png_rgba: []const u8, width: u32, x: u32, y: u32, r: u8, g: u8, b: u8): bool {
    const i: usize = (@as(usize, y) * @as(usize, width) + @as(usize, x)) * 4;
    if (i + 2 >= png_rgba.len) return false;
    return png_rgba[i] == r && png_rgba[i + 1] == g && png_rgba[i + 2] == b;
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_document_types] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "an image navigates to a centred image document")) {
        let ok = setViewport(*client, 400, 300);
        if (ok) {
            const en = client.send("Network.enable", "{}") catch null;
            if (r := en) {
                alloc.free(r);
            } else {
                ok = false;
            }
        }

        let events: std.ArrayList(u8) = .empty;
        defer events.deinit(alloc);

        if (ok) {
            let nav_buf: std.ArrayList(u8) = .empty;
            defer nav_buf.deinit(alloc);
            nav_buf.appendSlice(alloc, "{\"url\":\"data:image/png;base64,") catch {
                ok = false;
            };
            nav_buf.appendSlice(alloc, RED_40x20) catch {
                ok = false;
            };
            nav_buf.appendSlice(alloc, "\"}") catch {
                ok = false;
            };
            if (ok) {
                const nav_res = client.sendCollectEvents("Page.navigate", nav_buf.items, *events) catch null;
                if (nr := nav_res) {
                    ok = std.mem.indexOf(u8, nr, "\"error\"") == null &&
                        std.mem.indexOf(u8, nr, "\"errorText\"") == null;
                    alloc.free(nr);
                } else {
                    ok = false;
                }
            }
        }

        if (ok) {
            ok = client.evalTrue(
                "document.title === '40\\u00d720' && (() => {" ++
                "  const el = document.querySelector('img');" ++
                "  if (!el) return false;" ++
                "  const r = el.getBoundingClientRect();" ++
                "  return el.naturalWidth === 40 && el.naturalHeight === 20" ++
                "    && r.x === 180 && r.y === 140 && r.width === 40 && r.height === 20;" ++
                "})()",
            );
        }

        if (ok) {
            if (rid := findDocRequestId(events.items)) {
                let req_buf: [256]u8 = undefined;
                const req_params = std.fmt.bufPrint(&req_buf, "{{\"requestId\":\"{s}\"}}", .{rid}) catch "";
                const body_res = client.send("Network.getResponseBody", req_params) catch null;
                if (br := body_res) {
                    ok = std.mem.indexOf(u8, br, RED_40x20) != null &&
                        std.mem.indexOf(u8, br, "\"base64Encoded\":true") != null;
                    alloc.free(br);
                } else {
                    ok = false;
                }
            } else {
                ok = false;
            }
        }

        if (ok) {
            if (png_bytes := client.captureScreenshotPng(alloc)) {
                defer alloc.free(png_bytes);
                if (decoded := decodePng(alloc, png_bytes)) {
                    defer alloc.free(decoded.rgba);
                    ok = checkRgb(decoded.rgba, decoded.width, 200, 150, 255, 0, 0) &&
                        checkRgb(decoded.rgba, decoded.width, 5, 5, 14, 14, 14);
                } else {
                    ok = false;
                }
            } else {
                ok = false;
            }
        }

        checkCase(
            "e2e_document_types",
            *passed,
            *failed,
            "an image navigates to a centred image document",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "an image larger than the viewport shrinks to fit")) {
        let ok = setViewport(*client, 400, 300);
        if (ok) {
            let url_buf: std.ArrayList(u8) = .empty;
            defer url_buf.deinit(alloc);
            url_buf.appendSlice(alloc, "data:image/png;base64,") catch {
                ok = false;
            };
            url_buf.appendSlice(alloc, BLUE_800x200) catch {
                ok = false;
            };
            if (ok) {
                ok = client.navigate(url_buf.items);
            }
        }
        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  const r = document.querySelector('img')?.getBoundingClientRect();" ++
                "  if (!r) return false;" ++
                "  return r.x === 0 && r.y === 100 && r.width === 400 && r.height === 100;" ++
                "})()",
            );
        }
        checkCase(
            "e2e_document_types",
            *passed,
            *failed,
            "an image larger than the viewport shrinks to fit",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "text, XML and JSON still render")) {
        const ok1 = client.navigate("data:text/plain,hello%20<b>") &&
            client.evalTrue("document.querySelector('pre')?.textContent === 'hello <b>'");
        const ok2 = client.navigate("data:application/rss+xml,%3Crss%2F%3E") &&
            client.evalTrue("document.querySelector('pre')?.textContent === '<rss/>'");
        const ok3 = client.navigate("data:application/json,%7B%22a%22%3A1%7D") &&
            client.evalTrue("document.getElementById('json-raw')?.textContent === '{\"a\":1}'");
        checkCase(
            "e2e_document_types",
            *passed,
            *failed,
            "text, XML and JSON still render",
            ok1 && ok2 && ok3,
        );
    }

    if (shouldRunCase(case_filter, "unsupported types and attachments abort the navigation")) {
        let ok = true;
        const en = client.send("Network.enable", "{}") catch null;
        if (r := en) {
            alloc.free(r);
        } else {
            ok = false;
        }

        const urls: [4][]const u8 = [
            "data:application/pdf;base64,JVBERi0xLjQ=",
            "data:application/octet-stream;base64,AAECAw==",
            "data:image/avif;base64,AAAAHGZ0eXBhdmlm",
            "https://ks.invalid/__fixtures/attachment.html",
        ];

        let events: std.ArrayList(u8) = .empty;
        defer events.deinit(alloc);

        if (ok) {
            for (u of urls) {
                let pbuf: std.ArrayList(u8) = .empty;
                defer pbuf.deinit(alloc);
                pbuf.appendSlice(alloc, "{\"url\":\"") catch {
                    ok = false;
                    break;
                };
                appendJsonEscaped(alloc, *pbuf, u) catch {
                    ok = false;
                    break;
                };
                pbuf.appendSlice(alloc, "\"}") catch {
                    ok = false;
                    break;
                };
                const res = client.sendCollectEvents("Page.navigate", pbuf.items, *events) catch {
                    ok = false;
                    break;
                };
                defer alloc.free(res);
                if (err_txt := extractJsonString(res, "errorText")) {
                    if (!std.mem.eql(u8, err_txt, "net::ERR_ABORTED")) {
                        ok = false;
                    }
                } else {
                    ok = false;
                }
            }
        }

        if (ok) {
            ok = countLoadingFailedAborted(events.items) == 4;
        }

        checkCase(
            "e2e_document_types",
            *passed,
            *failed,
            "unsupported types and attachments abort the navigation",
            ok,
        );
    }

    std.debug.print("[e2e_document_types] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
