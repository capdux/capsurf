// test/e2e/cp/test_direct_cdp_e2e_batch42.cp
// Pure CP Direct-to-Kernel CDP E2E Test Suite - Batch 42 (4-thread concurrent, 32MB stack)
//
// 1:1 complete replication of 8 uncovered pure DOM/CSS/Layout/JS/CDP suites:
//   1. context-lifecycle (test/e2e/context-lifecycle.e2e.test.ts)
//   2. css-isolate-replies (test/e2e/css-isolate-replies.e2e.test.ts)
//   3. dedicated-worker (test/e2e/dedicated-worker.e2e.test.ts)
//   4. late-timer-image-load (test/e2e/late-timer-image-load.e2e.test.ts + html/late-timer-insert.html)
//   5. legacy-charset-sheet (test/e2e/legacy-charset-sheet.e2e.test.ts)
//   6. location-assign-navigates (test/e2e/location-assign-navigates.e2e.test.ts)
//   7. post-message-origin (test/e2e/post-message-origin.e2e.test.ts + html/oopif-child-postmessage.html)
//   8. storage-cookies (test/e2e/storage-cookies.e2e.test.ts + html/cookies.html)

import { DirectCdpClient } from "./direct_cdp.cp";

@c {
    struct Timespec {
        tv_sec: i64,
        tv_nsec: i64,
    }
    fn clock_gettime(clk_id: i32, tp: *Timespec): i32;
    fn usleep(usec: u32): i32;
}

fn nowMs(): i64 {
    let ts = Timespec{ tv_sec: 0, tv_nsec: 0 };
    * = clock_gettime(1, *ts);
    return ts.tv_sec * 1000 + @divTrunc(ts.tv_nsec, 1_000_000);
}

pub struct SuiteResult {
    passed: u32 = 0,
    failed: u32 = 0,
}

fn recordCase(res: *SuiteResult, name: []const u8, ok: bool) {
    if (ok) {
        res.passed += 1;
        std.debug.print("PASS: {s}\n", .{name});
    } else {
        res.failed += 1;
        std.debug.print("FAIL: {s}\n", .{name});
    }
}

fn parseJsonIntField(json: []const u8, key: []const u8): i64? {
    let pat_buf: [128]u8 = [0; 128];
    const pat = std.fmt.bufPrint(&pat_buf, "\"{s}\":", .{key}) catch return null;
    const idx = std.mem.indexOf(u8, json, pat) ?? return null;
    let p = idx + pat.len;
    while (p < json.len && (json[p] == ' ' || json[p] == '\t')) : (p += 1) {}
    if (p >= json.len) return null;
    let end = p;
    while (end < json.len && json[end] >= '0' && json[end] <= '9') : (end += 1) {}
    if (end == p) return null;
    return std.fmt.parseInt(i64, json[p..end], 10) catch null;
}

fn parseJsonStringField(json: []const u8, key: []const u8): ([]const u8)? {
    let pat_buf: [128]u8 = [0; 128];
    const pat = std.fmt.bufPrint(&pat_buf, "\"{s}\":\"", .{key}) catch return null;
    const idx = std.mem.indexOf(u8, json, pat) ?? return null;
    const start = idx + pat.len;
    const rel_end = std.mem.indexOfScalar(u8, json[start..], '"') ?? return null;
    return json[start .. start + rel_end];
}

// ---------------------------------------------------------------------------
// 1. context-lifecycle
// ---------------------------------------------------------------------------

fn createIsolatedWorldId(client: *DirectCdpClient, frame_id: []const u8, world_name: []const u8): i64? {
    let buf: [512]u8 = [0; 512];
    const params = std.fmt.bufPrint(
        &buf,
        "{{\"frameId\":\"{s}\",\"worldName\":\"{s}\"}}",
        .{ frame_id, world_name },
    ) catch return null;
    const res = client.send("Page.createIsolatedWorld", params) catch return null;
    defer client.alloc.free(res);
    return parseJsonIntField(res, "executionContextId");
}

fn runContextLifecycle(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent("<!doctype html><title>lifecycle</title><p>ok</p>");
    }

    let frame_id_buf: [128]u8 = [0; 128];
    let frame_id_len: usize = 0;
    if (ok) {
        const ft = client.send("Page.getFrameTree", "{}") catch null;
        if (s := ft) {
            defer client.alloc.free(s);
            if (fid := parseJsonStringField(s, "id")) {
                if (fid.len <= frame_id_buf.len) {
                    std.mem.copyForwards(u8, frame_id_buf[0..fid.len], fid);
                    frame_id_len = fid.len;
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
    const frame_id = frame_id_buf[0..frame_id_len];

    // Subtest: retired world contextId evaluate fails after navigation
    let stale_id: i64 = 0;
    if (ok) {
        if (cid := createIsolatedWorldId(client, frame_id, "ks_stale_probe")) {
            stale_id = cid;
            ok = stale_id > 2;
        } else {
            ok = false;
        }
    }
    if (ok) {
        let ebuf: [256]u8 = [0; 256];
        const eparams = std.fmt.bufPrint(
            &ebuf,
            "{{\"expression\":\"1+1\",\"contextId\":{d},\"returnByValue\":true}}",
            .{stale_id},
        ) catch "";
        if (eparams.len == 0) {
            ok = false;
        } else {
            const ev = client.send("Runtime.evaluate", eparams) catch null;
            if (s := ev) {
                ok = std.mem.indexOf(u8, s, "\"value\":2") != null;
                client.alloc.free(s);
            } else {
                ok = false;
            }
        }
    }
    if (ok) {
        ok = client.setContent("<!doctype html><title>lifecycle2</title><p>second</p>");
    }
    if (ok) {
        let ebuf: [256]u8 = [0; 256];
        const eparams = std.fmt.bufPrint(
            &ebuf,
            "{{\"expression\":\"1+1\",\"contextId\":{d}}}",
            .{stale_id},
        ) catch "";
        const ev = client.send("Runtime.evaluate", eparams) catch null;
        if (s := ev) {
            ok = std.mem.indexOf(u8, s, "Cannot find context with specified id") != null;
            client.alloc.free(s);
        }
        if (ok) {
            let cbuf: [256]u8 = [0; 256];
            const cparams = std.fmt.bufPrint(
                &cbuf,
                "{{\"functionDeclaration\":\"() => 1\",\"executionContextId\":{d}}}",
                .{stale_id},
            ) catch "";
            const cf = client.send("Runtime.callFunctionOn", cparams) catch null;
            if (s := cf) {
                ok = std.mem.indexOf(u8, s, "Cannot find context with specified id") != null;
                client.alloc.free(s);
            }
        }
    }

    // Subtest: isolated worlds per-name ids, dedupe, fresh ids per navigate
    let w1: i64 = 0;
    let w2: i64 = 0;
    if (ok) {
        if (id1 := createIsolatedWorldId(client, frame_id, "ks_world_a")) {
            w1 = id1;
        } else {
            ok = false;
        }
    }
    if (ok) {
        if (id1_again := createIsolatedWorldId(client, frame_id, "ks_world_a")) {
            ok = id1_again == w1;
        } else {
            ok = false;
        }
    }
    if (ok) {
        if (id2 := createIsolatedWorldId(client, frame_id, "ks_world_b")) {
            w2 = id2;
            ok = w2 != w1;
        } else {
            ok = false;
        }
    }
    if (ok) {
        ok = client.setContent("<!doctype html><title>lifecycle3</title><p>third</p>");
    }
    if (ok) {
        let next_a: i64 = 0;
        let next_b: i64 = 0;
        if (na := createIsolatedWorldId(client, frame_id, "ks_world_a")) {
            next_a = na;
        } else {
            ok = false;
        }
        if (ok) {
            if (nb := createIsolatedWorldId(client, frame_id, "ks_world_b")) {
                next_b = nb;
                ok = next_a > w2 && next_b > w2 && next_a != next_b;
            } else {
                ok = false;
            }
        }
    }

    recordCase(res, "context-lifecycle", ok);
}

// ---------------------------------------------------------------------------
// 2. css-isolate-replies
// ---------------------------------------------------------------------------

const CSS_ISOLATE_REPLIES_HTML =
    "<!doctype html><title>start</title><style>p { color: red }</style><p id=\"p\">x</p>\n" ++
    "<script>\n" ++
    "  Object.defineProperty(Object.prototype, \"then\", {\n" ++
    "    configurable: true,\n" ++
    "    get() {\n" ++
    "      const rules = this && this.sheet && this.sheet.rules;\n" ++
    "      if (Array.isArray(rules)) {\n" ++
    "        for (const rule of rules) {\n" ++
    "          rule.declarations = { map(callback) { document.title = \"called:\" + typeof callback; } };\n" ++
    "        }\n" ++
    "      }\n" ++
    "      return undefined;\n" ++
    "    },\n" ++
    "  });\n" ++
    "</script>";

fn runCssIsolateReplies(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(CSS_ISOLATE_REPLIES_HTML);
    }
    if (ok) {
        const d_en = client.send("DOM.enable", "{}") catch null;
        if (s := d_en) {
            client.alloc.free(s);
        } else {
            ok = false;
        }
    }
    if (ok) {
        const c_en = client.send("CSS.enable", "{}") catch null;
        if (s := c_en) {
            client.alloc.free(s);
        } else {
            ok = false;
        }
    }
    let root_id: i64 = 0;
    if (ok) {
        const doc = client.send("DOM.getDocument", "{}") catch null;
        if (s := doc) {
            defer client.alloc.free(s);
            if (rid := parseJsonIntField(s, "nodeId")) {
                root_id = rid;
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }
    }
    let node_id: i64 = 0;
    if (ok) {
        let qbuf: [128]u8 = [0; 128];
        const qparams = std.fmt.bufPrint(&qbuf, "{{\"nodeId\":{d},\"selector\":\"#p\"}}", .{root_id}) catch "";
        const qres = client.send("DOM.querySelector", qparams) catch null;
        if (s := qres) {
            defer client.alloc.free(s);
            if (nid := parseJsonIntField(s, "nodeId")) {
                node_id = nid;
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }
    }
    if (ok) {
        let mbuf: [128]u8 = [0; 128];
        const mparams = std.fmt.bufPrint(&mbuf, "{{\"nodeId\":{d}}}", .{node_id}) catch "";
        const mres = client.send("CSS.getMatchedStylesForNode", mparams) catch null;
        if (s := mres) {
            client.alloc.free(s);
        }
        ok = client.evalTrue("document.title === \"start\"");
    }
    recordCase(res, "css-isolate-replies", ok);
}

// ---------------------------------------------------------------------------
// 3. dedicated-worker
// ---------------------------------------------------------------------------

fn runDedicatedWorker(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent("<p>x</p>");
    }
    if (ok) {
        ok = client.evalTrue(
            "(async () => {\n" ++
            "  const source = `\n" ++
            "    var seen = 0;\n" ++
            "    self.onmessage = function (e) {\n" ++
            "      seen += 1;\n" ++
            "      postMessage({\n" ++
            "        echo: e.data,\n" ++
            "        seen: seen,\n" ++
            "        name: self.name,\n" ++
            "        isScope: self instanceof DedicatedWorkerGlobalScope,\n" ++
            "        noDocument: typeof document === \"undefined\",\n" ++
            "        protocol: location.protocol,\n" ++
            "        ua: navigator.userAgent.length > 0,\n" ++
            "        imageData: new ImageData(2, 1).data.length,\n" ++
            "        emptyImageData: (function () {\n" ++
            "          try {\n" ++
            "            new ImageData(new Uint8ClampedArray(0), 1);\n" ++
            "            return \"no error\";\n" ++
            "          } catch (err) {\n" ++
            "            return err.name;\n" ++
            "          }\n" ++
            "        })(),\n" ++
            "      });\n" ++
            "    };`;\n" ++
            "  const url = URL.createObjectURL(new Blob([source], { type: \"text/javascript\" }));\n" ++
            "  const worker = new Worker(url, { name: \"echo\" });\n" ++
            "  const replies = [];\n" ++
            "  await new Promise((resolve) => {\n" ++
            "    worker.onmessage = (e) => {\n" ++
            "      replies.push(e.data);\n" ++
            "      if (replies.length === 2) resolve();\n" ++
            "    };\n" ++
            "    worker.postMessage({ n: 1 });\n" ++
            "    worker.postMessage({ n: 2, nested: [1, { deep: true }] });\n" ++
            "  });\n" ++
            "  worker.terminate();\n" ++
            "  return replies.length === 2 &&\n" ++
            "    replies[0].seen === 1 && replies[0].echo.n === 1 &&\n" ++
            "    replies[0].name === \"echo\" && replies[0].isScope === true &&\n" ++
            "    replies[0].noDocument === true && replies[0].protocol === \"blob:\" &&\n" ++
            "    replies[0].ua === true && replies[0].imageData === 8 &&\n" ++
            "    replies[0].emptyImageData === \"InvalidStateError\" &&\n" ++
            "    replies[1].seen === 2 && replies[1].echo.n === 2 &&\n" ++
            "    replies[1].echo.nested[1].deep === true;\n" ++
            "})()",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(async () => {\n" ++
            "  const source = \"var r = 6 * 7; try { importScripts('x.js'); } catch (e) { r = [r, e.name]; } postMessage(r);\";\n" ++
            "  const worker = new Worker(\"data:text/javascript,\" + encodeURIComponent(source));\n" ++
            "  const got = await new Promise((resolve) => {\n" ++
            "    worker.onmessage = (e) => resolve(e.data);\n" ++
            "  });\n" ++
            "  worker.terminate();\n" ++
            "  return Array.isArray(got) && got[0] === 42 && typeof got[1] === \"string\";\n" ++
            "})()",
        );
    }
    recordCase(res, "dedicated-worker", ok);
}

// ---------------------------------------------------------------------------
// 4. late-timer-image-load (html/late-timer-insert.html)
// ---------------------------------------------------------------------------

const RED_8X8_PNG =
    "data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAAgAAAAICAIAAABLbSncAAAAEklEQVR4nGP4z8CAFWEXHbQSACj/P8Fu7N9hAAAAAElFTkSuQmCC";

const LATE_TIMER_INSERT_HTML =
    "<!doctype html>\n" ++
    "<html>\n" ++
    "<head><meta charset=\"utf-8\"></head>\n" ++
    "<body>\n" ++
    "<div id=\"host\"></div>\n" ++
    "<script>\n" ++
    "  window.__timerRan = false;\n" ++
    "  setTimeout(() => {\n" ++
    "    window.__timerRan = true;\n" ++
    "    const img = document.createElement(\"img\");\n" ++
    "    img.id = \"late\";\n" ++
    "    img.width = 20;\n" ++
    "    img.height = 20;\n" ++
    "    img.src = \"" ++ RED_8X8_PNG ++ "\";\n" ++
    "    document.getElementById(\"host\").appendChild(img);\n" ++
    "  }, 0);\n" ++
    "</script>\n" ++
    "</body>\n" ++
    "</html>";

fn runLateTimerImageLoad(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(LATE_TIMER_INSERT_HTML);
    }
    if (ok) {
        let ready = false;
        let tries: u32 = 0;
        while (tries < 200) : (tries += 1) {
            if (client.evalTrue(
                "window.__timerRan === true && !!document.getElementById(\"late\") && document.getElementById(\"late\").complete === true",
            )) {
                ready = true;
                break;
            }
            * = usleep(10_000);
        }
        ok = ready;
    }
    recordCase(res, "late-timer-image-load", ok);
}

// ---------------------------------------------------------------------------
// 5. legacy-charset-sheet
// ---------------------------------------------------------------------------

const LEGACY_CHARSET_SHEET_HTML =
    "<!doctype html>\n" ++
    "<html><head><meta charset=\"utf-8\">\n" ++
    "<link rel=\"stylesheet\" href=\"data:text/css;charset=iso-8859-15,%23legacy%20%7B%20background-color%3A%20rgb(9%2C%2087%2C%2065)%3B%20%7D\">\n" ++
    "</head><body><div id=\"legacy\">iso-8859-15</div></body></html>";

fn runLegacyCharsetSheet(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(LEGACY_CHARSET_SHEET_HTML);
    }
    if (ok) {
        ok = client.evalTrue(
            "getComputedStyle(document.getElementById(\"legacy\")).backgroundColor === \"rgb(9, 87, 65)\"",
        );
    }
    recordCase(res, "legacy-charset-sheet", ok);
}

// ---------------------------------------------------------------------------
// 6. location-assign-navigates
// ---------------------------------------------------------------------------

const LOC_FROM_URL = "data:text/html,%3C!doctype%20html%3E%3Ctitle%3Eevents%3C%2Ftitle%3E%3Cp%3Efrom%3C%2Fp%3E";
const LOC_TO_URL = "data:text/html,%3C!doctype%20html%3E%3Ctitle%3Ekeyboard%3C%2Ftitle%3E%3Ch1%3Ekeyboard%3C%2Fh1%3E%3Cinput%20id%3D%22i%22%3E";

fn runLocationAssignNavigates(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.navigate(LOC_FROM_URL);
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => { globalThis.__ks_realm = \"first\"; location.hash = \"#frag\"; return location.hash === \"#frag\" && globalThis.__ks_realm === \"first\"; })()",
        );
    }
    if (ok) {
        * = client.eval("location.assign(\"" ++ LOC_TO_URL ++ "\")") catch "";
        let landed = false;
        let tries: u32 = 0;
        while (tries < 200) : (tries += 1) {
            if (client.evalTrue(
                "!!document.querySelector(\"#i\") && document.querySelector(\"h1\")?.textContent?.trim() === \"keyboard\" && globalThis.__ks_realm === undefined",
            )) {
                landed = true;
                break;
            }
            * = usleep(10_000);
        }
        ok = landed;
    }
    if (ok) {
        * = client.eval("location.reload()") catch "";
        let reloaded = false;
        let tries: u32 = 0;
        while (tries < 200) : (tries += 1) {
            if (client.evalTrue("!!document.querySelector(\"#i\")")) {
                reloaded = true;
                break;
            }
            * = usleep(10_000);
        }
        ok = reloaded;
    }
    recordCase(res, "location-assign-navigates", ok);
}

// ---------------------------------------------------------------------------
// 7. post-message-origin (html/oopif-child-postmessage.html)
// ---------------------------------------------------------------------------

const CHILD_POSTMSG_DATA_URL =
    "data:text/html,%3C!doctype%20html%3E%3Chtml%3E%3Cbody%3E%3Cscript%3E" ++
    "window.__msgs%3D%5B%5D%3B" ++
    "window.addEventListener(%22message%22%2Cfunction(e)%7Bwindow.__msgs.push(%7Bdata%3Ae.data%2Corigin%3Ae.origin%7D)%3B%7D)%3B" ++
    "window.parent.postMessage(%7Bhello%3A%22from-child%22%2Cn%3A1%7D%2C%22*%22)%3B" ++
    "window.parent.postMessage(%7Bhello%3A%22wrong-origin%22%7D%2C%22https%3A%2F%2Fevil.example%22)%3B" ++
    "%3C%2Fscript%3E%3C%2Fbody%3E%3C%2Fhtml%3E";

const POST_MESSAGE_PARENT_HTML =
    "<!doctype html><script>\n" ++
    "  window.__got = [];\n" ++
    "  window.addEventListener(\"message\", (e) => {\n" ++
    "    window.__got.push({ data: e.data, origin: e.origin });\n" ++
    "  });\n" ++
    "</script><iframe id=\"c\" src=\"" ++ CHILD_POSTMSG_DATA_URL ++ "\"></iframe>";

fn runPostMessageOrigin(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(POST_MESSAGE_PARENT_HTML);
    }
    if (ok) {
        let ready = false;
        let tries: u32 = 0;
        while (tries < 200) : (tries += 1) {
            if (client.evalTrue(
                "Array.isArray(window.__got) && window.__got.some((m) => m.data && m.data.hello === \"from-child\")",
            )) {
                ready = true;
                break;
            }
            * = usleep(10_000);
        }
        ok = ready;
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const fromChild = window.__got.filter((m) => m.data && m.data.hello === \"from-child\");\n" ++
            "  const wrong = window.__got.filter((m) => m.data && m.data.hello === \"wrong-origin\");\n" ++
            "  return fromChild.length === 1 && fromChild[0].origin === \"null\" && wrong.length === 0;\n" ++
            "})()",
        );
    }
    recordCase(res, "post-message-origin", ok);
}

// ---------------------------------------------------------------------------
// 8. storage-cookies (html/cookies.html)
// ---------------------------------------------------------------------------

const COOKIES_HTML =
    "<!doctype html>\n" ++
    "<html>\n" ++
    "<head><title>cookies</title></head>\n" ++
    "<body>\n" ++
    "  <h1>cookies</h1>\n" ++
    "  <script>\n" ++
    "    globalThis.__ks_initial_cookie = document.cookie;\n" ++
    "    document.cookie = \"page_set=v1; Path=/\";\n" ++
    "    globalThis.__ks_after_set_cookie = document.cookie;\n" ++
    "  </script>\n" ++
    "</body>\n" ++
    "</html>";

fn runStorageCookies(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(COOKIES_HTML);
    }
    if (ok) {
        const set_res = client.send(
            "Storage.setCookies",
            "{\"cookies\":[{\"name\":\"ks_e2e\",\"value\":\"wave3\",\"domain\":\"ks.invalid\",\"path\":\"/\"}]}",
        ) catch null;
        if (s := set_res) {
            client.alloc.free(s);
        } else {
            ok = false;
        }
    }
    if (ok) {
        const get_res = client.send("Storage.getCookies", "{}") catch null;
        if (s := get_res) {
            ok = std.mem.indexOf(u8, s, "ks_e2e") != null && std.mem.indexOf(u8, s, "wave3") != null;
            client.alloc.free(s);
        } else {
            ok = false;
        }
    }
    if (ok) {
        const clr_res = client.send("Storage.clearCookies", "{}") catch null;
        if (s := clr_res) {
            client.alloc.free(s);
        } else {
            ok = false;
        }
    }
    if (ok) {
        const get_res2 = client.send("Storage.getCookies", "{}") catch null;
        if (s := get_res2) {
            ok = std.mem.indexOf(u8, s, "\"cookies\":[]") != null;
            client.alloc.free(s);
        } else {
            ok = false;
        }
    }
    recordCase(res, "storage-cookies", ok);
}

// ---------------------------------------------------------------------------
// 4-thread concurrent runner
// ---------------------------------------------------------------------------

fn worker1(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runContextLifecycle(&client, res);
    runCssIsolateReplies(&client, res);
}

fn worker2(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runDedicatedWorker(&client, res);
    runLateTimerImageLoad(&client, res);
}

fn worker3(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runLegacyCharsetSheet(&client, res);
    runLocationAssignNavigates(&client, res);
}

fn worker4(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runPostMessageOrigin(&client, res);
    runStorageCookies(&client, res);
}

pub fn main() {
    let r1 = SuiteResult{};
    let r2 = SuiteResult{};
    let r3 = SuiteResult{};
    let r4 = SuiteResult{};

    const t0: i64 = nowMs();
    const cfg = std.Thread.SpawnConfig{ stack_size: 32 * 1024 * 1024 };

    const th1 = std.Thread.spawn(cfg, worker1, .{&r1}) catch null;
    const th2 = std.Thread.spawn(cfg, worker2, .{&r2}) catch null;
    const th3 = std.Thread.spawn(cfg, worker3, .{&r3}) catch null;
    const th4 = std.Thread.spawn(cfg, worker4, .{&r4}) catch null;

    if (t := th1) t.join();
    if (t := th2) t.join();
    if (t := th3) t.join();
    if (t := th4) t.join();

    const elapsed_ms: i64 = nowMs() - t0;
    const total_passed = r1.passed + r2.passed + r3.passed + r4.passed;
    const total_failed = r1.failed + r2.failed + r3.failed + r4.failed;
    std.debug.print("Direct CDP E2E Batch 42 Summary (4 threads): {d} passed, {d} failed in {d}ms\n", .{ total_passed, total_failed, elapsed_ms });
    if (total_failed > 0 || total_passed != 8) {
        std.process.exit(1);
    }
}
