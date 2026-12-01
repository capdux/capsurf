import { CdpClient, checkCase, shouldRunCase } from "./batch63_helpers";

const ROUNDS: usize = 150;
const MIB: i64 = 1048576;

fn buildBaseRules(alloc: std.mem.Allocator): ([]u8)! {
    let out: std.ArrayList(u8) = .empty;
    errdefer out.deinit(alloc);

    let i: usize = 0;
    while (i < 500) : (i += 1) {
        if (i > 0) out.append(alloc, '\n')?;
        let idx_buf: [16]u8 = undefined;
        const b36 = std.fmt.bufPrint(&idx_buf, "{s}", .{""}) catch "";
        * = b36;
        // Format base-36 index
        let tmp: [16]u8 = undefined;
        let len: usize = 0;
        let v = i;
        const digits = "0123456789abcdefghijklmnopqrstuvwxyz";
        if (v == 0) {
            tmp[0] = '0';
            len = 1;
        } else {
            while (v > 0) {
                tmp[len] = digits[v % 36];
                len += 1;
                v /= 36;
            }
            let l: usize = 0;
            let r: usize = len - 1;
            while (l < r) {
                const c = tmp[l];
                tmp[l] = tmp[r];
                tmp[r] = c;
                l += 1;
                r -= 1;
            }
        }
        let line_buf: [256]u8 = undefined;
        const line = std.fmt.bufPrint(
            &line_buf,
            ".sc-{s}{{display:flex;padding:{d}px;margin:0 auto;color:rgb({d},0,0);font-family:Montserrat,sans-serif}}",
            .{ tmp[0..len], i % 16, i % 255 },
        )?;
        out.appendSlice(alloc, line)?;
    }
    return out.toOwnedSlice(alloc);
}

fn runTextContentChurn(alloc: std.mem.Allocator, port: u16, dir: []const u8, observe_style: bool): i64? {
    let client = CdpClient.launch(alloc, port, dir) catch return null;
    defer client.deinit();
    defer client.close();

    if (!client.setContent("<style id=s></style><p class=\"sc-1\">x</p>")) return null;
    const before = client.getHeapUsedBytes() orelse return null;

    const expr = if (observe_style)
        "(() => {\n" ++
        "  const base = Array.from({length: 500}, (_, i) => '.sc-' + i.toString(36) + '{display:flex;padding:' + (i % 16) + 'px;margin:0 auto;color:rgb(' + (i % 255) + ',0,0);font-family:Montserrat,sans-serif}').join('\\n');\n" ++
        "  const st = document.getElementById('s');\n" ++
        "  new MutationObserver(() => {}).observe(st, { childList: true, subtree: true });\n" ++
        "  for (let i = 0; i < 150; i++) st.textContent = base + '\\n.x' + i + '{color:red}';\n" ++
        "  return true;\n" ++
        "})()"
    else
        "(() => {\n" ++
        "  const base = Array.from({length: 500}, (_, i) => '.sc-' + i.toString(36) + '{display:flex;padding:' + (i % 16) + 'px;margin:0 auto;color:rgb(' + (i % 255) + ',0,0);font-family:Montserrat,sans-serif}').join('\\n');\n" ++
        "  const st = document.getElementById('s');\n" ++
        "  const watched = document.querySelector('p');\n" ++
        "  new MutationObserver(() => {}).observe(watched, { childList: true, subtree: true });\n" ++
        "  for (let i = 0; i < 150; i++) st.textContent = base + '\\n.x' + i + '{color:red}';\n" ++
        "  return true;\n" ++
        "})()";

    if (!client.evalTrue(expr)) return null;
    const after = client.getHeapUsedBytes() orelse return null;
    return after - before;
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    const base_rules = buildBaseRules(alloc) catch {
        std.debug.print("[e2e_style_churn_memory] failed to build base rules\n", .{});
        return false;
    };
    defer alloc.free(base_rules);

    if (shouldRunCase(case_filter, "speedy insertRule churn keeps wasm memory flat")) {
        let ok = false;
        if (client := CdpClient.launch(alloc, port, dir) catch null) {
            let c = client;
            defer c.deinit();
            defer c.close();

            let html: std.ArrayList(u8) = .empty;
            defer html.deinit(alloc);
            const h_ok = blk: {
                html.appendSlice(alloc, "<style id=s>") catch break :blk false;
                html.appendSlice(alloc, base_rules) catch break :blk false;
                html.appendSlice(alloc, "</style><p class=\"sc-1\">x</p>") catch break :blk false;
                break :blk true;
            };
            if (h_ok && c.setContent(html.items)) {
                if (res := c.evaluate("document.getElementById('s').sheet.cssRules.length") catch null) {
                    alloc.free(res);
                    if (before := c.getHeapUsedBytes()) {
                        const eval_ok = c.evalTrue(
                            "(() => {\n" ++
                            "  const sheet = document.getElementById('s').sheet;\n" ++
                            "  const n0 = sheet.cssRules.length;\n" ++
                            "  for (let i = 0; i < 150; i++) {\n" ++
                            "    sheet.insertRule('.churn' + i + '{color:blue;margin:' + i + 'px}', sheet.cssRules.length);\n" ++
                            "  }\n" ++
                            "  const st = document.getElementById('s');\n" ++
                            "  return (sheet.cssRules.length - n0) === 150 && st.childNodes.length === 1 && getComputedStyle(document.querySelector('.sc-1')).display === 'flex';\n" ++
                            "})()",
                        );
                        if (eval_ok) {
                            if (after := c.getHeapUsedBytes()) {
                                ok = (after - before) < (16 * MIB);
                            }
                        }
                    }
                }
            }
        }
        checkCase(
            "e2e_style_churn_memory",
            *passed,
            *failed,
            "speedy insertRule churn keeps wasm memory flat",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "textContent rewrites of a <style> free the replaced text node")) {
        let ok = false;
        if (observed_delta := runTextContentChurn(alloc, port, dir, true)) {
            if (client := CdpClient.launch(alloc, port, dir) catch null) {
                let c = client;
                defer c.deinit();
                defer c.close();
                if (c.setContent("<style id=s></style><p class=\"sc-1\">x</p>")) {
                    if (before := c.getHeapUsedBytes()) {
                        const churn_ok = c.evalTrue(
                            "(() => {\n" ++
                            "  const base = Array.from({length: 500}, (_, i) => '.sc-' + i.toString(36) + '{display:flex;padding:' + (i % 16) + 'px;margin:0 auto;color:rgb(' + (i % 255) + ',0,0);font-family:Montserrat,sans-serif}').join('\\n');\n" ++
                            "  const st = document.getElementById('s');\n" ++
                            "  const watched = document.querySelector('p');\n" ++
                            "  new MutationObserver(() => {}).observe(watched, { childList: true, subtree: true });\n" ++
                            "  for (let i = 0; i < 150; i++) st.textContent = base + '\\n.x' + i + '{color:red}';\n" ++
                            "  return true;\n" ++
                            "})()",
                        );
                        if (churn_ok) {
                            if (after := c.getHeapUsedBytes()) {
                                const freed_delta = after - before;
                                if (freed_delta < (observed_delta - 3 * MIB) && freed_delta < (10 * MIB)) {
                                    let check_buf: [512]u8 = undefined;
                                    const expected_len = base_rules.len + "\n.x149{color:red}".len;
                                    if (expr := std.fmt.bufPrint(
                                        &check_buf,
                                        "(() => {{ const st = document.getElementById('s'); const t = st.firstChild; st.textContent = 'p{{color:red}}'; return t.data.length === {d} && t.parentNode === null && st.firstChild.data === 'p{{color:red}}'; }})()",
                                        .{expected_len},
                                    ) catch null) {
                                        ok = c.evalTrue(expr);
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
        checkCase(
            "e2e_style_churn_memory",
            *passed,
            *failed,
            "textContent rewrites of a <style> free the replaced text node",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "a removed <style> releases its cached parse")) {
        let ok = false;
        if (client := CdpClient.launch(alloc, port, dir) catch null) {
            let c = client;
            defer c.deinit();
            defer c.close();
            if (c.setContent("<p class=\"sc-1\">x</p>")) {
                if (before := c.getHeapUsedBytes()) {
                    const churn_ok = c.evalTrue(
                        "(() => {\n" ++
                        "  const base = Array.from({length: 500}, (_, i) => '.sc-' + i.toString(36) + '{display:flex;padding:' + (i % 16) + 'px;margin:0 auto;color:rgb(' + (i % 255) + ',0,0);font-family:Montserrat,sans-serif}').join('\\n');\n" ++
                        "  for (let i = 0; i < 150; i++) {\n" ++
                        "    const st = document.createElement('style');\n" ++
                        "    st.textContent = base + '\\n.m' + i + '{color:red}';\n" ++
                        "    document.head.appendChild(st);\n" ++
                        "    st.remove();\n" ++
                        "  }\n" ++
                        "  return true;\n" ++
                        "})()",
                    );
                    if (churn_ok) {
                        if (after := c.getHeapUsedBytes()) {
                            ok = (after - before) < (16 * MIB);
                        }
                    }
                }
            }
        }
        checkCase(
            "e2e_style_churn_memory",
            *passed,
            *failed,
            "a removed <style> releases its cached parse",
            ok,
        );
    }

    * = ROUNDS;
    std.debug.print("[e2e_style_churn_memory] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
