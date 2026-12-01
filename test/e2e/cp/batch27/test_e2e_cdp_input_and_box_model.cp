const JNULL: std.json.Value = .null;
import { CdpClient, checkCase, shouldRunCase, extractJsonString } from "./batch27_helpers";

fn jsonAsFloat(v: std.json.Value): f64? {
    if (v == .float) return v.float;
    if (v == .integer) return @as(f64, @floatFromInt(v.integer));
    return null;
}

fn jsonIsInt(v: std.json.Value): bool {
    if (v == .integer) return true;
    if (v == .float) return @floor(v.float) == v.float;
    return false;
}

fn containsCaseInsensitive(haystack: []const u8, needle: []const u8): bool {
    if (needle.len == 0) return true;
    if (haystack.len < needle.len) return false;
    let i: usize = 0;
    while (i + needle.len <= haystack.len) : (i += 1) {
        if (std.ascii.eqlIgnoreCase(haystack[i..(i + needle.len)], needle)) return true;
    }
    return false;
}

fn findDomNodeById(node: std.json.Value, target_id: i64): (std.json.Value)? {
    if (node != .object) return null;
    if (nid := node.object.get("nodeId")) {
        if (nid == .integer && nid.integer == target_id) return node;
    }
    if (kids := node.object.get("children")) {
        if (kids == .array) {
            for (child of kids.array.items) {
                if (found := findDomNodeById(child, target_id)) return found;
            }
        }
    }
    return null;
}

fn evalRect(client: *CdpClient, alloc: std.mem.Allocator, sel: []const u8): struct { w: f64, h: f64 }? {
    let expr_buf: [256]u8 = undefined;
    const expr = std.fmt.bufPrint(
        &expr_buf,
        "(() => {{ const r = document.querySelector('{s}').getBoundingClientRect(); return JSON.stringify({{w:r.width,h:r.height}}); }})()",
        .{sel},
    ) catch return null;
    const res = client.evaluate(expr) catch return null;
    defer alloc.free(res);
    const val_str = extractJsonString(res, "value") orelse return null;
    // unescape \" -> "
    let unesc: std.ArrayList(u8) = .empty;
    defer unesc.deinit(alloc);
    let i: usize = 0;
    while (i < val_str.len) : (i += 1) {
        if (val_str[i] == '\\' && i + 1 < val_str.len) {
            i += 1;
        }
        unesc.append(alloc, val_str[i]) catch return null;
    }
    const parsed = std.json.parseFromSlice(std.json.Value, alloc, unesc.items, .{}) catch return null;
    defer parsed.deinit();
    if (parsed.value != .object) return null;
    const wv = parsed.value.object.get("w") orelse return null;
    const hv = parsed.value.object.get("h") orelse return null;
    const wf = jsonAsFloat(wv) orelse return null;
    const hf = jsonAsFloat(hv) orelse return null;
    return .{ w: wf, h: hf };
}

fn queryNodeId(client: *CdpClient, alloc: std.mem.Allocator, root_id: i64, sel: []const u8): i64? {
    let params_buf: [256]u8 = undefined;
    const params = std.fmt.bufPrint(&params_buf, "{{\"nodeId\":{d},\"selector\":\"{s}\"}}", .{ root_id, sel }) catch return null;
    const res = client.send("DOM.querySelector", params) catch return null;
    defer alloc.free(res);
    const parsed = std.json.parseFromSlice(std.json.Value, alloc, res, .{}) catch return null;
    defer parsed.deinit();
    if (parsed.value != .object) return null;
    const r = parsed.value.object.get("result") orelse return null;
    if (r != .object) return null;
    const nid = r.object.get("nodeId") orelse return null;
    if (nid != .integer) return null;
    return nid.integer;
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_cdp_input_and_box_model] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "DOM.getBoxModel: inline anchors report real boxes, boxless errors")) {
        let ok = client.navigate("https://ks.invalid/__fixtures/inline-box-model.html");
        if (ok) {
            if (en := (client.send("DOM.enable", "{}")) catch null) {
                alloc.free(en);
            } else {
                ok = false;
            }
        }
        let root_id: i64 = 0;
        if (ok) {
            if (doc := (client.send("DOM.getDocument", "{\"depth\":-1}")) catch null) {
                defer alloc.free(doc);
                const pd = std.json.parseFromSlice(std.json.Value, alloc, doc, .{}) catch null;
                if (pd_val := pd) {
                    defer pd_val.deinit();
                    if (pd_val.value == .object) {
                        if (rv := pd_val.value.object.get("result")) {
                            if (rv == .object) {
                                if (root_v := rv.object.get("root")) {
                                    if (root_v == .object) {
                                        if (nid := root_v.object.get("nodeId")) {
                                            if (nid == .integer) root_id = nid.integer;
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            } else {
            }
            if (root_id <= 0) ok = false;
        }

        if (ok) {
            if (plain_id := queryNodeId(*client, alloc, root_id, "#plain")) {
                if (plain_id <= 0) ok = false;
                let bm_buf: [64]u8 = undefined;
                const bm_p = std.fmt.bufPrint(&bm_buf, "{{\"nodeId\":{d}}}", .{plain_id}) catch "";
                if (bm_res := (client.send("DOM.getBoxModel", bm_p)) catch null) {
                    defer alloc.free(bm_res);
                    const pbm = std.json.parseFromSlice(std.json.Value, alloc, bm_res, .{}) catch null;
                    const js = evalRect(*client, alloc, "#plain");
                    if (pbm_val := pbm) {
                        defer pbm_val.deinit();
                        if (js_val := js) {
                            const r = pbm_val.value.object.get("result") orelse JNULL;
                            if (r == .object) {
                                const m = r.object.get("model") orelse JNULL;
                                if (m == .object) {
                                    const wv = m.object.get("width") orelse JNULL;
                                    const hv = m.object.get("height") orelse JNULL;
                                    const cv = m.object.get("content") orelse JNULL;
                                    const wf = jsonAsFloat(wv) orelse 0;
                                    const hf = jsonAsFloat(hv) orelse 0;
                                    if (wf <= 0 || hf <= 0 || !jsonIsInt(wv) || !jsonIsInt(hv)) ok = false;
                                    if (wf != @round(js_val.w) || hf != @round(js_val.h)) ok = false;
                                    if (cv == .array && cv.array.items.len >= 2) {
                                        const c0 = jsonAsFloat(cv.array.items[0]) orelse 0;
                                        const c1 = jsonAsFloat(cv.array.items[1]) orelse 0;
                                        if (c0 <= 20 || c1 <= 10) ok = false;
                                    } else {
                                        ok = false;
                                    }
                                } else {
                                    ok = false;
                                }
                            } else {
                                ok = false;
                            }
                        } else {
                            ok = false;
                        }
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

        if (ok) {
            const sels: [2][]const u8 = [ "#padded", "#blocky" ];
            for (sel of sels) {
                if (nid := queryNodeId(*client, alloc, root_id, sel)) {
                    let bm_buf: [64]u8 = undefined;
                    const bm_p = std.fmt.bufPrint(&bm_buf, "{{\"nodeId\":{d}}}", .{nid}) catch "";
                    if (bm_res := (client.send("DOM.getBoxModel", bm_p)) catch null) {
                        defer alloc.free(bm_res);
                        const pbm = std.json.parseFromSlice(std.json.Value, alloc, bm_res, .{}) catch null;
                        const js = evalRect(*client, alloc, sel);
                        if (pbm_val := pbm) {
                            defer pbm_val.deinit();
                            if (js_val := js) {
                                const r = pbm_val.value.object.get("result") orelse JNULL;
                                if (r == .object) {
                                    const m = r.object.get("model") orelse JNULL;
                                    if (m == .object) {
                                        const wf = jsonAsFloat(m.object.get("width") orelse JNULL) orelse -1;
                                        const hf = jsonAsFloat(m.object.get("height") orelse JNULL) orelse -1;
                                        if (wf != @round(js_val.w) || hf != @round(js_val.h)) ok = false;
                                    } else ok = false;
                                } else ok = false;
                            } else ok = false;
                        } else ok = false;
                    } else {
                        ok = false;
                    }
                } else {
                    ok = false;
                }
            }
        }

        if (ok) {
            if (hid := queryNodeId(*client, alloc, root_id, "#hidden")) {
                let bm_buf: [64]u8 = undefined;
                const bm_p = std.fmt.bufPrint(&bm_buf, "{{\"nodeId\":{d}}}", .{hid}) catch "";
                if (bm_res := (client.send("DOM.getBoxModel", bm_p)) catch null) {
                    defer alloc.free(bm_res);
                    if (!containsCaseInsensitive(bm_res, "could not compute box model")) ok = false;
                } else {
                    ok = false;
                }
            } else {
                ok = false;
            }
        }

        checkCase("e2e_cdp_input_and_box_model", *passed, *failed, "DOM.getBoxModel: inline anchors report real boxes, boxless errors", ok);
    }

    if (shouldRunCase(case_filter, "DOM.getContentQuads / getBoxModel on text and comment nodes")) {
        let ok = client.setContent("<p id=\"p\" style=\"font:16px/20px sans-serif\"><b>bold</b>tail<!-- note --></p>");
        let tail_id: i64 = 0;
        let comment_id: i64 = 0;
        if (ok) {
            if (en := (client.send("DOM.enable", "{}")) catch null) alloc.free(en) else { ok = false; }
        }
        if (ok) {
            if (doc := (client.send("DOM.getDocument", "{\"depth\":-1}")) catch null) {
                defer alloc.free(doc);
                const pd = std.json.parseFromSlice(std.json.Value, alloc, doc, .{}) catch null;
                if (pd_val := pd) {
                    defer pd_val.deinit();
                    if (pd_val.value == .object) {
                        if (rv := pd_val.value.object.get("result")) {
                            if (rv == .object) {
                                if (root_v := rv.object.get("root")) {
                                    if (root_v == .object) {
                                        if (root_id_v := root_v.object.get("nodeId")) {
                                            if (root_id_v == .integer) {
                                                if (p_id := queryNodeId(*client, alloc, root_id_v.integer, "#p")) {
                                                    if (p_node := findDomNodeById(root_v, p_id)) {
                                                        if (kids := p_node.object.get("children")) {
                                                            if (kids == .array) {
                                                                for (k of kids.array.items) {
                                                                    if (k == .object) {
                                                                        const nt = k.object.get("nodeType") orelse JNULL;
                                                                        const nid = k.object.get("nodeId") orelse JNULL;
                                                                        if (nt == .integer && nid == .integer) {
                                                                            if (nt.integer == 3 && tail_id == 0) tail_id = nid.integer;
                                                                            if (nt.integer == 8 && comment_id == 0) comment_id = nid.integer;
                                                                        }
                                                                    }
                                                                }
                                                            }
                                                        }
                                                    }
                                                }
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            } else {
                ok = false;
            }
            if (tail_id <= 0 || comment_id <= 0) ok = false;
        }

        if (ok) {
            let q_buf: [64]u8 = undefined;
            const qp = std.fmt.bufPrint(&q_buf, "{{\"nodeId\":{d}}}", .{tail_id}) catch "";
            if (qres := (client.send("DOM.getContentQuads", qp)) catch null) {
                defer alloc.free(qres);
                const pq = std.json.parseFromSlice(std.json.Value, alloc, qres, .{}) catch null;
                if (pq_val := pq) {
                    defer pq_val.deinit();
                    const r = pq_val.value.object.get("result") orelse JNULL;
                    if (r == .object) {
                        const quads = r.object.get("quads") orelse JNULL;
                        if (quads == .array && quads.array.items.len == 1) {
                            const q0 = quads.array.items[0];
                            if (q0 == .array && q0.array.items.len >= 6) {
                                const left = jsonAsFloat(q0.array.items[0]) orelse 0;
                                const right = jsonAsFloat(q0.array.items[4]) orelse 0;
                                // compare with bold.right
                                if (bres := (client.evaluate("document.querySelector('b').getBoundingClientRect().right")) catch null) {
                                    defer alloc.free(bres);
                                    const pb = std.json.parseFromSlice(std.json.Value, alloc, bres, .{}) catch null;
                                    if (pb_val := pb) {
                                        defer pb_val.deinit();
                                        let bold_right: f64 = -1;
                                        if (pb_val.value == .object) {
                                            if (br := pb_val.value.object.get("result")) {
                                                if (br == .object) {
                                                    if (bv := br.object.get("result")) {
                                                        if (bv == .object) {
                                                            if (val := bv.object.get("value")) {
                                                                bold_right = jsonAsFloat(val) orelse -1;
                                                            }
                                                        }
                                                    }
                                                }
                                            }
                                        }
                                        if (bold_right < 0 || left < bold_right - 0.5 || (right - left) <= 0) ok = false;
                                    } else ok = false;
                                } else {
                                    ok = false;
                                }
                            } else ok = false;
                        } else ok = false;
                    } else ok = false;
                } else ok = false;
            } else {
                ok = false;
            }
        }

        if (ok) {
            let b_buf: [64]u8 = undefined;
            const bp = std.fmt.bufPrint(&b_buf, "{{\"nodeId\":{d}}}", .{tail_id}) catch "";
            if (bm := (client.send("DOM.getBoxModel", bp)) catch null) {
                defer alloc.free(bm);
                const pbm = std.json.parseFromSlice(std.json.Value, alloc, bm, .{}) catch null;
                if (pbm_val := pbm) {
                    defer pbm_val.deinit();
                    const r = pbm_val.value.object.get("result") orelse JNULL;
                    if (r == .object) {
                        const m = r.object.get("model") orelse JNULL;
                        if (m == .object) {
                            const hf = jsonAsFloat(m.object.get("height") orelse JNULL) orelse 0;
                            if (hf <= 0) ok = false;
                        } else ok = false;
                    } else ok = false;
                } else ok = false;
            } else {
                ok = false;
            }
        }

        if (ok) {
            let c_buf: [64]u8 = undefined;
            const cp_p = std.fmt.bufPrint(&c_buf, "{{\"nodeId\":{d}}}", .{comment_id}) catch "";
            if (cq := (client.send("DOM.getContentQuads", cp_p)) catch null) {
                defer alloc.free(cq);
                const pcq = std.json.parseFromSlice(std.json.Value, alloc, cq, .{}) catch null;
                if (pcq_val := pcq) {
                    defer pcq_val.deinit();
                    const r = pcq_val.value.object.get("result") orelse JNULL;
                    if (r == .object) {
                        const quads = r.object.get("quads") orelse JNULL;
                        if (quads != .array || quads.array.items.len != 0) ok = false;
                    } else ok = false;
                } else ok = false;
            } else {
                ok = false;
            }

            if (ok) {
                if (cbm := (client.send("DOM.getBoxModel", cp_p)) catch null) {
                    defer alloc.free(cbm);
                    if (!containsCaseInsensitive(cbm, "could not compute box model")) ok = false;
                } else {
                    ok = false;
                }
            }
        }

        checkCase("e2e_cdp_input_and_box_model", *passed, *failed, "DOM.getContentQuads / getBoxModel on text and comment nodes", ok);
    }

    if (shouldRunCase(case_filter, "DOM.getBoxModel / getContentQuads accept a Runtime objectId")) {
        let ok = client.setContent("<div id=\"box\" style=\"position:absolute;left:30px;top:40px;width:120px;height:50px\"></div>");
        let obj_id_buf: [128]u8 = undefined;
        let obj_id: []const u8 = "";
        if (ok) {
            if (ev := (client.evaluateRaw("document.getElementById(\"box\")")) catch null) {
                defer alloc.free(ev);
                if (oid := extractJsonString(ev, "objectId")) {
                    const n = @min(oid.len, obj_id_buf.len);
                    @memcpy(obj_id_buf[0..n], oid[0..n]);
                    obj_id = obj_id_buf[0..n];
                } else {
                    ok = false;
                }
            } else {
                ok = false;
            }
        }
        if (ok) {
            let p_buf: [256]u8 = undefined;
            const p = std.fmt.bufPrint(&p_buf, "{{\"objectId\":\"{s}\"}}", .{obj_id}) catch "";
            if (bm := (client.send("DOM.getBoxModel", p)) catch null) {
                defer alloc.free(bm);
                const pbm = std.json.parseFromSlice(std.json.Value, alloc, bm, .{}) catch null;
                if (pbm_val := pbm) {
                    defer pbm_val.deinit();
                    const r = pbm_val.value.object.get("result") orelse JNULL;
                    if (r == .object) {
                        const m = r.object.get("model") orelse JNULL;
                        if (m == .object) {
                            const wf = jsonAsFloat(m.object.get("width") orelse JNULL) orelse 0;
                            const hf = jsonAsFloat(m.object.get("height") orelse JNULL) orelse 0;
                            const cv = m.object.get("content") orelse JNULL;
                            const exp: [8]f64 = [ 30, 40, 150, 40, 150, 90, 30, 90 ];
                            if (wf != 120 || hf != 50 || cv != .array || cv.array.items.len != 8) {
                                ok = false;
                            } else {
                                let idx: usize = 0;
                                while (idx < 8) : (idx += 1) {
                                    const v = jsonAsFloat(cv.array.items[idx]) orelse -1;
                                    if (v != exp[idx]) ok = false;
                                }
                            }
                        } else ok = false;
                    } else ok = false;
                } else ok = false;
            } else {
                ok = false;
            }

            if (ok) {
                if (cq := (client.send("DOM.getContentQuads", p)) catch null) {
                    defer alloc.free(cq);
                    const pcq = std.json.parseFromSlice(std.json.Value, alloc, cq, .{}) catch null;
                    if (pcq_val := pcq) {
                        defer pcq_val.deinit();
                        const r = pcq_val.value.object.get("result") orelse JNULL;
                        if (r == .object) {
                            const quads = r.object.get("quads") orelse JNULL;
                            const exp: [8]f64 = [ 30, 40, 150, 40, 150, 90, 30, 90 ];
                            if (quads == .array && quads.array.items.len == 1 && quads.array.items[0] == .array && quads.array.items[0].array.items.len == 8) {
                                let idx: usize = 0;
                                while (idx < 8) : (idx += 1) {
                                    const v = jsonAsFloat(quads.array.items[0].array.items[idx]) orelse -1;
                                    if (v != exp[idx]) ok = false;
                                }
                            } else ok = false;
                        } else ok = false;
                    } else ok = false;
                } else {
                    ok = false;
                }
            }

            if (ok) {
                if (bad := (client.send("DOM.getBoxModel", "{\"objectId\":\"ps:999999\"}")) catch null) {
                    defer alloc.free(bad);
                    if (!containsCaseInsensitive(bad, "could not compute box model")) ok = false;
                } else {
                    ok = false;
                }
            }
        }

        checkCase("e2e_cdp_input_and_box_model", *passed, *failed, "DOM.getBoxModel / getContentQuads accept a Runtime objectId", ok);
    }

    if (shouldRunCase(case_filter, "Input.insertText: inserts strings longer than a few chars")) {
        let ok = client.navigate("https://ks.invalid/__fixtures/keyboard.html");
        if (ok) {
            if (f := (client.evaluate("document.querySelector('#i').focus()")) catch null) alloc.free(f) else { ok = false; }
        }
        if (ok) {
            if (r1 := (client.send("Input.insertText", "{\"text\":\"hello@example.com\"}")) catch null) alloc.free(r1) else { ok = false; }
            if (!client.evalTrue("document.querySelector('#i').value === 'hello@example.com'")) ok = false;
        }
        if (ok) {
            if (r2 := (client.send("Input.insertText", "{\"text\":\"/inbox\"}")) catch null) alloc.free(r2) else { ok = false; }
            if (!client.evalTrue("document.querySelector('#i').value === 'hello@example.com/inbox'")) ok = false;
        }
        if (ok) {
            if (r3 := (client.send("Input.insertText", "{\"text\":\"\\r\"}")) catch null) alloc.free(r3) else { ok = false; }
            if (r4 := (client.send("Input.insertText", "{\"text\":\"\\t\"}")) catch null) alloc.free(r4) else { ok = false; }
            if (!client.evalTrue("document.querySelector('#i').value === 'hello@example.com/inbox'")) ok = false;
        }

        checkCase("e2e_cdp_input_and_box_model", *passed, *failed, "Input.insertText: inserts strings longer than a few chars", ok);
    }

    std.debug.print("[e2e_cdp_input_and_box_model] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
