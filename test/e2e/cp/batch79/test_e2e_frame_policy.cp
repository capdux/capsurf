import { CdpClient, appendUrlEncoded, checkCase, shouldRunCase } from "./batch79_helpers";

const HOST: []const u8 = "https://ks.invalid/__fixtures/frame-policy-host.html";
const SAME_CHILD: []const u8 = "https://ks.invalid/__fixtures/frame-policy-child.html";
const CROSS_CHILD: []const u8 = "https://ks-other.invalid/__fixtures/frame-policy-child.html";

struct OopifRow {
    marker: []const u8,
    csp: []const u8,
    allowed: bool,
}

struct SameOriginRow {
    marker: []const u8,
    xfo: []const u8 = "",
    csp: []const u8 = "",
    csp_ro: []const u8 = "",
    allowed: bool,
}

struct RedirectRow {
    marker: []const u8,
    redirect: []const u8 = "",
    xfo: []const u8 = "",
    allowed: bool,
}

struct DynamicRow {
    marker: []const u8,
    xfo: []const u8 = "",
    allowed: bool,
}

fn appendParam(alloc: std.mem.Allocator, out: *std.ArrayList(u8), first: *bool, k: []const u8, v: []const u8)! {
    if (v.len == 0) return;
    if (first.*) {
        out.append(alloc, '?')?;
        first.* = false;
    } else {
        out.append(alloc, '&')?;
    }
    appendUrlEncoded(alloc, out, k)?;
    out.append(alloc, '=')?;
    appendUrlEncoded(alloc, out, v)?;
}

fn buildChildUrl(
    alloc: std.mem.Allocator,
    base: []const u8,
    marker: []const u8,
    xfo: []const u8,
    csp: []const u8,
    csp_ro: []const u8,
    redirect: []const u8,
    script: []const u8,
): ([]u8)! {
    let out: std.ArrayList(u8) = .empty;
    errdefer out.deinit(alloc);
    out.appendSlice(alloc, base)?;
    let first: bool = true;
    appendParam(alloc, *out, *first, "marker", marker)?;
    appendParam(alloc, *out, *first, "xfo", xfo)?;
    appendParam(alloc, *out, *first, "csp", csp)?;
    appendParam(alloc, *out, *first, "cspReportOnly", csp_ro)?;
    appendParam(alloc, *out, *first, "redirect", redirect)?;
    appendParam(alloc, *out, *first, "script", script)?;
    return out.toOwnedSlice(alloc);
}

fn buildHostUrl(alloc: std.mem.Allocator, dynamic: []const u8, child_url: []const u8): ([]u8)! {
    let out: std.ArrayList(u8) = .empty;
    errdefer out.deinit(alloc);
    out.appendSlice(alloc, HOST)?;
    let first: bool = true;
    appendParam(alloc, *out, *first, "dynamic", dynamic)?;
    appendParam(alloc, *out, *first, "child", child_url)?;
    return out.toOwnedSlice(alloc);
}

fn waitForFrameLoad(client: *CdpClient): bool {
    return client.waitForEvalTrue("window.__frameLoaded === true", 20_000);
}

fn checkSameOriginSecret(client: *CdpClient, marker: []const u8, allowed: bool): bool {
    let expr: std.ArrayList(u8) = .empty;
    defer expr.deinit(client.alloc);
    expr.appendSlice(
        client.alloc,
        "(() => {" ++
        "  const frame = document.getElementById('f');" ++
        "  let secret = null;" ++
        "  try { secret = frame && frame.contentDocument && frame.contentDocument.getElementById('secret') ? frame.contentDocument.getElementById('secret').textContent : null; } catch (e) { secret = null; }",
    ) catch return false;
    if (allowed) {
        expr.appendSlice(client.alloc, "  return typeof secret === 'string' && secret.indexOf('") catch return false;
        expr.appendSlice(client.alloc, marker) catch return false;
        expr.appendSlice(client.alloc, "') !== -1; })()") catch return false;
    } else {
        expr.appendSlice(client.alloc, "  return secret === null; })()") catch return false;
    }
    return client.evalTrue(expr.items);
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_frame_policy] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "a-cross-origin-child-commits-only-when-its-frame-ancestors-admits-the-top-origin")) {
        const rows: []const OopifRow = [
            OopifRow{ marker: "oopif-allow", csp: "frame-ancestors https://ks.invalid", allowed: true },
            OopifRow{ marker: "oopif-none", csp: "frame-ancestors 'none'", allowed: false },
            OopifRow{ marker: "oopif-star", csp: "frame-ancestors *", allowed: true },
        ];
        let all_ok: bool = true;
        for (row of rows) {
            const c_url = buildChildUrl(alloc, CROSS_CHILD, row.marker, "", row.csp, "", "", "") catch {
                all_ok = false;
                break;
            };
            defer alloc.free(c_url);
            const h_url = buildHostUrl(alloc, "", c_url) catch {
                all_ok = false;
                break;
            };
            defer alloc.free(h_url);

            if (!client.gotoLoad(h_url, 30_000) || !waitForFrameLoad(*client)) {
                all_ok = false;
                break;
            }

            if (row.allowed) {
                let expr: std.ArrayList(u8) = .empty;
                defer expr.deinit(alloc);
                const e_ok = blk: {
                    expr.appendSlice(alloc, "(window.__msgs || []).some(m => m.data === 'ran:") catch break :blk false;
                    expr.appendSlice(alloc, row.marker) catch break :blk false;
                    expr.appendSlice(alloc, "')") catch break :blk false;
                    break :blk true;
                };
                if (!e_ok || !client.waitForEvalTrue(expr.items, 10_000)) {
                    all_ok = false;
                    break;
                }
            } else {
                let hit_expr: std.ArrayList(u8) = .empty;
                defer hit_expr.deinit(alloc);
                const h_ok = blk: {
                    hit_expr.appendSlice(alloc, "fetch('/__fixtures/frame-policy-hits?marker=") catch break :blk false;
                    appendUrlEncoded(alloc, *hit_expr, row.marker) catch break :blk false;
                    hit_expr.appendSlice(alloc, "').then(r => r.json()).then(j => j.hits === 1)") catch break :blk false;
                    break :blk true;
                };
                if (!h_ok || !client.waitForEvalTrue(hit_expr.items, 20_000)) {
                    all_ok = false;
                    break;
                }

                let msg_expr: std.ArrayList(u8) = .empty;
                defer msg_expr.deinit(alloc);
                const m_ok = blk: {
                    msg_expr.appendSlice(alloc, "(window.__msgs || []).every(m => m.data !== 'ran:") catch break :blk false;
                    msg_expr.appendSlice(alloc, row.marker) catch break :blk false;
                    msg_expr.appendSlice(alloc, "')") catch break :blk false;
                    break :blk true;
                };
                if (!m_ok || !client.evalTrue(msg_expr.items)) {
                    all_ok = false;
                    break;
                }

                const tree_res = client.send("Page.getFrameTree", "{}") catch "";
                if (tree_res.len == 0) {
                    all_ok = false;
                    break;
                }
                defer alloc.free(tree_res);
                if (std.mem.indexOf(u8, tree_res, row.marker) == null) {
                    all_ok = false;
                    break;
                }
            }
        }
        checkCase(
            "e2e_frame_policy",
            *passed,
            *failed,
            "a-cross-origin-child-commits-only-when-its-frame-ancestors-admits-the-top-origin",
            all_ok,
        );
    }

    if (shouldRunCase(case_filter, "same-origin-x-frame-options-and-csp-rows")) {
        const rows: []const SameOriginRow = [
            SameOriginRow{ marker: "xfo-deny", xfo: "DENY", allowed: false },
            SameOriginRow{ marker: "xfo-same", xfo: "SAMEORIGIN", allowed: true },
            SameOriginRow{ marker: "xfo-comma", xfo: "SAMEORIGIN,", allowed: false },
            SameOriginRow{ marker: "xfo-duplicate", xfo: "DENY, DENY", allowed: false },
            SameOriginRow{ marker: "xfo-conflict", xfo: "SAMEORIGIN, DENY", allowed: false },
            SameOriginRow{ marker: "xfo-allow-from", xfo: "ALLOW-FROM https://example.com", allowed: true },
            SameOriginRow{ marker: "xfo-empty", xfo: ",", allowed: true },
            SameOriginRow{ marker: "csp-precedence", xfo: "DENY", csp: "frame-ancestors https://ks.invalid", allowed: true },
            SameOriginRow{ marker: "report-only", csp_ro: "frame-ancestors 'none'", allowed: true },
        ];
        let all_ok: bool = true;
        for (row of rows) {
            const c_url = buildChildUrl(alloc, SAME_CHILD, row.marker, row.xfo, row.csp, row.csp_ro, "", "0") catch {
                all_ok = false;
                break;
            };
            defer alloc.free(c_url);
            const h_url = buildHostUrl(alloc, "", c_url) catch {
                all_ok = false;
                break;
            };
            defer alloc.free(h_url);

            if (!client.gotoLoad(h_url, 30_000) || !waitForFrameLoad(*client)) {
                all_ok = false;
                break;
            }
            if (!checkSameOriginSecret(*client, row.marker, row.allowed)) {
                all_ok = false;
                break;
            }
        }
        checkCase(
            "e2e_frame_policy",
            *passed,
            *failed,
            "same-origin-x-frame-options-and-csp-rows",
            all_ok,
        );
    }

    if (shouldRunCase(case_filter, "the-terminal-response-after-a-redirect-decides-embedding")) {
        const rows: []const RedirectRow = [
            RedirectRow{ marker: "redirect-deny", redirect: "1", xfo: "DENY", allowed: false },
            RedirectRow{ marker: "redirect-allow", redirect: "1", allowed: true },
        ];
        let all_ok: bool = true;
        for (row of rows) {
            const c_url = buildChildUrl(alloc, SAME_CHILD, row.marker, row.xfo, "", "", row.redirect, "0") catch {
                all_ok = false;
                break;
            };
            defer alloc.free(c_url);
            const h_url = buildHostUrl(alloc, "", c_url) catch {
                all_ok = false;
                break;
            };
            defer alloc.free(h_url);

            if (!client.gotoLoad(h_url, 30_000) || !waitForFrameLoad(*client)) {
                all_ok = false;
                break;
            }
            if (!checkSameOriginSecret(*client, row.marker, row.allowed)) {
                all_ok = false;
                break;
            }
        }
        checkCase(
            "e2e_frame_policy",
            *passed,
            *failed,
            "the-terminal-response-after-a-redirect-decides-embedding",
            all_ok,
        );
    }

    if (shouldRunCase(case_filter, "a-dynamically-inserted-same-origin-frame-is-replaced-by-a-blank-document")) {
        const rows: []const DynamicRow = [
            DynamicRow{ marker: "dynamic-deny", xfo: "DENY", allowed: false },
            DynamicRow{ marker: "dynamic-allow", allowed: true },
        ];
        let all_ok: bool = true;
        for (row of rows) {
            const c_url = buildChildUrl(alloc, SAME_CHILD, row.marker, row.xfo, "", "", "", "") catch {
                all_ok = false;
                break;
            };
            defer alloc.free(c_url);
            const h_url = buildHostUrl(alloc, "1", c_url) catch {
                all_ok = false;
                break;
            };
            defer alloc.free(h_url);

            if (!client.gotoLoad(h_url, 30_000) || !waitForFrameLoad(*client)) {
                all_ok = false;
                break;
            }
            if (!checkSameOriginSecret(*client, row.marker, row.allowed)) {
                all_ok = false;
                break;
            }
        }
        checkCase(
            "e2e_frame_policy",
            *passed,
            *failed,
            "a-dynamically-inserted-same-origin-frame-is-replaced-by-a-blank-document",
            all_ok,
        );
    }

    std.debug.print("[e2e_frame_policy] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
